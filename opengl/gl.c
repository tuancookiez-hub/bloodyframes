// Opens OpenGL without a visible window, one context for each thread, and finds its functions.
// The system's library is loaded while running: a program without shaders never touches it, and nothing has to be linked.
#ifndef _WIN32
#define _GNU_SOURCE
#endif
#include "gl.h"
#include <stdlib.h>
#include <string.h>

Gl gl;
static int found(void *(*find)(const char *name)) {
#define X(result, name, args) { void *f = find("gl" #name); if (!f) return 0; memcpy(&gl.name, &f, sizeof f); }
    GL_FUNCTIONS(X)
#undef X
    return 1;
}
static const char nothing[] = "Shaders and 3D need a graphics driver with OpenGL 3.3, and this computer has none";

// For each system: `open_here` makes a context for this thread, `enter` makes it current and `leave` lets go of it. Opening
// happens under a lock, because drivers do not agree on whether it may happen twice at once.
#ifdef _WIN32
#include <windows.h>
#pragma comment(lib, "user32")
#pragma comment(lib, "gdi32")

static HMODULE lib;
static HGLRC (WINAPI *make)(HDC);
static BOOL (WINAPI *drop)(HGLRC), (WINAPI *use)(HDC, HGLRC);
static PROC (WINAPI *address)(LPCSTR);
static HGLRC (WINAPI *current)(void);
static HDC (WINAPI *current_dc)(void);
static HGLRC (WINAPI *make_core)(HDC, HGLRC, const int *);
static _Thread_local struct { HDC dc; HGLRC cx; } mine, before;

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
    current = (void *)GetProcAddress(lib, "wglGetCurrentContext");
    current_dc = (void *)GetProcAddress(lib, "wglGetCurrentDC");
    if (drop && use && address && current && current_dc) make = (void *)GetProcAddress(lib, "wglCreateContext");
    return make != NULL;
}
static int open_here(void) {
    if (!library()) return 0;
    // A window that only receives messages is never shown, and other programs do not wait for it to answer theirs.
    HWND window = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 1, 1, HWND_MESSAGE, NULL, NULL, NULL);
    HDC dc = window ? GetDC(window) : NULL;
    PIXELFORMATDESCRIPTOR want = {.nSize = sizeof want, .nVersion = 1, .dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL, .iPixelType = PFD_TYPE_RGBA, .cColorBits = 24, .cAlphaBits = 8};
    int format = dc ? ChoosePixelFormat(dc, &want) : 0;
    HGLRC old = NULL, cx = NULL, outer = current();
    HDC outer_dc = current_dc();
    if (format && SetPixelFormat(dc, format, &want) && (old = make(dc)) && use(dc, old)) {
        // Only a context of the old kind can say how to make one of the new.
        make_core = (void *)address("wglCreateContextAttribsARB");
        const int core[] = {0x2091, 3, 0x2092, 3, 0x9126, 1, 0};
        if (make_core && (cx = make_core(dc, NULL, core)) && !(use(dc, cx) && found(find))) { use(NULL, NULL); drop(cx); cx = NULL; }
    }
    use(outer_dc, outer);
    if (old) drop(old);
    if (!cx) { if (dc) ReleaseDC(window, dc); if (window) DestroyWindow(window); return 0; }
    mine.dc = dc;
    mine.cx = cx;
    return 1;
}
static int enter(void) {
    before.dc = current_dc();
    before.cx = current();
    return use(mine.dc, mine.cx);
}
static void leave(void) { use(before.dc, before.cx); }
static SRWLOCK opening = SRWLOCK_INIT;
static void lock(void) { AcquireSRWLockExclusive(&opening); }
static void unlock(void) { ReleaseSRWLockExclusive(&opening); }
#else
#include <dlfcn.h>
#include <pthread.h>
static pthread_mutex_t opening = PTHREAD_MUTEX_INITIALIZER;
static void lock(void) { pthread_mutex_lock(&opening); }
static void unlock(void) { pthread_mutex_unlock(&opening); }
static void *lib;
#ifdef __APPLE__
static int (*choose)(const int *want, void **format, int *n), (*make)(void *format, void *share, void **cx), (*use)(void *cx), (*forget)(void *format);
static void *(*current)(void);
static _Thread_local struct { void *cx; } mine, before;

static void *find(const char *name) { return dlsym(lib, name); }
static int open_here(void) {
    if (!lib && !(lib = dlopen("/System/Library/Frameworks/OpenGL.framework/OpenGL", RTLD_LAZY | RTLD_LOCAL))) return 0;
    *(void **)&choose = find("CGLChoosePixelFormat");
    *(void **)&make = find("CGLCreateContext");
    *(void **)&use = find("CGLSetCurrentContext");
    *(void **)&current = find("CGLGetCurrentContext");
    *(void **)&forget = find("CGLDestroyPixelFormat");
    if (!choose || !make || !use || !current || !forget || !found(find)) return 0;
    // The newest core profile, on a graphics card if there is one, also one without a screen.
    const int card[] = {99, 0x3200, 73, 96, 0}, any[] = {99, 0x3200, 0};
    void *format = NULL, *cx = NULL;
    int n = 0;
    if ((choose(card, &format, &n) || !format) && (choose(any, &format, &n) || !format)) return 0;
    if (make(format, NULL, &cx)) cx = NULL;
    forget(format);
    mine.cx = cx;
    return cx != NULL;
}
static int enter(void) { before.cx = current(); return !use(mine.cx); }
static void leave(void) { use(before.cx); }
#else
static void *(*address)(const char *), *(*display_of)(int platform, void *which, const int *), *(*make)(void *display, void *config, void *share, const int *);
static unsigned (*start)(void *display, int *, int *), (*bind_api)(unsigned), (*use)(void *display, void *draw, void *read, void *cx), (*api_now)(void);
static unsigned (*devices)(int most, void **list, int *n), (*configs)(void *display, const int *want, void **list, int most, int *n);
static void *(*current)(void), *(*current_display)(void), *(*current_surface)(int);
static void *display;
static _Thread_local struct { void *display, *draw, *read, *cx; unsigned api; } mine, before;

static void *find(const char *name) { return address(name); }
static void remember(void) {
    before.api = api_now();
    before.display = current_display();
    before.cx = current();
    before.draw = current_surface(0x3059);
    before.read = current_surface(0x305A);
}
static void leave(void) {
    use(display, NULL, NULL, NULL);
    bind_api(before.api);
    if (before.cx) use(before.display, before.draw, before.read, before.cx);
}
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
    mine.cx = cx;
    return 1;
}
static int open_here(void) {
    if (!lib && !(lib = dlopen("libEGL.so.1", RTLD_LAZY | RTLD_LOCAL))) return 0;
    *(void **)&address = dlsym(lib, "eglGetProcAddress");
    *(void **)&start = dlsym(lib, "eglInitialize");
    *(void **)&bind_api = dlsym(lib, "eglBindAPI");
    *(void **)&api_now = dlsym(lib, "eglQueryAPI");
    *(void **)&configs = dlsym(lib, "eglChooseConfig");
    *(void **)&make = dlsym(lib, "eglCreateContext");
    *(void **)&use = dlsym(lib, "eglMakeCurrent");
    *(void **)&current = dlsym(lib, "eglGetCurrentContext");
    *(void **)&current_display = dlsym(lib, "eglGetCurrentDisplay");
    *(void **)&current_surface = dlsym(lib, "eglGetCurrentSurface");
    if (!address || !start || !bind_api || !api_now || !configs || !make || !use || !current || !current_display || !current_surface) return 0;
    *(void **)&display_of = address("eglGetPlatformDisplayEXT");
    *(void **)&devices = address("eglQueryDevicesEXT");
    remember();
    int ok = 0;
    if (bind_api(0x30A2)) {
        if (display) ok = try_display(display);
        else if (display_of) {
            // Graphics cards first, then Mesa without a screen.
            void *cards[16];
            int n = 0;
            if (devices && devices(16, cards, &n)) for (int i = 0; i < n && !ok; i++) ok = try_display(display_of(0x313F, cards[i], NULL));
            if (!ok) ok = try_display(display_of(0x31DD, NULL, NULL));
        }
    }
    leave();
    return ok;
}
static int enter(void) {
    remember();
    if (bind_api(0x30A2) && use(display, NULL, NULL, mine.cx)) return 1;
    leave();
    return 0;
}
#endif
#endif

int gl_begin(void) {
    static _Thread_local int state; // 1 open, -1 there is none
    if (!state) {
        lock();
        state = !getenv("BF_NO_OPENGL") && open_here() ? 1 : -1;
        unlock();
    }
    if (state < 0) return !made_fail(nothing);
    if (!enter()) return !made_fail("The graphics driver stopped answering");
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
    return 1;
}
void gl_end(void) { leave(); }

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
