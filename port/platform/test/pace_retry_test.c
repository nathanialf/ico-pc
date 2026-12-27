/*
 * port/platform/test/pace_retry_test.c: the present allowance's try after a
 * drop (pace_policy.h PaceBudget, the probe on the timer path): made again
 * soon when a burst ended it after a clean run, ever more rarely after late
 * steps all through it, waits the window measures or lost game time; and the
 * words for what decided each drop.  The rates this gives are pace_rate_test's
 * testTwoCores and testTrySweep.
 */
#include "pace_policy.h"

#include <stdio.h>
#include <string.h>

#define MS 1000000ull
#define PERIOD 16683333ull
#define REFRESH 16666667ull

static int g_fail;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                    \
            g_fail++;                                                                              \
        }                                                                                          \
    } while (0)

/* one step with an in-between, late by lateNs, its presents' waits heldNs;
   told: measured, as the window always does */
static bool step(PaceBudget *b, uint64_t lateNs, uint64_t heldNs, bool told)
{
    if (pace_budget_allows(b, false)) {
        pace_budget_present(b, false);
    }
    b->heldNs = heldNs;
    b->callNs = heldNs + MS;
    b->heldTimed = told;
    b->resyncNs = 100 * MS;
    return pace_budget_step(b, lateNs, PERIOD, REFRESH, 0, 20 * MS, 3 * MS, 0);
}

static void steps(PaceBudget *b, unsigned n, uint64_t lateNs)
{
    for (unsigned i = 0; i < n; i++) {
        (void)step(b, lateNs, 0, true);
    }
}

/* the steps on time until the allowance is back (4000: never) */
static unsigned back(PaceBudget *b)
{
    unsigned n = 0;

    while (b->allow != PACE_ALLOW_NONE && n < 4000) {
        (void)step(b, 0, 0, true);
        n++;
    }
    return n;
}

/* dropped by waits the window measured, and tried again: the first wait */
static void dropped(PaceBudget *b)
{
    pace_budget_reset_unbound(b, PACE_ALLOW_MAX);
    (void)step(b, 20 * MS, 20 * MS, true);
    CHECK(step(b, 20 * MS, 20 * MS, true) && b->allow == 0 && b->dropWhy == PACE_DROP_HELD);
    CHECK(back(b) == PACE_PROBE_WAIT);
}

int main(void)
{
    PaceBudget b;
    char t[1024];

    /* a burst after five seconds on time: tried again after
       the hold alone, however often it comes */
    dropped(&b);
    for (unsigned k = 0; k < 6; k++) {
        steps(&b, k == 0 ? 300 : 295, 0);
        steps(&b, PACE_OWN_LATE_MOST + 1, 15 * MS);
        CHECK(b.allow == 0 && b.dropWhy == PACE_DROP_SHARE && b.probeFitted);
        pace_budget_drop_text(&b, t, sizeof t);
        CHECK(strcmp(t,
                     "by 9 of the last 32 steps with a further picture late past the presents' "
                     "waits (15.0 ms late, waits 0.0 ms of the presents' calls 1.0 ms, pictures "
                     "of 20.0 ms; of the try's first 277 steps 0 late: a burst after a clean run); "
                     "tried again after 1.0 s on time") == 0);
        CHECK(back(&b) <= PACE_PROBE_SOON + 1);
        {
            /* said the same once the next try runs (the 10 s line) */
            char again[1024];

            steps(&b, 5, 0);
            pace_budget_drop_text(&b, again, sizeof again);
            CHECK(strcmp(again, t) == 0);
        }
    }
    {
        const PaceBudgetWaits w = {1 * MS, 0, 0, 20 * MS, 3 * MS, PERIOD, false, true, 0};

        steps(&b, 295, 0);
        steps(&b, PACE_OWN_LATE_MOST + 1, 15 * MS);
        pace_budget_event_text(&b, PACE_BUDGET_TEXT_DROP, &w, t, sizeof t);
        CHECK(strstr(t, "next probe after 60 steps (a burst after a clean run: not doubled); "
                        "dropped by 9 of the last 32 steps") != NULL);
        printf("%s\n", t);
    }
    /* two waits the window measured are the presents' own: the wait doubles,
       however long the in-betweens were on time before */
    CHECK(back(&b) <= PACE_PROBE_SOON + 1);
    steps(&b, 295, 0);
    (void)step(&b, 20 * MS, 20 * MS, true);
    CHECK(step(&b, 20 * MS, 20 * MS, true) && b.dropWhy == PACE_DROP_HELD && !b.probeFitted &&
          b.probeWait == PACE_PROBE_WAIT);

    /* a clean run has a least length: none before a burst in the first second */
    dropped(&b);
    steps(&b, 40, 0);
    steps(&b, PACE_OWN_LATE_MOST + 1, 15 * MS);
    CHECK(b.allow == 0 && b.dropWhy == PACE_DROP_SHARE && b.probeWait == 2 * PACE_PROBE_WAIT);
    /* and is clean: 1 step in 10 late before the burst is no such run, 1 in 30 is */
    for (unsigned every = 10; every <= 30; every += 20) {
        dropped(&b);
        for (unsigned i = 1; i <= 300; i++) {
            (void)step(&b, i % every == 0 ? 15 * MS : 0, 0, true);
        }
        CHECK(b.allow == PACE_ALLOW_NONE);
        steps(&b, 20, 0);
        for (unsigned i = 0; b.allow == PACE_ALLOW_NONE && i < 2 * PACE_OWN_LATE_MOST; i++) {
            (void)step(&b, 15 * MS, 0, true);
        }
        CHECK(b.dropWhy == PACE_DROP_SHARE &&
              b.probeWait == (every == 10 ? 2 * PACE_PROBE_WAIT : PACE_PROBE_SOON));
    }
    /* late steps with no in-between count: a long stall leaves the steps after
       it late, and those are given none */
    dropped(&b);
    for (unsigned i = 0; i < 300; i++) {
        /* 60 ms late, then 14 less each step: 46, 32, 18 */
        const uint64_t late = i % 15 < 4 ? (60 - 14 * (i % 15)) * MS : 0;

        if (i % 15 == 0 || late == 0) {
            (void)step(&b, late, 0, true);
        } else {
            pace_budget_present(&b, true);
            b.heldTimed = true;
            b.resyncNs = 100 * MS;
            (void)pace_budget_step(&b, late, PERIOD, REFRESH, 0, 20 * MS, 3 * MS, 0);
        }
    }
    CHECK(b.allow == PACE_ALLOW_NONE);
    steps(&b, 2 * PACE_OWN_LATE_MOST, 15 * MS);
    CHECK(b.allow == 0 && b.dropWhy == PACE_DROP_SHARE && b.probeWait == 2 * PACE_PROBE_WAIT);

    /* in-betweens each late: the wait doubles to its most, from the second
       try on at one late step */
    dropped(&b);
    for (unsigned k = 0, wait = 2 * PACE_PROBE_WAIT; k < 5; k++) {
        (void)step(&b, 20 * MS, 20 * MS, true);
        if (k == 0) {
            (void)step(&b, 20 * MS, 20 * MS, true);
        }
        CHECK(b.allow == 0 && !b.probeFitted &&
              b.dropWhy == (k == 0 ? PACE_DROP_HELD : PACE_DROP_FIRST));
        CHECK(b.probeWait == wait);
        wait = wait * 2 > PACE_PROBE_WAIT_MAX ? PACE_PROBE_WAIT_MAX : wait * 2;
        CHECK(back(&b) == b.probeWait || k == 4 || b.allow == PACE_ALLOW_NONE);
    }
    /* a little too slow: the lateness grows evenly to half a period, for half
       of the try under a quarter of one */
    for (unsigned j = 0; j < 3; j++) {
        static const uint64_t over[3] = {50000ull, 100000ull, 300000ull};
        uint64_t late = 0;

        dropped(&b);
        while (b.allow == PACE_ALLOW_NONE) {
            late += over[j];
            (void)step(&b, late, PERIOD - 3 * MS, true);
        }
        CHECK(!b.probeFitted && b.probeWait == 2 * PACE_PROBE_WAIT);
    }

    /* game time lost: the wait doubles, and a burst's after it too, until a
       try has held or 32 s have passed */
    dropped(&b);
    steps(&b, 300, 0);
    steps(&b, 2, 150 * MS);
    CHECK(b.allow == 0 && b.dropWhy == PACE_DROP_LOST && b.probeWait == 2 * PACE_PROBE_WAIT);
    pace_budget_drop_text(&b, t, sizeof t);
    CHECK(strstr(t, "by late by") == NULL &&
          strstr(t, "by a step 100 ms late or more, game time lost (150.0 ms late") != NULL);
    CHECK(back(&b) == 2 * PACE_PROBE_WAIT);
    steps(&b, 300, 0);
    steps(&b, PACE_OWN_LATE_MOST + 1, 15 * MS);
    CHECK(b.dropWhy == PACE_DROP_SHARE && b.probeWait == 4 * PACE_PROBE_WAIT);
    pace_budget_drop_text(&b, t, sizeof t);
    CHECK(strstr(t, "of the try's first 277 steps 0 late: a burst after a clean run, but game time "
                    "lost 9.2 s before); tried again after 8.0 s on time") != NULL);
    CHECK(back(&b) == 4 * PACE_PROBE_WAIT);
    steps(&b, PACE_PROBE_WAIT_MAX, 0); /* held */
    steps(&b, PACE_OWN_LATE_MOST + 1, 15 * MS);
    CHECK(b.allow == 0 && back(&b) == PACE_PROBE_WAIT);
    steps(&b, 300, 0);
    steps(&b, PACE_OWN_LATE_MOST + 1, 15 * MS);
    CHECK(b.dropWhy == PACE_DROP_SHARE && b.probeWait == PACE_PROBE_SOON);

    /* nor past 32 s: one stop, then bursts so close that no try holds */
    dropped(&b);
    (void)step(&b, 150 * MS, 0, true);
    CHECK(b.allow == PACE_ALLOW_NONE);
    for (unsigned k = 0, since = 0, quick = 0; k < 8; k++) {
        const unsigned wait = b.probeWait;

        steps(&b, 300, 0);
        steps(&b, PACE_OWN_LATE_MOST + 1, 15 * MS);
        since += 300 + PACE_OWN_LATE_MOST + 1;
        CHECK(b.dropWhy == PACE_DROP_SHARE);
        quick += since >= PACE_PROBE_LOST_FOR ? 1u : 0u;
        CHECK(b.probeWait == (quick != 0                       ? PACE_PROBE_SOON
                              : wait * 2 > PACE_PROBE_WAIT_MAX ? PACE_PROBE_WAIT_MAX
                                                               : wait * 2));
        since += back(&b);
        CHECK(k != 7 || (quick != 0 && quick != 8));
    }

    /* nothing measured: as ever, the wait doubles */
    dropped(&b);
    steps(&b, 300, 0);
    (void)step(&b, 20 * MS, 0, false);
    CHECK(step(&b, 20 * MS, 0, false) && b.dropWhy == PACE_DROP_LATE &&
          b.probeWait == 2 * PACE_PROBE_WAIT);

    printf("pace_retry_test: %d failures\n", g_fail);
    return g_fail != 0;
}
