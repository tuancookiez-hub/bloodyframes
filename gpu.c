// The thin layer between Blood and NVIDIA's driver. nvcuda.dll is loaded at run time, so the program still starts without a card.
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include "gpu_ptx.h"
typedef unsigned long long Dev;
typedef struct { size_t cap; Dev dev; void *host; } Buf;
typedef struct { uint32_t w, h, cols; void *stream; Dev img, yuv; void *yuv_host; Buf heads, nodes, discs, top; } Gpu;
#define FNS(X) \
    X(cuInit, (unsigned)) X(cuDevicePrimaryCtxRetain, (void **, int)) X(cuCtxSetCurrent, (void *)) \
    X(cuModuleLoadData, (void **, const void *)) X(cuModuleGetFunction, (void **, void *, const char *)) \
    X(cuMemAlloc_v2, (Dev *, size_t)) X(cuMemFree_v2, (Dev)) X(cuMemHostAlloc, (void **, size_t, unsigned)) X(cuMemFreeHost, (void *)) \
    X(cuStreamCreate, (void **, unsigned)) X(cuStreamSynchronize, (void *)) X(cuStreamDestroy_v2, (void *)) \
    X(cuMemcpyHtoDAsync_v2, (Dev, const void *, size_t, void *)) X(cuMemcpyDtoHAsync_v2, (void *, Dev, size_t, void *)) \
    X(cuMemsetD32Async, (Dev, unsigned, size_t, void *)) \
    X(cuLaunchKernel, (void *, unsigned, unsigned, unsigned, unsigned, unsigned, unsigned, unsigned, void *, void **, void **))
#define DECL(n, a) static int(__stdcall *n) a;
FNS(DECL)
static void *ctx, *f_discs, *f_over, *f_yuv;
static int ready;
static INIT_ONCE once = INIT_ONCE_STATIC_INIT;

static BOOL CALLBACK start(PINIT_ONCE o, PVOID p, PVOID *q) {
    (void)o; (void)p; (void)q;
    HMODULE lib = LoadLibraryExA("nvcuda.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!lib) return TRUE;
#define LOAD(n, a) if (!(n = (int(__stdcall *) a)(void *)GetProcAddress(lib, #n))) return TRUE;
    FNS(LOAD)
    void *mod;
    if (cuInit(0) || cuDevicePrimaryCtxRetain(&ctx, 0) || cuCtxSetCurrent(ctx) || cuModuleLoadData(&mod, bf_ptx)) return TRUE;
    ready = !cuModuleGetFunction(&f_discs, mod, "bf_discs") && !cuModuleGetFunction(&f_over, mod, "bf_over") && !cuModuleGetFunction(&f_yuv, mod, "bf_yuv");
    return TRUE;
}

static int put(Gpu *g, Buf *b, const void *src, size_t n) {
    if (n > b->cap) {
        if (b->cap) { cuStreamSynchronize(g->stream); cuMemFree_v2(b->dev); cuMemFreeHost(b->host); }
        b->cap = 0;
        size_t cap = n + n / 2;
        if (cuMemAlloc_v2(&b->dev, cap)) return 1;
        if (cuMemHostAlloc(&b->host, cap, 0)) { cuMemFree_v2(b->dev); return 1; }
        b->cap = cap;
    }
    memcpy(b->host, src, n);
    return cuMemcpyHtoDAsync_v2(b->dev, b->host, n, g->stream);
}
static int go(Gpu *g, void *f, uint32_t h, void **args) { return cuLaunchKernel(f, (g->w + 15) / 16, (h + 15) / 16, 1, 16, 16, 1, 0, g->stream, args, NULL); }

void bf_gpu_close(uint64_t id) {
    Gpu *g = (Gpu *)(uintptr_t)id;
    if (!g) return;
    cuCtxSetCurrent(ctx);
    if (g->stream) cuStreamSynchronize(g->stream);
    Buf *all[] = {&g->heads, &g->nodes, &g->discs, &g->top};
    for (int i = 0; i < 4; i++) if (all[i]->cap) { cuMemFree_v2(all[i]->dev); cuMemFreeHost(all[i]->host); }
    if (g->img) cuMemFree_v2(g->img);
    if (g->yuv) cuMemFree_v2(g->yuv);
    if (g->yuv_host) cuMemFreeHost(g->yuv_host);
    if (g->stream) cuStreamDestroy_v2(g->stream);
    free(g);
}
uint64_t bf_gpu_open(uint32_t w, uint32_t h) {
    InitOnceExecuteOnce(&once, start, NULL, NULL);
    Gpu *g;
    if (!ready || cuCtxSetCurrent(ctx) || !(g = calloc(1, sizeof *g))) return 0;
    g->w = w; g->h = h; g->cols = (w + 15) / 16;
    size_t px = (size_t)w * h;
    if (cuStreamCreate(&g->stream, 0) || cuMemAlloc_v2(&g->img, px * 4) || cuMemAlloc_v2(&g->yuv, px * 3 / 2) || cuMemHostAlloc(&g->yuv_host, px * 3 / 2, 0)) {
        bf_gpu_close((uintptr_t)g);
        return 0;
    }
    return (uintptr_t)g;
}
int32_t bf_gpu_clear(uint64_t id, uint32_t color) {
    Gpu *g = (Gpu *)(uintptr_t)id;
    return cuCtxSetCurrent(ctx) || cuMemsetD32Async(g->img, color, (size_t)g->w * g->h, g->stream);
}
int32_t bf_gpu_discs(uint64_t id, const uint32_t *heads, size_t nh, const uint32_t *nodes, size_t nn, const float *discs, size_t nd) {
    Gpu *g = (Gpu *)(uintptr_t)id;
    if (!nn) return 0;
    if (nh < (size_t)g->cols * ((g->h + 15) / 16) || cuCtxSetCurrent(ctx)) return 1;
    // The staging buffers are reused, so the previous upload must have left them.
    if (cuStreamSynchronize(g->stream) || put(g, &g->heads, heads, nh * 4) || put(g, &g->nodes, nodes, nn * 4) || put(g, &g->discs, discs, nd * 4)) return 1;
    void *a[] = {&g->img, &g->heads.dev, &g->nodes.dev, &g->discs.dev, &g->w, &g->h, &g->cols};
    return go(g, f_discs, g->h, a);
}
int32_t bf_gpu_over(uint64_t id, const uint8_t *rows, size_t n, uint32_t y0) {
    Gpu *g = (Gpu *)(uintptr_t)id;
    uint32_t h = (uint32_t)(n / 4 / g->w);
    if (!h) return 0;
    if (y0 + h > g->h || cuCtxSetCurrent(ctx) || cuStreamSynchronize(g->stream) || put(g, &g->top, rows, n)) return 1;
    void *a[] = {&g->img, &g->top.dev, &g->w, &h, &y0};
    return go(g, f_over, h, a);
}
int32_t bf_gpu_yuv(uint64_t id, uint8_t *out, size_t n) {
    Gpu *g = (Gpu *)(uintptr_t)id;
    size_t want = (size_t)g->w * g->h * 3 / 2;
    if (n < want || cuCtxSetCurrent(ctx)) return 1;
    void *a[] = {&g->img, &g->yuv, &g->w, &g->h};
    if (go(g, f_yuv, g->h, a) || cuMemcpyDtoHAsync_v2(g->yuv_host, g->yuv, want, g->stream) || cuStreamSynchronize(g->stream)) return 1;
    memcpy(out, g->yuv_host, want);
    return 0;
}
