/* rd_volume_bounds.h: the shadow volumes' closed groups drawn under the depth
 * bounds test (port/render/rd_volume_bounds.c; the planner and why it is
 * exact: rd_volume_bounds_plan.h; docs/port/RENDER_PERF_2.md, "The shadow
 * volumes' depth bounds").
 *
 * Shadow.c's count draws one closed prism a caster triangle (8 triangles,
 * INCR_WRAP and DECR_WRAP by their facing, Z GEQUAL, no depth write).  A
 * closed prism's signed coverage sums to 0 at every sample, so where every
 * one of its fragments passes the depth test (the stored depth below its
 * least depth) or every one fails it (above its largest) it leaves the
 * stencil as it found it.  The depth bounds test (Vulkan's depthBounds
 * feature: a fragment is dropped where the STORED depth lies outside
 * [min, max], before the stencil op) drops exactly those pixels' fragments
 * when each closed group is drawn with its own depth range, widened so no
 * interpolated depth can leave it.  The count's stencil is the same, byte
 * for byte; what the GPU no longer does is the stencil writes and depth
 * tests of the dropped fragments (rd_volume_bounds_plan.h: the open prisms,
 * whose sum is not 0, are drawn as before).
 *
 * Where: Vulkan with depthBounds offered (the device's line "depth bounds:
 * offered (enabled)", vk_device.c), the volume strip in rd_shadow_tris's
 * form (each triangle tagged), Z GEQUAL or GREATER, a PSMZ32 depth buffer,
 * a depth target of 0.5 texels a GS pixel or more on both axes, a
 * single-sampled pass, and the start-up self-test passed.  Elsewhere the
 * volumes are drawn as before.
 *
 * The self-test (rd__volume_bounds_selftest, a start-up check: RD_CHECK_
 * VOLUME_BOUNDS): a frame of 52 prisms over SCENE (in front of its cleared
 * depth, behind it and across it, small and screen-wide, open ones among
 * them) replayed with the bounds off and on, the count read back at its GS
 * size each time: the same bytes, the on replay drew bounded groups and the
 * off replay none, and the count is not empty (the depth test acted).
 *
 * ICO_RD_VOLUME_BOUNDS=0|1|sabotage (the tests' switch, no config key): 0
 * off, 1 on whatever RD_VOLUME_BOUNDS_DEFAULT (still behind the device, the
 * gates and the self-test); sabotage: the self-test's bounded replay cuts
 * each group's upper bound to its least depth, unwidened, so it must refuse.
 * ICO_RD_VOLUME_BOUNDS_FAKE=1 (the tests' on a device without the feature,
 * lavapipe): the plan, its order and its draws by the volume keys with no
 * range set (nothing dropped, so the self-test checks the glue alone); its
 * sabotage leaves out the bounded groups' decrements instead.
 * The rc bench's row each way (rd_bench.c RD_BENCH_S_VOLUME_BOUNDS).
 *
 * The lines:
 *   shadow volumes' depth bounds: on (self-test passed: ...) | off (...)
 *   shadow volumes' depth bounds: first bounded strip, frame F: P prisms,
 *     C closed in G groups (reported once) */
#ifndef PORT_RENDER_RD_VOLUME_BOUNDS_H
#define PORT_RENDER_RD_VOLUME_BOUNDS_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_internal.h"
#include "rd_volume_bounds_plan.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 1: on wherever the device, the gates and the self-test allow; 0 (a
 * build's choice): by ICO_RD_VOLUME_BOUNDS=1 alone */
#ifndef RD_VOLUME_BOUNDS_DEFAULT
#define RD_VOLUME_BOUNDS_DEFAULT 1
#endif

/* ICO_RD_VOLUME_BOUNDS's words (env NULL: the variable): -1 unset, 0, 1,
 * 2 sabotage */
int rd__volume_bounds_env(const char *env);
bool rd__volume_bounds_wanted(void);
/* wanted, the device offers it and the self-test passed */
bool rd__volume_bounds_on(void);
/* the bench's force: 0 off, 1 on (still behind the device and the
 * self-test), -1 back to the default */
void rd__volume_bounds_force(int v);
/* 0 not run, 1 passed, 2 failed or not run where asked; its words */
int rd__volume_bounds_test_state(const char **words);
/* the start-up check: true when it passed or was not asked */
bool rd__volume_bounds_selftest(void);

/* the volume key's bounded twin: RD_STENCIL_INCR_DB for RD_STENCIL_INCR,
 * RD_STENCIL_DECR_DB for RD_STENCIL_DECR; any other key unchanged */
RdPipeKeyInt rd__volume_bounds_twin(const RdPipeKeyInt *k);
/* the start-up set: the bounded twins of the volume keys out[0..n) holds
 * with Z GEQUAL, where the device offers the test and it is wanted */
uint32_t rd__volume_bounds_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n);

/* rd_replay.c doShadowStripIn, rd_shadow_tris's form: count[0] and
 * count[1] the increment and decrement vertices, ring where they go.
 * Returns where the replay converts them: ring (drawn as before) or this
 * file's buffer, which rd__volume_bounds_out then writes into ring in the
 * plan's order */
IcoSpriteVertex *rd__volume_bounds_in(const RdStateBlock *st, const uint32_t count[2],
                                      IcoSpriteVertex *ring);
void rd__volume_bounds_out(void);
/* the planned strip drawn (the ring's vertex buffer bound at the strip's
 * offset, the volume keys by rd__shadow_volume_key); false: nothing
 * planned, the replay draws it as before */
bool rd__volume_bounds_draw(RhiCommandList cl, const RdStateBlock *st, RhiFormat colorFmt,
                            RdUniform frameBG, RdUniform g1, RhiBindGroup g2);

/* the run's counts: strips planned, of their prisms closed, groups drawn
 * bounded, triangles in them, triangles drawn without bounds */
void rd__volume_bounds_counts(uint64_t *strips, uint64_t *prisms, uint64_t *closed,
                              uint64_t *groups, uint64_t *boundedTris, uint64_t *openTris);

#ifdef __cplusplus
}
#endif

#endif
