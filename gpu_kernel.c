// Runs on the graphics card. Built to PTX by tools/kernel.py, which writes gpu_ptx.h.
typedef unsigned u32; typedef unsigned char u8;
#define K __attribute__((nvptx_kernel)) void
#define PX (__nvvm_read_ptx_sreg_ctaid_x() * 16u + __nvvm_read_ptx_sreg_tid_x())
#define PY (__nvvm_read_ptx_sreg_ctaid_y() * 16u + __nvvm_read_ptx_sreg_tid_y())
#define NONE 0xFFFFFFFFu
// A shape. For a disc, a..d turn pixels around its centre (x, y) into the unit circle. The colour is premultiplied,
// 0..255 with alpha 0..1.
typedef struct { float a, b, c, d, x, y, r, g, bl, al, even_odd, spare; } Item;
// A path in one tile. `count` holds the number of edges above 12 bits of winding at the tile's top left corner, plus 2048.
typedef struct { u32 item, first, count; } Fill;
// An edge's two ends inside its tile, x in the low half and y in the high, 4080 units to a pixel.
typedef struct { u32 from, to; } Edge;
// One entry of a tile's list, front to back: a kind in the top two bits, then the index of an item or a fill.
typedef struct { u32 entry, next; } Node;
enum { DISC, EDGES, WHOLE };

static u32 pack(float r, float g, float b, float a) { return (u32)(r + .5f) | (u32)(g + .5f) << 8 | (u32)(b + .5f) << 16 | (u32)(a * 255.f + .5f) << 24; }
static float low(float a, float b) { return a < b ? a : b; }
static float high(float a, float b) { return a > b ? a : b; }
static float unit(float v) { return low(high(v, 0), 1); }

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

K bf_draw(u32 *restrict img, const u32 *restrict heads, const Node *restrict nodes, const Item *restrict items, const Fill *restrict fills,
          const Edge *restrict edges, u32 w, u32 h, u32 cols, u32 back, u32 fresh) {
    u32 px = PX, py = PY;
    if (px >= w || py >= h) return;
    // `left` is how much still shows through what has been drawn so far.
    float r = 0, g = 0, b = 0, left = 1;
    for (u32 n = heads[(py >> 4) * cols + (px >> 4)]; n != NONE; n = nodes[n].next) {
        u32 at = nodes[n].entry & 0x3FFFFFFFu, kind = nodes[n].entry >> 30;
        const Item *it = items + (kind == EDGES ? fills[at].item : at);
        float cov = 1;
        if (kind == DISC) cov = disc_cover(it, px + .5f, py + .5f);
        else if (kind == EDGES) cov = path_cover(fills + at, edges, (float)(px & 15), (float)(py & 15), it->even_odd != 0);
        if (cov <= 0) continue;
        float k = left * cov;
        r += k * it->r; g += k * it->g; b += k * it->bl;
        left *= 1 - cov * it->al;
        if (left < .002f) { left = 0; break; }
    }
    u32 at = py * w + px;
    if (!fresh) back = img[at];
    img[at] = pack(r + left * (back & 255), g + left * (back >> 8 & 255), b + left * (back >> 16 & 255), 1 - left + left * (back >> 24) / 255.f);
}

// Lays finished premultiplied rows, starting at row y0, over the picture.
K bf_over(u32 *restrict img, const u32 *restrict top, u32 w, u32 rows, u32 y0) {
    u32 px = PX, py = PY;
    if (px >= w || py >= rows) return;
    u32 s = top[py * w + px], a = s >> 24, at = (py + y0) * w + px, o = img[at];
    if (!a) return;
    float k = (255 - a) / 255.f;
    img[at] = pack((s & 255) + k * (o & 255), (s >> 8 & 255) + k * (o >> 8 & 255), (s >> 16 & 255) + k * (o >> 16 & 255), a / 255.f + k * (o >> 24) / 255.f);
}

// Same weights and chroma siting as yuv.blood.
K bf_yuv(const u32 *restrict img, u8 *restrict out, u32 w, u32 h) {
    u32 px = PX, py = PY;
    if (px >= w || py >= h) return;
    u32 p = img[py * w + px];
    int r = p & 255, g = p >> 8 & 255, b = p >> 16 & 255;
    out[py * w + px] = (u8)(16 + ((66 * r + 129 * g + 25 * b + 128) >> 8));
    if ((px | py) & 1) return;
    u32 cw = w / 2, at = w * h + (py / 2) * cw + px / 2;
    out[at] = (u8)(128 + ((112 * b - 38 * r - 74 * g) >> 8));
    out[at + cw * (h / 2)] = (u8)(128 + ((112 * r - 94 * g - 18 * b) >> 8));
}
