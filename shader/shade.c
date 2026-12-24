// Draws one shader into a picture. kit/shader.blood writes the GLSL and says what every value is, shader.blood adds the
// pictures it reads.
//
// `spec`: the number of pictures, then width, height and premultiplied RGBA of each, all numbers 32-bit little-endian. Then text:
//   WIDTH HEIGHT MODE        mode 0 is opaque, 1 see-through, 2 Skia's rules
//   u NAME NUMBERS...        a value; `c` instead of `u` for colours, which are always 4 numbers
//   i NAME FILTER WRAP FILE  a picture; these are in the order of the pixels above
// and after an empty line, the shader's file or nothing, its first and last line there, and the GLSL.
#include "opengl/gl.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { OPAQUE_, SEE_THROUGH, SKIA };
enum { PROGRAMS = 32, INPUTS = 16, OUR_LINES = 1000000 };

typedef union { GLfloat f; GLint i; GLuint u; } Cell;
// `first` is what the shader itself says the value is. A program remembers values, so whatever a frame leaves out must be set back.
typedef struct { char name[128]; GLint at, count, parts; int list; GLenum type; float *first; Cell *now; } Slot;
typedef struct { char *text; GLuint id; Slot *slots; int n; uint64_t used; } Program;
typedef struct { uint32_t w, h; const uint8_t *pixels; } Input;
typedef struct { char *head; const char *file, *text; int first, last, mode; Input in[INPUTS]; uint32_t inputs; } Job;

static _Thread_local Program kept[PROGRAMS];
static _Thread_local uint64_t clock_;
static _Thread_local GLuint frame, target, corners;
static _Thread_local uint32_t wide, high;

static int wrong(const Job *j, int line, const char *format, ...) {
    char text[2048];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof text, format, args);
    va_end(args);
    if (*j->file) return made_fail("Shader: %s (%s:%d)", text, j->file, line);
    return line > j->first ? made_fail("Shader, line %d: %s", line, text) : made_fail("Shader: %s", text);
}

// Drivers write `0(12) : error C1503: what`, `0:12(5): error: what` or `ERROR: 0:12: what`.
static int explain(const Job *j, const char *log) {
    const char *at = log, *line = log;
    while (*line) {
        size_t n = strcspn(line, "\n");
        char one[1024];
        snprintf(one, sizeof one, "%.*s", (int)n, line);
        if (strstr(one, "error") || strstr(one, "ERROR")) { at = line; break; }
        line += n + (line[n] == '\n');
    }
    char text[1024];
    snprintf(text, sizeof text, "%.*s", (int)strcspn(at, "\r\n"), at);
    char *p = !strncmp(text, "ERROR: ", 7) ? text + 7 : text;
    int unit, number = 0, read = 0;
    if ((sscanf(p, "%d(%d)%n", &unit, &number, &read) == 2 || sscanf(p, "%d:%d%n", &unit, &number, &read) == 2) && read) {
        p += read;
        if (*p == '(') { p += strcspn(p, ")"); p += *p == ')'; }
        p += strspn(p, " :");
        if (!strncmp(p, "error", 5)) { size_t n = strcspn(p, ":"); if (p[n]) p += n + 1; }
        p += strspn(p, " ");
    } else number = j->first;
    if (number < OUR_LINES) return wrong(j, number, "%s", *p ? p : "the graphics driver does not take it, and does not say why");
    // What we add after the shader calls it, so a mistake there is a wrong heading or a bracket left open.
    return wrong(j, j->last, "%s. Is every bracket closed, and does it start with `%s`?", p, j->mode == SKIA ? "half4 main(float2 coord)" : "void mainImage(out vec4 color, in vec2 coord)");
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
static void put(const Slot *s) {
    const GLfloat *f = &s->now->f;
    const GLint *i = &s->now->i;
    const GLuint *u = &s->now->u;
    if (s->type == GL_FLOAT_MAT2) gl.UniformMatrix2fv(s->at, s->count, 0, f);
    else if (s->type == GL_FLOAT_MAT3) gl.UniformMatrix3fv(s->at, s->count, 0, f);
    else if (s->type == GL_FLOAT_MAT4) gl.UniformMatrix4fv(s->at, s->count, 0, f);
    else if (is_real(s->type)) (s->parts == 1 ? gl.Uniform1fv : s->parts == 2 ? gl.Uniform2fv : s->parts == 3 ? gl.Uniform3fv : gl.Uniform4fv)(s->at, s->count, f);
    else if (is_unsigned(s->type)) (s->parts == 1 ? gl.Uniform1uiv : s->parts == 2 ? gl.Uniform2uiv : s->parts == 3 ? gl.Uniform3uiv : gl.Uniform4uiv)(s->at, s->count, u);
    else (s->parts == 1 ? gl.Uniform1iv : s->parts == 2 ? gl.Uniform2iv : s->parts == 3 ? gl.Uniform3iv : gl.Uniform4iv)(s->at, s->count, i);
}
static void set(const Slot *s, int n, double v) {
    if (is_real(s->type)) s->now[n].f = (GLfloat)v;
    else if (is_unsigned(s->type)) s->now[n].u = v > 0 ? (GLuint)v : 0;
    else s->now[n].i = (GLint)v;
}

static void drop(Program *p) {
    for (int i = 0; i < p->n; i++) { free(p->slots[i].first); free(p->slots[i].now); }
    if (p->id) gl.DeleteProgram(p->id);
    free(p->slots);
    free(p->text);
    memset(p, 0, sizeof *p);
}
static int read_slots(Program *p) {
    GLint n = 0;
    gl.GetProgramiv(p->id, GL_ACTIVE_UNIFORMS, &n);
    if (!(p->slots = calloc((size_t)n + 1, sizeof *p->slots))) return 0;
    for (GLint i = 0; i < n; i++) {
        Slot *s = &p->slots[p->n];
        gl.GetActiveUniform(p->id, (GLuint)i, (GLsizei)sizeof s->name, NULL, &s->count, &s->type, s->name);
        s->at = gl.GetUniformLocation(p->id, s->name);
        if (s->at < 0) continue;
        char *end = strrchr(s->name, '[');
        if (end && !strcmp(end, "[0]")) { *end = 0; s->list = 1; }
        s->parts = parts_of(s->type);
        p->n++;
        size_t room = (size_t)s->count * (size_t)(s->parts ? s->parts : 1);
        s->first = calloc(room, sizeof *s->first);
        s->now = calloc(room, sizeof *s->now);
        if (!s->first || !s->now) return 0;
        for (GLint k = 0; k < s->count && s->parts; k++) {
            char name[160];
            snprintf(name, sizeof name, k ? "%s[%d]" : "%s", s->name, k);
            gl.GetUniformfv(p->id, gl.GetUniformLocation(p->id, name), s->first + k * s->parts);
        }
    }
    return 1;
}
static Program *program_for(const Job *j) {
    Program *p = kept;
    for (int i = 0; i < PROGRAMS; i++) {
        if (kept[i].text && !strcmp(kept[i].text, j->text)) { kept[i].used = ++clock_; return &kept[i]; }
        if (kept[i].used < p->used) p = &kept[i];
    }
    static const char corner[] = "#version 330 core\nvoid main() { gl_Position = vec4(vec2(gl_VertexID % 2, gl_VertexID / 2) * 4.0 - 1.0, 0.0, 1.0); }";
    char log[8192];
    drop(p);
    if (!(p->id = gl_program(corner, j->text, log, sizeof log))) { explain(j, log); return NULL; }
    size_t n = strlen(j->text) + 1;
    if (!(p->text = malloc(n)) || !read_slots(p)) { drop(p); made_fail("There is not enough memory for a shader"); return NULL; }
    memcpy(p->text, j->text, n);
    p->used = ++clock_;
    return p;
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
        if (!given(j, name, 1, &at) || (uint32_t)at >= j->inputs) continue;
        set(s, i * 3, j->in[at].w); set(s, i * 3 + 1, j->in[at].h); set(s, i * 3 + 2, 1);
    }
    put(s);
    return 0;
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
static int hang(const Job *j, const Slot *s, int unit, GLuint *texture) {
    int at = 0;
    if (s->type != GL_SAMPLER_2D || s->count != 1) return wrong(j, j->first, "%s is of a kind that cannot be given to a shader. Pictures are `sampler2D`", s->name);
    const char *how = given(j, s->name, 1, &at);
    if (!how || (uint32_t)at >= j->inputs) return wrong(j, j->first, "it reads %s, which was not given. Add inputs={{ %s: 'picture.png' }}", s->name, s->name);
    const Input *in = &j->in[at];
    GLint most = 0;
    gl.GetIntegerv(GL_MAX_TEXTURE_SIZE, &most);
    if (in->w > (uint32_t)most || in->h > (uint32_t)most) return wrong(j, j->first, "%s is %ux%u. This graphics card takes pictures up to %d", s->name, in->w, in->h, most);
    uint8_t *turned = j->mode == SKIA ? NULL : upended(in);
    if (j->mode != SKIA && !turned) return made_fail("There is not enough memory for a picture of a shader");
    int mips = !strncmp(how, "mipmap", 6), near = !strncmp(how, "nearest", 7), repeat = strchr(how, ' ') && !strncmp(strchr(how, ' ') + 1, "repeat", 6);
    gl.GenTextures(1, texture);
    gl.ActiveTexture(GL_TEXTURE0 + (GLenum)unit);
    gl.BindTexture(GL_TEXTURE_2D, *texture);
    gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, (GLsizei)in->w, (GLsizei)in->h, 0, GL_RGBA, GL_UNSIGNED_BYTE, turned ? turned : in->pixels);
    free(turned);
    if (mips) gl.GenerateMipmap(GL_TEXTURE_2D);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, mips ? GL_LINEAR_MIPMAP_LINEAR : near ? GL_NEAREST : GL_LINEAR);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, near ? GL_NEAREST : GL_LINEAR);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    s->now->i = unit;
    put(s);
    return 0;
}

static int paint(const Job *j, uint8_t *out, uint32_t w, uint32_t h) {
    GLint most = 0;
    gl.GetIntegerv(GL_MAX_RENDERBUFFER_SIZE, &most);
    if (w > (uint32_t)most || h > (uint32_t)most) return wrong(j, j->first, "a picture of %ux%u is too large. This graphics card draws up to %d", w, h, most);
    Program *p = program_for(j);
    if (!p) return 1;
    if (!frame) { gl.GenFramebuffers(1, &frame); gl.GenRenderbuffers(1, &target); gl.GenVertexArrays(1, &corners); }
    gl.BindFramebuffer(GL_FRAMEBUFFER, frame);
    gl.BindRenderbuffer(GL_RENDERBUFFER, target);
    if (w != wide || h != high) {
        gl.RenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, (GLsizei)w, (GLsizei)h);
        gl.FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, target);
        wide = w;
        high = h;
    }
    if (gl.CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) { wide = 0; return made_fail("The graphics card has no room for a shader of %ux%u", w, h); }
    gl.Viewport(0, 0, (GLsizei)w, (GLsizei)h);
    gl.UseProgram(p->id);
    gl.BindVertexArray(corners);
    GLuint textures[INPUTS] = {0};
    int units = 0, bad = 0;
    for (int i = 0; i < p->n && !bad; i++) {
        const Slot *s = &p->slots[i];
        if (s->parts && s->type != GL_SAMPLER_2D) bad = fill(j, s);
        else if (units == INPUTS) bad = wrong(j, j->first, "it reads more than %d pictures", INPUTS);
        else { bad = hang(j, s, units, &textures[units]); units++; }
    }
    if (!bad) {
        // In bands: Windows restarts a card that works on one piece for two seconds.
        gl.Enable(GL_SCISSOR_TEST);
        for (uint32_t y = 0; y < h; y += 128) {
            gl.Scissor(0, (GLint)y, (GLsizei)w, 128);
            gl.DrawArrays(GL_TRIANGLES, 0, 3);
            gl.Flush();
        }
        gl.ReadPixels(0, 0, (GLsizei)w, (GLsizei)h, GL_RGBA, GL_UNSIGNED_BYTE, out);
        GLenum e = gl.GetError();
        if (e) { wide = 0; bad = wrong(j, j->first, "the graphics card gave up (error %x). It may be out of memory, or the shader too slow", e); }
    }
    gl.DeleteTextures(units, textures);
    return bad;
}

static uint32_t number_at(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
int shade_draw(const uint8_t *spec, size_t n, uint8_t *out, uint32_t w, uint32_t h) {
    Job j = {0};
    size_t at = 4;
    int read = 0;
    if (n < 4 || (j.inputs = number_at(spec)) > INPUTS) return made_fail("A shader can read %d pictures", INPUTS);
    for (uint32_t i = 0; i < j.inputs; i++) {
        if (n - at < 8) return made_fail("The address of a shader is damaged");
        Input *in = &j.in[i];
        *in = (Input){number_at(spec + at), number_at(spec + at + 4), spec + at + 8};
        at += 8;
        if (!in->w || !in->h || (n - at) / 4 / in->w < in->h) return made_fail("The address of a shader is damaged");
        at += (size_t)in->w * in->h * 4;
    }
    if (!(j.head = malloc(n - at + 1))) return made_fail("There is not enough memory for a shader");
    memcpy(j.head, spec + at, n - at);
    j.head[n - at] = 0;
    char *file = strstr(j.head, "\n\n"), *lines = file ? strchr(file + 2, '\n') : NULL, *text = lines ? strchr(lines + 1, '\n') : NULL;
    int bad = 1;
    if (!text || sscanf(lines + 1, "%d %d%n", &j.first, &j.last, &read) != 2) made_fail("The address of a shader is damaged");
    else {
        file[1] = lines[0] = 0;
        j.file = file + 2;
        j.text = text + 1;
        sscanf(j.head, "%*d %*d %d", &j.mode);
        if (gl_begin()) { bad = paint(&j, out, w, h); gl_end(); }
    }
    free(j.head);
    if (bad) return 1;
    // The card's first row is the lowest.
    size_t row = (size_t)w * 4;
    uint8_t *spare = malloc(row);
    if (!spare) return made_fail("There is not enough memory for a shader");
    for (uint32_t y = 0; y < h / 2; y++) {
        uint8_t *a = out + y * row, *b = out + (h - 1 - y) * row;
        memcpy(spare, a, row); memcpy(a, b, row); memcpy(b, spare, row);
    }
    free(spare);
    return 0;
}
