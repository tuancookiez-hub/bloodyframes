// OpenGL 3.3 core for shaders and 3D: types, constants and functions, so that no system header is needed.
// Between gl_begin and gl_end (made.h), call them as `gl.Clear(GL_COLOR_BUFFER_BIT)`.
//
// gl_begin starts from the settings of a new context: nothing bound, no blending, dithering, depth test, culling or scissor, all
// channels written. The viewport is whatever it was. Objects stay until deleted and belong to the thread that made them,
// so remember them in _Thread_local variables. Contexts share nothing.
#ifndef BF_GL_H
#define BF_GL_H
#include "made.h"
#ifdef _WIN32
#define GL_CALL __stdcall
#else
#define GL_CALL
#endif

typedef unsigned int GLenum, GLuint, GLbitfield;
typedef int GLint, GLsizei;
typedef unsigned char GLboolean, GLubyte;
typedef float GLfloat;
typedef double GLdouble;
typedef char GLchar;
typedef ptrdiff_t GLsizeiptr, GLintptr;
typedef struct GLsyncObject *GLsync;
typedef uint64_t GLuint64;

#define GL_FUNCTIONS(X) \
    X(void, ActiveTexture, (GLenum unit)) \
    X(void, AttachShader, (GLuint program, GLuint shader)) \
    X(void, BindAttribLocation, (GLuint program, GLuint at, const GLchar *name)) \
    X(void, BindBuffer, (GLenum target, GLuint buffer)) \
    X(void, BindBufferBase, (GLenum target, GLuint at, GLuint buffer)) \
    X(void, BindBufferRange, (GLenum target, GLuint at, GLuint buffer, GLintptr offset, GLsizeiptr size)) \
    X(void, BindFragDataLocation, (GLuint program, GLuint color, const GLchar *name)) \
    X(void, BindFramebuffer, (GLenum target, GLuint framebuffer)) \
    X(void, BindRenderbuffer, (GLenum target, GLuint renderbuffer)) \
    X(void, BindSampler, (GLuint unit, GLuint sampler)) \
    X(void, BindTexture, (GLenum target, GLuint texture)) \
    X(void, BindVertexArray, (GLuint array)) \
    X(void, BlendColor, (GLfloat r, GLfloat g, GLfloat b, GLfloat a)) \
    X(void, BlendEquation, (GLenum mode)) \
    X(void, BlendEquationSeparate, (GLenum rgb, GLenum alpha)) \
    X(void, BlendFunc, (GLenum from, GLenum to)) \
    X(void, BlendFuncSeparate, (GLenum from_rgb, GLenum to_rgb, GLenum from_alpha, GLenum to_alpha)) \
    X(void, BlitFramebuffer, (GLint x0, GLint y0, GLint x1, GLint y1, GLint to_x0, GLint to_y0, GLint to_x1, GLint to_y1, GLbitfield mask, GLenum filter)) \
    X(void, BufferData, (GLenum target, GLsizeiptr size, const void *data, GLenum usage)) \
    X(void, BufferSubData, (GLenum target, GLintptr offset, GLsizeiptr size, const void *data)) \
    X(GLenum, CheckFramebufferStatus, (GLenum target)) \
    X(void, Clear, (GLbitfield mask)) \
    X(void, ClearBufferfv, (GLenum buffer, GLint at, const GLfloat *value)) \
    X(void, ClearColor, (GLfloat r, GLfloat g, GLfloat b, GLfloat a)) \
    X(void, ClearDepth, (GLdouble depth)) \
    X(void, ClearStencil, (GLint value)) \
    X(void, ColorMask, (GLboolean r, GLboolean g, GLboolean b, GLboolean a)) \
    X(void, CompileShader, (GLuint shader)) \
    X(void, CompressedTexImage2D, (GLenum target, GLint level, GLenum format, GLsizei w, GLsizei h, GLint border, GLsizei size, const void *data)) \
    X(GLuint, CreateProgram, (void)) \
    X(GLuint, CreateShader, (GLenum kind)) \
    X(void, CullFace, (GLenum side)) \
    X(void, DeleteBuffers, (GLsizei n, const GLuint *list)) \
    X(void, DeleteFramebuffers, (GLsizei n, const GLuint *list)) \
    X(void, DeleteProgram, (GLuint program)) \
    X(void, DeleteRenderbuffers, (GLsizei n, const GLuint *list)) \
    X(void, DeleteSamplers, (GLsizei n, const GLuint *list)) \
    X(void, DeleteShader, (GLuint shader)) \
    X(void, DeleteSync, (GLsync sync)) \
    X(void, DeleteTextures, (GLsizei n, const GLuint *list)) \
    X(void, DeleteVertexArrays, (GLsizei n, const GLuint *list)) \
    X(void, DepthFunc, (GLenum test)) \
    X(void, DepthMask, (GLboolean on)) \
    X(void, DepthRange, (GLdouble near_, GLdouble far_)) \
    X(void, DetachShader, (GLuint program, GLuint shader)) \
    X(void, Disable, (GLenum what)) \
    X(void, DisableVertexAttribArray, (GLuint at)) \
    X(void, DrawArrays, (GLenum mode, GLint first, GLsizei count)) \
    X(void, DrawArraysInstanced, (GLenum mode, GLint first, GLsizei count, GLsizei copies)) \
    X(void, DrawBuffer, (GLenum buffer)) \
    X(void, DrawBuffers, (GLsizei n, const GLenum *list)) \
    X(void, DrawElements, (GLenum mode, GLsizei count, GLenum type, const void *offset)) \
    X(void, DrawElementsBaseVertex, (GLenum mode, GLsizei count, GLenum type, const void *offset, GLint base)) \
    X(void, DrawElementsInstanced, (GLenum mode, GLsizei count, GLenum type, const void *offset, GLsizei copies)) \
    X(void, DrawElementsInstancedBaseVertex, (GLenum mode, GLsizei count, GLenum type, const void *offset, GLsizei copies, GLint base)) \
    X(void, Enable, (GLenum what)) \
    X(void, EnableVertexAttribArray, (GLuint at)) \
    X(GLsync, FenceSync, (GLenum condition, GLbitfield flags)) \
    X(void, Finish, (void)) \
    X(void, Flush, (void)) \
    X(void, FramebufferRenderbuffer, (GLenum target, GLenum attachment, GLenum kind, GLuint renderbuffer)) \
    X(void, FramebufferTexture2D, (GLenum target, GLenum attachment, GLenum kind, GLuint texture, GLint level)) \
    X(void, FramebufferTextureLayer, (GLenum target, GLenum attachment, GLuint texture, GLint level, GLint layer)) \
    X(void, FrontFace, (GLenum turn)) \
    X(void, GenBuffers, (GLsizei n, GLuint *list)) \
    X(void, GenFramebuffers, (GLsizei n, GLuint *list)) \
    X(void, GenRenderbuffers, (GLsizei n, GLuint *list)) \
    X(void, GenSamplers, (GLsizei n, GLuint *list)) \
    X(void, GenTextures, (GLsizei n, GLuint *list)) \
    X(void, GenVertexArrays, (GLsizei n, GLuint *list)) \
    X(void, GenerateMipmap, (GLenum target)) \
    X(void, GetActiveUniform, (GLuint program, GLuint at, GLsizei size, GLsizei *length, GLint *count, GLenum *type, GLchar *name)) \
    X(GLint, GetAttribLocation, (GLuint program, const GLchar *name)) \
    X(GLenum, GetError, (void)) \
    X(void, GetFloatv, (GLenum what, GLfloat *out)) \
    X(void, GetIntegerv, (GLenum what, GLint *out)) \
    X(void, GetProgramInfoLog, (GLuint program, GLsizei size, GLsizei *length, GLchar *out)) \
    X(void, GetProgramiv, (GLuint program, GLenum what, GLint *out)) \
    X(void, GetShaderInfoLog, (GLuint shader, GLsizei size, GLsizei *length, GLchar *out)) \
    X(void, GetShaderiv, (GLuint shader, GLenum what, GLint *out)) \
    X(const GLubyte *, GetString, (GLenum what)) \
    X(const GLubyte *, GetStringi, (GLenum what, GLuint at)) \
    X(GLuint, GetUniformBlockIndex, (GLuint program, const GLchar *name)) \
    X(GLint, GetUniformLocation, (GLuint program, const GLchar *name)) \
    X(void, GetUniformfv, (GLuint program, GLint at, GLfloat *out)) \
    X(void, Hint, (GLenum what, GLenum mode)) \
    X(void, LineWidth, (GLfloat width)) \
    X(void, LinkProgram, (GLuint program)) \
    X(void *, MapBufferRange, (GLenum target, GLintptr offset, GLsizeiptr size, GLbitfield access)) \
    X(void, PixelStorei, (GLenum what, GLint value)) \
    X(void, PolygonMode, (GLenum side, GLenum mode)) \
    X(void, PolygonOffset, (GLfloat factor, GLfloat units)) \
    X(void, ReadBuffer, (GLenum buffer)) \
    X(void, ReadPixels, (GLint x, GLint y, GLsizei w, GLsizei h, GLenum format, GLenum type, void *out)) \
    X(void, RenderbufferStorage, (GLenum target, GLenum format, GLsizei w, GLsizei h)) \
    X(void, RenderbufferStorageMultisample, (GLenum target, GLsizei samples, GLenum format, GLsizei w, GLsizei h)) \
    X(void, SamplerParameteri, (GLuint sampler, GLenum what, GLint value)) \
    X(void, Scissor, (GLint x, GLint y, GLsizei w, GLsizei h)) \
    X(void, ShaderSource, (GLuint shader, GLsizei n, const GLchar *const *texts, const GLint *lengths)) \
    X(void, StencilFunc, (GLenum test, GLint ref, GLuint mask)) \
    X(void, StencilMask, (GLuint mask)) \
    X(void, StencilOp, (GLenum fail, GLenum depth_fail, GLenum pass)) \
    X(void, TexBuffer, (GLenum target, GLenum format, GLuint buffer)) \
    X(void, TexImage2D, (GLenum target, GLint level, GLint inside, GLsizei w, GLsizei h, GLint border, GLenum format, GLenum type, const void *data)) \
    X(void, TexImage2DMultisample, (GLenum target, GLsizei samples, GLenum inside, GLsizei w, GLsizei h, GLboolean fixed)) \
    X(void, TexImage3D, (GLenum target, GLint level, GLint inside, GLsizei w, GLsizei h, GLsizei d, GLint border, GLenum format, GLenum type, const void *data)) \
    X(void, TexParameterf, (GLenum target, GLenum what, GLfloat value)) \
    X(void, TexParameterfv, (GLenum target, GLenum what, const GLfloat *value)) \
    X(void, TexParameteri, (GLenum target, GLenum what, GLint value)) \
    X(void, TexSubImage2D, (GLenum target, GLint level, GLint x, GLint y, GLsizei w, GLsizei h, GLenum format, GLenum type, const void *data)) \
    X(void, Uniform1f, (GLint at, GLfloat x)) \
    X(void, Uniform1fv, (GLint at, GLsizei n, const GLfloat *v)) \
    X(void, Uniform1i, (GLint at, GLint x)) \
    X(void, Uniform1iv, (GLint at, GLsizei n, const GLint *v)) \
    X(void, Uniform1uiv, (GLint at, GLsizei n, const GLuint *v)) \
    X(void, Uniform2f, (GLint at, GLfloat x, GLfloat y)) \
    X(void, Uniform2fv, (GLint at, GLsizei n, const GLfloat *v)) \
    X(void, Uniform2iv, (GLint at, GLsizei n, const GLint *v)) \
    X(void, Uniform2uiv, (GLint at, GLsizei n, const GLuint *v)) \
    X(void, Uniform3f, (GLint at, GLfloat x, GLfloat y, GLfloat z)) \
    X(void, Uniform3fv, (GLint at, GLsizei n, const GLfloat *v)) \
    X(void, Uniform3iv, (GLint at, GLsizei n, const GLint *v)) \
    X(void, Uniform3uiv, (GLint at, GLsizei n, const GLuint *v)) \
    X(void, Uniform4f, (GLint at, GLfloat x, GLfloat y, GLfloat z, GLfloat w)) \
    X(void, Uniform4fv, (GLint at, GLsizei n, const GLfloat *v)) \
    X(void, Uniform4iv, (GLint at, GLsizei n, const GLint *v)) \
    X(void, Uniform4uiv, (GLint at, GLsizei n, const GLuint *v)) \
    X(void, UniformBlockBinding, (GLuint program, GLuint block, GLuint at)) \
    X(void, UniformMatrix2fv, (GLint at, GLsizei n, GLboolean flip, const GLfloat *v)) \
    X(void, UniformMatrix3fv, (GLint at, GLsizei n, GLboolean flip, const GLfloat *v)) \
    X(void, UniformMatrix4fv, (GLint at, GLsizei n, GLboolean flip, const GLfloat *v)) \
    X(GLboolean, UnmapBuffer, (GLenum target)) \
    X(void, UseProgram, (GLuint program)) \
    X(void, VertexAttrib4f, (GLuint at, GLfloat x, GLfloat y, GLfloat z, GLfloat w)) \
    X(void, VertexAttribDivisor, (GLuint at, GLuint every)) \
    X(void, VertexAttribIPointer, (GLuint at, GLint size, GLenum type, GLsizei stride, const void *offset)) \
    X(void, VertexAttribPointer, (GLuint at, GLint size, GLenum type, GLboolean unit, GLsizei stride, const void *offset)) \
    X(void, Viewport, (GLint x, GLint y, GLsizei w, GLsizei h))

typedef struct {
#define X(result, name, args) result (GL_CALL *name) args;
    GL_FUNCTIONS(X)
#undef X
} Gl;
extern Gl gl;

// A program from the two sources, or 0 with the driver's words in `log`. Program and shaders are made for this thread.
GLuint gl_program(const char *vertex, const char *fragment, char *log, size_t n);

enum {
    GL_FALSE = 0, GL_TRUE = 1, GL_NONE = 0, GL_NO_ERROR = 0, GL_ZERO = 0, GL_ONE = 1,
    GL_POINTS = 0, GL_LINES = 1, GL_LINE_LOOP = 2, GL_LINE_STRIP = 3, GL_TRIANGLES = 4, GL_TRIANGLE_STRIP = 5, GL_TRIANGLE_FAN = 6,
    GL_NEVER = 0x200, GL_LESS, GL_EQUAL, GL_LEQUAL, GL_GREATER, GL_NOTEQUAL, GL_GEQUAL, GL_ALWAYS,
    GL_SRC_COLOR = 0x300, GL_ONE_MINUS_SRC_COLOR, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_DST_ALPHA, GL_ONE_MINUS_DST_ALPHA, GL_DST_COLOR, GL_ONE_MINUS_DST_COLOR,
    GL_FRONT = 0x404, GL_BACK = 0x405, GL_FRONT_AND_BACK = 0x408, GL_CW = 0x900, GL_CCW = 0x901,
    GL_CULL_FACE = 0xB44, GL_DITHER = 0xBD0, GL_DEPTH_TEST = 0xB71, GL_STENCIL_TEST = 0xB90, GL_BLEND = 0xBE2, GL_SCISSOR_TEST = 0xC11,
    GL_POLYGON_OFFSET_FILL = 0x8037, GL_MULTISAMPLE = 0x809D, GL_SAMPLE_ALPHA_TO_COVERAGE = 0x809E, GL_PROGRAM_POINT_SIZE = 0x8642,
    GL_TEXTURE_CUBE_MAP_SEAMLESS = 0x884F, GL_FRAMEBUFFER_SRGB = 0x8DB9, GL_PRIMITIVE_RESTART = 0x8F9D,
    GL_UNPACK_ROW_LENGTH = 0xCF2, GL_UNPACK_SKIP_ROWS, GL_UNPACK_SKIP_PIXELS, GL_UNPACK_ALIGNMENT, GL_PACK_ROW_LENGTH = 0xD02, GL_PACK_ALIGNMENT = 0xD05,
    GL_MAX_TEXTURE_SIZE = 0xD33, GL_MAX_SAMPLES = 0x8D57, GL_MAX_RENDERBUFFER_SIZE = 0x84E8, GL_MAX_TEXTURE_MAX_ANISOTROPY = 0x84FF,
    GL_BYTE = 0x1400, GL_UNSIGNED_BYTE, GL_SHORT, GL_UNSIGNED_SHORT, GL_INT, GL_UNSIGNED_INT, GL_FLOAT, GL_HALF_FLOAT = 0x140B,
    GL_POINT = 0x1B00, GL_LINE, GL_FILL, GL_KEEP = 0x1E00, GL_REPLACE = 0x1E01,
    GL_VENDOR = 0x1F00, GL_RENDERER, GL_VERSION, GL_MAJOR_VERSION = 0x821B, GL_MINOR_VERSION,
    GL_FUNC_ADD = 0x8006, GL_MIN = 0x8007, GL_MAX = 0x8008, GL_FUNC_SUBTRACT = 0x800A, GL_FUNC_REVERSE_SUBTRACT = 0x800B,
    GL_DEPTH_BUFFER_BIT = 0x100, GL_STENCIL_BUFFER_BIT = 0x400, GL_COLOR_BUFFER_BIT = 0x4000,
    GL_COLOR = 0x1800, GL_DEPTH, GL_STENCIL,
    GL_DEPTH_COMPONENT = 0x1902, GL_RED = 0x1903, GL_RGB = 0x1907, GL_RGBA = 0x1908, GL_BGRA = 0x80E1, GL_RG = 0x8227, GL_DEPTH_STENCIL = 0x84F9,
    GL_RGB8 = 0x8051, GL_RGBA8 = 0x8058, GL_R8 = 0x8229, GL_RG8 = 0x822B, GL_R16F = 0x822D, GL_R32F, GL_RG16F, GL_RG32F,
    GL_RGBA32F = 0x8814, GL_RGB32F, GL_RGBA16F = 0x881A, GL_RGB16F, GL_R11F_G11F_B10F = 0x8C3A, GL_SRGB8 = 0x8C41, GL_SRGB8_ALPHA8 = 0x8C43,
    GL_DEPTH_COMPONENT16 = 0x81A5, GL_DEPTH_COMPONENT24, GL_DEPTH_COMPONENT32F = 0x8CAC, GL_DEPTH24_STENCIL8 = 0x88F0, GL_DEPTH32F_STENCIL8 = 0x8CAD,
    GL_TEXTURE_2D = 0xDE1, GL_TEXTURE_3D = 0x806F, GL_TEXTURE_2D_ARRAY = 0x8C1A, GL_TEXTURE_BUFFER = 0x8C2A, GL_TEXTURE_2D_MULTISAMPLE = 0x9100,
    GL_TEXTURE_CUBE_MAP = 0x8513, GL_TEXTURE_CUBE_MAP_POSITIVE_X = 0x8515, GL_TEXTURE0 = 0x84C0,
    GL_NEAREST = 0x2600, GL_LINEAR, GL_NEAREST_MIPMAP_NEAREST = 0x2700, GL_LINEAR_MIPMAP_NEAREST, GL_NEAREST_MIPMAP_LINEAR, GL_LINEAR_MIPMAP_LINEAR,
    GL_TEXTURE_MAG_FILTER = 0x2800, GL_TEXTURE_MIN_FILTER, GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R = 0x8072,
    GL_TEXTURE_BORDER_COLOR = 0x1004, GL_TEXTURE_BASE_LEVEL = 0x813C, GL_TEXTURE_MAX_LEVEL, GL_TEXTURE_MAX_ANISOTROPY = 0x84FE,
    GL_TEXTURE_COMPARE_MODE = 0x884C, GL_TEXTURE_COMPARE_FUNC, GL_COMPARE_REF_TO_TEXTURE = 0x884E,
    GL_REPEAT = 0x2901, GL_CLAMP_TO_BORDER = 0x812D, GL_CLAMP_TO_EDGE = 0x812F, GL_MIRRORED_REPEAT = 0x8370,
    GL_ARRAY_BUFFER = 0x8892, GL_ELEMENT_ARRAY_BUFFER, GL_PIXEL_PACK_BUFFER = 0x88EB, GL_PIXEL_UNPACK_BUFFER, GL_UNIFORM_BUFFER = 0x8A11,
    GL_STREAM_DRAW = 0x88E0, GL_STREAM_READ, GL_STATIC_DRAW = 0x88E4, GL_DYNAMIC_DRAW = 0x88E8, GL_MAP_READ_BIT = 1, GL_MAP_WRITE_BIT = 2,
    GL_FRAGMENT_SHADER = 0x8B30, GL_VERTEX_SHADER = 0x8B31, GL_COMPILE_STATUS = 0x8B81, GL_LINK_STATUS, GL_INFO_LOG_LENGTH = 0x8B84,
    GL_ACTIVE_UNIFORMS = 0x8B86, GL_ACTIVE_UNIFORM_MAX_LENGTH = 0x8B87,
    GL_FLOAT_VEC2 = 0x8B50, GL_FLOAT_VEC3, GL_FLOAT_VEC4, GL_INT_VEC2, GL_INT_VEC3, GL_INT_VEC4, GL_BOOL, GL_BOOL_VEC2, GL_BOOL_VEC3, GL_BOOL_VEC4,
    GL_FLOAT_MAT2, GL_FLOAT_MAT3, GL_FLOAT_MAT4, GL_SAMPLER_2D = 0x8B5E, GL_UNSIGNED_INT_VEC2 = 0x8DC6, GL_UNSIGNED_INT_VEC3, GL_UNSIGNED_INT_VEC4,
    GL_READ_FRAMEBUFFER = 0x8CA8, GL_DRAW_FRAMEBUFFER = 0x8CA9, GL_FRAMEBUFFER = 0x8D40, GL_RENDERBUFFER = 0x8D41, GL_FRAMEBUFFER_COMPLETE = 0x8CD5,
    GL_COLOR_ATTACHMENT0 = 0x8CE0, GL_DEPTH_ATTACHMENT = 0x8D00, GL_STENCIL_ATTACHMENT = 0x8D20, GL_DEPTH_STENCIL_ATTACHMENT = 0x821A,
};
#endif
