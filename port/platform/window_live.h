/*
 * port/platform/window_live.h
 *
 * A release candidate's live picture check, the window's side
 * (docs/port/ANDROID_DIAGNOSTICS.md, "The live picture check"; bench_live.h
 * has the spacing and the lines, port/render/rd_live_pic.h takes the
 * picture, port/render/rd_bench_live.h draws it again).  ICO_RC_TOOLS on
 * Android alone, as the bench (window_bench.h): the source and every call
 * inside "#if ICO_RC_TOOLS && defined(__ANDROID__)", the root
 * CMakeLists.txt's rc block, tools/check_rc_text.py --selftest.  On with
 * the bench (WINDOW_BENCH_DEFAULT).  window_bench.c calls
 *   window_live_start  with the bench's start line
 *   window_live_pump   at each pump in play (not in a menu): arms a
 *                      picture at the spacing, keeps one read at the place
 *                      the kept set's rule gives it (bench_live.h
 *                      ico_live_place), follows the stages seen
 *   window_live_run    inside the bench's run (the title or a pause): the
 *                      quiet redraws of the pictures held in the check's
 *                      order (ico_live_order), the end line's stages
 *                      (IcoLiveCover), then frees them
 *   window_live_held   the pictures held (window_live_held_bytes: their
 *                      frames' and pictures' bytes, the bench's held-twice
 *                      candidate, rd_bench.h rd_bench_held_bytes)
 *   window_live_cancel before the bench's own replays
 * All on the window's thread.
 */
#ifndef ICO_PLATFORM_WINDOW_LIVE_H
#define ICO_PLATFORM_WINDOW_LIVE_H

#ifndef ICO_RC_TOOLS
#define ICO_RC_TOOLS 0
#endif

#if ICO_RC_TOOLS && defined(__ANDROID__)
#include "rd_bench_run.h"

void window_live_start(void);
/* stage: the game's stage; inMenu: a title or pause on the screen; scene:
   the game's cutscene layout (bench_live.h's cutscene spacing) */
void window_live_pump(int stage, int inMenu, int scene);
int window_live_held(void);
size_t window_live_held_bytes(void);
void window_live_cancel(void);
/* the pictures held drawn again and compared (the bench's callbacks and
   cap; cfg NULL: freed, not run); tmpPath the frames' file */
void window_live_run(const char *tmpPath, const RdBenchRunCfg *cfg, const RdBenchRunCb *cb);
#endif

#endif /* ICO_PLATFORM_WINDOW_LIVE_H */
