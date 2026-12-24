// One scene per worker, which turns a frame number into SVG text. It is a library made from the film's Blood code
// (scene_build.blood). This file runs it, passes on its questions, and gives it up when it never ends.
#ifndef _WIN32
#define _GNU_SOURCE
#define _XOPEN_SOURCE 700
#define _DARWIN_C_SOURCE
#endif
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#include <malloc.h>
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
#include <time.h>
#include <ucontext.h>
#include <unistd.h>
#ifdef __linux__
#include <link.h>
#endif
#ifdef __GLIBC__
#include <malloc.h>
#endif
#endif

enum { DONE, FAILED, ASKING };
enum { LIB_STACK = 8 << 20, GUARD = 64 << 10, SECONDS_PER_FRAME = 10 };
static const char TOO_LONG[] = "The scene ran for 10 seconds without finishing a frame. Is there a loop that never ends?";
static const char TOO_MUCH[] = "The scene took more than 2 GB for one frame. Is there a loop that never ends?";
static const int64_t MOST_MEMORY = 2LL << 30, LOOK_EVERY = 16LL << 20;
static const char TOO_DEEP[] = "The scene went too deep. Does a function call itself without end?";

// What a scene library exports: a number, and the address of `lib_asks`, by which the result comes back too. Gives 0 after a
// crash. kit/ask.blood is the other side.
typedef uint64_t (*SceneCall)(uint64_t, uint64_t);
// An answer that a library got. The same question always has the same one.
typedef struct Known Known;
struct Known { Known *next; uint64_t hash; size_t asked, len; char text[]; };   // the question, then the answer
enum { KNOWN = 1024, KNOWN_MOST = 16 << 20 };

typedef struct Scene Scene;
struct Scene {
    char *text; size_t len;       // the last result, message or question
    char *files;
    char *answer; size_t answer_len; int answer_ok;
    int32_t state;
    int64_t left;                 // milliseconds for the rest of the frame
    uint32_t index;
    SceneCall about, draw, now; const char *(*crash)(void);
    const char *over;             // why the runner was given up
    // Belongs to the runner while it works. The caller looks at it only when the runner is done or asks something.
    uint64_t fine; const char *why, *question; size_t asked; char *made; size_t made_len; int stopped; unsigned ids;
    Known *known[KNOWN]; size_t known_size;
    int64_t before, since;        // the program's memory when this frame began to take much, and what it took since the last look
    int running; volatile int deep, much, quit;
#ifdef _WIN32
    HANDLE runner, go, back; HMODULE lib; DWORD64 lib_end;
#else
    pthread_t runner; int ends[2]; char *low, *top, *code, *code_end; volatile int still;
#endif
};

#ifndef _WIN32
// Nothing may touch the lowest GUARD bytes: code that runs out of stack stops there and does not write over other memory.
static void *new_stack(size_t size) {
    void *low = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    return low == MAP_FAILED || mprotect(low, GUARD, PROT_NONE) ? NULL : low;
}
#endif

// The code of a library runs on a thread of its own, the runner, while the caller waits. So a scene that never ends or runs out
// of stack can be given up. Its runner is put to sleep, never ended, and keeps all it uses: it may hold a lock. Outside Windows
// that can be the lock of a part of the heap, so the runner and the caller each free only what they allocated themselves.
static void lib_work(Scene *s);
static void forget(Scene *s);
static uint64_t lib_asks(const uint8_t *question, size_t n, uint8_t *answer, size_t room);
static _Thread_local Scene *mine;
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
static int runner_open(Scene *s) {
    if (!(s->go = CreateEventW(NULL, FALSE, FALSE, NULL)) || !(s->back = CreateEventW(NULL, FALSE, FALSE, NULL))) return 0;
    return (s->runner = CreateThread(NULL, LIB_STACK, runner, s, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL)) != NULL;
}
static void runner_close(Scene *s) {
    s->quit = 1;
    SetEvent(s->go);
    WaitForSingleObject(s->runner, INFINITE);
    CloseHandle(s->runner); CloseHandle(s->go); CloseHandle(s->back);
}
static int runner_waits(Scene *s) { WaitForSingleObject(s->go, INFINITE); return !s->quit; }
static void runner_done(Scene *s) { SetEvent(s->back); }
static void runner_go(Scene *s) { SetEvent(s->go); }
static int runner_back(Scene *s, int64_t most) { return WaitForSingleObject(s->back, (DWORD)most) == WAIT_OBJECT_0; }
static void runner_says(const char *words, size_t n) { fprintf(stderr, "%.*s\n", (int)n, words); }
static int64_t ticks(void) { return (int64_t)GetTickCount64(); }
// The memory of the whole program.
static int64_t taken(void) {
    PROCESS_MEMORY_COUNTERS_EX m = { .cb = sizeof m };
    return GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS *)&m, sizeof m) ? (int64_t)m.PrivateUsage : 0;
}
// Stops a runner for good as soon as it is in the library's own code, where it holds no lock of the system.
static void runner_drop(Scene *s) {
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
// A runner that sleeps for good needs its two files no more. Nor its own stack, when it sleeps on the handler's.
static void runner_left(Scene *s) {
    close(s->ends[0]); close(s->ends[1]);
    if (!s->much) madvise(s->low + GUARD, (size_t)(s->top - s->low - GUARD), MADV_DONTNEED);
}
static int runner_waits(Scene *s) { return heard(s->ends[1]) && !s->quit; }
static void runner_done(Scene *s) { while (write(s->ends[1], "", 1) < 0 && errno == EINTR) {} }
static void runner_go(Scene *s) { while (write(s->ends[0], "", 1) < 0 && errno == EINTR) {} }
static int runner_back(Scene *s, int64_t most) {
    struct pollfd p = { .fd = s->ends[0], .events = POLLIN };
    int n;
    while ((n = poll(&p, 1, (int)most)) < 0 && errno == EINTR) {}
    if (n < 1 || !heard(s->ends[0])) return 0;
    if (s->deep || s->much) runner_left(s);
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
static void runner_drop(Scene *s) {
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
    Scene *s = given;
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
    Scene *s = given;
    // The handler needs a stack too, which lies above the runner's own.
    stack_t spare = { .ss_sp = s->low + LIB_STACK, .ss_size = GUARD };
    sigaltstack(&spare, NULL);
    // What the system keeps for the thread lies above this.
    s->top = (char *)((uintptr_t)&spare & ~(uintptr_t)(GUARD - 1));
    lib_work(s);
    return NULL;
}
static int runner_open(Scene *s) {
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
static void runner_close(Scene *s) {
    s->quit = 1;
    runner_go(s);
    pthread_join(s->runner, NULL);
    close(s->ends[0]); close(s->ends[1]);
    munmap(s->low, LIB_STACK + GUARD);
}
#endif
// A library takes its memory through these. Over the limit, its runner sleeps for good before it gets any more: here it holds no
// lock of the heap. `runner_call` only looks now and then, and a scene can take gigabytes in between.
static void sleep_if_much(size_t n) {
    Scene *s = mine;
    if (!s || ((s->since += (n < (size_t)MOST_MEMORY ? (int64_t)n : MOST_MEMORY)) < LOOK_EVERY)) return;
    int64_t now = taken(), more = s->since;
    s->since = 0;
    if (!s->before) s->before = now;
    if (now - s->before + (n < (size_t)LOOK_EVERY ? 0 : more) <= MOST_MEMORY) return;
    s->much = 1;
    runner_done(s);
#ifdef _WIN32
    Sleep(INFINITE);
#else
    for (;;) pause();
#endif
}
static void *lib_malloc(size_t n) { sleep_if_much(n); return malloc(n); }
static void *lib_calloc(size_t n, size_t size) { sleep_if_much(size && n > SIZE_MAX / size ? SIZE_MAX : n * size); return calloc(n, size); }
static void *lib_realloc(void *p, size_t n) { sleep_if_much(n); return realloc(p, n); }
#ifdef _WIN32
static void *lib_aligned(size_t n, size_t to) { sleep_if_much(n); return _aligned_malloc(n, to); }
#else
static int lib_aligned(void **p, size_t to, size_t n) { sleep_if_much(n); return posix_memalign(p, to, n); }
#endif
static void *own_version(const char *name) {
    static const struct { const char *name; void *own; } all[] = {
        { "malloc", (void *)lib_malloc }, { "calloc", (void *)lib_calloc }, { "realloc", (void *)lib_realloc },
#ifdef _WIN32
        { "_aligned_malloc", (void *)lib_aligned },
#else
        { "posix_memalign", (void *)lib_aligned },
#endif
    };
    for (size_t i = 0; i < sizeof all / sizeof *all; i++) if (!strcmp(name, all[i].name)) return all[i].own;
    return NULL;
}
// Puts them into the table where the library looks up what it calls. All workers have the same library and may load it at the same
// time.
#ifdef _WIN32
// Only one at a time does this, because each makes the page read-only again. Those after it find it done.
static void watch_memory(HMODULE lib) {
    static SRWLOCK busy = SRWLOCK_INIT;
    char *base = (char *)lib;
    IMAGE_DATA_DIRECTORY at = ((IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew))->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!at.VirtualAddress) return;
    AcquireSRWLockExclusive(&busy);
    for (IMAGE_IMPORT_DESCRIPTOR *from = (void *)(base + at.VirtualAddress); from->Name; from++) {
        if (!from->OriginalFirstThunk) continue;
        IMAGE_THUNK_DATA *name = (void *)(base + from->OriginalFirstThunk), *call = (void *)(base + from->FirstThunk);
        for (; name->u1.AddressOfData; name++, call++) {
            if (IMAGE_SNAP_BY_ORDINAL(name->u1.Ordinal)) continue;
            void *own = own_version(((IMAGE_IMPORT_BY_NAME *)(base + name->u1.AddressOfData))->Name);
            DWORD was;
            if (!own || call->u1.Function == (ULONG_PTR)own || !VirtualProtect(call, sizeof *call, PAGE_READWRITE, &was)) continue;
            call->u1.Function = (ULONG_PTR)own;
            VirtualProtect(call, sizeof *call, was, &was);
        }
    }
    ReleaseSRWLockExclusive(&busy);
}
#elif defined(__linux__) && defined(__LP64__)
static void watch_memory(void *lib) {
    struct link_map *map;
    if (dlinfo(lib, RTLD_DI_LINKMAP, &map)) return;
    const char *names = NULL;
    const ElfW(Sym) *symbols = NULL;
    const ElfW(Rela) *lists[2] = { NULL, NULL };
    size_t sizes[2] = { 0, 0 };
    // glibc has turned the addresses in here into real ones, musl has not.
#define REAL(p) ((p) < map->l_addr ? (p) + map->l_addr : (p))
    for (const ElfW(Dyn) *d = map->l_ld; d->d_tag != DT_NULL; d++) {
        if (d->d_tag == DT_STRTAB) names = (const char *)REAL(d->d_un.d_ptr);
        if (d->d_tag == DT_SYMTAB) symbols = (const void *)REAL(d->d_un.d_ptr);
        if (d->d_tag == DT_RELA) lists[0] = (const void *)REAL(d->d_un.d_ptr);
        if (d->d_tag == DT_RELASZ) sizes[0] = d->d_un.d_val;
        if (d->d_tag == DT_JMPREL) lists[1] = (const void *)REAL(d->d_un.d_ptr);
        if (d->d_tag == DT_PLTRELSZ) sizes[1] = d->d_un.d_val;
    }
#undef REAL
    long page = sysconf(_SC_PAGESIZE);
    for (int l = 0; l < 2 && names && symbols; l++)
        for (size_t i = 0; lists[l] && i < sizes[l] / sizeof *lists[l]; i++) {
            const ElfW(Rela) *r = &lists[l][i];
            size_t symbol = ELF64_R_SYM(r->r_info);
            void *own = symbol && !r->r_addend ? own_version(names + symbols[symbol].st_name) : NULL;
            if (!own) continue;
            void **call = (void **)(map->l_addr + r->r_offset);
            // It stays writable: other entries on the page may be filled in later. So this needs no lock: nobody takes the page away
            // from a worker that does the same at the same time.
            if (!mprotect((void *)((uintptr_t)call & ~(uintptr_t)(page - 1)), (size_t)page, PROT_READ | PROT_WRITE)) *call = own;
        }
}
#else
static void watch_memory(void *lib) { (void)lib; }
#endif

// Lets the runner work for `most` milliseconds. 1: it is back, 0: it is not, -1: the program took too much memory meanwhile.
static int runner_call(Scene *s, int64_t most) {
    int64_t end = ticks() + most, first = 0;
    runner_go(s);
    for (;;) {
        int64_t left = end - ticks(), now;
        if (runner_back(s, left < 0 ? 0 : left < 100 ? left : 100)) return s->much ? -1 : 1;
        if (left <= 0) return 0;
        if (!first) first = taken();
        if ((now = taken()) - first > MOST_MEMORY) return -1;
    }
}
static void lib_work(Scene *s) {
    mine = s;
    while (runner_waits(s)) {
        free(s->made);
        s->made = NULL; s->stopped = 0; s->ids = 0; s->before = s->since = 0;
        // Loaded again: the files it read may be others now.
        if (s->now == s->about && !s->index) forget(s);
        s->fine = s->now(s->index, (uint64_t)(uintptr_t)lib_asks);
        s->why = s->fine || !s->crash ? "" : s->crash();
        runner_done(s);
    }
    free(s->made);
    forget(s);
}

static void hold(Scene *s, const char *text, size_t n) {
    free(s->made);
    s->made = malloc(n + 1);
    s->made_len = s->made ? n : 0;
    if (s->made) { memcpy(s->made, text, n); s->made[n] = 0; }
}
static void forget(Scene *s) {
    for (size_t i = 0; i < KNOWN; i++)
        for (Known *k = s->known[i], *next; k; k = next) { next = k->next; free(k); }
    memset(s->known, 0, sizeof s->known);
    s->known_size = 0;
}
static uint64_t hand(const Known *k, uint8_t *answer, size_t room) {
    if (k->len <= room) memcpy(answer, k->text + k->asked, k->len);
    return k->len;
}
// What a scene calls, from its runner: `made TEXT` with its result, `stop WHY`, `say WORDS`, `id` for a number that
// is new in this frame, or a question for Blood, which the caller passes on. Gives the length of the answer, which may not
// have fitted, or UINT64_MAX when the scene has to stop.
static uint64_t lib_asks(const uint8_t *question, size_t n, uint8_t *answer, size_t room) {
    Scene *s = mine;
    const char *q = (const char *)question;
    if (!s) return UINT64_MAX;
    if (n >= 5 && !memcmp(q, "made ", 5)) { hold(s, q + 5, n - 5); return 0; }
    if (n >= 5 && !memcmp(q, "stop ", 5)) { hold(s, q + 5, n - 5); s->stopped = 1; return UINT64_MAX; }
    if (n >= 4 && !memcmp(q, "say ", 4)) { runner_says(q + 4, n - 4); return 0; }
    if (n == 2 && !memcmp(q, "id", 2)) {
        char number[16];
        size_t len = (size_t)snprintf(number, sizeof number, "%u", s->ids++);
        if (len <= room) memcpy(answer, number, len);
        return len;
    }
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

static void keep(Scene *s, const char *text, size_t len) {
    free(s->text);
    s->text = malloc(len + 1);
    s->len = s->text ? len : 0;
    if (s->text) { memcpy(s->text, text, len); s->text[len] = 0; }
}
static void remember(Scene *s, const char *path) {
    size_t a = s->files ? strlen(s->files) : 0, b = strlen(path);
    for (const char *at = s->files; at; at = strchr(at, '\n'), at = at ? at + 1 : NULL)
        if (!strncmp(at, path, b) && at[b] == '\n') return;
    char *all = realloc(s->files, a + b + 2);
    if (!all) return;
    memcpy(all + a, path, b); all[a + b] = '\n'; all[a + b + 1] = 0;
    s->files = all;
}
static int32_t say_failed(Scene *s, const char *why) { keep(s, why, strlen(why)); return FAILED; }
// Lets the runner go on until it is done or asks something.
static int32_t go_on(Scene *s) {
    // What a scene took stays taken. So the other workers do not try a library again that took too much for one of them.
    static _Atomic(SceneCall) greedy;
    if (s->over) return say_failed(s, s->over);
    if (s->state != ASKING && greedy == s->about) return say_failed(s, TOO_MUCH);
    for (;;) {
        int64_t from = ticks();
        s->question = NULL;
        int came = runner_call(s, s->left);
        if (came < 0) greedy = s->about;
        if (came < 1) { s->over = came ? TOO_MUCH : TOO_LONG; if (!s->much) runner_drop(s); }
        if (s->deep) s->over = TOO_DEEP;
        if (s->over) return say_failed(s, s->over);
        free(s->answer);
        s->answer = NULL;
        if (!s->question) break;
        // The scene waits in the middle of its frame. The time Blood takes to answer is not counted.
        s->left -= ticks() - from;
        if (s->left <= 0) {
            if ((s->answer = malloc(sizeof TOO_LONG))) memcpy(s->answer, TOO_LONG, sizeof TOO_LONG);
            s->answer_len = sizeof TOO_LONG - 1; s->answer_ok = 0;
            s->left = 1000;
            continue;
        }
        keep(s, s->question, s->asked);
        char *space = s->text ? strchr(s->text, ' ') : NULL;
        if (space) *space = '\n';
        return ASKING;
    }
    if (!s->fine && !s->stopped) return say_failed(s, *s->why ? s->why : "The scene stopped without saying why");
    if (!s->made) return say_failed(s, "There is not enough memory for the picture");
    keep(s, s->made, s->made_len);
    return s->fine ? DONE : FAILED;
}
static int32_t start(Scene *s, SceneCall call, uint32_t index) {
    if (s->state == ASKING) return FAILED;
    if (!call) return say_failed(s, "The scene is not loaded");
    s->now = call; s->index = index;
    s->left = SECONDS_PER_FRAME * 1000;
    return s->state = go_on(s);
}

// Answers the question that is waiting and goes on. Without `ok`, `text` says why there is no answer, and the scene ends there.
int32_t bf_run_answer(uint64_t id, int32_t ok, const uint8_t *text, size_t n) {
    Scene *s = (Scene *)(uintptr_t)id;
    if (s->state != ASKING) return FAILED;
    if ((s->answer = malloc(n + 1))) { if (n) memcpy(s->answer, text, n); s->answer[n] = 0; }
    s->answer_len = s->answer ? n : 0;
    s->answer_ok = ok && s->answer;
    return s->state = go_on(s);
}
void bf_run_close(uint64_t id) {
    Scene *s = (Scene *)(uintptr_t)id;
    if (!s) return;
    // The runner can only be ended when it is not in the middle of a frame.
    while (s->state == ASKING) bf_run_answer(id, 0, NULL, 0);
    if (s->over) return;   // its runner may still be at work with what is freed here
    if (s->running) runner_close(s);
    free(s->text); free(s->files); free(s->answer);
    free(s);
}
uint64_t bf_run_open(void) { return (uintptr_t)calloc(1, sizeof(Scene)); }
// These return 0 done, 1 failed or 2 a question is waiting; bf_run_text has the result, the message or "kind\nargs".
// `text` is the path of the library, then the files it was made from, one per line. The result is what the scene is, as JSON.
int32_t bf_run_load(uint64_t id, const uint8_t *text, size_t n) {
    Scene *s = (Scene *)(uintptr_t)id;
    if (s->state == ASKING) return FAILED;
    char *path = malloc(n + 1);
    if (!path) return FAILED;
    memcpy(path, text, n); path[n] = 0;
    char *file = strchr(path, '\n');
    if (file) *file++ = 0;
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
    if (lib) watch_memory(lib);
    free(path);
    if (!s->about || !s->draw) { s->about = s->draw = NULL; return say_failed(s, "The library made from the scene could not be opened"); }
    if (!s->running && !(s->running = runner_open(s))) s->over = "The scene got no thread to run on";
    return start(s, s->about, 0);
}
int32_t bf_run_frame(uint64_t id, uint32_t index) { Scene *s = (Scene *)(uintptr_t)id; return start(s, s->draw, index); }
// The scenes and their frames, or with `tracks` the sound, as JSON.
int32_t bf_run_timeline(uint64_t id, int32_t tracks) { Scene *s = (Scene *)(uintptr_t)id; return start(s, s->about, tracks ? 2 : 1); }
// The text of the last call, or with `files`, those the scene was made from, one per line.
uint64_t bf_run_text(uint64_t id, int32_t files, uint8_t *out, size_t n) {
    Scene *s = (Scene *)(uintptr_t)id;
    const char *t = files ? s->files : s->text;
    size_t len = !t ? 0 : files ? strlen(t) : s->len;
    if (len && len <= n) memcpy(out, t, len);
    return len;
}
