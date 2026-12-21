/*
 * port/diagnose/dg_main.c
 *
 * ico_pc_diagnose: the diagnostic program for Linux (docs/port/DIAGNOSE.md;
 * the player's page docs/DIAGNOSE.md).
 *
 * Started once with no arguments (a double-click, or ./ico_pc_diagnose in a
 * Terminal), it examines the system by itself in about two minutes, shows
 * its progress in a small window when one opens and on the terminal, and
 * leaves one report file beside itself.  It needs no game data, installs
 * nothing, asks nothing, runs no privileged command and uses no network.
 *
 * The parent only reads files and starts children: every probe that loads
 * a graphics driver or a window system's library runs in a child of its own
 * with a time limit (dg_child.h), one after the other, so the checks are
 * gentle and one bad driver cannot stop the others.  The report is written
 * as it goes (dg_report.h); the summary is put at its top at the end
 * (dg_verdict.h).
 *
 * The same program is the children: DG_CHILD_ENV names the probe.
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE /* pipe2, CPU_COUNT, dladdr, nftw's FTW_DEPTH, setenv */
#endif
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <ftw.h>
#include <limits.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "dg_child.h"
#include "dg_probe.h"
#include "dg_report.h"
#include "dg_system.h"
#include "dg_verdict.h"
#include "end_watch.h"
#include "ico_version.h"
#include "start_guard.h"
#include "win_bridge.h"

#define DG_PROGRESS_LINES 24
#define DG_AUDIO_DRIVERS 4

typedef struct Main {
    char self[PATH_MAX];
    char work[PATH_MAX];
    char progress[PATH_MAX + 32];
    char mesaCache[PATH_MAX + 32];
    DgReport rep;
    int haveReport;
    double t0;
    char lines[DG_PROGRESS_LINES][96];
    int nlines;
    char title[160];
    pid_t window;
    char bridgeLog[PATH_MAX + 32]; /* the check's own bridge instance's lines ("" none) */
    size_t bridgeLogAt;            /* how much of it the report holds */
    int windowShown; /* its window was shown and its process is there (window_state) */
    double took;     /* the check's time as the report's head gives it, s (0 not yet) */
} Main;

static Main g;

static double now_s(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

/* the progress file the window reads: the title, then the last lines */
static void progress_file(int end)
{
    char tmp[PATH_MAX + 48];
    FILE *f;
    if (g.progress[0] == '\0') {
        return;
    }
    snprintf(tmp, sizeof tmp, "%s.new", g.progress);
    f = fopen(tmp, "w");
    if (f == NULL) {
        return;
    }
    fprintf(f, "%s\n", g.title);
    for (int i = 0; i < g.nlines; i++) {
        fprintf(f, "%s\n", g.lines[i]);
    }
    if (end) {
        fprintf(f, "@@end\n");
    }
    fclose(f);
    (void)rename(tmp, g.progress);
}

/* one progress line: the terminal, and the window (cut to its width) */
#if defined(__GNUC__)
__attribute__((format(printf, 1, 2)))
#endif
static void say(const char *fmt, ...)
{
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    (void)vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    printf("[%4.0f s] %s\n", now_s() - g.t0, buf);
    fflush(stdout);
    if (g.nlines == DG_PROGRESS_LINES) {
        memmove(g.lines[0], g.lines[1], sizeof g.lines[0] * (DG_PROGRESS_LINES - 1));
        g.nlines--;
    }
    snprintf(g.lines[g.nlines++], sizeof g.lines[0], "%3.0f s  %.56s", now_s() - g.t0, buf);
    progress_file(0);
}

/* --- the children -------------------------------------------------------- */

/* extra: more "NAME=VALUE" for the child (NULL-ended, four at most; NULL
   none); wrap: a program and its arguments the child is started through
   (NULL-ended, six at most; NULL none), this program's path after them */
static void run_probe_ex(const char *probe, const char *video, const char *api, double firstLimit,
                         DgChildResult *res, char *const *extra, char *const *wrap)
{
    char e1[96], e2[96], e3[96], e4[PATH_MAX + 64];
    char *argv[8];
    char *envSet[10];
    int na = 0;
    for (int i = 0; wrap != NULL && wrap[i] != NULL && na < 6; i++) {
        argv[na++] = wrap[i];
    }
    argv[na++] = g.self;
    argv[na] = NULL;
    static char *const drop[] = {"ICO_RD_RATECARD", "ICO_RATECARD_FILE", "ICO_RHI_BACKEND",
                                 DG_PROGRESS_ENV, NULL};
    int n = 0;
    snprintf(e1, sizeof e1, DG_CHILD_ENV "=%s", probe);
    envSet[n++] = e1;
    if (video != NULL) {
        snprintf(e2, sizeof e2, DG_VIDEO_ENV "=%s", video);
        envSet[n++] = e2;
    }
    if (api != NULL) {
        snprintf(e3, sizeof e3, DG_API_ENV "=%s", api);
        envSet[n++] = e3;
    }
    /* Mesa's shader cache in the check's own folder (deleted at the end):
       nothing is left in the player's caches */
    (void)dg_child_cache_var(g.mesaCache, e4, sizeof e4);
    envSet[n++] = e4;
    for (int i = 0; extra != NULL && extra[i] != NULL && i < 4; i++) {
        envSet[n++] = extra[i];
    }
    envSet[n] = NULL;
    DgChildSpec spec;
    memset(&spec, 0, sizeof spec);
    spec.argv = argv;
    spec.envSet = envSet;
    spec.envDrop = drop;
    spec.firstLimitS = firstLimit;
    spec.graceS = 2.0;
    spec.stuckS = 5.0;
    if (dg_child_run(&spec, res) != 0) {
        say("%s: the check could not start (%s)", probe, res->notRun);
    }
}

static void run_probe(const char *probe, const char *video, const char *api, double firstLimit,
                      DgChildResult *res)
{
    run_probe_ex(probe, video, api, firstLimit, res, NULL, NULL);
}

/* path with the home folder as "~" (the Terminal's text may be pasted into
   an issue; the folder's name is the user's): out */
static const char *home_short(const char *path, char *out, size_t size)
{
    const char *home = getenv("HOME");
    const size_t n = home != NULL ? strlen(home) : 0;
    if (n > 1 && strncmp(path, home, n) == 0 && (path[n] == '/' || path[n] == '\0')) {
        snprintf(out, size, "~%s", path + n);
    } else {
        snprintf(out, size, "%s", path);
    }
    return out;
}

/* the child's results and text into the report */
static void report_child(const char *title, const DgChildResult *res)
{
    char words[800];
    if (!g.haveReport) {
        return;
    }
    (void)dg_child_end_words(res, words, sizeof words);
    dg_report_line(&g.rep, "-- %s: %s", title, words);
    for (int i = 0; i < res->nkv; i++) {
        dg_report_line(&g.rep, "   %s: %s", res->kv[i].key, res->kv[i].val);
    }
    if (res->text != NULL && res->text[0] != '\0') {
        dg_report_line(&g.rep, "   its own lines (%zu bytes%s):", res->textLen,
                       res->dropped ? ", part of the middle left out" : "");
        const char *p = res->text;
        while (*p != '\0') {
            const size_t len = strcspn(p, "\n");
            dg_report_line(&g.rep, "   | %.*s", (int)len, p);
            p += len;
            if (*p == '\n') {
                p++;
            }
        }
    }
    dg_report_sync(&g.rep);
}

/* the end in a few words, for the progress line */
static const char *short_end(const DgChildResult *res, char *buf, size_t size)
{
    const char *f = dg_child_get(res, "fail");
    if (res->end == DG_END_EXIT && res->status == 0) {
        snprintf(buf, size, "done (%.1f s)", res->secs);
    } else if (res->end == DG_END_SIGNAL) {
        snprintf(buf, size, "ended by %s (%.1f s)", dg_signal_name(res->sig), res->secs);
    } else if (res->end == DG_END_LIMIT || res->end == DG_END_STUCK) {
        snprintf(buf, size, "no answer at %s (stopped, %.0f s)",
                 res->stage[0] != '\0' ? res->stage : "its start", res->secs);
    } else if (res->end == DG_END_EXIT && f != NULL) {
        snprintf(buf, size, "failed: %.200s", f);
    } else if (res->end == DG_END_EXIT && res->nkv > 0) {
        snprintf(buf, size, "failed: %.200s", res->kv[res->nkv - 1].val);
    } else if (res->end == DG_END_EXIT) {
        snprintf(buf, size, "failed (status %d)", res->status);
    } else {
        snprintf(buf, size, "not run");
    }
    return buf;
}

static double kv_num(const DgChildResult *r, const char *key)
{
    const char *v = dg_child_get(r, key);
    if (v == NULL || strncmp(v, "not", 3) == 0) {
        return 0.0;
    }
    return atof(v);
}

static DgStep step_of(const char *s)
{
    static const char *const names[] = {"",          "video",    "window",  "device",
                                        "presented", "renderer", "measured"};
    if (s == NULL) {
        return DG_STEP_NONE;
    }
    for (int i = 0; i < (int)(sizeof names / sizeof names[0]); i++) {
        if (strcmp(s, names[i]) == 0) {
            return (DgStep)i;
        }
    }
    return DG_STEP_NONE;
}

/* the first line of a graphics driver that refused, from a child's text */
static void driver_words(const char *text, char *out, size_t size)
{
    static const char *const pats[] = {
        "MESA-LOADER", "libEGL warning", "libEGL error", "failed to load driver",
        "MESA: error", "virgl",          "vn_",          "DRI3",
        "ZINK",        "glx: failed",    "radv",         "ANV"};
    if (out[0] != '\0' || text == NULL) {
        return;
    }
    for (const char *p = text; *p != '\0';) {
        const size_t len = strcspn(p, "\n");
        for (size_t k = 0; k < sizeof pats / sizeof pats[0]; k++) {
            const char *hit = strstr(p, pats[k]);
            if (hit != NULL && hit < p + len) {
                snprintf(out, size, "%.*s", (int)(len < 300 ? len : 300), p);
                return;
            }
        }
        p += len;
        if (*p == '\n') {
            p++;
        }
    }
}

static void fill_combo(DgCombo *c, const DgChildResult *res)
{
    const char *sw = dg_child_get(res, "software");
    const char *dev = dg_child_get(res, "device");
    const char *fail = dg_child_get(res, "fail");
    memset(c, 0, sizeof *c);
    c->ran = res->end != DG_END_NOT_RUN;
    c->reached = step_of(dg_child_get(res, "step"));
    c->software = sw != NULL ? atoi(sw) : -1;
    snprintf(c->device, sizeof c->device, "%s", dev != NULL ? dev : "");
    c->texaNs = kv_num(res, "rc_texa");
    c->shadeNs = kv_num(res, "rc_shade");
    c->rcTotalMs = kv_num(res, "ratecard_ms");
    c->presentMs = kv_num(res, "picture_ms");
    if (c->presentMs <= 0.0) {
        c->presentMs = kv_num(res, "present_bare_ms");
    }
    c->endSig = res->end == DG_END_SIGNAL ? res->sig : 0;
    c->endLimit = res->end == DG_END_LIMIT || res->end == DG_END_STUCK;
    if (fail != NULL) {
        snprintf(c->failWords, sizeof c->failWords, "%s", fail);
    } else if (!(res->end == DG_END_EXIT && res->status == 0)) {
        (void)dg_child_end_words(res, c->failWords, sizeof c->failWords);
    }
}

/* --- the progress window ------------------------------------------------- */

static void window_start(void)
{
    char e1[64], e2[PATH_MAX + 64], e3[64];
    char *argv[2] = {g.self, NULL};
    pid_t pid;
    snprintf(e1, sizeof e1, DG_CHILD_ENV "=window");
    snprintf(e2, sizeof e2, DG_PROGRESS_ENV "=%s", g.progress);
    /* Where SDL shows the window's surface through OpenGL (Wayland: it has
       no surface of shared memory of its own), Mesa would make its shader
       cache in the player's ~/.cache.  This process keeps none: it outlives
       the work folder by two minutes, so a cache there would be written to
       after the folder's removal. */
    (void)dg_child_cache_var(NULL, e3, sizeof e3);
    char *envSet[] = {e1, e2, e3, NULL};
    pid = fork();
    if (pid == 0) {
        /* its own session: it may outlive the check for a while (it closes
           by itself), and a terminal's Ctrl-C ends it with the check */
        struct sigaction dfl;
        memset(&dfl, 0, sizeof dfl);
        dfl.sa_handler = SIG_DFL;
        for (int sig = 1; sig < 65; sig++) {
            (void)sigaction(sig, &dfl, NULL);
        }
        const int nul = open("/dev/null", O_RDWR | O_CLOEXEC);
        if (nul >= 0) {
            (void)dup2(nul, 0);
            (void)dup2(nul, 1);
            (void)dup2(nul, 2);
        }
        /* the parent's environment with the two variables added */
        size_t n = 0;
        for (char **e = environ; e != NULL && *e != NULL; e++) {
            n++;
        }
        char **env = calloc(n + 4, sizeof *env);
        if (env == NULL) {
            _exit(127);
        }
        n = 0;
        for (char **e = environ; e != NULL && *e != NULL; e++) {
            /* the variables set here once each */
            if (strncmp(*e, "MESA_SHADER_CACHE_", 18) != 0) {
                env[n++] = *e;
            }
        }
        env[n++] = envSet[0];
        env[n++] = envSet[1];
        env[n++] = envSet[2];
        env[n] = NULL;
        execve(g.self, argv, env);
        _exit(127);
    }
    g.window = pid > 0 ? pid : 0;
}

/* what is known of the progress window at the check's end: its process
   (running, or how it ended) and its marks (dg_probe.h): the summary's
   words are dg_window_words'.  A helper whose window system's start never
   returned is ended here: it would wait there for good, one more with every
   run of the check. */
static const char *window_state(char *buf, size_t size)
{
    DgWindowFacts w;
    int status = 0;
    memset(&w, 0, sizeof w);
    w.mark = DG_WINDOW_MARK_UNKNOWN;
    if (g.progress[0] != '\0') {
        char path[sizeof g.progress + 16], text[512];
        FILE *f;
        snprintf(path, sizeof path, "%s" DG_WINDOW_MARKS_SUFFIX, g.progress);
        w.mark = DG_WINDOW_MARK_NONE;
        f = fopen(path, "r");
        if (f != NULL) {
            while (fgets(text, sizeof text, f) != NULL) {
                text[strcspn(text, "\n")] = '\0';
                if (strncmp(text, "video", 5) == 0) {
                    w.mark = DG_WINDOW_MARK_VIDEO;
                    snprintf(w.driver, sizeof w.driver, "%.20s", text[5] == ' ' ? text + 6 : "");
                } else if (strcmp(text, "window") == 0) {
                    w.mark = DG_WINDOW_MARK_WINDOW;
                } else if (strcmp(text, "shown") == 0) {
                    w.mark = DG_WINDOW_MARK_SHOWN;
                }
            }
            fclose(f);
        }
    }
    if (g.window > 0) {
        w.started = 1;
        const pid_t r = waitpid(g.window, &status, WNOHANG);
        if (r == 0) {
            w.alive = 1;
            if (w.mark == DG_WINDOW_MARK_NONE) {
                (void)kill(g.window, SIGKILL);
                (void)waitpid(g.window, &status, 0);
                g.window = -1;
                w.ended = 1;
            }
        } else {
            g.window = -1;
            w.exitStatus = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
            w.sig = WIFSIGNALED(status) ? WTERMSIG(status) : 0;
        }
    }
    g.windowShown = w.mark >= DG_WINDOW_MARK_SHOWN && w.alive;
    (void)dg_window_words(&w, buf, size);
    return buf;
}

/* --- the work folder ----------------------------------------------------- */

static int rm_one(const char *path, const struct stat *st, int flag, struct FTW *ftw)
{
    (void)st;
    (void)flag;
    (void)ftw;
    return remove(path);
}

static void work_remove(void)
{
    if (g.work[0] != '\0') {
        (void)nftw(g.work, rm_one, 16, FTW_DEPTH | FTW_PHYS);
    }
}

/* a stop by the terminal (Ctrl-C) or the system: the child running ends
   with the check, the report keeps what it holds, the work folder goes */
static void on_stop(int sig)
{
    static const char line[] =
        "\n== The check was stopped before its end (by the terminal or the system): the report "
        "holds what was found until then\n";
    const long pid = dg_child_pid;
    if (pid > 0) {
        (void)kill((pid_t)-pid, SIGKILL);
    }
    if (g.haveReport && g.rep.fd >= 0) {
        if (write(g.rep.fd, line, sizeof line - 1) < 0) {
            /* nothing to do about it in a signal handler */
        }
    }
    (void)sig;
    _exit(130);
}

/* --- the checks ---------------------------------------------------------- */

/* "X11 with OpenGL ES" */
static void combo_title(int v, int a, char *out, size_t size)
{
    snprintf(out, size, "%s with %s", dg_video_pretty(v), dg_api_pretty(a));
}

static int open_report(const char *stamp)
{
    char exe[PATH_MAX], name[96];
    const char *home = getenv("HOME");
    char cwd[PATH_MAX];
    const char *dirs[3];
    int n = 0;
    struct tm tm;
    const time_t t = time(NULL);
    localtime_r(&t, &tm);
    (void)dg_report_name(&tm, name, sizeof name);
    (void)stamp;
    snprintf(exe, sizeof exe, "%s", g.self);
    char *slash = strrchr(exe, '/');
    if (slash != NULL) {
        *slash = '\0';
        dirs[n++] = exe;
    }
    if (home != NULL && home[0] == '/') {
        dirs[n++] = home;
    }
    if (getcwd(cwd, sizeof cwd) != NULL) {
        dirs[n++] = cwd;
    }
    for (int i = 0; i < n; i++) {
        if (dg_report_open(&g.rep, dirs[i], name) == 0) {
            snprintf(g.work, sizeof g.work, "%s/.ico-pc-diagnose-work-%s", dirs[i], name + 23);
            g.work[strlen(g.work) - 4] = '\0'; /* the stamp without ".txt" */
            if (i > 0) {
                say("The folder of this program is not writable; the report goes to %s", dirs[i]);
            }
            return 0;
        }
    }
    return -1;
}

static void child_section(const char *probe, const char *video, const char *title, double limit,
                          DgChildResult *res)
{
    char w[300];
    say("%s ...", title);
    run_probe(probe, video, NULL, limit, res);
    report_child(title, res);
    say("%s: %s", title, short_end(res, w, sizeof w));
}

/* --- ChromeOS's window bridge inside Linux (sommelier) -------------------- */

/* A system tool in a child with a time limit (dg_child.h), its lines into
   the report cut to 300 bytes each; a journal's lines without their host
   field (dg_journal_cut_host).  Only reads: "systemctl --user show" and
   "list-units", "journalctl --user -u <the bridge's units>".  0 when it ran
   to its end with status 0 (res filled either way; the caller frees it). */
static int run_tool(const char *title, char *const *argv, int journal, DgChildResult *res)
{
    static char *const paths[] = {"/usr/bin/", "/bin/", NULL};
    char exe[96], words[400];
    char *args[24];
    DgChildSpec spec;
    int n = 0;
    memset(res, 0, sizeof *res);
    exe[0] = '\0';
    for (int i = 0; paths[i] != NULL; i++) {
        snprintf(exe, sizeof exe, "%s%s", paths[i], argv[0]);
        if (access(exe, X_OK) == 0) {
            break;
        }
        exe[0] = '\0';
    }
    if (exe[0] == '\0') {
        if (g.haveReport) {
            dg_report_line(&g.rep, "-- %s: not run: this system has no %s", title, argv[0]);
        }
        return -2;
    }
    args[n++] = exe;
    for (int i = 1; argv[i] != NULL && n < 23; i++) {
        args[n++] = argv[i];
    }
    args[n] = NULL;
    memset(&spec, 0, sizeof spec);
    spec.argv = args;
    spec.firstLimitS = 8.0;
    spec.graceS = 1.0;
    spec.stuckS = 3.0;
    spec.keepBytes = 24 * 1024;
    if (dg_child_run(&spec, res) != 0) {
        if (g.haveReport) {
            dg_report_line(&g.rep, "-- %s: not run (%s)", title, res->notRun);
        }
        return -1;
    }
    if (g.haveReport) {
        (void)dg_child_end_words(res, words, sizeof words);
        if (journal) {
            /* its last line is a journal line too */
            char *last = strstr(words, "its last line: ");
            if (last != NULL) {
                (void)dg_journal_cut_host(last + 15);
            }
        }
        dg_report_line(&g.rep, "-- %s: %s", title, words);
        for (const char *p = res->text != NULL ? res->text : ""; *p != '\0';) {
            const size_t len = strcspn(p, "\n");
            if (len > 0) {
                char line[1024];
                /* the host field is among the first bytes; the cut to 300
                   comes after it is gone */
                snprintf(line, sizeof line, "%.*s", (int)(len < 1000 ? len : 1000), p);
                if (journal) {
                    (void)dg_journal_cut_host(line);
                }
                dg_report_line(&g.rep, "   | %.300s%s", line, strlen(line) > 300 ? " ..." : "");
            }
            p += len;
            if (*p == '\n') {
                p++;
            }
        }
        dg_report_sync(&g.rep);
    }
    return res->end == DG_END_EXIT && res->status == 0 ? 0 : -1;
}

/* What systemd's user manager says of the bridge's services and their last
   journal lines, each in a child with a limit (run_tool).  The services are
   two, sommelier@ for Wayland programs and sommelier-x@ for X11 programs,
   each named by the number of the display it serves ("Parent sommelier
   listening on socket wayland-%i",
   https://chromium.googlesource.com/chromiumos/containers/cros-container-guest-tools/+/HEAD/cros-sommelier/sommelier@.service;
   a second display, for low density, in
   https://chromium.googlesource.com/chromiumos/containers/cros-container-guest-tools/+/HEAD/cros-sommelier/sommelier.sh):
   displays 0 and 1 are asked about, the summary reads display 0's
   (DG_BRIDGE_UNITS).  Those units' own lines only: nothing else of the
   journal, and no other service (cros-garcon, read before, is ChromeOS's
   daemon for "application launching, accessibility, handling intents,
   opening files",
   https://chromium.googlesource.com/chromiumos/platform2/+/HEAD/vm_tools/README.md:
   not the window bridge, and its lines are about what the player started
   and opened).  Nothing is started, stopped or changed.

   The bridge's part of the check is this function and dg_bridge_write
   (dg_system.c: files and /proc); a further probe of the bridge is a row
   here or a child_section beside the call in dg_parent_main, its result a
   field of DgFacts and its sentence in dg_verdict.c's bridge_words. */
static void bridge_tools(DgFacts *facts)
{
    static char *const units[] = {"sommelier@0.service", "sommelier-x@0.service",
                                  "sommelier@1.service", "sommelier-x@1.service"};
    static const char step[] = "ChromeOS's window bridge (its services)";
    DgChildResult res;
    const double t0 = now_s();
    int answered = 1, noTool = 0;
    say("%s ...", step);
    for (size_t i = 0; i < sizeof units / sizeof units[0]; i++) {
        char title[96];
        char *argv[] = {"systemctl",
                        "--user",
                        "show",
                        "-p",
                        "LoadState,ActiveState,SubState,Result,NRestarts,ExecMainStatus,"
                        "ActiveEnterTimestamp,InactiveEnterTimestamp",
                        units[i],
                        NULL};
        snprintf(title, sizeof title, "systemctl --user show %s", units[i]);
        const int rc = run_tool(title, argv, 0, &res);
        if (rc == 0 && i < DG_BRIDGE_UNITS) {
            dg_unit_parse(res.text != NULL ? res.text : "", &facts->bridge[i]);
        }
        dg_child_free(&res);
        if (rc != 0 && i == 0) {
            answered = 0;
            noTool = rc == -2;
            break; /* no systemctl, or no user manager answers: once is enough */
        }
    }
    {
        char *argv[] = {"systemctl", "--user",     "list-units",  "sommelier*",
                        "--all",     "--no-pager", "--no-legend", NULL};
        (void)run_tool("systemctl --user list-units 'sommelier*' --all", argv, 0, &res);
        dg_child_free(&res);
    }
    {
        char *argv[] = {"journalctl", "--user", "-u",        units[0], "-u", units[1],
                        "-u",         units[2], "-u",        units[3], "-n", "40",
                        "--no-pager", "-o",     "short-iso", NULL};
        (void)run_tool("The bridge's services' last journal lines (journalctl --user, these "
                       "units only, without the host's name)",
                       argv, 1, &res);
        dg_child_free(&res);
    }
    if (answered) {
        say("%s: done (%.1f s)", step, now_s() - t0);
    } else {
        say("%s: %s (%.1f s)", step,
            noTool ? "not asked: this system has no systemctl"
                   : "no answer from the service manager",
            now_s() - t0);
    }
}

/* the check's own bridge instance's lines since the last call into the
   report, each under "bridge: its own line:" */
static void bridge_lines(void)
{
    FILE *f;
    char line[600];
    if (!g.haveReport || g.bridgeLog[0] == '\0' || (f = fopen(g.bridgeLog, "r")) == NULL) {
        return;
    }
    if (fseek(f, (long)g.bridgeLogAt, SEEK_SET) == 0) {
        while (fgets(line, sizeof line, f) != NULL) {
            g.bridgeLogAt += strlen(line);
            line[strcspn(line, "\r\n")] = '\0';
            if (line[0] != '\0') {
                dg_report_line(&g.rep, "bridge: the new instance's own line: %s", line);
            }
        }
    }
    fclose(f);
}

/* A window bridge of this check's own (win_bridge.h, what the game does on
   ChromeOS before SDL's video start): the session's Wayland socket and the
   X display asked over plain sockets with a limit, then a new sommelier
   instance on a socket of its own ("sommelier --parent", a child of this
   check with the user's rights, ended and collected before the return; no
   service and no other app's window is touched) asked the same way, and,
   when it answers, SDL's video start through it in a child.  The report
   then says whether ChromeOS itself answers a new bridge: by ChromeOS's
   source it cannot after Chrome restarted while Linux ran, and it can when
   only Linux's own bridge services have stopped.  When the session's own
   socket does not answer and the new instance does, the instance stays for
   the rest of the check and the Wayland rows go through it, as the game
   plays through its own (DgFacts.bridgeOwnUsed). */
static void bridge_own(DgFacts *facts)
{
    static const char step[] = "A window bridge of this check's own";
    const char *display = getenv("DISPLAY"), *wl = getenv("WAYLAND_DISPLAY");
    const char *rt = getenv("XDG_RUNTIME_DIR");
    char ws[600], xs[128], why[400] = "", old[128] = "";
    const double t0 = now_s();
    double secs = 0.0;
    WbSock w = WB_SOCK_NOT_SET, x = WB_SOCK_NOT_SET;
    say("%s ...", step);
    if (start_guard_wayland_socket(wl != NULL && wl[0] != '\0' ? wl : "wayland-0", rt, ws,
                                   sizeof ws) == 0) {
        w = win_bridge_probe_wayland(ws, WIN_BRIDGE_PROBE_MS, &secs);
    }
    dg_report_line(&g.rep,
                   "bridge: the session's Wayland socket, asked for its globals: it %s (%.2f s)",
                   win_bridge_sock_words(w), secs);
    secs = 0.0;
    if (display != NULL && start_guard_x_socket(display, xs, sizeof xs) == 0 && xs[0] != '\0') {
        x = win_bridge_probe_x(xs, WIN_BRIDGE_NEXT_MS, &secs);
    }
    dg_report_line(&g.rep,
                   "bridge: the X display's socket, asked for its connection setup: it %s (%.2f s)",
                   win_bridge_sock_words(x), secs);
    const double tSession = now_s() - t0;
    char prog[512];
    if (win_bridge_program_find(NULL, prog, sizeof prog)) {
        /* the instance's own lines (sommelier writes its notes and faults to
           its standard error, which is this check's) go to a file of the
           work folder for as long as it runs, and into the report from
           there (bridge_lines), not into the Terminal */
        int keepOut = -1, keepErr = -1, log = -1;
        if (g.work[0] != '\0') {
            snprintf(g.bridgeLog, sizeof g.bridgeLog, "%s/bridge-own.txt", g.work);
            log = open(g.bridgeLog, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0600);
        } else {
            log = open("/dev/null", O_WRONLY | O_CLOEXEC);
        }
        if (log >= 0) {
            fflush(stdout);
            fflush(stderr);
            keepOut = dup(1);
            keepErr = dup(2);
            if (keepOut < 0 || keepErr < 0 || dup2(log, 1) < 0 || dup2(log, 2) < 0) {
                /* as it was: the lines go to the Terminal */
            }
        }
        facts->bridgeOwn = (int)win_bridge_start(prog, rt, WIN_BRIDGE_NEXT_MS, why, sizeof why);
        if (keepOut >= 0) {
            (void)dup2(keepOut, 1);
            close(keepOut);
        }
        if (keepErr >= 0) {
            (void)dup2(keepErr, 2);
            close(keepErr);
        }
        if (log >= 0) {
            close(log);
        }
    } else {
        static const char *const places[] = WIN_BRIDGE_PROGRAM_PLACES;
        size_t at = 0;
        facts->bridgeOwn = (int)WB_PRIV_NO_PROGRAM;
        at += (size_t)snprintf(why, sizeof why, "looked for at");
        for (size_t i = 0; places[i] != NULL && at < sizeof why; i++) {
            at += (size_t)snprintf(why + at, sizeof why - at, "%s %s", i ? "," : "", places[i]);
        }
    }
    dg_report_line(&g.rep,
                   "bridge: a new bridge instance (%s --parent on a socket of "
                   "its own, started and ended by this check): %s%s%s",
                   prog[0] != '\0' ? prog : "sommelier",
                   win_bridge_private_words((WbPrivate)facts->bridgeOwn),
                   why[0] != '\0' ? ": " : "", why);
    facts->bridgeOwnVideo = -1;
    if (facts->bridgeOwn == (int)WB_PRIV_ANSWERS) {
        DgChildResult res;
        const char *drv;
        if (wl != NULL) {
            snprintf(old, sizeof old, "%s", wl);
        }
        (void)setenv("WAYLAND_DISPLAY", win_bridge_name(), 1);
        child_section("video", "cros",
                      "A new bridge instance: the game's window system start "
                      "through it",
                      20, &res);
        drv = dg_child_get(&res, "video_driver");
        facts->bridgeOwnVideo =
            res.end == DG_END_EXIT && res.status == 0 && drv != NULL && strcmp(drv, "wayland") == 0;
        dg_child_free(&res);
        /* the session's own socket does not answer and this one does: the
           game would play through its own bridge (start_guard_host.c), so
           the rows below are measured the same way, and the instance
           stays until the check's end (win_bridge_stop there and atexit) */
        facts->bridgeOwnUsed = facts->bridgeOwnVideo == 1 && w != WB_SOCK_ANSWERS;
        if (!facts->bridgeOwnUsed) {
            if (wl != NULL) {
                (void)setenv("WAYLAND_DISPLAY", old, 1);
            } else {
                (void)unsetenv("WAYLAND_DISPLAY");
            }
            win_bridge_stop();
        }
    }
    bridge_lines();
    dg_report_line(&g.rep, "bridge: a new bridge instance: opens the window system: %s",
                   facts->bridgeOwnVideo == 1   ? "yes"
                   : facts->bridgeOwnVideo == 0 ? "no"
                   : facts->bridgeOwn == (int)WB_PRIV_NO_PROGRAM
                       ? "not tried (there is no new instance: no bridge program was found)"
                   : facts->bridgeOwn == (int)WB_PRIV_NOT_STARTED
                       ? "not tried (the new instance did not start)"
                       : "not tried (it gave no answer)");
    if (facts->bridgeOwnUsed) {
        dg_report_line(&g.rep,
                       "bridge: the session's Wayland socket gave no answer and the new instance "
                       "does: every Wayland row below goes through it (WAYLAND_DISPLAY %s for "
                       "this check's children), as the game does by itself; it is ended with "
                       "this check",
                       win_bridge_name());
    }
    say("%s: the session's own sockets asked first (%.1f s); the new instance: %s (%.1f s)", step,
        tSession, win_bridge_private_words((WbPrivate)facts->bridgeOwn), now_s() - t0 - tSession);
}

/* --- the graphics chip through the device's primary node ------------------ */

static void kv_text(const DgChildResult *r, const char *key, char *out, size_t size)
{
    const char *v = dg_child_get(r, key);
    snprintf(out, size, "%s", v != NULL ? v : "");
}

static void fail_text(const DgChildResult *r, char *out, size_t size)
{
    const char *f = dg_child_get(r, "fail");
    out[0] = '\0';
    if (f != NULL) {
        snprintf(out, size, "%s", f);
    } else if (!(r->end == DG_END_EXIT && r->status == 0)) {
        (void)dg_child_end_words(r, out, size);
    }
}

static void fill_card_gl(DgCardGl *c, const DgChildResult *r)
{
    const char *step = dg_child_get(r, "step");
    const char *ok = dg_child_get(r, "needs_ok");
    memset(c, 0, sizeof *c);
    c->ran = r->end != DG_END_NOT_RUN;
    c->made = step != NULL && (strcmp(step, "context") == 0 || strcmp(step, "drawn") == 0);
    c->drawn = step != NULL && strcmp(step, "drawn") == 0;
    c->needsOk = ok != NULL ? atoi(ok) : -1;
    kv_text(r, "gl_renderer", c->renderer, sizeof c->renderer);
    c->reach = dg_reach_of(c->renderer);
    kv_text(r, "gl_version", c->version, sizeof c->version);
    kv_text(r, "needs_missing", c->needsMissing, sizeof c->needsMissing);
    c->texNs = kv_num(r, "draw_tex");
    c->shadeNs = kv_num(r, "draw_shade");
    c->read448Ms = kv_num(r, "read_448");
    c->readDispMs = kv_num(r, "read_display");
    fail_text(r, c->fail, sizeof c->fail);
}

static void fill_card_show(DgCardShow *c, const DgChildResult *r)
{
    const char *step = dg_child_get(r, "step");
    const char *shown = dg_child_get(r, "shown");
    memset(c, 0, sizeof *c);
    c->ran = r->end != DG_END_NOT_RUN;
    c->ok = step != NULL && strcmp(step, "shown") == 0;
    c->reach = dg_reach_of(dg_child_get(r, "gl_renderer"));
    if (shown == NULL || sscanf(shown, "%d of %d", &c->shown, &c->of) != 2) {
        c->shown = c->of = 0;
    }
    c->workMs = kv_num(r, "show_work_ms");
    c->drawMs = kv_num(r, "show_draw_ms");
    c->presentMs = kv_num(r, "show_present_ms");
    c->waitMs = kv_num(r, "show_wait_ms");
    {
        /* the size shown, or the size asked for when it failed before
           ("cardshow: x11 shm 960x720") */
        const char *sz = dg_child_get(r, "show_size"), *asked = dg_child_get(r, "cardshow");
        if (sz == NULL || sscanf(sz, "%dx%d", &c->w, &c->h) != 2) {
            c->w = c->h = 0;
            if (asked == NULL || sscanf(asked, "%*s %*s %dx%d", &c->w, &c->h) != 2) {
                c->w = c->h = 0;
            }
        }
    }
    fail_text(r, c->fail, sizeof c->fail);
}

static void fill_card_vk(DgCardVk *c, const DgChildResult *r)
{
    memset(c, 0, sizeof *c);
    c->ran = r->end != DG_END_NOT_RUN;
    c->devices = (int)kv_num(r, "vk_devices");
    kv_text(r, "vk_first", c->device, sizeof c->device);
    c->reach = dg_reach_of(c->device);
    fail_text(r, c->fail, sizeof c->fail);
}

/* whether a process of the session's window bridge (sommelier, Xwayland:
   this user's own processes) holds a node of /dev/dri open: 1, 0, -1 when
   none could be read.  /proc only; a line for each into the report. */
static int bridge_holds_node(void)
{
    DIR *d = opendir("/proc");
    struct dirent *e;
    int found = -1, any = 0;
    const long own = win_bridge_pid(); /* the check's own instance, -1 none */
    if (d == NULL) {
        return -1;
    }
    while ((e = readdir(d)) != NULL) {
        char path[320], comm[64] = "", held[200] = "";
        FILE *f;
        DIR *fds;
        struct dirent *fe;
        int readable = 0;
        if (e->d_name[0] < '0' || e->d_name[0] > '9') {
            continue;
        }
        snprintf(path, sizeof path, "/proc/%.20s/comm", e->d_name);
        f = fopen(path, "r");
        if (f == NULL) {
            continue;
        }
        if (fgets(comm, sizeof comm, f) == NULL) {
            comm[0] = '\0';
        }
        fclose(f);
        comm[strcspn(comm, "\n")] = '\0';
        if (strncmp(comm, "sommelier", 9) != 0 && strncmp(comm, "Xwayland", 8) != 0) {
            continue;
        }
        /* not the check's own instance nor a process it started (one for
           each client): the session's alone */
        if (own > 0) {
            char st[512] = "";
            long ppid = -1;
            const char *close;
            snprintf(path, sizeof path, "/proc/%.20s/stat", e->d_name);
            f = fopen(path, "r");
            if (f != NULL) {
                if (fgets(st, sizeof st, f) == NULL) {
                    st[0] = '\0';
                }
                fclose(f);
            }
            close = strrchr(st, ')');
            if (close == NULL || sscanf(close + 1, " %*c %ld", &ppid) != 1) {
                ppid = -1;
            }
            if (atol(e->d_name) == own || ppid == own) {
                if (g.haveReport) {
                    dg_report_line(&g.rep,
                                   "session: %s (process %.20s) is this check's own bridge "
                                   "instance or a process of it: not the session's",
                                   comm, e->d_name);
                }
                continue;
            }
        }
        any = 1;
        snprintf(path, sizeof path, "/proc/%.20s/fd", e->d_name);
        fds = opendir(path);
        while (fds != NULL && (fe = readdir(fds)) != NULL) {
            char link[320], to[128];
            ssize_t n;
            snprintf(link, sizeof link, "/proc/%.20s/fd/%.20s", e->d_name, fe->d_name);
            n = readlink(link, to, sizeof to - 1);
            if (n <= 0) {
                continue;
            }
            to[n] = '\0';
            readable = 1;
            if (strncmp(to, "/dev/dri/", 9) == 0 && strstr(held, to + 9) == NULL &&
                strlen(held) + strlen(to) + 2 < sizeof held) {
                strcat(held, held[0] != '\0' ? " " : "");
                strcat(held, to + 9);
            }
        }
        if (fds != NULL) {
            closedir(fds);
        }
        if (readable) {
            if (found < 0) {
                found = 0;
            }
            found |= held[0] != '\0';
        }
        if (g.haveReport) {
            dg_report_line(&g.rep, "session: %s (process %.20s) holds of /dev/dri: %s", comm,
                           e->d_name,
                           !readable         ? "not readable"
                           : held[0] != '\0' ? held
                                             : "nothing");
        }
    }
    closedir(d);
    if (!any) {
        if (g.haveReport) {
            dg_report_line(&g.rep, "session: no process of the session's window bridge "
                                   "(sommelier, Xwayland) is running");
        }
        return -2;
    }
    return found;
}

static void card_child(const char *probe, const char *video, const char *api, const char *title,
                       DgChildResult *res, char *const *extra, char *const *wrap)
{
    char w[300];
    say("%s ...", title);
    run_probe_ex(probe, video, api, 20, res, extra, wrap);
    report_child(title, res);
    say("%s: %s", title, short_end(res, w, sizeof w));
}

/* A row started through a bridge of the check's own: the process the check
   started and collected is the bridge program, the row's process its child.
   - The row ran to its last step and the bridge program then ended badly:
     the row worked; res is made the row's (ended by itself, status 0) and
     fault says how the bridge program ended ("" when it ended well), for
     the heading, the Terminal and the summary.
   - The row did not run to its end: the reason quoted is the last of its
     lines that names a failure (FATAL, ERROR, error, failed), where there
     is one, not the bridge program's last line whatever it says. */
static void bridge_row_end(DgChildResult *res, char *fault, size_t size)
{
    const char *step = dg_child_get(res, "step");
    const int done = step != NULL && strcmp(step, "measured") == 0;
    fault[0] = '\0';
    if (res->end == DG_END_NOT_RUN || (res->end == DG_END_EXIT && res->status == 0)) {
        return;
    }
    if (done) {
        if (res->end == DG_END_SIGNAL) {
            snprintf(fault, size, "%s", dg_signal_name(res->sig));
        } else if (res->end == DG_END_EXIT) {
            snprintf(fault, size, "status %d", res->status);
        } else {
            snprintf(fault, size, "ended by the check at its limit");
        }
        res->end = DG_END_EXIT;
        res->status = 0;
        res->sig = 0;
        return;
    }
    if (res->text != NULL) {
        static const char *const marks[] = {"FATAL", "ERROR", "error", "failed", "Failed"};
        const char *best = NULL;
        size_t bestLen = 0;
        for (const char *p = res->text; *p != '\0';) {
            const size_t len = strcspn(p, "\n");
            for (size_t k = 0; k < sizeof marks / sizeof marks[0]; k++) {
                const char *m = strstr(p, marks[k]);
                if (m != NULL && m < p + len) {
                    best = p;
                    bestLen = len;
                    break;
                }
            }
            p += len;
            if (*p == '\n') {
                p++;
            }
        }
        if (best != NULL) {
            snprintf(res->lastLine, sizeof res->lastLine, "%.*s",
                     (int)(bestLen < sizeof res->lastLine - 1 ? bestLen : sizeof res->lastLine - 1),
                     best);
        }
    }
}

static void bridge_row(const char *api, const char *title, DgCombo *combo, char *fault,
                       size_t faultSize, char *const *wrap)
{
    DgChildResult res;
    char w[300];
    say("%s ...", title);
    run_probe_ex("gfx", "wayland", api, 20, &res, NULL, wrap);
    bridge_row_end(&res, fault, faultSize);
    report_child(title, &res);
    if (fault[0] != '\0') {
        if (g.haveReport) {
            dg_report_line(&g.rep,
                           "   after the row: the row ran to its last step and its process "
                           "ended; the bridge program it ran through then ended with a fault "
                           "(%s). The heading above is the row's own end.",
                           fault);
        }
        say("%s: done (%.1f s); the bridge program ended with a fault after it (%s)", title,
            res.secs, fault);
    } else {
        say("%s: %s", title, short_end(&res, w, sizeof w));
    }
    fill_combo(combo, &res);
    dg_child_free(&res);
}

/* The probes of dg_probe_card.c, one child after the other, where the
   render node does not open for this user and a primary node does: on the
   node (OpenGL, OpenGL ES, each with the same test drawn by the processor),
   its pictures in a window (shared memory on X11 and Wayland, without a
   copy on Wayland), a window bridge of the check's own told to use the node
   with the game's renderer through it, and Mesa's Vulkan driver for the
   virtual GPU as the system is and with the node in the render node's
   place for the child alone.  displayW by displayH: the display's size the
   rows before read (0: not known). */
static void card_section(DgCard *card, int displayW, int displayH, int xDri3, int ownBridge)
{
    static char sizeVar[64], nsVar[96], icdVar[96], icdVar2[96], vnVar[32];
    static const char icd[] = "/usr/share/vulkan/icd.d/virtio_icd.json";
    char node[64] = "";
    DgChildResult res;
    char *sizeEnv[2] = {NULL, NULL};
    memset(card, 0, sizeof *card);
    card->ns = -1;
    card->xDri3 = xDri3;
    card->bridgeHolds = -1;
    card->ownBridge = ownBridge;
    {
        const int fd = dg_card_node_open(node, sizeof node);
        if (fd < 0) {
            return;
        }
        close(fd);
    }
    card->tried = 1;
    snprintf(card->node, sizeof card->node, "%s", node);
    if (g.haveReport) {
        dg_report_section(&g.rep,
                          "E. The graphics chip through the graphics device's primary node");
        dg_report_line(&g.rep,
                       "The render node does not open for this user and %s does: each check "
                       "below tries one way to the graphics chip through it. Nothing on the "
                       "system is changed and no rights are asked for.",
                       node);
    }
    card->bridgeHolds = bridge_holds_node();
    if (displayW > 0 && displayH > 0) {
        snprintf(sizeVar, sizeof sizeVar, DG_SIZE_ENV "=%dx%d", displayW, displayH);
        sizeEnv[0] = sizeVar;
    }
    card_child("card", "card", "opengl", "The primary node: OpenGL on it", &res, sizeEnv, NULL);
    fill_card_gl(&card->gl, &res);
    dg_child_free(&res);
    card_child("card", "soft", "opengl", "The same test drawn by the processor: OpenGL", &res,
               sizeEnv, NULL);
    fill_card_gl(&card->softGl, &res);
    dg_child_free(&res);
    card_child("card", "card", "opengles", "The primary node: OpenGL ES on it", &res, sizeEnv,
               NULL);
    fill_card_gl(&card->gles, &res);
    dg_child_free(&res);
    card_child("card", "soft", "opengles", "The same test drawn by the processor: OpenGL ES", &res,
               sizeEnv, NULL);
    fill_card_gl(&card->softGles, &res);
    dg_child_free(&res);
    /* the pictures in a window: at the game's window size, then at the
       display's (the presenting's cost grows with the picture: on X11
       without DRI3 every picture goes through the X server and the bridge
       as bytes) */
    for (int k = 0; k < 2 && (card->gl.made || card->gles.made); k++) {
        char title[160];
        char **env = k ? sizeEnv : NULL;
        const char *at = k ? "the display's size" : "the game's window size";
        if (k == 1 && sizeEnv[0] == NULL) {
            break;
        }
        snprintf(title, sizeof title,
                 "The primary node: its pictures in an X11 window (shared memory, %s)", at);
        card_child("cardshow", "x11", "shm", title, &res, env, NULL);
        fill_card_show(&card->shmX[k], &res);
        dg_child_free(&res);
        snprintf(title, sizeof title,
                 "The primary node: its pictures in a Wayland window (shared memory, %s)", at);
        card_child("cardshow", "wayland", "shm", title, &res, env, NULL);
        fill_card_show(&card->shmWl[k], &res);
        dg_child_free(&res);
        snprintf(title, sizeof title,
                 "The primary node: its pictures in a Wayland window (no copy, %s)", at);
        card_child("cardshow", "wayland", "dmabuf", title, &res, env, NULL);
        fill_card_show(&card->dmabufWl[k], &res);
        dg_child_free(&res);
    }
    /* A bridge of the check's own told to use the node: one sommelier with
       the child as its only program (it hands the child its Wayland
       connection as WAYLAND_SOCKET and ends with it).  Not "--parent": the
       parent does not hand --force-drm-device on to the process it starts
       for each program (sommelier.cc, the arguments it forwards), and
       without the option sommelier looks for render nodes only
       (virtualization/virtgpu_channel.cc open_virtgpu:
       https://chromium.googlesource.com/chromiumos/platform2/+/HEAD/vm_tools/sommelier/). */
    static char bridgeProg[512];
    if (win_bridge_program_find(NULL, bridgeProg, sizeof bridgeProg)) {
        static char devArg[96];
        char *wrap[] = {bridgeProg, devArg, (char *)"--enable-linux-dmabuf",
                        (char *)"--stable-scaling", NULL};
        snprintf(devArg, sizeof devArg, "--force-drm-device=%s", node);
        card->bridge = 1;
        bridge_row("opengl",
                   "A second bridge of this check's own on the primary node: Wayland with OpenGL",
                   &card->bridgeGl, card->bridgeFault[0], sizeof card->bridgeFault[0], wrap);
        bridge_row("opengles",
                   "A second bridge of this check's own on the primary node: Wayland with OpenGL "
                   "ES",
                   &card->bridgeGles, card->bridgeFault[1], sizeof card->bridgeFault[1], wrap);
    } else if (g.haveReport) {
        dg_report_line(&g.rep,
                       "-- A second bridge of this check's own on the primary node: not run: "
                       "no bridge program (sommelier) was found on this system");
    }
    /* Mesa's Vulkan driver for the virtual GPU with its own file alone,
       and its own start-up words (VN_DEBUG=init) */
    snprintf(icdVar, sizeof icdVar, "VK_DRIVER_FILES=%s", icd);
    snprintf(icdVar2, sizeof icdVar2, "VK_ICD_FILENAMES=%s", icd);
    snprintf(vnVar, sizeof vnVar, "VN_DEBUG=init");
    {
        char *env[] = {icdVar, icdVar2, vnVar, NULL};
        card_child("venus", NULL, NULL, "Vulkan's driver for the virtual graphics chip, alone",
                   &res, env, NULL);
        fill_card_vk(&card->venus, &res);
        dg_child_free(&res);
    }
    if (access("/dev/dri/renderD128", F_OK) == 0) {
        char *env[] = {icdVar, icdVar2, vnVar, nsVar, NULL};
        const char *ns;
        snprintf(nsVar, sizeof nsVar, DG_NS_ENV "=%s", node);
        card_child("venus", NULL, NULL,
                   "The same with the primary node in the render node's place for that process",
                   &res, env, NULL);
        ns = dg_child_get(&res, "ns");
        card->ns = ns != NULL && strcmp(ns, "entered") == 0;
        kv_text(&res, "ns_fail", card->nsWhy, sizeof card->nsWhy);
        fill_card_vk(&card->venusNs, &res);
        dg_child_free(&res);
        if (card->ns == 1 && card->venusNs.devices > 0) {
            /* Mesa's driver for the virtual GPU alone here too: with every
               driver listed the game's pick could be the processor's */
            char *env2[] = {nsVar, icdVar, icdVar2, NULL};
            static const char *const videos[DG_VIDEOS] = {"x11", "wayland"};
            for (int v = DG_VIDEOS - 1; v >= 0; v--) {
                char title[120];
                snprintf(title, sizeof title,
                         "The game's Vulkan renderer with the node so placed: %s",
                         dg_video_pretty(v));
                card_child("gfx", videos[v], "vulkan", title, &res, env2, NULL);
                fill_combo(&card->nsVk[v], &res);
                dg_child_free(&res);
            }
        }
    }
}

/* the X server's or the Wayland compositor's probe as the summary's fact:
   its connection and answer (the stages "connect", "extensions" and
   "globals"; an end in "library" says nothing of the window system) */
static int answer_of(const DgChildResult *res)
{
    const int inSession = strcmp(res->stage, "connect") == 0 ||
                          strcmp(res->stage, "extensions") == 0 ||
                          strcmp(res->stage, "globals") == 0;
    if (res->end == DG_END_EXIT && res->status == 0) {
        return DG_ANSWER_YES;
    }
    if (!inSession) {
        return DG_ANSWER_UNKNOWN;
    }
    if (res->end == DG_END_LIMIT || res->end == DG_END_STUCK) {
        return DG_ANSWER_SILENT;
    }
    return res->end == DG_END_EXIT ? DG_ANSWER_NO : DG_ANSWER_UNKNOWN;
}

int dg_parent_main(void)
{
    DgSysFacts sys;
    DgFacts facts;
    DgChildResult res;
    static DgChildResult audio[DG_AUDIO_DRIVERS];
    static char head[24 * 1024];
    char brief[256], w[400];
    struct sigaction sa;
    static DgCard card;
    int xDri3 = -1, displayW = 0, displayH = 0;

    memset(&g, 0, sizeof g);
    memset(&sys, 0, sizeof sys);
    memset(&facts, 0, sizeof facts);
    g.t0 = now_s();
    signal(SIGPIPE, SIG_IGN);
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_stop;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGHUP, &sa, NULL);
    {
        const ssize_t n = readlink("/proc/self/exe", g.self, sizeof g.self - 1);
        if (n <= 0) {
            fprintf(stderr,
                    "ico_pc_diagnose: this program's own path is not readable (/proc/self/exe)\n");
            return 1;
        }
        g.self[n] = '\0';
    }
    snprintf(g.title, sizeof g.title, "ICO PC diagnostic %s: checking this system",
             ICO_VERSION_LABEL[0] != '\0' ? ICO_VERSION_LABEL : "(development build)");
    printf("%s\n", g.title);
    printf(
        "It looks at the graphics and sound of this system for about two minutes, then writes a\n"
        "report file beside itself. Nothing is installed or changed, nothing is sent anywhere,\n"
        "and no game data is needed. You do not need to do anything until it says it is done.\n");
    fflush(stdout);
    if (open_report(NULL) == 0) {
        g.haveReport = 1;
        /* the report's own folder is often under the home folder, and so
           are the paths a driver may name: no line of the report carries
           the home folder's path (it holds the user's name) */
        dg_report_hide_home(&g.rep, getenv("HOME"));
        if (mkdir(g.work, 0700) == 0) {
            snprintf(g.progress, sizeof g.progress, "%s/progress.txt", g.work);
            snprintf(g.mesaCache, sizeof g.mesaCache, "%s/mesa-cache", g.work);
        } else {
            g.work[0] = '\0';
        }
        say("The report: %s", home_short(g.rep.path, (char[PATH_MAX + 8]){0}, PATH_MAX + 8));
    } else {
        say("No folder to write the report in (this program's, the home folder, the current one): "
            "the results are only on this terminal");
    }
    progress_file(0);
    window_start();
    dg_system_brief(brief, sizeof brief);
    say("System: %s", brief);

    if (g.haveReport) {
        dg_report_line(&g.rep, "program: ico_pc_diagnose %s; started %ld (seconds since 1970, UTC)",
                       ICO_VERSION_LABEL, (long)time(NULL));
    }
    /* A: the system */
    say("Reading the system's facts ...");
    if (g.haveReport) {
        dg_system_write(&g.rep, &sys);
        dg_access_write(&g.rep, &sys);
    } else {
        DgReport none;
        memset(&none, 0, sizeof none);
        none.fd = -1;
        dg_system_write(&none, &sys);
        dg_access_write(&none, &sys);
    }
    say("Graphics device: %s", ico_gpu_access_summary(&sys.access, w, sizeof w));
    /* ChromeOS's window bridge: what the files and /proc show, then
       systemd's own words (children with a limit) */
    {
        DgReport none;
        memset(&none, 0, sizeof none);
        none.fd = -1;
        dg_bridge_write(g.haveReport ? &g.rep : &none, &sys);
    }
    if (sys.access.cros) {
        bridge_tools(&facts);
        bridge_own(&facts);
    }

    /* B: the probes of the device and the window systems */
    child_section("drm", NULL, "The graphics device's kernel driver", 10, &res);
    {
        const char *d = dg_child_get(&res, "render_driver");
        const char *caps = dg_child_get(&res, "capsets");
        snprintf(facts.drmDriver, sizeof facts.drmDriver, "%s", d != NULL ? d : sys.renderDriver);
        facts.venus = caps == NULL ? -1 : strstr(caps, "venus") != NULL;
        facts.virgl = caps == NULL ? sys.virgl : strstr(caps, "virgl") != NULL;
    }
    dg_child_free(&res);
    child_section("x11", NULL, "The X server", 10, &res);
    facts.xAnswer = answer_of(&res);
    for (int i = 0; i < res.nkv; i++) {
        if (strcmp(res.kv[i].key, "x11_has") == 0 && strncmp(res.kv[i].val, "DRI3 ", 5) == 0) {
            xDri3 = strcmp(res.kv[i].val + 5, "yes") == 0;
        }
    }
    dg_child_free(&res);
    child_section("wayland", NULL, "The Wayland compositor", 10, &res);
    facts.wlAnswer = answer_of(&res);
    dg_child_free(&res);
    child_section("libs", NULL, "The graphics and sound libraries", 20, &res);
    if (res.end != DG_END_EXIT) {
        char e[240];
        (void)dg_child_end_words(&res, e, sizeof e);
        snprintf(facts.shortStep, sizeof facts.shortStep,
                 "the graphics and sound libraries' step %s", e);
    }
    dg_child_free(&res);
    child_section("video", sys.access.cros ? "cros" : "other", "The game's own window system start",
                  20, &res);
    dg_child_free(&res);

    /* C: every window system with every graphics API */
    if (g.haveReport) {
        dg_report_section(&g.rep, "C. Each window system with each graphics API");
    }
    int saidSuspect[DG_VIDEOS][DG_APIS];
    memset(saidSuspect, 0, sizeof saidSuspect);
    for (int v = 0; v < DG_VIDEOS; v++) {
        int skip = 0;
        for (int a = 0; a < DG_APIS; a++) {
            char title[96];
            DgCombo *c = &facts.combo[v][a];
            combo_title(v, a, title, sizeof title);
            if (skip) {
                memset(c, 0, sizeof *c);
                snprintf(c->failWords, sizeof c->failWords,
                         "%s's start did not answer with Vulkan: not tried again",
                         dg_video_pretty(v));
                if (g.haveReport) {
                    dg_report_line(&g.rep, "-- %s: not run: %s", title, c->failWords);
                }
                say("%s: not tried (the window system did not answer before)", title);
                continue;
            }
            say("%s ...", title);
            run_probe("gfx", dg_video_name(v), dg_api_name(a), 20, &res);
            report_child(title, &res);
            if (displayW == 0) {
                const char *d = dg_child_get(&res, "display");
                if (d == NULL || sscanf(d, "%dx%d", &displayW, &displayH) != 2) {
                    displayW = displayH = 0;
                }
            }
            fill_combo(c, &res);
            driver_words(res.text, facts.driverWords, sizeof facts.driverWords);
            /* the summary's own judgement of the timers, over the rows so
               far: the Terminal says "speed unclear" where the table will */
            dg_verdict_check_timers(&facts);
            saidSuspect[v][a] = c->timerSuspect;
            (void)dg_combo_words(c, w, sizeof w);
            say("%s: %s", title, w);
            if (c->reached == DG_STEP_NONE && c->endLimit) {
                skip = 1; /* the window system hangs: once is enough */
            }
            dg_child_free(&res);
        }
    }

    /* a row judged before the one that gives it away ran: said again, as
       the table has it */
    dg_verdict_check_timers(&facts);
    for (int v = 0; v < DG_VIDEOS; v++) {
        for (int a = 0; a < DG_APIS; a++) {
            if (facts.combo[v][a].timerSuspect != saidSuspect[v][a]) {
                char title[96];
                combo_title(v, a, title, sizeof title);
                (void)dg_combo_words(&facts.combo[v][a], w, sizeof w);
                say("%s, with every row measured: %s", title, w);
            }
        }
    }

    /* D: the sound */
    if (g.haveReport) {
        dg_report_section(&g.rep, "D. Sound");
    }
    {
        static const char *const drivers[DG_AUDIO_DRIVERS] = {NULL, "pipewire", "pulseaudio",
                                                              "alsa"};
        for (int i = 0; i < DG_AUDIO_DRIVERS; i++) {
            char title[64];
            snprintf(title, sizeof title, "Sound (%s)",
                     drivers[i] != NULL ? drivers[i] : "SDL's own choice");
            child_section("audio", drivers[i], title, 15, &audio[i]);
        }
    }

    /* E: the graphics chip through the device's primary node, where the
       render node does not open for this user */
    if (!sys.access.opened) {
        card_section(&card, displayW, displayH, xDri3, facts.bridgeOwnUsed);
    }

    bridge_lines(); /* what the check's own bridge instance wrote since */

    /* the summary */
    facts.cros = sys.access.cros;
    facts.crosNew = sys.access.crosNew;
    facts.linuxVm = sys.wsl;
    facts.driDir = sys.access.driDir;
    facts.nodeExists = sys.access.nodeExists;
    facts.nodeOpens = sys.access.opened;
    facts.openErr = sys.access.openErr;
    facts.holds = sys.access.holds;
    facts.holdsKnown = sys.access.holdsKnown;
    facts.listed = sys.access.listed;
    snprintf(facts.nodeGroup, sizeof facts.nodeGroup, "%s", sys.access.nodeGroup);
    {
        struct stat st;
        if (stat("/dev/dri/renderD128", &st) == 0) {
            facts.nodeMode = (unsigned)st.st_mode & 07777u;
        }
    }
    facts.videoAsked = sys.videoAsked;
    facts.xSocket = sys.xSocket;
    facts.wlSocket = sys.wlSocket;
    facts.upS = sys.upS;
    facts.bridgeFiles = sys.bridgeFiles;
    facts.bridgeProcs = sys.bridgeProcs;
    facts.bridgeProcsHeld = sys.bridgeProcsHeld;
    {
        static char verdict[12288];
        size_t at = 0;
        const double took = g.took = now_s() - g.t0;
        facts.cardTried = card.tried;
        const size_t vlen = dg_verdict_text(&facts, verdict, sizeof verdict);
        (void)dg_card_text(&card, verdict + vlen, sizeof verdict - vlen);
        at += (size_t)snprintf(head + at, sizeof head - at,
                               "ICO PC diagnostic report (ico_pc_diagnose %s)\n"
                               "Attach this file to the issue. It holds facts about this "
                               "system's graphics and sound only: no game data, no files of "
                               "yours.\nThe check took %.0f s. %s\n\n== Summary\n%s",
                               ICO_VERSION_LABEL, took, brief, verdict);
        at += (size_t)snprintf(head + at, sizeof head - at,
                               "\nEach window system with each graphics API:\n");
        for (int v = 0; v < DG_VIDEOS; v++) {
            for (int a = 0; a < DG_APIS; a++) {
                (void)dg_combo_words(&facts.combo[v][a], w, sizeof w);
                at += (size_t)snprintf(head + at, sizeof head - at, "  %-8s %-10s %s\n",
                                       dg_video_pretty(v), dg_api_pretty(a), w);
                if (at >= sizeof head) {
                    at = sizeof head - 1;
                }
            }
        }
        {
            const char *drv = dg_child_get(&audio[0], "audio_driver");
            const char *op = dg_child_get(&audio[0], "opened");
            const char *f = dg_child_get(&audio[0], "fail");
            at += (size_t)snprintf(head + at, sizeof head - at, "Sound: %s%s%s%s%s\n",
                                   drv != NULL ? drv : "no driver started",
                                   op != NULL ? ", the default device opened: " : "",
                                   op != NULL ? op : "", f != NULL ? "; " : "", f != NULL ? f : "");
            if (at >= sizeof head) {
                at = sizeof head - 1;
            }
        }
        at += (size_t)snprintf(head + at, sizeof head - at,
                               "Graphics device: %s\nProgress window: %s\n\n"
                               "The detail follows: A the system, B the graphics device and the "
                               "window systems, C each window system with each graphics API (with "
                               "the game's own log lines), D sound%s.",
                               ico_gpu_access_summary(&sys.access, w, sizeof w),
                               window_state((char[200]){0}, 200),
                               card.tried ? ", E the graphics chip through the graphics device's "
                                            "primary node"
                                          : "");
        printf("\n%s", verdict);
        int anyWindow = 0;
        for (int v = 0; v < DG_VIDEOS; v++) {
            for (int a = 0; a < DG_APIS; a++) {
                anyWindow |= facts.combo[v][a].reached >= DG_STEP_WINDOW;
            }
        }
        /* (a window system that has stopped answering has its cause in the
           summary above: starting from another Terminal would not help) */
        if (!anyWindow && !dg_verdict_session_stalled(&facts) &&
            (getenv("DISPLAY") != NULL || getenv("WAYLAND_DISPLAY") != NULL)) {
            printf("\nNo window could be opened on the display this program was given (DISPLAY "
                   "%s, WAYLAND_DISPLAY %s): the display does not answer. Please start it from "
                   "the Terminal app of the desktop (on a Chromebook: the Terminal app's Linux "
                   "(penguin) tab).\n",
                   getenv("DISPLAY") != NULL ? getenv("DISPLAY") : "not set",
                   getenv("WAYLAND_DISPLAY") != NULL ? getenv("WAYLAND_DISPLAY") : "not set");
        }
        if (getenv("DISPLAY") == NULL && getenv("WAYLAND_DISPLAY") == NULL) {
            printf("\nNo display was found for this program (neither DISPLAY nor WAYLAND_DISPLAY "
                   "is set): the graphics checks could not open a window. Please start it from "
                   "the Terminal app of the desktop (on a Chromebook: the Terminal app's "
                   "Linux (penguin) tab), not from a remote login.\n");
        }
        if (g.haveReport) {
            if (dg_report_finish(&g.rep, head) != 0) {
                dg_report_section(&g.rep, "Summary (the top of the file could not be written)");
                dg_report_put(&g.rep, head);
                dg_report_close(&g.rep);
            }
        }
    }
    for (int i = 0; i < DG_AUDIO_DRIVERS; i++) {
        dg_child_free(&audio[i]);
    }
    if (g.haveReport) {
        const char *base = strrchr(g.rep.path, '/');
        /* one clock: the time the report's head gives */
        say("Done in %.0f s. The report file:", g.took > 0.0 ? g.took : now_s() - g.t0);
        say("%s", base != NULL ? base + 1 : g.rep.path);
        if (g.windowShown) {
            say("Please attach it to the issue. The progress window can be closed; left open, "
                "it closes by itself after two minutes.");
        } else {
            say("Please attach it to the issue.");
        }
        progress_file(1);
        /* with the home folder as "~": this text may be pasted into the
           issue, and the folder's name is the user's */
        printf("\nThe report is here:\n  %s\nPlease attach that file to the issue on GitHub. "
               "Nothing was sent anywhere.\n",
               home_short(g.rep.path, (char[PATH_MAX + 8]){0}, PATH_MAX + 8));
    } else {
        say("Done in %.0f s. No report file could be written; please copy this terminal's text "
            "into the issue.",
            now_s() - g.t0);
    }
    fflush(stdout);
    /* the window reads its last lines (it polls every 0.2 s), then the work
       folder goes (Mesa's cache of this check, the progress file) */
    if (g.window > 0) {
        const struct timespec ts = {0, 600 * 1000 * 1000};
        nanosleep(&ts, NULL);
    }
    win_bridge_stop(); /* the check's own bridge, when the rows went through it */
    work_remove();
    return 0;
}

static int child_main(const char *child);

int main(void)
{
    const char *child = getenv(DG_CHILD_ENV);
    if (child == NULL || child[0] == '\0') {
        return dg_parent_main();
    }
    const int rc = child_main(child);
    /* the probe's own end: end_watch's words are for an exit() from a
       library or a signal inside a probe, not for this */
    end_watch_exit_known("the probe's own end");
    return rc;
}

static int child_main(const char *child)
{
    /* the primary node in the render node's place for this child alone,
       before anything else of it runs */
    const char *ns = getenv(DG_NS_ENV);
    if (ns != NULL && ns[0] != '\0') {
        char why[240];
        dg_out_stage("namespace", 10);
        if (dg_card_ns_enter(ns, "/dev/dri/renderD128", why, sizeof why) != 0) {
            dg_out_kv("ns", "refused");
            dg_out_kv("ns_fail", "%s", why);
            dg_out_kv("fail", "namespace: %s", why);
            return 9;
        }
        dg_out_kv("ns", "entered");
    }
    if (strcmp(child, "card") == 0) {
        const char *v = getenv(DG_VIDEO_ENV), *a = getenv(DG_API_ENV);
        return dg_probe_card(v != NULL ? v : "card", a != NULL ? a : "opengl");
    }
    if (strcmp(child, "cardshow") == 0) {
        const char *v = getenv(DG_VIDEO_ENV), *a = getenv(DG_API_ENV);
        return dg_probe_cardshow(v != NULL ? v : "wayland", a != NULL ? a : "shm");
    }
    if (strcmp(child, "venus") == 0) {
        return dg_probe_venus();
    }
    if (strcmp(child, "gfx") == 0) {
        const char *v = getenv(DG_VIDEO_ENV), *a = getenv(DG_API_ENV);
        return dg_probe_gfx(v != NULL ? v : "x11", a != NULL ? a : "vulkan");
    }
    if (strcmp(child, "drm") == 0) {
        return dg_probe_drm();
    }
    if (strcmp(child, "x11") == 0) {
        return dg_probe_x11();
    }
    if (strcmp(child, "wayland") == 0) {
        return dg_probe_wayland();
    }
    if (strcmp(child, "libs") == 0) {
        return dg_probe_libs();
    }
    if (strcmp(child, "video") == 0) {
        return dg_probe_video();
    }
    if (strcmp(child, "audio") == 0) {
        return dg_probe_audio(getenv(DG_VIDEO_ENV));
    }
    if (strcmp(child, "window") == 0) {
        const char *p = getenv(DG_PROGRESS_ENV);
        return p != NULL ? dg_probe_window(p) : 2;
    }
    fprintf(stderr, "ico_pc_diagnose: unknown part %s\n", child);
    return 2;
}
