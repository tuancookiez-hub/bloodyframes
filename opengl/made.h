// Pictures that are computed while a frame is drawn: shaders and 3D scenes. See made.blood.
#ifndef BF_MADE_H
#define BF_MADE_H
#include <stddef.h>
#include <stdint.h>
// A shader on the processor takes two calls: which library to use, and then the same `spec` as with OpenGL.
enum { MADE_SHADER, MADE_THREE, MADE_SOFT_LIBRARY, MADE_SOFT_SHADER };
// Where a picture goes: to `out`, as premultiplied RGBA with the top row first. When that is NULL it stays on the card, in the frame that
// worker `gpu` draws there, and gets a `number`, or -1 when OpenGL is on another card.
typedef struct { uint8_t *out; uint32_t w, h; uint64_t gpu; int32_t number; } Canvas;
// Each draws `spec`. 0 is success. 2: a thing is missing that `spec` only mentions by its number. Otherwise call made_fail first.
int shade_draw(const uint8_t *spec, size_t n, Canvas *to);
int three_draw(const uint8_t *spec, size_t n, Canvas *to);
int soft_shader_open(const uint8_t *text, size_t n);
int soft_shader_draw(const uint8_t *spec, size_t n, uint8_t *out, uint32_t w, uint32_t h);
// Remembers what went wrong on this thread, in words for the person who wrote the scene. Returns 1.
int made_fail(const char *format, ...);
// How many threads may draw one shader or 3D scene on the processor, or 0 for as many as it likes.
extern uint32_t made_most;

// Where made_fail writes on this thread: into `to` from now on, or where it did when that is NULL.
char *made_words(char *to);

// gl.c: has `run` called with `with` by a thread that has an OpenGL 3.3 core context without a visible window, and waits for it.
// What goes wrong there is told here. 0 when there is no OpenGL (made_fail has been called). `run` may be NULL, to ask just that.
int gl_run(void (*run)(void *), void *with);
// Begins to open OpenGL, for whoever knows that it will be needed, and does not wait for it.
void gl_start(void);
// Within gl_run, when a picture is done: hands over the framebuffer that is bound. `lowest`: its lowest row comes first.
int gl_deliver(Canvas *to, int lowest);
#endif
