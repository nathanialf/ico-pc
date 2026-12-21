/*
 * port/platform/test/win_bridge_test.c
 *
 * ChromeOS's window service asked before SDL's video start, and the game's
 * own window bridge (win_bridge.c, issue 243).  No display, no sommelier:
 *   decide    every row of the decision over made-up facts: off ChromeOS
 *             and a driver asked by name change nothing; a socket that
 *             answers changes nothing; a silent or absent Wayland socket
 *             with an X socket that takes a connection gives X11; without
 *             it the game's own bridge when sommelier is installed; after
 *             the bridge's result, or without sommelier, only a Wayland
 *             socket that takes a connection and stays silent ends the run
 *             (every other case fails by itself in SDL);
 *   words     the log's line and the Terminal's lines word for word: no
 *             "Shut down Linux", no systemctl, no sudo; the buffers' ends;
 *   names     "ico-pc-wl-<pid>" and its ".lock" give the pid, others -1;
 *   probe     win_bridge_probe_wayland against servers this test starts
 *             (the test's own program under another name, see below): one
 *             that answers, one that reads and stays silent, one that
 *             never takes the connection from its queue (the state
 *             ChromeOS's sources give after Chrome restarted), one that
 *             closes at once, no socket, a file that is no socket; the
 *             silent ones end at the limit, not later;
 *   start     win_bridge_start with fake bridge programs: one that works
 *             (the child stays, win_bridge_name names its socket,
 *             win_bridge_stop ends and collects it and removes its socket
 *             and lock files), one that takes connections and holds them,
 *             one that never accepts, one that closes them, one that ends
 *             at once with status 3, one that never makes its socket, one
 *             that ignores SIGTERM (ended with SIGKILL), a program that is
 *             not there: the result's kind, the child gone and collected,
 *             no file left;
 *   orphan    a process that starts a working bridge and ends without
 *             stopping it (_exit, as a crash or a kill would): the bridge
 *             ends by itself (the kernel's parent-death signal);
 *   sweep     socket and lock files of a pid that is gone are removed,
 *             those of a live pid and other names stay.
 * The fake bridge is this program started under the name fake-<kind> (a
 * symbolic link under argv[1]): it reads --socket=<name> and
 * XDG_RUNTIME_DIR as sommelier does.  Linux; elsewhere the pure parts.
 * Exit 0 on success, 1 on a failure.
 */
#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif
#include "../win_bridge.h"
#include "../../test/ico_check.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__linux__) && !defined(__ANDROID__)
#define WB_TEST_LINUX 1
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#else
#define WB_TEST_LINUX 0
#endif

#define HAS(t, s) CHECK(strstr((t), (s)) != NULL, "missing \"%s\" in: %s", (s), (t))
#define LACKS(t, s) CHECK(strstr((t), (s)) == NULL, "has \"%s\": %s", (s), (t))

static WbFacts facts(int cros, int asked, WbSock wl, WbSock x, int program, WbPrivate priv)
{
    WbFacts f;
    memset(&f, 0, sizeof f);
    f.cros = cros;
    f.asked = asked;
    f.wayland = wl;
    f.x = x;
    f.program = program;
    f.priv = priv;
    return f;
}

static void test_decide(void)
{
    static const WbSock dead[] = {WB_SOCK_NOT_SET, WB_SOCK_MISSING, WB_SOCK_REFUSES, WB_SOCK_SILENT,
                                  WB_SOCK_ENDS};
    WbFacts f;
    CHECK(win_bridge_decide(NULL) == WB_ACT_NONE);
    /* off ChromeOS, or a driver asked by name: nothing, whatever the sockets */
    for (size_t i = 0; i < sizeof dead / sizeof dead[0]; i++) {
        f = facts(0, 0, dead[i], WB_SOCK_REFUSES, 1, WB_PRIV_NOT_TRIED);
        CHECK(win_bridge_decide(&f) == WB_ACT_NONE, "off ChromeOS %d", (int)dead[i]);
        f = facts(1, 1, dead[i], WB_SOCK_REFUSES, 1, WB_PRIV_NOT_TRIED);
        CHECK(win_bridge_decide(&f) == WB_ACT_NONE, "asked by name %d", (int)dead[i]);
    }
    /* the working case */
    f = facts(1, 0, WB_SOCK_ANSWERS, WB_SOCK_REFUSES, 1, WB_PRIV_NOT_TRIED);
    CHECK(win_bridge_decide(&f) == WB_ACT_NONE);
    f = facts(1, 0, WB_SOCK_ANSWERS, WB_SOCK_ANSWERS, 0, WB_PRIV_NOT_TRIED);
    CHECK(win_bridge_decide(&f) == WB_ACT_NONE);
    for (size_t i = 0; i < sizeof dead / sizeof dead[0]; i++) {
        const int hangs = dead[i] == WB_SOCK_SILENT;
        /* X takes a connection: X11 */
        f = facts(1, 0, dead[i], WB_SOCK_ANSWERS, 1, WB_PRIV_NOT_TRIED);
        CHECK(win_bridge_decide(&f) == WB_ACT_X11, "x11 %d", (int)dead[i]);
        /* neither, sommelier installed: the game's own bridge */
        f = facts(1, 0, dead[i], WB_SOCK_REFUSES, 1, WB_PRIV_NOT_TRIED);
        CHECK(win_bridge_decide(&f) == WB_ACT_PRIVATE, "private %d", (int)dead[i]);
        f = facts(1, 0, dead[i], WB_SOCK_MISSING, 1, WB_PRIV_NOT_TRIED);
        CHECK(win_bridge_decide(&f) == WB_ACT_PRIVATE, "private, X missing %d", (int)dead[i]);
        /* not installed: the end only where SDL would hang */
        f = facts(1, 0, dead[i], WB_SOCK_REFUSES, 0, WB_PRIV_NOT_TRIED);
        CHECK(win_bridge_decide(&f) == (hangs ? WB_ACT_FAIL : WB_ACT_NONE), "no program %d",
              (int)dead[i]);
        /* the bridge answers: the caller uses it */
        f = facts(1, 0, dead[i], WB_SOCK_REFUSES, 1, WB_PRIV_ANSWERS);
        CHECK(win_bridge_decide(&f) == WB_ACT_NONE, "private answers %d", (int)dead[i]);
        /* it does not: never a second try; the end where ChromeOS gave the
           bridge no answer, and where SDL would hang */
        static const WbPrivate bad[] = {WB_PRIV_NO_PROGRAM, WB_PRIV_NOT_STARTED, WB_PRIV_SILENT,
                                        WB_PRIV_ENDS};
        for (size_t k = 0; k < sizeof bad / sizeof bad[0]; k++) {
            f = facts(1, 0, dead[i], WB_SOCK_REFUSES, 1, bad[k]);
            const int certain = bad[k] == WB_PRIV_SILENT || bad[k] == WB_PRIV_ENDS;
            CHECK(win_bridge_decide(&f) == (hangs || certain ? WB_ACT_FAIL : WB_ACT_NONE),
                  "after %d on %d", (int)bad[k], (int)dead[i]);
        }
    }
}

static void test_words(void)
{
    char t[1600], small[40];
    WbFacts f = facts(1, 0, WB_SOCK_ANSWERS, WB_SOCK_REFUSES, 1, WB_PRIV_NOT_TRIED);
    size_t n = win_bridge_line(&f, WB_ACT_NONE, "wayland-0", ":0", 0.0123, t, sizeof t);
    CHECK_STR(t, "window: bridge: ChromeOS's window service answers (WAYLAND_DISPLAY wayland-0, "
                 "asked for its globals: 0.01 s)");
    CHECK(n == strlen(t));

    /* the reporter's facts, the bridge tried and silent too */
    f = facts(1, 0, WB_SOCK_SILENT, WB_SOCK_REFUSES, 1, WB_PRIV_SILENT);
    (void)win_bridge_line(&f, WB_ACT_FAIL, "wayland-0", ":0", 8.25, t, sizeof t);
    CHECK_STR(t, "window: bridge: ChromeOS's window service: the Wayland socket (WAYLAND_DISPLAY "
                 "wayland-0) takes a connection but gives no answer; the X display's socket "
                 "(DISPLAY :0) refuses a connection; a window bridge of the game's own (sommelier "
                 "--parent on another socket): started, and ChromeOS gave it no answer either; "
                 "8.25 s: no window can open: the run ends here");
    n = win_bridge_fail_words(&f, "/home/u/.local/share/ico-pc/logs", t, sizeof t);
    CHECK_STR(t,
              "ico_pc: the game's window cannot open: the Wayland socket takes a connection but "
              "gives no answer, the X display's socket refuses a connection, and a window bridge "
              "of the game's own: started, and ChromeOS gave it no answer either. The log is in "
              "/home/u/.local/share/ico-pc/logs.\n"
              "ico_pc: ChromeOS's window service for Linux apps is not answering, so no Linux app "
              "can open a window. This is known to happen after Chrome was restarted while Linux "
              "was running (for example by the Restart button on chrome://flags). It comes back "
              "when the Chromebook is turned off and on again. If it stays after that, please "
              "attach the log at github.com/nathanialf/ico-pc/issues.\n");
    CHECK(n == strlen(t));
    LACKS(t, "Shut down Linux");
    LACKS(t, "systemctl");
    LACKS(t, "sudo");
    LACKS(t, "Terminal icon");
    (void)win_bridge_fail_words(&f, NULL, t, sizeof t);
    LACKS(t, "The log is in");
    (void)win_bridge_fail_words(&f, "", t, sizeof t);
    LACKS(t, "The log is in");

    /* the game's own bridge answers */
    f = facts(1, 0, WB_SOCK_REFUSES, WB_SOCK_MISSING, 1, WB_PRIV_ANSWERS);
    (void)win_bridge_line(&f, WB_ACT_NONE, "wayland-0", NULL, 0.4, t, sizeof t);
    HAS(t, "the Wayland socket (WAYLAND_DISPLAY wayland-0) refuses a connection; the X display's "
           "socket (DISPLAY not set) is missing; a window bridge of the game's own (sommelier "
           "--parent on another socket): answers; 0.40 s: the game uses its own bridge for this "
           "run (a child process, ended with the game; no service and no other app's window is "
           "touched)");
    /* X11 */
    f = facts(1, 0, WB_SOCK_SILENT, WB_SOCK_ANSWERS, 1, WB_PRIV_NOT_TRIED);
    (void)win_bridge_line(&f, WB_ACT_X11, NULL, ":0", 4.0, t, sizeof t);
    HAS(t, "(WAYLAND_DISPLAY not set) takes a connection but gives no answer; the X display's "
           "socket (DISPLAY :0) answers; ");
    HAS(t, ": not tried; 4.00 s: the X display answers, so X11 is used alone");
    /* each word */
    CHECK_STR(win_bridge_sock_words(WB_SOCK_NOT_SET), "is not set");
    CHECK_STR(win_bridge_sock_words(WB_SOCK_MISSING), "is missing");
    CHECK_STR(win_bridge_sock_words(WB_SOCK_ENDS), "closes the connection without an answer");
    CHECK_STR(win_bridge_private_words(WB_PRIV_NO_PROGRAM),
              "not tried (sommelier is not installed)");
    CHECK_STR(win_bridge_private_words(WB_PRIV_NOT_STARTED), "did not start");
    CHECK_STR(win_bridge_private_words(WB_PRIV_ENDS),
              "started, and its connection to ChromeOS was closed without an answer");
    /* the buffers' ends */
    f = facts(1, 0, WB_SOCK_SILENT, WB_SOCK_REFUSES, 1, WB_PRIV_SILENT);
    memset(small, 'x', sizeof small);
    n = win_bridge_line(&f, WB_ACT_FAIL, "wayland-0", ":0", 1.0, small, 16);
    CHECK(n == 15 && small[15] == '\0' && small[16] == 'x');
    n = win_bridge_fail_words(&f, "/l", small, 16);
    CHECK(n == 15 && small[15] == '\0' && small[16] == 'x');
    CHECK(win_bridge_line(&f, WB_ACT_FAIL, NULL, NULL, 0, t, 0) == 0);
    CHECK(win_bridge_fail_words(NULL, NULL, t, sizeof t) == 0 && t[0] == '\0');
    LACKS(WIN_BRIDGE_KNOWN, "Shut down");
    LACKS(WIN_BRIDGE_END_WORDS, "SIGTERM");
    CHECK(strncmp(WIN_BRIDGE_END_WORDS, "ended by ", 9) == 0);
}

static void test_names(void)
{
    CHECK(win_bridge_name_pid("ico-pc-wl-1234") == 1234);
    CHECK(win_bridge_name_pid("ico-pc-wl-1234.lock") == 1234);
    CHECK(win_bridge_name_pid("ico-pc-wl-") == -1);
    CHECK(win_bridge_name_pid("ico-pc-wl-12x") == -1);
    CHECK(win_bridge_name_pid("ico-pc-wl-12.lock2") == -1);
    CHECK(win_bridge_name_pid("wayland-0") == -1);
    CHECK(win_bridge_name_pid("wayland-0.lock") == -1);
    CHECK(win_bridge_name_pid(NULL) == -1);
}

#if WB_TEST_LINUX

/* a limit no loaded machine reaches: the test's results must not hang on
   how quickly a helper process starts or answers */
#define K_LONG_MS 60000

static char s_dir[600]; /* the runtime folder under argv[1] */
static char s_self[1024];

static double now_s(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

static void nap(long ms)
{
    const struct timespec ts = {ms / 1000, (ms % 1000) * 1000000L};
    nanosleep(&ts, NULL);
}

/* The fake bridge (this program as fake-<kind>): 0 when argv[0] is none */
static int fake_main(int argc, char **argv)
{
    const char *base = strrchr(argv[0], '/');
    const char *dir = getenv("XDG_RUNTIME_DIR"), *name = NULL;
    struct sockaddr_un a;
    char pidPath[700];
    int fd;
    base = base != NULL ? base + 1 : argv[0];
    if (strncmp(base, "fake-", 5) != 0) {
        return 0;
    }
    base += 5;
    for (int i = 1; i < argc; i++) {
        if (strncmp(argv[i], "--socket=", 9) == 0) {
            name = argv[i] + 9;
        }
    }
    if (dir == NULL || name == NULL || argc < 2 || strcmp(argv[1], "--parent") != 0) {
        _exit(64);
    }
    /* its pid, for the orphan case */
    snprintf(pidPath, sizeof pidPath, "%s/fake.pid", dir);
    {
        FILE *pf = fopen(pidPath, "w");
        if (pf != NULL) {
            fprintf(pf, "%ld\n", (long)getpid());
            fclose(pf);
        }
    }
    if (strcmp(base, "exits") == 0) {
        _exit(3);
    }
    if (strcmp(base, "stubborn") == 0) {
        signal(SIGTERM, SIG_IGN);
    }
    if (strcmp(base, "nosocket") == 0) {
        for (;;) {
            pause();
        }
    }
    memset(&a, 0, sizeof a);
    a.sun_family = AF_UNIX;
    snprintf(a.sun_path, sizeof a.sun_path, "%s/%s", dir, name);
    fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0 || bind(fd, (struct sockaddr *)&a, sizeof a) != 0 || listen(fd, 16) != 0) {
        _exit(65);
    }
    {
        /* sommelier's lock file beside the socket */
        char lock[700];
        snprintf(lock, sizeof lock, "%s/%s.lock", dir, name);
        const int lf = open(lock, O_CREAT | O_WRONLY, 0600);
        if (lf >= 0) {
            close(lf);
        }
    }
    if (strcmp(base, "queue") == 0) {
        for (;;) {
            pause(); /* connections wait in the queue for good */
        }
    }
    for (;;) {
        char buf[64];
        const int c = accept(fd, NULL, NULL);
        if (c < 0) {
            continue;
        }
        if (strcmp(base, "closes") == 0) {
            close(c);
            continue;
        }
        if (strcmp(base, "holds") == 0) {
            continue; /* kept open, never answered */
        }
        /* works, stubborn: a callback's done after the request (or at
           once for the socket check's bare connection) */
        {
            const ssize_t got = recv(c, buf, sizeof buf, 0);
            if (got >= 24) {
                const unsigned int doneMsg[3] = {3u, (12u << 16) | 0u, 7u};
                (void)send(c, doneMsg, sizeof doneMsg, MSG_NOSIGNAL);
            } else if (got == 12 && (buf[0] == 'l' || buf[0] == 'B')) {
                /* an X server's answer to a connection setup: Failed,
                   no reason, protocol 11.0, no more data (8 bytes) */
                const unsigned char failed[8] = {0, 0, 11, 0, 0, 0, 0, 0};
                (void)send(c, failed, sizeof failed, MSG_NOSIGNAL);
            }
        }
        close(c);
    }
}

static void fake_path(const char *kind, char *out, size_t size)
{
    snprintf(out, size, "%s/fake-%s", s_dir, kind);
    (void)unlink(out);
    if (symlink(s_self, out) != 0) {
        CHECK(0, "symlink %s: %s", out, strerror(errno));
    }
}

static int exists(const char *name, const char *tail)
{
    char p[800];
    struct stat st;
    snprintf(p, sizeof p, "%s/%s%s", s_dir, name, tail);
    return lstat(p, &st) == 0;
}

/* a server for the probe: the fake under a socket name, as a child */
static pid_t server(const char *kind, const char *name)
{
    char prog[800], arg[96], env[700];
    pid_t pid;
    fake_path(kind, prog, sizeof prog);
    snprintf(arg, sizeof arg, "--socket=%s", name);
    snprintf(env, sizeof env, "XDG_RUNTIME_DIR=%s", s_dir);
    pid = fork();
    if (pid == 0) {
        char *argv[] = {prog, (char *)"--parent", arg, NULL};
        char *envp[] = {env, NULL};
        execve(prog, argv, envp);
        _exit(127);
    }
    /* until its socket takes a connection */
    for (int i = 0; i < K_LONG_MS / 10; i++) {
        char p[800];
        snprintf(p, sizeof p, "%s/%s", s_dir, name);
        if (win_bridge_probe_connect(p, 0) == WB_SOCK_ANSWERS) {
            break;
        }
        nap(10);
    }
    return pid;
}

static void end_server(pid_t pid, const char *name)
{
    char p[800];
    (void)kill(pid, SIGKILL);
    (void)waitpid(pid, NULL, 0);
    snprintf(p, sizeof p, "%s/%s", s_dir, name);
    (void)unlink(p);
    snprintf(p, sizeof p, "%s/%s.lock", s_dir, name);
    (void)unlink(p);
}

static void test_probe(void)
{
    static const struct {
        const char *kind;
        WbSock want;
        int atLimit;
    } rows[] = {{"works", WB_SOCK_ANSWERS, 0},
                {"holds", WB_SOCK_SILENT, 1},
                {"queue", WB_SOCK_SILENT, 1},
                {"closes", WB_SOCK_ENDS, 0}};

    char p[800];
    double secs = -1.0;
    for (size_t i = 0; i < sizeof rows / sizeof rows[0]; i++) {
        const pid_t pid = server(rows[i].kind, "probe-sock");
        const double t0 = now_s();
        snprintf(p, sizeof p, "%s/probe-sock", s_dir);
        /* no result here hangs on the machine's speed: a row that waits
           its limit has a short one and is held to at least that long; a
           row that answers or closes has a limit far beyond any loaded
           machine's time (K_LONG_MS) and is held to its result alone */
        const int limit = rows[i].atLimit ? 300 : K_LONG_MS;
        const WbSock got = win_bridge_probe_wayland(p, limit, &secs);
        const double took = now_s() - t0;
        CHECK(got == rows[i].want, "%s: %s", rows[i].kind, win_bridge_sock_words(got));
        if (rows[i].atLimit) {
            CHECK(took >= 0.29, "%s took %.3f s", rows[i].kind, took);
        }
        CHECK(secs >= 0.0 && secs <= took + 0.01);
        /* the X display's probe (its connection setup) reads the same
           kinds: a socket that only takes the connection is no X server */
        {
            const double x0 = now_s();
            const WbSock x = win_bridge_probe_x(p, limit, &secs);
            const double xtook = now_s() - x0;
            CHECK(x == rows[i].want, "x, %s: %s", rows[i].kind, win_bridge_sock_words(x));
            CHECK(!rows[i].atLimit || xtook >= 0.29, "x, %s took %.3f s", rows[i].kind, xtook);
            CHECK(secs >= 0.0 && secs <= xtook + 0.01);
        }
        end_server(pid, "probe-sock");
    }
    snprintf(p, sizeof p, "%s/none-there", s_dir);
    CHECK(win_bridge_probe_wayland(p, 300, NULL) == WB_SOCK_MISSING);
    CHECK(win_bridge_probe_connect(p, 0) == WB_SOCK_MISSING);
    CHECK(win_bridge_probe_x(p, 300, NULL) != WB_SOCK_ANSWERS, "no X socket");
    /* a file that is no socket */
    {
        FILE *f = fopen(p, "w");
        if (f != NULL) {
            fclose(f);
        }
        CHECK(win_bridge_probe_wayland(p, 300, NULL) == WB_SOCK_MISSING);
        (void)unlink(p);
    }
    /* a socket file nobody listens on */
    {
        const pid_t pid = server("works", "left-sock");
        (void)kill(pid, SIGKILL);
        (void)waitpid(pid, NULL, 0);
        snprintf(p, sizeof p, "%s/left-sock", s_dir);
        CHECK(win_bridge_probe_wayland(p, 300, NULL) == WB_SOCK_REFUSES);
        CHECK(win_bridge_probe_connect(p, 0) == WB_SOCK_REFUSES);
        end_server(pid, "left-sock");
    }
    CHECK(win_bridge_probe_wayland(NULL, 300, NULL) == WB_SOCK_MISSING);
    CHECK(win_bridge_probe_connect("no-such-abstract-name-ico-test", 1) == WB_SOCK_REFUSES);
}

static int gone(long pid)
{
    /* collected by its parent: no such process (a zombie would answer) */
    return kill((pid_t)pid, 0) != 0 && errno == ESRCH;
}

static long fake_pid(void)
{
    char p[700], buf[32] = "";
    FILE *f;
    snprintf(p, sizeof p, "%s/fake.pid", s_dir);
    f = fopen(p, "r");
    if (f == NULL) {
        return -1;
    }
    if (fgets(buf, sizeof buf, f) == NULL) {
        buf[0] = '\0';
    }
    fclose(f);
    return atol(buf);
}

static void test_start(void)
{
    /* limit: the question's (short where the helper never answers, long
       where it closes); ceiling: the wait for the socket (long where the
       helper makes one or ends, so a slow start under load is waited for;
       short for the helper that never makes one) */
    static const struct {
        const char *kind;
        WbPrivate want;
        const char *why;
        int limit, ceiling;
    } rows[] = {
        {"holds", WB_PRIV_SILENT, "takes a connection but gives no answer", 300, K_LONG_MS},
        {"queue", WB_PRIV_SILENT, "takes a connection but gives no answer", 300, K_LONG_MS},
        {"closes", WB_PRIV_ENDS, "closes the connection without an answer", K_LONG_MS, K_LONG_MS},
        {"exits", WB_PRIV_NOT_STARTED, "it ended with status 3 after ", 300, K_LONG_MS},
        {"nosocket", WB_PRIV_NOT_STARTED, "its socket was not there after ", 300, 400}};

    char prog[800], why[400], name[64];
    long pid;
    WbPrivate r;
    snprintf(name, sizeof name, WIN_BRIDGE_SOCKET_HEAD "%ld", (long)getpid());

    for (size_t i = 0; i < sizeof rows / sizeof rows[0]; i++) {
        fake_path(rows[i].kind, prog, sizeof prog);
        const double t0 = now_s();
        win_bridge_start_ceiling(rows[i].ceiling);
        r = win_bridge_start(prog, s_dir, rows[i].limit, why, sizeof why);
        const double took = now_s() - t0;
        pid = fake_pid();
        CHECK(r == rows[i].want, "%s: %d (%s)", rows[i].kind, (int)r, why);
        HAS(why, rows[i].why);
        CHECK(pid > 0 && gone(pid), "%s: its process %ld is still there", rows[i].kind, pid);
        CHECK(win_bridge_name()[0] == '\0' && win_bridge_pid() == -1);
        CHECK(!exists(name, "") && !exists(name, ".lock"), "%s left its files", rows[i].kind);
        CHECK(rows[i].ceiling == K_LONG_MS || took >= rows[i].ceiling / 1000.0, "%s took %.2f s",
              rows[i].kind, took);
    }
    /* the rest: helpers that make their socket, waited for however long
       their start takes */
    win_bridge_start_ceiling(K_LONG_MS);
    /* not there */
    snprintf(prog, sizeof prog, "%s/no-such-program", s_dir);
    r = win_bridge_start(prog, s_dir, 300, why, sizeof why);
    CHECK(r == WB_PRIV_NO_PROGRAM, "%d", (int)r);
    HAS(why, "No such file or directory");
    /* the program's places under a made-up root: none, then the shared
       folder's alone, then the unit's as well (the first in the order);
       a file that may not be run is no program */
    {
        char root[700], p[900], found[1024] = "?";
        int fd;
        snprintf(root, sizeof root, "%s/root", s_dir);
        CHECK(win_bridge_program_find(root, found, sizeof found) == 0 && found[0] == '\0',
              "nothing there: %s", found);
        snprintf(p, sizeof p, "%s", root);
        CHECK(mkdir(p, 0700) == 0 || errno == EEXIST);
        {
            static const char *const dirs[] = {"/opt",
                                               "/opt/google",
                                               "/opt/google/cros-containers",
                                               "/opt/google/cros-containers/bin",
                                               "/usr",
                                               "/usr/bin"};
            for (size_t i = 0; i < sizeof dirs / sizeof dirs[0]; i++) {
                snprintf(p, sizeof p, "%s%s", root, dirs[i]);
                CHECK(mkdir(p, 0700) == 0 || errno == EEXIST, "%s", p);
            }
        }
        snprintf(p, sizeof p, "%s/opt/google/cros-containers/bin/sommelier", root);
        fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0600);
        CHECK(fd >= 0, "%s", p);
        if (fd >= 0) {
            close(fd);
        }
        CHECK(win_bridge_program_find(root, found, sizeof found) == 0, "not a program: %s", found);
        CHECK(chmod(p, 0700) == 0);
        CHECK(win_bridge_program_find(root, found, sizeof found) == 1 && strcmp(found, p) == 0,
              "the shared folder's: %s", found);
        CHECK(win_bridge_program_find(root, found, 8) == 0, "no room for its path");
        CHECK(unlink(p) == 0 || 1);
        snprintf(p, sizeof p, "%s/usr/bin/sommelier", root);
        fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0700);
        CHECK(fd >= 0, "%s", p);
        if (fd >= 0) {
            close(fd);
        }
        CHECK(win_bridge_program_find(root, found, sizeof found) == 1 && strcmp(found, p) == 0,
              "the unit's: %s", found);
        CHECK(unlink(p) == 0 || 1);
    }
    /* no runtime folder */
    fake_path("works", prog, sizeof prog);
    CHECK(win_bridge_start(prog, NULL, 300, why, sizeof why) == WB_PRIV_NOT_STARTED);
    CHECK(win_bridge_start(prog, "", 300, why, sizeof why) == WB_PRIV_NOT_STARTED);

    /* one that works: stays until the stop */
    r = win_bridge_start(prog, s_dir, K_LONG_MS, why, sizeof why);
    pid = fake_pid();
    CHECK(r == WB_PRIV_ANSWERS, "%d (%s)", (int)r, why);
    HAS(why, "asked for its globals: answers (");
    CHECK_STR(win_bridge_name(), name);
    CHECK(win_bridge_pid() == pid && pid > 0 && !gone(pid));
    CHECK(exists(name, "") && exists(name, ".lock"));
    {
        char p[800];
        snprintf(p, sizeof p, "%s/%s", s_dir, name);
        CHECK(win_bridge_probe_wayland(p, K_LONG_MS, NULL) == WB_SOCK_ANSWERS, "a second client");
    }
    win_bridge_stop();
    CHECK(gone(pid), "the bridge is still there after the stop");
    CHECK(win_bridge_name()[0] == '\0' && win_bridge_pid() == -1);
    CHECK(!exists(name, "") && !exists(name, ".lock"));
    win_bridge_stop(); /* twice: nothing */

    /* one that ignores SIGTERM: ended all the same */
    fake_path("stubborn", prog, sizeof prog);
    r = win_bridge_start(prog, s_dir, K_LONG_MS, why, sizeof why);
    pid = fake_pid();
    CHECK(r == WB_PRIV_ANSWERS, "%d (%s)", (int)r, why);
    {
        const double t0 = now_s();
        win_bridge_stop();
        const double took = now_s() - t0;
        CHECK(gone(pid), "the stubborn bridge is still there");
        CHECK(took >= 0.9, "the stop took %.2f s", took);
    }
    CHECK(!exists(name, "") && !exists(name, ".lock"));
}

static void test_orphan(void)
{
    char prog[800];
    int status = 0;
    long pid;
    pid_t mid;
    fake_path("works", prog, sizeof prog);
    {
        char p[700];
        snprintf(p, sizeof p, "%s/fake.pid", s_dir);
        (void)unlink(p);
    }
    mid = fork();
    if (mid == 0) {
        char why[400];
        const WbPrivate r = win_bridge_start(prog, s_dir, K_LONG_MS, why, sizeof why);
        _exit(r == WB_PRIV_ANSWERS ? 42 : 1); /* no stop, no atexit: as a crash */
    }
    (void)waitpid(mid, &status, 0);
    CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 42, "the middle process: %d", status);
    pid = fake_pid();
    CHECK(pid > 0);
    {
        int ended = 0;
        for (int i = 0; i < K_LONG_MS / 10 && !ended; i++) {
            ended = gone(pid);
            if (!ended) {
                nap(10);
            }
        }
        CHECK(ended, "the bridge (pid %ld) outlived the process that started it", pid);
    }
    /* its files stay (nobody was left to remove them): the sweep's */
    {
        char name[64];
        snprintf(name, sizeof name, WIN_BRIDGE_SOCKET_HEAD "%ld", (long)mid);
        CHECK(exists(name, ""), "the orphan's socket file");
        CHECK(win_bridge_sweep(s_dir) == 2, "the sweep takes the socket and the lock");
        CHECK(!exists(name, "") && !exists(name, ".lock"));
    }
}

static void touch(const char *name)
{
    char p[800];
    snprintf(p, sizeof p, "%s/%s", s_dir, name);
    FILE *f = fopen(p, "w");
    if (f != NULL) {
        fclose(f);
    }
}

static void test_sweep(void)
{
    char live[64], liveLock[80];
    pid_t dead = fork();
    char deadName[64], deadLock[80];
    if (dead == 0) {
        _exit(0);
    }
    (void)waitpid(dead, NULL, 0); /* its pid is free now */
    snprintf(deadName, sizeof deadName, WIN_BRIDGE_SOCKET_HEAD "%ld", (long)dead);
    snprintf(deadLock, sizeof deadLock, "%s.lock", deadName);
    snprintf(live, sizeof live, WIN_BRIDGE_SOCKET_HEAD "%ld", (long)getppid());
    snprintf(liveLock, sizeof liveLock, "%s.lock", live);
    touch(deadName);
    touch(deadLock);
    touch(live);
    touch(liveLock);
    touch("wayland-0");
    touch("wayland-0.lock");
    touch("ico-pc-wl-abc");
    CHECK(win_bridge_sweep(s_dir) == 2);
    CHECK(!exists(deadName, "") && !exists(deadLock, ""));
    CHECK(exists(live, "") && exists(liveLock, ""), "a live process's files stay");
    CHECK(exists("wayland-0", "") && exists("wayland-0.lock", "") && exists("ico-pc-wl-abc", ""));
    CHECK(win_bridge_sweep(s_dir) == 0);
    CHECK(win_bridge_sweep(NULL) == 0 && win_bridge_sweep("/nonexistent/ico") == 0);
}

#endif /* WB_TEST_LINUX */

int main(int argc, char **argv)
{
#if WB_TEST_LINUX
    {
        const int fake = fake_main(argc, argv);
        if (fake != 0) {
            return fake;
        }
    }
#endif
    test_decide();
    test_words();
    test_names();
#if WB_TEST_LINUX
    if (argc < 2) {
        fprintf(stderr, "usage: win_bridge_test <work folder>\n");
        return 2;
    }
    {
        const ssize_t n = readlink("/proc/self/exe", s_self, sizeof s_self - 1);
        char cmd[800];
        if (n <= 0) {
            fprintf(stderr, "win_bridge_test: /proc/self/exe is not readable\n");
            return 2;
        }
        s_self[n] = '\0';
        /* a short path: a unix socket's name is at most 107 bytes */
        snprintf(s_dir, sizeof s_dir, "%s/wbt", argv[1]);
        snprintf(cmd, sizeof cmd, "rm -rf '%s'", s_dir);
        if (system(cmd) != 0) {
            fprintf(stderr, "win_bridge_test: %s did not end with 0\n", cmd);
        }
        if (mkdir(s_dir, 0700) != 0) {
            fprintf(stderr, "win_bridge_test: mkdir %s: %s\n", s_dir, strerror(errno));
            return 2;
        }
        if (strlen(s_dir) > 70) {
            /* the build folder's path is too long for a socket name */
            const char *tmp = getenv("TMPDIR");
            snprintf(s_dir, sizeof s_dir, "%s/ico-wbt-%ld",
                     tmp != NULL && tmp[0] != '\0' && strlen(tmp) < 50 ? tmp : "/tmp",
                     (long)getpid());
            if (mkdir(s_dir, 0700) != 0) {
                fprintf(stderr, "win_bridge_test: mkdir %s: %s\n", s_dir, strerror(errno));
                return 2;
            }
        }
    }
    signal(SIGPIPE, SIG_IGN);
    test_probe();
    test_start();
    test_orphan();
    test_sweep();
    {
        char cmd[800];
        snprintf(cmd, sizeof cmd, "rm -rf '%s'", s_dir);
        if (system(cmd) != 0) {
            fprintf(stderr, "win_bridge_test: %s did not end with 0\n", cmd);
        }
    }
#else
    (void)argc;
    (void)argv;
#endif
    return ico_check_summary("win_bridge");
}
