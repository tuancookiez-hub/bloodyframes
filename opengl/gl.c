// Opens OpenGL without a visible window, finds its functions, and runs all work for it on a thread of its own.
// The system's library is loaded while running: a program without shaders never touches it, and nothing has to be linked.
#ifndef _WIN32
#define _GNU_SOURCE
#endif
#include "gl.h"
#include "gpu/gpu.h"
#include <stdlib.h>
#include <string.h>

Gl gl;
static int found(void *(*find)(const char *name)) {
#define X(result, name, args) { void *f = find("gl" #name); if (!f) return 0; memcpy(&gl.name, &f, sizeof f); }
    GL_FUNCTIONS(X)
#undef X
    return 1;
}
enum { STACK = 16 << 20 };
static const char nothing[] = "Shaders and 3D need a graphics driver with OpenGL 3.3, and this computer has none";

// For each system: `open_here` makes a context that stays current on this thread. Then a lock, and bells to wait for under it.
#ifdef _WIN32
#include <windows.h>
#pragma comment(lib, "user32")
#pragma comment(lib, "gdi32")

static HMODULE lib;
static HGLRC (WINAPI *make)(HDC);
static BOOL (WINAPI *drop)(HGLRC), (WINAPI *use)(HDC, HGLRC);
static PROC (WINAPI *address)(LPCSTR);

static void *find(const char *name) {
    PROC p = address(name);
    // Some drivers answer 1, 2, 3 or -1 for "no", and functions of OpenGL 1.1 are only in the library itself.
    if ((INT_PTR)p >= -1 && (INT_PTR)p <= 3) p = (PROC)GetProcAddress(lib, name);
    return (void *)p;
}
static int library(void) {
    if (lib) return make != NULL;
    if (!(lib = LoadLibraryExW(L"opengl32.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32))) return 0;
    drop = (void *)GetProcAddress(lib, "wglDeleteContext");
    use = (void *)GetProcAddress(lib, "wglMakeCurrent");
    address = (void *)GetProcAddress(lib, "wglGetProcAddress");
    if (drop && use && address) make = (void *)GetProcAddress(lib, "wglCreateContext");
    return make != NULL;
}
static int open_here(void) {
    if (!library()) return 0;
    // A window that only receives messages is never shown, and other programs do not wait for it to answer theirs.
    HWND window = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 1, 1, HWND_MESSAGE, NULL, NULL, NULL);
    HDC dc = window ? GetDC(window) : NULL;
    PIXELFORMATDESCRIPTOR want = {.nSize = sizeof want, .nVersion = 1, .dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL, .iPixelType = PFD_TYPE_RGBA, .cColorBits = 24, .cAlphaBits = 8};
    int format = dc ? ChoosePixelFormat(dc, &want) : 0;
    HGLRC old = NULL, cx = NULL;
    if (format && SetPixelFormat(dc, format, &want) && (old = make(dc)) && use(dc, old)) {
        // Only a context of the old kind can say how to make one of the new.
        HGLRC (WINAPI *make_core)(HDC, HGLRC, const int *) = (void *)address("wglCreateContextAttribsARB");
        const int core[] = {0x2091, 3, 0x2092, 3, 0x9126, 1, 0};
        if (make_core && (cx = make_core(dc, NULL, core)) && !(use(dc, cx) && found(find))) { use(NULL, NULL); drop(cx); cx = NULL; }
    }
    if (!cx && old) use(NULL, NULL);
    if (old) drop(old);
    if (cx) return 1;
    if (dc) ReleaseDC(window, dc);
    if (window) DestroyWindow(window);
    return 0;
}

typedef CONDITION_VARIABLE Bell;
static SRWLOCK door = SRWLOCK_INIT;
static Bell more = CONDITION_VARIABLE_INIT, done = CONDITION_VARIABLE_INIT;
static void lock(void) { AcquireSRWLockExclusive(&door); }
static void unlock(void) { ReleaseSRWLockExclusive(&door); }
static void ring(Bell *b) { WakeAllConditionVariable(b); }
static void listen_for(Bell *b) { SleepConditionVariableSRW(b, &door, INFINITE, 0); }
static DWORD WINAPI hand(void *unused);
static int start_hand(void) {
    HANDLE t = CreateThread(NULL, STACK, hand, NULL, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
    if (t) CloseHandle(t);
    return t != NULL;
}
#else
#include <dlfcn.h>
#include <pthread.h>
static void *lib;
#ifdef __APPLE__
static int (*choose)(const int *want, void **format, int *n), (*make)(void *format, void *share, void **cx), (*use)(void *cx), (*forget)(void *format);

static void *find(const char *name) { return dlsym(lib, name); }
static int open_here(void) {
    if (!lib && !(lib = dlopen("/System/Library/Frameworks/OpenGL.framework/OpenGL", RTLD_LAZY | RTLD_LOCAL))) return 0;
    *(void **)&choose = find("CGLChoosePixelFormat");
    *(void **)&make = find("CGLCreateContext");
    *(void **)&use = find("CGLSetCurrentContext");
    *(void **)&forget = find("CGLDestroyPixelFormat");
    if (!choose || !make || !use || !forget || !found(find)) return 0;
    // The newest core profile, on a graphics card if there is one, also one without a screen.
    const int card[] = {99, 0x3200, 73, 96, 0}, any[] = {99, 0x3200, 0};
    void *format = NULL, *cx = NULL;
    int n = 0;
    if ((choose(card, &format, &n) || !format) && (choose(any, &format, &n) || !format)) return 0;
    if (make(format, NULL, &cx)) cx = NULL;
    forget(format);
    return cx && !use(cx);
}
#else
static void *(*address)(const char *), *(*display_of)(int platform, void *which, const int *), *(*make)(void *display, void *config, void *share, const int *);
static unsigned (*start)(void *display, int *, int *), (*bind_api)(unsigned), (*use)(void *display, void *draw, void *read, void *cx);
static unsigned (*devices)(int most, void **list, int *n), (*configs)(void *display, const int *want, void **list, int most, int *n);
static void *display;

static void *find(const char *name) { return address(name); }
static int try_display(void *d) {
    if (!d || !start(d, NULL, NULL)) return 0;
    const int core[] = {0x3098, 3, 0x30FB, 3, 0x30FD, 1, 0x3038}, any[] = {0x3040, 8, 0x3033, 0, 0x3038};
    void *config = NULL;
    int n = 0;
    // Drivers that insist on a config get one; the others need none.
    void *cx = make(d, NULL, NULL, core);
    if (!cx && configs(d, any, &config, 1, &n) && n) cx = make(d, config, NULL, core);
    if (!cx || !use(d, NULL, NULL, cx) || !found(find)) return 0;
    display = d;
    return 1;
}
static int open_here(void) {
    if (!lib && !(lib = dlopen("libEGL.so.1", RTLD_LAZY | RTLD_LOCAL))) return 0;
    *(void **)&address = dlsym(lib, "eglGetProcAddress");
    *(void **)&start = dlsym(lib, "eglInitialize");
    *(void **)&bind_api = dlsym(lib, "eglBindAPI");
    *(void **)&configs = dlsym(lib, "eglChooseConfig");
    *(void **)&make = dlsym(lib, "eglCreateContext");
    *(void **)&use = dlsym(lib, "eglMakeCurrent");
    if (!address || !start || !bind_api || !configs || !make || !use) return 0;
    *(void **)&display_of = address("eglGetPlatformDisplayEXT");
    *(void **)&devices = address("eglQueryDevicesEXT");
    if (!bind_api(0x30A2)) return 0;
    if (display) return try_display(display);
    // Graphics cards first, then Mesa without a screen.
    void *cards[16];
    int ok = 0, n = 0;
    if (!display_of) return 0;
    if (devices && devices(16, cards, &n)) for (int i = 0; i < n && !ok; i++) ok = try_display(display_of(0x313F, cards[i], NULL));
    return ok || try_display(display_of(0x31DD, NULL, NULL));
}
#endif

typedef pthread_cond_t Bell;
static pthread_mutex_t door = PTHREAD_MUTEX_INITIALIZER;
static Bell more = PTHREAD_COND_INITIALIZER, done = PTHREAD_COND_INITIALIZER;
static void lock(void) { pthread_mutex_lock(&door); }
static void unlock(void) { pthread_mutex_unlock(&door); }
static void ring(Bell *b) { pthread_cond_broadcast(b); }
static void listen_for(Bell *b) { pthread_cond_wait(b, &door); }
static void *hand(void *unused);
static int start_hand(void) {
    pthread_t t;
    pthread_attr_t with;
    pthread_attr_init(&with);
    pthread_attr_setstacksize(&with, STACK);
    pthread_attr_setdetachstate(&with, PTHREAD_CREATE_DETACHED);
    int ok = !pthread_create(&t, &with, hand, NULL);
    pthread_attr_destroy(&with);
    return ok;
}
#endif

// The settings of a new context, for the next piece of work.
static void plain(void) {
    static const GLenum off[] = {GL_BLEND, GL_DITHER, GL_DEPTH_TEST, GL_STENCIL_TEST, GL_CULL_FACE, GL_SCISSOR_TEST, GL_POLYGON_OFFSET_FILL, GL_SAMPLE_ALPHA_TO_COVERAGE, GL_FRAMEBUFFER_SRGB, GL_PRIMITIVE_RESTART, GL_PROGRAM_POINT_SIZE};
    for (size_t i = 0; i < sizeof off / sizeof *off; i++) gl.Disable(off[i]);
    gl.ColorMask(1, 1, 1, 1);
    gl.DepthMask(1);
    gl.DepthFunc(GL_LESS);
    gl.CullFace(GL_BACK);
    gl.FrontFace(GL_CCW);
    gl.BlendEquation(GL_FUNC_ADD);
    gl.PixelStorei(GL_UNPACK_ALIGNMENT, 4);
    gl.PixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    gl.PixelStorei(GL_PACK_ALIGNMENT, 4);
    gl.PixelStorei(GL_PACK_ROW_LENGTH, 0);
    gl.BindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    gl.BindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    gl.BindVertexArray(0);
    gl.BindBuffer(GL_ARRAY_BUFFER, 0);
    gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
    gl.BindRenderbuffer(GL_RENDERBUFFER, 0);
    gl.UseProgram(0);
    for (GLuint i = 16; i-- > 0;) { gl.BindSampler(i, 0); gl.ActiveTexture(GL_TEXTURE0 + i); gl.BindTexture(GL_TEXTURE_2D, 0); }
    while (gl.GetError() != GL_NO_ERROR) {}
}

typedef struct Work { void (*run)(void *); void *with; char *words; int over; struct Work *next; } Work;
static Work *first, **last = &first;
static int started, state; // `state` is 1 when there is OpenGL, and -1 when there is none.

// One thread for all workers. A second one only takes turns with it on the card, and the driver keeps a hundred megabytes for each.
static void serve(void) {
    int there = !getenv("BF_NO_OPENGL") && open_here();
    lock();
    state = there ? 1 : -1;
    ring(&done);
    while (there) {
        while (!first) listen_for(&more);
        Work *w = first;
        if (!(first = w->next)) last = &first;
        unlock();
        made_words(w->words);
        plain();
        w->run(w->with);
        lock();
        w->over = 1;
        ring(&done);
    }
    unlock();
}
#ifdef _WIN32
static DWORD WINAPI hand(void *unused) { (void)unused; serve(); return 0; }
#else
static void *hand(void *unused) { (void)unused; serve(); return NULL; }
#endif

void gl_start(void) {
    lock();
    if (!started && !(started = start_hand())) state = -1;
    unlock();
}
int gl_run(void (*run)(void *), void *with) {
    Work w = {run, with, made_words(NULL), 0, NULL};
    gl_start();
    lock();
    while (!state) listen_for(&done);
    int there = state > 0;
    if (there && run) {
        *last = &w;
        last = &w.next;
        ring(&more);
        while (!w.over) listen_for(&done);
    }
    unlock();
    return there || !made_fail(nothing);
}

// Buffers through which pictures leave, one for each size. `shared` is how the card's side that draws the film knows one.
typedef struct { uint32_t w, h; GLuint frame, buffer; void *shared; uint32_t life; uint64_t used; } Tray;
static _Thread_local Tray trays[4];

static Tray *tray_for(uint32_t w, uint32_t h) {
    static _Thread_local uint64_t clock_;
    Tray *t = trays;
    for (int i = 0; i < 4; i++) {
        if (trays[i].w == w && trays[i].h == h) { trays[i].used = ++clock_; return &trays[i]; }
        if (trays[i].used < t->used) t = &trays[i];
    }
    if (t->shared) gpu_unshare(t->shared, t->life);
    if (!t->frame) { gl.GenFramebuffers(1, &t->frame); gl.GenRenderbuffers(1, &t->buffer); }
    t->shared = NULL;
    gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, t->frame);
    gl.BindRenderbuffer(GL_RENDERBUFFER, t->buffer);
    gl.RenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, (GLsizei)w, (GLsizei)h);
    gl.FramebufferRenderbuffer(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, t->buffer);
    int whole = gl.CheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    t->w = whole ? w : 0;
    t->h = h;
    t->used = ++clock_;
    return whole ? t : NULL;
}
int gl_deliver(Canvas *to, int lowest) {
    GLint w = (GLint)to->w, h = (GLint)to->h;
    if (!to->out || lowest) {
        Tray *t = tray_for(to->w, to->h);
        if (!t) return made_fail("The graphics card has no room for a picture of %dx%d", w, h);
        gl.Disable(GL_SCISSOR_TEST);
        gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, t->frame);
        gl.BlitFramebuffer(0, 0, w, h, 0, lowest ? h : 0, w, lowest ? 0 : h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        gl.BindFramebuffer(GL_READ_FRAMEBUFFER, t->frame);
        if (!to->out) {
            // Since the card was given back and taken again, it does not know the buffer any more.
            if (t->life != gpu_life()) t->shared = NULL;
            if (!t->shared) { t->life = gpu_life(); t->shared = gpu_share(t->buffer); }
            to->number = t->shared ? gpu_show_shared(to->gpu, t->shared, to->w, to->h) : -1;
            return 0;
        }
    }
    gl.ReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, to->out);
    return 0;
}

GLuint gl_program(const char *vertex, const char *fragment, char *log, size_t n) {
    const char *text[] = {vertex, fragment};
    GLuint program = gl.CreateProgram();
    GLint ok = 1;
    log[0] = 0;
    for (int i = 0; i < 2 && ok; i++) {
        GLuint s = gl.CreateShader(i ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
        gl.ShaderSource(s, 1, &text[i], NULL);
        gl.CompileShader(s);
        gl.GetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (ok) gl.AttachShader(program, s); else gl.GetShaderInfoLog(s, (GLsizei)n, NULL, log);
        gl.DeleteShader(s); // It stays as long as the program does.
    }
    if (ok) {
        gl.LinkProgram(program);
        gl.GetProgramiv(program, GL_LINK_STATUS, &ok);
        if (!ok) gl.GetProgramInfoLog(program, (GLsizei)n, NULL, log);
    }
    if (ok) return program;
    gl.DeleteProgram(program);
    return 0;
}
