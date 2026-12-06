/* rd_volume_pairs.h: the shadow volumes' side quads that cancel left out
 * (port/render/rd_volume_pairs.c; the pairs and how far they are exact:
 * rd_volume_pairs_plan.h; docs/port/RENDER_PERF_2.md, "The shadow volumes'
 * shared side quads").
 *
 * Shadow.c extrudes one closed prism per caster triangle; two caster
 * triangles that share an edge give two prisms with the same side quad on
 * it, one in the increments and one in the decrements.  The pair changes
 * no stencil sample where both quads pass the depth test or both fail it,
 * and on the lamps frames such pairs carry over half of the volumes'
 * rasterized samples.  Left out, the GPU rasterizes those samples no more.
 *
 * Not exact: the two quads can be cut along different diagonals and their
 * snapped corners are not coplanar, so their interpolated depths differ by
 * a sliver inside the quad; a sample whose stored depth lies in that sliver
 * passed one and failed the other, and the drawn count had it one step
 * off.  Left out, it does not.  The start-up self-test bounds how many.
 *
 * Where: any device, the volume strip in rd_shadow_tris's form (each
 * triangle tagged), Z GEQUAL or GREATER, a single-sampled pass, a depth
 * target of 0.5 texels a GS pixel or more on both axes, every corner of a
 * pair inside 8000 texels of the target's origin (rd_volume_bounds.c's
 * gates, the depth format aside), and the self-test passed.  A strip whose
 * pairs are left out is drawn as two lists (the depth bounds unit does not
 * plan it: some of its prisms lack faces).
 *
 * The self-test (rd__volume_pairs_selftest, a start-up check: RD_CHECK_
 * VOLUME_PAIRS): three meshes of caster triangles sharing edges, extruded,
 * over SCENE with its depth cleared: one in front of the cleared depth
 * (every fragment passes), one behind it (every one fails), one across it;
 * replayed with the pairs drawn and left out, the count read back at its GS
 * size each time.  In front and behind the count must be the same byte for
 * byte (the pairs' coverage cancels on this device); across, the texels
 * that differ must be no more than one a GS pixel of the paired quads'
 * crossing lines plus two each (the depth sliver, rd_volume_pairs_plan.h);
 * pairs must have been left out, and the count not empty.
 *
 * Default: on in a release candidate (ICO_RC_TOOLS) behind the self-test,
 * off in a release.  ICO_RD_VOLUME_PAIRS=0|1|sabotage (the tests' word, no
 * config key): sabotage leaves out only the increment of each pair in the
 * self-test, so it must refuse.  The rc bench's row each way
 * (rd_bench.c RD_BENCH_S_VOLUME_PAIRS).
 *
 * The lines:
 *   shadow volumes' shared side quads: on (...; self-test passed: ...) | off (...)
 *   shadow volumes' shared side quads: first strip cut, frame F: P of Q side
 *     quads paired, T of N triangles left out (reported once)
 *   window: volume pairs: T of N volume triangles left out (P side-quad pairs
 *     in S of A strips)   (each 10 s, where any strip was cut) */
#ifndef PORT_RENDER_RD_VOLUME_PAIRS_H
#define PORT_RENDER_RD_VOLUME_PAIRS_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_internal.h"
#include "rd_volume_pairs_plan.h"

#ifdef __cplusplus
extern "C" {
#endif

/* the exact form, on in every build behind its self-test */
#define RD_VOLUME_PAIRS_DEFAULT 1

/* ICO_RD_VOLUME_PAIRS's words (env NULL: the variable): -1 unset, 0, 1,
 * 2 sabotage */
int rd__volume_pairs_env(const char *env);
bool rd__volume_pairs_wanted(void);
/* the form in use: RD_VP_EXACT, or RD_VP_ALL (ICO_RD_VOLUME_PAIRS=all or
 * the bench's force 2) */
int rd__volume_pairs_mode(void);
/* wanted, a device, and the self-test passed */
bool rd__volume_pairs_on(void);
/* the bench's force: 0 off, 1 the exact form, 2 every shared pair (each
 * behind its self-test), -1 back */
void rd__volume_pairs_force(int v);
/* 0 not run, 1 passed, 2 failed; its words */
int rd__volume_pairs_test_state(const char **words);
/* the start-up check: true when it passed or was not asked */
bool rd__volume_pairs_selftest(void);
/* the self-test's replays are running (the depth bounds unit stays out) */
bool rd__volume_pairs_testing(void);

/* rd_volume_bounds.c rd__volume_bounds_in: whether this strip is to be cut
 * (on, or the self-test's arm, and the gates) */
bool rd__volume_pairs_want(const RdStateBlock *st);
/* the cut of the converted strip v (count[0] increment and count[1]
 * decrement vertices), in place; count updated.  Returns the triangles
 * left out (0: v as it was) */
uint32_t rd__volume_pairs_cut(IcoSpriteVertex *v, uint32_t count[2]);

/* the 10 s line (rd_lamps.c) */
void rd__volume_pairs_line(void);
/* the run's counts: strips seen, strips cut, triangles seen, left out,
 * pairs */
void rd__volume_pairs_counts(uint64_t *strips, uint64_t *cut, uint64_t *tris, uint64_t *dropped,
                             uint64_t *pairs);

#ifdef __cplusplus
}
#endif

#endif
