/* rd_volume_pairs.h: the shadow volumes' side quads that cancel left out
 * (port/render/rd_volume_pairs.c; the pairs and why the exact form is
 * exact: rd_volume_pairs_plan.h; docs/port/RENDER_PERF_2.md, "The shadow
 * volumes' shared side quads", and docs/port/RENDER_PERF_4.md, "The shared
 * side quads made exact").
 *
 * Shadow.c extrudes one closed prism per caster triangle; two caster
 * triangles that share an edge give two prisms with the same side quad on
 * it, one in the increments and one in the decrements.  Where the two quads
 * are the same two primitives (every corner bit for bit, the same diagonal,
 * each triangle's corners in the same order) the GPU rasterizes the same
 * samples with the same depth for both, so the pair adds +1 and -1 at
 * exactly the same samples: left out, the stencil is the same byte for
 * byte (the exact form, RD_VP_EXACT).  Pairs cut along different diagonals
 * are drawn: their depths differ by a sliver, and where the stored depth
 * lies in it one passes and the other fails (measured: every differing
 * stencil sample of the earlier form lies in such a sliver).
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
 * VOLUME_PAIRS): three meshes of caster triangles sharing edges (a third
 * of them turned clockwise and extruded with the opposite sign, so some
 * shared quads are the same primitives), extruded, over SCENE with its
 * depth cleared: one in front of the cleared depth (every fragment passes),
 * one behind it (every one fails), one across it; replayed with every quad
 * drawn, with the exact pairs left out and with every shared pair left
 * out, the count read back at its GS size each time.  The exact pairs must
 * leave the count the same byte for byte in all three bands (and some must
 * have been left out); every shared pair, the earlier form, must leave it
 * the same in front and behind and within its sliver bound across, or that
 * form (the bench's row alone) stays off.
 *
 * Default: the exact form on in every build behind the self-test.  A
 * release candidate's blind test (rd_blind.h, rows pairsall and v124pic)
 * takes the form at a tick's first picture: arm A the exact form, arm B
 * every shared pair (within its bound, else drawn as arm A); its start runs
 * the self-test whatever the switch says.
 * ICO_RD_VOLUME_PAIRS=0|1|all|sabotage (the tests' and A/Bs' word, no
 * config key): 1 the exact form, all every shared pair (not exact),
 * sabotage leaves out only the increment of each exact pair in the
 * self-test, so it must refuse.  The rc bench's rows (rd_bench.c
 * RD_BENCH_S_VOLUME_PAIRS_ON, _OFF, _ALL) in the shadows family.
 *
 * The lines:
 *   shadow volumes' shared side quads: on (...; self-test passed: ...) | off (...)
 *   shadow volumes' shared side quads: first strip cut, frame F: P of Q side
 *     quads paired, T of N triangles left out (reported once)
 *   window: volume pairs: T of N volume triangles left out (P side-quad
 *     pairs in S of A strips, the exact pairs; shared quads drawn as not the
 *     same primitives: D cut along the other diagonal, O with a triangle's
 *     corners in another order)   (each 10 s, where any strip was seen) */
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
/* the every-pair form's self-test: 0 not run, 1 within its bound, 2
 * refused (the blind test's line, rd_blind.c) */
int rd__volume_pairs_test_all(void);
/* the self-test's frame into f (list 3: SCENE's depth cleared to the bands'
 * middle, the three meshes' volumes counted into SCENE): the tests'
 * synthetic shadow scenes (rd_blind_test) */
bool rd__volume_pairs_test_frame(RdFrame *f, uint32_t scene, uint32_t w, uint32_t h);

#ifdef __cplusplus
}
#endif

#endif
