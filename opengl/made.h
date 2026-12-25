// Pictures that are computed while a frame is drawn: shaders and 3D scenes. See made.blood.
#ifndef BF_MADE_H
#define BF_MADE_H
#include <stddef.h>
#include <stdint.h>
// A shader on the processor takes two calls: which library to use, and then the same `spec` as with OpenGL.
enum { MADE_SHADER, MADE_THREE, MADE_SOFT_LIBRARY, MADE_SOFT_SHADER };
// Each draws `spec` into `out`, w*h premultiplied RGBA with the top row first. 0 is success; otherwise call made_fail first.
int shade_draw(const uint8_t *spec, size_t n, uint8_t *out, uint32_t w, uint32_t h);
int three_draw(const uint8_t *spec, size_t n, uint8_t *out, uint32_t w, uint32_t h);
int soft_shader_open(const uint8_t *text, size_t n);
int soft_shader_draw(const uint8_t *spec, size_t n, uint8_t *out, uint32_t w, uint32_t h);
// Remembers what went wrong on this thread, in words for the person who wrote the scene. Returns 1.
int made_fail(const char *format, ...);
// How many threads may draw one shader or 3D scene on the processor, or 0 for as many as it likes.
extern uint32_t made_most;

// gl.c: an OpenGL 3.3 core context of its own for each thread, without a visible window.
// Makes this thread's context current, opening it the first time. 0 when there is none (made_fail has been called).
int gl_begin(void);
// Lets go of it, leaving the thread as it was found.
void gl_end(void);
#endif
