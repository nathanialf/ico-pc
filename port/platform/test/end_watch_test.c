/*
 * port/platform/test/end_watch_test.c
 *
 * end_watch.h: the words, and on Linux and macOS each new end in a child
 * process: an exit(1) after a library's words on stderr (Xlib's default
 * error handler's shape), an exit the game called its own, every newly
 * covered signal (raised, and SIGPIPE from a real write to a closed pipe),
 * SDL's hand-over of SIGINT and SIGTERM, an end written before a signal
 * or an exit (the callback's 0: the log says the first end stands), and
 * SIGALRM left at its default with no line (the watchdog's box relies on
 * it, diag_host.c).  Each child writes its log to
 * a file in the folder given (argv[1], the build folder) and its end words
 * to a second one; the parent reads both.
 */
#include "end_watch.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int s_fail;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "end_watch_test: %s:%d: ", __FILE__, __LINE__);                        \
            fprintf(stderr, __VA_ARGS__);                                                          \
            fputc('\n', stderr);                                                                   \
            s_fail = 1;                                                                            \
        }                                                                                          \
    } while (0)

static void test_words(void)
{
    char w[END_WATCH_WORDS_MAX];
    end_watch_exit_words(1, "libX11.so.6+0x4a1b0 (_XDefaultError)", w, sizeof w);
    CHECK(strcmp(w, "exit(1) outside the game's own ends, from libX11.so.6+0x4a1b0 "
                    "(_XDefaultError)") == 0,
          "exit words: %s", w);
    end_watch_exit_words(-1, NULL, w, sizeof w);
    CHECK(strcmp(w, "exit() outside the game's own ends") == 0, "exit words: %s", w);
    CHECK(end_watch_frame_is_runtime("libc.so.6+0x47a66 (exit)"), "libc is the runtime");
    CHECK(!end_watch_frame_is_runtime("libX11.so.6+0x4a1b0"), "libX11 is a caller");
    /* a tiny buffer is cut, never overrun */
    char small[8];
    memset(small, 'x', sizeof small);
    end_watch_exit_words(1, "a", small, sizeof small);
    CHECK(small[7] == '\0' && strlen(small) == 7, "cut: %s", small);
}

#if !defined(_WIN32) && !defined(__ANDROID__)

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

static const char *s_dir;
static char s_log[1024], s_words[1024];
static int s_wordsFd = -1;

static int s_endStands; /* an end is already written: the callback's 0 */

static int words_cb(const char *words, int fromExit)
{
    size_t n = strlen(words);
    (void)fromExit;
    if (s_endStands) {
        return 0;
    }
    if (s_wordsFd >= 0) {
        (void)!write(s_wordsFd, words, n);
    }
    return 1;
}

static void slurp(const char *path, char *buf, size_t size)
{
    FILE *f = fopen(path, "rb");
    size_t n = 0;
    if (f != NULL) {
        n = fread(buf, 1, size - 1, f);
        fclose(f);
    }
    buf[n] = '\0';
}

/* a child: its log and words files, end_watch installed; what() ends it */
static int child(const char *name, void (*what)(void), int *status, char *log, char *words,
                 size_t size)
{
    pid_t pid;
    snprintf(s_log, sizeof s_log, "%s/end_watch_%s.log", s_dir, name);
    snprintf(s_words, sizeof s_words, "%s/end_watch_%s.words", s_dir, name);
    (void)remove(s_log);
    (void)remove(s_words);
    fflush(NULL);
    pid = fork();
    if (pid == 0) {
        const struct rlimit noCore = {0, 0};
        (void)setrlimit(RLIMIT_CORE, &noCore); /* SIGQUIT, SIGSYS, ...: no core file */
        const int fd = open(s_log, O_WRONLY | O_CREAT | O_APPEND, 0644);
        s_wordsFd = open(s_words, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        /* stderr is the log, as the game's (host_config.c redirect_output) */
        dup2(fd, 2);
        setvbuf(stderr, NULL, _IONBF, 0);
        end_watch_install(fd, words_cb, NULL);
        what();
        _exit(99);
    }
    if (pid < 0 || waitpid(pid, status, 0) != pid) {
        return -1;
    }
    slurp(s_log, log, size);
    slurp(s_words, words, size);
    return 0;
}

static void do_xlib_exit(void)
{
    /* what Xlib's default error handler does: its words, then exit(1) */
    fprintf(stderr, "X Error of failed request:  BadWindow (invalid Window parameter)\n");
    exit(1);
}

static void do_known_exit(void)
{
    end_watch_exit_known("main returned");
    exit(0);
}

static int s_sig;

static void do_raise(void)
{
    kill(getpid(), s_sig);
    for (;;) {
        pause();
    }
}

/* an end written before the signal (the watchdog's): the callback says so */
static void do_raise_after_end(void)
{
    s_endStands = 1;
    do_raise();
}

static void do_exit_after_end(void)
{
    s_endStands = 1;
    exit(1);
}

/* SIGALRM is not taken: its action is the default one after the install,
   and the alarm ends the process with no line (status 20: it was taken) */
static void do_alarm(void)
{
    struct sigaction cur;
    if (sigaction(SIGALRM, NULL, &cur) != 0 || (cur.sa_flags & SA_SIGINFO) != 0 ||
        cur.sa_handler != SIG_DFL) {
        _exit(20);
    }
    s_endStands = 1; /* the watchdog's end is written before its box */
    raise(SIGALRM);
    for (;;) {
        pause();
    }
}

static void do_pipe_write(void)
{
    int p[2];
    if (pipe(p) != 0) {
        _exit(98);
    }
    close(p[0]);
    (void)!write(p[1], "x", 1); /* the reader is gone: SIGPIPE */
    _exit(97);
}

static void do_sdl_handover(void)
{
    struct sigaction cur, sdl;
    /* SDL needs the default to take SIGINT */
    end_watch_sdl_before();
    sigaction(SIGINT, NULL, &cur);
    if ((cur.sa_flags & SA_SIGINFO) != 0 || cur.sa_handler != SIG_DFL) {
        _exit(10);
    }
    /* SDL took it: ours stays out */
    memset(&sdl, 0, sizeof sdl);
    sdl.sa_handler = SIG_IGN;
    sigaction(SIGINT, &sdl, NULL);
    end_watch_sdl_after();
    sigaction(SIGINT, NULL, &cur);
    if ((cur.sa_flags & SA_SIGINFO) != 0 || cur.sa_handler != SIG_IGN) {
        _exit(11);
    }
    /* SDL left SIGTERM at its default (its hint): ours again */
    end_watch_sdl_after();
    sigaction(SIGTERM, NULL, &cur);
    if ((cur.sa_flags & SA_SIGINFO) == 0) {
        _exit(12);
    }
    end_watch_exit_known("test");
    exit(0);
}

static void test_children(void)
{
    static char log[8192], words[1024];
    int st = 0;

    CHECK(child("xlib", do_xlib_exit, &st, log, words, sizeof log) == 0, "xlib child");
    CHECK(WIFEXITED(st) && WEXITSTATUS(st) == 1, "xlib: status %d", st);
    CHECK(strstr(log, "X Error of failed request") != NULL, "xlib: the library's words: %s", log);
    CHECK(strstr(log, "ico_pc: the process is ending through exit(") != NULL,
          "xlib: the marker: %s", log);
#ifdef __GLIBC__
    CHECK(strstr(log, "exit(1) outside the game's own ends") != NULL, "xlib: status: %s", log);
    CHECK(strncmp(words, "exit(1) outside the game's own ends", 35) == 0, "xlib words: %s", words);
#else
    CHECK(strncmp(words, "exit() outside the game's own ends", 34) == 0, "xlib words: %s", words);
#endif
    CHECK(strstr(log, "called from:") != NULL, "xlib: frames: %s", log);

    CHECK(child("known", do_known_exit, &st, log, words, sizeof log) == 0, "known child");
    CHECK(WIFEXITED(st) && WEXITSTATUS(st) == 0, "known: status %d", st);
    CHECK(strstr(log, "ending through exit") == NULL && words[0] == '\0', "known: silent: %s / %s",
          log, words);

    static const int sigs[] = {
        SIGTERM,   SIGINT,  SIGHUP,  SIGQUIT,   SIGPIPE, SIGSYS,
        SIGXCPU,   SIGXFSZ, SIGUSR1, SIGVTALRM, SIGPROF,
#ifdef SIGSTKFLT
        SIGSTKFLT,
#endif
#if defined(SIGPWR) && (!defined(SIGINFO) || SIGPWR != SIGINFO)
        SIGPWR,
#endif
    };
    for (size_t i = 0; i < sizeof sigs / sizeof sigs[0]; i++) {
        char name[32], want[64];
        s_sig = sigs[i];
        snprintf(name, sizeof name, "sig%d", s_sig);
        CHECK(child(name, do_raise, &st, log, words, sizeof log) == 0, "%s child", name);
        CHECK(WIFSIGNALED(st) && WTERMSIG(st) == s_sig, "%s: ended by its own default (%d)", name,
              st);
        snprintf(want, sizeof want, "ico_pc: the run ended: %s (", end_watch_signal_name(s_sig));
        CHECK(strstr(log, want) != NULL, "%s: line: %s", name, log);
        snprintf(want, sizeof want, "ended by %s (", end_watch_signal_name(s_sig));
        CHECK(strncmp(words, want, strlen(want)) == 0, "%s: words: %s", name, words);
        CHECK(strstr(words, "from inside the game's own process") != NULL, "%s: sender: %s", name,
              words);
    }

    CHECK(child("pipe", do_pipe_write, &st, log, words, sizeof log) == 0, "pipe child");
    CHECK(WIFSIGNALED(st) && WTERMSIG(st) == SIGPIPE, "pipe: %d", st);
    CHECK(strstr(log, "the run ended: SIGPIPE (a write to a pipe or socket whose other end is "
                      "closed") != NULL,
          "pipe: %s", log);

    /* an end already written (the watchdog's, a hang's, a crash's): the
       signal's line in the log, the end left alone and said so */
    s_sig = SIGTERM;
    CHECK(child("stands", do_raise_after_end, &st, log, words, sizeof log) == 0, "stands child");
    CHECK(WIFSIGNALED(st) && WTERMSIG(st) == SIGTERM, "stands: %d", st);
    CHECK(strstr(log, "ico_pc: the run ended: SIGTERM (") != NULL, "stands: line: %s", log);
    CHECK(strstr(log, "ico_pc: last-run.txt keeps the end written before this one") != NULL,
          "stands: said: %s", log);
    CHECK(words[0] == '\0', "stands: no words: %s", words);
    CHECK(child("exitstands", do_exit_after_end, &st, log, words, sizeof log) == 0,
          "exitstands child");
    CHECK(WIFEXITED(st) && WEXITSTATUS(st) == 1, "exitstands: %d", st);
    CHECK(strstr(log, "ico_pc: last-run.txt keeps the end written before this one") != NULL &&
              words[0] == '\0',
          "exitstands: %s / %s", log, words);
    /* SIGALRM: the default action, no handler, no line, no words */
    CHECK(child("alarm", do_alarm, &st, log, words, sizeof log) == 0, "alarm child");
    CHECK(WIFSIGNALED(st) && WTERMSIG(st) == SIGALRM, "alarm: ended by the default (%d)", st);
    CHECK(strstr(log, "the run ended") == NULL && words[0] == '\0', "alarm: silent: %s / %s", log,
          words);

    CHECK(child("sdl", do_sdl_handover, &st, log, words, sizeof log) == 0, "sdl child");
    CHECK(WIFEXITED(st) && WEXITSTATUS(st) == 0, "sdl hand-over: status %d (10 to 12: a step)",
          WIFEXITED(st) ? WEXITSTATUS(st) : -1);
}

#endif

int main(int argc, char **argv)
{
    test_words();
#if !defined(_WIN32) && !defined(__ANDROID__)
    s_dir = argc > 1 ? argv[1] : ".";
    test_children();
    {
        char w[END_WATCH_WORDS_MAX];
        end_watch_signal_words(SIGTERM, 1, 4242, 1000, 77, w, sizeof w);
        CHECK(strcmp(w, "SIGTERM (a request to end the program), sent by process 4242 (user "
                        "1000)") == 0,
              "words: %s", w);
        end_watch_signal_words(SIGPIPE, 0, 0, 0, 77, w, sizeof w);
        CHECK(strstr(w, ", sent by the kernel") != NULL, "kernel: %s", w);
        end_watch_signal_words(99, 1, -1, -1, 77, w, sizeof w);
        CHECK(strncmp(w, "signal 99 (", 11) == 0, "unknown: %s", w);
    }
#else
    (void)argc;
    (void)argv;
#endif
    if (s_fail) {
        return 1;
    }
    printf("end_watch: ok\n");
    return 0;
}
