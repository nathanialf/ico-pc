/* rd_vol_empty_plan.h: which prisms of a shadow volume strip hold no scene
 * point, pure (port/render/rd_vol_empty_plan.c; what the device does with
 * them: rd_vol_empty.h; why: docs/port/RENDER_PERF_4.md "The shadow prisms
 * that hold no scene point").
 *
 * The input is one RD_SHADOW_TRIS strip as the replay converts it
 * (rd_volume_bounds_plan.h: nInc increment triangles then nDec decrement
 * triangles, three IcoSpriteVertex each, tagged 8 p + 1 .. 8 p + 8 for
 * caster triangle p's prism) and the depth the strip is tested against
 * (the volumes' depth target as read back after SCENE's pass that holds
 * them, a float a texel).
 *
 * A prism adds to the count, at a sample, the signed sum of its faces that
 * pass the depth test there.  A CLOSED prism (rd_vb_closed: every face
 * present, wide, the signed chain of edges zero) adds 0 at a sample where
 * all its faces pass or all fail (rd_volume_bounds_plan.h says why).  So a
 * closed prism whose every face, at every texel it may cover, lies wholly in
 * front of the stored depth or wholly behind it, adds 0 at every sample:
 * leaving it out leaves every texel's count the same.  "May cover" is
 * conservative: every texel whose square, grown by RD_VE_GROW texels, meets
 * the face (the GPU's coverage of the texel's centre and any snap or
 * half-texel placement of the corners inside that); the face's depth at
 * the texel's centre is taken from its plane and must clear the stored
 * depth by RD_VE_Z_EPS plus the plane's slope times RD_VE_GROW, else the
 * texel is undecided and the prism is kept.  Every texel a face may cover
 * must agree with the others (all in front or all behind there): a prism
 * with one texel in front for one face and behind for another holds a
 * scene point and is kept.  A prism with a corner outside lim (the corners
 * the GPU rasterizes without clipping, rd_volume_bounds.c), or one that is
 * not closed, is kept. */
#ifndef PORT_RENDER_RD_VOL_EMPTY_PLAN_H
#define PORT_RENDER_RD_VOL_EMPTY_PLAN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "shader_consts.h" /* IcoSpriteVertex */

#ifdef __cplusplus
extern "C" {
#endif

#define RD_VE_GROW 1.0                 /* texels about a face: the conservative coverage */
#define RD_VE_Z_EPS (1.0f / 262144.0f) /* depth units: the least clearance of a face */
#define RD_VE_PRISMS_MAX 4096u         /* prisms a strip at most (its mask's bits) */
#define RD_VE_MASK_BYTES (RD_VE_PRISMS_MAX / 8u)

/* the depth a strip is tested against, and how GS positions land on it:
 * texel x = cx + (gsX / 16 - 2048) * kx (the same for y), a texel's centre
 * at its index + 0.5 */
typedef struct RdVeDepth {
    const float *z; /* tw x th, pitch floats a row */
    uint32_t tw, th, pitch;
    double cx, cy, kx, ky;
    float scale;  /* rd__target_z_scale: GS Z to depth (rd__gs_depth) */
    bool greater; /* Z GREATER (else GEQUAL) */
} RdVeDepth;

/* the per-texel scratch (one byte a texel of the depth) */
typedef struct RdVeScratch {
    uint8_t *state;
    uint32_t *touch;
    size_t texels, n, cap;
} RdVeScratch;

typedef struct RdVeCounts {
    uint32_t prisms; /* the strip's (0: its tags are not Shadow.c's) */
    uint32_t closed; /* of them closed and inside lim */
    uint32_t empty;  /* of them found to hold no scene point */
    uint64_t texels; /* texel visits made */
} RdVeCounts;

/* the scratch at least texels big (false: no memory) */
bool rd_ve_scratch_fit(RdVeScratch *s, size_t texels);
void rd_ve_scratch_free(RdVeScratch *s);

/* a strip's signature: its counts and every vertex byte (FNV-1a 64) */
uint64_t rd_ve_sig(const IcoSpriteVertex *v, uint32_t nInc, uint32_t nDec);

/* the prisms of a strip whose tags are Shadow.c's (the largest tag over 8,
 * each prism's eight tags once), else 0 */
uint32_t rd_ve_prisms(const IcoSpriteVertex *v, uint32_t nInc, uint32_t nDec);

/* mask (maskBytes, bit p for prism p) set for every prism that holds no
 * scene point (above); false when the strip is not Shadow.c's, has more
 * than RD_VE_PRISMS_MAX prisms, or the scratch is too small.  sabotage (the
 * self-test's arm): every closed prism inside lim marked, its depth not
 * read, so the test must refuse */
bool rd_ve_measure(const IcoSpriteVertex *v, uint32_t nInc, uint32_t nDec, const RdVeDepth *d,
                   const int32_t lim[4], RdVeScratch *s, uint8_t *mask, uint32_t maskBytes,
                   bool sabotage, RdVeCounts *c);

/* the marked prisms' triangles taken out of v (in place; count[0], count[1]
 * the increments' and decrements' vertices, updated) and the prisms left
 * tagged again 1 .. 8 k in their order (the strip stays Shadow.c's form for
 * the exact pairs' cut after it): the triangles left.  A strip whose tags
 * are not Shadow.c's is left as it is */
uint32_t rd_ve_drop(IcoSpriteVertex *v, uint32_t count[2], const uint8_t *mask, uint32_t maskBytes);

#ifdef __cplusplus
}
#endif

#endif
