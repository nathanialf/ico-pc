/* rd_aa0_quads.h: the softening's SCENE into AA0 with the area box's
 * whole-weight 2 x 2 blocks fetched by one bilinear tap each
 * (port/render/rd_aa0_quads.c; port/shaders/sprite.hlsl sprite_a1x_quads,
 * sprite_a1x_ps alone; docs/port/RENDER_PERF_2.md, "The softening's
 * decimation by bilinear quads").
 *
 * Why.  gsb_antiAlias's first sprite (rd_post.c postAaDownsample) draws SCENE
 * into AA0 at scale 1; above 1x the GS's 2:1 bilinear is the area box
 * (DF_ABOVE1X): at the Pixel 4 XL's 3.75 x 3.214 texels a GS pixel an AA0
 * texel covers 7.5 x 6.43 of SCENE's texels, 8 or 9 taps across by 7 or 8
 * down: 62.8 loads an AA0 texel on average (the CPU model), 41 with the x
 * pairs (rd_aa0_pairs.h).  The rc31 bench priced the step at -5.7 ms a
 * picture (not drawn), -5.4 by one bilinear tap, +2.2 by loads instead of
 * pairs.
 *
 * What.  Inside the box every texel but those of the end rows and columns
 * has weight 32 on both axes.  Where two rows of weight 32 lie inside the
 * texture they are summed together: a 2 x 2 block of whole-weight texels by
 * one hardware bilinear tap at its centre corner (1020 times its value the
 * four's sum), an end column's two texels by one tap between the rows (510
 * times it their sum), and the two rows' sum rounded once,
 * (16 (R0 + R1) + Dx / 2) / Dx, where the box rounds each row,
 * R0' + R1'; a row alone keeps the x pairs.  About 28 fetches an AA0 texel
 * for 63 loads (41 by pairs) at the phone's steps (the CPU model).
 *
 * Exact?  No.  One rounding for two rows is within one sixteenth of a level
 * of two (so the column's sum moves by at most 32 units of 16 Dy's), and a
 * filter that rounds the four's mean to a level moves their sum by up to 2;
 * the CPU model (rd_aa0_quads_test: every phase at the phones' steps and a
 * sweep, images of random bytes and of single-texel stripes, the mean exact,
 * floored, ceiled and rounded) finds every channel within one level of the
 * box, about one texel in 400 apart with the exact mean and one in 4 with a
 * rounded one.  AA0 (408 x 256 at the phone's setting) is then blurred into
 * AA1, magnified and laid over SCENE at LERP FIX by the composites, so a
 * level of AA0 is at most a level of their source.  Gated: a start-up
 * self-test (rd__aa0_quads_selftest) draws a frame of its own (SCENE in
 * stripes a texel wide of odd and even values, the decimation into AA0 at
 * its real sizes) with the quads off (the box by loads: the pairs off too)
 * and on, AA0 read whole: on must have drawn the quads, off must not, every
 * channel within RD_A0Q_GATE_LEVELS.
 *
 * Where: the draw sprite_a1x_ps takes (rd_a1x_hw.c); a draw sprite_ps draws
 * reads the word for nothing (sprite_ps has no quads) and keeps the pairs
 * or the loads.  TEXFMT RGBA32 only (no TEXA per texel).
 *
 * Defaults: off everywhere.  On the Pixel 4 XL (Adreno 640) the rc bench
 * priced the quads 7.2 to 7.6 ms a picture slower than the pairs and loads
 * they replace (four play frames, the self-test passed), though they fetch
 * fewer texels (docs/port/RENDER_PERF_2.md, "What the phone measured").  A
 * release reads the device table's AA0_QUADS, which no row sets; a release
 * candidate (ICO_RC_TOOLS) runs the self-test where nothing turned it off,
 * so the bench's priced row can draw it the other way (rd_bench.c); off for
 * a start after a lost one (ICO_LOSS_ROW).  ICO_RD_AA0_QUADS=0|1|sabotage
 * (the tests' word, no config key) over all of them; sabotage gives the
 * self-test's on arm another SCENE colour on one stripe, so it must
 * refuse. */
#ifndef PORT_RENDER_RD_AA0_QUADS_H
#define PORT_RENDER_RD_AA0_QUADS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

/* a release candidate's build: the self-test run where the path is not
   asked, for the bench's priced row; the path itself off by default there
   too (it priced slower than the pairs on the Adreno 640) */
#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
#define RD_AA0_QUADS_BENCH 1
#else
#define RD_AA0_QUADS_BENCH 0
#endif

#define RD_A0Q_GATE_LEVELS 1u /* every channel of AA0 within this of the box's */
#define RD_A0Q_WORD 1u        /* sprite.hlsl A1X_QUADS: DrawCB.aux0[0] */

/* ICO_RD_AA0_QUADS: -1 unset, 0, 1, 2 sabotage */
int rd__aa0_quads_env(void);
bool rd__aa0_quads_asked(void);
/* asked and the self-test passed (or the bench's variant) */
bool rd__aa0_quads_on(void);
/* the bench (rd_bench.c): 0 off, 1 on (behind the self-test, which a
   release candidate runs where the path is not asked), -1 back */
void rd__aa0_quads_force(int v);
/* -1 not run, 0 failed, 1 passed; words its line's */
int rd__aa0_quads_test_state(const char **words);

/* rd_replay.c fillDrawCB, a draw given ICO_DF_ABOVE1X into target tc: true
   (counted) where the quads apply: on, tc AA0, TEXFMT RGBA32 */
bool rd__aa0_quads_due(const RdTargetRec *tc, uint32_t tfmt);
/* draws given the quads: the run's */
uint64_t rd__aa0_quads_drawn(void);

/* rd_fog_path.c rd_fog_selftest after the pairs', and the tool where
   ICO_RD_AA0_QUADS is set: true when passed or not run here (not asked,
   and not a release candidate's bench) */
bool rd__aa0_quads_selftest(void);

#ifdef __cplusplus
}
#endif

#endif
