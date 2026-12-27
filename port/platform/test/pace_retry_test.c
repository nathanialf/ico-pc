/*
 * port/platform/test/pace_retry_test.c: the present allowance's try after a
 * drop (pace_policy.h PaceBudget, the probe on the timer path): made again
 * soon when its in-betweens fitted until it failed, ever more rarely when they
 * did not or cost game time; and the words for what decided each drop.  The
 * rates this gives are pace_rate_test's testTwoCores.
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

    /* a burst after five seconds of in-betweens in time: tried again after
       the hold alone, however often it comes */
    dropped(&b);
    for (unsigned k = 0; k < 6; k++) {
        steps(&b, k == 0 ? 300 : 295, 0);
        steps(&b, PACE_OWN_LATE_MOST + 1, 15 * MS);
        CHECK(b.allow == 0 && b.dropWhy == PACE_DROP_SHARE && b.probeFitted);
        pace_budget_drop_text(&b, t, sizeof t);
        CHECK(strcmp(t, "by 9 of the last 32 steps with a further picture late past the presents' "
                        "waits (15.0 ms late, waits 0.0 ms of the presents' calls 1.0 ms, pictures "
                        "of 20.0 ms; 300 of the try's 309 further pictures in time: they fit); "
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
    /* and after two waits the window measured */
    steps(&b, 295, 0);
    (void)step(&b, 20 * MS, 20 * MS, true);
    CHECK(step(&b, 20 * MS, 20 * MS, true) && b.dropWhy == PACE_DROP_HELD);
    {
        const PaceBudgetWaits w = {21 * MS, 0, 0, 20 * MS, 3 * MS, PERIOD, false, true, 0};

        pace_budget_event_text(&b, PACE_BUDGET_TEXT_DROP, &w, t, sizeof t);
        CHECK(strstr(t, "next probe after 60 steps (its presents fitted until then: not doubled); "
                        "dropped by 2 late steps within 60 that the presents' waits or slow "
                        "build-up account for (20.0 ms late, waits 20.0 ms of the presents' calls "
                        "21.0 ms, pictures of 20.0 ms; 300 of the try's 302 further") != NULL);
        printf("%s\n", t);
    }
    CHECK(back(&b) <= PACE_PROBE_SOON + 1);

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

    /* game time lost: two stops in a try's first second double the wait; after
       more than four seconds they keep it */
    dropped(&b);
    steps(&b, 60, 0);
    steps(&b, 2, 150 * MS);
    CHECK(b.allow == 0 && b.dropWhy == PACE_DROP_LOST && b.probeWait == 2 * PACE_PROBE_WAIT);
    dropped(&b);
    steps(&b, 300, 0);
    steps(&b, 2, 150 * MS);
    CHECK(b.allow == 0 && b.dropWhy == PACE_DROP_LOST && b.probeWait == PACE_PROBE_WAIT);
    pace_budget_drop_text(&b, t, sizeof t);
    CHECK(strstr(t, "by late by") == NULL &&
          strstr(t, "by a step 100 ms late or more, game time lost (150.0 ms late") != NULL);

    /* nothing measured: as ever, the wait doubles */
    dropped(&b);
    steps(&b, 300, 0);
    (void)step(&b, 20 * MS, 0, false);
    CHECK(step(&b, 20 * MS, 0, false) && b.dropWhy == PACE_DROP_LATE &&
          b.probeWait == 2 * PACE_PROBE_WAIT);

    printf("pace_retry_test: %d failures\n", g_fail);
    return g_fail != 0;
}
