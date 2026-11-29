/* rd_plain_rule.h: the plain path's CPU mirror of the region rule for a
 * triangle with a corner outside the region (docs/port/PIPELINES.md, "The
 * plain path"; docs/port/VU1_PROGRAMS.md, "The region rule"), statement for
 * statement after vu_common.hlsli in the shader's order, every product and
 * sum on its own, IEEE division (built with -ffp-contract=off, as
 * rd_plain_eval.c):
 *   - the clip-space positions the rule cuts (gs_px_to_ndc as vu_ndc,
 *     gs_z_to_depth as gs_depth, vu_vtx_position, vu_homogeneous_position,
 *     vu_cut_position);
 *   - the picture and the frame in clip space (vu_picture_half,
 *     vu_picture_ndc, vu_frame_ndc, vu_frame_wider);
 *   - the cut (vu_cut_z: the triangle to 0 <= z <= w; vu_cut_rows: to the
 *     rows, its x extent met with the columns), Sutherland-Hodgman with the
 *     shader's caps on the corners a plane keeps;
 *   - vu_region_rule_cut (the extended modules' card condition: the pre-pass
 *     stages are never the plain variant), vu_front_facing, vu_drop_fate;
 *   - the tick cameras (vu_tick_vertex, vu_tick_shown) and slot C's lane
 *     (vu_tri.hlsl vu_tri_tick_pre_vs);
 *   - the final verdict from the triangle's words (vu_tri.hlsl
 *     vu_tri_verdict).
 * Three operations are the driver's in the shader and C's here: lerp
 * (a + t (b - a): the form Mesa's NIR lowers flrp to without a fused
 * multiply-add), min and max (fminf, fmaxf: the value that is not NaN).
 * Pure C: no renderer state (rd_plain_eval_test t9; the GPU's slots against
 * it: rd_plain_ab.c). */
#ifndef PORT_RENDER_RD_PLAIN_RULE_H
#define PORT_RENDER_RD_PLAIN_RULE_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_plain_eval.h"

#ifdef __cplusplus
extern "C" {
#endif

/* vu_common.hlsli VU_RULE_* */
enum {
    RD_PLAIN_RULE_IS_EXACT = 0,
    RD_PLAIN_RULE_IS_CLIP = 1,
    RD_PLAIN_RULE_IS_DROP = 2,
    RD_PLAIN_RULE_IS_STRIP = 3,
    RD_PLAIN_RULE_IS_BESIDE = 4
};

/* gs_math.hlsli gs_z_to_depth (gs_depth: scale FrameCB z[0]) */
float rd_plain_gs_depth(uint32_t z, float scale);
/* common.hlsli gs_px_to_ndc (vu_ndc) */
void rd_plain_ndc(const IcoFrameCB *fr, const float px[2], float out[2]);
/* vu_vtx_position, vu_homogeneous_position, vu_cut_position */
void rd_plain_vtx_position(const IcoFrameCB *fr, const RdPlainVtx *v, float out[4]);
void rd_plain_homogeneous_position(const IcoFrameCB *fr, const float h[4], float out[4]);
void rd_plain_cut_position(const IcoFrameCB *fr, const RdPlainVtx *v, float out[4]);

/* vu_picture_ndc, vu_frame_ndc: x left, y right, z top, w bottom */
void rd_plain_picture_ndc(const IcoFrameCB *fr, float out[4]);
void rd_plain_frame_ndc(const IcoFrameCB *fr, float out[4]);
/* vu_frame_wider: 1 or 0 */
uint32_t rd_plain_frame_wider(const IcoFrameCB *fr);

/* VuCutZ: the polygon after the z planes, n corners (x, y, w) */
typedef struct RdPlainCutZ {
    float x[5], y[5], w[5];
    uint32_t n;
} RdPlainCutZ;

/* vu_cut_z of the clip-space corners a, b, c */
void rd_plain_cut_z(const float a[4], const float b[4], const float c[4], RdPlainCutZ *z);
/* vu_cut_rows: whether the polygon reaches the rectangle e */
bool rd_plain_cut_rows(const RdPlainCutZ *z, const float e[4]);

/* vu_region_rule_cut (VU_RULE_CLIP, _STRIP or _DROP) */
uint32_t rd_plain_region_rule_cut(const IcoVuCB *cb, const RdPlainVtx *a, const RdPlainVtx *b,
                                  const RdPlainVtx *c, const RdPlainCutZ *z, const float pic[4]);

/* vu_front_facing: 1 the triangle shows its front to the eye */
uint32_t rd_plain_front_facing(const IcoVuCB *cb, const RdPlainVtx *a, const RdPlainVtx *b,
                               const RdPlainVtx *c, uint32_t marks);
/* vu_drop_fate: 2 drawn by the camera rule, 1 beside the picture, 0 dropped */
uint32_t rd_plain_drop_fate(const IcoVuCB *cb, const IcoFrameCB *fr, uint32_t front);

/* vu_tick_vertex: v through tick k's camera (cb->ticks), the region test
   with cb->lo, cb->hi */
void rd_plain_tick_vertex(const IcoVuCB *cb, const RdPlainVtx *v, uint32_t k, RdPlainVtx *o);
/* vu_tick_shown: 0 not shown at tick k, 1 through the card test, 2 drawn */
uint32_t rd_plain_tick_shown(const IcoVuCB *cb, const IcoFrameCB *fr, const RdPlainVtx *a,
                             const RdPlainVtx *b, const RdPlainVtx *c, uint32_t k,
                             const float pic[4], const float frame[4]);
/* vu_tri_tick_pre_vs: slot C's lane for tick k (its condition, then
   vu_tick_shown; else 0) */
uint32_t rd_plain_tick_lane(const IcoVuCB *cb, const IcoFrameCB *fr, const RdPlainVtx *a,
                            const RdPlainVtx *b, const RdPlainVtx *c, uint32_t k);

/* vu_tri_verdict: the position code (0 culled, 1 the corner's position, 2
   its cut position; clip mode none 1) from slot A's flags f and slot C's
   lanes s (read only under ICO_VU_TICKS where the rule is a drop), drawZ
   the draw's flags (vu_draw.z); exact, beside, culled as the shader's */
uint32_t rd_plain_verdict(const IcoVuCB *cb, uint32_t f, const uint32_t s[2], uint32_t drawZ,
                          uint32_t *exact, uint32_t *beside, uint32_t *culled);

#ifdef __cplusplus
}
#endif

#endif /* PORT_RENDER_RD_PLAIN_RULE_H */
