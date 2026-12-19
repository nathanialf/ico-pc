/* rd_native_selftest.c: the native draw's own start-up check (rd_native.h
 * rd__native_selftest), run by rd_vuprepass_selftest after the other
 * attempts' checks, on SCENE at its real size and scale.
 *
 * The frame (built here, never recorded; the fast pixel build's self-test's
 * form, rd_fastps_selftest.c): SCENE cleared, Z GEQUAL with Z write, Gouraud;
 * prelit meshes of two triangles each in a cell of their own at model depth
 * 2 (GS X = 2048 + 8 x), a 4x4 RGBA32 texture (alpha 0x80, a linear filter,
 * MODULATE with TCC), the corners' alpha 0x80 (the game's prelit colours)
 * but the lerp case's:
 *   opaque   code 34, textured, ABE off
 *   lerp     code 34, textured, (Cs - Cd) As + Cd, its corners' alpha 40 to
 *            120 (NS_LERP_ALPHA), so As spans 39..121 in the alpha plan
 *            (rd_alpha_plan.c, widened by one each way): at most 128, and
 *            not the one value 0x80 the plan draws with blending off, so
 *            without dual-source blending it is a colour and an alpha pass,
 *            a pair of the one-pass blend's plain class (the native draws'
 *            one-pass arm below takes it; As 64 and up store apart under
 *            its control's 127/255)
 *   add      code 34, textured, Cs As + Cd
 *   gouraud  code 34, untextured
 *   region   code 32, textured, every vertex inside the region window (the
 *            CPU's proof holds)
 *   scissor  code 36, textured, a band across the target from GS X 2048 -
 *            1400 to 2048 + 1400, past the program's clip window (2048 -+
 *            1024 at this depth): the reference's cut and kick draws, the
 *            native draw's one draw clipped by the GPU
 *   later    code 34, untextured, opaque: a cell's quad split along one
 *            diagonal in one colour, then the same quad along the other
 *            diagonal in a far colour, so the mesh marks the second pair
 *            later (rd_mesh.c markLaterOverlaps) and the native draw takes
 *            it in the marks form; the pixels where one replay shows the
 *            later colour and the other the earlier (any channel apart by
 *            more than RD_NATIVE_SELF_ORDER levels: no interpolation or
 *            texel difference comes near) are the pixels where the later
 *            triangle's order against its coplanar base differs, and must
 *            be none
 *   lit      code 32, textured, a lit mesh (normal_l, RD_PROG_LIT: a
 *            normal a vertex through the two light matrices of VU memory
 *            28..35, the ambient column, the colour clamp) inside the
 *            region window, drawn through vu_native_lit_vs or its marks form
 *   skin     code 20, textured, a skinned mesh (cluster, RD_PROG_SKIN: two
 *            bones of VuBoneCB, the identity and the identity moved 2 GS
 *            pixels, each vertex half to each) inside memory 0 and 1's
 *            bounds, drawn through vu_native_skin_vs; the quad a strip of
 *            four vertices, so its shared list shares two of its six values
 *   grid     code 20, textured, a grid (mesh, RD_PROG_GRID: two strips of
 *            four vertices sharing a row, the payload's stream with each
 *            strip's VIF qword, tag and colour and MSCNT) in a band above
 *            the cells, drawn through vu_native_grid_vs
 *   cut      code 36, a 4x4 texture of alpha 0x20 (As 0x20), opaque (ABE
 *            off): a sliver from GS X 2048 - 100 to 2048 + 1400, past the
 *            clip window, beside a small triangle inside it, so the
 *            reference blends the first by As (its cut draw, under the
 *            fans' state) and writes the second; drawn opaque the first
 *            would differ by about 120 levels, so the native draw must take
 *            it in the exact cut form (rd_native.h RD_NATIVE_FORM_CUT: its
 *            cut and kick draws, at least two of that form)
 *   order    code 36, the cut case's texture and state: a kicked triangle
 *            at model depth 2 in strip order before a cut triangle (across
 *            the clip window, depth 2.5: in front) over it, the kicked one
 *            black on the black clear, so where the one fused draw blends
 *            the cut triangle over the kick instead of the clear (rd_native.h
 *            RD_NATIVE_C36_FUSED's residual: (128 - As) / 128 of the
 *            difference between the two) nothing differs: inside the gate;
 *            the same pair with the kick bright is replayed in a frame of
 *            its own after the gate's (the order frame), whose pixels must
 *            differ beyond the gate's levels where the one fused draw took
 *            it, and hold the gate where the two-draw form did: so the
 *            check is known to see that residual
 *   general  code 34, textured, under a general matrix (a rotation of 0.3
 *            radians and every lane scaled by 1.37: w 2.74, no division or
 *            product exact), so the native vertex shader's float arithmetic
 *            is the reference's pre-pass record's only if the two modules
 *            compile the same precise statements to the same bits
 * then two mixed cases (review M4), the same surface by both paths in one
 * picture: a mesh whose stream reaches past the region window (so code 32
 * keeps the reference: its proof fails; its far triangle off the target)
 * drawn opaque with Z write, then the same positions in a far colour at Z
 * GEQUAL without Z write through the other path (code 34: native), and the
 * other way about; a one-bit depth difference between the paths on the
 * coplanar surface shows as pixels of the first colour, counted with the
 * later triangles' order (O must be 0);
 * then the depth probe: an untextured code 34 quad over every cell at GS Z
 * 0 with Z write off, drawn only where the depth is still the clear's, so a
 * depth one path wrote and the other did not shows in the colours.  The
 * frame is replayed through the reference (every native draw held) and
 * through the native draw (its pipelines made on first use: they are the
 * ones play takes), SCENE read back after each and held to the gate
 * (rd_native_gate: the header's numbers); the native replay must draw at
 * least one native draw a case and the reference replay none.  The verdict
 * (rd__native_verdict) keeps the path on, or turns only it off for the run;
 * a run the tests' word forces stays on whatever it says.  The run's counts
 * start again after it (rd__native_counts_reset: the check's own replays
 * are not play's).  Where the skinned and later-marked meshes' shared
 * vertices are on (rd_native_share.h), the native replay of the frame is
 * drawn once more with them off and the two pictures held to the same
 * bytes (rd__native_share_verdict: off for the run where they differ, the
 * native draw not changed by it; the tests' ICO_RD_NATIVE_SELFTEST_SABOTAGE=
 * share changes a byte of the second).  The position-only stream and the
 * grids' shared vertices (rd_vtx_pos.h) are off for every replay of the
 * check but one: where they are asked for, the main frame is drawn natively
 * once more with them on and held to the native replay's bytes
 * (rd__vtx_pos_verdict: off for the run where they differ or a part of
 * them drew nothing, the native draw not changed by it; the tests'
 * ICO_RD_NATIVE_SELFTEST_SABOTAGE=vtxpos writes the meshes' position
 * streams one vertex on and the grids' values a neighbour's, so that
 * replay draws other triangles).  Before the frame the blend's rounding is
 * measured in both replays (rd_native_round.h: twelve cells of a lerp over
 * an opaque colour, read back and judged down, to nearest, within a level
 * or otherwise) and the two order cases' bounds computed in it, never
 * under the GS arithmetic's (48 and 192); a rounding not measured, or of
 * none of the three kinds, holds the GS arithmetic's bounds and is logged,
 * not refused.  After the verdict a line names each replay's class, the
 * bounds held and whether the check passes under the GS arithmetic's
 * bounds alone. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_bench_pipes.h" /* RD_BENCH_PIPES_FRESH, _CACHED: a failure's diagnosis */
#include "rd_check_diag.h"  /* a failed check's passes and pipelines made again */
#include "rd_internal.h"
#include "rd_mesh.h"
#include "rd_native.h"
#include "rd_native_round.h"  /* the blend's rounding and the order cases' bounds in it */
#include "rd_native_share.h"  /* the skinned and later-marked meshes' shared vertices */
#include "rd_onepass.h"       /* the native draws' pairs in one pass: its arm here */
#include "rd_vu_native_arm.h" /* the tests' words for the side frames */
#include "rd_vtx_pos.h"       /* the position-only stream, the grids' shared vertices */
#include "shader_consts.h"

#define NS_VERTS 6        /* two triangles a mesh */
#define NS_LATER_VERTS 12 /* the later case's four */
#define NS_HALF 12        /* a triangle's legs, GS pixels */
/* the later case's colours are 240 levels apart in R and G; a pixel apart
   by more than this is one where the two replays drew different triangles
   on top */
#define RD_NATIVE_SELF_ORDER 100
/* the lerp case's corner v's alpha: 40 to 120 (the header) */
#define NS_LERP_ALPHA(v) (40.0f + 16.0f * (float)(v))

enum {
    NS_OPAQUE,
    NS_LERP,
    NS_ADD,
    NS_GOURAUD,
    NS_REGION,
    NS_SCISSOR,
    NS_LATER,
    NS_LIT,
    NS_SKIN,
    NS_GRID,
    NS_GENERAL,
    NS_CUT,
    NS_ORDER,
    NS_PROBE,
    NS_CASES
};

static float fbits(uint32_t u)
{
    float f;
    memcpy(&f, &u, 4);
    return f;
}

static void qw(float *d, float x, float y, float z, float w)
{
    d[0] = x;
    d[1] = y;
    d[2] = z;
    d[3] = w;
}

static float cellX(int c)
{
    return 2048.0f + 36.0f * ((float)c - 2.5f);
}

static RdTex makeTexture(uint8_t alpha)
{
    uint8_t px[4 * 4 * 4];
    for (int i = 0; i < 16; i++) {
        px[i * 4 + 0] = (uint8_t)(60 + 45 * (i % 4));
        px[i * 4 + 1] = (uint8_t)(220 - 40 * (i / 4));
        px[i * 4 + 2] = (uint8_t)(90 + 10 * i);
        px[i * 4 + 3] = alpha;
    }
    return rd_create_texture_src(4, 4, px, RD_TEXSRC_RGBA32, "rd native draw self-test");
}

/* case c's mesh: a cell's quad; the scissor case's band across the target
   below the cells; the probe's quad over every cell at model depth 1 (GS Z
   0) */
static RdMesh makeMesh(int c)
{
    static float q[1 + NS_LATER_VERTS * RD_VU_QW_SKIN][4];
    /* a quad along one diagonal, then (the later case) along the other */
    static const float kCorner[NS_LATER_VERTS][2] = {{-1, -1}, {1, -1},  {-1, 1},  {1, -1},
                                                     {1, 1},   {-1, 1},  {-1, -1}, {1, -1},
                                                     {1, 1},   {-1, -1}, {1, 1},   {-1, 1}};
    /* the skinned case: the quad as a strip of four vertices, two triangles
       sharing an edge, so the shared list's skinned form shares a value
       (rd_native_share.h: its check draws the frame again without it) */
    static const float kStrip[4][2] = {{-1, -1}, {1, -1}, {-1, 1}, {1, 1}};
    const float (*corner)[2] = c == NS_SKIN ? kStrip : kCorner;
    const int nv = c == NS_LATER ? NS_LATER_VERTS : c == NS_SKIN ? 4 : NS_VERTS;
    qw(q[0], fbits(0x8000u | (uint32_t)nv), fbits(0x30064000u), fbits(0x512u), 0);
    uint32_t at = 1;
    for (int v = 0; v < nv; v++) {
        float cx = cellX(c), cy = 2048.0f, hx = (float)NS_HALF, hy = (float)NS_HALF, z = 2.0f;
        if (c == NS_SCISSOR) {
            cx = 2048.0f;
            cy = 2048.0f + 30.0f;
            hx = 1400.0f;
            hy = 8.0f;
        } else if (c == NS_PROBE) {
            cx = 2048.0f;
            hx = 220.0f;
            hy = 50.0f;
            z = 1.0f;
        }
        float gx = cx + hx * corner[v][0], gy = cy + hy * corner[v][1];
        if (c == NS_CUT) {
            /* the sliver (0, 1, 2) across the clip window's right plane
               (GS X 2048 + 1024 at this depth), the small triangle (3, 4,
               5) inside it, both in a row of their own above the grid */
            static const float kCut[NS_VERTS][2] = {{1948, 2003}, {3448, 2003}, {1948, 2008},
                                                    {1924, 2003}, {1940, 2003}, {1924, 2008}};
            gx = kCut[v][0];
            gy = kCut[v][1];
        }
        qw(q[at++], (gx - 2048.0f) * z / 16.0f, (gy - 2048.0f) * z / 16.0f, z, 1.0f);
        if (c == NS_LIT || c == NS_SKIN) {
            /* the normal: a different one a corner, w 1 (vu_lit_colour) */
            qw(q[at++], 0.2f + 0.1f * (float)v, 0.6f - 0.05f * (float)v, 0.7f, 1.0f);
        }
        if (c == NS_SKIN) {
            /* the weights: bone addresses 16 and 20 (VuBoneCB qwords 0 and
               4) as integers, half each */
            qw(q[at++], fbits(16u), 0.5f, fbits(20u), 0.5f);
        }
        /* (the strip flag on a triangle's first vertex: the strip's first alone) */
        const bool flag = c == NS_SKIN ? v == 0 : v % 3 == 0;
        qw(q[at++], corner[v][0] > 0.0f ? 1.0f : 0.0f, corner[v][1] > 0.0f ? 1.0f : 0.0f, 1.0f,
           flag ? 0.0f : 1.0f);
        if (c == NS_LATER) {
            /* the earlier pair dark red on green, the later pair the other
               way about */
            const bool later = v >= NS_VERTS;
            qw(q[at++], later ? 250.0f : 10.0f, later ? 10.0f : 250.0f, 60.0f, 128.0f);
        } else {
            qw(q[at++], c == NS_PROBE ? 30.0f : (float)(50 + 17 * c + 9 * v), (float)(210 - 15 * v),
               c == NS_PROBE ? 240.0f : (float)(100 + 11 * c),
               c == NS_LERP ? NS_LERP_ALPHA(v) : 128.0f);
        }
    }
    const RdVuBatchDesc batch = {0, 0, 0};
    const RdVuMeshDesc d = {(const float (*)[4])q,
                            at,
                            c == NS_SKIN  ? RD_VU_QW_SKIN
                            : c == NS_LIT ? RD_VU_QW_LIT
                                          : RD_VU_QW_PRELIT,
                            1,
                            &batch,
                            0,
                            "rd native draw self-test",
                            NULL,
                            0,
                            0};
    return rd_create_vu_mesh(&d);
}

/* the order case's mesh: a kicked triangle (0, 1, 2: inside the clip
   window, model depth 2) and then a cut triangle over it (3, 4, 5: to GS X
   2048 + 1400, past the clip window, depth 2.5, in front under Z GEQUAL),
   the kicked one black or bright, the cut one mid grey; at GS Y 2090 to
   2100, left of the mixed cases */
static RdMesh makeOrderMesh(bool bright)
{
    static float q[1 + NS_VERTS * RD_VU_QW_PRELIT][4];
    static const float kPos[NS_VERTS][3] = {{1930, 2090, 2},    {1960, 2090, 2},
                                            {1930, 2100, 2},    {1932, 2091, 2.5f},
                                            {3448, 2091, 2.5f}, {1932, 2099, 2.5f}};
    qw(q[0], fbits(0x8000u | (uint32_t)NS_VERTS), fbits(0x30064000u), fbits(0x512u), 0);
    uint32_t at = 1;
    for (int v = 0; v < NS_VERTS; v++) {
        const float z = kPos[v][2];
        qw(q[at++], (kPos[v][0] - 2048.0f) * z / 16.0f, (kPos[v][1] - 2048.0f) * z / 16.0f, z,
           1.0f);
        qw(q[at++], (float)(v % 3 == 1), (float)(v % 3 == 2), 1.0f, v % 3 == 0 ? 0.0f : 1.0f);
        const float k = v < 3 ? (bright ? 250.0f : 0.0f) : 128.0f;
        qw(q[at++], k, k, k, 128.0f);
    }
    const RdVuBatchDesc batch = {0, 0, 0};
    const RdVuMeshDesc d = {(const float (*)[4])q,
                            at,
                            RD_VU_QW_PRELIT,
                            1,
                            &batch,
                            0,
                            "rd native draw self-test (order)",
                            NULL,
                            0,
                            0};
    return rd_create_vu_mesh(&d);
}

/* the split case's mesh (second review M2): two batches of one triangle
   over the same GS pixels inside the clip window (X 1975 to 2005, Y 2090
   to 2100, right of the order case), batch 0 at model depth 2.5 (in front
   under Z GEQUAL) with vertex alpha 0x20 (As 0x20 under the 0x80 texture:
   fails AREF 0x40) in colour far ? 40 : 128, batch 1 at depth 2 with alpha
   0x80 (passes) in colour 128; each batch's corners as the order case's
   kicked triangle's */
static RdMesh makeSplitMesh(bool far)
{
    static float q[2 * (1 + 3 * RD_VU_QW_PRELIT)][4];
    RdVuBatchDesc batch[2];
    uint32_t at = 0;
    for (int bt = 0; bt < 2; bt++) {
        batch[bt] = (RdVuBatchDesc){at, 0, 0};
        qw(q[at++], fbits(0x8000u | 3u), fbits(0x30064000u), fbits(0x512u), 0);
        const float z = bt == 0 ? 2.5f : 2.0f;
        for (int v = 0; v < 3; v++) {
            const float x = v == 1 ? 2005.0f : 1975.0f, y = v == 2 ? 2100.0f : 2090.0f;
            qw(q[at++], (x - 2048.0f) * z / 16.0f, (y - 2048.0f) * z / 16.0f, z, 1.0f);
            qw(q[at++], (float)(v == 1), (float)(v == 2), 1.0f, v == 0 ? 0.0f : 1.0f);
            const float k = bt == 0 && far ? 40.0f : 128.0f;
            qw(q[at++], k, k, k, bt == 0 ? 32.0f : 128.0f);
        }
    }
    const RdVuMeshDesc d = {(const float (*)[4])q,
                            at,
                            RD_VU_QW_PRELIT,
                            2,
                            batch,
                            0,
                            "rd native draw self-test (split)",
                            NULL,
                            0,
                            0};
    return rd_create_vu_mesh(&d);
}

/* a side frame's comparison (the reference replay, then the native one):
   its native draws, its pixels beyond the gate's levels, the largest
   difference, the gate */
typedef struct SideFrame {
    uint64_t drawn, beyond;
    uint32_t largest;
    RdNativeGate gate;
} SideFrame;

/* the mixed cases' meshes (review M4): a quad of two triangles at GS
   (cx, cy) in one colour (red: R 250, G 10; else green), and a triangle
   past the region window's right edge (GS X 4148: off every target), so
   the stream's box reaches past the window and code 32's proof fails */
static RdMesh makeMixMesh(float cx, float cy, bool red)
{
    static float q[1 + 9 * RD_VU_QW_PRELIT][4];
    static const float kCorner[9][2] = {{-1, -1}, {1, -1}, {-1, 1}, {1, -1}, {1, 1},
                                        {-1, 1},  {0, 0},  {1, 0},  {0, 1}};
    qw(q[0], fbits(0x8000u | 9u), fbits(0x30064000u), fbits(0x512u), 0);
    uint32_t at = 1;
    const float z = 2.0f;
    for (int v = 0; v < 9; v++) {
        const bool far = v >= 6;
        const float gx = (far ? 2048.0f + 2100.0f : cx) + (float)NS_HALF * kCorner[v][0];
        const float gy = (far ? 2048.0f : cy) + (float)NS_HALF * kCorner[v][1];
        qw(q[at++], (gx - 2048.0f) * z / 16.0f, (gy - 2048.0f) * z / 16.0f, z, 1.0f);
        qw(q[at++], 0.0f, 0.0f, 1.0f, v % 3 == 0 ? 0.0f : 1.0f);
        qw(q[at++], red ? 250.0f : 10.0f, red ? 10.0f : 250.0f, 90.0f, 128.0f);
    }
    const RdVuBatchDesc batch = {0, 0, 0};
    const RdVuMeshDesc d = {(const float (*)[4])q,
                            at,
                            RD_VU_QW_PRELIT,
                            1,
                            &batch,
                            0,
                            "rd native draw self-test (mixed)",
                            NULL,
                            0,
                            0};
    return rd_create_vu_mesh(&d);
}

/* the other checks' VU memory (rd_fastps_selftest.c sceneBlock): model to
   GS screen 16..19 (GS X = 2048 + 16 x / z), the scissor clip space
   20..23 (|x| <= 64 z, 1 <= z <= 3); the lit case's lights (vu_lit.hlsl
   vu_lit_colour): L1 28..31 the identity, L2 32..34 a colour a light and
   35 the ambient */
static void sceneBlock(RdVuBlock *b)
{
    float (*m)[4] = b->mem;
    memset(b, 0, sizeof(*b));
    qw(m[0], 0, 0, 0, 1);
    qw(m[1], 4095, 4095, 0, 16777215);
    qw(m[3], fbits(0x8000u), fbits(0x302EC000u), fbits(0x512u), 0);
    qw(m[4], 16, 0, 0, 0);
    qw(m[5], 0, 16, 0, 0);
    qw(m[6], 2048, 2048, 3145728, 1);
    qw(m[7], 0, 0, -3145728, 0);
    qw(m[8], 1024, 0, 0, 0);
    qw(m[9], 0, 1024, 0, 0);
    qw(m[10], 0, 0, 1048576, 0);
    qw(m[11], 2048, 2048, 1048576, 1);
    for (int i = 0; i < 4; i++) {
        m[12 + i][i] = 1.0f;
        m[24 + i][i] = 1.0f;
    }
    memcpy(m[16], m[4], 4 * sizeof(m[0]));
    qw(m[20], 0.015625f, 0, 0, 0);
    qw(m[21], 0, 0.015625f, 0, 0);
    qw(m[22], 0, 0, 2, 1);
    qw(m[23], 0, 0, -3, 0);
    for (int i = 0; i < 4; i++) {
        m[28 + i][i] = 1.0f;
    }
    qw(m[32], 0.7f, 0.2f, 0.1f, 0);
    qw(m[33], 0.1f, 0.6f, 0.2f, 0);
    qw(m[34], 0.2f, 0.1f, 0.5f, 0);
    qw(m[35], 0.25f, 0.2f, 0.3f, 1);
}

/* a MESH command of mesh at its case's code */
static bool pushMeshAs(RdFrame *f, RdMesh mesh, int c, int code, uint32_t key);
static uint32_t s_pushBatches = 1; /* the command's batch count (pushMeshBatches) */

static bool pushMesh(RdFrame *f, RdMesh mesh, int c, uint32_t key)
{
    return pushMeshAs(f, mesh, c, 0, key);
}

/* the general case's VU memory 16..19: sceneBlock's, turned 0.3 radians
   about the picture's centre and every lane scaled by 1.37 */
static void generalBlock(RdVuBlock *b)
{
    float (*m)[4] = b->mem;
    const float k = 1.37f, cs = 0.95533649f, sn = 0.29552021f;
    qw(m[16], k * 16.0f * cs, k * 16.0f * sn, 0, 0);
    qw(m[17], -k * 16.0f * sn, k * 16.0f * cs, 0, 0);
    qw(m[18], k * 2048.0f, k * 2048.0f, k * 3145728.0f, k);
    qw(m[19], 0, 0, -k * 3145728.0f, 0);
}

/* a MESH command of mesh at its case's code, or at code (32 or 34) */
static bool pushMeshAs(RdFrame *f, RdMesh mesh, int c, int code, uint32_t key)
{
    /* the skinned case's bones: two, VuBoneCB qwords 0..3 and 4..7 */
    float bones[8][4];
    memset(bones, 0, sizeof(bones));
    for (int i = 0; i < 4; i++) {
        bones[i][i] = 1.0f;
        bones[4 + i][i] = 1.0f;
    }
    bones[7][0] = 0.25f; /* the second moved 2 GS pixels at depth 2 */
    const bool skin = c == NS_SKIN;
    uint8_t buf[sizeof(RdVuPayload) + sizeof(RdVuBlock) + sizeof(bones)];
    RdVuPayload p;
    RdVuBlock vu;
    memset(&p, 0, sizeof(p));
    p.code = code != 0                                         ? (uint8_t)code
             : skin                                            ? 20
             : c == NS_REGION || c == NS_LIT                   ? 32
             : c == NS_SCISSOR || c == NS_CUT || c == NS_ORDER ? 36
                                                               : 34;
    p.clip = p.code == 32 ? RD_VU_CLIP_REGION : p.code == 36 ? RD_VU_CLIP_SCISSOR : RD_VU_CLIP_NONE;
    p.prog = skin ? RD_PROG_SKIN : c == NS_LIT ? RD_PROG_LIT : RD_PROG_PRELIT;
    p.batchCount = s_pushBatches;
    p.qwPerVertex = skin ? RD_VU_QW_SKIN : c == NS_LIT ? RD_VU_QW_LIT : RD_VU_QW_PRELIT;
    p.boneQw = skin ? 8u : 0u;
    sceneBlock(&vu);
    if (c == NS_GENERAL) {
        generalBlock(&vu);
    }
    memcpy(buf, &p, sizeof(p));
    memcpy(buf + sizeof(p), &vu, sizeof(vu));
    uint32_t size = (uint32_t)(sizeof(p) + sizeof(vu));
    if (skin) {
        memcpy(buf + size, bones, sizeof(bones));
        size += (uint32_t)sizeof(bones);
    }
    const uint32_t off = rd__frame_payload(f, buf, size);
    RdCmd *cmd = rd__st_push(f, 0, skin ? RDC_SKINNED : RDC_MESH);
    if (!cmd) {
        return false;
    }
    cmd->b[0] = p.prog;
    cmd->b[1] = p.code;
    cmd->b[2] = p.clip;
    cmd->u[0] = mesh.id;
    cmd->u[1] = off;
    cmd->u[2] = size;
    cmd->u[3] = 0;
    cmd->keyLo = key;
    return true;
}

static bool pushState(RdFrame *f, bool abe, uint8_t mode, RdTex tex)
{
    RdCmd *b = rd__st_push(f, 0, RDC_BLEND);
    if (!b) {
        return false;
    }
    b->b[0] = mode;
    b->b[1] = 0;
    b->b[2] = abe ? 1u : 0u;
    if (!rd__st_push1(f, 0, RDC_FBA, 0)) {
        return false;
    }
    if (!tex.id) {
        return rd__st_push(f, 0, RDC_TEXTURE_OFF) != NULL;
    }
    RdCmd *c = rd__st_push(f, 0, RDC_TEXTURE);
    if (!c) {
        return false;
    }
    c->u[0] = tex.id;
    c->b[0] = RD_TEXFN_MODULATE;
    c->b[1] = RD_TCC_RGBA;
    c = rd__st_push(f, 0, RDC_FILTER);
    if (!c) {
        return false;
    }
    c->b[0] = RD_FILTER_LINEAR;
    c->b[1] = RD_FILTER_LINEAR;
    c->u[0] = 0;
    return true;
}

/* the grid case's command: two strips (rows 0-1 and 1-2 of a 3 x 2
   grid), each its VIF qword, GIF tag and colour, four vertices (pos, ST)
   and MSCNT, as the Mesh3D buffer (rd_replay_vu.c vuSource: vu_batch 3, 1) */
#define NS_GRID_STRIPS 2u
#define NS_GRID_LEN 4u

static bool pushGrid(RdFrame *f, uint32_t key)
{
    enum { PER = NS_GRID_LEN * RD_VU_QW_GRID + 4u, QW = NS_GRID_STRIPS * PER };

    uint8_t buf[sizeof(RdVuPayload) + sizeof(RdVuBlock) + QW * 16u];
    RdVuPayload p;
    RdVuBlock vu;
    memset(&p, 0, sizeof(p));
    p.code = 20;
    p.clip = RD_VU_CLIP_REGION;
    p.prog = RD_PROG_GRID;
    p.batchCount = NS_GRID_STRIPS;
    p.vertsPerBatch = NS_GRID_LEN;
    p.streamQw = QW;
    p.qwPerVertex = RD_VU_QW_GRID;
    sceneBlock(&vu);
    float q[QW][4];
    memset(q, 0, sizeof(q));
    for (uint32_t s = 0; s < NS_GRID_STRIPS; s++) {
        float (*h)[4] = &q[s * PER];
        qw(h[0], 0, 0, 0, 0);                                                         /* VIF */
        qw(h[1], fbits(0x8000u | NS_GRID_LEN), fbits(0x30064000u), fbits(0x512u), 0); /* tag */
        qw(h[2], (float)(90 + 60 * s), 160.0f, (float)(200 - 50 * s), 128.0f);        /* colour */
        for (uint32_t k = 0; k < NS_GRID_LEN; k++) {
            /* a zigzag down the strip: rows s and s + 1, columns k / 2 */
            const float gx = 2048.0f - 30.0f + 30.0f * (float)(k / 2u);
            const float gy = 2048.0f - 38.0f + 8.0f * (float)(s + (k & 1u));
            qw(h[3 + k * RD_VU_QW_GRID], (gx - 2048.0f) * 2.0f / 16.0f,
               (gy - 2048.0f) * 2.0f / 16.0f, 2.0f, 1.0f);
            qw(h[3 + k * RD_VU_QW_GRID + 1], (float)(k / 2u), (float)(s + (k & 1u)) * 0.5f, 1.0f,
               0.0f);
        }
        qw(h[3 + NS_GRID_LEN * RD_VU_QW_GRID], 0, 0, 0, 0); /* MSCNT */
    }
    memcpy(buf, &p, sizeof(p));
    memcpy(buf + sizeof(p), &vu, sizeof(vu));
    memcpy(buf + sizeof(p) + sizeof(vu), q, sizeof(q));
    const uint32_t off = rd__frame_payload(f, buf, (uint32_t)sizeof(buf));
    RdCmd *cmd = rd__st_push(f, 0, RDC_GRID);
    if (!cmd) {
        return false;
    }
    cmd->b[0] = p.prog;
    cmd->b[1] = p.code;
    cmd->b[2] = p.clip;
    cmd->b[5] = RD_GRID_ST_NONE;
    cmd->u[0] = 0;
    cmd->u[1] = off;
    cmd->u[2] = (uint32_t)sizeof(buf);
    cmd->u[3] = 0;
    cmd->keyLo = key;
    return true;
}

/* the frame; skip: a case left out (-1: none) */
static bool buildFrame(RdFrame *f, uint32_t scene, uint32_t w, uint32_t h, const RdMesh *mesh,
                       const RdMesh *mix, RdTex tex, RdTex texCut, int skip)
{
    static const uint8_t kClear[4] = {0, 0, 0, 0x80};
    memset(f, 0, sizeof(*f));
    rd__reset_state_block(&f->startState);
    f->gsW = w;
    f->gsH = h;
    bool ok = rd__st_target(f, 0, scene, w, h);
    RdCmd *c = ok ? rd__st_push(f, 0, RDC_CLEAR) : NULL;
    if (c) {
        c->u[0] = scene;
        memcpy(c->b, kClear, 4);
        c->b[4] = 1;
        c->u[1] = 0;
    }
    ok = ok && c && rd__st_test(f, 0, RD_TEST_Z_GEQUAL) &&
         rd__st_push1(f, 0, RDC_ZWRITE, RD_ZWRITE_ON) && rd__st_push1(f, 0, RDC_PABE, 0) &&
         rd__st_push1(f, 0, RDC_COLCLAMP, 1) && rd__st_push1(f, 0, RDC_SHADE, 1) &&
         rd__st_push1(f, 0, RDC_TEXA, RD_TEXA_80_80);
    const RdTex none = {0};
    for (int k = 0; ok && k < NS_PROBE; k++) {
        switch (k) {
        case NS_LERP:
            ok = pushState(f, true, RD_BLEND_LERP_AS, tex);
            break;
        case NS_ADD:
            ok = pushState(f, true, RD_BLEND_CS_AS_ADD_CD, tex);
            break;
        case NS_CUT:
        case NS_ORDER:
            ok = pushState(f, false, RD_BLEND_LERP_AS, texCut);
            break;
        case NS_GOURAUD:
        case NS_LATER:
            ok = pushState(f, false, RD_BLEND_LERP_AS, none);
            break;
        default:
            ok = pushState(f, false, RD_BLEND_LERP_AS, tex);
            break;
        }
        if (ok && k != skip) {
            ok = k == NS_GRID ? pushGrid(f, (uint32_t)k + 1u)
                              : pushMesh(f, mesh[k], k, (uint32_t)k + 1u);
        }
    }
    /* the mixed cases: mix[0] (red) by the reference (code 32, unproved)
       then mix[1] (green) natively (code 34) over it at GEQUAL without Z
       write; mix[2] (red) natively then mix[3] (green) by the reference */
    for (int k = 0; ok && k < 2; k++) {
        ok = pushState(f, false, RD_BLEND_LERP_AS, none) &&
             rd__st_push1(f, 0, RDC_ZWRITE, RD_ZWRITE_ON) &&
             pushMeshAs(f, mix[k * 2], NS_GOURAUD, k == 0 ? 32 : 34, 40u + (uint32_t)k * 2u) &&
             rd__st_push1(f, 0, RDC_ZWRITE, RD_ZWRITE_OFF) &&
             pushMeshAs(f, mix[k * 2 + 1], NS_GOURAUD, k == 0 ? 34 : 32, 41u + (uint32_t)k * 2u) &&
             rd__st_push1(f, 0, RDC_ZWRITE, RD_ZWRITE_ON);
    }
    ok = ok && pushState(f, false, RD_BLEND_LERP_AS, none) &&
         rd__st_push1(f, 0, RDC_ZWRITE, RD_ZWRITE_OFF) &&
         pushMesh(f, mesh[NS_PROBE], NS_PROBE, (uint32_t)NS_PROBE + 1u);
    return ok;
}

/* the order frame: SCENE cleared as the frame's, the order case's pair with
   its kick bright alone */
static bool pushMeshBatches(RdFrame *f, RdMesh mesh, int c, uint32_t key, uint32_t batches);

/* the order frame: abe on, its blend order twin (second review M3: under
   one plan, the one draw in strip order) */
static bool buildOrderFrame(RdFrame *f, uint32_t scene, uint32_t w, uint32_t h, RdMesh om,
                            RdTex texCut, bool abe)
{
    static const uint8_t kClear[4] = {0, 0, 0, 0x80};
    memset(f, 0, sizeof(*f));
    rd__reset_state_block(&f->startState);
    f->gsW = w;
    f->gsH = h;
    bool ok = rd__st_target(f, 0, scene, w, h);
    RdCmd *c = ok ? rd__st_push(f, 0, RDC_CLEAR) : NULL;
    if (c) {
        c->u[0] = scene;
        memcpy(c->b, kClear, 4);
        c->b[4] = 1;
        c->u[1] = 0;
    }
    return ok && c && rd__st_test(f, 0, RD_TEST_Z_GEQUAL) &&
           rd__st_push1(f, 0, RDC_ZWRITE, RD_ZWRITE_ON) && rd__st_push1(f, 0, RDC_PABE, 0) &&
           rd__st_push1(f, 0, RDC_COLCLAMP, 1) && rd__st_push1(f, 0, RDC_SHADE, 1) &&
           rd__st_push1(f, 0, RDC_TEXA, RD_TEXA_80_80) &&
           pushState(f, abe, RD_BLEND_LERP_AS, texCut) &&
           pushMesh(f, om, NS_ORDER, (uint32_t)NS_ORDER + 1u);
}

/* the split frames (second review M2): the split mesh under ATE GREATER
   AREF 0x40 AFAIL RGB_ONLY (TEST 0x5340D: the failing fragments' colour,
   no Z, no alpha) with Z write and Z GEQUAL, opaque, the 0x80 texture, a
   code 36 command of its two batches */
static bool buildSplitFrame(RdFrame *f, uint32_t scene, uint32_t w, uint32_t h, RdMesh sm,
                            RdTex tex)
{
    static const uint8_t kClear[4] = {0, 0, 0, 0x80};
    memset(f, 0, sizeof(*f));
    rd__reset_state_block(&f->startState);
    f->gsW = w;
    f->gsH = h;
    bool ok = rd__st_target(f, 0, scene, w, h);
    RdCmd *c = ok ? rd__st_push(f, 0, RDC_CLEAR) : NULL;
    if (c) {
        c->u[0] = scene;
        memcpy(c->b, kClear, 4);
        c->b[4] = 1;
        c->u[1] = 0;
    }
    return ok && c && rd__st_test(f, 0, 0x5340Du) && rd__st_push1(f, 0, RDC_ZWRITE, RD_ZWRITE_ON) &&
           rd__st_push1(f, 0, RDC_PABE, 0) && rd__st_push1(f, 0, RDC_COLCLAMP, 1) &&
           rd__st_push1(f, 0, RDC_SHADE, 1) && rd__st_push1(f, 0, RDC_TEXA, RD_TEXA_80_80) &&
           pushState(f, false, RD_BLEND_LERP_AS, tex) &&
           pushMeshBatches(f, sm, NS_ORDER, (uint32_t)NS_ORDER + 1u, 2u);
}

static bool replayRead(const RdFrame *f, RdTargetRec *t, uint8_t *px, size_t size)
{
    if (!rd__replay_frame(f, 0, false) || rhi_device_lost()) {
        return false;
    }
    return rd__read_rhi_texture(t->color, &t->colorState, t->tw, t->th, px, size) &&
           !rhi_device_lost();
}

/* ------------------------------------------- a failed gate's diagnosis
 * (rd_check_diag.h): the reference's passes and the native replay's, and
 * the reference drawn again through pipelines made again without the
 * driver's cache and through it, each held to the native replay's picture
 * and to the reference's own.  Once a run (the two-way line's replays and
 * the check's own fail alike); the native draw's word put back after. */
typedef struct NsDiagCtx {
    const RdFrame *f;
    RdTargetRec *t;
} NsDiagCtx;

static bool nsDiagReplay(void *ctx, uint8_t *px, size_t size)
{
    const NsDiagCtx *d = (const NsDiagCtx *)ctx;
    return replayRead(d->f, d->t, px, size);
}

static void gatherAll(const RdFrame *f);

/* texels of x apart from y */
static uint64_t nsApart(const uint8_t *x, const uint8_t *y, size_t size)
{
    uint64_t n = 0;
    for (size_t i = 0; i + 3u < size; i += 4u) {
        n += memcmp(x + i, y + i, 4u) != 0 ? 1u : 0u;
    }
    return n;
}

static void nsDiagnose(const RdFrame *f, RdTargetRec *t, const uint8_t *ref, const uint8_t *nat,
                       size_t size, uint64_t differ)
{
    static bool said;
    if (said) {
        return;
    }
    said = true;
    char cmp[256];
    rd__cdiag_compare_text(1, 2, cmp, sizeof(cmp));
    static char refText[16384], natText[16384];
    rd__cdiag_passes_text(1, refText, sizeof(refText));
    rd__cdiag_passes_text(2, natText, sizeof(natText));
    rd__log("native draw: start-up check failed: its replays' passes, the reference's and the "
            "native draw's: %s | the reference: %s | the native draw: %s",
            cmp, refText, natText);
    uint8_t *x = malloc(size);
    char words[2][320];
    const int self = rd__native_self();
    rd__native_self_set(1); /* the reference: every native draw held */
    /* the reference again with its own pipelines (none turned), right after
       the native replay, then after a gathering replay of the frame as the
       check's own reference came after one: 0 from the native replay's
       picture where the pipelines made again below give it too says the
       reference's first replay, not its pipelines, drew otherwise; 0 from
       the reference's first says its pipelines draw it so */
    char own[2][192];
    for (int m = 0; m < 2; m++) {
        if (m == 1) {
            gatherAll(f); /* nothing drawn; every key made already */
        }
        if (x != NULL && replayRead(f, t, x, size)) {
            snprintf(own[m], sizeof(own[m]),
                     "%s: %llu of %llu texels apart from the native replay's picture, %llu from "
                     "the reference's first",
                     m == 0 ? "with its own pipelines"
                            : "after a gathering replay as the check's own",
                     (unsigned long long)nsApart(x, nat, size), (unsigned long long)(size / 4u),
                     (unsigned long long)nsApart(x, ref, size));
        } else {
            snprintf(own[m], sizeof(own[m]), "%s: not run (a replay or the readback failed)",
                     m == 0 ? "with its own pipelines" : "after a gathering replay");
        }
    }
    NsDiagCtx ctx = {f, t};
    for (int m = 0; m < 2; m++) {
        uint64_t toNat = 0, toRef = 0, turned = 0;
        uint32_t made = 0, failed = 0;
        const int mode = m == 0 ? RD_BENCH_PIPES_FRESH : RD_BENCH_PIPES_CACHED;
        const bool ran = x != NULL && rd__cdiag_remade(mode, nsDiagReplay, &ctx, x, nat, size,
                                                       &toNat, &turned, &made, &failed);
        for (size_t i = 0; ran && i + 3u < size; i += 4u) {
            toRef += memcmp(x + i, ref + i, 4u) != 0 ? 1u : 0u;
        }
        char one[256];
        rd__cdiag_remade_text(m == 0, ran, toNat, size / 4u, turned, made, failed,
                              "the native replay's picture", one, sizeof(one));
        snprintf(words[m], sizeof(words[m]), "%s, %llu from the reference's first", one,
                 (unsigned long long)toRef);
    }
    rd__cdiag_remade_end();
    rd__native_self_set(self);
    free(x);
    rd__log("native draw: start-up check failed: %llu of %llu pixels apart | the reference drawn "
            "again %s | %s | %s | %s",
            (unsigned long long)differ, (unsigned long long)(size / 4u), own[0], own[1], words[0],
            words[1]);
}

/* the frame's pipelines gathered and made before the timed replays (the
   reference's; the native draw's are made on first use in its replay, never
   in a gathering) */
static bool pushMeshBatches(RdFrame *f, RdMesh mesh, int c, uint32_t key, uint32_t batches)
{
    s_pushBatches = batches;
    const bool ok = pushMeshAs(f, mesh, c, 0, key);
    s_pushBatches = 1;
    return ok;
}

static bool sideFrame(const RdFrame *fr, RdTargetRec *t, uint8_t *a, uint8_t *b, size_t size,
                      SideFrame *x)
{
    rd__native_self_set(1);
    gatherAll(fr);
    bool ok = replayRead(fr, t, a, size);
    rd__native_self_set(2);
    const uint64_t d0 = rd__native_drawn_total();
    ok = ok && replayRead(fr, t, b, size);
    x->drawn = rd__native_drawn_total() - d0;
    for (size_t i = 0; ok && i + 3u < size; i += 4u) {
        uint32_t d = 0;
        for (int ch = 0; ch < 4; ch++) {
            const int u = a[i + (size_t)ch], v = b[i + (size_t)ch];
            const uint32_t k = (uint32_t)(u > v ? u - v : v - u);
            d = k > d ? k : d;
        }
        x->beyond += d > RD_NATIVE_GATE_LEVELS ? 1u : 0u;
        x->largest = d > x->largest ? d : x->largest;
    }
    return ok && rd_native_gate(a, b, t->tw, t->th, t->tw * 4u, &x->gate);
}

static void gatherAll(const RdFrame *f)
{
    rd__replay_set_window(UINT32_MAX, 0);
    rd__pipeline_gather(true);
    (void)rd__replay_frame(f, 0, false);
    rd__pipeline_gather(false);
    rd__replay_set_window(0, 0);
    rhi_wait_idle();
    if (!rhi_device_lost()) {
        bool stopped = false;
        (void)rd__pipeline_create_gathered(&stopped);
    }
}

/* ------------------------------------------- the blend's rounding
 * (rd_native_round.h): each cell of rd_blend_round_cells a quad of two
 * untextured triangles, 16 GS pixels square, in a row across the target's
 * middle (rd__blend_round_cell_x, RD_BLEND_ROUND_CELL_Y), at model depth 2
 * under Z GEQUAL without Z write: its Cd drawn opaque, then its Cs at As
 * (the corners' alpha, untextured) by the lerp over it; every texel of each
 * cell's interior read back (rd__blend_round_read) after the reference's
 * replay and after the native draw's. */

static RdMesh makeRoundMesh(int i, bool over)
{
    static float q[1 + NS_VERTS * RD_VU_QW_PRELIT][4];
    static const float kCorner[NS_VERTS][2] = {{-1, -1}, {1, -1}, {-1, 1},
                                               {1, -1},  {1, 1},  {-1, 1}};
    const RdBlendRoundCell *c = &rd_blend_round_cells[i];
    const uint8_t *rgb = over ? c->cs : c->cd;
    qw(q[0], fbits(0x8000u | (uint32_t)NS_VERTS), fbits(0x30064000u), fbits(0x512u), 0);
    uint32_t at = 1;
    const float z = 2.0f;
    for (int v = 0; v < NS_VERTS; v++) {
        const float gx = rd__blend_round_cell_x(i) + RD_BLEND_ROUND_HALF * kCorner[v][0];
        const float gy = RD_BLEND_ROUND_CELL_Y + RD_BLEND_ROUND_HALF * kCorner[v][1];
        qw(q[at++], (gx - 2048.0f) * z / 16.0f, (gy - 2048.0f) * z / 16.0f, z, 1.0f);
        qw(q[at++], 0.0f, 0.0f, 1.0f, v % 3 == 0 ? 0.0f : 1.0f);
        qw(q[at++], (float)rgb[0], (float)rgb[1], (float)rgb[2], over ? (float)c->as : 128.0f);
    }
    const RdVuBatchDesc batch = {0, 0, 0};
    const RdVuMeshDesc d = {(const float (*)[4])q,
                            at,
                            RD_VU_QW_PRELIT,
                            1,
                            &batch,
                            0,
                            "rd native draw self-test (rounding)",
                            NULL,
                            0,
                            0};
    return rd_create_vu_mesh(&d);
}

static bool buildRoundFrame(RdFrame *f, uint32_t scene, uint32_t w, uint32_t h, const RdMesh *under,
                            const RdMesh *over)
{
    static const uint8_t kClear[4] = {0, 0, 0, 0x80};
    memset(f, 0, sizeof(*f));
    rd__reset_state_block(&f->startState);
    f->gsW = w;
    f->gsH = h;
    bool ok = rd__st_target(f, 0, scene, w, h);
    RdCmd *c = ok ? rd__st_push(f, 0, RDC_CLEAR) : NULL;
    if (c) {
        c->u[0] = scene;
        memcpy(c->b, kClear, 4);
        c->b[4] = 1;
        c->u[1] = 0;
    }
    const RdTex none = {0};
    ok = ok && c && rd__st_test(f, 0, RD_TEST_Z_GEQUAL) &&
         rd__st_push1(f, 0, RDC_ZWRITE, RD_ZWRITE_OFF) && rd__st_push1(f, 0, RDC_PABE, 0) &&
         rd__st_push1(f, 0, RDC_COLCLAMP, 1) && rd__st_push1(f, 0, RDC_SHADE, 1) &&
         rd__st_push1(f, 0, RDC_TEXA, RD_TEXA_80_80) && pushState(f, false, RD_BLEND_LERP_AS, none);
    for (int i = 0; ok && i < RD_BLEND_ROUND_CELLS; i++) {
        ok = pushMesh(f, under[i], NS_GOURAUD, 60u + (uint32_t)i);
    }
    ok = ok && pushState(f, true, RD_BLEND_LERP_AS, none);
    for (int i = 0; ok && i < RD_BLEND_ROUND_CELLS; i++) {
        ok = pushMesh(f, over[i], NS_GOURAUD, 80u + (uint32_t)i);
    }
    return ok;
}

/* the rounding measured: the cells through the reference's replay into a and
   the native draw's into b, each judged; the tests'
   ICO_RD_NATIVE_ROUND_FAKE's values in their place.  False with its words
   in why where it could not be measured (the check then holds the GS
   arithmetic's bounds: it is not refused for it) */
typedef struct NsRound {
    RdBlendRoundSide ref, nat;
    uint64_t natDrawn;
    int fake; /* rd__blend_round_fake_env's answer */
} NsRound;

static bool roundMeasure(RdTargetRec *t, uint32_t scene, uint8_t *a, uint8_t *b, size_t size,
                         NsRound *r, char *why, size_t cap)
{
    memset(r, 0, sizeof(*r));
    RdMesh under[RD_BLEND_ROUND_CELLS], over[RD_BLEND_ROUND_CELLS];
    bool ok = true;
    for (int i = 0; i < RD_BLEND_ROUND_CELLS; i++) {
        under[i] = makeRoundMesh(i, false);
        over[i] = makeRoundMesh(i, true);
        ok = ok && under[i].id && over[i].id;
    }
    RdFrame f;
    memset(&f, 0, sizeof(f));
    ok = ok && buildRoundFrame(&f, scene, t->w, t->h, under, over);
    bool ran = false;
    if (!ok) {
        snprintf(why, cap, "the rounding's frame could not be built");
    } else {
        rd__native_self_set(1); /* the reference: every native draw held */
        gatherAll(&f);
        ran = replayRead(&f, t, a, size);
        rd__native_self_set(2);
        const uint64_t d0 = rd__native_drawn_total();
        ran = ran && replayRead(&f, t, b, size);
        r->natDrawn = rd__native_drawn_total() - d0;
        if (!ran) {
            snprintf(why, cap, "the device failed in the rounding's replays");
        } else if (r->natDrawn == 0u) {
            snprintf(why, cap, "the rounding's cells not drawn natively (no native draw)");
        }
    }
    rd__frame_free(&f);
    for (int i = 0; i < RD_BLEND_ROUND_CELLS; i++) {
        if (under[i].id) {
            rd_destroy_vu_mesh(under[i]);
        }
        if (over[i].id) {
            rd_destroy_vu_mesh(over[i]);
        }
    }
    if (!ran || r->natDrawn == 0u) {
        return false;
    }
    uint8_t gotRef[RD_BLEND_ROUND_CELLS * 3], gotNat[RD_BLEND_ROUND_CELLS * 3];
    RdBlendRoundRead rr, rn;
    const bool flatRef = rd__blend_round_read(a, t->tw, t->th, t->w, t->h, gotRef, &rr);
    const bool flatNat = rd__blend_round_read(b, t->tw, t->th, t->w, t->h, gotNat, &rn);
    RdBlendRound fr = RD_BLEND_ROUND_DOWN, fn = RD_BLEND_ROUND_DOWN;
    r->fake = rd__blend_round_fake_env(&fr, &fn);
    if (r->fake == 2) {
        snprintf(why, cap, "the read faked away by the tests' ICO_RD_NATIVE_ROUND_FAKE=unread");
        return false;
    }
    if (r->fake == 1) {
        rd__blend_round_fake_values(fr, gotRef);
        rd__blend_round_fake_values(fn, gotNat);
    } else if (!flatRef || !flatNat) {
        /* a cell not one colour: no class of a single colour to judge */
        const RdBlendRoundRead *x = flatRef ? &rn : &rr;
        if (x->empty) {
            snprintf(why, cap, "cell %d holds no texel of its interior at %ux%u texels", x->badCell,
                     t->tw, t->th);
        } else {
            snprintf(why, cap,
                     "cell %d's texels not one colour in the %s replay (%u,%u,%u and %u,%u,%u at "
                     "texel %u,%u)",
                     x->badCell, flatRef ? "native draw's" : "reference's", x->first[0],
                     x->first[1], x->first[2], x->other[0], x->other[1], x->other[2], x->badX,
                     x->badY);
        }
        return false;
    }
    (void)rd__blend_round_judge(gotRef, &r->ref);
    (void)rd__blend_round_judge(gotNat, &r->nat);
    return true;
}

/* the pixels where one replay drew the later case's later pair on top and
   the other its earlier pair (R or G more than RD_NATIVE_SELF_ORDER apart) */
static uint64_t orderDiffers(const uint8_t *a, const uint8_t *b, size_t size)
{
    uint64_t n = 0;
    for (size_t i = 0; i + 3u < size; i += 4u) {
        const int dr = (int)a[i] - (int)b[i], dg = (int)a[i + 1u] - (int)b[i + 1u];
        n += (dr > RD_NATIVE_SELF_ORDER || dr < -RD_NATIVE_SELF_ORDER ||
              dg > RD_NATIVE_SELF_ORDER || dg < -RD_NATIVE_SELF_ORDER)
                 ? 1u
                 : 0u;
    }
    return n;
}

/* The one-pass blend's arm on the native draws (rd_onepass.h, "the native
 * draw's pairs"), after the native replay ref of frame fr: the frame drawn
 * natively again with the native draws' pairs in one pass (their pipelines
 * made in the draw, as the native draw's own), which must give ref's bytes
 * with at least one pair taken, then again with the constant's alpha
 * 127/255, which must differ (the arm is known to draw the one-pass form).
 * Its words into why; true where it passed */
static bool nativeOnePass(const RdFrame *fr, RdTargetRec *t, const uint8_t *ref, size_t size,
                          char *why, size_t cap)
{
    uint8_t *c = malloc(size);
    if (c == NULL) {
        snprintf(why, cap, "no memory for its readback");
        return false;
    }
    uint64_t unmade = 0, unmadeS = 0, differ = 0;
    (void)rd__op_native_taken(NULL);
    rd__op_native_arm(0);
    const bool ok = replayRead(fr, t, c, size);
    const uint64_t one = rd__op_native_taken(&unmade);
    for (size_t i = 0; ok && i + 3u < size; i += 4u) {
        differ += memcmp(ref + i, c + i, 4u) != 0 ? 1u : 0u;
    }
    rd__op_native_arm(1);
    const bool okS = ok && replayRead(fr, t, c, size);
    const uint64_t oneS = rd__op_native_taken(&unmadeS);
    const bool seen = okS && memcmp(ref, c, size) != 0;
    rd__op_native_arm(-1);
    free(c);
    if (!ok || !okS) {
        snprintf(why, cap, "the device failed in its one-pass replay");
        return false;
    }
    if (one == 0u || oneS == 0u) {
        snprintf(why, cap,
                 "no pair of a native draw in one pass (%llu and %llu; %llu without a pipeline)",
                 (unsigned long long)one, (unsigned long long)oneS,
                 (unsigned long long)(unmade + unmadeS));
        return false;
    }
    if (differ != 0u) {
        snprintf(why, cap,
                 "%llu pairs of native draws in one pass, %llu pixels differ from their two "
                 "passes'",
                 (unsigned long long)one, (unsigned long long)differ);
        return false;
    }
    if (!seen) {
        snprintf(why, cap,
                 "%llu pairs of native draws in one pass, the same bytes, but its control (the "
                 "constant's alpha 127/255) did not differ",
                 (unsigned long long)one);
        return false;
    }
    snprintf(why, cap,
             "%llu pairs of native draws in one pass, the same bytes as their two passes, its "
             "control (the constant's alpha 127/255) differed",
             (unsigned long long)one);
    return true;
}

/* Where the main frame's differing pixels lie (a the reference, b the
 * native replay; the check's line names it where any differ): each counted
 * in the cell of the case whose quad holds its texel centre's GS position
 * (makeMesh: cellX(c) +- NS_HALF across, 2048 +- NS_HALF down; the
 * target's origin 2048 - w / 2, RD_TARGET_OFFSET), else in "outside the
 * cells" with the GS box they span (the scissor band, the cut and order
 * rows, the mixed cells, the grid and the probe's ground).  Read from the
 * two readbacks alone: no GPU work. */
static void diffByCase(const RdTargetRec *t, const uint8_t *a, const uint8_t *b, char *out,
                       size_t cap)
{
    static const char *const kName[NS_CASES] = {"opaque",  "lerp",  "add",   "gouraud", "region",
                                                "scissor", "later", "lit",   "skin",    "grid",
                                                "general", "cut",   "order", "probe"};
    uint64_t in[NS_CASES], outside = 0;
    memset(in, 0, sizeof(in));
    int bx0 = 1 << 30, by0 = 1 << 30, bx1 = -1, by1 = -1;
    const float sx = t->w ? (float)t->tw / (float)t->w : 1.0f;
    const float sy = t->h ? (float)t->th / (float)t->h : 1.0f;
    const float ox = 2048.0f - (float)(t->w / 2u), oy = 2048.0f - (float)(t->h / 2u);
    for (uint32_t y = 0; y < t->th; y++) {
        const size_t row = (size_t)y * t->tw * 4u;
        if (memcmp(a + row, b + row, (size_t)t->tw * 4u) == 0) {
            continue;
        }
        const float gy = oy + ((float)y + 0.5f) / sy;
        for (uint32_t x = 0; x < t->tw; x++) {
            const size_t i = row + (size_t)x * 4u;
            if (memcmp(a + i, b + i, 4u) == 0) {
                continue;
            }
            const float gx = ox + ((float)x + 0.5f) / sx;
            int hit = -1;
            for (int c = 0; c < NS_CASES && hit < 0; c++) {
                if (c == NS_SCISSOR || c == NS_PROBE || c == NS_CUT || c == NS_ORDER ||
                    c == NS_GRID) {
                    continue; /* placed elsewhere (makeMesh, makeOrderMesh, the grid's payload) */
                }
                const float cx = cellX(c);
                if (gx >= cx - (float)NS_HALF && gx < cx + (float)NS_HALF &&
                    gy >= 2048.0f - (float)NS_HALF && gy < 2048.0f + (float)NS_HALF) {
                    hit = c;
                }
            }
            if (hit >= 0) {
                in[hit]++;
            } else {
                outside++;
                const int ix = (int)gx, iy = (int)gy;
                bx0 = ix < bx0 ? ix : bx0;
                by0 = iy < by0 ? iy : by0;
                bx1 = ix > bx1 ? ix : bx1;
                by1 = iy > by1 ? iy : by1;
            }
        }
    }
    size_t n = 0;
    out[0] = '\0';
    for (int c = 0; c < NS_CASES && n < cap; c++) {
        if (in[c]) {
            const int k = snprintf(out + n, cap - n, "%s%s %llu", n ? ", " : "", kName[c],
                                   (unsigned long long)in[c]);
            n += k > 0 ? (size_t)k : 0u;
        }
    }
    if (n < cap) {
        if (outside) {
            snprintf(out + n, cap - n, "%soutside the cells %llu (GS X %d..%d, Y %d..%d)",
                     n ? ", " : "", (unsigned long long)outside, bx0, bx1, by0, by1);
        } else if (n == 0) {
            snprintf(out, cap, "none");
        }
    }
}

static bool s_skipped; /* the check ran or was skipped this run */

/* rd__native_selftest_probe: the check drawn and judged, its words into
   out, no verdict given (another unit's two-way start-up line) */
static struct {
    bool on;
    char *out;
    size_t cap;
} s_probe;

void rd__native_selftest_skip(const char *why)
{
    if (!rd_native_draw_on() || s_skipped || s_probe.on) {
        return;
    }
    s_skipped = true;
    const bool forced = rd__native_forced();
    char reason[224];
    snprintf(reason, sizeof(reason), "not run: %s", why);
    rd__native_verdict(false, reason);
    rd__log("native draw: %s (start-up check not run: %s)",
            forced ? "on, forced by the tests' ICO_RD_NATIVE_DRAW=1" : "off for the run", why);
}

void rd__native_selftest(RdTargetRec *t)
{
    if (!rd_native_draw_on()) {
        return;
    }
    if (!t || !t->color.id || t->format != RHI_FMT_RGBA8_UNORM || t->w < 256u || t->h < 96u) {
        rd__native_selftest_skip("no SCENE target to run it on");
        return;
    }
    const double t0 = rd__now_ms();
    char why[320] = "";
    const char *sab = getenv("ICO_RD_NATIVE_SELFTEST_SABOTAGE");
    const bool missing = sab != NULL && strcmp(sab, "missing") == 0;
    RdMesh mesh[NS_CASES];
    bool meshes = true;
    for (int i = 0; i < NS_CASES; i++) {
        mesh[i] = i == NS_GRID    ? (RdMesh){0} /* the grid: payload only */
                  : i == NS_ORDER ? makeOrderMesh(false)
                                  : makeMesh(i);
        meshes = meshes && (i == NS_GRID || mesh[i].id);
    }
    RdFrame f, g, o;
    memset(&f, 0, sizeof(f));
    memset(&g, 0, sizeof(g));
    memset(&o, 0, sizeof(o));
    const RdMesh orderBright = makeOrderMesh(true);
    meshes = meshes && orderBright.id;
    const uint32_t scene = rd_target(RD_TARGET_SCENE).id;
    const size_t size = (size_t)t->tw * t->th * 4u;
    uint8_t *a = malloc(size), *b = malloc(size);
    const RdTex tex = makeTexture(0x80), texCut = makeTexture(0x20);
    /* the mixed cases' meshes: two cells below the scissor band */
    RdMesh mix[4];
    for (int i = 0; i < 4; i++) {
        mix[i] =
            makeMixMesh(i < 2 ? 2048.0f - 40.0f : 2048.0f + 40.0f, 2048.0f + 60.0f, (i & 1) == 0);
        meshes = meshes && mix[i].id;
    }
    bool built = meshes && tex.id && texCut.id && a && b &&
                 buildFrame(&f, scene, t->w, t->h, mesh, mix, tex, texCut, -1);
    /* the sabotage's native frame leaves the opaque case out */
    built =
        built && (!missing || buildFrame(&g, scene, t->w, t->h, mesh, mix, tex, texCut, NS_OPAQUE));
    built = built && buildOrderFrame(&o, scene, t->w, t->h, orderBright, texCut, false);
    /* second review: the blend order frame (M3) and the split frames (M2) */
    RdFrame ob, sn, sf;
    memset(&ob, 0, sizeof(ob));
    memset(&sn, 0, sizeof(sn));
    memset(&sf, 0, sizeof(sf));
    const RdMesh splitNear = makeSplitMesh(false), splitFar = makeSplitMesh(true);
    built = built && splitNear.id && splitFar.id &&
            buildOrderFrame(&ob, scene, t->w, t->h, orderBright, texCut, true) &&
            buildSplitFrame(&sn, scene, t->w, t->h, splitNear, tex) &&
            buildSplitFrame(&sf, scene, t->w, t->h, splitFar, tex);
    SideFrame xb, xn, xf;
    memset(&xb, 0, sizeof(xb));
    memset(&xn, 0, sizeof(xn));
    memset(&xf, 0, sizeof(xf));
    /* the blend order case's bound: as the order case's, the kick blended
       too, the larger of the GS arithmetic's 48 and the bound in the blend's
       rounding measured below (rd_native_round.h: 48 where the native draw
       rounds down as the GS, 49 to nearest, 50 within a level) */
    uint32_t blendBound = 0;
    RdBlendRoundBounds bounds;
    memset(&bounds, 0, sizeof(bounds));
    NsRound rnd;
    memset(&rnd, 0, sizeof(rnd));
    bool rndOk = false;
    char rndWhy[256] = "";
    RdNativeGate gate;
    memset(&gate, 0, sizeof(gate));
    bool pass = false;
    uint64_t natDraws = 0, refDraws = 0, order = 0, natMarks = 0, natLit = 0, natSkin = 0,
             natGrid = 0, natCut = 0, natFused = 0, orderSeen = 0, orderFused = 0;
    /* the order frame's largest difference against the residual's bound
       (second review L4), from the case's own arithmetic, integer by
       integer (rd_native.c rd__native_lerp_order_worst): makeTexture's
       channels 60 to 240 (the filter stays between them), modulated by the
       kick's vertex colour 250 (Ct 250 >> 7, 255 from Ct 131 up) and the
       cut's 128 (Ct), As 0x20 (texel 0x20 x vertex 128 >> 7), the lerp
       floor((C - D) As / 128) + D over the kick (D = K) in the one draw and
       over the black clear (D = 0) in the reference: 192 at Ct 131, 135, 195
       and 239 (the first try's 189 took the kick as 250 and no floor below
       zero); held to the larger of that and its bound in the rounding
       measured below (rd_native_round.h: each lerp any value its kind or
       the GS's floor allows, the inputs the gate's levels apart, the kick's
       and the cut's Ct apart: 192 or 193) */
    /* the skinned and later-marked meshes' shared vertices (rd_native_share.h):
       the main frame's native replay drawn again with them off, the two
       pictures byte for byte; their draws, values and invocations in the
       first */
    bool shTried = false, shRan = false;
    uint64_t shDraws = 0, shValues = 0, shInv = 0, shDiffer = 0;
    /* the position-only stream and the grids' shared vertices
       (rd_vtx_pos.h): off for the check's replays but their own, which
       draws the main frame natively with them and is held to the native
       replay's bytes; their draws there */
    const bool vpAsked = rd__vtx_pos_on();
    const int vpForce = rd__vtx_pos_force(0);
    bool vpTried = false, vpRan = false;
    uint64_t vpPos = 0, vpGrid = 0, vpDiffer = 0;
    uint32_t orderLargest = 0;
    uint32_t orderBound = 0;
    RdNativeGate orderGate;
    memset(&orderGate, 0, sizeof(orderGate));
    bool opRan = false, opPass = false;
    char opWhy[256] = "";
    char byCase[320] = "none"; /* the differing pixels by case (diffByCase) */
    if (!built) {
        snprintf(why, sizeof(why), "could not build its frame");
    } else {
        /* the blend's rounding in each replay, then the order cases' bounds
           in it (none where either rounds otherwise: the check fails) */
        rndOk = roundMeasure(t, scene, a, b, size, &rnd, rndWhy, sizeof(rndWhy));
        /* the bounds: the larger of the GS arithmetic's (rd_native.c, the
           check's before the measure) and the measured rounding's; a rounding
           not measured, or otherwise, holds the GS arithmetic's and the check
           judges as it did before the measure (finding: the measure only
           widens what passes) */
        rd__blend_round_bounds(rndOk, rnd.ref.kind, rnd.nat.kind,
                               rd__native_lerp_blend_order_worst(60u, 240u, 250u, 128u, 0x20u, 0u),
                               rd__native_lerp_order_worst(60u, 240u, 250u, 128u, 0x20u, 0u), 60u,
                               240u, 250u, 128u, 0x20u, 0u, &bounds);
        blendBound = bounds.blend;
        orderBound = bounds.order;
        if (rndOk && !s_probe.on) {
            char words[320];
            rd__blend_round_text(&rnd.ref, &rnd.nat, words, sizeof(words));
            const char *fake = getenv("ICO_RD_NATIVE_ROUND_FAKE");
            char fakeWords[96] = "";
            if (rnd.fake != 0) {
                snprintf(fakeWords, sizeof(fakeWords),
                         " (%s the tests' ICO_RD_NATIVE_ROUND_FAKE=%s)",
                         rnd.fake == 1 ? "faked by" : "a word it does not know in", fake);
            }
            if (bounds.measured) {
                rd__log("native draw: %s: the blend order case's bound %u, the order case's "
                        "%u%s",
                        words, blendBound, orderBound, fakeWords);
            } else {
                rd__log("native draw: %s: no bound in that arithmetic, the GS arithmetic's "
                        "held: the blend order case's bound %u, the order case's %u%s",
                        words, blendBound, orderBound, fakeWords);
            }
        } else if (!s_probe.on) {
            rd__log("native draw: the blend's rounding not measured: %s: the GS arithmetic's "
                    "bounds held: the blend order case's %u, the order case's %u",
                    rndWhy, blendBound, orderBound);
        }
        rd__native_self_set(1); /* the reference: every native draw held */
        gatherAll(&f);
        uint64_t d0 = rd__native_drawn_total();
        rd__cdiag_record(true); /* the two replays' passes (rd_check_diag.h) */
        const bool okA = replayRead(&f, t, a, size);
        rd__cdiag_keep(1);
        refDraws = rd__native_drawn_total() - d0;
        rd__native_self_set(2); /* the native draw, though a self-test runs */
        d0 = rd__native_drawn_total();
        uint64_t refused0[RD_NATIVE_NO_N];
        rd__native_refused_copy(refused0);
        const uint64_t m0 = rd__native_marks_total(),
                       l0 = rd__native_kind_total(RD_NATIVE_KIND_LIT),
                       s0 = rd__native_kind_total(RD_NATIVE_KIND_SKIN),
                       g0 = rd__native_kind_total(RD_NATIVE_KIND_GRID), x0 = rd__native_cut_total(),
                       u0 = rd__native_c36_total(RD_NATIVE_C36_FUSED);
        uint64_t sd0, sv0, si0;
        rd__native_share_totals(&sd0, &sv0, &si0);
        const bool okB = okA && replayRead(missing ? &g : &f, t, b, size);
        rd__cdiag_keep(2);
        rd__cdiag_record(false);
        rd__native_share_totals(&shDraws, &shValues, &shInv);
        shDraws -= sd0;
        shValues -= sv0;
        shInv -= si0;
        natDraws = rd__native_drawn_total() - d0;
        natMarks = rd__native_marks_total() - m0;
        natLit = rd__native_kind_total(RD_NATIVE_KIND_LIT) - l0;
        natSkin = rd__native_kind_total(RD_NATIVE_KIND_SKIN) - s0;
        natGrid = rd__native_kind_total(RD_NATIVE_KIND_GRID) - g0;
        natCut = rd__native_cut_total() - x0;
        natFused = rd__native_c36_total(RD_NATIVE_C36_FUSED) - u0;
        /* the main frame's comparison, before the order frame's replays
           take the readbacks */
        const bool compared = okB && rd_native_gate(a, b, t->tw, t->th, t->tw * 4u, &gate);
        if (compared && gate.differ != 0u) {
            diffByCase(t, a, b, byCase, sizeof(byCase)); /* before a is drawn again */
            if (!gate.holdsShown) {
                /* what the two replays drew (rd_check_diag.h), the native
                   draw's word 2 again after: a failed gate's only (a gate
                   held with pixels apart within its levels is a pass, not
                   a failure to diagnose: no "start-up check failed" lines
                   and no frames drawn again at a start that passed) */
                nsDiagnose(&f, t, a, b, size, gate.differ);
            }
        }
        order = okB ? orderDiffers(a, b, size) : 0u;
        /* the shared vertices off: the same frame natively again into a */
        if (okB && rd__native_share_on()) {
            shTried = true;
            const int before = rd__native_share_force(0);
            shRan = replayRead(missing ? &g : &f, t, a, size);
            (void)rd__native_share_force(before);
            if (shRan && rd__native_share_sabotaged()) {
                a[0] ^= 0x01u; /* the tests' sabotage: the way back taken */
            }
            for (size_t i = 0; shRan && i + 3u < size; i += 4u) {
                shDiffer += memcmp(a + i, b + i, 4u) != 0 ? 1u : 0u;
            }
        }
        /* the position-only stream and the grids' shared vertices on: the
           same frame natively again into a */
        if (okB && vpAsked) {
            vpTried = true;
            uint64_t p0, g0;
            rd__vtx_pos_totals(&p0, &g0);
            (void)rd__vtx_pos_force(vpForce);
            vpRan = replayRead(missing ? &g : &f, t, a, size);
            (void)rd__vtx_pos_force(0);
            rd__vtx_pos_totals(&vpPos, &vpGrid);
            vpPos -= p0;
            vpGrid -= g0;
            for (size_t i = 0; vpRan && i + 3u < size; i += 4u) {
                vpDiffer += memcmp(a + i, b + i, 4u) != 0 ? 1u : 0u;
            }
        }
        /* the one-pass blend on the native draws, against this replay */
        if (okB && rd__op_native_checkable()) {
            opRan = true;
            opPass = nativeOnePass(missing ? &g : &f, t, b, size, opWhy, sizeof(opWhy));
        }
        /* the order frame: the reference, then the native draw */
        bool okO = okB;
        if (okO) {
            rd__native_self_set(1);
            gatherAll(&o);
            okO = replayRead(&o, t, a, size);
            rd__native_self_set(2);
            const uint64_t f0 = rd__native_c36_total(RD_NATIVE_C36_FUSED);
            okO = okO && replayRead(&o, t, b, size);
            orderFused = rd__native_c36_total(RD_NATIVE_C36_FUSED) - f0;
            for (size_t i = 0; okO && i + 3u < size; i += 4u) {
                uint32_t d = 0;
                for (int ch = 0; ch < 4; ch++) {
                    const int u = a[i + (size_t)ch], v = b[i + (size_t)ch];
                    const uint32_t k = (uint32_t)(u > v ? u - v : v - u);
                    d = k > d ? k : d;
                }
                orderSeen += d > RD_NATIVE_GATE_LEVELS ? 1u : 0u;
                orderLargest = d > orderLargest ? d : orderLargest;
            }
            okO = okO && rd_native_gate(a, b, t->tw, t->th, t->tw * 4u, &orderGate);
        }
        okO = okO && sideFrame(&ob, t, a, b, size, &xb) && sideFrame(&sn, t, a, b, size, &xn) &&
              sideFrame(&sf, t, a, b, size, &xf);
        char keptWhy[160];
        if (rd__native_refused_since(refused0, keptWhy, sizeof(keptWhy)) == 0u) {
            snprintf(keptWhy, sizeof(keptWhy), "none refused");
        }
        rd__native_self_set(0);
        if (!okA || !okB || !okO) {
            snprintf(why, sizeof(why), "the device failed in the %s replay",
                     okA ? "native" : "reference");
        } else if (refDraws != 0u) {
            snprintf(why, sizeof(why), "the reference replay drew %llu native draws",
                     (unsigned long long)refDraws);
        } else if (natDraws < (uint64_t)NS_CASES - (missing ? 1u : 0u)) {
            /* not the pictures: a case the native replay drew on the
               reference path, and why (the refusals during it) */
            snprintf(why, sizeof(why),
                     "a case not drawn natively: %llu native draws for its %u cases (kept on the "
                     "reference path: %s)",
                     (unsigned long long)natDraws, (unsigned)NS_CASES, keptWhy);
        } else if (natCut < 2u && natFused == 0u && !missing) {
            /* the cut case: its cut and kick draws, or the one fused draw */
            snprintf(why, sizeof(why),
                     "the cut case not drawn in the exact cut form: %llu draws of that form, no "
                     "one fused draw",
                     (unsigned long long)natCut);
        } else if (orderFused != 0u && orderSeen == 0u) {
            /* the order frame by the one fused draw: its residual must show */
            snprintf(why, sizeof(why),
                     "the one fused draw's order case did not differ: the check does not see "
                     "its residual");
        } else if (orderFused == 0u && !orderGate.holdsShown) {
            /* by the two-draw form: exact */
            snprintf(why, sizeof(why), "the order case by the two-draw form failed the gate");
        } else if (!compared) {
            snprintf(why, sizeof(why), "its pictures could not be compared");
        } else if (!gate.holdsShown) {
            /* SCENE: the shown targets' rule */
            snprintf(why, sizeof(why), "the gate failed");
        } else if (order != 0u) {
            snprintf(why, sizeof(why), "the later triangles' order against their base differed");
        } else if (orderFused != 0u && orderLargest > orderBound) {
            /* (after the gate: a sabotaged frame fails as "the gate failed") */
            snprintf(why, sizeof(why),
                     "the one fused draw's order case differs by %u levels, past its bound %u",
                     orderLargest, orderBound);
        } else if (xn.drawn == 0u || xf.drawn == 0u || xb.drawn == 0u) {
            snprintf(why, sizeof(why),
                     "a side case not drawn natively (split %llu and %llu, blend order %llu draws)",
                     (unsigned long long)xn.drawn, (unsigned long long)xf.drawn,
                     (unsigned long long)xb.drawn);
        } else if (!xn.gate.holdsShown) {
            snprintf(why, sizeof(why), "the split case with equal colours failed the gate");
        } else if (rd__vun_split_exact() ? !xf.gate.holdsShown : xf.beyond == 0u) {
            snprintf(why, sizeof(why), "%s",
                     rd__vun_split_exact() ? "the split case a batch at a time failed the gate"
                                           : "the joined split case did not differ: the check does "
                                             "not see its residual");
        } else if (rd__vun_twice_forced() ? !xb.gate.holdsShown
                                          : xb.beyond == 0u || xb.largest > blendBound) {
            snprintf(
                why, sizeof(why),
                "the blend order case: %llu pixels beyond the gate's levels, the largest by %u "
                "of its bound %u%s",
                (unsigned long long)xb.beyond, xb.largest, blendBound,
                rd__vun_twice_forced() ? " (by the two-draw form: must hold the gate)" : "");
        } else {
            pass = true;
        }
    }
    (void)rd__vtx_pos_force(vpForce); /* as decided again (the verdict below) */
    rd__frame_free(&f);
    rd__frame_free(&g);
    rd__frame_free(&o);
    rd__frame_free(&ob);
    rd__frame_free(&sn);
    rd__frame_free(&sf);
    if (splitNear.id) {
        rd_destroy_vu_mesh(splitNear);
    }
    if (splitFar.id) {
        rd_destroy_vu_mesh(splitFar);
    }
    if (orderBright.id) {
        rd_destroy_vu_mesh(orderBright);
    }
    for (int i = 0; i < NS_CASES; i++) {
        if (mesh[i].id) {
            rd_destroy_vu_mesh(mesh[i]);
        }
    }
    for (int i = 0; i < 4; i++) {
        if (mix[i].id) {
            rd_destroy_vu_mesh(mix[i]);
        }
    }
    if (tex.id) {
        rd_destroy_texture(tex);
    }
    if (texCut.id) {
        rd_destroy_texture(texCut);
    }
    free(a);
    free(b);
    t->clearPending = 1; /* the next replay starts SCENE from its clear */
    if (s_probe.on) {
        /* the probe (rd__native_selftest_probe): its words, no verdict, the
           check's counts not play's */
        snprintf(s_probe.out, s_probe.cap,
                 "%s%s%s: %llu of %llu pixels differ, the largest by %u levels, %llu wide%s, %llu "
                 "where the later triangles' order differs%s%s; %llu draws native",
                 pass ? "passed" : "failed", pass ? "" : ": ", pass ? "" : why,
                 (unsigned long long)gate.differ, (unsigned long long)gate.pixels, gate.largest,
                 (unsigned long long)gate.wide, gate.block ? ", a 2 x 2 block" : ", no 2 x 2 block",
                 (unsigned long long)order, gate.differ ? "; the differing pixels by case: " : "",
                 gate.differ ? byCase : "", (unsigned long long)natDraws);
        rd__native_counts_reset();
        return;
    }
    s_skipped = true;
    const bool forced = rd__native_forced();
    rd__native_verdict(pass, why);
    if (built) {
        /* the check under the GS arithmetic's bounds alone: the same rules,
           its two bounds no wider (a failed check fails there too) */
        const bool gsPassed = pass && (orderFused == 0u || orderLargest <= bounds.gsOrder) &&
                              (rd__vun_twice_forced() || xb.largest <= bounds.gsBlend);
        char bw[400];
        rd__blend_round_bounds_text(&bounds, rnd.ref.kind, rnd.nat.kind, gsPassed, bw, sizeof(bw));
        rd__log("native draw: %s", bw);
    }
    if (shTried && (pass || forced)) {
        /* (a replay the device failed: not the same bytes; a failed check
           turned the native draw off, and these with it) */
        rd__native_share_verdict(shRan && shDiffer == 0u, shRan ? shDiffer : 0u,
                                 (uint64_t)t->tw * t->th, shDraws, shValues, shInv);
    }
    if (vpTried && (pass || forced)) {
        /* (a failed check turned the native draw off, and these with it) */
        rd__vtx_pos_verdict(vpRan && vpDiffer == 0u, vpRan ? vpDiffer : 0u, (uint64_t)t->tw * t->th,
                            vpPos, vpGrid);
    }
    rd__native_counts_reset(); /* the check's replays are not play's */
    char nums[640];
    snprintf(nums, sizeof(nums),
             "%llu of %llu pixels differ, the largest by %u levels, %llu wide%s, %llu where the "
             "later triangles' order differs%s%s",
             (unsigned long long)gate.differ, (unsigned long long)gate.pixels, gate.largest,
             (unsigned long long)gate.wide, gate.block ? ", a 2 x 2 block" : ", no 2 x 2 block",
             (unsigned long long)order, gate.differ ? "; the differing pixels by case: " : "",
             gate.differ ? byCase : "");
    if (gate.pixels != 0u) {
        /* the share the gate judged, in its own unit (rd_native.h: the bound
           is set from these lines of the devices' logs) */
        rd__log("native draw: the gate's share: %llu pixels a million differ of the %u it allows "
                "(%llu of them beyond its %u levels, none allowed in SCENE)",
                (unsigned long long)(gate.differ * 1000000u / gate.pixels),
                (unsigned)RD_NATIVE_GATE_ANY_PPM, (unsigned long long)gate.wide,
                (unsigned)RD_NATIVE_GATE_LEVELS);
    }
    if (pass) {
        rd__log(
            "native draw: on (start-up check: %llu draws native, %llu in the marks form, %llu "
            "lit, %llu skinned, %llu grid, %llu in the exact cut form, %llu fused, the order "
            "case %llu pixels beyond the gate's levels, the largest by %u of its bound %u, the "
            "split case %llu beyond, the blend order case %llu beyond, the largest by %u of its "
            "bound %u, the gate held: %s) on SCENE %ux%u at %ux%u texels in %.1f ms",
            (unsigned long long)natDraws, (unsigned long long)natMarks, (unsigned long long)natLit,
            (unsigned long long)natSkin, (unsigned long long)natGrid, (unsigned long long)natCut,
            (unsigned long long)natFused, (unsigned long long)orderSeen, orderLargest, orderBound,
            (unsigned long long)xf.beyond, (unsigned long long)xb.beyond, xb.largest, blendBound,
            nums, t->w, t->h, t->tw, t->th, rd__now_ms() - t0);
    } else {
        rd__log("native draw: %s (start-up check: %s: %s; %llu draws native) on SCENE %ux%u at "
                "%ux%u texels in %.1f ms",
                forced ? "on, forced by the tests' ICO_RD_NATIVE_DRAW=1 whatever its check says"
                       : "off for the run",
                why, nums, (unsigned long long)natDraws, t->w, t->h, t->tw, t->th,
                rd__now_ms() - t0);
    }
    /* the native draws' pairs: on only where both this check and its
       one-pass arm passed (logged by the verdict) */
    if (opRan) {
        rd__op_native_verdict(pass && opPass, pass ? opWhy : "the native draw's check failed");
    }
}

bool rd__native_selftest_probe(RdTargetRec *t, char *out, size_t cap)
{
    if (!out || cap == 0u) {
        return false;
    }
    snprintf(out, cap, "not run (the native draw not asked here)");
    if (!rd_native_draw_on()) {
        return false;
    }
    s_probe.on = true;
    s_probe.out = out;
    s_probe.cap = cap;
    out[0] = '\0';
    rd__native_selftest(t);
    s_probe.on = false;
    if (!out[0]) {
        snprintf(out, cap, "not run (no SCENE target to run it on)");
        return false;
    }
    return true;
}
