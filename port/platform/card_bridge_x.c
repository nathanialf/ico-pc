/*
 * port/platform/card_bridge_x.c: see card_bridge_x.h.
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "card_bridge_x.h"

#include <stdio.h>
#include <string.h>

#if defined(__linux__) && !defined(__ANDROID__)

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/sched.h> /* <sched.h> is the game's own scheduler on this build's path */
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/file.h>
#include <sys/mount.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

int card_bridge_x_start(const char *program, const char *self, const char *card, const char *render,
                        const char *logPath, CardBridge *b, char *why, size_t size)
{
    char cardArg[128], prefixArg[1200], told[256];
    int p[2];

    b->pid = -1;
    b->clientFd = -1;
    b->xPid = 0;
    if (size > 0) {
        why[0] = '\0';
    }
    /* the program splits the prefix at spaces and has a quote mark for a
       path that holds one, but none for the mark itself */
    if (self == NULL || strchr(self, '"') != NULL || strlen(self) + 32 > sizeof prefixArg ||
        card == NULL || render == NULL || strlen(card) + strlen(render) + 24 > sizeof told ||
        strlen(card) + 24 > sizeof cardArg) {
        snprintf(why, size, "this program's own file or the node cannot be named to it");
        return -1;
    }
    if (pipe2(p, O_CLOEXEC) != 0) {
        snprintf(why, size, "pipe: %s", strerror(errno));
        return -1;
    }
    snprintf(cardArg, sizeof cardArg, "--force-drm-device=%s", card);
    snprintf(prefixArg, sizeof prefixArg, "--xwayland-cmd-prefix=\"%s\"", self);
    snprintf(told, sizeof told, CARD_BRIDGE_X_ENV "=%d %s %s", p[1], card, render);
    {
        char *argv[] = {(char *)program,
                        (char *)"-X",
                        (char *)"--glamor",
                        cardArg,
                        (char *)"--enable-linux-dmabuf",
                        (char *)"--stable-scaling",
                        (char *)"--enable-xshape",
                        (char *)"--no-exit-with-child",
                        prefixArg,
                        (char *)self,
                        NULL};
        /* the session's own bridge has the clipboard */
        const char *set[] = {told, "SOMMELIER_CLIPBOARD_MANAGER=0", NULL};
        if (card_bridge_spawn(program, argv, set, logPath, p[1], b, why, size) != 0) {
            close(p[0]);
            close(p[1]);
            return -1;
        }
    }
    close(p[1]);
    b->clientFd = p[0];
    return 0;
}

/* the bridge program's files for display in the runtime folder (its socket
   for input methods and the lock it holds while it runs): removed when no
   process holds the lock */
static void files_gone(const char *rt, const char *display)
{
    char path[600];
    int fd;
    snprintf(path, sizeof path, "%.500s/DISPLAY-%.20s-wl.lock", rt, display);
    fd = open(path, O_RDWR | O_CLOEXEC);
    if (fd >= 0) {
        if (flock(fd, LOCK_EX | LOCK_NB) != 0) {
            close(fd);
            return; /* a bridge program of another display server's has it now */
        }
        (void)unlink(path);
        path[strlen(path) - 5] = '\0';
        (void)unlink(path);
        close(fd);
    }
}

/* a file with the display's name, so a start after a killed run knows which
   of those files were the game's */
static void marker(const char *display, int put)
{
    const char *rt = getenv("XDG_RUNTIME_DIR");
    char path[600];
    if (rt == NULL || rt[0] == '\0') {
        return;
    }
    snprintf(path, sizeof path, "%.500s/" CARD_BRIDGE_X_MARK "%ld", rt, (long)getpid());
    if (!put) {
        (void)unlink(path);
        return;
    }
    const int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (fd >= 0) {
        (void)!write(fd, display, strlen(display));
        close(fd);
    }
}

void card_bridge_x_files(const char *display)
{
    const char *rt = getenv("XDG_RUNTIME_DIR");
    if (rt == NULL || rt[0] == '\0' || display == NULL || display[0] != ':') {
        return;
    }
    files_gone(rt, display);
    marker(display, 0);
}

int card_bridge_x_sweep(void)
{
    const char *rt = getenv("XDG_RUNTIME_DIR");
    const size_t head = strlen(CARD_BRIDGE_X_MARK);
    struct dirent *e;
    int n = 0;
    DIR *d = rt != NULL && rt[0] != '\0' ? opendir(rt) : NULL;
    while (d != NULL && (e = readdir(d)) != NULL) {
        char path[800], display[24] = "", *end = NULL;
        if (strncmp(e->d_name, CARD_BRIDGE_X_MARK, head) != 0) {
            continue;
        }
        const long pid = strtol(e->d_name + head, &end, 10);
        if (pid <= 0 || *end != '\0' || pid == (long)getpid() || card_bridge_running(pid)) {
            continue;
        }
        snprintf(path, sizeof path, "%.500s/%.250s", rt, e->d_name);
        FILE *f = fopen(path, "r");
        if (f != NULL) {
            if (fgets(display, sizeof display, f) == NULL) {
                display[0] = '\0';
            }
            fclose(f);
        }
        if (display[0] == ':') {
            files_gone(rt, display);
        }
        (void)unlink(path);
        n++;
    }
    if (d != NULL) {
        closedir(d);
    }
    return n;
}

static double now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * 1000.0 + (double)t.tv_nsec / 1e6;
}

int card_bridge_x_ready(CardBridge *b, int limitMs, char *display, size_t displaySize, char *how,
                        size_t size)
{
    char line[64];
    size_t have = 0;
    const double t0 = now_ms();

    display[0] = '\0';
    if (size > 0) {
        how[0] = '\0';
    }
    if (b->pid <= 0 || b->clientFd < 0) {
        snprintf(how, size, "it is not running");
        return 0;
    }
    for (;;) {
        struct pollfd p = {b->clientFd, POLLIN, 0};
        const double left = (double)limitMs - (now_ms() - t0);
        if (left <= 0.0) {
            snprintf(how, size, "its X server was not up within %.1f s", (double)limitMs / 1000.0);
            return 0;
        }
        (void)poll(&p, 1, (int)(left < 50.0 ? left + 1.0 : 50.0));
        if ((p.revents & POLLIN) != 0) {
            const ssize_t n = read(b->clientFd, line + have, sizeof line - 1 - have);
            if (n > 0) {
                have += (size_t)n;
                line[have] = '\0';
                /* two lines: the X server's process, then the display */
                for (char *end; (end = strchr(line, '\n')) != NULL;) {
                    *end = '\0';
                    if (strncmp(line, "x ", 2) == 0) {
                        b->xPid = strtol(line + 2, NULL, 10);
                        have -= (size_t)(end + 1 - line);
                        memmove(line, end + 1, have + 1);
                        continue;
                    }
                    if (line[0] != ':' || (size_t)(end - line) >= displaySize) {
                        snprintf(how, size, "it named no display (\"%.20s\")", line);
                        return 0;
                    }
                    memcpy(display, line, (size_t)(end - line) + 1);
                    close(b->clientFd);
                    b->clientFd = -1;
                    marker(display, 1);
                    return 1;
                }
                if (have < sizeof line - 1) {
                    continue;
                }
            }
        }
        if ((p.revents & (POLLHUP | POLLERR)) != 0 || have >= sizeof line - 1) {
            /* every holder of the pipe's other end is gone */
            const struct timespec ts = {0, 20 * 1000 * 1000};
            nanosleep(&ts, NULL);
        }
        if (!card_bridge_alive(b, how, size)) {
            return 0;
        }
    }
}

static int put_file(const char *path, const char *text)
{
    const int fd = open(path, O_WRONLY | O_CLOEXEC);
    int ok;
    if (fd < 0) {
        return -1;
    }
    ok = write(fd, text, strlen(text)) == (ssize_t)strlen(text);
    close(fd);
    return ok ? 0 : -1;
}

/* the X server's own view of the device (card_bridge_x.h) */
static int own_view(const char *card, const char *render, const char **at)
{
    char map[64];
    const unsigned uid = (unsigned)getuid(), gid = (unsigned)getgid();
    *at = "a namespace of its own";
    if (syscall(SYS_unshare, CLONE_NEWUSER | CLONE_NEWNS) != 0) {
        return -1;
    }
    *at = "its user in that namespace";
    (void)put_file("/proc/self/setgroups", "deny");
    snprintf(map, sizeof map, "%u %u 1", gid, gid);
    if (put_file("/proc/self/gid_map", map) != 0) {
        return -1;
    }
    snprintf(map, sizeof map, "%u %u 1", uid, uid);
    if (put_file("/proc/self/uid_map", map) != 0) {
        return -1;
    }
    *at = "the node's second name";
    if (mount(NULL, "/", NULL, MS_REC | MS_PRIVATE, NULL) != 0 ||
        mount(card, render, NULL, MS_BIND, NULL) != 0) {
        return -1;
    }
    return 0;
}

/* The same tried first in a process of its own.  A step after the first can be
   refused with the namespace already made (Ubuntu 24.04's AppArmor: the user
   in it), and there is no way back out: the X server would run in a namespace
   where its user is no one and its files may not open. */
static int own_view_allowed(const char *card, const char *render, const char **at)
{
    struct {
        const char *at; /* the same address in both processes */
        int err;
    } said = {"a process to try it in", 0};

    int p[2];
    if (pipe2(p, O_CLOEXEC) != 0) {
        *at = said.at;
        return -1;
    }
    const pid_t pid = fork();
    if (pid == 0) {
        const int bad = own_view(card, render, &said.at);
        said.err = bad ? errno : 0;
        said.at = bad ? said.at : NULL;
        _exit(write(p[1], &said, sizeof said) == (ssize_t)sizeof said ? 0 : 1);
    }
    said.err = pid < 0 ? errno : EIO;
    close(p[1]);
    if (pid > 0) {
        while (read(p[0], &said, sizeof said) < 0 && errno == EINTR) {}
        while (waitpid(pid, NULL, 0) < 0 && errno == EINTR) {}
    }
    close(p[0]);
    *at = said.at;
    errno = said.err;
    return said.at == NULL ? 0 : -1;
}

/* The bridge program's end of the X server's Wayland connection is closed:
   it has ended.  (Its process alone does not tell: an orphan's parent is
   whichever process collects for the session, not always process 1.) */
static int bridge_left(void)
{
    const char *v = getenv("WAYLAND_SOCKET");
    struct pollfd p = {v != NULL ? atoi(v) : -1, POLLIN, 0};
    return p.fd >= 0 && poll(&p, 1, 0) == 1 && (p.revents & (POLLHUP | POLLERR | POLLNVAL)) != 0;
}

int card_bridge_x_child_main(int argc, char **argv)
{
    const char *told = getenv(CARD_BRIDGE_X_ENV), *at = "";
    char card[128] = "", render[128] = "";
    int fd = -1;
    if (told == NULL || sscanf(told, "%d %127s %127s", &fd, card, render) != 3 || fd < 3) {
        fprintf(stderr, "ico_pc: the window bridge's child was not told what to do\n");
        return 2;
    }
    if (argc < 2) {
        const char *d = getenv("DISPLAY");
        char line[64];
        const int n = snprintf(line, sizeof line, "%.40s\n", d != NULL ? d : "");
        return write(fd, line, (size_t)n) == (ssize_t)n ? 0 : 2;
    }
    {
        char line[32];
        const int n = snprintf(line, sizeof line, "x %ld\n", (long)getpid());
        (void)!write(fd, line, (size_t)n); /* the process stays through the exec */
    }
    const pid_t bridge = getppid();
    close(fd);
    (void)unsetenv(CARD_BRIDGE_X_ENV);
    if (own_view_allowed(card, render, &at) != 0 || own_view(card, render, &at) != 0) {
        /* the X server ChromeOS has does without it (card_bridge_x.h) */
        fprintf(stderr, "ico_pc: the X server's view of %s could not be made: %s: %s\n", card, at,
                strerror(errno));
    }
    /* It ends with the bridge program.  An X server whose last client leaves,
       here the bridge as its window manager, starts itself again (its reset),
       and its connection to the bridge being used up it would take the
       session's own Wayland and stay for good (seen in the replica); set
       after the namespace, whose rights clear it. */
    (void)prctl(PR_SET_PDEATHSIG, SIGTERM);
    if (getppid() != bridge || bridge_left()) {
        return 125; /* the bridge program ended before that took hold */
    }
    (void)setenv("WAYLAND_DISPLAY", ".", 1); /* no socket's name: WAYLAND_SOCKET is its way */
    execvp(argv[1], argv + 1);
    fprintf(stderr, "ico_pc: %s: %s\n", argv[1], strerror(errno));
    return 127;
}

#else /* not a Linux desktop */

int card_bridge_x_start(const char *program, const char *self, const char *card, const char *render,
                        const char *logPath, CardBridge *b, char *why, size_t size)
{
    (void)program;
    (void)self;
    (void)card;
    (void)render;
    (void)logPath;
    b->pid = -1;
    b->clientFd = -1;
    snprintf(why, size, "not a Linux desktop");
    return -1;
}

int card_bridge_x_ready(CardBridge *b, int limitMs, char *display, size_t displaySize, char *how,
                        size_t size)
{
    (void)limitMs;
    if (displaySize > 0) {
        display[0] = '\0';
    }
    return card_bridge_alive(b, how, size);
}

void card_bridge_x_files(const char *display)
{
    (void)display;
}

int card_bridge_x_sweep(void)
{
    return 0;
}

int card_bridge_x_child_main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    return 2;
}

#endif
