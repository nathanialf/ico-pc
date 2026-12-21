/*
 * port/platform/win_bridge.c
 *
 * ChromeOS's window service asked before SDL's video start, and a window
 * bridge of the game's own (win_bridge.h).  The C library only: the
 * diagnostic links this file too.
 */
#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE /* pipe2, SOCK_CLOEXEC */
#endif
#include "win_bridge.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__linux__) && !defined(__ANDROID__)
#define WIN_BRIDGE_LINUX 1
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
extern char **environ;
#else
#define WIN_BRIDGE_LINUX 0
#endif

/* --- pure ------------------------------------------------------------------ */

WbAction win_bridge_decide(const WbFacts *f)
{
    if (f == NULL || !f->cros || f->asked || f->wayland == WB_SOCK_ANSWERS) {
        return WB_ACT_NONE;
    }
    if (f->priv == WB_PRIV_ANSWERS) {
        return WB_ACT_NONE; /* the caller names it in WAYLAND_DISPLAY */
    }
    if (f->priv == WB_PRIV_NOT_TRIED) {
        if (f->x == WB_SOCK_ANSWERS) {
            return WB_ACT_X11;
        }
        if (f->program) {
            return WB_ACT_PRIVATE;
        }
    }
    /* nothing answers: only a Wayland socket that takes the connection and
       stays silent makes SDL's start wait; every other case fails by itself */
    /* nothing answers.  Certain when ChromeOS gave the game's own bridge
       no answer; and a Wayland socket that takes a connection and stays
       silent is where SDL's start would wait its limit */
    return f->wayland == WB_SOCK_SILENT || f->priv == WB_PRIV_SILENT || f->priv == WB_PRIV_ENDS
               ? WB_ACT_FAIL
               : WB_ACT_NONE;
}

const char *win_bridge_sock_words(WbSock s)
{
    switch (s) {
    case WB_SOCK_MISSING:
        return "is missing";
    case WB_SOCK_REFUSES:
        return "refuses a connection";
    case WB_SOCK_SILENT:
        return "takes a connection but gives no answer";
    case WB_SOCK_ENDS:
        return "closes the connection without an answer";
    case WB_SOCK_ANSWERS:
        return "answers";
    case WB_SOCK_NOT_SET:
        break;
    }
    return "is not set";
}

const char *win_bridge_private_words(WbPrivate p)
{
    switch (p) {
    case WB_PRIV_NO_PROGRAM:
        return "not tried (sommelier is not installed)";
    case WB_PRIV_NOT_STARTED:
        return "did not start";
    case WB_PRIV_SILENT:
        return "started, and ChromeOS gave it no answer either";
    case WB_PRIV_ENDS:
        return "started, and its connection to ChromeOS was closed without an answer";
    case WB_PRIV_ANSWERS:
        return "answers";
    case WB_PRIV_NOT_TRIED:
        break;
    }
    return "not tried";
}

static size_t done(int n, char *out, size_t size)
{
    if (n < 0) {
        out[0] = '\0';
        return 0;
    }
    return (size_t)n < size ? (size_t)n : size - 1;
}

size_t win_bridge_line(const WbFacts *f, WbAction act, const char *wl, const char *display,
                       double secs, char *out, size_t size)
{
    const char *what = "the start goes on as it is";
    if (out == NULL || size == 0) {
        return 0;
    }
    out[0] = '\0';
    if (f == NULL) {
        return 0;
    }
    if (f->wayland == WB_SOCK_ANSWERS) {
        return done(snprintf(out, size,
                             "window: bridge: ChromeOS's window service answers (WAYLAND_DISPLAY "
                             "%.40s, asked for its globals: %.2f s)",
                             wl != NULL ? wl : "not set", secs),
                    out, size);
    }
    switch (act) {
    case WB_ACT_X11:
        what = "the X display answers, so X11 is used alone";
        break;
    case WB_ACT_PRIVATE:
        what = "a window bridge of the game's own is tried";
        break;
    case WB_ACT_FAIL:
        what = "no window can open: the run ends here";
        break;
    case WB_ACT_NONE:
        if (f->priv == WB_PRIV_ANSWERS) {
            what = "the game uses its own bridge for this run (a child process, ended with the "
                   "game; no service and no other app's window is touched)";
        } else if (f->asked) {
            what = "a video driver was asked for by name, so the start goes on as it is";
        }
        break;
    }
    return done(snprintf(out, size,
                         "window: bridge: ChromeOS's window service: the Wayland socket "
                         "(WAYLAND_DISPLAY %.40s) %s; the X display's socket (DISPLAY %.40s) %s; a "
                         "window bridge of the game's own (sommelier --parent on another socket): "
                         "%s; %.2f s: %s",
                         wl != NULL ? wl : "not set", win_bridge_sock_words(f->wayland),
                         display != NULL ? display : "not set", win_bridge_sock_words(f->x),
                         win_bridge_private_words(f->priv), secs, what),
                out, size);
}

size_t win_bridge_fail_words(const WbFacts *f, const char *logs, char *out, size_t size)
{
    const int logged = logs != NULL && logs[0] != '\0';
    if (out == NULL || size == 0) {
        return 0;
    }
    out[0] = '\0';
    if (f == NULL) {
        return 0;
    }
    return done(snprintf(out, size,
                         "ico_pc: the game's window cannot open: the Wayland socket %s, the X "
                         "display's socket %s, and a window bridge of the game's own: %s.%s%s%s\n"
                         "ico_pc: " WIN_BRIDGE_KNOWN "\n",
                         win_bridge_sock_words(f->wayland), win_bridge_sock_words(f->x),
                         win_bridge_private_words(f->priv), logged ? " The log is in " : "",
                         logged ? logs : "", logged ? "." : ""),
                out, size);
}

long win_bridge_name_pid(const char *name)
{
    static const char head[] = WIN_BRIDGE_SOCKET_HEAD;
    const char *p;
    long pid = 0;
    int digits = 0;
    if (name == NULL || strncmp(name, head, sizeof head - 1) != 0) {
        return -1;
    }
    for (p = name + sizeof head - 1; *p >= '0' && *p <= '9' && digits < 10; p++, digits++) {
        pid = pid * 10 + (*p - '0');
    }
    if (digits == 0 || (*p != '\0' && strcmp(p, ".lock") != 0)) {
        return -1;
    }
    return pid;
}

/* --- Linux ----------------------------------------------------------------- */

#if WIN_BRIDGE_LINUX

static pid_t s_pid = -1;
static char s_name[64];
static char s_dir[400];
static int s_atexit;

static double since(const struct timespec *t0)
{
    struct timespec t1;
    clock_gettime(CLOCK_MONOTONIC, &t1);
    return (double)(t1.tv_sec - t0->tv_sec) + (double)(t1.tv_nsec - t0->tv_nsec) / 1e9;
}

/* a connected socket (>= 0), or -1 with *why MISSING or REFUSES */
static int connect_unix(const char *path, int abstract, WbSock *why)
{
    struct sockaddr_un a;
    struct stat st;
    const size_t len = path != NULL ? strlen(path) : 0;
    socklen_t al;
    int fd;
    *why = WB_SOCK_MISSING;
    if (len == 0 || len >= sizeof a.sun_path - 1) {
        return -1;
    }
    if (!abstract && (stat(path, &st) != 0 || !S_ISSOCK(st.st_mode))) {
        return -1;
    }
    memset(&a, 0, sizeof a);
    a.sun_family = AF_UNIX;
    memcpy(a.sun_path + (abstract ? 1 : 0), path, len);
    al = abstract ? (socklen_t)(offsetof(struct sockaddr_un, sun_path) + len + 1)
                  : (socklen_t)sizeof a;
    *why = WB_SOCK_REFUSES;
    fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    if (fd < 0) {
        return -1;
    }
    if (connect(fd, (struct sockaddr *)&a, al) != 0) {
        /* EAGAIN: its queue is full, nobody takes connections */
        if (errno == EAGAIN) {
            *why = WB_SOCK_SILENT;
        }
        close(fd);
        return -1;
    }
    return fd;
}

WbSock win_bridge_probe_connect(const char *path, int abstract)
{
    WbSock why;
    const int fd = connect_unix(path, abstract, &why);
    if (fd < 0) {
        return why;
    }
    close(fd);
    return WB_SOCK_ANSWERS;
}

/* Writes ask to a connected socket and waits for an answer of at least
   want bytes */
static WbSock ask_socket(int fd, const void *ask, size_t askSize, size_t want, int limitMs,
                         const struct timespec *t0)
{
    if (send(fd, ask, askSize, MSG_NOSIGNAL) != (ssize_t)askSize) {
        return WB_SOCK_ENDS;
    }
    for (;;) {
        struct pollfd p = {fd, POLLIN, 0};
        char buf[64];
        const int left = limitMs - (int)(since(t0) * 1000.0);
        ssize_t got;
        int n;
        if (left <= 0) {
            return WB_SOCK_SILENT;
        }
        n = poll(&p, 1, left);
        if (n < 0 && errno == EINTR) {
            continue;
        }
        if (n <= 0) {
            return WB_SOCK_SILENT;
        }
        got = recv(fd, buf, sizeof buf, 0);
        if (got < 0 && (errno == EINTR || errno == EAGAIN)) {
            continue;
        }
        return got >= (ssize_t)want ? WB_SOCK_ANSWERS : WB_SOCK_ENDS;
    }
}

WbSock win_bridge_probe_wayland(const char *path, int limitMs, double *secs)
{
    /* wl_display (object 1): get_registry (opcode 1) making object 2, then
       sync (opcode 0) making object 3; each message is its object, then its
       size in the high and its opcode in the low 16 bits, then the new id,
       in the host's byte order.  A compositor answers with the registry's
       globals and the callback's done: a whole message head (8 bytes) is
       an answer. */
    const uint32_t ask[6] = {1u, (12u << 16) | 1u, 2u, 1u, (12u << 16) | 0u, 3u};
    struct timespec t0;
    WbSock r = WB_SOCK_SILENT;
    int fd;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    fd = connect_unix(path, 0, &r);
    if (fd >= 0) {
        r = ask_socket(fd, ask, sizeof ask, 8, limitMs, &t0);
        close(fd);
    }
    if (secs != NULL) {
        *secs = since(&t0);
    }
    return r;
}

WbSock win_bridge_probe_x(const char *path, int limitMs, double *secs)
{
    /* X11's connection setup with no authorization named: byte order,
       protocol 11.0, two empty strings.  A server that runs answers at
       once, with Success or with Failed ("Authorization required": 8
       bytes and its reason); one that waits for its own window system
       never does (Xwayland under a bridge that gets no answer). */
    const unsigned char le[12] = {'l', 0, 11, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    const unsigned char be[12] = {'B', 0, 0, 11, 0, 0, 0, 0, 0, 0, 0, 0};
    const uint16_t one = 1;
    const unsigned char *ask = *(const unsigned char *)&one == 1 ? le : be;
    struct timespec t0;
    WbSock r = WB_SOCK_SILENT;
    int fd;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    /* Xlib's order on Linux: the abstract name, then the file */
    fd = connect_unix(path, 1, &r);
    if (fd < 0) {
        fd = connect_unix(path, 0, &r);
    }
    if (fd >= 0) {
        r = ask_socket(fd, ask, 12, 8, limitMs, &t0);
        close(fd);
    }
    if (secs != NULL) {
        *secs = since(&t0);
    }
    return r;
}

static void unlink_files(const char *dir, const char *name)
{
    char p[600];
    snprintf(p, sizeof p, "%s/%s", dir, name);
    (void)unlink(p);
    snprintf(p, sizeof p, "%s/%s.lock", dir, name);
    (void)unlink(p);
}

void win_bridge_stop(void)
{
    const pid_t pid = s_pid;
    int status = 0;
    if (pid <= 0) {
        return;
    }
    s_pid = -1;
    (void)kill(pid, SIGTERM);
    for (int i = 0; i < 100; i++) {
        const struct timespec ts = {0, 10000000};
        if (waitpid(pid, &status, WNOHANG) != 0) {
            break;
        }
        nanosleep(&ts, NULL);
        if (i == 99) {
            (void)kill(pid, SIGKILL);
            (void)waitpid(pid, &status, 0);
        }
    }
    unlink_files(s_dir, s_name);
    s_name[0] = '\0';
}

const char *win_bridge_name(void)
{
    return s_pid > 0 ? s_name : "";
}

long win_bridge_pid(void)
{
    return s_pid > 0 ? (long)s_pid : -1;
}

static int s_ceilingMs; /* win_bridge_start_ceiling (0: the default) */

void win_bridge_start_ceiling(int ms)
{
    s_ceilingMs = ms > 0 ? ms : 0;
}

int win_bridge_program_find(const char *root, char *out, size_t size)
{
    static const char *const places[] = WIN_BRIDGE_PROGRAM_PLACES;
    for (size_t i = 0; places[i] != NULL; i++) {
        char p[1024];
        const int n = snprintf(p, sizeof p, "%s%s", root != NULL ? root : "", places[i]);
        if (n > 0 && (size_t)n < sizeof p && access(p, X_OK) == 0 && (size_t)n < size) {
            memcpy(out, p, (size_t)n + 1);
            return 1;
        }
    }
    if (size > 0) {
        out[0] = '\0';
    }
    return 0;
}

WbPrivate win_bridge_start(const char *program, const char *runtimeDir, int limitMs, char *why,
                           size_t whySize)
{
    char found[512];
    const char *prog = program != NULL                                      ? program
                       : win_bridge_program_find(NULL, found, sizeof found) ? found
                                                                            : WIN_BRIDGE_PROGRAM;
    char sockArg[96], dirVar[440], idVar[160], path[600], token[96] = "";
    char *argv[6];
    char **envp;
    size_t n = 0;
    struct timespec t0;
    sigset_t none;
    pid_t pid, parent = getpid();
    int status = 0, haveId = 0, up = 0;
    WbPrivate r;

    if (why != NULL && whySize > 0) {
        why[0] = '\0';
    }
    if (s_pid > 0) {
        win_bridge_stop();
    }
    if (runtimeDir == NULL || runtimeDir[0] == '\0' || strlen(runtimeDir) >= sizeof s_dir) {
        snprintf(why, whySize, "no XDG_RUNTIME_DIR for its socket");
        return WB_PRIV_NOT_STARTED;
    }
    if (access(prog, X_OK) != 0) {
        snprintf(why, whySize, "%.200s: %s", prog, strerror(errno));
        return WB_PRIV_NO_PROGRAM;
    }
    snprintf(s_dir, sizeof s_dir, "%s", runtimeDir);
    snprintf(s_name, sizeof s_name, WIN_BRIDGE_SOCKET_HEAD "%ld", (long)parent);
    snprintf(sockArg, sizeof sockArg, "--socket=%s", s_name);
    snprintf(dirVar, sizeof dirVar, "XDG_RUNTIME_DIR=%s", runtimeDir);
    snprintf(path, sizeof path, "%s/%s", runtimeDir, s_name);
    unlink_files(s_dir, s_name);
    /* the unit's own arguments (cros-sommelier's sommelier@.service) but
       the socket's name and systemd's notice */
    argv[0] = (char *)prog;
    argv[1] = (char *)"--parent";
    argv[2] = sockArg;
    argv[3] = (char *)"--stable-scaling";
    argv[4] = (char *)"--enable-linux-dmabuf";
    argv[5] = NULL;
    /* the unit names the virtual machine from /dev/.container_token for
       ChromeOS (SOMMELIER_VM_IDENTIFIER); the same here when the session did
       not hand it on */
    if (getenv("SOMMELIER_VM_IDENTIFIER") == NULL) {
        FILE *tf = fopen("/dev/.container_token", "rb");
        if (tf != NULL) {
            const size_t got = fread(token, 1, sizeof token - 1, tf);
            fclose(tf);
            token[got] = '\0';
            token[strcspn(token, "\r\n")] = '\0';
            if (token[0] != '\0') {
                snprintf(idVar, sizeof idVar, "SOMMELIER_VM_IDENTIFIER=%s", token);
                haveId = 1;
            }
        }
    }
    for (char **e = environ; e != NULL && *e != NULL; e++) {
        n++;
    }
    envp = calloc(n + 3, sizeof *envp);
    if (envp == NULL) {
        snprintf(why, whySize, "no memory");
        return WB_PRIV_NOT_STARTED;
    }
    n = 0;
    for (char **e = environ; e != NULL && *e != NULL; e++) {
        if (strncmp(*e, "XDG_RUNTIME_DIR=", 16) != 0) {
            envp[n++] = *e;
        }
    }
    envp[n++] = dirVar;
    if (haveId) {
        envp[n++] = idVar;
    }
    envp[n] = NULL;
    sigemptyset(&none);
    clock_gettime(CLOCK_MONOTONIC, &t0);
    /* between fork and exec only async-signal-safe calls (the game has
       threads); every signal at its default, none blocked; the kernel ends
       the child when the game ends without collecting it */
    pid = fork();
    if (pid == 0) {
        struct sigaction dfl;
        int nul;
        memset(&dfl, 0, sizeof dfl);
        dfl.sa_handler = SIG_DFL;
        for (int sig = 1; sig < 65; sig++) {
            (void)sigaction(sig, &dfl, NULL);
        }
        (void)sigprocmask(SIG_SETMASK, &none, NULL);
        (void)prctl(PR_SET_PDEATHSIG, SIGTERM);
        if (getppid() != parent) {
            _exit(125); /* the game ended meanwhile */
        }
        nul = open("/dev/null", O_RDONLY);
        if (nul >= 0) {
            (void)dup2(nul, 0);
        }
        execve(prog, argv, envp);
        _exit(127);
    }
    {
        const int rc = pid < 0 ? errno : 0;
        free(envp);
        if (rc != 0) {
            snprintf(why, whySize, "fork: %s", strerror(rc));
            s_name[0] = '\0';
            return WB_PRIV_NOT_STARTED;
        }
    }
    s_pid = pid;
    if (!s_atexit) {
        s_atexit = 1;
        (void)atexit(win_bridge_stop);
    }
    /* its socket: there once it takes a connection */
    while (since(&t0) * 1000.0 < (double)(s_ceilingMs > 0 ? s_ceilingMs : WIN_BRIDGE_START_MS)) {
        const struct timespec ts = {0, 20000000};
        if (waitpid(pid, &status, WNOHANG) == pid) {
            s_pid = -1;
            unlink_files(s_dir, s_name);
            s_name[0] = '\0';
            if (WIFSIGNALED(status)) {
                snprintf(why, whySize, "it ended by signal %d after %.2f s", WTERMSIG(status),
                         since(&t0));
            } else {
                snprintf(why, whySize, "it ended with status %d after %.2f s",
                         WIFEXITED(status) ? WEXITSTATUS(status) : -1, since(&t0));
            }
            return WB_PRIV_NOT_STARTED;
        }
        if (win_bridge_probe_connect(path, 0) == WB_SOCK_ANSWERS) {
            up = 1;
            break;
        }
        nanosleep(&ts, NULL);
    }
    if (!up) {
        snprintf(why, whySize, "its socket was not there after %.2f s", since(&t0));
        win_bridge_stop();
        return WB_PRIV_NOT_STARTED;
    }
    {
        double secs = 0.0;
        const double startSecs = since(&t0);
        const WbSock s = win_bridge_probe_wayland(path, limitMs, &secs);
        r = s == WB_SOCK_ANSWERS ? WB_PRIV_ANSWERS
                                 : (s == WB_SOCK_SILENT ? WB_PRIV_SILENT : WB_PRIV_ENDS);
        snprintf(why, whySize,
                 "pid %ld, socket %s there after %.2f s, asked for its globals: %s (%.2f s)",
                 (long)pid, s_name, startSecs, win_bridge_sock_words(s), secs);
    }
    if (r != WB_PRIV_ANSWERS) {
        win_bridge_stop();
    }
    return r;
}

int win_bridge_sweep(const char *runtimeDir)
{
    DIR *d;
    struct dirent *e;
    int n = 0;
    if (runtimeDir == NULL || runtimeDir[0] == '\0' || (d = opendir(runtimeDir)) == NULL) {
        return 0;
    }
    while ((e = readdir(d)) != NULL) {
        const long pid = win_bridge_name_pid(e->d_name);
        char p[700];
        if (pid <= 0 || pid == (long)getpid() || kill((pid_t)pid, 0) == 0 || errno != ESRCH) {
            continue; /* not ours, or its process is there */
        }
        snprintf(p, sizeof p, "%s/%s", runtimeDir, e->d_name);
        if (unlink(p) == 0) {
            n++;
        }
    }
    closedir(d);
    return n;
}

#else /* Windows, macOS, Android: no such bridge */

void win_bridge_start_ceiling(int ms)
{
    (void)ms;
}

int win_bridge_program_find(const char *root, char *out, size_t size)
{
    (void)root;
    if (size > 0) {
        out[0] = '\0';
    }
    return 0;
}

WbSock win_bridge_probe_wayland(const char *path, int limitMs, double *secs)
{
    (void)path;
    (void)limitMs;
    if (secs != NULL) {
        *secs = 0.0;
    }
    return WB_SOCK_NOT_SET;
}

WbSock win_bridge_probe_x(const char *path, int limitMs, double *secs)
{
    return win_bridge_probe_wayland(path, limitMs, secs);
}

WbSock win_bridge_probe_connect(const char *path, int abstract)
{
    (void)path;
    (void)abstract;
    return WB_SOCK_NOT_SET;
}

WbPrivate win_bridge_start(const char *program, const char *runtimeDir, int limitMs, char *why,
                           size_t whySize)
{
    (void)program;
    (void)runtimeDir;
    (void)limitMs;
    if (why != NULL && whySize > 0) {
        why[0] = '\0';
    }
    return WB_PRIV_NOT_TRIED;
}

const char *win_bridge_name(void)
{
    return "";
}

long win_bridge_pid(void)
{
    return -1;
}

void win_bridge_stop(void) {}

int win_bridge_sweep(const char *runtimeDir)
{
    (void)runtimeDir;
    return 0;
}

#endif /* WIN_BRIDGE_LINUX */
