// Pipes to and from ffmpeg, a whole frame at a time. Functions are named bf_media_*.
// Blood's own pipes send 16 KB on Windows and wait for each piece, which is slower than drawing the frames.
#ifndef _WIN32
#define _GNU_SOURCE
#endif
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SAID (1 << 20)

// Whether what ffmpeg says is shown, as -v asks: set with 0 or 1, and only told with -1.
static int loud;
int32_t bf_media_loud(int32_t on) { if (on >= 0) loud = on; return loud; }
void bf_media_say(const uint8_t *words, uint64_t len) { fprintf(stderr, "%.*s\n", (int)len, (const char *)words); }

#ifdef _WIN32
#include <windows.h>

// Everything else on the computer comes first from now on, also before the programs that are started later.
void bf_media_step_back(void) {
    HANDLE me = GetCurrentProcess();
    if (GetPriorityClass(me) != IDLE_PRIORITY_CLASS) SetPriorityClass(me, BELOW_NORMAL_PRIORITY_CLASS);
}

typedef struct { HANDLE process, pipe, errors; } Tool;

static HANDLE nothing(void) {
    SECURITY_ATTRIBUTES open = { sizeof open, NULL, TRUE };
    return CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &open, OPEN_EXISTING, 0, NULL);
}

// The words as one command line, quoted the way C programs take it apart again.
static wchar_t *command_line(const uint8_t *words, uint64_t len) {
    char *line = malloc(len * 2 + 4 * (len + 1)), *o = line;
    if (!line) return NULL;
    for (uint64_t at = 0; at < len;) {
        if (at) *o++ = ' ';
        *o++ = '"';
        size_t slashes = 0;
        for (; words[at]; at++) {
            if (words[at] == '"') for (size_t k = 0; k <= slashes; k++) *o++ = '\\';
            slashes = words[at] == '\\' ? slashes + 1 : 0;
            *o++ = (char)words[at];
        }
        for (size_t k = 0; k < slashes; k++) *o++ = '\\';
        *o++ = '"';
        at++;
    }
    *o = 0;
    int n = MultiByteToWideChar(CP_UTF8, 0, line, -1, NULL, 0);
    wchar_t *wide = malloc(n * sizeof *wide);
    if (wide) MultiByteToWideChar(CP_UTF8, 0, line, -1, wide, n);
    free(line);
    return wide;
}

// Our own standard error, for a program that writes to it as well.
static HANDLE own_errors(void) {
    HANDLE own = NULL, us = GetCurrentProcess();
    return DuplicateHandle(us, GetStdHandle(STD_ERROR_HANDLE), us, &own, 0, TRUE, DUPLICATE_SAME_ACCESS) ? own : NULL;
}

// Starts a program. `words` are its path and arguments, each ending in 0. With `feeds` its input is written to and what
// it complains about is kept; otherwise its output is read. 0 when it does not start.
uint64_t bf_media_start(const uint8_t *words, uint64_t len, int32_t feeds) {
    Tool *t = calloc(1, sizeof *t);
    wchar_t *line = command_line(words, len);
    SECURITY_ATTRIBUTES open = { sizeof open, NULL, TRUE };
    HANDLE theirs = NULL, complaints = NULL, null = nothing();
    BOOL ok = t && line && (feeds ? CreatePipe(&theirs, &t->pipe, &open, 1 << 20) && CreatePipe(&t->errors, &complaints, &open, SAID)
                                  : CreatePipe(&t->pipe, &theirs, &open, 1 << 20));
    if (!feeds && loud) complaints = own_errors();
    if (ok) {
        SetHandleInformation(t->pipe, HANDLE_FLAG_INHERIT, 0);
        if (feeds) SetHandleInformation(t->errors, HANDLE_FLAG_INHERIT, 0);
        // Only these handles go to the program, or another one started at the same moment would keep this pipe open.
        HANDLE give[3] = { theirs, null, complaints };
        SIZE_T size = 0;
        InitializeProcThreadAttributeList(NULL, 1, 0, &size);
        LPPROC_THREAD_ATTRIBUTE_LIST list = malloc(size);
        STARTUPINFOEXW s = { 0 };
        s.StartupInfo.cb = sizeof s;
        s.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
        s.StartupInfo.hStdInput = feeds ? theirs : null;
        s.StartupInfo.hStdOutput = feeds ? null : theirs;
        s.StartupInfo.hStdError = complaints ? complaints : null;
        s.lpAttributeList = list;
        PROCESS_INFORMATION p = { 0 };
        ok = list && InitializeProcThreadAttributeList(list, 1, 0, &size);
        // It shares our console, without our Ctrl+C. When we have none, it gets a hidden one, which is one more process. It cannot do
        // without: `ffmpeg` may be a small program that only starts the real one (Chocolatey), and then its output would be lost.
        DWORD console = GetConsoleCP() ? CREATE_NEW_PROCESS_GROUP : CREATE_NO_WINDOW;
        if (ok) {
            ok = UpdateProcThreadAttribute(list, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, give, (complaints ? 3 : 2) * sizeof *give, NULL, NULL)
                && CreateProcessW(NULL, line, NULL, NULL, TRUE, EXTENDED_STARTUPINFO_PRESENT | console, NULL, NULL, &s.StartupInfo, &p);
            DeleteProcThreadAttributeList(list);
        }
        free(list);
        if (ok) { CloseHandle(p.hThread); t->process = p.hProcess; }
    }
    if (theirs) CloseHandle(theirs);
    if (complaints) CloseHandle(complaints);
    if (null != INVALID_HANDLE_VALUE) CloseHandle(null);
    free(line);
    if (ok) return (uint64_t)(uintptr_t)t;
    if (t) { if (t->pipe) CloseHandle(t->pipe); if (t->errors) CloseHandle(t->errors); }
    free(t);
    return 0;
}

int32_t bf_media_write(uint64_t id, const uint8_t *from, uint64_t len) {
    Tool *t = (Tool *)(uintptr_t)id;
    for (uint64_t at = 0; at < len;) {
        DWORD n = 0;
        if (!WriteFile(t->pipe, from + at, len - at > 1 << 30 ? 1 << 30 : (DWORD)(len - at), &n, NULL) || !n) return -1;
        at += n;
    }
    return 0;
}

static uint64_t fill(HANDLE pipe, uint8_t *to, uint64_t len) {
    uint64_t at = 0;
    while (at < len) {
        DWORD n = 0;
        if (!ReadFile(pipe, to + at, len - at > 1 << 30 ? 1 << 30 : (DWORD)(len - at), &n, NULL) || !n) break;
        at += n;
    }
    return at;
}

// Reads until `to` is full or the output ends, and says how much there was.
uint64_t bf_media_read(uint64_t id, uint8_t *to, uint64_t len) { return fill(((Tool *)(uintptr_t)id)->pipe, to, len); }

// Ends its input and waits for it. What it complained about goes to `said`, followed by zeros. Gives its exit code.
int32_t bf_media_finish(uint64_t id, uint8_t *said, uint64_t len) {
    Tool *t = (Tool *)(uintptr_t)id;
    DWORD code = 1;
    CloseHandle(t->pipe);
    if (len) memset(said, 0, len);
    if (t->errors) { fill(t->errors, said, len); CloseHandle(t->errors); }
    WaitForSingleObject(t->process, INFINITE);
    GetExitCodeProcess(t->process, &code);
    CloseHandle(t->process);
    free(t);
    return (int32_t)code;
}

void bf_media_abort(uint64_t id) {
    Tool *t = (Tool *)(uintptr_t)id;
    TerminateProcess(t->process, 1);
    CloseHandle(t->pipe);
    if (t->errors) CloseHandle(t->errors);
    // Its files can be replaced once it is really gone.
    WaitForSingleObject(t->process, 5000);
    CloseHandle(t->process);
    free(t);
}

#else
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

// Everything else on the computer comes first from now on, also before the programs that are started later.
void bf_media_step_back(void) {
    if (getpriority(PRIO_PROCESS, 0) < 10) (void)setpriority(PRIO_PROCESS, 0, 10);
}

extern char **environ;
typedef struct { pid_t process; int pipe, errors; } Tool;

// A pipe that other programs started meanwhile do not keep open.
static int own_pipe(int ends[2]) {
#ifdef __linux__
    return pipe2(ends, O_CLOEXEC);
#else
    if (pipe(ends)) return -1;
    fcntl(ends[0], F_SETFD, FD_CLOEXEC);
    fcntl(ends[1], F_SETFD, FD_CLOEXEC);
    return 0;
#endif
}

uint64_t bf_media_start(const uint8_t *words, uint64_t len, int32_t feeds) {
    uint64_t count = 0;
    for (uint64_t i = 0; i < len; i++) count += !words[i];
    char **args = calloc(count + 1, sizeof *args);
    Tool *t = calloc(1, sizeof *t);
    int data[2] = { -1, -1 }, errors[2] = { -1, -1 };
    if (!args || !t || own_pipe(data) || (feeds && own_pipe(errors))) {
        for (int i = 0; i < 2; i++) { if (data[i] >= 0) close(data[i]); if (errors[i] >= 0) close(errors[i]); }
        free(args);
        free(t);
        return 0;
    }
    for (uint64_t i = 0, at = 0; i < count; i++) { args[i] = (char *)words + at; at += strlen(args[i]) + 1; }
#ifdef F_SETPIPE_SZ
    fcntl(data[0], F_SETPIPE_SZ, 1 << 20);
#endif
    // A program that ends early makes a write fail instead of ending this one too.
    signal(SIGPIPE, SIG_IGN);
    posix_spawn_file_actions_t files;
    posix_spawnattr_t how;
    sigset_t usual;
    posix_spawn_file_actions_init(&files);
    posix_spawnattr_init(&how);
    sigemptyset(&usual);
    sigaddset(&usual, SIGPIPE);
    posix_spawnattr_setsigdefault(&how, &usual);
    posix_spawnattr_setflags(&how, POSIX_SPAWN_SETSIGDEF);
    if (feeds) {
        posix_spawn_file_actions_adddup2(&files, data[0], 0);
        posix_spawn_file_actions_addopen(&files, 1, "/dev/null", O_WRONLY, 0);
        posix_spawn_file_actions_adddup2(&files, errors[1], 2);
    } else {
        posix_spawn_file_actions_addopen(&files, 0, "/dev/null", O_RDONLY, 0);
        posix_spawn_file_actions_adddup2(&files, data[1], 1);
        if (!loud) posix_spawn_file_actions_addopen(&files, 2, "/dev/null", O_WRONLY, 0);
    }
    int failed = posix_spawnp(&t->process, args[0], &files, &how, args, environ);
    posix_spawn_file_actions_destroy(&files);
    posix_spawnattr_destroy(&how);
    free(args);
    close(data[feeds ? 0 : 1]);
    t->pipe = data[feeds ? 1 : 0];
    t->errors = errors[0];
    if (feeds) close(errors[1]);
    if (!failed) return (uint64_t)(uintptr_t)t;
    close(t->pipe);
    if (t->errors >= 0) close(t->errors);
    free(t);
    return 0;
}

int32_t bf_media_write(uint64_t id, const uint8_t *from, uint64_t len) {
    Tool *t = (Tool *)(uintptr_t)id;
    for (uint64_t at = 0; at < len;) {
        ssize_t n = write(t->pipe, from + at, len - at);
        if (n > 0) at += n;
        else if (n == 0 || errno != EINTR) return -1;
    }
    return 0;
}

static uint64_t fill(int pipe, uint8_t *to, uint64_t len) {
    uint64_t at = 0;
    while (at < len) {
        ssize_t n = read(pipe, to + at, len - at);
        if (n > 0) at += n;
        else if (n == 0 || errno != EINTR) break;
    }
    return at;
}

uint64_t bf_media_read(uint64_t id, uint8_t *to, uint64_t len) { return fill(((Tool *)(uintptr_t)id)->pipe, to, len); }

static int reap(pid_t process) {
    int how = 0;
    while (waitpid(process, &how, 0) < 0) if (errno != EINTR) return 1;
    return WIFEXITED(how) ? WEXITSTATUS(how) : 1;
}

int32_t bf_media_finish(uint64_t id, uint8_t *said, uint64_t len) {
    Tool *t = (Tool *)(uintptr_t)id;
    close(t->pipe);
    if (len) memset(said, 0, len);
    if (t->errors >= 0) { fill(t->errors, said, len); close(t->errors); }
    int code = reap(t->process);
    free(t);
    return code;
}

void bf_media_abort(uint64_t id) {
    Tool *t = (Tool *)(uintptr_t)id;
    kill(t->process, SIGKILL);
    close(t->pipe);
    if (t->errors >= 0) close(t->errors);
    reap(t->process);
    free(t);
}
#endif
