// The time line under the picture: a ruler with the comments on it, small pictures of the film, its scenes, and its sounds with their
// waves. It looks like the one of the editor in the browser (web/timeline.js). What stands still is painted once and kept; only the
// head and what the mouse points at are painted every time.
#include "line.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

enum { SCENE = 0x35131a, BLOCK = 0x1d1c1b, TICK = 0x7d7975, THIN = 0x34312f, SAND = 0xd1bc8c };
enum { SIDE = 14, RULER = 21, GAP = 3, FOOT = 9, SCENE_HIGH = 24, SOUND_HIGH = 30, SOUND_MOST = 72, STRIP_LEAST = 34, STRIP_MOST = 140 };  // at 100 %
enum { USUAL = 200, USUAL_UPRIGHT = 224 };                    // its height, before somebody pulls at it: two rows of scenes and two of sounds
enum { SMALL_SIDE = 192, SMALL_BYTES = 24 << 20, MOST_SMALL = 400, MOST_WANTED = 200, MOST_ROWS = 32, WAVE_RATE = 100 };

// A small picture of a frame. `film` is the one it is of, and `coming` the one a worker draws it of just now, or 0. The picture from
// before a change stays until there is a new one, so that nothing flickers.
typedef struct { uint32_t frame, film, coming; int w, h; uint32_t *px; uint64_t used; } Small;
// A sound. Its wave says how loud it is in each hundredth of a second of the film, from 0 to 255.
typedef struct { uint32_t from, count; int row, voice; const uint8_t *wave; wchar_t name[64]; } Track;

static Small shots[MOST_SMALL];
static int shot_count;
static uint64_t uses;
static uint32_t wanted[MOST_WANTED], film_now;                // frames to have small, the most urgent first
static int wanted_count, small_w, small_h;
static double strip_step = 1;                                 // frames from one small picture to the next
static Track *tracks;
static uint8_t *waves;
static int track_count, tracks_known, scene_rows, sound_rows, scene_row[MAX_MARKS];
static double from, span;                                     // the frames in view. A span of 0 is the whole film
static int hidden, own_high, scroll;                          // own_high: as somebody has pulled it, at 100 %
static int pointed = -1, point_x, peeking;                    // the frame under the mouse, and whether a worker is at it
static int stale = 1;
static HFONT f_tiny, f_bold;

static int px(const Sight *s, double v) { return (int)floor(v * s->dpi / 96 + 0.5); }
static double within(double v, double low, double high) { return v > high ? high : v < low ? low : v; }

void line_fonts(int dpi) {
    HFONT old[] = {f_tiny, f_bold};
    for (int i = 0; i < 2; i++) if (old[i]) DeleteObject(old[i]);
    f_tiny = CreateFontW(-MulDiv(11, dpi, 96), 0, 0, 0, 400, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    f_bold = CreateFontW(-MulDiv(13, dpi, 96), 0, 0, 0, 600, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    stale = 1;
}

// ---- Places

// It has the same height for every film, so that the picture above it stays as it is when the sounds are known at last.
int line_high(int window_high, int dpi, int upright) {
    if (hidden) return 0;
    double all = window_high * 96.0 / dpi, high = own_high ? fmin(own_high, all - 200) : fmin(upright ? USUAL_UPRIGHT : USUAL, all * (all < 500 ? 0.3 : 0.4));
    return (int)(fmax(high, RULER + STRIP_LEAST + FOOT) * dpi / 96);
}
void line_size(int high, int dpi) {
    // Without scenes and sounds the small pictures have all of it.
    int pictures = scene_rows + sound_rows ? STRIP_MOST : USUAL, least = RULER + GAP + STRIP_LEAST + FOOT;
    int most = RULER + GAP + pictures + scene_rows * (SCENE_HIGH + GAP) + sound_rows * (SOUND_MOST + GAP) + FOOT;
    own_high = high ? (int)within(high * 96.0 / dpi, least, most) : 0;
}
void line_toggle(void) { hidden = !hidden; pointed = -1; stale = 1; }
int line_zoomed(void) { return span > 0; }
void line_part(double *a, double *n) { *a = from; *n = span; }

// `ruler` is its lower edge and `rows` where the rest begins. `strip` and `sound` say how high a small picture and a sound are, and
// `more` how much does not fit.
typedef struct { int left, right, top, ruler, rows, bottom, strip, scene, sound, gap, more; } Plan;
static Plan plan(const Sight *s) {
    Plan p = {.left = px(s, SIDE), .top = s->ch - line_high(s->ch, s->dpi, s->height > s->width), .scene = px(s, SCENE_HIGH), .sound = px(s, SOUND_HIGH), .gap = px(s, GAP)};
    p.right = max(s->cw - p.left, p.left + 1);
    p.ruler = p.top + px(s, RULER);
    p.rows = p.ruler + p.gap;
    p.bottom = s->ch - px(s, FOOT);
    // Until the sounds are known there is room for two.
    int sounds = tracks_known ? sound_rows : 2, room = p.bottom - p.rows, most = scene_rows + sounds ? px(s, STRIP_MOST) : room;
    p.strip = room - scene_rows * (p.scene + p.gap) - sounds * (p.sound + p.gap);
    if (p.strip > most && sounds) p.sound = min(p.sound + (p.strip - most) / sounds, px(s, SOUND_MOST));
    p.strip = max(px(s, STRIP_LEAST), min(p.strip, most));
    p.more = max(0, p.strip + scene_rows * (p.scene + p.gap) + sounds * (p.sound + p.gap) - room);
    scroll = (int)within(scroll, 0, p.more);
    return p;
}

static double span_of(const Sight *s) { return span > 0 ? span : max(s->frames, 1); }
static double per_frame(const Sight *s, const Plan *p) { return (p->right - p->left) / span_of(s); }
static double x_of(const Sight *s, const Plan *p, double frame) { return p->left + (frame - from) * per_frame(s, p); }
static double frame_at(const Sight *s, double x) { Plan p = plan(s); return from + (x - p.left) / per_frame(s, &p); }
uint32_t line_frame(const Sight *s, int x) { return s->frames ? (uint32_t)within(floor(frame_at(s, x + 0.5)), 0, s->frames - 1.0) : 0; }

static void move_to(double a, uint32_t frames) {
    from = span > 0 ? within(a, 0, frames - span) : 0;
    stale = 1;
}
static void zoom_at(const Sight *s, double by, double x) {
    Plan p = plan(s);
    if (!s->frames) return;
    double wide = p.right - p.left, at = frame_at(s, x), want = within(span_of(s) / by, min(s->frames, 12u), s->frames);
    span = want > s->frames * 0.999 ? 0 : want;
    move_to(at - (x - p.left) / wide * span_of(s), s->frames);
}
void line_zoom(const Sight *s, double by) {
    if (by <= 0) { span = 0; move_to(0, s->frames); return; }
    Plan p = plan(s);
    double x = x_of(s, &p, s->frame);
    zoom_at(s, by, x < p.left || x > p.right ? (p.left + p.right) / 2.0 : x);
}
void line_wheel(const Sight *s, int x, int y, int by, int zoom, int sideways) {
    Plan p = plan(s);
    if (zoom) zoom_at(s, exp(by / 300.0), within(x, p.left, p.right));
    else if (!sideways && p.more && y >= p.ruler) { scroll = (int)within(scroll - by * px(s, 40) / 120.0, 0, p.more); stale = 1; }
    else if (span > 0) move_to(from - by * (100 / 120.0) / per_frame(s, &p), s->frames);
}
void line_pull(const Sight *s, int x) {
    Plan p = plan(s);
    double over_end = x < p.left ? x - p.left : x > p.right ? x - p.right : 0;
    if (over_end != 0 && span > 0) move_to(from + within(over_end / px(s, 60), -1, 1) * span * 0.05, s->frames);
}
// Turns the page when the frame has left the view.
void line_follow(uint32_t frame, uint32_t frames) {
    if (span > 0 && (frame < from || frame >= from + span * 0.97)) move_to(frame - span * 0.08, frames);
}
void line_point(const Sight *s, int x) {
    int f = x >= 0 && s->frames ? (int)line_frame(s, x) : -1;
    if (f == pointed && (f < 0 || x == point_x)) return;
    if (f != pointed && f >= 0) window_wake();
    pointed = f;
    point_x = x;
    window_changed();
}

// ---- Small pictures

static int fresh(const Small *n) { return n->film == film_now; }
static Small *known(uint32_t frame) {
    for (int i = 0; i < shot_count; i++) if (shots[i].frame == frame) return &shots[i];
    return NULL;
}
// The place of a frame: its own, an empty one, or that of the picture that nobody has looked at for longest.
static Small *place_for(uint32_t frame) {
    Small *n = known(frame), *oldest = NULL;
    if (n) return n;
    int most = small_w > 0 && small_h > 0 ? (int)within((double)SMALL_BYTES / ((double)small_w * small_h * 4), 40, MOST_SMALL) : 0;
    for (int i = 0; i < shot_count; i++) if (!shots[i].coming && (!oldest || shots[i].used < oldest->used)) oldest = &shots[i];
    if (shot_count < most) n = &shots[shot_count++];
    else if ((n = oldest)) free(n->px);
    if (n) *n = (Small){.frame = frame, .used = ++uses};
    return n;
}
// The picture nearest to a frame that is less than `reach` frames away.
static Small *nearest(uint32_t frame, double reach) {
    Small *best = NULL;
    for (int i = 0; i < shot_count; i++) {
        double off = fabs((double)shots[i].frame - frame);
        if (shots[i].px && off < reach) { reach = off; best = &shots[i]; if (off == 0) break; }
    }
    if (best) best->used = ++uses;
    return best;
}

static int missing(uint32_t frame) { Small *n = known(frame); return !n || (!fresh(n) && !n->coming); }
int line_next(uint32_t *job, int only_pointed) {
    int peek = pointed >= 0 && !peeking && missing((uint32_t)pointed), found = peek;
    uint32_t f = (uint32_t)pointed;
    while (!found && !only_pointed && wanted_count) {
        f = wanted[0];
        memmove(wanted, wanted + 1, (size_t)--wanted_count * sizeof *wanted);
        found = missing(f);
    }
    Small *n = found && !hidden && small_w > 0 ? place_for(f) : NULL;
    if (!n) return 0;
    n->coming = film_now;
    peeking |= peek;
    uint32_t j[JOB] = {4, film_now, f, (uint32_t)small_w, (uint32_t)small_h, (uint32_t)(n - shots) | (uint32_t)peek << 16};
    memcpy(job, j, sizeof j);
    return 1;
}
void line_done(const uint32_t *job, uint32_t *pixels) {
    Small *n = &shots[(job[5] & 0xffff) % MOST_SMALL];
    if (job[5] >> 16) peeking = 0;
    n->coming = 0;
    n->film = job[1];
    if (pixels) { free(n->px); n->px = pixels; n->w = (int)job[3]; n->h = (int)job[4]; }
    stale = 1;
    window_changed();
}
int line_wants(uint32_t film, uint32_t frame, int *w, int *h) {
    if (hidden || film != film_now || small_w < 1) return 0;
    *w = small_w;
    *h = small_h;
    if (!missing(frame)) return 0;
    for (int i = 0; i < wanted_count; i++) if (wanted[i] == frame) return 1;
    // Better than an empty place, while the workers have no time for the right one.
    for (int i = 0; i < shot_count; i++) if (shots[i].px && fabs((double)shots[i].frame - frame) < strip_step / 2) return 0;
    return 1;
}
void line_keep(uint32_t film, uint32_t frame, uint32_t *pixels, int w, int h) {
    Small *n = pixels && film == film_now ? place_for(frame) : NULL;
    if (!n || n->coming) { free(pixels); return; }
    free(n->px);
    n->px = pixels; n->w = w; n->h = h; n->film = film;
    stale = 1;
    window_changed();
}

// ---- Scenes and sounds

// Puts a bar in the first row that is free where it begins, so that none covers another. `ends` is where the rows are free again.
static int row_for(double *ends, int *rows, double begin, double end) {
    int r = 0;
    while (r < *rows && ends[r] > begin + 1e-6) r++;
    if (r == *rows && *rows < MOST_ROWS) ++*rows;
    r = min(r, MOST_ROWS - 1);
    ends[r] = end;
    return r;
}
void line_film(uint32_t film, uint32_t frames, const Mark *scenes, int count) {
    double ends[MOST_ROWS];
    scene_rows = 0;
    for (int i = 0; i < count; i++) scene_row[i] = row_for(ends, &scene_rows, scenes[i].from, scenes[i].to);
    film_now = film;
    wanted_count = 0;
    pointed = -1;
    if (span >= frames) span = 0;
    move_to(from, frames);
}
// The sounds of the film, a line "from count voice name" for each: where it begins and how long it is in hundredths of a second, and
// whether somebody speaks. `loud` has their waves one after another.
void bf_preview_tracks(const uint8_t *list, size_t n, const uint8_t *loud, size_t bytes) {
    int count = 0;
    for (size_t i = 0; i < n; i++) count += list[i] == '\n';
    char *text = calloc(n + 1, 1);
    uint8_t *all = malloc(bytes + 1);
    Track *some = calloc((size_t)count + 1, sizeof *some);
    if (!text || !all || !some) { free(text); free(all); free(some); return; }
    memcpy(text, list, n);
    memcpy(all, loud, bytes);
    double ends[MOST_ROWS];
    int rows = 0, k = 0;
    size_t at = 0;
    for (char *line = text, *end; k < count && (end = strchr(line, '\n')); line = end + 1, k++) {
        Track *t = &some[k];
        *end = 0;
        t->from = strtoul(line, &line, 10);
        t->count = strtoul(line, &line, 10);
        t->voice = strtoul(line, &line, 10) != 0;
        if (*line) MultiByteToWideChar(CP_UTF8, 0, line + 1, -1, t->name, 63);
        if (t->count > bytes - at) t->count = (uint32_t)(bytes - at);
        t->wave = all + at;
        at += t->count;
        t->row = row_for(ends, &rows, t->from, (double)t->from + t->count);
    }
    free(text);
    window_hold();
    free(tracks);
    free(waves);
    tracks = some;
    waves = all;
    track_count = k;
    sound_rows = rows;
    tracks_known = 1;
    stale = 1;
    window_changed();
    window_free();
}

// ---- Painting

// Colours a part of the window, as far as it lies within `clip`.
static void fill(const Sight *s, RECT clip, int x0, int y0, int x1, int y1, uint32_t c, double alpha) {
    int a = (int)(alpha * 256);
    x0 = max(x0, max(clip.left, 0)); x1 = min(x1, min(clip.right, s->cw));
    y0 = max(y0, max(clip.top, 0)); y1 = min(y1, min(clip.bottom, s->ch));
    GdiFlush();
    for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) { uint32_t *p = &s->bits[(size_t)y * s->cw + x]; *p = over(*p, c, a); }
}
static void write_in(const Sight *s, HFONT font, uint32_t c, const wchar_t *words, RECT r, UINT how) {
    SelectObject(s->dc, font);
    SetBkMode(s->dc, TRANSPARENT);
    SetTextColor(s->dc, RGB(c >> 16, c >> 8 & 255, c & 255));
    DrawTextW(s->dc, words, -1, &r, how | DT_NOPREFIX | DT_SINGLELINE);
}
static int wide_as(const Sight *s, HFONT font, const wchar_t *words) {
    SIZE z;
    SelectObject(s->dc, font);
    return GetTextExtentPoint32W(s->dc, words, (int)wcslen(words), &z) ? z.cx : 0;
}

static void paint_ruler(const Sight *s, const Plan *p) {
    static const struct { double seconds; int parts; } steps[] = {{0.5, 5}, {1, 5}, {2, 4}, {5, 5}, {10, 5}, {15, 3}, {30, 6}, {60, 6}, {120, 4}, {300, 5}, {600, 5}, {1800, 6}, {3600, 6}, {7200, 4}};
    static const uint32_t few[] = {1, 2, 5, 10};
    double per = per_frame(s, p), room = px(s, 62), every = 0;
    int parts = 1;
    // Frames from one mark with a number to the next, and into how many parts that is divided.
    for (int i = 0; i < 4 && !every; i++) if (few[i] < s->fps && few[i] * per >= room) { every = few[i]; parts = (int)few[i]; }
    for (int i = 0; i < 14 && !every; i++) if (i == 13 || steps[i].seconds * s->fps * per >= room) { every = steps[i].seconds * s->fps; parts = steps[i].parts; }
    RECT all = {p->left, p->top, p->right, p->ruler};
    for (double i = floor(from / every * parts); i * every / parts <= from + span_of(s); i++) {
        double t = i * every / parts;
        int x = (int)floor(x_of(s, p, t) + 0.5), named = fmod(i, parts) == 0;
        if (x >= p->right) break;
        fill(s, all, x, named ? p->top + px(s, 3) : p->ruler - px(s, 5), x + 1, p->ruler, named ? TICK : THIN, 1);
        if (!named || p->right - x < px(s, 26) || x < p->left) continue;
        uint32_t f = (uint32_t)floor(t + 0.5), rest = f % s->fps, sec = f / s->fps;
        wchar_t words[32];
        if (rest && every < s->fps) swprintf(words, 32, L"+%u", rest);
        else if (sec >= 3600) swprintf(words, 32, L"%u:%02u:%02u", sec / 3600, sec / 60 % 60, sec % 60);
        else swprintf(words, 32, L"%u:%02u", sec / 60, sec % 60);
        RECT r = {x + px(s, 5), p->top + px(s, 1), p->right, p->ruler - px(s, 4)};
        write_in(s, f_tiny, rest && every < s->fps ? TICK : QUIET, words, r, DT_VCENTER);
    }
}

static int urgent_first(const void *a, const void *b) {
    double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y;
}
// Pictures side by side without a gap, each from the middle of the stretch it stands for. Makes the list of those to be drawn.
static void paint_strip(const Sight *s, const Plan *p, RECT clip, int y) {
    static const int steps[] = {1, 2, 3, 4, 6, 8, 12};
    static double list[MOST_WANTED][2];
    int count = 0;
    double wide = fmax((double)p->strip * s->width / s->height, 1), per = per_frame(s, p);
    strip_step = 1;
    // The same steps at every size, so that most pictures stay when it is zoomed.
    for (double k = 1; k < 1e7 && strip_step < wide / per; k *= 16) for (int i = 0; i < 7 && steps[i] * k <= wide / per; i++) strip_step = steps[i] * k;
    int side = px(s, SMALL_SIDE);
    small_w = s->width >= s->height ? side : max(2, MulDiv(side, (int)s->width, (int)s->height));
    small_h = s->width >= s->height ? max(2, MulDiv(side, (int)s->height, (int)s->width)) : side;
    SetStretchBltMode(s->dc, HALFTONE);
    SetBrushOrgEx(s->dc, 0, 0, NULL);
    for (double at = floor(from / strip_step) * strip_step; at < fmin(from + span_of(s), s->frames); at += strip_step) {
        uint32_t f = (uint32_t)fmin(at + floor(strip_step / 2), s->frames - 1.0);
        double x = x_of(s, p, at), room = fmin(strip_step * per, wide);
        int x0 = (int)floor(x + 0.5), x1 = (int)floor(x + room + 0.5) - 1;
        Small *n = nearest(f, strip_step);
        if (missing(f) && count < MOST_WANTED) { list[count][0] = fabs((double)f - s->frame); list[count++][1] = f; }
        if (!n) { fill(s, clip, x0, y, x1, y + p->strip, BLOCK, 1); continue; }
        // Cut at the sides to what there is room for.
        int cut = max(1, (int)(n->w * room / wide + 0.5));
        BITMAPINFO b = {{sizeof b.bmiHeader, n->w, -n->h, 1, 32}};
        if (x1 > x0) StretchDIBits(s->dc, x0, y, x1 - x0, p->strip, (n->w - cut) / 2, 0, cut, n->h, n->px, &b, DIB_RGB_COLORS, SRCCOPY);
    }
    qsort(list, (size_t)count, sizeof *list, urgent_first);
    for (int i = 0; i < count; i++) wanted[i] = (uint32_t)list[i][1];
    wanted_count = count;
    if (count) window_wake();
}

// A bar from one frame to another. What is out of view is cut off, so that its name stays readable. Returns where the name may be.
static RECT paint_bar_of(const Sight *s, const Plan *p, RECT clip, double a, double b, int y, int high, uint32_t c, double alpha) {
    int x0 = (int)floor(fmax(x_of(s, p, a), p->left) + 0.5), x1 = (int)floor(fmin(x_of(s, p, b), p->right) + 0.5);
    RECT r = {x0, y, max(x1 - 1, x0 + 2), y + high};
    if (x_of(s, p, b) <= p->left || x_of(s, p, a) >= p->right) return (RECT){0};
    fill(s, clip, r.left, r.top, r.right, r.bottom, c, alpha);
    return r;
}
static int is_now(const Sight *s, int i) { return s->frame >= s->scenes[i].from && s->frame < s->scenes[i].to; }
static void paint_scenes(const Sight *s, const Plan *p, RECT clip, int y) {
    for (int i = 0; i < s->scene_count; i++) {
        const Mark *m = &s->scenes[i];
        int now = is_now(s, i), top = y + scene_row[i] * (p->scene + p->gap);
        RECT r = paint_bar_of(s, p, clip, m->from, m->to, top, p->scene, now ? RED : SCENE, 1);
        // Where two scenes share the picture both bars are striped.
        for (int k = 0; k < s->scene_count; k++) {
            uint32_t a = max(m->from, s->scenes[k].from), b = min(m->to, s->scenes[k].to);
            if (k == i || a >= b) continue;
            int x0 = max(r.left, (int)x_of(s, p, a)), x1 = min(r.right, (int)x_of(s, p, b));
            for (int row = max(r.top, clip.top); row < min(r.bottom, clip.bottom); row++)
                for (int x = x0; x < x1; x++) if ((x + row) % px(s, 6) < px(s, 2)) { uint32_t *c = &s->bits[(size_t)row * s->cw + x]; *c = over(*c, GROUND, now ? 60 : 128); }
        }
        r.left += px(s, 8);
        r.right -= px(s, 4);
        // Half a word tells nothing.
        if (r.right - r.left < min(wide_as(s, now ? f_bold : s->font, m->name), px(s, 60))) continue;
        write_in(s, now ? f_bold : s->font, now ? GROUND : TEXT, m->name, r, DT_VCENTER | DT_END_ELLIPSIS);
    }
}
static void paint_sounds(const Sight *s, const Plan *p, RECT clip, int y) {
    double exact = (double)s->rate_frames / s->rate_per, per_wave = per_frame(s, p) * exact / WAVE_RATE;   // pixels for a hundredth of a second
    for (int i = 0; i < track_count; i++) {
        const Track *t = &tracks[i];
        double a = (double)t->from / WAVE_RATE * exact, b = ((double)t->from + t->count) / WAVE_RATE * exact;
        int top = y + t->row * (p->sound + p->gap), middle = top + p->sound / 2, half = p->sound / 2 - px(s, 3);
        uint32_t ink = t->voice ? SAND : QUIET;
        RECT r = paint_bar_of(s, p, clip, a, b, top, p->sound, ink, 0.1);
        for (int x = r.left; x < r.right; x++) {
            // The loudest moment of those that share this column.
            double first = (x - x_of(s, p, a)) / per_wave;
            size_t k = (size_t)fmax(first, 0), end = (size_t)fmin(fmax(ceil(first + 1 / per_wave), (double)k + 1), t->count);
            int loud = 0;
            for (; k < end; k++) if (t->wave[k] > loud) loud = t->wave[k];
            int high = (int)(loud * half / 255.0 + 0.5);
            for (int row = max(middle - high, clip.top); row < min(middle + high + 1, clip.bottom); row++) s->bits[(size_t)row * s->cw + x] = ink;
        }
        // The wave is worth more than half a name on top of it.
        if (r.right - r.left < px(s, 110)) continue;
        RECT tag = {r.left, r.top, min(r.right, r.left + wide_as(s, f_tiny, t->name) + px(s, 10)), r.top + px(s, 16)};
        fill(s, clip, tag.left, tag.top, tag.right, tag.bottom, BAR, 1);
        tag.left += px(s, 4);
        write_in(s, f_tiny, QUIET, t->name, tag, DT_VCENTER | DT_END_ELLIPSIS);
    }
}

static void paint_still(const Sight *s, const Plan *p) {
    RECT all = {0, p->top, s->cw, s->ch}, clip = {p->left, p->rows, p->right, p->bottom};
    fill(s, all, all.left, all.top, all.right, all.bottom, BAR, 1);
    if (!s->frames || p->bottom <= p->rows) return;
    int y = p->rows - scroll, scenes = y + p->strip + p->gap;
    IntersectClipRect(s->dc, clip.left, clip.top, clip.right, clip.bottom);
    paint_strip(s, p, clip, y);
    paint_scenes(s, p, clip, scenes);
    paint_sounds(s, p, clip, scenes + scene_rows * (p->scene + p->gap));
    SelectClipRgn(s->dc, NULL);
    paint_ruler(s, p);
}

static void clock_words(wchar_t *out, const Sight *s, uint32_t frame) {
    int cs = (int)((double)frame * s->rate_per / s->rate_frames * 100 + 1e-6);
    swprintf(out, 32, L"%d:%02d.%02d", cs / 6000, cs / 100 % 60, cs % 100);
}
// The frame under the mouse: its picture, time and scenes, while the film stays where it is.
static void paint_peek(const Sight *s, const Plan *p) {
    RECT whole = {0, 0, s->cw, s->ch};
    int x = (int)x_of(s, p, pointed), pad = px(s, 5), row = px(s, 18);
    fill(s, whole, x, p->top + px(s, 3), x + 1, p->bottom, TEXT, 0.6);
    int wide = small_w, high = small_h, most = p->top - px(s, 8) - row * 2 - pad * 3;
    if (high > most) { wide = MulDiv(wide, max(most, 1), high); high = most; }
    if (high < px(s, 24)) return;
    int w = max(wide, px(s, 96)) + pad * 2, h = high + row * 2 + pad * 2 + px(s, 3);
    int left = (int)within(point_x - w / 2.0, px(s, 6), s->cw - px(s, 6) - w), top = p->top - px(s, 8) - h;
    window_box(left - 1, top - 1, w + 2, h + 2, px(s, 6) + 1, 0x3a3a3a, 1);
    window_box(left, top, w, h, px(s, 6), 0x171717, 1);
    int at = left + (w - wide) / 2;
    Small *n = nearest((uint32_t)pointed, s->fps * 2.0);
    GdiFlush();
    if (n) {
        BITMAPINFO b = {{sizeof b.bmiHeader, n->w, -n->h, 1, 32}};
        SetStretchBltMode(s->dc, HALFTONE);
        StretchDIBits(s->dc, at, top + pad, wide, high, 0, 0, n->w, n->h, n->px, &b, DIB_RGB_COLORS, SRCCOPY);
    } else fill(s, whole, at, top + pad, at + wide, top + pad + high, BLOCK, 1);
    wchar_t words[300], number[32];
    clock_words(words, s, (uint32_t)pointed);
    RECT r = {left + pad + px(s, 2), top + pad + high + px(s, 2), left + w - pad - px(s, 2), top + pad + high + px(s, 2) + row};
    write_in(s, s->font, TEXT, words, r, DT_VCENTER);
    swprintf(number, 32, L"%d", pointed);
    write_in(s, s->font, QUIET, number, r, DT_VCENTER | DT_RIGHT);
    words[0] = 0;
    for (int i = 0; i < s->scene_count; i++) {
        if ((uint32_t)pointed < s->scenes[i].from || (uint32_t)pointed >= s->scenes[i].to) continue;
        if (*words) wcsncat_s(words, 300, L", ", _TRUNCATE);
        wcsncat_s(words, 300, s->scenes[i].name, _TRUNCATE);
    }
    OffsetRect(&r, 0, row);
    write_in(s, s->font, QUIET, words, r, DT_VCENTER | DT_END_ELLIPSIS);
}

void line_paint(const Sight *s) {
    static struct { int cw, ch, dpi, high, scroll, now; double from, span; uint32_t film; } was, is;
    static uint32_t *kept;
    static size_t kept_size;
    Plan p = plan(s);
    size_t size = (size_t)(s->ch - p.top) * (size_t)s->cw;
    uint32_t *here = s->bits + (size_t)p.top * (size_t)s->cw;
    if (!size) return;
    memset(&is, 0, sizeof is);
    is.cw = s->cw; is.ch = s->ch; is.dpi = s->dpi; is.high = s->ch - p.top; is.scroll = scroll; is.from = from; is.span = span; is.film = film_now;
    for (int i = 0; i < s->scene_count; i++) if (is_now(s, i)) is.now = is.now * 31 + i + 1;
    GdiFlush();
    if (stale || kept_size != size || memcmp(&is, &was, sizeof is)) {
        stale = 0;
        was = is;
        paint_still(s, &p);
        GdiFlush();
        if (kept_size != size) { free(kept); kept = malloc(size * 4); kept_size = kept ? size : 0; }
        if (kept) memcpy(kept, here, size * 4);
    } else memcpy(here, kept, size * 4);
    if (!s->frames) return;

    // Each comment in the middle of its frame.
    notes_rail(s, (Rail){{p.left, p.top, p.right, p.ruler}, from - 0.5, span_of(s), p.ruler - px(s, 5)});
    double x = x_of(s, &p, s->frame), per = per_frame(s, &p);
    RECT all = {p.left - px(s, 7), p.top, p.right + px(s, 7), s->ch};
    if (x > p.left - per && x <= p.right) {
        int at = (int)floor(x + 0.5), thick = px(s, 2);
        // Close up, the head is as wide as its frame.
        if (per > thick) fill(s, (RECT){p.left, p.top, p.right, s->ch}, at, p.ruler, (int)(x + per), p.bottom, LIGHT_RED, 0.22);
        fill(s, all, at, p.top + px(s, 3), at + thick, p.bottom, LIGHT_RED, 1);
        for (int k = 0, half = px(s, 6); k < half; k++) fill(s, all, at + thick / 2 - half + k, p.top + px(s, 3) + k, at + thick / 2 + half - k, p.top + px(s, 4) + k, LIGHT_RED, 1);
    }
    if (pointed >= 0) paint_peek(s, &p);
}
