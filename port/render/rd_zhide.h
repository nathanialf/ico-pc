/* rd_zhide.h: the rc bench's rows that leave out what SCENE's depth hides
 * wholly (docs/port/ANDROID_DIAGNOSTICS_BENCH.md, the rows "lists 4-6's
 * draws wholly hidden by depth left out" and "lists 4-6's triangles ...").
 *
 * Why.  On stage 42's boat picture (the Pixel 4 XL's 3042 x 1440) lists 4-6
 * rasterise 11.2 M fragments in sheets every fragment of which fails
 * GEQUAL against the depth lists 0-3 wrote (the three clouds behind the
 * stage mesh among them), and 13.0 M in such triangles; on stage 40 13.7 M
 * and 17.2 M.  A tile-based GPU with early and coarse depth may reject them
 * for almost nothing, or not: these rows price it before any culler is
 * built for them.  Bench rows only: nothing in a game's replay changes.
 *
 * Which.  rd_zhide_model.c, once per bench frame at the row's apply (on the
 * CPU, rd_replay_tool --sheet-tris's raster): SCENE's depth as a lower
 * bound per texel from the draws before (lists 0-3's and any later VU mesh,
 * grid, skinned or screen draw that writes it; a draw that may not write a
 * texel, an alpha-tested or DATE one or a triangle the GPU clips, only
 * lowers the bound; SCENE's depth clears set it; a depth writer the model
 * does not draw ends the rows' choice from there on), its least over every
 * texel within RD_ZHIDE_RADIUS, and each list 4-6 VU mesh draw on SCENE
 * under GEQUAL or GREATER (no DATE, no PRIM.AA1) tested fragment by
 * fragment against it with the culler's margin (4096 + Z / 2^17,
 * rd_vis_hiz.c).  A triangle is hidden when every fragment fails, and
 * every texel centre within one texel of it (by its plane's Z: the GPU may
 * place a sliver's fragments where the CPU has none); one with a corner without a GS
 * position only where nothing of it is left inside the frustum and the
 * guard planes), a draw when every triangle is.
 *   - the draws row (RD_ZHIDE_DRAWS): every hidden draw left out at
 *     rd_replay_vu.c doVuDraw (by its mesh and payload offset), each
 *     counted in g_rdPerf.rowReplaced;
 *   - the triangles row (RD_ZHIDE_TRIS): every triangle hidden in every
 *     command of its mesh in the frame (and whose kick no other triangle
 *     of the list names; a mesh whose stream was written since its
 *     creation, a scratch, replaced or content table sheet mesh left as it
 *     is: uploading it again could change what the frame draws) marked
 *     ICO_VU_MARK_HIDE, as the content table
 *     marks its hidden ones (rd_mesh.c markContentHidden: drawn nowhere,
 *     every draw path's rule), the stream and marks uploaded again once,
 *     the mesh's shared list made again (rd_vu_share.h), put back at the
 *     restore; merged draws stay merged; each draw counts the triangles of
 *     its range so marked (its candidates' count).
 * Exact on the bench frame by construction (every fragment left out fails
 * the depth test); the bench's picture check holds it (an exact row). */
#ifndef PORT_RENDER_RD_ZHIDE_H
#define PORT_RENDER_RD_ZHIDE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { RD_ZHIDE_OFF = 0, RD_ZHIDE_DRAWS = 1, RD_ZHIDE_TRIS = 2 };

#define RD_ZHIDE_RADIUS 2 /* texels: the least depth over this neighbourhood */

/* ------------------------------------------- the hook (rd_zhide.c, every build) */

/* rd_replay_vu.c doVuDraw: true where command c (a VU mesh) is left out
   by the draws row; counts the triangles row's marked ones of its range */
bool rd__zhide_skip(const RdCmd *c);

/* rd_zhide_model.c alone: the commands (sorted by key) the hook reads in
   mode RD_ZHIDE_* (OFF: none); cmd stays the caller's */
struct RdZhideCmd;
void rd__zhide_arm(int mode, const struct RdZhideCmd *cmd, uint32_t n);

/* --------------------------------- the model (rd_zhide_model.c, the bench alone) */

/* the rc bench (rd_bench.c alone): mode RD_ZHIDE_* for frame f (OFF puts
   every changed index list back); the model is worked out at the first
   asking for a frame and kept for it */
void rd__zhide_bench_set(const RdFrame *f, int mode);
/* the kept model's line (rd_replay_tool --bench's log): "" before one */
int rd__zhide_bench_text(char *out, size_t cap);

typedef struct RdZhideTri {
    uint32_t mesh;  /* the mesh id */
    uint32_t first; /* the triangle's first index in the mesh's list */
} RdZhideTri;

typedef struct RdZhideCmd {
    uint64_t key;    /* rd__zhide_key */
    uint8_t hidden;  /* every triangle hidden */
    uint32_t points; /* triangles of its range the triangles row marks hidden */
} RdZhideCmd;

typedef struct RdZhideModel {
    uint32_t w, h;   /* SCENE's texels */
    RdZhideCmd *cmd; /* the candidates, sorted by key */
    uint32_t nCmd;
    RdZhideTri *tri; /* the triangles hidden in every command of their mesh */
    uint32_t nTri;
    uint32_t draws;        /* candidates hidden whole */
    uint64_t candFrags;    /* the candidates' fragments on the CPU */
    uint64_t drawFrags;    /* those of the hidden draws */
    uint64_t triFrags;     /* those of the triangles hidden (in their command) */
    uint64_t triFragsKept; /* those of the triangles marked (every command) */
    uint32_t trisHidden;   /* triangles hidden, in their command */
    uint32_t sureWrites;   /* depth writers that write every fragment they draw */
    uint32_t mayWrites;    /* those that may not (they lower the bound or leave it) */
    uint32_t sureTris;     /* triangles of those proven to pass the alpha test everywhere */
    bool stopped;          /* a depth writer the model does not draw: no choice after it */
    bool oom;
} RdZhideModel;

/* a VU command's key: its mesh and payload offset */
static inline uint64_t rd__zhide_key(const RdCmd *c)
{
    return (uint64_t)c->u[0] << 32 | c->u[1];
}

/* the model of frame f at SCENE's w x h texels (the GS height over h, the
   GS width w over that scale, centred on GS X 2048); false on no memory
   (out freed and zeroed either way first) */
bool rd_zhide_model(const RdFrame *f, uint32_t w, uint32_t h, RdZhideModel *out);
void rd_zhide_model_free(RdZhideModel *m);

/* List 0's fill on the CPU (rd_replay_tool --l0-fill, a developer's measure:
 * the model's raster, SCENE's depth as its lower bound, so a pass is "may
 * pass").  Over list 0's VU draws on SCENE: fragments, those passing the
 * depth test in draw order, the triangles and draws none of whose fragments
 * pass (what an ideal occlusion test could leave out), the draws cut (by
 * list 0 index, cutN long; the Hi-Z test's, the caller's) and their
 * fragments, and the passes under two other orders of each run of the draws
 * that may move (opaque: no alpha blend, depth test GEQUAL or GREATER with
 * the write on, DATE and AA1 off, an alpha test with AFAIL KEEP or proven
 * passing for the draw or for each of its triangles, every colour channel
 * written): front to back keeping the order of any two whose
 * boxes and depth ranges meet (exact: at a texel both cover, the nearer one
 * is nearer by more than the culler's margin, so either order leaves the
 * same picture), and front to back by depth alone (not exact). */
typedef struct RdZhideL0 {
    uint32_t cmds, draws, drawsHidden, tris, trisHidden, hizDraws;
    uint32_t qualDraws, qualAlpha, movedExact, movedDepth;
    uint64_t frags, pass, triHidFrags, drawHidFrags, hizFrags;
    uint64_t qualFrags, qualPass, passExact, qualPassExact, passDepth, qualPassDepth;
    uint32_t sureWrites, mayWrites, sureTris; /* the model's depth writers (RdZhideModel's) */
    double zLo, zHi;                          /* the least and greatest GS Z of the fragments */
    bool stopped;                             /* a depth writer the model does not draw */
} RdZhideL0;

bool rd_zhide_l0(const RdFrame *f, uint32_t w, uint32_t h, const uint8_t *cut, uint32_t cutN,
                 RdZhideL0 *out);

/* rd_zhide_l0 with the account's outputs (rd_replay_tool --l0-fill's account of list 0,
 * tools/rd_replay_l0acct.c): draw, where not NULL, is told each list 0 VU draw on SCENE in
 * today's order (its command, its state, its fragments and those that may pass the depth
 * test); frags and pass, where not NULL, are w x h counters of today's order's fragments and
 * of those that may pass, at each texel (saturating at 65535); assumePass: every alpha test
 * taken as passing (each Z-writing draw writes its depth at every fragment it rasterises, and
 * an alpha-tested draw may move in the orders): "pass" is then a lower bound, where without it
 * an alpha-tested draw writes no bound and "pass" is an upper bound */
/* a draw's triangles by what reaches the raster (the account's geo, rd_vtx_price.h's CPU side):
   its triangles drawn (a kick past the first two of a batch, not hidden by its mark), those with
   a corner without a GS position (clipped by the GPU), those with every corner's GS position
   whose box misses SCENE, those on SCENE that hold no sample (zero area or a sliver between
   texel centres), the rest by their winding on SCENE (clockwise, counter-clockwise, exactly
   flat), and the distinct vertices the triangles name */
typedef struct RdZhideGeo {
    uint32_t tris, clip, off, zero, cw, ccw, flat, vertices;
} RdZhideGeo;

typedef struct RdZhideL0Opt {
    void *user;
    bool assumePass;
    void (*draw)(void *user, const RdCmd *c, const RdStateBlock *st, uint64_t frags, uint64_t pass);
    uint16_t *frags, *pass;
    /* where not NULL, told each draw's triangles by what reaches the raster, after draw */
    void (*geo)(void *user, const RdCmd *c, const RdZhideGeo *g);
} RdZhideL0Opt;

bool rd_zhide_l0_opt(const RdFrame *f, uint32_t w, uint32_t h, const uint8_t *cut, uint32_t cutN,
                     const RdZhideL0Opt *opt, RdZhideL0 *out);

#ifdef __cplusplus
}
#endif

#endif
