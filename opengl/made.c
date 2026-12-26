// Hands a computed picture to the part that draws it.
#include "made.h"
#include "gpu/gpu.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

enum { WORDS = 4096 };
static _Thread_local char own[WORDS], *place;
char *made_words(char *to) { return place = to ? to : place ? place : own; }
int made_fail(const char *format, ...) {
    va_list args;
    va_start(args, format);
    vsnprintf(made_words(NULL), WORDS, format, args);
    va_end(args);
    return 1;
}
uint32_t made_most;
void bf_made_limit(uint32_t threads) { made_most = threads; }
uint32_t bf_made_most(void) { return made_most; }
int32_t bf_made_draw(int32_t kind, const uint8_t *spec, size_t n, uint8_t *out, size_t size, uint32_t w, uint32_t h) {
    made_words(NULL)[0] = 0;
    if (!w || !h || size / 4 / w < h) return made_fail("A picture needs a width and a height");
    if (kind == MADE_SOFT_LIBRARY) return soft_shader_open(spec, n);
    if (kind == MADE_SOFT_SHADER) return soft_shader_draw(spec, n, out, w, h);
    Canvas to = {out, w, h, 0, -1};
    return kind == MADE_SHADER ? shade_draw(spec, n, &to) : three_draw(spec, n, &to);
}
// Draws like bf_made_draw, but the picture stays on the card, in the frame that worker `gpu` draws. Gives its number there. -1: it
// cannot stay, so bf_made_draw has to be asked. Below that something is wrong: -2 stands for the 1 of bf_made_draw, -3 for its 2.
int32_t bf_made_show(int32_t kind, const uint8_t *spec, size_t n, uint64_t gpu, uint32_t w, uint32_t h) {
    made_words(NULL)[0] = 0;
    if (!w || !h || !gpu_shares()) return -1;
    Canvas to = {NULL, w, h, gpu, -1};
    int bad = kind == MADE_SHADER ? shade_draw(spec, n, &to) : three_draw(spec, n, &to);
    return bad ? -1 - bad : to.number;
}
// Whether this computer can draw with OpenGL. BF_NO_OPENGL in the environment says no, to try the other way.
int32_t bf_made_there(void) { return gl_run(NULL, NULL); }
void bf_made_start(void) { gl_start(); }
uint64_t bf_made_text(uint8_t *out, size_t n) {
    size_t len = strlen(made_words(NULL));
    if (len <= n) memcpy(out, made_words(NULL), len);
    return len;
}
