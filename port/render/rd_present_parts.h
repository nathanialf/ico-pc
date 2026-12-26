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
 *     rd__capture_finish (rd_present.c:2700), 1600x900 (number 1 this run)
 *   (examples: the figures and the source line are made up)
 *
 * The first 8, then every 100th, counted apart at each stage of the run
 * (RdWaitStage), so that what the start-up checks wait in, and the title and
 * the opening after them, leave play its lines.  The reads are counted by
 * place too, each call of a read one (rd_read_site.h; 71 calls in the
 * renderer and the window, room for 255), so that one that is often long
 * hides no other.
 * A renderer started again (another graphics API, a lost device) starts the
 * stages and their counts again; the number in a line counts all of its
 * kind in the run, restarts included.  The presents made on
 * this thread alone: one handed to the submit thread is in the window's
 * "a present blocked" line.  One thread (the one that draws). */
#ifndef RD_PRESENT_PARTS_H
#define RD_PRESENT_PARTS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_read_site.h"

#define RD_LONG_WAIT_MS 50.0

/* The stage of the run a wait is counted at: START to the first present of a
 * frame of the game's (rd_end_frame; the start-up screen's pictures and the
 * start-up checks' replays are none; the start's round of checks has ended
 * by then, but a probe left for the game's first pictures counts with them,
 * at places of its own), SHOWN from there on, PLAY from the first present of a frame that
 * closed in play (rd_set_play_source).  That frame's own present is of its
 * stage, its replay too; the stage never goes back but when the renderer is
 * shut down (another graphics API: its checks run again), so a menu over
 * play is play. */
typedef enum RdWaitStage { RD_WAIT_START, RD_WAIT_SHOWN, RD_WAIT_PLAY, RD_WAIT_STAGES } RdWaitStage;

/* fn: whether the game is in play, asked as each of its frames closes (NULL:
   never; window_pause.c) */
void rd_set_play_source(int (*fn)(void));
/* a present of a frame of this stage begins (the thread that draws) */
void rd__wait_stage(uint32_t stage);
/* the renderer is shut down: back to RD_WAIT_START, every stage's and
   place's count at 0 (the run's totals go on) */
void rd__wait_stage_start(void);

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
void rd__long_read(double ms, RdReadSite site, uint32_t w, uint32_t h);
/* the present made on this thread is over: the line when due */
void rd__present_parts(double finishMs, double keptMs, double readMs);
/* rd__long_read's sum so far (its difference round a call: the reads in it) */
double rd__read_ms_total(void);
/* ICO_RD_FAKE_READ_MS=N (the tests): N ms on this thread, inside a read's
   timed part; nothing without it */
void rd__fake_read_hold(void);

#endif
