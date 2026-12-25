// Workers, sheets, pictures and the drawing of shapes, for cards of every brand. gpu.h says who talks to the driver.
//
// Uploads are gathered in memory the card can read by itself, and launches in a list. Both leave together when a frame is
// fetched, or earlier when something has to come in between.
#include "gpu.h"
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#include <pthread.h>
#endif
#include "gpu_ptx.h"
#define KERNELS(X) X(bf_draw) X(bf_matte) X(bf_blend) X(bf_part) X(bf_halve) X(bf_footage) X(bf_yuv) X(bf_nv12)
#define KERNEL(n) static void *n;
KERNELS(KERNEL)

#ifdef _WIN32
static SRWLOCK lock = SRWLOCK_INIT;
static void enter(void) { AcquireSRWLockExclusive(&lock); }
static void leave(void) { ReleaseSRWLockExclusive(&lock); }
void *gpu_library(const char *name) { return (void *)LoadLibraryExA(name, NULL, LOAD_LIBRARY_SEARCH_SYSTEM32); }
void *gpu_symbol(void *lib, const char *name) { return (void *)GetProcAddress((HMODULE)lib, name); }
#else
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static void enter(void) { pthread_mutex_lock(&lock); }
static void leave(void) { pthread_mutex_unlock(&lock); }
void *gpu_library(const char *name) {
    char wsl[128] = "/usr/lib/wsl/lib/";
    void *lib = dlopen(name, RTLD_NOW);
    return lib ? lib : dlopen(strncat(wsl, name, sizeof wsl - strlen(wsl) - 1), RTLD_NOW);
}
void *gpu_symbol(void *lib, const char *name) { return dlsym(lib, name); }
#endif

// Frames an unused sheet stays allocated.
#define IDLE 90
#define CELLS 14
#define STEPS 256
#define KEPT 512
// The least staging memory of a worker that brings pictures for all.
#define PIECE ((size_t)4 << 20)
// Words of a shade, see gpu_kernel.glsl.
#define SHADE 28

typedef struct { Dev at; size_t cap; uint32_t w, h, used, keep; uint64_t last; } Slot;
// A launch that waits to leave.
typedef struct { void *kernel; uint32_t w, h, n; uint64_t cell[CELLS]; } Step;
// A picture all workers share: `bytes` at `at`, with its halved copies behind it. `users` are the workers whose frame shows it.
typedef struct { uint64_t key; Dev at; size_t bytes; uint32_t w, h, users; uint64_t last; } Still;
// A picture of the frame being drawn. `levels` halved copies are ready behind it.
typedef struct { Dev at; uint32_t w, h, levels; Still *still; } Shown;
struct Gpu {
    uint32_t w, h, bytes_out;
    void *stream;
    Dev lists;
    char *staging, *out;
    // Of the staging memory: how much there is, how much is filled, and how much of that has left.
    size_t cap, used, sent, out_cap;
    // Whether the card reads the staging memory in place. `lists` is then where it sees it.
    int shared;
    Slot *slots;
    Shown *shown;
    uint32_t nslots, slots_cap, nshown, shown_cap, nsteps;
    uint64_t frame;
    Step steps[STEPS];
};

static const Maker *card;  // NULL when there is none
static int state;  // 0: not tried, 1: ready, 2: no card
static size_t still_limit, still_bytes;
static Still *stills[KEPT];
static uint32_t nstills;
static uint64_t ticks, missed, crowded;
static uint32_t workers;  // how many are open

static int has_kernels(const Maker *m) {
#define FIND(n) if (!(n = m->kernel(bf_ptx, #n))) return 0;
    KERNELS(FIND)
    return 1;
}
// CUDA, which has an encoder too, then Vulkan. BF_CARD in the environment allows only the one it names.
static int start(void) {
    const Maker *makers[] = {&gpu_cuda, &gpu_vulkan};
    const char *name = getenv("BF_CARD");
    int asked = name && *name;
    for (int i = 0; i < 2 && !card; i++) if ((!asked || !strcmp(name, makers[i]->name)) && makers[i]->start(asked) && has_kernels(makers[i])) card = makers[i];
    if (!card) return 0;
    still_limit = card->size() / 8;
    if (still_limit > (size_t)1 << 30) still_limit = (size_t)1 << 30;
    return 1;
}
static int ready(void) {
    enter();
    if (!state) state = start() ? 1 : 2;
    leave();
    return state == 1;
}

void *gpu_kernel(const char *ptx, const char *name) {
    if (!ready()) return NULL;
    enter();
    void *f = card->kernel(ptx, name);
    leave();
    return f;
}

// Forgets the shared picture used longest ago. Only with the lock held.
static int forget_still(void) {
    uint32_t old = nstills;
    for (uint32_t i = 0; i < nstills; i++) if (!stills[i]->users && (old == nstills || stills[i]->last < stills[old]->last)) old = i;
    if (old == nstills) return 1;
    card->give(stills[old]->at);
    still_bytes -= stills[old]->bytes;
    free(stills[old]);
    stills[old] = stills[--nstills];
    return 0;
}
// Memory of the card, unless that would leave too little for others. Only with the lock held.
static Dev take(size_t n) {
    Dev at;
    do {
        if ((at = card->take(n))) return at;
    } while (!forget_still());
    crowded++;
    return 0;
}

// Sends what is gathered.
static int commit(Gpu *g) {
    if (g->used > g->sent && !g->shared && card->up(g->stream, g->lists + g->sent, g->staging + g->sent, g->used - g->sent)) return 1;
    g->sent = g->used;
    uint32_t n = g->nsteps;
    g->nsteps = 0;
    for (uint32_t i = 0; i < n; i++) {
        Step *s = &g->steps[i];
        if (card->run(g->stream, s->kernel, s->w, s->h, s->n, s->cell)) return 1;
    }
    return 0;
}
static int later(Gpu *g, void *kernel, uint32_t w, uint32_t h, uint32_t n, const uint64_t *cells) {
    if (!w || !h) return 0;
    if (g->nsteps == STEPS && commit(g)) return 1;
    Step *s = &g->steps[g->nsteps++];
    s->kernel = kernel; s->w = w; s->h = h; s->n = n;
    memcpy(s->cell, cells, n * sizeof *cells);
    return 0;
}
#define LATER(g, f, w, h, ...) later(g, f, w, h, sizeof((uint64_t[]){__VA_ARGS__}) / 8, (uint64_t[]){__VA_ARGS__})

// Gives the worker `cap` bytes of staging memory, or with 0 none. The stream must be idle.
static int restage(Gpu *g, size_t cap) {
    if (g->cap && !g->shared) card->give(g->lists);
    if (g->cap) card->host_give(g->staging);
    g->cap = g->used = g->sent = 0;
    if (!cap) return 0;
    if (!(g->staging = card->host(cap, 0))) return 1;
    g->lists = card->seen(g->staging);
    g->shared = g->lists != 0;
    if (!g->shared) {
        enter();
        g->lists = take(cap);
        leave();
        if (!g->lists) { card->host_give(g->staging); return 1; }
    }
    g->cap = cap;
    return 0;
}
// Room for `n` bytes of an upload; `*at` is where they will be on the card.
static char *stage(Gpu *g, size_t n, Dev *at) {
    size_t from = (g->used + 15) & ~(size_t)15;
    if (from + n > g->cap) {
        // What is on its way must have left before its memory is used again.
        if (commit(g) || card->wait(g->stream)) return NULL;
        if (n > g->cap && restage(g, n + n / 2 + (1 << 20))) return NULL;
        g->used = g->sent = from = 0;
    }
    g->used = from + n;
    *at = g->lists + from;
    return g->staging + from;
}

void gpu_lock(void) { enter(); }
void gpu_unlock(void) { leave(); }
void *gpu_context(void) { return ready() && card->context && !card->enter() ? card->context() : NULL; }
Dev gpu_memory(size_t n) {
    enter();
    Dev at = take(n);
    leave();
    return at;
}
void gpu_memory_free(Dev at) { card->give(at); }

Gpu *gpu_of(uint64_t id) { return id && !card->enter() ? (Gpu *)(uintptr_t)id : NULL; }

int gpu_put(Gpu *g, Dev to, const void *from, size_t n) {
    Dev unused;
    char *host = stage(g, n, &unused);
    if (!host) return 1;
    memcpy(host, from, n);
    // Everything before it leaves first; these bytes go straight to their place.
    g->used -= n;
    int bad = commit(g);
    g->used += n;
    g->sent = g->used;
    return bad || card->up(g->stream, to, host, n);
}
// The same in as many pieces as it takes to need no more staging memory.
static int put_in_pieces(Gpu *g, Dev to, const uint8_t *from, size_t n) {
    for (size_t at = 0, piece; at < n; at += piece) {
        piece = n - at < g->cap ? n - at : g->cap;
        if (gpu_put(g, to + at, from + at, piece)) return 1;
    }
    return 0;
}
int gpu_launch(Gpu *g, void *kernel, uint32_t w, uint32_t h, uint32_t n, const uint64_t *args) { return !kernel || n > CELLS || later(g, kernel, w, h, n, args); }

static void let_go(Slot *s) { if (s->at) card->give(s->at); memset(s, 0, sizeof *s); }
// Gives back the memory of sheets nobody uses. The stream must be idle.
static void tidy(Gpu *g, uint64_t idle) {
    for (uint32_t i = 0; i < g->nslots; i++) if (g->slots[i].at && !g->slots[i].used && g->frame - g->slots[i].last >= idle) let_go(&g->slots[i]);
}
int gpu_sheet_raw(Gpu *g, uint32_t w, uint32_t h) {
    size_t need = (size_t)w * h * 4;
    if (!need) need = 4;
    int best = -1, empty = -1;
    for (uint32_t i = 0; i < g->nslots; i++) {
        Slot *s = &g->slots[i];
        if (!s->at) { empty = (int)i; continue; }
        if (s->used || s->cap < need || (s->cap > need * 4 && s->cap > (1 << 20))) continue;
        if (best < 0 || s->cap < g->slots[best].cap) best = (int)i;
    }
    if (best < 0) {
        if (empty < 0) {
            if (g->nslots == g->slots_cap) {
                uint32_t cap = g->slots_cap ? g->slots_cap * 2 : 32;
                Slot *more = realloc(g->slots, cap * sizeof *more);
                if (!more) return -1;
                g->slots = more;
                g->slots_cap = cap;
            }
            empty = (int)g->nslots++;
            memset(&g->slots[empty], 0, sizeof(Slot));
        }
        // Rounded up, so that a layer that grows a little from frame to frame finds its memory again.
        size_t step = 1 << 16;
        while (step * 8 < need) step *= 2;
        size_t cap = (need + step - 1) / step * step;
        enter();
        Dev at = take(cap);
        leave();
        if (!at) {
            if (commit(g) || card->wait(g->stream)) return -1;
            tidy(g, 0);
            enter();
            at = take(cap);
            leave();
            if (!at) return -1;
        }
        best = empty;
        g->slots[best].at = at;
        g->slots[best].cap = cap;
    }
    Slot *s = &g->slots[best];
    s->w = w; s->h = h; s->used = 1; s->keep = 0; s->last = g->frame;
    return best;
}
int gpu_sheet(Gpu *g, uint32_t w, uint32_t h) {
    int slot = gpu_sheet_raw(g, w, h);
    if (slot < 0 || !w || !h) return slot;
    if (commit(g) || card->clear(g->stream, g->slots[slot].at, (size_t)w * h * 4)) { gpu_sheet_free(g, slot); return -1; }
    return slot;
}
static Slot *slot_of(Gpu *g, int slot) { return slot >= 0 && (uint32_t)slot < g->nslots && g->slots[slot].used ? &g->slots[slot] : NULL; }
void gpu_sheet_free(Gpu *g, int slot) { Slot *s = slot_of(g, slot); if (s) s->used = s->keep = 0; }
Dev gpu_pixels_of(Gpu *g, int slot) { Slot *s = slot_of(g, slot); return s ? s->at : 0; }
void gpu_size_of(Gpu *g, int slot, uint32_t *w, uint32_t *h) { Slot *s = slot_of(g, slot); *w = s ? s->w : 0; *h = s ? s->h : 0; }

// Ends a frame: its sheets and pictures are free again. The stream must be idle.
static void end_frame(Gpu *g) {
    enter();
    for (uint32_t i = 0; i < g->nshown; i++) if (g->shown[i].still) g->shown[i].still->users--;
    leave();
    g->nshown = 0;
    for (uint32_t i = 0; i < g->nslots; i++) if (!g->slots[i].keep) g->slots[i].used = 0;
    g->used = g->sent = 0;
    g->nsteps = 0;
    g->frame++;
    tidy(g, IDLE);
}

int32_t bf_gpu_there(void) { return ready(); }
// The maker of the card by its number on the PCI bus, 0 without a card.
uint32_t bf_gpu_brand(void) { return ready() ? card->brand() : 0; }
// Frames the processor had to draw, and how often the card's memory was the reason.
uint64_t bf_gpu_missed(void) { enter(); uint64_t n = missed; leave(); return n; }
uint64_t bf_gpu_crowded(void) { enter(); uint64_t n = crowded; leave(); return n; }

static void count_worker(int by) { enter(); workers += (uint32_t)by; leave(); }
void bf_gpu_close(uint64_t id) {
    Gpu *g = gpu_of(id);
    if (!g) return;
    card->wait(g->stream);
    end_frame(g);
    for (uint32_t i = 0; i < g->nslots; i++) let_go(&g->slots[i]);
    restage(g, 0);
    if (g->out) card->host_give(g->out);
    card->close(g->stream);
    free(g->slots);
    free(g->shown);
    free(g);
    count_worker(-1);
}
uint64_t bf_gpu_open(uint32_t w, uint32_t h) {
    Gpu *g = NULL;
    // Counted before the card is looked at, so that bf_gpu_rest does not take it away meanwhile.
    count_worker(1);
    if (w && h && ready() && !card->enter() && (g = calloc(1, sizeof *g))) {
        g->w = w; g->h = h;
        if (!(g->stream = card->open())) { free(g); g = NULL; }
    }
    if (!g) count_worker(-1);
    return (uintptr_t)g;
}
// Gives back everything the program holds of the card, unless a worker is open. Whoever needs the card next starts it again. Not to be
// called by a program that also encodes or decodes there.
void bf_gpu_rest(void) {
    enter();
    if (state == 1 && !workers && !card->enter()) {
        while (!forget_still()) {}
        if (card->stop) { card->stop(); card = NULL; state = 0; }
    }
    leave();
}
// Gives a frame up; the processor will draw it. `id` may be 0.
void bf_gpu_drop(uint64_t id) {
    Gpu *g = gpu_of(id);
    if (g) {
        g->nsteps = 0;
        card->wait(g->stream);
        end_frame(g);
        tidy(g, 0);
    }
    enter();
    missed++;
    leave();
}

int32_t bf_gpu_sheet(uint64_t id, uint32_t w, uint32_t h) { Gpu *g = gpu_of(id); return g ? gpu_sheet_raw(g, w, h) : -1; }
void bf_gpu_sheet_free(uint64_t id, int32_t slot) { Gpu *g = gpu_of(id); if (g) gpu_sheet_free(g, slot); }
// A kept sheet stays from frame to frame until it is freed.
void bf_gpu_keep(uint64_t id, int32_t slot) { Gpu *g = gpu_of(id); Slot *s = g ? slot_of(g, slot) : NULL; if (s) s->keep = 1; }
int32_t bf_gpu_upload(uint64_t id, uint32_t w, uint32_t h, const uint8_t *pixels, size_t n) {
    Gpu *g = gpu_of(id);
    if (!g || n < (size_t)w * h * 4) return -1;
    int slot = gpu_sheet_raw(g, w, h);
    if (slot >= 0 && gpu_put(g, g->slots[slot].at, pixels, (size_t)w * h * 4)) { gpu_sheet_free(g, slot); return -1; }
    return slot;
}
int32_t bf_gpu_part(uint64_t id, int32_t from, uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
    Gpu *g = gpu_of(id);
    int to = g && slot_of(g, from) ? gpu_sheet_raw(g, w, h) : -1;
    if (to < 0) return -1;
    Slot *f = &g->slots[from];
    if (x + w > f->w || y + h > f->h || LATER(g, bf_part, w, h, g->slots[to].at, f->at, f->w, x, y, w, h)) { gpu_sheet_free(g, to); return -1; }
    return to;
}
int32_t bf_gpu_matte(uint64_t id, int32_t slot, int32_t matte, uint32_t luminance) {
    Gpu *g = gpu_of(id);
    Slot *s = g ? slot_of(g, slot) : NULL, *m = g ? slot_of(g, matte) : NULL;
    return !s || !m || s->w != m->w || s->h != m->h || LATER(g, bf_matte, s->w, s->h, s->at, m->at, s->w, s->h, luminance);
}
// Lays sheet `top` over `under` with its corner at (x, y), which must be on it, as must the opposite one.
int32_t bf_gpu_blend(uint64_t id, int32_t under, int32_t top, uint32_t x, uint32_t y, uint32_t alpha, uint32_t mode) {
    Gpu *g = gpu_of(id);
    Slot *u = g ? slot_of(g, under) : NULL, *t = g ? slot_of(g, top) : NULL;
    return !u || !t || x + t->w > u->w || y + t->h > u->h || LATER(g, bf_blend, t->w, t->h, u->at, u->w, x, y, t->at, t->w, 0, 0, t->w, t->h, alpha, mode);
}

static uint32_t half(uint32_t n) { return n > 1 ? n / 2 : 1; }
// Halved copies until one pixel is left, and the pixels of them all together.
static uint32_t levels_of(uint32_t w, uint32_t h, size_t *all) {
    uint32_t n = 0;
    for (*all = (size_t)w * h; w > 1 || h > 1; n++) { w = half(w); h = half(h); *all += (size_t)w * h; }
    return n;
}
static Dev level_at(const Shown *s, uint32_t level, uint32_t *w, uint32_t *h) {
    Dev at = s->at;
    *w = s->w; *h = s->h;
    while (level--) { at += (Dev)*w * *h * 4; *w = half(*w); *h = half(*h); }
    return at;
}
// Makes the halved copies up to `level`.
static int halve(Gpu *g, Shown *s, uint32_t level) {
    while (s->levels < level) {
        uint32_t w, h;
        Dev from = level_at(s, s->levels, &w, &h);
        if (w == 1 && h == 1) return 1;
        if (LATER(g, bf_halve, half(w), half(h), from + (Dev)w * h * 4, from, w, h, half(w), half(h))) return 1;
        s->levels++;
    }
    return 0;
}
static int32_t show(Gpu *g, Shown s) {
    if (g->nshown == g->shown_cap) {
        uint32_t cap = g->shown_cap ? g->shown_cap * 2 : 32;
        Shown *more = realloc(g->shown, cap * sizeof *more);
        if (!more) return -1;
        g->shown = more;
        g->shown_cap = cap;
    }
    g->shown[g->nshown] = s;
    return (int32_t)g->nshown++;
}

// Puts a picture on the card for this frame. With a key that stands for what is in it, it stays there for all workers;
// `table` is one without halved copies.
int32_t bf_gpu_picture(uint64_t id, uint64_t key, uint32_t table, uint32_t w, uint32_t h, const uint8_t *pixels, size_t n) {
    Gpu *g = gpu_of(id);
    size_t all, own = (size_t)w * h * 4;
    if (!g || !own || n < own) return -1;
    Shown s = {0, w, h, 0, NULL};
    uint32_t levels = levels_of(w, h, &all);
    if (table) { all = own / 4; levels = 0; }
    if (!key) {
        int slot = gpu_sheet_raw(g, (uint32_t)all, 1);
        if (slot < 0) return -1;
        s.at = g->slots[slot].at;
        return gpu_put(g, s.at, pixels, own) ? -1 : show(g, s);
    }
    // Nothing may ask for more staging memory while the lock is held.
    if (commit(g) || (g->cap < PIECE && (card->wait(g->stream) || restage(g, PIECE)))) return -1;
    enter();
    Still *k = NULL;
    for (uint32_t i = 0; i < nstills; i++) if (stills[i]->key == key && stills[i]->w == w && stills[i]->h == h) k = stills[i];
    if (!k) {
        size_t bytes = all * 4;
        while ((nstills == KEPT || still_bytes + bytes > still_limit) && !forget_still()) {}
        if (nstills == KEPT || !(k = calloc(1, sizeof *k))) { leave(); return -1; }
        k->at = take(bytes);
        s.at = k->at;
        // Finished before the lock is given back: other workers may use it at once. This happens once for each picture.
        int bad = !k->at || put_in_pieces(g, k->at, pixels, own) || halve(g, &s, levels) || commit(g) || card->wait(g->stream);
        if (bad) {
            if (k->at) { card->wait(g->stream); card->give(k->at); }
            free(k);
            leave();
            return -1;
        }
        k->key = key; k->w = w; k->h = h; k->bytes = bytes;
        still_bytes += bytes;
        stills[nstills++] = k;
    }
    k->users++;
    k->last = ++ticks;
    leave();
    s.at = k->at; s.levels = levels; s.still = k;
    int32_t at = show(g, s);
    if (at < 0) { enter(); k->users--; leave(); }
    return at;
}
// A frame of a film, uploaded in limited-range 4:2:0 and turned into colours on the card.
int32_t bf_gpu_footage(uint64_t id, uint32_t w, uint32_t h, uint32_t hd, const uint8_t *yuv, size_t n) {
    Gpu *g = gpu_of(id);
    size_t all, own = (size_t)w * h * 3 / 2;
    if (!g || !own || n < own || w % 2 || h % 2) return -1;
    levels_of(w, h, &all);
    int raw = gpu_sheet_raw(g, (uint32_t)((own + 3) / 4), 1), slot = raw < 0 ? -1 : gpu_sheet_raw(g, (uint32_t)all, 1);
    if (slot < 0) return -1;
    Shown s = {g->slots[slot].at, w, h, 0, NULL};
    if (gpu_put(g, g->slots[raw].at, yuv, own) || LATER(g, bf_footage, w, h, s.at, g->slots[raw].at, w, h, hd)) return -1;
    gpu_sheet_free(g, raw);
    return show(g, s);
}

// Draws tile lists over plain `back`, or over what the sheet holds if not `fresh`. gpu_kernel.glsl describes the lists.
// A shade begins with what it shows instead of an address: 1 and a sheet, or 2 and a picture, whose level is in `spare`.
int32_t bf_gpu_draw(uint64_t id, int32_t slot, uint32_t back, uint32_t fresh, const uint32_t *heads, size_t nh, const uint32_t *nodes, size_t nn,
                    const float *items, size_t ni, const uint32_t *fills, size_t nf, const uint32_t *edges, size_t ne, const uint32_t *shades, size_t ns) {
    Gpu *g = gpu_of(id);
    Slot *s = g ? slot_of(g, slot) : NULL;
    if (!s || nh < (size_t)((s->w + 15) / 16) * ((s->h + 15) / 16)) return 1;
    // The shades first: their addresses are eight bytes long.
    const void *parts[] = {shades, heads, nodes, items, fills, edges};
    size_t bytes[] = {ns * 4, nh * 4, nn * 4, ni * 4, nf * 4, ne * 4}, total = 0;
    for (int i = 0; i < 6; i++) total += bytes[i];
    for (size_t i = 0; i + SHADE <= ns; i += SHADE) if (shades[i] == 2 && (shades[i + 1] >= g->nshown || halve(g, &g->shown[shades[i + 1]], shades[i + 15]))) return 1;
    Dev at[6];
    char *host = stage(g, total, &at[0]);
    if (!host) return 1;
    for (int i = 0; i < 6; i++) {
        if (i) at[i] = at[i - 1] + bytes[i - 1];
        if (bytes[i]) memcpy(host + (at[i] - at[0]), parts[i], bytes[i]);
    }
    for (size_t i = 0; i + SHADE <= ns; i += SHADE) {
        // Only written there. Memory that the card reaches can be very slow to read.
        uint32_t *word = (uint32_t *)host + i, size[2] = {shades[i + 4], shades[i + 5]};
        Dev from = 0;
        if (shades[i] == 1) { Slot *t = slot_of(g, (int)shades[i + 1]); if (t) { from = t->at; size[0] = t->w; size[1] = t->h; } }
        if (shades[i] == 2) from = level_at(&g->shown[shades[i + 1]], shades[i + 15], &size[0], &size[1]);
        if (!from) return 1;
        memcpy(word, &from, 8);
        memcpy(word + 4, size, 8);
    }
    s = &g->slots[slot];
    return LATER(g, bf_draw, s->w, s->h, s->at, at[1], at[2], at[3], at[4], at[5], at[0], s->w, s->h, (s->w + 15) / 16, back, fresh);
}

static int fetch(Gpu *g, Dev from, uint8_t *to, size_t n) {
    if (g->out_cap < n) {
        if (g->out) card->host_give(g->out);
        g->out_cap = 0;
        if (!(g->out = card->host(n, 1))) return 1;
        g->out_cap = n;
    }
    if (commit(g) || card->down(g->stream, g->out, from, n) || card->wait(g->stream)) return 1;
    g->bytes_out = (uint32_t)n;
    memcpy(to, g->out, n);
    end_frame(g);
    return 0;
}
// These two end a frame and give sheet `slot` as it is, or in 4:2:0.
int32_t bf_gpu_pixels(uint64_t id, int32_t slot, uint8_t *out, size_t n) {
    Gpu *g = gpu_of(id);
    Slot *s = g ? slot_of(g, slot) : NULL;
    size_t want = s ? (size_t)s->w * s->h * 4 : 0;
    return !want || n < want || fetch(g, s->at, out, want);
}
int32_t bf_gpu_yuv(uint64_t id, int32_t slot, uint32_t hd, uint8_t *out, size_t n) {
    Gpu *g = gpu_of(id);
    if (!g || !slot_of(g, slot)) return 1;
    uint32_t w = g->slots[slot].w, h = g->slots[slot].h;
    size_t want = (size_t)w * h * 3 / 2;
    // Every item writes four bytes.
    uint32_t words = (uint32_t)((want + 3) / 4), across = (w + 3) / 4;
    int to = n < want ? -1 : gpu_sheet_raw(g, words, 1);
    return to < 0 || LATER(g, bf_yuv, across, (words + across - 1) / across, g->slots[slot].at, g->slots[to].at, w, h, hd, across, words) || fetch(g, g->slots[to].at, out, want);
}
int gpu_nv12(Gpu *g, int slot, Dev to, uint32_t w, uint32_t h, uint32_t pitch, uint32_t hd) {
    Slot *s = slot_of(g, slot);
    if (!s || s->w != w || s->h != h || LATER(g, bf_nv12, (w + 3) / 4, h + h / 2, s->at, to, w, h, pitch, hd) || commit(g) || card->wait(g->stream)) return 1;
    // What was fetched last is older than this frame.
    g->bytes_out = 0;
    end_frame(g);
    return 0;
}
// The frame fetched last once more.
int32_t bf_gpu_again(uint64_t id, uint8_t *out, size_t n) {
    Gpu *g = (Gpu *)(uintptr_t)id;
    if (!g || !n || n != g->bytes_out) return 1;
    memcpy(out, g->out, n);
    return 0;
}

// For clips decoded on the card, see gpu_decode.c.
int32_t gpu_shown(Gpu *g, uint32_t w, uint32_t h, Dev *at) {
    size_t all;
    levels_of(w, h, &all);
    int slot = w && h ? gpu_sheet_raw(g, (uint32_t)all, 1) : -1;
    if (slot < 0) return -1;
    *at = g->slots[slot].at;
    return show(g, (Shown){*at, w, h, 0, NULL});
}
Dev gpu_shown_at(Gpu *g, int32_t number, uint32_t *w, uint32_t *h) {
    if (number < 0 || (uint32_t)number >= g->nshown) return 0;
    *w = g->shown[number].w; *h = g->shown[number].h;
    return g->shown[number].at;
}
void *gpu_stream(Gpu *g) { return g->stream; }
