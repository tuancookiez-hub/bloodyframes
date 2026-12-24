// Runs on the graphics card. Built to PTX by tools/kernel.py, which writes gpu_ptx.h.
#include "gpu_blend.h"
#define NONE 0xFFFFFFFFu
// A shape. For a disc, a..d turn pixels around its centre (x, y) into the unit circle. The colour is premultiplied,
// 0..255 with alpha 0..1.
// Bit 1 of `flags` asks for the even-odd rule, bit 2 for hard edges. With `shade` above 0 the colours come from
// that shade, counted from 1, faded by `al`.
typedef struct { float a, b, c, d, x, y, r, g, bl, al, flags, shade; } Item;
// A path in one tile. `count` holds the number of edges above 12 bits of winding at the tile's top left corner, plus 2048.
typedef struct { u32 item, first, count; } Fill;
// An edge's two ends inside its tile, x in the low half and y in the high, 4080 units to a pixel.
typedef struct { u32 from, to; } Edge;
// One entry of a tile's list, front to back: a kind in the top two bits, then the index of an item or a fill.
typedef struct { u32 entry, next; } Node;
enum { DISC, EDGES, WHOLE };
// Colours that change from pixel to pixel. For gradients `pixels` is a table of 4096 colours, `inv` takes pixels to t along x
// or to the unit circle, and (fx, fy, fr) is the focal circle. For pictures, u and v are the place in the picture times 2^32:
// at pixel (0, 0), what one pixel to the right adds, and what one down adds. A SHEET lies with its corner on pixel (u, v).
typedef struct { const u32 *pixels; u32 kind, spread, w, h; float inv[6], fx, fy, fr, spare; i64 u, v, du, dv, eu, ev; } Shade;
enum { LINEAR, RADIAL, NEAREST, SMOOTH, FINE, SHEET };
enum { PAD, REPEAT, REFLECT };

static float disc_cover(const Item *d, float fx, float fy) {
    float dx = fx - d->x, dy = fy - d->y;
    float u = d->a * dx + d->c * dy, v = d->b * dx + d->d * dy;
    float len = __nvvm_sqrt_rn_f(u * u + v * v);
    if (len <= 1e-6f) return 1;
    float gx = d->a * u + d->b * v, gy = d->c * u + d->d * v;
    return unit((1 - len) * len / __nvvm_sqrt_rn_f(gx * gx + gy * gy) + .5f);
}

// The covered area of the pixel at (x, y) in its tile. Each edge adds the winding it gives to the area on its right.
static float path_cover(const Fill *f, const Edge *restrict edges, float x, float y, int even_odd) {
    const float k = 1.f / 4080.f;
    float area = (float)(f->count & 4095) - 2048.f;
    const Edge *e = edges + f->first, *end = e + (f->count >> 12);
    for (; e != end; e++) {
        float y0 = (float)(e->from >> 16) * k - y, y1 = (float)(e->to >> 16) * k - y;
        float ya = unit(y0), yb = unit(y1), dy = yb - ya;
        if (dy == 0) continue;
        float x0 = (float)(e->from & 65535) * k - x, x1 = (float)(e->to & 65535) * k - x, slope = (x1 - x0) / (y1 - y0);
        float xa = x0 + (ya - y0) * slope, xb = x0 + (yb - y0) * slope;
        float l = low(xa, xb), r = high(xa, xb);
        if (l >= 1) continue;
        if (r <= 0) { area += dy; continue; }
        l -= 1e-6f;
        float in_l = high(l, 0), in_r = low(r, 1);
        area += dy * (in_r - l + .5f * (in_l * in_l - in_r * in_r)) / (r - l);
    }
    if (area < 0) area = -area;
    if (!even_odd) return low(area, 1);
    area -= 2.f * (float)(int)(area * .5f);
    return area > 1 ? 2 - area : area;
}

static u32 from_table(const u32 *table, u32 spread, float t) {
    if (spread == REPEAT) t -= __nvvm_floor_f(t);
    if (spread == REFLECT) { t -= 2 * __nvvm_floor_f(t * .5f); if (t > 1) t = 2 - t; }
    // Written so that a NaN lands on the first colour.
    return table[t > 0 ? t < 1 ? (u32)(t * 4095.f + .5f) : 4095 : 0];
}

// The largest circle between the focus (t = 0) and the unit circle (t = 1) that goes through a point has its colour. With the
// focus outside, some points have none and stay clear.
static u32 radial(const Shade *s, float x, float y) {
    float t = __nvvm_sqrt_rn_f(x * x + y * y);
    if (s->fx != 0 || s->fy != 0 || s->fr != 0) {
        float dr = 1 - s->fr, a = s->fx * s->fx + s->fy * s->fy - dr * dr;
        float dx = x - s->fx, dy = y - s->fy, b = s->fr * dr - dx * s->fx - dy * s->fy, c = dx * dx + dy * dy - s->fr * s->fr, k = b * b - a * c;
        if (k < 0) return 0;
        if (a < 1e-6f && a > -1e-6f) t = c / (2 * b);
        else {
            float root = __nvvm_sqrt_rn_f(k), one = (b + root) / a, two = (b - root) / a;
            t = high(one, two);
            if (s->fr + t * dr < 0) t = low(one, two);
        }
        if (!(s->fr + t * dr >= 0)) return 0;
    }
    return from_table(s->pixels, s->spread, t);
}

static u32 held(int v, int n, u32 wrap) {
    if (v >= 0 && v < n) return (u32)v;
    if (wrap) { v %= n; return (u32)(v < 0 ? v + n : v); }
    return v < 0 ? 0 : (u32)(n - 1);
}
// A blend of two colours, `k` out of 256 of the second.
static u32 between(u32 a, u32 b, u32 k) {
    u32 rb = (a & 0xFF00FFu) * (256 - k) + (b & 0xFF00FFu) * k + 0x800080u;
    u32 ag = (a >> 8 & 0xFF00FFu) * (256 - k) + (b >> 8 & 0xFF00FFu) * k + 0x800080u;
    return (rb >> 8 & 0xFF00FFu) | (ag & 0xFF00FF00u);
}
static u32 soft_at(const Shade *s, i64 u, i64 v) {
    int iu = (int)(u >> 32), iv = (int)(v >> 32);
    u32 ku = (u32)(u >> 24) & 255, kv = (u32)(v >> 24) & 255;
    u32 left = held(iu, s->w, s->spread), right = held(iu + 1, s->w, s->spread), top = held(iv, s->h, s->spread) * s->w, bottom = held(iv + 1, s->h, s->spread) * s->w;
    return between(between(s->pixels[top + left], s->pixels[top + right], ku), between(s->pixels[bottom + left], s->pixels[bottom + right], ku), kv);
}

static u32 shade_at(const Shade *s, u32 px, u32 py) {
    if (s->kind == SHEET) {
        int x = (int)px - (int)s->u, y = (int)py - (int)s->v;
        return x >= 0 && y >= 0 && x < (int)s->w && y < (int)s->h ? s->pixels[(u32)y * s->w + (u32)x] : 0;
    }
    if (s->kind <= RADIAL) {
        float x = s->inv[0] * px + s->inv[2] * py + s->inv[4];
        return s->kind == LINEAR ? from_table(s->pixels, s->spread, x) : radial(s, x, s->inv[1] * px + s->inv[3] * py + s->inv[5]);
    }
    i64 u = s->u + s->du * px + s->eu * py, v = s->v + s->dv * px + s->ev * py;
    if (s->kind == NEAREST) return s->pixels[held((int)(v >> 32), s->h, s->spread) * s->w + held((int)(u >> 32), s->w, s->spread)];
    if (s->kind == SMOOTH) return soft_at(s, u, v);
    // Shrunk by less than half: four looks to a pixel.
    i64 au = s->du / 4, av = s->dv / 4, bu = s->eu / 4, bv = s->ev / 4;
    return between(between(soft_at(s, u - au - bu, v - av - bv), soft_at(s, u + au - bu, v + av - bv), 128),
                   between(soft_at(s, u - au + bu, v - av + bv), soft_at(s, u + au + bu, v + av + bv), 128), 128);
}

K bf_draw(u32 *restrict img, const u32 *restrict heads, const Node *restrict nodes, const Item *restrict items, const Fill *restrict fills,
          const Edge *restrict edges, const Shade *restrict shades, u32 w, u32 h, u32 cols, u32 back, u32 fresh) {
    u32 px = PX, py = PY;
    if (px >= w || py >= h) return;
    // `left` is how much still shows through what has been drawn so far.
    float r = 0, g = 0, b = 0, left = 1;
    for (u32 n = heads[(py >> 4) * cols + (px >> 4)]; n != NONE; n = nodes[n].next) {
        u32 at = nodes[n].entry & 0x3FFFFFFFu, kind = nodes[n].entry >> 30;
        const Item *it = items + (kind == EDGES ? fills[at].item : at);
        float cov = 1, al = it->al;
        if (kind == DISC) cov = disc_cover(it, px + .5f, py + .5f);
        else if (kind == EDGES) {
            u32 flags = (u32)it->flags;
            cov = path_cover(fills + at, edges, (float)(px & 15), (float)(py & 15), flags & 1);
            if (flags & 2) cov = cov >= .5f;
        }
        if (cov <= 0) continue;
        float k = left * cov;
        if (it->shade > 0) {
            u32 c = shade_at(shades + ((u32)it->shade - 1), px, py);
            if (!(c >> 24)) continue;
            k *= al;
            r += k * (c & 255); g += k * (c >> 8 & 255); b += k * (c >> 16 & 255);
            al *= (c >> 24) / 255.f;
        } else { r += k * it->r; g += k * it->g; b += k * it->bl; }
        left *= 1 - cov * al;
        if (left < .002f) { left = 0; break; }
    }
    u32 at = py * w + px;
    if (!fresh) back = img[at];
    img[at] = pack(r + left * (back & 255), g + left * (back >> 8 & 255), b + left * (back >> 16 & 255), 1 - left + left * (back >> 24) / 255.f);
}

// Multiplies a sheet by the alpha of another of the same size, or by its luminance, which has the alpha in it already.
K bf_matte(u32 *restrict img, const u32 *restrict matte, u32 w, u32 h, u32 luminance) {
    u32 px = PX, py = PY;
    if (px >= w || py >= h) return;
    u32 at = py * w + px, m = matte[at];
    img[at] = faded(img[at], luminance ? ((m & 255) * 54 + (m >> 8 & 255) * 183 + (m >> 16 & 255) * 19 + 128) >> 8 : m >> 24);
}

// Lays the part of `top` that starts at (x, y) and is as large as the launch over the part of `img` that starts at (ix, iy).
K bf_blend(u32 *restrict img, u32 iw, u32 ix, u32 iy, const u32 *restrict top, u32 tw, u32 x, u32 y, u32 w, u32 h, u32 alpha, u32 mode) {
    u32 px = PX, py = PY;
    if (px >= w || py >= h) return;
    u32 at = (py + iy) * iw + px + ix;
    img[at] = blend(mode, img[at], faded(top[(py + y) * tw + px + x], alpha));
}

// Copies the part of `from` that starts at (x, y) into a sheet of its own.
K bf_part(u32 *restrict to, const u32 *restrict from, u32 fw, u32 x, u32 y, u32 w, u32 h) {
    u32 px = PX, py = PY;
    if (px < w && py < h) to[py * w + px] = from[(py + y) * fw + px + x];
}

// Half the size, each pixel the mean of four.
K bf_halve(u32 *restrict to, const u32 *restrict from, u32 fw, u32 fh, u32 w, u32 h) {
    u32 px = PX, py = PY;
    if (px >= w || py >= h) return;
    const u32 *p = from + py * 2 * fw + px * 2;
    u32 across = fw > 1, down = fh > 1 ? fw : 0, a = p[0], b = p[across], c = p[down], d = p[down + across], m = 0xFF00FFu;
    u32 rb = (a & m) + (b & m) + (c & m) + (d & m) + 0x20002u, ag = (a >> 8 & m) + (b >> 8 & m) + (c >> 8 & m) + (d >> 8 & m) + 0x20002u;
    to[py * w + px] = (rb >> 2 & m) | (ag >> 2 & m) << 8;
}

// Colour difference of 4:2:0 at a pixel, times eight. The nearer row counts three times the other, and samples sit on even pixels.
static int widened(const u8 *c, u32 cw, u32 near, u32 far, u32 px) {
    u32 x = px / 2, next = px & 1 && x + 1 < cw ? x + 1 : x;
    return c[near * cw + x] * 3 + c[far * cw + x] + c[near * cw + next] * 3 + c[far * cw + next] - 1024;
}
static u32 byte_from(int v) { v >>= 16; return v < 0 ? 0 : v > 255 ? 255 : (u32)v; }
// A video frame in limited-range 4:2:0 to opaque RGBA, as yuv.blood does it.
K bf_footage(u32 *restrict out, const u8 *restrict yuv, u32 w, u32 h, u32 hd) {
    u32 px = PX, py = PY;
    if (px >= w || py >= h) return;
    u32 cw = w / 2, ch = h / 2, near = py / 2, far = py & 1 ? (near + 1 < ch ? near + 1 : near) : (near ? near - 1 : 0);
    const u8 *us = yuv + w * h, *vs = us + cw * ch;
    int l = (yuv[py * w + px] - 16) * 76309 + 32768, u = widened(us, cw, near, far, px), v = widened(vs, cw, near, far, px);
    int rv = hd ? 14686 : 13075, gu = hd ? 1747 : 3209, gv = hd ? 4366 : 6660, bu = hd ? 17304 : 16525;
    out[py * w + px] = byte_from(l + rv * v) | byte_from(l - gu * u - gv * v) << 8 | byte_from(l + bu * u) << 16 | 0xFF000000u;
}

// Same weights and chroma siting as yuv.blood.
static inline int red(u32 p) { return p & 255; }
static inline int green(u32 p) { return p >> 8 & 255; }
static inline int blue(u32 p) { return p >> 16 & 255; }
static inline u8 luma(u32 p, u32 hd) { return (u8)(16 + (((hd ? 47 : 66) * red(p) + (hd ? 157 : 129) * green(p) + (hd ? 16 : 25) * blue(p) + 128) >> 8)); }
static inline u8 blueness(u32 p, u32 hd) { return (u8)(128 + ((112 * blue(p) - (hd ? 26 : 38) * red(p) - (hd ? 86 : 74) * green(p)) >> 8)); }
static inline u8 redness(u32 p, u32 hd) { return (u8)(128 + ((112 * red(p) - (hd ? 102 : 94) * green(p) - (hd ? 10 : 18) * blue(p)) >> 8)); }
K bf_yuv(const u32 *restrict img, u8 *restrict out, u32 w, u32 h, u32 hd) {
    u32 px = PX, py = PY;
    if (px >= w || py >= h) return;
    u32 p = img[py * w + px];
    out[py * w + px] = luma(p, hd);
    if ((px | py) & 1) return;
    u32 cw = w / 2, at = w * h + (py / 2) * cw + px / 2;
    out[at] = blueness(p, hd);
    out[at + cw * (h / 2)] = redness(p, hd);
}
// The same as the encoder on the card wants it: rows `pitch` bytes apart, and both colour differences side by side.
K bf_nv12(const u32 *restrict img, u8 *restrict out, u32 w, u32 h, u32 pitch, u32 hd) {
    u32 px = PX, py = PY;
    if (px >= w || py >= h) return;
    u32 p = img[py * w + px];
    out[py * pitch + px] = luma(p, hd);
    if ((px | py) & 1) return;
    u32 at = (h + py / 2) * pitch + px;
    out[at] = blueness(p, hd);
    out[at + 1] = redness(p, hd);
}
