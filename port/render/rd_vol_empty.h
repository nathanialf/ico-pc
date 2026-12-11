/* rd_vol_empty.h: the shadow prisms that hold no scene point left out, a
 * release candidate's pricing unit, exact on a picture measured before
 * (port/render/rd_vol_empty.c; docs/port/RENDER_PERF_4.md "The shadow
 * prisms that hold no scene point").
 *
 * Each shadow volume strip is one prism per caster triangle (Shadow.c), and
 * the count is the sum of the prisms' counts.  A closed prism whose faces,
 * at every texel they may cover, all lie in front of the scene's depth or
 * all behind it adds 0 at every sample (rd_vol_empty_plan.h): left out, the
 * count is the same byte for byte.  On the lamps frames most prisms are such
 * (the volumes end in the air, or pass over the floor without reaching it);
 * the CPU cannot know which without the depth the volumes test against,
 * which exists only on the GPU after lists 0 to 2.  So the unit measures:
 *
 *   - a strip seen in an earlier replay (its signature, rd_ve_sig: every
 *     vertex byte the same) is recorded when it is drawn again, at most
 *     RD_VE_STRIPS a replay, and when the pass that held the volumes ends
 *     (rd_replay.c endPass's last step, rd_no_volume.c rd__no_volume_flush)
 *     the volumes' depth is copied into a readback buffer (a pass whose
 *     draws test a depth stores it: rd_store_plan.c);
 *   - when the frame slot comes round again, the CPU marks each recorded
 *     strip's prisms that hold no scene point (rd_ve_measure) and keeps the
 *     mask by the strip's signature (RD_VE_CACHE strips);
 *   - a strip whose signature has a mask is drawn without its marked
 *     prisms (rd_ve_drop, before the exact pairs' cut, which then pairs what
 *     is left; rd_volume_bounds.c rd__volume_bounds_out).
 * A strip is the same only where every vertex is: the bench's kept frames
 * (each replayed many times) and a still picture.  A moving picture's
 * strips are never seen twice and are drawn whole, so in play the unit does
 * almost nothing; it is the bench's measure of what such prisms cost (the
 * phone prices what an exact choice of prisms would save before any is
 * built: no CPU bound proves a prism empty, RENDER_PERF_4).
 *
 * Exact where the device draws the prism's faces where the CPU says it may
 * (RD_VE_GROW texels of slack for the corners' snap and placement) and the
 * depth read back is the depth the volumes tested.  The start-up self-test
 * (rd__vol_empty_selftest, RD_CHECK_VOL_EMPTY) replays a frame over SCENE
 * with its depth cleared: single closed prisms in front of the depth, across
 * it and behind it, with the unit off and on (measured in one replay, the
 * masks applied in the next), the count read back each time: the same bytes,
 * the prisms in front and behind left out and those across kept.  The
 * sabotage arm marks every closed prism without reading the depth, so the
 * prisms across go too: it must fail.  A failed test keeps the unit off.
 *
 * Off by default everywhere (RD_VOL_EMPTY_DEFAULT 0).  ICO_RD_VOL_EMPTY=0|1|
 * sabotage (the tests', the replay tool's and a release candidate's word in
 * play; no config key); the rc bench's row (rd_try_rows.h
 * RD_TR_V124_VOL_EMPTY, or ICO_RD_TRY_ROW).  A release candidate runs the
 * self-test where the switch does not ask, so the bench's row can draw it.
 *
 * The lines:
 *   shadow prisms that hold no scene point: off (...) | on (...; self-test
 *     passed: ...) | off until its self-test passes (...)
 *   shadow prisms that hold no scene point: first measure, frame F: S strips,
 *     P prisms, C closed, E hold no scene point, T texels visited in M ms
 *     (reported once)
 *   window: prisms that hold no scene point: D of S strips drawn without
 *     some prisms (E prisms, T triangles left out); M strips measured
 *     (each 10 s, where it is on and a strip was seen) */
#ifndef PORT_RENDER_RD_VOL_EMPTY_H
#define PORT_RENDER_RD_VOL_EMPTY_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_internal.h"
#include "shader_consts.h" /* IcoSpriteVertex */

#ifdef __cplusplus
extern "C" {
#endif

/* 0: off until ICO_RD_VOL_EMPTY or the bench asks (a pricing unit) */
#ifndef RD_VOL_EMPTY_DEFAULT
#define RD_VOL_EMPTY_DEFAULT 0
#endif

#define RD_VE_STRIPS 32u /* strips a replay recorded for one measurement at most */
#define RD_VE_CACHE 64u  /* strips' masks kept, by signature (the oldest replaced) */
#define RD_VE_SEEN 256u  /* signatures remembered as seen */

/* ICO_RD_VOL_EMPTY's words (env NULL: the variable): -1 unset, 0, 1,
 * 2 sabotage */
int rd__vol_empty_env(const char *env);
/* asked: the bench's row, else the switch (sabotage asks), else the default */
bool rd__vol_empty_asked(void);
/* 0 not run, 1 passed, 2 failed; its words */
int rd__vol_empty_test_state(const char **words);
/* the start-up check: true when it passed or was not asked */
bool rd__vol_empty_selftest(void);

/* rd_volume_bounds.c rd__volume_bounds_in, a strip of Shadow.c's form
 * (count[0] + count[1] vertices): whether the unit takes it (asked, its
 * self-test passed or running, the depth's gates: Z GEQUAL or GREATER, a
 * 32-bit Z, one sample) */
bool rd__vol_empty_want(const RdStateBlock *st, const uint32_t count[2]);
/* rd__volume_bounds_out, before the closure plan and the pairs' cut: v
 * the strip as converted; its prisms marked by an earlier measure taken
 * out (count updated), or the strip recorded for this replay's measure.
 * True when any prism was taken out */
bool rd__vol_empty_strip(IcoSpriteVertex *v, uint32_t count[2]);
/* rd_no_volume.c rd__no_volume_flush, the last step of every endPass (no
 * pass open): the first after this replay's recorded strips (the pass that
 * held them has ended) copies their depth for the measure */
void rd__vol_empty_pass_ended(void);

/* the 10 s line (rd_lamps.c) */
void rd__vol_empty_line(void);

#ifdef __cplusplus
}
#endif

#endif
