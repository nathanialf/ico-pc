/*
 * port/platform/end_watch.c
 *
 * The ends no other handler names (end_watch.h).
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE /* dladdr */
#endif
#include "end_watch.h"

#include <string.h>

#if !defined(_WIN32) && !defined(__ANDROID__)
#define END_WATCH_POSIX 1
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#if defined(__GLIBC__) || defined(__APPLE__)
#include <dlfcn.h>
#include <execinfo.h>
#define END_WATCH_BACKTRACE 1
#endif
#else
#define END_WATCH_POSIX 0
#endif

/* --- The pure part ------------------------------------------------------------- */

#if END_WATCH_POSIX
#include <signal.h>
#endif

const char *end_watch_signal_name(int sig)
{
    switch (sig) {
#if END_WATCH_POSIX
    case SIGTERM:
        return "SIGTERM";
    case SIGINT:
        return "SIGINT";
    case SIGHUP:
        return "SIGHUP";
    case SIGQUIT:
        return "SIGQUIT";
    case SIGPIPE:
        return "SIGPIPE";
    case SIGSYS:
        return "SIGSYS";
    case SIGXCPU:
        return "SIGXCPU";
    case SIGXFSZ:
        return "SIGXFSZ";
    case SIGUSR1:
        return "SIGUSR1";
    case SIGVTALRM:
        return "SIGVTALRM";
    case SIGPROF:
        return "SIGPROF";
#ifdef SIGSTKFLT
    case SIGSTKFLT:
        return "SIGSTKFLT";
#endif
#if defined(SIGPWR) && (!defined(SIGINFO) || SIGPWR != SIGINFO)
    case SIGPWR:
        return "SIGPWR";
#endif
    case SIGKILL:
        return "SIGKILL";
#endif
    default:
        return "a signal";
    }
}

const char *end_watch_signal_meaning(int sig)
{
    switch (sig) {
#if END_WATCH_POSIX
    case SIGTERM:
        return "a request to end the program";
    case SIGINT:
        return "Ctrl+C in the terminal the game was started from";
    case SIGHUP:
        return "the terminal or session the game was started from closed";
    case SIGQUIT:
        return "a request to end the program with a core dump";
    case SIGPIPE:
        return "a write to a pipe or socket whose other end is closed, such as the display "
               "server's connection";
    case SIGSYS:
        return "a system call the system refused (a sandbox's filter)";
    case SIGXCPU:
        return "the processor time limit was reached";
    case SIGXFSZ:
        return "the file size limit was reached";
    case SIGVTALRM:
    case SIGPROF:
        return "a timer's signal that nothing in the game asked for";
    case SIGUSR1:
        return "a signal the game does not use";
#endif
    default:
        return "a signal whose default ends the program";
    }
}

/* the bounded appends (async-signal-safe) */
static size_t put_text(char *out, size_t size, size_t at, const char *s)
{
    while (s != NULL && *s != '\0' && at + 1 < size) {
        out[at++] = *s++;
    }
    if (size > 0) {
        out[at < size ? at : size - 1] = '\0';
    }
    return at;
}

static size_t put_num(char *out, size_t size, size_t at, long v)
{
    char d[24];
    int n = 0;
    unsigned long u;
    if (v < 0) {
        at = put_text(out, size, at, "-");
        u = (unsigned long)(-(v + 1)) + 1u;
    } else {
        u = (unsigned long)v;
    }
    do {
        d[n++] = (char)('0' + u % 10u);
        u /= 10u;
    } while (u != 0 && n < (int)sizeof d);
    while (n > 0 && at + 1 < size) {
        out[at++] = d[--n];
    }
    if (size > 0) {
        out[at < size ? at : size - 1] = '\0';
    }
    return at;
}

size_t end_watch_signal_words(int sig, int givenByUser, long pid, long uid, long ownPid, char *out,
                              size_t size)
{
    size_t at = 0;
    const char *name = end_watch_signal_name(sig);
    if (out == NULL || size == 0) {
        return 0;
    }
    out[0] = '\0';
    if (strcmp(name, "a signal") == 0) {
        at = put_text(out, size, at, "signal ");
        at = put_num(out, size, at, sig);
    } else {
        at = put_text(out, size, at, name);
    }
    at = put_text(out, size, at, " (");
    at = put_text(out, size, at, end_watch_signal_meaning(sig));
    at = put_text(out, size, at, ")");
    if (!givenByUser) {
        at = put_text(out, size, at, ", sent by the kernel");
    } else if (pid == ownPid && pid > 0) {
        at = put_text(out, size, at, ", from inside the game's own process");
    } else if (pid > 0) {
        at = put_text(out, size, at, ", sent by process ");
        at = put_num(out, size, at, pid);
        if (uid >= 0) {
            at = put_text(out, size, at, " (user ");
            at = put_num(out, size, at, uid);
            at = put_text(out, size, at, ")");
        }
    } else {
        at = put_text(out, size, at, ", sender not known");
    }
    return at;
}

size_t end_watch_exit_words(int status, const char *where, char *out, size_t size)
{
    size_t at = 0;
    if (out == NULL || size == 0) {
        return 0;
    }
    out[0] = '\0';
    if (status >= 0) {
        at = put_text(out, size, at, "exit(");
        at = put_num(out, size, at, status);
        at = put_text(out, size, at, ")");
    } else {
        at = put_text(out, size, at, "exit()");
    }
    at = put_text(out, size, at, " outside the game's own ends");
    if (where != NULL && where[0] != '\0') {
        at = put_text(out, size, at, ", from ");
        at = put_text(out, size, at, where);
    }
    return at;
}

int end_watch_frame_is_runtime(const char *d)
{
    if (d == NULL || d[0] == '\0') {
        return 1;
    }
    return strstr(d, "libc.so") != NULL || strstr(d, "libc-") != NULL ||
           strstr(d, "libSystem") != NULL || strstr(d, "libsystem_c") != NULL ||
           strstr(d, "exit_marker") != NULL || strstr(d, "end_watch") != NULL ||
           strstr(d, "__libc_start") != NULL || strstr(d, "__run_exit_handlers") != NULL;
}

/* --- The handlers (Linux, macOS) ------------------------------------------------ */

#if END_WATCH_POSIX

static int s_installed;
static volatile int s_fd = -1;
static int (*s_endWords)(const char *words, int fromExit);
static void (*s_describe)(uintptr_t addr, char *out, size_t size);
static volatile sig_atomic_t s_known;

/* Not SIGALRM: the watchdog's and the GPU hang's box (diag_host.c
   fatal_exit) sets alarm(30) and relies on the signal's default action to
   end a process whose box does not return; the end is already written
   then, and a handler's line here would write over it. */
static const int s_sigs[] = {
    SIGTERM,   SIGINT,  SIGHUP,  SIGQUIT,   SIGPIPE, SIGSYS,
    SIGXCPU,   SIGXFSZ, SIGUSR1, SIGVTALRM, SIGPROF,
#ifdef SIGSTKFLT
    SIGSTKFLT,
#endif
#if defined(SIGPWR) && (!defined(SIGINFO) || SIGPWR != SIGINFO)
    SIGPWR,
#endif
};

static void put_fd(const char *s, size_t n)
{
    const int fd = s_fd >= 0 ? s_fd : 2;
    while (n > 0) {
        const ssize_t w = write(fd, s, n);
        if (w <= 0) {
            return;
        }
        s += w;
        n -= (size_t)w;
    }
}

static int given_by_user(const siginfo_t *si)
{
#ifdef SI_KERNEL
    if (si->si_code == SI_KERNEL) {
        return 0;
    }
#endif
    /* SI_USER (kill), SI_QUEUE, SI_TKILL (tgkill, raise): 0 and below */
    return si->si_code <= 0;
}

/* an end written before this one (the watchdog's, a hang's, a crash's, a
   clean end) stays the run's end: the first cause is the cause */
static const char k_endStands[] =
    "ico_pc: last-run.txt keeps the end written before this one (the first end stands)\n";

static void end_handler(int sig, siginfo_t *si, void *uc)
{
    static char words[END_WATCH_WORDS_MAX];
    static char line[END_WATCH_LINE_MAX];
    static volatile sig_atomic_t s_once;
    struct sigaction dfl;
    sigset_t set;
    size_t n;
    (void)uc;
    if (s_once++ == 0) {
        const int user = si != NULL && given_by_user(si);
        (void)end_watch_signal_words(sig, user, si != NULL ? (long)si->si_pid : -1,
                                     si != NULL ? (long)si->si_uid : -1, (long)getpid(), words,
                                     sizeof words);
        n = put_text(line, sizeof line, 0, "ico_pc: the run ended: ");
        n = put_text(line, sizeof line, n, words);
        n = put_text(line, sizeof line, n, "\n");
        put_fd(line, n);
        if (s_endWords != NULL) {
            n = put_text(line, sizeof line, 0, "ended by ");
            n = put_text(line, sizeof line, n, words);
            if (!s_endWords(line, 0)) {
                put_fd(k_endStands, sizeof k_endStands - 1);
            }
        }
    }
    /* the default back, the signal again: the process ends as it would
       have (its status, a core dump where the default makes one) */
    memset(&dfl, 0, sizeof dfl);
    dfl.sa_handler = SIG_DFL;
    sigemptyset(&dfl.sa_mask);
    (void)sigaction(sig, &dfl, NULL);
    sigemptyset(&set);
    sigaddset(&set, sig);
    (void)sigprocmask(SIG_UNBLOCK, &set, NULL);
    (void)raise(sig);
    _exit(128 + sig); /* not reached: the default ends the process */
}

static void install_one(int sig)
{
    struct sigaction sa, cur;
    if (sigaction(sig, NULL, &cur) != 0) {
        return;
    }
    /* a signal the process was started with ignored (nohup's SIGHUP) or
       one a library took before us stays as it is */
    if ((cur.sa_flags & SA_SIGINFO) == 0 && cur.sa_handler != SIG_DFL) {
        return;
    }
    if ((cur.sa_flags & SA_SIGINFO) != 0 && cur.sa_sigaction != end_handler) {
        return;
    }
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = end_handler;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigemptyset(&sa.sa_mask);
    (void)sigaction(sig, &sa, NULL);
}

/* the exit marker: the caller of exit() in words */
static void exit_marker_run(int status)
{
    char words[END_WATCH_WORDS_MAX];
    char line[END_WATCH_LINE_MAX];
    char where[160] = "";
    size_t n;
    if (s_known) {
        return;
    }
    s_known = 1; /* once: at_quick_exit and on_exit do not both speak */
    n = (size_t)snprintf(line, sizeof line, "ico_pc: the process is ending through exit(");
    if (status >= 0) {
        n += (size_t)snprintf(line + n, sizeof line - n, "%d", status);
    }
    n += (size_t)snprintf(line + n, sizeof line - n,
                          ") outside the game's own ends (a library's or the system's call; "
                          "its words, if it wrote any, are the lines above); called from:");
#ifdef END_WATCH_BACKTRACE
    {
        void *frames[24];
        const int got = backtrace(frames, 24);
        int shown = 0;
        for (int i = 1; i < got && shown < 8 && n + 1 < sizeof line; i++) {
            char d[200];
            Dl_info di;
            d[0] = '\0';
            if (s_describe != NULL) {
                s_describe((uintptr_t)frames[i], d, sizeof d);
            }
            /* a library loaded after the start (SDL dlopens libX11 and
               libwayland-client) is not in the crash handler's table: the
               dynamic loader names it */
            if ((d[0] == '\0' || strncmp(d, "0x", 2) == 0) && dladdr(frames[i], &di) != 0 &&
                di.dli_fname != NULL) {
                const char *base = strrchr(di.dli_fname, '/');
                base = base != NULL ? base + 1 : di.dli_fname;
                if (di.dli_sname != NULL) {
                    snprintf(d, sizeof d, "%.60s+0x%lx (%.60s)", base,
                             (unsigned long)((uintptr_t)frames[i] - (uintptr_t)di.dli_fbase),
                             di.dli_sname);
                } else {
                    snprintf(d, sizeof d, "%.60s+0x%lx", base,
                             (unsigned long)((uintptr_t)frames[i] - (uintptr_t)di.dli_fbase));
                }
            } else if (d[0] == '\0') {
                snprintf(d, sizeof d, "%p", frames[i]);
            }
            if (where[0] == '\0' && !end_watch_frame_is_runtime(d)) {
                snprintf(where, sizeof where, "%.150s", d);
            }
            n += (size_t)snprintf(line + n, sizeof line - n, "%s %s", shown ? " <-" : "", d);
            shown++;
        }
    }
#else
    n += (size_t)snprintf(line + n, sizeof line - n, " (no frames on this system)");
#endif
    if (n >= sizeof line - 1) {
        n = sizeof line - 2;
    }
    line[n++] = '\n';
    put_fd(line, n);
    (void)end_watch_exit_words(status, where, words, sizeof words);
    if (s_endWords != NULL && !s_endWords(words, 1)) {
        put_fd(k_endStands, sizeof k_endStands - 1);
    }
}

#if defined(__GLIBC__)
static void exit_marker(int status, void *arg)
{
    const int known = s_known;
    (void)arg;
    exit_marker_run(status);
    if (!known) {
        /* an exit() a library called from inside its own call: the rest of
           exit() runs the libraries' destructors, and one that takes the
           lock its own caller still holds never returns (the Vulkan loader
           from a driver's exit(1) inside vkEnumerateInstanceExtensionProperties:
           the process stayed with no window until SIGKILL).  This handler is
           set in ico_diag_init, before the game's end-of-run steps, the disc,
           audio and achievement closes and the loss relaunch, so those ran
           already (atexit runs the last registered first); the log is a file
           descriptor.  What is skipped: stdio's other buffers (stdout is
           flushed here) and the libraries' destructors. */
        (void)fflush(stdout);
        _exit(status);
    }
}
#else
static void exit_marker(void)
{
    exit_marker_run(-1);
}
#endif

static void quick_exit_marker(void)
{
    exit_marker_run(-1);
}

void end_watch_install(int logFd, int (*endWords)(const char *words, int fromExit),
                       void (*describe)(uintptr_t addr, char *out, size_t size))
{
    s_fd = logFd;
    s_endWords = endWords;
    s_describe = describe;
    if (s_installed) {
        return;
    }
    s_installed = 1;
    for (size_t i = 0; i < sizeof s_sigs / sizeof s_sigs[0]; i++) {
        install_one(s_sigs[i]);
    }
#if defined(__GLIBC__)
    (void)on_exit(exit_marker, NULL);
#else
    (void)atexit(exit_marker);
#endif
#if defined(__GLIBC__) ||                                                                          \
    (defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L && !defined(__APPLE__))
    (void)at_quick_exit(quick_exit_marker);
#else
    (void)quick_exit_marker;
#endif
}

void end_watch_exit_known(const char *why)
{
    (void)why;
    s_known = 1;
}

int end_watch_exit_is_known(void)
{
    return s_known != 0;
}

static int is_ours(int sig)
{
    struct sigaction cur;
    return sigaction(sig, NULL, &cur) == 0 && (cur.sa_flags & SA_SIGINFO) != 0 &&
           cur.sa_sigaction == end_handler;
}

void end_watch_sdl_before(void)
{
    static const int quit[] = {SIGINT, SIGTERM};
    if (!s_installed) {
        return;
    }
    for (int i = 0; i < 2; i++) {
        if (is_ours(quit[i])) {
            struct sigaction dfl;
            memset(&dfl, 0, sizeof dfl);
            dfl.sa_handler = SIG_DFL;
            sigemptyset(&dfl.sa_mask);
            (void)sigaction(quit[i], &dfl, NULL);
        }
    }
}

void end_watch_sdl_after(void)
{
    if (!s_installed) {
        return;
    }
    /* SDL took them (its quit), or left them at the default (its hint):
       ours only in the second case */
    install_one(SIGINT);
    install_one(SIGTERM);
}

#else /* Windows, Android */

void end_watch_install(int logFd, int (*endWords)(const char *words, int fromExit),
                       void (*describe)(uintptr_t addr, char *out, size_t size))
{
    (void)logFd;
    (void)endWords;
    (void)describe;
}

static int s_known_other;

void end_watch_exit_known(const char *why)
{
    (void)why;
    s_known_other = 1;
}

int end_watch_exit_is_known(void)
{
    return s_known_other;
}

void end_watch_sdl_before(void) {}

void end_watch_sdl_after(void) {}

#endif
