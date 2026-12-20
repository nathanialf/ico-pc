/*
 * port/render/rd_nodual_bench.h
 *
 * The rc bench's rows without dual-source blending (docs/port/RENDER_PERF_2.md
 * "The scene without dual-source blending on the bench").
 *
 * Why.  Every device should draw the same lean form, and the common form
 * must not depend on dual-source blending.  A device with the feature (the
 * Adreno 640 of the Pixel 4 XL, the PowerVR of the Pixel 10 Pro Fold) draws
 * the scene's blended draws and the shadow composites in one pass through
 * it; a device without it (the Mali-G52) draws them in two passes
 * (rd_pipeline.c rd__expand_no_dual) and has three ways of its own to draw
 * fewer of them (the one-pass blend, rd_onepass.h; the composites' alpha
 * passes not drawn, rd_alpha_drop.h; the fast pixel build, rd_fastps.h),
 * none ever timed on any GPU but the reporter's.  These rows draw the bench's
 * kept frame in the two-pass form on a device that has the feature, timed on
 * the same frame as the dual-source baseline and held to its picture.
 *
 * The forms (each an exact candidate of rd_bench.c: the picture check must
 * find the baseline's bytes; a difference on a real GPU is the finding):
 *   PLAIN    the two-pass blend alone: every pair in two passes, every
 *            composite's alpha pass drawn, every VU pass through vu_ps_nodual
 *   ONEPASS  PLAIN with the one-pass blend on (its plain class, and the
 *            shadow composites in one pass, rd_onepass_comp.h)
 *   ADROP    PLAIN with the composites' alpha passes not drawn where proven
 *   FASTPS   PLAIN with the fast pixel build on
 *   ALL      the three together: the form the Mali draws where its checks
 *            pass (the discard-free twins aside, below)
 *   NARROW   ONEPASS without the screen draws' and the fog's pairs
 *            (rd_onepass_screen.h): its row against ONEPASS's prices them
 *   NOLEAN   ALL with list 0's two-pass passes on vu_np_ps_nodual, not the
 *            lean entries' two-pass role builds (rd_vu_lean.h "The two-pass
 *            roles"); offered where those are made and tested here (a
 *            release candidate's self-test arm under the two-pass blend)
 *   NOAPART  ALL with code 36's cuts and kicks drawn apart kept two-pass
 *            (rd_onepass.h rd_op_admit)
 *   LEANOLD  ALL with a screen pair a lean entry's form matches kept
 *            two-pass, the rule before (rd_onepass_screen.h
 *            rd__ops_bench_lean_old)
 * Each of the last three against ALL is that form's worth; each removes
 * only its own form (the rest of ALL as it is).
 * So each of the three is priced on and off under the two-pass blend: its
 * row against PLAIN's, and the whole form against the baseline.
 *
 * What a row sets (rd__ndb_force, with the render and submit threads idle,
 * as every bench switch): g_rd.noDual on (the planner splits every lerp and
 * Cd*FIX + Cs pass, rd_cmd_skip's memo keys on it, every key turns to its
 * *_nodual entry), rd_nodiscard.h's applicability for the rows' builds on a
 * device with the feature (rd__nd_bench_nodual), the three ways each on or
 * off, and once a run the modules the units' inits and self-tests leave
 * out on such a device, each where its dual-source build was made:
 * sprite_reduce_ps_nodual (the reduction's and the softening's own entry,
 * rd_reduce_hw.c and rd_soft_hw.c), sprite_flat_ps_nodual (rd_flat_hw.c)
 * and the _nodual builds of rd_a1x_form.c's table (sprite_a1x_ps, its
 * forms and fixed taps, aa0 rows' columns: rd__a1x_form_bench_nodual;
 * without them the rows drew the softening's AA0 in one pass where a device
 * without the feature draws aa0 rows' two, fx-cards-189 in
 * rd_nodual_bench_ab).  Every other *_nodual module is made at every start
 * (rd_gpu_init.c rd__gpu_init, rd_fog_one.c), and the composites' own entry keeps
 * sprite_ps_nodual on every class but the Mali's, as a device of the
 * class without the feature would.  The pipelines are made by the bench's
 * untimed replay of each variant and its warm-ups (the one-pass blend's and
 * its composites' in the draw, the fast build's at the next replay's start),
 * never in a timed replay.  Back (NONE): g_rd.noDual and every way as the
 * rows found them.
 *
 * What is not as on a device without the feature: the three ways are on
 * without their start-up checks (forced, as the tests' ICO_RD_ONEPASS=plain
 * and ICO_RD_VU_FASTPS=1), so the picture check is their check, on the
 * frame; the two-pass builds made for the rows (above) are drawn under the
 * self-tests their dual-source builds passed; the discard-free twins stay as the run has them
 * (off on such a device: their clipper check is a measurement of the device's
 * clipper that only their start-up check makes); the native draw's pairs
 * go to one pass with the one-pass blend's rows without the native draw's
 * own check's arm (as under ICO_RD_ONEPASS=plain).
 * No mark, no probation, no in-play judge: play never draws these forms on
 * this device.
 *
 * Offered on a Vulkan device whose features have dual-source blending, with
 * the fixed-function blend and the two-pass blend not already in force, and
 * never on a start after a lost one (the loss ladder, ICO_LOSS_ROW: said
 * once in the log); each way's row only where that way may run in this start
 * (rd__op_bench_can, rd__fps_bench_can, ICO_RD_ALPHA_DROP not 0).
 * Under the tests' ICO_RD_BENCH_NODUAL_ONLY=1 the candidates are the
 * baseline and these rows alone (rd_nodual_bench_ab).
 *
 * The counts (rd_nodual_count.h): while a row is in force the one-pass
 * blend counts the pairs it sees even where the row has it off
 * (rd__op_bench_count), and when the row ends its counts a replay are said
 * once a row and frame, again where they change:
 *   rd: bench rows without dual-source blending: <row>: R replays, a
 *     replay: D draws (two-pass entries: colour passes C, alpha passes A,
 *     one-pass carries O, single passes S; other modules X); pairs: VU ...,
 *     shadow composites ..., screen draws ..., the fog ...; composites'
 *     alpha passes not drawn ...; modules: ...
 *
 * rc builds and rd_replay_tool alone: rd_bench.c is its only caller.
 */
#ifndef ICO_RD_NODUAL_BENCH_H
#define ICO_RD_NODUAL_BENCH_H

#include <stdbool.h>

#include "rd_bench.h"

enum {
    RD_NDB_NONE = 0,
    RD_NDB_PLAIN,
    RD_NDB_ONEPASS,
    RD_NDB_ADROP,
    RD_NDB_FASTPS,
    RD_NDB_ALL,
    RD_NDB_NARROW,
    RD_NDB_NOLEAN,
    RD_NDB_NOAPART,
    RD_NDB_LEANOLD,
    RD_NDB_COUNT
};

/* the form of a bench switch (RD_BENCH_S_NO_DUAL..RD_BENCH_S_NO_DUAL_LEANOLD),
   RD_NDB_NONE for any other */
int rd__ndb_form_of(int sw);
/* the form in force, RD_NDB_NONE none */
int rd__ndb_form(void);
/* the form set (the rows' state taken at the first), or NONE: every state
   as the rows found it */
void rd__ndb_force(int form);
/* the rows this frame's device can run appended to out (exact candidates,
   the switches RD_BENCH_S_NO_DUAL..), the count */
int rd__ndb_candidates(RdBenchVariant *out, int max, int n);
/* the tests' ICO_RD_BENCH_NODUAL_ONLY=1: out[0..n) kept to the baseline
   (out[0]) and these rows; the count */
int rd__ndb_only(RdBenchVariant *out, int n);

#endif /* ICO_RD_NODUAL_BENCH_H */
