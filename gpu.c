// The thin layer between Blood and NVIDIA's driver. The driver is loaded at run time, so the program still starts without
// a card, or on a system that never has one.
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#define CALL __stdcall
#else
#include <dlfcn.h>
#include <pthread.h>
#define CALL
#endif
#include "gpu_ptx.h"
typedef unsigned long long Dev;
typedef struct { uint32_t w, h, cols; void *stream; Dev img, yuv, lists; void *out, *staging; size_t cap; } Gpu;
#define FNS(X) \
    X(cuInit, (unsigned)) X(cuDevicePrimaryCtxRetain, (void **, int)) X(cuCtxSetCurrent, (void *)) \
    X(cuModuleLoadData, (void **, const void *)) X(cuModuleGetFunction, (void **, void *, const char *)) \
    X(cuMemAlloc_v2, (Dev *, size_t)) X(cuMemFree_v2, (Dev)) X(cuMemHostAlloc, (void **, size_t, unsigned)) X(cuMemFreeHost, (void *)) \
    X(cuStreamCreate, (void **, unsigned)) X(cuStreamSynchronize, (void *)) X(cuStreamDestroy_v2, (void *)) \
    X(cuMemcpyHtoDAsync_v2, (Dev, const void *, size_t, void *)) X(cuMemcpyDtoHAsync_v2, (void *, Dev, size_t, void *)) \
    X(cuLaunchKernel, (void *, unsigned, unsigned, unsigned, unsigned, unsigned, unsigned, unsigned, void *, void **, void **))
#define DECL(n, a) static int(CALL *n) a;
FNS(DECL)
static void *ctx, *f_draw, *f_over, *f_yuv;
static int ready;

#ifdef _WIN32
static void *driver(void) { return (void *)LoadLibraryExA("nvcuda.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32); }
static void *symbol(void *lib, const char *name) { return (void *)GetProcAddress((HMODULE)lib, name); }
#else
static void *driver(void) {
    void *lib = dlopen("libcuda.so.1", RTLD_NOW);
    return lib ? lib : dlopen("/usr/lib/wsl/lib/libcuda.so.1", RTLD_NOW);
}
static void *symbol(void *lib, const char *name) { return dlsym(lib, name); }
#endif

static void start(void) {
    void *lib = driver(), *mod;
    if (!lib) return;
#define LOAD(n, a) if (!(n = (int(CALL *) a)symbol(lib, #n))) return;
    FNS(LOAD)
    if (cuInit(0) || cuDevicePrimaryCtxRetain(&ctx, 0) || cuCtxSetCurrent(ctx) || cuModuleLoadData(&mod, bf_ptx)) return;
    ready = !cuModuleGetFunction(&f_draw, mod, "bf_draw") && !cuModuleGetFunction(&f_over, mod, "bf_over") &&
            !cuModuleGetFunction(&f_yuv, mod, "bf_yuv");
}

#ifdef _WIN32
static INIT_ONCE once = INIT_ONCE_STATIC_INIT;
static BOOL CALLBACK start_once(PINIT_ONCE o, PVOID p, PVOID *q) { (void)o; (void)p; (void)q; start(); return TRUE; }
static void start_card(void) { InitOnceExecuteOnce(&once, start_once, NULL, NULL); }
#else
static pthread_once_t once = PTHREAD_ONCE_INIT;
static void start_card(void) { pthread_once(&once, start); }
#endif

// Makes room for `n` bytes of uploads on both sides. The stream must be idle.
static int room(Gpu *g, size_t n) {
    if (n <= g->cap) return 0;
    if (g->cap) { cuMemFree_v2(g->lists); cuMemFreeHost(g->staging); }
    g->cap = 0;
    size_t cap = n + n / 2;
    if (cuMemAlloc_v2(&g->lists, cap)) return 1;
    if (cuMemHostAlloc(&g->staging, cap, 0)) { cuMemFree_v2(g->lists); return 1; }
    g->cap = cap;
    return 0;
}
static int go(Gpu *g, void *f, void **args) { return cuLaunchKernel(f, g->cols, (g->h + 15) / 16, 1, 16, 16, 1, 0, g->stream, args, NULL); }
static int fetch(Gpu *g, Dev from, uint8_t *to, size_t n) {
    if (cuMemcpyDtoHAsync_v2(g->out, from, n, g->stream) || cuStreamSynchronize(g->stream)) return 1;
    memcpy(to, g->out, n);
    return 0;
}

void bf_gpu_close(uint64_t id) {
    Gpu *g = (Gpu *)(uintptr_t)id;
    if (!g) return;
    cuCtxSetCurrent(ctx);
    if (g->stream) cuStreamSynchronize(g->stream);
    if (g->cap) { cuMemFree_v2(g->lists); cuMemFreeHost(g->staging); }
    if (g->img) cuMemFree_v2(g->img);
    if (g->yuv) cuMemFree_v2(g->yuv);
    if (g->out) cuMemFreeHost(g->out);
    if (g->stream) cuStreamDestroy_v2(g->stream);
    free(g);
}
uint64_t bf_gpu_open(uint32_t w, uint32_t h) {
    start_card();
    Gpu *g;
    if (!ready || cuCtxSetCurrent(ctx) || !(g = calloc(1, sizeof *g))) return 0;
    g->w = w; g->h = h; g->cols = (w + 15) / 16;
    size_t px = (size_t)w * h;
    if (cuStreamCreate(&g->stream, 0) || cuMemAlloc_v2(&g->img, px * 4) || cuMemAlloc_v2(&g->yuv, px * 3 / 2) || cuMemHostAlloc(&g->out, px * 4, 0)) {
        bf_gpu_close((uintptr_t)g);
        return 0;
    }
    return (uintptr_t)g;
}

// Uploads tile lists in one piece and draws them over plain `back`, or over the picture so far if not `fresh`.
// gpu_kernel.c describes the lists.
int32_t bf_gpu_draw(uint64_t id, uint32_t back, uint32_t fresh, const uint32_t *heads, size_t nh, const uint32_t *nodes, size_t nn, const float *items, size_t ni,
                    const uint32_t *fills, size_t nf, const uint32_t *edges, size_t ne) {
    Gpu *g = (Gpu *)(uintptr_t)id;
    if (nh < (size_t)g->cols * ((g->h + 15) / 16) || cuCtxSetCurrent(ctx)) return 1;
    const void *parts[] = {heads, nodes, items, fills, edges};
    size_t bytes[] = {nh * 4, nn * 4, ni * 4, nf * 4, ne * 4}, total = 0;
    for (int i = 0; i < 5; i++) total += bytes[i];
    // The staging memory is reused, so the previous upload must have left it.
    if (cuStreamSynchronize(g->stream) || room(g, total)) return 1;
    Dev at[5];
    size_t used = 0;
    for (int i = 0; i < 5; i++) {
        at[i] = g->lists + used;
        if (bytes[i]) memcpy((char *)g->staging + used, parts[i], bytes[i]);
        used += bytes[i];
    }
    if (cuMemcpyHtoDAsync_v2(g->lists, g->staging, total, g->stream)) return 1;
    void *a[] = {&g->img, &at[0], &at[1], &at[2], &at[3], &at[4], &g->w, &g->h, &g->cols, &back, &fresh};
    return go(g, f_draw, a);
}
int32_t bf_gpu_over(uint64_t id, const uint8_t *rows, size_t n, uint32_t y0) {
    Gpu *g = (Gpu *)(uintptr_t)id;
    uint32_t h = (uint32_t)(n / 4 / g->w);
    if (!h) return 0;
    if (y0 + h > g->h || cuCtxSetCurrent(ctx) || cuStreamSynchronize(g->stream) || room(g, n)) return 1;
    memcpy(g->staging, rows, n);
    if (cuMemcpyHtoDAsync_v2(g->lists, g->staging, n, g->stream)) return 1;
    void *a[] = {&g->img, &g->lists, &g->w, &h, &y0};
    return go(g, f_over, a);
}
int32_t bf_gpu_pixels(uint64_t id, uint8_t *out, size_t n) {
    Gpu *g = (Gpu *)(uintptr_t)id;
    size_t want = (size_t)g->w * g->h * 4;
    return n < want || cuCtxSetCurrent(ctx) || fetch(g, g->img, out, want);
}
int32_t bf_gpu_yuv(uint64_t id, uint8_t *out, size_t n) {
    Gpu *g = (Gpu *)(uintptr_t)id;
    size_t want = (size_t)g->w * g->h * 3 / 2;
    if (n < want || cuCtxSetCurrent(ctx)) return 1;
    void *a[] = {&g->img, &g->yuv, &g->w, &g->h};
    return go(g, f_yuv, a) || fetch(g, g->yuv, out, want);
}
