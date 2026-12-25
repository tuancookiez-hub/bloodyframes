// The blend modes of paint/layer.blood for kernels, numbered in the order of `Blend` there.
#ifndef BF_GPU_BLEND
#define BF_GPU_BLEND
#include "gpu_both.glsl"
const uint NORMAL = 0u, MULTIPLY = 1u, SCREEN = 2u, OVERLAY = 3u, DARKEN = 4u, LIGHTEN = 5u, COLOR_DODGE = 6u, COLOR_BURN = 7u, HARD_LIGHT = 8u,
    SOFT_LIGHT = 9u, DIFFERENCE = 10u, EXCLUSION = 11u, HUE = 12u, SATURATION = 13u, COLOR = 14u, LUMINOSITY = 15u, PLUS_LIGHTER = 16u;
struct Rgb { float r, g, b; };

inline float lum(Rgb c) { return .3f * c.r + .59f * c.g + .11f * c.b; }
inline float least(Rgb c) { return min(c.r, min(c.g, c.b)); }
inline float most(Rgb c) { return max(c.r, max(c.g, c.b)); }
// Shifts a colour to luminance `l`, pulling it back towards grey where it leaves 0 to 1.
inline Rgb with_lum(Rgb c, float l) {
    float d = l - lum(c), k = 1.f;
    c.r += d; c.g += d; c.b += d;
    float lo = least(c), hi = most(c);
    if (lo < 0.f) k = min(k, l / (l - lo));
    if (hi > 1.f) k = min(k, (1.f - l) / (hi - l));
    return Rgb(l + (c.r - l) * k, l + (c.g - l) * k, l + (c.b - l) * k);
}
inline Rgb with_sat(Rgb c, float s) {
    float lo = least(c), span = most(c) - lo;
    if (span <= 0.f) return Rgb(0.f, 0.f, 0.f);
    return Rgb((c.r - lo) * s / span, (c.g - lo) * s / span, (c.b - lo) * s / span);
}
inline float hard_light(float b, float s) { float t = 2.f * s - 1.f; return s <= .5f ? b * 2.f * s : b + t - b * t; }
// One channel of the separable modes; `b` is behind, `s` in front.
inline float mixed(uint mode, float b, float s) {
    switch (mode) {
    case MULTIPLY: return b * s;
    case SCREEN: return b + s - b * s;
    case OVERLAY: return hard_light(s, b);
    case DARKEN: return min(b, s);
    case LIGHTEN: return max(b, s);
    case COLOR_DODGE: return b <= 0.f ? 0.f : s >= 1.f ? 1.f : min(1.f, b / (1.f - s));
    case COLOR_BURN: return b >= 1.f ? 1.f : s <= 0.f ? 0.f : 1.f - min(1.f, (1.f - b) / s);
    case HARD_LIGHT: return hard_light(b, s);
    case SOFT_LIGHT:
        if (s <= .5f) return b - (1.f - 2.f * s) * b * (1.f - b);
        return b + (2.f * s - 1.f) * ((b <= .25f ? ((16.f * b - 12.f) * b + 4.f) * b : sqrt(b)) - b);
    case DIFFERENCE: return b > s ? b - s : s - b;
    case EXCLUSION: return b + s - 2.f * b * s;
    default: return s;
    }
}
// Colours of 0 to 1 without their alpha multiplied in.
inline Rgb channels(uint px) {
    float k = px >> 24 != 0u ? 1.f / float(px >> 24) : 0.f;
    return Rgb(float(px & 255u) * k, float(px >> 8 & 255u) * k, float(px >> 16 & 255u) * k);
}
// Lays premultiplied `top` over `under` with a blend mode.
inline uint blend(uint mode, uint under, uint top) {
    if (top >> 24 == 0u) return under;
    if (mode == NORMAL) return over(under, top);
    if (mode == PLUS_LIGHTER) {
        uint sum = 0u;
        for (uint s = 0u; s < 32u; s += 8u) sum |= min((under >> s & 255u) + (top >> s & 255u), 255u) << s;
        return sum;
    }
    float ab = float(under >> 24) / 255.f, a = float(top >> 24) / 255.f;
    Rgb b = channels(under), s = channels(top), m;
    switch (mode) {
    case HUE: m = with_lum(with_sat(s, most(b) - least(b)), lum(b)); break;
    case SATURATION: m = with_lum(with_sat(b, most(s) - least(s)), lum(b)); break;
    case COLOR: m = with_lum(s, lum(b)); break;
    case LUMINOSITY: m = with_lum(b, lum(s)); break;
    default: m = Rgb(mixed(mode, b.r, s.r), mixed(mode, b.g, s.g), mixed(mode, b.b, s.b));
    }
    float front = (1.f - ab) * a, back = (1.f - a) * ab, both = a * ab;
    return level(front * s.r + back * b.r + both * m.r) | level(front * s.g + back * b.g + both * m.g) << 8 |
           level(front * s.b + back * b.b + both * m.b) << 16 | level(a + ab - a * ab) << 24;
}
#endif
