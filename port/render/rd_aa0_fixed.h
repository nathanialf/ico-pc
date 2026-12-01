/* rd_aa0_fixed.h: the softening's SCENE into AA0 by the area box's taps
 * loaded at fixed offsets (port/render/rd_aa0_fixed.c; port/shaders/sprite.hlsl
 * sprite_a1x_fixed, sprite_a1x_ps alone; docs/port/RENDER_PERF_2.md, "The
 * softening's decimation at fixed taps").
 *
 * Why.  gsb_antiAlias's first sprite (rd_post.c postAaDownsample) draws SCENE
 * into AA0 at scale 1; above 1x the GS's 2:1 bilinear is the area box
 * (DF_ABOVE1X): at the Pixel 4 XL's 3.73 x 3.21 texels a GS pixel an AA0
 * texel covers 7.5 x 6.43 of SCENE's texels, 8 or 9 taps across by 7 or 8
 * down (its play: SCENE 3042 x 1440 at 3.75 x 3.214 into AA0 408 x 256,
 * steps 240 x 206; AA0's last rows read past SCENE's, clamped).  Its loops (sprite_above1x: per tap a weight computed through the
 * kernel's branches, a loop counter, the pairs' or quads' choice per tap,
 * then the load) put a branch and address arithmetic between every two
 * fetches.  The rc37 bench on that phone priced the step 14.5 to 15.7 ms a
 * picture with the quads on, and one bilinear tap in its place (one fetch,
 * no loop) took 13.7 to 15.4 of it away; the quads cut the fetches from
 * about 41 to 28 and cost 7.2 to 7.6 ms more than the pairs.  So the count
 * of fetches does not price this step there: what a fragment does between
 * them may.
 *
 * What.  The same box, every tap loaded and weighted as the loads form, but
 * over a window of a fixed size at immediate offsets from one base texel
 * (OpImageFetch with ConstOffset), the loops unrolled: no loop counter, no
 * branch and no address arithmetic between the loads.  The window by the
 * draw's steps (one per draw): steps up to 256 x 224 (32nds; the phone's
 * 240 x 206 in play) 9 x 8 taps, up to 384 x 224 (its 380 x 161 at the
 * title, 5.94 x 2.51, and a 16:10 frame's) 13 x 8; else the general
 * path.  A fragment whose
 * window leaves the texture (the last columns and rows of AA0) takes the
 * general path.  More loads than the loop (72 for 63 at the phone's play
 * steps: the window's taps past the box's count are loaded with weight 0).
 *
 * Exact.  gs_box_w is 0 outside the box's [lo, hi), so the window's extra
 * taps add 0; every other tap is the loads form's texel (inside the texture
 * the clamp and the repeat are both the identity; TEXFMT RGBA32, so TEXA
 * passes it), with its weight, the row's rounding R' = (16 R + Dx / 2) / Dx
 * and the column's (sum(wy R') + 8 Dy) / (16 Dy) in the same integers.
 * The same bytes as the box by loads (the CPU model rd_aa0_fixed_test; the
 * start-up self-test on the device).
 *
 * Gated: a start-up self-test (rd__aa0_fixed_selftest) draws a random source
 * at the phone's steps (240 x 206, its play's at 3.75x3.214; 239 x 180, its
 * 3.725x2.871; 380 x 161, its title's at 5.94x2.51),
 * three bands of states, through sprite_a1x_ps
 * three times: the box by loads, the fixed taps, and the fixed taps with
 * RD_A0F_MARK (each texel the fixed path drew one level up): the first two
 * the same bytes at every texel, the third apart at every texel but the
 * last column and row (the path ran there).  Sabotage
 * (ICO_RD_AA0_FIXED=sabotage): the second arm drawn with the mark, so it
 * must refuse.
 *
 * Where: the draw sprite_a1x_ps takes (rd_a1x_hw.c), into AA0, TEXFMT
 * RGBA32.  Before the quads and the pairs in the shader: a fragment the
 * fixed taps take does not reach them.
 *
 * Defaults: on in a release candidate (ICO_RC_TOOLS), held until the
 * self-test passes; a release reads the device table's AA0_FIXED, which no
 * row sets; off for a start after a lost one (ICO_LOSS_ROW).
 * ICO_RD_AA0_FIXED=0|1|sabotage (the tests' word, no config key) over all of
 * them.  The rc bench prices it the other way (rd_bench.c), exact. */
#ifndef PORT_RENDER_RD_AA0_FIXED_H
#define PORT_RENDER_RD_AA0_FIXED_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
#define RD_AA0_FIXED_RC_DEFAULT 1
#else
#define RD_AA0_FIXED_RC_DEFAULT 0
#endif

#define RD_A0F_WORD 2u /* sprite.hlsl A1X_FIXED: DrawCB.aux0[0] */
#define RD_A0F_MARK 4u /* sprite.hlsl A1X_FIXED_MARK: the self-test's third arm */

/* ICO_RD_AA0_FIXED: -1 unset, 0, 1, 2 sabotage */
int rd__aa0_fixed_env(void);
bool rd__aa0_fixed_asked(void);
/* asked and the self-test passed (or the bench's variant) */
bool rd__aa0_fixed_on(void);
/* the bench (rd_bench.c): 0 off, 1 on (behind the self-test), -1 back */
void rd__aa0_fixed_force(int v);
/* -1 not run, 0 failed or not run with a reason, 1 passed; words its line's */
int rd__aa0_fixed_test_state(const char **words);

/* rd_replay.c fillDrawCB, a draw given ICO_DF_ABOVE1X into target tc: true
   (counted) where the fixed taps apply: on, sprite_a1x_ps on, tc AA0, TEXFMT
   RGBA32 */
bool rd__aa0_fixed_due(const RdTargetRec *tc, uint32_t tfmt);
/* draws given the fixed taps: the run's */
uint64_t rd__aa0_fixed_drawn(void);

/* rd_lamps.c rd__lamps_selftest after sprite_a1x_ps's: true when passed or
   not asked here */
bool rd__aa0_fixed_selftest(void);

/* the 10 s line (rd_lamps.c): the draws since the last, said where any */
void rd__aa0_fixed_line(void);

#ifdef __cplusplus
}
#endif

#endif
