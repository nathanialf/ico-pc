/*
 * port/platform/test/long_call_test.c
 *
 * The renderer's long calls and the swap by the window's state (long_call.h),
 * on made-up times:
 *   limit   nothing is judged before 16 calls; the limit is 5 times the
 *           median, never under 6 refreshes; a machine whose calls are long
 *           by nature has the longer limit; the long call does not move it;
 *   lines   the first 3 of a block have a line, the rest are counted;
 *   words   the line, word for word: the state as it began, the newest event
 *           before or into it, the game thread's steps, events and rest;
 *   focus   the time not selected, covered and minimised, the swap's two
 *           rows, SDL's 50 ms wait counted; nothing for a block selected all
 *           along; the swap's usual times are kept apart by the state;
 *   present a present's calls by its split: a lock's wait with no driver call
 *           is no swap;
 *   kept    a call longer than the steps kept says how much is not known;
 *   bad     a NaN or negative time and a display without a rate.
 */
#include "long_call.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                    \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

static LongCalls s;
static LongCall l;
static bool line;

static void is(const char *got, const char *want)
{
    if (strcmp(got, want) != 0) {
        printf("FAIL\n got:  %s\n want: %s\n", got, want);
        failures++;
    }
}

static bool add(LongCallKind k, double ms, double end)
{
    return long_call_add(&s, k, ms, end, 1000.0 / 60.0, &l, &line);
}

static void test_limit(void)
{
    memset(&s, 0, sizeof s);
    long_call_event(&s, 1000.0, LONG_CALL_SELECTED, NULL);
    for (int i = 0; i < 15; i++) {
        CHECK(!add(LONG_CALL_FENCE, 900.0, 2000.0 + i)); /* too few to judge */
    }
    CHECK(long_call_typical(&s, LONG_CALL_FENCE, true) < 0.0);
    memset(&s, 0, sizeof s);
    for (int i = 0; i < 40; i++) {
        CHECK(!add(LONG_CALL_FENCE, 2.0, 2000.0 + i));
    }
    CHECK(!add(LONG_CALL_FENCE, 99.0, 3000.0)); /* 5 x 2 is under 6 refreshes: 100 ms */
    CHECK(add(LONG_CALL_FENCE, 101.0, 3200.0) && line);
    CHECK(fabs(l.typicalMs - 2.0) < 1e-6 && fabs(l.limitMs - 100.0) < 1e-6);
    CHECK(long_call_typical(&s, LONG_CALL_FENCE, true) == 2.0);
    /* a slow processor's walk: 60 ms a picture is its usual */
    for (int i = 0; i < 40; i++) {
        CHECK(!add(LONG_CALL_WALK, 60.0, 4000.0 + 60 * i));
    }
    CHECK(!add(LONG_CALL_WALK, 290.0, 7000.0));
    CHECK(add(LONG_CALL_WALK, 310.0, 8000.0) && fabs(l.limitMs - 300.0) < 1e-6);
}

static void test_words(void)
{
    char t[1024];

    memset(&s, 0, sizeof s);
    long_call_event(&s, 1000.0, LONG_CALL_SELECTED, NULL);
    for (int i = 0; i < 20; i++) {
        (void)add(LONG_CALL_SWAP, 0.6, 1100.0 + i);
    }
    long_call_event(&s, 4700.0, LONG_CALL_SELECTED, "system theme changed");
    long_call_event(&s, 6500.0, 0, "focus lost"); /* after it: not named */
    long_call_span(&s, LONG_CALL_STEP, 4900.0, 5040.0);
    long_call_span(&s, LONG_CALL_EVENTS_PUMP, 5040.0, 5050.0);
    long_call_span(&s, LONG_CALL_STEP, 5100.0, 5900.0);
    long_call_span(&s, LONG_CALL_STEP, 6100.0, 6200.0);
    CHECK(add(LONG_CALL_SWAP, 1000.0, 6000.0) && line);
    CHECK(long_call_text(&s, &l, 5120, t, sizeof t) == (int)strlen(t));
    is(t, "long call: the swap 1000.0 ms (typical 0.6, over 100.0; replay 5120), with the window "
          "selected; the last window event: system theme changed, 0.30 s before it; the game "
          "thread meanwhile: 2 steps, 840 ms in them (longest 800.0), 10 ms in the window's "
          "events, 150 ms between");
    /* an event into it, the state as it began */
    l.endMs = 7000.0;
    (void)long_call_text(&s, &l, 1, t, sizeof t);
    CHECK(
        strstr(t, "with the window selected; the last window event: focus lost, 0.50 s into it") !=
        NULL);
    /* the cap: 3 lines, all counted */
    CHECK(add(LONG_CALL_SWAP, 400.0, 6400.0) && line);
    for (int i = 0; i < 20; i++) {
        (void)add(LONG_CALL_READBACK, 1.0, 6400.0);
    }
    CHECK(add(LONG_CALL_READBACK, 200.0, 6450.0) && line);
    CHECK(add(LONG_CALL_READBACK, 210.0, 6460.0) && !line);
    CHECK(long_call_block_text(&s, t, sizeof t) > 0);
    is(t, "long calls: 4 in the block, 3 written: the swap 2 (longest 1000.0 ms), a read of the "
          "GPU's memory 2 (longest 210.0 ms)");
    long_call_block_end(&s, 7000.0);
    CHECK(long_call_block_text(&s, t, sizeof t) == 0);
    /* a short buffer is cut and ended */
    CHECK(long_call_text(&s, &l, 1, t, 16) == 15 && strlen(t) == 15);
}

static void test_focus(void)
{
    char t[1024];

    memset(&s, 0, sizeof s);
    long_call_event(&s, 1000.0, LONG_CALL_SELECTED, NULL);
    for (int i = 0; i < 40; i++) {
        (void)add(LONG_CALL_SWAP, 0.5, 1010.0 + i);
    }
    CHECK(long_call_focus_text(&s, 11000.0, true, t, sizeof t) == 0); /* selected all along */
    long_call_block_end(&s, 11000.0);
    (void)add(LONG_CALL_SWAP, 1.5, 11500.0);
    (void)add(LONG_CALL_SWAP, 0.5, 11600.0);
    long_call_event(&s, 14800.0, 0, "focus lost");
    long_call_event(&s, 15000.0, LONG_CALL_COVERED, NULL);
    long_call_event(&s, 15100.0, LONG_CALL_COVERED, NULL); /* the same: no change */
    CHECK(s.events == 3);
    for (int i = 0; i < 19; i++) {
        CHECK(!add(LONG_CALL_SWAP, 50.5, 15000.0 + 100.0 * i));
    }
    CHECK(!add(LONG_CALL_SWAP, 240.0, 17500.0)); /* 5 x 50.5 is its limit there */
    long_call_event(&s, 18000.0, LONG_CALL_MINIMISED, "window minimized");
    long_call_event(&s, 18500.0, LONG_CALL_SELECTED, "focus gained");
    CHECK(long_call_focus_text(&s, 21000.0, true, t, sizeof t) > 0);
    is(t, "not selected for 3.7 s of the block's 10.0 s (covered 3.0, minimised 0.5, hidden 0.0): "
          "the swap while selected 2 calls, 1.0 ms average, longest 1.5; while not 20 calls, 60.0 "
          "ms average, longest 240.0, 19 of them SDL's whole 50 ms wait for the compositor");
    CHECK(long_call_focus_text(&s, 21000.0, false, t, sizeof t) > 0 && !strstr(t, "SDL"));
    CHECK(long_call_typical(&s, LONG_CALL_SWAP, true) == 0.5);
    CHECK(long_call_typical(&s, LONG_CALL_SWAP, false) == 50.5);
    CHECK(long_call_state_at(&s, 500.0) == LONG_CALL_SELECTED);
    CHECK(long_call_state_at(&s, 17999.0) == LONG_CALL_COVERED);
    /* a block not selected from end to end, with no change in it */
    long_call_event(&s, 22000.0, 0, "focus lost");
    long_call_block_end(&s, 22000.0);
    CHECK(long_call_focus_text(&s, 32000.0, true, t, sizeof t) > 0);
    CHECK(strstr(t, "for 10.0 s of the block's 10.0 s") && strstr(t, "while selected no call"));
}

static void test_present(void)
{
    LongCallKind k[2];
    double ms[2], after[2];

    CHECK(long_call_present(0, 350.0, 0.0, k, ms, after) == 1);
    CHECK(k[0] == LONG_CALL_SWAP && ms[0] == 350.0 && after[0] == 0.0);
    /* Vulkan: the lock waited for and no present call made */
    CHECK(long_call_present(2, 350.0, 0.0, k, ms, after) == 1);
    CHECK(k[0] == LONG_CALL_PRESENT && ms[0] == 350.0 && after[0] == 0.0);
    for (unsigned split = 1; split <= 3; split += 2) {
        CHECK(long_call_present(split, 350.0, 340.0, k, ms, after) == 2);
        CHECK(k[0] == LONG_CALL_PRESENT && ms[0] == 10.0 && after[0] == 340.0);
        CHECK(k[1] == LONG_CALL_SWAP && ms[1] == 340.0 && after[1] == 0.0);
    }
}

static void test_kept(void)
{
    char t[1024];

    memset(&s, 0, sizeof s);
    for (int i = 0; i < 20; i++) {
        (void)add(LONG_CALL_SWAP, 1.0, 100.0 + i);
    }
    /* 300 steps of 9 ms, 10 ms apart: the last 256 kept, from 1440 on */
    for (int i = 0; i < 300; i++) {
        long_call_span(&s, LONG_CALL_STEP, 1000.0 + 10.0 * i, 1009.0 + 10.0 * i);
    }
    CHECK(add(LONG_CALL_SWAP, 3000.0, 4000.0));
    (void)long_call_text(&s, &l, 1, t, sizeof t);
    CHECK(strstr(t, "256 steps, 2304 ms in them (longest 9.0), 0 ms in the window's events, 256 ms "
                    "between (its first 440 ms not known)") != NULL);
}

static void test_bad(void)
{
    memset(&s, 0, sizeof s);
    for (int i = 0; i < 20; i++) {
        (void)add(LONG_CALL_SWAP, 1.0, 100.0 + i);
    }
    CHECK(!add(LONG_CALL_SWAP, NAN, 300.0) && !add(LONG_CALL_SWAP, -1.0, 300.0));
    CHECK(s.swap[1].n == 20);
    CHECK(!long_call_add(&s, LONG_CALL_SWAP, 900.0, 2000.0, 0.0, &l, &line));
}

int main(void)
{
    test_limit();
    test_words();
    test_focus();
    test_present();
    test_kept();
    test_bad();
    printf("long_call_test: %s\n", failures ? "FAILED" : "ok");
    return failures != 0;
}
