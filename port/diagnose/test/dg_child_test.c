/*
 * port/diagnose/test/dg_child_test.c
 *
 * The diagnostic program's child runner (dg_child.h) with /bin/sh as the
 * child: an end with a status, a crash (SIGSEGV), a SIGPIPE, a child that
 * hangs in a named stage (ended at that stage's limit by SIGTERM), one that
 * ignores SIGTERM (SIGKILL after the grace), a child that is not there
 * (status 127), the results and the stage read from the protocol's lines,
 * the text kept with its middle left out, the environment set and dropped,
 * and the pure parser and words.  Each child is short: the whole test takes
 * about two seconds.
 *
 * And the libraries probe's file names (dg_probe.h dg_lib_file) with the C
 * library's own files, which every system has: the mathematics library by
 * its soname is named by its own file, though a symbol found through its
 * handle belongs to the C library it depends on (the defect: the report
 * named libxcb's file for libxcb-dri3 and libX11's for libpulse); a handle
 * for a soname that does not exist names nothing.
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE /* pipe2, CPU_COUNT, dladdr, nftw's FTW_DEPTH, setenv */
#endif
#include <dlfcn.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "dg_child.h"
#include "dg_probe.h"

static int failures;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

static int s_lines;

static void on_line(void *ctx, const char *line)
{
    (void)ctx;
    (void)line;
    s_lines++;
}

static void run_sh(const char *script, double limit, DgChildResult *r, char *const *envSet,
                   char *const *envDrop)
{
    char *argv[] = {(char *)"/bin/sh", (char *)"-c", (char *)script, NULL};
    DgChildSpec s;
    memset(&s, 0, sizeof s);
    s.argv = argv;
    s.envSet = envSet;
    s.envDrop = envDrop;
    s.firstLimitS = limit;
    s.graceS = 0.3;
    s.stuckS = 2.0;
    s.onLine = on_line;
    CHECK(dg_child_run(&s, r) == 0, "%s: not run (%s)", script, r->notRun);
}

static void test_parse(void)
{
    char a[64], b[256];
    double secs = 0.0;
    CHECK(dg_child_parse_line("@@stage renderer 90", a, sizeof a, b, sizeof b, &secs) == 1 &&
              strcmp(a, "renderer") == 0 && secs == 90.0,
          "stage: %s %g", a, secs);
    CHECK(dg_child_parse_line("@@ device llvmpipe (LLVM 19.1.7, 128 bits)", a, sizeof a, b,
                              sizeof b, &secs) == 2 &&
              strcmp(a, "device") == 0 && strcmp(b, "llvmpipe (LLVM 19.1.7, 128 bits)") == 0,
          "kv: %s = %s", a, b);
    CHECK(dg_child_parse_line("@@ empty", a, sizeof a, b, sizeof b, &secs) == 2 &&
              strcmp(a, "empty") == 0 && b[0] == '\0',
          "kv without value");
    CHECK(dg_child_parse_line("rhi_vk: devices: 0 llvmpipe", a, sizeof a, b, sizeof b, &secs) == 0,
          "a plain line");
    CHECK(dg_child_parse_line("@@stage bad", a, sizeof a, b, sizeof b, &secs) == 0, "no limit");
    CHECK(dg_child_parse_line("@@stage bad 0", a, sizeof a, b, sizeof b, &secs) == 0, "limit 0");
    CHECK(dg_child_parse_line("@@x", a, sizeof a, b, sizeof b, &secs) == 0, "no space");
}

static void test_exit(void)
{
    DgChildResult r;
    char w[512];
    s_lines = 0;
    run_sh("echo '@@stage video 5'; echo '@@ step video'; echo hello; echo '@@ device a b c'; "
           "echo '@@ step window' >&2; exit 0",
           5.0, &r, NULL, NULL);
    CHECK(r.end == DG_END_EXIT && r.status == 0, "end %d status %d", (int)r.end, r.status);
    CHECK(strcmp(r.stage, "video") == 0 && r.stageLimitS == 5.0, "stage %s %g", r.stage,
          r.stageLimitS);
    CHECK(dg_child_get(&r, "step") != NULL && strcmp(dg_child_get(&r, "step"), "window") == 0,
          "the last step, from standard error: %s", dg_child_get(&r, "step"));
    CHECK(dg_child_get(&r, "device") != NULL && strcmp(dg_child_get(&r, "device"), "a b c") == 0,
          "device");
    CHECK(dg_child_get(&r, "none") == NULL, "a key not given");
    CHECK(r.text != NULL && strcmp(r.text, "hello\n") == 0, "text: [%s]", r.text ? r.text : "");
    CHECK(strcmp(r.lastLine, "hello") == 0, "last line %s", r.lastLine);
    CHECK(s_lines == 5, "%d lines seen", s_lines);
    (void)dg_child_end_words(&r, w, sizeof w);
    CHECK(strncmp(w, "ended by itself with status 0 after", 35) == 0 && strstr(w, "last") == NULL,
          "words: %s", w);
    dg_child_free(&r);

    run_sh("echo 'the display: no'; exit 3", 5.0, &r, NULL, NULL);
    CHECK(r.end == DG_END_EXIT && r.status == 3, "status 3: %d %d", (int)r.end, r.status);
    (void)dg_child_end_words(&r, w, sizeof w);
    CHECK(strstr(w, "status 3") != NULL && strstr(w, "its last line: the display: no") != NULL,
          "words: %s", w);
    dg_child_free(&r);

    /* a program that is not there: the exec fails in the child, 127 */
    {
        char *argv[] = {(char *)"/nonexistent-dg-child", NULL}; /* test-paths: ok */
        DgChildSpec s;
        memset(&s, 0, sizeof s);
        s.argv = argv;
        s.firstLimitS = 5.0;
        CHECK(dg_child_run(&s, &r) == 0 && r.end == DG_END_EXIT && r.status == 127,
              "missing program: %d %d", (int)r.end, r.status);
        dg_child_free(&r);
    }
}

static void test_signals(void)
{
    DgChildResult r;
    char w[512];
    run_sh("echo '@@stage device 5'; echo 'about to crash'; kill -SEGV $$", 5.0, &r, NULL, NULL);
    CHECK(r.end == DG_END_SIGNAL && r.sig == SIGSEGV, "SIGSEGV: %d %d", (int)r.end, r.sig);
    (void)dg_child_end_words(&r, w, sizeof w);
    CHECK(strstr(w, "SIGSEGV") != NULL && strstr(w, "\"device\"") != NULL &&
              strstr(w, "about to crash") != NULL,
          "words: %s", w);
    dg_child_free(&r);

    /* the display server's connection closed under the child (issue 243's
       ends): the parent ignores SIGPIPE, the child gets it at its default */
    signal(SIGPIPE, SIG_IGN);
    run_sh("echo '@@stage video 5'; kill -PIPE $$", 5.0, &r, NULL, NULL);
    CHECK(r.end == DG_END_SIGNAL && r.sig == SIGPIPE, "SIGPIPE: %d %d", (int)r.end, r.sig);
    (void)dg_child_end_words(&r, w, sizeof w);
    CHECK(strstr(w, "SIGPIPE") != NULL && strstr(w, "closed") != NULL, "words: %s", w);
    dg_child_free(&r);
    signal(SIGPIPE, SIG_DFL);
}

static void test_limits(void)
{
    DgChildResult r;
    char w[512];
    /* hangs in its second stage: the stage's own limit (0.4 s) counts,
       not the first one (5 s) */
    run_sh("echo '@@stage video 5'; echo '@@ step video'; echo '@@stage renderer 0.4'; "
           "echo compiling; sleep 30",
           5.0, &r, NULL, NULL);
    CHECK(r.end == DG_END_LIMIT && r.sig == SIGTERM && !r.killed, "limit: %d %d %d", (int)r.end,
          r.sig, r.killed);
    CHECK(strcmp(r.stage, "renderer") == 0, "stage %s", r.stage);
    CHECK(r.secs < 3.0, "ended at %.2f s", r.secs);
    CHECK(dg_child_get(&r, "step") != NULL, "its results before the hang kept");
    (void)dg_child_end_words(&r, w, sizeof w);
    CHECK(strstr(w, "did not end in its stage \"renderer\"") != NULL &&
              strstr(w, "SIGTERM") != NULL && strstr(w, "compiling") != NULL,
          "words: %s", w);
    dg_child_free(&r);

    /* SIGTERM ignored: SIGKILL after the grace (0.3 s) */
    run_sh("trap '' TERM; echo '@@stage stuck 0.3'; while :; do sleep 1; done", 5.0, &r, NULL,
           NULL);
    CHECK(r.end == DG_END_LIMIT && r.killed && r.sig == SIGKILL, "kill: %d %d %d", (int)r.end,
          r.killed, r.sig);
    CHECK(r.secs < 3.0, "ended at %.2f s", r.secs);
    dg_child_free(&r);

    /* no stage named: the first limit; a grandchild holding the pipe does
       not keep the parent */
    run_sh("sleep 30 & echo started; exit 0", 2.0, &r, NULL, NULL);
    CHECK(r.end == DG_END_EXIT && r.status == 0 && r.secs < 1.5, "grandchild: %d %d %.2f",
          (int)r.end, r.status, r.secs);
    dg_child_free(&r);
}

static void test_text_and_env(void)
{
    DgChildResult r;
    char *set[] = {(char *)"DG_TEST_A=one", (char *)"DG_TEST_B=two", NULL};
    char *drop[] = {(char *)"DG_TEST_C", NULL};
    setenv("DG_TEST_B", "old", 1);
    setenv("DG_TEST_C", "gone", 1);
    run_sh("echo \"@@ a $DG_TEST_A\"; echo \"@@ b $DG_TEST_B\"; echo \"@@ c ${DG_TEST_C:-unset}\"",
           5.0, &r, set, drop);
    CHECK(dg_child_get(&r, "a") && strcmp(dg_child_get(&r, "a"), "one") == 0, "set");
    CHECK(dg_child_get(&r, "b") && strcmp(dg_child_get(&r, "b"), "two") == 0, "replaced: %s",
          dg_child_get(&r, "b"));
    CHECK(dg_child_get(&r, "c") && strcmp(dg_child_get(&r, "c"), "unset") == 0, "dropped: %s",
          dg_child_get(&r, "c"));
    dg_child_free(&r);

    /* 3000 lines of 40 bytes with a 16 KiB head: the head, a note, the tail
       (the last line kept) */
    {
        char *argv[] = {(char *)"/bin/sh", (char *)"-c",
                        (char *)"i=0; while [ $i -lt 3000 ]; do echo \"line $i "
                                "xxxxxxxxxxxxxxxxxxxxxxxxxxxxx\"; i=$((i+1)); done",
                        NULL};
        DgChildSpec s;
        memset(&s, 0, sizeof s);
        s.argv = argv;
        s.firstLimitS = 10.0;
        s.keepBytes = 16 * 1024;
        CHECK(dg_child_run(&s, &r) == 0, "long");
        CHECK(r.dropped > 0, "nothing dropped");
        CHECK(r.text != NULL && strncmp(r.text, "line 0 ", 7) == 0, "head");
        CHECK(r.text != NULL && strstr(r.text, "bytes of its output not kept") != NULL, "note");
        CHECK(r.text != NULL && strstr(r.text, "line 2999 ") != NULL, "tail");
        CHECK(strncmp(r.lastLine, "line 2999 ", 10) == 0, "last line %s", r.lastLine);
        dg_child_free(&r);
    }
}

static const char *base_name(const char *path)
{
    const char *b = strrchr(path, '/');
    return b != NULL ? b + 1 : path;
}

static void test_lib_file(void)
{
    char file[512], cfile[512];
    void *m = dlopen("libm.so.6", RTLD_LAZY | RTLD_LOCAL);
    void *c = dlopen("libc.so.6", RTLD_LAZY | RTLD_LOCAL);
    void *none = dlopen("libico-pc-no-such-library.so.9", RTLD_LAZY | RTLD_LOCAL);
    CHECK(m != NULL && c != NULL, "the C library's files load by soname");
    CHECK(none == NULL, "a soname that does not exist");
    if (m == NULL || c == NULL) {
        return;
    }
    CHECK(dg_lib_file(m, file, sizeof file) == 0 && file[0] == '/' &&
              strncmp(base_name(file), "libm", 4) == 0 && access(file, R_OK) == 0,
          "libm.so.6 by its own file: %s", file);
    CHECK(dg_lib_file(c, cfile, sizeof cfile) == 0 && strncmp(base_name(cfile), "libc", 4) == 0,
          "libc.so.6 by its own file: %s", cfile);
    CHECK(strcmp(file, cfile) != 0, "two libraries, two files");
    {
        /* the old way's mistake, kept as the reason: a symbol of the C
           library is found through the mathematics library's handle, and
           its address names the C library's file */
        void *sym = dlsym(m, "printf");
        Dl_info info;
        memset(&info, 0, sizeof info);
        CHECK(sym != NULL && dladdr(sym, &info) != 0 && info.dli_fname != NULL &&
                  strncmp(base_name(info.dli_fname), "libm", 4) != 0,
              "a dependency's symbol through the handle: %s",
              info.dli_fname != NULL ? info.dli_fname : "none");
    }
    snprintf(file, sizeof file, "x");
    CHECK(dg_lib_file(none, file, sizeof file) != 0 &&
              strcmp(file, "loaded (its file not named)") == 0,
          "no handle: %s", file);
    dlclose(m);
    dlclose(c);
}

int main(void)
{
    test_parse();
    test_exit();
    test_signals();
    test_limits();
    test_text_and_env();
    test_lib_file();
    CHECK(strstr(dg_signal_words(SIGPIPE), "SIGPIPE") != NULL, "signal words");
    /* the shader cache variable every child is started with: the work
       folder's cache, or none at all (the progress window; no work folder;
       a path with no room) and never the player's own cache */
    {
        char v[96];
        char big[200];
        CHECK(dg_child_cache_var("/home/p/.ico-pc-diagnose-work-1/mesa-cache", v, sizeof v) > 0 &&
                  strcmp(v, "MESA_SHADER_CACHE_DIR=/home/p/.ico-pc-diagnose-work-1/mesa-cache") ==
                      0,
              "%s", v);
        CHECK(dg_child_cache_var(NULL, v, sizeof v) > 0 &&
                  strcmp(v, "MESA_SHADER_CACHE_DISABLE=true") == 0,
              "%s", v);
        CHECK(dg_child_cache_var("", v, sizeof v) > 0 &&
                  strcmp(v, "MESA_SHADER_CACHE_DISABLE=true") == 0,
              "%s", v);
        memset(big, 'a', sizeof big - 1);
        big[0] = '/';
        big[sizeof big - 1] = '\0';
        CHECK(dg_child_cache_var(big, v, sizeof v) > 0 &&
                  strcmp(v, "MESA_SHADER_CACHE_DISABLE=true") == 0,
              "%s", v);
    }

    if (failures) {
        printf("dg_child_test: %d failures\n", failures);
        return 1;
    }
    printf("dg_child_test: all passed\n");
    return 0;
}
