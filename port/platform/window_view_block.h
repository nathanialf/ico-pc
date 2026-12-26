/*
 * port/platform/window_view_block.h
 *
 * The view line of a slow block of play (view_block.h) in the running game.
 * The window's thread alone.
 */
#ifndef ICO_PLATFORM_WINDOW_VIEW_BLOCK_H
#define ICO_PLATFORM_WINDOW_VIEW_BLOCK_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_perf_more.h"

/* a vsync step: the camera of the last closed frame, about once a second in
   play (a copy and some arithmetic; nothing in a picture) */
void window_view_block_step(bool play, uint64_t nowNs);
/* the block's end: every one brings the ledger's mark forward; one of play
   goes into its stage's fits, and prints the line when below (the ranked
   line's rule).  more the block's counts, before they are emptied */
void window_view_block_end(bool play, bool below, int stage, const char *scene,
                           const RdPerfMore *more);

#endif /* ICO_PLATFORM_WINDOW_VIEW_BLOCK_H */
