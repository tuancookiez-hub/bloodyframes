// What the window (preview.c) and the comments on its picture (notes.c) know of each other. Windows only.
#ifndef BF_NOTES_H
#define BF_NOTES_H
#include <stdint.h>
#include <windows.h>

enum { GROUND = 0x0a0a0a, BAR = 0x121212, EDGE = 0x262626, RAIL = 0x383838, TEXT = 0xe3e1dd, QUIET = 0xa8a195, RED = 0xdc1f3a, LIGHT_RED = 0xff4258 };

enum { MAX_MARKS = 256 };
typedef struct { uint32_t from, to; wchar_t name[64]; } Mark;  // a scene on the time line
// A line that stands for the film or a part of it: frame `from` at its left edge, `from + span` at its right one. Comments are marked at
// the height `y`.
typedef struct { RECT place; double from, span; int y; } Rail;

// `c` over `under`; `a` from 0 to 256.
static inline uint32_t over(uint32_t under, uint32_t c, int a) {
    uint32_t rb = ((c & 0xff00ff) * a + (under & 0xff00ff) * (256 - a)) >> 8 & 0xff00ff;
    uint32_t g = ((c & 0xff00) * a + (under & 0xff00) * (256 - a)) >> 8 & 0xff00;
    return rb | g;
}

// What is on screen now, and what to draw it with. The window is measured in its own pixels, the film in pixels of the film.
typedef struct {
    HWND window;
    HDC dc;
    uint32_t *bits;
    int cw, ch, dpi;
    HFONT font, icons;
    RECT room, picture;       // the part of the window above the bar, and the picture, which can be larger
    uint32_t width, height, fps, rate_frames, rate_per, frames, frame;  // fps is the rate as a whole number, 30 for 30000 in 1001 seconds
    int playing;
    const Mark *scenes;
    int scene_count;
    const char *names;        // the same scenes, a line "from to name" for each, as Blood told them
} Sight;

// ---- preview.c

// Keeps the workers out, or the window, until window_free.
void window_hold(void);
void window_free(void);
Sight window_sight(void);                                 // for the window's thread. What it points to is only good while held
void window_wake(void);                                   // there is something for the workers to do
void window_changed(void);                                // it has to be painted again
uint32_t window_stop(void);                               // pauses, and gives the frame that is on screen
void window_go(uint32_t frame);                           // pauses at a frame
void window_reach(double x, double y);                    // moves a zoomed picture until this place of the film is on screen
void window_key(WPARAM key);
void window_say(const wchar_t *words);                    // at the top, for a moment
void window_box(double x, double y, double w, double h, double round, uint32_t color, double alpha);

// ---- notes.c. Everything is called by the window's thread, unless it says otherwise.

enum { BAR_NONE, BAR_BUTTON, BAR_MOVES };                 // what of the bar or the time line is under the mouse; BAR_MOVES changes the frame

// These return whether the comments have dealt with it. Otherwise it is the window's.
int notes_press(int x, int y, int right, int shift, int bar);
int notes_move(int x, int y, int shift);
int notes_release(int right);
int notes_wheel(int x, int y, int by);
int notes_key(WPARAM key);

void notes_let_go(void);                                  // the mouse was taken away while drawing
void notes_leave(void);                                   // it is not over the window any more
void notes_command(int code);                             // the field reports something
LRESULT notes_colors(HDC dc);                             // the field asks for its colours
HCURSOR notes_cursor(int x, int y);                       // NULL when it is the window's
void notes_focus(void);
void notes_fonts(void);                                   // the fonts were made anew
void notes_arrange(void);                                 // before painting
void notes_paint_sent(const Sight *s);
void notes_paint_open(const Sight *s);                    // later, over whatever else is on the picture
void notes_rail(const Sight *s, Rail rail);
void notes_copy(void);
int notes_count(void);

// Called by workers and the window, while it is held.
int notes_next(void);                                     // the next comment to tell, or 0
int notes_untold(void);
#endif
