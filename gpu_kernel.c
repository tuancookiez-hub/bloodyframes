// Runs on the graphics card. Built to PTX by tools/kernel.py, which writes gpu_ptx.h.
typedef unsigned u32; typedef unsigned char u8;
#define K __attribute__((nvptx_kernel)) void
#define PX (__nvvm_read_ptx_sreg_ctaid_x() * 16u + __nvvm_read_ptx_sreg_tid_x())
#define PY (__nvvm_read_ptx_sreg_ctaid_y() * 16u + __nvvm_read_ptx_sreg_tid_y())
#define NONE 0xFFFFFFFFu
// Inverse of the disc's placement (unit circle to pixels), its centre, and its premultiplied colour, 0..255 and alpha 0..1.
typedef struct { float a, b, c, d, x, y, r, g, bl, al, pad0, pad1; } Disc;

static u32 pack(float r, float g, float b, float a) { return (u32)(r + .5f) | (u32)(g + .5f) << 8 | (u32)(b + .5f) << 16 | (u32)(a * 255.f + .5f) << 24; }

K bf_discs(u32 *restrict img, const u32 *restrict heads, const u32 *restrict nodes, const Disc *restrict discs, u32 w, u32 h, u32 cols) {
    u32 px = PX, py = PY;
    if (px >= w || py >= h) return;
    u32 n = heads[(py >> 4) * cols + (px >> 4)];
    if (n == NONE) return;
    float r = 0, g = 0, b = 0, left = 1, fx = px + .5f, fy = py + .5f;
    while (n != NONE) {
        const Disc *d = discs + nodes[n * 2];
        n = nodes[n * 2 + 1];
        float dx = fx - d->x, dy = fy - d->y;
        float u = d->a * dx + d->c * dy, v = d->b * dx + d->d * dy;
        float len = __nvvm_sqrt_rn_f(u * u + v * v), cov = 1;
        if (len > 1e-6f) {
            float gx = d->a * u + d->b * v, gy = d->c * u + d->d * v;
            cov = (1 - len) * len / __nvvm_sqrt_rn_f(gx * gx + gy * gy) + .5f;
            if (cov <= 0) continue;
            if (cov > 1) cov = 1;
        }
        float k = left * cov;
        r += k * d->r; g += k * d->g; b += k * d->bl;
        left *= 1 - cov * d->al;
        if (left < .002f) { left = 0; break; }
    }
    u32 at = py * w + px, o = img[at];
    img[at] = pack(r + left * (o & 255), g + left * (o >> 8 & 255), b + left * (o >> 16 & 255), 1 - left + left * (o >> 24) / 255.f);
}

K bf_over(u32 *restrict img, const u32 *restrict top, u32 w, u32 h, u32 y0) {
    u32 px = PX, py = PY;
    if (px >= w || py >= h) return;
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
