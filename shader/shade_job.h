// What both ways of drawing a shader have in common, shade.c with OpenGL and soft_run.c with the processor: the message that says
// what to draw, and the values and pictures in it.
//
// The message: the number of pictures. For each its width, height, the two halves of a number that stands for its pixels, or 0, then 1 when the
// pixels follow and 0 when the card should have them, and premultiplied RGBA. All numbers are 32-bit little-endian. Then text:
//   WIDTH HEIGHT MODE        mode 0 is opaque, 1 see-through, 2 Skia's rules
//   u NAME NUMBERS...        a value; `c` instead of `u` for colours, which are always 4 numbers
//   i NAME FILTER WRAP FILE  a picture; these are in the order of the pixels above
//   b DEVIATION              the picture before it was blurred, which has been done already
// and after an empty line, the shader's file or nothing, its first and last line there, and the GLSL.
#ifndef BF_SHADE_JOB_H
#define BF_SHADE_JOB_H
#include "opengl/gl.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { OPAQUE_, SEE_THROUGH, SKIA };
enum { INPUTS = 16, OUR_LINES = 1000000 };

typedef union { GLfloat f; GLint i; GLuint u; } Cell;
// `first` is what the shader itself says the value is. A program remembers values, so whatever a frame leaves out must be set back.
typedef struct { char name[128]; GLint at, count, parts; int list; GLenum type; float *first; Cell *now; } Slot;
// A picture that the shader reads: `mips` with smaller levels, `nearest` without mixing texels, `repeat` over and over.
// `pixels` is NULL when they did not come along.
typedef struct { uint32_t w, h; uint64_t key; const uint8_t *pixels; int mips, nearest, repeat; } Input;
typedef struct { char *head; const char *file, *text; int first, last, mode; Input in[INPUTS]; uint32_t inputs; } Job;

static int wrong(const Job *j, int line, const char *format, ...) {
    char text[2048];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof text, format, args);
    va_end(args);
    if (*j->file) return made_fail("Shader: %s (%s:%d)", text, j->file, line);
    return line > j->first ? made_fail("Shader, line %d: %s", line, text) : made_fail("Shader: %s", text);
}

static int parts_of(GLenum type) {
    switch (type) {
    case GL_FLOAT: case GL_INT: case GL_UNSIGNED_INT: case GL_BOOL: case GL_SAMPLER_2D: return 1;
    case GL_FLOAT_VEC2: case GL_INT_VEC2: case GL_UNSIGNED_INT_VEC2: case GL_BOOL_VEC2: return 2;
    case GL_FLOAT_VEC3: case GL_INT_VEC3: case GL_UNSIGNED_INT_VEC3: case GL_BOOL_VEC3: return 3;
    case GL_FLOAT_VEC4: case GL_INT_VEC4: case GL_UNSIGNED_INT_VEC4: case GL_BOOL_VEC4: case GL_FLOAT_MAT2: return 4;
    case GL_FLOAT_MAT3: return 9;
    case GL_FLOAT_MAT4: return 16;
    default: return 0;
    }
}
static int is_real(GLenum type) { return type == GL_FLOAT || (type >= GL_FLOAT_VEC2 && type <= GL_FLOAT_VEC4) || (type >= GL_FLOAT_MAT2 && type <= GL_FLOAT_MAT4); }
static int is_unsigned(GLenum type) { return type == GL_UNSIGNED_INT || (type >= GL_UNSIGNED_INT_VEC2 && type <= GL_UNSIGNED_INT_VEC4); }
static void set(const Slot *s, int n, double v) {
    if (is_real(s->type)) s->now[n].f = (GLfloat)v;
    else if (is_unsigned(s->type)) s->now[n].u = v > 0 ? (GLuint)v : 0;
    else s->now[n].i = (GLint)v;
}

// The line of the head that gives `name` a value, after the name, or NULL. `place` counts the pictures before it.
static const char *given(const Job *j, const char *name, int picture, int *place) {
    size_t n = strlen(name);
    int before = 0;
    for (const char *l = strchr(j->head, '\n'); l && l[1]; l = strchr(l + 1, '\n')) {
        int is_picture = l[1] == 'i';
        if (is_picture == picture && !strncmp(l + 3, name, n) && l[3 + n] == ' ') { if (place) *place = before; return l + 4 + n; }
        before += is_picture;
    }
    return NULL;
}
// Puts the values of the message into `now`, or what the shader itself says.
static int fill(const Job *j, const Slot *s) {
    static const char *const kinds[] = {"", "one number", "a vec2", "a vec3", "a vec4"};
    int room = s->count * s->parts, n = 0;
    for (int i = 0; i < room; i++) set(s, i, s->first[i]);
    const char *v = given(j, s->name, 0, NULL);
    if (v) {
        int color = v[-(ptrdiff_t)strlen(s->name) - 3] == 'c';
        char *end;
        for (;; n++) {
            double x = strtod(v, &end);
            if (end == v) break;
            // Of a colour's four numbers, a vec3 takes three.
            int at = color ? n / 4 * s->parts + n % 4 : n;
            if (at < room && !(color && n % 4 >= s->parts)) set(s, at, x);
            v = end;
            if (*v != ' ') { n++; break; }
        }
        int each = color ? 4 : s->parts;
        // Too many for a list is fine: drivers cut lists to the part that is used.
        if (n % each || (!s->list && n != each) || (color && s->parts != 3 && s->parts != 4)) {
            const char *kind = s->type == GL_FLOAT_MAT2 ? "a mat2" : s->type == GL_FLOAT_MAT3 ? "a mat3" : s->type == GL_FLOAT_MAT4 ? "a mat4" : kinds[s->parts];
            if (color) return wrong(j, j->first, "%s is %s%s in the shader, but was given a colour", s->name, s->list ? "a list, each " : "", kind);
            return wrong(j, j->first, "%s is %s%s in the shader, but was given %d number%s", s->name, s->list ? "a list, each " : "", kind, n, n == 1 ? "" : "s");
        }
    }
    if (!strcmp(s->name, "iChannelResolution")) for (int i = 0; i < 4 && i < s->count; i++) {
        char name[16];
        int at;
        snprintf(name, sizeof name, "iChannel%d", i);
        const char *how = given(j, name, 1, &at), *span = given(j, "bf_span", 0, NULL);
        if (!how || (uint32_t)at >= j->inputs) continue;
        double wide = j->in[at].w, high = j->in[at].h;
        // What is below the shader counts as large as the shader itself.
        if (span && !strncmp(how + strcspn(how, "\n") - 11, "bf-backdrop", 11)) sscanf(span, "%lf %lf", &wide, &high);
        set(s, i * 3, wide); set(s, i * 3 + 1, high); set(s, i * 3 + 2, 1);
    }
    return 0;
}
// The picture that belongs to a name in the shader, or NULL after telling what is wrong.
static const Input *input_of(Job *j, const Slot *s) {
    int at = 0;
    if (s->type != GL_SAMPLER_2D || s->count != 1) { wrong(j, j->first, "%s is of a kind that cannot be given to a shader. Pictures are `sampler2D`", s->name); return NULL; }
    const char *how = given(j, s->name, 1, &at);
    if (!how || (uint32_t)at >= j->inputs) { wrong(j, j->first, "it reads %s, which was not given. Add inputs={{ %s: 'picture.png' }}", s->name, s->name); return NULL; }
    Input *in = &j->in[at];
    in->mips = !strncmp(how, "mipmap", 6);
    in->nearest = !strncmp(how, "nearest", 7);
    in->repeat = strchr(how, ' ') && !strncmp(strchr(how, ' ') + 1, "repeat", 6);
    return in;
}

// Shadertoy's pictures have the bottom row first, and colours that are not multiplied by their alpha.
static uint8_t *upended(const Input *in) {
    size_t row = (size_t)in->w * 4, n = row * in->h;
    uint8_t *out = malloc(n);
    if (!out) return NULL;
    for (uint32_t y = 0; y < in->h; y++) memcpy(out + (in->h - 1 - y) * row, in->pixels + y * row, row);
    size_t clear = 0;
    for (size_t i = 0; i < n; i += 4) {
        unsigned a = out[i + 3];
        if (a == 255) continue;
        clear += !a;
        for (int c = 0; a && c < 3; c++) { unsigned v = (out[i + c] * 255u + a / 2) / a; out[i + c] = (uint8_t)(v > 255 ? 255 : v); }
    }
    // Empty pixels take the colour of a neighbour, or reading between two pixels would darken the edges.
    for (size_t i = 0; clear && i < n; i += 4) {
        if (out[i + 3]) continue;
        size_t x = i % row;
        const uint8_t *from = x && out[i - 1] ? out + i - 4 : x + 4 < row && out[i + 7] ? out + i + 4 : i >= row && out[i - row + 3] ? out + i - row : i + row < n && out[i + row + 3] ? out + i + row : NULL;
        if (from) memcpy(out + i, from, 3);
    }
    return out;
}

static uint32_t number_at(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
// Reads the message. 0 is success, and `job_close` has to follow in any case.
static int job_open(Job *j, const uint8_t *spec, size_t n) {
    size_t at = 4;
    int read = 0;
    if (n < 4 || (j->inputs = number_at(spec)) > INPUTS) return made_fail("A shader can read %d pictures", INPUTS);
    for (uint32_t i = 0; i < j->inputs; i++) {
        if (n - at < 20) return made_fail("The address of a shader is damaged");
        Input *in = &j->in[i];
        *in = (Input){ .w = number_at(spec + at), .h = number_at(spec + at + 4), .key = number_at(spec + at + 8) | (uint64_t)number_at(spec + at + 12) << 32 };
        int follow = number_at(spec + at + 16) != 0;
        at += 20;
        if (!in->w || !in->h || (follow && (n - at) / 4 / in->w < in->h)) return made_fail("The address of a shader is damaged");
        if (!follow) continue;
        in->pixels = spec + at;
        at += (size_t)in->w * in->h * 4;
    }
    if (!(j->head = malloc(n - at + 1))) return made_fail("There is not enough memory for a shader");
    memcpy(j->head, spec + at, n - at);
    j->head[n - at] = 0;
    char *file = strstr(j->head, "\n\n"), *lines = file ? strchr(file + 2, '\n') : NULL, *text = lines ? strchr(lines + 1, '\n') : NULL;
    if (!text || sscanf(lines + 1, "%d %d%n", &j->first, &j->last, &read) != 2) return made_fail("The address of a shader is damaged");
    file[1] = lines[0] = 0;
    j->file = file + 2;
    j->text = text + 1;
    sscanf(j->head, "%*d %*d %d", &j->mode);
    return 0;
}
static void job_close(Job *j) { free(j->head); }
#endif
