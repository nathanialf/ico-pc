/*
 * port/platform/card_bridge.c: see card_bridge.h.
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "card_bridge.h"

#include <stdio.h>
#include <string.h>

#if defined(__linux__) && !defined(__ANDROID__)

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char **environ;

static const char *sig_name(int sig, char *buf, size_t size)
{
    const char *n = sig == SIGSEGV   ? "SIGSEGV"
                    : sig == SIGABRT ? "SIGABRT"
                    : sig == SIGBUS  ? "SIGBUS"
                    : sig == SIGPIPE ? "SIGPIPE"
                    : sig == SIGTERM ? "SIGTERM"
                    : sig == SIGKILL ? "SIGKILL"
                    : sig == SIGILL  ? "SIGILL"
                                     : NULL;
    if (n != NULL) {
        snprintf(buf, size, "%s", n);
    } else {
        snprintf(buf, size, "signal %d", sig);
    }
    return buf;
}

static void end_words(int status, char *how, size_t size)
{
    char name[24];
    if (how == NULL || size == 0) {
        return;
    }
    if (WIFSIGNALED(status)) {
        snprintf(how, size, "by %s", sig_name(WTERMSIG(status), name, sizeof name));
    } else if (WIFEXITED(status) && WEXITSTATUS(status) != 0) {
        snprintf(how, size, "with status %d", WEXITSTATUS(status));
    } else {
        how[0] = '\0';
    }
}

int card_bridge_spawn(const char *program, char *const argv[], const char *const *set,
                      const char *logPath, int keepFd, CardBridge *b, char *why, size_t size)
{
    char idVar[160], token[96] = "";
    char **envp;
    size_t n = 0, sets = 0;
    int haveId = 0;
    sigset_t none;
    const pid_t parent = getpid();
    pid_t pid;

    b->pid = -1;
    if (program == NULL || access(program, X_OK) != 0) {
        snprintf(why, size, "%.200s: %s", program != NULL ? program : "(no program)",
                 strerror(errno));
        return -1;
    }
    /* the virtual machine's name for ChromeOS, as the session's own bridge
       service sets it (win_bridge.c) */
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
    while (set != NULL && set[sets] != NULL) {
        sets++;
    }
    for (char **e = environ; e != NULL && *e != NULL; e++) {
        n++;
    }
    envp = calloc(n + sets + 2, sizeof *envp);
    if (envp == NULL) {
        snprintf(why, size, "no memory");
        return -1;
    }
    n = 0;
    for (char **e = environ; e != NULL && *e != NULL; e++) {
        int out = strncmp(*e, "WAYLAND_SOCKET=", 15) == 0; /* never a connection of this
                                                              process's own */
        for (size_t i = 0; i < sets; i++) {
            const size_t name = strcspn(set[i], "=") + 1;
            out = out || strncmp(*e, set[i], name) == 0;
        }
        if (!out) {
            envp[n++] = *e;
        }
    }
    if (haveId) {
        envp[n++] = idVar;
    }
    for (size_t i = 0; i < sets; i++) {
        envp[n++] = (char *)set[i];
    }
    envp[n] = NULL;
    sigemptyset(&none);
    /* between fork and exec only async-signal-safe calls (the game has
       threads) */
    pid = fork();
    if (pid == 0) {
        struct sigaction dfl;
        const struct rlimit noCore = {0, 0};
        int fd;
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
        (void)setrlimit(RLIMIT_CORE, &noCore);
        fd = open("/dev/null", O_RDONLY);
        if (fd >= 0) {
            (void)dup2(fd, 0);
        }
        fd = logPath != NULL ? open(logPath, O_WRONLY | O_CREAT | O_TRUNC | O_APPEND, 0600)
                             : open("/dev/null", O_WRONLY);
        if (fd >= 0) {
            (void)dup2(fd, 1);
            (void)dup2(fd, 2);
        }
        /* its end of the pair or the pipe stays open across the exec */
        (void)fcntl(keepFd, F_SETFD, 0);
        execve(program, argv, envp);
        _exit(127);
    }
    {
        const int rc = pid < 0 ? errno : 0;
        free(envp);
        if (rc != 0) {
            snprintf(why, size, "fork: %s", strerror(rc));
            return -1;
        }
    }
    b->pid = (long)pid;
    return 0;
}

int card_bridge_start(const char *program, const char *card, const char *logPath, CardBridge *b,
                      char *why, size_t size)
{
    char fdArg[48], cardArg[128];
    int sv[2];

    b->pid = -1;
    b->clientFd = -1;
    if (why != NULL && size > 0) {
        why[0] = '\0';
    }
    if (card == NULL || strlen(card) >= sizeof cardArg - 24) {
        snprintf(why, size, "no node named");
        return -1;
    }
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sv) != 0) {
        snprintf(why, size, "socketpair: %s", strerror(errno));
        return -1;
    }
    snprintf(fdArg, sizeof fdArg, "--client-fd=%d", sv[0]);
    snprintf(cardArg, sizeof cardArg, "--force-drm-device=%s", card);
    {
        char *argv[] = {(char *)program,
                        fdArg,
                        cardArg,
                        (char *)"--enable-linux-dmabuf",
                        (char *)"--stable-scaling",
                        NULL};
        if (card_bridge_spawn(program, argv, NULL, logPath, sv[0], b, why, size) != 0) {
            close(sv[0]);
            close(sv[1]);
            return -1;
        }
    }
    close(sv[0]);
    b->clientFd = sv[1];
    return 0;
}

int card_bridge_client_inherit(const CardBridge *b, int on)
{
    if (b->clientFd < 0) {
        return -1;
    }
    return fcntl(b->clientFd, F_SETFD, on ? 0 : FD_CLOEXEC);
}

int card_bridge_running(long pid)
{
    char path[64], line[256] = "";
    snprintf(path, sizeof path, "/proc/%ld/stat", pid);
    FILE *f = pid > 0 ? fopen(path, "r") : NULL;
    if (f == NULL) {
        return 0;
    }
    if (fgets(line, sizeof line, f) == NULL) {
        line[0] = '\0';
    }
    fclose(f);
    /* "<pid> (<name>) <state> ..." */
    const char *end = strrchr(line, ')');
    return end != NULL && end[1] == ' ' && end[2] != 'Z' && end[2] != 'X';
}

int card_bridge_alive(CardBridge *b, char *how, size_t size)
{
    int status = 0;
    if (how != NULL && size > 0) {
        how[0] = '\0';
    }
    if (b->pid <= 0) {
        return 0;
    }
    if (waitpid((pid_t)b->pid, &status, WNOHANG) == (pid_t)b->pid) {
        b->pid = -1;
        end_words(status, how, size);
        if (how != NULL && size > 0 && how[0] == '\0') {
            snprintf(how, size, "with status 0");
        }
        return 0;
    }
    return 1;
}

static double now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * 1000.0 + (double)t.tv_nsec / 1e6;
}

/* waits for its end for ms; 1 collected (*status), 0 still running */
static int reap(pid_t pid, int ms, int *status)
{
    const double t0 = now_ms();
    for (;;) {
        const struct timespec ts = {0, 5 * 1000 * 1000};
        const pid_t w = waitpid(pid, status, WNOHANG);
        if (w == pid || (w < 0 && errno != EINTR)) {
            return 1;
        }
        if (now_ms() - t0 >= (double)ms) {
            return 0;
        }
        nanosleep(&ts, NULL);
    }
}

int card_bridge_ready(CardBridge *b, int limitMs, char *how, size_t size)
{
    /* wl_display (object 1) request 0, sync, with the new callback's id 2;
       the answer: object 2 event 0 (done, one word) and object 1 event 1
       (delete_id 2), 12 bytes each, in the machine's byte order */
    const uint32_t ask[3] = {1u, (12u << 16) | 0u, 2u};
    unsigned char answer[24];
    size_t got = 0;
    const double t0 = now_ms();
    int status = 0;

    if (how != NULL && size > 0) {
        how[0] = '\0';
    }
    if (b->pid <= 0 || b->clientFd < 0) {
        snprintf(how, size, "it is not running");
        return 0;
    }
    if (send(b->clientFd, ask, sizeof ask, MSG_NOSIGNAL) != (ssize_t)sizeof ask) {
        if (reap((pid_t)b->pid, 2000, &status)) {
            b->pid = -1;
            end_words(status, how, size);
            if (how[0] == '\0') {
                snprintf(how, size, "with status 0");
            }
        } else {
            snprintf(how, size, "it closed the connection and is still running");
        }
        return 0;
    }
    while (got < sizeof answer) {
        struct pollfd p = {b->clientFd, POLLIN, 0};
        const double left = (double)limitMs - (now_ms() - t0);
        ssize_t n;
        if (left <= 0.0) {
            snprintf(how, size, "it gave no answer within %.1f s", (double)limitMs / 1000.0);
            return 0;
        }
        if (poll(&p, 1, (int)(left < 50.0 ? left + 1.0 : 50.0)) < 0 && errno != EINTR) {
            snprintf(how, size, "poll: %s", strerror(errno));
            return 0;
        }
        if ((p.revents & (POLLIN | POLLHUP | POLLERR)) == 0) {
            continue;
        }
        n = recv(b->clientFd, answer + got, sizeof answer - got, MSG_DONTWAIT);
        if (n > 0) {
            got += (size_t)n;
        } else if (n == 0 || (errno != EAGAIN && errno != EINTR)) {
            /* the connection closed: it ended, or is ending */
            if (reap((pid_t)b->pid, 2000, &status)) {
                b->pid = -1;
                end_words(status, how, size);
                if (how[0] == '\0') {
                    snprintf(how, size, "with status 0");
                }
            } else {
                snprintf(how, size, "it closed the connection and is still running");
            }
            return 0;
        }
    }
    {
        uint32_t w[6];
        memcpy(w, answer, sizeof w);
        if (!(w[0] == 2u && w[1] == ((12u << 16) | 0u) && w[3] == 1u &&
              w[4] == ((12u << 16) | 1u) && w[5] == 2u)) {
            snprintf(how, size, "its answer is not a Wayland server's (%08x %08x %08x %08x)",
                     (unsigned)w[0], (unsigned)w[1], (unsigned)w[3], (unsigned)w[4]);
            return 0;
        }
    }
    return 1;
}

void card_bridge_stop(CardBridge *b, int waitMs, char *how, size_t size)
{
    int status = 0;
    if (how != NULL && size > 0) {
        how[0] = '\0';
    }
    if (b->clientFd >= 0) {
        close(b->clientFd);
        b->clientFd = -1;
    }
    if (b->pid <= 0) {
        return;
    }
    if (reap((pid_t)b->pid, waitMs, &status)) {
        end_words(status, how, size);
    } else {
        (void)kill((pid_t)b->pid, SIGTERM);
        if (reap((pid_t)b->pid, 1000, &status)) {
            if (WIFSIGNALED(status) && WTERMSIG(status) == SIGTERM) {
                snprintf(how, size, "at the game's SIGTERM");
            } else {
                end_words(status, how, size);
            }
        } else {
            (void)kill((pid_t)b->pid, SIGKILL);
            while (waitpid((pid_t)b->pid, &status, 0) < 0 && errno == EINTR) {}
            snprintf(how, size, "at the game's SIGKILL (it did not end at SIGTERM)");
        }
    }
    b->pid = -1;
}

#else /* not a Linux desktop */

int card_bridge_start(const char *program, const char *card, const char *logPath, CardBridge *b,
                      char *why, size_t size)
{
    (void)program;
    (void)card;
    (void)logPath;
    b->pid = -1;
    b->clientFd = -1;
    snprintf(why, size, "not a Linux desktop");
    return -1;
}

int card_bridge_client_inherit(const CardBridge *b, int on)
{
    (void)b;
    (void)on;
    return -1;
}

int card_bridge_running(long pid)
{
    (void)pid;
    return 0;
}

int card_bridge_alive(CardBridge *b, char *how, size_t size)
{
    (void)b;
    if (how != NULL && size > 0) {
        how[0] = '\0';
    }
    return 0;
}

int card_bridge_ready(CardBridge *b, int limitMs, char *how, size_t size)
{
    (void)limitMs;
    return card_bridge_alive(b, how, size);
}

void card_bridge_stop(CardBridge *b, int waitMs, char *how, size_t size)
{
    (void)b;
    (void)waitMs;
    if (how != NULL && size > 0) {
        how[0] = '\0';
    }
}

#endif
