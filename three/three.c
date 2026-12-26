// Draws 3D scenes with OpenGL. three.blood writes the messages; three_store.c keeps shapes and textures for all workers; each thread
// has them on the graphics card once more, because its context is its own.
#include "three.h"
#include "opengl/gl.h"
#include "three_shaders.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MOST_LEVELS = 6, LOOK = 46, LAMP = 26, MESH = 23, CLAMP_DEPTH = 0x864F };
// How much one thread keeps on the card before it forgets what the last picture did not use.
static const size_t MOST_ON_CARD = (size_t)384 << 20;

// A message, read word by word.
typedef struct { const uint32_t *w; size_t n, at; int bad; } In;
static const uint32_t *take(In *in, size_t n) {
    static const uint32_t none[64];
    if (in->bad || n > in->n - in->at) { in->bad = 1; return none; }
    in->at += n;
    return in->w + in->at - n;
}
static uint32_t whole(In *in) { return *take(in, 1); }
static float real(uint32_t w) { float f; memcpy(&f, &w, 4); return f; }
static float num(In *in) { return real(whole(in)); }
static void nums(In *in, float *out, size_t n) { for (size_t i = 0; i < n; i++) out[i] = num(in); }
static uint64_t key_at(const uint32_t *w) { return w[0] | (uint64_t)w[1] << 32; }

#define UNIFORMS(X) \
    X(view) X(camera) X(forward) X(flat_view) X(size) X(model) X(first_bone) X(morphs) X(points) X(weights) X(casting) X(row) X(bone_list) X(morph_list) \
    X(env) X(env_power) X(env_turn) X(env_levels) X(env_map) X(sky) X(horizon) X(ground) X(boxes) X(box) X(ambient) X(above) X(below) X(fog) X(fog_color) X(fog_range) \
    X(lamps) X(lamp) X(shadow_a) X(shadow_b) X(light_row) X(shadow_look) X(shadow_size) X(mirrored) X(mirror) X(mirror_map) X(mirror_levels) \
    X(shading) X(base) X(emissive) X(pbr) X(coat_rough) X(env_share) X(mirror_share) X(faceted) X(additive) X(blended) X(fogged) X(receives) X(bump) X(lie) X(maps) \
    X(color_map) X(glow_map) X(rough_map) X(bump_map) X(shade_map) X(rough) X(blur) X(focal) X(src) X(texel) X(level) X(threshold) X(weight) \
    X(keys) X(tiles) X(focus) X(glow) X(glow_power) X(exposure) X(tone)
enum {
#define X(name) U_##name,
    UNIFORMS(X)
#undef X
    U_COUNT
};
static const char *const uniform_names[] = {
#define X(name) #name,
    UNIFORMS(X)
#undef X
};
enum { P_MESH, P_CAST, P_STUDIO, P_BEHIND, P_DOT, P_DOWN, P_BRIGHT, P_UP, P_ADD, P_TILE, P_REACH, P_FOCUS, P_FINISH, P_COUNT };
// Which texture unit each sampler reads.
enum { T_SRC, T_ENV, T_MIRROR, T_MAPS, T_SHADOW_A = T_MAPS + 5, T_SHADOW_B, T_BONES, T_MORPHS, T_KEYS, T_TILES, T_GLOW };

typedef struct { float low[3], high[3]; } Box;
typedef struct { uint64_t key, used; size_t bytes; GLuint array, buffer, index, morph_buffer, morph_map; uint32_t points, corners, bones; int has_bones, has_color, morphs; Box box, *bone_box; } Shape;
typedef struct { uint64_t key, used; size_t bytes; GLuint map; uint32_t w, h; int levels; } Texture;
typedef struct { uint32_t w, h, samples; uint64_t used; GLuint soft, soft_part[3], sharp, map[2], other, work, sum, small[3], glow[MOST_LEVELS], out; uint32_t glow_w[MOST_LEVELS], glow_h[MOST_LEVELS]; int glows; } Target;

// Everything a thread has on the card.
typedef struct {
    GLuint program[P_COUNT]; GLint at[P_COUNT][U_COUNT];
    GLuint empty, any, stream, dots, bones, bone_map, shadow[2], plain;
    uint32_t shadow_size[2];
    GLuint mirror; uint32_t mirror_w, mirror_h; int mirror_levels; GLuint mirror_depth;
    Shape *shapes; size_t shape_count, shape_room;
    Texture *textures; size_t texture_count, texture_room;
    Target targets[3];
    uint64_t now;
    int on, state; // which program is in use; 1 ready, -1 refused
} Card;
static _Thread_local Card *card;

static GLint at(int u) { return card->at[card->on][u]; }
static void use(int p) { card->on = p; gl.UseProgram(card->program[p]); }
static void bind(int unit, GLenum kind, GLuint map) { gl.ActiveTexture(GL_TEXTURE0 + (GLenum)unit); gl.BindTexture(kind, map); }
static void filter(GLenum kind, GLint small, GLint large, GLint across, GLint down) {
    gl.TexParameteri(kind, GL_TEXTURE_MIN_FILTER, small);
    gl.TexParameteri(kind, GL_TEXTURE_MAG_FILTER, large);
    gl.TexParameteri(kind, GL_TEXTURE_WRAP_S, across);
    gl.TexParameteri(kind, GL_TEXTURE_WRAP_T, down);
}
static GLuint new_map(GLint inside, uint32_t w, uint32_t h, GLint smooth) {
    GLuint map;
    gl.GenTextures(1, &map);
    bind(T_SRC, GL_TEXTURE_2D, map);
    gl.TexImage2D(GL_TEXTURE_2D, 0, inside, (GLsizei)w, (GLsizei)h, 0, inside == GL_RGBA8 || inside == GL_RGBA16F ? GL_RGBA : GL_RED, GL_FLOAT, NULL);
    filter(GL_TEXTURE_2D, smooth, smooth, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
    return map;
}
// Draws over the whole of level `level` of a texture with the program in use.
static void cover(GLuint to, int level, uint32_t w, uint32_t h) {
    gl.BindFramebuffer(GL_FRAMEBUFFER, card->any);
    gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, to, level);
    gl.Viewport(0, 0, (GLsizei)w, (GLsizei)h);
    gl.BindVertexArray(card->empty);
    gl.DrawArrays(GL_TRIANGLES, 0, 3);
}

static int open_card(void) {
    if (!card && !(card = calloc(1, sizeof *card))) return made_fail("There is not enough memory for 3D");
    static _Thread_local char words[2000];
    if (card->state < 0) return made_fail("The graphics driver refused the 3D shaders: %s", words);
    if (card->state) return 0;
    const char *const source[P_COUNT][2] = {
        [P_MESH] = {vs_mesh, fs_mesh}, [P_CAST] = {vs_mesh, fs_cast}, [P_STUDIO] = {vs_all, fs_studio}, [P_BEHIND] = {vs_all, fs_behind}, [P_DOT] = {vs_dot, fs_dot},
        [P_DOWN] = {vs_all, fs_down}, [P_BRIGHT] = {vs_all, fs_bright}, [P_UP] = {vs_all, fs_up}, [P_ADD] = {vs_all, fs_add},
        [P_TILE] = {vs_all, fs_tile}, [P_REACH] = {vs_all, fs_reach}, [P_FOCUS] = {vs_all, fs_focus}, [P_FINISH] = {vs_all, fs_finish},
    };
    static const struct { int u, unit; } samplers[] = {
        {U_src, T_SRC}, {U_env_map, T_ENV}, {U_mirror_map, T_MIRROR}, {U_color_map, T_MAPS}, {U_glow_map, T_MAPS + 1}, {U_rough_map, T_MAPS + 2}, {U_bump_map, T_MAPS + 3}, {U_shade_map, T_MAPS + 4},
        {U_shadow_a, T_SHADOW_A}, {U_shadow_b, T_SHADOW_B}, {U_bone_list, T_BONES}, {U_morph_list, T_MORPHS}, {U_keys, T_KEYS}, {U_tiles, T_TILES}, {U_glow, T_GLOW},
    };
    for (int p = 0; p < P_COUNT; p++) {
        if (!(card->program[p] = gl_program(source[p][0], source[p][1], words, sizeof words))) { card->state = -1; return made_fail("The graphics driver refused the 3D shaders: %s", words); }
        for (int u = 0; u < U_COUNT; u++) card->at[p][u] = gl.GetUniformLocation(card->program[p], uniform_names[u]);
        use(p);
        for (size_t i = 0; i < sizeof samplers / sizeof *samplers; i++) gl.Uniform1i(at(samplers[i].u), samplers[i].unit);
    }
    gl.GenVertexArrays(1, &card->empty);
    gl.GenFramebuffers(1, &card->any);
    gl.GenBuffers(1, &card->stream);
    gl.GenBuffers(1, &card->bones);
    gl.GenTextures(1, &card->bone_map);
    gl.GenVertexArrays(1, &card->dots);
    // For samplers that have nothing to read.
    card->plain = new_map(GL_RGBA8, 1, 1, GL_NEAREST);
    card->state = 1;
    return 0;
}

static void *grown(void *list, size_t count, size_t *room, size_t size) {
    if (count < *room) return list;
    void *more = realloc(list, (*room * 2 + 32) * size);
    if (more) *room = *room * 2 + 32;
    return more;
}
static void stretch(Box *b, const float *p) { for (int k = 0; k < 3; k++) { if (p[k] < b->low[k]) b->low[k] = p[k]; if (p[k] > b->high[k]) b->high[k] = p[k]; } }
static const Box nowhere = {{INFINITY, INFINITY, INFINITY}, {-INFINITY, -INFINITY, -INFINITY}};

// The shape on this thread's card, brought there when it is not. NULL when nobody has made it yet, or with `*bad` when something failed.
static Shape *shape_for(uint64_t key, int *bad) {
    for (size_t i = 0; i < card->shape_count; i++) if (card->shapes[i].key == key) { card->shapes[i].used = card->now; return &card->shapes[i]; }
    const ThreeThing *t = three_take(key);
    if (!t) return NULL;
    Shape *list = grown(card->shapes, card->shape_count, &card->shape_room, sizeof *list);
    if (!list) { three_give(t); *bad = made_fail("There is not enough memory for this 3D scene"); return NULL; }
    card->shapes = list;
    In in = {t->words, t->n, 0, 0};
    uint32_t n = whole(&in), corners = whole(&in), has = whole(&in), morphs = whole(&in);
    Shape s = {.key = key, .used = card->now, .points = n, .corners = corners, .morphs = (int)morphs, .has_color = (has & 2) != 0, .has_bones = (has & 4) != 0, .box = nowhere};
    // The lists lie one after the other in one buffer, as they came.
    size_t plain = (size_t)n * (6 + (has & 1 ? 2 : 0) + (has & 2 ? 4 : 0) + (has & 4 ? 8 : 0));
    const uint32_t *lists = take(&in, plain), *moves = take(&in, (size_t)morphs * n * 6), *index = take(&in, corners);
    if (in.bad) { three_give(t); *bad = made_fail("A 3D shape is damaged"); return NULL; }
    for (uint32_t i = 0; i < n; i++) { float p[3] = {real(lists[i * 3]), real(lists[i * 3 + 1]), real(lists[i * 3 + 2])}; stretch(&s.box, p); }
    for (size_t i = 0; i < (size_t)morphs * n; i++) { const uint32_t *w = lists + i % n * 3; float p[3]; for (int k = 0; k < 3; k++) p[k] = real(w[k]) + real(moves[i * 6 + k]); stretch(&s.box, p); }
    gl.GenVertexArrays(1, &s.array);
    gl.BindVertexArray(s.array);
    gl.GenBuffers(1, &s.buffer);
    gl.BindBuffer(GL_ARRAY_BUFFER, s.buffer);
    gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(plain * 4), lists, GL_STATIC_DRAW);
    gl.GenBuffers(1, &s.index);
    gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, s.index);
    gl.BufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)corners * 4, index, GL_STATIC_DRAW);
    static const struct { uint32_t need; GLuint at; GLint wide; GLenum type; } parts[] = {{0, 0, 3, GL_FLOAT}, {0, 1, 3, GL_FLOAT}, {1, 2, 2, GL_FLOAT}, {2, 3, 4, GL_FLOAT}, {4, 4, 4, GL_UNSIGNED_INT}, {4, 5, 4, GL_FLOAT}};
    size_t from = 0;
    for (int i = 0; i < 6; i++) {
        if (parts[i].need && !(has & parts[i].need)) continue;
        gl.EnableVertexAttribArray(parts[i].at);
        gl.VertexAttribPointer(parts[i].at, parts[i].wide, parts[i].type, 0, 0, (const void *)(from * 4));
        if (parts[i].at == 4) {
            // Where the points of each bone are, so that a shadow knows how far a moving skin reaches.
            const uint32_t *b = lists + from, *pull = b + (size_t)n * 4;
            for (size_t k = 0; k < (size_t)n * 4; k++) if (b[k] >= s.bones && b[k] < 4096) s.bones = b[k] + 1;
            if ((s.bone_box = malloc(s.bones * sizeof(Box) + 1))) {
                for (uint32_t k = 0; k < s.bones; k++) s.bone_box[k] = nowhere;
                for (size_t k = 0; k < (size_t)n * 4; k++) if (real(pull[k]) > 0.05f && b[k] < s.bones) { const uint32_t *w = lists + k / 4 * 3; float p[3] = {real(w[0]), real(w[1]), real(w[2])}; stretch(&s.bone_box[b[k]], p); }
            } else s.bones = 0;
        }
        from += (size_t)n * (size_t)parts[i].wide;
    }
    if (morphs) {
        // OpenGL 3.3 reads lists of four numbers, not of three.
        float *wide = calloc((size_t)morphs * n * 8 + 1, 4);
        if (wide) for (size_t i = 0; i < (size_t)morphs * n * 2; i++) memcpy(wide + i * 4, moves + i * 3, 12);
        gl.GenBuffers(1, &s.morph_buffer);
        gl.BindBuffer(GL_TEXTURE_BUFFER, s.morph_buffer);
        gl.BufferData(GL_TEXTURE_BUFFER, (GLsizeiptr)((size_t)morphs * n * 32), wide, GL_STATIC_DRAW);
        gl.GenTextures(1, &s.morph_map);
        bind(T_MORPHS, GL_TEXTURE_BUFFER, s.morph_map);
        gl.TexBuffer(GL_TEXTURE_BUFFER, GL_RGBA32F, s.morph_buffer);
        free(wide);
    }
    s.bytes = t->n * 4;
    three_give(t);
    card->shapes[card->shape_count] = s;
    return &card->shapes[card->shape_count++];
}

static Texture *add_texture(Texture t, int *bad) {
    Texture *list = grown(card->textures, card->texture_count, &card->texture_room, sizeof *list);
    if (!list) { *bad = made_fail("There is not enough memory for this 3D scene"); return NULL; }
    card->textures = list;
    t.used = card->now;
    list[card->texture_count] = t;
    return &list[card->texture_count++];
}
static Texture *known_texture(uint64_t key) {
    for (size_t i = 0; i < card->texture_count; i++) if (card->textures[i].key == key) { card->textures[i].used = card->now; return &card->textures[i]; }
    return NULL;
}
// Makes each smaller level of the texture in unit T_SRC from the one before it.
static void soften(GLuint map, uint32_t w, uint32_t h, int levels) {
    use(P_DOWN);
    bind(T_SRC, GL_TEXTURE_2D, map);
    for (int i = 1; i < levels; i++) {
        // Only the level that is read may be readable while the next is written.
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, i - 1);
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, i - 1);
        gl.Uniform1f(at(U_level), 0);
        gl.Uniform2f(at(U_texel), 1.0f / (float)w, 1.0f / (float)h);
        w = w > 1 ? w / 2 : 1;
        h = h > 1 ? h / 2 : 1;
        cover(map, i, w, h);
    }
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, levels - 1);
}
static void level_room(uint32_t w, uint32_t h, int levels) {
    for (int i = 1; i < levels; i++) {
        w = w > 1 ? w / 2 : 1;
        h = h > 1 ? h / 2 : 1;
        gl.TexImage2D(GL_TEXTURE_2D, i, GL_RGBA16F, (GLsizei)w, (GLsizei)h, 0, GL_RGBA, GL_FLOAT, NULL);
    }
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, levels - 1);
}
static Texture *texture_for(uint64_t key, int *bad) {
    Texture *old = known_texture(key);
    if (old) return old;
    const ThreeThing *t = three_take(key);
    if (!t) return NULL;
    In in = {t->words, t->n, 0, 0};
    Texture x = {.key = key, .w = whole(&in), .h = whole(&in), .levels = 1};
    GLint most = 0;
    gl.GetIntegerv(GL_MAX_TEXTURE_SIZE, &most);
    if (!x.w || !x.h || x.w > (uint32_t)most || x.h > (uint32_t)most) { three_give(t); *bad = made_fail("A texture is %u x %u pixels; this graphics card takes %d at most", x.w, x.h, most); return NULL; }
    gl.GenTextures(1, &x.map);
    bind(T_SRC, GL_TEXTURE_2D, x.map);
    if (t->kind == THREE_PANORAMA) {
        const uint32_t *px = take(&in, (size_t)x.w * x.h * 3);
        while (x.w >> x.levels >= 8 && x.levels < 12) x.levels++;
        if (!in.bad) gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, (GLsizei)x.w, (GLsizei)x.h, 0, GL_RGB, GL_FLOAT, px);
        level_room(x.w, x.h, x.levels);
        filter(GL_TEXTURE_2D, GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR, GL_REPEAT, GL_CLAMP_TO_EDGE);
        soften(x.map, x.w, x.h, x.levels);
    } else {
        int color = whole(&in) != 0;
        const uint32_t *px = take(&in, (size_t)x.w * x.h);
        if (!in.bad) gl.TexImage2D(GL_TEXTURE_2D, 0, color ? GL_SRGB8_ALPHA8 : GL_RGBA8, (GLsizei)x.w, (GLsizei)x.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
        gl.GenerateMipmap(GL_TEXTURE_2D);
        filter(GL_TEXTURE_2D, GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR, GL_REPEAT, GL_REPEAT);
        gl.TexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY, 8);
    }
    x.bytes = t->n * 4;
    three_give(t);
    if (in.bad) { gl.DeleteTextures(1, &x.map); *bad = made_fail("A texture is damaged"); return NULL; }
    return add_texture(x, bad);
}

typedef struct { int kind; float power, turn; float sky[9]; int boxes; float box[64]; uint32_t map; } Env;
// The studio as a panorama with a level for every roughness, the same for all pictures that use this studio.
static Texture *studio_for(const Env *e, int *bad) {
    uint64_t key = 14695981039346656037u;
    const unsigned char *b = (const unsigned char *)e->sky;
    for (size_t i = 0; i < sizeof e->sky; i++) key = (key ^ b[i]) * 1099511628211u;
    b = (const unsigned char *)e->box;
    for (size_t i = 0; i < (size_t)e->boxes * 32; i++) key = (key ^ b[i]) * 1099511628211u;
    Texture *old = known_texture(key);
    if (old) return old;
    Texture x = {.key = key, .w = 1024, .h = 512, .levels = 8, .bytes = 6 << 20};
    x.map = new_map(GL_RGBA16F, x.w, x.h, GL_LINEAR);
    level_room(x.w, x.h, x.levels);
    filter(GL_TEXTURE_2D, GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR, GL_REPEAT, GL_CLAMP_TO_EDGE);
    use(P_STUDIO);
    gl.Uniform3fv(at(U_sky), 1, e->sky);
    gl.Uniform3fv(at(U_horizon), 1, e->sky + 3);
    gl.Uniform3fv(at(U_ground), 1, e->sky + 6);
    gl.Uniform1i(at(U_boxes), e->boxes);
    gl.Uniform4fv(at(U_box), 16, e->box);
    bind(T_SRC, GL_TEXTURE_2D, card->plain);
    for (int i = 0; i < x.levels; i++) { float r = (float)i / 7; gl.Uniform1f(at(U_rough), r * r); cover(x.map, i, x.w >> i, x.h >> i); }
    return add_texture(x, bad);
}
static void forget_old(void) {
    size_t sum = 0;
    for (size_t i = 0; i < card->shape_count; i++) sum += card->shapes[i].bytes;
    for (size_t i = 0; i < card->texture_count; i++) sum += card->textures[i].bytes;
    if (sum < MOST_ON_CARD) return;
    for (size_t i = card->shape_count; i-- > 0;) {
        Shape *s = &card->shapes[i];
        if (s->used == card->now) continue;
        gl.DeleteVertexArrays(1, &s->array);
        gl.DeleteBuffers(1, &s->buffer);
        gl.DeleteBuffers(1, &s->index);
        gl.DeleteBuffers(1, &s->morph_buffer);
        gl.DeleteTextures(1, &s->morph_map);
        free(s->bone_box);
        *s = card->shapes[--card->shape_count];
    }
    for (size_t i = card->texture_count; i-- > 0;) {
        Texture *t = &card->textures[i];
        if (t->used == card->now) continue;
        gl.DeleteTextures(1, &t->map);
        *t = card->textures[--card->texture_count];
    }
}

static int complete(uint32_t w, uint32_t h, uint32_t samples) {
    if (gl.CheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE && gl.GetError() == GL_NO_ERROR) return 0;
    return made_fail("The graphics card has no room for a 3D picture of %u x %u pixels with %u samples. Use a smaller one, fewer samples or fewer jobs", w, h, samples ? samples : 1);
}
static int glow_levels(uint32_t w, uint32_t h) { int n = 1; while (n < MOST_LEVELS && w > 8 && h > 8) { w /= 2; h /= 2; n++; } return n; }
// Room to draw in, kept for the next picture of this size.
static Target *target_for(uint32_t w, uint32_t h, uint32_t samples) {
    Target *t = &card->targets[0];
    for (int i = 0; i < 3; i++) {
        Target *o = &card->targets[i];
        if (o->used && o->w == w && o->h == h && o->samples == samples) { o->used = card->now; return o; }
        if (o->used < t->used) t = o;
    }
    if (t->used) {
        gl.DeleteFramebuffers(1, &t->soft);
        gl.DeleteFramebuffers(1, &t->sharp);
        gl.DeleteRenderbuffers(3, t->soft_part);
        gl.DeleteTextures(2, t->map);
        GLuint rest[] = {t->other, t->work, t->sum, t->small[0], t->small[1], t->small[2], t->out};
        gl.DeleteTextures(7, rest);
        gl.DeleteTextures(MOST_LEVELS, t->glow);
    }
    *t = (Target){.w = w, .h = h, .samples = samples};
    static const GLenum inside[] = {GL_RGBA16F, GL_R32F, GL_DEPTH_COMPONENT32F}, place[] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT0 + 1, GL_DEPTH_ATTACHMENT};
    gl.GenFramebuffers(1, &t->soft);
    gl.BindFramebuffer(GL_FRAMEBUFFER, t->soft);
    gl.GenRenderbuffers(3, t->soft_part);
    for (int i = 0; i < 3; i++) {
        gl.BindRenderbuffer(GL_RENDERBUFFER, t->soft_part[i]);
        gl.RenderbufferStorageMultisample(GL_RENDERBUFFER, (GLsizei)samples, inside[i], (GLsizei)w, (GLsizei)h);
        gl.FramebufferRenderbuffer(GL_FRAMEBUFFER, place[i], GL_RENDERBUFFER, t->soft_part[i]);
    }
    if (complete(w, h, samples)) return NULL;
    t->map[0] = new_map(GL_RGBA16F, w, h, GL_LINEAR);
    t->map[1] = new_map(GL_R32F, w, h, GL_NEAREST);
    gl.GenFramebuffers(1, &t->sharp);
    gl.BindFramebuffer(GL_FRAMEBUFFER, t->sharp);
    for (int i = 0; i < 2; i++) gl.FramebufferTexture2D(GL_FRAMEBUFFER, place[i], GL_TEXTURE_2D, t->map[i], 0);
    t->out = new_map(GL_RGBA8, w, h, GL_NEAREST);
    if (complete(w, h, samples)) return NULL;
    t->used = card->now;
    return t;
}

// Where a light looks from: three rows that give the place in its map, and the sizes of a texel. The map stays still while the box moves,
// so that the edges of shadows do not crawl: it grows in small steps and lies on whole texels. After fframes' shadow.rs (MIT).
typedef struct { float row[12], look[4], size[2]; } Shadow;
static float dot3(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void cross3(float *o, const float *a, const float *b) { o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0]; }
static Shadow shadow_view(const float *way, const Box *b, const float *look) {
    float up[3] = {0, 1, 0}, side[3], top[3], low[3], high[3];
    if (fabsf(way[1]) > 0.99f) { up[1] = 0; up[2] = 1; }
    cross3(side, way, up);
    float l = sqrtf(dot3(side, side));
    for (int k = 0; k < 3; k++) side[k] /= l;
    cross3(top, side, way);
    const float *axis[3] = {side, top, way};
    for (int a = 0; a < 3; a++) {
        low[a] = high[a] = 0;
        for (int k = 0; k < 3; k++) { float p = axis[a][k] * b->low[k], q = axis[a][k] * b->high[k]; low[a] += fminf(p, q); high[a] += fmaxf(p, q); }
    }
    float d[3] = {b->high[0] - b->low[0], b->high[1] - b->low[1], b->high[2] - b->low[2]}, radius = fmaxf(sqrtf(dot3(d, d)) * 0.5f, 1e-3f);
    float wide = fmaxf(high[0] - low[0], high[1] - low[1]), pad = wide * 0.02f + 1e-3f, size = look[0];
    float step = exp2f(floorf(log2f(fmaxf(wide + pad * 2, 1e-6f)))) / 64, extent = ceilf((wide + pad * 2) / step) * step, texel = extent / size;
    float left = floorf(((low[0] + high[0]) * 0.5f - extent * 0.5f) / texel) * texel, bottom = floorf(((low[1] + high[1]) * 0.5f - extent * 0.5f) / texel) * texel;
    float near_ = floorf((low[2] - radius * 4) / (extent / 16)) * (extent / 16), far_ = ceilf((high[2] + pad) / (extent / 16)) * (extent / 16);
    Shadow s = {.look = {texel, texel / (far_ - near_), look[1], look[2]}, .size = {look[3], size}};
    for (int k = 0; k < 3; k++) { s.row[k] = side[k] * 2 / extent; s.row[4 + k] = top[k] * 2 / extent; s.row[8 + k] = way[k] * 2 / (far_ - near_); }
    s.row[3] = -left * 2 / extent - 1;
    s.row[7] = -bottom * 2 / extent - 1;
    s.row[11] = -near_ * 2 / (far_ - near_) - 1;
    return s;
}

// A mesh of a moment.
typedef struct { const uint32_t *w; Shape *shape; const float *look; int32_t copies, bones, weights; uint32_t bone_count, morphs; int cast, receive, blended, mirrored; float model[12], away; Box box; } Mesh;
typedef struct { const float *at; uint32_t n; int additive; float away; } Dots;
typedef struct {
    float view[16], camera[3], forward[3], flat, scale, focus, blur;
    Env env; Texture *env_map; uint32_t ground; float ground_look[3]; uint32_t fog; float fog_look[5]; uint32_t mirror; float mirror_look[7];
    float ambient[9]; uint32_t lamps; float lamp[16 * 16]; Shadow shadow[2]; int shadows; float shadow_way[2][3], shadow_look[2][11];
    const float *weights; uint32_t weight_count, bone_count; const float *bones;
    Mesh *meshes; uint32_t mesh_count; Dots *dots; uint32_t dot_count;
} Moment;
typedef struct { uint32_t shapes, textures, looks, sets; const uint32_t *shape_keys, *texture_keys; float *look; struct { const float *at; uint32_t n; size_t from; } *copies; } Lists;

static void grow_by(Box *out, const Box *b, const float *m, const float *outer) {
    if (b->low[0] > b->high[0]) return;
    for (int c = 0; c < 8; c++) {
        float p[3] = {c & 1 ? b->high[0] : b->low[0], c & 2 ? b->high[1] : b->low[1], c & 4 ? b->high[2] : b->low[2]}, q[3], r[3];
        for (int k = 0; k < 3; k++) q[k] = m[k] * p[0] + m[3 + k] * p[1] + m[6 + k] * p[2] + m[9 + k];
        for (int k = 0; k < 3; k++) r[k] = outer ? outer[k] * q[0] + outer[3 + k] * q[1] + outer[6 + k] * q[2] + outer[9 + k] : q[k];
        stretch(out, r);
    }
}

static int read_moment(In *in, Moment *m, const Lists *l) {
    int bad = 0;
    nums(in, m->view, 16);
    nums(in, m->camera, 3);
    nums(in, m->forward, 3);
    m->flat = num(in); m->scale = num(in); m->focus = num(in); m->blur = num(in);
    m->env.kind = (int)whole(in);
    m->env.power = num(in);
    m->env.turn = num(in);
    if (m->env.kind == 1) { nums(in, m->env.sky, 9); m->env.boxes = (int)whole(in); if (m->env.boxes > 8) return made_fail("A studio can have 8 softboxes"); 
        for (int i = 0; i < m->env.boxes; i++) { float b[8]; nums(in, b, 8); const float o[8] = {b[0], b[1], b[2], b[3], b[5], b[6], b[7], b[4]}; memcpy(m->env.box + i * 8, o, 32); } }
    if (m->env.kind == 2) m->env.map = whole(in);
    m->ground = whole(in); nums(in, m->ground_look, 3);
    m->fog = whole(in); nums(in, m->fog_look, 5);
    m->mirror = whole(in); nums(in, m->mirror_look, 7);
    nums(in, m->ambient, 9);
    m->lamps = whole(in);
    if (m->lamps > 16) return made_fail("A 3D scene can have 16 lights besides ambient ones");
    for (uint32_t i = 0; i < m->lamps; i++) {
        float kind = (float)whole(in), color[3], at[3], way[3], more[4], shadow[12], *o = m->lamp + i * 16;
        nums(in, color, 3); nums(in, at, 3); nums(in, way, 3); nums(in, more, 4); nums(in, shadow, 12);
        float s = -1;
        if (shadow[0] > 0 && m->shadows < 2) { s = (float)m->shadows; memcpy(m->shadow_way[m->shadows], way, 12); memcpy(m->shadow_look[m->shadows++], shadow + 1, 44); }
        const float row[16] = {color[0], color[1], color[2], kind, at[0], at[1], at[2], more[0], way[0], way[1], way[2], more[1], more[2], more[3], s, 0};
        memcpy(o, row, sizeof row);
    }
    m->bone_count = whole(in);
    m->bones = (const float *)take(in, (size_t)m->bone_count * 12);
    m->weight_count = whole(in);
    m->weights = (const float *)take(in, m->weight_count);
    m->mesh_count = whole(in);
    if (in->bad || m->mesh_count > in->n) return made_fail("The description of a 3D scene is damaged");
    if (!(m->meshes = calloc(m->mesh_count + 1, sizeof *m->meshes))) return made_fail("There is not enough memory for this 3D scene");
    for (uint32_t i = 0; i < m->mesh_count; i++) {
        Mesh *o = &m->meshes[i];
        uint32_t shape = whole(in), look = whole(in);
        nums(in, o->model, 12);
        o->cast = whole(in) != 0; o->receive = whole(in) != 0;
        o->copies = (int32_t)whole(in); o->bones = (int32_t)whole(in); o->bone_count = whole(in); o->weights = (int32_t)whole(in); o->morphs = whole(in);
        if (in->bad || shape >= l->shapes || look >= l->looks || (o->copies >= 0 && (uint32_t)o->copies >= l->sets) || (o->bones >= 0 && (uint32_t)o->bones + o->bone_count > m->bone_count) || (o->weights >= 0 && (uint32_t)o->weights + o->morphs > m->weight_count))
            return made_fail("The description of a 3D scene is damaged");
        o->shape = shape_for(key_at(l->shape_keys + shape * 2), &bad);
        if (!o->shape) return made_fail("A 3D shape is missing");
        o->look = l->look + (size_t)look * LOOK;
        o->blended = o->look[17] > 0 || o->look[0] == 2;
        float side[3];
        cross3(side, o->model, o->model + 3);
        o->mirrored = dot3(side, o->model + 6) < 0;
        o->box = nowhere;
        if (o->bones >= 0) for (uint32_t b = 0; b < o->bone_count && b < o->shape->bones; b++) grow_by(&o->box, &o->shape->bone_box[b], m->bones + ((size_t)o->bones + b) * 12, o->model);
        else if (o->copies >= 0) for (uint32_t c = 0; c < l->copies[o->copies].n; c++) grow_by(&o->box, &o->shape->box, l->copies[o->copies].at + c * 15, o->model);
        else grow_by(&o->box, &o->shape->box, o->model, NULL);
        float d[3];
        for (int k = 0; k < 3; k++) d[k] = (o->box.low[k] + o->box.high[k]) * 0.5f - m->camera[k];
        o->away = dot3(d, m->forward);
    }
    m->dot_count = whole(in);
    if (in->bad || m->dot_count > in->n) return made_fail("The description of a 3D scene is damaged");
    if (!(m->dots = calloc(m->dot_count + 1, sizeof *m->dots))) return made_fail("There is not enough memory for this 3D scene");
    for (uint32_t i = 0; i < m->dot_count; i++) {
        Dots *d = &m->dots[i];
        d->additive = whole(in) != 0;
        d->n = whole(in);
        d->at = (const float *)take(in, (size_t)d->n * 8);
        if (in->bad) return made_fail("The description of a 3D scene is damaged");
        for (uint32_t k = 0; k < d->n; k++) { float v[3] = {d->at[k * 8] - m->camera[0], d->at[k * 8 + 1] - m->camera[1], d->at[k * 8 + 2] - m->camera[2]}; d->away += dot3(v, m->forward) / (float)d->n; }
    }
    return 0;
}

static void draw_shape(const Mesh *o, const Moment *m, const Lists *l) {
    const Shape *s = o->shape;
    gl.BindVertexArray(s->array);
    gl.Uniform3fv(at(U_model), 4, o->model);
    gl.Uniform1i(at(U_first_bone), s->has_bones ? o->bones : -1);
    int morphs = o->weights < 0 ? 0 : (int)o->morphs < s->morphs ? (int)o->morphs : s->morphs;
    if (morphs > 64) morphs = 64;
    gl.Uniform1i(at(U_morphs), morphs);
    gl.Uniform1i(at(U_points), (GLint)s->points);
    if (morphs) { gl.Uniform1fv(at(U_weights), morphs, m->weights + o->weights); bind(T_MORPHS, GL_TEXTURE_BUFFER, s->morph_map); }
    if (!s->has_color) gl.VertexAttrib4f(3, 1, 1, 1, 1);
    gl.VertexAttrib4f(2, 0, 0, 0, 1);
    if (o->copies < 0) {
        gl.VertexAttrib4f(6, 1, 0, 0, 1);
        gl.VertexAttrib4f(7, 0, 1, 0, 1);
        gl.VertexAttrib4f(8, 0, 0, 1, 1);
        gl.VertexAttrib4f(9, 0, 0, 0, 1);
        gl.VertexAttrib4f(10, 1, 1, 1, 1);
        gl.DrawElements(GL_TRIANGLES, (GLsizei)s->corners, GL_UNSIGNED_INT, NULL);
        return;
    }
    gl.BindBuffer(GL_ARRAY_BUFFER, card->stream);
    for (GLuint i = 0; i < 5; i++) {
        gl.EnableVertexAttribArray(6 + i);
        gl.VertexAttribPointer(6 + i, 3, GL_FLOAT, 0, 60, (const void *)(l->copies[o->copies].from + i * 12));
        gl.VertexAttribDivisor(6 + i, 1);
    }
    gl.DrawElementsInstanced(GL_TRIANGLES, (GLsizei)s->corners, GL_UNSIGNED_INT, NULL, (GLsizei)l->copies[o->copies].n);
    for (GLuint i = 0; i < 5; i++) gl.DisableVertexAttribArray(6 + i);
}

static void draw_shadows(Moment *m, const Lists *l) {
    if (!m->shadows) return;
    Box all = nowhere;
    int any = 0;
    for (uint32_t i = 0; i < m->mesh_count; i++) if (m->meshes[i].cast && !m->meshes[i].blended) { stretch(&all, m->meshes[i].box.low); stretch(&all, m->meshes[i].box.high); any = 1; }
    if (!any || all.low[0] > all.high[0]) all = (Box){{-1, -1, -1}, {1, 1, 1}};
    use(P_CAST);
    gl.Uniform1i(at(U_casting), 1);
    gl.Uniform3fv(at(U_camera), 1, m->camera);
    gl.UniformMatrix4fv(at(U_view), 1, 0, m->view);
    gl.Enable(GL_DEPTH_TEST);
    gl.DepthMask(1);
    // What stands between the light and its map still throws a shadow.
    gl.Enable(CLAMP_DEPTH);
    for (int s = 0; s < m->shadows; s++) {
        // The sizes in a shadow: map size, softness, strength, bias, whether there is a box, and the box.
        const float *look = m->shadow_look[s];
        Box own = {{look[5], look[6], look[7]}, {look[8], look[9], look[10]}};
        m->shadow[s] = shadow_view(m->shadow_way[s], look[4] > 0 ? &own : &all, look);
        uint32_t size = (uint32_t)look[0];
        if (card->shadow_size[s] != size) {
            if (card->shadow[s]) gl.DeleteTextures(1, &card->shadow[s]);
            gl.GenTextures(1, &card->shadow[s]);
            bind(T_SHADOW_A + s, GL_TEXTURE_2D, card->shadow[s]);
            gl.TexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT32F, (GLsizei)size, (GLsizei)size, 0, GL_DEPTH_COMPONENT, GL_FLOAT, NULL);
            filter(GL_TEXTURE_2D, GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
            gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
            gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
            card->shadow_size[s] = size;
        }
        bind(T_SHADOW_A + s, GL_TEXTURE_2D, 0);
        gl.BindFramebuffer(GL_FRAMEBUFFER, card->any);
        gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
        gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, card->shadow[s], 0);
        gl.DrawBuffer(GL_NONE);
        gl.ReadBuffer(GL_NONE);
        gl.Viewport(0, 0, (GLsizei)size, (GLsizei)size);
        gl.ClearDepth(1);
        gl.Clear(GL_DEPTH_BUFFER_BIT);
        gl.Uniform4fv(at(U_row), 3, m->shadow[s].row);
        if (any) for (uint32_t i = 0; i < m->mesh_count; i++) if (m->meshes[i].cast && !m->meshes[i].blended) draw_shape(&m->meshes[i], m, l);
        gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, 0, 0);
        gl.DrawBuffer(GL_COLOR_ATTACHMENT0);
        gl.ReadBuffer(GL_COLOR_ATTACHMENT0);
    }
    gl.Disable(CLAMP_DEPTH);
    gl.Disable(GL_DEPTH_TEST);
}

static int draw_mesh(const Mesh *o, const Moment *m, const Lists *l, int mirrored) {
    const float *k = o->look;
    int maps = 0, bad = 0;
    float lie[20] = {0};
    for (int i = 0; i < 5; i++) {
        const float *t = k + 21 + i * 5;
        memcpy(lie + i * 4, t + 1, 16);
        if (t[0] < 0) continue;
        if ((uint32_t)t[0] >= l->textures) return made_fail("The description of a 3D scene is damaged");
        Texture *x = texture_for(key_at(l->texture_keys + (uint32_t)t[0] * 2), &bad);
        if (!x) return bad ? 1 : made_fail("A texture is missing");
        bind(T_MAPS + i, GL_TEXTURE_2D, x->map);
        maps |= 1 << i;
    }
    gl.Uniform1i(at(U_maps), maps);
    gl.Uniform4fv(at(U_lie), 5, lie);
    gl.Uniform1i(at(U_shading), (GLint)k[0]);
    gl.Uniform4f(at(U_base), k[1], k[2], k[3], k[4]);
    gl.Uniform4f(at(U_pbr), k[5], k[6], k[10], 0);
    gl.Uniform3fv(at(U_emissive), 1, k + 7);
    gl.Uniform1f(at(U_coat_rough), k[11]);
    gl.Uniform1f(at(U_mirror_share), mirrored || !m->mirror ? 0 : k[12]);
    gl.Uniform1f(at(U_env_share), k[13]);
    gl.Uniform1i(at(U_faceted), k[14] > 0);
    gl.Uniform1i(at(U_additive), k[16] > 0);
    gl.Uniform1i(at(U_blended), o->blended);
    gl.Uniform1i(at(U_fogged), k[19] > 0);
    gl.Uniform1i(at(U_receives), o->receive);
    gl.Uniform1f(at(U_bump), k[20]);
    if (o->blended) { gl.Enable(GL_BLEND); gl.BlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); gl.DepthMask(k[18] > 0); } else { gl.Disable(GL_BLEND); gl.DepthMask(1); }
    gl.FrontFace(o->mirrored != mirrored ? GL_CW : GL_CCW);
    int side = (int)k[15];
    if (side == 2 && !o->blended) { gl.Disable(GL_CULL_FACE); draw_shape(o, m, l); return 0; }
    gl.Enable(GL_CULL_FACE);
    // Of a see-through thing with two sides, the far one comes first.
    if (side) { gl.CullFace(GL_FRONT); draw_shape(o, m, l); }
    if (side != 1) { gl.CullFace(GL_BACK); draw_shape(o, m, l); }
    return 0;
}

static _Thread_local const float *sort_way;
static int nearer(const void *a, const void *b) {
    const float *p = a, *q = b;
    float x = 0, y = 0;
    for (int k = 0; k < 3; k++) { x += p[k] * sort_way[k]; y += q[k] * sort_way[k]; }
    return x > y ? -1 : x < y;
}
static int draw_dots(const Dots *d, const Moment *m, uint32_t w, uint32_t h) {
    if (!d->n) return 0;
    float *list = malloc((size_t)d->n * 32);
    if (!list) return made_fail("There is not enough memory for this 3D scene");
    memcpy(list, d->at, (size_t)d->n * 32);
    sort_way = m->forward;
    if (!d->additive) qsort(list, d->n, 32, nearer);
    use(P_DOT);
    gl.BindVertexArray(card->dots);
    gl.BindBuffer(GL_ARRAY_BUFFER, card->stream);
    // The copies of meshes are in this buffer too; later ones are sent again.
    GLuint own;
    gl.GenBuffers(1, &own);
    gl.BindBuffer(GL_ARRAY_BUFFER, own);
    gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)d->n * 32, list, GL_STREAM_DRAW);
    free(list);
    for (GLuint i = 0; i < 2; i++) { gl.EnableVertexAttribArray(i); gl.VertexAttribPointer(i, 4, GL_FLOAT, 0, 32, (const void *)(size_t)(i * 16)); gl.VertexAttribDivisor(i, 1); }
    gl.UniformMatrix4fv(at(U_view), 1, 0, m->view);
    gl.Uniform3fv(at(U_camera), 1, m->camera);
    gl.Uniform2f(at(U_size), (float)w, (float)h);
    gl.Uniform1f(at(U_focal), m->scale * (float)h * 0.5f);
    gl.Uniform1i(at(U_flat_view), m->flat > 0);
    gl.Uniform1i(at(U_additive), d->additive);
    gl.Enable(GL_BLEND);
    gl.BlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    gl.DepthMask(0);
    gl.Disable(GL_CULL_FACE);
    gl.DrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, (GLsizei)d->n);
    gl.DeleteBuffers(1, &own);
    use(P_MESH);
    return 0;
}

// Draws the moment into the framebuffer in use. `mirrored` is the view in the mirror, which shows only what is in front of it.
static int draw_view(const Moment *m, const Lists *l, uint32_t w, uint32_t h, int mirrored) {
    float view[16], camera[3], forward[3], plane[4];
    memcpy(view, m->view, sizeof view);
    memcpy(camera, m->camera, sizeof camera);
    memcpy(forward, m->forward, sizeof forward);
    const float *mp = m->mirror_look, *mn = m->mirror_look + 3;
    memcpy(plane, mn, 12);
    plane[3] = -dot3(mn, mp);
    if (mirrored) {
        // The mirrored camera sees p where this one sees its mirror image: the view turned over after the camera.
        float far_ = 2 * (dot3(mn, camera) + plane[3]), turn = 2 * dot3(mn, forward);
        for (int k = 0; k < 3; k++) { camera[k] -= mn[k] * far_; forward[k] -= mn[k] * turn; }
        for (int r = 0; r < 4; r++) {
            float d = 2 * (m->view[r] * mn[0] + m->view[4 + r] * mn[1] + m->view[8 + r] * mn[2]);
            for (int k = 0; k < 3; k++) view[k * 4 + r] = m->view[k * 4 + r] - d * mn[k];
        }
    }
    gl.Viewport(0, 0, (GLsizei)w, (GLsizei)h);
    gl.DepthMask(1);
    float clear[4] = {0}, none[4] = {0}, deepest = 1;
    if (m->ground == 1) { memcpy(clear, m->ground_look, 12); clear[3] = 1; }
    gl.ClearBufferfv(GL_COLOR, 0, clear);
    gl.ClearBufferfv(GL_COLOR, 1, none);
    gl.ClearBufferfv(GL_DEPTH, 0, &deepest);
    gl.Disable(GL_DEPTH_TEST);
    gl.Disable(GL_BLEND);
    gl.Disable(GL_CULL_FACE);
    bind(T_ENV, GL_TEXTURE_2D, m->env_map ? m->env_map->map : card->plain);
    if (m->ground == 2 && m->env_map) {
        use(P_BEHIND);
        gl.UniformMatrix4fv(at(U_view), 1, 0, view);
        gl.Uniform1f(at(U_env_power), m->env.power);
        gl.Uniform1f(at(U_env_turn), m->env.turn);
        gl.Uniform1f(at(U_env_levels), (float)m->env_map->levels);
        gl.Uniform1f(at(U_blur), m->ground_look[0]);
        gl.BindVertexArray(card->empty);
        gl.DrawArrays(GL_TRIANGLES, 0, 3);
    }
    use(P_MESH);
    gl.Enable(GL_DEPTH_TEST);
    gl.DepthFunc(GL_LEQUAL);
    gl.Uniform1i(at(U_casting), 0);
    gl.UniformMatrix4fv(at(U_view), 1, 0, view);
    gl.Uniform3fv(at(U_camera), 1, camera);
    gl.Uniform3fv(at(U_forward), 1, forward);
    gl.Uniform1i(at(U_flat_view), m->flat > 0);
    gl.Uniform2f(at(U_size), (float)w, (float)h);
    gl.Uniform1i(at(U_env), m->env.kind);
    gl.Uniform1f(at(U_env_power), m->env.power);
    gl.Uniform1f(at(U_env_turn), m->env.turn);
    gl.Uniform1f(at(U_env_levels), m->env_map ? (float)m->env_map->levels : 1);
    gl.Uniform3fv(at(U_sky), 1, m->env.sky);
    gl.Uniform3fv(at(U_horizon), 1, m->env.sky + 3);
    gl.Uniform3fv(at(U_ground), 1, m->env.sky + 6);
    gl.Uniform1i(at(U_boxes), m->env.boxes);
    gl.Uniform4fv(at(U_box), 16, m->env.box);
    gl.Uniform3fv(at(U_ambient), 1, m->ambient);
    gl.Uniform3fv(at(U_above), 1, m->ambient + 3);
    gl.Uniform3fv(at(U_below), 1, m->ambient + 6);
    gl.Uniform1i(at(U_fog), (GLint)m->fog);
    gl.Uniform3fv(at(U_fog_color), 1, m->fog_look);
    gl.Uniform2f(at(U_fog_range), m->fog_look[3], m->fog_look[4]);
    gl.Uniform1i(at(U_lamps), (GLint)m->lamps);
    gl.Uniform4fv(at(U_lamp), 64, m->lamp);
    float rows[24] = {0}, looks[8] = {0}, sizes[4] = {0};
    for (int s = 0; s < m->shadows; s++) { memcpy(rows + s * 12, m->shadow[s].row, 48); memcpy(looks + s * 4, m->shadow[s].look, 16); memcpy(sizes + s * 2, m->shadow[s].size, 8); bind(T_SHADOW_A + s, GL_TEXTURE_2D, card->shadow[s]); }
    gl.Uniform4fv(at(U_light_row), 6, rows);
    gl.Uniform4fv(at(U_shadow_look), 2, looks);
    gl.Uniform2fv(at(U_shadow_size), 2, sizes);
    gl.Uniform1i(at(U_mirrored), mirrored);
    gl.Uniform4fv(at(U_mirror), 1, plane);
    gl.Uniform1f(at(U_mirror_levels), (float)card->mirror_levels);
    bind(T_MIRROR, GL_TEXTURE_2D, !mirrored && m->mirror && card->mirror ? card->mirror : card->plain);

    int bad = 0;
    for (uint32_t i = 0; i < m->mesh_count && !bad; i++) if (!m->meshes[i].blended && !(mirrored && m->meshes[i].look[12] > 0)) bad = draw_mesh(&m->meshes[i], m, l, mirrored);
    // See-through things from far to near, dots among them.
    float last = INFINITY;
    while (!bad) {
        float next = -INFINITY;
        for (uint32_t i = 0; i < m->mesh_count; i++) if (m->meshes[i].blended && m->meshes[i].away < last && m->meshes[i].away > next) next = m->meshes[i].away;
        for (uint32_t i = 0; i < m->dot_count; i++) if (m->dots[i].away < last && m->dots[i].away > next) next = m->dots[i].away;
        if (next == -INFINITY) break;
        for (uint32_t i = 0; i < m->mesh_count && !bad; i++) if (m->meshes[i].blended && m->meshes[i].away == next && !(mirrored && m->meshes[i].look[12] > 0)) bad = draw_mesh(&m->meshes[i], m, l, mirrored);
        if (!mirrored) for (uint32_t i = 0; i < m->dot_count && !bad; i++) if (m->dots[i].away == next) bad = draw_dots(&m->dots[i], m, w, h);
        last = next;
    }
    gl.Disable(GL_DEPTH_TEST);
    gl.Disable(GL_BLEND);
    gl.Disable(GL_CULL_FACE);
    gl.FrontFace(GL_CCW);
    gl.DepthMask(1);
    return bad;
}

static int draw_mirror(const Moment *m, const Lists *l, uint32_t w, uint32_t h) {
    int wanted = 0;
    for (uint32_t i = 0; i < m->mesh_count; i++) if (m->meshes[i].look[12] > 0) wanted = 1;
    if (!m->mirror || !wanted) return 0;
    w = (uint32_t)ceilf((float)w * m->mirror_look[6]);
    h = (uint32_t)ceilf((float)h * m->mirror_look[6]);
    if (card->mirror_w != w || card->mirror_h != h) {
        gl.DeleteTextures(1, &card->mirror);
        gl.DeleteRenderbuffers(1, &card->mirror_depth);
        card->mirror = new_map(GL_RGBA16F, w, h, GL_LINEAR);
        card->mirror_levels = glow_levels(w, h);
        level_room(w, h, card->mirror_levels);
        filter(GL_TEXTURE_2D, GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
        gl.GenRenderbuffers(1, &card->mirror_depth);
        gl.BindRenderbuffer(GL_RENDERBUFFER, card->mirror_depth);
        gl.RenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT32F, (GLsizei)w, (GLsizei)h);
        card->mirror_w = w;
        card->mirror_h = h;
    }
    bind(T_MIRROR, GL_TEXTURE_2D, card->plain);
    bind(T_SRC, GL_TEXTURE_2D, card->plain);
    gl.BindFramebuffer(GL_FRAMEBUFFER, card->any);
    gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, card->mirror, 0);
    gl.FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, card->mirror_depth);
    int bad = complete(w, h, 1) || draw_view(m, l, w, h, 1);
    gl.BindFramebuffer(GL_FRAMEBUFFER, card->any);
    gl.FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, 0);
    if (!bad) soften(card->mirror, w, h, card->mirror_levels);
    return bad;
}

// Blurs map[0] by the distance from the focus and gives the texture with the result.
static GLuint focus_blur(Target *t, const Moment *m) {
    float blur = m->blur * (float)t->h / 1080;
    if (m->flat > 0 || !(blur > 0) || !(m->focus > 0)) return t->map[0];
    uint32_t w = (t->w + 15) / 16, h = (t->h + 15) / 16;
    if (!t->small[0]) for (int i = 0; i < 2; i++) t->small[i] = new_map(GL_R32F, w, h, GL_NEAREST);
    if (!t->other) t->other = new_map(GL_RGBA16F, t->w, t->h, GL_LINEAR);
    const float focus[3] = {m->focus, blur, fminf(blur * 1.6f, 40)};
    use(P_TILE);
    bind(T_KEYS, GL_TEXTURE_2D, t->map[1]);
    bind(T_SRC, GL_TEXTURE_2D, card->plain);
    gl.Uniform3fv(at(U_focus), 1, focus);
    cover(t->small[0], 0, w, h);
    use(P_REACH);
    bind(T_SRC, GL_TEXTURE_2D, t->small[0]);
    gl.Uniform3fv(at(U_focus), 1, focus);
    cover(t->small[1], 0, w, h);
    use(P_FOCUS);
    bind(T_SRC, GL_TEXTURE_2D, t->map[0]);
    bind(T_TILES, GL_TEXTURE_2D, t->small[1]);
    gl.Uniform3fv(at(U_focus), 1, focus);
    cover(t->other, 0, t->w, t->h);
    return t->other;
}

// `bloom` is strength, radius and threshold. The glow ends up in t->glow[0].
static void make_glow(Target *t, GLuint from, const float *bloom) {
    if (!t->glows) {
        uint32_t w = t->w > 1 ? t->w / 2 : 1, h = t->h > 1 ? t->h / 2 : 1;
        t->glows = glow_levels(w, h);
        for (int i = 0; i < t->glows; i++) { t->glow[i] = new_map(GL_RGBA16F, w, h, GL_LINEAR); t->glow_w[i] = w; t->glow_h[i] = h; w = w > 1 ? w / 2 : 1; h = h > 1 ? h / 2 : 1; }
    }
    use(P_BRIGHT);
    bind(T_SRC, GL_TEXTURE_2D, from);
    gl.Uniform2f(at(U_texel), 1.0f / (float)t->w, 1.0f / (float)t->h);
    gl.Uniform1f(at(U_threshold), fmaxf(bloom[2], 0));
    cover(t->glow[0], 0, t->glow_w[0], t->glow_h[0]);
    use(P_DOWN);
    gl.Uniform1f(at(U_level), 0);
    for (int i = 1; i < t->glows; i++) {
        bind(T_SRC, GL_TEXTURE_2D, t->glow[i - 1]);
        gl.Uniform2f(at(U_texel), 1.0f / (float)t->glow_w[i - 1], 1.0f / (float)t->glow_h[i - 1]);
        cover(t->glow[i], 0, t->glow_w[i], t->glow_h[i]);
    }
    static const float share[] = {0.8f, 0.6f, 0.4f, 0.2f, 0.1f};
    use(P_UP);
    gl.Enable(GL_BLEND);
    gl.BlendFunc(GL_ONE, GL_ONE);
    for (int i = t->glows - 1; i > 0; i--) {
        bind(T_SRC, GL_TEXTURE_2D, t->glow[i]);
        gl.Uniform2f(at(U_texel), 1.0f / (float)t->glow_w[i], 1.0f / (float)t->glow_h[i]);
        gl.Uniform1f(at(U_weight), fmaxf(share[i - 1] + (1.2f - 2 * share[i - 1]) * bloom[1], 0));
        cover(t->glow[i - 1], 0, t->glow_w[i - 1], t->glow_h[i - 1]);
    }
    gl.Disable(GL_BLEND);
}

static int draw_moment(In *in, const Lists *l, Target *t, uint32_t moments, uint32_t which) {
    Moment *m = calloc(1, sizeof *m);
    if (!m) return made_fail("There is not enough memory for this 3D scene");
    int bad = read_moment(in, m, l);
    if (!bad && m->env.kind == 1 && !(m->env_map = studio_for(&m->env, &bad))) bad = 1;
    if (!bad && m->env.kind == 2 && (m->env.map >= l->textures || !(m->env_map = texture_for(key_at(l->texture_keys + m->env.map * 2), &bad)))) bad = made_fail("The panorama of a 3D scene is missing");
    if (!bad) {
        // Four numbers for each axis: OpenGL 3.3 has no lists of three.
        float *wide = calloc((size_t)m->bone_count * 16 + 16, 4);
        if (wide) for (size_t i = 0; i < (size_t)m->bone_count * 4; i++) memcpy(wide + i * 4, m->bones + i * 3, 12);
        gl.BindBuffer(GL_TEXTURE_BUFFER, card->bones);
        gl.BufferData(GL_TEXTURE_BUFFER, (GLsizeiptr)((size_t)m->bone_count * 64 + 64), wide, GL_STREAM_DRAW);
        bind(T_BONES, GL_TEXTURE_BUFFER, card->bone_map);
        gl.TexBuffer(GL_TEXTURE_BUFFER, GL_RGBA32F, card->bones);
        free(wide);
        // Textures come to the card now, because that uses programs and framebuffers of its own.
        for (uint32_t i = 0; i < l->textures && !bad; i++) if (!texture_for(key_at(l->texture_keys + i * 2), &bad) && !bad) bad = made_fail("A texture is missing");
        // The list may have moved while it grew.
        if (!bad && m->env.kind) m->env_map = m->env.kind == 1 ? studio_for(&m->env, &bad) : texture_for(key_at(l->texture_keys + m->env.map * 2), &bad);
        if (!bad) draw_shadows(m, l);
        if (!bad) bad = draw_mirror(m, l, t->w, t->h);
    }
    if (!bad) {
        static const GLenum both[] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT0 + 1};
        gl.BindFramebuffer(GL_FRAMEBUFFER, t->soft);
        gl.DrawBuffers(2, both);
        bad = draw_view(m, l, t->w, t->h, 0);
        gl.BindFramebuffer(GL_READ_FRAMEBUFFER, t->soft);
        gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, t->sharp);
        for (int i = 0; i < 2; i++) {
            gl.ReadBuffer(both[i]);
            // Buffer i of a list must be attachment i or none.
            const GLenum one[] = {i ? GL_NONE : both[0], i ? both[1] : GL_NONE};
            gl.DrawBuffers(2, one);
            gl.BlitFramebuffer(0, 0, (GLint)t->w, (GLint)t->h, 0, 0, (GLint)t->w, (GLint)t->h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        }
        gl.ReadBuffer(GL_COLOR_ATTACHMENT0);
    }
    if (!bad) {
        GLuint done = focus_blur(t, m);
        t->work = done == t->map[0] ? 0 : done;
        if (moments > 1) {
            if (!t->sum) t->sum = new_map(GL_RGBA16F, t->w, t->h, GL_LINEAR);
            use(P_ADD);
            bind(T_SRC, GL_TEXTURE_2D, done);
            gl.Uniform1f(at(U_weight), 1.0f / (float)moments);
            if (which) { gl.Enable(GL_BLEND); gl.BlendFunc(GL_ONE, GL_ONE); }
            cover(t->sum, 0, t->w, t->h);
            gl.Disable(GL_BLEND);
        }
    }
    free(m->meshes);
    free(m->dots);
    free(m);
    return bad;
}

// What has to be made first, as numbers: the place in the list of shapes, or that of a texture after all shapes. 2 when there is any.
static int missing(const Lists *l) {
    char words[4000];
    size_t n = 0;
    int bad = 0;
    for (uint32_t i = 0; i < l->shapes + l->textures && n < sizeof words - 16; i++) {
        uint64_t key = key_at(i < l->shapes ? l->shape_keys + i * 2 : l->texture_keys + (i - l->shapes) * 2);
        int here = 0;
        if (i < l->shapes) { for (size_t k = 0; k < card->shape_count && !here; k++) here = card->shapes[k].key == key; } else here = known_texture(key) != NULL;
        if (!here) { const ThreeThing *t = three_take(key); if (t) { here = 1; three_give(t); } }
        if (!here) n += (size_t)snprintf(words + n, 16, "%u ", i);
    }
    if (n) { made_fail("%s", words); return 2; }
    // Shapes too are brought to the card before anything points at them.
    for (uint32_t i = 0; i < l->shapes; i++) if (!shape_for(key_at(l->shape_keys + i * 2), &bad)) return bad ? 1 : 2;
    return 0;
}

static int draw(In *in, Canvas *to) {
    uint32_t w = to->w, h = to->h;
    uint32_t samples = (uint32_t)num(in);
    float exposure = num(in), tone = num(in), bloom[3];
    nums(in, bloom, 3);
    Lists l = {0};
    l.shapes = whole(in);
    l.shape_keys = take(in, (size_t)l.shapes * 2);
    l.textures = whole(in);
    l.texture_keys = take(in, (size_t)l.textures * 2);
    l.looks = whole(in);
    const uint32_t *looks = take(in, (size_t)l.looks * LOOK);
    l.sets = whole(in);
    if (in->bad || l.sets > in->n) return made_fail("The description of a 3D scene is damaged");
    int state = missing(&l);
    if (state) return state;
    l.look = malloc((size_t)l.looks * LOOK * 4 + 4);
    l.copies = calloc((size_t)l.sets + 1, sizeof *l.copies);
    if (!l.look || !l.copies) { free(l.look); free(l.copies); return made_fail("There is not enough memory for this 3D scene"); }
    memcpy(l.look, looks, (size_t)l.looks * LOOK * 4);
    // The copies lie in the message with their counts between them, and go to the card like that.
    const uint32_t *start = in->w + in->at;
    for (uint32_t i = 0; i < l.sets; i++) { l.copies[i].n = whole(in); l.copies[i].from = (size_t)(in->w + in->at - start) * 4; l.copies[i].at = (const float *)take(in, (size_t)l.copies[i].n * 15); }
    gl.BindVertexArray(0);
    gl.BindBuffer(GL_ARRAY_BUFFER, card->stream);
    if (l.sets) gl.BufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)(in->w + in->at - start) * 4), start, GL_STREAM_DRAW);

    GLint most = 1;
    gl.GetIntegerv(GL_MAX_SAMPLES, &most);
    if (samples > (uint32_t)most) samples = (uint32_t)most;
    Target *t = target_for(w, h, samples > 1 ? samples : 0);
    uint32_t moments = whole(in);
    int bad = !t || in->bad || !moments;
    if (t && bad) made_fail("The description of a 3D scene is damaged");
    for (uint32_t i = 0; i < moments && !bad; i++) bad = draw_moment(in, &l, t, moments, i);
    if (!bad) {
        GLuint done = moments > 1 ? t->sum : t->work ? t->work : t->map[0];
        if (bloom[0] > 0) make_glow(t, done, bloom);
        use(P_FINISH);
        bind(T_SRC, GL_TEXTURE_2D, done);
        bind(T_GLOW, GL_TEXTURE_2D, bloom[0] > 0 ? t->glow[0] : card->plain);
        gl.Uniform1f(at(U_glow_power), bloom[0]);
        gl.Uniform1f(at(U_exposure), exposure);
        gl.Uniform1i(at(U_tone), (GLint)tone);
        cover(t->out, 0, w, h);
        bad = gl_deliver(to, 0);
        GLenum error = gl.GetError();
        if (error) bad = made_fail("The graphics card could not draw this 3D scene (OpenGL error 0x%x)", error);
    }
    free(l.look);
    free(l.copies);
    if (!bad) forget_old();
    return bad;
}

typedef struct { In *in; Canvas *to; int bad; } Paint;
static void paint(void *at) {
    Paint *p = at;
    if ((p->bad = open_card())) return;
    card->now++;
    p->bad = draw(p->in, p->to);
}

int three_draw(const uint8_t *spec, size_t n, Canvas *to) {
    // Copied, because words must lie on whole addresses.
    uint32_t *words = malloc(n + 4);
    if (!words) return made_fail("There is not enough memory for this 3D scene");
    memcpy(words, spec, n);
    In in = {words, n / 4, 0, 0};
    uint32_t what = whole(&in);
    int bad = 0;
    if (what == 1) {
        const uint32_t *key = take(&in, 2);
        uint32_t kind = whole(&in);
        bad = in.bad ? made_fail("A 3D message is damaged") : three_keep(key_at(key), kind, in.w + in.at, in.n - in.at);
    } else if (what == 2) {
        // The length in bytes, then the words. The caller asks again with more room when they do not fit.
        const uint32_t *key = take(&in, 2);
        const ThreeThing *t = three_take(key_at(key));
        if (!t) bad = 2;
        else { memcpy(to->out, t->words, 4 + (n >= 16 && t->words[0] <= words[3] ? t->words[0] : 0)); three_give(t); }
    } else if (what == 4) {
        // The same for all that was kept under a key.
        const uint32_t *key = take(&in, 2);
        const ThreeThing *t = three_take(key_at(key));
        if (!t) bad = 2;
        else {
            uint32_t size = (uint32_t)(t->n * 4);
            memcpy(to->out, &size, 4);
            if (n >= 16 && size <= words[3]) memcpy(to->out + 4, t->words, size);
            three_give(t);
        }
    } else {
        Paint p = {&in, to, 1};
        gl_run(paint, &p);
        bad = p.bad;
    }
    free(words);
    return bad;
}
