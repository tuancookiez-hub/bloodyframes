// What the window (preview.c) asks of the time line under its picture (line.c). Windows only.
#ifndef BF_LINE_H
#define BF_LINE_H
#include "notes.h"

// ---- For the window's thread, while the window is held

int line_high(int window_high, int dpi, int upright);     // in pixels, 0 while it is hidden
int line_zoomed(void);                                    // whether it shows only a part of the film
void line_part(double *from, double *span);               // which part, in frames. A span of 0 is all of it
void line_paint(const Sight *s);
void line_fonts(int dpi);

uint32_t line_frame(const Sight *s, int x);               // the frame at a place of the window
void line_point(const Sight *s, int x);                   // the mouse is there, or with -1 somewhere else
void line_pull(const Sight *s, int x);                    // somebody drags, perhaps beyond an end: then it moves along
void line_follow(uint32_t frame, uint32_t frames);        // keeps the frame on screen in view
void line_wheel(const Sight *s, int x, int y, int by, int zoom, int sideways);
void line_zoom(const Sight *s, double by);                // so many times closer, around the frame on screen. 0 shows the whole film
void line_size(int high, int dpi);                        // makes it so many pixels high. 0: as it comes
void line_toggle(void);

// ---- For workers too, while the window is held

void line_film(uint32_t film, uint32_t frames, const Mark *scenes, int count);
enum { JOB = 8 };                                         // words of a job, see bf_preview_next
// Asks for a small picture: `job` as in bf_preview_next, of kind 4. With `pointed` only for the one under the mouse.
int line_next(uint32_t *job, int pointed);
// Takes over `pixels`, or learns with NULL that there is no such picture.
void line_done(const uint32_t *job, uint32_t *pixels);
// Whether it could use a frame that was drawn for the window, and how large.
int line_wants(uint32_t film, uint32_t frame, int *w, int *h);
void line_keep(uint32_t film, uint32_t frame, uint32_t *pixels, int w, int h);

#endif
