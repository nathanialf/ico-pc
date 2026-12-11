/* rd_volume_zfail.h: the shadow volumes counted where the depth test fails
 * (port/render/rd_volume_zfail.c; docs/port/RENDER_PERF_4.md "The shadow
 * volumes counted on depth fail").
 *
 * Today's count is the depth-pass form (rd_shadow.c): a face of sign s
 * (+1 INCR_WRAP, -1 DECR_WRAP) adds s at a sample where its depth test
 * passes, so the stencil there gains P = sum of s over the faces that pass.
 * The depth-fail form draws the same triangles with the op on depth fail
 * and the sign swapped: it adds F = -(sum of s over the faces that fail).
 * With S the sum of s over every face covering the sample, P - F = S, so
 * the two forms give the same stencil (mod 64 under the write mask, the
 * ops commuting) exactly where S = 0 at every sample.
 *
 * S = 0 holds for a set of triangles that rd_volume_bounds_plan.h calls
 * closed: every prism of the strip has its eight triangles, every corner
 * inside the 8000-texel limit (no clipping at the viewport; corners at
 * w = 1 with a depth in 0..1: no near or far clipping), every triangle wide
 * enough that the GPU's snap cannot flip its facing, and the signed chain
 * of edges zero.  That is the depth bounds unit's own premise (a closed
 * group leaves the stencil as it found it where all its fragments pass or
 * all fail); here it is used for every sample.  The exact pairs' cut
 * (rd_volume_pairs_plan.h) leaves out pairs of the same two primitives
 * with opposite signs, which cover the same samples with the same depth,
 * so S is unchanged by it in either form.  The depth bounds test drops a
 * sample only where its stored depth lies outside the group's range, where
 * every face passes (both forms add 0) or every face fails (F = -S = 0).
 *
 * The unit is the strip: it is drawn on depth fail only when EVERY prism
 * of it is closed (a strip with an open prism, or whose tags are not
 * Shadow.c's, is drawn on depth pass, whole).  A finer unit (the closed
 * prisms of a strip on depth fail, its open ones on depth pass) holds only
 * where no pair was cut: a cut pair joins two prisms, each short of a
 * quad, so the two must be drawn in one form (the test's mixed case).  Gates of
 * the depth bounds unit's stripFits: Z GEQUAL or GREATER, a PSMZ32 depth
 * buffer, a single-sampled pass, a depth target of 0.5 texels a GS pixel or
 * more on both axes.  Nothing else reads the volumes' own work: the count's
 * readers (the seven draws, the one draw's stencil read, DATE's bit 6 and
 * the tiles' bit 7, which the mask 0x3F never touches) read the stencil.
 *
 * Which strips (the mode):
 *   ALL   every proven strip;
 *   AUTO  the proven strips whose last measured failing samples are fewer
 *         than RD_VZF_AUTO_RATIO times their passing ones: per strip (by
 *         its place in the replay) an occlusion query of the passing
 *         samples, read when the frame slot comes round again, and the
 *         samples it rasterises from the CPU's area of its triangles
 *         inside the target; Vulkan with precise sample counts alone
 *         (rhi.h: Direct3D and OpenGL have no queries in the RHI, and
 *         OpenGL ES has no sample count at all); elsewhere AUTO draws no
 *         strip on depth fail (said once).  A strip seen first is drawn on
 *         depth pass.  The depth bounds test's dropped samples count as
 *         failing in the estimate (it reads the rasterised area).
 * A stencil written on depth fail turns the Adreno's low-resolution depth
 * test off for that draw, so the failing samples the depth-pass form had
 * nearly free become work: the rc bench's rows price both modes.
 *
 * The start-up self-test (rd__volume_zfail_selftest, RD_CHECK_VOLUME_ZFAIL):
 * a frame over SCENE with its depth cleared: one strip of closed prisms on
 * a shared-edge mesh (some side quads the same two primitives, so the
 * exact pairs' cut takes part where it is on) in three bands, in front of
 * the depth, across it and behind it, and one strip of single prisms with
 * one sign flipped (open: it must stay on depth pass); replayed with the
 * unit off and on, the count read back at its GS size each time: the same
 * bytes, the closed strip drawn on depth fail and the open one not, the
 * count not empty.  Any difference keeps the unit off for the run.
 *
 * Defaults: off (RD_VOLUME_ZFAIL_DEFAULT 0) until the rc bench prices it.
 * ICO_RD_VOLUME_ZFAIL=0|1|auto|sabotage|count (the tests', the A/Bs' and
 * the replay tool's word, no config key): 1 ALL, auto AUTO; sabotage: the
 * self-test's on arm draws each list by the other list's depth-fail key,
 * so it must refuse; count: every strip on depth pass, each measured on
 * Vulkan with an exact rasterised count (the strip drawn again without the
 * depth test or a stencil write, inside a query of its own) and a line a
 * strip (rd_replay_tool, without --occlusion or --layers, whose own
 * queries it stays out of).  A release candidate runs the self-test where
 * the switch does not ask, so the bench's rows (rd_try_rows.h
 * RD_TR_V124_VOL_ZFAIL, _ZFAIL_AUTO) can draw it.
 *
 * The lines:
 *   shadow volumes on depth fail: off (...) | on: every proven strip | on:
 *     the strips the count favours (...; self-test passed: ...)
 *   shadow volumes on depth fail: first strip, frame F: P prisms, all
 *     closed, T triangles (reported once)
 *   window: volumes on depth fail: D of S strips on depth fail (A proven,
 *     the rest not closed or not Shadow.c's); measured M (W written on
 *     depth pass, X on depth fail by the estimate)   (each 10 s, where a
 *     strip was seen)
 *   shadow volumes on depth fail: measured strip K of a replay: P passing,
 *     R rasterised (by ...), F failing; drawn on depth pass|fail; N
 *     prisms, every one closed|some open|not Shadow.c's   (count alone) */
#ifndef PORT_RENDER_RD_VOLUME_ZFAIL_H
#define PORT_RENDER_RD_VOLUME_ZFAIL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"
#include "shader_consts.h" /* IcoSpriteVertex */

#ifdef __cplusplus
extern "C" {
#endif

/* 0: off until ICO_RD_VOLUME_ZFAIL or the bench asks (not priced yet) */
#ifndef RD_VOLUME_ZFAIL_DEFAULT
#define RD_VOLUME_ZFAIL_DEFAULT 0
#endif

/* a release candidate's build: the self-test run where the switch does not
   ask, for the bench's rows */
#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
#define RD_VZF_BENCH 1
#else
#define RD_VZF_BENCH 0
#endif

#define RD_VZF_STRIPS 64u     /* strips a replay chosen by their place (AUTO), measured at most */
#define RD_VZF_Q0 512u        /* the first occlusion query (past the skin check's 464) */
#define RD_VZF_AUTO_RATIO 1.0 /* AUTO: depth fail where failing < this x passing */

/* the modes */
enum { RD_VZF_OFF = 0, RD_VZF_ALL = 1, RD_VZF_AUTO = 2 };

/* ICO_RD_VOLUME_ZFAIL's words (env NULL: the variable): -1 unset, 0, 1,
 * 2 auto, 3 sabotage, 4 count */
int rd__volume_zfail_env(const char *env);
/* the mode in force: the bench's row, else the switch, else the default
 * (sabotage asks ALL) */
int rd__volume_zfail_mode(void);
/* 0 not run, 1 passed, 2 failed; its words */
int rd__volume_zfail_test_state(const char **words);
/* the start-up check: true when it passed or was not asked */
bool rd__volume_zfail_selftest(void);

/* rd_volume_bounds.c rd__volume_bounds_in, every tagged strip: its place
 * in the replay (AUTO's table), the decision forgotten, the slot's last
 * measurement read at a replay's first strip */
void rd__volume_zfail_strip_begin(void);
/* whether the strip is worth its closure plan (a mode asks and the
 * self-test passed, or its arm runs; the caller holds the gates) */
bool rd__volume_zfail_want(void);
/* the strip's decision, from rd__volume_bounds_out once its vertices are
 * converted: closed (every prism of it closed, rd_vb_plan), v the n
 * vertices drawn (after the pairs' cut), the depth target tc (the CPU's
 * area) */
void rd__volume_zfail_strip(bool closed, uint32_t prisms, const IcoSpriteVertex *v, uint32_t n,
                            const RdTargetRec *tc);
/* the volume key turned to its depth-fail twin where this strip is drawn on
 * depth fail */
RdPipeKeyInt rd__volume_zfail_turn(const RdPipeKeyInt *k);
/* rd__shadow_volume_key turned (the strip's draws here and in
 * rd_volume_bounds.c) */
RdPipeKeyInt rd__volume_zfail_key(const RdStateBlock *st, RhiFormat colorFmt, int decr);
/* rd_pipeline.c shadowStencil: a depth-fail mode's state into ds and f
 * (ds NULL: whether mode is one, the key's family) */
bool rd__volume_zfail_stencil(uint8_t mode, RhiDepthStencilState *ds, RhiStencilFace *f);
/* rd_volume_bounds.c rd__volume_bounds_twin: INCR_ZF -> INCR_ZF_DB,
 * DECR_ZF -> DECR_ZF_DB (0: not a depth-fail mode) */
uint8_t rd__volume_zfail_bounded(uint8_t stencil);
/* the start-up set (rd_volume_bounds.c rd__volume_bounds_keys): the
 * depth-fail twins of the volume keys out[0..n) holds, where a mode asks */
uint32_t rd__volume_zfail_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n);

/* rd_replay.c doShadowStripIn: the strip's two lists (count[0]
 * increments, count[1] decrements, from the vertex buffer bound), or the
 * depth bounds' groups (rd__volume_bounds_draw, tris: Shadow.c's form),
 * inside the measurement's queries (the exact rasterised count drawn after
 * them under the word count); the decision forgotten after */
void rd__volume_strip_draw(RhiCommandList cl, const RdStateBlock *st, RhiFormat colorFmt,
                           RdUniform frameBG, RdUniform g1, RhiBindGroup g2, bool tris,
                           const uint32_t count[2]);

/* the 10 s line (rd_lamps.c) */
void rd__volume_zfail_line(void);

#ifdef __cplusplus
}
#endif

#endif
