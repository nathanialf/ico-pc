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
#define ICO_WANT_LIBC_SCHED 1 /* sched.h says why */
#include <pthread.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/vfs.h>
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
/* statfs's f_type of a FUSE mount (linux/magic.h FUSE_SUPER_MAGIC) */
#define EXIT_BUS_FUSE_MAGIC 0x65735546L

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

static void copy_name(char *out, size_t size, const char *s, size_t n)
{
    size_t j = 0;
    while (j < n && j + 1 < size) {
        out[j] = s[j];
        j++;
    }
    out[j] = '\0';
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

/* path (k bytes) is below dir ("<dir>/...") */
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

int ico_exit_quit_kind(int event, int sig, int menu)
{
    if (event == ICO_EXIT_QUIT_EVENT && menu) {
        return ICO_EXIT_QUIT_MENU;
    }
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

void ico_exit_quit_words(int kind, int sig, long pid, const char *comm, int watched, char *out,
                         size_t size)
{
    if (size == 0) {
        return;
    }
    switch (kind) {
    case ICO_EXIT_QUIT_EVENT:
        snprintf(out, size, "%s",
                 watched ? "SDL's quit event, with no window close, no Quit to desktop and no "
                           "SIGINT or SIGTERM noted before it"
                         : "SDL's quit event, with no window close and no Quit to desktop noted "
                           "before it (SIGINT and SIGTERM were not watched then, so either may "
                           "have sent it)");
        break;
    case ICO_EXIT_QUIT_MENU:
        snprintf(out, size, "the title's Quit to desktop");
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

/* --- The table and the end's classifier ------------------------------------------------- */

/* One maps line: 1 with its range, whether readable, its offset and its
   path (p, k bytes; k 0 for none) */
static int maps_line(const char *line, size_t n, unsigned long long *lo, unsigned long long *hi,
                     int *readable, unsigned long long *off, size_t *p, size_t *k)
{
    size_t i = 0;
    if (!get_hex(line, n, &i, lo) || i >= n || line[i] != '-') {
        return 0;
    }
    i++;
    if (!get_hex(line, n, &i, hi) || i >= n || line[i] != ' ') {
        return 0;
    }
    i++;
    *readable = i < n && line[i] == 'r';
    skip_field(line, n, &i); /* the permissions */
    if (!get_hex(line, n, &i, off)) {
        *off = 0;
    }
    while (i < n && line[i] == ' ') {
        i++;
    }
    skip_field(line, n, &i); /* the device */
    skip_field(line, n, &i); /* the inode, and the blanks before the path */
    *p = i;
    *k = 0;
    while (i + *k < n && line[i + *k] != '\n') {
        (*k)++;
    }
    return 1;
}

size_t exit_bus_table_build(const char *maps, size_t n, const char *dir, const char *dir2,
                            ExitBusRange *t, size_t max, size_t *dropped)
{
    size_t at = 0, count = 0, over = 0;
    while (maps != NULL && at < n) {
        unsigned long long lo, hi, off;
        int readable;
        size_t e = at, p, k;
        while (e < n && maps[e] != '\n') {
            e++;
        }
        if (maps_line(maps + at, e - at, &lo, &hi, &readable, &off, &p, &k) && readable &&
            hi > lo && k > 0 && maps[at + p] == '/' &&
            (under(maps + at + p, k, dir) || under(maps + at + p, k, dir2))) {
            if (count < max) {
                const char *path = maps + at + p;
                size_t b = k;
                while (b > 0 && path[b - 1] != '/') {
                    b--;
                }
                t[count].lo = (uintptr_t)lo;
                t[count].hi = (uintptr_t)hi;
                t[count].off = off;
                copy_name(t[count].file, sizeof t[count].file, path + b, k - b);
                count++;
            } else {
                over++;
            }
        }
        at = e + 1;
    }
    if (dropped != NULL) {
        *dropped = over;
    }
    return count;
}

int exit_bus_table_find(const ExitBusRange *t, size_t n, uintptr_t addr, ExitBusWhere *w)
{
    for (size_t i = 0; t != NULL && i < n; i++) {
        if (addr >= t[i].lo && addr < t[i].hi) {
            w->found = 1;
            w->off = (unsigned long long)(addr - t[i].lo) + t[i].off;
            copy_name(w->file, sizeof w->file, t[i].file, slen(t[i].file));
            return 1;
        }
    }
    return 0;
}

int exit_bus_classify(int busAdrErr, int exiting, uintptr_t addr, const ExitBusRange *t, size_t n,
                      ExitBusWhere *w)
{
    w->found = 0;
    w->file[0] = '\0';
    w->off = 0;
    (void)exit_bus_table_find(t, n, addr, w);
    return busAdrErr && exiting && w->found ? EXIT_BUS_UNREADABLE : EXIT_BUS_CRASH;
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
    put(out, size, &k,
        "); the saves, save states, achievements and settings were written before it, the "
        "graphics pipeline cache's update may be missing: not a crash, no crash report");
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

const char *exit_bus_trust_why(int mark, int fuse, int root)
{
    if (!mark) {
        return "APPIMAGE is not an AppImage file (no \"AI\" 2 mark at byte 8)";
    }
    if (!fuse) {
        return "APPDIR is not on a FUSE mount (an extracted AppImage: no mount to end)";
    }
    if (!root) {
        return "APPDIR is not the root of its mount";
    }
    return NULL;
}

/* --- The run's ------------------------------------------------------------------------ */

void ico_exit_bus_populate_text(const ExitBusPopulate *p, char *out, size_t size)
{
    char fail[96] = "";
    if (p->failed > 0) {
        snprintf(fail, sizeof fail, "; %u of them not (error %d)", p->failed, p->error);
    }
    snprintf(out, size,
             "the AppImage's program files made resident on a helper thread after the window "
             "opened: %u mapping%s, %.1f MB in %.1f ms (%s)%s, so closing the game does not "
             "need to read them from the AppImage again",
             p->maps, p->maps == 1 ? "" : "s", (double)p->bytes / (1024.0 * 1024.0), p->ms,
             p->willneed ? "MADV_WILLNEED, read ahead into the page cache: no MADV_POPULATE_READ"
                         : "MADV_POPULATE_READ",
             fail);
}

#ifdef EXIT_BUS_LINUX

/* the table: filled by ico_exit_bus_note before the game runs, only read
   after (the crash handler, the helper thread) */
static ExitBusRange s_table[EXIT_BUS_RANGES];
static size_t s_tableN;

int exit_bus_on_fuse(const char *dir)
{
    struct statfs fs;
    return dir != NULL && statfs(dir, &fs) == 0 && (long)fs.f_type == EXIT_BUS_FUSE_MAGIC;
}

int exit_bus_mount_root(const char *dir)
{
    struct stat a, b;
    char parent[PATH_MAX + 4];
    return dir != NULL && snprintf(parent, sizeof parent, "%s/..", dir) < (int)sizeof parent &&
           stat(dir, &a) == 0 && stat(parent, &b) == 0 && a.st_dev != b.st_dev;
}

int ico_exit_bus_trusted(const char *appimage, const char *appdir, const char **why)
{
    unsigned char head[11];
    int mark = 0;
    const int fd = appimage != NULL ? open(appimage, O_RDONLY | O_CLOEXEC) : -1;
    if (fd >= 0) {
        mark = read(fd, head, sizeof head) == (ssize_t)sizeof head && head[0] == 0x7f &&
               head[1] == 'E' && head[2] == 'L' && head[3] == 'F' && head[8] == 'A' &&
               head[9] == 'I' && head[10] == 2;
        close(fd);
    }
    *why = exit_bus_trust_why(mark, exit_bus_on_fuse(appdir), exit_bus_mount_root(appdir));
    return *why == NULL;
}

int ico_exit_bus_note(const char *dir, const char *dir2, unsigned long long *bytes, size_t *dropped)
{
    size_t cap = 1 << 16, n = 0, over = 0;
    char *buf = malloc(cap);
    FILE *f = fopen("/proc/self/maps", "re");
    if (bytes != NULL) {
        *bytes = 0;
    }
    if (buf == NULL || f == NULL) {
        free(buf);
        if (f != NULL) {
            fclose(f);
        }
        return -1;
    }
    for (;;) {
        size_t r;
        if (n == cap) {
            char *more = realloc(buf, cap * 2);
            if (more == NULL) {
                break;
            }
            buf = more;
            cap *= 2;
        }
        r = fread(buf + n, 1, cap - n, f);
        if (r == 0) {
            break;
        }
        n += r;
    }
    fclose(f);
    s_tableN = exit_bus_table_build(buf, n, dir, dir2, s_table, EXIT_BUS_RANGES, &over);
    free(buf);
    for (size_t i = 0; bytes != NULL && i < s_tableN; i++) {
        *bytes += s_table[i].hi - s_table[i].lo;
    }
    if (dropped != NULL) {
        *dropped = over;
    }
    return (int)s_tableN;
}

int ico_exit_bus__note_maps(const char *maps, size_t n, const char *dir)
{
    s_tableN = exit_bus_table_build(maps, n, dir, NULL, s_table, EXIT_BUS_RANGES, NULL);
    return (int)s_tableN;
}

static double now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * 1e3 + (double)t.tv_nsec / 1e6;
}

int ico_exit_bus_populate(ExitBusPopulate *out)
{
    const double t0 = now_ms();
    int advice = MADV_POPULATE_READ;
    memset(out, 0, sizeof *out);
    for (size_t i = 0; i < s_tableN; i++) {
        void *const lo = (void *)s_table[i].lo;
        const size_t len = s_table[i].hi - s_table[i].lo;
        int r = madvise(lo, len, advice);
        if (r != 0 && errno == EINVAL && advice == MADV_POPULATE_READ) {
            /* before Linux 5.14: read ahead instead (it never faults) */
            advice = MADV_WILLNEED;
            out->willneed = 1;
            r = madvise(lo, len, advice);
        }
        out->maps++;
        out->bytes += len;
        if (r != 0) {
            out->failed++;
            if (out->error == 0) {
                out->error = errno;
            }
        }
    }
    out->ms = now_ms() - t0;
    return 0;
}

static pthread_mutex_t s_popLock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t s_popDone = PTHREAD_COND_INITIALIZER;
static int s_popEnded, s_popStarted;
static ExitBusPopulate s_pop;

static void *populate_main(void *arg)
{
    ExitBusPopulate p;
    char text[512];
    (void)arg;
    (void)ico_exit_bus_populate(&p);
    ico_exit_bus_populate_text(&p, text, sizeof text);
    ico_diag_log("ico_pc: %s", text);
    pthread_mutex_lock(&s_popLock);
    s_pop = p;
    s_popEnded = 1;
    pthread_cond_broadcast(&s_popDone);
    pthread_mutex_unlock(&s_popLock);
    return NULL;
}

void ico_exit_bus_populate_begin(void)
{
    pthread_t th;
    pthread_attr_t at;
    if (s_tableN == 0 || s_popStarted) {
        return;
    }
    s_popStarted = 1;
    pthread_attr_init(&at);
    pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
    if (pthread_create(&th, &at, populate_main, NULL) != 0) {
        ico_diag_log("ico_pc: the AppImage's program files not made resident: no helper thread");
    }
    pthread_attr_destroy(&at);
}

int ico_exit_bus_populate_wait(ExitBusPopulate *out, int ms)
{
    struct timespec until;
    int ended;
    clock_gettime(CLOCK_REALTIME, &until);
    until.tv_sec += ms / 1000;
    until.tv_nsec += (long)(ms % 1000) * 1000000L;
    if (until.tv_nsec >= 1000000000L) {
        until.tv_sec++;
        until.tv_nsec -= 1000000000L;
    }
    pthread_mutex_lock(&s_popLock);
    while (!s_popEnded && pthread_cond_timedwait(&s_popDone, &s_popLock, &until) == 0) {}
    ended = s_popEnded;
    if (ended) {
        *out = s_pop;
    }
    pthread_mutex_unlock(&s_popLock);
    return ended;
}

void ico_exit_bus_start(void)
{
    char file[PATH_MAX], dir[PATH_MAX];
    const char *why = NULL;
    const char *appdir = getenv("APPDIR");
    unsigned long long bytes = 0;
    size_t over = 0;
    int n;
    if (!ico_appimage_file(file, sizeof file, &why)) {
        if (why != NULL) {
            ico_diag_log("ico_pc: start: the AppImage's files not noted for the exit: %s", why);
        }
        return;
    }
    if (appdir == NULL || realpath(appdir, dir) == NULL) {
        ico_diag_log("ico_pc: start: the AppImage's files not noted for the exit: APPDIR does "
                     "not exist");
        return;
    }
    if (!ico_exit_bus_trusted(file, dir, &why)) {
        ico_diag_log("ico_pc: start: the AppImage's files not noted for the exit: %s", why);
        return;
    }
    n = ico_exit_bus_note(dir, appdir, &bytes, &over);
    if (n < 0) {
        ico_diag_log("ico_pc: start: the AppImage's files not noted for the exit: "
                     "/proc/self/maps could not be read");
        return;
    }
    if (over > 0) {
        ico_diag_log("ico_pc: start: the AppImage's files noted for the exit: %d mapping%s, %.1f "
                     "MB (the program and its libraries under %s; %zu more past the table's %d "
                     "not noted); they are read in on a helper thread once the window is up",
                     n, n == 1 ? "" : "s", (double)bytes / (1024.0 * 1024.0), dir, over,
                     EXIT_BUS_RANGES);
    } else {
        ico_diag_log("ico_pc: start: the AppImage's files noted for the exit: %d mapping%s, %.1f "
                     "MB (the program and its libraries under %s); they are read in on a helper "
                     "thread once the window is up",
                     n, n == 1 ? "" : "s", (double)bytes / (1024.0 * 1024.0), dir);
    }
}

/* --- The quit ------------------------------------------------------------------------- */

static volatile sig_atomic_t s_latched;
static volatile sig_atomic_t s_sig;
static volatile sig_atomic_t s_menu;
static volatile long s_sigPid;
static char s_quitWords[224];
/* SDL's own handlers, SIGINT's and SIGTERM's (index 0, 1); s_watched: ours
   is in front of it; s_seen: ours was in front of it, or noted a signal */
static struct sigaction s_sdlAct[2];
static volatile sig_atomic_t s_watched[2], s_seen[2];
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
        } else {
            s_seen[i] = 1;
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

void ico_exit_quit_note_menu(void)
{
    s_menu = 1;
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
    /* both signals had our handler in front of SDL's up to now (a SIGINT
       or SIGTERM would have been noted) */
    const int watched = s_seen[0] && s_seen[1];
    int kind;
    if (s_latched) {
        return;
    }
    kind = ico_exit_quit_kind(event, sig, s_menu);
    sender_name(kind == ICO_EXIT_QUIT_SIGNAL ? pid : 0, comm, sizeof comm);
    ico_exit_quit_words(kind, sig, pid, comm, watched, s_quitWords, sizeof s_quitWords);
    s_latched = 1;
    ico_diag_log("ico_pc: exit: the quit came from %s", s_quitWords);
}

int ico_exit_quit_latched(void)
{
    return s_latched != 0;
}

/* --- The crash handler's question --------------------------------------------------------- */

static volatile int s_testHold, s_testHeld; /* ico_exit_bus__test_hold */

void ico_exit_bus__test_hold_set(int on)
{
    __atomic_store_n(&s_testHold, on, __ATOMIC_SEQ_CST);
}

int ico_exit_bus__test_held(void)
{
    return __atomic_load_n(&s_testHeld, __ATOMIC_SEQ_CST);
}

void ico_exit_bus__test_hold(void)
{
    if (!__atomic_load_n(&s_testHold, __ATOMIC_SEQ_CST)) {
        return;
    }
    __atomic_store_n(&s_testHeld, 1, __ATOMIC_SEQ_CST);
    for (int i = 0; i < 50; i++) {
        const struct timespec ts = {0, 10000000};
        nanosleep(&ts, NULL);
    }
}

int ico_exit_bus_at_fault(int busAdrErr, uintptr_t addr, char *line, size_t size)
{
    ExitBusWhere w;
    if (exit_bus_classify(busAdrErr, s_latched != 0, addr, s_table, s_tableN, &w) !=
        EXIT_BUS_UNREADABLE) {
        return 0;
    }
    (void)exit_bus_end_line(&w, addr, s_quitWords, line, size);
    return 1;
}

#else /* not Linux, or Android: nothing changes */

int ico_exit_bus_trusted(const char *appimage, const char *appdir, const char **why)
{
    (void)appimage;
    (void)appdir;
    *why = "not on Linux";
    return 0;
}

int exit_bus_on_fuse(const char *dir)
{
    (void)dir;
    return 0;
}

int exit_bus_mount_root(const char *dir)
{
    (void)dir;
    return 0;
}

int ico_exit_bus_note(const char *dir, const char *dir2, unsigned long long *bytes, size_t *dropped)
{
    (void)dir;
    (void)dir2;
    if (bytes != NULL) {
        *bytes = 0;
    }
    if (dropped != NULL) {
        *dropped = 0;
    }
    return -1;
}

int ico_exit_bus_populate(ExitBusPopulate *out)
{
    memset(out, 0, sizeof *out);
    return -1;
}

void ico_exit_bus_populate_begin(void) {}

int ico_exit_bus_populate_wait(ExitBusPopulate *out, int ms)
{
    (void)ms;
    memset(out, 0, sizeof *out);
    return 0;
}

void ico_exit_bus_start(void) {}

void ico_exit_quit_watch_signals(void) {}

void ico_exit_quit_unwatch_signals(void) {}

void ico_exit_quit_note_menu(void) {}

void ico_exit_quit_latch(int event)
{
    (void)event;
}

int ico_exit_bus__note_maps(const char *maps, size_t n, const char *dir)
{
    (void)maps;
    (void)n;
    (void)dir;
    return 0;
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

void ico_exit_bus__test_hold_set(int on)
{
    (void)on;
}

int ico_exit_bus__test_held(void)
{
    return 0;
}

void ico_exit_bus__test_hold(void) {}

#endif
