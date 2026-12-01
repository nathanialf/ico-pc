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
 * (OpImageFetch with ConstOffset), the rows written out: no loop, no
 * branch and no address arithmetic between the loads.  Each of the phone's
 * logged steps is an entry of its own (rd_a1x_form.c), the steps, the
 * window and the divisors constants: sprite_a1x_fixed_240x206_ps (play, 9 x
 * 8 taps), _239x180_ps (9 x 7), _380x161_ps (the title, 13 x 6).  Where
 * the box's first texel would put the window past the texture's edge the
 * window moves inside it and each texel weighs its clamped overlap with the
 * box (the first texel's cell reaching to minus infinity, the last's to plus
 * infinity: the taps both TEXA clamps, which the CPU requires, send to it),
 * so one body serves every fragment with no branch.  Other steps: the
 * loops' entries.
 *
 * Exact.  A texel's weight is 0 outside the box's [lo, hi), so the window's
 * extra taps add 0; every other texel is the loads form's, with the sum of
 * its taps' weights,
 * the row's rounding R' = (16 R + Dx / 2) / Dx and the column's
 * (sum(wy R') + 8 Dy) / (16 Dy) in the same integers: the same bytes as the
 * box by loads (the CPU model rd_aa0_fixed_test; the start-up self-test).
 *
 * Gated: the forms' start-up self-test (rd_a1x_form.c) draws each entry at
 * its steps against sprite_a1x_ps's loads byte for byte; the fixed taps are
 * on where all three passed.  Sabotage (ICO_RD_AA0_FIXED=sabotage) draws
 * each case through another case's entry, so it must refuse.
 *
 * Defaults: on in a release candidate (ICO_RC_TOOLS), held until the
 * self-test passes; a release reads the device table's AA0_FIXED, which no
 * row sets; off for a start after a lost one (ICO_LOSS_ROW).
 * ICO_RD_AA0_FIXED=0|1|sabotage (the tests' word, no config key) over all of
 * them.  The rc bench prices each form's entry (rd_bench.c). */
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

/* ICO_RD_AA0_FIXED: -1 unset, 0, 1, 2 sabotage */
int rd__aa0_fixed_env(void);
bool rd__aa0_fixed_asked(void);
/* asked and the self-test passed (or the bench's variant) */
bool rd__aa0_fixed_on(void);
/* the bench (rd_bench.c): 0 off, 1 on (behind the self-test), -1 back */
void rd__aa0_fixed_force(int v);
/* -1 not run, 0 failed or not run with a reason, 1 passed; words its line's */
int rd__aa0_fixed_test_state(const char **words);

/* rd_a1x_form.c rd__a1x_form_note, a draw bound to its entry: true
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
