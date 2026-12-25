// Draws with CUDA on NVIDIA's cards. The driver is loaded at run time, so the program still starts without a card, or on a system that
// never has one.
#include "gpu.h"
#include <string.h>
#ifdef _WIN32
#define CALL __stdcall
#define DRIVER "nvcuda.dll"
#else
#define CALL
#define DRIVER "libcuda.so.1"
#endif
#define FNS(X) \
    X(cuInit, (unsigned)) X(cuDevicePrimaryCtxRetain, (void **, int)) X(cuCtxSetCurrent, (void *)) X(cuMemGetInfo_v2, (size_t *, size_t *)) \
    X(cuModuleLoadData, (void **, const void *)) X(cuModuleGetFunction, (void **, void *, const char *)) \
    X(cuMemAlloc_v2, (Dev *, size_t)) X(cuMemFree_v2, (Dev)) X(cuMemHostAlloc, (void **, size_t, unsigned)) X(cuMemFreeHost, (void *)) \
    X(cuStreamCreate, (void **, unsigned)) X(cuStreamSynchronize, (void *)) X(cuStreamDestroy_v2, (void *)) \
    X(cuMemcpyHtoD_v2, (Dev, const void *, size_t)) X(cuMemcpyHtoDAsync_v2, (Dev, const void *, size_t, void *)) X(cuMemcpyDtoHAsync_v2, (void *, Dev, size_t, void *)) \
    X(cuMemsetD32Async, (Dev, unsigned, size_t, void *)) \
    X(cuLaunchKernel, (void *, unsigned, unsigned, unsigned, unsigned, unsigned, unsigned, unsigned, void *, void **, void **))
#define DECL(n, a) static int(CALL *n) a;
FNS(DECL)

// Left for the encoder and for other programs.
#define RESERVE ((size_t)256 << 20)
#define ARGS 16

static void *ctx;
static int(CALL *release)(int);
static size_t total;
static struct { const char *ptx; void *module; } modules[8];
static volatile uint32_t life;

static int start(int asked) {
    void *lib = gpu_library(DRIVER);
    (void)asked;
    if (!lib) return 0;
#define LOAD(n, a) if (!(n = (int(CALL *) a)gpu_symbol(lib, #n))) return 0;
    FNS(LOAD)
    // Threads that wait for the card sleep meanwhile, instead of keeping a processor core busy each. Old drivers cannot do that.
    int(CALL *flags)(int, unsigned) = (int(CALL *)(int, unsigned))gpu_symbol(lib, "cuDevicePrimaryCtxSetFlags_v2");
    release = (int(CALL *)(int))gpu_symbol(lib, "cuDevicePrimaryCtxRelease_v2");
    size_t left;
    if (cuInit(0)) return 0;
    if (flags) flags(0, 4);
    return !cuDevicePrimaryCtxRetain(&ctx, 0) && !cuCtxSetCurrent(ctx) && !cuMemGetInfo_v2(&left, &total);
}
static int enter(void) { return cuCtxSetCurrent(ctx); }
// The context alone takes a few hundred MB of the card.
static void stop(void) {
    life++;
    cuCtxSetCurrent(NULL);
    if (release) release(0);
    memset(modules, 0, sizeof modules);
}
static uint32_t brand(void) { return 0x10DE; }
static size_t size(void) { return total; }

// Only with the lock held.
static void *kernel(const char *ptx, const char *name) {
    void *f = NULL;
    for (int i = 0; i < 8; i++) {
        if (modules[i].ptx && modules[i].ptx != ptx) continue;
        if (!modules[i].ptx && !cuCtxSetCurrent(ctx) && !cuModuleLoadData(&modules[i].module, ptx)) modules[i].ptx = ptx;
        if (modules[i].ptx && cuModuleGetFunction(&f, modules[i].module, name)) f = NULL;
        break;
    }
    return f;
}

static Dev take(size_t n) {
    Dev at;
    size_t left;
    return !cuMemGetInfo_v2(&left, &total) && left >= n + RESERVE && !cuMemAlloc_v2(&at, n) ? at : 0;
}
static void give(Dev at) { cuMemFree_v2(at); }
static void *host(size_t n, int back) {
    void *at;
    (void)back;
    return cuMemHostAlloc(&at, n, 0) ? NULL : at;
}
static void host_give(void *at) { cuMemFreeHost(at); }
static Dev seen(const void *at) { (void)at; return 0; }

static void *stream_open(void) {
    void *stream;
    return cuStreamCreate(&stream, 0) ? NULL : stream;
}
static void stream_close(void *stream) { cuStreamDestroy_v2(stream); }
static int up(void *stream, Dev to, const void *from, size_t n) { return cuMemcpyHtoDAsync_v2(to, from, n, stream); }
static int down(void *stream, void *to, Dev from, size_t n) { return cuMemcpyDtoHAsync_v2(to, from, n, stream); }
static int clear(void *stream, Dev at, size_t n) { return cuMemsetD32Async(at, 0, n / 4, stream); }
static int run(void *stream, void *kernel, uint32_t w, uint32_t h, uint32_t n, const uint64_t *args) {
    void *each[ARGS];
    if (n > ARGS) return 1;
    for (uint32_t i = 0; i < n; i++) each[i] = (void *)&args[i];
    return cuLaunchKernel(kernel, (w + 15) / 16, (h + 15) / 16, 1, 16, 16, 1, 0, stream, each, NULL);
}
static int stream_wait(void *stream) { return cuStreamSynchronize(stream); }
static void *context(void) { return ctx; }

const Maker gpu_cuda = {"cuda", start, enter, brand, size, kernel, take, give, host, host_give, seen, stream_open, stream_close, up, down, clear, run, stream_wait, context, stop};

// Pictures that OpenGL drew. `from` and `to` as in CUDA_MEMCPY2D, where 2 is memory of the card and 3 an array on it.
typedef struct { size_t x, y; int kind; const void *host; Dev at; void *array; size_t pitch; } Side;
typedef struct { Side from, to; size_t wide, high; } Copy;
#define SHARED(X) \
    X(cuGraphicsGLRegisterImage, (void **, unsigned, unsigned, unsigned)) X(cuGraphicsUnregisterResource, (void *)) \
    X(cuGraphicsMapResources, (unsigned, void **, void *)) X(cuGraphicsUnmapResources, (unsigned, void **, void *)) \
    X(cuGraphicsSubResourceGetMappedArray, (void **, void *, unsigned, unsigned)) X(cuMemcpy2DAsync_v2, (const Copy *, void *))
SHARED(DECL)
static volatile int shares; // 0 not looked yet, -1 no

int gpu_shares(void) {
    if (!shares && gpu_context()) {
        void *lib = gpu_library(DRIVER);
        int all = lib != NULL;
#define LOOK(n, a) if (all && !(n = (int(CALL *) a)gpu_symbol(lib, #n))) all = 0;
        SHARED(LOOK)
        shares = all ? 1 : -1;
    }
    return shares > 0 && gpu_context();
}
void *gpu_share(unsigned buffer) {
    void *shared;
    // A renderbuffer, only to be read.
    if (!gpu_shares() || cuGraphicsGLRegisterImage(&shared, buffer, 0x8D41, 1)) { shares = -1; return NULL; }
    return shared;
}
uint32_t gpu_life(void) { return life; }
void gpu_unshare(void *shared, uint32_t since) { if (since == life && gpu_context()) cuGraphicsUnregisterResource(shared); }
int32_t gpu_show_shared(uint64_t gpu, void *shared, uint32_t w, uint32_t h) {
    Gpu *g = gpu_of(gpu);
    Copy c = {{.kind = 3}, {.kind = 2, .pitch = (size_t)w * 4}, (size_t)w * 4, h};
    int32_t number = g ? gpu_shown(g, w, h, &c.to.at) : -1;
    // What OpenGL still has to do for it comes before all that the stream gets from here on.
    if (number < 0 || cuGraphicsMapResources(1, &shared, gpu_stream(g))) return -1;
    int bad = cuGraphicsSubResourceGetMappedArray(&c.from.array, shared, 0, 0) || cuMemcpy2DAsync_v2(&c, gpu_stream(g));
    return cuGraphicsUnmapResources(1, &shared, gpu_stream(g)) || bad ? -1 : number;
}

int gpu_write(Dev to, const void *from, size_t n) { return cuMemcpyHtoD_v2(to, from, n); }
