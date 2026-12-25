// Turns frames that the card has decoded into colours. tools/kernel.py builds gpu_clip_ptx.h from this file.
#include "gpu_kernel.h"

// Where a point of the upright picture lies in one that has `w` x `h` points as it is stored. `turn` counts quarter turns clockwise.
static u32 across(u32 x, u32 y, u32 w, u32 turn) { return turn == 0 ? x : turn == 1 ? y : turn == 2 ? w - 1 - x : w - 1 - y; }
static u32 down(u32 x, u32 y, u32 h, u32 turn) { return turn == 0 ? y : turn == 1 ? h - 1 - x : turn == 2 ? h - 1 - y : x; }

// Both colour differences at a pixel of the upright picture, times eight, as `widened` in gpu_kernel.c has them.
typedef struct { int u, v; } Tint;
typedef struct { const u8 *at; u32 pitch, w, h, turn; } Tints;
static void add(Tint *sum, const Tints *t, u32 x, u32 y, int times) {
    const u8 *c = t->at + down(x, y, t->h, t->turn) * t->pitch + across(x, y, t->w, t->turn) * 2;
    sum->u += c[0] * times;
    sum->v += c[1] * times;
}

static u32 byte_from(int v) { v >>= 16; return v < 0 ? 0 : v > 255 ? 255 : (u32)v; }

// A frame of `w` x `h` pixels, upright, from the decoder: brightness first, then both colour differences side by side, rows
// `pitch` bytes apart. The arithmetic is that of bf_footage and of yuv.blood.
K bf_clip(u32 *restrict out, const u8 *restrict nv12, u32 w, u32 h, u32 pitch, u32 hd, u32 turn) {
    u32 px = PX, py = PY;
    if (px >= w || py >= h) return;
    u32 stored_w = turn & 1 ? h : w, stored_h = turn & 1 ? w : h, cw = w / 2, ch = h / 2;
    Tints t = {nv12 + stored_h * pitch, pitch, stored_w / 2, stored_h / 2, turn};
    u32 x = px / 2, next = px & 1 && x + 1 < cw ? x + 1 : x;
    u32 near = py / 2, far = py & 1 ? (near + 1 < ch ? near + 1 : near) : (near ? near - 1 : 0);
    Tint c = {-1024, -1024};
    add(&c, &t, x, near, 3);
    add(&c, &t, x, far, 1);
    add(&c, &t, next, near, 3);
    add(&c, &t, next, far, 1);
    int l = (nv12[down(px, py, stored_h, turn) * pitch + across(px, py, stored_w, turn)] - 16) * 76309 + 32768;
    int rv = hd ? 14686 : 13075, gu = hd ? 1747 : 3209, gv = hd ? 4366 : 6660, bu = hd ? 17304 : 16525;
    out[py * w + px] = byte_from(l + rv * c.v) | byte_from(l - gu * c.u - gv * c.v) << 8 | byte_from(l + bu * c.u) << 16 | 0xFF000000u;
}
