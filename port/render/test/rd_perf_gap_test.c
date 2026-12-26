/*
 * port/render/test/rd_perf_gap_test.c
 *
 * The GPU's time between two timed replays (rd_perf_gap.h, issue 123):
 *   first        the first timed replay has no gap;
 *   consecutive  a replay right after the one before: its first stamp less
 *                that one's last, nothing skipped;
 *   stall        a 340 ms idle GPU (a reporter's stall: the present blocked
 *                and the next replay began late) kept;
 *   long         1.5 s kept (the old one-second cut refused it), skipped 0;
 *   untimed      two replays without timestamps between: the gap kept,
 *                skipped 2;
 *   refused      61 s refused (a clock that jumped, a run in the
 *                background), the replay the last all the same, so the
 *                next one is measured from it;
 *   negative     a first stamp written before the one before ended: the
 *                gap under 0 kept;
 *   restart      a replay number not after the last (the counters started
 *                again): no gap, measured from it after.
 */
#include <stdio.h>
#include <string.h>
#include "rd_perf_gap.h"

static int failures;

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond);               \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

#define MS 1000000ull

/* A 19.2 MHz counter turned to ns with its two 32-bit halves scaled apart, each
   without its remainder */
static uint64_t scaledHalves(double wallMs)
{
    const uint64_t c = (uint64_t)(wallMs * 19200.0);
    const uint64_t high = (c >> 32) * 1000000000ull / 19200000ull;
    const uint64_t low = (c & 0xffffffffull) * 1000000000ull / 19200000ull;
    return (high << 32) + low;
}

/* 50 minutes of 118 ms pictures 2 ms apart on that clock: of 13 steps twelve go
   back 357.9 ms and the twelfth 3.94 s ahead.  What is measured of a picture or
   a gap (rd_perf.c on a virtual device) never holds the step ahead */
static void testScaledHalves(void)
{
    RdPerfGap g = {0, 0, 0, 0};
    uint32_t back = 0, ahead = 0, cut = 0, kept = 0, replay = 0;
    double most = 0.0, mostGap = 0.0, before = 0.0;
    for (double t = 1000.0; t < 13.5 * 223696.2; t += 120.0) {
        const uint64_t a = scaledHalves(t), z = scaledHalves(t + 118.0);
        /* recorded 5 ms before the GPU began, read 60 ms after it ended */
        const double start = t - 5.0, read = t + 178.0;
        int64_t gap;
        uint32_t skipped;
        uint64_t backNs;
        const double ms = z > a ? (double)(z - a) / 1e6 : 0.0;
        replay++;
        if (rd_perf_gap_jumped(ms, read - start)) {
            ahead++; /* as a picture without stamps */
            CHECK(ms > 4000.0 && ms < 4060.0);
            continue;
        }
        cut += z < a; /* a step back inside it: the stamps after it left out */
        kept++;
        most = ms > most ? ms : most;
        const bool ok = rd_perf_gap_step_ex(&g, replay, a, z > a ? z : a, &gap, &skipped, &backNs);
        if (ok && rd_perf_gap_jumped((double)gap / 1e6, read - before)) {
            ahead++;
        } else if (ok && (double)gap / 1e6 > mostGap) {
            mostGap = (double)gap / 1e6;
        }
        back += backNs != 0;
        before = start;
    }
    printf("  %u pictures kept, %u steps back between two, %u inside one, %u ahead; the longest "
           "picture %.1f ms, gap %.1f ms\n",
           (unsigned)kept, (unsigned)back, (unsigned)cut, (unsigned)ahead, most, mostGap);
    CHECK(back + cut >= 12 && back + cut <= 24 && ahead >= 1 && ahead <= 2);
    CHECK(most < 118.1 && mostGap < 125.0);
    /* the bound itself: a long picture that took its time is no jump */
    CHECK(!rd_perf_gap_jumped(9000.0, 9001.0) && !rd_perf_gap_jumped(1100.0, 100.0));
    CHECK(rd_perf_gap_jumped(1100.1, 100.0) && !rd_perf_gap_jumped(-357.9, 2.0));
}

int main(void)
{
    RdPerfGap g = {0, 0, 0, 0};
    int64_t gap = 7;
    uint32_t skipped = 7;

    /* first */
    CHECK(!rd_perf_gap_step(&g, 10, 1000 * MS, 1027 * MS, &gap, &skipped));
    CHECK(gap == 0 && skipped == 0 && g.lastReplay == 10 && g.lastNs == 1027 * MS);
    /* consecutive: 1.5 ms idle */
    CHECK(rd_perf_gap_step(&g, 11, 1027 * MS + 1500000ull, 1055 * MS, &gap, &skipped));
    CHECK(gap == 1500000ll && skipped == 0);
    /* stall: 340 ms idle */
    CHECK(rd_perf_gap_step(&g, 12, 1395 * MS, 1422 * MS, &gap, &skipped));
    CHECK(gap == 340000000ll && skipped == 0);
    /* long: 1.5 s */
    CHECK(rd_perf_gap_step(&g, 13, 2922 * MS, 2950 * MS, &gap, &skipped));
    CHECK(gap == 1500000000ll && skipped == 0);
    /* untimed: replays 14 and 15 had no stamps */
    CHECK(rd_perf_gap_step(&g, 16, 3010 * MS, 3037 * MS, &gap, &skipped));
    CHECK(gap == 60000000ll && skipped == 2);
    /* refused: 61 s */
    CHECK(!rd_perf_gap_step(&g, 17, 64037 * MS, 64064 * MS, &gap, &skipped));
    CHECK(gap == 0 && skipped == 0 && g.lastReplay == 17 && g.lastNs == 64064 * MS);
    /* negative: begun 3 ms before the one before ended */
    CHECK(rd_perf_gap_step(&g, 18, 64061 * MS, 64090 * MS, &gap, &skipped));
    CHECK(gap == -3000000ll && skipped == 0);
    /* 60 s exactly is refused, just under it kept */
    CHECK(!rd_perf_gap_step(&g, 19, 64090 * MS + 60000 * MS, 124100 * MS, &gap, &skipped));
    CHECK(rd_perf_gap_step(&g, 20, 124100 * MS + 59999 * MS, 184100 * MS, &gap, &skipped));
    CHECK(gap == 59999000000ll);
    /* restart: replay 1 after 20 */
    CHECK(!rd_perf_gap_step(&g, 1, 200000 * MS, 200027 * MS, &gap, &skipped));
    CHECK(rd_perf_gap_step(&g, 2, 200028 * MS, 200055 * MS, &gap, &skipped));
    CHECK(gap == 1000000ll && skipped == 0);
    /* issue 123: the Adreno's timestamp counter restarts at a stall. The
       logs' stalled replays printed "begun 20699.4 ms before the one before
       ended": the time the counter had run (20.7 s) since its last restart,
       not an overlap. A replay cannot begin before the one before began. */
    {
        RdPerfGap h = {0, 0, 0, 0};
        int64_t gp = 7;
        uint32_t sk = 7;
        uint64_t back = 7;

        CHECK(!rd_perf_gap_step_ex(&h, 784, 20672 * MS, 20699 * MS, &gp, &sk, &back));
        CHECK(back == 0);
        /* replay 785: its stamps in the restarted counter, 0.4 s on */
        CHECK(!rd_perf_gap_step_ex(&h, 785, 400 * MS, 472 * MS, &gp, &sk, &back));
        CHECK(gp == 0 && sk == 0 && back == 20699 * MS - 400 * MS && h.restarts == 1);
        /* the replay after: measured against the restarted counter */
        CHECK(rd_perf_gap_step_ex(&h, 786, 473 * MS, 523 * MS, &gp, &sk, &back));
        CHECK(gp == 1 * (int64_t)MS && back == 0 && h.restarts == 1);
        /* a real overlap (begun before the one before ENDED, after it began)
           is still a gap, not a restart */
        CHECK(rd_perf_gap_step_ex(&h, 787, 500 * MS, 560 * MS, &gp, &sk, &back));
        CHECK(gp == -23 * (int64_t)MS && back == 0 && h.restarts == 1);
        /* the wrapper reports a restart as no gap */
        CHECK(!rd_perf_gap_step(&h, 788, 10 * MS, 40 * MS, &gp, &sk) && h.restarts == 2);
    }
    /* the line.  A device's own driver: what the counter had run */
    {
        char l[512];
        (void)rd_perf_gap_back_text(false, 20699400000ull, 785, 1, 1, 2, 9.0, l, sizeof(l));
        CHECK(strcmp(l, "GPU timestamps: the clock went back 20699.4 ms at replay 785 (restart 1 "
                        "of the run; the time a restarted counter had run, not an overlap of "
                        "replays)") == 0);
        /* a virtual device: a small step that runs on, or a counter near 0 */
        (void)rd_perf_gap_back_text(true, 330200000ull, 6321, 1, 110330 * MS, 109999800000ull, 0.0,
                                    l, sizeof(l));
        CHECK(strcmp(l, "GPU timestamps: the clock went back 330.2 ms at replay 6321, from 110.330 "
                        "s to 110.000 s (1 of the run): a small step, and the time runs on from "
                        "there; on a virtual graphics device not taken as a reset") == 0);
        (void)rd_perf_gap_back_text(true, 350 * MS, 12000, 2, 335000 * MS, 334650 * MS, 224.7, l,
                                    sizeof(l));
        CHECK(strstr(l, "(2 of the run, 224.7 s after the one before): a small step") != NULL);
        (void)rd_perf_gap_back_text(true, 3578000 * MS, 785, 1, 3578400 * MS, 400 * MS, 0.0, l,
                                    sizeof(l));
        CHECK(strstr(l, "went back 3578000.0 ms") != NULL &&
              strstr(l, "the counter began again near 0") != NULL);
    }
    testScaledHalves();
    printf("rd_perf_gap_test: %s\n", failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}
