// Draws shapes and handles sheets on the graphics card. gpu_both.glsl says how kernels are written, tools/kernel.py builds them.
#include "gpu_blend.glsl"
const uint NONE = 0xFFFFFFFFu;
// A shape. For a disc, a..d turn pixels around its centre (x, y) into the unit circle. The colour is premultiplied,
// 0..255 with alpha 0..1.
// Bit 1 of `flags` asks for the even-odd rule, bit 2 for hard edges. With `shade` above 0 the colours come from
// that shade, counted from 1, faded by `al`.
struct Item { float a, b, c, d, x, y, r, g, bl, al, flags, shade; };
// A path in one tile. `count` holds the number of edges above 12 bits of winding at the tile's top left corner, plus 2048.
struct Fill { uint item, first, count; };
// An edge's two ends inside its tile, x in the low half and y in the high, 4080 units to a pixel.
struct Edge { uint from, to; };
// One entry of a tile's list, front to back: a kind in the top two bits, then the index of an item or a fill.
struct Node { uint entry, next; };
const uint DISC = 0u, EDGES = 1u, WHOLE = 2u;
// Colours that change from pixel to pixel. For gradients `pixels` is a table of 4096 colours, `inv` takes pixels to t along x
// or to the unit circle, and (fx, fy, fr) is the focal circle. For pictures, u and v are the place in the picture at pixel (0, 0),
// du and dv what one pixel to the right adds, and eu and ev what one down adds. A SHEET lies with its corner at (u, v).
struct Shade { Words pixels; uint kind, spread, w, h; float inv[6], fx, fy, fr, spare; Place u, v, du, dv, eu, ev; };
const uint LINEAR = 0u, RADIAL = 1u, NEAREST = 2u, SMOOTH = 3u, FINE = 4u, SHEET = 5u;
const uint PAD = 0u, REPEAT = 1u, REFLECT = 2u;
MEMORY(Items, Item, 4);
MEMORY(Fills, Fill, 4);
MEMORY(Edges, Edge, 4);
MEMORY(Nodes, Node, 4);
MEMORY(Shades, Shade, 8);

inline float disc_cover(Item d, float fx, float fy) {
    float dx = fx - d.x, dy = fy - d.y;
    float u = d.a * dx + d.c * dy, v = d.b * dx + d.d * dy;
    float len = sqrt(u * u + v * v);
    if (len <= 1e-6f) return 1.f;
    float gx = d.a * u + d.b * v, gy = d.c * u + d.d * v;
    return unit((1.f - len) * len / sqrt(gx * gx + gy * gy) + .5f);
}

// The covered area of the pixel at (x, y) in its tile. Each edge adds the winding it gives to the area on its right.
inline float path_cover(Fill f, Edges edges, float x, float y, bool even_odd) {
    const float k = 1.f / 4080.f;
    float area = float(f.count & 4095u) - 2048.f;
    for (uint n = f.first, end = f.first + (f.count >> 12); n != end; n++) {
        Edge e = edges.at[n];
        float y0 = float(e.from >> 16) * k - y, y1 = float(e.to >> 16) * k - y;
        float ya = unit(y0), yb = unit(y1), dy = yb - ya;
        if (dy == 0.f) continue;
        float x0 = float(e.from & 65535u) * k - x, x1 = float(e.to & 65535u) * k - x, slope = (x1 - x0) / (y1 - y0);
        float xa = x0 + (ya - y0) * slope, xb = x0 + (yb - y0) * slope;
        float l = min(xa, xb), r = max(xa, xb);
        if (l >= 1.f) continue;
        if (r <= 0.f) { area += dy; continue; }
        // Left of the pixel the edge counts whole, inside from where it is. An upright one gets a little width to divide by.
        l -= 1e-6f;
        float in_l = max(l, 0.f), in_r = min(r, 1.f);
        area += dy * (in_l - l + (in_r - in_l) * (1.f - .5f * (in_l + in_r))) / (r - l);
    }
    if (area < 0.f) area = -area;
    if (!even_odd) return min(area, 1.f);
    area -= 2.f * float(int(area * .5f));
    return area > 1.f ? 2.f - area : area;
}

inline uint from_table(Words table, uint spread, float t) {
    if (spread == REPEAT) t -= floor(t);
    if (spread == REFLECT) { t -= 2.f * floor(t * .5f); if (t > 1.f) t = 2.f - t; }
    // Written so that something that is not a number lands on the first colour, and never outside.
    return table.at[t > 0.f ? t < 1.f ? min(uint(t * 4095.f + .5f), 4095u) : 4095u : 0u];
}

// The largest circle between the focus (t = 0) and the unit circle (t = 1) that goes through a point has its colour. With the
// focus outside, some points have none and stay clear.
inline uint radial(Shade s, float x, float y) {
    float t = sqrt(x * x + y * y);
    if (s.fx != 0.f || s.fy != 0.f || s.fr != 0.f) {
        float dr = 1.f - s.fr, a = s.fx * s.fx + s.fy * s.fy - dr * dr;
        float dx = x - s.fx, dy = y - s.fy, b = s.fr * dr - dx * s.fx - dy * s.fy, c = dx * dx + dy * dy - s.fr * s.fr, k = b * b - a * c;
        if (k < 0.f) return 0u;
        if (a < 1e-6f && a > -1e-6f) t = c / (2.f * b);
        else {
            float root = sqrt(k), one = (b + root) / a, two = (b - root) / a;
            t = max(one, two);
            if (s.fr + t * dr < 0.f) t = min(one, two);
        }
        if (!(s.fr + t * dr >= 0.f)) return 0u;
    }
    return from_table(s.pixels, s.spread, t);
}
inline uint gradient_at(Shade s, uint px, uint py) {
    float x = s.inv[0] * float(px) + s.inv[2] * float(py) + s.inv[4];
    if (s.kind == LINEAR) return from_table(s.pixels, s.spread, x);
    return radial(s, x, s.inv[1] * float(px) + s.inv[3] * float(py) + s.inv[5]);
}

inline uint inside(int v, uint n, uint wrap) {
    if (v >= 0 && v < int(n)) return uint(v);
    return uint(wrap != 0u ? wrapped(v, int(n)) : held(v, int(n)));
}
inline uint soft_at(Shade s, Place u, Place v) {
    uint left = inside(int(u.whole), s.w, s.spread), right = inside(int(u.whole + 1u), s.w, s.spread);
    uint top = inside(int(v.whole), s.h, s.spread) * s.w, bottom = inside(int(v.whole + 1u), s.h, s.spread) * s.w;
    uint ku = u.rest >> 24, kv = v.rest >> 24;
    return between(between(s.pixels.at[top + left], s.pixels.at[top + right], ku), between(s.pixels.at[bottom + left], s.pixels.at[bottom + right], ku), kv);
}
inline uint picture_at(Shade s, uint px, uint py) {
    Place u = plus(s.u, plus(times(s.du, px), times(s.eu, py))), v = plus(s.v, plus(times(s.dv, px), times(s.ev, py)));
    if (s.kind == NEAREST) return s.pixels.at[inside(int(v.whole), s.h, s.spread) * s.w + inside(int(u.whole), s.w, s.spread)];
    if (s.kind == SMOOTH) return soft_at(s, u, v);
    // Shrunk by less than half: four looks to a pixel.
    Place au = quarter(s.du), av = quarter(s.dv), bu = quarter(s.eu), bv = quarter(s.ev);
    return between(between(soft_at(s, minus(minus(u, au), bu), minus(minus(v, av), bv)), soft_at(s, minus(plus(u, au), bu), minus(plus(v, av), bv)), 128u),
                   between(soft_at(s, plus(minus(u, au), bu), plus(minus(v, av), bv)), soft_at(s, plus(plus(u, au), bu), plus(plus(v, av), bv)), 128u), 128u);
}
inline uint sheet_at(Shade s, uint px, uint py) {
    uint x = px - s.u.whole, y = py - s.v.whole;
    return x < s.w && y < s.h ? s.pixels.at[y * s.w + x] : 0u;
}
inline uint shade_at(Shades shades, uint n, uint px, uint py) {
    uint kind = shades.at[n].kind;
    if (kind == SHEET) return sheet_at(shades.at[n], px, py);
    if (kind <= RADIAL) return gradient_at(shades.at[n], px, py);
    return picture_at(shades.at[n], px, py);
}

KERNEL bf_draw(Words img, Words heads, Nodes nodes, Items items, Fills fills, Edges edges, Shades shades, uint w, uint h, uint cols, uint back, uint fresh) {
    uint px = PX, py = PY;
    if (px >= w || py >= h) return;
    // `left` is how much still shows through what has been drawn so far.
    float r = 0.f, g = 0.f, b = 0.f, left = 1.f;
    for (uint n = heads.at[(py >> 4) * cols + (px >> 4)]; n != NONE; n = nodes.at[n].next) {
        uint at = nodes.at[n].entry & 0x3FFFFFFFu, kind = nodes.at[n].entry >> 30;
        uint item = kind == EDGES ? fills.at[at].item : at;
        float cov = 1.f, al = items.at[item].al;
        if (kind == DISC) cov = disc_cover(items.at[item], float(px) + .5f, float(py) + .5f);
        else if (kind == EDGES) {
            uint flags = uint(items.at[item].flags);
            cov = path_cover(fills.at[at], edges, float(px & 15u), float(py & 15u), (flags & 1u) != 0u);
            // Half counts as covered, also on a card that rounds it down a little.
            if ((flags & 2u) != 0u) cov = cov > .499f ? 1.f : 0.f;
        }
        if (cov <= 0.f) continue;
        float k = left * cov, shade = items.at[item].shade;
        if (shade > 0.f) {
            uint c = shade_at(shades, uint(shade) - 1u, px, py);
            if (c >> 24 == 0u) continue;
            k *= al;
            r += k * float(c & 255u); g += k * float(c >> 8 & 255u); b += k * float(c >> 16 & 255u);
            al *= float(c >> 24) / 255.f;
        } else { r += k * items.at[item].r; g += k * items.at[item].g; b += k * items.at[item].bl; }
        left *= 1.f - cov * al;
        if (left < .002f) { left = 0.f; break; }
    }
    uint at = py * w + px, under = fresh != 0u ? back : img.at[at];
    img.at[at] = pack(r + left * float(under & 255u), g + left * float(under >> 8 & 255u), b + left * float(under >> 16 & 255u), 1.f - left + left * float(under >> 24) / 255.f);
}

// Multiplies a sheet by the alpha of another of the same size, or by its luminance, which has the alpha in it already.
KERNEL bf_matte(Words img, Words matte, uint w, uint h, uint luminance) {
    uint px = PX, py = PY;
    if (px >= w || py >= h) return;
    uint at = py * w + px, m = matte.at[at];
    img.at[at] = faded(img.at[at], luminance != 0u ? ((m & 255u) * 54u + (m >> 8 & 255u) * 183u + (m >> 16 & 255u) * 19u + 128u) >> 8 : m >> 24);
}

// Lays the part of `top` that starts at (x, y) and is as large as the launch over the part of `img` that starts at (ix, iy).
KERNEL bf_blend(Words img, uint iw, uint ix, uint iy, Words top, uint tw, uint x, uint y, uint w, uint h, uint alpha, uint mode) {
    uint px = PX, py = PY;
    if (px >= w || py >= h) return;
    uint at = (py + iy) * iw + px + ix;
    img.at[at] = blend(mode, img.at[at], faded(top.at[(py + y) * tw + px + x], alpha));
}

// Copies the part of `from` that starts at (x, y) into a sheet of its own.
KERNEL bf_part(Words to, Words from, uint fw, uint x, uint y, uint w, uint h) {
    uint px = PX, py = PY;
    if (px < w && py < h) to.at[py * w + px] = from.at[(py + y) * fw + px + x];
}

// Half the size, each pixel the mean of four.
KERNEL bf_halve(Words to, Words from, uint fw, uint fh, uint w, uint h) {
    uint px = PX, py = PY;
    if (px >= w || py >= h) return;
    uint at = py * 2u * fw + px * 2u, across = fw > 1u ? 1u : 0u, down = fh > 1u ? fw : 0u;
    to.at[py * w + px] = mean(from.at[at], from.at[at + across], from.at[at + down], from.at[at + down + across]);
}

// Not every card can read or write single bytes.
inline uint byte_at(Words p, uint n) { return p.at[n >> 2] >> ((n & 3u) * 8u) & 255u; }

// Colour difference of 4:2:0 at a pixel, times eight. The nearer row counts three times the other, and samples sit on even pixels.
inline int widened(Words yuv, uint c, uint cw, uint near, uint far, uint px) {
    uint x = px / 2u, next = (px & 1u) != 0u && x + 1u < cw ? x + 1u : x;
    return int(byte_at(yuv, c + near * cw + x) * 3u + byte_at(yuv, c + far * cw + x) + byte_at(yuv, c + near * cw + next) * 3u + byte_at(yuv, c + far * cw + next)) - 1024;
}
inline uint byte_from(int v) { v >>= 16; return v < 0 ? 0u : v > 255 ? 255u : uint(v); }
// A video frame in limited-range 4:2:0 to opaque RGBA, as yuv.blood does it.
KERNEL bf_footage(Words to, Words yuv, uint w, uint h, uint hd) {
    uint px = PX, py = PY;
    if (px >= w || py >= h) return;
    uint cw = w / 2u, ch = h / 2u, near = py / 2u, far = (py & 1u) != 0u ? (near + 1u < ch ? near + 1u : near) : (near > 0u ? near - 1u : 0u);
    int l = (int(byte_at(yuv, py * w + px)) - 16) * 76309 + 32768, u = widened(yuv, w * h, cw, near, far, px), v = widened(yuv, w * h + cw * ch, cw, near, far, px);
    int rv = hd != 0u ? 14686 : 13075, gu = hd != 0u ? 1747 : 3209, gv = hd != 0u ? 4366 : 6660, bu = hd != 0u ? 17304 : 16525;
    to.at[py * w + px] = byte_from(l + rv * v) | byte_from(l - gu * u - gv * v) << 8 | byte_from(l + bu * u) << 16 | 0xFF000000u;
}

// Same weights and chroma siting as yuv.blood.
inline uint luma(uint p, uint hd) {
    uint r = p & 255u, g = p >> 8 & 255u, b = p >> 16 & 255u;
    return 16u + (((hd != 0u ? 47u * r + 157u * g + 16u * b : 66u * r + 129u * g + 25u * b) + 128u) >> 8);
}
inline uint blueness(uint p, uint hd) {
    int r = int(p & 255u), g = int(p >> 8 & 255u), b = int(p >> 16 & 255u);
    return uint(128 + ((112 * b - (hd != 0u ? 26 * r + 86 * g : 38 * r + 74 * g)) >> 8));
}
inline uint redness(uint p, uint hd) {
    int r = int(p & 255u), g = int(p >> 8 & 255u), b = int(p >> 16 & 255u);
    return uint(128 + ((112 * r - (hd != 0u ? 102 * g + 10 * b : 94 * g + 18 * b)) >> 8));
}
// A sheet in planar 4:2:0. Each item writes one of the `words`, of which `across` lie in a row of the launch.
KERNEL bf_yuv(Words img, Words to, uint w, uint h, uint hd, uint across, uint words) {
    uint at = PY * across + PX, four = 0u, cw = w / 2u, size = cw * (h / 2u);
    if (PX >= across || at >= words) return;
    for (uint k = 0u; k < 4u; k++) {
        uint n = at * 4u + k, v = 0u;
        if (n < w * h) v = luma(img.at[n], hd);
        else if (n - w * h < size * 2u) {
            uint c = (n - w * h) % size, p = img.at[c / cw * 2u * w + c % cw * 2u];
            v = n - w * h < size ? blueness(p, hd) : redness(p, hd);
        }
        four |= v << (k * 8u);
    }
    to.at[at] = four;
}
// The same as the encoder on the card wants it: rows `pitch` bytes apart, a multiple of four, and both colour differences side by
// side. Each item writes four bytes.
KERNEL bf_nv12(Words img, Words to, uint w, uint h, uint pitch, uint hd) {
    uint x = PX * 4u, y = PY, four = 0u;
    if (x >= w || y >= h + h / 2u) return;
    for (uint k = 0u; k < 4u && x + k < w; k++) {
        if (y < h) four |= luma(img.at[y * w + x + k], hd) << (k * 8u);
        else {
            uint p = img.at[(y - h) * 2u * w + x + (k & 2u)];
            four |= ((k & 1u) == 0u ? blueness(p, hd) : redness(p, hd)) << (k * 8u);
        }
    }
    to.at[y * (pitch / 4u) + PX] = four;
}
