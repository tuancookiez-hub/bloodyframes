// One scene per worker, which turns a frame number into SVG text. It is a script with its imports, run by QuickJS, or a library
// made from Blood code (scene_build.blood).
#ifndef _WIN32
#define _GNU_SOURCE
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
#include <psapi.h>
#else
#include <dlfcn.h>
#include <errno.h>
#include <limits.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/uio.h>
#include <ucontext.h>
#include <unistd.h>
#ifdef __linux__
#include <link.h>
#endif
#ifdef __GLIBC__
#include <malloc.h>
#endif
#endif
#include "vendor/quickjs/quickjs.h"
#include "runtime_js.h"

enum { DONE, FAILED, ASKING };
enum { STACK = 4 << 20, JS_STACK = 1 << 20, LIB_STACK = 8 << 20, GUARD = 64 << 10, SECONDS_PER_FRAME = 10 };
static const char TOO_LONG[] = "The scene ran for 10 seconds without finishing a frame. Is there a loop that never ends?";
static const char TOO_MUCH[] = "The scene took more than 2 GB for one frame. Is there a loop that never ends?";
static const int64_t MOST_MEMORY = 2LL << 30;
static const char TOO_DEEP[] = "The scene went too deep. Does a function call itself without end?";

// JavaScript runs on a stack of its own, so that it can stop in the middle of a frame to ask Blood something and go on
// from there with the answer.
// What a scene library exports: a number, and the address of `lib_asks`, by which the result comes back too. Gives 0 after a
// crash. kit/ask.blood is the other side.
typedef uint64_t (*SceneCall)(uint64_t, uint64_t);
// An answer that a library got. The same question always has the same one.
typedef struct Known Known;
struct Known { Known *next; uint64_t hash; size_t asked, len; char text[]; };   // the question, then the answer
enum { KNOWN = 1024, KNOWN_MOST = 16 << 20 };

typedef struct Script Script;
struct Script {
    JSRuntime *rt; JSContext *cx;
    char *text; size_t len;       // the last result, message or question
    char *files, *dir;            // dir: the folder of the scene file, with its slash
    char *answer; size_t answer_len; int answer_ok;
    int32_t (*job)(Script *); const char *call; char *path; uint32_t index;
    int32_t state; time_t deadline; int late;
    SceneCall about, draw, now; const char *(*crash)(void);   // only for a library, up to `quit`
    const char *over;                                         // why the runner was given up
    // Belongs to the runner while it works. The strand looks at it only when the runner is done or asks something.
    uint64_t fine; const char *why, *question; size_t asked; char *made; size_t made_len; int stopped;
    Known *known[KNOWN]; size_t known_size;
    int running; volatile int deep, quit;
#ifdef _WIN32
    LPVOID here, there;
    HANDLE runner, go, back; HMODULE lib; DWORD64 lib_end;
#else
    ucontext_t here, there; void *stack;
    pthread_t runner; int ends[2]; char *low, *top, *code, *code_end; volatile int still;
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
// Nothing may touch the lowest GUARD bytes: code that runs out of stack stops there and does not write over other memory.
static void *new_stack(size_t size) {
    void *low = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    return low == MAP_FAILED || mprotect(low, GUARD, PROT_NONE) ? NULL : low;
}
static int strand_open(Script *s) {
    if (!(s->stack = new_stack(STACK)) || getcontext(&s->there)) return 0;
    s->there.uc_stack.ss_sp = s->stack;
    s->there.uc_stack.ss_size = STACK;
    s->there.uc_link = NULL;
    makecontext(&s->there, (void (*)(void))begin, 2, (unsigned)((uintptr_t)s >> 16 >> 16), (unsigned)(uintptr_t)s);
    return 1;
}
static void strand_close(Script *s) { if (s->stack) munmap(s->stack, STACK); }
static void leave(Script *s) { swapcontext(&s->there, &s->here); }
static void enter(Script *s) { swapcontext(&s->here, &s->there); }
#endif

// The code of a library runs on a thread of its own, the runner, while the strand waits. So a scene that never ends or runs out
// of stack can be given up. Its runner is put to sleep, never ended, and keeps all it uses: it may hold a lock. Outside Windows
// that can be the lock of a part of the heap, so the runner and the strand each free only what they allocated themselves.
static void lib_work(Script *s);
static void forget(Script *s);
static uint64_t lib_asks(const uint8_t *question, size_t n, uint8_t *answer, size_t room);
static _Thread_local Script *mine;
#ifdef _WIN32
// Where a runner without stack ends. It gets here by a return or a jump, so the stack may not be aligned. It never leaves, so all
// of its stack goes back to Windows but the part it stands on.
__attribute__((force_align_arg_pointer)) static void landing(void) {
    ULONG_PTR low, high, here = (ULONG_PTR)&low & ~(ULONG_PTR)(GUARD - 1);
    GetCurrentThreadStackLimits(&low, &high);
    if (here > low + GUARD) VirtualFree((void *)low, here - GUARD - low, MEM_DECOMMIT);
    if (here + 2 * GUARD < high) VirtualFree((void *)(here + 2 * GUARD), high - here - 2 * GUARD, MEM_DECOMMIT);
    mine->deep = 1;
    SetEvent(mine->back);
    Sleep(INFINITE);
}
// Sends the runner to `landing` as soon as it is in the library's own code. What the library called finishes before that, on the
// stack kept for it: the heap would not give its lock back when it is left by an exception.
static LONG used_up(EXCEPTION_POINTERS *e) {
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_STACK_OVERFLOW) return EXCEPTION_CONTINUE_SEARCH;
#ifdef _M_X64
    CONTEXT c = *e->ContextRecord;
    DWORD64 *next = &e->ContextRecord->Rip, base, frame;
    void *data;
    for (int i = 0; i < 100 && c.Rip; i++, next = (DWORD64 *)c.Rsp - 1) {
        if (RtlPcToFileHeader((void *)c.Rip, &data) == mine->lib) { *next = (DWORD64)landing; return EXCEPTION_CONTINUE_EXECUTION; }
        RUNTIME_FUNCTION *f = RtlLookupFunctionEntry(c.Rip, &base, NULL);
        if (f) RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, f, &c, &data, &frame, NULL);
        else { c.Rip = *(DWORD64 *)c.Rsp; c.Rsp += 8; }
    }
#endif
    return EXCEPTION_EXECUTE_HANDLER;
}
static DWORD WINAPI runner(LPVOID given) {
    ULONG spare = GUARD;
    SetThreadStackGuarantee(&spare);
    mine = given;
    __try { lib_work(mine); }
    __except (used_up(GetExceptionInformation())) { landing(); }
    return 0;
}
static int runner_open(Script *s) {
    if (!(s->go = CreateEventW(NULL, FALSE, FALSE, NULL)) || !(s->back = CreateEventW(NULL, FALSE, FALSE, NULL))) return 0;
    return (s->runner = CreateThread(NULL, LIB_STACK, runner, s, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL)) != NULL;
}
static void runner_close(Script *s) {
    s->quit = 1;
    SetEvent(s->go);
    WaitForSingleObject(s->runner, INFINITE);
    CloseHandle(s->runner); CloseHandle(s->go); CloseHandle(s->back);
}
static int runner_waits(Script *s) { WaitForSingleObject(s->go, INFINITE); return !s->quit; }
static void runner_done(Script *s) { SetEvent(s->back); }
static void runner_go(Script *s) { SetEvent(s->go); }
static int runner_back(Script *s, int64_t most) { return WaitForSingleObject(s->back, (DWORD)most) == WAIT_OBJECT_0; }
static void runner_says(const char *words, size_t n) { fprintf(stderr, "%.*s\n", (int)n, words); }
static int64_t ticks(void) { return (int64_t)GetTickCount64(); }
// The memory of the whole program.
static int64_t taken(void) {
    PROCESS_MEMORY_COUNTERS_EX m = { .cb = sizeof m };
    return GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS *)&m, sizeof m) ? (int64_t)m.PrivateUsage : 0;
}
// Stops a runner for good as soon as it is in the library's own code, where it holds no lock of the system.
static void runner_drop(Script *s) {
#ifdef _M_X64
    for (int64_t end = ticks() + 2000; ticks() < end; Sleep(1)) {
        CONTEXT c = { .ContextFlags = CONTEXT_CONTROL };
        if (SuspendThread(s->runner) == (DWORD)-1) return;
        if (GetThreadContext(s->runner, &c) && c.Rip >= (DWORD64)s->lib && c.Rip < s->lib_end) return;
        ResumeThread(s->runner);
    }
#endif
    SetThreadPriority(s->runner, THREAD_PRIORITY_IDLE);
}
#else
static struct sigaction before[2];
static int heard(int end) {
    char c;
    ssize_t n;
    while ((n = read(end, &c, 1)) < 0 && errno == EINTR) {}
    return n == 1;
}
// A runner that sleeps for good does so on the handler's stack. So its own stack and its two files can go.
static void runner_left(Script *s) {
    close(s->ends[0]); close(s->ends[1]);
    madvise(s->low + GUARD, (size_t)(s->top - s->low - GUARD), MADV_DONTNEED);
}
static int runner_waits(Script *s) { return heard(s->ends[1]) && !s->quit; }
static void runner_done(Script *s) { while (write(s->ends[1], "", 1) < 0 && errno == EINTR) {} }
static void runner_go(Script *s) { while (write(s->ends[0], "", 1) < 0 && errno == EINTR) {} }
static int runner_back(Script *s, int64_t most) {
    struct pollfd p = { .fd = s->ends[0], .events = POLLIN };
    int n;
    while ((n = poll(&p, 1, (int)most)) < 0 && errno == EINTR) {}
    if (n < 1 || !heard(s->ends[0])) return 0;
    if (s->deep) runner_left(s);
    return 1;
}
// The memory of the whole program that is its own. Only Linux tells it here.
static int64_t taken(void) {
    long long all, held = 0, shared = 0;
    FILE *f = fopen("/proc/self/statm", "r");
    if (!f) return 0;
    if (fscanf(f, "%lld %lld %lld", &all, &held, &shared) != 3) held = shared = 0;
    fclose(f);
    return (held - shared) * sysconf(_SC_PAGESIZE);
}
static int64_t ticks(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000; }
// Stops a runner for good as soon as it is in the library's own code, where it holds no lock of the system.
static void runner_drop(Script *s) {
    s->still = 1;
    for (int64_t end = ticks() + 2000; s->code && ticks() < end;) {
        pthread_kill(s->runner, SIGURG);
        nanosleep(&(struct timespec){ 0, 1000000 }, NULL);
        if (s->still == 2) { runner_left(s); return; }
    }
#ifdef SCHED_IDLE
    pthread_setschedparam(s->runner, SCHED_IDLE, &(struct sched_param){ 0 });
#else
    pthread_setschedparam(s->runner, SCHED_OTHER, &(struct sched_param){ .sched_priority = sched_get_priority_min(SCHED_OTHER) });
#endif
}
// Not through stderr: its lock would stay with a runner that falls asleep there, and the program could not end.
static void runner_says(const char *words, size_t n) { writev(2, (struct iovec[]){ { (void *)words, n }, { "\n", 1 } }, 2); }
#ifdef __GLIBC__
// With more threads than glibc wants heaps for, or few processors, a runner would share one with others and could lock them out.
__attribute__((constructor)) static void own_heaps(void) { mallopt(M_ARENA_MAX, INT_MAX); }
#endif
// A runner that touched the end of its stack says so and sleeps for good. Any other fault happens once more, for the handler
// that was there before.
static void on_fault(int sig, siginfo_t *info, void *context) {
    (void)context;
    char *at = info->si_addr;
    if (!mine || at < mine->low || at >= mine->low + GUARD) { sigaction(sig, &before[sig == SIGBUS], NULL); return; }
    mine->deep = 1;
    runner_done(mine);
    for (;;) pause();
}
// What `runner_drop` sends arrives here, in the runner.
static void on_drop(int sig, siginfo_t *info, void *context) {
    (void)sig; (void)info;
    char *at = NULL;
#if defined(__linux__) && defined(__x86_64__)
    at = (char *)((ucontext_t *)context)->uc_mcontext.gregs[REG_RIP];
#elif defined(__linux__) && defined(__aarch64__)
    at = (char *)((ucontext_t *)context)->uc_mcontext.pc;
#else
    (void)context;
#endif
    if (!mine || mine->still != 1 || at < mine->code || at >= mine->code_end) return;
    mine->still = 2;
    for (;;) pause();
}
#ifdef __linux__
// Finds the code of the library that `about` is in.
static int own_code(struct dl_phdr_info *o, size_t n, void *given) {
    Script *s = given;
    (void)n;
    for (int i = 0; i < o->dlpi_phnum; i++) {
        char *from = (char *)o->dlpi_addr + o->dlpi_phdr[i].p_vaddr, *to = from + o->dlpi_phdr[i].p_memsz;
        if (o->dlpi_phdr[i].p_type == PT_LOAD && (char *)s->about >= from && (char *)s->about < to) { s->code = from; s->code_end = to; return 1; }
    }
    return 0;
}
#endif
static void watch_faults(void) {
    struct sigaction a = { .sa_sigaction = on_fault, .sa_flags = SA_SIGINFO | SA_ONSTACK };
    sigemptyset(&a.sa_mask);
    sigaction(SIGSEGV, &a, &before[0]);
    sigaction(SIGBUS, &a, &before[1]);
    a.sa_sigaction = on_drop;
    a.sa_flags |= SA_RESTART;
    sigaction(SIGURG, &a, NULL);
}
static void *runner(void *given) {
    Script *s = given;
    // The handler needs a stack too, which lies above the runner's own.
    stack_t spare = { .ss_sp = s->low + LIB_STACK, .ss_size = GUARD };
    sigaltstack(&spare, NULL);
    // What the system keeps for the thread lies above this.
    s->top = (char *)((uintptr_t)&spare & ~(uintptr_t)(GUARD - 1));
    lib_work(s);
    return NULL;
}
static int runner_open(Script *s) {
    static pthread_once_t once = PTHREAD_ONCE_INIT;
    pthread_attr_t with;
    if (!(s->low = new_stack(LIB_STACK + GUARD)) || socketpair(AF_UNIX, SOCK_STREAM, 0, s->ends)) return 0;
    pthread_once(&once, watch_faults);
#ifdef __linux__
    dl_iterate_phdr(own_code, s);
#endif
    pthread_attr_init(&with);
    pthread_attr_setstack(&with, s->low, LIB_STACK);
    int ok = !pthread_create(&s->runner, &with, runner, s);
    pthread_attr_destroy(&with);
    return ok;
}
static void runner_close(Script *s) {
    s->quit = 1;
    runner_go(s);
    pthread_join(s->runner, NULL);
    close(s->ends[0]); close(s->ends[1]);
    munmap(s->low, LIB_STACK + GUARD);
}
#endif
// Lets the runner work for `most` milliseconds. 1: it is back, 0: it is not, -1: the program took too much memory meanwhile.
static int runner_call(Script *s, int64_t most) {
    int64_t end = ticks() + most, first = 0;
    runner_go(s);
    for (;;) {
        int64_t left = end - ticks(), now;
        if (runner_back(s, left < 0 ? 0 : left < 100 ? left : 100)) return 1;
        if (left <= 0) return 0;
        if (!first) first = taken();
        if ((now = taken()) - first > MOST_MEMORY) return -1;
    }
}
static void lib_work(Script *s) {
    mine = s;
    while (runner_waits(s)) {
        free(s->made);
        s->made = NULL; s->stopped = 0;
        // Loaded again: the files it read may be others now.
        if (s->now == s->about && !s->index) forget(s);
        s->fine = s->now(s->index, (uint64_t)(uintptr_t)lib_asks);
        s->why = s->fine || !s->crash ? "" : s->crash();
        runner_done(s);
    }
    free(s->made);
    forget(s);
}

static void hold(Script *s, const char *text, size_t n) {
    free(s->made);
    s->made = malloc(n + 1);
    s->made_len = s->made ? n : 0;
    if (s->made) { memcpy(s->made, text, n); s->made[n] = 0; }
}
static void forget(Script *s) {
    for (size_t i = 0; i < KNOWN; i++)
        for (Known *k = s->known[i], *next; k; k = next) { next = k->next; free(k); }
    memset(s->known, 0, sizeof s->known);
    s->known_size = 0;
}
static uint64_t hand(const Known *k, uint8_t *answer, size_t room) {
    if (k->len <= room) memcpy(answer, k->text + k->asked, k->len);
    return k->len;
}
// What a scene calls, from its runner: `made TEXT` with its result, `stop WHY`, `say WORDS`, or a question for Blood, which the
// strand passes on. Gives the length of the answer, which may not have fitted, or UINT64_MAX when the scene has to stop.
static uint64_t lib_asks(const uint8_t *question, size_t n, uint8_t *answer, size_t room) {
    Script *s = mine;
    const char *q = (const char *)question;
    if (!s) return UINT64_MAX;
    if (n >= 5 && !memcmp(q, "made ", 5)) { hold(s, q + 5, n - 5); return 0; }
    if (n >= 5 && !memcmp(q, "stop ", 5)) { hold(s, q + 5, n - 5); s->stopped = 1; return UINT64_MAX; }
    if (n >= 4 && !memcmp(q, "say ", 4)) { runner_says(q + 4, n - 4); return 0; }
    uint64_t hash = 14695981039346656037u;
    for (size_t i = 0; i < n; i++) hash = (hash ^ question[i]) * 1099511628211u;
    for (Known *k = s->known[hash % KNOWN]; k; k = k->next)
        if (k->hash == hash && k->asked == n && !memcmp(k->text, q, n)) return hand(k, answer, room);
    s->question = q; s->asked = n;
    runner_done(s);
    if (!runner_waits(s)) return UINT64_MAX;
    Known *k = s->answer_ok ? malloc(sizeof *k + n + s->answer_len) : NULL;
    if (k) {
        if (s->known_size > KNOWN_MOST) forget(s);
        *k = (Known){ s->known[hash % KNOWN], hash, n, s->answer_len };
        memcpy(k->text, q, n);
        memcpy(k->text + n, s->answer, s->answer_len);
        s->known[hash % KNOWN] = k;
        s->known_size += sizeof *k + n + k->len;
    } else { hold(s, s->answer ? s->answer : "No answer", s->answer ? s->answer_len : 9); s->stopped = 1; }
    return k ? hand(k, answer, room) : UINT64_MAX;
}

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
        w = (size_t)snprintf(both, n, "%s", s->late ? TOO_LONG : m ? m : "Unknown error");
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
static int32_t say_failed(Script *s, const char *why) { keep(s, why, strlen(why)); return FAILED; }
static int32_t job_lib(Script *s) {
    // What a scene took stays taken. So the other workers do not try a library again that took too much for one of them.
    static _Atomic(SceneCall) greedy;
    if (s->over) return say_failed(s, s->over);
    if (greedy == s->about) return say_failed(s, TOO_MUCH);
    for (int64_t left = SECONDS_PER_FRAME * 1000;;) {
        int64_t from = ticks();
        s->question = NULL;
        int came = runner_call(s, left);
        if (came < 0) greedy = s->about;
        if (came < 1) { s->over = came ? TOO_MUCH : TOO_LONG; runner_drop(s); }
        if (s->deep) s->over = TOO_DEEP;
        if (s->over) return say_failed(s, s->over);
        free(s->answer);
        s->answer = NULL;
        if (!s->question) break;
        // The scene waits in the middle of its frame. The time Blood takes to answer is not counted.
        left -= ticks() - from;
        if (left <= 0) {
            if ((s->answer = malloc(sizeof TOO_LONG))) memcpy(s->answer, TOO_LONG, sizeof TOO_LONG);
            s->answer_len = sizeof TOO_LONG - 1; s->answer_ok = 0;
            left = 1000;
            continue;
        }
        keep(s, s->question, s->asked);
        char *space = s->text ? strchr(s->text, ' ') : NULL;
        if (space) *space = '\n';
        s->state = ASKING;
        leave(s);
    }
    if (!s->fine && !s->stopped) return say_failed(s, *s->why ? s->why : "The scene stopped without saying why");
    if (!s->made) return say_failed(s, "There is not enough memory for the picture");
    keep(s, s->made, s->made_len);
    return s->fine ? DONE : FAILED;
}
// Everything that runs on the scene's own stack. Never returns: there is nothing below it.
static void work(Script *s) {
    for (;;) {
        if (s->rt) JS_UpdateStackTop(s->rt);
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
    if (s->over) return;   // its runner may still be at work with what is freed here
    if (s->running) runner_close(s);
    if (s->cx) JS_FreeContext(s->cx);
    if (s->rt) JS_FreeRuntime(s->rt);
    strand_close(s);
    free(s->text); free(s->files); free(s->dir); free(s->path); free(s->answer);
    free(s);
}
uint64_t bf_js_open(void) {
    Script *s = calloc(1, sizeof *s);
    if (s && !strand_open(s)) { bf_js_close((uintptr_t)s); return 0; }
    return (uintptr_t)s;
}
static int js_open(Script *s) {
    if (!(s->rt = JS_NewRuntime()) || !(s->cx = JS_NewContext(s->rt))) return 0;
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
    return !bad;
}
// `text` is the path of the library, then the files it was made from, one per line.
static int32_t lib_load(Script *s, const uint8_t *text, size_t n) {
    char *path = malloc(n + 1);
    if (!path) return FAILED;
    memcpy(path, text, n); path[n] = 0;
    char *file = strchr(path, '\n');
    *file++ = 0;
    for (char *end; file && *file; file = end) { if ((end = strchr(file, '\n'))) *end++ = 0; remember(s, file); }
    // Never closed: this program's threads keep what its runtime gave them.
#ifdef _WIN32
    wchar_t given[4096], full[4096];
    HMODULE lib = *path && MultiByteToWideChar(CP_UTF8, 0, path, -1, given, 4096) && GetFullPathNameW(given, 4096, full, NULL) ? LoadLibraryW(full) : NULL;
    s->lib = lib;
    if (lib) s->lib_end = (DWORD64)lib + ((const IMAGE_NT_HEADERS *)((const char *)lib + ((const IMAGE_DOS_HEADER *)lib)->e_lfanew))->OptionalHeader.SizeOfImage;
#define FIND(name) (lib ? (void *)GetProcAddress(lib, name) : NULL)
#else
    void *lib = *path ? dlopen(path, RTLD_NOW | RTLD_LOCAL) : NULL;
#define FIND(name) (lib ? dlsym(lib, name) : NULL)
#endif
    s->about = (SceneCall)FIND("bf_scene_about");
    s->draw = (SceneCall)FIND("bf_scene_frame");
    s->crash = (const char *(*)(void))FIND("blood_last_trap_msg");
    free(path);
    if (!s->about || !s->draw) { s->draw = NULL; return say_failed(s, "The library made from the scene could not be opened"); }
    if (!s->running && !(s->running = runner_open(s))) s->over = "The scene got no thread to run on";
    s->now = s->about; s->index = 0;
    return start(s, job_lib);
}
// These return 0 done, 1 failed or 2 a question is waiting; bf_js_text has the result, the message or "kind\nargs".
// `path` has forward slashes. The result is what the scene is, as JSON.
int32_t bf_js_load(uint64_t id, const uint8_t *path, size_t n) {
    Script *s = (Script *)(uintptr_t)id;
    if (s->state == ASKING) return FAILED;
    if (n && memchr(path, '\n', n)) return lib_load(s, path, n);
    if (n > 4000) return FAILED;
    if (!s->rt && !js_open(s)) return say_failed(s, "The script engine did not start");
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
    s->call = "__frame"; s->index = index; s->now = s->draw;
    return start(s, s->draw ? job_lib : job_call);
}
// The scenes and their frames, or with `tracks` the sound, as JSON.
int32_t bf_js_timeline(uint64_t id, int32_t tracks) {
    Script *s = (Script *)(uintptr_t)id;
    s->call = tracks ? "__tracks" : "__timeline";
    if (!s->draw) return start(s, job_call);
    s->now = s->about; s->index = tracks ? 2 : 1;
    return start(s, job_lib);
}
// The text of the last call, or with `files`, the scene file and everything it read, one per line.
uint64_t bf_js_text(uint64_t id, int32_t files, uint8_t *out, size_t n) {
    Script *s = (Script *)(uintptr_t)id;
    const char *t = files ? s->files : s->text;
    size_t len = !t ? 0 : files ? strlen(t) : s->len;
    if (len && len <= n) memcpy(out, t, len);
    return len;
}
