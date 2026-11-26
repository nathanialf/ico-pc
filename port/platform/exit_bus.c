/*
 * port/platform/exit_bus.c: the AppImage's files unreadable while the game
 * closes (exit_bus.h says what and why).
 */
#if defined(__linux__) && !defined(__ANDROID__)
#define _GNU_SOURCE 1
#endif

#include "exit_bus.h"

#include <signal.h>
#include <stdio.h>
#include <string.h>

#if defined(__linux__) && !defined(__ANDROID__)
#define EXIT_BUS_LINUX 1
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

#include "diag_host.h"
#include "host_fs.h"
#endif

/* Linux 5.14's madvise advice (uapi asm-generic/mman-common.h), for older
   headers */
#if defined(EXIT_BUS_LINUX) && !defined(MADV_POPULATE_READ)
#define MADV_POPULATE_READ 22
#endif

/* --- Byte helpers (no library call: the crash handler uses them) ----------------------- */

static size_t slen(const char *s)
{
    size_t n = 0;
    if (s == NULL) {
        return 0;
    }
    while (s[n] != '\0') {
        n++;
    }
    return n;
}

/* s into out at *k, cut at size - 1 */
static void put(char *out, size_t size, size_t *k, const char *s)
{
    if (s == NULL) {
        return;
    }
    while (*s != '\0' && *k + 1 < size) {
        out[(*k)++] = *s++;
    }
}

static void put_hex(char *out, size_t size, size_t *k, unsigned long long v)
{
    static const char hex[] = "0123456789abcdef";
    char d[20];
    int n = 0;
    do {
        d[n++] = hex[v & 15u];
        v >>= 4;
    } while (v != 0 && n < (int)sizeof d);
    put(out, size, k, "0x");
    while (n > 0 && *k + 1 < size) {
        out[(*k)++] = d[--n];
    }
}

static int hex_digit(char c)
{
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

/* a hex number at line[*i]: 1 with *v, *i past it */
static int get_hex(const char *line, size_t n, size_t *i, unsigned long long *v)
{
    size_t at = *i;
    unsigned long long x = 0;
    int d;
    while (at < n && (d = hex_digit(line[at])) >= 0) {
        x = (x << 4) | (unsigned long long)d;
        at++;
    }
    if (at == *i) {
        return 0;
    }
    *v = x;
    *i = at;
    return 1;
}

static void skip_field(const char *line, size_t n, size_t *i)
{
    while (*i < n && line[*i] != ' ' && line[*i] != '\n') {
        (*i)++;
    }
    while (*i < n && line[*i] == ' ') {
        (*i)++;
    }
}

/* path (k bytes) is dir or below it ("<dir>/...") */
static int under(const char *path, size_t k, const char *dir)
{
    const size_t d = slen(dir);
    if (d == 0 || k <= d) {
        return 0;
    }
    for (size_t i = 0; i < d; i++) {
        if (path[i] != dir[i]) {
            return 0;
        }
    }
    return path[d] == '/' || dir[d - 1] == '/';
}

/* --- The quit's kind ------------------------------------------------------------------ */

int ico_exit_quit_kind(int event, int sig)
{
    if (event == ICO_EXIT_QUIT_EVENT && sig != 0) {
        return ICO_EXIT_QUIT_SIGNAL;
    }
    return event > ICO_EXIT_QUIT_NONE && event < ICO_EXIT_QUITS ? event : ICO_EXIT_QUIT_NONE;
}

static const char *signal_word(int sig)
{
#ifdef SIGTERM
    if (sig == SIGTERM) {
        return "SIGTERM";
    }
#endif
#ifdef SIGINT
    if (sig == SIGINT) {
        return "SIGINT";
    }
#endif
    return "a signal";
}

void ico_exit_quit_words(int kind, int sig, long pid, const char *comm, char *out, size_t size)
{
    if (size == 0) {
        return;
    }
    switch (kind) {
    case ICO_EXIT_QUIT_EVENT:
        snprintf(out, size,
                 "a quit event, with no signal and no window close before it (the title's "
                 "Quit to desktop)");
        break;
    case ICO_EXIT_QUIT_CLOSE:
        snprintf(out, size,
                 "the window's close (its close button, or the desktop or Steam closing the "
                 "window)");
        break;
    case ICO_EXIT_QUIT_SIGNAL:
        if (pid > 0 && comm != NULL && comm[0] != '\0') {
            snprintf(out, size, "a signal: %s from process %ld (%.32s)", signal_word(sig), pid,
                     comm);
        } else if (pid > 0) {
            snprintf(out, size, "a signal: %s from process %ld (its name not readable)",
                     signal_word(sig), pid);
        } else {
            snprintf(out, size, "a signal: %s (no sender named)", signal_word(sig));
        }
        break;
    case ICO_EXIT_QUIT_PROGRESS:
        snprintf(out, size, "a close or quit while a progress screen was up");
        break;
    case ICO_EXIT_QUIT_DEVICE_LOST:
        snprintf(out, size, "the graphics device lost");
        break;
    default:
        snprintf(out, size, "an unknown quit");
        break;
    }
}

/* --- The end's classifier ------------------------------------------------------------- */

int exit_bus_maps_line(const char *line, size_t n, uintptr_t addr, const char *dir,
                       const char *dir2, ExitBusWhere *w)
{
    unsigned long long lo, hi, off;
    size_t i = 0, p, k, b;
    if (line == NULL) {
        return 0;
    }
    if (!get_hex(line, n, &i, &lo) || i >= n || line[i] != '-') {
        return 0;
    }
    i++;
    if (!get_hex(line, n, &i, &hi) || i >= n || line[i] != ' ') {
        return 0;
    }
    if ((unsigned long long)addr < lo || (unsigned long long)addr >= hi) {
        return 0;
    }
    i++;
    skip_field(line, n, &i); /* the permissions */
    if (!get_hex(line, n, &i, &off)) {
        off = 0;
    }
    while (i < n && line[i] == ' ') {
        i++;
    }
    skip_field(line, n, &i); /* the device */
    skip_field(line, n, &i); /* the inode, and the blanks before the path */
    p = i;
    k = 0;
    while (p + k < n && line[p + k] != '\n') {
        k++;
    }
    w->found = 1;
    w->off = (unsigned long long)addr - lo + off;
    w->file[0] = '\0';
    w->inDir = 0;
    if (k == 0 || line[p] != '/') {
        return 1; /* anonymous, [stack], [vdso], ... */
    }
    w->inDir = under(line + p, k, dir) || under(line + p, k, dir2);
    b = k;
    while (b > 0 && line[p + b - 1] != '/') {
        b--;
    }
    {
        size_t j = 0;
        while (b < k && j + 1 < sizeof w->file) {
            w->file[j++] = line[p + b++];
        }
        w->file[j] = '\0';
    }
    return 1;
}

int exit_bus_classify(int busAdrErr, int exiting, uintptr_t addr, const char *maps, size_t n,
                      const char *dir, const char *dir2, ExitBusWhere *w)
{
    size_t at = 0;
    w->found = 0;
    w->inDir = 0;
    w->file[0] = '\0';
    w->off = 0;
    while (maps != NULL && at < n) {
        size_t e = at;
        while (e < n && maps[e] != '\n') {
            e++;
        }
        if (exit_bus_maps_line(maps + at, e - at, addr, dir, dir2, w)) {
            break;
        }
        at = e + 1;
    }
    return busAdrErr && exiting && w->found && w->inDir ? EXIT_BUS_UNREADABLE : EXIT_BUS_CRASH;
}

size_t exit_bus_end_line(const ExitBusWhere *w, uintptr_t addr, const char *quit, char *out,
                         size_t size)
{
    size_t k = 0;
    if (size == 0) {
        return 0;
    }
    put(out, size, &k,
        "ico_pc: the end: the AppImage's files could not be read while the game was closing "
        "(most likely its mount was ended from outside; at ");
    put(out, size, &k, w->file[0] != '\0' ? w->file : "a file");
    put(out, size, &k, "+");
    put_hex(out, size, &k, w->off);
    put(out, size, &k, ", address ");
    put_hex(out, size, &k, (unsigned long long)addr);
    if (quit != NULL && quit[0] != '\0') {
        put(out, size, &k, "; the quit: ");
        put(out, size, &k, quit);
    }
    put(out, size, &k, "); everything was saved before it: not a crash, no crash report");
    /* the newline even when the words were cut */
    if (k + 1 >= size) {
        k = size - 2 < k ? size - 2 : k;
    }
    if (size >= 2) {
        out[k++] = '\n';
    }
    out[k] = '\0';
    return k;
}

/* --- The run's ------------------------------------------------------------------------ */

void ico_exit_bus_populate_text(const ExitBusPopulate *p, char *out, size_t size)
{
    char fail[96] = "";
    if (p->failed > 0) {
        snprintf(fail, sizeof fail, "; %u of them not (error %d)", p->failed, p->error);
    }
    snprintf(out, size,
             "start: the AppImage's program files made resident: %u mapping%s, %.1f MB in %.1f "
             "ms (%s)%s, so closing the game does not need to read them from the AppImage again",
             p->maps, p->maps == 1 ? "" : "s", (double)p->bytes / (1024.0 * 1024.0), p->ms,
             p->touched ? "a byte read a page: no MADV_POPULATE_READ" : "MADV_POPULATE_READ", fail);
}

#ifdef EXIT_BUS_LINUX

/* the folders (ico_exit_bus_set_dir): written before the handler can read
   them (the start), read only by the crash handler and the populate */
static char s_dir[PATH_MAX], s_dir2[PATH_MAX];

void ico_exit_bus_set_dir(const char *dir, const char *dir2)
{
    snprintf(s_dir, sizeof s_dir, "%s", dir != NULL ? dir : "");
    snprintf(s_dir2, sizeof s_dir2, "%s",
             dir2 != NULL && (dir == NULL || strcmp(dir, dir2) != 0) ? dir2 : "");
}

static double now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * 1e3 + (double)t.tv_nsec / 1e6;
}

/* one mapping's bytes resident: madvise, else (an older kernel: EINVAL) a
   byte read a page, only up to the file's end (a page past it would fault) */
static int populate_one(uintptr_t lo, uintptr_t hi, unsigned long long off, const char *path,
                        int *touched)
{
    const size_t len = (size_t)(hi - lo);
    if (!*touched) {
        if (madvise((void *)lo, len, MADV_POPULATE_READ) == 0) {
            return 0;
        }
        if (errno != EINVAL) {
            return errno;
        }
        *touched = 1;
    }
    {
        unsigned long long fsize = 0;
        const long pg = sysconf(_SC_PAGESIZE);
        const size_t step = pg > 0 ? (size_t)pg : 4096u;
        volatile const unsigned char *b = (volatile const unsigned char *)lo;
        unsigned sum = 0;
        if (ico_path_kind(path, &fsize, NULL) != 0) {
            return ENOENT;
        }
        for (size_t at = 0; at < len && off + at < fsize; at += step) {
            sum += b[at];
        }
        (void)sum;
    }
    return 0;
}

int ico_exit_bus_populate(const char *dir, ExitBusPopulate *out)
{
    char line[PATH_MAX + 256];
    FILE *f;
    const double t0 = now_ms();
    int touched = 0;
    memset(out, 0, sizeof *out);
    f = fopen("/proc/self/maps", "re");
    if (f == NULL) {
        return -1;
    }
    while (fgets(line, sizeof line, f) != NULL) {
        unsigned long long lo, hi, off = 0;
        char perms[8] = "";
        int at = 0;
        const char *path;
        size_t k = strlen(line);
        if (k > 0 && line[k - 1] == '\n') {
            line[--k] = '\0';
        }
        if (sscanf(line, "%llx-%llx %7s %llx %*s %*s %n", &lo, &hi, perms, &off, &at) < 4 ||
            at <= 0) {
            continue;
        }
        path = line + at;
        if (perms[0] != 'r' || path[0] != '/' || !under(path, strlen(path), dir) || hi <= lo) {
            continue;
        }
        out->maps++;
        out->bytes += hi - lo;
        {
            const int e = populate_one((uintptr_t)lo, (uintptr_t)hi, off, path, &touched);
            if (e != 0) {
                out->failed++;
                if (out->error == 0) {
                    out->error = e;
                }
            }
        }
    }
    fclose(f);
    out->touched = touched;
    out->ms = now_ms() - t0;
    return 0;
}

void ico_exit_bus_start(void)
{
    char file[PATH_MAX], dir[PATH_MAX], text[512];
    const char *why = NULL;
    const char *appdir = getenv("APPDIR");
    ExitBusPopulate p;
    if (!ico_appimage_file(file, sizeof file, &why)) {
        if (why != NULL) {
            ico_diag_log("ico_pc: start: the AppImage's files not made resident: %s", why);
        }
        return;
    }
    if (appdir == NULL || realpath(appdir, dir) == NULL) {
        ico_diag_log("ico_pc: start: the AppImage's files not made resident: APPDIR does not "
                     "exist");
        return;
    }
    ico_exit_bus_set_dir(dir, appdir);
    if (ico_exit_bus_populate(dir, &p) != 0) {
        ico_diag_log("ico_pc: start: the AppImage's files not made resident: /proc/self/maps "
                     "could not be read");
        return;
    }
    ico_exit_bus_populate_text(&p, text, sizeof text);
    ico_diag_log("ico_pc: %s", text);
}

/* --- The quit ------------------------------------------------------------------------- */

static volatile sig_atomic_t s_latched;
static volatile sig_atomic_t s_sig;
static volatile long s_sigPid;
static char s_quitWords[192];
/* SDL's own handlers, SIGINT's and SIGTERM's (index 0, 1); s_watched: ours
   is in front of it */
static struct sigaction s_sdlAct[2];
static volatile sig_atomic_t s_watched[2];
static const int s_quitSigs[2] = {SIGINT, SIGTERM};

static void quit_signal(int sig, siginfo_t *si, void *uc)
{
    const int i = sig == SIGTERM ? 1 : 0;
    if (s_sig == 0) {
        s_sigPid = si != NULL ? (long)si->si_pid : -1;
        s_sig = sig;
    }
    /* SDL's own from here on, exactly as it was installed, then its call */
    if (s_watched[i]) {
        s_watched[i] = 0;
        (void)sigaction(sig, &s_sdlAct[i], NULL);
    }
    if ((s_sdlAct[i].sa_flags & SA_SIGINFO) != 0) {
        if (s_sdlAct[i].sa_sigaction != NULL) {
            s_sdlAct[i].sa_sigaction(sig, si, uc);
        }
    } else if (s_sdlAct[i].sa_handler != SIG_DFL && s_sdlAct[i].sa_handler != SIG_IGN &&
               s_sdlAct[i].sa_handler != NULL) {
        s_sdlAct[i].sa_handler(sig);
    }
}

void ico_exit_quit_watch_signals(void)
{
    for (int i = 0; i < 2; i++) {
        struct sigaction cur, ours;
        if (s_watched[i] || sigaction(s_quitSigs[i], NULL, &cur) != 0) {
            continue;
        }
        /* only in front of a handler SDL put there (SDL_quit.c takes the
           signal only from the default): a default or ignored signal is
           left alone */
        if ((cur.sa_flags & SA_SIGINFO) == 0 &&
            (cur.sa_handler == SIG_DFL || cur.sa_handler == SIG_IGN)) {
            continue;
        }
        if ((cur.sa_flags & SA_SIGINFO) != 0 && cur.sa_sigaction == quit_signal) {
            continue;
        }
        s_sdlAct[i] = cur;
        memset(&ours, 0, sizeof ours);
        ours.sa_sigaction = quit_signal;
        ours.sa_mask = cur.sa_mask;
        ours.sa_flags = (cur.sa_flags & ~SA_RESETHAND) | SA_SIGINFO;
        s_watched[i] = 1;
        if (sigaction(s_quitSigs[i], &ours, NULL) != 0) {
            s_watched[i] = 0;
        }
    }
}

void ico_exit_quit_unwatch_signals(void)
{
    for (int i = 0; i < 2; i++) {
        struct sigaction cur;
        if (!s_watched[i] || sigaction(s_quitSigs[i], NULL, &cur) != 0) {
            continue;
        }
        if ((cur.sa_flags & SA_SIGINFO) != 0 && cur.sa_sigaction == quit_signal) {
            (void)sigaction(s_quitSigs[i], &s_sdlAct[i], NULL);
        }
        s_watched[i] = 0;
    }
}

/* the sender's name (/proc/<pid>/comm), "" when gone or unreadable */
static void sender_name(long pid, char *out, size_t size)
{
    char path[64];
    FILE *f;
    out[0] = '\0';
    if (pid <= 0) {
        return;
    }
    snprintf(path, sizeof path, "/proc/%ld/comm", pid);
    f = fopen(path, "re");
    if (f == NULL) {
        return;
    }
    if (fgets(out, (int)size, f) == NULL) {
        out[0] = '\0';
    }
    fclose(f);
    out[strcspn(out, "\r\n")] = '\0';
}

void ico_exit_quit_latch(int event)
{
    char comm[64];
    const int sig = (int)s_sig;
    const long pid = s_sigPid;
    int kind;
    if (s_latched) {
        return;
    }
    kind = ico_exit_quit_kind(event, sig);
    sender_name(kind == ICO_EXIT_QUIT_SIGNAL ? pid : 0, comm, sizeof comm);
    ico_exit_quit_words(kind, sig, pid, comm, s_quitWords, sizeof s_quitWords);
    s_latched = 1;
    ico_diag_log("ico_pc: exit: the quit came from %s", s_quitWords);
}

int ico_exit_quit_latched(void)
{
    return s_latched != 0;
}

/* --- The crash handler's question --------------------------------------------------------- */

/* /proc/self/maps read through fd a buffer at a time, each whole line
   classified (a line longer than the buffer is skipped) */
static int scan_maps(int fd, uintptr_t addr, ExitBusWhere *w)
{
    static char buf[16384];
    size_t have = 0;
    int skipping = 0;
    for (;;) {
        const ssize_t r = read(fd, buf + have, sizeof buf - have);
        size_t at = 0;
        if (r < 0 && errno == EINTR) {
            continue;
        }
        if (r <= 0) {
            if (have > 0 && !skipping) {
                return exit_bus_maps_line(buf, have, addr, s_dir, s_dir2, w);
            }
            return 0;
        }
        have += (size_t)r;
        for (size_t i = 0; i < have; i++) {
            if (buf[i] != '\n') {
                continue;
            }
            if (!skipping && exit_bus_maps_line(buf + at, i - at, addr, s_dir, s_dir2, w)) {
                return 1;
            }
            skipping = 0;
            at = i + 1;
        }
        if (at == 0 && have == sizeof buf) {
            skipping = 1; /* no newline in a whole buffer */
            have = 0;
            continue;
        }
        for (size_t i = at; i < have; i++) {
            buf[i - at] = buf[i];
        }
        have -= at;
    }
}

int ico_exit_bus_at_fault(int busAdrErr, uintptr_t addr, char *line, size_t size)
{
    ExitBusWhere w;
    int fd;
    if (!busAdrErr || !s_latched || s_dir[0] == '\0') {
        return 0;
    }
    w.found = w.inDir = 0;
    w.file[0] = '\0';
    w.off = 0;
    fd = open("/proc/self/maps", O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        return 0;
    }
    (void)scan_maps(fd, addr, &w);
    (void)close(fd);
    if (!w.found || !w.inDir) {
        return 0;
    }
    (void)exit_bus_end_line(&w, addr, s_quitWords, line, size);
    return 1;
}

#else /* not Linux, or Android: nothing changes */

void ico_exit_bus_set_dir(const char *dir, const char *dir2)
{
    (void)dir;
    (void)dir2;
}

int ico_exit_bus_populate(const char *dir, ExitBusPopulate *out)
{
    (void)dir;
    memset(out, 0, sizeof *out);
    return -1;
}

void ico_exit_bus_start(void) {}

void ico_exit_quit_watch_signals(void) {}

void ico_exit_quit_unwatch_signals(void) {}

void ico_exit_quit_latch(int event)
{
    (void)event;
}

int ico_exit_quit_latched(void)
{
    return 0;
}

int ico_exit_bus_at_fault(int busAdrErr, uintptr_t addr, char *line, size_t size)
{
    (void)busAdrErr;
    (void)addr;
    (void)line;
    (void)size;
    return 0;
}

#endif
