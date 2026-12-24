// The blend modes of paint/layer.blood for kernels, numbered in the order of `Blend` there.
#ifndef BF_GPU_BLEND_H
#define BF_GPU_BLEND_H
#include "gpu_kernel.h"
enum { NORMAL, MULTIPLY, SCREEN, OVERLAY, DARKEN, LIGHTEN, COLOR_DODGE, COLOR_BURN, HARD_LIGHT, SOFT_LIGHT, DIFFERENCE, EXCLUSION,
       HUE, SATURATION, COLOR, LUMINOSITY, PLUS_LIGHTER };
typedef struct { float r, g, b; } Rgb;

static inline float lum(Rgb c) { return .3f * c.r + .59f * c.g + .11f * c.b; }
static inline float least(Rgb c) { return low(c.r, low(c.g, c.b)); }
static inline float most(Rgb c) { return high(c.r, high(c.g, c.b)); }
// Shifts a colour to luminance `l`, pulling it back towards grey where it leaves 0 to 1.
static inline Rgb with_lum(Rgb c, float l) {
    float d = l - lum(c), k = 1;
    c.r += d; c.g += d; c.b += d;
    float lo = least(c), hi = most(c);
    if (lo < 0) k = low(k, l / (l - lo));
    if (hi > 1) k = low(k, (1 - l) / (hi - l));
    return (Rgb){l + (c.r - l) * k, l + (c.g - l) * k, l + (c.b - l) * k};
}
static inline Rgb with_sat(Rgb c, float s) {
    float lo = least(c), span = most(c) - lo;
    if (span <= 0) return (Rgb){0, 0, 0};
    return (Rgb){(c.r - lo) * s / span, (c.g - lo) * s / span, (c.b - lo) * s / span};
}
// One channel of the separable modes; `b` is behind, `s` in front.
static inline float mixed(u32 mode, float b, float s) {
    if (mode == OVERLAY) { float t = b; b = s; s = t; mode = HARD_LIGHT; }
    switch (mode) {
    case MULTIPLY: return b * s;
    case SCREEN: return b + s - b * s;
    case DARKEN: return low(b, s);
    case LIGHTEN: return high(b, s);
    case COLOR_DODGE: return b <= 0 ? 0 : s >= 1 ? 1 : low(1, b / (1 - s));
    case COLOR_BURN: return b >= 1 ? 1 : s <= 0 ? 0 : 1 - low(1, (1 - b) / s);
    case HARD_LIGHT: { float t = 2 * s - 1; return s <= .5f ? b * 2 * s : b + t - b * t; }
    case SOFT_LIGHT:
        if (s <= .5f) return b - (1 - 2 * s) * b * (1 - b);
        return b + (2 * s - 1) * ((b <= .25f ? ((16 * b - 12) * b + 4) * b : __nvvm_sqrt_rn_f(b)) - b);
    case DIFFERENCE: return b > s ? b - s : s - b;
    case EXCLUSION: return b + s - 2 * b * s;
    default: return s;
    }
}
static inline Rgb channels(u32 px, float *a) {
    *a = (px >> 24) / 255.f;
    float k = px >> 24 ? 1.f / (px >> 24) : 0;
    return (Rgb){(px & 255) * k, (px >> 8 & 255) * k, (px >> 16 & 255) * k};
}
static inline u32 level(float v) { return (u32)(unit(v) * 255.f + .5f); }
// Lays premultiplied `top` over `under` with a blend mode.
static inline u32 blend(u32 mode, u32 under, u32 top) {
    if (!(top >> 24)) return under;
    if (mode == NORMAL) return over(under, top);
    if (mode == PLUS_LIGHTER) {
        u32 out = 0;
        for (u32 s = 0; s < 32; s += 8) { u32 v = (under >> s & 255) + (top >> s & 255); out |= (v > 255 ? 255 : v) << s; }
        return out;
    }
    float ab, a;
    Rgb b = channels(under, &ab), s = channels(top, &a), m;
    switch (mode) {
    case HUE: m = with_lum(with_sat(s, most(b) - least(b)), lum(b)); break;
    case SATURATION: m = with_lum(with_sat(b, most(s) - least(s)), lum(b)); break;
    case COLOR: m = with_lum(s, lum(b)); break;
    case LUMINOSITY: m = with_lum(b, lum(s)); break;
    default: m = (Rgb){mixed(mode, b.r, s.r), mixed(mode, b.g, s.g), mixed(mode, b.b, s.b)};
    }
    float front = (1 - ab) * a, back = (1 - a) * ab, both = a * ab;
    return level(front * s.r + back * b.r + both * m.r) | level(front * s.g + back * b.g + both * m.g) << 8 |
           level(front * s.b + back * b.b + both * m.b) << 16 | level(a + ab - a * ab) << 24;
}
#endif
