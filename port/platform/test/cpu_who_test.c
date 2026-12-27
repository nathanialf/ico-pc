/*
 * port/platform/test/cpu_who_test.c
 *
 * Who had the processor in a 10 s block (cpu_who.h): the names, /proc/stat,
 * the line word for word, the search's pace, and on Linux the reader over a
 * made-up /proc tree.
 */
#include "cpu_who.h"
#include "ico_thread.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#if defined(__linux__)
#include <sys/stat.h>
#include <unistd.h>
#endif

static int s_fails;

static void ok(bool cond, const char *what)
{
    if (!cond) {
        fprintf(stderr, "FAIL: %s\n", what);
        s_fails++;
    }
}

static bool s_say = true;

static void text(const CpuWhoRead *a, const CpuWhoRead *b, const char *want, const char *what)
{
    char got[768];
    const size_t n = cpu_who_text(a, b, s_say, got, sizeof got);

    if (strcmp(got, want) != 0 || n != strlen(want)) {
        fprintf(stderr, "FAIL: %s\n  got  %s\n  want %s\n", what, got, want);
        s_fails++;
    }
}

#define S(x) ((uint64_t)((x) * 1e9))

static CpuWhoRead reading(double at, double f)
{
    CpuWhoRead r;

    memset(&r, 0, sizeof r);
    r.atMs = at;
    r.cores = 2;
    r.haveWait = r.haveProcess = true;
    r.processNs = S(100.0) + S(11.5 * f);
    r.machine.have = r.machine.haveSteal = true;
    r.machine.busyNs = S(300.0) + S(16.5 * f);
    r.machine.stealNs = S(7.0) + S(2.25 * f);
    r.machine.idleNs = S(50.0) + S(1.25 * f);
    r.n = 5;
    r.t[0] = (CpuWhoThread){10, CPU_WHO_GAME, S(1.0) + S(3.75 * f), S(2.0) + S(0.25 * f)};
    r.t[1] = (CpuWhoThread){11, CPU_WHO_RENDER, S(1.0) + S(6.0 * f), S(0.5 * f)};
    r.t[2] = (CpuWhoThread){12, CPU_WHO_SOUND, S(0.5 * f), S(1.25 * f)};
    r.t[3] = (CpuWhoThread){13, CPU_WHO_COMPILE, S(0.25 * f), 0};
    r.t[4] = (CpuWhoThread){14, CPU_WHO_COMPILE, S(0.25 * f), S(0.5 * f)};
    r.tookMs = 0.25;
    return r;
}

static void lines(void)
{
    CpuWhoRead a = reading(1000.0, 0.0), b = reading(11000.0, 1.0), none;

    text(&a, &b,
         "processor in 10.0 s on 2 cores (20.0 s in all): this game 11.5 s, other programs 5.0 s, "
         "steal 2.2 s, idle 1.2 s; ran / stood ready: game 3.8 / 0.2 s, render 6.0 / 0.5 s, sound "
         "0.5 / 1.2 s, shader compile 0.5 / 0.5 s (2 threads), the game's other threads 0.8 s "
         "(read in 0.25 ms)",
         "a whole reading");
    memset(&none, 0, sizeof none);
    text(&none, &b, "", "nothing before: no line");
    /* a thread made since the reading before: its time is not the block's */
    b.t[4].id = 99;
    b.machine.have = false;
    b.machine.err = EACCES;
    text(&a, &b,
         "processor in 10.0 s on 2 cores: this game 11.5 s, the other programs' and the steal time "
         "not readable (EACCES); ran / stood ready: game 3.8 / 0.2 s, render 6.0 / 0.5 s, sound "
         "0.5 / 1.2 s, shader compile 0.2 / 0.0 s, the game's other threads 1.0 s (read in 0.25 "
         "ms)",
         "Android's refusal");
    s_say = false;
    text(&a, &b,
         "processor in 10.0 s on 2 cores: this game 11.5 s; ran / stood ready: game 3.8 / 0.2 s, "
         "render 6.0 / 0.5 s, sound 0.5 / 1.2 s, shader compile 0.2 / 0.0 s, the game's other "
         "threads 1.0 s (read in 0.25 ms)",
         "the refusal said once alone");
    s_say = true;
    b = reading(11000.0, 1.0);
    b.haveWait = a.haveWait = false;
    b.machine.haveSteal = false;
    b.n = 2;
    text(&a, &b,
         "processor in 10.0 s on 2 cores (20.0 s in all): this game 11.5 s, other programs 5.0 s, "
         "steal not given by this system, idle 1.2 s; ran (stood ready: not given by this "
         "system): game 3.8 s, render 6.0 s, sound no thread followed, shader compile no thread "
         "followed, the game's other threads 1.8 s (read in 0.25 ms)",
         "Windows and macOS");
    {
        char small[24];

        b = reading(11000.0, 1.0);
        a = reading(1000.0, 0.0);
        ok(cpu_who_text(&a, &b, true, small, sizeof small) == sizeof small - 1 &&
               small[sizeof small - 1] == '\0',
           "a short buffer is ended and not passed");
    }
}

static void stat_text(void)
{
    CpuWhoMachine m;
    const char *full = "cpu  100 10 50 1000 200 5 15 300 77 0\ncpu0 1 2 3 4\n";

    ok(cpu_who_parse_stat(full, strlen(full), 100, &m) && m.have && m.haveSteal, "the first line");
    ok(m.busyNs == S(1.8) && m.idleNs == S(12.0) && m.stealNs == S(3.0),
       "busy without steal, idle with iowait, guest time not added");
    ok(cpu_who_parse_stat("cpu  1 2 3 4\n", 13, 100, &m) && !m.haveSteal, "an old kernel's four");
    ok(!cpu_who_parse_stat("intr 5\n", 7, 100, &m) && !m.have && m.err == EINVAL, "not that line");
    ok(!cpu_who_parse_stat("", 0, 100, &m) && !m.have, "an empty file");
}

static void names(void)
{
    ok(cpu_who_role("ico render") == CPU_WHO_RENDER, "render");
    ok(cpu_who_role("SDLAudioP2") == CPU_WHO_SOUND && cpu_who_role("AudioTrack") == CPU_WHO_SOUND,
       "sound");
    ok(cpu_who_role("ico_gl_compile\n") == CPU_WHO_COMPILE &&
           cpu_who_role("rhi-pipelines") == CPU_WHO_COMPILE,
       "compile");
    ok(cpu_who_role("ico_pc") == -1 && cpu_who_role("") == -1 && cpu_who_role(NULL) == -1, "none");
}

static void search(void)
{
    unsigned missing = 0, whole = 0;

    for (unsigned b = 1; b <= 360; b++) {
        missing += cpu_who_search_due(b, b) ? 1u : 0u;
        whole += cpu_who_search_due(b, 0) ? 1u : 0u;
    }
    /* an hour of blocks */
    ok(whole == 12, "every thread there: a search every 30 blocks");
    ok(missing == 12 + 9, "one that never comes: 1, 2, 4 ... 256 besides");
}

#if defined(__linux__)
static void file(const char *root, const char *rel, const char *body)
{
    char p[1024];
    FILE *f;

    snprintf(p, sizeof p, "%s/%s", root, rel);
    f = fopen(p, "w");
    if (f == NULL || fputs(body, f) < 0) {
        fprintf(stderr, "FAIL: write %s\n", p);
        s_fails++;
    }
    if (f != NULL) {
        fclose(f);
    }
}

static void dir(const char *root, const char *rel)
{
    char p[1024];

    snprintf(p, sizeof p, "%s%s", root, rel);
    (void)mkdir(p, 0755);
}

static void reader(const char *root)
{
    static CpuWhoRead a, b;
    char p[1024];

    dir(root, "");
    dir(root, "/self");
    dir(root, "/self/task");
    dir(root, "/self/task/4000001");
    dir(root, "/self/task/4000002");
    file(root, "self/task/4000001/comm", "ico render\n");
    file(root, "self/task/4000001/schedstat", "5000000000 2000000000 77\n");
    file(root, "self/task/4000002/comm", "SDLAudioP5\n");
    file(root, "self/task/4000002/schedstat", "1000 3000 7\n");
    file(root, "stat", "cpu  100 0 0 100 0 0 0 50 0 0\n");
    cpu_who_read(root, 0, NULL, false, &a);
    ok(a.n == 0 && a.machine.have, "no search: the tree's threads are not read");
    cpu_who_read(root, 0, NULL, true, &a);
    ok(a.n == 2 && a.haveWait && a.haveProcess && a.cores > 0, "both threads found by name");
    file(root, "self/task/4000001/schedstat", "6000000000 2500000000 99\n");
    snprintf(p, sizeof p, "%s/self/task/4000002/schedstat", root);
    (void)unlink(p); /* the sound thread has ended */
    snprintf(p, sizeof p, "%s/stat", root);
    (void)unlink(p);
    cpu_who_read(root, 0, &a, false, &b);
    ok(b.n == 1 && b.t[0].id == 4000001 && b.t[0].role == CPU_WHO_RENDER &&
           b.t[0].runNs == S(6.0) && b.t[0].waitNs == S(2.5),
       "the thread followed without a search, the ended one dropped");
    ok(!b.machine.have && b.machine.err == ENOENT, "the machine's refusal kept with its errno");
    file(root, "stat", "cpu  100 0 0 100 0 0 0 50 0 0\n");
    cpu_who_read(root, 0, &b, false, &a);
    ok(!a.machine.have && a.machine.err == ENOENT, "and not asked again");
}

/* the log thread's tick: the block then reads nothing itself */
static const char *listed(const void *list, int i, uint64_t *id)
{
    (void)list;
    *id = 4000001u + (unsigned)i;
    return i == 0 ? "ico render" : i == 1 ? "SDLAudioP5" : NULL;
}

static void ticked(const char *root)
{
    char line[768];

    dir(root, "/self/task/4000009");
    file(root, "self/task/4000009/schedstat", "1000000000 0 7\n");
    file(root, "self/task/4000001/schedstat", "5000000000 2000000000 77\n");
    file(root, "self/task/4000002/schedstat", "0 0 7\n");
    cpu_who_tick(root, 4000009, listed, NULL);
    (void)cpu_who_block(true, line, sizeof line);
    for (const double t = ico_thread_now_ms(); ico_thread_now_ms() < t + 60.0;) {}
    file(root, "self/task/4000009/schedstat", "3000000000 500000000 7\n");
    file(root, "self/task/4000001/schedstat", "9000000000 2500000000 77\n");
    file(root, "self/task/4000002/schedstat", "500000000 4000000000 7\n");
    cpu_who_tick(root, 4000009, NULL, NULL);
    (void)cpu_who_block(true, line, sizeof line);
    ok(strstr(line, "game 2.0 / 0.5 s, render 4.0 / 0.5 s, sound 0.5 / 4.0 s, shader compile no "
                    "thread followed") != NULL &&
           strstr(line, " on the log's thread)") != NULL,
       "the block's line is the tick's reading, the game's own thread by its id");
    (void)cpu_who_block(true, line, sizeof line);
    ok(line[0] == '\0', "no tick since: no line, and nothing read here");
}
#endif

int main(int argc, char **argv)
{
    names();
    stat_text();
    lines();
    search();
#if defined(__linux__)
    if (argc > 1) {
        reader(argv[1]);
    }
#else
    (void)argc;
    (void)argv;
#endif
    {
        /* the real system, twice: the second gives a line of its own thread */
        static char line[768];

        (void)cpu_who_block(true, line, sizeof line);
        ok(line[0] == '\0', "the first block has nothing before it");
        for (volatile unsigned i = 0; i < 30000000u; i++) {}
        (void)cpu_who_block(true, line, sizeof line);
        ok(strncmp(line, "processor in ", 13) == 0, "a line from this system");
        fprintf(stderr, "this system: %s\n", line);
    }
#if defined(__linux__)
    if (argc > 1) {
        ticked(argv[1]); /* last: from here the block takes the tick's */
    }
#endif
    fprintf(stderr, "cpu_who_test: %s\n", s_fails == 0 ? "passed" : "FAILED");
    return s_fails == 0 ? 0 : 1;
}
