// SVG filters on the graphics card. Built to PTX by tools/kernel.py, which writes gpu_filter_ptx.h.
//
// Every kernel takes the sheet it writes, up to two it reads, and its settings, which begin with a `Head`. The formulas are those
// of paint/effect.blood, paint/blur.blood and paint/layer.blood. Whole number arithmetic is the same to the bit.
#include "gpu_blend.h"

// Sizes of the sheet written and of the first one read, and the part of the result that is kept. The rest is clear.
typedef struct { int w, h, aw, ah, x0, y0, x1, y1; } Head;
#define FILTER(name, Settings) K name(u32 *restrict out, const u32 *restrict a, const u32 *restrict b, const Settings *restrict s)
// Begins a kernel that works out one pixel, (x, y), and stores it at `at`.
#define PIXEL \
    int x = (int)PX, y = (int)PY; \
    if (x >= s->head.w || y >= s->head.h) return; \
    u32 at = (u32)y * (u32)s->head.w + (u32)x; \
    if (x < s->head.x0 || y < s->head.y0 || x >= s->head.x1 || y >= s->head.y1) { out[at] = 0; return; }

static inline u32 lesser(u32 a, u32 b) { return a < b ? a : b; }
static inline u32 part(u32 px, int n) { return px >> (n * 8) & 255; }
static inline float root(float v) { return __nvvm_sqrt_rn_f(v); }
static inline float power(float v, float e) { return e == 0 ? 1 : v <= 0 ? 0 : __nvvm_ex2_approx_f(e * __nvvm_lg2_approx_f(v)); }

// The pixel at (x, y), clear outside.
static inline u32 seen(const u32 *a, int w, int h, int x, int y) { return x < 0 || y < 0 || x >= w || y >= h ? 0 : a[(u32)y * (u32)w + (u32)x]; }
static inline int held(int v, int n) { return v < 0 ? 0 : v < n ? v : n - 1; }
static inline int wrapped(int v, int n) { v %= n; return v < 0 ? v + n : v; }
// A blend of two colours, `k` out of 256 of the second.
static inline u32 between(u32 a, u32 b, u32 k) {
    u32 rb = (a & 0xFF00FFu) * (256 - k) + (b & 0xFF00FFu) * k + 0x800080u;
    u32 ag = (a >> 8 & 0xFF00FFu) * (256 - k) + (b >> 8 & 0xFF00FFu) * k + 0x800080u;
    return (rb >> 8 & 0xFF00FFu) | (ag & 0xFF00FF00u);
}

// Colours without their alpha multiplied in, and back.
static inline void straight(u32 px, u32 v[4]) {
    u32 k = px >> 24;
    for (int n = 0; n < 4; n++) v[n] = part(px, n);
    if (k == 255 || !k) return;
    for (int n = 0; n < 3; n++) v[n] = lesser((v[n] * 255 + k / 2) / k, 255);
}
static inline u32 joined(u32 r, u32 g, u32 b, u32 a) { return (faded(r | g << 8 | b << 16, a) & 0xFFFFFFu) | a << 24; }
// Premultiplied channels to a pixel; no colour may exceed its alpha.
static inline u32 packed(const u32 v[4]) { return lesser(v[0], v[3]) | lesser(v[1], v[3]) << 8 | lesser(v[2], v[3]) << 16 | v[3] << 24; }

// Moves a picture by whole pixels and 256ths. With another size or `keep` it also cuts.
typedef struct { Head head; int x, y; u32 right, below, mask; } Shift;
FILTER(bf_shift, Shift) {
    PIXEL
    int w = s->head.aw, h = s->head.ah, u = x + s->x, v = y + s->y;
    u32 px = seen(a, w, h, u, v);
    if (s->right | s->below)
        px = between(between(px, seen(a, w, h, u + 1, v), s->right), between(seen(a, w, h, u, v + 1), seen(a, w, h, u + 1, v + 1), s->right), s->below);
    out[at] = px & s->mask;
}

typedef struct { Head head; u32 color; } Flood;
FILTER(bf_flood, Flood) { PIXEL out[at] = s->color; }

// Four tables of 256 bytes, for colours without alpha multiplied in.
typedef struct { Head head; u8 table[1024]; } Curves;
FILTER(bf_curves, Curves) {
    PIXEL
    u32 v[4];
    straight(a[at], v);
    out[at] = joined(s->table[v[0]], s->table[256 + v[1]], s->table[512 + v[2]], s->table[768 + v[3]]);
}

typedef struct { Head head; float m[20]; } Matrix;
FILTER(bf_matrix, Matrix) {
    PIXEL
    u32 v[4], o[4];
    straight(a[at], v);
    for (int n = 0; n < 4; n++) {
        const float *m = s->m + n * 5;
        o[n] = level((m[0] * (float)v[0] + m[1] * (float)v[1] + m[2] * (float)v[2] + m[3] * (float)v[3]) / 255.f + m[4]);
    }
    out[at] = joined(o[0], o[1], o[2], o[3]);
}

// `a` in front of `b`.
typedef struct { Head head; u32 mode; } Mode;
FILTER(bf_blend, Mode) { PIXEL out[at] = blend(s->mode, b[at], a[at]); }

// In the order of `Mixing` in paint/effect.blood.
FILTER(bf_compose, Mode) {
    PIXEL
    u32 top = a[at], under = b[at], kt = top >> 24, ku = under >> 24;
    switch (s->mode) {
    case 0: out[at] = over(under, top); break;
    case 1: out[at] = faded(top, ku); break;
    case 2: out[at] = faded(top, 255 - ku); break;
    case 3: out[at] = faded(top, ku) + faded(under, 255 - kt); break;
    case 4: out[at] = faded(top, 255 - ku) + faded(under, 255 - kt); break;
    default: out[at] = blend(PLUS_LIGHTER, under, top);
    }
}

typedef struct { Head head; float k1, k2, k3, k4; } Arithmetic;
FILTER(bf_arithmetic, Arithmetic) {
    PIXEL
    u32 v[4];
    for (int n = 0; n < 4; n++) {
        float p = (float)part(a[at], n) / 255.f, q = (float)part(b[at], n) / 255.f;
        v[n] = level(s->k1 * p * q + s->k2 * p + s->k3 * q + s->k4);
    }
    out[at] = packed(v);
}

// The alpha of `a` in one colour, with `b` on top.
FILTER(bf_shadow, Flood) { PIXEL out[at] = over(faded(s->color, a[at] >> 24), b[at]); }

// The larger (or with `thin` the smaller) of each byte at (x, y) and at (x + dx, y + dy), both moved by (sx, sy). Windows double in
// size from step to step, so the radius hardly matters.
typedef struct { Head head; int sx, sy, dx, dy, thin; } Grow;
FILTER(bf_grow, Grow) {
    PIXEL
    int u = x + s->sx, v = y + s->sy;
    u32 p = seen(a, s->head.aw, s->head.ah, u, v), q = seen(a, s->head.aw, s->head.ah, u + s->dx, v + s->dy), o = 0;
    for (int n = 0; n < 4; n++) { u32 k = part(p, n), l = part(q, n); o |= ((k > l) != s->thin ? k : l) << (n * 8); }
    out[at] = o;
}

// A small blur along (dx, dy), with the real kernel.
typedef struct { Head head; int dx, dy, radius; float taps[]; } Taps;
FILTER(bf_taps, Taps) {
    PIXEL
    float v[4] = {0, 0, 0, 0};
    for (int k = 0; k <= 2 * s->radius; k++) {
        u32 px = seen(a, s->head.aw, s->head.ah, x + (k - s->radius) * s->dx, y + (k - s->radius) * s->dy);
        for (int n = 0; n < 4; n++) v[n] += (float)part(px, n) * s->taps[k];
    }
    out[at] = (u32)(v[0] + .5f) | (u32)(v[1] + .5f) << 8 | (u32)(v[2] + .5f) << 16 | (u32)(v[3] + .5f) << 24;
}

// A large blur: three running averages of `d`, `d` and `last` pixels along each line, in one go. A running sum is a difference
// followed by adding up. The three differences together need six pixels, and the adding up only the three sums so far, `Sums`.
// It wraps around, but the end result fits, so it is exact.
//
// Each line is cut into pieces of 64. bf_sums adds up every piece as if it were the first, bf_chain goes over the pieces of a line to
// find the sums each really starts with, and bf_box goes over them again from there and writes the pixels.
enum { PIECE = 64 };
typedef struct { Head head; int n, lines, along, across, d, last, radius, pieces; float scale; } Box;
typedef struct { u32 v[12]; } Sums;
static inline u32 tap(const u32 *a, const Box *s, int line, int t) { return t < 0 || t >= s->n ? 0 : a[line * s->across + t * s->along]; }
static inline void add_up(Sums *k, const u32 *a, const Box *s, int line, int t) {
    int d = s->d, e = s->last;
    u32 p = tap(a, s, line, t), q = tap(a, s, line, t - d), r = tap(a, s, line, t - 2 * d);
    u32 u = tap(a, s, line, t - e), v = tap(a, s, line, t - d - e), w = tap(a, s, line, t - 2 * d - e);
    for (int n = 0; n < 4; n++) {
        k->v[n] += part(p, n) - 2 * part(q, n) + part(r, n) - part(u, n) + 2 * part(v, n) - part(w, n);
        k->v[4 + n] += k->v[n];
        k->v[8 + n] += k->v[4 + n];
    }
}
FILTER(bf_sums, Box) {
    int line = (int)PX, piece = (int)PY;
    if (line >= s->lines || piece >= s->pieces) return;
    Sums k = {{0}};
    for (int t = piece * PIECE; t < (piece + 1) * PIECE; t++) add_up(&k, a, s, line, t);
    for (int n = 0; n < 12; n++) out[(piece * 12 + n) * s->lines + line] = k.v[n];
}
FILTER(bf_chain, Box) {
    int line = (int)PX;
    if (line >= s->lines || PY) return;
    Sums k = {{0}};
    for (int piece = 0; piece < s->pieces; piece++) {
        for (int n = 0; n < 12; n++) out[(piece * 12 + n) * s->lines + line] = k.v[n];
        for (int n = 0; n < 4; n++) {
            u32 one = k.v[n], two = k.v[4 + n];
            k.v[n] += a[(piece * 12 + n) * s->lines + line];
            k.v[4 + n] += PIECE * one + a[(piece * 12 + 4 + n) * s->lines + line];
            k.v[8 + n] += PIECE * two + PIECE * (PIECE + 1) / 2 * one + a[(piece * 12 + 8 + n) * s->lines + line];
        }
    }
}
FILTER(bf_box, Box) {
    int line = (int)PX, piece = (int)PY;
    if (line >= s->lines || piece >= s->pieces) return;
    Sums k;
    for (int n = 0; n < 12; n++) k.v[n] = b[(piece * 12 + n) * s->lines + line];
    int end = (piece + 1) * PIECE;
    if (end > s->n + s->radius) end = s->n + s->radius;
    int side = s->along != 1, from = side ? s->head.y0 : s->head.x0, to = side ? s->head.y1 : s->head.x1;
    int kept = side ? line >= s->head.x0 && line < s->head.x1 : line >= s->head.y0 && line < s->head.y1;
    for (int t = piece * PIECE; t < end; t++) {
        add_up(&k, a, s, line, t);
        // The sums end where they look, so the middle of the window is `radius` back.
        int i = t - s->radius;
        if (i < 0) continue;
        u32 o = 0;
        if (kept && i >= from && i < to) for (int n = 0; n < 4; n++) o |= (u32)((float)k.v[8 + n] * s->scale + .5f) << (n * 8);
        out[line * s->across + i * s->along] = o;
    }
}

// Half the size, each pixel the mean of four, and twice the size, smoothly. For blurs so wide that the sums would not fit.
typedef struct { Head head; } Plain;
FILTER(bf_halve, Plain) {
    PIXEL
    u32 right = s->head.aw > 1, below = s->head.ah > 1 ? (u32)s->head.aw : 0, from = 2 * (u32)y * (u32)s->head.aw + 2 * (u32)x, m = 0xFF00FFu;
    u32 p = a[from], q = a[from + right], r = a[from + below], t = a[from + below + right];
    u32 rb = (p & m) + (q & m) + (r & m) + (t & m) + 0x20002u, ag = (p >> 8 & m) + (q >> 8 & m) + (r >> 8 & m) + (t >> 8 & m) + 0x20002u;
    out[at] = (rb >> 2 & m) | (ag >> 2 & m) << 8;
}
FILTER(bf_double, Plain) {
    PIXEL
    // In 65536ths of a pixel.
    int w = s->head.aw, h = s->head.ah, u = x * 32768 - 16384, v = y * 32768 - 16384;
    int l = held(u >> 16, w), r = held((u >> 16) + 1, w), t = held(v >> 16, h) * w, o = held((v >> 16) + 1, h) * w;
    u32 ku = (u32)(u >> 8 & 255), kv = (u32)(v >> 8 & 255);
    out[at] = between(between(a[t + l], a[t + r], ku), between(a[o + l], a[o + r], ku), kv);
}

typedef struct { Head head; double x, y; u32 across, down; } Displace;
FILTER(bf_displace, Displace) {
    PIXEL
    u32 v[4];
    straight(b[at], v);
    double u = __builtin_floor(x + .5 + s->x * (v[s->across & 3] / 255. - .5)), w = __builtin_floor(y + .5 + s->y * (v[s->down & 3] / 255. - .5));
    out[at] = u >= 0 && w >= 0 && u < s->head.aw && w < s->head.ah ? a[(u32)w * (u32)s->head.aw + (u32)u] : 0;
}

typedef struct { Head head; int x, y, w, h; } Tile;
FILTER(bf_tile, Tile) { PIXEL out[at] = a[(s->y + wrapped(y - s->y, s->h)) * s->head.aw + s->x + wrapped(x - s->x, s->w)]; }

// feTurbulence. Places are doubles, because fine octaves lie far from zero.
typedef struct { Head head; double x, y, a, b, c, d, fx, fy; int octaves, fractal, stitch, sw, sh; u32 lattice[514]; float slopes[2048]; } Noise;
static inline float lerp(float a, float b, float k) { return a + (b - a) * k; }
static inline float slope(const Noise *s, int channel, u32 cell, float x, float y) {
    u32 k = ((u32)channel * 256 + s->lattice[cell]) * 2;
    return x * s->slopes[k] + y * s->slopes[k + 1];
}
FILTER(bf_noise, Noise) {
    PIXEL
    double u = (s->x + s->a * x + s->c * y) * s->fx, v = (s->y + s->b * x + s->d * y) * s->fy;
    float sum[4] = {0, 0, 0, 0}, weight = 1;
    // Where tiles wrap when stitching.
    i64 sw = s->sw, sh = s->sh, ex = 4096 + sw, ey = 4096 + sh;
    for (int o = 0; o < s->octaves; o++) {
        double tx = u + 4096, ty = v + 4096, cx = __builtin_floor(tx), cy = __builtin_floor(ty);
        i64 bx = (i64)cx, by = (i64)cy, bx1 = bx + 1, by1 = by + 1;
        float rx = (float)(tx - cx), ry = (float)(ty - cy);
        if (s->stitch) {
            if (bx >= ex) bx -= sw;
            if (bx1 >= ex) bx1 -= sw;
            if (by >= ey) by -= sh;
            if (by1 >= ey) by1 -= sh;
        }
        u32 i = s->lattice[bx & 255], j = s->lattice[bx1 & 255], top = (u32)(by & 255), below = (u32)(by1 & 255);
        float kx = rx * rx * (3 - 2 * rx), ky = ry * ry * (3 - 2 * ry);
        for (int n = 0; n < 4; n++) {
            float p = lerp(slope(s, n, i + top, rx, ry), slope(s, n, j + top, rx - 1, ry), kx);
            float q = lerp(slope(s, n, i + below, rx, ry - 1), slope(s, n, j + below, rx - 1, ry - 1), kx);
            float k = lerp(p, q, ky);
            sum[n] += (s->fractal || k > 0 ? k : -k) * weight;
        }
        u *= 2; v *= 2; weight *= .5f;
        sw *= 2; sh *= 2; ex = ex * 2 - 4096; ey = ey * 2 - 4096;
    }
    u32 c[4];
    for (int n = 0; n < 4; n++) c[n] = level(s->fractal ? (sum[n] + 1) * .5f : sum[n]);
    out[at] = joined(c[0], c[1], c[2], c[3]);
}

// The alpha of `a` is a relief lit by a lamp: 0 far away, 1 at a point, 2 a spot. `shine` is negative for a dull surface.
typedef struct { Head head; int lamp; float x, y, z, dx, dy, dz, focus, edge, surface, strength, shine, color[3]; } Light;
static inline float height(const u32 *a, const Head *h, int x, int y) { return (float)(a[held(y, h->ah) * h->aw + held(x, h->aw)] >> 24) / 255.f; }
FILTER(bf_light, Light) {
    PIXEL
    const Head *h = &s->head;
    float gx = 0, gy = 0;
    for (int i = -1; i < 2; i++) {
        float k = i ? .25f : .5f;
        gx += k * (height(a, h, x + 1, y + i) - height(a, h, x - 1, y + i));
        gy += k * (height(a, h, x + i, y + 1) - height(a, h, x + i, y - 1));
    }
    float nx = -s->surface * gx, ny = -s->surface * gy, nn = root(nx * nx + ny * ny + 1);
    float lx = s->x, ly = s->y, lz = s->z;
    if (s->lamp) { lx -= (float)x + .5f; ly -= (float)y + .5f; lz -= s->surface * height(a, h, x, y); }
    float ln = root(lx * lx + ly * ly + lz * lz), power_of_lamp = 1, amount;
    if (ln > 0) { lx /= ln; ly /= ln; lz /= ln; }
    if (s->lamp == 2) {
        float c = -(lx * s->dx + ly * s->dy + lz * s->dz);
        power_of_lamp = c <= 0 || c < s->edge ? 0 : power(c, s->focus);
    }
    if (s->shine >= 0) {
        float hz = lz + 1, hn = root(lx * lx + ly * ly + hz * hz);
        amount = power(hn > 0 ? high((nx * lx + ny * ly + hz) / (nn * hn), 0) : 0, s->shine);
    } else amount = high((nx * lx + ny * ly + lz) / nn, 0);
    amount *= s->strength * power_of_lamp;
    u32 r = level(amount * s->color[0]), g = level(amount * s->color[1]), bl = level(amount * s->color[2]), top = r > g ? r : g;
    out[at] = r | g << 8 | bl << 16 | (s->shine < 0 ? 255u : top > bl ? top : bl) << 24;
}

// `edge` says what lies outside: 0 nothing, 1 the nearest pixel, 2 the other side.
typedef struct { Head head; int cols, rows, tx, ty, edge, keep_alpha; float bias, kernel[]; } Convolve;
FILTER(bf_convolve, Convolve) {
    PIXEL
    int w = s->head.aw, h = s->head.ah;
    float sum[4] = {0, 0, 0, 0};
    u32 v[4];
    for (int j = 0; j < s->rows; j++) for (int i = 0; i < s->cols; i++) {
        float k = s->kernel[(s->rows - 1 - j) * s->cols + s->cols - 1 - i];
        if (k == 0) continue;
        int u = x - s->tx + i, t = y - s->ty + j;
        if (s->edge == 1) { u = held(u, w); t = held(t, h); }
        if (s->edge == 2) { u = wrapped(u, w); t = wrapped(t, h); }
        u32 px = seen(a, w, h, u, t);
        if (s->keep_alpha) straight(px, v); else for (int n = 0; n < 4; n++) v[n] = part(px, n);
        for (int n = 0; n < 4; n++) sum[n] += (float)v[n] * k;
    }
    for (int n = 0; n < 4; n++) v[n] = level(sum[n] / 255.f + s->bias);
    out[at] = s->keep_alpha ? joined(v[0], v[1], v[2], a[at] >> 24) : packed(v);
}
