// What the C of a shader stands on: numbers for eight pixels at once, the functions of GLSL 3.30, and the reading of pictures.
// soft_code.blood writes the shader itself behind this, and both are compiled together. So it includes nothing, and is short.
//
// The eight pixels are two rows of four, the lower row first. Where GLSL leaves an answer open (a root of -1, a division by 0, how
// an angle is cut off), the answer is the one that graphics cards give, so that a picture is the same both ways.
//
// soft_run.c, which calls the result, needs only the first part.
#ifndef BF_SOFT_KIT_H
#define BF_SOFT_KIT_H

typedef unsigned uint;
#ifndef SOFT_TYPES_ONLY   // it has the same one from shade_job.h
typedef union { float f; int i; uint u; } Cell;
#endif
// A value from outside: its name and OpenGL's number for its type, how many there are and whether it is a list. Number `part` of
// value `k` is in cell at + part * step + k.
typedef struct { const char *name; int type, count, list, at, step; } SoftSlot;
// A picture, the first row first, and its smaller levels behind it: level `l` is w[l] times h[l] and begins at start[l].
enum { SOFT_LEVELS = 17 };
typedef struct { const uint *pixels; int levels, nearest, repeat, w[SOFT_LEVELS], h[SOFT_LEVELS], start[SOFT_LEVELS]; } Tex;
// What the library of a shader exports as `bf_shader`. `first` fills in the values that the shader itself gives, `once` what is
// the same for the whole picture, and `rows` draws rows y and y + 1, counted from below. When `stop` is set, loops end.
typedef struct {
    int cells;
    const SoftSlot *slots;
    void (*first)(Cell *);
    void (*once)(Cell *, const Tex *, const volatile int *stop);
    void (*rows)(const Cell *, const Tex *, const volatile int *stop, unsigned char *out, int w, int h, int y);
} SoftShader;

#ifndef SOFT_TYPES_ONLY

typedef float F __attribute__((ext_vector_type(8)));
typedef int I __attribute__((ext_vector_type(8)));
typedef uint U __attribute__((ext_vector_type(8)));
typedef double D __attribute__((ext_vector_type(8)));
typedef I M;   // which pixels are meant: -1 or 0. A bool for each of them is the same thing, a single one is 1 or 0
#define ALL ((I)(-1))
#define NONE ((I)(0))
#define INF_ __builtin_inff()
#define NAN_ __builtin_nanf("")
#define FN static inline __attribute__((overloadable))
#ifdef __AVX2__
typedef float V8 __attribute__((vector_size(32)));
typedef int W8 __attribute__((vector_size(32)));
#endif
#ifdef _WIN32
#define CALL __vectorcall
#define EXPORT __declspec(dllexport)
#else
#define CALL
#define EXPORT __attribute__((visibility("default")))
#endif

#if defined(_WIN32) && defined(__x86_64__)
// What Clang expects to find in every program. A library without the C runtime links several times faster.
int _fltused = 0;
void *memset(void *to, int c, unsigned long long n) { void *p = to; __asm__ volatile("rep stosb" : "+D"(p), "+c"(n) : "a"(c) : "memory"); return to; }
void *memcpy(void *to, const void *from, unsigned long long n) { void *p = to; __asm__ volatile("rep movsb" : "+D"(p), "+S"(from), "+c"(n) :: "memory"); return to; }
// Touches every page of a large stack frame, whose size is in rax.
__attribute__((naked)) void __chkstk(void) {
    __asm__("pushq %rcx\n pushq %rax\n leaq 24(%rsp), %rcx\n 1: cmpq $4096, %rax\n jb 2f\n subq $4096, %rcx\n orq $0, (%rcx)\n subq $4096, %rax\n jmp 1b\n 2: subq %rax, %rcx\n orq $0, (%rcx)\n popq %rax\n popq %rcx\n ret");
}
#endif

// Clang gains and loses such functions from version to version, so each has another way beside it.
FN int any_(M m) {
#if defined(__AVX2__) && __has_builtin(__builtin_ia32_movmskps256)
    return __builtin_ia32_movmskps256((V8)m);
#else
    return __builtin_reduce_or(m);
#endif
}
FN F sel_(M m, F a, F b) { return m ? a : b; }
FN I sel_(M m, I a, I b) { return m ? a : b; }
FN U sel_(M m, U a, U b) { return m ? a : b; }
FN F flag_(M m) { return (F)(m & 0x3f800000); }

// A function for one number, from the one for eight.
#define ONE(name) FN float name(float x) { return name((F)(x))[0]; }
#define TWO(name) FN float name(float x, float y) { return name((F)(x), (F)(y))[0]; }

FN float fma_(float a, float b, float c) { return __builtin_fmaf(a, b, c); }
FN F fma_(F a, F b, F c) {
#if __has_builtin(__builtin_elementwise_fma)
    return __builtin_elementwise_fma(a, b, c);
#else
    F r;
    for (int k = 0; k < 8; k++) r[k] = __builtin_fmaf(a[k], b[k], c[k]);
    return r;
#endif
}
FN F sqrt_(F x) {
#if __has_builtin(__builtin_elementwise_sqrt)
    return __builtin_elementwise_sqrt(x);
#else
    F r;
    for (int k = 0; k < 8; k++) r[k] = __builtin_sqrtf(x[k]);
    return r;
#endif
}
ONE(sqrt_)
FN F inversesqrt_(F x) { return 1.0f / sqrt_(x); }
ONE(inversesqrt_)

#define ROUNDING(name, how) FN F name(F x) { return how(x); } FN float name(float x) { return how(x); }
ROUNDING(floor_, __builtin_elementwise_floor)
ROUNDING(ceil_, __builtin_elementwise_ceil)
ROUNDING(trunc_, __builtin_elementwise_trunc)
ROUNDING(round_, __builtin_elementwise_roundeven)
ROUNDING(abs_, __builtin_elementwise_abs)
FN I abs_(I x) { return x < 0 ? -x : x; }
FN int abs_(int x) { return x < 0 ? -x : x; }
FN F fract_(F x) { return x - floor_(x); }
ONE(fract_)
FN F sign_(F x) { return flag_(x > 0.0f) - flag_(x < 0.0f); }
ONE(sign_)
FN I sign_(I x) { return (x < 0) - (x > 0); }
FN int sign_(int x) { return (x > 0) - (x < 0); }

// The smaller and the larger one. Of a number and something that is none, it is the number. Those with a `c` rely on b being one.
#define ORDERED(T) FN T minc_(T a, T b) { return a < b ? a : b; } FN T maxc_(T a, T b) { return a > b ? a : b; }
ORDERED(F) ORDERED(I) ORDERED(U) ORDERED(float) ORDERED(int) ORDERED(uint)
FN F min_(F a, F b) { return b == b ? minc_(a, b) : a; }
FN F max_(F a, F b) { return b == b ? maxc_(a, b) : a; }
TWO(min_) TWO(max_)

// Bits
FN I ibits_(F x) { return (I)x; }
FN U ubits_(F x) { return (U)x; }
FN F fbits_(I x) { return (F)x; }
FN F fbits_(U x) { return (F)x; }
FN int ibits_(float x) { return ((Cell){.f = x}).i; }
FN uint ubits_(float x) { return ((Cell){.f = x}).u; }
FN float fbits_(int x) { return ((Cell){.i = x}).f; }
FN float fbits_(uint x) { return ((Cell){.u = x}).f; }
FN F with_sign_(F x, F of) { return (F)((I)x | ((I)of & (I)(-0x7fffffff - 1))); }

// Kinds of numbers. What is too large becomes the largest there is, and what is no number becomes 0.
FN F float_(I x) { return __builtin_convertvector(x, F); }
FN F float_(U x) { return __builtin_convertvector(x, F); }
FN I cut_(F x) {
#if defined(__AVX2__) && __has_builtin(__builtin_ia32_cvttps2dq256)
    return (I)__builtin_ia32_cvttps2dq256((V8)x);
#else
    return __builtin_convertvector(x, I);
#endif
}
FN I int_(F x) { return sel_(x >= 2147483648.0f, (I)(0x7fffffff), cut_(x)) & (x == x); }
FN U uint_(F x) {
    x = maxc_(x, (F)(0.0f));
    I far = x >= 2147483648.0f;
    U u = (U)cut_(x - (F)(far & 0x4f000000));
    return (u ^ ((U)far & 0x80000000u)) | (U)(x >= 4294967296.0f);
}
FN int int_(float x) { return int_((F)(x))[0]; }
FN uint uint_(float x) { return uint_((F)(x))[0]; }

// Whole numbers. Nothing stops at a division by 0. The rest is found as if there were no numbers below 0, as cards do it.
FN int div_(int a, int b) { return b ? (int)((long long)a / b) : -1; }
FN uint div_(uint a, uint b) { return b ? a / b : ~0u; }
FN uint rem_(uint a, uint b) { return b ? a % b : ~0u; }
FN int rem_(int a, int b) { return (int)rem_((uint)a, (uint)b); }
FN I div_(I a, I b) {
    I none = b == 0;
    return __builtin_convertvector(__builtin_convertvector(a, D) / __builtin_convertvector(b - none, D), I) | none;
}
FN U div_(U a, U b) {
    U none = (U)(b == 0u);
    return __builtin_convertvector(__builtin_convertvector(a, D) / __builtin_convertvector(b - none, D), U) | none;
}
FN U rem_(U a, U b) { return (a - div_(a, b) * b) | (U)(b == 0u); }
FN I rem_(I a, I b) { return (I)rem_((U)a, (U)b); }

// Lists. A place outside of one means its first or its last thing.
FN int at_(int i, int n) { return i < 0 ? 0 : i < n ? i : n - 1; }
FN I at_(I i, int n) { return minc_(maxc_(i, (I)(0)), (I)(n - 1)); }
FN I gather_(const int *list, I at) {
#if defined(__AVX2__) && __has_builtin(__builtin_ia32_gatherd_d256)
    return (I)__builtin_ia32_gatherd_d256((W8)NONE, list, (W8)at, (W8)ALL, 4);
#else
    I r;
    for (int k = 0; k < 8; k++) r[k] = list[at[k]];
    return r;
#endif
}
#define LISTS(T, W) \
    FN W get_(const T *list, I at) { return (W)gather_((const int *)list, at); } \
    FN W get_(const W *list, I at) { return (W)gather_((const int *)list, at * 8 + (I){0, 1, 2, 3, 4, 5, 6, 7}); } \
    FN void put_(W *list, I at, M m, W x) { for (int k = 0; k < 8; k++) if (m[k]) ((T *)list)[at[k] * 8 + k] = x[k]; }
LISTS(float, F) LISTS(int, I) LISTS(uint, U)

// Powers. The card takes them apart in the same way, so pow(-1, 4) is no number.
FN F exp2_(F x) {
    // What is no number stays none.
    x = 129.0f < x ? (F)(129.0f) : x;
    x = -150.0f > x ? (F)(-150.0f) : x;
    F n = round_(x), f = x - n;
    F r = fma_(fma_(fma_(fma_(fma_(fma_((F)(0.00015345812f), f, 0.0013399931f), f, 0.009618489f), f, 0.055503286f), f, 0.24022646f), f, 0.6931472f), f, 1.0f);
    // In two steps, because 2^128 is not a float.
    I i = cut_(n), half = i >> 1;
    return r * (F)((half + 127) << 23) * (F)((i - half + 127) << 23);
}
FN F log2_(F x) {
    // x is 2^e times something from sqrt(1/2) to sqrt(2).
    I b = (I)x - 0x3f3504f3, e = b >> 23;
    F f = (F)((b & 0x7fffff) + 0x3f3504f3) - 1.0f;
    F p = fma_(fma_(fma_(fma_(fma_(fma_(fma_(fma_((F)(0.12583706f), f, -0.20726976f), f, 0.2157156f), f, -0.23894481f), f, 0.28791624f), f, -0.36070368f), f, 0.48091063f), f, -0.72134733f), f, 1.442695f);
    F r = fma_(f, p, float_(e));
    r = x > 0.0f ? r : sel_(x == 0.0f, (F)(-INF_), (F)(NAN_));
    return x == INF_ ? x : r;
}
ONE(exp2_) ONE(log2_)
FN F exp_(F x) { return exp2_(x * 1.442695f); }
FN F log_(F x) { return log2_(x) * 0.6931472f; }
FN F pow_(F x, F y) { return exp2_(y * log2_(x)); }
ONE(exp_) ONE(log_) TWO(pow_)

// Angles. The product with 1 / 2pi is cut off towards 0, as cards do it: only then do patterns made with fract(sin(x) * 43758.5)
// come out the same. This gives the part of a turn, from -0.5 to 0.5.
FN F turn_(F x) {
    F t = x * 0.15915494f, rest = fma_(x, (F)(0.15915494f), -t);
    t = (F)((I)t + (rest * t < 0.0f));
    return t - round_(t);
}
// The sine of up to a quarter of a turn.
FN F wave_(F p) {
    F q = p * p;
    return p * fma_(fma_(fma_(fma_((F)(39.71092f), q, -76.57499f), q, 81.602234f), q, -41.34168f), q, 6.2831855f);
}
// Never beyond 1, or pow(0.5 + 0.5 * sin(x), 3.3) has holes. What is no number stays none.
FN F sin_of_(F p) { F a = abs_(p), r = wave_(minc_(a, 0.5f - a)); return with_sign_(1.0f < r ? (F)(1.0f) : r, p); }
FN F cos_of_(F p) { F r = wave_(0.25f - abs_(p)); r = 1.0f < r ? (F)(1.0f) : r; return -1.0f > r ? (F)(-1.0f) : r; }
FN F sin_(F x) { return sin_of_(turn_(x)); }
FN F cos_(F x) { return cos_of_(turn_(x)); }
FN F tan_(F x) { F p = turn_(x); return sin_of_(p) * (1.0f / cos_of_(p)); }
ONE(sin_) ONE(cos_) ONE(tan_)
// The angle whose tangent is t, from 0 to 1.
FN F angle_(F t) {
    F q = t * t;
    return t * fma_(fma_(fma_(fma_(fma_(fma_(fma_(fma_((F)(0.0028498897f), q, -0.01606863f), q, 0.04269152f), q, -0.07504295f), q, 0.10640934f), q, -0.14203644f), q, 0.1999262f), q, -0.33333072f), q, 1.0f);
}
FN F atan_(F x) {
    F a = abs_(x);
    I far = a > 1.0f;
    F r = angle_(far ? 1.0f / a : a);
    return with_sign_(far ? 1.5707964f - r : r, x);
}
FN F atan2_(F y, F x) {
    F a = abs_(y), b = abs_(x);
    I steep = a > b;
    F long_ = steep ? a : b, r = angle_((steep ? b : a) * (1.0f / long_));
    r = long_ == 0.0f ? (F)(0.0f) : r;
    r = steep ? 1.5707964f - r : r;
    return with_sign_(x < 0.0f ? 3.1415927f - r : r, y);
}
FN F asin_(F x) {
    F a = abs_(x);
    I far = a > 0.5f;
    F z = far ? 0.5f - 0.5f * a : a * a, s = far ? sqrt_(z) : a;
    F r = fma_(s * z, fma_(fma_(fma_(fma_((F)(0.04221857f), z, 0.0241476f), z, 0.0454771f), z, 0.074952416f), z, 0.16666754f), s);
    return with_sign_(far ? 1.5707964f - 2.0f * r : r, x);
}
// Not very exact, but what drivers do.
FN F acos_(F x) {
    F a = abs_(x), r = fma_(fma_(fma_((F)(-0.0187293f), a, 0.0742610f), a, -0.2121144f), a, 1.5707288f) * sqrt_(1.0f - a);
    return x < 0.0f ? 3.1415927f - r : r;
}
ONE(atan_) TWO(atan2_) ONE(asin_) ONE(acos_)
FN F sinh_(F x) { F e = exp_(x); return 0.5f * e - 0.5f / e; }
FN F cosh_(F x) { F e = exp_(x); return 0.5f * e + 0.5f / e; }
FN F tanh_(F x) { return with_sign_(1.0f - 2.0f / (exp2_(abs_(x) * 2.88539f) + 1.0f), x); }
FN F asinh_(F x) { F a = abs_(x); return with_sign_(log_(a + sqrt_(a * a + 1.0f)), x); }
FN F acosh_(F x) { return log_(x + sqrt_(x * x - 1.0f)); }
FN F atanh_(F x) { return 0.5f * log_((1.0f + x) / (1.0f - x)); }
ONE(sinh_) ONE(cosh_) ONE(tanh_) ONE(asinh_) ONE(acosh_) ONE(atanh_)

FN F mod_(F x, F y) { return fma_(-floor_(x * (1.0f / y)), y, x); }
FN F step_(F edge, F x) { return flag_(x >= edge); }
FN F smoothstep_(F a, F b, F x) {
    F t = minc_(maxc_((x - a) * (1.0f / (b - a)), (F)(0.0f)), (F)(1.0f));
    return t * t * (3.0f - 2.0f * t);
}
TWO(mod_) TWO(step_)
FN float smoothstep_(float a, float b, float x) { return smoothstep_((F)(a), (F)(b), (F)(x))[0]; }

// How much something changes from a pixel to its neighbour in the same block of 2x2.
FN F dFdx_(F x) { return __builtin_shufflevector(x, x, 1, 1, 3, 3, 5, 5, 7, 7) - __builtin_shufflevector(x, x, 0, 0, 2, 2, 4, 4, 6, 6); }
FN F dFdy_(F x) { return __builtin_shufflevector(x, x, 4, 5, 6, 7, 4, 5, 6, 7) - __builtin_shufflevector(x, x, 0, 1, 2, 3, 0, 1, 2, 3); }
FN F fwidth_(F x) { return abs_(dFdx_(x)) + abs_(dFdy_(x)); }

// Pictures. Reading between texels counts in steps of 1/256, as cards do.
#define LARGE static __attribute__((noinline))
// From a place along a picture, `n` texels long, to the two texels around it, and how far it is on the way to the second.
FN void around_(const Tex *t, F x, I n, I *a, I *b, U *part) {
    x = t->repeat ? fract_(x) : minc_(x, (F)(1.0f));
    I i = cut_(floor_(maxc_(x, (F)(0.0f)) * float_(n) * 256.0f - 127.5f));
    *part = (U)(i & 255);
    i >>= 8;
    *a = i < 0 ? (t->repeat ? n - 1 : 0) : i;
    *b = i + 1 < n ? i + 1 : t->repeat ? (I)(0) : n - 1;
}
// The texel at a place along a picture. Cards cut the place off behind 21 bits.
FN I at_place_(const Tex *t, F x, int n) {
    x = floor_(maxc_(t->repeat ? fract_(x) : minc_(x, (F)(1.0f)), (F)(0.0f)) * 2097152.0f) * 4.7683716e-7f;
    F i = floor_(x * (float)n);
    i -= flag_(fma_(x, (F)((float)n), -i) < 0.0f);   // the product was rounded up
    return minc_(cut_(i), (I)(n - 1));
}
// Reads level l, the colours from 0 to 65280.
LARGE void level_(const Tex *t, F x, F y, I l, F *out) {
    I w = t->w[0], h = t->h[0], start = 0, x0, x1, y0, y1;
    U fx, fy, low = 0xff00ffu;
    if (t->levels > 1) { w = gather_(t->w, l); h = gather_(t->h, l); start = gather_(t->start, l); }
    around_(t, x, w, &x0, &x1, &fx);
    around_(t, y, h, &y0, &y1, &fy);
    y0 = y0 * w + start; y1 = y1 * w + start;
    U a = get_(t->pixels, y0 + x0), b = get_(t->pixels, y0 + x1), c = get_(t->pixels, y1 + x0), d = get_(t->pixels, y1 + x1);
    F down = float_(fy) * 0.00390625f;
    for (int odd = 0; odd < 2; odd++) {
        // Two colours at once, 16 bits each.
        U a2 = a >> (uint)odd * 8 & low, b2 = b >> (uint)odd * 8 & low, c2 = c >> (uint)odd * 8 & low, d2 = d >> (uint)odd * 8 & low;
        U upper = (a2 << 8) + (b2 - a2) * fx, lower = (c2 << 8) + (d2 - c2) * fx;
        for (int high = 0; high < 2; high++) {
            F p = float_((I)(upper >> (uint)high * 16 & 0xffffu)), q = float_((I)(lower >> (uint)high * 16 & 0xffffu));
            out[odd + 2 * high] = fma_(down, q - p, p);
        }
    }
}
LARGE void read_(const Tex *t, F x, F y, F lod, F *out) {
    if (t->nearest) {
        U c = get_(t->pixels, at_place_(t, y, t->h[0]) * t->w[0] + at_place_(t, x, t->w[0]));
        for (int k = 0; k < 4; k++) out[k] = float_((I)(c >> (uint)k * 8 & 255u)) * 0.003921569f;
        return;
    }
    lod = minc_(maxc_(lod, (F)(0.0f)), (F)(t->levels - 1));
    I l = cut_(lod);
    level_(t, x, y, l, out);
    F part = floor_((lod - float_(l)) * 256.0f) * 0.00390625f;
    if (any_(part > 0.0f)) {
        F next[4];
        level_(t, x, y, minc_(l + 1, (I)(t->levels - 1)), next);
        for (int k = 0; k < 4; k++) out[k] = fma_(part, next[k] - out[k], out[k]);
    }
    for (int k = 0; k < 4; k++) out[k] *= 0.000015318627f;
}
// The level whose texels are as large as pixels, from the steps a to the right and b upwards. Cards take no roots here: a length is
// the longer side and 11/32 of the shorter one, and the two diagonals of the pixel count for 11/16 of theirs.
FN F length_(F x, F y) { x = abs_(x); y = abs_(y); return maxc_(x, y) + 0.34375f * minc_(x, y); }
FN F lod_(const Tex *t, F ax, F ay, F bx, F by) {
    float w = t->w[0], h = t->h[0];
    ax *= w; ay *= h; bx *= w; by *= h;
    F sides = maxc_(length_(ax, ay), length_(bx, by)), corners = maxc_(length_(ax + bx, ay + by), length_(ax - bx, ay - by));
    return log2_(maxc_(sides, 0.6875f * corners));
}
FN void textureGrad_(const Tex *t, F x, F y, F ax, F ay, F bx, F by, F *out) { read_(t, x, y, t->levels > 1 ? lod_(t, ax, ay, bx, by) : (F)(0.0f), out); }
// Without a level of its own a pixel takes that of the lower left one in its block, also where the others go different ways.
FN F right_(F x) { return __builtin_shufflevector(x, x, 1, 1, 3, 3, 1, 1, 3, 3) - __builtin_shufflevector(x, x, 0, 0, 2, 2, 0, 0, 2, 2); }
FN F up_(F x) { return __builtin_shufflevector(x, x, 4, 4, 6, 6, 4, 4, 6, 6) - __builtin_shufflevector(x, x, 0, 0, 2, 2, 0, 0, 2, 2); }
FN void texture2_(const Tex *t, F x, F y, F bias, F *out) { read_(t, x, y, t->levels > 1 ? lod_(t, right_(x), right_(y), up_(x), up_(y)) + bias : (F)(0.0f), out); }
FN void texture1_(const Tex *t, F x, F y, F *out) { texture2_(t, x, y, (F)(0.0f), out); }
FN void textureLod_(const Tex *t, F x, F y, F lod, F *out) { read_(t, x, y, lod, out); }
LARGE void texelFetch_(const Tex *t, I x, I y, I l, F *out) {
    M there = l >= 0 & l < t->levels;
    l &= there;
    I w = gather_(t->w, l), h = gather_(t->h, l);
    there &= x >= 0 & x < w & y >= 0 & y < h;
    U c = get_(t->pixels, gather_(t->start, l) + (y * w + x & there)) & (U)there;
    for (int k = 0; k < 4; k++) out[k] = float_((I)(c >> (uint)k * 8 & 255u)) * 0.003921569f;
}
FN int size_(const Tex *t, int l, int high) { return l < 0 || l >= t->levels ? 0 : high ? t->h[l] : t->w[l]; }
FN I size_(const Tex *t, I l, int high) { I r; for (int k = 0; k < 8; k++) r[k] = size_(t, l[k], high); return r; }

// A colour as a byte. Cards cut it off behind 12 bits first, and then round halves down.
FN U byte_(F x) { return (U)(cut_(minc_(maxc_(x, (F)(0.0f)), (F)(1.0f)) * 4096.0f) * 255 + 2047 >> 12); }
FN void show_(unsigned char *out, int w, int h, int x, int y, M dead, F r, F g, F b, F a) {
    U c = (byte_(r) | byte_(g) << 8 | byte_(b) << 16 | byte_(a) << 24) & ~(U)dead;
    for (int row = 0; row < 2 && y + row < h; row++)
        for (int k = 0; k < 4 && x + k < w; k++) ((uint *)out)[(long long)(h - 1 - y - row) * w + x + k] = c[row * 4 + k];
}

#define BF_LIBRARY(cells) EXPORT extern const SoftShader bf_shader; const SoftShader bf_shader = {cells, bf_slots, bf_first, bf_once, bf_rows};
#endif
#endif
