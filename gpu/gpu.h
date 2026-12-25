// What the C files that draw on the card share. gpu.c holds the workers, their sheets and pictures and the drawing of shapes. What it
// needs a driver for stands in a `Maker`: gpu_cuda.c does it with CUDA on NVIDIA's cards, gpu_vulkan.c with Vulkan on those of every
// brand. Blood does not see the difference.
//
// Every worker has one `Gpu` with a stream of its own. Work given to a stream runs in order, so memory that is given
// back can be used by the next step at once, and nothing has to wait before the frame is fetched.
// Numbers that say how it went are 0 for well. Slots are -1 when the card has no memory left.
#ifndef BF_GPU_H
#define BF_GPU_H
#include <stddef.h>
#include <stdint.h>

// An address in the memory of the card.
typedef unsigned long long Dev;
typedef struct Gpu Gpu;

// Except for `start`, these are only called when there is a card.
typedef struct {
    // As BF_CARD names it.
    const char *name;
    // Looks for a card and gets it ready. 0 when there is none that is worth it, or, when it was `asked` for by name, none at all.
    int (*start)(int asked);
    // Gets the calling thread ready. Fails when the card is lost.
    int (*enter)(void);
    // The maker of the card, by its number on the PCI bus, and how much memory it has.
    uint32_t (*brand)(void);
    size_t (*size)(void);
    // The kernel `name`. CUDA finds it in the module `ptx`; Vulkan has them all in one table. NULL when that fails.
    void *(*kernel)(const char *ptx, const char *name);
    // Memory of the card, 0 when that would leave too little for others. It is given back when the card is done with it.
    Dev (*take)(size_t n);
    void (*give)(Dev at);
    // Memory of the computer that the card reaches by itself, to send what is written there or, with `back`, to fetch.
    void *(*host)(size_t n, int back);
    void (*host_give)(void *at);
    // Where the card sees such memory, if it reads it there as fast as its own. Otherwise 0.
    Dev (*seen)(const void *host);
    void *(*open)(void);
    void (*close)(void *stream);
    // These are done in order, some time before `wait` returns. `up` and `down` copy between the card and memory from `host`.
    int (*up)(void *stream, Dev to, const void *from, size_t n);
    int (*down)(void *stream, void *to, Dev from, size_t n);
    int (*clear)(void *stream, Dev at, size_t n);
    // Runs `kernel` over `w` x `h` items with `n` arguments of eight bytes each.
    int (*run)(void *stream, void *kernel, uint32_t w, uint32_t h, uint32_t n, const uint64_t *args);
    int (*wait)(void *stream);
    // What NVIDIA's encoder works in. NULL for others.
    void *(*context)(void);
    // Gives back what the program itself holds of the card, until `start` is called again. NULL when that is next to nothing.
    void (*stop)(void);
} Maker;
extern const Maker gpu_cuda, gpu_vulkan;

// The worker behind the number Blood holds, with the card made ready for this thread. NULL when that fails.
Gpu *gpu_of(uint64_t id);

// The kernel `name`, for CUDA of a module given as PTX text. Loaded once and shared by all workers. NULL when that fails.
void *gpu_kernel(const char *ptx, const char *name);

// Sheets are premultiplied RGBA8, `w` pixels to a row, rows top to bottom. A new one is clear.
int gpu_sheet(Gpu *g, uint32_t w, uint32_t h);
// The same without clearing it, for one that is written all over.
int gpu_sheet_raw(Gpu *g, uint32_t w, uint32_t h);
void gpu_sheet_free(Gpu *g, int slot);
Dev gpu_pixels_of(Gpu *g, int slot);
void gpu_size_of(Gpu *g, int slot, uint32_t *w, uint32_t *h);

// Runs `kernel` over `w` x `h` items, after everything given to the worker before. Its `n` arguments take eight bytes each.
int gpu_launch(Gpu *g, void *kernel, uint32_t w, uint32_t h, uint32_t n, const uint64_t *args);

// Copies `n` bytes to the card, in order with the kernels. `from` may be reused as soon as this returns.
int gpu_put(Gpu *g, Dev to, const void *from, size_t n);

// A library of the system, and a function in it.
void *gpu_library(const char *name);
void *gpu_symbol(void *lib, const char *name);
// The lock that guards what workers share. Not to be held while calling anything else here.
void gpu_lock(void);
void gpu_unlock(void);

// For NVIDIA's encoder. The CUDA context, made current for this thread, or NULL when the card is not driven by CUDA.
void *gpu_context(void);
// Memory of the card that belongs to no worker. 0 when there is too little left.
Dev gpu_memory(size_t n);
void gpu_memory_free(Dev at);
// Copies `n` bytes to the card and waits for it.
int gpu_write(Dev to, const void *from, size_t n);
// Ends a frame: writes sheet `slot` to `to` as NV12 and waits until it is there.
int gpu_nv12(Gpu *g, int slot, Dev to, uint32_t w, uint32_t h, uint32_t pitch, uint32_t hd);

// For clips decoded on the card. Room for a picture of the frame being drawn and its halved copies, which the caller fills. Gives
// the number of the picture, or -1.
int32_t gpu_shown(Gpu *g, uint32_t w, uint32_t h, Dev *at);
// Where such a picture lies, and its size.
Dev gpu_shown_at(Gpu *g, int32_t number, uint32_t *w, uint32_t *h);
// The stream of a worker.
void *gpu_stream(Gpu *g);

// For pictures drawn with OpenGL, on a thread whose context is current. Whether they can stay on the card, which only CUDA does so far.
int gpu_shares(void);
// Lets the card read the renderbuffer `buffer`. NULL when OpenGL draws on another card.
void *gpu_share(unsigned buffer);
// How often the card was given back. What was shared before that is gone. `life` is what this gave when it was shared.
uint32_t gpu_life(void);
void gpu_unshare(void *shared, uint32_t life);
// Copies it into the frame that worker `gpu` draws. Gives the number of the picture, or -1.
int32_t gpu_show_shared(uint64_t gpu, void *shared, uint32_t w, uint32_t h);

#endif
