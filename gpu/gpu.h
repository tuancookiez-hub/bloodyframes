// What the C files that draw on the card share. gpu.c holds the driver, the memory and the drawing of shapes.
//
// Every worker has one `Gpu` with a stream of its own. Work given to a stream runs in order, so memory that is given
// back can be used by the next step at once, and nothing has to wait before the frame is fetched.
// Numbers that say how it went are 0 for well. Slots are -1 when the card has no memory left.
#ifndef BF_GPU_H
#define BF_GPU_H
#include <stddef.h>
#include <stdint.h>

typedef unsigned long long Dev;
typedef struct Gpu Gpu;

// The worker behind the number Blood holds, with the card made current for this thread. NULL when that fails.
Gpu *gpu_of(uint64_t id);

// The kernel `name` of a module given as PTX text. Loaded once and shared by all workers. NULL when that fails.
void *gpu_kernel(const char *ptx, const char *name);

// Sheets are premultiplied RGBA8, `w` pixels to a row, rows top to bottom. A new one is clear.
int gpu_sheet(Gpu *g, uint32_t w, uint32_t h);
// The same without clearing it, for one that is written all over.
int gpu_sheet_raw(Gpu *g, uint32_t w, uint32_t h);
void gpu_sheet_free(Gpu *g, int slot);
Dev gpu_pixels_of(Gpu *g, int slot);
void gpu_size_of(Gpu *g, int slot, uint32_t *w, uint32_t *h);

// Runs `kernel` over `w` x `h` pixels in groups of 16 x 16, after everything given to the worker before.
// `args` points to the kernel's arguments, which are copied.
int gpu_launch(Gpu *g, void *kernel, uint32_t w, uint32_t h, void **args);

// Copies `n` bytes to the card, in order with the kernels. `from` may be reused as soon as this returns.
int gpu_put(Gpu *g, Dev to, const void *from, size_t n);

// For the encoder. The context, made current for this thread, or NULL without a card.
void *gpu_context(void);
// A library of the driver, and a function in it.
void *gpu_library(const char *name);
void *gpu_symbol(void *lib, const char *name);
// The lock that guards what workers share. Not to be held while calling anything else here.
void gpu_lock(void);
void gpu_unlock(void);
// Memory of the card that belongs to no worker. 0 when there is too little left.
Dev gpu_memory(size_t n);
void gpu_memory_free(Dev at);
// Copies `n` bytes to the card and waits for it.
int gpu_write(Dev to, const void *from, size_t n);
// Ends a frame: writes sheet `slot` to `to` as NV12 and waits until it is there.
int gpu_nv12(Gpu *g, int slot, Dev to, uint32_t w, uint32_t h, uint32_t pitch, uint32_t hd);

#endif
