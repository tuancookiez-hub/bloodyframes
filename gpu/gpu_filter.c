// Runs a layer's filters on the card. paint/card_effect.blood plans the steps, gpu_filter_kernel.c does them.
#include <stdlib.h>
#include <string.h>
#include "gpu.h"
#include "gpu_filter_ptx.h"

// In the order of the numbers in paint/card_effect.blood.
static const char *const names[] = {
    "bf_shift", "bf_flood", "bf_curves", "bf_matrix", "bf_blend", "bf_compose", "bf_arithmetic", "bf_shadow", "bf_grow", "bf_taps",
    "bf_sums", "bf_chain", "bf_box", "bf_halve", "bf_double", "bf_displace", "bf_tile", "bf_noise", "bf_light", "bf_convolve",
};
enum { KERNELS = sizeof names / sizeof *names };

// One step, counted from 1. It reads up to two sheets: 0 is the source, n is what step n wrote, -1 is none, and -2 - n is slot n of
// the worker. It writes a sheet of `w` x `h` and runs over `across` x `down` items. Its settings start at word `at` of the data.
typedef struct { int32_t kernel, a, b, w, h, across, down, at; } Step;

static Dev sheet_of(Gpu *g, const int *slot, int32_t n) { return n == -1 ? 0 : gpu_pixels_of(g, n < 0 ? -2 - n : slot[n]); }

// Gives the slot of the last step's result, or -1. The source stays.
int32_t bf_gpu_filter(uint64_t id, int32_t source, const int32_t *list, size_t numbers, const uint32_t *data, size_t words) {
    Gpu *g = gpu_of(id);
    const Step *steps = (const Step *)list;
    int n = (int)(numbers / 8), done = 0;
    if (!g || n < 1 || !words) return -1;
    // The slot of each result, and the last step that reads it; 0 when none does.
    int *slot = malloc((size_t)(n + 1) * 2 * sizeof *slot), *last = slot + n + 1;
    if (!slot) return -1;
    for (int i = 0; i <= n; i++) { slot[i] = -1; last[i] = 0; }
    slot[0] = source;
    // Backwards, so that steps nobody needs are left out and do not count as readers.
    last[n] = n + 1;
    for (int i = n; i > 0; i--) {
        if (!last[i]) continue;
        const int from[] = {steps[i - 1].a, steps[i - 1].b};
        for (int k = 0; k < 2; k++) if (from[k] >= 0 && !last[from[k]]) last[from[k]] = i;
    }
    int settings = gpu_sheet_raw(g, 1024, (uint32_t)((words + 1023) / 1024));
    if (settings < 0 || gpu_put(g, gpu_pixels_of(g, settings), data, words * 4)) goto end;
    for (int i = 1; i <= n; i++) {
        if (!last[i]) continue;
        const Step *s = &steps[i - 1];
        void *kernel = s->kernel >= 0 && s->kernel < KERNELS ? gpu_kernel(bf_filter_ptx, names[s->kernel]) : NULL;
        if (!kernel || (slot[i] = gpu_sheet_raw(g, (uint32_t)s->w, (uint32_t)s->h)) < 0) goto end;
        Dev out = gpu_pixels_of(g, slot[i]), a = sheet_of(g, slot, s->a), b = sheet_of(g, slot, s->b);
        Dev set = gpu_pixels_of(g, settings) + (Dev)s->at * 4;
        void *args[] = {&out, &a, &b, &set};
        if (gpu_launch(g, kernel, (uint32_t)s->across, (uint32_t)s->down, args)) goto end;
        for (int k = 1; k < i; k++) if (last[k] == i) { gpu_sheet_free(g, slot[k]); slot[k] = -1; }
    }
    done = 1;
end:;
    int result = done ? slot[n] : -1;
    for (int i = 1; i <= n; i++) if (slot[i] >= 0 && slot[i] != result) gpu_sheet_free(g, slot[i]);
    if (settings >= 0) gpu_sheet_free(g, settings);
    free(slot);
    return result;
}
