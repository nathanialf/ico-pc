/* rd_sheet_fold_draw.h: a run of stacked additive sheets drawn as one draw
 * (a reversible item: docs/port/RENDER_PERF_3.md, "The boat's stacked sheets
 * folded").
 *
 * Why.  On the Pixel 4 XL (Adreno 640, Enhanced 3040 x 1440) the boat
 * cutscene draws 21 stacked additive fog sheets of one 64 x 64 texture in
 * one run of list 5: 26 to 27 M depth-passing fragments a picture over a
 * 4.38 M pixel target.  One draw that sums the layers a pixel shades each
 * pixel once, its layers' taps in one fragment.
 *
 * The run (rd_sheet_price.h's finder, rd_sp_scan over rd__walk): consecutive
 * list 4-6 MESH commands on SCENE drawn as Cs FIX + Cd (ABE, no PABE, no
 * DATE, no PRIM.AA1, COLCLAMP), textured, one texture and texture function,
 * only state between them; the frame's longest.  A member is folded where
 * it is a prelit mesh (normal_c) in the region or no-test clip mode, no
 * alpha test, no Z write, every colour channel written, the run's sampler
 * (one level, no GS levels, no pack replacement), and every corner of every
 * triangle it draws at its GS position (vu1ref_region_position, the 12.4
 * grid); a member that is not stays drawn as today (the sum is the same in
 * any order: rd_sheet_fold.h).
 *
 * The gate (rd_sfd_gate): at least RD_SFD_MIN_LAYERS folded layers, the
 * layers' GS boxes summing to at least RD_SFD_OVERLAP times their union,
 * and the union at least half the target's GS area; otherwise today's draws.
 *
 * The draw (sheet_fold_ps, port/shaders/sheet_fold.hlsl, in the slot
 * RD_FS_ADR_FOLD): at the first folded member the replay reaches, inside the
 * fog's read-only depth pass (rd_fog_ro.h: SCENE's depth bound read-only, so
 * the draw samples it), one fullscreen draw over the members' scissor,
 * blended ONE / ONE, depth test ALWAYS, no depth write.  The lean form (the
 * default; after the Pixel's 157 ms boat with the earlier form, whose
 * fragment read the layer table triangle by triangle: about 278 texel
 * fetches a fragment on the boat): each layer's constants in the draw's
 * uniform block after DrawCB's words (rd_sfd_lean: GS Z, FIX, depth test,
 * the outline of its triangles as at most 8 edges with their own top-left
 * rules, one colour plane, one UV map), so a fragment reads SCENE's depth
 * and one tap a layer near its 2 x 2 quad (the members' own implicit tap
 * through their sampler) and nothing else; a member whose layer is not one
 * outline, one colour plane and one UV map within RD_SFD_MAP_MISS texels is
 * drawn as today.  t3 the layer table (RGBA32_UINT, planned and uploaded
 * before the replay's passes: per layer its GS Z, FIX, depth test, GS box
 * and anchor, per triangle its edges and its colour and STQ planes in GS
 * pixels; then a 32-bit layer mask per tile of RD_SFD_TILE_GS GS pixels),
 * its tile mask read only by the bench's S19_BOX_TILE row (the layer
 * rows by the CPU's outline check).  Outside that pass the run is drawn
 * as today.
 *
 * Exactness.  The arithmetic is the GS's per layer (rd_sheet_fold.c); the
 * coverage and the planes are evaluated in float from the CPU's corners
 * where the rasteriser interpolates its own: not byte-exact.  Held to the
 * measured picture: within 2 levels at every pixel on the lavapipe frames,
 * and at start-up its self-test (RD_CHECK_SHEET_FOLD) draws a synthetic
 * stack layer by layer against the fold, every byte within 2 levels, or
 * the unit stays off.  A reversible item, off by default in any build
 * (RD_SHEET_FOLD_DEFAULT: the Pixel's 157 ms boat).
 *
 * The default form since the lean form's loss on the Pixel: SPLIT, the
 * loop-free layers drawn by screen region (RD_SFD_FORM_* below).
 *
 * Switch (tests only, no config key): ICO_RD_SHEET_FOLD=0|1|held or a
 * form's word (rd_sfd_env_form): 1 on without the self-test (a word: on in
 * that form), held behind its self-test (run at start-up, on
 * where it passes).  Counted: the 10 s line
 * "sheet fold: ..." (groups folded, members, refusals by reason).  The rc
 * bench's rows RD_BENCH_S_SHEET_FOLD_ON / _OFF (the scene family) force it
 * either way, the variant rows (RD_BENCH_S_SHEET_FOLD_LOOP and the rest)
 * force its other forms (RD_SFD_FORM_*); each counts the members folded in
 * g_rdPerf.rowReplaced. */
#ifndef PORT_RENDER_RD_SHEET_FOLD_DRAW_H
#define PORT_RENDER_RD_SHEET_FOLD_DRAW_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifndef RD_SHEET_FOLD_DEFAULT
/* off in a release candidate and in a release: on the Pixel 4 XL the fold
   (its self-test passed) took the boat's two heavy frames to 157 and 161 ms
   a picture against 33 to 34 ms drawn as today (docs/port/RENDER_PERF_3.md,
   "The boat's stacked sheets folded"); only the bench's rows and the tests'
   switch (ICO_RD_SHEET_FOLD=1|held) take it */
#define RD_SHEET_FOLD_DEFAULT 0
#endif

#define RD_SFD_MAX_LAYERS 32u /* layers a fold holds (the mask's bits) */
#define RD_SFD_MAX_TRIS 16u   /* triangles a layer holds */
#define RD_SFD_TRI_TEXELS 8u  /* table texels a triangle */
#define RD_SFD_HEAD_TEXELS 3u /* table texels before a layer's triangles */
#define RD_SFD_TABLE_W (RD_SFD_HEAD_TEXELS + RD_SFD_MAX_TRIS * RD_SFD_TRI_TEXELS)
#define RD_SFD_MAX_TILE_ROWS 64u
#define RD_SFD_TABLE_H (RD_SFD_MAX_LAYERS + RD_SFD_MAX_TILE_ROWS)
#define RD_SFD_TILE_GS 16.0 /* the mask's tile, GS pixels a side (at least) */
#define RD_SFD_MIN_LAYERS 8u
#define RD_SFD_OVERLAP 4.0
/* the lean form's block (sheet_fold.hlsl g_sfL, after DrawCB's words):
   RD_SFD_LVEC vec4 a layer, its outline at most RD_SFD_EDGES edges */
#define RD_SFD_EDGES 8u
#define RD_SFD_LVEC (7u + RD_SFD_EDGES)
#define RD_SFD_MAP_MISS 0.0625 /* texels: a layer's one UV map against its triangles' */

/* the fold's forms (the bench's rows; sheet_fold.hlsl g_mode.w).  LEAN the
   lean form: a loop over the layers, the per-layer constants read from the
   block by the loop's index, a layer's tap and term behind branches (the
   quad near its box, live); the Pixel priced it a loss (+37 ms on the
   boat's heavy frame).  The loop-free forms: each layer one weight (inside
   its box x its depth test x its outline) made by float arithmetic, no
   branch on the pixel, the tap always taken, the indices literals:
   SPLIT (the default) the run drawn as a few draws by screen region
   (rd_sfd_split), each region's layers in slots 0..K-1 of a draw of at most
   RD_SFD_SLOTS, a slot past K skipped by a branch uniform over the draw;
   SPLIT8 the same with every slot evaluated (a slot past K a zero layer);
   S19 one draw of RD_SFD_K layers straight (fewer padded by zero layers,
   more drawn as today); S19_BRANCH one draw of RD_SFD_K layers unrolled
   with the lean form's branches (the loop and the indexing apart);
   S19_BOX S19 with each outline its box (4 compares; wrong in the picture
   where a sheet is not its box); S19_BOX_TILE S19_BOX times the layer's bit
   of the tile mask (one table Load a fragment); S19_BOX_LEVEL S19_BOX with
   each tap SampleLevel at the layer's level; SPLIT32 SPLIT at 32 rectangles
   (more draws, fewer layers a region) */
enum {
    RD_SFD_FORM_LEAN = 1,
    RD_SFD_FORM_SPLIT,
    RD_SFD_FORM_SPLIT8,
    RD_SFD_FORM_S19,
    RD_SFD_FORM_S19_BRANCH,
    RD_SFD_FORM_S19_BOX,
    RD_SFD_FORM_S19_BOX_TILE,
    RD_SFD_FORM_S19_BOX_LEVEL,
    RD_SFD_FORM_SPLIT32,
    RD_SFD_FORM_COUNT
};

#define RD_SFD_FORM_DEFAULT RD_SFD_FORM_SPLIT
#define RD_SFD_K 19u           /* the straight forms' layers (sheet_fold.hlsl SF_K) */
#define RD_SFD_SLOTS 8u        /* a split draw's layers (SF_SLOTS) */
#define RD_SFD_MAX_REGIONS 32u /* the split's rectangles at most */
#define RD_SFD_REGIONS 8u      /* the split's rectangles (SPLIT32's 32; the line counts 16 too) */
#define RD_SFD_MAX_DRAWS 64u /* the split's draws (a region past RD_SFD_SLOTS layers drawn twice) */
#define RD_SFD_REGION_MARGIN 0.5 /* GS pixels a layer's box is widened by for the regions */

/* ------------------------------------------------------------ the pure part */

/* the gate's verdicts */
enum {
    RD_SFD_WHY_TAKEN = 0,
    RD_SFD_WHY_LAYERS,  /* fewer than RD_SFD_MIN_LAYERS folded layers */
    RD_SFD_WHY_OVERLAP, /* the boxes sum to less than RD_SFD_OVERLAP times their union */
    RD_SFD_WHY_UNION,   /* the union under half the target */
    RD_SFD_WHY_COUNT
};

/* the gate on n layers whose boxes sum to sum, union uni, target area tgt */
int rd_sfd_gate(uint32_t n, double sum, double uni, double tgt);
/* the same with the overlap rule dropped where sabotage (the test's twin) */
int rd_sfd_gate_form(uint32_t n, double sum, double uni, double tgt, bool sabotage);
const char *rd_sfd_why_text(int why);

/* one triangle's 8 table texels (32 words): corners xy (GS pixels from the
   layer's anchor), their values v (R, G, B, S, T, Q); false where it covers
   no area (nothing written) */
bool rd_sfd_tri(const double xy[3][2], const double v[3][6], uint32_t out[32]);

/* the lean form's layer (RD_SFD_LVEC x 4 words into out) from its nt
   triangles (out32: each one's rd_sfd_tri texels; xy16: its corners in
   sixteenths of a GS pixel from the layer's anchor; v: their R, G, B, S,
   T, Q); tw, th the texture's size.  The outline (the edges one triangle
   alone holds, a loop of at most RD_SFD_EDGES) with each edge's own
   coefficients and top-left bit, and the group bit where it meets the next
   at a reflex corner (the region there the union of the two half-planes),
   and up to two corners where the edges alone and the triangles' union
   answer differently (the answer turned there);
   the colour one plane, the UV one map (S/Q, T/Q) by least squares.  False
   where the layer is not one outline the triangles tile, more than two
   such corners, its colour not one plane, Q not one value or the map
   misses a corner by more than
   RD_SFD_MAP_MISS texels; *miss the map's largest miss in texels */
bool rd_sfd_lean(const uint32_t (*out32)[32], const int32_t (*xy16)[3][2], const double (*v)[3][6],
                 uint32_t nt, double tw, double th, uint32_t *out, double *miss);
/* whether (x, y) (GS pixels from the anchor) is inside the lean layer's
   outline (out from rd_sfd_lean): the shader's test on the CPU */
bool rd_sfd_lean_inside(const uint32_t *out, float x, float y);

/* the split (the SPLIT forms): the union rectangle uni (x0, y0, x1, y1,
   target pixels, half-open) cut into at most maxRegions (<= RD_SFD_MAX_REGIONS) rectangles
   that tile it, each naming the layers whose box (box[l], target pixels)
   meets it.  Greedy: the cut at a box edge inside a region that lowers the
   taps summed over the pixels (area x layers) most, until the regions are
   all taken or no cut lowers it */
typedef struct RdSfdSplit {
    uint32_t regions;
    int32_t rect[RD_SFD_MAX_REGIONS][4];
    uint32_t count[RD_SFD_MAX_REGIONS];
    uint8_t layer[RD_SFD_MAX_REGIONS][RD_SFD_MAX_LAYERS];
} RdSfdSplit;

void rd_sfd_split(const double (*box)[4], uint32_t n, const int32_t uni[4], uint32_t maxRegions,
                  RdSfdSplit *out);
/* its draws (a region of K layers drawn in ceil(K / RD_SFD_SLOTS)), the
   taps a fragment over the union (mean, area-weighted; largest) and the
   layers a region (mean, largest) */
uint32_t rd_sfd_split_draws(const RdSfdSplit *s);
void rd_sfd_split_taps(const RdSfdSplit *s, double *mean, uint32_t *max);

/* the lean layer's outline in kind: 0 its box (4 axis-aligned edges, no
   turned corner), 1 a turned rectangle (4 edges, convex, no turned corner:
   two edge pairs), 2 anything else; *edges its edges */
int rd_sfd_outline_kind(const uint32_t *out, uint32_t *edges);

/* ICO_RD_SHEET_FOLD's words: -1 unset, 0, 1 (or a form's word), 3 held
   (env NULL reads the environment); rd_sfd_env_form: the form a word names
   (loop, split, split8, s19, s19branch, s19box, s19boxtile, s19boxlevel, split32:
   RD_SFD_FORM_*, on in that form), else 0 */
int rd_sfd_env(const char *env);
int rd_sfd_env_form(const char *env);

/* ------------------------------------------------ the renderer's part */

struct Replay;

/* the bench's candidates: the frame has a run of at least 4 (the finder
   alone; the gate decides at the replay) */
bool rd__sfd_frame_has(const RdFrame *f);
/* rd_upload.c rd__estimate_ring: the replay's fold planned (the run found,
   its table built on the CPU); the ring bytes its upload takes */
uint64_t rd__sfd_ring_bytes(const RdFrame *f, int keep);
/* rd_upload.c, outside any pass: the planned table into its texture */
void rd__sfd_upload(void);
/* rd_replay_vu.c doVuDraw: true where the command is a folded member (not
   drawn: the fold's draw made at the first) */
bool rd__sfd_vu(struct Replay *r, const RdFrame *f, const RdCmd *c);
/* the bench's rows: 0 off, -1 the run's own state, else on in the form v
   (RD_SFD_FORM_* bits; 1 the lean form, the default's) */
void rd__sfd_force(int v);
bool rd__sfd_on(void);
/* the start-up self-test (RD_CHECK_SHEET_FOLD, rd_sheet_fold_check.c):
   false where it ran and did not pass; rd__sfd_held: the default waits on
   it; rd__sfd_verdict: its result (1 passed, 0 failed, -1 not run) and
   words, logged; rd__sfd_folded_count: the folds drawn so far */
bool rd__sfd_selftest(void);
bool rd__sfd_held(void);
void rd__sfd_verdict(int verdict, const char *words);
uint64_t rd__sfd_folded_count(void);
/* the last fold drawn: its pass (true: a read-only pass begun for it, false:
   the fog's own), its texture's levels, the members' sampler's words (one
   level, trilinear or anisotropic), its form's words and its draws: the
   self-test's line names them */
void rd__sfd_last_form(bool *began, uint32_t *levels, const char **sampler, const char **form,
                       uint32_t *draws);
/* the 10 s line (rd_lamps.c's lines): runs folded, refusals by reason;
   nothing when there were none */
void rd__sfd_line(void);
/* the module by slot (rd_adreno_rows.c rd__adreno_fs_name), its
   destruction (rd__adreno_shutdown) */
const char *rd__sfd_fs_name(int fs);
void rd__sfd_shutdown(void);

#ifdef __cplusplus
}
#endif

#endif
