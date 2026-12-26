/* rd_present_parts.h: what the thread that draws waited in, in a present or
 * a read of the GPU's memory of over 50 ms (issue 243: a paused game's
 * picture read inside a present of about a second, and about 2 s later a swap
 * of about a third of one with no such read; the window's "long call" line
 * said "the present before the swap" for the first).
 *
 *   rd: a present held the thread that draws 900.0 ms (number 1 this run):
 *     the copy to the window 0.2, the swap 0.1, the calls after it 0.2; the
 *     pictures kept or written after it 899.5, 880.0 of them reads of the
 *     GPU's memory
 *   rd: a read of the GPU's memory held the thread that draws 880.0 ms:
 *     rd__capture_finish, 1600x900 (number 1 this run)
 *
 * The first 8 of each, then every 100th, counted apart before play and from
 * its first step on (rd_occ_pay.h rd__occ_pay_played), and the reads by
 * place too: the start-up checks' reads, 8 lines of them in a phone's start,
 * leave play its lines, and a place that reads often leaves the others
 * theirs.  The number in a line counts all of its kind.  The presents made on
 * this thread alone: one handed to the submit thread is in the window's
 * "a present blocked" line.  One thread (the one that draws). */
#ifndef RD_PRESENT_PARTS_H
#define RD_PRESENT_PARTS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define RD_LONG_WAIT_MS 50.0

typedef struct RdPresentParts {
    double finishMs; /* rd__present_finish: rhi_present whole */
    bool split;      /* the three below are known (rhi.h RhiPresentSplit) */
    double beforeMs; /* before the driver's present call: OpenGL's blit, the swapchain lock */
    double callMs;   /* the driver's present call */
    double keptMs;   /* rd__capture_finish: a picture kept, written or asked for */
    double readMs;   /* of it in reads of the GPU's memory */
} RdPresentParts;

/* a line due for one of ms, the n-th over the limit in its count: the first
   8, then every 100th; counts it */
bool rd_long_wait_due(double ms, unsigned *n);
int rd_present_parts_text(const RdPresentParts *p, unsigned n, char *buf, size_t size);

/* a read (or a copy that waits as one) of ms: the line when due, and into
   the present's parts */
void rd__long_read(double ms, const char *who, uint32_t w, uint32_t h);
/* the present made on this thread is over: the line when due */
void rd__present_parts(double finishMs, double keptMs, double readMs);
/* rd__long_read's sum so far (its difference round a call: the reads in it) */
double rd__read_ms_total(void);
/* ICO_RD_FAKE_READ_MS=N (the tests): N ms on this thread, inside a read's
   timed part; nothing without it */
void rd__fake_read_hold(void);

#endif
