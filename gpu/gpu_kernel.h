// What kernels in C share, which only CUDA runs. Those for every card are GLSL, see gpu_both.glsl. Groups are of 16 x 16, one item for
// each pixel.
#ifndef BF_GPU_KERNEL_H
#define BF_GPU_KERNEL_H
typedef unsigned u32; typedef unsigned char u8; typedef long long i64; typedef unsigned long long u64;
#define K __attribute__((nvptx_kernel)) void
#define PX (__nvvm_read_ptx_sreg_ctaid_x() * 16u + __nvvm_read_ptx_sreg_tid_x())
#define PY (__nvvm_read_ptx_sreg_ctaid_y() * 16u + __nvvm_read_ptx_sreg_tid_y())

static inline float low(float a, float b) { return a < b ? a : b; }
static inline float high(float a, float b) { return a > b ? a : b; }
static inline float unit(float v) { return low(high(v, 0), 1); }
// Premultiplied colours of 0 to 255 with alpha 0 to 1.
static inline u32 pack(float r, float g, float b, float a) { return (u32)(r + .5f) | (u32)(g + .5f) << 8 | (u32)(b + .5f) << 16 | (u32)(a * 255.f + .5f) << 24; }
// `px` times `k` / 255, all four channels at once.
static inline u32 faded(u32 px, u32 k) {
    u32 rb = (px & 0xFF00FFu) * k + 0x800080u, ag = (px >> 8 & 0xFF00FFu) * k + 0x800080u;
    return ((rb + (rb >> 8 & 0xFF00FFu)) >> 8 & 0xFF00FFu) | ((ag + (ag >> 8 & 0xFF00FFu)) & 0xFF00FF00u);
}
static inline u32 over(u32 under, u32 top) { return top + faded(under, 255 - (top >> 24)); }
#endif
