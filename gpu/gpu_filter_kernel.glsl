// SVG filters on the graphics card. gpu_both.glsl says how kernels are written, tools/kernel.py builds them.
//
// Every kernel takes the sheet it writes, up to two it reads, and its settings, which begin with a `Head`. The formulas are those
// of paint/effect.blood, paint/blur.blood and paint/layer.blood. Whole number arithmetic is the same to the bit.
#include "gpu_blend.glsl"

// Sizes of the sheet written and of the first one read, and the part of the result that is kept. The rest is clear.
struct Head { int w, h, aw, ah, x0, y0, x1, y1; };
// Begins a kernel that works out one pixel, (x, y), and stores it at `at`.
#define PIXEL \
    int x = int(PX), y = int(PY); \
    if (x >= s.head.w || y >= s.head.h) return; \
    uint at = uint(y) * uint(s.head.w) + uint(x); \
    if (x < s.head.x0 || y < s.head.y0 || x >= s.head.x1 || y >= s.head.y1) { to.at[at] = 0u; return; }

// Four channels, colours first.
struct Four { uint v[4]; };
struct Sum { float v[4]; };

inline uint part(uint px, int n) { return px >> (n * 8) & 255u; }
inline float power(float v, float e) { return e == 0.f ? 1.f : v <= 0.f ? 0.f : exp2(e * log2(v)); }

// The pixel at (x, y), clear outside.
inline uint seen(Words a, int w, int h, int x, int y) { return x < 0 || y < 0 || x >= w || y >= h ? 0u : a.at[uint(y) * uint(w) + uint(x)]; }

inline Four parts(uint px) {
    Four c;
    for (int n = 0; n < 4; n++) c.v[n] = part(px, n);
    return c;
}
// Colours without their alpha multiplied in, and back.
inline Four straight(uint px) {
    Four c = parts(px);
    uint k = c.v[3];
    if (k == 255u || k == 0u) return c;
    for (int n = 0; n < 3; n++) c.v[n] = min((c.v[n] * 255u + k / 2u) / k, 255u);
    return c;
}
inline uint joined(uint r, uint g, uint b, uint a) { return (faded(r | g << 8 | b << 16, a) & 0xFFFFFFu) | a << 24; }
// Premultiplied channels to a pixel; no colour may exceed its alpha.
inline uint packed(Four c) { return min(c.v[0], c.v[3]) | min(c.v[1], c.v[3]) << 8 | min(c.v[2], c.v[3]) << 16 | c.v[3] << 24; }

// Moves a picture by whole pixels and 256ths. With another size or `keep` it also cuts.
RECORD(Shift) { Head head; int x, y; uint right, below, mask; };
KERNEL bf_shift(Words to, Words a, Words b, Shift s) {
    PIXEL
    int w = s.head.aw, h = s.head.ah, u = x + s.x, v = y + s.y;
    uint px = seen(a, w, h, u, v);
    if ((s.right | s.below) != 0u)
        px = between(between(px, seen(a, w, h, u + 1, v), s.right), between(seen(a, w, h, u, v + 1), seen(a, w, h, u + 1, v + 1), s.right), s.below);
    to.at[at] = px & s.mask;
}

RECORD(Flood) { Head head; uint color; };
KERNEL bf_flood(Words to, Words a, Words b, Flood s) { PIXEL to.at[at] = s.color; }

// Four tables of 256 bytes, for colours without alpha multiplied in.
RECORD(Curves) { Head head; uint table[256]; };
inline uint bent(Curves s, uint table, uint v) { return s.table[table * 64u + (v >> 2)] >> ((v & 3u) * 8u) & 255u; }
KERNEL bf_curves(Words to, Words a, Words b, Curves s) {
    PIXEL
    Four c = straight(a.at[at]);
    to.at[at] = joined(bent(s, 0u, c.v[0]), bent(s, 1u, c.v[1]), bent(s, 2u, c.v[2]), bent(s, 3u, c.v[3]));
}

RECORD(Matrix) { Head head; float m[20]; };
KERNEL bf_matrix(Words to, Words a, Words b, Matrix s) {
    PIXEL
    Four c = straight(a.at[at]), o;
    for (int n = 0; n < 4; n++)
        o.v[n] = level((s.m[n * 5] * float(c.v[0]) + s.m[n * 5 + 1] * float(c.v[1]) + s.m[n * 5 + 2] * float(c.v[2]) + s.m[n * 5 + 3] * float(c.v[3])) / 255.f + s.m[n * 5 + 4]);
    to.at[at] = joined(o.v[0], o.v[1], o.v[2], o.v[3]);
}

// `a` in front of `b`.
RECORD(Mode) { Head head; uint mode; };
KERNEL bf_mode(Words to, Words a, Words b, Mode s) { PIXEL to.at[at] = blend(s.mode, b.at[at], a.at[at]); }

// In the order of `Mixing` in paint/effect.blood.
KERNEL bf_compose(Words to, Words a, Words b, Mode s) {
    PIXEL
    uint top = a.at[at], under = b.at[at], kt = top >> 24, ku = under >> 24, px;
    switch (s.mode) {
    case 0u: px = over(under, top); break;
    case 1u: px = faded(top, ku); break;
    case 2u: px = faded(top, 255u - ku); break;
    case 3u: px = faded(top, ku) + faded(under, 255u - kt); break;
    case 4u: px = faded(top, 255u - ku) + faded(under, 255u - kt); break;
    default: px = blend(PLUS_LIGHTER, under, top);
    }
    to.at[at] = px;
}

RECORD(Arithmetic) { Head head; float k1, k2, k3, k4; };
KERNEL bf_arithmetic(Words to, Words a, Words b, Arithmetic s) {
    PIXEL
    Four c;
    for (int n = 0; n < 4; n++) {
        float p = float(part(a.at[at], n)) / 255.f, q = float(part(b.at[at], n)) / 255.f;
        c.v[n] = level(s.k1 * p * q + s.k2 * p + s.k3 * q + s.k4);
    }
    to.at[at] = packed(c);
}

// The alpha of `a` in one colour, with `b` on top.
KERNEL bf_shadow(Words to, Words a, Words b, Flood s) { PIXEL to.at[at] = over(faded(s.color, a.at[at] >> 24), b.at[at]); }

// The larger (or with `thin` the smaller) of each byte at (x, y) and at (x + dx, y + dy), both moved by (sx, sy). Windows double in
// size from step to step, so the radius hardly matters.
RECORD(Grow) { Head head; int sx, sy, dx, dy, thin; };
KERNEL bf_grow(Words to, Words a, Words b, Grow s) {
    PIXEL
    int u = x + s.sx, v = y + s.sy;
    uint p = seen(a, s.head.aw, s.head.ah, u, v), q = seen(a, s.head.aw, s.head.ah, u + s.dx, v + s.dy), px = 0u;
    for (int n = 0; n < 4; n++) { uint k = part(p, n), l = part(q, n); px |= (s.thin != 0 ? min(k, l) : max(k, l)) << (n * 8); }
    to.at[at] = px;
}

// A small blur along (dx, dy), with the real kernel.
RECORD(Taps) { Head head; int dx, dy, radius; float taps[]; };
KERNEL bf_taps(Words to, Words a, Words b, Taps s) {
    PIXEL
    Sum sum;
    for (int n = 0; n < 4; n++) sum.v[n] = 0.f;
    for (int k = 0; k <= 2 * s.radius; k++) {
        uint px = seen(a, s.head.aw, s.head.ah, x + (k - s.radius) * s.dx, y + (k - s.radius) * s.dy);
        for (int n = 0; n < 4; n++) sum.v[n] += float(part(px, n)) * s.taps[k];
    }
    to.at[at] = uint(sum.v[0] + .5f) | uint(sum.v[1] + .5f) << 8 | uint(sum.v[2] + .5f) << 16 | uint(sum.v[3] + .5f) << 24;
}

// A large blur: three running averages of `d`, `d` and `last` pixels along each line, in one go. A running sum is a difference
// followed by adding up. The three differences together need six pixels, and the adding up only the three sums so far, `Sums`.
// It wraps around, but the end result fits, so it is exact.
//
// Each line is cut into pieces of 64. bf_sums adds up every piece as if it were the first, bf_chain goes over the pieces of a line to
// find the sums each really starts with, and bf_box goes over them again from there and writes the pixels.
const int PIECE = 64;
struct Lines { int n, count, along, across, d, last; };
RECORD(Box) { Head head; Lines lines; int radius, pieces; float scale; };
struct Sums { uint v[12]; };
inline uint tap(Words a, Lines l, int line, int t) { return t < 0 || t >= l.n ? 0u : a.at[line * l.across + t * l.along]; }
inline void add_up(INOUT(Sums) k, Words a, Lines l, int line, int t) {
    uint p = tap(a, l, line, t), q = tap(a, l, line, t - l.d), r = tap(a, l, line, t - 2 * l.d);
    uint u = tap(a, l, line, t - l.last), v = tap(a, l, line, t - l.d - l.last), w = tap(a, l, line, t - 2 * l.d - l.last);
    for (int n = 0; n < 4; n++) {
        k.v[n] += part(p, n) - 2u * part(q, n) + part(r, n) - part(u, n) + 2u * part(v, n) - part(w, n);
        k.v[4 + n] += k.v[n];
        k.v[8 + n] += k.v[4 + n];
    }
}
KERNEL bf_sums(Words to, Words a, Words b, Box s) {
    int line = int(PX), piece = int(PY);
    Lines l = s.lines;
    if (line >= l.count || piece >= s.pieces) return;
    Sums k;
    for (int n = 0; n < 12; n++) k.v[n] = 0u;
    for (int t = piece * PIECE; t < (piece + 1) * PIECE; t++) add_up(k, a, l, line, t);
    for (int n = 0; n < 12; n++) to.at[(piece * 12 + n) * l.count + line] = k.v[n];
}
KERNEL bf_chain(Words to, Words a, Words b, Box s) {
    int line = int(PX), count = s.lines.count, pieces = s.pieces;
    if (line >= count || PY > 0u) return;
    const uint size = uint(PIECE);
    Sums k;
    for (int n = 0; n < 12; n++) k.v[n] = 0u;
    for (int piece = 0; piece < pieces; piece++) {
        for (int n = 0; n < 12; n++) to.at[(piece * 12 + n) * count + line] = k.v[n];
        for (int n = 0; n < 4; n++) {
            uint one = k.v[n], two = k.v[4 + n];
            k.v[n] += a.at[(piece * 12 + n) * count + line];
            k.v[4 + n] += size * one + a.at[(piece * 12 + 4 + n) * count + line];
            k.v[8 + n] += size * two + size * (size + 1u) / 2u * one + a.at[(piece * 12 + 8 + n) * count + line];
        }
    }
}
KERNEL bf_box(Words to, Words a, Words b, Box s) {
    int line = int(PX), piece = int(PY), radius = s.radius;
    Lines l = s.lines;
    if (line >= l.count || piece >= s.pieces) return;
    Sums k;
    for (int n = 0; n < 12; n++) k.v[n] = b.at[(piece * 12 + n) * l.count + line];
    bool rows = l.along == 1;
    int from = rows ? s.head.x0 : s.head.y0, end = rows ? s.head.x1 : s.head.y1;
    if (rows ? line < s.head.y0 || line >= s.head.y1 : line < s.head.x0 || line >= s.head.x1) end = from;
    float scale = s.scale;
    for (int t = piece * PIECE; t < min((piece + 1) * PIECE, l.n + radius); t++) {
        add_up(k, a, l, line, t);
        // The sums end where they look, so the middle of the window is `radius` back.
        int i = t - radius;
        if (i < 0) continue;
        uint px = 0u;
        if (i >= from && i < end) for (int n = 0; n < 4; n++) px |= uint(float(k.v[8 + n]) * scale + .5f) << (n * 8);
        to.at[line * l.across + i * l.along] = px;
    }
}

// Half the size, each pixel the mean of four, and twice the size, smoothly. For blurs so wide that the sums would not fit.
RECORD(Plain) { Head head; };
KERNEL bf_shrink(Words to, Words a, Words b, Plain s) {
    PIXEL
    uint right = s.head.aw > 1 ? 1u : 0u, below = s.head.ah > 1 ? uint(s.head.aw) : 0u, from = 2u * uint(y) * uint(s.head.aw) + 2u * uint(x);
    to.at[at] = mean(a.at[from], a.at[from + right], a.at[from + below], a.at[from + below + right]);
}
KERNEL bf_double(Words to, Words a, Words b, Plain s) {
    PIXEL
    // In 65536ths of a pixel.
    int w = s.head.aw, h = s.head.ah, u = x * 32768 - 16384, v = y * 32768 - 16384;
    int left = held(u >> 16, w), right = held((u >> 16) + 1, w), top = held(v >> 16, h) * w, below = held((v >> 16) + 1, h) * w;
    uint ku = uint(u >> 8 & 255), kv = uint(v >> 8 & 255);
    to.at[at] = between(between(a.at[top + left], a.at[top + right], ku), between(a.at[below + left], a.at[below + right], ku), kv);
}

// How far each value of a channel moves a pixel, across and down.
RECORD(Displace) { Head head; uint across, down; int right[256], below[256]; };
KERNEL bf_displace(Words to, Words a, Words b, Displace s) {
    PIXEL
    Four c = straight(b.at[at]);
    to.at[at] = seen(a, s.head.aw, s.head.ah, x + s.right[c.v[s.across & 3u]], y + s.below[c.v[s.down & 3u]]);
}

RECORD(Tile) { Head head; int x, y, w, h; };
KERNEL bf_tile(Words to, Words a, Words b, Tile s) { PIXEL to.at[at] = a.at[(s.y + wrapped(y - s.y, s.h)) * s.head.aw + s.x + wrapped(x - s.x, s.w)]; }

// feTurbulence. (x, y) is the place in the lattice of the first pixel, (a, b) what one to the right adds, and (c, d) what one down
// adds. Places have 32 bits behind the point, because each octave doubles what is left out.
RECORD(Noise) { Head head; Place x, y, a, b, c, d; int octaves, fractal, stitch, sw, sh; uint lattice[514]; float slopes[2048]; };
inline float lerp(float a, float b, float k) { return a + (b - a) * k; }
inline float slope(Noise s, uint channel, uint cell, float x, float y) {
    uint k = (channel * 256u + s.lattice[cell]) * 2u;
    return x * s.slopes[k] + y * s.slopes[k + 1u];
}
KERNEL bf_noise(Words to, Words a, Words b, Noise s) {
    PIXEL
    Place u = plus(s.x, plus(times(s.a, uint(x)), times(s.c, uint(y)))), v = plus(s.y, plus(times(s.b, uint(x)), times(s.d, uint(y))));
    Sum sum;
    for (int n = 0; n < 4; n++) sum.v[n] = 0.f;
    float weight = 1.f;
    // Where tiles wrap when stitching. All of this may go round at 2^32, which the lattice does not mind.
    uint sw = uint(s.sw), sh = uint(s.sh), ex = 4096u + sw, ey = 4096u + sh;
    for (int o = 0; o < s.octaves; o++) {
        uint left = u.whole + 4096u, top = v.whole + 4096u, right = left + 1u, below = top + 1u;
        float rx = float(u.rest) / 4294967296.f, ry = float(v.rest) / 4294967296.f;
        if (s.stitch != 0) {
            if (int(left) >= int(ex)) left -= sw;
            if (int(right) >= int(ex)) right -= sw;
            if (int(top) >= int(ey)) top -= sh;
            if (int(below) >= int(ey)) below -= sh;
        }
        uint i = s.lattice[left & 255u], j = s.lattice[right & 255u];
        top &= 255u; below &= 255u;
        float kx = rx * rx * (3.f - 2.f * rx), ky = ry * ry * (3.f - 2.f * ry);
        for (uint n = 0u; n < 4u; n++) {
            float p = lerp(slope(s, n, i + top, rx, ry), slope(s, n, j + top, rx - 1.f, ry), kx);
            float q = lerp(slope(s, n, i + below, rx, ry - 1.f), slope(s, n, j + below, rx - 1.f, ry - 1.f), kx);
            float k = lerp(p, q, ky);
            sum.v[n] += (s.fractal != 0 || k > 0.f ? k : -k) * weight;
        }
        u = plus(u, u); v = plus(v, v); weight *= .5f;
        sw *= 2u; sh *= 2u; ex = ex * 2u - 4096u; ey = ey * 2u - 4096u;
    }
    Four c;
    for (int n = 0; n < 4; n++) c.v[n] = level(s.fractal != 0 ? (sum.v[n] + 1.f) * .5f : sum.v[n]);
    to.at[at] = joined(c.v[0], c.v[1], c.v[2], c.v[3]);
}

// The alpha of `a` is a relief lit by a lamp: 0 far away, 1 at a point, 2 a spot. `shine` is negative for a dull surface.
RECORD(Light) { Head head; int lamp; float x, y, z, dx, dy, dz, focus, edge, surface, strength, shine, red, green, blue; };
inline float height(Words a, Head h, int x, int y) { return float(a.at[held(y, h.ah) * h.aw + held(x, h.aw)] >> 24) / 255.f; }
KERNEL bf_light(Words to, Words a, Words b, Light s) {
    PIXEL
    Head h = s.head;
    float gx = 0.f, gy = 0.f;
    for (int i = -1; i < 2; i++) {
        float k = i != 0 ? .25f : .5f;
        gx += k * (height(a, h, x + 1, y + i) - height(a, h, x - 1, y + i));
        gy += k * (height(a, h, x + i, y + 1) - height(a, h, x + i, y - 1));
    }
    float nx = -s.surface * gx, ny = -s.surface * gy, nn = sqrt(nx * nx + ny * ny + 1.f);
    float lx = s.x, ly = s.y, lz = s.z;
    if (s.lamp != 0) { lx -= float(x) + .5f; ly -= float(y) + .5f; lz -= s.surface * height(a, h, x, y); }
    float ln = sqrt(lx * lx + ly * ly + lz * lz), lamp = 1.f, amount;
    if (ln > 0.f) { lx /= ln; ly /= ln; lz /= ln; }
    if (s.lamp == 2) {
        float c = -(lx * s.dx + ly * s.dy + lz * s.dz);
        lamp = c <= 0.f || c < s.edge ? 0.f : power(c, s.focus);
    }
    if (s.shine >= 0.f) {
        float hz = lz + 1.f, hn = sqrt(lx * lx + ly * ly + hz * hz);
        amount = power(hn > 0.f ? max((nx * lx + ny * ly + hz) / (nn * hn), 0.f) : 0.f, s.shine);
    } else amount = max((nx * lx + ny * ly + lz) / nn, 0.f);
    amount *= s.strength * lamp;
    uint r = level(amount * s.red), g = level(amount * s.green), bl = level(amount * s.blue);
    to.at[at] = r | g << 8 | bl << 16 | (s.shine < 0.f ? 255u : max(r, max(g, bl))) << 24;
}

// `edge` says what lies outside: 0 nothing, 1 the nearest pixel, 2 the other side.
RECORD(Convolve) { Head head; int cols, rows, tx, ty, edge, keep_alpha; float bias, kernel[]; };
KERNEL bf_convolve(Words to, Words a, Words b, Convolve s) {
    PIXEL
    int w = s.head.aw, h = s.head.ah;
    Sum sum;
    for (int n = 0; n < 4; n++) sum.v[n] = 0.f;
    for (int j = 0; j < s.rows; j++) for (int i = 0; i < s.cols; i++) {
        float k = s.kernel[(s.rows - 1 - j) * s.cols + s.cols - 1 - i];
        if (k == 0.f) continue;
        int u = x - s.tx + i, t = y - s.ty + j;
        if (s.edge == 1) { u = held(u, w); t = held(t, h); }
        if (s.edge == 2) { u = wrapped(u, w); t = wrapped(t, h); }
        uint px = seen(a, w, h, u, t);
        Four c = parts(px);
        if (s.keep_alpha != 0) c = straight(px);
        for (int n = 0; n < 4; n++) sum.v[n] += float(c.v[n]) * k;
    }
    Four c;
    for (int n = 0; n < 4; n++) c.v[n] = level(sum.v[n] / 255.f + s.bias);
    to.at[at] = s.keep_alpha != 0 ? joined(c.v[0], c.v[1], c.v[2], a.at[at] >> 24) : packed(c);
}

// Colours looked up in a cube of `size` points along each side, 10 bits for each colour, see paint/grade.blood.
RECORD(Grade) { Head head; int size; uint points[]; };
KERNEL bf_grade(Words to, Words a, Words b, Grade s) {
    PIXEL
    Four c = straight(a.at[at]);
    int size = s.size, from[3];
    float rest[3];
    for (int n = 0; n < 3; n++) {
        float v = float(c.v[n]) * float(size - 1) / 255.f;
        from[n] = min(int(v), size - 2);
        rest[n] = v - float(from[n]);
    }
    int first = (from[2] * size + from[1]) * size + from[0];
    Sum sum;
    for (int n = 0; n < 4; n++) sum.v[n] = 0.f;
    for (int corner = 0; corner < 8; corner++) {
        int i = corner & 1, j = corner >> 1 & 1, k = corner >> 2;
        float share = (i != 0 ? rest[0] : 1.f - rest[0]) * (j != 0 ? rest[1] : 1.f - rest[1]) * (k != 0 ? rest[2] : 1.f - rest[2]);
        uint q = s.points[first + i + (j + k * size) * size];
        for (int n = 0; n < 3; n++) sum.v[n] += float(q >> (n * 10) & 1023u) * share;
    }
    to.at[at] = joined(level(sum.v[0] / 1023.f), level(sum.v[1] / 1023.f), level(sum.v[2] / 1023.f), c.v[3]);
}
