/*
 * port/platform/test/settle_size_test.c
 *
 * When the window's size at start is settled (settle_size.h):
 *   phone    the Pixel 4 XL's starts: 3040x1286 (the system bars shown) at
 *            the first read, then 3040x1440 at 30 ms: settled at the display's
 *            size at 30 ms, the first read and one change kept; 3040x1440 at
 *            once: settled at the first read, no wait; the display's mode in
 *            the other orientation (1440x3040) taken as the same;
 *   held     a window the system keeps smaller than the display (2364x1080
 *            on a 2400x1080 display) waits SETTLE_HOLD_MS from its last
 *            change and no more; a change inside the hold starts it again;
 *            an unknown display (0x0) settles by the hold alone;
 *   bound    a size that changes at every read settles at SETTLE_BOUND_MS
 *            with the size it has then; a zero size (no window yet) never
 *            settles by the hold, only by the bound;
 *   words    each result's words.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "settle_size.h"

static int failures;
#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                 \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

static void testPhone(void)
{
    SettleSize s;
    memset(&s, 0, sizeof(s));
    uint64_t t = 0;
    int r = SETTLE_WAIT;
    for (; t < 30; t += 5) {
        r = settle_size_step(&s, t, 3040, 1286, 3040, 1440);
        CHECK(r == SETTLE_WAIT);
    }
    r = settle_size_step(&s, 30, 3040, 1440, 3040, 1440);
    CHECK(r == SETTLE_DISPLAY);
    CHECK(s.w == 3040 && s.h == 1440 && s.firstW == 3040 && s.firstH == 1286);
    CHECK(s.changes == 1 && s.reads == 7);

    memset(&s, 0, sizeof(s));
    CHECK(settle_size_step(&s, 0, 3040, 1440, 3040, 1440) == SETTLE_DISPLAY);
    CHECK(s.reads == 1 && s.changes == 0);

    memset(&s, 0, sizeof(s));
    CHECK(settle_size_step(&s, 0, 3040, 1440, 1440, 3040) == SETTLE_DISPLAY);
}

static void testHeld(void)
{
    SettleSize s;
    memset(&s, 0, sizeof(s));
    uint64_t t = 0;
    for (; t < SETTLE_HOLD_MS; t += 5) {
        CHECK(settle_size_step(&s, t, 2364, 1080, 2400, 1080) == SETTLE_WAIT);
    }
    CHECK(settle_size_step(&s, SETTLE_HOLD_MS, 2364, 1080, 2400, 1080) == SETTLE_HELD);

    /* a change at 100 ms: the hold from there */
    memset(&s, 0, sizeof(s));
    CHECK(settle_size_step(&s, 0, 2364, 1000, 2400, 1080) == SETTLE_WAIT);
    CHECK(settle_size_step(&s, 100, 2364, 1080, 2400, 1080) == SETTLE_WAIT);
    CHECK(settle_size_step(&s, 100 + SETTLE_HOLD_MS - 1, 2364, 1080, 2400, 1080) == SETTLE_WAIT);
    CHECK(settle_size_step(&s, 100 + SETTLE_HOLD_MS, 2364, 1080, 2400, 1080) == SETTLE_HELD);
    CHECK(s.changes == 1);

    /* the display not known */
    memset(&s, 0, sizeof(s));
    CHECK(settle_size_step(&s, 0, 1280, 720, 0, 0) == SETTLE_WAIT);
    CHECK(settle_size_step(&s, SETTLE_HOLD_MS, 1280, 720, 0, 0) == SETTLE_HELD);
}

static void testBound(void)
{
    SettleSize s;
    memset(&s, 0, sizeof(s));
    int r = SETTLE_WAIT;
    uint64_t t = 0;
    int h = 1000;
    for (; r == SETTLE_WAIT && t <= SETTLE_BOUND_MS + 50; t += 5) {
        r = settle_size_step(&s, t, 3040, h++, 3040, 1440 + 5000);
    }
    CHECK(r == SETTLE_BOUND);
    CHECK(t - 5 == SETTLE_BOUND_MS);
    CHECK(s.h == h - 1);

    memset(&s, 0, sizeof(s));
    r = SETTLE_WAIT;
    for (t = 0; r == SETTLE_WAIT && t <= SETTLE_BOUND_MS + 50; t += 5) {
        r = settle_size_step(&s, t, 0, 0, 3040, 1440);
    }
    CHECK(r == SETTLE_BOUND && t - 5 == SETTLE_BOUND_MS);
}

static void testWords(void)
{
    CHECK(strcmp(settle_size_why(SETTLE_DISPLAY), "the display's size") == 0);
    CHECK(strcmp(settle_size_why(SETTLE_HELD), "held 250 ms, not the display's size") == 0);
    CHECK(strcmp(settle_size_why(SETTLE_BOUND), "still changing at the bound of 1500 ms") == 0);
    CHECK(strcmp(settle_size_why(SETTLE_WAIT), "not settled") == 0);
    CHECK(SETTLE_HOLD_MS == 250u && SETTLE_BOUND_MS == 1500u); /* the words' numbers */
}

int main(void)
{
    testPhone();
    testHeld();
    testBound();
    testWords();
    printf("settle_size_test: %s\n", failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}
