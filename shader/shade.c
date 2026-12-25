// Draws one shader into a picture. kit/shader.blood writes the GLSL and says what every value is, shader.blood adds the
// pictures it reads. shade_job.h describes the message with all of it.
#include "shader/shade_job.h"
#include "gpu/gpu.h"

enum { PROGRAMS = 32 };

typedef struct { char *text; GLuint id; Slot *slots; int n; uint64_t used; } Program;
static _Thread_local Program kept[PROGRAMS];
static _Thread_local uint64_t clock_;
static _Thread_local GLuint frame, target, corners;
static _Thread_local uint32_t wide, high;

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

// Pictures of files stay on the card, so that a film sends each of them once. `skia` ones are as they came, the others upended. Only the
// thread that draws changes them. Workers ask under the lock whether one is there.
enum { PICTURES = 64, LACKS = 2 };
static const uint64_t MOST = 512u << 20;
typedef struct { uint64_t key, size, used, drawing; GLuint id; int skia, mips; } Kept;
static Kept pictures[PICTURES];
static uint64_t uses, drawings;

static Kept *known(uint64_t key, int skia) {
    for (int i = 0; key && i < PICTURES; i++) {
        Kept *k = &pictures[i];
        if (k->id && k->key == key && k->skia == skia) { k->used = ++uses; return k; }
    }
    return NULL;
}
int32_t bf_made_known(uint64_t key, int32_t skia) {
    gpu_lock();
    int there = known(key, skia) != NULL;
    gpu_unlock();
    return there;
}
// Lets go of old pictures until there is a place, but not of those that this shader reads. There are always fewer.
static Kept *place_for(uint64_t size) {
    for (;;) {
        Kept *empty = NULL, *old = NULL;
        uint64_t all = size;
        for (int i = 0; i < PICTURES; i++) {
            Kept *k = &pictures[i];
            if (!k->id) { empty = k; continue; }
            all += k->size;
            if (k->drawing != drawings && (!old || k->used < old->used)) old = k;
        }
        if (empty && (all <= MOST || !old)) return empty;
        gl.DeleteTextures(1, &old->id);
        old->id = 0;
    }
}
static int send(Job *j, const Slot *s, const Input *in, GLuint *texture) {
    GLint most = 0;
    gl.GetIntegerv(GL_MAX_TEXTURE_SIZE, &most);
    if (in->w > (uint32_t)most || in->h > (uint32_t)most) return wrong(j, j->first, "%s is %ux%u. This graphics card takes pictures up to %d", s->name, in->w, in->h, most);
    uint8_t *turned = j->mode == SKIA ? NULL : upended(in);
    if (j->mode != SKIA && !turned) return made_fail("There is not enough memory for a picture of a shader");
    gl.GenTextures(1, texture);
    gl.BindTexture(GL_TEXTURE_2D, *texture);
    gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, (GLsizei)in->w, (GLsizei)in->h, 0, GL_RGBA, GL_UNSIGNED_BYTE, turned ? turned : in->pixels);
    free(turned);
    return in->key && gl.GetError() ? wrong(j, j->first, "the graphics card has no room for %s, which is %ux%u", s->name, in->w, in->h) : 0;
}
// Gives the shader the picture `s`. What is in `texture` afterwards has to be deleted. LACKS: the card does not have it any more.
static int hang(Job *j, const Slot *s, int unit, GLuint *texture) {
    const Input *in = input_of(j, s);
    if (!in) return 1;
    gl.ActiveTexture(GL_TEXTURE0 + (GLenum)unit);
    gpu_lock();
    Kept *k = known(in->key, j->mode == SKIA);
    if (k) k->drawing = drawings;
    gpu_unlock();
    if (k) gl.BindTexture(GL_TEXTURE_2D, k->id);
    else if (!in->pixels) return LACKS;
    else if (send(j, s, in, texture)) return 1;
    else if (in->key) {
        uint64_t size = (uint64_t)in->w * in->h * 4;
        gpu_lock();
        k = place_for(size);
        *k = (Kept){.key = in->key, .size = size, .used = ++uses, .drawing = drawings, .id = *texture, .skia = j->mode == SKIA};
        gpu_unlock();
        *texture = 0;
    }
    if (in->mips && !(k && k->mips)) gl.GenerateMipmap(GL_TEXTURE_2D);
    if (k) k->mips |= in->mips;
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, in->mips ? GL_LINEAR_MIPMAP_LINEAR : in->nearest ? GL_NEAREST : GL_LINEAR);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, in->nearest ? GL_NEAREST : GL_LINEAR);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, in->repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, in->repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    s->now->i = unit;
    put(s);
    return 0;
}

static int paint(Job *j, Canvas *to) {
    uint32_t w = to->w, h = to->h;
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
    drawings++;
    for (int i = 0; i < p->n && !bad; i++) {
        const Slot *s = &p->slots[i];
        if (s->parts && s->type != GL_SAMPLER_2D) { bad = fill(j, s); if (!bad) put(s); }
        else if (units == INPUTS) bad = wrong(j, j->first, "it reads more than %d pictures", INPUTS);
        else { bad = hang(j, s, units, &textures[units]); units++; }
    }
    if (!bad) {
        // A pixel that the shader discards stays clear.
        gl.ClearColor(0, 0, 0, 0);
        gl.Clear(GL_COLOR_BUFFER_BIT);
        // In bands: Windows restarts a card that works on one piece for two seconds.
        gl.Enable(GL_SCISSOR_TEST);
        for (uint32_t y = 0; y < h; y += 128) {
            gl.Scissor(0, (GLint)y, (GLsizei)w, 128);
            gl.DrawArrays(GL_TRIANGLES, 0, 3);
            gl.Flush();
        }
        bad = gl_deliver(to, 1);
        GLenum e = gl.GetError();
        if (e) { wide = 0; bad = wrong(j, j->first, "the graphics card gave up (error %x). It may be out of memory, or the shader too slow", e); }
    }
    gl.DeleteTextures(units, textures);
    return bad;
}

typedef struct { Job *job; Canvas *to; int bad; } Paint;
static void paint_here(void *at) { Paint *p = at; p->bad = paint(p->job, p->to); }

int shade_draw(const uint8_t *spec, size_t n, Canvas *to) {
    Job j = {0};
    Paint p = {&j, to, 1};
    if (!job_open(&j, spec, n)) gl_run(paint_here, &p);
    job_close(&j);
    return p.bad;
}
