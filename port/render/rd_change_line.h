/* rd_change_line.h: one line for each display change that made something:
 * how long the game stood still for it and what took the time.
 *
 *   rd: display change: scene 1x1 -> 3x3 (2064x1344 texels), 1240.5 ms before
 *       its first picture: targets 22.4 ms, 44 pipelines 310.2 ms, 31 checks
 *       907.9 ms (23 run, 8 kept; the longest: glow box 212.0 ms); the first
 *       picture 41.7 ms after it
 *
 * rd_core.c brackets the change (rd_begin_frame's settings, rd_reset_scene,
 * a scene that did not fit); the line is written at the end of the first
 * replay after it (rd_perf.c), or at the next change where none came. */
#ifndef RD_CHANGE_LINE_H
#define RD_CHANGE_LINE_H

#include <stdint.h>

#include "rd_start_checks.h" /* RdDisplayChecks */

void rd__change_begin(void);
/* the named targets were made again (since rd__change_begin) */
void rd__change_targets(void);
void rd__change_pipelines(uint32_t made, double ms);
void rd__change_checks(const RdDisplayChecks *c);
void rd__change_end(void);
/* a renderer begins: no change measured on it yet */
void rd__change_forget(void);
/* a replay ended, on the thread that replays (one atomic load where no
 * change waits for its first picture) */
void rd__change_picture(void);

#endif
