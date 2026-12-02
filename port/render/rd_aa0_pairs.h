/* rd_aa0_pairs.h: the softening's SCENE into AA0 with the area box's x axis
 * fetched by bilinear pairs (port/render/rd_aa0_pairs.c; port/shaders/
 * sprite.hlsl sprite_above1x, common.hlsli DF_A1X_PAIRS; docs/port/
 * RENDER_PERF_2.md, "The softening's decimation by bilinear pairs").
 *
 * Why.  gsb_antiAlias's first sprite (rd_post.c postAaDownsample) draws
 * SCENE (W x 512 GS) into AA0 (W/2 x 256) at scale 1.  Above 1x the GS's
 * 2:1 bilinear becomes the area box (DF_ABOVE1X): at the Pixel 4 XL's
 * 3.75 x 3.214 texels a GS pixel an AA0 texel covers 7.5 x 6.43 of SCENE's
 * texels, 8 or 9 taps across by 7 or 8 down, 56 to 72 loads, each TEXA'd
 * and weighted in integers.  The rc bench priced the step at 10.0 ms a
 * picture there (not drawn), 9.6 ms by one bilinear tap instead.
 *
 * What.  Inside a row the box's taps but the two ends have weight 32 (a
 * whole texel), so two neighbours of weight 32 sum to 32 (a + b): one
 * hardware bilinear tap at their shared edge (the texel coordinate x + 1,
 * the row's centre) returns their mean, and 510 times it, rounded, is
 * a + b.  The row's sum R and its rounding R' = (16 R + Dx / 2) / Dx, then
 * the column's (sum(wy R') + 8 Dy) / (16 Dy), are as before.  Pairs are
 * taken along x alone: a 2 x 2 tap would add two rows before each row's
 * own rounding, which the GS-exact box does not.  At 7.5 texels a row
 * holds 3 pairs, so 8 or 9 fetches become 5 or 6: 35 to 48 a texel of 56 to 72.
 * TEXFMT RGBA32 only (no TEXA per texel); a pair inside the texture on a row
 * inside it (no addressing), the rest loaded as before.
 *
 * Exact?  Only where the filter returns the mean to better than half an
 * 8-bit level.  Vulkan leaves the filter's precision to the device (its
 * subTexelPrecisionBits, its arithmetic): a filter that rounds the mean to
 * 8 bits gives a + b - 1 or a + b + 1 for an odd sum.  Bound (the CPU
 * model, rd_aa0_pairs_test: every phase at the phones' steps, the mean
 * exact, floored, ceiled and rounded): exact with the exact mean, within
 * RD_A0P_GATE_LEVELS (1) of the box with a rounded one.  So it is gated:
 * a start-up self-test (rd__aa0_pairs_selftest) draws a frame of its own
 * (SCENE in stripes a texel wide of odd and even values, the decimation
 * into AA0 at its size) with pairs off and on and reads AA0 whole: on must
 * have drawn the pairs, off must not, every channel within the gate.
 *
 * Defaults: on in a release and a release candidate (the owner's ruling of
 * 2026-12-02), held until the self-test passes; the device table's
 * AA0_PAIRS asks for it too (no row sets it); off for a start after a lost
 * one (ICO_LOSS_ROW).
 * ICO_RD_AA0_PAIRS=0|1 (the tests' word, no config key) over all of them.
 * The rc bench prices it the other way (rd_bench.c). */
#ifndef PORT_RENDER_RD_AA0_PAIRS_H
#define PORT_RENDER_RD_AA0_PAIRS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

#define RD_AA0_PAIRS_DEFAULT 1 /* on in a release too (behind its start-up self-test) */

#define RD_A0P_GATE_LEVELS 1u /* every channel of AA0 within this of the box's */

/* ICO_RD_AA0_PAIRS: -1 unset, 0, 1 */
int rd__aa0_pairs_env(void);
bool rd__aa0_pairs_asked(void);
/* asked and the self-test passed (or the bench's variant) */
bool rd__aa0_pairs_on(void);
/* the bench (rd_bench.c): 0 off, 1 on (behind the self-test), -1 back */
void rd__aa0_pairs_force(int v);
/* -1 not run, 0 failed, 1 passed; words its line's */
int rd__aa0_pairs_test_state(const char **words);

/* rd_replay.c fillDrawCB, a draw given ICO_DF_ABOVE1X into target tc: true
   (counted) where the pairs apply: on, tc AA0, the texture TEXFMT RGBA32 */
bool rd__aa0_pairs_due(const RdTargetRec *tc, uint32_t tfmt);
/* draws given the pairs: the run's */
uint64_t rd__aa0_pairs_drawn(void);

/* rd_fog_path.c rd_fog_selftest, and the tool where ICO_RD_AA0_PAIRS is
   set: true when passed or not asked here */
bool rd__aa0_pairs_selftest(void);

#ifdef __cplusplus
}
#endif

#endif
