// Draws shaders on the processor. soft.blood makes a small library of each; this loads it, gives it the values and pictures of a
// message, and has all cores draw its rows. soft_kit.h is the other side.
#ifndef _WIN32
#define _GNU_SOURCE
#endif
#define SOFT_TYPES_ONLY
#include "shader/shade_job.h"
#include "shader/soft_kit.h"
#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>
#endif
#ifdef __x86_64__
#include <xmmintrin.h>
#endif

enum { ROWS = 8, STACK = 16 << 20, PATIENCE = 10000, LESS_PATIENCE = 1000 };

// A lock for all that is shared here, `more` for new work and `done` for work that is finished.
#ifdef _WIN32
typedef CONDITION_VARIABLE Bell;
static SRWLOCK door = SRWLOCK_INIT;
static Bell more = CONDITION_VARIABLE_INIT, done = CONDITION_VARIABLE_INIT;
static void lock(void) { AcquireSRWLockExclusive(&door); }
static void unlock(void) { ReleaseSRWLockExclusive(&door); }
static void ring(Bell *b) { WakeAllConditionVariable(b); }
static void listen_for(Bell *b, int ms) { SleepConditionVariableSRW(b, &door, ms < 0 ? INFINITE : (DWORD)ms, 0); }
static int64_t ticks(void) { return (int64_t)GetTickCount64(); }
#else
typedef pthread_cond_t Bell;
static pthread_mutex_t door = PTHREAD_MUTEX_INITIALIZER;
static Bell more = PTHREAD_COND_INITIALIZER, done = PTHREAD_COND_INITIALIZER;
static void lock(void) { pthread_mutex_lock(&door); }
static void unlock(void) { pthread_mutex_unlock(&door); }
static void ring(Bell *b) { pthread_cond_broadcast(b); }
static void listen_for(Bell *b, int ms) {
    struct timespec t;
    if (ms < 0) { pthread_cond_wait(b, &door); return; }
    clock_gettime(CLOCK_REALTIME, &t);
    t.tv_nsec += (long)ms * 1000000;
    t.tv_sec += t.tv_nsec / 1000000000;
    t.tv_nsec %= 1000000000;
    pthread_cond_timedwait(b, &door, &t);
}
static int64_t ticks(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000; }
#endif

// Has numbers next to 0 count as 0 on this thread, as cards do. The processor takes a hundred times longer for them otherwise.
// Gives what `small_back` needs.
static uint64_t small_away(void) {
#if defined(__x86_64__)
    unsigned was = _mm_getcsr();
    _mm_setcsr(was | 0x8040);
    return was;
#elif defined(__aarch64__)
    uint64_t was;
    __asm__ volatile("mrs %0, fpcr" : "=r"(was));
    __asm__ volatile("msr fpcr, %0" :: "r"(was | 1u << 24));
    return was;
#else
    return 0;
#endif
}
static void small_back(uint64_t was) {
#if defined(__x86_64__)
    _mm_setcsr((unsigned)was);
#elif defined(__aarch64__)
    __asm__ volatile("msr fpcr, %0" :: "r"(was));
#else
    (void)was;
#endif
}

// A shader that is loaded. They are small and stay. `patience`: how many milliseconds two rows may take.
typedef struct Library Library;
struct Library { Library *next; char *key; const SoftShader *shader; int patience; };
static Library *libraries;
static _Thread_local Library *chosen;

static const SoftShader *load(const char *path) {
#ifdef _WIN32
    wchar_t given[4096], full[4096];
    HMODULE lib = MultiByteToWideChar(CP_UTF8, 0, path, -1, given, 4096) && GetFullPathNameW(given, 4096, full, NULL) ? LoadLibraryW(full) : NULL;
    return lib ? (const SoftShader *)(void *)GetProcAddress(lib, "bf_shader") : NULL;
#else
    void *lib = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    return lib ? dlsym(lib, "bf_shader") : NULL;
#endif
}
// Has this thread draw with the library that is known as `key`. A new one comes with its path, in a second line.
int soft_shader_open(const uint8_t *text, size_t n) {
    char *key = malloc(n + 1);
    if (!key) return made_fail("There is not enough memory for a shader");
    memcpy(key, text, n);
    key[n] = 0;
    char *path = strchr(key, '\n');
    if (path) *path++ = 0;
    lock();
    Library *l = libraries;
    while (l && strcmp(l->key, key)) l = l->next;
    const SoftShader *shader = l || !path ? NULL : load(path);
    if (shader && (l = malloc(sizeof *l))) { *l = (Library){ libraries, key, shader, PATIENCE }; libraries = l; key = NULL; }
    unlock();
    free(key);
    chosen = l;
    return l ? 0 : made_fail("The library made from a shader could not be opened");
}

// A picture to be drawn. `row` is the first one that nobody has taken, counted from below, `hands` how many threads are at work
// on it, and `beats` how often two rows were finished.
typedef struct Work Work;
struct Work { Work *next; const SoftShader *shader; const Cell *cells; const Tex *tex; uint8_t *out; int w, h, row, hands; volatile int beats, stop; };
static Work *works;

static void draw_rows(void) {
    small_away();
    lock();
    for (;;) {
        Work *w = works;
        while (w && w->row >= w->h) w = w->next;
        if (!w) { listen_for(&more, -1); continue; }
        int y = w->row, end = w->h - y > ROWS ? y + ROWS : w->h;
        w->row = end;
        w->hands++;
        unlock();
        for (; y < end && !w->stop; y += 2) {
            w->shader->rows(w->cells, w->tex, &w->stop, w->out, w->w, w->h, y);
            __atomic_add_fetch(&w->beats, 1, __ATOMIC_RELAXED);
        }
        lock();
        if (!--w->hands && w->row >= w->h) ring(&done);
    }
}
#ifdef _WIN32
static DWORD WINAPI crew(LPVOID unused) { (void)unused; draw_rows(); return 0; }
static int hire(void) {
    HANDLE t = CreateThread(NULL, STACK, crew, NULL, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
    return t && CloseHandle(t);
}
static int cores(void) { return (int)GetActiveProcessorCount(ALL_PROCESSOR_GROUPS); }
#else
static void *crew(void *unused) { (void)unused; draw_rows(); return NULL; }
static int hire(void) {
    pthread_t t;
    pthread_attr_t with;
    pthread_attr_init(&with);
    pthread_attr_setstacksize(&with, STACK);
    pthread_attr_setdetachstate(&with, PTHREAD_CREATE_DETACHED);
    int ok = !pthread_create(&t, &with, crew, NULL);
    pthread_attr_destroy(&with);
    return ok;
}
static int cores(void) { return (int)sysconf(_SC_NPROCESSORS_ONLN); }
#endif
// Waits until the picture is drawn, or until it is clear that it never will be. The threads serve all pictures, the oldest first.
static int draw(const Job *j, Work *w, Library *l) {
    static int crew_size;
    lock();
    int n = cores();
    if (made_most && made_most < (uint32_t)n) n = (int)made_most;
    while (crew_size < n && hire()) crew_size++;
    if (!crew_size) { unlock(); return made_fail("The shader got no thread to run on"); }
    Work **end = &works;
    while (*end) end = &(*end)->next;
    *end = w;
    ring(&more);
    int64_t since = ticks();
    for (int seen = 0; w->row < w->h || w->hands;) {
        listen_for(&done, 100);
        int now = __atomic_load_n(&w->beats, __ATOMIC_RELAXED);
        // While others are served, no time is counted.
        if (now != seen || !w->hands) { seen = now; since = ticks(); }
        else if (ticks() - since > l->patience) { w->stop = 1; w->row = w->h; }
    }
    for (end = &works; *end != w; end = &(*end)->next) {}
    *end = w->next;
    if (w->stop) l->patience = LESS_PATIENCE;
    unlock();
    return w->stop ? wrong(j, j->first, "it ran for %d seconds without finishing a row. Is there a loop that never ends?", PATIENCE / 1000) : 0;
}

// Which texels of a row of n make up texel i of the next level, and with what weight.
static int parts_of_half(uint32_t n, uint32_t i, uint32_t at[3], float weight[3]) {
    if (n == 1) { at[0] = 0; weight[0] = 1; return 1; }
    uint32_t m = n / 2;
    for (uint32_t k = 0; k < 3; k++) at[k] = 2 * i + k;
    if (n % 2 == 0) { weight[0] = weight[1] = 0.5f; return 2; }
    weight[0] = (float)(m - i) / (float)n; weight[1] = (float)m / (float)n; weight[2] = (float)(i + 1) / (float)n;
    return 3;
}
// The next smaller level of a picture. Halves are rounded down, as cards do it.
static void halve(const uint8_t *from, uint32_t w, uint32_t h, uint8_t *to) {
    uint32_t tw = w > 1 ? w / 2 : 1, th = h > 1 ? h / 2 : 1;
    size_t row = (size_t)w * 4;
    for (uint32_t y = 0; y < th; y++, to += (size_t)tw * 4) {
        if (w % 2 == 0 && h % 2 == 0) {
            const uint8_t *a = from + 2 * y * row, *b = a + row;
            for (uint32_t x = 0; x < tw; x++)
                for (int c = 0; c < 4; c++) to[x * 4 + c] = (uint8_t)((a[x * 8 + c] + a[x * 8 + c + 4] + b[x * 8 + c] + b[x * 8 + c + 4] + 1) >> 2);
            continue;
        }
        uint32_t ay[3], ax[3];
        float wy[3], wx[3];
        int ny = parts_of_half(h, y, ay, wy);
        for (uint32_t x = 0; x < tw; x++) {
            int nx = parts_of_half(w, x, ax, wx);
            for (int c = 0; c < 4; c++) {
                float sum = 0;
                for (int j = 0; j < ny; j++) for (int i = 0; i < nx; i++) sum += wy[j] * wx[i] * from[ay[j] * row + ax[i] * 4 + c];
                to[x * 4 + c] = (uint8_t)(((int)(sum * (4096.0f / 255.0f)) * 255 + 2047) >> 12);
            }
        }
    }
}
// Readies a picture for the shader. `room` is what has to be freed afterwards.
static int ready(Tex *t, const Input *in, int mode, uint8_t **room) {
    uint32_t w = in->w, h = in->h;
    size_t all = (size_t)w * h;
    if (w > 65536 || h > 65536 || all > 1u << 30) return made_fail("A picture of %ux%u is too large for a shader", w, h);
    if (!in->pixels) return made_fail("The address of a shader is damaged");
    *t = (Tex){ .pixels = (const uint *)(const void *)in->pixels, .levels = 1, .nearest = in->nearest, .repeat = in->repeat, .w = { (int)w }, .h = { (int)h } };
    if (mode != SKIA && !(*room = upended(in))) return made_fail("There is not enough memory for a picture of a shader");
    if (in->mips) {
        for (; w > 1 || h > 1; t->levels++) {
            w = w > 1 ? w / 2 : 1; h = h > 1 ? h / 2 : 1;
            t->w[t->levels] = (int)w; t->h[t->levels] = (int)h; t->start[t->levels] = (int)all;
            all += (size_t)w * h;
        }
        uint8_t *larger = realloc(*room, all * 4);
        if (!larger) return made_fail("There is not enough memory for a picture of a shader");
        if (!*room) memcpy(larger, in->pixels, (size_t)in->w * in->h * 4);
        *room = larger;
        for (int l = 1; l < t->levels; l++) halve(larger + (size_t)t->start[l - 1] * 4, (uint32_t)t->w[l - 1], (uint32_t)t->h[l - 1], larger + (size_t)t->start[l] * 4);
    }
    if (*room) t->pixels = (const uint *)(void *)*room;
    return 0;
}

// Puts the value of the message for a name into its cells.
static int fill_cells(const Job *j, const SoftSlot *from, Cell *cells) {
    Slot s = { .count = from->count, .parts = parts_of((GLenum)from->type), .list = from->list, .type = (GLenum)from->type };
    int room = s.count * s.parts, bad = 1;
    snprintf(s.name, sizeof s.name, "%s", from->name);
    s.first = calloc((size_t)room, sizeof *s.first);
    s.now = calloc((size_t)room, sizeof *s.now);
    if (!s.first || !s.now) made_fail("There is not enough memory for a shader");
    else {
#define EACH_CELL for (int i = 0; i < room; i++) { Cell *c = &cells[from->at + i % s.parts * from->step + i / s.parts];
        EACH_CELL s.first[i] = is_real(s.type) ? c->f : is_unsigned(s.type) ? (float)c->u : (float)c->i; }
        bad = fill(j, &s);
        EACH_CELL *c = s.now[i]; if (s.type == GL_BOOL || (s.type >= GL_BOOL_VEC2 && s.type <= GL_BOOL_VEC4)) c->i = !!c->i; }
#undef EACH_CELL
    }
    free(s.first);
    free(s.now);
    return bad;
}

// Draws with the library that `soft_shader_open` chose.
int soft_shader_draw(const uint8_t *spec, size_t n, uint8_t *out, uint32_t w, uint32_t h) {
    if (!chosen) return made_fail("The library made from a shader could not be opened");
    const SoftShader *shader = chosen->shader;
    Job j = {0};
    Tex tex[INPUTS] = {0};
    uint8_t *rooms[INPUTS] = {0};
    int units = 0, bad = job_open(&j, spec, n);
    Cell *cells = calloc((size_t)shader->cells + 1, sizeof *cells);
    if (!cells) bad = made_fail("There is not enough memory for a shader");
    uint64_t was = small_away();
    if (!bad) shader->first(cells);
    for (const SoftSlot *s = shader->slots; s->name && !bad; s++) {
        if (parts_of((GLenum)s->type) && s->type != GL_SAMPLER_2D) { bad = fill_cells(&j, s, cells); continue; }
        if (units == INPUTS) { bad = wrong(&j, j.first, "it reads more than %d pictures", INPUTS); continue; }
        Slot named = { .count = s->count, .type = (GLenum)s->type };
        snprintf(named.name, sizeof named.name, "%s", s->name);
        const Input *in = input_of(&j, &named);
        bad = !in || ready(&tex[units], in, j.mode, &rooms[units]);
        cells[s->at].i = units++;
    }
    Work work = { .shader = shader, .cells = cells, .tex = tex, .out = out, .w = (int)w, .h = (int)h };
    if (!bad) { shader->once(cells, tex, &work.stop); bad = draw(&j, &work, chosen); }
    small_back(was);
    for (int i = 0; i < INPUTS; i++) free(rooms[i]);
    free(cells);
    job_close(&j);
    return bad;
}
