/* rd_volume_pairs_plan.h: the shadow volumes' side quads that cancel, pure
 * (port/render/rd_volume_pairs_plan.c; what the device does with them:
 * rd_volume_pairs.h).
 *
 * The input is one RD_SHADOW_TRIS strip as the replay converts it
 * (rd_replay.c doShadowStripIn): nInc increment triangles, then nDec
 * decrement triangles, three IcoSpriteVertex each, every vertex carrying in
 * rgba the place its triangle had in Shadow.c's call (1-based; triangles
 * 8 p + 1 .. 8 p + 8 are caster triangle p's prism, emitVolumeStrip's
 * eight: strip order 0 1 3 4 5 1 2 0 5 3, so triangles 0-1, 3-4 and 6-7 of
 * a prism are its three side quads, 2 and 5 its caps).
 *
 * Two caster triangles that share an edge extrude two prisms that share a
 * side quad: the same four corners (the edge and its two extruded ends),
 * one prism's facing out one way and the other's the other way, so one is
 * in the increments and the other in the decrements.  Drawn together they
 * change no stencil sample where both pass the depth test or both fail it.
 *
 * A side quad is a PAIR candidate here when
 *   - its strip's tags are Shadow.c's (tags 1 .. n, n = 8 k, each once, all
 *     three vertices of a triangle the same tag);
 *   - its two triangles are in the same list (one sign), have exactly four
 *     distinct corners between them (x, y and z, bit for bit) and share
 *     exactly two of them (the quad's diagonal);
 *   - it is strictly convex with a margin the snap cannot undo: the four
 *     turns of its outline (A C B D, A B the diagonal) all wide by
 *     rd_vb_tri_wide's bound and of one orientation, so the GPU's snapped
 *     quad is convex too (rd_volume_bounds_plan.h: a corner moves by under
 *     1/16 GS pixel at 0.5 texels a GS pixel or more);
 *   - every corner lies inside the caller's limit (no clipping: each
 *     triangle is rasterized from its own corners).
 * Two candidates PAIR when their sorted corner keys are equal and their
 * lists differ.  Each candidate pairs at most once (first come, the strip's
 * order).
 *
 * Coverage: a strictly convex quad cut along either diagonal covers the
 * same samples, each once: inside, the diagonal's samples go to exactly one
 * of its two triangles (Vulkan's rule for a shared edge); on the outline,
 * each outer edge is drawn by one triangle of each quad with the same two
 * end points and the inside on the same side, which a top-left style rule
 * (the GPUs': the edge and the side alone decide) covers alike.  Vulkan
 * does not write that rule down, so the device's self-test checks it.
 *
 * Depth: the two quads may use different diagonals, and their four corners
 * are snapped, so not coplanar in general: each triangulation interpolates
 * its own depth, and they differ inside the quad by a tent (zero on the
 * outline, largest where the diagonals cross; one sign over the whole
 * quad).  Where the stored depth lies inside that gap one of the two passes
 * and the other fails, and the pair moved that sample by one step.
 * Dropping the pair leaves those samples one step apart from the drawn
 * count: NOT exact, within tolerance (rd_volume_pairs.h: the self-test's
 * bound, the rc's reversible switch).  With the same diagonal the two are
 * the same triangles in another vertex order: Vulkan does not promise the
 * same interpolated depth for that either.
 *
 * The stencil op: INCR_WRAP and DECR_WRAP under the write mask 0x3F
 * (rd_pipeline.c shadowStencil; RD_SHADOW_STENCIL_MASK): the six counting
 * bits wrap mod 64 and the bits above are kept, so nothing saturates and
 * the ops commute: removing a +1 and a -1 that both apply at a sample
 * leaves its byte the same whatever else applies there. */
#ifndef PORT_RENDER_RD_VOLUME_PAIRS_PLAN_H
#define PORT_RENDER_RD_VOLUME_PAIRS_PLAN_H

#include <stdbool.h>
#include <stdint.h>

#include "shader_consts.h" /* IcoSpriteVertex */

#ifdef __cplusplus
extern "C" {
#endif

typedef struct RdVpStats {
    uint32_t prisms;   /* the strip's (0: its tags are not Shadow.c's) */
    uint32_t quads;    /* side quads that are candidates */
    uint32_t pairs;    /* pairs found */
    uint32_t sameDiag; /* of them, the two quads cut along the same diagonal */
    uint32_t dropped;  /* triangles left out */
    /* matched quads refused (neither left out): the exact form's two
     * reasons, the whole form's one */
    uint32_t otherDiag;  /* cut along different diagonals */
    uint32_t otherOrder; /* the same diagonal, a triangle's corners in another order */
    uint32_t notConvex;  /* RD_VP_ALL: not convex with the snap's margin */
} RdVpStats;

/* the cut's working memory, kept between strips (zero it first) */
typedef struct RdVpScratch {
    uint32_t *byTag;
    uint8_t *drop;
    void *slots;
    uint32_t cap, slotCap;
} RdVpScratch;

void rd_vp_scratch_free(RdVpScratch *s);

/* the forms (rd_vp_cut's mode) */
enum {
    RD_VP_EXACT = 0, /* only pairs whose two quads are the same two primitives */
    RD_VP_ALL = 1    /* every shared pair, convex with the snap's margin (not exact) */
};

/* the pairs of strip v (*nInc then *nDec triangles) left out, in place: the
 * kept triangles, increments then decrements, each list in its own order,
 * *nInc and *nDec their counts.  lim (12.4 units: x0, y0, x1, y1) or NULL.
 * sabotage (the tests' and the self-test's refusal): of each pair only the
 * increment is left out.  Returns the triangles left out (0: v as it was). */
uint32_t rd_vp_cut(IcoSpriteVertex *v, uint32_t *nInc, uint32_t *nDec, const int32_t lim[4],
                   int mode, bool sabotage, RdVpScratch *s, RdVpStats *st);

#ifdef __cplusplus
}
#endif

#endif
