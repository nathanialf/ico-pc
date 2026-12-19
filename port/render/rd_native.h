/* rd_native.h: the native draw of the world meshes (prelit, lit, skinned,
 * grids; the skinned and grid kinds through vu_native_skin.hlsl and
 * vu_native_grid.hlsl as the lit ones below)
 * (docs/port/PIPELINES.md, "The native draw"), behind the tests' env word
 * ICO_RD_NATIVE_DRAW.  The lit meshes (normal_l, codes 32 to 38) take the
 * same draw through vu_native_lit_vs and its marks form
 * (port/shaders/vu_native_lit.hlsl: vu_lit_vertex's lights, the variant in
 * the native draw's vu_rec.w); what follows says it of the prelit ones.
 *
 * What.  A draw of a prelit mesh command (normal_c, RD_PROG_PRELIT: codes 32,
 * 34 and 36) is drawn from the mesh's own stream, which the device arena
 * holds from the mesh's first upload, through the mesh's own index list (its
 * shared vertices' list where it has one, rd_vu_share.h), by one small
 * vertex shader, vu_native_prelit_vs (port/shaders/vu_native.hlsl): one
 * invocation a vertex the GPU does not reuse, the program's own vertex
 * statements, no decision per triangle anywhere.  Its position is the one
 * the reference gives the vertex as a corner of a triangle the GPU clips
 * (vu_corner_cut_position): the GS position where the vertex has one (the
 * reference's X, Y and depth bits), else the homogeneous form, which the
 * GPU clips against the view volume and the target.  The pixel shaders'
 * no-planes builds (vu_np_ps, vu_texa_np_ps) take the GPU's interpolation
 * of the colour and STQ instead of the triangle's attribute planes.  No
 * pre-pass record is read, nothing of the mesh is uploaded a picture.  The
 * same passes, blend, tests, DrawCBs, textures and draw order as the
 * reference (rd_replay_vu.c vuDraw: the planned passes' keys with the
 * vertex shader and the pixel shader's no-planes build swapped in);
 * consecutive native draws of one state are one GPU draw through its merge
 * build (vu_native_prelit_merge_vs, the run's table of VuCBs).
 *
 * The console's per-triangle rules are what it does not reproduce, because
 * they imitate what the console's rasteriser did with triangles crossing its
 * window, which a GPU clips exactly:
 *   - code 36's cut and kick: the reference draws a batch's triangles the
 *     VU cuts first, under the fans' PRIM with ABE on, then the kicked
 *     ones.  The native draw takes one of three forms per command and
 *     picture (rd_replay_vu.c vuNativeVerdictSt): every vertex proved
 *     inside the clip window (rd__native_scissor_proof: no triangle is cut,
 *     so the command is drawn once at its GS positions, exactly where its
 *     plan is one pass or a colour and alpha pair; an alpha-test split's
 *     pass A over every batch then its pass B looks the same as the
 *     reference's A, B a batch: RD_NATIVE_SPLIT_* below); else the batch
 *     once in strip order under its own state where
 *     the cut triangles' difference stays within the gate
 *     (rd__native_cut_verdict below: the prelit colour's 127 against 128, a
 *     level or two), through the marks form with the cut and kick flags
 *     both so a kicked corner keeps its GS position (L3); else
 *     the exact cut form (RD_NATIVE_FORM_CUT): the reference's two draws a
 *     batch, cut then kick, each through the marks form, whose corners
 *     read their triangle's three clip flags and draw only the triangles
 *     the reference's draw of that pass draws (the kick under the fused
 *     pair's state where the reference fuses it, its pixels unblended), so
 *     the same triangles in the same order under the same states;
 *   - code 36's reject (all three corners past one clip plane): culled in
 *     the exact cut form; drawn and clipped by the GPU in the other two
 *     (past the guard band: off every target);
 *   - code 34's 16-bit wrap: not reproduced (the packet's box is inside the
 *     clip window, so no vertex wraps).
 * The decisions that change what is seen stay, per command on the CPU
 * (rd__native_command), never per triangle in the shader:
 *   - code 32: taken where the CPU proved every vertex of the mesh inside
 *     the region window under the command's matrix (rd__native_region_proof:
 *     then the rule draws every triangle exactly); else kept on the
 *     reference path, whose camera rule leaves out a dropped triangle facing
 *     away (an open mesh seen from behind near the eye, a cliff's inside);
 *   - the hide mark (the content table's triangles drawn nowhere): the
 *     shared list, made under the env word for every mesh it can be,
 *     gives a hidden triangle's corners one value (zero area), in batches
 *     the record path never draws from it (rd_vu_share.h);
 *   - the later mark (a triangle over an earlier coplanar one of its mesh,
 *     the railings' lattice, whose depth the reference raises by a bias
 *     from its own three GS vertices), and marks on a mesh without a
 *     shared list (a sheet of the content table): the marks form, the
 *     mesh's own list through vu_native_prelit_marks_vs, whose value names
 *     the vertex's triangle (kick * 4 + corner), so it reads the
 *     triangle's marks and culls a hidden one, and on a later one
 *     evaluates the other two vertices and adds vu_later_bias as the
 *     reference does: the same depth bits, so the later triangle orders
 *     against its base and everything else as the reference's (no
 *     rasteriser depth bias, whose slope is the clipped primitive's and
 *     whose float form is relative);
 *   - a command it takes is left out of the vertex pre-pass and its record
 *     (rd_replay_vu.c vuPrepassRun; not one whose velocity the record
 *     gives).
 * A draw also keeps the reference in a self-test's replay, the pipelines'
 * gathering, the loss bisect's window, the skin check, a fused pair's kick
 * outside the exact cut form, a probe, a pass whose pixel shader or destination read has no no-planes
 * build, or one whose pipeline was not made; each counted by why.
 *
 * Depth.  A corner with a GS position takes the reference's bits; one
 * without takes the homogeneous form the reference gives the same corner
 * of a clipped triangle (the GS Z linear in clip space), and the GPU
 * interpolates both and makes the clip planes' new corners: the depth of
 * every pixel the reference draws is the reference's, so the native draw
 * orders against every other draw of the frame (effects, sprites, shadows,
 * the fog's depth read, a coplanar pass) as the reference does.  Where
 * every triangle is exact (clip mode none, a proved region test) each
 * corner takes its GS position itself
 * (vu_native_common.hlsli vu_native_position), a saturated Z near the eye
 * and a Z past 0 included, as the reference in every state.
 *
 * What it does not reproduce bit for bit besides: the colour and STQ inside a
 * triangle (the GPU's interpolation against the attribute planes: a few
 * ulp, a level where a value sits on a rounding edge), and what follows
 * from them (an alpha test on the edge of its reference, a texel pick).
 * The gate the pictures are held to: RD_NATIVE_GATE_* below, measured by
 * tools/png_dirs_diff.py --gate on every target of every fixture
 * (rd_native_ab).
 *
 * ICO_RD_NATIVE_DRAW=1 draws them; =count draws every draw through the
 * reference and counts the same draws (the A side of rd_native_ab);
 * ICO_RD_NATIVE_DRAW_MAX=N takes only the process's first N such draws and
 * logs the Nth's place (the test's bisect).  The replay tool's --stats
 * prints rd_native_draw_stats_text. */
#ifndef PORT_RENDER_RD_NATIVE_H
#define PORT_RENDER_RD_NATIVE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct RdMeshRec;
struct RdVisBox;

/* The gate (docs/port/PIPELINES.md, "The native draw's gate"), per target
 * picture against the reference's of the same frame, the difference of a
 * pixel its largest channel difference (R, G, B, A):
 *   - a pixel differs by at most RD_NATIVE_GATE_LEVELS levels (an
 *     interpolated colour or STQ a level apart, through the texture
 *     function's modulate and the blend);
 *   - pixels beyond that (an alpha test flipped on its edge, a texel picked
 *     across a filter edge, a cut triangle's pixel the reference blended)
 *     number at most RD_NATIVE_GATE_WIDE_PPM parts a million of the
 *     picture or RD_NATIVE_GATE_WIDE_MIN, whichever is more, and no 2 x 2
 *     block of them (none wider than one pixel either way: no missing or
 *     added piece, no seam);
 *   - pixels differing at all at most RD_NATIVE_GATE_ANY_PPM a million;
 *   - the shown targets (DISPLAY, the presented picture, and SCENE, its
 *     source) are held to the levels with at most RD_NATIVE_GATE_SHOWN_WIDE
 *     wide pixels (none): the bounds above with the wide allowance are the
 *     work targets' (the shadow counts, the aura, the work buffers), whose
 *     differences reach the screen only through the shown ones.  Measured
 *     with the marks form on fx-mali-17008: DISPLAY 11 of 233,472 pixels
 *     and SCENE 10 of 466,944 differ, by 1 level at most; SHADOW0 one texel
 *     of the shadow count by 41 levels, SHADOW1 one by 13, SHADOW2 one by
 *     1 (draw 157, mesh m0165, the marks form).
 * Measured with the exact corners (code 34 and code 32 proved) on the five
 * Mali-G52 frames: the largest difference 1 level, no wide pixel, at most 2
 * pixels of an image (9 ppm); with every corner's own state (the triangle
 * form, the same positions) one wide pixel of a 29,184-pixel shadow target
 * (13 levels).  The bounds are that plus a margin.
 *
 * The share of pixels differing at all is set from the devices' own
 * start-up checks (rd_native_selftest.c: the same check frame on each),
 * which differ more than the host's fixtures did, every pixel within the
 * levels and none wide:
 *   Mali-G52 MC2, driver r32p1, v0.12.0 (issue 179)   66 of 262,144 pixels,
 *                                                     252 a million
 *   Mali-G31, driver g29p1, v0.12.5 (issue 253)       624 of 229,376,
 *                                                     2,720 a million
 * At 500 a million (v0.11.17 to v0.12.6: about 50 times the host's 9) the
 * G31's check failed on the share alone ("the gate failed: 624 of 229376
 * pixels differ, the largest by 2 levels, 0 wide, no 2 x 2 block") and the
 * native draw was off for its runs.  A pixel within the levels is not a
 * visible difference by itself; the share guards against a drift over
 * the whole picture (a level everywhere), which 1 pixel in 200 is not.  So
 * the share is about twice the largest a device has measured. */
#define RD_NATIVE_GATE_LEVELS 2u
#define RD_NATIVE_GATE_WIDE_PPM 10u
#define RD_NATIVE_GATE_WIDE_MIN 4u
#define RD_NATIVE_GATE_ANY_PPM 5000u
#define RD_NATIVE_GATE_SHOWN_WIDE 0u

/* The gate on two RGBA8 pictures of w x h texels (row stride bytes): the
 * pixels that differ, the largest channel difference, the wide pixels
 * (beyond RD_NATIVE_GATE_LEVELS), whether a 2 x 2 block of them is wide, and
 * whether the gate holds (tools/png_dirs_diff.py --gate's rule with the
 * header's numbers) */
typedef struct RdNativeGate {
    uint64_t pixels, differ, wide;
    uint32_t largest;
    /* holds: the work targets' rule; holdsShown: the shown targets' (at
       most RD_NATIVE_GATE_SHOWN_WIDE wide pixels, the same share) */
    bool block, holds, holdsShown;
} RdNativeGate;

bool rd_native_gate(const uint8_t *a, const uint8_t *b, uint32_t w, uint32_t h, uint32_t stride,
                    RdNativeGate *out);

/* The path's own start-up check (rd_native_selftest.c, run by
 * rd_vuprepass_selftest after the other attempts' checks, with them held
 * off): a frame of prelit meshes (codes 34, 32 inside the region window and
 * 36 crossing its clip window, opaque, blended, textured and Gouraud, then a
 * depth probe) on SCENE at its real size and scale, replayed through the
 * reference path and through the native draw, SCENE read back after each
 * and held to the gate; the native replay must draw every case natively and
 * the reference replay none.  Its verdict:
 *   rd: native draw: on (start-up check: N draws native, K in the marks
 *     form, L lit, S skinned, G grid, the gate held: P of M pixels differ, the largest by D levels, W
 *     wide, no 2 x 2 block, O where the later triangles' order differs) on
 *     SCENE WxH at TWxTH texels in T ms
 *   rd: native draw: off for the run (start-up check: <why>: P of M pixels
 *     differ, the largest by D levels, W wide[, a 2 x 2 block]) ...
 * A run the tests' ICO_RD_NATIVE_DRAW=1 forces keeps the path on whatever
 * the check says (its line says so); the check fails where O is not 0 (the
 * later case: a quad's second triangulation over its first, rd_native_selftest.c);
 * a run that turned it on otherwise (the
 * build's default, a device-table row, the tests' ICO_RD_NATIVE_DRAW=held) holds
 * every native draw (RD_NATIVE_NO_HELD)
 * until the check passes, and turns only the native path off when it fails
 * or does not run.  Without the tests' word the path is asked for by the
 * device table's NATIVE_DRAW (the row mali, Arm's GPUs under Vulkan) and
 * else by the build's default, on on every device in a release and a
 * release candidate alike (the owner's ruling of 2026-12-02); a start
 * after a lost one (ICO_LOSS_ROW) draws without it; the attempt ledger's
 * row ICO_ATT_NATIVE_DRAW says which and counts its draws.
 * ICO_RD_NATIVE_SELFTEST_SABOTAGE=missing (tests): the native replay leaves
 * one case out, so the gate must fail. */
struct RdTargetRec;
void rd__native_selftest(struct RdTargetRec *t);
void rd__native_selftest_skip(const char *why);
/* the start-up check drawn and judged as rd__native_selftest draws it, its
   words ("passed: ..." or "failed: <why>: ...") into out, no verdict given
   and nothing of the path's state changed (the lean entries' two-way
   start-up line, rd_vu_lean.c); false where it did not run */
bool rd__native_selftest_probe(struct RdTargetRec *t, char *out, size_t cap);
/* the check's replays: 0 none, 1 the reference replay (every native draw
   held), 2 the native replay (drawn natively although a self-test runs) */
int rd__native_self(void);
/* the native path held until its check passes (a run not forced) */
bool rd__native_held(void);
/* the check's own (rd_native_selftest.c): its replays' state, whether the
   env word forced the path, the verdict (a run not forced: unheld, or off
   for the run), the native draws made since the start */
void rd__native_self_set(int self);
bool rd__native_forced(void);
void rd__native_verdict(bool pass, const char *why);
uint64_t rd__native_drawn_total(void);
uint64_t rd__native_marks_total(void); /* of them, in the marks form */
/* the refusals so far by why (RD_NATIVE_NO_*), and those since a copy as
   "why N, ..." (the check's reason when a case is not drawn natively) */
void rd__native_refused_copy(uint64_t *out); /* RD_NATIVE_NO_N values */
size_t rd__native_refused_since(const uint64_t *before, char *out, size_t cap);
uint64_t rd__native_kind_total(int kind); /* of them, of a kind (RD_NATIVE_KIND_*) */
/* the run's counts started again (after the check's own replays) */
void rd__native_counts_reset(void);

/* the env word: off, count, on (read once) */
enum { RD_NATIVE_DRAW_OFF = 0, RD_NATIVE_DRAW_COUNT = 1, RD_NATIVE_DRAW_ON = 2 };

int rd_native_draw_mode(void);
/* mode on: vu_native_prelit_vs is made at the start (rd_replay.c) */
bool rd_native_draw_on(void);

/* why a draw of a prelit mesh command keeps the reference path */
enum {
    RD_NATIVE_NO_REGION = 0, /* code 32 without the proof every vertex is inside */
    RD_NATIVE_NO_MARKS,      /* no mesh, or its batches not known */
    RD_NATIVE_NO_SELFTEST,   /* a start-up self-test's replay */
    RD_NATIVE_NO_HELD,       /* held until its own start-up check passes (rd__native_selftest) */
    RD_NATIVE_NO_GATHER,     /* the pipelines' gathering */
    RD_NATIVE_NO_WINDOW,     /* the loss bisect's window */
    RD_NATIVE_NO_SKIN,       /* the skin check's draws */
    RD_NATIVE_NO_FUSED,      /* a fused scissor pair's kick outside the exact cut form */
    RD_NATIVE_NO_PROBE,      /* a probe draw (the tests' probe output) */
    RD_NATIVE_NO_PASS,       /* a pass's pixel shader or destination read has no no-planes build */
    RD_NATIVE_NO_PIPE,       /* a pipeline of the native vertex shader not made */
    RD_NATIVE_NO_LATE,       /* its mesh (or the grids) refused late before: kept in the pre-pass */
    /* code 36 whose cut triangles the reference draws apart from the native
       draw beyond the gate (rd__native_cut_verdict): */
    RD_NATIVE_NO_CUT,         /* cut-blend: a blending material whose blend depends on order */
    RD_NATIVE_NO_CUT_VALPHA,  /* cut-vertex-alpha: the vertices' As past the bound */
    RD_NATIVE_NO_CUT_TALPHA,  /* cut-texel-alpha: the texels' As past it (or not known) */
    RD_NATIVE_NO_CUT_FORMULA, /* cut-formula: a non-blending material whose ALPHA is not a lerp */
    RD_NATIVE_NO_MAX,         /* past ICO_RD_NATIVE_DRAW_MAX */
    RD_NATIVE_NO_N
};

const char *rd__native_refusal_name(int why);

/* A taken command's form: the mesh's own list through vu_native_prelit_vs
 * (no marks), its shared list through it (hide marks: a hidden triangle's
 * values one, zero area), or the marks form: the mesh's own list through
 * vu_native_prelit_marks_vs, every value one corner of one triangle, which
 * reads the triangle's marks (hidden: culled; later: the reference's depth
 * bias of its three GS vertices, vu_later_bias) */
enum { RD_NATIVE_FORM_OWN = 0, RD_NATIVE_FORM_SHARED, RD_NATIVE_FORM_MARKS, RD_NATIVE_FORM_CUT };

/* Code 36's forms (rd_replay_vu.c vuNativeVerdictSt), beside the list's:
 *   - RD_NATIVE_FORM_UNCUT (a bit on the form): every vertex of the
 *     command's mesh proved inside the clip window (rd__native_scissor_proof),
 *     so no triangle has a clip flag and the reference kicks every one at
 *     its GS position: the command is drawn once, every corner at its GS
 *     position (vu_native_common.hlsli VU_NATIVE_EXACT), whatever its
 *     material and As;
 *   - RD_NATIVE_FORM_CUT, the exact cut form: where neither that nor the
 *     cut rule (rd__native_cut_verdict) holds, the reference's own two draws
 *     a batch (the cut draw under the fans' state, then the kick draw under
 *     the state rd_replay_vu.c vuFuseVerdict gives it), each drawn natively
 *     through the marks form on the mesh's own list: each corner evaluates
 *     its two neighbours' clip flags (rd__native_cut_others, VU memory
 *     20..23 times (pos, pos.w)) and gives its triangle the reference's
 *     verdict (rd__native_cut_fate), so a triangle is drawn by the draw that
 *     draws it in the reference, at the reference's positions (a kicked one
 *     at its GS position, a cut one at its corner-cut position), and a
 *     fused kick's pixels unblended (the plane distance -1, as
 *     vu_fused_out); taken where the draws' pipelines are in the start-up
 *     set (no DATE, a Z test other than ALWAYS) and no destination read
 *     goes through storage.  It costs three invocations a triangle in each
 *     of the two draws (six a triangle), each with two more clip products;
 *     its index list is the reference's (the mesh's own), its pipelines the
 *     reference's states with the marks form's vertex shader: no key is
 *     added. */
#define RD_NATIVE_FORM_MASK 3u
#define RD_NATIVE_FORM_UNCUT 16u

/* Whether no vertex inside box b (its pos.w range too, and 1) has a clip
   flag under code 36's clip matrix c (VU memory 20..23: vu_common.hlsli
   vu_clipw of c[0] x + c[1] y + c[2] z + c[3] w): w above 0 and |x|, |y|,
   |z| at most w at every corner of the box, each clear of the shader's float
   tolerance (RD_VIS_TOL of the sum of the absolute products, as the other
   proofs).  The clip position is linear in the position, so the corners
   bound every vertex.  False when anything is not finite or the box is
   empty or inverted. */
bool rd__native_scissor_proof(const float (*c)[4], const struct RdVisBox *b);

/* The exact cut form's triangle (kick - 2, kick - 1, kick), seen from its
   corner (0..2): the two other vertices (vu_native_common.hlsli
   vu_native_cut_fate's), and its fate in a draw of flags drawFlags (vu_draw.z:
   ICO_VU_CUT_ONLY, ICO_VU_KICK_ONLY) from its three clip flags: the
   reference's (vu_common.hlsli vu_triangle_out_pos, VU_CLIP_SCISSOR: cut
   where any corner has a flag, rejected where all three share one) */
enum { RD_NATIVE_CUT_NONE = 0, RD_NATIVE_CUT_KICKED, RD_NATIVE_CUT_CUT };

void rd__native_cut_others(uint32_t kick, uint32_t corner, uint32_t out[2]);
int rd__native_cut_fate(uint32_t f0, uint32_t f1, uint32_t f2, uint32_t drawFlags);

/* A command's verdict before its draws (rd_replay_vu.c doVuDraw): -1 when
 * the native draw takes it, else why not (RD_NATIVE_NO_REGION, _MARKS).  mem: the command's VU
 * memory (VuCB.mem, 16..19 the model to GS screen matrix), drawFlags its
 * vu_draw.z, clip its clip mode (RD_VU_CLIP_*), chain its RDC_MESH b[5];
 * batches first .. last - 1 over the list's [firstIndex, end).  *form: the
 * list and vertex shader (RD_NATIVE_FORM_*), *saved the vertex invocations
 * the shared list's values save on the draw (0 for the mesh's own list). */
int rd__native_command(uint32_t id, const struct RdMeshRec *m, const float (*mem)[4],
                       uint32_t drawFlags, uint32_t clip, uint32_t chain, uint32_t first,
                       uint32_t last, uint32_t firstIndex, uint32_t end, int *form,
                       uint32_t *saved);

/* Whether every vertex inside box b keeps the region test's inside under h =
 * m[0] x + m[1] y + m[2] z + m[3] (VU memory 16..19, w = 1: codes 32 and 34;
 * vu_common.hlsli vu_inside with VU_LO0 and VU_HI4094): 0 < X, Y < 4094
 * after the divide and 0 < w < 16777214, each with the float tolerance of
 * the shader's h (rd_vis.h RD_VIS_TOL, as the culler's proofs) and the
 * divide's rounding (a quarter GS pixel) clear of the bound.  h is linear in
 * the position, so the box's eight corners bound every vertex.  False when
 * anything is not finite or the box is empty or inverted. */
bool rd__native_region_proof(const float (*m)[4], const struct RdVisBox *b);

/* The same for a skinned command (vu_skin.hlsl vu_skin_vertex: the blend of
 * two bones' points, then VU memory 4..7, the region test against memory 0
 * and 1): every used bone slot's box (rd_vis.h RdVisSkin) through its bone
 * (VuBoneCB from qword 0, boneQw qwords) and then memory 4..7, eight
 * corners a slot; weights in [0, 1] put a vertex's blended point on the
 * segment between its two bones' points, so the corners bound it (the
 * weights' sum off 1 by the bound's emax widens the tolerance).  False when
 * the bound is refused, a bone the slots read is not in the block or not
 * finite, or any corner misses the bounds. */
struct RdVisSkin;
bool rd__native_skin_proof(const float (*mem)[4], const float (*bones)[4], uint32_t boneQw,
                           const struct RdVisSkin *s);

/* A grid command's verdict (mesh, RD_PROG_GRID*: the payload's stream, per
 * strip its three header qwords, stripLen vertices of qpv qwords and
 * MSCNT): -1 taken, else RD_NATIVE_NO_REGION.  Under the camera rule a grid
 * is two-sided (ICO_VU_CAMERA with ICO_VU_TWO_SIDED in drawFlags): every
 * triangle its region rule drops is drawn clipped, so the GPU's clipping is
 * the whole rule and no proof is needed; else every vertex proved inside
 * the region window under memory 16..19 (rd_vis.h rd__vis_grid_box, then
 * rd__native_region_proof). */
int rd__native_grid_command(uint32_t drawFlags, const float (*mem)[4], const float (*stream)[4],
                            uint32_t streamQw, uint32_t strips, uint32_t stripLen, uint32_t qpv);

/* Code 36's cut triangles (review M6, narrowed): whether the batch drawn
 * once holds the gate.  The reference draws a code 36 batch's cut triangles
 * first under the fans' state (PRIM 0x5D, ABE on) and then its kicked ones;
 * drawn once, the batch is in strip order, under the material's own state.
 * Where this refuses, the command takes the exact cut form
 * (RD_NATIVE_FORM_CUT) where it can, else keeps the reference.
 *   - A blending material (abe): the blend is the material's in both; only
 *     the order of the command's overlapping triangles changes, which shows
 *     unless the blend is order-free and nothing else depends on the order:
 *     Cs*As + Cd, Cs*FIX + Cd, Cd - Cs*As, Cd - Cs*FIX (sums and differences,
 *     clamped at 0 and 255 at every step: min(min(d + a, 255) + b, 255) =
 *     min(d + a + b, 255)) are, with Z write off (zwrite: with it on, which
 *     of two overlapping triangles passes the Z test depends on which came
 *     first); the lerps are not (RD_NATIVE_NO_CUT, "cut-blend").
 *   - A non-blending material: the reference blends its cut triangles by
 *     the ALPHA register's formula, the native draw writes Cs.  For the lerp
 *     (Cs - Cd) As >> 7 + Cd the difference at As is
 *     max over d = Cs - Cd in -255..255 of |floor(d As / 128) - d|
 *     (rd__native_lerp_worst): 2 at As 127 (d 255: 32385 >> 7 = 253), 0 at
 *     128, 2 at 129, 4 at 126 and at 130 (measured over every d).  The gate's 2 levels
 *     (RD_NATIVE_GATE_LEVELS) so allow As 127 to 129 and nothing else: a
 *     vertex alpha of 127 (the prelit colours') draws within the gate.
 *     The As range is the draw's (rd_alpha_plan.c rd__alpha_range_of_draw:
 *     the vertices' span, widened a level where they differ, modulated by
 *     the texture's scanned alpha range, computed once a texture), cut to
 *     the values the draw's alpha test lets through where a failing pixel
 *     is discarded (ATE, AFAIL KEEP, GEQUAL or GREATER AREF).  Past the
 *     bound by the vertices alone: "cut-vertex-alpha"; by the texels (or a
 *     texture whose alpha is not known): "cut-texel-alpha"; another
 *     formula (Cs*As + Cd on an opaque material: Cd added): "cut-formula".
 * -1 where the native draw holds the gate on the command's cut triangles,
 * else the refusal.
 * rd__native_lerp_worst is the maximum of rd__native_lerp_worst_one (the
 * loop over every d at one As) over As in asLo .. min(asHi, 255), 0 for an
 * empty range, from its closed form (rd_native.c lerpWorstAt: 255 at As 0,
 * else 2 |As - 128|, at the range's two ends, where the loop form took up
 * to 130,816 steps a call, once or
 * twice for each code 36 command the scissor proof does not take, every
 * picture); rd__native_lerp_take hands over the look-ups and the steps the
 * loop form would have taken since the last take, then zeroes them (render
 * thread: the walk's CPU counts, rd_cmd_skip.h). */
uint32_t rd__native_lerp_worst(uint32_t asLo, uint32_t asHi);
uint32_t rd__native_lerp_worst_one(uint32_t as);
void rd__native_lerp_take(uint64_t *asks, uint64_t *steps);
int rd__native_cut_verdict(bool abe, uint8_t blend, uint8_t asLo, uint8_t asHi, uint8_t vLo,
                           uint8_t vHi, bool ate, uint8_t atst, uint8_t aref, uint8_t afail,
                           bool zwrite);

/* Code 36 under one plan already (the cut's plan the kick's: the state's
 * ABE on, or the cut planned opaque), drawn in one draw in strip order: a
 * cut triangle drawn after an earlier kicked one the reference draws after
 * it (second review M3).  True where that order cannot show: a blending
 * material whose blend is one of rd__native_cut_verdict's order-free sums
 * and differences with Z write off; a non-blending one with Z write on (the
 * Z test orders overlapping triangles: only an exact tie of two of the
 * command's triangles, a coplanar overlap, still follows the order).  Else
 * the command takes the two-draw form. */
bool rd__native_one_plan_free(bool abe, uint8_t blend, bool zwrite);

/* The alpha-test split over several batches (second review M2).  The split
 * (rd_pipeline.c rd__plan_screen_draw's alpha test; rd_alpha_plan.c cuts it
 * to the draw's As range): pass A the fragments that pass ATST against
 * AREF, with the state's Z write; pass B the failing ones, AFAIL FB_ONLY
 * (colour, no Z write; RGB_ONLY: RGB, no Z).  With Z write off the alpha
 * merge makes it one draw, so a split has Z write on.  The reference draws
 * A, B a batch; a draw over the batches j..k (code 36 proved uncut, a run,
 * the one fused draw) draws A over all, then B over all.  B writes no Z, so
 * every A meets the same Z in both orders and the A survivors and the final
 * Z (Zf) are the same.  At a pixel whose reference last writer is a B, or
 * nothing, both orders agree (that B passed against Zf, every later B
 * failed against it).  They differ exactly where the reference's last
 * writer is a passing fragment of batch j and a failing fragment of an
 * earlier batch i < j of the same draw lies at Zf or nearer (GEQUAL: depth
 * at or above Zf, GREATER: above): the joined order shows that failing
 * fragment, the reference the passing one.  Without blending (the kick's
 * plan) the failing fragment is written whole, so the difference is the
 * whole colour difference of the two texels, with no bound in the failing
 * alpha; blended (a lerp), the failing fragment's As (at most AREF) scales
 * it: floor((Cb - Ca) As / 128) to a level.  Exact by proof, counted as
 * such: a draw of one batch, or a draw whose As range has no failing value
 * (pass B draws nothing).  RD_NATIVE_SPLIT_*: a split command joined exact
 * by proof, joined (looks the same: the gate and the start-up check judge
 * it), or drawn a batch at a time (the tests' ICO_RD_NATIVE_SPLIT_EXACT=1). */
enum {
    RD_NATIVE_SPLIT_PROOF = 0,
    RD_NATIVE_SPLIT_JOINED,
    RD_NATIVE_SPLIT_BATCH,
    RD_NATIVE_SPLIT_N
};

void rd__native_split(int how);
/* Code 36 under one plan whose order can show (second review M3; the
 * blend not one of rd__native_one_plan_free's), drawn in one draw in strip
 * order by default (looks the same).  The reference draws a batch's cut
 * triangles, then its kicked ones; the one draw keeps strip order, so they
 * differ only where a cut triangle C and a kicked triangle K of the same
 * batch, K before C in the strip, cover a pixel and the blend depends on
 * order (an earlier batch's kicks come before a later batch's cuts in
 * both).  Under the lerp with Z write off the reference gives
 * K Ak + (C Ac + D (1 - Ac)) (1 - Ak) and the one draw
 * C Ac + (K Ak + D (1 - Ak)) (1 - Ac): they differ by Ak Ac (K - C) / 128^2
 * of the 0..255 range, to a level each step; with Z write on and C nearer
 * the reference shows lerp(C, D) (K then fails Z) and the one draw
 * lerp(C, lerp(K, D)): (128 - Ac) Ak / 128^2 of (K - D); with K nearer
 * both show K's blend over what passed before it, equal unless C passed
 * first in the strip.  Z write on never makes it exact: two triangles at one
 * depth (GEQUAL) both pass in either order.  Exact by proof: a command none
 * of whose batches has a cut triangle this picture (every batch proved
 * uncut, rd__native_scissor_proof).  RD_NATIVE_SPLIT_PROOF, _JOINED count
 * them (the line's "one plan's order"); ICO_RD_NATIVE_TWICE=1 draws them
 * by the two-draw form (rd_native_ab's twice runs). */
void rd__native_order(int how);
/* the start-up check's blend order case: rd__native_lerp_order_worst with
   the kick blended too (the one plan: the kick K' = lerp(K, b) under As), in
   the GS's arithmetic (48); the check holds the case to the larger of this
   and its form in the blend's rounding it measures (rd_native_round.h
   rd__blend_round_bounds: 48 where the native draw rounds down, 49 to
   nearest, 50 within a level) */
uint32_t rd__native_lerp_blend_order_worst(uint32_t ctLo, uint32_t ctHi, uint32_t kv, uint32_t cv,
                                           uint32_t as, uint32_t b);
/* whether pass B of a split draws nothing: no As in [asLo, asHi] fails ATST
   against aref (GREATER: As <= aref fails; GEQUAL: As < aref; another test
   not proved) */
bool rd__native_split_b_empty(uint8_t atst, uint8_t aref, uint8_t asLo, uint8_t asHi);
/* the joined order's (and the one fused draw's) worst difference on a pixel
   where a lerp at As of colour C over K is drawn instead of over B, for every
   texel channel Ct in ctLo..ctHi under the texture function's modulate:
   K = min(255, Ct kv >> 7), C = min(255, Ct cv >> 7), each side the GS's
   floor((C - D) As >> 7) + D: the start-up check's order case's bound */
uint32_t rd__native_lerp_order_worst(uint32_t ctLo, uint32_t ctHi, uint32_t kv, uint32_t cv,
                                     uint32_t as, uint32_t b);

/* the no-planes build of a VU draw's pixel shader id (RD_FS_VU and
 * RD_FS_VU_TEXA to their twins, the twins to themselves), RD_NATIVE_FS_NONE
 * for any other */
#define RD_NATIVE_FS_NONE 0xFFu
uint8_t rd__native_fs(uint8_t fs);

/* the draws' counts (the replay's thread):
 *   rd__native_take: a draw the native path would take, under the
 *     _MAX limit (false past it, counted; the last one taken logged with
 *     its place: replay, pass, list, mesh, triangles, and its vertex
 *     shader, which names the form);
 *   rd__native_drawn: one drawn natively, its triangles, index values,
 *     vertex invocations at most (values less the shared list's saving) and
 *     the uniform bytes it uploaded (its VuCB); joined: a code 36 command
 *     drawn once (under =count: one of its kick draws, a batch);
 *   rd__native_counted: under =count, one the reference drew that the
 *     native path would have taken, the same and the reference's own
 *     vertex invocations at most;
 *   rd__native_refuse: one kept on the reference path, why;
 *   rd__native_cpu: the render thread's time in the native path's
 *     decisions (the command's form, the draw's keys), one draw's or
 *     command's; rd__native_pipe_ms the time in the native keys' pipeline
 *     lookups (a first use makes the pipeline; the game's start-up set
 *     holds them), not a decision;
 *   rd__native_list_made: a shared list made for a code 32 mesh only
 *     because the native path is on (its bytes, uploaded once) */
bool rd__native_take(uint32_t pass, int list, const char *mesh, uint32_t tris, const char *vs);
void rd__native_drawn(bool joined, uint32_t tris, uint32_t values, uint32_t invocations,
                      uint32_t uniformBytes);
void rd__native_counted(bool joined, uint32_t tris, uint32_t values, uint32_t invocations);
/* a draw drawn (or under =count counted) in the marks form, its triangles
   and vertex invocations (its values: every one a corner of its own) */
void rd__native_marks(bool lit, uint32_t tris, uint32_t invocations);
/* the exact cut form's (RD_NATIVE_FORM_CUT): a command drawn (or counted)
   in it, a command drawn once because it was proved uncut
   (RD_NATIVE_FORM_UNCUT); one of its draws drawn or counted (cut: the cut
   draw, else the kick draw), its triangles and vertex invocations; the
   form's draws since the start (the start-up check's) */
void rd__native_cut_command(bool uncut);
void rd__native_cut_draw(bool cut, uint32_t tris, uint32_t invocations);
uint64_t rd__native_cut_total(void);

/* code 36 by form (the line's "code 36 by form" part), per command and
   picture: RD_NATIVE_C36_PROVED no vertex with a clip flag (the command, or
   a run of its batches in the two-draw form: drawn once at their GS
   positions), _ONCE drawn once within the gate (rd__native_cut_verdict),
   _FUSED the one fused draw (the command's runs of batches in strip order
   under the fans' state, cut triangles blended, kicked ones unblended,
   rejected ones culled: rd_replay_vu.c doVuDraw, where vuNativeFuseVerdict
   fuses the pair; not an order-dependent one plan; with
   more cut passes than kick passes its batches proved uncut drawn apart),
   _TWICE the two-draw form (each batch's cut and kick draws), _KEPT
   kept on the reference; rd__native_c36_command counts a command,
   rd__native_c36_batches a form's batches, rd__native_c36_draw a draw's
   triangles and vertex invocations */
enum {
    RD_NATIVE_C36_NONE = 0,
    RD_NATIVE_C36_PROVED,
    RD_NATIVE_C36_ONCE,
    RD_NATIVE_C36_FUSED,
    RD_NATIVE_C36_TWICE,
    RD_NATIVE_C36_KEPT,
    RD_NATIVE_C36_N
};

void rd__native_c36_command(int form);

/* the one fused draw's verdict on an exact cut form command (the line's
   "the one fused draw's verdicts" part): taken marked (its kicks unblended
   under the fans' state), taken under one plan (no mark), refused for a
   velocity draw, or refused by vuFuseVerdict's reason (RD_NATIVE_FUSE_REASON
   + RD_VU_FUSE_*: off, build, passes, dst, blend, planes, plans) */
enum {
    RD_NATIVE_FUSE_MARKED = 0,
    RD_NATIVE_FUSE_SAME,
    RD_NATIVE_FUSE_VELOCITY,
    RD_NATIVE_FUSE_REASON,
    /* refused under the tests' words (second review): a split plan under
       ICO_RD_NATIVE_SPLIT_EXACT=1 (M2), every command under
       ICO_RD_NATIVE_TWICE=1 (M4) */
    RD_NATIVE_FUSE_SPLIT = RD_NATIVE_FUSE_REASON + 7,
    RD_NATIVE_FUSE_FORCED,
    RD_NATIVE_FUSE_N
};

void rd__native_fuse_why(int why);

/* The one fused draw's proof on a code 36 command's planned passes (the
 * cut's under the fans' state, cut[0..nc), the kick's under its own,
 * kick[0..nk), not equal: rd_replay_vu.c vuNativeFuseVerdict), its kicked
 * triangles drawn under the cut's passes with the unblended mark: -1 where
 * each kick pass writes what its own does, else the reason (rd.h
 * RD_VU_FUSE_*).  It is vuFuseVerdict's proof pass by pass: a native draw
 * keeps the two-pass plan (no one-pass blend, so its unfusing does not
 * apply), and the alpha test's split pair (ATE with AFAIL FB_ONLY and Z
 * write: the passing fragments' pass, then the failing ones') fuses pass by
 * pass, where the reference fuses one pass alone (on the host's Arm fakes it
 * refused every split command: "passes").  Without dual-source blending a
 * one-pass cut split into its colour and alpha passes is joined as
 * vuNoDualJoin does; a split cut of more passes is refused (passes); DATE
 * through the stencil bit (dateSt) or a destination read other than the
 * attachment read under GS state as shader data (dst); a blend other than a
 * lerp or Cd*FIX + Cs (blend); a pixel shader without a no-planes twin or a
 * clip plane (planes); plans that differ in more than the blend (plans).
 * blendFix: the state's FIX (the kick's plan normalised with ABE off). */
struct RdDrawPass;
int rd__native_fuse_passes(const struct RdDrawPass *cut, int nc, const struct RdDrawPass *kick,
                           int nk, bool dateSt, uint8_t blendFix);
uint64_t rd__native_c36_total(int form); /* a form's commands since the start */
void rd__native_c36_batches(int form, uint32_t batches);
void rd__native_c36_draw(int form, uint32_t tris, uint32_t invocations);

/* the geometry kinds: prelit (normal_c), lit (normal_l), skinned (cluster),
   grid (the payload meshes) */
enum {
    RD_NATIVE_KIND_PRELIT = 0,
    RD_NATIVE_KIND_LIT,
    RD_NATIVE_KIND_SKIN,
    RD_NATIVE_KIND_GRID,
    RD_NATIVE_KIND_N
};

/* a draw drawn (or counted) of a kind; a command of a kind seen (every VU
   mesh, skinned and grid command while the path is on or counted, whether
   the path takes it or not) */
void rd__native_kind(int kind, uint32_t tris, uint32_t invocations);
void rd__native_seen(int kind);
void rd__native_refuse(int why, int kind, uint32_t tris);
/* a late refusal: a draw refused after its command was left out of the
   vertex pre-pass (drawn through the program's own entry); the run's line
   counts them by why ("| L late refusals (why N, ...)"), and the tests
   hold them to 0 */
void rd__native_late(int why);
/* second review M6: a command of the one fused draw whose cut plan has more
   passes than its kick plan (no dual-source blending: the cut's colour and
   alpha passes against the kick's one), its batches proved uncut drawn apart
   under the kick's own passes (uncutBatches), and the triangles still drawn
   through the cut's passes in fused runs (tris) */
void rd__native_extra(uint32_t uncutBatches, uint32_t tris);
/* second review H1: a pipeline made after the start-up set (rd_pipeline.c
   rd__get_pipeline's first use) while the native path draws, vs its vertex
   shader (a reference VU entry or not); M1: a native pass through the
   attachment read (GS state as shader data), texa its fs vu_texa_np_ps */
void rd__native_made_in_play(uint8_t vs, uint8_t fs, uint8_t msaa, uint8_t blend, uint8_t zwrite);
/* the pipelines the 10 s line names by their shaders ("vu_merge_main_vs +
   vu_ps 4 samples blend 12 zwrite 0"), the first of the run */
#define RD_NATIVE_MADE_NAMED 8u
void rd__native_att_pass(bool texa);
/* a command's verdict: computed (true) or reused from the pre-pass's
   (false); the line's "| verdicts: C computed, R reused" (review L7) */
void rd__native_verdict_note(bool computed);

/* What the pre-pass still records (rd_replay_vu.c vuPrepassRun: every
 * entry it keeps, a replay), by kind (RD_NATIVE_KIND_* and
 * RD_NATIVE_LEFT_PARTICLES) and by why the native draw did not take it
 * (RD_NATIVE_LEFT_*, or a refusal RD_NATIVE_NO_* at RD_NATIVE_LEFT_NO +
 * why): its vertices. */
enum {
    RD_NATIVE_LEFT_PARTICLES = RD_NATIVE_KIND_N, /* a kind the path has no form of */
    RD_NATIVE_LEFT_KINDS
};

enum {
    RD_NATIVE_LEFT_VELOCITY = 0, /* its velocity is the record's */
    RD_NATIVE_LEFT_HELD,         /* a moment that holds the native draw (self-test, gathering) */
    RD_NATIVE_LEFT_COUNTED,      /* the reference run (=count): every draw as it is */
    RD_NATIVE_LEFT_PROGRAM,      /* not a program the path draws (the particles) */
    RD_NATIVE_LEFT_NO,           /* from here: RD_NATIVE_NO_* (the verdict's refusal) */
    RD_NATIVE_LEFT_WHYS = RD_NATIVE_LEFT_NO + RD_NATIVE_NO_N
};

void rd__native_left(int kind, int why, uint32_t vertices);
void rd__native_cpu(double ms);
void rd__native_pipe_ms(double ms);
void rd__native_list_made(uint64_t bytes);
/* the vertex pre-pass's work (both runs, so the line shows what the native
 * draw removes): rd__native_prepass a replay's recorded entries, their
 * vertices and record bytes (the slots' planes); rd__native_prepass_left a
 * command left out of it for the native draw, its vertices;
 * rd__native_dispatch one record dispatch of its points (rd_vu_record.c
 * rd__replay_dispatch) */
void rd__native_prepass(uint32_t entries, uint64_t vertices, uint64_t bytes);
void rd__native_prepass_left(uint32_t vertices);
void rd__native_dispatch(uint32_t points);

/* the run's line (rd_replay_tool --stats; no semicolons: the tests' scripts
 * read the line as a CMake string):
 *   native draw: on: D draws of mesh commands over R replays from the
 *   meshes' own streams: T triangles submitted, V index values, I vertex
 *   invocations at most, 36 varying bytes a vertex (148 on the reference) |
 *   J code 36 commands drawn once (the reference's cut and kick draws of
 *   every batch) | X code 36 commands in the exact cut form (XC cut draws
 *   and XK kick draws, XT triangles, XI vertex invocations, each corner
 *   reading its two neighbours' clip flags), XU proved uncut (every vertex
 *   inside the clip window: drawn once at its GS positions) | F draws in
 *   the marks form (FT triangles, FI vertex
 *   invocations, each reading its hide and later marks:
 *   vu_native_prelit_marks_vs FW SPIR-V words) | by kind (draws,
 *   triangles, vertex invocations): prelit D T I, lit D T I, skinned D T I,
 *   grid D T I | the lit kind: IM vertex invocations in the marks form,
 *   vu_native_lit_vs W SPIR-V words, vu_native_lit_marks_vs W, vu_lit_vs W
 *   | the skinned kind: vu_native_skin_vs W SPIR-V words, vu_skin_vs W |
 *   the grid kind: vu_native_grid_vs W SPIR-V words, vu_grid_vs W |
 *   commands seen by kind: prelit A, lit B, skinned C, grid G | the
 *   pre-pass E entries, PV vertices, PB record bytes, PD
 *   dispatches of PP points a replay, LC commands and LV vertices left out
 *   for the native draw | 0
 *   stream or index bytes uploaded a picture (U bytes of VuCB), L shared
 *   lists made for it (B bytes once) | vu_native_prelit_vs W SPIR-V words
 *   (vu_main_vs M, vu_merge_main_vs G, vu_prelit_vs P) | K draws kept on the
 *   reference path (why N, ...) | the decisions C ms of the render thread a
 *   replay, N ns a draw | its pipeline lookups P ms a replay (first uses
 *   make them) | the pre-pass left a replay: K E entries V vertices (why E
 *   V, ...), ... | kept on the reference path: K D draws T triangles (why D
 *   T, ...), ... (K a kind: prelit, lit, skinned, grid, and particles in the
 *   pre-pass; why velocity, held, counted, program or a refusal's name;
 *   "nothing" where none)
 * or under =count
 *   native draw: counted: D draws of mesh commands over R replays
 *   through the reference path: T triangles submitted, V index values, I
 *   vertex invocations at most, 148 varying bytes a vertex | J code 36
 *   batches the native path draws once | X code 36 commands in the exact
 *   cut form (...) | F draws in the marks form (...) |
 *   the pre-pass E entries, PV
 *   vertices, PB record bytes, PD dispatches of PP points a replay | K draws
 *   the native path keeps
 *   (why N, ...)
 * (off: "native draw: off"); both end with the arena's rewrites
 * (rd_arena_guard.h rd__arena_text: " | the arena's rewrites: N meshes
 * written again, F into a fresh range (...), 0 in place over a range a
 * picture not yet past its frame slot's fence drew (...); spans retired and
 * not yet free at most P KB; R meshes drawn from the upload ring ...") */
size_t rd_native_draw_stats_text(char *out, size_t cap);

/* The native draw against the reference in play (docs/port/NATIVE_DRAW.md,
 * "The live check against the reference"; release candidates' live check
 * and bench, rd_bench_live.c, rd_bench.c; nothing in play calls these):
 *   rd__native_hold_only  only the commands whose payload offsets are in
 *                         allowed (n of them; 0: none) draw natively, every
 *                         other is refused RD_NATIVE_NO_HELD at its verdict
 *                         (rd_replay_vu.c vuNativeVerdict: before the
 *                         pre-pass's exclusion, so never a late refusal);
 *                         n < 0 every command again.  false: no memory
 *   rd__native_cmd_held   whether that command is held now
 *   rd__native_bench_on   1 the path on for the bench where it is off
 *                         (not by the loss ladder, its modules made): 1 when
 *                         it is on then; -1 back to what it was
 *   rd__native_bench_can_on  whether the bench may turn it on
 *   rd__native_fault      the tests' fault (ICO_RD_NATIVE_FAULT=N): a
 *                         native draw of N triangles or more draws nothing
 *                         (rd_replay_vu.c vuDraw), outside the start-up check
 *   rd__native_fault_frames  the flicker watch's test (rd_bench_live.h,
 *                         ICO_RD_LIVE_FLICK=fault): the same fault at tris
 *                         triangles in the replays of frames first..last
 *                         alone (a bench replay's number less its base, so
 *                         a quiet redraw of such a frame draws it wrong too:
 *                         the frame carries the fault); tris 0 off
 *   rd__native_seen_*     the native draws taken since the reset: their
 *                         count and triangles, the first's mesh and vertex
 *                         shader, the last kind, code 36's forms (bits)
 *   rd__native_frame_cmds the payload offsets of f's commands the path asks
 *                         for, in the lists' order (at most max kept; the
 *                         count)
 *   rd__native_cmd_words  "list 0 command 12, sinkan_a_model (skinned),
 *                         code 20 (clip mode 0), batches 4 from 0" */
typedef struct RdNativeSeen {
    uint32_t takes, tris, c36; /* c36: bit RD_NATIVE_C36_* of each form drawn */
    int kind;                  /* RD_NATIVE_KIND_*, -1 none */
    char mesh[24], vs[40];
} RdNativeSeen;

struct RdFrame;
bool rd__native_hold_only(const uint32_t *allowed, int n);
bool rd__native_cmd_held(uint32_t payloadOff);
int rd__native_bench_on(int on);
bool rd__native_bench_can_on(void);
bool rd__native_fault(uint32_t tris);
void rd__native_fault_frames(uint32_t tris, uint32_t first, uint32_t last);
void rd__native_seen_reset(void);
void rd__native_seen_get(RdNativeSeen *out);
const char *rd__native_c36_name(int form);
const char *rd__native_kind_name(int kind);
int rd__native_frame_cmds(const struct RdFrame *f, uint32_t *offs, int max);
size_t rd__native_cmd_words(const struct RdFrame *f, uint32_t payloadOff, char *out, size_t cap);

#ifdef __cplusplus
}
#endif

#endif
