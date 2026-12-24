// Pictures that are computed while a frame is drawn: shaders and 3D scenes. See made.blood.
#ifndef BF_MADE_H
#define BF_MADE_H
#include <stddef.h>
#include <stdint.h>
enum { MADE_SHADER, MADE_THREE };
// Each draws `spec` into `out`, w*h premultiplied RGBA with the top row first. 0 is success; otherwise call made_fail first.
int shade_draw(const uint8_t *spec, size_t n, uint8_t *out, uint32_t w, uint32_t h);
int three_draw(const uint8_t *spec, size_t n, uint8_t *out, uint32_t w, uint32_t h);
// Remembers what went wrong on this thread, in words for the person who wrote the scene. Returns 1.
int made_fail(const char *format, ...);

// gl.c: an OpenGL 3.3 core context of its own for each thread, without a visible window.
// Makes this thread's context current, opening it the first time. 0 when there is none (made_fail has been called).
int gl_begin(void);
// Lets go of it, leaving the thread as it was found.
void gl_end(void);
#endif
