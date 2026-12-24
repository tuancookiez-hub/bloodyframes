// Hands a computed picture to the part that draws it.
#include "made.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static _Thread_local char problem[4096];
int made_fail(const char *format, ...) {
    va_list args;
    va_start(args, format);
    vsnprintf(problem, sizeof problem, format, args);
    va_end(args);
    return 1;
}
int32_t bf_made_draw(int32_t kind, const uint8_t *spec, size_t n, uint8_t *out, size_t size, uint32_t w, uint32_t h) {
    problem[0] = 0;
    if (!w || !h || size / 4 / w < h) return made_fail("A picture needs a width and a height");
    return kind == MADE_SHADER ? shade_draw(spec, n, out, w, h) : three_draw(spec, n, out, w, h);
}
uint64_t bf_made_text(uint8_t *out, size_t n) {
    size_t len = strlen(problem);
    if (len <= n) memcpy(out, problem, len);
    return len;
}
