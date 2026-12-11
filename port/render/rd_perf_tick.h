/* rd_perf_tick.h: one of the 10 s block's lines (docs/port/RENDER_PERF.md,
 * "The tick split line"): the block's shown pictures split between a tick's
 * first picture (RdPerfRecord.firstOfTick) and the pictures between ticks,
 * each side's GPU work and picture time:
 *
 *   perf ticks: stage 3 play: a tick's first pictures 300 (GPU work 30.1 ms
 *     a picture, median 30.05 ms, 298 timed; picture time 33.4 ms, median
 *     33.35 ms), the pictures between ticks 150 (GPU work 20.2 ms a
 *     picture, ...; picture time 22.3 ms, ...); 12 shown with no alpha
 *     (keep frames, a tick's picture with none between) left out; GPU
 *     work: ...; picture time: ...
 *
 * GPU work: a timed picture's GPU span less its display wait
 * (RdPerfRecord.gpuMs - gpuDisplayWaitMs), the perf scene line's G.
 * Picture time: from a shown picture's replay start (RdPerfRecord.startMs,
 * rd's ms clock) to the next shown picture's: how long it stood as the
 * newest picture made, 1000 / its share of the shown rate.  A picture whose
 * next one comes after RD_PERF_TICK_GAP_MS (a pause in the background, a
 * stage load's held screen) gives no picture time; a picture followed by
 * one with no alpha gives its time all the same.
 *
 * Under a release candidate's pricing forms between ticks (rd_price_env.h
 * ICO_RD_TWEEN_SHADOW, RdPerfRecord.tweenPrice) the line ends with them:
 *
 *   ; the pricing forms between ticks: 150 of the pictures between ticks
 *     without list 3's shadow window, 0 drawn as the stub; picture time
 *     spread: a tick's first pictures 10th percentile 30.05 ms, 90th
 *     36.65 ms; the pictures between ticks 10th percentile 15.05 ms, 90th
 *     25.05 ms
 *
 * Only shown replays (RdPerfRecord.presented) count; keep frames and every
 * replay with no alpha (rd_present's alpha below 0: Original's one picture
 * a tick) are counted apart and left out.  Medians from 0.1 ms bins (their
 * middle), RD_PERF_TICK_BINS of them, the last holding every longer time.
 * Pure (port/render/test/rd_perf_tick_test.c). */
#ifndef RD_PERF_TICK_H
#define RD_PERF_TICK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd.h"
#include "rd_price_env.h" /* RD_TWEEN_TOOK_* */

/* the medians' bins: 0.1 ms each, 0 to 200 ms, the last holding every
   longer time */
#define RD_PERF_TICK_BIN_MS 0.1
#define RD_PERF_TICK_BINS 2001
/* a picture time longer than this is not a picture's (a pause in the
   background, a held screen): left out */
#define RD_PERF_TICK_GAP_MS 1000.0

enum { RD_PERF_TICK_FIRST = 0, RD_PERF_TICK_BETWEEN = 1, RD_PERF_TICK_SIDES = 2 };

typedef struct RdPerfTickSide {
    uint32_t n;    /* shown pictures */
    uint32_t gpuN; /* of them with GPU times */
    double workMs; /* their GPU work summed */
    uint32_t picN; /* pictures with a picture time */
    double picMs;  /* their picture times summed */
    uint32_t workHist[RD_PERF_TICK_BINS], picHist[RD_PERF_TICK_BINS];
} RdPerfTickSide;

typedef struct RdPerfTick {
    RdPerfTickSide side[RD_PERF_TICK_SIDES];
    uint32_t other; /* shown with no alpha: keep frames, a tick's only picture */
    /* the last shown picture: its side (-1 one with no alpha) and start */
    bool havePrev;
    int prevSide;
    double prevStartMs;
    /* a release candidate's pricing forms between ticks (rd_price_env.h):
       the pictures between ticks that took ICO_RD_TWEEN_SHADOW=skip
       (RD_TWEEN_TOOK_SHADOW) and ICO_RD_TWEEN_WARP=stub (RD_TWEEN_TOOK_WARP);
       with any, the line adds them and each side's picture time spread
       (its 10th and 90th percentiles) */
    uint32_t tweenShadow, tweenWarp;
    /* the pictures between ticks that held the tick's shadow levels
       (ICO_RD_TWEEN_SHADOW=hold, RD_TWEEN_TOOK_HOLD) and a tick's first
       pictures that took the stub's copy (RD_TWEEN_TOOK_TAKE) */
    uint32_t tweenHold, tweenTake;
} RdPerfTick;

void rd_perf_tick_reset(RdPerfTick *t);
/* one record (every one the window takes; those not shown are passed over) */
void rd_perf_tick_add(RdPerfTick *t, const RdPerfRecord *r);
/* the line without "window: " (the length written, as snprintf; 0 and an
   empty buf when no shown picture of the block had an alpha) */
int rd_perf_tick_text(const RdPerfTick *t, const char *scene, char *buf, size_t n);

#endif
