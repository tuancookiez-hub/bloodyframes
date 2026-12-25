// What all kernels share. They are GLSL, which glslc builds for Vulkan. Clang builds the same text as C++ for CUDA, after gpu_glsl.h,
// which explains the words of GLSL it lacks. For both to take it, a kernel
//
// - writes an `f` after numbers with a point, and compares numbers with 0 instead of taking them for true or false,
// - declares memory of the card with MEMORY and settings with RECORD, and an argument that it changes with INOUT,
// - has numbers of 32 bits only. Some cards have no others.
//
// Each item of a launch works out one pixel, (PX, PY), or a few bytes.
#ifndef BF_GPU_BOTH
#define BF_GPU_BOTH
#ifndef __cplusplus
#extension GL_EXT_buffer_reference : require
// Any number of T, as `name.at[n]`. They begin at a multiple of `bytes`.
#define MEMORY(Name, T, bytes) layout(buffer_reference, std430, buffer_reference_align = bytes) buffer Name { T at[]; }
// What stands in the braces that follow, to be read as `name.member`.
#define RECORD(Name) layout(buffer_reference, std430, buffer_reference_align = 4) readonly buffer Name
#define INOUT(T) inout T
#define KERNEL void
#define PX gl_GlobalInvocationID.x
#define PY gl_GlobalInvocationID.y
#define inline
// The upper half of a product.
uint high_half(uint a, uint b) { uint high, low; umulExtended(a, b, high, low); return high; }
#endif

MEMORY(Words, uint, 4);

inline float unit(float v) { return min(max(v, 0.f), 1.f); }
// 0 to 1 as a byte.
inline uint level(float v) { return uint(unit(v) * 255.f + .5f); }
// Premultiplied colours of 0 to 255 with alpha 0 to 1.
inline uint pack(float r, float g, float b, float a) { return uint(r + .5f) | uint(g + .5f) << 8 | uint(b + .5f) << 16 | uint(a * 255.f + .5f) << 24; }
// `px` times `k` / 255, all four channels at once.
inline uint faded(uint px, uint k) {
    uint rb = (px & 0xFF00FFu) * k + 0x800080u, ag = (px >> 8 & 0xFF00FFu) * k + 0x800080u;
    return ((rb + (rb >> 8 & 0xFF00FFu)) >> 8 & 0xFF00FFu) | ((ag + (ag >> 8 & 0xFF00FFu)) & 0xFF00FF00u);
}
inline uint over(uint under, uint top) { return top + faded(under, 255u - (top >> 24)); }
// A blend of two colours, `k` out of 256 of the second.
inline uint between(uint a, uint b, uint k) {
    uint rb = (a & 0xFF00FFu) * (256u - k) + (b & 0xFF00FFu) * k + 0x800080u;
    uint ag = (a >> 8 & 0xFF00FFu) * (256u - k) + (b >> 8 & 0xFF00FFu) * k + 0x800080u;
    return (rb >> 8 & 0xFF00FFu) | (ag & 0xFF00FF00u);
}
// The mean of four.
inline uint mean(uint a, uint b, uint c, uint d) {
    const uint m = 0xFF00FFu;
    uint rb = (a & m) + (b & m) + (c & m) + (d & m) + 0x20002u, ag = (a >> 8 & m) + (b >> 8 & m) + (c >> 8 & m) + (d >> 8 & m) + 0x20002u;
    return (rb >> 2 & m) | (ag >> 2 & m) << 8;
}

// `v` kept inside 0..n, by the nearest or by going round. A remainder of something negative is left open in GLSL.
inline int held(int v, int n) { return v < 0 ? 0 : v < n ? v : n - 1; }
inline int wrapped(int v, int n) { return v < 0 ? n - 1 - (-1 - v) % n : v % n; }

// A place: whole pixels in `whole`, as two's complement, and 2^32nds of one in `rest`.
struct Place { uint rest, whole; };
inline Place plus(Place a, Place b) { uint rest = a.rest + b.rest; return Place(rest, a.whole + b.whole + (rest < b.rest ? 1u : 0u)); }
inline Place minus(Place a, Place b) { return Place(a.rest - b.rest, a.whole - b.whole - (a.rest < b.rest ? 1u : 0u)); }
inline Place times(Place a, uint n) { return Place(a.rest * n, high_half(a.rest, n) + a.whole * n); }
inline Place quarter(Place a) { return Place(a.rest >> 2 | a.whole << 30, uint(int(a.whole) >> 2)); }
#endif
