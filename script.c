// One QuickJS engine per worker. Loads a scene file and its imports, and turns a frame number into SVG text.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include "vendor/quickjs/quickjs.h"
#include "runtime_js.h"

typedef struct { JSRuntime *rt; JSContext *cx; char *text; size_t len; char *files; } Script;

static void keep(Script *s, const char *text, size_t len) {
    free(s->text);
    s->text = malloc(len + 1);
    s->len = s->text ? len : 0;
    if (s->text) { memcpy(s->text, text, len); s->text[len] = 0; }
}
static int32_t failed(Script *s) {
    JSValue e = JS_GetException(s->cx), stack = JS_GetPropertyStr(s->cx, e, "stack");
    const char *m = JS_ToCString(s->cx, e), *at = JS_IsUndefined(stack) ? NULL : JS_ToCString(s->cx, stack);
    size_t n = (m ? strlen(m) : 0) + (at ? strlen(at) : 0) + 2;
    char *both = malloc(n);
    if (both) { snprintf(both, n, "%s\n%s", m ? m : "Unknown error", at ? at : ""); keep(s, both, strlen(both)); free(both); }
    JS_FreeCString(s->cx, m); JS_FreeCString(s->cx, at);
    JS_FreeValue(s->cx, stack); JS_FreeValue(s->cx, e);
    return 1;
}
static char *read_all(const char *path, size_t *len) {
    wchar_t wide[4096];
    if (!MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, 4096)) return NULL;
    FILE *f = _wfopen(wide, L"rb");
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
static JSModuleDef *load(JSContext *cx, const char *name, void *opaque) {
    for (size_t i = 0; i < sizeof bf_modules / sizeof *bf_modules; i++)
        if (!strcmp(name, bf_modules[i].name)) return compile(cx, bf_modules[i].src, bf_modules[i].len, name);
    size_t len;
    remember(opaque, name);
    char *src = read_all(name, &len);
    if (!src) { JS_ThrowReferenceError(cx, "Cannot open %s", name); return NULL; }
    JSValue global = JS_GetGlobalObject(cx), jsx = JS_GetPropertyStr(cx, global, "__jsx"), arg = JS_NewStringLen(cx, src, len);
    JSValue out = JS_Call(cx, jsx, JS_UNDEFINED, 1, &arg);
    free(src);
    JS_FreeValue(cx, arg); JS_FreeValue(cx, jsx); JS_FreeValue(cx, global);
    JSModuleDef *m = NULL;
    const char *text = JS_IsException(out) ? NULL : JS_ToCStringLen(cx, &len, out);
    if (text) m = compile(cx, text, len, name);
    JS_FreeCString(cx, text); JS_FreeValue(cx, out);
    return m;
}

void bf_js_close(uint64_t id) {
    Script *s = (Script *)(uintptr_t)id;
    if (!s) return;
    if (s->cx) JS_FreeContext(s->cx);
    if (s->rt) JS_FreeRuntime(s->rt);
    free(s->text); free(s->files); free(s);
}
uint64_t bf_js_open(void) {
    Script *s = calloc(1, sizeof *s);
    if (!s) return 0;
    if (!(s->rt = JS_NewRuntime()) || !(s->cx = JS_NewContext(s->rt))) { bf_js_close((uintptr_t)s); return 0; }
    JS_SetMaxStackSize(s->rt, 512 * 1024);
    JS_SetModuleLoaderFunc(s->rt, NULL, load, s);
    JSValue v = JS_Eval(s->cx, bf_jsx_js, sizeof bf_jsx_js - 1, "jsx.js", JS_EVAL_TYPE_GLOBAL);
    int bad = JS_IsException(v);
    JS_FreeValue(s->cx, v);
    if (bad) { bf_js_close((uintptr_t)s); return 0; }
    return (uintptr_t)s;
}
static int32_t settle(Script *s, JSValue v) {
    if (JS_IsException(v)) return failed(s);
    JSContext *cx;
    int r;
    while ((r = JS_ExecutePendingJob(s->rt, &cx)) > 0) {}
    if (r < 0) { JS_FreeValue(s->cx, v); return failed(s); }
    if (JS_IsPromise(v) && JS_PromiseState(s->cx, v) == JS_PROMISE_REJECTED) {
        JS_Throw(s->cx, JS_PromiseResult(s->cx, v));
        JS_FreeValue(s->cx, v);
        return failed(s);
    }
    const char *t = JS_ToCStringLen(s->cx, &s->len, v);
    if (t) keep(s, t, s->len);
    JS_FreeCString(s->cx, t); JS_FreeValue(s->cx, v);
    return 0;
}
// `path` with forward slashes. Afterwards the text is "width height fps frames background".
int32_t bf_js_load(uint64_t id, const uint8_t *path, size_t n) {
    Script *s = (Script *)(uintptr_t)id;
    JS_UpdateStackTop(s->rt);
    char src[9000];
    size_t at = (size_t)snprintf(src, sizeof src, "import v from \"");
    if (n > 4000) return 1;
    for (size_t i = 0; i < n; i++) { if (path[i] == '"' || path[i] == '\\') src[at++] = '\\'; src[at++] = (char)path[i]; }
    snprintf(src + at, sizeof src - at, "\"\nimport \"bloodyframes\"\nglobalThis.__info = globalThis.__open(v)");
    if (settle(s, JS_Eval(s->cx, src, strlen(src), "<start>", JS_EVAL_TYPE_MODULE))) return 1;
    return settle(s, JS_Eval(s->cx, "__info", 6, "<start>", JS_EVAL_TYPE_GLOBAL));
}
int32_t bf_js_frame(uint64_t id, uint32_t index) {
    Script *s = (Script *)(uintptr_t)id;
    JS_UpdateStackTop(s->rt);
    JSValue global = JS_GetGlobalObject(s->cx), f = JS_GetPropertyStr(s->cx, global, "__frame"), arg = JS_NewUint32(s->cx, index);
    JSValue v = JS_Call(s->cx, f, JS_UNDEFINED, 1, &arg);
    JS_FreeValue(s->cx, f); JS_FreeValue(s->cx, global);
    return settle(s, v);
}
// The last result or error message, or with `files`, the scene file and everything it imported, one per line.
uint64_t bf_js_text(uint64_t id, int32_t files, uint8_t *out, size_t n) {
    Script *s = (Script *)(uintptr_t)id;
    const char *t = files ? s->files : s->text;
    size_t len = !t ? 0 : files ? strlen(t) : s->len;
    if (len && len <= n) memcpy(out, t, len);
    return len;
}
