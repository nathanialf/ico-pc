/*
 * port/platform/start_guard_host.c
 *
 * Starts that end before their first picture: the window build's part
 * (start_guard.h): the counts file, the previous run still running, its
 * log's last lines, the display probes in a child process, the note on
 * screen.  All of it is Linux's (START_GUARD_LINUX); on Windows, macOS
 * and Android the file is the stubs at its end and the display's step.
 */
#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE /* pipe2, timegm, sched_param for spawn.h */
#endif
#include "card_route_host.h"
#include "start_guard.h"

#include <SDL3/SDL.h>
#include <errno.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "diag_host.h"
#include "end_watch.h" /* SIGINT and SIGTERM handed to SDL at its start-up */
#include "gpu_access_linux.h"
#include "video_start.h"
#include "win_bridge.h"
#include "win_frame.h"
#include "exit_info.h"
#include "host_config.h" /* ico_path_join, ico_host_logs_dir */
#include "host_fs.h"
#include "last_run.h" /* last_run_end_async */
#include "popup.h"
#include "strings.h"

#if defined(__linux__) && !defined(__ANDROID__)
#define START_GUARD_LINUX 1
#include <dirent.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>
extern char **environ;
#else
#define START_GUARD_LINUX 0
#endif

/* the on-screen note's time, seconds (the software notice's) */
#define START_GUARD_NOTE_SECONDS 12

#if START_GUARD_LINUX

static char s_path[1100];
static StartGuardState s_state;
static int s_begun, s_cros;
/* the base order asks Wayland first: on ChromeOS's Linux, unless its Wayland
   would leave the window without a title bar (win_frame.h) */
static int s_waylandFirst;
static char s_order[32];
static char s_switchedDisplay[START_GUARD_NAME_MAX]; /* the driver put first by the rules */
static char s_fromBackend[START_GUARD_NAME_MAX], s_toBackend[START_GUARD_NAME_MAX];
static int s_noteWanted; /* this start made the switch (start_guard_renderer's fresh) */
static char s_upDriver[START_GUARD_NAME_MAX];
static char s_logs[1024]; /* the logs folder ("" none), for the Terminal's lines */

static void save(void)
{
    char text[512];
    FILE *f;
    if (s_path[0] == '\0') {
        return;
    }
    const size_t n = start_guard_format(&s_state, text, sizeof text);
    f = ico_fopen(s_path, "wb");
    if (f == NULL) {
        return;
    }
    (void)fwrite(text, 1, n, f);
    fclose(f);
}

static long read_file(const char *path, char *buf, size_t size)
{
    FILE *f = ico_fopen(path, "rb");
    size_t n;
    if (f == NULL) {
        return -1;
    }
    n = fread(buf, 1, size - 1, f);
    fclose(f);
    buf[n] = '\0';
    return (long)n;
}

/* "2026-12-20 04:25:09 UTC" to seconds since 1970 (-1 none) */
static long long utc_seconds(const char *v)
{
    struct tm tm;
    memset(&tm, 0, sizeof tm);
    if (sscanf(v, "%d-%d-%d %d:%d:%d", &tm.tm_year, &tm.tm_mon, &tm.tm_mday, &tm.tm_hour,
               &tm.tm_min, &tm.tm_sec) != 6) {
        return -1;
    }
    tm.tm_year -= 1900;
    tm.tm_mon -= 1;
    return (long long)timegm(&tm);
}

static long long boot_seconds(void)
{
    char buf[8192];
    if (read_file("/proc/stat", buf, sizeof buf) < 0) {
        return -1;
    }
    const char *p = strstr(buf, "\nbtime ");
    return p != NULL ? atoll(p + 7) : -1;
}

/* the previous run's process still there: 1, its age in *ageS; 0 not */
static int prev_alive(const LastRunFacts *f, double *ageS)
{
    char path[64], stat[1024], me[1024], it[1024], boot[LAST_RUN_BOOT_MAX];
    char state = '?';
    unsigned long long ticks = 0;
    ssize_t a, b;
    if (f == NULL || !f->found || f->pid <= 0 || f->pid == (long)getpid() ||
        f->end != LAST_RUN_END_RUNNING) {
        return 0;
    }
    /* the same boot */
    if (f->boot[0] != '\0' && last_run_boot_now(boot, sizeof boot) == 0 && boot[0] != '\0' &&
        strcmp(boot, f->boot) != 0) {
        return 0;
    }
    snprintf(path, sizeof path, "/proc/%ld/stat", f->pid);
    if (read_file(path, stat, sizeof stat) < 0 ||
        start_guard_stat_fields(stat, &state, &ticks) != 0 || state == 'Z' || state == 'X') {
        return 0;
    }
    /* the same program */
    snprintf(path, sizeof path, "/proc/%ld/exe", f->pid);
    a = readlink("/proc/self/exe", me, sizeof me - 1);
    b = readlink(path, it, sizeof it - 1);
    if (a <= 0 || b <= 0) {
        return 0;
    }
    me[a] = '\0';
    it[b] = '\0';
    if (strcmp(me, it) != 0) {
        return 0;
    }
    /* the same start time (a pid used again is another process) */
    const long hz = sysconf(_SC_CLK_TCK);
    const long long btime = boot_seconds();
    const long long started = utc_seconds(f->value[LAST_RUN_STARTED]);
    if (hz > 0 && btime > 0 && started > 0) {
        const long long procStart = btime + (long long)(ticks / (unsigned long long)hz);
        if (procStart < started - 3 || procStart > started + 3) {
            return 0;
        }
        *ageS = (double)(time(NULL) - started);
    } else {
        *ageS = -1.0;
    }
    return 1;
}

/* its threads: name, state and the kernel's wait (wchan), for the log */
static void prev_threads(long pid, char *out, size_t size)
{
    char dir[64];
    DIR *d;
    struct dirent *e;
    size_t at = 0;
    int shown = 0;
    out[0] = '\0';
    snprintf(dir, sizeof dir, "/proc/%ld/task", pid);
    d = opendir(dir);
    if (d == NULL) {
        snprintf(out, size, "not readable");
        return;
    }
    while ((e = readdir(d)) != NULL && shown < 24) {
        char path[400], comm[64] = "", stat[1024] = "", wchan[64] = "";
        char state = '?';
        if (e->d_name[0] < '0' || e->d_name[0] > '9') {
            continue;
        }
        snprintf(path, sizeof path, "%s/%s/comm", dir, e->d_name);
        (void)read_file(path, comm, sizeof comm);
        comm[strcspn(comm, "\n")] = '\0';
        snprintf(path, sizeof path, "%s/%s/stat", dir, e->d_name);
        if (read_file(path, stat, sizeof stat) >= 0) {
            (void)start_guard_stat_fields(stat, &state, NULL);
        }
        snprintf(path, sizeof path, "%s/%s/wchan", dir, e->d_name);
        (void)read_file(path, wchan, sizeof wchan);
        const int w = snprintf(out + at, size - at, "%s%s %c %s", shown ? "; " : "", comm, state,
                               wchan[0] != '\0' && strcmp(wchan, "0") != 0 ? wchan : "-");
        if (w < 0 || (size_t)w >= size - at) {
            break;
        }
        at += (size_t)w;
        shown++;
    }
    closedir(d);
}

/* One display probe: this program again with START_GUARD_PROBE_ENV=driver.
   1 opened, 0 not (why says how), -1 could not run. */
static int run_probe(const char *driver, char *why, size_t size, double *secs)
{
    int fds[2];
    pid_t pid;
    sigset_t none;
    char var[64], buf[2048];
    char *argv[] = {(char *)"ico_pc", NULL};
    char **envp;
    size_t n = 0, used = 0;
    int status = 0, done = 0, rc;
    struct timespec t0, t1;
    snprintf(why, size, "not run");
    if (pipe2(fds, O_CLOEXEC) != 0) {
        snprintf(why, size, "not run (pipe: %s)", strerror(errno));
        return -1;
    }
    for (char **e = environ; e != NULL && *e != NULL; e++) {
        n++;
    }
    envp = calloc(n + 2, sizeof *envp);
    if (envp == NULL) {
        close(fds[0]);
        close(fds[1]);
        return -1;
    }
    n = 0;
    for (char **e = environ; e != NULL && *e != NULL; e++) {
        if (strncmp(*e, START_GUARD_PROBE_ENV "=", sizeof START_GUARD_PROBE_ENV) != 0) {
            envp[n++] = *e;
        }
    }
    snprintf(var, sizeof var, START_GUARD_PROBE_ENV "=%s", driver);
    envp[n++] = var;
    envp[n] = NULL;
    sigemptyset(&none);
    clock_gettime(CLOCK_MONOTONIC, &t0);
    /* fork and exec at once: between them only async-signal-safe calls
       (the parent has threads); every signal at its default, none blocked */
    pid = fork();
    if (pid == 0) {
        struct sigaction dfl;
        memset(&dfl, 0, sizeof dfl);
        dfl.sa_handler = SIG_DFL;
        for (int sig = 1; sig < 65; sig++) {
            (void)sigaction(sig, &dfl, NULL);
        }
        (void)sigprocmask(SIG_SETMASK, &none, NULL);
        if (dup2(fds[1], 1) < 0 || dup2(fds[1], 2) < 0) {
            _exit(126);
        }
        execve("/proc/self/exe", argv, envp);
        _exit(127);
    }
    rc = pid < 0 ? errno : 0;
    free(envp);
    close(fds[1]);
    if (rc != 0) {
        close(fds[0]);
        snprintf(why, size, "not run (%s)", strerror(rc));
        return -1;
    }
    for (;;) {
        struct pollfd p = {fds[0], POLLIN, 0};
        clock_gettime(CLOCK_MONOTONIC, &t1);
        const double el = (double)(t1.tv_sec - t0.tv_sec) + (double)(t1.tv_nsec - t0.tv_nsec) / 1e9;
        const int left = (int)((START_GUARD_PROBE_S - el) * 1000.0);
        if (left <= 0) {
            break;
        }
        const int r = poll(&p, 1, left);
        if (r < 0 && errno == EINTR) {
            continue;
        }
        if (r <= 0) {
            break;
        }
        const ssize_t got = read(fds[0], buf + used, sizeof buf - 1 - used);
        if (got <= 0) {
            done = 1; /* the child closed its output: it ended */
            break;
        }
        used += (size_t)got;
        if (used >= sizeof buf - 1) {
            used = sizeof buf / 2; /* keep reading; the start is enough */
        }
    }
    close(fds[0]);
    buf[used] = '\0';
    if (!done || waitpid(pid, &status, WNOHANG) == 0) {
        /* still there at the limit (or its output closed while it waits) */
        for (int i = 0; i < 50 && waitpid(pid, &status, WNOHANG) == 0; i++) {
            const struct timespec ts = {0, 10000000};
            nanosleep(&ts, NULL);
            if (i == 49) {
                kill(pid, SIGKILL);
                (void)waitpid(pid, &status, 0);
                clock_gettime(CLOCK_MONOTONIC, &t1);
                *secs = (double)(t1.tv_sec - t0.tv_sec) + (double)(t1.tv_nsec - t0.tv_nsec) / 1e9;
                char tail[400];
                (void)start_guard_tail_lines(buf, used, 2, tail, sizeof tail);
                snprintf(why, size, "no answer in %d s (stopped); its last words: %s",
                         START_GUARD_PROBE_S, tail[0] != '\0' ? tail : "none");
                return 0;
            }
        }
    }
    clock_gettime(CLOCK_MONOTONIC, &t1);
    *secs = (double)(t1.tv_sec - t0.tv_sec) + (double)(t1.tv_nsec - t0.tv_nsec) / 1e9;
    {
        char tail[400];
        (void)start_guard_tail_lines(buf, used, 2, tail, sizeof tail);
        if (WIFEXITED(status) && WEXITSTATUS(status) == 0 && strstr(buf, START_GUARD_PROBE_OK)) {
            snprintf(why, size, "opened");
            return 1;
        }
        if (WIFSIGNALED(status)) {
            snprintf(why, size, "ended by signal %d; its last words: %s", WTERMSIG(status),
                     tail[0] != '\0' ? tail : "none");
        } else {
            snprintf(why, size, "ended with status %d; its last words: %s",
                     WIFEXITED(status) ? WEXITSTATUS(status) : -1, tail[0] != '\0' ? tail : "none");
        }
    }
    return 0;
}

/* a unix socket: "answers" (a connection taken, closed at once), "refuses
   (why)", "is missing", "is not checked" */
static const char *socket_words(const char *path, int abstract, char *buf, size_t size)
{
    struct sockaddr_un a;
    struct stat st;
    const size_t len = strlen(path);
    int fd;
    if (len == 0 || len >= sizeof a.sun_path - 1) {
        return "is not checked";
    }
    if (!abstract && (stat(path, &st) != 0 || !S_ISSOCK(st.st_mode))) {
        return "is missing";
    }
    memset(&a, 0, sizeof a);
    a.sun_family = AF_UNIX;
    if (abstract) {
        memcpy(a.sun_path + 1, path, len); /* the leading NUL */
    } else {
        memcpy(a.sun_path, path, len);
    }
    fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) {
        return "is not checked";
    }
    const socklen_t al =
        (socklen_t)(offsetof(struct sockaddr_un, sun_path) + len + (abstract ? 1 : 0));
    if (connect(fd, (struct sockaddr *)&a, abstract ? al : (socklen_t)sizeof a) != 0) {
        snprintf(buf, size, "refuses (%s)", strerror(errno));
        close(fd);
        return buf;
    }
    close(fd);
    return "answers";
}

/* X11's socket: Xlib tries the abstract name first on Linux (Xvfb and
   Xwayland listen on both; a sandbox may show only one) */
static const char *x_socket_words(const char *path, char *buf, size_t size)
{
    const char *w = socket_words(path, 1, buf, size);
    if (strcmp(w, "answers") == 0) {
        return "answers (its abstract name)";
    }
    return socket_words(path, 0, buf, size);
}

void start_guard_session_line(void)
{
    const char *display = getenv("DISPLAY"), *wl = getenv("WAYLAND_DISPLAY");
    const char *rt = getenv("XDG_RUNTIME_DIR"), *type = getenv("XDG_SESSION_TYPE");
    const char *bus = getenv("DBUS_SESSION_BUS_ADDRESS");
    const char *sdlOld = getenv("SDL_VIDEODRIVER"), *sdlNew = getenv("SDL_VIDEO_DRIVER");
    char xs[128], ws[600], bs[300], b1[96], b2[96], b3[96], xw[160], ww[160], bw[160], boot[16];
    char up[64] = "unknown";
    int abs = 0;
    struct stat st;
    xw[0] = ww[0] = bw[0] = '\0';
    if (display == NULL) {
        snprintf(xw, sizeof xw, "not set");
    } else if (start_guard_x_socket(display, xs, sizeof xs) != 0) {
        snprintf(xw, sizeof xw, "%.40s (not understood)", display);
    } else {
        snprintf(xw, sizeof xw, "%.40s, its socket %s", display,
                 xs[0] != '\0' ? x_socket_words(xs, b1, sizeof b1)
                               : "is a network one (not checked)");
    }
    if (wl == NULL) {
        snprintf(ww, sizeof ww, "not set");
    } else if (start_guard_wayland_socket(wl, rt, ws, sizeof ws) != 0) {
        snprintf(ww, sizeof ww, "%.40s (no XDG_RUNTIME_DIR to find it in)", wl);
    } else {
        snprintf(ww, sizeof ww, "%.40s, its socket %s", wl[0] == '/' ? "a path" : wl,
                 socket_words(ws, 0, b2, sizeof b2));
    }
    if (bus == NULL) {
        snprintf(bw, sizeof bw, "not set");
    } else if (start_guard_dbus_socket(bus, bs, sizeof bs, &abs) != 0 || bs[0] == '\0') {
        snprintf(bw, sizeof bw, "set (not a unix socket: not checked)");
    } else {
        snprintf(bw, sizeof bw, "set, its %ssocket %s", abs ? "abstract " : "",
                 socket_words(bs, abs, b3, sizeof b3));
    }
    {
        char u[64];
        if (read_file("/proc/uptime", u, sizeof u) > 0) {
            snprintf(up, sizeof up, "%.0f s", atof(u));
        }
    }
    if (last_run_boot_now(boot, sizeof boot) != 0 || boot[0] == '\0') {
        snprintf(boot, sizeof boot, "unknown");
    }
    ico_diag_log(
        "window: session: DISPLAY %s; WAYLAND_DISPLAY %s; XDG_RUNTIME_DIR %s; "
        "XDG_SESSION_TYPE %.20s; DBUS_SESSION_BUS_ADDRESS %s; SDL_VIDEODRIVER %.40s; "
        "SDL_VIDEO_DRIVER %.40s; Linux up for %s (boot id %s)",
        xw, ww,
        rt == NULL ? "not set"
                   : (stat(rt, &st) == 0 && S_ISDIR(st.st_mode) ? "set, a folder" : "set, missing"),
        type != NULL ? type : "not set", bw, sdlOld != NULL ? sdlOld : "not set",
        sdlNew != NULL ? sdlNew : "not set", up, boot);
}

static void on_first_picture(void)
{
    const char *base = start_guard_base_order(s_waylandFirst);
    if (!s_begun) {
        return;
    }
    s_state.displayCount = 0;
    s_state.rendererCount = 0;
    if (s_switchedDisplay[0] != '\0' && strcmp(s_upDriver, s_switchedDisplay) == 0 &&
        strncmp(base, s_upDriver, strlen(s_upDriver)) != 0) {
        /* the other driver opened it and the game came up: it stays first */
        snprintf(s_state.displayWorked, sizeof s_state.displayWorked, "%s", s_upDriver);
    } else if (s_upDriver[0] != '\0' && strncmp(base, s_upDriver, strlen(s_upDriver)) == 0) {
        s_state.displayWorked[0] = '\0'; /* the base order's first did */
    }
    save();
}

void start_guard_begin(const char *logsDir, int cros, const char *version)
{
    char text[1024], prevLog[1100], was[START_GUARD_NAME_MAX];
    const LastRunFacts *f = exit_info_last_facts();
    StartEnd e;
    int alive = 0;
    double age = -1.0;
    s_cros = s_waylandFirst = cros;
    snprintf(s_logs, sizeof s_logs, "%s", logsDir != NULL ? logsDir : "");
    if (logsDir == NULL || ico_path_join(s_path, sizeof s_path, logsDir, START_GUARD_FILE) != 0) {
        s_path[0] = '\0';
    }
    if (s_path[0] != '\0' && read_file(s_path, text, sizeof text) >= 0) {
        (void)start_guard_parse(text, &s_state);
    }
    /* another version of the game: a passed-over API is tried again */
    {
        char old[START_GUARD_VERSION_MAX];
        snprintf(old, sizeof old, "%s", s_state.version);
        if (start_guard_version(&s_state, version, was)) {
            ico_diag_log("window: Graphics API: %s was passed over after two starts in a row "
                         "ended on it with %s; this is another version of the game (%s), so it "
                         "is tried again (" START_GUARD_FILE ")",
                         start_guard_pretty(was), old[0] != '\0' ? old : "an earlier version",
                         s_state.version);
        }
    }
    alive = prev_alive(f, &age);
    start_guard_classify(f, alive, &e);
    if (alive) {
        char threads[1600];
        prev_threads(f->pid, threads, sizeof threads);
        ico_diag_log("ico_pc: the previous run (pid %ld) is still running, %.0f s after its start, "
                     "at %.200s: %s; its threads (name, state, kernel wait): %s",
                     f->pid, age, f->value[LAST_RUN_PHASE],
                     e.at == START_AT_DISPLAY
                         ? "it did not end, it is stuck there"
                         : (e.stillStarting ? "it may still be starting (a first start's shaders "
                                              "can take a minute or more), so it is not counted "
                                              "as a start that ended"
                                            : "it did not end"),
                     threads);
    }
    /* a run that ended without a word, or by a signal or an exit(): its
       log's last lines (a library's own words land there: stderr is the
       log) */
    if (f != NULL && f->found && !alive &&
        (f->end == LAST_RUN_END_RUNNING || f->end == LAST_RUN_END_UNKNOWN) && logsDir != NULL &&
        ico_path_join(prevLog, sizeof prevLog, logsDir, "ico-pc-previous.log") == 0) {
        FILE *pf = ico_fopen(prevLog, "rb");
        if (pf != NULL) {
            char tail[4096], lines[1200];
            long size = 0;
            if (fseek(pf, 0, SEEK_END) == 0 && (size = ftell(pf)) > 0) {
                const long from = size > (long)sizeof tail - 1 ? size - (long)sizeof tail + 1 : 0;
                (void)fseek(pf, from, SEEK_SET);
                const size_t got = fread(tail, 1, sizeof tail - 1, pf);
                tail[got] = '\0';
                (void)start_guard_tail_lines(tail, got, 3, lines, sizeof lines);
                ico_diag_log("ico_pc: the previous run's last lines in its log "
                             "(ico-pc-previous.log): %s",
                             lines);
            }
            fclose(pf);
        }
    }
    if (e.requested) {
        ico_diag_log("ico_pc: the previous start was ended from outside while it started "
                     "(%.120s): not counted as a start that ended by itself",
                     f->value[LAST_RUN_END]);
    }
    start_guard_count(&s_state, &e);
    if (e.at != START_AT_NONE) {
        ico_diag_log("ico_pc: the previous start %s %s with %s (%d in a row; %s)",
                     alive ? "is stuck" : "ended",
                     e.at == START_AT_DISPLAY ? "while opening the display"
                                              : "while the window or the renderer was being made",
                     start_guard_pretty(e.name),
                     e.at == START_AT_DISPLAY ? s_state.displayCount : s_state.rendererCount,
                     START_GUARD_FILE);
    }
    save();
    s_begun = 1;
    start_guard_set_first_picture_fn(on_first_picture);
}

const char *start_guard_video_order(void)
{
    char why[400];
    int probe[2] = {-1, -1};
    const char *base = start_guard_base_order(s_waylandFirst);
    if (start_guard_display_probe_wanted(&s_state)) {
        const char *names[2] = {s_waylandFirst ? "wayland" : "x11",
                                s_waylandFirst ? "x11" : "wayland"};
        for (int i = 0; i < 2; i++) {
            char how[700];
            double secs = 0.0;
            probe[i] = run_probe(names[i], how, sizeof how, &secs);
            ico_diag_log("window: display test in a separate process with SDL's %s video driver: "
                         "%s (%.2f s)",
                         names[i], how, secs);
        }
    }
    const int changed = start_guard_display_order(s_waylandFirst, &s_state, probe, s_order,
                                                  sizeof s_order, why, sizeof why);
    if (s_cros && !s_waylandFirst && !changed) {
        snprintf(why, sizeof why, "for the window's title bar, the line before this one");
    }
    if (changed) {
        snprintf(s_switchedDisplay, sizeof s_switchedDisplay, "%.*s", (int)strcspn(s_order, ","),
                 s_order);
    }
    if (s_cros || changed) {
        ico_diag_log(
            "window: video: %s: %s first (%s)", s_cros ? "ChromeOS" : "this start",
            start_guard_pretty(changed ? s_switchedDisplay : (s_waylandFirst ? "wayland" : "x11")),
            why);
    }
    (void)base;
    return s_order;
}

const char *start_guard_backend(const char *backend, const char *const *have, int n)
{
    char why[400];
    int fresh = 0;
    const char *next = start_guard_renderer(backend, &s_state, have, n, why, sizeof why, &fresh);
    if (fresh) {
        save(); /* the mark, whether or not another API is there to use */
    }
    if (next == NULL) {
        return NULL;
    }
    s_noteWanted = fresh;
    snprintf(s_fromBackend, sizeof s_fromBackend, "%s", backend);
    snprintf(s_toBackend, sizeof s_toBackend, "%s", next);
    ico_diag_log("window: Graphics API: %s", why);
    return next;
}

void start_guard_up(const char *driver, const char *backend)
{
    static int s_noted;
    snprintf(s_upDriver, sizeof s_upDriver, "%s", driver != NULL ? driver : "");
    if (s_noted) {
        return;
    }
    /* on the start that made the switch only: on a later one "did not start
       the last two times" is no longer true (the log's line says it at
       every start, start_guard_backend) */
    if (s_noteWanted && s_toBackend[0] != '\0' && backend != NULL &&
        strcmp(backend, s_toBackend) == 0) {
        char body[400];
        s_noted = 1;
        snprintf(body, sizeof body, ui_str(UI_STR_START_GUARD_BODY),
                 start_guard_pretty(s_fromBackend), start_guard_pretty(s_toBackend));
        (void)ui_popup_push_held(ui_str(UI_STR_START_GUARD_TITLE), body, START_GUARD_NOTE_SECONDS);
        ico_diag_log("window: the note shown: %s did not start the last two times; this start "
                     "uses %s",
                     start_guard_pretty(s_fromBackend), start_guard_pretty(s_toBackend));
    }
}

void start_guard_forget_renderer(void)
{
    if (!s_begun || (s_state.rendererAvoid[0] == '\0' && s_state.rendererCount == 0)) {
        return;
    }
    ico_diag_log("window: a Graphics API was applied in Options: %s is tried again at the next "
                 "start (" START_GUARD_FILE ")",
                 s_state.rendererAvoid[0] != '\0' ? start_guard_pretty(s_state.rendererAvoid)
                                                  : "every API");
    s_state.rendererAvoid[0] = '\0';
    s_state.rendererCount = 0;
    save();
}

const char *start_guard_no_display_step(void)
{
    static char step[START_GUARD_STEP_MAX];
    const char *display = getenv("DISPLAY"), *wl = getenv("WAYLAND_DISPLAY");
    (void)start_guard_window_step(
        s_cros, 0, (display != NULL && display[0] != '\0') || (wl != NULL && wl[0] != '\0'), step,
        sizeof step);
    if (step[0] != '\0') {
        ico_diag_log("window: start: no video driver started: %s", step);
    }
    return step;
}

#else /* Windows, macOS, Android: none of the rules (start_guard.h) */

void start_guard_session_line(void) {}

const char *start_guard_no_display_step(void)
{
    return "";
}

void start_guard_up(const char *driver, const char *backend)
{
    (void)driver;
    (void)backend;
}

void start_guard_forget_renderer(void) {}

#endif /* START_GUARD_LINUX */

int start_guard_probe_child_main(void)
{
    const char *drv = getenv(START_GUARD_PROBE_ENV);
    SDL_Window *w;
    SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
    if (drv != NULL && drv[0] != '\0') {
        SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, drv, SDL_HINT_OVERRIDE);
    }
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        printf("ico display probe: failed: %s\n", SDL_GetError());
        fflush(stdout);
        return 2;
    }
    w = SDL_CreateWindow("ICO", 64, 64, SDL_WINDOW_HIDDEN);
    if (w == NULL) {
        printf("ico display probe: no window: %s\n", SDL_GetError());
        fflush(stdout);
        SDL_Quit();
        return 3;
    }
    SDL_DestroyWindow(w);
    printf(START_GUARD_PROBE_OK "%s\n", SDL_GetCurrentVideoDriver());
    fflush(stdout);
    SDL_Quit();
    return 0;
}

/* --- The display's start limit (a start stuck in it, issue 243) ------------ */

#if START_GUARD_LINUX
static unsigned s_displayLimit = 30; /* the watchdog's start limit (main_host.c) */
#endif

void start_guard_set_display_limit(unsigned seconds)
{
#if START_GUARD_LINUX
    s_displayLimit = seconds;
#else
    (void)seconds; /* no limit outside Linux (start_guard.h) */
#endif
}

#if START_GUARD_LINUX
static SDL_Mutex *s_limitLock;
static SDL_Condition *s_limitCond;
static int s_limitDone;
static char s_limitDriver[32];

static int SDLCALL display_limit_main(void *arg)
{
    const Uint64 until = SDL_GetTicksNS() + (Uint64)s_displayLimit * SDL_NS_PER_SECOND;
    int done;
    (void)arg;
    SDL_LockMutex(s_limitLock);
    while (!s_limitDone && SDL_GetTicksNS() < until) {
        const Uint64 left = until - SDL_GetTicksNS();
        (void)SDL_WaitConditionTimeout(s_limitCond, s_limitLock,
                                       (Sint32)(left / SDL_NS_PER_MS + 1));
    }
    done = s_limitDone;
    SDL_UnlockMutex(s_limitLock);
    if (!done) {
        char words[120];
        /* a box would need the display that does not answer: the line, the
           end's mark, and the next start tests the drivers (start-ends.txt) */
        static char say[2400]; /* this thread's alone: the run ends below */
        ico_diag_log("window: start: the display's start has not returned for %u s (SDL's %s "
                     "video driver first: the window system does not answer); the run ends "
                     "here, and the next start tests each video driver in a separate process "
                     "(the limit is the watchdog's start limit, watchdog= in ico-pc.ini)",
                     s_displayLimit, s_limitDriver);
        /* what is known of it, in the log and on the Terminal the game was
           started from (start_guard.h, start_guard_window_step) */
        (void)start_guard_window_step(s_cros, 1, 1, say, sizeof say);
        ico_diag_log("window: start: %s", say);
        (void)start_guard_limit_words(s_cros, s_displayLimit, s_limitDriver, s_logs, say,
                                      sizeof say);
        ico_host_console_text(say);
        /* "ended by": last-run.txt's word for an end the game names (exit_info.c) */
        snprintf(words, sizeof words,
                 "ended by the display's start limit: SDL's %s video driver did not return in %u s",
                 s_limitDriver, s_displayLimit);
        last_run_end_async(words);
        _exit(1);
    }
    return 0;
}

static void display_limit_begin(const char *order)
{
    SDL_Thread *t;
    snprintf(s_limitDriver, sizeof s_limitDriver, "%.*s", (int)strcspn(order, ","), order);
    s_limitDone = 0;
    if (s_displayLimit == 0 || (s_limitLock == NULL && (s_limitLock = SDL_CreateMutex()) == NULL) ||
        (s_limitCond == NULL && (s_limitCond = SDL_CreateCondition()) == NULL)) {
        s_limitDone = 1;
        return;
    }
    t = SDL_CreateThread(display_limit_main, "ico-display-limit", NULL);
    if (t == NULL) {
        s_limitDone = 1;
        return;
    }
    SDL_DetachThread(t);
}

static void display_limit_end(void)
{
    if (s_limitLock == NULL) {
        return;
    }
    SDL_LockMutex(s_limitLock);
    s_limitDone = 1;
    SDL_SignalCondition(s_limitCond);
    SDL_UnlockMutex(s_limitLock);
}
#else
static void display_limit_begin(const char *order)
{
    (void)order;
}

static void display_limit_end(void) {}
#endif

/* --- ChromeOS's window service, asked before SDL's video start ------------- */

#if START_GUARD_LINUX
static WinFrameFacts s_frame;
static double s_frameSecs = -1.0; /* the Wayland socket's answer took so long; below 0: not asked */

/* the decision, X11's display asked where it needs that, and the line */
static int frame_decide(void)
{
    char line[700], xs[128];
    const char *display = getenv("DISPLAY");
    int x11 = win_frame_x11_first(&s_frame);
    if (x11 < 0) {
        s_frame.x = WB_SOCK_MISSING;
        if (display != NULL && start_guard_x_socket(display, xs, sizeof xs) == 0 && xs[0] != '\0') {
            s_frame.x = win_bridge_probe_x(xs, WIN_BRIDGE_NEXT_MS, NULL);
        }
        x11 = win_frame_x11_first(&s_frame);
    }
    (void)win_frame_line(&s_frame, x11, line, sizeof line);
    ico_diag_log("%s", line);
    s_waylandFirst = s_cros && x11 <= 0;
    return x11 > 0;
}

/* win_frame.h: who draws the window's frame in this session, before the
   order of the window systems is settled */
static void frame_check(int chipRoute)
{
    const char *wl = getenv("WAYLAND_DISPLAY"), *rt = getenv("XDG_RUNTIME_DIR");
    const char *sdlOld = getenv("SDL_VIDEODRIVER"), *sdlNew = getenv("SDL_VIDEO_DRIVER");
    char ws[600];
    struct timespec t0, t1;

    memset(&s_frame, 0, sizeof s_frame);
    s_frameSecs = -1.0;
    if (!s_cros) {
        return; /* elsewhere the order is X11 first, whose window manager draws it */
    }
    s_frame.cros = s_cros;
    s_frame.chipRoute = chipRoute;
    {
        const IcoGpuAccessFacts *gf = ico_gpu_access_current();
        s_frame.nodeOpens = gf != NULL && gf->opened;
    }
    s_frame.asked = (sdlOld != NULL && sdlOld[0] != '\0') || (sdlNew != NULL && sdlNew[0] != '\0');
    clock_gettime(CLOCK_MONOTONIC, &t0);
    if (start_guard_wayland_socket(wl != NULL && wl[0] != '\0' ? wl : "wayland-0", rt, ws,
                                   sizeof ws) == 0) {
        win_frame_read_globals(ws, WIN_BRIDGE_PROBE_MS, &s_frame);
    }
    clock_gettime(CLOCK_MONOTONIC, &t1);
    s_frameSecs = (double)(t1.tv_sec - t0.tv_sec) + (double)(t1.tv_nsec - t0.tv_nsec) / 1e9;
    s_frame.libdecor = win_frame_libdecor(NULL);
    (void)frame_decide();
}

/* win_bridge.h: the probes, the decision, the game's own bridge, the line.
   Returns the order to use instead (NULL: the order as it was); ends the
   run where SDL's start could only wait its limit. */
static const char *window_service_check(void)
{
    const char *display = getenv("DISPLAY"), *wl = getenv("WAYLAND_DISPLAY");
    const char *rt = getenv("XDG_RUNTIME_DIR");
    const char *sdlOld = getenv("SDL_VIDEODRIVER"), *sdlNew = getenv("SDL_VIDEO_DRIVER");
    char ws[600], xs[128], line[1200], why[400] = "", prog[512] = "";
    struct timespec t0, t1;
    WbFacts f;
    WbAction act;
    int swept;
    if (!s_cros) {
        return NULL;
    }
    memset(&f, 0, sizeof f);
    f.cros = 1;
    f.asked = (sdlOld != NULL && sdlOld[0] != '\0') || (sdlNew != NULL && sdlNew[0] != '\0');
    clock_gettime(CLOCK_MONOTONIC, &t0);
    /* an unset WAYLAND_DISPLAY is "wayland-0" to a Wayland client */
    if (s_frameSecs >= 0.0) {
        f.wayland = s_frame.wayland; /* asked a moment ago (frame_check) */
    } else if (start_guard_wayland_socket(wl != NULL && wl[0] != '\0' ? wl : "wayland-0", rt, ws,
                                          sizeof ws) == 0) {
        f.wayland = win_bridge_probe_wayland(ws, WIN_BRIDGE_PROBE_MS, NULL);
    }
    if (f.wayland != WB_SOCK_ANSWERS && !f.asked) {
        if (display != NULL && start_guard_x_socket(display, xs, sizeof xs) == 0 && xs[0] != '\0') {
            f.x = win_bridge_probe_x(xs, WIN_BRIDGE_NEXT_MS, NULL);
        }
        f.program = win_bridge_program_find(NULL, prog, sizeof prog);
    }
    swept = win_bridge_sweep(rt);
    act = win_bridge_decide(&f);
    if (act == WB_ACT_PRIVATE) {
        f.priv = win_bridge_start(NULL, rt, WIN_BRIDGE_NEXT_MS, why, sizeof why);
        act = win_bridge_decide(&f);
    } else if (f.wayland != WB_SOCK_ANSWERS && !f.asked && !f.program) {
        f.priv = WB_PRIV_NO_PROGRAM;
    }
    clock_gettime(CLOCK_MONOTONIC, &t1);
    (void)win_bridge_line(&f, act, wl, display,
                          (double)(t1.tv_sec - t0.tv_sec) +
                              (double)(t1.tv_nsec - t0.tv_nsec) / 1e9 +
                              (s_frameSecs > 0.0 ? s_frameSecs : 0.0),
                          line, sizeof line);
    ico_diag_log("%s", line);
    if (why[0] != '\0') {
        ico_diag_log("window: bridge: the game's own bridge (%s): %s",
                     prog[0] != '\0' ? prog : WIN_BRIDGE_PROGRAM, why);
    }
    if (swept > 0) {
        ico_diag_log("window: bridge: %d socket file(s) of an earlier run's own bridge removed",
                     swept);
    }
    if (act == WB_ACT_FAIL) {
        static char say[2400];
        (void)win_bridge_fail_words(&f, s_logs, say, sizeof say);
        ico_diag_log("window: start: %s", WIN_BRIDGE_KNOWN);
        ico_host_console_text(say);
        /* "ended by": last-run.txt's word for an end the game names
           (exit_info.c); the start rule does not count it (start_guard.c) */
        last_run_end_async(WIN_BRIDGE_END_WORDS);
        ico_diag_exit_known("the window service's check");
        exit(1);
    }
    if (act == WB_ACT_X11) {
        return "x11";
    }
    if (f.priv == WB_PRIV_ANSWERS) {
        (void)setenv("WAYLAND_DISPLAY", win_bridge_name(), 1);
        return "wayland";
    }
    return NULL;
}
#endif

/* --- The window's two calls (window_host.c, which is at its size cap) ------ */

const char *start_guard_window_begin(const char *backend, bool (*have)(const char *name))
{
#if START_GUARD_LINUX
    static const char *const k_order[] = {"vulkan", "opengl", "opengles"};
    char logs[ICO_PATH_MAX];
    const IcoGpuAccessFacts *gf = ico_gpu_access_current();
    const char *list[3];
    int n = 0;

    start_guard_begin(ico_host_logs_dir(logs, sizeof(logs)) == 0 ? logs : NULL,
                      gf != NULL && gf->cros, ico_diag_version());
    for (int i = 0; i < 3; i++) {
        if (have(k_order[i])) {
            list[n++] = k_order[i];
        }
    }
    /* ChromeOS's Linux: the game's own way to the graphics chip, checked
       or taken from this Linux's kept verdict (card_route.h); with it in
       use Automatic starts on the API it was accepted with */
    backend = card_route_begin(backend, have);
    const char *instead = start_guard_backend(backend, list, n);
    return instead != NULL ? instead : backend;
#else
    /* Windows has its own crash relaunch and retry ladder (diag_host.c),
       macOS and Android no such rule: the API as given */
    (void)have;
    return backend;
#endif
}

/* the order without the way to the chip: the rules of the starts before, and
   what the window service's check makes of it */
static const char *usual_order(void)
{
#if START_GUARD_LINUX && defined(__x86_64__)
    const char *order = start_guard_video_order();
#else
    const char *order = ico_video_start_default_order();
#endif
#if START_GUARD_LINUX
    const char *instead = window_service_check();
    if (instead != NULL) {
        order = instead;
    }
#endif
    return order;
}

/* The way to the chip is another one now (1 a Wayland window, 0 none): who
   draws the frame and the order are settled again when that changed */
static const char *order_again(int chipRoute, const char *usual)
{
#if START_GUARD_LINUX
    if (s_frame.chipRoute != chipRoute) {
        s_frame.chipRoute = chipRoute;
        s_frame.x = WB_SOCK_NOT_SET;
        (void)frame_decide();
        return usual_order();
    }
#else
    (void)chipRoute;
#endif
    return usual;
}

/* one try of SDL's video: its step and limit */
static bool video_try(const char *order, const char *second)
{
    const char *vo = order != NULL ? order : "";
    const size_t firstLen = strcspn(vo, ",");

    ico_diag_step(START_GUARD_STEP_DISPLAY "%.*s video driver first (the order: %s)",
                  (int)(firstLen > 0 ? firstLen : 6), firstLen > 0 ? vo : "own",
                  vo[0] != '\0' ? vo : "SDL's own");
    display_limit_begin(vo);
    const bool up = ico_video_start_orders("window", order, second);
    display_limit_end();
    return up;
}

bool start_guard_video_start(void)
{
    /* SDL takes SIGINT and SIGTERM for its quit only from their default
       (end_watch.h); the step names the driver tried first, so a start that
       ends inside SDL's video start-up is told at the next one */
    end_watch_sdl_before();
    start_guard_session_line();
#if START_GUARD_LINUX
    frame_check(card_route_in_use());
#endif
    const char *usual = usual_order();
    /* the route's own connection, named to SDL only now: a display probe's
       child before this must not take it (card_route.h) */
    int onRoute = card_route_before_video();
    bool up = false;

    while (onRoute) {
        usual = order_again(onRoute, usual);
        /* on the bridge's X server no other driver is asked in its place */
        up = video_try(onRoute == 2 ? "x11" : "wayland", onRoute == 2 ? "x11" : NULL);
        if (!card_route_after_video(up ? SDL_GetCurrentVideoDriver() : NULL)) {
            break;
        }
        if (up) {
            SDL_QuitSubSystem(SDL_INIT_VIDEO);
            up = false;
        }
        onRoute = card_route_before_video();
    }
    if (!up) {
        if (onRoute) {
            /* SDL did not start on the route's connection (the route is given
               up and kept so): the order the start has without it */
            ico_diag_log("window: start: SDL's video did not start on the route's connection; the "
                         "usual order follows");
        }
        usual = order_again(0, usual);
        up = video_try(usual, NULL);
    }
    end_watch_sdl_after();
    if (up) {
        start_guard_up(SDL_GetCurrentVideoDriver(), NULL);
    }
    return up;
}
