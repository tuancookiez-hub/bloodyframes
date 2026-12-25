// The words of GLSL that the kernels use, for Clang, which builds them for CUDA as C++. gpu_both.glsl has the same for glslc.
typedef unsigned uint;
#define MEMORY(Name, T, bytes) struct Name { T *at; }
#define RECORD(Name) struct Name##Record; typedef const Name##Record &Name; struct Name##Record
#define INOUT(T) T &
#define KERNEL extern "C" __attribute__((nvptx_kernel)) void
// gpu_cuda.c launches groups of 16 x 16.
#define PX (__nvvm_read_ptx_sreg_ctaid_x() * 16u + __nvvm_read_ptx_sreg_tid_x())
#define PY (__nvvm_read_ptx_sreg_ctaid_y() * 16u + __nvvm_read_ptx_sreg_tid_y())

static inline float min(float a, float b) { return a < b ? a : b; }
static inline float max(float a, float b) { return a > b ? a : b; }
static inline uint min(uint a, uint b) { return a < b ? a : b; }
static inline uint max(uint a, uint b) { return a > b ? a : b; }
static inline int min(int a, int b) { return a < b ? a : b; }
static inline float sqrt(float v) { return __nvvm_sqrt_rn_f(v); }
static inline float floor(float v) { return __nvvm_floor_f(v); }
static inline float exp2(float v) { return __nvvm_ex2_approx_f(v); }
static inline float log2(float v) { return __nvvm_lg2_approx_f(v); }
static inline uint high_half(uint a, uint b) { return (uint)((unsigned long long)a * b >> 32); }
#define inline inline __attribute__((always_inline))
