/*
 * port/platform/test/slice_watch_test.c
 *
 * A game thread's long slice (slice_watch.h; the owner's Windows log: Main
 * held the game 1.3 s and 3.7 s at two stage changes and nothing said
 * where).  When the watchdog's poll samples it (once a slice, at
 * SLICE_WATCH_MS, never with none running); the kernel's
 * /proc/self/task/<tid>/syscall text read (inside a call, running, blocked
 * outside one, malformed); the line word for word and cut short safely.
 * CPU only.
 */
#include <stdio.h>
#include <string.h>

#include "slice_watch.h"

static int failures;
#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                 \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)
#define CHECK_STR(got, want)                                                                       \
    do {                                                                                           \
        if (strcmp((got), (want)) != 0) {                                                          \
            printf("FAIL %s:%d:\n got  \"%s\"\n want \"%s\"\n", __FILE__, __LINE__, (got),         \
                   (want));                                                                        \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

#define MS 1000000ull

static void due(void)
{
    unsigned long long seen = 0;
    const unsigned long long t0 = 109328ull * MS; /* the stage change's slice */

    /* none running */
    CHECK(!slice_watch_due(0, t0, &seen));
    /* the polls every 250 ms: not before the threshold */
    CHECK(!slice_watch_due(t0, t0 + 250ull * MS, &seen));
    CHECK(!slice_watch_due(t0, t0 + (unsigned long long)SLICE_WATCH_MS * MS - 1u, &seen));
    /* at it: once */
    CHECK(slice_watch_due(t0, t0 + (unsigned long long)SLICE_WATCH_MS * MS, &seen));
    CHECK(seen == t0);
    CHECK(!slice_watch_due(t0, t0 + 750ull * MS, &seen));
    CHECK(!slice_watch_due(t0, t0 + 3676ull * MS, &seen));
    /* the next long slice: again */
    CHECK(slice_watch_due(t0 + 4000ull * MS, t0 + 4600ull * MS, &seen));
    CHECK(seen == t0 + 4000ull * MS);
    /* a clock read before the start (another core's clock): never */
    CHECK(!slice_watch_due(t0 + 9000ull * MS, t0 + 8000ull * MS, &seen));
}

static void parse(void)
{
    long nr = -7;
    unsigned long long sp = 0, pc = 0;

    /* x86-64 fsync (74) on fd 5: number, six arguments, the stack, the address */
    CHECK(slice_watch_parse_syscall("74 0x5 0x0 0x0 0x0 0x0 0x0 0x7ffd8c2a1e48 0x7f3a1c11ab2f", &nr,
                                    &sp, &pc) == 1);
    CHECK(nr == 74 && sp == 0x7ffd8c2a1e48ull && pc == 0x7f3a1c11ab2full);
    CHECK(slice_watch_parse_syscall("running", &nr, &sp, &pc) == 0);
    /* blocked, not at a system call's entry */
    CHECK(slice_watch_parse_syscall("-1 0x7ffd8c2a1e48 0x7f3a1c11ab2f", &nr, &sp, &pc) == -1);
    /* cut short, or not the file's form */
    CHECK(slice_watch_parse_syscall("74 0x5 0x0", &nr, &sp, &pc) == -1);
    CHECK(slice_watch_parse_syscall("", &nr, &sp, &pc) == -1);
    CHECK(slice_watch_parse_syscall(NULL, &nr, &sp, &pc) == -1);
}

static void text(void)
{
    char t[512], s[24];
    size_t n;

    n = slice_watch_text(t, sizeof t, 512.4, 12, "Main", 2900u, 5807u,
                         "at KERNELBASE.dll+0x3a1b2; code on its stack (innermost first): "
                         "ntdll.dll+0x9d4e4, ico_pc_x64.exe+0x1a2b3c");
    CHECK_STR(t, "a game thread's slice has run 512 ms (#12 Main, at Main tick 2900, vsync 5807; "
                 "the game waits for it): at KERNELBASE.dll+0x3a1b2; code on its stack "
                 "(innermost first): ntdll.dll+0x9d4e4, ico_pc_x64.exe+0x1a2b3c");
    CHECK(n == strlen(t));
    /* no sampler here, no name */
    (void)slice_watch_text(t, sizeof t, 600.0, 8, "", 0u, 7u, "");
    CHECK_STR(t, "a game thread's slice has run 600 ms (#8 (unnamed), at Main tick 0, vsync 7; "
                 "the game waits for it): not sampled on this system");
    /* a short buffer: cut, ended, its length */
    n = slice_watch_text(s, sizeof s, 512.4, 12, "Main", 2900u, 5807u, "running");
    CHECK(n == sizeof s - 1u && strlen(s) == n);
    CHECK(slice_watch_text(s, 0, 1.0, 1, "x", 0u, 0u, "y") == 0);
}

/* The system-call file refused (the Pixel 4 XL's rc2 log: "not sampled
   (/proc/self/task/30999/syscall could not be read)", no reason, no state):
   the thread's state from its stat line, its wait channel, the errnos */
static void fallback(void)
{
    char t[512];

    CHECK(slice_watch_stat_state("30999 (SDLThread) S 30950 30950 0 -1 4194368") == 'S');
    /* a command with a parenthesis and blanks of its own: the last ')' */
    CHECK(slice_watch_stat_state("30999 (a) b) D 1 2") == 'D');
    CHECK(slice_watch_stat_state("30999 (Main) R 1") == 'R');
    CHECK(slice_watch_stat_state("garbage") == '\0');
    CHECK(slice_watch_stat_state(NULL) == '\0');

    (void)slice_watch_fallback_text(t, sizeof t, 30999, 13, 'S', 0, "futex_wait_queue_me", 0);
    CHECK_STR(t, "not sampled from /proc/self/task/30999/syscall (errno 13); the kernel's state: "
                 "S, asleep in a wait; wait channel: futex_wait_queue_me");
    (void)slice_watch_fallback_text(t, sizeof t, 30999, 13, 'D', 0, "0", 0);
    CHECK_STR(t, "not sampled from /proc/self/task/30999/syscall (errno 13); the kernel's state: "
                 "D, in a wait that cannot be broken (usually storage); wait channel: not given");
    (void)slice_watch_fallback_text(t, sizeof t, 30999, 2, '\0', 13, NULL, 13);
    CHECK_STR(t, "not sampled from /proc/self/task/30999/syscall (errno 2); the kernel's state: "
                 "not read (errno 13); wait channel: not read (errno 13)");
    (void)slice_watch_fallback_text(t, sizeof t, 30999, 13, 'R', 0, "", 0);
    CHECK(strstr(t, "R, running: computing; wait channel: not given") != NULL);
    CHECK(slice_watch_fallback_text(t, 0, 1, 1, 'S', 0, "x", 0) == 0);
}

int main(void)
{
    due();
    parse();
    text();
    fallback();
    if (failures != 0) {
        printf("slice_watch_test: %d failure(s)\n", failures);
        return 1;
    }
    printf("slice_watch_test: ok\n");
    return 0;
}
