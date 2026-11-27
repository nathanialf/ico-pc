/*
 * port/render/rd_bench_live.h
 *
 * The live picture check's quiet redraw (docs/port/ANDROID_DIAGNOSTICS.md,
 * "The live picture check"; the picture is rd_live_pic.h's, kept by the
 * window: port/platform/window_live.c; the pure parts and the lines:
 * port/platform/bench_live.h).  At a title or pause, inside the bench's held
 * screen, each kept picture's frame is loaded again (rd_bench.h
 * rd_bench_frame_load) and drawn ICO_LIVE_REDRAWS times quietly: the render
 * and submit threads idle and the GPU drained before each (rd_bench_settle,
 * rhi_wait_idle), posted alone, its DISPLAY read back.  The first redraw
 * follows another frame; the next two follow the frame itself:
 *   - the first against the second differing: the frame's picture depends
 *     on the picture before (a feedback effect, a target carried from it):
 *     not compared, said so;
 *   - the second against the third differing: the frame does not reproduce
 *     its own picture: not compared, said so;
 *   - else the second against the live picture: the same bytes, or the box
 *     and count of the pixels that differ.
 * A difference is saved (the window's RdBenchRunCb.picture: both pictures
 * and the frame, ICO_LIVE_SAVES a run at most) and its why is run: the
 * condition (BENCHPIC's factor step against the live picture: each exact
 * candidate's switch, and the frame posted right behind a picture still on
 * the GPU, ICO_LIVE_WHY_ROUNDS rounds each: a condition whose redraw is the
 * live picture is named, or none: the difference needs the live timing).
 * Bounded by ICO_LIVE_CAP_MS from its start and the bench's cap; a tap
 * (RdBenchRunCb.poll) stops it.
 *
 * Not in ico_render: compiled with rd_bench_run.c (rd_replay_tool, and the
 * program with ICO_RC_TOOLS on Android alone).
 */
#ifndef ICO_RD_BENCH_LIVE_H
#define ICO_RD_BENCH_LIVE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_bench_run.h"

struct RdFrame;

typedef struct RdBenchLiveSample {
    const void *frameBytes; /* the kept frame's dump bytes (NULL: the tool's own frame) */
    size_t frameLen;
    uint32_t number, replay;
    int stage;         /* the game's stage then (-1: not known) */
    const uint8_t *px; /* the live picture, w x h RGBA8 (DISPLAY's bytes) */
    uint32_t w, h;
    const char *flight; /* what was in flight (bench_live.h ico_live_flight_text) */
} RdBenchLiveSample;

typedef struct RdBenchLiveOut {
    int compared, same, differing, notCompared, saved;
    int stopped; /* RD_BENCH_* */
} RdBenchLiveOut;

/* the samples in order; toolFrame non-NULL: every sample is that frame
   (rd_replay_tool's, adopted), else each one's bytes loaded through
   tmpPath.  Returns out->stopped */
int rd_bench_live_run(const RdBenchLiveSample *s, int n, const char *tmpPath,
                      const struct RdFrame *toolFrame, const RdBenchRunCfg *cfg,
                      const RdBenchRunCb *cb, RdBenchLiveOut *out);

/* rd_replay_tool --live-check DIR: the tool's loaded frame posted six times
   back to back as play posts them (the render and submit threads on: the
   tool's --render-thread on), the live picture armed on the first
   (rd_live_pic.h) and taken after them; then rd_bench_live_run over it, a
   difference's two pictures written as DIR/live-f1-quiet.png and
   -live.png.  0 when the picture was taken and compared (the same or
   differing: the tests read the lines), 1 when it could not be */
int rd_bench_live_tool(const struct RdFrame *f, const char *dir, const char *dump);

#endif /* ICO_RD_BENCH_LIVE_H */
