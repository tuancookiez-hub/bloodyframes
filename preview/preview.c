// The live preview window: the clock, the controls, the frame store and sound. Blood watches the files and
// draws the frames (preview.blood); it asks for work with bf_preview_next and hands pictures back with bf_preview_done.
#include <stdint.h>
#include <stddef.h>

#ifndef _WIN32
// The window is Windows only for now. bf_preview_open says so by returning 2, and nothing else is called after that.
int32_t bf_preview_open(const uint8_t *t, size_t n, uint32_t f) { (void)t; (void)n; (void)f; return 2; }
int32_t bf_preview_opened(void) { return 0; }
int32_t bf_preview_wait(uint32_t ms, uint32_t calm) { (void)ms; (void)calm; return 0; }
void bf_preview_folder(const uint8_t *t, size_t n) { (void)t; (void)n; }
int32_t bf_preview_scene(const uint32_t *v, size_t n, const uint8_t *s, size_t m, uint32_t *j, size_t k) { (void)v; (void)n; (void)s; (void)m; (void)j; (void)k; return 0; }
void bf_preview_problem(const uint8_t *t, size_t n) { (void)t; (void)n; }
int32_t bf_preview_next(uint32_t *j, size_t n, uint32_t p, int32_t w, int32_t s) { (void)j; (void)n; (void)p; (void)w; (void)s; return 0; }
void bf_preview_done(const uint32_t *j, size_t n, const uint8_t *p, size_t m) { (void)j; (void)n; (void)p; (void)m; }
void bf_preview_failed(const uint32_t *j, size_t n, const uint8_t *t, size_t m) { (void)j; (void)n; (void)t; (void)m; }
void bf_preview_say(const uint8_t *t, size_t n) { (void)t; (void)n; }
void bf_preview_sound(const float *s, size_t n, uint32_t r) { (void)s; (void)n; (void)r; }
void bf_preview_no_sound(const uint8_t *t, size_t n) { (void)t; (void)n; }
void bf_preview_tracks(const uint8_t *t, size_t n, const uint8_t *w, size_t m) { (void)t; (void)n; (void)w; (void)m; }
size_t bf_preview_comment(uint32_t i, uint8_t *t, size_t n) { (void)i; (void)t; (void)n; return 0; }
void bf_preview_told(uint32_t i, const uint8_t *t, size_t n) { (void)i; (void)t; (void)n; }
int32_t bf_preview_terminal(void) { return 0; }
#else

#define _USE_MATH_DEFINES
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <windows.h>
#include <windowsx.h>
#include <mmsystem.h>
#include <dwmapi.h>
#include "line.h"
#pragma comment(lib, "user32")
#pragma comment(lib, "gdi32")
#pragma comment(lib, "dwmapi")
#pragma comment(lib, "winmm")
#pragma comment(linker, "/defaultlib:preview/icon.res")  // the program's icon, made by tools/icon.py

enum { PAUSED = 1, ONCE = 2, MUTED = 4, NO_FOCUS = 8 };                    // flags of bf_preview_open
enum { EMPTY, DRAWING, READY, FAILED };
// What the mouse can be on: buttons, the edge that sizes the time line, the bar's own small one, and the large one.
enum { B_PLAY, B_LOOP, B_SOUND, B_ZOOM, B_FULL, B_COPY, B_LINE, B_EDGE, B_RAIL, B_TIME, B_COUNT, B_NONE = -1 };
enum { MAX_SLOTS = 600, STORE_BYTES = 320 << 20, MAX_WORKERS = 8 };
enum { BELIEVE_AFTER = 150, TELL_WITHIN = 15000, SOUND_LOST = 2000 };  // milliseconds

typedef struct { int state; uint32_t epoch, frame; int w, h; LONGLONG began; size_t cap; uint32_t *px; wchar_t *problem; } Slot;
typedef struct { float *data; size_t frames; uint32_t rate; } Sound;

static CRITICAL_SECTION lock;       // guards everything below up to the window's own state
static CONDITION_VARIABLE work;
static HANDLE wake, reload, tune, folder = INVALID_HANDLE_VALUE, thread, ended;  // tune: the sound has something to do
static Slot slots[MAX_SLOTS];
static Mark marks[MAX_MARKS];
static char *names_told;            // the scenes of `marks`, as Blood told them
static int mark_count, closing, workers;
static uint32_t width, height, fps, frames, film, epoch;  // film counts loaded scenes; epoch also counts size changes
// The exact rate as `rate_frames` in `rate_per` seconds: 30000 in 1001 where `fps` is 30.
static uint32_t rate_frames, rate_per = 1;
static double exact(void) { return (double)rate_frames / rate_per; }
static int draw_w, draw_h, shown = -1;
static double draw_seconds[2];      // how long a frame takes to draw, smoothed: on the processor, and on the card
static double pixel_seconds;        // how long the processor works on the pixels of a frame of this film, smoothed. 0: not known yet
static int seats[MAX_WORKERS];      // of each worker: 1 has a place on the card, 0 has none, -1 found no room there
static int playing, looping, muted, dragging, want_still;    // dragging: through the film, on B_RAIL or B_TIME
static int holding;                 // the first picture is not there yet, so the clock waits: picture and sound start together
static double at_frame;             // the frame at `at_time`, or the frame paused on
static LONGLONG at_time, ticks;
static wchar_t *problem, *no_sound, toast[300], title[260];
static ULONGLONG toast_until;
static Sound sound;

static int dirty = 1;               // something visible changed

static HWND window;
static HDC back;
static HBITMAP back_map;
static uint32_t *bits;
static int cw, ch, dpi = 96, full, help, hover = B_NONE, panning, sizing, tracking;
static double zoom, pan_x, pan_y;   // zoom 0 fits the window, otherwise screen pixels per scene pixel
static POINT press, pan_from;
static RECT hot[B_COUNT];
static HFONT f_text, f_strong, f_code, f_icon;
static ULONGLONG moved, resized;
static WINDOWPLACEMENT before_full = {sizeof before_full};

static int px(double v) { return (int)floor(v * dpi / 96 + 0.5); }
static LONGLONG now(void) { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart; }
static uint32_t whole(double f) { return f < 0 ? 0 : f >= frames ? (frames ? frames - 1 : 0) : (uint32_t)f; }
static void poke(void) { SetEvent(wake); }

static wchar_t *wide(const uint8_t *s, size_t n) {
    int len = n ? MultiByteToWideChar(CP_UTF8, 0, (const char *)s, (int)n, NULL, 0) : 0;
    wchar_t *w = calloc((size_t)len + 1, sizeof *w);
    if (w && len) MultiByteToWideChar(CP_UTF8, 0, (const char *)s, (int)n, w, len);
    return w;
}

// ---- The clock. Playback follows real time; frames that are not ready in time are skipped.

static double position(void) {
    if (!playing || !frames || holding) return at_frame;
    double f = at_frame + (double)(now() - at_time) / (double)ticks * exact();
    if (f < frames) return f;
    return looping ? fmod(f, frames) : frames;
}
static void go_to(double f) {
    at_frame = f < 0 ? 0 : f > frames - 1.0 ? (frames ? frames - 1 : 0) : f;
    at_time = now();
    WakeAllConditionVariable(&work);
}
static void set_playing(int on) {
    double f = position();
    playing = 0;
    go_to(on && f >= frames - 1.0 && !looping ? 0 : on ? f : floor(f));
    playing = on;
    SetEvent(tune);
    WakeAllConditionVariable(&work);
}

// ---- The frame store: recently drawn pictures, and what to draw next. Call with the lock held.

static int find(uint32_t f) {
    for (int i = 0; i < MAX_SLOTS; i++) if (slots[i].state != EMPTY && slots[i].epoch == epoch && slots[i].frame == f) return i;
    return -1;
}
static int room(void) {
    size_t one = (size_t)draw_w * (size_t)draw_h * 4;
    size_t n = one ? STORE_BYTES / one : 1;
    return n < 6 + (size_t)workers ? 6 + workers : n > MAX_SLOTS ? MAX_SLOTS : (int)n;
}
// How soon frame `f` is needed while `from` is on screen: small is soon.
static uint32_t distance(uint32_t f, uint32_t from) {
    if (playing) return f >= from ? f - from : looping ? f + frames - from : frames + (from - f);
    return f >= from ? f - from : 3 * (from - f);
}
static int slot_for(uint32_t f, uint32_t from) {
    int n = room(), best = -1;
    uint32_t far_off = distance(f, from);
    for (int i = 0; i < n; i++) {
        Slot *s = &slots[i];
        if (s->state == DRAWING || i == shown) continue;
        if (s->state == EMPTY || s->epoch != epoch) return i;
        uint32_t d = distance(s->frame, from);
        if (d > far_off) { far_off = d; best = i; }
    }
    return best;
}
// How many workers have a place on the card.
static int on_card(void) { int n = 0; for (int i = 0; i < MAX_WORKERS; i++) n += seats[i] > 0; return n; }
// Whether there is no card, or no room on it.
static int no_card(void) { int lost = 0; for (int i = 0; i < MAX_WORKERS; i++) lost += seats[i] < 0; return lost && !on_card(); }
// Whether the processor works on a frame for longer than it is on screen. Then the card draws, if there is one.
static int heavy(void) { return pixel_seconds * fps > 1 && !no_card(); }
// Whether the pictures that are ready will not last for half a second.
static int behind(void) {
    uint32_t f = whole(position());
    for (uint32_t i = 1; playing && i <= fps / 2 && i < frames; i++) { int n = find((f + i) % frames); if (n < 0 || slots[n].state == DRAWING) return 1; }
    return 0;
}
// Whether worker `n` should draw now. Two are enough until the first picture of a film tells how much work it is, and on the card as
// well: the others only join them there when they are behind.
static int needed(int n) {
    if (no_card()) return 1;
    return heavy() ? seats[n] >= 0 && (n < 2 || behind()) : n < 2 || pixel_seconds > 0;
}
static int choose(uint32_t *f, int card) {
    if (!frames || draw_w < 1 || draw_h < 1) return -1;
    double p = position();
    // While playing, a picture asked for now is ready `draw_seconds` later, so aim there.
    uint32_t cur = whole(p), from = playing && !holding ? cur + (uint32_t)ceil(draw_seconds[card] * fps) : cur;
    if (from >= frames) from = looping ? from % frames : frames - 1;
    uint32_t ahead = dragging ? 1 : playing ? fps * 3 / 2 + 1 : 16;
    uint32_t most = (uint32_t)(room() - workers - 1);
    if (ahead > most) ahead = most;
    if (ahead > frames) ahead = frames;
    // When the workers cannot draw every frame in time they take every `gap`-th first, so the picture moves evenly.
    uint32_t gap = playing ? (uint32_t)ceil((heavy() ? draw_seconds[1] / max(on_card(), 1) : draw_seconds[0] / workers) * fps) : 1;
    if (gap < 1) gap = 1;
    for (int pass = gap > 1 ? 0 : 1; pass < 2; pass++) {
        uint32_t by = pass ? 1 : gap;
        for (uint32_t i = pass ? 0 : (gap - from % gap) % gap; i < ahead; i += by) {
            uint32_t g = from + i;
            if (g >= frames) { if (!looping || !playing) break; g -= frames; }
            // What is on its way to be shown is kept, so the way there is measured from now.
            if (find(g) < 0) { *f = g; return slot_for(g, cur); }
        }
    }
    for (uint32_t i = 1; !playing && !dragging && i <= 4 && i <= from; i++)
        if (find(from - i) < 0) { *f = from - i; return slot_for(from - i, from); }
    return -1;
}

// Says in a job where to draw it. The first pictures of a film may not take long, before it is known how much work it is.
static void place_of(uint32_t *job) {
    job[6] = (uint32_t)heavy();
    job[7] = pixel_seconds > 0 || no_card() ? 0 : 2000 / max(fps, 1u);
}
static void hand_out(int i, uint32_t f, uint32_t *job) {
    Slot *s = &slots[i];
    s->state = DRAWING; s->epoch = epoch; s->frame = f; s->w = draw_w; s->h = draw_h; s->began = now();
    uint32_t j[JOB] = {1, film, f, (uint32_t)draw_w, (uint32_t)draw_h, (uint32_t)i};
    memcpy(job, j, sizeof j);
    place_of(job);
}
// A job is {kind, film, frame, width, height, slot, card, pixels}: kind 1 draws for the window, kind 2 saves a still, kind 3 tells a
// comment, with its number for the slot, and kind 4 draws a small picture for the time line. `card` asks to draw 1 and 4 on the card, and
// `pixels` is how many milliseconds the processor may try it before, 0 for no limit. Afterwards they say whether the card drew it, and
// how many milliseconds the processor takes for the pixels, 0 when it did not try.
// Returns 0 when the window has closed, 1 with a job, and 2 after `patience` milliseconds without work. The worker tells its number and
// its place in `seats`.
int32_t bf_preview_next(uint32_t *job, size_t n, uint32_t patience, int32_t worker, int32_t seat) {
    if (n < JOB || worker < 0 || worker >= MAX_WORKERS) return 0;
    ULONGLONG began = GetTickCount64();
    EnterCriticalSection(&lock);
    seats[worker] = seat;
    for (;;) {
        uint32_t f = 0;
        int i;
        // Also when the window has closed: what was sent is told.
        if ((i = notes_next())) {
            uint32_t j[JOB] = {3, film, 0, width, height, (uint32_t)i};
            memcpy(job, j, sizeof j);
            break;
        }
        if (closing) { LeaveCriticalSection(&lock); return 0; }
        if (want_still && frames) {
            want_still = 0;
            uint32_t j[JOB] = {2, film, whole(position()), width, height};
            memcpy(job, j, sizeof j);
            break;
        }
        int draws = needed(worker);
        // Where the mouse points comes before frames that somebody may look at next.
        if (draws && !playing && find(whole(position())) >= 0 && line_next(job, 1)) { place_of(job); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_NORMAL); break; }
        if (draws && (i = choose(&f, heavy())) >= 0) {
            hand_out(i, f, job);
            // Drawing ahead while paused can wait for other programs; a frame somebody is waiting for cannot.
            SetThreadPriority(GetCurrentThread(), f == whole(position()) ? THREAD_PRIORITY_ABOVE_NORMAL : playing ? THREAD_PRIORITY_NORMAL : THREAD_PRIORITY_BELOW_NORMAL);
            break;
        }
        if (draws && line_next(job, 0)) { place_of(job); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); break; }
        ULONGLONG idle = GetTickCount64() - began;
        if (idle >= patience && patience != INFINITE) { LeaveCriticalSection(&lock); return 2; }
        SleepConditionVariableCS(&work, &lock, playing ? 5 : patience == INFINITE ? INFINITE : (DWORD)(patience - idle));
    }
    LeaveCriticalSection(&lock);
    return 1;
}

// Premultiplied RGBA as the window shows it. See-through parts are laid over a checkerboard.
static void as_shown(const uint8_t *pixels, uint32_t *to, size_t w, size_t h, size_t square) {
    for (size_t y = 0; y < h; y++) {
        const uint32_t *in = (const uint32_t *)(const void *)(pixels + y * w * 4);
        uint32_t *out = to + y * w;
        for (size_t x = 0; x < w; x++) {
            uint32_t p = in[x], a = p >> 24;
            uint32_t c = (p & 0xff00ff00u) | (p & 255) << 16 | (p >> 16 & 255);
            if (a < 255) c += ((x / square + y / square) & 1 ? 0x2a : 0x20) * (255 - a) / 255 * 0x010101u;
            out[x] = c;
        }
    }
}
// A smaller copy: every pixel is the mean of those it stands for.
static uint32_t *smaller(const uint32_t *in, int w, int h, int to_w, int to_h) {
    uint32_t *out = malloc((size_t)to_w * (size_t)to_h * 4);
    for (int y = 0; out && y < to_h; y++) {
        int y0 = (int)((int64_t)y * h / to_h), y1 = max(y0 + 1, (int)((int64_t)(y + 1) * h / to_h));
        for (int x = 0; x < to_w; x++) {
            int x0 = (int)((int64_t)x * w / to_w), x1 = max(x0 + 1, (int)((int64_t)(x + 1) * w / to_w));
            uint32_t r = 0, g = 0, b = 0, n = (uint32_t)((x1 - x0) * (y1 - y0));
            for (int j = y0; j < y1; j++) for (int i = x0; i < x1; i++) { uint32_t p = in[(size_t)j * w + i]; r += p >> 16 & 255; g += p >> 8 & 255; b += p & 255; }
            out[(size_t)y * to_w + x] = (r / n) << 16 | (g / n) << 8 | b / n;
        }
    }
    return out;
}
// `pixels` are premultiplied RGBA.
void bf_preview_done(const uint32_t *job, size_t n, const uint8_t *pixels, size_t bytes) {
    if (n < JOB) return;
    size_t w = job[3], h = job[4], count = w * h;
    if (job[0] == 4) {
        uint32_t *thumb = bytes >= count * 4 ? malloc(count * 4) : NULL;
        if (thumb) as_shown(pixels, thumb, w, h, 4);
        EnterCriticalSection(&lock);
        line_done(job, thumb);
        LeaveCriticalSection(&lock);
        return;
    }
    if (job[5] >= MAX_SLOTS) return;
    Slot *s = &slots[job[5]];
    // Nobody else touches a slot while its state is DRAWING.
    if (s->cap < count) { free(s->px); s->px = malloc(count * 4); s->cap = s->px ? count : 0; }
    int ok = s->px && bytes >= count * 4, small_w = 0, small_h = 0;
    if (ok) as_shown(pixels, s->px, w, h, 12);
    // Frames that are drawn anyway give their small pictures for nothing.
    EnterCriticalSection(&lock);
    int both = ok && line_wants(job[1], job[2], &small_w, &small_h);
    LeaveCriticalSection(&lock);
    uint32_t *thumb = both ? smaller(s->px, (int)w, (int)h, small_w, small_h) : NULL;
    EnterCriticalSection(&lock);
    if (thumb) line_keep(job[1], job[2], thumb, small_w, small_h);
    s->state = ok ? READY : EMPTY;
    // A frame that takes much longer than the ones before says little about the next ones.
    double *took = &draw_seconds[job[6] != 0], pixels_took = job[7] / 1000.0;
    *took += (fmin((double)(now() - s->began) / (double)ticks, *took * 3) - *took) * 0.2;
    if (job[7] && job[1] == film) pixel_seconds += (pixels_took - pixel_seconds) * (pixel_seconds > 0 ? 0.3 : 1);
    LeaveCriticalSection(&lock);
    WakeAllConditionVariable(&work);
    poke();
}
// The drawing of this frame ended in an error.
void bf_preview_failed(const uint32_t *job, size_t n, const uint8_t *text, size_t len) {
    if (n < JOB) return;
    if (job[0] == 4) { EnterCriticalSection(&lock); line_done(job, NULL); LeaveCriticalSection(&lock); return; }
    if (job[5] >= MAX_SLOTS) return;
    Slot *s = &slots[job[5]];
    wchar_t *w = wide(text, len);
    EnterCriticalSection(&lock);
    free(s->problem);
    s->problem = w;
    s->state = FAILED;
    s->began = now();
    dirty = 1;
    LeaveCriticalSection(&lock);
    WakeAllConditionVariable(&work);
    poke();
}

// ---- What Blood tells the window

static int fit_drawing(void);
// `v` is {width, height, frames in `per` seconds, frames, frame to start at or UINT32_MAX, `per`}; `names` has one "from to name" line per scene.
// Returns 1 when `job` is the frame on screen, for the caller to draw at once: it has the scene open already.
int32_t bf_preview_scene(const uint32_t *v, size_t n, const uint8_t *names, size_t len, uint32_t *job, size_t jobs) {
    if (n < 6 || jobs < JOB) return 0;
    wchar_t *all = wide(names, len), *line = all;
    char *copy = calloc(len + 1, 1);
    if (copy) memcpy(copy, names, len);
    EnterCriticalSection(&lock);
    free(names_told);
    names_told = copy;
    double seconds = fps ? position() / exact() : -1;
    int other = rate_frames != v[2] || rate_per != v[5];
    if (fps && !other) at_frame = position();
    width = v[0]; height = v[1]; frames = v[3];
    rate_frames = v[2]; rate_per = max(v[5], 1u); fps = (rate_frames + rate_per / 2) / rate_per;
    if (seconds >= 0 && other) at_frame = seconds * exact();
    if (v[4] != UINT32_MAX) at_frame = v[4];
    if (at_frame > frames - 1.0) at_frame = playing || !frames ? 0 : frames - 1;
    at_time = now();
    // The processor begins, whatever the frame rate.
    if (!film) { holding = 1; draw_seconds[0] = draw_seconds[1] = 0.5 / max(fps, 1u); }
    film++; epoch++;
    pixel_seconds = 0;
    // The card may have room again.
    for (int i = 0; i < MAX_WORKERS; i++) seats[i] = max(seats[i], 0);
    free(problem);
    problem = NULL;
    dirty = 1;
    mark_count = 0;
    while (line && *line && mark_count < MAX_MARKS) {
        wchar_t *end = wcschr(line, L'\n'), *s = line;
        if (end) *end = 0;
        Mark *m = &marks[mark_count];
        m->from = wcstoul(s, &s, 10);
        m->to = wcstoul(s, &s, 10);
        wcsncpy_s(m->name, 64, *s ? s + 1 : s, _TRUNCATE);
        if (m->to > m->from) mark_count++;
        line = end ? end + 1 : NULL;
    }
    line_film(film, frames, marks, mark_count);
    // Before the window has a size there is nothing to draw for; it fits the picture when it gets one.
    if (cw) fit_drawing(); else resized = 1;
    uint32_t f = whole(position());
    int slot = frames && draw_w > 0 && draw_h > 0 ? slot_for(f, f) : -1;
    if (slot >= 0) hand_out(slot, f, job);
    LeaveCriticalSection(&lock);
    free(all);
    WakeAllConditionVariable(&work);
    poke();
    return slot >= 0;
}
// The scene cannot be loaded. First line: what is wrong. Second: where. Then source lines, the wrong one starting with '>'.
void bf_preview_problem(const uint8_t *text, size_t n) {
    wchar_t *w = wide(text, n);
    EnterCriticalSection(&lock);
    free(problem);
    problem = w;
    dirty = 1;
    LeaveCriticalSection(&lock);
    poke();
}
void bf_preview_say(const uint8_t *text, size_t n) {
    wchar_t *w = wide(text, n);
    EnterCriticalSection(&lock);
    if (w) wcsncpy_s(toast, 300, w, _TRUNCATE);
    toast_until = GetTickCount64() + 2500;
    dirty = 1;
    LeaveCriticalSection(&lock);
    free(w);
    poke();
}
// Changes in this folder, or deeper, end bf_preview_wait early.
void bf_preview_folder(const uint8_t *path, size_t n) {
    wchar_t *w = wide(path, n);
    // This worker sleeps until a file changes, and then somebody is waiting.
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    if (w) folder = FindFirstChangeNotificationW(*w ? w : L".", TRUE, FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME | FILE_NOTIFY_CHANGE_SIZE | FILE_NOTIFY_CHANGE_LAST_WRITE);
    free(w);
}
// Waits up to `ms`, or until something changed. Returns 0 once the window has closed, 2 when the user asked for a
// reload, otherwise 1. A save makes several changes, which are told as they come. A program that goes on writing in the folder is
// told of only every `calm` milliseconds, because the caller looks at all files each time.
int32_t bf_preview_wait(uint32_t ms, uint32_t calm) {
    enum { AT_ONCE = 8 };
    static int left = AT_ONCE;
    static ULONGLONG since;
    HANDLE all[] = {ended, reload, folder};
    DWORD r = WaitForMultipleObjects(folder == INVALID_HANDLE_VALUE ? 2 : 3, all, FALSE, ms);
    if (r == WAIT_OBJECT_0 + 2) {
        ULONGLONG t = GetTickCount64(), rested = (t - since) / max(calm, 1u);
        left = (int)min(AT_ONCE, left + rested);
        if (rested) since = t;
        if (left > 0) left--; else { r = WaitForMultipleObjects(2, all, FALSE, calm); since = GetTickCount64(); }
        // Asked for before the caller looks, so that nothing is missed in between.
        if (!FindNextChangeNotification(folder)) { FindCloseChangeNotification(folder); folder = INVALID_HANDLE_VALUE; }
    } else if (r == WAIT_FAILED) Sleep(ms);
    return r == WAIT_OBJECT_0 ? 0 : r == WAIT_OBJECT_0 + 1 ? 2 : 1;
}

// ---- Sound. The whole mix is handed over once; the player copies from wherever the clock is.

static DWORD WINAPI play_sound(void *arg) {
    (void)arg;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    enum { BUFFERS = 4, STEP = 960 };
    static float data[BUFFERS][STEP * 2];
    WAVEHDR head[BUFFERS] = {0};
    HWAVEOUT out = NULL;
    HANDLE free_one = CreateEventW(NULL, FALSE, FALSE, NULL);
    uint32_t rate = 0;
    double next = -1;
    int fed = 0, lost = 0;           // lost: the device takes nothing any more, such as headphones that were pulled out
    ULONGLONG taken = 0;             // when it last did
    HANDLE quiet[] = {ended, tune};
    while (WaitForSingleObject(ended, 0) != WAIT_OBJECT_0) {
        EnterCriticalSection(&lock);
        uint32_t want = sound.frames && playing && !holding && !muted ? sound.rate : 0;
        LeaveCriticalSection(&lock);
        if (out && (want != rate || lost)) { waveOutReset(out); for (int i = 0; i < BUFFERS; i++) waveOutUnprepareHeader(out, &head[i], sizeof *head); waveOutClose(out); out = NULL; }
        if (!want) { rate = 0; WaitForMultipleObjects(2, quiet, FALSE, INFINITE); continue; }
        // There may be another device by then.
        if (lost) { lost = 0; WaitForMultipleObjects(2, quiet, FALSE, 1000); continue; }
        if (!out) {
            WAVEFORMATEX f = {3, 2, want, want * 8, 8, 32, 0};  // 3: floating point samples
            memset(head, 0, sizeof head);
            rate = want; next = -1; fed = 0;
            taken = GetTickCount64();
            if (waveOutOpen(&out, WAVE_MAPPER, &f, (DWORD_PTR)free_one, 0, CALLBACK_EVENT)) { out = NULL; lost = 1; continue; }
        }
        int queued = 0;
        for (int i = 0; i < BUFFERS; i++) queued += (head[i].dwFlags & WHDR_INQUEUE) != 0;
        WAVEHDR *h = &head[fed % BUFFERS];
        if (h->dwFlags & WHDR_INQUEUE) { WaitForSingleObject(free_one, 50); lost = GetTickCount64() - taken > SOUND_LOST; continue; }
        EnterCriticalSection(&lock);
        // What is written now is heard after the buffers already waiting.
        double due = (fps ? position() / exact() : 0) * rate + queued * STEP;
        size_t end = fps ? (size_t)(frames / exact() * rate) : 0;
        double off = next - due;
        if (looping && end) off -= end * floor(off / end + 0.5);  // the clock may already be in the next round
        if (next < 0 || fabs(off) > rate * 0.06) next = floor(due);
        for (size_t i = 0; i < STEP; i++) {
            size_t p = (size_t)next + i;
            if (looping && end && p >= end) p %= end;
            for (int c = 0; c < 2; c++) data[fed % BUFFERS][i * 2 + c] = p < sound.frames ? sound.data[p * 2 + c] : 0;
        }
        LeaveCriticalSection(&lock);
        next += STEP;
        if (looping && end && next >= end) next -= end;
        if (h->dwFlags & WHDR_PREPARED) waveOutUnprepareHeader(out, h, sizeof *h);
        *h = (WAVEHDR){.lpData = (LPSTR)data[fed % BUFFERS], .dwBufferLength = sizeof *data};
        lost = waveOutPrepareHeader(out, h, sizeof *h) || waveOutWrite(out, h, sizeof *h);
        taken = GetTickCount64();
        fed++;
    }
    if (out) { waveOutReset(out); waveOutClose(out); }
    CloseHandle(free_one);
    return 0;
}
// The film's whole sound as interleaved stereo; empty for none. May be called again after a change.
void bf_preview_sound(const float *samples, size_t n, uint32_t rate) {
    float *copy = n ? malloc(n * sizeof *copy) : NULL;
    if (copy) memcpy(copy, samples, n * sizeof *copy);
    EnterCriticalSection(&lock);
    free(sound.data);
    sound = (Sound){copy, copy ? n / 2 : 0, rate};
    free(no_sound);
    no_sound = NULL;
    dirty = 1;
    LeaveCriticalSection(&lock);
    SetEvent(tune);
    poke();
}
// The sound could not be made. The film plays on without it, and the sound button says why.
void bf_preview_no_sound(const uint8_t *text, size_t n) {
    bf_preview_sound(NULL, 0, 0);
    wchar_t *w = wide(text, n);
    EnterCriticalSection(&lock);
    no_sound = w;
    LeaveCriticalSection(&lock);
    bf_preview_say(text, n);
}

// ---- Painting

// A box with round corners and smooth edges.
static void box(double x, double y, double w, double h, double r, uint32_t c, double alpha) {
    int x0 = (int)floor(x), y0 = (int)floor(y), x1 = (int)ceil(x + w), y1 = (int)ceil(y + h);
    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;
    GdiFlush();
    for (int j = y0 < 0 ? 0 : y0; j < y1 && j < ch; j++)
        for (int i = x0 < 0 ? 0 : x0; i < x1 && i < cw; i++) {
            double dx = fabs(i + 0.5 - x - w / 2) - w / 2 + r, dy = fabs(j + 0.5 - y - h / 2) - h / 2 + r;
            double d = hypot(dx > 0 ? dx : 0, dy > 0 ? dy : 0) + fmin(fmax(dx, dy), 0) - r;
            double a = fmin(fmax(0.5 - d, 0), 1) * alpha;
            if (a > 0) bits[(size_t)j * cw + i] = over(bits[(size_t)j * cw + i], c, (int)(a * 256));
        }
}
static int say(HFONT f, uint32_t c, const wchar_t *s, RECT r, UINT how) {
    SelectObject(back, f);
    SetTextColor(back, RGB(c >> 16, c >> 8 & 255, c & 255));
    return DrawTextW(back, s, -1, &r, how | DT_NOPREFIX);
}
static int text_width(HFONT f, const wchar_t *s) {
    SIZE z;
    SelectObject(back, f);
    return GetTextExtentPoint32W(back, s, (int)wcslen(s), &z) ? z.cx : 0;
}
static HFONT font(const wchar_t *face, double size, int weight, int quality) {
    return CreateFontW(-px(size), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, quality, 0, face);
}
static void make_fonts(void) {
    HFONT old[] = {f_text, f_strong, f_code, f_icon};
    for (int i = 0; i < 4; i++) if (old[i]) DeleteObject(old[i]);
    f_text = font(L"Segoe UI", 13, 400, CLEARTYPE_QUALITY);
    f_strong = font(L"Segoe UI", 16, 600, CLEARTYPE_QUALITY);
    f_code = font(L"Consolas", 14, 400, CLEARTYPE_QUALITY);
    f_icon = font(L"Segoe MDL2 Assets", 16, 400, ANTIALIASED_QUALITY);
    line_fonts(dpi);
    notes_fonts();
}
static int bar_height(void) { return px(48); }
static int bar_shown(void) { return !full || dragging || GetTickCount64() - moved < 2000; }
// From the bottom: the time line, which a full screen does not have, the bar, and the picture.
static int line_shown(void) { return full ? 0 : line_high(ch, dpi, height > width); }
static int bar_top(void) { return ch - line_shown() - bar_height(); }
static RECT stage(void) { RECT r = {0, 0, cw, full ? ch : bar_top()}; return r; }
static double scale_now(void) {
    RECT s = stage();
    if (!width || !height) return 1;
    return zoom > 0 ? zoom : fmin((double)s.right / width, (double)s.bottom / height);
}
static RECT picture(void) {
    RECT s = stage();
    double k = scale_now();
    int w = (int)fmax(floor(width * k + 0.5), 1), h = (int)fmax(floor(height * k + 0.5), 1);
    double mx = fmax((w - s.right) / 2.0, 0), my = fmax((h - s.bottom) / 2.0, 0);
    pan_x = fmin(fmax(pan_x, -mx), mx);
    pan_y = fmin(fmax(pan_y, -my), my);
    int x = (int)floor((s.right - w) / 2.0 + pan_x), y = (int)floor((s.bottom - h) / 2.0 + pan_y);
    RECT r = {x, y, x + w, y + h};
    return r;
}
// Pictures are drawn at the size they are shown, so they stay sharp, but never larger than both the window and the scene.
static int fit_drawing(void) {
    RECT p = picture(), s = stage();
    int w = p.right - p.left, h = p.bottom - p.top;
    if ((w > s.right || h > s.bottom) && ((uint32_t)w > width || (uint32_t)h > height)) { w = (int)width; h = (int)height; }
    if (w == draw_w && h == draw_h) return 0;
    draw_w = w; draw_h = h;
    epoch++;
    int n = room();
    for (int i = n; i < MAX_SLOTS; i++) if (slots[i].state != DRAWING && i != shown) { free(slots[i].px); slots[i].px = NULL; slots[i].cap = 0; slots[i].state = EMPTY; }
    WakeAllConditionVariable(&work);
    return 1;
}

static void paint_picture(void) {
    RECT r = picture(), s = stage();
    Slot *f = &slots[shown];
    int w = r.right - r.left, h = r.bottom - r.top;
    if (f->w == w && f->h == h) {
        int x0 = r.left < 0 ? 0 : r.left, x1 = r.right > s.right ? s.right : r.right;
        for (int y = r.top < 0 ? 0 : r.top; y < r.bottom && y < s.bottom && x1 > x0; y++)
            memcpy(bits + (size_t)y * cw + x0, f->px + (size_t)(y - r.top) * w + (x0 - r.left), (size_t)(x1 - x0) * 4);
        return;
    }
    BITMAPINFO b = {{sizeof b.bmiHeader, f->w, -f->h, 1, 32}};
    SetStretchBltMode(back, w >= f->w * 2 ? COLORONCOLOR : HALFTONE);
    SetBrushOrgEx(back, 0, 0, NULL);
    IntersectClipRect(back, 0, 0, s.right, s.bottom);
    StretchDIBits(back, r.left, r.top, w, h, 0, 0, f->w, f->h, f->px, &b, DIB_RGB_COLORS, SRCCOPY);
    SelectClipRgn(back, NULL);
    GdiFlush();
}

// `text` is laid out as described at bf_preview_problem.
static void paint_problem(const wchar_t *text) {
    RECT s = stage();
    GdiFlush();
    for (int i = 0, n = s.bottom * cw; i < n; i++) bits[i] = over(bits[i], GROUND, 150);
    wchar_t *copy = _wcsdup(text), *lines[12] = {0};
    int count = 0;
    for (wchar_t *p = copy; p && *p && count < 12; count++) {
        lines[count] = p;
        if ((p = wcschr(p, L'\n'))) *p++ = 0;
    }
    if (!count) { free(copy); return; }
    int pad = px(20), wide_ = s.right - px(48), row = px(22);
    if (wide_ > px(860)) wide_ = px(860);
    RECT m = {0, 0, wide_ - pad * 2, 0};
    SelectObject(back, f_strong);
    DrawTextW(back, lines[0], -1, &m, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
    int most = s.bottom - px(48) - pad * 2 - row * count;
    if (m.bottom > most) m.bottom = most > row ? most : row;
    int tall = pad * 2 + m.bottom + (count > 1 ? px(4) + row : 0) + (count > 2 ? px(12) + row * (count - 2) : 0);
    int x = px(24), y = s.bottom - px(24) - tall;
    box(x, y, wide_, tall, px(8), 0x1a1213, 0.97);
    box(x, y + px(14), px(3), tall - px(28), px(1.5), RED, 1);
    x += pad; y += pad;
    RECT t = {x, y, x + wide_ - pad * 2, y + m.bottom};
    say(f_strong, TEXT, lines[0], t, DT_WORDBREAK | DT_END_ELLIPSIS);
    y += m.bottom + px(4);
    if (count > 1) { RECT l = {x, y, t.right, y + row}; say(f_text, LIGHT_RED, lines[1], l, DT_SINGLELINE | DT_VCENTER | DT_PATH_ELLIPSIS); y += row + px(12); }
    for (int i = 2; i < count; i++, y += row) {
        int wrong = lines[i][0] == L'>';
        if (wrong) box(x - px(8), y, wide_ - pad * 2 + px(16), row, px(4), RED, 0.22);
        RECT l = {x, y, t.right, y + row};
        if (lines[i][0]) say(f_code, wrong ? TEXT : QUIET, lines[i] + 1, l, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_EXPANDTABS);
    }
    free(copy);
}

static void paint_help(void) {
    static const wchar_t *rows[][2] = {
        {L"Space", L"play or pause"}, {L"Left, Right", L"one frame, or one second with Shift"}, {L"Up, Down", L"next or previous scene"},
        {L"Home, End", L"first or last frame"}, {L"0 to 9", L"that tenth of the film"}, {L"L", L"loop on or off"}, {L"M", L"sound on or off"}, {L"F", L"full screen"},
        {L"T", L"time line; pull at its upper edge to size it"}, {L"Z, Shift+Z, A", L"time line closer, farther, all; or Ctrl+wheel"},
        {L"Wheel, + and -", L"zoom the picture; drag to move"}, {L"Ctrl+0, Ctrl+1", L"fit the window, or actual size"}, {L"S", L"save this frame as a PNG"}, {L"R", L"load the scene again"},
        {L"Right click", L"write a comment there"}, {L"Right drag", L"draw first, or a box with Shift"}, {L"Ctrl+Shift+C", L"copy all comments"}};
    // The rows move closer together in a low window.
    int n = (int)(sizeof rows / sizeof *rows), row = max(px(17), min(px(26), (ch - px(60)) / n)), w = px(460), h = row * n + px(40);
    int x = (cw - w) / 2, y = max((ch - h) / 2, 0);
    box(x, y, w, h, px(10), 0x171717, 0.97);
    for (int i = 0; i < n; i++) {
        RECT a = {x + px(24), y + px(20) + row * i, x + px(150), y + px(20) + row * (i + 1)}, b = {a.right, a.top, x + w - px(16), a.bottom};
        say(f_text, TEXT, rows[i][0], a, DT_SINGLELINE | DT_VCENTER);
        say(f_text, QUIET, rows[i][1], b, DT_SINGLELINE | DT_VCENTER);
    }
}

static void clock_text(wchar_t *out, double seconds) {
    int cs = (int)(seconds * 100 + 1e-6);
    swprintf(out, 32, L"%d:%02d.%02d", cs / 6000, cs / 100 % 60, cs % 100);
}
static RECT button(int id, int x, int w, const wchar_t *label, HFONT f, uint32_t c) {
    int top = bar_top();
    RECT r = {x, top + px(8), x + w, top + bar_height() - px(8)};
    if (hover == id) box(r.left, r.top, w, r.bottom - r.top, px(6), 0xffffff, 0.08);
    say(f, c, label, r, DT_SINGLELINE | DT_CENTER | DT_VCENTER);
    return hot[id] = r;
}
static void paint_bar(double p) {
    int top = bar_top(), end = top + bar_height(), one = px(36), line = line_shown();
    uint32_t f = whole(p);
    box(0, top, cw, bar_height(), 0, BAR, 1);
    box(0, top, cw, 1, 0, line && (hover == B_EDGE || sizing) ? LIGHT_RED : EDGE, 1);
    memset(hot, 0, sizeof hot);
    if (line) {
        hot[B_EDGE] = (RECT){0, top - px(4), cw, top + px(4)};
        hot[B_TIME] = (RECT){0, end, cw, ch};
    }
    int x = px(8);
    button(B_PLAY, x, one, playing ? L"\xE769" : L"\xE768", f_icon, TEXT);
    x += one + px(8);

    wchar_t a[32], b[32], s[80];
    clock_text(a, fps ? f / exact() : 0);
    clock_text(b, fps ? frames / exact() : 0);
    swprintf(s, 80, L"%ls / %ls", b, b);
    int room_ = text_width(f_text, s);
    RECT r = {x, top, x + room_, end};
    say(f_text, TEXT, a, r, DT_SINGLELINE | DT_VCENTER);
    r.left += text_width(f_text, a);
    swprintf(s, 80, L" / %ls", b);
    say(f_text, QUIET, s, r, DT_SINGLELINE | DT_VCENTER);
    x += room_ + px(16);

    // From the right edge inwards; a narrow window drops the least needed parts.
    int right = cw - px(8);
    button(B_FULL, right -= one, one, full ? L"\xE73F" : L"\xE740", f_icon, QUIET);
    double k = scale_now();
    if (zoom > 0) swprintf(s, 80, L"%d%%", (int)(k * 100 + 0.5)); else wcscpy_s(s, 80, L"Fit");
    if (cw > px(480)) button(B_ZOOM, right -= px(52), px(52), s, f_text, zoom > 0 ? TEXT : QUIET);
    if (sound.frames || no_sound) button(B_SOUND, right -= one, one, muted || no_sound ? L"\xE74F" : L"\xE767", f_icon, no_sound ? LIGHT_RED : muted ? QUIET : TEXT);
    button(B_LOOP, right -= one, one, L"\xE8EE", f_icon, looping ? LIGHT_RED : 0x6a6a6a);
    if (!full && cw > px(420)) button(B_LINE, right -= one, one, line ? L"\xE70D" : L"\xE70E", f_icon, QUIET);
    if (notes_count() && cw > px(520)) {
        int w = text_width(f_text, L"Copy all") + px(20);
        button(B_COPY, right -= w, w, L"Copy all", f_text, QUIET);
    }
    right -= px(12);
    if (cw > px(560)) {
        swprintf(s, 80, L"%u / %u", frames, frames);
        int w = text_width(f_text, s);
        RECT q = {right - w, top, right, end};
        swprintf(s, 80, L"%u / %u", f, frames ? frames - 1 : 0);
        say(f_text, QUIET, s, q, DT_SINGLELINE | DT_VCENTER | DT_RIGHT);
        right -= w + px(16);
    }
    if (mark_count && cw > px(760)) {
        // Where scenes overlap, the one that started last is named.
        const wchar_t *name = L"";
        int widest = 0;
        for (int i = 0; i < mark_count; i++) {
            if (f >= marks[i].from && f < marks[i].to) name = marks[i].name;
            int w = text_width(f_text, marks[i].name);
            if (w > widest) widest = w;
        }
        if (widest > px(150)) widest = px(150);
        RECT q = {right - widest, top, right, end};
        say(f_text, TEXT, name, q, DT_SINGLELINE | DT_VCENTER | DT_RIGHT | DT_END_ELLIPSIS);
        right -= widest + px(16);
    }

    // A small time line of the whole film, unless the large one shows all of it already.
    if (right - x < px(40) || (line && !line_zoomed())) return;
    RECT rail = {x, top, right, end};
    hot[B_RAIL] = rail;
    double mid = top + bar_height() / 2.0, w = right - x, t = frames > 1 ? (double)f / (frames - 1) : 0, thick = px(hover == B_RAIL || dragging ? 6 : 4);
    box(x, mid - thick / 2, w, thick, thick / 2, RAIL, 1);
    double from, span;
    line_part(&from, &span);
    if (line) box(x + w * from / frames, mid - thick / 2 - px(3), fmax(w * span / frames, px(4)), thick + px(6), px(3), 0x5a5a5a, 1);
    else box(x, mid - thick / 2, fmax(w * t, thick), thick, thick / 2, RED, 1);
    for (int i = 1; i < mark_count; i++) if (frames > 1) box(floor(x + w * marks[i].from / (frames - 1)) - 1, mid - thick / 2, px(2), thick, 0, BAR, 1);
    double knob = px(hover == B_RAIL || dragging ? 14 : 10);
    box(x + w * t - knob / 2, mid - knob / 2, knob, knob, knob / 2, TEXT, 1);
    Sight now = window_sight();
    if (!line) notes_rail(&now, (Rail){rail, 0, frames - 1.0, (int)mid - px(12)});
}

// Why the frame in slot `at` could not be drawn. One that failed just now may have met a file somebody is still writing.
static const wchar_t *failure(int at) {
    int old = at >= 0 && slots[at].state == FAILED && (now() - slots[at].began) * 1000 / ticks >= BELIEVE_AFTER;
    return old ? slots[at].problem : NULL;
}

static void paint(void) {
    EnterCriticalSection(&lock);
    double p = position();
    RECT s = stage();
    const wchar_t *wrong = problem ? problem : failure(find(whole(p)));
    GdiFlush();
    for (int i = 0, n = cw * ch; i < n; i++) bits[i] = GROUND;
    SetBkMode(back, TRANSPARENT);
    Sight now = window_sight();
    if (shown >= 0 && width) {
        paint_picture();
        notes_paint_sent(&now);
    } else if (!wrong) say(f_text, QUIET, L"Loading", s, DT_SINGLELINE | DT_CENTER | DT_VCENTER);
    if (wrong) paint_problem(wrong);
    notes_paint_open(&now);
    if (bar_shown()) paint_bar(p);
    if (line_shown()) line_paint(&now);
    if (help) paint_help();
    if (GetTickCount64() < toast_until) {
        int w = text_width(f_text, toast) + px(32), h = px(34);
        if (w > cw - px(32)) w = cw - px(32);
        RECT r = {(cw - w) / 2, px(20), (cw + w) / 2, px(20) + h}, in = {r.left + px(16), r.top, r.right - px(16), r.bottom};
        box(r.left, r.top, w, h, h / 2.0, 0x242424, 0.96);
        say(f_text, TEXT, toast, in, DT_SINGLELINE | DT_VCENTER | DT_CENTER | DT_PATH_ELLIPSIS);
    }
    LeaveCriticalSection(&lock);
    GdiFlush();
}

// ---- The window

static void resize_back(void) {
    RECT r;
    GetClientRect(window, &r);
    if (r.right < 1 || r.bottom < 1) return;
    if (back && r.right == cw && r.bottom == ch) return;
    BITMAPINFO b = {{sizeof b.bmiHeader, r.right, -r.bottom, 1, 32}};
    void *mem = NULL;
    if (!back) back = CreateCompatibleDC(NULL);
    HBITMAP map = CreateDIBSection(back, &b, DIB_RGB_COLORS, &mem, NULL, 0);
    if (!map) return;
    SelectObject(back, map);
    if (back_map) DeleteObject(back_map);
    back_map = map; bits = mem; cw = r.right; ch = r.bottom;
    resized = GetTickCount64();
    dirty = 1;
}

static uint32_t apart(uint32_t a, uint32_t b) { return a > b ? a - b : b - a; }

// Moves the clock on and picks the picture to show. Returns whether anything visible changed.
static int tick(void) {
    static uint32_t last = UINT32_MAX;
    static int had_toast, had_bar;
    static const wchar_t *had_wrong;
    EnterCriticalSection(&lock);
    double p = position();
    if (playing && frames && p >= frames) { playing = 0; at_frame = frames - 1.0; p = at_frame; }
    // While the window is being resized the old picture is stretched; it is drawn again once the size rests.
    if (width && resized && GetTickCount64() - resized > 60) { resized = 0; dirty |= fit_drawing(); }
    uint32_t f = whole(p);
    if (f != last && dragging != B_TIME) line_follow(f, frames);
    int best = find(f), old = shown;
    if (best >= 0 && slots[best].state != READY) best = -1;
    if (best < 0 && playing && frames) {
        // Late: show the newest picture that is due, but never step back.
        uint32_t near_ = shown >= 0 && slots[shown].epoch == epoch ? (f + frames - slots[shown].frame) % frames : frames;
        for (int i = 0; i < MAX_SLOTS; i++) {
            if (slots[i].state != READY || slots[i].epoch != epoch) continue;
            uint32_t behind = (f + frames - slots[i].frame) % frames;
            if (behind < near_ && behind < frames / 2 + 1) { near_ = behind; best = i; }
        }
    }
    if (best < 0 && dragging) {
        // While the mouse moves on, the nearest picture there is.
        uint32_t near_ = shown >= 0 && slots[shown].epoch == epoch ? apart(f, slots[shown].frame) : UINT32_MAX;
        for (int i = 0; i < MAX_SLOTS; i++)
            if (slots[i].state == READY && slots[i].epoch == epoch && apart(f, slots[i].frame) < near_) { near_ = apart(f, slots[i].frame); best = i; }
    }
    if (best >= 0) shown = best;
    int at = find(f);
    if (holding && at >= 0 && slots[at].state != DRAWING) {
        // A few pictures more, so that the film does not stop right after it began. Not for long, though.
        static ULONGLONG first;
        int ready = 1;
        if (!first) first = GetTickCount64();
        for (uint32_t i = 1; playing && i < 8 && f + i < frames; i++) { int n = find(f + i); ready &= n >= 0 && slots[n].state != DRAWING; }
        if (ready || GetTickCount64() - first > 700) { holding = 0; at_time = now(); SetEvent(tune); WakeAllConditionVariable(&work); }
    }
    const wchar_t *wrong = failure(at);
    int toast_now = GetTickCount64() < toast_until, bar_now = bar_shown();
    if (shown != old || f != last || toast_now != had_toast || bar_now != had_bar || wrong != had_wrong) dirty = 1;
    last = f; had_wrong = wrong; had_toast = toast_now; had_bar = bar_now;
    int any = dirty;
    if (!IsIconic(window)) dirty = 0;
    LeaveCriticalSection(&lock);
    return any;
}
static void refresh(void) {
    if (!tick() || IsIconic(window)) return;
    notes_arrange();
    InvalidateRect(window, NULL, FALSE);
    UpdateWindow(window);
}

static void go_full(void) {
    MONITORINFO m = {sizeof m};
    LONG_PTR style = GetWindowLongPtrW(window, GWL_STYLE);
    full = !full;
    if (full) {
        GetWindowPlacement(window, &before_full);
        GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &m);
        SetWindowLongPtrW(window, GWL_STYLE, style & ~WS_OVERLAPPEDWINDOW);
        SetWindowPos(window, NULL, m.rcMonitor.left, m.rcMonitor.top, m.rcMonitor.right - m.rcMonitor.left, m.rcMonitor.bottom - m.rcMonitor.top, SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED | SWP_NOACTIVATE);
    } else {
        SetWindowLongPtrW(window, GWL_STYLE, style | WS_OVERLAPPEDWINDOW);
        SetWindowPlacement(window, &before_full);
        SetWindowPos(window, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED | SWP_NOACTIVATE);
    }
    moved = GetTickCount64();
}
// Keeps the point under (x, y) still while the scale changes.
static void set_zoom(double k, int x, int y) {
    RECT s = stage();
    double was = scale_now(), cx = x - s.right / 2.0 - pan_x, cy = y - s.bottom / 2.0 - pan_y;
    zoom = k > 0 ? fmin(fmax(k, 0.05), 16) : 0;
    double r = scale_now() / was;
    pan_x += cx * (1 - r);
    pan_y += cy * (1 - r);
    if (!zoom) pan_x = pan_y = 0;
    resized = 1;
}
static void jump_scene(int way) {
    uint32_t f = whole(position());
    int to = -1;
    for (int i = 0; i < mark_count; i++) {
        if (way > 0 && marks[i].from > f) { to = i; break; }
        if (way < 0 && marks[i].from < f) to = i;
    }
    if (to >= 0) go_to(marks[to].from); else if (way < 0) go_to(0);
}
static void step(double by) { if (playing) set_playing(0); go_to(floor(position()) + by); }

static void turn_sound(void) {
    if (no_sound) { wcsncpy_s(toast, 300, no_sound, _TRUNCATE); toast_until = GetTickCount64() + 5000; return; }
    muted = !muted;
    SetEvent(tune);
}

static void act(int id) {
    EnterCriticalSection(&lock);
    if (id == B_PLAY) set_playing(!playing);
    if (id == B_LOOP) looping = !looping;
    if (id == B_SOUND) turn_sound();
    if (id == B_ZOOM) { set_zoom(zoom > 0 ? 0 : 1, stage().right / 2, stage().bottom / 2); }
    if (id == B_LINE) { line_toggle(); resized = 1; }
    LeaveCriticalSection(&lock);
    WakeAllConditionVariable(&work);
    if (id == B_FULL) go_full();
    if (id == B_COPY) notes_copy();
    dirty = 1;
}
static void key(WPARAM k) {
    int shift = GetKeyState(VK_SHIFT) < 0, ctrl = GetKeyState(VK_CONTROL) < 0;
    int digit = k >= '0' && k <= '9' ? (int)k - '0' : k >= VK_NUMPAD0 && k <= VK_NUMPAD9 ? (int)k - VK_NUMPAD0 : -1;
    int mx = stage().right / 2, my = stage().bottom / 2;
    if (k == 'F' || k == VK_F11 || (k == VK_ESCAPE && full && !help)) { go_full(); dirty = 1; return; }
    EnterCriticalSection(&lock);
    Sight s = window_sight();
    if (digit >= 0 && !ctrl) go_to(floor(frames * digit / 10.0));
    else if (digit == 0 || digit == 1) set_zoom(digit, mx, my);
    switch (k) {
    case VK_SPACE: set_playing(!playing); break;
    case VK_LEFT: step(shift ? -(double)fps : -1); break;
    case VK_RIGHT: step(shift ? fps : 1); break;
    case VK_DOWN: jump_scene(1); break;
    case VK_UP: jump_scene(-1); break;
    case VK_HOME: go_to(0); break;
    case VK_END: if (playing) set_playing(0); go_to(frames); break;
    case 'L': looping = !looping; break;
    case 'M': turn_sound(); break;
    case 'S': want_still = 1; break;
    case 'T': if (!full) { line_toggle(); resized = 1; } break;
    case 'Z': line_zoom(&s, shift ? 1 / 1.6 : 1.6); break;
    case 'A': line_zoom(&s, 0); break;
    case VK_OEM_PLUS: case VK_ADD: set_zoom(scale_now() * 1.25, mx, my); break;
    case VK_OEM_MINUS: case VK_SUBTRACT: set_zoom(scale_now() / 1.25, mx, my); break;
    case 'R': case VK_F5: SetEvent(reload); break;
    case 'H': case VK_F1: case VK_OEM_2: help = !help; break;
    case VK_ESCAPE: help = 0; break;
    }
    LeaveCriticalSection(&lock);
    WakeAllConditionVariable(&work);
    dirty = 1;
}
static int under(int x, int y) {
    POINT p = {x, y};
    if (bar_shown()) for (int i = 0; i < B_COUNT; i++) if (PtInRect(&hot[i], p)) return i;
    return B_NONE;
}
static int bar_at(int x, int y) {
    if (y < bar_top() || !bar_shown()) return BAR_NONE;
    int b = under(x, y);
    return b == B_PLAY || b == B_RAIL || b == B_TIME ? BAR_MOVES : BAR_BUTTON;
}
static void scrub(int x) {
    RECT r = hot[B_RAIL];
    EnterCriticalSection(&lock);
    if (dragging == B_TIME) {
        Sight s = window_sight();
        line_pull(&s, x);
        go_to(line_frame(&s, x));
    } else if (r.right > r.left && frames) go_to(floor(fmin(fmax((double)(x - r.left) / (r.right - r.left), 0), 1) * (frames - 1) + 0.5));
    LeaveCriticalSection(&lock);
    dirty = 1;
}

// Shows the frame at this place of the time line without going there. -1: none.
static void point_at(int x) {
    EnterCriticalSection(&lock);
    Sight s = window_sight();
    line_point(&s, x);
    LeaveCriticalSection(&lock);
}

static LRESULT CALLBACK on(HWND w, UINT m, WPARAM a, LPARAM b) {
    static int resume;
    int x = GET_X_LPARAM(b), y = GET_Y_LPARAM(b);
    switch (m) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(w, &ps);
        if (bits) { paint(); BitBlt(dc, 0, 0, cw, ch, back, 0, 0, SRCCOPY); }
        EndPaint(w, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_SIZE: if (a != SIZE_MINIMIZED) resize_back(); break;
    // Windows runs its own loop while the window is dragged, so a timer keeps the film playing.
    case WM_ENTERSIZEMOVE: SetTimer(w, 1, 10, NULL); break;
    case WM_EXITSIZEMOVE: KillTimer(w, 1); break;
    case WM_TIMER: refresh(); return 0;
    case WM_DPICHANGED: {
        RECT *r = (RECT *)b;
        dpi = LOWORD(a);
        make_fonts();
        SetWindowPos(w, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_GETMINMAXINFO: ((MINMAXINFO *)b)->ptMinTrackSize = (POINT){px(360), px(260)}; return 0;
    case WM_KEYDOWN: if (!notes_key(a)) key(a); return 0;
    case WM_SETFOCUS: notes_focus(); return 0;
    case WM_COMMAND: notes_command(HIWORD(a)); return 0;
    case WM_CTLCOLOREDIT: case WM_CTLCOLORSTATIC: return notes_colors((HDC)a);
    case WM_RBUTTONDOWN: case WM_RBUTTONDBLCLK: notes_press(x, y, 1, (a & MK_SHIFT) != 0, bar_at(x, y)); return 0;
    case WM_RBUTTONUP: notes_release(1); return 0;
    case WM_MOUSEMOVE: {
        if (!tracking) { TRACKMOUSEEVENT t = {sizeof t, TME_LEAVE, w, 0}; tracking = TrackMouseEvent(&t); }
        int hidden = !bar_shown();
        moved = GetTickCount64();
        if (dragging) { scrub(x); return 0; }
        if (sizing) { line_size(max(ch - y - bar_height(), 1), dpi); resized = GetTickCount64(); dirty = 1; return 0; }
        if (notes_move(x, y, (a & MK_SHIFT) != 0)) { point_at(-1); return 0; }
        if (panning) { pan_x = pan_from.x + x - press.x; pan_y = pan_from.y + y - press.y; dirty = 1; return 0; }
        int h = under(x, y);
        if (h != hover || hidden) { hover = h; dirty = 1; }
        point_at(h == B_TIME && !(a & (MK_LBUTTON | MK_RBUTTON)) && !notes_cursor(x, y) ? x : -1);
        return 0;
    }
    case WM_MOUSELEAVE: tracking = 0; notes_leave(); point_at(-1); if (hover != B_NONE) { hover = B_NONE; dirty = 1; } return 0;
    case WM_LBUTTONDOWN: {
        if (notes_press(x, y, 0, (a & MK_SHIFT) != 0, bar_at(x, y))) return 0;
        int h = under(x, y);
        SetCapture(w);
        press = (POINT){x, y};
        point_at(-1);
        if (h == B_RAIL || h == B_TIME) {
            EnterCriticalSection(&lock);
            resume = playing;
            if (playing) set_playing(0);
            dragging = h;
            LeaveCriticalSection(&lock);
            scrub(x);
        } else if (h == B_EDGE) sizing = 1;
        else if (h != B_NONE) act(h);
        else if (y < stage().bottom) { panning = 1; pan_from = (POINT){(LONG)pan_x, (LONG)pan_y}; }
        return 0;
    }
    case WM_LBUTTONUP:
        if (!notes_release(0)) ReleaseCapture();
        return 0;
    case WM_CAPTURECHANGED:
        panning = sizing = 0;
        notes_let_go();
        if (dragging) {
            EnterCriticalSection(&lock);
            dragging = 0;
            if (resume) set_playing(1);
            LeaveCriticalSection(&lock);
            WakeAllConditionVariable(&work);
            dirty = 1;
        }
        return 0;
    case WM_LBUTTONDBLCLK:
        if (under(x, y) == B_EDGE) { line_size(0, dpi); resized = 1; dirty = 1; }
        else if (under(x, y) != B_NONE || y >= stage().bottom) SendMessageW(w, WM_LBUTTONDOWN, a, b);
        else if (!notes_press(x, y, 0, (a & MK_SHIFT) != 0, BAR_NONE)) { go_full(); dirty = 1; }
        return 0;
    case WM_MOUSEWHEEL: case WM_MOUSEHWHEEL: {
        POINT p = {x, y};
        ScreenToClient(w, &p);
        int aside = m == WM_MOUSEHWHEEL, by = GET_WHEEL_DELTA_WPARAM(a), on_line = under(p.x, p.y) == B_TIME;
        if (!on_line && (aside || notes_wheel(p.x, p.y, by))) return 0;
        EnterCriticalSection(&lock);
        Sight s = window_sight();
        // The other way round than up and down: a wheel tilted to the right goes on in the film.
        if (on_line) line_wheel(&s, p.x, p.y, aside ? -by : by, !aside && (a & MK_CONTROL), aside || (a & MK_SHIFT));
        else set_zoom(scale_now() * pow(1.0015, GET_WHEEL_DELTA_WPARAM(a)), p.x, p.y);
        LeaveCriticalSection(&lock);
        dirty = 1;
        return 0;
    }
    case WM_SETCURSOR:
        if ((HWND)a == w && LOWORD(b) == HTCLIENT) {
            POINT p;
            GetCursorPos(&p);
            ScreenToClient(w, &p);
            HCURSOR own = notes_cursor(p.x, p.y);
            if (own) { SetCursor(own); return TRUE; }
            LPCWSTR shape = (LPCWSTR)(hover == B_TIME ? IDC_SIZEWE : hover == B_EDGE ? IDC_SIZENS : hover >= 0 ? IDC_HAND : IDC_ARROW);
            SetCursor(full && !bar_shown() ? NULL : LoadCursorW(NULL, shape));
            return TRUE;
        }
        break;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(w, m, a, b);
}

// The program's icon as large as this screen needs it.
static HICON own_icon(int metric) {
    int size = GetSystemMetricsForDpi(metric, GetDpiForSystem());
    HICON own = (HICON)LoadImageW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(1), IMAGE_ICON, size, size, LR_SHARED);
    return own ? own : LoadIconW(NULL, (LPCWSTR)IDI_APPLICATION);
}

static DWORD WINAPI run(void *arg) {
    uint32_t flags = (uint32_t)(uintptr_t)arg;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    WNDCLASSW c = {.style = CS_DBLCLKS, .lpfnWndProc = on, .hInstance = GetModuleHandleW(NULL), .hIcon = own_icon(SM_CXICON), .lpszClassName = L"bloodyframes"};
    RegisterClassW(&c);
    // The monitor the mouse is on, five eighths of its width and 16:9, with the bar and the time line below.
    POINT mouse;
    MONITORINFO m = {sizeof m};
    GetCursorPos(&mouse);
    GetMonitorInfoW(MonitorFromPoint(mouse, MONITOR_DEFAULTTOPRIMARY), &m);
    int sw = m.rcWork.right - m.rcWork.left, sh = m.rcWork.bottom - m.rcWork.top;
    window = CreateWindowExW(0, L"bloodyframes", title, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, m.rcWork.left + sw / 8, m.rcWork.top + sh / 8, sw / 2, sh / 2, NULL, NULL, c.hInstance, NULL);
    if (!window) {
        // The workers go home, and bf_preview_opened tells why.
        EnterCriticalSection(&lock);
        closing = 1;
        LeaveCriticalSection(&lock);
        SetEvent(ended);
        WakeAllConditionVariable(&work);
        return 1;
    }
    SendMessageW(window, WM_SETICON, ICON_SMALL, (LPARAM)own_icon(SM_CXSMICON));
    dpi = (int)GetDpiForWindow(window);
    make_fonts();
    BOOL dark = TRUE;
    COLORREF edge = RGB(0x12, 0x12, 0x12);
    DwmSetWindowAttribute(window, 20, &dark, sizeof dark);  // dark title bar
    DwmSetWindowAttribute(window, 35, &edge, sizeof edge);  // its colour, on Windows 11
    int below = bar_height() + line_high(sh, dpi, 0);
    RECT r = {0, 0, sw * 5 / 8, sw * 5 / 8 * 9 / 16 + below};
    if (r.bottom > sh * 17 / 20) { r.bottom = sh * 17 / 20; r.right = (r.bottom - below) * 16 / 9; }
    AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, FALSE, 0, (UINT)dpi);
    int w = r.right - r.left, h = r.bottom - r.top;
    SetWindowPos(window, flags & NO_FOCUS ? HWND_BOTTOM : NULL, m.rcWork.left + (sw - w) / 2, m.rcWork.top + (sh - h) / 2, w, h, SWP_NOACTIVATE | (flags & NO_FOCUS ? 0 : SWP_NOZORDER));
    ShowWindow(window, flags & NO_FOCUS ? SW_SHOWNOACTIVATE : SW_SHOW);
    HANDLE timer = CreateWaitableTimerExW(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (!timer) timer = CreateWaitableTimerW(NULL, FALSE, NULL);
    HANDLE player = CreateThread(NULL, 0, play_sound, NULL, 0, NULL), on_[] = {wake, timer};
    for (int open = 1; open;) {
        MSG msg;
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { open = 0; break; }
            if (msg.hwnd != window) TranslateMessage(&msg);  // letters, for the field of a comment
            DispatchMessageW(&msg);
        }
        if (!open) break;
        refresh();
        EnterCriticalSection(&lock);
        int at = find(whole(position()));
        DWORD rest = resized || holding || GetTickCount64() < toast_until || (full && bar_shown()) || (at >= 0 && slots[at].state == FAILED && !failure(at)) ? 30 : INFINITE;
        if (playing && fps) {
            double p = position(), left = (floor(p) + 1 - p) / exact();
            LARGE_INTEGER due = {.QuadPart = -(LONGLONG)(left * 1e7) - 2000};
            SetWaitableTimer(timer, &due, 0, NULL, NULL, FALSE);
        }
        LeaveCriticalSection(&lock);
        MsgWaitForMultipleObjectsEx(2, on_, rest, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
    }
    EnterCriticalSection(&lock);
    closing = 1;
    LeaveCriticalSection(&lock);
    SetEvent(ended);
    WakeAllConditionVariable(&work);
    WaitForSingleObject(player, 500);
    // Whatever is still drawing or mixing has a moment to finish, and comments on their way have longer. Then the program ends
    // without asking.
    for (int waited = 0; waited < 1500 || (waited < TELL_WITHIN && notes_untold()); waited += 50) Sleep(50);
    TerminateProcess(GetCurrentProcess(), 0);
    return 0;
}

// ---- What the comments need of the window

void window_hold(void) { EnterCriticalSection(&lock); }
void window_free(void) { LeaveCriticalSection(&lock); }
Sight window_sight(void) {
    return (Sight){window, back, bits, cw, ch, dpi, f_text, f_icon, {0, 0, cw, bar_top()}, picture(), width, height, fps, rate_frames, rate_per, frames, whole(position()), playing, marks, mark_count, names_told};
}
void window_wake(void) { WakeAllConditionVariable(&work); }
void window_changed(void) { dirty = 1; poke(); }
void window_key(WPARAM k) { key(k); }
void window_box(double x, double y, double w, double h, double round, uint32_t color, double alpha) { box(x, y, w, h, round, color, alpha); }
void window_say(const wchar_t *words) {
    wcsncpy_s(toast, 300, words, _TRUNCATE);
    toast_until = GetTickCount64() + 2500;
    dirty = 1;
}
void window_go(uint32_t frame) {
    EnterCriticalSection(&lock);
    if (playing) set_playing(0);
    go_to(frame);
    LeaveCriticalSection(&lock);
    dirty = 1;
}
uint32_t window_stop(void) {
    EnterCriticalSection(&lock);
    uint32_t frame = whole(position());
    // While playing, the picture on screen can be a little late.
    if (playing && shown >= 0 && slots[shown].epoch == epoch) frame = slots[shown].frame;
    LeaveCriticalSection(&lock);
    window_go(frame);
    return frame;
}
void window_reach(double x, double y) {
    RECT p = picture(), s = stage();
    double k = scale_now(), at_x = p.left + x * k, at_y = p.top + y * k;
    if (at_x >= 0 && at_x < s.right && at_y >= 0 && at_y < s.bottom) return;
    pan_x += s.right / 2.0 - at_x;
    pan_y += s.bottom / 2.0 - at_y;
    dirty = 1;
}

// Opens the window. `drawers` in the upper half of `flags` is how many workers will call bf_preview_next. 0 is success.
int32_t bf_preview_open(const uint8_t *name, size_t n, uint32_t flags) {
    wchar_t *w = wide(name, n);
    LARGE_INTEGER t;
    QueryPerformanceFrequency(&t);
    ticks = t.QuadPart;
    InitializeCriticalSection(&lock);
    InitializeConditionVariable(&work);
    wake = CreateEventW(NULL, FALSE, FALSE, NULL);
    reload = CreateEventW(NULL, FALSE, FALSE, NULL);
    tune = CreateEventW(NULL, FALSE, FALSE, NULL);
    // Windows ends every ffmpeg of ours with this program, however it ends. The handle stays open until then.
    HANDLE family = CreateJobObjectW(NULL, NULL);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit = {.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE};
    if (family && SetInformationJobObject(family, JobObjectExtendedLimitInformation, &limit, sizeof limit)) AssignProcessToJobObject(family, GetCurrentProcess());
    ended = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (w) wcsncpy_s(title, 260, w, _TRUNCATE);
    free(w);
    // Comments told in words are coloured, which an old console has to be asked for.
    DWORD how;
    if (GetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE), &how)) SetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE), how | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    playing = !(flags & PAUSED);
    looping = !(flags & ONCE);
    muted = (flags & MUTED) != 0;
    workers = (int)(flags >> 16);
    thread = CreateThread(NULL, 0, run, (void *)(uintptr_t)(flags & 0xffff), 0, NULL);
    return thread ? 0 : 1;
}
// Whether there was a window at all. Only to be asked when it has closed.
int32_t bf_preview_opened(void) { return window != NULL; }
#endif
