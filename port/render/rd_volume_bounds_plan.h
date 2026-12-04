/* rd_volume_bounds_plan.h: the shadow volumes' closed groups and their
 * depth ranges, pure (port/render/rd_volume_bounds_plan.c; what the device
 * does with them: rd_volume_bounds.h).
 *
 * The input is one RD_SHADOW_TRIS strip as the replay puts it in the ring
 * (rd_replay.c doShadowStripIn): nInc increment triangles, then nDec
 * decrement triangles, three IcoSpriteVertex each, every vertex carrying in
 * rgba the place its triangle had in Shadow.c's call (rd_shadow.c
 * rd_shadow_tris, rd_internal.h rd__shadow_tag: 1-based; triangles 8 p + 1
 * .. 8 p + 8 are caster triangle p's prism, emitVolumeStrip's eight).
 *
 * A prism is CLOSED here when
 *   - its eight triangles are all present (tags 1 .. n, n = 8 k, each once);
 *   - every corner lies inside the caller's limit (rd_volume_bounds.c: 8000
 *     texels of the target's origin, inside Vulkan's least viewport bounds
 *     range of +-8192, where the GPU rasterizes a triangle from its corners
 *     without cutting it at the viewport's edge, so two triangles sharing
 *     an edge share it exactly; the self-test's prisms cross the frame's
 *     edges to check that on the device);
 *   - every triangle is wide enough that its facing cannot change when the
 *     GPU snaps its corners: |cross| > 4 sqrt 2 (|b - a| + |c - a|) + 16 in
 *     12.4 units, i.e. the bound on the cross product's change with each
 *     corner moved by up to one unit (1/16 GS pixel) on each axis, twice
 *     over; a GPU's snap moves a corner by at most half a subpixel (1/32 of
 *     a pixel at Vulkan's least 4 subpixel bits), under 1/16 GS pixel at a
 *     scale of 0.5 or more texels a GS pixel (rd_volume_bounds.c refuses a
 *     smaller one);
 *   - the signed chain of its edges is zero: each triangle's corners taken
 *     counter-clockwise, each directed edge weighted +1 for an increment
 *     and -1 for a decrement, the weights of every edge with the same two
 *     end points (exact 12.4 positions) summing to 0 with the edge read
 *     one way.
 * Then sum over the prism's triangles of (sign x coverage) is 0 at every
 * sample: with the chain zero the signs are the facing of one oriented
 * closed surface (up to one global sign), and the coverage of such a
 * surface's triangles, each drawn from the same snapped corners on both
 * sides of every edge, sums to 0 under any rasterizer that covers a sample
 * on a shared edge exactly once (Vulkan's rule) for a facing the snap
 * cannot flip.  So at a pixel where every fragment of a closed group passes
 * the depth test, or every one fails it, the group leaves the stencil as it
 * found it (INCR_WRAP and DECR_WRAP under one write mask commute).
 *
 * The plan: the closed prisms in order of their least Z, cut into at most
 * maxGroups runs of about equal size (each run closed: a union of closed
 * prisms), then one group of every other triangle (open prisms; the whole
 * strip when its tags are not Shadow.c's), drawn without bounds.  The
 * vertices are written out group by group, each group's increments then its
 * decrements, every triangle's three vertices as they were (so each
 * triangle is drawn from the same corners: only the order of the triangles
 * changes, which the stencil's sum does not see). */
#ifndef PORT_RENDER_RD_VOLUME_BOUNDS_PLAN_H
#define PORT_RENDER_RD_VOLUME_BOUNDS_PLAN_H

#include <stdbool.h>
#include <stdint.h>

#include "shader_consts.h" /* IcoSpriteVertex */

#ifdef __cplusplus
extern "C" {
#endif

#define RD_VB_PRISM_TRIS 8 /* rd_internal.h RD_SHADOW_PRISM_TRIS */
#define RD_VB_GROUPS 16    /* closed groups a strip at most */

typedef struct RdVbGroup {
    uint32_t incFirst, incCount; /* vertices, in the plan's output */
    uint32_t decFirst, decCount;
    uint32_t zMin, zMax; /* GS Z of the group's vertices */
    bool bounded;        /* a closed group (false: the open triangles) */
} RdVbGroup;

typedef struct RdVbPlan {
    uint32_t groups;   /* in group[]: the bounded ones first, then at most one open */
    uint32_t prisms;   /* the strip's prisms (0: its tags are not Shadow.c's) */
    uint32_t closed;   /* of them closed */
    uint32_t openTris; /* triangles in the open group */
    RdVbGroup group[RD_VB_GROUPS + 1];
} RdVbPlan;

/* whether triangle a, b, c (12.4 positions) is wide enough that the snap
 * cannot change its facing (above) */
bool rd_vb_tri_wide(int32_t ax, int32_t ay, int32_t bx, int32_t by, int32_t cx, int32_t cy);

/* whether the triangles of one prism (tri[k] the index of its k-th
 * triangle in v, inc[k] its sign) are closed (above) */
bool rd_vb_closed(const IcoSpriteVertex *v, const uint32_t *tri, const bool *inc, uint32_t n);

/* the plan of a strip v (nInc then nDec triangles), its vertices written to
 * out in the plan's order (out must not overlap v); maxGroups 1 ..
 * RD_VB_GROUPS; lim (12.4 units: x0, y0, x1, y1) or NULL: a prism with a
 * corner outside it is open (rd_volume_bounds.c: the corners the GPU
 * rasterizes without clipping them).  False (nothing written) when the
 * strip is empty or maxGroups is out of range. */
bool rd_vb_plan(const IcoSpriteVertex *v, uint32_t nInc, uint32_t nDec, uint32_t maxGroups,
                const int32_t lim[4], RdVbPlan *plan, IcoSpriteVertex *out);

/* emitVolumeStrip's eight triangles of a prism of six corners (0..2 the
 * top cap, 3..5 the bottom; Shadow.c's strip order 0 1 3 4 5 1 2 0 5 3),
 * with the signs its rule gives (rd_interp.c prismSigns: an increment where
 * W s0 (-1)^i > 0, W the strip triangle's winding, i its strip position,
 * the second triangle of each side quad taking the first's): corner[k][j]
 * the corner of triangle k's vertex j, inc[k] its sign.  For the self-test
 * and the tests (the game's own prisms come from the strip). */
void rd_vb_prism(const int32_t x[6], const int32_t y[6], int s0, uint8_t corner[8][3], bool inc[8]);

/* a group's depth range widened so that a fragment's interpolated depth
 * cannot leave it: dMin, dMax the depths of its least and largest Z (the
 * target's gs_z_to_depth), lo and hi the bounds (in [0, 1]) */
void rd_vb_bounds(float dMin, float dMax, float *lo, float *hi);

#ifdef __cplusplus
}
#endif

#endif
