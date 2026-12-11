/* rd_perf_tick_test.c: the 10 s block's tick split line (rd_perf_tick.h),
 * word for word from made-up records of a 45-a-second shape (two ticks'
 * first pictures and one picture between ticks in every three):
 *   - each side's pictures, GPU work (span less the display wait) and its
 *     median, the timed count (one picture without GPU times);
 *   - each side's picture time from its start to the next shown picture's,
 *     a picture followed by a keep frame given its time, a gap over
 *     RD_PERF_TICK_GAP_MS left out, a replay not shown passed over;
 *   - the keep frames and the pictures with no alpha counted apart;
 *   - no picture with an alpha: no line; the reset;
 *   - a release candidate's pricing forms between ticks (tweenPrice): the
 *     pictures between ticks that took each counted (a tick's first
 *     pictures' stub copies on their side), the spread added.
 * CPU only. */
#include <stdio.h>
#include <string.h>

#include "rd_perf_tick.h"

static int fails;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                    \
            fails++;                                                                               \
        }                                                                                          \
    } while (0)

static void text_is(const char *got, const char *want, int line)
{
    if (strcmp(got, want) != 0) {
        printf("FAIL line %d:\n got  %s\n want %s\n", line, got, want);
        fails++;
    }
}

static RdPerfRecord rec(double startMs, float alpha, int first, int keep, int timed, double gpuMs,
                        double waitMs)
{
    RdPerfRecord r;
    memset(&r, 0, sizeof(r));
    r.presented = 1;
    r.startMs = startMs;
    r.alpha = alpha;
    r.firstOfTick = (uint8_t)first;
    r.keep = (uint8_t)keep;
    r.gpuValid = (uint8_t)timed;
    r.gpuMs = gpuMs;
    r.gpuDisplayWaitMs = waitMs;
    return r;
}

static RdPerfTick t; /* 32 KB of bins: not on the stack */

int main(void)
{
    static char line[2048];

    rd_perf_tick_reset(&t);
    /* no record: no line */
    CHECK(rd_perf_tick_text(&t, "stage 3 play", line, sizeof line) == 0 && line[0] == '\0');

    /* tick 1: first at 0 ms (30.5 ms span, 0.5 display wait: 30.0 work),
       between at 25 (20.2 work); tick 2: first at 47 (31.0 work), between
       at 69 (20.0, no GPU times); tick 3: first at 91 (29.0 work) */
    RdPerfRecord r = rec(0.0, 0.0f, 1, 0, 1, 30.5, 0.5);
    rd_perf_tick_add(&t, &r);
    r = rec(25.0, 0.5f, 0, 0, 1, 20.2, 0.0);
    rd_perf_tick_add(&t, &r);
    /* a replay not shown (a check's): passed over */
    r = rec(30.0, 0.5f, 0, 0, 1, 99.0, 0.0);
    r.presented = 0;
    rd_perf_tick_add(&t, &r);
    r = rec(47.0, 0.0f, 1, 0, 1, 31.0, 0.0);
    rd_perf_tick_add(&t, &r);
    r = rec(69.0, 0.5f, 0, 0, 0, 0.0, 0.0);
    rd_perf_tick_add(&t, &r);
    r = rec(91.0, 0.0f, 1, 0, 1, 29.0, 0.0);
    rd_perf_tick_add(&t, &r);
    /* a keep frame at 125: the first picture at 91 gets 34 ms; then a
       picture with no alpha (Original's) at 160 */
    r = rec(125.0, -1.0f, 0, 1, 1, 2.0, 0.0);
    rd_perf_tick_add(&t, &r);
    r = rec(160.0, -1.0f, 0, 0, 1, 25.0, 0.0);
    rd_perf_tick_add(&t, &r);
    /* a first picture at 200, then one 1.5 s later (the background): the
       gap gives no picture time */
    r = rec(200.0, 0.0f, 1, 0, 1, 30.0, 0.0);
    rd_perf_tick_add(&t, &r);
    r = rec(1700.0, 0.5f, 0, 0, 1, 20.0, 0.0);
    rd_perf_tick_add(&t, &r);

    CHECK(t.side[RD_PERF_TICK_FIRST].n == 4 && t.side[RD_PERF_TICK_BETWEEN].n == 3);
    CHECK(t.side[RD_PERF_TICK_FIRST].gpuN == 4 && t.side[RD_PERF_TICK_BETWEEN].gpuN == 2);
    CHECK(t.other == 2);
    /* first: 25 (0->25), 22 (47->69), 34 (91->125); 200 -> 1700 left out;
       between: 22 (25->47), 22 (69->91) */
    CHECK(t.side[RD_PERF_TICK_FIRST].picN == 3 && t.side[RD_PERF_TICK_BETWEEN].picN == 2);
    rd_perf_tick_text(&t, "stage 3 play", line, sizeof line);
    text_is(line,
            "perf ticks: stage 3 play: a tick's first pictures 4 (GPU work 30.0 ms a picture, "
            "median 30.05 ms, 4 timed; picture time 27.0 ms, median 25.05 ms, 3 with one), the "
            "pictures between ticks 3 (GPU work 20.1 ms a picture, median 20.05 ms, 2 timed; "
            "picture time 22.0 ms, median 22.05 ms, 2 with one); 2 shown with no alpha (keep "
            "frames, a tick's picture with none between) left out; GPU work: the GPU span less "
            "the display wait (the scene line's G); picture time: from the picture's replay "
            "start to the next shown picture's",
            __LINE__);

    /* the line's length as snprintf's on a short buffer */
    {
        char small[16];
        const int k = rd_perf_tick_text(&t, "stage 3 play", small, sizeof small);
        CHECK(k == (int)strlen(line) && strlen(small) == sizeof small - 1);
    }

    /* only pictures with no alpha (Original): no line */
    rd_perf_tick_reset(&t);
    CHECK(t.prevSide == -1 && !t.havePrev && t.other == 0);
    r = rec(0.0, -1.0f, 0, 0, 1, 25.0, 0.0);
    rd_perf_tick_add(&t, &r);
    r = rec(33.0, -1.0f, 0, 0, 1, 25.0, 0.0);
    rd_perf_tick_add(&t, &r);
    CHECK(t.other == 2 && rd_perf_tick_text(&t, "title", line, sizeof line) == 0);

    /* one side with no GPU times and no picture time */
    rd_perf_tick_reset(&t);
    r = rec(0.0, 0.5f, 0, 0, 0, 0.0, 0.0);
    rd_perf_tick_add(&t, &r);
    rd_perf_tick_text(&t, NULL, line, sizeof line);
    text_is(line,
            "perf ticks: -: a tick's first pictures 0 (GPU work not timed; no picture time), the "
            "pictures between ticks 1 (GPU work not timed; no picture time); 0 shown with no "
            "alpha (keep frames, a tick's picture with none between) left out; GPU work: the GPU "
            "span less the display wait (the scene line's G); picture time: from the picture's "
            "replay start to the next shown picture's",
            __LINE__);

    /* a release candidate's pricing forms between ticks (RdPerfRecord.
       tweenPrice): the pictures between ticks that took them counted (a
       tick's first picture's bits not), each side's picture time spread
       added; first pictures 20 ms (0->20) and 17 (33->50), between 13
       (20->33) and 16 (50->66) */
    rd_perf_tick_reset(&t);
    r = rec(0.0, 0.0f, 1, 0, 0, 0.0, 0.0);
    r.tweenPrice = RD_TWEEN_TOOK_SHADOW | RD_TWEEN_TOOK_TAKE; /* a first picture's: the take */
    rd_perf_tick_add(&t, &r);
    r = rec(20.0, 0.5f, 0, 0, 0, 0.0, 0.0);
    r.tweenPrice = RD_TWEEN_TOOK_SHADOW | RD_TWEEN_TOOK_HOLD;
    rd_perf_tick_add(&t, &r);
    r = rec(33.0, 0.0f, 1, 0, 0, 0.0, 0.0);
    rd_perf_tick_add(&t, &r);
    r = rec(50.0, 0.5f, 0, 0, 0, 0.0, 0.0);
    r.tweenPrice = RD_TWEEN_TOOK_SHADOW | RD_TWEEN_TOOK_WARP | RD_TWEEN_TOOK_TAKE;
    rd_perf_tick_add(&t, &r);
    r = rec(66.0, 0.0f, 1, 0, 0, 0.0, 0.0);
    rd_perf_tick_add(&t, &r);
    CHECK(t.tweenShadow == 2 && t.tweenWarp == 1 && t.tweenHold == 1 && t.tweenTake == 1);
    rd_perf_tick_text(&t, "stage 3 play", line, sizeof line);
    text_is(
        line,
        "perf ticks: stage 3 play: a tick's first pictures 3 (GPU work not timed; picture "
        "time 18.5 ms, median 17.05 ms, 2 with one), the pictures between ticks 2 (GPU work "
        "not timed; picture time 14.5 ms, median 13.05 ms, 2 with one); 0 shown with no "
        "alpha (keep frames, a tick's picture with none between) left out; GPU work: the GPU "
        "span less the display wait (the scene line's G); picture time: from the picture's "
        "replay start to the next shown picture's; the pricing forms between ticks: 2 of "
        "the pictures between ticks without list 3's shadow window, 1 drawn as the stub, 1 "
        "with the tick's shadow levels held; 1 of a tick's first pictures took the stub's "
        "copy; picture time spread: a tick's first pictures 10th percentile 17.05 ms, 90th 20.05 "
        "ms; the pictures between ticks 10th percentile 13.05 ms, 90th 16.05 ms",
        __LINE__);

    if (fails == 0) {
        printf("rd_perf_tick: all passed\n");
    }
    return fails != 0;
}
