/* rhi_gl_swap_watch_test.c: the swap interval's check in play
 * (gl/gl_swap_watch.c) on a stand-in for the driver, a present every 16 ms:
 * read at the first present and every 10 s; a change from outside set again
 * at the next check; a driver that keeps its own asked three times in an
 * hour, with one line, a later change of its number one line more and the
 * check at work again once it reports the one asked; vsync changed asks a
 * driver that was left; an interval that cannot be read is never set; whole
 * pictures at any interval on SDL's Wayland driver alone.  CPU only.  Exits 0 passed, 1 failed. */
#include "gl/gl_swap_watch.h"
#include <stdio.h>
#include <string.h>

static int s_fail;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: %s: ", __FILE__, __LINE__, #c);                                    \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            s_fail++;                                                                              \
        }                                                                                          \
    } while (0)

/* the driver: what it reports, whether it keeps that against a set */
static struct {
    int interval;
    bool keeps;
    int reads, sets;
} s_drv;

static int drvRead(void)
{
    s_drv.reads++;
    return s_drv.interval;
}

static bool drvSet(int interval)
{
    s_drv.sets++;
    if (!s_drv.keeps) {
        s_drv.interval = interval;
    }
    return !s_drv.keeps;
}

static const GlSwapWatchOps kOps = {drvRead, drvSet};
static GlSwapWatch s_w;
static uint64_t s_now;
static int s_lines;
static char s_last[256];

static void device(int interval, bool keeps)
{
    memset(&s_w, 0, sizeof(s_w));
    s_w.everyNs = GL_SWAP_WATCH_NS;
    memset(&s_drv, 0, sizeof(s_drv));
    s_drv.interval = interval;
    s_drv.keeps = keeps;
    s_now = 5000000000ull;
    s_lines = 0;
    s_last[0] = '\0';
}

static void play(double seconds, int asked)
{
    const uint64_t end = s_now + (uint64_t)(seconds * 1e9);
    for (; s_now < end; s_now += 16000000ull) {
        char line[256];
        if (gl_swap_watch(&s_w, s_now, asked, &kOps, line, sizeof(line))) {
            s_lines++;
            snprintf(s_last, sizeof(s_last), "%s", line);
        }
    }
}

int main(void)
{
    /* nothing changes it: one line, six reads or seven a minute, no set */
    device(1, false);
    play(60.0, 1);
    CHECK(s_lines == 1 && strstr(s_last, "first present: 1 with 1 asked"), "%d lines, \"%s\"",
          s_lines, s_last);
    CHECK(s_drv.reads >= 5 && s_drv.reads <= 7 && s_drv.sets == 0, "%d reads, %d sets", s_drv.reads,
          s_drv.sets);
    /* something sets 0: back within a period, one line */
    s_drv.interval = 0;
    play(11.0, 1);
    CHECK(s_drv.interval == 1 && s_drv.sets == 1 && s_lines == 2 &&
              strstr(s_last, "read 0 in play with 1 asked"),
          "interval %d, %d sets, %d lines, \"%s\"", s_drv.interval, s_drv.sets, s_lines, s_last);

    /* a driver that keeps 0, an hour */
    device(0, true);
    play(3600.0, 1);
    CHECK(s_drv.sets == (int)GL_SWAP_WATCH_TRIES, "%d sets in an hour", s_drv.sets);
    CHECK(s_drv.reads > 350, "%d reads in an hour", s_drv.reads);
    CHECK(s_lines == 2 && strstr(s_last, "1 asked, 0 reported after 3 tries"), "%d lines, \"%s\"",
          s_lines, s_last);
    /* it reports another number later: one line, still not asked */
    s_drv.interval = 2;
    play(100.0, 1);
    CHECK(s_lines == 3 && strstr(s_last, "2, was 0, with 1 asked"), "%d lines, \"%s\"", s_lines,
          s_last);
    CHECK(s_drv.sets == (int)GL_SWAP_WATCH_TRIES, "%d sets", s_drv.sets);
    /* then the one asked, and gives in: watched again */
    s_drv.interval = 1;
    s_drv.keeps = false;
    play(100.0, 1);
    CHECK(s_lines == 4 && strstr(s_last, "1, was 2, with 1 asked"), "%d lines, \"%s\"", s_lines,
          s_last);
    s_drv.interval = 0;
    play(11.0, 1);
    CHECK(s_drv.interval == 1 && s_drv.sets == (int)GL_SWAP_WATCH_TRIES + 1, "interval %d, %d sets",
          s_drv.interval, s_drv.sets);

    /* vsync changed on a driver that was left: asked for the new one */
    device(2, true);
    play(60.0, 1);
    CHECK(s_drv.sets == (int)GL_SWAP_WATCH_TRIES, "%d sets", s_drv.sets);
    play(60.0, 0);
    CHECK(s_drv.sets == 2 * (int)GL_SWAP_WATCH_TRIES, "%d sets after vsync changed", s_drv.sets);

    /* not readable: said once, never set */
    device(GL_SWAP_UNREAD, true);
    play(60.0, 1);
    CHECK(s_lines == 1 && strstr(s_last, "not read") && s_drv.sets == 0, "%d lines, %d sets",
          s_lines, s_drv.sets);

    /* where vsync on needs no interval */
    CHECK(gl_swap_whole_pictures("wayland"), "Wayland");
    CHECK(!gl_swap_whole_pictures(NULL) && !gl_swap_whole_pictures("x11") &&
              !gl_swap_whole_pictures("kmsdrm") && !gl_swap_whole_pictures("windows") &&
              !gl_swap_whole_pictures("android") && !gl_swap_whole_pictures("offscreen"),
          "another driver");
    printf("rhi_gl_swap_watch_test: %s\n", s_fail ? "FAILED" : "ok");
    return s_fail ? 1 : 0;
}
