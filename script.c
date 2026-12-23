// One QuickJS engine per worker. Loads a scene file and its imports, and turns a frame number into SVG text.
#ifndef _WIN32
#define _XOPEN_SOURCE 700
#define _DARWIN_C_SOURCE
#endif
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <ucontext.h>
#endif
#include "vendor/quickjs/quickjs.h"
#include "runtime_js.h"

enum { DONE, FAILED, ASKING };
enum { STACK = 4 << 20, JS_STACK = 1 << 20, SECONDS_PER_FRAME = 10 };

// JavaScript runs on a stack of its own, so that it can stop in the middle of a frame to ask Blood something and go on
// from there with the answer.
typedef struct Script Script;
struct Script {
    JSRuntime *rt; JSContext *cx;
    char *text; size_t len;       // the last result, message or question
    char *files, *dir;            // dir: the folder of the scene file, with its slash
    char *answer; size_t answer_len; int answer_ok;
    int32_t (*job)(Script *); const char *call; char *path; uint32_t index;
    int32_t state; time_t deadline; int late;
#ifdef _WIN32
    LPVOID here, there;
#else
    ucontext_t here, there; void *stack;
#endif
};

static void work(Script *s);
#ifdef _WIN32
static VOID CALLBACK begin(LPVOID s) { work(s); }
static int strand_open(Script *s) { return (s->there = CreateFiberEx(64 << 10, STACK, FIBER_FLAG_FLOAT_SWITCH, begin, s)) != NULL; }
static void strand_close(Script *s) { if (s->there) DeleteFiber(s->there); }
static void leave(Script *s) { SwitchToFiber(s->here); }
static void enter(Script *s) {
    int borrowed = IsThreadAFiber();
    s->here = borrowed ? GetCurrentFiber() : ConvertThreadToFiberEx(NULL, FIBER_FLAG_FLOAT_SWITCH);
    if (!s->here) { s->state = FAILED; return; }
    SwitchToFiber(s->there);
    if (!borrowed) ConvertFiberToThread();
}
#else
static void begin(unsigned high, unsigned low) { work((Script *)(((uintptr_t)high << 16 << 16) | low)); }
static int strand_open(Script *s) {
    if (!(s->stack = malloc(STACK)) || getcontext(&s->there)) return 0;
    s->there.uc_stack.ss_sp = s->stack;
    s->there.uc_stack.ss_size = STACK;
    s->there.uc_link = NULL;
    makecontext(&s->there, (void (*)(void))begin, 2, (unsigned)((uintptr_t)s >> 16 >> 16), (unsigned)(uintptr_t)s);
    return 1;
}
static void strand_close(Script *s) { free(s->stack); }
static void leave(Script *s) { swapcontext(&s->there, &s->here); }
static void enter(Script *s) { swapcontext(&s->here, &s->there); }
#endif
static FILE *open_utf8(const char *path) {
#ifdef _WIN32
    wchar_t wide[4096];
    return MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, 4096) ? _wfopen(wide, L"rb") : NULL;
#else
    return fopen(path, "rb");
#endif
}

static void keep(Script *s, const char *text, size_t len) {
    free(s->text);
    s->text = malloc(len + 1);
    s->len = s->text ? len : 0;
    if (s->text) { memcpy(s->text, text, len); s->text[len] = 0; }
}
// The message, then where it happened: only lines of the scene's own files, without columns, which JSX moves.
static int32_t failed(Script *s) {
    JSValue e = JS_GetException(s->cx), stack = JS_IsObject(e) ? JS_GetPropertyStr(s->cx, e, "stack") : JS_UNDEFINED;
    const char *m = JS_ToCString(s->cx, e), *at = JS_IsString(stack) ? JS_ToCString(s->cx, stack) : NULL;
    size_t n = (m ? strlen(m) : 0) + (at ? strlen(at) : 0) + 128, w = 0;
    char *both = malloc(n);
    if (both) {
        w = (size_t)snprintf(both, n, "%s", s->late ? "The scene ran for 10 seconds without finishing a frame. Is there a loop that never ends?" : m ? m : "Unknown error");
        for (const char *line = at; line && *line;) {
            const char *end = strchr(line, '\n'), *next = end ? end + 1 : line + strlen(line);
            if (!end) end = next;
            const char *own = strstr(line, "bloodyframes"), *start = strstr(line, "<start>"), *native = strstr(line, "(native)"), *jsx = strstr(line, "jsx.js:");
            const char *file = strpbrk(line, "/\\");
            int skip = (own && own < end && (!file || file > own)) || (start && start < end) || (native && native < end) || (jsx && jsx < end && jsx[-1] == '(');
            if (!skip && end > line) {
                const char *stop = end;
                if (stop[-1] == ')') stop--;
                const char *digits = stop;
                while (digits > line && digits[-1] >= '0' && digits[-1] <= '9') digits--;
                const char *before = digits > line && digits[-1] == ':' ? digits - 1 : line;
                if (digits < stop && before > line && before[-1] >= '0' && before[-1] <= '9') stop = before;
                both[w++] = '\n';
                memcpy(both + w, line, (size_t)(stop - line)); w += (size_t)(stop - line);
                if (end[-1] == ')') both[w++] = ')';
            }
            line = next;
        }
        keep(s, both, w);
        free(both);
    }
    JS_FreeCString(s->cx, m); JS_FreeCString(s->cx, at);
    JS_FreeValue(s->cx, stack); JS_FreeValue(s->cx, e);
    return FAILED;
}
static char *read_all(const char *path, size_t *len) {
    FILE *f = open_utf8(path);
    if (!f) return NULL;
    char *buf = NULL;
    size_t cap = 0, n = 0, got;
    do {
        if (cap - n < 65536) { char *b = realloc(buf, cap = cap * 2 + 65537); if (!b) { free(buf); fclose(f); return NULL; } buf = b; }
        n += got = fread(buf + n, 1, cap - n - 1, f);
    } while (got);
    fclose(f);
    buf[*len = n] = 0;
    return buf;
}
static void remember(Script *s, const char *path) {
    size_t a = s->files ? strlen(s->files) : 0, b = strlen(path);
    for (const char *at = s->files; at; at = strchr(at, '\n'), at = at ? at + 1 : NULL)
        if (!strncmp(at, path, b) && at[b] == '\n') return;
    char *all = realloc(s->files, a + b + 2);
    if (!all) return;
    memcpy(all + a, path, b); all[a + b] = '\n'; all[a + b + 1] = 0;
    s->files = all;
}
static JSModuleDef *compile(JSContext *cx, const char *src, size_t len, const char *name) {
    JSValue f = JS_Eval(cx, src, len, name, JS_EVAL_TYPE_MODULE | JS_EVAL_FLAG_COMPILE_ONLY);
    if (JS_IsException(f)) return NULL;
    JSModuleDef *m = JS_VALUE_GET_PTR(f);
    JS_FreeValue(cx, f);
    return m;
}
static int is_code(const char *name) {
    const char *dot = strrchr(name, '.');
    return dot && (!strcmp(dot, ".js") || !strcmp(dot, ".jsx") || !strcmp(dot, ".mjs"));
}
static JSModuleDef *load(JSContext *cx, const char *name, void *opaque) {
    for (size_t i = 0; i < sizeof bf_modules / sizeof *bf_modules; i++)
        if (!strcmp(name, bf_modules[i].name)) return compile(cx, bf_modules[i].src, bf_modules[i].len, name);
    if (!strncmp(name, "bloodyframes", 12) && (!name[12] || name[12] == '/')) { JS_ThrowReferenceError(cx, "There is no module '%s'", name); return NULL; }
    if (!strchr(name, '.') && !strchr(name, '/')) {
        JS_ThrowReferenceError(cx, "Cannot import '%s': scenes can import from 'bloodyframes' and from files, such as './parts.jsx'", name);
        return NULL;
    }
    JSValue global = JS_GetGlobalObject(cx), out;
    if (is_code(name)) {
        size_t len;
        remember(opaque, name);
        char *src = read_all(name, &len);
        if (!src) { JS_FreeValue(cx, global); JS_ThrowReferenceError(cx, "Cannot open %s", name); return NULL; }
        JSValue jsx = JS_GetPropertyStr(cx, global, "__jsx"), args[2] = { JS_NewStringLen(cx, src, len), JS_NewString(cx, name) };
        free(src);
        out = JS_Call(cx, jsx, JS_UNDEFINED, 2, args);
        JS_FreeValue(cx, args[0]); JS_FreeValue(cx, args[1]); JS_FreeValue(cx, jsx);
    } else {
        // A data file is a module whose default export is its content.
        JSValue path = JS_NewString(cx, name), quoted = JS_JSONStringify(cx, path, JS_UNDEFINED, JS_UNDEFINED);
        const char *q = JS_ToCString(cx, quoted);
        size_t n = (q ? strlen(q) : 0) + 64;
        char *src = malloc(n);
        if (src) snprintf(src, n, "export default globalThis.__data(%s)", q ? q : "''");
        out = src ? JS_NewString(cx, src) : JS_ThrowOutOfMemory(cx);
        free(src);
        JS_FreeCString(cx, q); JS_FreeValue(cx, quoted); JS_FreeValue(cx, path);
    }
    JS_FreeValue(cx, global);
    size_t len;
    JSModuleDef *m = NULL;
    const char *text = JS_IsException(out) ? NULL : JS_ToCStringLen(cx, &len, out);
    if (text) m = compile(cx, text, len, name);
    JS_FreeCString(cx, text); JS_FreeValue(cx, out);
    return m;
}

// __ask("kind\nargs"): waits for Blood to call bf_js_answer.
static JSValue js_ask(JSContext *cx, JSValueConst self, int argc, JSValueConst *argv) {
    (void)self; (void)argc;
    Script *s = JS_GetContextOpaque(cx);
    size_t len;
    const char *q = JS_ToCStringLen(cx, &len, argv[0]);
    if (!q) return JS_EXCEPTION;
    keep(s, q, len);
    JS_FreeCString(cx, q);
    s->state = ASKING;
    leave(s);
    s->deadline = time(NULL) + SECONDS_PER_FRAME;
    JSValue r = s->answer_ok ? JS_NewStringLen(cx, s->answer ? s->answer : "", s->answer_len) : JS_ThrowPlainError(cx, "%s", s->answer ? s->answer : "No answer");
    free(s->answer);
    s->answer = NULL;
    return r;
}
// __read(name, media): the text of a file, from `media` beside the scene or as it is.
static JSValue js_read(JSContext *cx, JSValueConst self, int argc, JSValueConst *argv) {
    (void)self; (void)argc;
    Script *s = JS_GetContextOpaque(cx);
    const char *name = JS_ToCString(cx, argv[0]);
    if (!name) return JS_EXCEPTION;
    int media = JS_ToBool(cx, argv[1]) > 0;
    size_t n = strlen(name) + (s->dir ? strlen(s->dir) : 0) + 8, len;
    char *path = malloc(n);
    if (!path) { JS_FreeCString(cx, name); return JS_ThrowOutOfMemory(cx); }
    snprintf(path, n, "%s%s%s", media && s->dir ? s->dir : "", media ? "media/" : "", name);
    JS_FreeCString(cx, name);
    remember(s, path);
    char *text = read_all(path, &len);
    JSValue r = text ? JS_NewStringLen(cx, text, len) : JS_ThrowReferenceError(cx, "Cannot open %s", path);
    free(text); free(path);
    return r;
}
static JSValue js_print(JSContext *cx, JSValueConst self, int argc, JSValueConst *argv) {
    (void)self; (void)argc;
    const char *t = JS_ToCString(cx, argv[0]);
    if (t) fprintf(stderr, "%s\n", t);
    JS_FreeCString(cx, t);
    return t ? JS_UNDEFINED : JS_EXCEPTION;
}
static int too_long(JSContext *cx, void *opaque) {
    (void)cx;
    Script *s = opaque;
    if (time(NULL) >= s->deadline) s->late = 1;
    return s->late;
}

static int32_t settle(Script *s, JSValue v) {
    if (JS_IsException(v)) return failed(s);
    JSContext *cx;
    int r;
    while ((r = JS_ExecutePendingJob(s->rt, &cx)) > 0) {}
    if (r < 0) { JS_FreeValue(s->cx, v); return failed(s); }
    if (JS_IsPromise(v) && JS_PromiseState(s->cx, v) != JS_PROMISE_FULFILLED) {
        if (JS_PromiseState(s->cx, v) == JS_PROMISE_REJECTED) JS_Throw(s->cx, JS_PromiseResult(s->cx, v));
        else JS_ThrowTypeError(s->cx, "The scene file waits (await) for something that never comes");
        JS_FreeValue(s->cx, v);
        return failed(s);
    }
    size_t len;
    const char *t = JS_ToCStringLen(s->cx, &len, v);
    if (t) keep(s, t, len);
    JS_FreeCString(s->cx, t); JS_FreeValue(s->cx, v);
    return t ? DONE : failed(s);
}
static int32_t job_load(Script *s) {
    // The runtime comes first: a scene may use JSX while it loads.
    char src[9000];
    size_t at = (size_t)snprintf(src, sizeof src, "import \"bloodyframes\"\nimport v from \"");
    for (const char *p = s->path; *p; p++) { if (*p == '"' || *p == '\\') src[at++] = '\\'; src[at++] = *p; }
    snprintf(src + at, sizeof src - at, "\"\nglobalThis.__info = globalThis.__open(v)");
    if (settle(s, JS_Eval(s->cx, src, strlen(src), "<start>", JS_EVAL_TYPE_MODULE))) return FAILED;
    return settle(s, JS_Eval(s->cx, "__info", 6, "<start>", JS_EVAL_TYPE_GLOBAL));
}
static int32_t job_call(Script *s) {
    JSValue global = JS_GetGlobalObject(s->cx), f = JS_GetPropertyStr(s->cx, global, s->call), arg = JS_NewUint32(s->cx, s->index);
    JSValue v = JS_Call(s->cx, f, JS_UNDEFINED, 1, &arg);
    JS_FreeValue(s->cx, f); JS_FreeValue(s->cx, global);
    return settle(s, v);
}
// Everything that runs on the scene's own stack. Never returns: there is nothing below it.
static void work(Script *s) {
    for (;;) {
        JS_UpdateStackTop(s->rt);
        s->late = 0;
        s->deadline = time(NULL) + SECONDS_PER_FRAME;
        s->state = s->job(s);
        leave(s);
    }
}
static int32_t start(Script *s, int32_t (*job)(Script *)) {
    if (s->state == ASKING) return FAILED;
    s->job = job;
    enter(s);
    return s->state;
}

// Answers the question that is waiting (`ok`: JSON, otherwise a message to throw) and goes on.
int32_t bf_js_answer(uint64_t id, int32_t ok, const uint8_t *text, size_t n) {
    Script *s = (Script *)(uintptr_t)id;
    if (s->state != ASKING) return FAILED;
    if ((s->answer = malloc(n + 1))) { if (n) memcpy(s->answer, text, n); s->answer[n] = 0; }
    s->answer_len = s->answer ? n : 0;
    s->answer_ok = ok && s->answer;
    enter(s);
    return s->state;
}
void bf_js_close(uint64_t id) {
    Script *s = (Script *)(uintptr_t)id;
    if (!s) return;
    // A frame that is still waiting holds JavaScript values. Letting it fail gives them back.
    if (s->state == ASKING) { s->late = 1; while (s->state == ASKING) bf_js_answer(id, 0, NULL, 0); }
    if (s->cx) JS_FreeContext(s->cx);
    if (s->rt) JS_FreeRuntime(s->rt);
    strand_close(s);
    free(s->text); free(s->files); free(s->dir); free(s->path); free(s);
}
uint64_t bf_js_open(void) {
    Script *s = calloc(1, sizeof *s);
    if (!s) return 0;
    if (!(s->rt = JS_NewRuntime()) || !(s->cx = JS_NewContext(s->rt)) || !strand_open(s)) { bf_js_close((uintptr_t)s); return 0; }
    JS_SetContextOpaque(s->cx, s);
    JS_SetMaxStackSize(s->rt, JS_STACK);
    JS_SetModuleLoaderFunc(s->rt, NULL, load, s);
    JS_SetInterruptHandler(s->rt, too_long, s);
    s->deadline = time(NULL) + SECONDS_PER_FRAME;
    JSValue global = JS_GetGlobalObject(s->cx);
    JS_SetPropertyStr(s->cx, global, "__ask", JS_NewCFunction(s->cx, js_ask, "ask", 1));
    JS_SetPropertyStr(s->cx, global, "__read", JS_NewCFunction(s->cx, js_read, "read", 2));
    JS_SetPropertyStr(s->cx, global, "__print", JS_NewCFunction(s->cx, js_print, "print", 1));
    JS_FreeValue(s->cx, global);
    JSValue v = JS_Eval(s->cx, bf_jsx_js, sizeof bf_jsx_js - 1, "jsx.js", JS_EVAL_TYPE_GLOBAL);
    int bad = JS_IsException(v);
    JS_FreeValue(s->cx, v);
    if (bad) { bf_js_close((uintptr_t)s); return 0; }
    return (uintptr_t)s;
}
// These return 0 done, 1 failed or 2 a question is waiting; bf_js_text has the result, the message or "kind\nargs".
// `path` has forward slashes. The result is what the scene is, as JSON.
int32_t bf_js_load(uint64_t id, const uint8_t *path, size_t n) {
    Script *s = (Script *)(uintptr_t)id;
    if (n > 4000 || s->state == ASKING) return FAILED;
    free(s->path); free(s->dir);
    s->path = malloc(n + 1);
    s->dir = malloc(n + 1);
    if (!s->path || !s->dir) return FAILED;
    memcpy(s->path, path, n); s->path[n] = 0;
    memcpy(s->dir, s->path, n + 1);
    char *slash = strrchr(s->dir, '/');
    if (slash) slash[1] = 0; else s->dir[0] = 0;
    return start(s, job_load);
}
int32_t bf_js_frame(uint64_t id, uint32_t index) {
    Script *s = (Script *)(uintptr_t)id;
    s->call = "__frame"; s->index = index;
    return start(s, job_call);
}
// The scenes and their frames, or with `tracks` the sound, as JSON.
int32_t bf_js_timeline(uint64_t id, int32_t tracks) {
    Script *s = (Script *)(uintptr_t)id;
    s->call = tracks ? "__tracks" : "__timeline";
    return start(s, job_call);
}
// The text of the last call, or with `files`, the scene file and everything it read, one per line.
uint64_t bf_js_text(uint64_t id, int32_t files, uint8_t *out, size_t n) {
    Script *s = (Script *)(uintptr_t)id;
    const char *t = files ? s->files : s->text;
    size_t len = !t ? 0 : files ? strlen(t) : s->len;
    if (len && len <= n) memcpy(out, t, len);
    return len;
}
