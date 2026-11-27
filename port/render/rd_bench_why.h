/*
 * port/render/rd_bench_why.h
 *
 * The "why" of a picture that differs, its first two steps
 * (docs/port/ANDROID_DIAGNOSTICS.md, "Why: the pass, the draw and its
 * inputs"); the third, the condition, is rd_bench_run.c whyPhase's and
 * rd_bench_live.c's.  Two runs of one kept frame are compared: A (the
 * reference: the baseline) and B (the variant that differed, or the
 * condition that gave the live picture), each set by its RdBenchVariant
 * (rd_bench_apply) before every replay.
 *
 *   come back   both drawn whole, one at a time (the threads idle and the
 *               GPU drained before each), 3 tries, the DISPLAY targets read;
 *               when they never differ, again with each posted right behind
 *               a whole replay of its own run still on the GPU (back to
 *               back), 3 tries; when they never differ either way, the
 *               steps end there: the difference needs the timing it was
 *               seen with
 *   step 1      the replay's pass window (rd_internal.h
 *               rd__replay_set_window: passes 1 .. k drawn, the walk
 *               stopped where pass k + 1 begins) for k = 1, 2, ..., each
 *               run's pass k's own target read back after it and hashed;
 *               the first pass whose target differs (a pass with no target
 *               of its own, the VU pre-pass, is passed over); inside it the
 *               draw window (rd__replay_set_window_draws) halved on its
 *               draw count: the first draw whose prefix differs (found by
 *               halving: a later draw that wiped a difference out could
 *               hide an earlier one); the draw named from the frame's
 *               names (the model: the mesh's name; a sprite: its command
 *               and texture) and its pipeline (the key)
 *   step 2      for that draw, in both runs, what it reads: the mesh range's
 *               upload in the replay (its bytes in the upload ring, the
 *               source of the arena's copy: rd_why_fake.h's note), its
 *               texture (read back from the GPU), its uniform block (the
 *               VuCB the CPU wrote, RdDrawNote.cbHash), the depth of its
 *               pass's target before it (read back), its pipeline; the
 *               arena's and the VU record's device bytes are not read back
 *               (their buffers are made without the copy-source use, and
 *               adding it would change what the GPU is given in play).  An
 *               input that differs is named with what wrote it and when it
 *               was submitted against the picture before's end (the gap in
 *               numbers' figures of B's replay, rd_overlap.h); the pipeline
 *               differing is said so; equal inputs and an output that
 *               differs: the driver executed equal inputs differently.
 *
 * Bounded by capMs (each probe checks it and the tap, RdBenchRunCb.poll);
 * the worst case is 6 + 2 N + 2 log2(D) + 4 replays and as many readbacks
 * (N the frame's passes, D the pass's draws).  Lines (head is the
 * caller's "bench: frame 1 | <name> | " or "bench: live 1 | "):
 *   <head>where (A <a>, B <b>; drawn one at a time | back to back): pass K
 *     of N differs first (<the pass ring's words>), its draw D of M first:
 *     <the draw>
 *   <head>where: the difference did not come back ...
 *   <head>inputs of that draw (A against B): ...; <the verdict>
 *
 * Not in ico_render: compiled with rd_bench_run.c (rd_replay_tool, and the
 * program with ICO_RC_TOOLS on Android alone).
 */
#ifndef ICO_RD_BENCH_WHY_H
#define ICO_RD_BENCH_WHY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_bench_run.h"

struct RdBenchFrame;
struct RdBenchVariant;

typedef struct RdWhyRun {
    const struct RdBenchVariant *v; /* NULL: the baseline */
    const char *name;
} RdWhyRun;

enum { RD_WHY_NOT_BACK = 0, RD_WHY_ONE_AT_A_TIME, RD_WHY_BACK_TO_BACK };

typedef struct RdWhyResult {
    int come; /* RD_WHY_* */
    int stopped;
    uint32_t pass, passes, draw, draws;
    char where[1536];
    char inputs[2048];
} RdWhyResult;

/* the steps over b's frame (its lists restored after: the baseline's
   commands); backToBack: start with the runs posted back to back (the
   live check's condition); the lines in out->where and out->inputs (empty:
   none), said by the caller; cb's poll alone is used; returns out->stopped
   (RD_BENCH_*) */
int rd_bench_why_steps(struct RdBenchFrame *b, const char *head, const RdWhyRun *a,
                       const RdWhyRun *bRun, bool backToBack, double capMs, const RdBenchRunCb *cb,
                       RdWhyResult *out);

#endif /* ICO_RD_BENCH_WHY_H */
