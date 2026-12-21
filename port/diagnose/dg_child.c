/*
 * port/diagnose/dg_child.c
 *
 * One probe in a child process with a time limit (dg_child.h).
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE /* pipe2, CPU_COUNT, dladdr, nftw's FTW_DEPTH, setenv */
#endif
#include "dg_child.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "end_watch.h" /* the signals' names and meanings, as the game's log words them */

#if defined(__linux__)
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char **environ;
#endif

volatile long dg_child_pid;

#define DG_TAIL_BYTES (32u * 1024u)
#define DG_LINE_MAX 4096

/* the crash signals, which end_watch.h (the ending signals) does not name */
static const struct {
    int sig;
    const char *name, *meaning;
} kCrash[] = {
    {SIGSEGV, "SIGSEGV", "a crash: a read or write of memory the program does not have"},
    {SIGBUS, "SIGBUS",
     "a crash: a read or write the memory cannot do, such as a mapped file cut short"},
    {SIGILL, "SIGILL", "a crash: an instruction this processor does not have"},
    {SIGFPE, "SIGFPE", "a crash: an arithmetic fault, such as a whole number divided by zero"},
    {SIGABRT, "SIGABRT",
     "the program or a library stopped itself (abort), usually after a failed check"},
    {SIGTRAP, "SIGTRAP", "a trap, such as a library's own stop for a fault it found"},
    {SIGKILL, "SIGKILL",
     "an end that cannot be refused: by the check at its limit, or the system when memory ran out"},
};

const char *dg_signal_words(int sig)
{
    static char buf[256];
    for (size_t i = 0; i < sizeof kCrash / sizeof kCrash[0]; i++) {
        if (kCrash[i].sig == sig) {
            snprintf(buf, sizeof buf, "%s (%s)", kCrash[i].name, kCrash[i].meaning);
            return buf;
        }
    }
    snprintf(buf, sizeof buf, "%s (%s)", end_watch_signal_name(sig), end_watch_signal_meaning(sig));
    if (strncmp(buf, "a signal", 8) == 0 || strncmp(buf, "signal", 6) == 0) {
        snprintf(buf, sizeof buf, "signal %d (%s)", sig, end_watch_signal_meaning(sig));
    }
    return buf;
}

const char *dg_signal_name(int sig)
{
    static char buf[32];
    for (size_t i = 0; i < sizeof kCrash / sizeof kCrash[0]; i++) {
        if (kCrash[i].sig == sig) {
            return kCrash[i].name;
        }
    }
    const char *n = end_watch_signal_name(sig);
    if (strncmp(n, "SIG", 3) == 0) {
        return n;
    }
    snprintf(buf, sizeof buf, "signal %d", sig);
    return buf;
}

int dg_child_parse_line(const char *line, char *a, size_t an, char *b, size_t bn, double *secs)
{
    if (an > 0) {
        a[0] = '\0';
    }
    if (bn > 0) {
        b[0] = '\0';
    }
    if (line == NULL || strncmp(line, "@@", 2) != 0) {
        return 0;
    }
    if (strncmp(line, "@@stage ", 8) == 0) {
        const char *p = line + 8;
        const size_t n = strcspn(p, " ");
        char *end = NULL;
        double s;
        if (n == 0 || p[n] != ' ') {
            return 0;
        }
        s = strtod(p + n + 1, &end);
        if (end == p + n + 1 || !(s > 0.0)) {
            return 0;
        }
        snprintf(a, an, "%.*s", (int)n, p);
        if (secs != NULL) {
            *secs = s;
        }
        return 1;
    }
    if (line[2] == ' ') {
        const char *p = line + 3;
        const size_t n = strcspn(p, " ");
        if (n == 0) {
            return 0;
        }
        snprintf(a, an, "%.*s", (int)n, p);
        snprintf(b, bn, "%s", p[n] == ' ' ? p + n + 1 : "");
        return 2;
    }
    return 0;
}

const char *dg_child_get(const DgChildResult *r, const char *key)
{
    for (int i = r->nkv - 1; i >= 0; i--) {
        if (strcmp(r->kv[i].key, key) == 0) {
            return r->kv[i].val;
        }
    }
    return NULL;
}

size_t dg_child_end_words(const DgChildResult *r, char *out, size_t size)
{
    char where[96] = "";
    int n = 0;
    if (size == 0) {
        return 0;
    }
    if (r->stage[0] != '\0') {
        snprintf(where, sizeof where, ", in its stage \"%s\"", r->stage);
    }
    switch (r->end) {
    case DG_END_NOT_RUN:
        n = snprintf(out, size, "not run (%s)", r->notRun[0] != '\0' ? r->notRun : "no reason");
        break;
    case DG_END_EXIT:
        n = snprintf(out, size, "ended by itself with status %d after %.1f s%s", r->status, r->secs,
                     r->status != 0 ? where : "");
        break;
    case DG_END_SIGNAL:
        n = snprintf(out, size, "ended by %s after %.1f s%s", dg_signal_words(r->sig), r->secs,
                     where);
        break;
    case DG_END_LIMIT:
        n = snprintf(out, size,
                     "did not end in %s%s%s limit of %.0f s: ended by the check (%s) after %.1f s",
                     r->stage[0] != '\0' ? "its stage \"" : "its", r->stage,
                     r->stage[0] != '\0' ? "\"'s" : "", r->stageLimitS,
                     r->killed ? "SIGTERM, then SIGKILL" : "SIGTERM", r->secs);
        break;
    case DG_END_STUCK:
        n = snprintf(out, size,
                     "did not end in %s%s%s limit of %.0f s, nor after SIGKILL (stuck inside the "
                     "kernel, as in a driver's call): left behind after %.1f s",
                     r->stage[0] != '\0' ? "its stage \"" : "its", r->stage,
                     r->stage[0] != '\0' ? "\"'s" : "", r->stageLimitS, r->secs);
        break;
    }
    if (n < 0) {
        out[0] = '\0';
        return 0;
    }
    if ((size_t)n < size && !(r->end == DG_END_EXIT && r->status == 0) &&
        r->end != DG_END_NOT_RUN) {
        const int m = snprintf(out + n, size - (size_t)n, "; its last line: %s",
                               r->lastLine[0] != '\0' ? r->lastLine : "none");
        if (m > 0) {
            n += m;
        }
    }
    return (size_t)n < size ? (size_t)n : size - 1;
}

void dg_child_free(DgChildResult *r)
{
    free(r->text);
    r->text = NULL;
    r->textLen = 0;
}

#if defined(__linux__)

static double now_s(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

typedef struct Keep {
    char *head;
    size_t headLen, headCap;
    char *tail;
    size_t tailLen;
    size_t dropped;
} Keep;

/* the text kept: the head up to its size, then the last DG_TAIL_BYTES */
static void keep_line(Keep *k, const char *line, size_t len)
{
    if (k->headLen + len + 1 <= k->headCap && k->tailLen == 0) {
        memcpy(k->head + k->headLen, line, len);
        k->headLen += len;
        k->head[k->headLen++] = '\n';
        k->head[k->headLen] = '\0';
        return;
    }
    if (len + 1 > DG_TAIL_BYTES) {
        k->dropped += len + 1;
        return;
    }
    while (k->tailLen + len + 1 > DG_TAIL_BYTES) {
        const char *nl = memchr(k->tail, '\n', k->tailLen);
        const size_t cut = nl != NULL ? (size_t)(nl - k->tail) + 1 : k->tailLen;
        memmove(k->tail, k->tail + cut, k->tailLen - cut);
        k->tailLen -= cut;
        k->dropped += cut;
    }
    memcpy(k->tail + k->tailLen, line, len);
    k->tailLen += len;
    k->tail[k->tailLen++] = '\n';
}

typedef struct Run {
    const DgChildSpec *spec;
    DgChildResult *out;
    Keep keep;
    char line[DG_LINE_MAX];
    size_t lineLen;
    double deadline, stageStart;
} Run;

static void take_line(Run *r, double t)
{
    char a[DG_KEY_MAX + 8], b[DG_VAL_MAX];
    double secs = 0.0;
    r->line[r->lineLen] = '\0';
    /* a carriage return before the end (a terminal-style library line) */
    if (r->lineLen > 0 && r->line[r->lineLen - 1] == '\r') {
        r->line[--r->lineLen] = '\0';
    }
    if (r->spec->onLine != NULL) {
        r->spec->onLine(r->spec->ctx, r->line);
    }
    switch (dg_child_parse_line(r->line, a, sizeof a, b, sizeof b, &secs)) {
    case 1:
        snprintf(r->out->stage, sizeof r->out->stage, "%s", a);
        r->out->stageLimitS = secs;
        r->stageStart = t;
        r->deadline = t + secs;
        break;
    case 2:
        if (r->out->nkv < DG_MAX_KV) {
            DgKv *kv = &r->out->kv[r->out->nkv++];
            snprintf(kv->key, sizeof kv->key, "%.*s", (int)sizeof kv->key - 1, a);
            snprintf(kv->val, sizeof kv->val, "%.*s", (int)sizeof kv->val - 1, b);
        }
        break;
    default:
        if (r->lineLen > 0) {
            snprintf(r->out->lastLine, sizeof r->out->lastLine, "%.*s",
                     (int)sizeof r->out->lastLine - 1, r->line);
        }
        keep_line(&r->keep, r->line, r->lineLen);
        break;
    }
    r->lineLen = 0;
}

static void take_bytes(Run *r, const char *buf, size_t n, double t)
{
    for (size_t i = 0; i < n; i++) {
        if (buf[i] == '\n') {
            take_line(r, t);
        } else if (r->lineLen < sizeof r->line - 1) {
            r->line[r->lineLen++] = buf[i];
        } else {
            take_line(r, t); /* a line longer than the buffer: kept in pieces */
            r->line[r->lineLen++] = buf[i];
        }
    }
}

/* the child's environment: the parent's, with envDrop's names and
   envSet's names taken out, then envSet's entries */
static char **child_env(const DgChildSpec *s)
{
    size_t n = 0, m = 0;
    for (char **e = environ; e != NULL && *e != NULL; e++) {
        n++;
    }
    for (char *const *e = s->envSet; e != NULL && *e != NULL; e++) {
        n++;
    }
    char **env = calloc(n + 1, sizeof *env);
    if (env == NULL) {
        return NULL;
    }
    for (char **e = environ; e != NULL && *e != NULL; e++) {
        const size_t nameLen = strcspn(*e, "=");
        int drop = 0;
        for (char *const *d = s->envDrop; d != NULL && *d != NULL && !drop; d++) {
            drop = strlen(*d) == nameLen && strncmp(*d, *e, nameLen) == 0;
        }
        for (char *const *d = s->envSet; d != NULL && *d != NULL && !drop; d++) {
            drop = strcspn(*d, "=") == nameLen && strncmp(*d, *e, nameLen) == 0;
        }
        if (!drop) {
            env[m++] = *e;
        }
    }
    for (char *const *e = s->envSet; e != NULL && *e != NULL; e++) {
        env[m++] = *e;
    }
    env[m] = NULL;
    return env;
}

static int reap(pid_t pid, int *status, double waitS)
{
    const double until = now_s() + waitS;
    for (;;) {
        const pid_t w = waitpid(pid, status, WNOHANG);
        if (w == pid) {
            return 1;
        }
        if (w < 0 && errno != EINTR) {
            return -1;
        }
        if (now_s() >= until) {
            return 0;
        }
        const struct timespec ts = {0, 20 * 1000 * 1000};
        nanosleep(&ts, NULL);
    }
}

int dg_child_run(const DgChildSpec *spec, DgChildResult *out)
{
    int fds[2], status = 0, exited = 0, eof = 0;
    Run r;
    char **env;
    pid_t pid;
    const double t0 = now_s();

    memset(out, 0, sizeof *out);
    memset(&r, 0, sizeof r);
    r.spec = spec;
    r.out = out;
    r.keep.headCap = spec->keepBytes != 0 ? spec->keepBytes : 256u * 1024u;
    r.keep.head = malloc(r.keep.headCap + 1);
    r.keep.tail = malloc(DG_TAIL_BYTES + 1);
    if (r.keep.head == NULL || r.keep.tail == NULL) {
        free(r.keep.head);
        free(r.keep.tail);
        snprintf(out->notRun, sizeof out->notRun, "out of memory");
        return -1;
    }
    r.keep.head[0] = '\0';
    r.deadline = t0 + (spec->firstLimitS > 0.0 ? spec->firstLimitS : 10.0);
    r.stageStart = t0;
    out->stageLimitS = spec->firstLimitS > 0.0 ? spec->firstLimitS : 10.0;
    if (pipe2(fds, O_CLOEXEC) != 0) {
        snprintf(out->notRun, sizeof out->notRun, "pipe: %s", strerror(errno));
        free(r.keep.head);
        free(r.keep.tail);
        return -1;
    }
    env = child_env(spec);
    if (env == NULL) {
        close(fds[0]);
        close(fds[1]);
        free(r.keep.head);
        free(r.keep.tail);
        snprintf(out->notRun, sizeof out->notRun, "out of memory");
        return -1;
    }
    pid = fork();
    if (pid == 0) {
        /* between fork and exec only async-signal-safe calls; every signal
           at its default (the parent ignores SIGPIPE, and an ignored signal
           stays ignored across exec), none blocked, a process group of its
           own so the limit ends what it started too */
        struct sigaction dfl;
        sigset_t none;
        memset(&dfl, 0, sizeof dfl);
        dfl.sa_handler = SIG_DFL;
        for (int sig = 1; sig < 65; sig++) {
            (void)sigaction(sig, &dfl, NULL);
        }
        sigemptyset(&none);
        (void)sigprocmask(SIG_SETMASK, &none, NULL);
        (void)setpgid(0, 0);
        const int nul = open("/dev/null", O_RDONLY | O_CLOEXEC);
        if (nul >= 0) {
            (void)dup2(nul, 0);
        }
        if (dup2(fds[1], 1) < 0 || dup2(fds[1], 2) < 0) {
            _exit(126);
        }
        execve(spec->argv[0], spec->argv, env);
        _exit(127);
    }
    free(env);
    close(fds[1]);
    if (pid < 0) {
        snprintf(out->notRun, sizeof out->notRun, "fork: %s", strerror(errno));
        close(fds[0]);
        free(r.keep.head);
        free(r.keep.tail);
        return -1;
    }
    (void)setpgid(pid, pid); /* the same from this side: no race with a quick kill */
    dg_child_pid = (long)pid;
    (void)fcntl(fds[0], F_SETFL, fcntl(fds[0], F_GETFL) | O_NONBLOCK);

    for (;;) {
        char buf[8192];
        struct pollfd p = {fds[0], POLLIN, 0};
        double t = now_s();
        if (!exited) {
            const pid_t w = waitpid(pid, &status, WNOHANG);
            if (w == pid) {
                exited = 1;
            }
        }
        if (exited && eof) {
            break;
        }
        if (exited) {
            /* what is left in the pipe, then done (a grandchild may hold
               the pipe open: it is not waited for) */
            if (poll(&p, 1, 200) <= 0) {
                break;
            }
        } else if (t >= r.deadline) {
            /* the limit: SIGTERM to its group, SIGKILL after the grace */
            out->end = DG_END_LIMIT;
            out->sig = SIGTERM;
            (void)kill(-pid, SIGTERM);
            (void)kill(pid, SIGTERM);
            if (reap(pid, &status, spec->graceS > 0.0 ? spec->graceS : 2.0) != 1) {
                out->killed = 1;
                out->sig = SIGKILL;
                (void)kill(-pid, SIGKILL);
                (void)kill(pid, SIGKILL);
                if (reap(pid, &status, spec->stuckS > 0.0 ? spec->stuckS : 5.0) != 1) {
                    out->end = DG_END_STUCK;
                }
            }
            /* its last words */
            while (read(fds[0], buf, sizeof buf) > 0) {}
            break;
        } else {
            int ms = (int)((r.deadline - t) * 1000.0) + 1;
            if (ms > 100) {
                ms = 100; /* the exit is checked between reads */
            }
            const int pr = poll(&p, 1, ms);
            if (pr < 0 && errno == EINTR) {
                continue;
            }
            if (pr <= 0) {
                continue;
            }
        }
        const ssize_t got = read(fds[0], buf, sizeof buf);
        if (got > 0) {
            take_bytes(&r, buf, (size_t)got, now_s());
        } else if (got == 0) {
            eof = 1;
            if (!exited) {
                /* its output closed while it runs on: wait for its end
                   (or the limit) without reading */
                for (;;) {
                    const pid_t w = waitpid(pid, &status, WNOHANG);
                    if (w == pid) {
                        exited = 1;
                        break;
                    }
                    if (now_s() >= r.deadline) {
                        break;
                    }
                    const struct timespec ts = {0, 20 * 1000 * 1000};
                    nanosleep(&ts, NULL);
                }
            }
        } else if (errno != EAGAIN && errno != EINTR) {
            eof = 1;
        }
    }
    close(fds[0]);
    /* what the child left behind in its group (a helper it started) ends
       with it */
    (void)kill(-pid, SIGKILL);
    dg_child_pid = 0;
    if (r.lineLen > 0) {
        take_line(&r, now_s());
    }
    {
        const double t = now_s();
        out->secs = t - t0;
        out->stageSecs = t - r.stageStart;
    }
    if (out->end != DG_END_LIMIT && out->end != DG_END_STUCK) {
        if (WIFSIGNALED(status)) {
            out->end = DG_END_SIGNAL;
            out->sig = WTERMSIG(status);
        } else {
            out->end = DG_END_EXIT;
            out->status = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
        }
    }
    /* the text: the head, the note of what was left out, the tail */
    {
        const size_t extra = r.keep.tailLen + 96;
        char *text = realloc(r.keep.head, r.keep.headLen + extra + 1);
        if (text != NULL) {
            size_t at = r.keep.headLen;
            if (r.keep.dropped > 0 || r.keep.tailLen > 0) {
                at += (size_t)snprintf(text + at, extra,
                                       "[... %zu bytes of its output not kept ...]\n",
                                       r.keep.dropped);
            }
            memcpy(text + at, r.keep.tail, r.keep.tailLen);
            at += r.keep.tailLen;
            text[at] = '\0';
            out->text = text;
            out->textLen = at;
        } else {
            out->text = r.keep.head;
            out->textLen = r.keep.headLen;
        }
        out->dropped = r.keep.dropped;
        free(r.keep.tail);
    }
    return 0;
}

#else /* not Linux */

int dg_child_run(const DgChildSpec *spec, DgChildResult *out)
{
    (void)spec;
    memset(out, 0, sizeof *out);
    snprintf(out->notRun, sizeof out->notRun, "Linux only");
    return -1;
}

#endif

size_t dg_child_cache_var(const char *cacheDir, char *out, size_t size)
{
    int n;
    if (size == 0) {
        return 0;
    }
    if (cacheDir != NULL && cacheDir[0] != '\0') {
        n = snprintf(out, size, "MESA_SHADER_CACHE_DIR=%s", cacheDir);
    } else {
        n = snprintf(out, size, "MESA_SHADER_CACHE_DISABLE=true");
    }
    if (n < 0 || (size_t)n >= size) {
        /* no room for the folder's path: no cache rather than the player's */
        n = snprintf(out, size, "MESA_SHADER_CACHE_DISABLE=true");
    }
    return n > 0 && (size_t)n < size ? (size_t)n : 0;
}
