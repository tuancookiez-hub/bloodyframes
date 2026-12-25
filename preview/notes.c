// Comments on the picture: the field to type in, the lines and boxes drawn on it, the cards of those already sent, and their way to
// Blood, which tells them (comments.blood). Places are kept in pixels of the film, so they stay right in a window of any size.
#include "notes.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { CARD = 0x171717, RIM = 0x3a3a3a, MARK = 0xff2a3c, MARK_EDGE = 0x1a0004 };  // marks look as review_svg draws them
enum { MAX_POINTS = 1000, MAX_STEPS = 200, MAX_LETTERS = 20000 };                 // of a line, to undo, in a comment
enum { CLOSED, WRITING, READING };

typedef struct { int boxed, n; double *at; } Drawn;                  // two corners of a box, or the points of a line: x y x y ...
typedef struct {
    uint32_t frame;
    double x, y;                                                     // where it was begun
    wchar_t *text;
    Drawn *drawn;
    int drawn_count;
    double seen;                                                     // 0 to 1
    int placed;
    RECT card;
} Note;
typedef struct { wchar_t *text; DWORD from, to; int drawn; } Step;   // the field, its selection, and how many marks there were
typedef struct { char *given, *line; } Way;                          // what Blood gets of a comment, and the line of JSON it gives back
typedef struct { char *s; size_t n, room; } Words;

static int mode, reading;                                            // reading: which comment is open
static Note draft, *sent;
static int sent_count, drawn_kept;                                   // drawn_kept: marks of the draft, with those undone
static Way *ways;                                                    // one for each comment sent. Only while the window is held.
static int handed, told, copy_wanted;
static struct { int button, boxed, real, n; POINT from, last; double at[MAX_POINTS * 2], box[4]; } pen;  // what is being drawn now
static Step steps[MAX_STEPS];
static int step_count, step_at, step_kind;
static ULONGLONG step_time;
static HWND field;
static WNDPROC plain_field;
static int composing, changed, depth, was_empty = 1;                 // depth: messages the field is dealing with, one inside another
static RECT panel, send_spot, spot;                                  // spot: where the field was put first, before it grew
static Rail rail;
static int spot_up, rows_shown, over_dot = -1, over_send;

static double within(double v, double low, double high) { return v > high ? high : v < low ? low : v; }
static int wide_of(RECT r) { return r.right - r.left; }
static int high_of(RECT r) { return r.bottom - r.top; }
static int px(const Sight *s, double v) { return (int)floor(v * s->dpi / 96 + 0.5); }
static COLORREF ref(uint32_t c) { return RGB(c >> 16, c >> 8 & 255, c & 255); }
static double film_x(const Sight *s, double x) { return within((x + 0.5 - s->picture.left) * s->width / wide_of(s->picture), 0, s->width); }
static double film_y(const Sight *s, double y) { return within((y + 0.5 - s->picture.top) * s->height / high_of(s->picture), 0, s->height); }
static double on_x(const Sight *s, double x) { return s->picture.left + within(x, 0, s->width) * wide_of(s->picture) / s->width; }
static double on_y(const Sight *s, double y) { return s->picture.top + within(y, 0, s->height) * high_of(s->picture) / s->height; }
// For numbers only: what it points to may change at once.
static Sight sight(void) { window_hold(); Sight s = window_sight(); window_free(); return s; }
static Note *open_note(void) { return mode == WRITING ? &draft : mode == READING ? &sent[reading] : NULL; }
int notes_count(void) { return sent_count; }

// ---- The field: Windows' own EDIT, so that every language, keyboard and habit works. What it cannot do by itself is here.

static wchar_t *field_text(void) {
    int n = GetWindowTextLengthW(field);
    wchar_t *t = calloc((size_t)n + 1, sizeof *t);
    if (t) GetWindowTextW(field, t, n + 1);
    return t;
}
static int is_blank(wchar_t c) { return c == L' ' || c == L'\t' || c == L'\r' || c == L'\n' || c == 0xa0 || c == 0x3000; }
// Also while the window itself is hidden, unlike IsWindowVisible.
static int field_shown(void) { return (GetWindowLongW(field, GWL_STYLE) & WS_VISIBLE) != 0; }
static int no_words(void) {
    wchar_t *t = field_text(), *c = t;
    while (c && is_blank(*c)) c++;
    int none = !c || !*c;
    free(t);
    return none;
}
static int nothing_there(void) { return !draft.drawn_count && no_words(); }

static void free_marks(Note *n, int from, int count) {
    for (int i = from; i < count; i++) free(n->drawn[i].at);
}
static void remember_selection(void) {
    if (step_count) SendMessageW(field, EM_GETSEL, (WPARAM)&steps[step_at].from, (LPARAM)&steps[step_at].to);
}
static void forget_steps(int from) { while (step_count > from) free(steps[--step_count].text); }
// Keeps the field and the marks as they are now, to come back to. Letters typed or deleted one after another are one step.
static void add_step(void) {
    wchar_t *text = field_text();
    if (!text) return;
    int grown = step_count ? (int)wcslen(text) - (int)wcslen(steps[step_at].text) : 0;
    ULONGLONG now = GetTickCount64();
    int goes_on = step_at > 0 && (grown == 1 || grown == -1) && grown == step_kind && now - step_time < 900 && steps[step_at].drawn == draft.drawn_count;
    step_kind = grown;
    step_time = now;
    // What was undone cannot come back after something new.
    forget_steps(step_at + 1);
    free_marks(&draft, draft.drawn_count, drawn_kept);
    drawn_kept = draft.drawn_count;
    if (goes_on) free(steps[step_at].text);
    else {
        if (step_count == MAX_STEPS) { free(steps[0].text); memmove(steps, steps + 1, (MAX_STEPS - 1) * sizeof *steps); step_count--; }
        step_at = step_count++;
    }
    steps[step_at] = (Step){text, 0, 0, draft.drawn_count};
    remember_selection();
}
static void replay(int way) {
    int to = step_at + way;
    if (to < 0 || to >= step_count) return;
    remember_selection();
    step_at = to;
    step_kind = 0;
    draft.drawn_count = steps[to].drawn;
    SetWindowTextW(field, steps[to].text);
    SendMessageW(field, EM_SETSEL, steps[to].from, steps[to].to);
    SendMessageW(field, EM_SCROLLCARET, 0, 0);
    was_empty = !*steps[to].text;
    window_changed();
}

// Letters and digits are one kind, signs another. Halves of rare letters and emoji count as letters.
static int kind_of(wchar_t c) { return !c || is_blank(c) ? 0 : IsCharAlphaNumericW(c) || c == L'_' || (c >= 0xd800 && c < 0xe000) ? 1 : 2; }
// What follows in this direction, or 0 at the end.
static wchar_t next_to(const wchar_t *t, int at, int way) { return way > 0 ? t[at] : at > 0 ? t[at - 1] : 0; }
static void delete_word(int way) {
    DWORD from = 0, to = 0;
    wchar_t *t = field_text(), c;
    SendMessageW(field, EM_GETSEL, (WPARAM)&from, (LPARAM)&to);
    if (t && from == to) {
        int at = (int)from, n = (int)wcslen(t);
        c = next_to(t, at, way);
        if (c == L'\n' || c == L'\r') at += 2 * way;  // the end of a line is two letters
        else {
            while ((c = next_to(t, at, way)) && c != L'\n' && c != L'\r' && !kind_of(c)) at += way;
            for (int kind = kind_of(c); kind && kind_of(next_to(t, at, way)) == kind;) at += way;
        }
        SendMessageW(field, EM_SETSEL, (WPARAM)max(0, min(at, n)), from);
    }
    free(t);
    SendMessageW(field, EM_REPLACESEL, TRUE, (LPARAM)L"");
}
// The text of the clipboard with the line ends the field wants, and without what cannot be seen.
static void paste(void) {
    if (!OpenClipboard(field)) return;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    const wchar_t *t = h ? GlobalLock(h) : NULL;
    size_t n = t ? wcsnlen(t, GlobalSize(h) / sizeof *t) : 0, k = 0;
    if (n > MAX_LETTERS) n = MAX_LETTERS;
    wchar_t *clean = malloc((n * 2 + 1) * sizeof *clean);
    for (size_t i = 0; clean && i < n; i++) {
        if (t[i] == L'\n' || (t[i] == L'\r' && (i + 1 == n || t[i + 1] != L'\n'))) { clean[k++] = L'\r'; clean[k++] = L'\n'; }
        else if (t[i] == L'\t') clean[k++] = L' ';
        else if (t[i] >= 32 && t[i] != 127) clean[k++] = t[i];
    }
    if (t) GlobalUnlock(h);
    CloseClipboard();
    if (clean) { clean[k] = 0; SendMessageW(field, EM_REPLACESEL, TRUE, (LPARAM)clean); }
    free(clean);
}

static int field_key(WPARAM k);
static LRESULT CALLBACK field_on(HWND w, UINT m, WPARAM a, LPARAM b) {
    switch (m) {
    case WM_KEYDOWN: if (field_key(a)) return 0; break;
    case WM_CHAR:
        // Control letters have been dealt with as keys. The field would ring the bell, or undo with a short memory of its own.
        if (a != 3 && (mode != WRITING || a == 127 || (a < 32 && a != 8 && a != 24 && !(a == 13 && GetKeyState(VK_SHIFT) < 0)))) return 0;
        remember_selection();
        break;
    case WM_CUT: case WM_CLEAR: case WM_IME_COMPOSITION: remember_selection(); break;
    case WM_PASTE: if (mode == WRITING) paste(); return 0;
    case WM_IME_STARTCOMPOSITION: composing = 1; InvalidateRect(w, NULL, TRUE); break;
    case WM_IME_ENDCOMPOSITION: composing = 0; InvalidateRect(w, NULL, TRUE); break;
    case WM_CONTEXTMENU: return 0;
    case WM_MOUSEWHEEL: return SendMessageW(GetParent(w), m, a, b);
    case WM_PAINT: {
        LRESULT r = CallWindowProcW(plain_field, w, m, a, b);
        if (mode == WRITING && was_empty && !composing) {
            HDC dc = GetDC(w);
            SelectObject(dc, (HFONT)SendMessageW(w, WM_GETFONT, 0, 0));
            SetTextColor(dc, ref(QUIET));
            SetBkMode(dc, TRANSPARENT);
            TextOutW(dc, 0, 0, L"Comment on this picture", 23);
            ReleaseDC(w, dc);
        }
        return r;
    }
    }
    depth++;
    LRESULT r = CallWindowProcW(plain_field, w, m, a, b);
    depth--;
    // A letter typed over a selection changes the field twice, and is one step.
    if (changed && !depth) { changed = 0; if (mode == WRITING) add_step(); }
    return r;
}
LRESULT notes_colors(HDC dc) {
    static HBRUSH ground;
    if (!ground) ground = CreateSolidBrush(ref(CARD));
    SetTextColor(dc, ref(TEXT));
    SetBkColor(dc, ref(CARD));
    return (LRESULT)ground;
}
static void fill_field(const Sight *s, const wchar_t *text, int only_read) {
    if (!field) {
        field = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_MULTILINE | ES_AUTOVSCROLL, 0, 0, 10, 10, s->window, NULL, GetModuleHandleW(NULL), NULL);
        plain_field = (WNDPROC)SetWindowLongPtrW(field, GWLP_WNDPROC, (LONG_PTR)field_on);
        SendMessageW(field, EM_SETLIMITTEXT, MAX_LETTERS, 0);
        notes_fonts();
    }
    SendMessageW(field, EM_SETREADONLY, (WPARAM)only_read, 0);
    SetWindowTextW(field, text);
    SendMessageW(field, EM_SETSEL, 0, 0);
    was_empty = !*text;
    composing = 0;
}
void notes_fonts(void) {
    if (!field) return;
    Sight s = sight();
    SendMessageW(field, WM_SETFONT, (WPARAM)s.font, TRUE);
    SendMessageW(field, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, 0);
}
void notes_focus(void) { if (mode == WRITING && !pen.real && field_shown()) SetFocus(field); }
void notes_command(int code) {
    if (mode != WRITING) return;
    // Before the field shows what was typed, so that it has grown by then.
    if (code == EN_UPDATE) notes_arrange();
    if (code != EN_CHANGE) return;
    changed = 1;
    if (was_empty != !GetWindowTextLengthW(field)) { was_empty = !was_empty; InvalidateRect(field, NULL, TRUE); }
    window_changed();
}

// ---- Opening, closing and sending

static const wchar_t *card_words(const Note *n) { return *n->text ? n->text : L"Drawing"; }

static void close_note(void) {
    if (mode == CLOSED) return;
    if (mode == WRITING) { free_marks(&draft, 0, drawn_kept); free(draft.drawn); draft = (Note){0}; drawn_kept = 0; forget_steps(0); step_at = 0; }
    mode = CLOSED;
    pen.button = pen.real = 0;
    panel = send_spot = spot = (RECT){0};
    if (GetFocus() == field) SetFocus(GetParent(field));
    ShowWindow(field, SW_HIDE);
    window_changed();
}
static void begin(int x, int y) {
    close_note();
    uint32_t frame = window_stop();
    Sight s = sight();
    fill_field(&s, L"", 0);
    mode = WRITING;
    draft = (Note){.frame = frame, .x = film_x(&s, x), .y = film_y(&s, y)};
    add_step();
    window_changed();
}
static void read_note(int i) {
    close_note();
    window_go(sent[i].frame);
    window_reach(sent[i].x, sent[i].y);
    Sight s = sight();
    fill_field(&s, card_words(&sent[i]), 1);
    mode = READING;
    reading = i;
    window_changed();
}
static int comes_after(int a, int b) { return sent[a].frame != sent[b].frame ? sent[a].frame > sent[b].frame : a > b; }
// Goes to the next comment on the time line, or the one before. Those past the end of a film that got shorter are not on it.
static void read_next(int way) {
    int best = -1;
    Sight s = sight();
    for (int i = 0; i < sent_count; i++)
        if (sent[i].frame < s.frames && i != reading && comes_after(i, reading) == (way > 0) && (best < 0 || comes_after(best, i) == (way > 0))) best = i;
    if (best >= 0) read_note(best);
}

static void add_bytes(Words *w, const char *s, size_t n) {
    if (w->n + n >= w->room) {
        char *more = realloc(w->s, (w->n + n + 64) * 2);
        if (!more) return;
        w->s = more;
        w->room = (w->n + n + 64) * 2;
    }
    memcpy(w->s + w->n, s, n);
    w->s[w->n += n] = 0;
}
static void add_words(Words *w, const char *format, ...) {
    char part[160];
    va_list args;
    va_start(args, format);
    int n = vsnprintf(part, sizeof part, format, args);
    va_end(args);
    if (n > 0) add_bytes(w, part, (size_t)n);
}
static void add_wide(Words *w, const wchar_t *text) {
    int n = WideCharToMultiByte(CP_UTF8, 0, text, -1, NULL, 0, NULL, NULL);
    char *s = n > 0 ? malloc((size_t)n) : NULL;
    if (s) { WideCharToMultiByte(CP_UTF8, 0, text, -1, s, n, NULL, NULL); add_bytes(w, s, (size_t)n - 1); }
    free(s);
}
// The draft as comment_read in comments.blood reads it: a line of numbers, the scenes, the marks, and the text.
static char *given_words(const Sight *s, const Note *n) {
    Words w = {0};
    int scenes = 0;
    for (const char *c = s->names; c && *c; c++) scenes += *c == '\n';
    add_words(&w, "%u %u %u %u %u ", s->width, s->height, s->rate_frames, s->frames, n->frame);
    add_words(&w, "%u %u %d %d %u\n", (uint32_t)within(n->x, 0, s->width - 1.0), (uint32_t)within(n->y, 0, s->height - 1.0), scenes, n->drawn_count, s->rate_per);
    if (s->names) add_bytes(&w, s->names, strlen(s->names));
    for (int i = 0; i < n->drawn_count; i++) {
        add_words(&w, n->drawn[i].boxed ? "box" : "line");
        for (int k = 0; k < n->drawn[i].n; k++) add_words(&w, " %.1f %.1f", n->drawn[i].at[k * 2], n->drawn[i].at[k * 2 + 1]);
        add_words(&w, "\n");
    }
    add_wide(&w, n->text);
    return w.s;
}
static void send_note(void) {
    if (nothing_there()) return;
    wchar_t *text = field_text(), *from = text;
    if (!text) return;
    while (is_blank(*from)) from++;
    memmove(text, from, (wcslen(from) + 1) * sizeof *text);
    for (size_t n = wcslen(text); n && is_blank(text[n - 1]);) text[--n] = 0;
    draft.text = text;
    window_hold();
    Sight s = window_sight();
    Note *notes = realloc(sent, (size_t)(sent_count + 1) * sizeof *notes);
    if (notes) sent = notes;
    Way *more = realloc(ways, (size_t)(sent_count + 1) * sizeof *more);
    if (more) ways = more;
    char *given = notes && more ? given_words(&s, &draft) : NULL;
    if (given) {
        ways[sent_count] = (Way){given, NULL};
        sent[sent_count++] = draft;
    }
    window_free();
    if (!given) { free(text); draft.text = NULL; window_say(L"There is not enough memory for this comment"); return; }
    // The marks belong to the comment now, but not those undone.
    free_marks(&draft, draft.drawn_count, drawn_kept);
    draft = (Note){0};
    drawn_kept = 0;
    close_note();
    window_wake();
}

// All comments as lines of JSON. When some are still on their way, it is done as soon as they are back.
void notes_copy(void) {
    if (!sent_count) return;
    Words w = {0};
    window_hold();
    copy_wanted = notes_untold() > 0;
    for (int i = 0; i < sent_count && !copy_wanted; i++) if (ways[i].line) { add_bytes(&w, ways[i].line, strlen(ways[i].line)); add_bytes(&w, "\n", 1); }
    window_free();
    int n = w.s ? MultiByteToWideChar(CP_UTF8, 0, w.s, -1, NULL, 0) : 0, open = 0;
    HGLOBAL h = n > 0 ? GlobalAlloc(GMEM_MOVEABLE, (size_t)n * sizeof(wchar_t)) : NULL;
    if (h) {
        MultiByteToWideChar(CP_UTF8, 0, w.s, -1, GlobalLock(h), n);
        GlobalUnlock(h);
        // Another program may be looking at the clipboard just now.
        for (int i = 0; i < 10 && !(open = OpenClipboard(GetParent(field))); i++) Sleep(10);
        if (open) { EmptyClipboard(); if (SetClipboardData(CF_UNICODETEXT, h)) h = NULL; else open = 0; CloseClipboard(); }
        if (h) GlobalFree(h);
    }
    free(w.s);
    if (copy_wanted) return;
    wchar_t words[60];
    if (open) swprintf(words, 60, sent_count == 1 ? L"Copied the comment" : L"Copied %d comments", sent_count);
    window_say(open ? words : L"Not copied: another program is using the clipboard");
}

// ---- Drawing on the picture

static void pen_down(int x, int y, int right, int boxed) {
    Sight s = sight();
    pen.button = right ? 2 : 1;
    pen.boxed = boxed;
    pen.real = 0;
    pen.n = 1;
    pen.from = pen.last = (POINT){x, y};
    pen.at[0] = pen.box[0] = film_x(&s, x);
    pen.at[1] = pen.box[1] = film_y(&s, y);
    SetCapture(s.window);
}
static void pen_to(const Sight *s, int x, int y) {
    if (!pen.real && abs(x - pen.from.x) < px(s, 4) && abs(y - pen.from.y) < px(s, 4)) return;
    pen.box[2] = film_x(s, x);
    pen.box[3] = film_y(s, y);
    if (!pen.real || abs(x - pen.last.x) > 1 || abs(y - pen.last.y) > 1) {
        // A long line keeps every second point.
        if (pen.n == MAX_POINTS) { pen.n /= 2; for (int i = 0; i < pen.n; i++) { pen.at[i * 2] = pen.at[i * 4]; pen.at[i * 2 + 1] = pen.at[i * 4 + 1]; } }
        pen.at[pen.n * 2] = pen.box[2];
        pen.at[pen.n++ * 2 + 1] = pen.box[3];
        pen.last = (POINT){x, y};
    }
    pen.real = 1;
    window_changed();
}
static Drawn pen_mark(void) { return pen.boxed ? (Drawn){1, 2, pen.box} : (Drawn){0, pen.n, pen.at}; }
static void keep_mark(void) {
    Drawn d = pen_mark();
    size_t size = (size_t)d.n * 2 * sizeof *d.at;
    double *at = malloc(size);
    Drawn *more = realloc(draft.drawn, (size_t)(drawn_kept + 1) * sizeof *more);
    if (more) draft.drawn = more;
    if (!at || !more) { free(at); return; }
    memcpy(at, d.at, size);
    free_marks(&draft, draft.drawn_count, drawn_kept);
    draft.drawn[draft.drawn_count++] = (Drawn){d.boxed, d.n, at};
    drawn_kept = draft.drawn_count;
    add_step();
}

// ---- The mouse and the keys

static int in_card(const Sight *s, const Note *n, int x, int y) {
    POINT p = {x, y};
    return n->seen > 0.1 && ((n->placed && PtInRect(&n->card, p)) || hypot(on_x(s, n->x) - x, on_y(s, n->y) - y) < px(s, 9));
}
static int card_at(int x, int y) {
    Sight s = sight();
    for (int i = sent_count; mode == CLOSED && i-- > 0;) if (in_card(&s, &sent[i], x, y)) return i;
    return -1;
}
static double dot_x(const Note *n) { return rail.place.left + (rail.span > 0 ? wide_of(rail.place) * (n->frame - rail.from) / rail.span : 0); }
static int on_rail(const Sight *s, const Note *n) { return n->frame < s->frames && dot_x(n) >= rail.place.left - 1 && dot_x(n) <= rail.place.right + 1; }
static int dot_at(int x, int y) {
    Sight s = sight();
    int best = -1;
    double nearest = px(&s, 7);
    if (y < rail.y - px(&s, 12) || y > rail.y + px(&s, 6) || IsRectEmpty(&rail.place)) return -1;
    for (int i = sent_count; i-- > 0;) {
        double away = fabs(dot_x(&sent[i]) - x);
        if (on_rail(&s, &sent[i]) && away < nearest) { nearest = away; best = i; }
    }
    return best;
}

int notes_press(int x, int y, int right, int shift, int bar) {
    POINT p = {x, y};
    Sight s = sight();
    int on_picture = !bar && s.frames && PtInRect(&s.picture, p);
    if (pen.button) return 1;
    if (mode != CLOSED && PtInRect(&panel, p)) { if (!right && PtInRect(&send_spot, p)) send_note(); return 1; }
    if (right) {
        if (on_picture) {
            if (mode != WRITING || nothing_there()) begin(x, y);
            pen_down(x, y, 1, shift);
        } else if (mode == READING || (mode == WRITING && no_words())) close_note();
        return 1;
    }
    if (mode == WRITING) {
        if (on_picture) { pen_down(x, y, 0, shift); return 1; }
        if (!no_words()) {
            if (bar == BAR_MOVES) window_say(L"Enter sends the comment, Esc drops it");
            return bar != BAR_BUTTON;
        }
        close_note();
        if (!bar) return 1;
    }
    int i = bar ? dot_at(x, y) : card_at(x, y);
    if (i >= 0) { read_note(i); return 1; }
    if (mode == READING) { close_note(); return !bar; }
    return 0;
}
int notes_move(int x, int y, int shift) {
    Sight s = sight();
    if (pen.button) { pen.boxed |= shift; pen_to(&s, x, y); return 1; }
    POINT p = {x, y};
    int dot = dot_at(x, y), send = PtInRect(&send_spot, p);
    if (dot != over_dot || send != over_send) { over_dot = dot; over_send = send; window_changed(); }
    return 0;
}
void notes_leave(void) {
    if (over_dot >= 0 || over_send) window_changed();
    over_dot = -1;
    over_send = 0;
}
int notes_release(int right) {
    if (pen.button != (right ? 2 : 1)) return pen.button != 0;
    int drawn = pen.real;
    if (drawn) keep_mark();
    pen.button = pen.real = 0;
    ReleaseCapture();
    window_changed();
    // A click beside a field without words drops the comment, also what was drawn.
    if (!drawn && !right && no_words()) { close_note(); return 1; }
    notes_arrange();
    return 1;
}
void notes_let_go(void) {
    if (!pen.button) return;
    pen.button = pen.real = 0;
    window_changed();
}
int notes_wheel(int x, int y, int by) {
    POINT p = {x, y};
    if (mode == CLOSED || !PtInRect(&panel, p)) return 0;
    // One notch of a wheel is 120 and three lines. A touchpad sends many small steps.
    static int rest;
    rest += by;
    if (SendMessageW(field, EM_GETLINECOUNT, 0, 0) > rows_shown) SendMessageW(field, EM_LINESCROLL, 0, -(rest / 40));
    rest %= 40;
    window_changed();
    return 1;
}
static int field_key(WPARAM k) {
    // The right Alt key of many keyboards comes with Ctrl, and types letters.
    int shift = GetKeyState(VK_SHIFT) < 0, ctrl = GetKeyState(VK_CONTROL) < 0 && GetKeyState(VK_MENU) >= 0;
    if (ctrl && shift && k == 'C') { notes_copy(); return 1; }
    if (mode == CLOSED) return 0;
    if (pen.button) { if (k == VK_ESCAPE) ReleaseCapture(); return 1; }
    if (k == VK_ESCAPE) { close_note(); return 1; }
    if (ctrl && k == 'A') { SendMessageW(field, EM_SETSEL, 0, -1); return 1; }
    if (mode == READING) {
        if (k == VK_SHIFT || k == VK_CONTROL || (ctrl && k == 'C')) return 0;
        if (k == 'H' || k == VK_F1 || k == VK_OEM_2) close_note();  // the list of keys goes over the picture
        if (k == VK_LEFT) read_next(-1);
        else if (k == VK_RIGHT) read_next(1);
        else window_key(k);
        return 1;
    }
    if (k == VK_F11) { window_key(k); return 1; }
    if (k == VK_RETURN && !shift) { send_note(); return 1; }
    if (ctrl && k == 'Z') { replay(shift ? 1 : -1); return 1; }
    if (ctrl && k == 'Y') { replay(1); return 1; }
    remember_selection();
    if (ctrl && k == 'V') { paste(); return 1; }
    if (ctrl && (k == VK_BACK || k == VK_DELETE)) { delete_word(k == VK_BACK ? -1 : 1); return 1; }
    window_changed();
    return 0;
}
// No letter is a command of the window while somebody writes.
int notes_key(WPARAM k) { return field_key(k) || mode == WRITING; }
HCURSOR notes_cursor(int x, int y) {
    POINT p = {x, y};
    Sight s = sight();
    LPCWSTR shape = NULL;
    if (pen.button) shape = (LPCWSTR)IDC_CROSS;
    else if (mode != CLOSED && PtInRect(&panel, p)) shape = (LPCWSTR)(PtInRect(&send_spot, p) ? IDC_HAND : IDC_ARROW);
    else if (card_at(x, y) >= 0 || dot_at(x, y) >= 0) shape = (LPCWSTR)IDC_HAND;
    else if (mode == WRITING && PtInRect(&s.picture, p) && y < s.room.bottom) shape = (LPCWSTR)IDC_CROSS;
    return shape ? LoadCursorW(NULL, shape) : NULL;
}

// ---- Places

// How much of a comment is seen: all of it on its own frame, less towards the ends of five seconds on either side, or of its scene.
// Where scenes overlap it stays with both.
static double seen_now(const Note *n, const Sight *s) {
    double from = n->frame - 5.0 * s->fps, to = n->frame + 5.0 * s->fps;
    int inside = 0;
    for (int i = 0; i < s->scene_count; i++) {
        const Mark *c = &s->scenes[i];
        if (n->frame >= c->from && n->frame < c->to) { inside = 1; from = fmax(from, c->from); to = fmin(to, c->to - 1.0); }
    }
    for (int i = 0; i < s->scene_count && !inside; i++) {
        const Mark *c = &s->scenes[i];
        if (c->to <= n->frame) from = fmax(from, c->to); else to = fmin(to, c->from - 1.0);
    }
    if (n->frame >= s->frames || s->frame < from || s->frame > to) return 0;
    if (n->frame == s->frame) return 1;
    double end = s->frame < n->frame ? from : to, t = fmin(fabs(s->frame - end) / fmin(fabs(n->frame - end), s->fps * 1.2), 1);
    return t * t * (3 - 2 * t);
}

// How much of what is drawn lies under `r`: 0 to about 1 for each mark.
static double covered(const Sight *s, const Note *n, RECT r) {
    double sum = 0;
    for (int i = 0; i < n->drawn_count; i++) {
        const Drawn *d = &n->drawn[i];
        if (d->boxed) {
            double x0 = on_x(s, fmin(d->at[0], d->at[2])), x1 = on_x(s, fmax(d->at[0], d->at[2]));
            double y0 = on_y(s, fmin(d->at[1], d->at[3])), y1 = on_y(s, fmax(d->at[1], d->at[3]));
            double w = fmin(x1, r.right) - fmax(x0, r.left), h = fmin(y1, r.bottom) - fmax(y0, r.top);
            if (w > 0 && h > 0) sum += 0.3 + w * h / fmax((x1 - x0) * (y1 - y0), 1);
        } else {
            int hits = 0;
            for (int k = 0; k < d->n; k++) {
                double x = on_x(s, d->at[k * 2]), y = on_y(s, d->at[k * 2 + 1]);
                hits += x > r.left && x < r.right && y > r.top && y < r.bottom;
            }
            if (hits) sum += 0.3 + (double)hits / d->n;
        }
    }
    return sum;
}
// The best place for something `w` by `h` beside a comment's own: near it, inside `area`, not on another card, and rather not on
// what is drawn or on other dots. Returns 0 when there is none.
static int beside(const Sight *s, RECT area, const Note *n, int w, int h, RECT *best) {
    double x = on_x(s, n->x), y = on_y(s, n->y), gap = px(s, 18), lead = px(s, 20), least = 1e9;
    if (w > wide_of(area) || h > high_of(area)) return 0;
    for (int i = 0; i < 20; i++) {
        // Right and left of it, with the first or the last line at its height; below and above; and further up and down its sides.
        double left = i < 4 || i >= 8 ? (i & 1 ? x - gap - w : x + gap) : i < 6 ? x - lead : x - w + lead;
        double top = i < 2 ? y - lead : i < 4 ? y - h + lead : i < 8 ? (i & 1 ? y - gap - h : y + gap) : y - lead + (i & 2 ? -1 : 1) * (i / 4 - 1) * (h + px(s, 8));
        RECT r = {(LONG)within(left, area.left, area.right - w), (LONG)within(top, area.top, area.bottom - h)}, crossing;
        r.right = r.left + w;
        r.bottom = r.top + h;
        double cost = i * 3 + hypot(r.left - left, r.top - top) + 250 * covered(s, n, r);
        if (x > r.left - gap / 2 && x < r.right + gap / 2 && y > r.top - gap / 2 && y < r.bottom + gap / 2) cost += 2000;
        RECT around = r;
        InflateRect(&around, px(s, 4), px(s, 4));
        for (int k = 0; k < sent_count && mode == CLOSED; k++) {
            const Note *other = &sent[k];
            POINT p = {(LONG)on_x(s, other->x), (LONG)on_y(s, other->y)};
            if (other == n || other->seen <= 0) continue;
            if (PtInRect(&around, p)) cost += 300;
            if (other->placed && IntersectRect(&crossing, &around, &other->card)) cost += 5000;
        }
        if (cost < least) { least = cost; *best = r; }
    }
    return least < 5000;
}
static RECT room_for_cards(const Sight *s) {
    int edge = px(s, 12);
    RECT r = {s->room.left + edge, s->room.top + edge, s->room.right - edge, s->room.bottom - edge};
    return r;
}
static int row_height(const Sight *s) {
    TEXTMETRICW t;
    SelectObject(s->dc, s->font);
    return GetTextMetricsW(s->dc, &t) ? t.tmHeight : px(s, 17);
}

// Puts the field beside its place, as high as its text needs. It keeps the side it has while it grows.
void notes_arrange(void) {
    static struct { RECT picture, room; int dpi, drawn, mode, open; double x, y; } was, is;
    if (copy_wanted) notes_copy();
    if (mode == CLOSED) return;
    Sight s = sight();
    if (mode == READING && (s.playing || s.frame != sent[reading].frame)) { close_note(); return; }
    // The film changed while somebody writes: the comment is on what is seen now.
    if (mode == WRITING) draft.frame = s.frame;
    Note *n = open_note();
    int pad = px(&s, 12), foot = px(&s, 34), row = row_height(&s);
    RECT area = room_for_cards(&s);
    int w = min(px(&s, 300), wide_of(area)), inner = w - pad * 2, most = (high_of(area) - pad - foot) / row;
    if (pen.real || inner < px(&s, 60) || most < 1) { ShowWindow(field, SW_HIDE); panel = send_spot = (RECT){0}; return; }
    // The number of lines depends on the width.
    RECT now;
    GetClientRect(field, &now);
    if (now.right != inner) SetWindowPos(field, NULL, 0, 0, inner, max(now.bottom, row), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    int lines = (int)SendMessageW(field, EM_GETLINECOUNT, 0, 0), rows = min(lines, min(most, 12)), h = pad + rows * row + foot;
    memset(&is, 0, sizeof is);
    is.picture = s.picture; is.room = s.room; is.dpi = s.dpi; is.drawn = n->drawn_count; is.mode = mode; is.open = reading; is.x = n->x; is.y = n->y;
    if (IsRectEmpty(&spot) || memcmp(&is, &was, sizeof is)) {
        was = is;
        if (!beside(&s, area, n, w, h, &spot)) spot = (RECT){area.left, area.top, area.left + w, area.top + h};
        spot_up = spot.bottom < on_y(&s, n->y);
    }
    rows_shown = rows;
    RECT p = {spot.left, spot_up ? spot.bottom - h : spot.top, spot.left + w, 0};
    p.top = (LONG)within(p.top, area.top, area.bottom - h);
    p.bottom = p.top + h;
    int hidden = !field_shown();
    if (memcmp(&p, &panel, sizeof p) || hidden) {
        panel = p;
        SetWindowPos(field, HWND_TOP, p.left + pad, p.top + pad, inner, rows * row, SWP_NOACTIVATE | SWP_SHOWWINDOW);
        window_changed();
    }
    if (hidden && mode == WRITING && GetActiveWindow() == s.window) SetFocus(field);
    // It scrolled when the caret went below its edge, a moment before it grew.
    if (lines <= rows) SendMessageW(field, EM_LINESCROLL, 0, -SendMessageW(field, EM_GETFIRSTVISIBLELINE, 0, 0));
}

// ---- Painting

static uint32_t mix(uint32_t under, uint32_t c, double alpha) { return over(under, c, (int)(within(alpha, 0, 1) * 256)); }
// A smooth line through `n` points of the window, with a dark edge so that it shows on any picture. Each pixel takes its distance to
// the nearest part of the line, so crossings are not darker when it is faint. A long line goes through many rows while its comment
// plays, so a row skips stretches of the line that do not come near it.
static void trace(const Sight *s, RECT clip, const double *at, int n, double wide, double alpha) {
    enum { STRETCH = 16 };
    static double low_y[MAX_POINTS / STRETCH + 1], high_y[MAX_POINTS / STRETCH + 1];
    double edge = wide / 2 + px(s, 1.25), reach = edge + 1, x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9;
    for (int k = 0; k * STRETCH + 1 < n; k++) {
        low_y[k] = 1e9;
        high_y[k] = -1e9;
        for (int i = k * STRETCH; i <= (k + 1) * STRETCH && i < n; i++) {
            x0 = fmin(x0, at[i * 2]);
            x1 = fmax(x1, at[i * 2]);
            low_y[k] = fmin(low_y[k], at[i * 2 + 1]);
            high_y[k] = fmax(high_y[k], at[i * 2 + 1]);
        }
        y0 = fmin(y0, low_y[k]);
        y1 = fmax(y1, high_y[k]);
    }
    int left = max(clip.left, (int)floor(x0 - reach)), right = min(clip.right, (int)ceil(x1 + reach));
    int top = max(clip.top, (int)floor(y0 - reach)), bottom = min(clip.bottom, (int)ceil(y1 + reach));
    float *away = right > left ? malloc((size_t)(right - left) * sizeof *away) : NULL, far_away = (float)(reach * reach);
    if (!away) return;
    for (int x = left; x < right; x++) away[x - left] = far_away;
    GdiFlush();
    for (int y = top; y < bottom; y++) {
        int low = right, high = left;
        double cy = y + 0.5;
        for (int k = 0; k * STRETCH + 1 < n; k++) {
            if (cy < low_y[k] - reach || cy > high_y[k] + reach) continue;
            for (int i = k * STRETCH; i < (k + 1) * STRETCH && i + 1 < n; i++) {
                double ax = at[i * 2], ay = at[i * 2 + 1], dx = at[i * 2 + 2] - ax, dy = at[i * 2 + 3] - ay, from = 0, to = 1;
                if (cy < fmin(ay, ay + dy) - reach || cy > fmax(ay, ay + dy) + reach) continue;
                if (fabs(dy) > 1e-6) {
                    double u = (cy - reach - ay) / dy, v = (cy + reach - ay) / dy;
                    from = within(fmin(u, v), 0, 1);
                    to = within(fmax(u, v), 0, 1);
                }
                int first = max(left, (int)floor(ax + fmin(dx * from, dx * to) - reach)), last = min(right, (int)ceil(ax + fmax(dx * from, dx * to) + reach));
                // Squares of distances, in numbers the compiler can take four at a time.
                double length = dx * dx + dy * dy;
                float ox = (float)(0.5 - ax), oy = (float)(cy - ay), sx = (float)dx, sy = (float)dy, part = length > 0 ? (float)(1 / length) : 0;
                for (int x = first; x < last; x++) {
                    float cx = (float)x + ox, t = (cx * sx + oy * sy) * part;
                    t = t < 0 ? 0 : t > 1 ? 1 : t;
                    float ex = cx - t * sx, ey = oy - t * sy, d = ex * ex + ey * ey;
                    away[x - left] = d < away[x - left] ? d : away[x - left];
                }
                low = min(low, first);
                high = max(high, last);
            }
        }
        uint32_t *line = s->bits + (size_t)y * (size_t)s->cw;
        for (int x = low; x < high; x++) {
            if (away[x - left] >= far_away) continue;
            double d = sqrt(away[x - left]);
            away[x - left] = far_away;
            line[x] = mix(mix(line[x], MARK_EDGE, within(edge + 0.5 - d, 0, 1) * 0.6 * alpha), MARK, within(wide / 2 + 0.5 - d, 0, 1) * alpha);
        }
    }
    free(away);
}
static void paint_mark(const Sight *s, RECT clip, const Drawn *d, double alpha) {
    static double at[MAX_POINTS * 2 + 10];
    if (d->boxed) {
        static const int corners[] = {0, 1, 2, 1, 2, 3, 0, 3, 0, 1};
        for (int i = 0; i < 10; i++) at[i] = i & 1 ? on_y(s, d->at[corners[i]]) : on_x(s, d->at[corners[i]]);
    } else for (int i = 0; i < d->n; i++) { at[i * 2] = on_x(s, d->at[i * 2]); at[i * 2 + 1] = on_y(s, d->at[i * 2 + 1]); }
    trace(s, clip, at, d->boxed ? 5 : d->n, px(s, 3), alpha);
}
// A short line from a comment's place to its card.
static void paint_link(const Sight *s, RECT clip, const Note *n, RECT card, double alpha) {
    double x = on_x(s, n->x), y = on_y(s, n->y), edge = px(s, 10);
    double ends[] = {x, y, within(x, card.left + edge, card.right - edge), within(y, card.top + edge, card.bottom - edge)};
    if (!IsRectEmpty(&card)) trace(s, clip, ends, 2, px(s, 1.5), alpha);
}
static void paint_dot(const Sight *s, const Note *n, double alpha) {
    double x = on_x(s, n->x), y = on_y(s, n->y), r = px(s, 5);
    window_box(x - r - px(s, 2), y - r - px(s, 2), (r + px(s, 2)) * 2, (r + px(s, 2)) * 2, r + px(s, 2), TEXT, alpha);
    window_box(x - r, y - r, r * 2, r * 2, r, RED, alpha);
}
static void paint_card(const Sight *s, RECT r) {
    window_box(r.left - 1, r.top - 1, wide_of(r) + 2, high_of(r) + 2, px(s, 8) + 1, RIM, 1);
    window_box(r.left, r.top, wide_of(r), high_of(r), px(s, 8), CARD, 1);
}
static void write_on(const Sight *s, HFONT font, uint32_t color, const wchar_t *words, RECT r, UINT how) {
    SelectObject(s->dc, font);
    SetBkMode(s->dc, TRANSPARENT);
    SetTextColor(s->dc, ref(color));
    DrawTextW(s->dc, words, -1, &r, how | DT_NOPREFIX);
}

enum { CARD_TEXT = DT_WORDBREAK | DT_EDITCONTROL | DT_END_ELLIPSIS };
// As large as three lines of its text.
static void place_card(const Sight *s, Note *n) {
    RECT area = room_for_cards(s), size = {0, 0, min(px(s, 220), wide_of(area) - px(s, 24)), 0};
    if (size.right < px(s, 40)) return;
    SelectObject(s->dc, s->font);
    DrawTextW(s->dc, card_words(n), -1, &size, DT_CALCRECT | DT_NOPREFIX | DT_WORDBREAK | DT_EDITCONTROL);
    int h = min((int)size.bottom, row_height(s) * 3) + px(s, 16);
    n->placed = beside(s, area, n, size.right + px(s, 24), h, &n->card);
}
static void paint_sent(const Sight *s, const Note *n) {
    RECT r = n->card, all = {max(r.left - 1, 0), max(r.top - 1, 0), min(r.right + 1, s->cw), min(r.bottom + 1, s->ch)};
    // Letters cannot be drawn faintly, so a faint card is drawn whole and mixed with what was there.
    size_t w = (size_t)wide_of(all), h = (size_t)high_of(all);
    uint32_t *was = n->seen < 1 ? malloc(w * h * 4) : NULL;
    GdiFlush();
    for (size_t y = 0; was && y < h; y++) memcpy(was + y * w, s->bits + (all.top + y) * (size_t)s->cw + all.left, w * 4);
    paint_card(s, r);
    RECT in = {r.left + px(s, 12), r.top + px(s, 8), r.right - px(s, 12), r.bottom - px(s, 8)};
    write_on(s, s->font, *n->text ? TEXT : QUIET, card_words(n), in, CARD_TEXT);
    GdiFlush();
    for (size_t y = 0; was && y < h; y++)
        for (size_t x = 0; x < w; x++) { uint32_t *c = s->bits + (all.top + y) * (size_t)s->cw + all.left + x; *c = mix(was[y * w + x], *c, n->seen); }
    free(was);
}
// The field's surroundings: what it says below, the button to send, and how far it is scrolled.
static void paint_panel(const Sight *s) {
    int pad = px(s, 12), button = px(s, 24);
    paint_card(s, panel);
    wchar_t words[80] = L"Enter sends, drag to draw";
    if (mode == READING) swprintf(words, 80, L"Comment %d of %d, frame %u", reading + 1, sent_count, sent[reading].frame);
    RECT foot = {panel.left + pad, panel.bottom - px(s, 32), panel.right - pad, panel.bottom - px(s, 2)};
    write_on(s, s->font, 0x807b72, words, foot, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
    send_spot = (RECT){0};
    if (mode == WRITING && !nothing_there()) {
        send_spot = (RECT){panel.right - px(s, 8) - button, panel.bottom - px(s, 6) - button, panel.right - px(s, 8), panel.bottom - px(s, 6)};
        window_box(send_spot.left, send_spot.top, button, button, button / 2.0, over_send ? LIGHT_RED : RED, 1);
        write_on(s, s->icons, TEXT, L"\xE74A", send_spot, DT_SINGLELINE | DT_CENTER | DT_VCENTER);
    }
    double lines = (double)SendMessageW(field, EM_GETLINECOUNT, 0, 0), first = (double)SendMessageW(field, EM_GETFIRSTVISIBLELINE, 0, 0);
    double room = rows_shown * row_height(s), thumb = fmax(room * rows_shown / lines, px(s, 12));
    if (lines <= rows_shown) return;
    window_box(panel.right - px(s, 6), panel.top + pad + (room - thumb) * first / (lines - rows_shown), px(s, 3), thumb, px(s, 1.5), 0x5a5a5a, 1);
}
void notes_paint_open(const Sight *s) {
    Note *n = open_note();
    RECT clip, all = {0, 0, s->cw, s->ch};
    if (!n) return;
    IntersectRect(&clip, &s->picture, &all);
    for (int i = 0; i < n->drawn_count; i++) paint_mark(s, clip, &n->drawn[i], 1);
    if (pen.real) { Drawn d = pen_mark(); paint_mark(s, clip, &d, 1); }
    paint_link(s, clip, n, panel, 1);
    if (!IsRectEmpty(&panel)) paint_panel(s);
    paint_dot(s, n, 1);
}
void notes_paint_sent(const Sight *s) {
    static struct { RECT picture, room; int dpi; } was, is;
    RECT clip, all = {0, 0, s->cw, s->ch};
    rail = (Rail){0};
    if (mode != CLOSED) return;
    IntersectRect(&clip, &s->picture, &all);
    memset(&is, 0, sizeof is);
    is.picture = s->picture; is.room = s->room; is.dpi = s->dpi;
    int moved = memcmp(&is, &was, sizeof is) != 0;
    was = is;
    // A card keeps its place for as long as it is seen: one that comes or goes never moves the one being read.
    for (int i = 0; i < sent_count; i++) { sent[i].seen = seen_now(&sent[i], s); if (moved || sent[i].seen <= 0) sent[i].placed = 0; }
    for (int i = sent_count; i-- > 0;) {
        POINT p = {(LONG)on_x(s, sent[i].x), (LONG)on_y(s, sent[i].y)};
        for (int k = 0; k < sent[i].drawn_count && sent[i].seen > 0; k++) paint_mark(s, clip, &sent[i].drawn[k], sent[i].seen);
        // In a zoomed picture its place can be out of sight, though not all that is drawn.
        if (!PtInRect(&s->room, p)) { sent[i].seen = 0; sent[i].placed = 0; }
        if (sent[i].seen > 0 && !sent[i].placed) place_card(s, &sent[i]);
    }
    for (int i = 0; i < sent_count; i++) if (sent[i].placed) paint_link(s, clip, &sent[i], sent[i].card, sent[i].seen);
    for (int i = 0; i < sent_count; i++) if (sent[i].placed) paint_sent(s, &sent[i]);
    for (int i = 0; i < sent_count; i++) if (sent[i].seen > 0) paint_dot(s, &sent[i], sent[i].seen);
}
// A dot on the time line for each comment, and what it says when the mouse is on it.
void notes_rail(const Sight *s, Rail at) {
    rail = at;
    for (int i = 0; i < sent_count; i++) {
        if (!on_rail(s, &sent[i])) continue;
        int on = i == over_dot || (mode == READING && i == reading);
        double r = px(s, on ? 5 : 3.5), x = dot_x(&sent[i]), y = rail.y;
        window_box(x - r - 1, y - r - 1, r * 2 + 2, r * 2 + 2, r + 1, BAR, 1);
        window_box(x - r, y - r, r * 2, r * 2, r, on ? LIGHT_RED : RED, 1);
    }
    if (over_dot < 0 || over_dot >= sent_count || mode != CLOSED || !on_rail(s, &sent[over_dot])) return;
    RECT size = {0};
    SelectObject(s->dc, s->font);
    DrawTextW(s->dc, card_words(&sent[over_dot]), -1, &size, DT_CALCRECT | DT_NOPREFIX | DT_SINGLELINE);
    int w = min((int)size.right + px(s, 24), min(px(s, 280), s->cw - px(s, 16))), h = px(s, 32);
    int left = (int)within(dot_x(&sent[over_dot]) - w / 2.0, px(s, 8), s->cw - px(s, 8) - w), below = rail.place.top - px(s, 6);
    RECT r = {left, below - h, left + w, below}, in = {r.left + px(s, 12), r.top, r.right - px(s, 12), r.bottom};
    paint_card(s, r);
    write_on(s, s->font, TEXT, card_words(&sent[over_dot]), in, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
}

// ---- The way to Blood. A comment is told after the one before it, so they come in the order they were sent.

int notes_next(void) { return handed == told && handed < sent_count ? ++handed : 0; }
int notes_untold(void) { return sent_count - told; }
// Writes the words of comment `id` into `out` and returns how many there are, also when they do not fit.
size_t bf_preview_comment(uint32_t id, uint8_t *out, size_t n) {
    window_hold();
    const char *given = id && id <= (uint32_t)sent_count ? ways[id - 1].given : "";
    size_t len = strlen(given);
    if (n) memcpy(out, given, min(n, len));
    window_free();
    return len;
}
// Comment `id` was told. `line` is its JSON, for `Copy all`.
void bf_preview_told(uint32_t id, const uint8_t *line, size_t n) {
    char *copy = malloc(n + 1);
    if (copy) { memcpy(copy, line, n); copy[n] = 0; }
    window_hold();
    if (id && id <= (uint32_t)sent_count) { free(ways[id - 1].line); ways[id - 1].line = copy; told = (int)id; }
    else free(copy);
    window_changed();
    window_free();
    window_wake();
}
// Whether the output goes to a window of Git Bash. It gives programs a pipe instead of a console, with a name such as
// \msys-1888ae32e00d56aa-pty0-to-master.
int32_t bf_preview_terminal(void) {
    struct { FILE_NAME_INFO info; wchar_t more[MAX_PATH]; } pipe = {0};
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (GetFileType(out) != FILE_TYPE_PIPE || !GetFileInformationByHandleEx(out, FileNameInfo, &pipe, sizeof pipe - sizeof(wchar_t))) return 0;
    const wchar_t *name = pipe.info.FileName;
    return (!wcsncmp(name, L"\\msys-", 6) || !wcsncmp(name, L"\\cygwin-", 8)) && wcsstr(name, L"-pty");
}
