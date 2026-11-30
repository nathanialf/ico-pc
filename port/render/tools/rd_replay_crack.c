/* rd_replay_crack.c: rd_replay_tool --crack-model SPEC[,SPEC...] (a
 * developer's measure; docs/port/RENDER_POST.md "Crack filling above 1x").
 *
 * The question it answers: of the texels the crack filler fills above 1x
 * (rd_crack_fill.c), which lie between which draws, and which of them the
 * VU's snap to the GS's 1/16 pixel grid makes, so that drawing the VU's X
 * and Y off the grid would close them.  The GPU's own count of filled
 * texels is the replay's --stats line ("crack fill on: ... N pixels
 * filled"); the same count with the VU's X and Y off the grid is that line
 * under the developer switch ICO_RD_VU_OFFGRID=1.  Neither says between
 * which draws a crack lies, so this model draws SCENE's depth on the CPU.
 *
 * The model, at each scale of the spec (the texels per GS pixel, or SCENE's
 * texels W x H over the frame's GS size):
 *   - the draws of lists 0-6 into SCENE with SCENE's depth bound that write
 *     depth (ZWRITE on): every VU mesh, skinned and grid draw (prelit, lit,
 *     specular, reflection, cluster, mesh programs, in any clip mode) and
 *     every screen-prim draw (RDC_SCREEN: the GIF path's triangles, strips,
 *     fans and sprites at their own 12.4 positions); SCENE's depth clears
 *     (RDC_CLEAR with the depth); nothing else (particles write no depth in
 *     the passes the fill reads; shadow volumes write stencil alone);
 *   - a VU vertex through the CPU oracle's transform (vu1_ref.h
 *     vu1ref_region_position: the program's matrices, the cluster's bones),
 *     divided as the shaders do (vu_rcp, vu_ftoi4): a triangle every corner
 *     of which has its GS position (w > 0, GS Z not negative, nothing
 *     saturated) is drawn at those positions (w 1), any other in the
 *     homogeneous form, cut to 0 <= z <= w as the GPU clips
 *     (vu_cut_position's two forms);
 *   - every triangle of the draw's index list but those the content table
 *     hides (ICO_VU_MARK_HIDE): the region rule's drops are not made (a
 *     back face it drops lies behind the front faces in depth), and a draw's
 *     materials are not read (an alpha-tested draw, whose failing texels
 *     write no depth, is drawn solid and counted apart: its texture's own
 *     holes are cracks to the filler that no snap makes);
 *   - drawn twice: "snapped", every VU corner at its GS X and Y (vu_ftoi4 /
 *     16, as today), and "unsnapped", every VU corner that has its GS
 *     position at the divided X and Y (the developer switch's
 *     vu_vtx_position), both with the same truncated GS Z; screen prims are
 *     the same in both (their positions are the game's own integers);
 *   - each corner mapped to SCENE's texels (GS X less 2048 - half the
 *     frame's GS width, times the scale) and rounded to the GPU's sub-pixel
 *     grid (2^-8 texel by default: subPixelPrecisionBits 8, what lavapipe,
 *     Mali and Adreno report; --crack-model-sub N), the triangle covering
 *     the texel centres inside it by integer edge functions with one rule
 *     for a centre on an edge (each shared edge's centre to exactly one of
 *     its two triangles, as every GPU's fill rule does), its depth the
 *     corners' GS Z interpolated across the screen, tested as the draw's
 *     ZTST (GEQUAL, ALWAYS) and written;
 *   - the filler's own test over each depth (blit.hlsl crack_at, the general
 *     form, statement for statement: crack_front, crack_end, crack_behind;
 *     the reach ceil(scale / 2) at most 3 on an axis, the share 1 /
 *     RD_CRACK_BEHIND), so a texel is a crack where the GPU's filler would
 *     take it for one on this depth.
 * Each crack of the snapped depth is classed by the draws at the two ends
 * of its run (the nearer ones on the axis the test chose):
 *   one triangle   both ends the same triangle;
 *   one draw       two triangles of one draw (one mesh, one matrix);
 *   one matrix     two draws of the same mesh with the same matrix rows
 *                  (the bits: a second pass over the same triangles);
 *   two matrices   two VU draws whose model-to-GS rows differ (two parts
 *                  under their own node matrices: DIVERGENCES.md VD-20);
 *   VU and GIF     a VU draw against a screen prim;
 *   GIF            two screen prims;
 *   the clear      an end that only the depth's clear wrote;
 * with, apart, those where an end's triangle was cut by the GPU's clip (a
 * corner without its GS position), and those with an alpha-tested end; and
 * by whether the same texel is still a crack in the unsnapped depth
 * ("stay") or not ("close").  The unsnapped depth's cracks that the
 * snapped one does not have are counted as "new" by their own ends.
 *
 * What it does not model, so its counts are a model's and the GPU's
 * --stats line is the measure: the textures (alpha-tested holes), the
 * region rule's drops and the camera rule, the native draw's own form (the
 * same positions: rd_native.h), the MSAA resolve, the GPU's float mapping
 * of a position (done here in double: at a whole scale the snapped
 * positions are exact either way), the depth format's rounding, and
 * anything after list 6 (the fill is drawn after lists 4-6, its test
 * reads the depth as list 7 begins).
 *
 * Lines (each "<dump>: crack model: ..."):
 *   SXxSY: SCENE WxH texels, reach RXxRY, sub-pixel B bits: D VU draws (M
 *     meshes, S skinned, G grids) and P screen-prim draws of lists 0-6
 *     write SCENE's depth (A alpha-tested), T triangles drawn (C cut by the
 *     GPU's clip), K depth clears
 *   SXxSY snapped: N cracks (Z at depth 0, F behind a farther surface):
 *     one triangle a, one draw b, one matrix c, two matrices d, VU and GIF
 *     e, GIF f, the clear g; with a cut end h, with an alpha-tested end i;
 *     unsnapped they stay: one triangle a', ... (the same fields)
 *   SXxSY unsnapped: N2 cracks (Z2 at depth 0, F2 behind): K stay of the
 *     snapped N, M new: one triangle ..., (the new ones' classes)
 *   SXxSY pair L:I KIND NAME and L:I KIND NAME: n snapped (k stay), m new
 *     unsnapped          (the 12 pairs with the most cracks, snapped and new) */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_mesh.h"
#include "rd_replay_crack.h"
#include "../vu1_ref/vu1_ref.h"
#include "../../shaders/shader_consts.h"

enum { K_MESH, K_SKIN, K_GRID, K_GIF };

static const char *const kKindName[4] = {"mesh", "skinned", "grid", "gif"};

/* the classes (above) */
enum { C_TRI, C_DRAW, C_MATRIX, C_TWO, C_VUGIF, C_GIF, C_CLEAR, C_COUNT };

static const char *const kClassName[C_COUNT] = {
    "one triangle", "one draw", "one matrix", "two matrices", "VU and GIF", "GIF", "the clear"};

/* a texel's triangle word: the draw's triangle index, CK_CUT where the GPU's
   clip cut it */
#define CK_CUT 0x80000000u
#define CK_PAIRS_SHOWN 12

typedef struct CkDraw {
    int list;
    uint32_t idx;
    int kind;
    uint32_t mesh;    /* the mesh id (0 for a grid or a screen prim) */
    const char *name; /* the mesh's name, "grid", or the prim's kind */
    float mat[4][4];  /* the model-to-GS rows the program applies */
    uint64_t bones;   /* a hash of the cluster's bones (0 for the others) */
    int alpha;        /* alpha-tested: failing texels write no depth */
} CkDraw;

typedef struct CkBuf {
    double *z;     /* GS Z; 0 unwritten */
    uint32_t *drw; /* 1 + the draw's ordinal; 0 the clear */
    uint32_t *tri; /* the triangle word */
} CkBuf;

typedef struct CkClassCount {
    uint64_t n[C_COUNT];
    uint64_t cut, alpha, zero, behind, all;
} CkClassCount;

typedef struct CkPair {
    uint64_t key; /* lo draw << 32 | hi draw (1 + ordinal) */
    uint8_t what; /* 0 snapped and closes, 1 snapped and stays, 2 new unsnapped */
} CkPair;

typedef struct CkModel {
    const char *dump;
    const RdFrame *f;
    uint32_t w, h;
    double sx, sy, ox, oy;
    int sub;
    int64_t one;
    int extended;
    CkBuf b[2];
    CkDraw *draws;
    uint32_t nDraws, capDraws;
    uint32_t vuDraws[3], gifDraws, alphaDraws, clears;
    uint64_t tris, cutTris;
    bool oom;
} CkModel;

/* ------------------------------------------------------------- helpers */

/* vu_common.hlsli vu_rcp: a zero (or denormal) divisor gives +-Fmax */
static float ckRcp(float x)
{
    uint32_t u;
    memcpy(&u, &x, 4);
    if ((u & 0x7F800000u) == 0u) {
        const uint32_t m = (u & 0x80000000u) | 0x7F7FFFFFu;
        float r;
        memcpy(&r, &m, 4);
        return r;
    }
    return 1.0f / x;
}

/* vu_ftoi4: x * 16 truncated, saturated (NaN 0) */
static int32_t ckFtoi4(float x)
{
    const float v = x * 16.0f;
    if (v >= 2147483648.0f) {
        return INT32_MAX;
    }
    if (v <= -2147483648.0f) {
        return INT32_MIN;
    }
    return v == v ? (int32_t)v : 0;
}

static int64_t ckFloorDiv(int64_t a, int64_t b)
{
    int64_t q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) {
        q--;
    }
    return q;
}

static uint64_t ckHash(const void *p, size_t n)
{
    const uint8_t *s = p;
    uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i < n; i++) {
        h = (h ^ s[i]) * 1099511628211ull;
    }
    return h;
}

static CkDraw *ckAddDraw(CkModel *m, int l, uint32_t idx, int kind, const RdStateBlock *st)
{
    if (m->nDraws == m->capDraws) {
        const uint32_t cap = m->capDraws ? m->capDraws * 2u : 256u;
        CkDraw *d = realloc(m->draws, (size_t)cap * sizeof(*d));
        if (!d) {
            m->oom = true;
            return NULL;
        }
        m->draws = d;
        m->capDraws = cap;
    }
    CkDraw *d = &m->draws[m->nDraws++];
    memset(d, 0, sizeof(*d));
    d->list = l;
    d->idx = idx;
    d->kind = kind;
    d->alpha = st->ds.test.ate && st->ds.test.atst != RD_ATST_ALWAYS &&
               st->ds.test.afail != RD_AFAIL_ZB_ONLY;
    m->alphaDraws += d->alpha ? 1u : 0u;
    return d;
}

/* --------------------------------------------------------- the raster */

/* a corner: GS pixels, homogeneous (w 1 at a GS position), z in GS Z */
typedef struct CkCorner {
    double x, y, z, w;
} CkCorner;

static int ckZPass(const RdStateBlock *st, double z, double cur)
{
    if (!st->ds.test.zte) {
        return 1; /* ZTE 0: ALWAYS (rd_state.h) */
    }
    switch (st->ds.test.ztst) {
    case RD_ZTST_ALWAYS:
        return 1;
    case RD_ZTST_GEQUAL:
        return z >= cur;
    case RD_ZTST_GREATER:
        return z > cur;
    default:
        return 0;
    }
}

/* the centre on an edge a -> b goes to the triangle that has the edge with
   dy > 0, or dy 0 and dx < 0 (the other one traverses it the other way) */
static int ckOwns(int64_t dx, int64_t dy)
{
    return dy > 0 || (dy == 0 && dx < 0);
}

/* one triangle in sub-pixel units of SCENE's texels */
static void ckTri(CkModel *m, CkBuf *b, int64_t x0, int64_t y0, double z0, int64_t x1, int64_t y1,
                  double z1, int64_t x2, int64_t y2, double z2, uint32_t drw, uint32_t tri,
                  const RdStateBlock *st)
{
    int64_t area = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0);
    if (area == 0) {
        return;
    }
    if (area < 0) {
        int64_t t = x1;
        x1 = x2;
        x2 = t;
        t = y1;
        y1 = y2;
        y2 = t;
        const double tz = z1;
        z1 = z2;
        z2 = tz;
        area = -area;
    }
    const int64_t S = m->one, H = S / 2;
    const int64_t minx = x0 < x1 ? (x0 < x2 ? x0 : x2) : (x1 < x2 ? x1 : x2);
    const int64_t maxx = x0 > x1 ? (x0 > x2 ? x0 : x2) : (x1 > x2 ? x1 : x2);
    const int64_t miny = y0 < y1 ? (y0 < y2 ? y0 : y2) : (y1 < y2 ? y1 : y2);
    const int64_t maxy = y0 > y1 ? (y0 > y2 ? y0 : y2) : (y1 > y2 ? y1 : y2);
    int64_t i0 = -ckFloorDiv(-(minx - H), S), i1 = ckFloorDiv(maxx - H, S);
    int64_t j0 = -ckFloorDiv(-(miny - H), S), j1 = ckFloorDiv(maxy - H, S);
    i0 = i0 < 0 ? 0 : i0;
    j0 = j0 < 0 ? 0 : j0;
    i1 = i1 >= (int64_t)m->w ? (int64_t)m->w - 1 : i1;
    j1 = j1 >= (int64_t)m->h ? (int64_t)m->h - 1 : j1;
    if (i0 > i1 || j0 > j1) {
        return;
    }
    /* E_ab(p) = (xb - xa)(py - ya) - (yb - ya)(px - xa): e0 the edge 1 -> 2
       (v0's weight), e1 2 -> 0, e2 0 -> 1 */
    const int64_t ax[3] = {x1, x2, x0}, ay[3] = {y1, y2, y0};
    const int64_t bx[3] = {x2, x0, x1}, by[3] = {y2, y0, y1};
    int own[3];
    for (int e = 0; e < 3; e++) {
        own[e] = ckOwns(bx[e] - ax[e], by[e] - ay[e]);
    }
    const double inv = 1.0 / (double)area;
    const bool writes = st->ds.zwrite == RD_ZWRITE_ON;
    for (int64_t j = j0; j <= j1; j++) {
        const int64_t py = j * S + H;
        int64_t E[3], dE[3];
        const int64_t px0 = i0 * S + H;
        for (int e = 0; e < 3; e++) {
            E[e] = (bx[e] - ax[e]) * (py - ay[e]) - (by[e] - ay[e]) * (px0 - ax[e]);
            dE[e] = -(by[e] - ay[e]) * S;
        }
        for (int64_t i = i0; i <= i1; i++) {
            const int in0 = E[0] > 0 || (E[0] == 0 && own[0]);
            const int in1 = E[1] > 0 || (E[1] == 0 && own[1]);
            const int in2 = E[2] > 0 || (E[2] == 0 && own[2]);
            if (in0 && in1 && in2) {
                const double z = ((double)E[0] * z0 + (double)E[1] * z1 + (double)E[2] * z2) * inv;
                const size_t at = (size_t)j * m->w + (size_t)i;
                if (writes && ckZPass(st, z, b->z[at])) {
                    b->z[at] = z;
                    b->drw[at] = drw;
                    b->tri[at] = tri;
                }
            }
            E[0] += dE[0];
            E[1] += dE[1];
            E[2] += dE[2];
        }
    }
}

/* Sutherland-Hodgman on homogeneous corners: p[0..n) cut to pl . p >= 0 */
static int ckClip(CkCorner *p, int n, const double pl[4])
{
    CkCorner q[16];
    int k = 0;
    for (int i = 0; i < n; i++) {
        const CkCorner *a = &p[i], *b = &p[i + 1 < n ? i + 1 : 0];
        const double da = pl[0] * a->x + pl[1] * a->y + pl[2] * a->z + pl[3] * a->w;
        const double db = pl[0] * b->x + pl[1] * b->y + pl[2] * b->z + pl[3] * b->w;
        if (da >= 0.0 && k < 16) {
            q[k++] = *a;
        }
        if ((da >= 0.0) != (db >= 0.0) && k < 16) {
            const double t = da / (da - db);
            q[k].x = a->x + (b->x - a->x) * t;
            q[k].y = a->y + (b->y - a->y) * t;
            q[k].z = a->z + (b->z - a->z) * t;
            q[k].w = a->w + (b->w - a->w) * t;
            k++;
        }
    }
    memcpy(p, q, (size_t)k * sizeof(q[0]));
    return k;
}

/* a triangle's three corners drawn into b: at their positions when every
   one has w 1, else cut to 0 <= z <= w (GS Z over 2^32) and w > 0 first;
   corners far outside SCENE (a cut triangle's) cut to a box around it */
static void ckDrawTri(CkModel *m, CkBuf *b, const CkCorner c[3], uint32_t drw, uint32_t tri,
                      const RdStateBlock *st)
{
    CkCorner p[16];
    memcpy(p, c, 3 * sizeof(c[0]));
    int n = 3;
    const bool plain = c[0].w == 1.0 && c[1].w == 1.0 && c[2].w == 1.0;
    if (!plain) {
        static const double kZ0[4] = {0, 0, 1, 0}, kZ1[4] = {0, 0, -1, 4294967296.0};
        static const double kW[4] = {0, 0, 0, 1};
        n = ckClip(p, n, kZ0);
        n = ckClip(p, n, kZ1);
        n = ckClip(p, n, kW);
    }
    double tx[16], ty[16], tz[16];
    int k = 0;
    bool far = false;
    for (int i = 0; i < n; i++) {
        if (!(p[i].w > 0.0)) {
            continue;
        }
        tx[k] = (p[i].x / p[i].w - m->ox) * m->sx;
        ty[k] = (p[i].y / p[i].w - m->oy) * m->sy;
        tz[k] = p[i].z / p[i].w;
        far = far || fabs(tx[k]) > 16384.0 || fabs(ty[k]) > 16384.0;
        k++;
    }
    if (k < 3) {
        return;
    }
    if (far) {
        /* the screen polygon cut to SCENE and 64 texels around it, depth
           linear in the screen */
        CkCorner s[16];
        for (int i = 0; i < k; i++) {
            s[i] = (CkCorner){tx[i], ty[i], tz[i], 1.0};
        }
        const double planes[4][4] = {{1, 0, 0, 64.0},
                                     {-1, 0, 0, (double)m->w + 64.0},
                                     {0, 1, 0, 64.0},
                                     {0, -1, 0, (double)m->h + 64.0}};
        int q = k;
        for (int e = 0; e < 4 && q >= 3; e++) {
            q = ckClip(s, q, planes[e]);
        }
        if (q < 3) {
            return;
        }
        for (int i = 0; i < q; i++) {
            tx[i] = s[i].x;
            ty[i] = s[i].y;
            tz[i] = s[i].z;
        }
        k = q;
    }
    const double one = (double)m->one;
    int64_t X[16], Y[16];
    for (int i = 0; i < k; i++) {
        X[i] = llround(tx[i] * one);
        Y[i] = llround(ty[i] * one);
    }
    for (int i = 1; i + 1 < k; i++) {
        ckTri(m, b, X[0], Y[0], tz[0], X[i], Y[i], tz[i], X[i + 1], Y[i + 1], tz[i + 1], drw, tri,
              st);
    }
}

/* ------------------------------------------------------------ the draws */

/* a VU vertex as the shaders make it (vu_divide, vu_gs_ok) */
typedef struct CkVtx {
    float h[4];
    float px, py;
    int32_t gx, gy, gz;
    int gsOk;
} CkVtx;

/* the corner of v in the snapped (0) or unsnapped (1) form */
static CkCorner ckVuCorner(const CkVtx *v, int unsnapped)
{
    CkCorner c;
    if (v->gsOk) {
        c.x = unsnapped ? (double)v->px : (double)v->gx / 16.0;
        c.y = unsnapped ? (double)v->py : (double)v->gy / 16.0;
        c.z = (double)(uint32_t)v->gz;
        c.w = 1.0;
        return c;
    }
    c.x = v->h[0];
    c.y = v->h[1];
    c.z = 16.0 * (double)v->h[2];
    c.w = v->h[3];
    return c;
}

/* the oracle's kind for a VU draw (rd_replay_region.c regionKind without
   the clip mode), -1 none */
static int ckOracleKind(const RdCmd *c, const RdVuPayload *p)
{
    switch (p->prog) {
    case RD_PROG_PRELIT:
    case RD_PROG_LIT:
    case RD_PROG_LIT_SPEC:
    case RD_PROG_REFLECT:
        return c->type == RDC_MESH ? VU1REF_CARD_NORMAL : -1;
    case RD_PROG_SKIN:
    case RD_PROG_SKIN_SPEC:
        return c->type == RDC_SKINNED ? VU1REF_CARD_CLUSTER : -1;
    case RD_PROG_GRID:
    case RD_PROG_GRID_LIT:
        return c->type == RDC_GRID ? VU1REF_CARD_MESH : -1;
    default:
        return -1;
    }
}

static void ckVuDraw(CkModel *m, int l, uint32_t idx, const RdCmd *c, const RdStateBlock *st)
{
    const RdFrame *f = m->f;
    RdVuPayload p;
    if ((uint64_t)c->u[1] + sizeof(p) + sizeof(RdVuBlock) > f->payloadSize) {
        return;
    }
    memcpy(&p, f->payload + c->u[1], sizeof(p));
    const int kind = ckOracleKind(c, &p);
    if (kind < 0) {
        return;
    }
    const float (*mem)[4] = (const float (*)[4])(const void *)(f->payload + c->u[1] + sizeof(p));
    static float bones[240][4];
    const float (*after)[4] = mem + 36;
    const uint64_t afterAt = (uint64_t)c->u[1] + sizeof(p) + sizeof(RdVuBlock);
    uint64_t boneHash = 0;
    if (kind == VU1REF_CARD_CLUSTER) {
        const uint32_t nb = p.boneQw < 240u ? p.boneQw : 240u;
        if (afterAt + (uint64_t)nb * 16 > f->payloadSize) {
            return;
        }
        memset(bones, 0, sizeof(bones));
        memcpy(bones, after, (size_t)nb * 16);
        boneHash = ckHash(bones, (size_t)nb * 16);
    }
    const RdMeshRec *mr = NULL;
    uint32_t nv = 0, qpv = 0, kickCount = 0, vpb = 0, stride = 0;
    uint32_t *kicks = NULL;
    const float (*gridQw)[4] = NULL;
    if (c->type == RDC_GRID) {
        vpb = p.vertsPerBatch;
        qpv = p.qwPerVertex;
        stride = 3 + vpb * qpv + 1;
        if (vpb < 3 || qpv == 0 || p.batchCount == 0 ||
            (uint64_t)p.batchCount * stride > p.streamQw ||
            afterAt + ((uint64_t)p.boneQw + p.streamQw) * 16 > f->payloadSize) {
            return;
        }
        gridQw = after + p.boneQw;
        nv = p.batchCount * vpb;
        kicks = malloc((size_t)nv * sizeof(uint32_t));
        if (!kicks) {
            m->oom = true;
            return;
        }
        for (uint32_t bt = 0; bt < p.batchCount; bt++) {
            for (uint32_t v = 2; v < vpb; v++) {
                kicks[kickCount++] = bt * vpb + v;
            }
        }
    } else {
        mr = rd__mesh_rec(c->u[0]);
        if (!mr || !mr->stream || !mr->vu || mr->batchCount == 0) {
            return;
        }
        nv = mr->vertexCount;
        qpv = mr->qwPerVertex;
        uint32_t last = p.firstBatch + p.batchCount;
        if (last > mr->batchCount || p.batchCount == 0) {
            last = mr->batchCount;
        }
        if (p.firstBatch >= last) {
            return;
        }
        const RdVuBatchRec *b0 = &mr->batches[p.firstBatch], *b1 = &mr->batches[last - 1];
        const uint32_t end =
            rd__vu_sheet_end(mr, b1->firstIndex + b1->indexCount, m->extended != 0);
        const uint32_t n = end > b0->firstIndex ? (end - b0->firstIndex) / 3 : 0;
        kicks = malloc((size_t)(n ? n : 1) * sizeof(uint32_t));
        if (!kicks) {
            m->oom = true;
            return;
        }
        for (uint32_t i = 0; i < n && b0->firstIndex + 3 * i < mr->indexCount; i++) {
            const uint32_t k = (mr->index[b0->firstIndex + 3 * i] & ICO_VU_INDEX_MASK) >> 2;
            if (k >= 2 && k < nv) {
                kicks[kickCount++] = k;
            }
        }
    }
    CkVtx *vx = calloc(nv ? nv : 1, sizeof(CkVtx));
    CkDraw *d = vx ? ckAddDraw(m, l, idx,
                               c->type == RDC_GRID      ? K_GRID
                               : c->type == RDC_SKINNED ? K_SKIN
                                                        : K_MESH,
                               st)
                   : NULL;
    if (!vx || !d) {
        m->oom = true;
        free(vx);
        free(kicks);
        return;
    }
    const uint32_t drw = m->nDraws; /* 1 + the ordinal */
    d->mesh = mr ? c->u[0] : 0u;
    d->name = mr ? mr->name : "grid";
    memcpy(d->mat, kind == VU1REF_CARD_CLUSTER ? mem + 4 : mem + 16, sizeof(d->mat));
    d->bones = boneHash;
    m->vuDraws[d->kind]++;
    float lo[4] = {0}, hi[4] = {0};
    for (uint32_t v = 0; v < nv; v++) {
        const float (*q)[4] =
            mr ? (const float (*)[4])(mr->stream + (size_t)v * qpv)
               : gridQw + (size_t)(v / vpb) * stride + 3 + (size_t)(v % vpb) * qpv;
        CkVtx *o = &vx[v];
        vu1ref_region_position(kind, mem, (const float (*)[4])bones, q, o->h, lo, hi);
        const float r = ckRcp(o->h[3]);
        o->px = o->h[0] * r;
        o->py = o->h[1] * r;
        const float pz = o->h[2] * r;
        o->gx = ckFtoi4(o->px);
        o->gy = ckFtoi4(o->py);
        o->gz = ckFtoi4(pz);
        o->gsOk = o->h[3] > 0.0f && o->gz >= 0 && o->gz != INT32_MAX && o->gx != INT32_MAX &&
                  o->gx != INT32_MIN && o->gy != INT32_MAX && o->gy != INT32_MIN;
    }
    for (uint32_t i = 0; i < kickCount; i++) {
        const uint32_t k = kicks[i];
        const uint32_t marks = mr ? rd__mesh_kick_mark(mr, k) : 0u;
        if (marks & ICO_VU_MARK_HIDE) {
            continue;
        }
        const CkVtx *a = &vx[k - 2], *b = &vx[k - 1], *cc = &vx[k];
        const bool cut = !(a->gsOk && b->gsOk && cc->gsOk);
        const uint32_t tri = (i & ~CK_CUT) | (cut ? CK_CUT : 0u);
        m->tris++;
        m->cutTris += cut ? 1u : 0u;
        for (int s = 0; s < 2; s++) {
            const CkCorner cs[3] = {ckVuCorner(a, s), ckVuCorner(b, s), ckVuCorner(cc, s)};
            ckDrawTri(m, &m->b[s], cs, drw, tri, st);
        }
    }
    free(vx);
    free(kicks);
}

/* a screen-prim draw (doScreen's positions: X and Y clamped to 16 bits) */
static void ckScreenDraw(CkModel *m, int l, uint32_t idx, const RdCmd *c, const RdStateBlock *st)
{
    const RdFrame *f = m->f;
    const uint32_t n = c->u[1];
    const int prim = c->b[0];
    if (n < 2 || (uint64_t)c->u[0] + (uint64_t)n * sizeof(RdScreenVtx) > f->payloadSize ||
        (prim != RD_PRIM_TRIANGLES && prim != RD_PRIM_TRIANGLE_STRIP &&
         prim != RD_PRIM_TRIANGLE_FAN && prim != RD_PRIM_SPRITES)) {
        return;
    }
    CkDraw *d = ckAddDraw(m, l, idx, K_GIF, st);
    if (!d) {
        return;
    }
    const uint32_t drw = m->nDraws;
    d->name = prim == RD_PRIM_SPRITES ? "sprites" : "triangles";
    m->gifDraws++;
    const uint8_t *base = f->payload + c->u[0];
    uint32_t tri = 0;
    for (uint32_t i = 0;; i++) {
        RdScreenVtx v[4];
        int corners = 3;
        if (prim == RD_PRIM_TRIANGLES) {
            if (3 * i + 2 >= n) {
                break;
            }
            for (int k = 0; k < 3; k++) {
                memcpy(&v[k], base + (size_t)(3 * i + (uint32_t)k) * sizeof(RdScreenVtx),
                       sizeof(v[0]));
            }
        } else if (prim == RD_PRIM_TRIANGLE_STRIP || prim == RD_PRIM_TRIANGLE_FAN) {
            if (i + 2 >= n) {
                break;
            }
            const uint32_t i0 = prim == RD_PRIM_TRIANGLE_FAN ? 0u : i;
            memcpy(&v[0], base + (size_t)i0 * sizeof(RdScreenVtx), sizeof(v[0]));
            memcpy(&v[1], base + (size_t)(i + 1) * sizeof(RdScreenVtx), sizeof(v[0]));
            memcpy(&v[2], base + (size_t)(i + 2) * sizeof(RdScreenVtx), sizeof(v[0]));
        } else {
            if (2 * i + 1 >= n) {
                break;
            }
            RdScreenVtx a, b;
            memcpy(&a, base + (size_t)(2 * i) * sizeof(RdScreenVtx), sizeof(a));
            memcpy(&b, base + (size_t)(2 * i + 1) * sizeof(RdScreenVtx), sizeof(b));
            /* the sprite's rectangle at the second vertex's Z */
            v[0] = a;
            v[1] = a;
            v[1].x = b.x;
            v[2] = b;
            v[3] = a;
            v[3].y = b.y;
            for (int k = 0; k < 4; k++) {
                v[k].z = b.z;
            }
            corners = 4;
        }
        CkCorner cs[4];
        for (int k = 0; k < corners; k++) {
            const int32_t x = v[k].x < 0 ? 0 : (v[k].x > 0xFFFF ? 0xFFFF : v[k].x);
            const int32_t y = v[k].y < 0 ? 0 : (v[k].y > 0xFFFF ? 0xFFFF : v[k].y);
            cs[k] = (CkCorner){(double)x / 16.0, (double)y / 16.0, (double)v[k].z, 1.0};
        }
        for (int s = 0; s < 2; s++) {
            ckDrawTri(m, &m->b[s], cs, drw, tri, st);
            if (corners == 4) {
                const CkCorner c2[3] = {cs[0], cs[2], cs[3]};
                ckDrawTri(m, &m->b[s], c2, drw, tri, st);
            }
        }
        tri++;
        m->tris += corners == 4 ? 2u : 1u;
    }
}

static void ckCmd(void *user, int l, uint32_t idx, const RdCmd *c, const RdStateBlock *st)
{
    CkModel *m = user;
    if (l > 6 || m->oom) {
        return;
    }
    const uint32_t scene = RD_TARGET_SCENE + 1u;
    if (c->type == RDC_CLEAR) {
        if (c->u[0] == scene && c->b[4]) {
            const size_t n = (size_t)m->w * m->h;
            for (int s = 0; s < 2; s++) {
                for (size_t i = 0; i < n; i++) {
                    m->b[s].z[i] = (double)c->u[1];
                    m->b[s].drw[i] = 0;
                    m->b[s].tri[i] = 0;
                }
            }
            m->clears++;
        }
        return;
    }
    if (st->color != scene || st->depth != scene || st->ds.zwrite != RD_ZWRITE_ON) {
        return;
    }
    if (c->type == RDC_MESH || c->type == RDC_SKINNED || c->type == RDC_GRID) {
        ckVuDraw(m, l, idx, c, st);
    } else if (c->type == RDC_SCREEN) {
        ckScreenDraw(m, l, idx, c, st);
    }
}

/* ----------------------------------------------------- the filler's test */

static double ckDepth(const CkBuf *b, const CkModel *m, int x, int y)
{
    if (x < 0 || y < 0 || x >= (int)m->w || y >= (int)m->h) {
        return 0.0;
    }
    return b->z[(size_t)y * m->w + (size_t)x];
}

/* crack_front */
static int ckFront(double dq, double dp, double share)
{
    return dq > 0.0 && dq - dp > dq * share;
}

/* crack_end */
static int ckEnd(const CkBuf *b, const CkModel *m, int x, int y, int stx, int sty, int reach,
                 double dp, double share, double *d)
{
    int found = 0;
    *d = 0.0;
    for (int k = 3; k >= 1; k--) {
        const double dk = ckDepth(b, m, x + stx * k, y + sty * k);
        if (k <= reach && ckFront(dk, dp, share)) {
            found = k;
            *d = dk;
        }
    }
    return found;
}

/* crack_behind */
static int ckBehind(const CkBuf *b, const CkModel *m, int x, int y, int stx, int sty, int a, int bb,
                    double da, double db, double dp, double share)
{
    const double drop = (da < db ? da : db) - dp;
    if (fabs(da - db) > 0.5 * drop) {
        return 0;
    }
    const double ea = da + (da - ckDepth(b, m, x - stx * (a + 1), y - sty * (a + 1))) * (double)a;
    const double eb =
        db + (db - ckDepth(b, m, x + stx * (bb + 1), y + sty * (bb + 1))) * (double)bb;
    const double e = ea < eb ? ea : eb;
    return e - dp > e * share;
}

/* crack_at (the general form): 1 a crack, its two ends' texels in end[] */
static int ckAt(const CkBuf *b, const CkModel *m, int x, int y, int rx, int ry, double share,
                size_t end[2])
{
    const double dp = ckDepth(b, m, x, y);
    int run = 4;
    double da, db;
    const int l = ckEnd(b, m, x, y, -1, 0, rx, dp, share, &da);
    const int r = ckEnd(b, m, x, y, 1, 0, rx, dp, share, &db);
    if (l > 0 && r > 0 && l + r - 1 <= rx &&
        (dp == 0.0 || ckBehind(b, m, x, y, 1, 0, l, r, da, db, dp, share))) {
        run = l + r - 1;
        end[0] = (size_t)y * m->w + (size_t)(x - l);
        end[1] = (size_t)y * m->w + (size_t)(x + r);
    }
    const int u = ckEnd(b, m, x, y, 0, -1, ry, dp, share, &da);
    const int d = ckEnd(b, m, x, y, 0, 1, ry, dp, share, &db);
    if (u > 0 && d > 0 && u + d - 1 <= ry && u + d - 1 < run &&
        (dp == 0.0 || ckBehind(b, m, x, y, 0, 1, u, d, da, db, dp, share))) {
        run = u + d - 1;
        end[0] = (size_t)(y - u) * m->w + (size_t)x;
        end[1] = (size_t)(y + d) * m->w + (size_t)x;
    }
    return run <= 3;
}

static int ckSameMatrix(const CkDraw *a, const CkDraw *b)
{
    return a->kind == b->kind && a->mesh == b->mesh && a->bones == b->bones &&
           memcmp(a->mat, b->mat, sizeof(a->mat)) == 0;
}

/* the class of a crack whose ends are texels e[0], e[1] of b */
static int ckClass(const CkModel *m, const CkBuf *b, const size_t e[2], int *cut, int *alpha)
{
    const uint32_t da = b->drw[e[0]], db = b->drw[e[1]];
    const uint32_t ta = b->tri[e[0]], tb = b->tri[e[1]];
    *cut = ((ta | tb) & CK_CUT) != 0u && da && db;
    *alpha = 0;
    if (!da || !db) {
        return C_CLEAR;
    }
    const CkDraw *A = &m->draws[da - 1], *B = &m->draws[db - 1];
    *alpha = A->alpha || B->alpha;
    if (A->kind == K_GIF || B->kind == K_GIF) {
        return A->kind == K_GIF && B->kind == K_GIF ? C_GIF : C_VUGIF;
    }
    if (da == db) {
        return (ta & ~CK_CUT) == (tb & ~CK_CUT) ? C_TRI : C_DRAW;
    }
    return ckSameMatrix(A, B) ? C_MATRIX : C_TWO;
}

static void ckCount(CkClassCount *k, int cls, int cut, int alpha, int zero)
{
    k->n[cls]++;
    k->cut += cut ? 1u : 0u;
    k->alpha += alpha ? 1u : 0u;
    k->zero += zero ? 1u : 0u;
    k->behind += zero ? 0u : 1u;
    k->all++;
}

static void ckClassText(const CkClassCount *k, char *out, size_t cap)
{
    size_t at = 0;
    for (int c = 0; c < C_COUNT && at < cap; c++) {
        const int w = snprintf(out + at, cap - at, "%s%s %llu", c ? ", " : "", kClassName[c],
                               (unsigned long long)k->n[c]);
        at += w > 0 ? (size_t)w : 0u;
    }
    if (at < cap) {
        snprintf(out + at, cap - at, "; with a cut end %llu, with an alpha-tested end %llu",
                 (unsigned long long)k->cut, (unsigned long long)k->alpha);
    }
}

static uint64_t ckKey(const CkBuf *b, const size_t e[2])
{
    const uint64_t a = b->drw[e[0]], c = b->drw[e[1]];
    return a < c ? (a << 32) | c : (c << 32) | a;
}

static int ckPairCmp(const void *x, const void *y)
{
    const CkPair *a = x, *b = y;
    return a->key < b->key ? -1 : a->key > b->key ? 1 : (int)a->what - (int)b->what;
}

typedef struct CkPairRow {
    uint64_t key, snapped, stay, fresh;
} CkPairRow;

static int ckRowCmp(const void *x, const void *y)
{
    const CkPairRow *a = x, *b = y;
    const uint64_t na = a->snapped + a->fresh, nb = b->snapped + b->fresh;
    return na > nb ? -1 : na < nb ? 1 : (a->key < b->key ? -1 : a->key > b->key);
}

static void ckDrawText(const CkModel *m, uint32_t drw, char *out, size_t cap)
{
    if (!drw || drw > m->nDraws) {
        snprintf(out, cap, "the clear");
        return;
    }
    const CkDraw *d = &m->draws[drw - 1];
    snprintf(out, cap, "%d:%u %s %.24s", d->list, d->idx, kKindName[d->kind],
             d->name ? d->name : "?");
}

/* ------------------------------------------------------------ the model */

static bool ckRun(const char *dump, const RdFrame *f, double sx, double sy, uint32_t w, uint32_t h,
                  int sub)
{
    CkModel m;
    memset(&m, 0, sizeof(m));
    m.dump = dump;
    m.f = f;
    m.w = w;
    m.h = h;
    m.sx = sx;
    m.sy = sy;
    m.ox = 2048.0 - (double)(f->gsW >> 1);
    m.oy = 2048.0 - (double)(f->gsH >> 1);
    m.sub = sub;
    m.one = (int64_t)1 << sub;
    m.extended = rd__vu_extended() ? 1 : 0;
    const size_t n = (size_t)w * h;
    for (int s = 0; s < 2; s++) {
        m.b[s].z = calloc(n, sizeof(double));
        m.b[s].drw = calloc(n, sizeof(uint32_t));
        m.b[s].tri = calloc(n, sizeof(uint32_t));
        if (!m.b[s].z || !m.b[s].drw || !m.b[s].tri) {
            m.oom = true;
        }
    }
    CkPair *pairs = NULL;
    size_t nPairs = 0, capPairs = 0;
    bool ok = !m.oom;
    if (ok) {
        rd__join_parts(f, (int)f->keep);
        RdStateBlock st = f->startState;
        rd__walk(f, (int)f->keep, &st, ckCmd, &m);
        ok = !m.oom;
    }
    const int rx = sx > 1.0 ? (int)fmin(ceil(sx * 0.5), 3.0) : 0;
    const int ry = sy > 1.0 ? (int)fmin(ceil(sy * 0.5), 3.0) : 0;
    const double share = 1.0 / (double)RD_CRACK_BEHIND;
    CkClassCount snap, stay, fresh;
    memset(&snap, 0, sizeof(snap));
    memset(&stay, 0, sizeof(stay));
    memset(&fresh, 0, sizeof(fresh));
    uint64_t unsnapAll = 0, unsnapZero = 0;
    for (uint32_t y = 0; ok && y < h; y++) {
        for (uint32_t x = 0; x < w; x++) {
            size_t e0[2] = {0, 0}, e1[2] = {0, 0};
            const int c0 = ckAt(&m.b[0], &m, (int)x, (int)y, rx, ry, share, e0);
            const int c1 = ckAt(&m.b[1], &m, (int)x, (int)y, rx, ry, share, e1);
            const size_t at = (size_t)y * w + x;
            int what = -1;
            if (c1) {
                unsnapAll++;
                unsnapZero += m.b[1].z[at] == 0.0 ? 1u : 0u;
            }
            if (c0) {
                int cut, alpha;
                const int cls = ckClass(&m, &m.b[0], e0, &cut, &alpha);
                ckCount(&snap, cls, cut, alpha, m.b[0].z[at] == 0.0);
                if (c1) {
                    ckCount(&stay, cls, cut, alpha, m.b[0].z[at] == 0.0);
                }
                what = c1 ? 1 : 0;
            } else if (c1) {
                int cut, alpha;
                const int cls = ckClass(&m, &m.b[1], e1, &cut, &alpha);
                ckCount(&fresh, cls, cut, alpha, m.b[1].z[at] == 0.0);
                what = 2;
            }
            if (what >= 0) {
                if (nPairs == capPairs) {
                    const size_t cap = capPairs ? capPairs * 2 : 1024;
                    CkPair *g = realloc(pairs, cap * sizeof(*g));
                    if (!g) {
                        ok = false;
                        break;
                    }
                    pairs = g;
                    capPairs = cap;
                }
                pairs[nPairs].key = ckKey(what == 2 ? &m.b[1] : &m.b[0], what == 2 ? e1 : e0);
                pairs[nPairs].what = (uint8_t)what;
                nPairs++;
            }
        }
    }
    if (ok) {
        printf("%s: crack model: %gx%g: SCENE %ux%u texels, reach %dx%d, sub-pixel %d bits: %u VU "
               "draws (%u meshes, %u skinned, %u grids) and %u screen-prim draws of lists 0-6 "
               "write SCENE's depth (%u alpha-tested), %llu triangles drawn (%llu cut by the GPU's "
               "clip), %u depth clears\n",
               dump, sx, sy, w, h, rx, ry, sub, m.vuDraws[0] + m.vuDraws[1] + m.vuDraws[2],
               m.vuDraws[0], m.vuDraws[1], m.vuDraws[2], m.gifDraws, m.alphaDraws,
               (unsigned long long)m.tris, (unsigned long long)m.cutTris, m.clears);
        char a[400], b[400];
        ckClassText(&snap, a, sizeof(a));
        ckClassText(&stay, b, sizeof(b));
        printf("%s: crack model: %gx%g snapped: %llu cracks (%llu at depth 0, %llu behind a "
               "farther surface): %s; unsnapped they stay: %llu: %s\n",
               dump, sx, sy, (unsigned long long)snap.all, (unsigned long long)snap.zero,
               (unsigned long long)snap.behind, a, (unsigned long long)stay.all, b);
        ckClassText(&fresh, a, sizeof(a));
        printf("%s: crack model: %gx%g unsnapped: %llu cracks (%llu at depth 0, %llu behind): "
               "%llu stay of the snapped %llu, %llu new: %s\n",
               dump, sx, sy, (unsigned long long)unsnapAll, (unsigned long long)unsnapZero,
               (unsigned long long)(unsnapAll - unsnapZero), (unsigned long long)stay.all,
               (unsigned long long)snap.all, (unsigned long long)fresh.all, a);
        /* the pairs with the most cracks */
        qsort(pairs, nPairs, sizeof(*pairs), ckPairCmp);
        CkPairRow *rows = calloc(nPairs ? nPairs : 1, sizeof(*rows));
        size_t nRows = 0;
        for (size_t i = 0; rows && i < nPairs; i++) {
            if (!nRows || rows[nRows - 1].key != pairs[i].key) {
                rows[nRows++].key = pairs[i].key;
            }
            CkPairRow *r = &rows[nRows - 1];
            r->snapped += pairs[i].what < 2 ? 1u : 0u;
            r->stay += pairs[i].what == 1 ? 1u : 0u;
            r->fresh += pairs[i].what == 2 ? 1u : 0u;
        }
        if (rows) {
            qsort(rows, nRows, sizeof(*rows), ckRowCmp);
        }
        for (size_t i = 0; rows && i < nRows && i < CK_PAIRS_SHOWN; i++) {
            char ta[96], tb[96];
            ckDrawText(&m, (uint32_t)(rows[i].key >> 32), ta, sizeof(ta));
            ckDrawText(&m, (uint32_t)(rows[i].key & 0xFFFFFFFFu), tb, sizeof(tb));
            printf("%s: crack model: %gx%g pair %s and %s: %llu snapped (%llu stay), %llu new "
                   "unsnapped\n",
                   dump, sx, sy, ta, tb, (unsigned long long)rows[i].snapped,
                   (unsigned long long)rows[i].stay, (unsigned long long)rows[i].fresh);
        }
        printf("%s: crack model: %gx%g: %zu draw pairs hold a crack\n", dump, sx, sy, nRows);
        free(rows);
    } else {
        fprintf(stderr, "%s: crack model: %gx%g: no memory\n", dump, sx, sy);
    }
    free(pairs);
    for (int s = 0; s < 2; s++) {
        free(m.b[s].z);
        free(m.b[s].drw);
        free(m.b[s].tri);
    }
    free(m.draws);
    return ok;
}

bool rd_crack_model_parse(const char *spec, RdCrackModelOpts *o)
{
    o->n = 0;
    const char *s = spec;
    while (*s) {
        if (o->n >= RD_CRACK_MODEL_MAX) {
            return false;
        }
        char *end = NULL;
        const double a = strtod(s, &end);
        if (!end || end == s || *end != 'x' || !(a > 0.0) || a > 16.0 * 4096.0) {
            return false;
        }
        const char *t = end + 1;
        const int k = o->n;
        if (*t == '\0' || *t == ',') {
            if (a > 16.0) {
                return false;
            }
            o->sx[k] = o->sy[k] = a;
            o->tw[k] = o->th[k] = 0;
        } else {
            const double b = strtod(t, &end);
            if (!end || end == t || (*end != '\0' && *end != ',') || !(b >= 1.0) || b > 65536.0 ||
                a < 1.0 || a != floor(a) || b != floor(b)) {
                return false;
            }
            o->tw[k] = (unsigned)a;
            o->th[k] = (unsigned)b;
            o->sx[k] = o->sy[k] = 0.0;
            t = end;
        }
        o->n++;
        s = *t == ',' ? t + 1 : t;
        if (*t == '\0') {
            break;
        }
    }
    return o->n > 0;
}

bool rd_replay_crack_model(const char *dump, const RdFrame *f, const RdCrackModelOpts *o)
{
    if (!f->gsW || !f->gsH) {
        fprintf(stderr, "%s: crack model: the frame has no GS size\n", dump);
        return false;
    }
    const int sub = o->subBits >= 4 && o->subBits <= 12 ? o->subBits : 8;
    bool any = false;
    for (int k = 0; k < o->n; k++) {
        double sx = o->sx[k], sy = o->sy[k];
        uint32_t w = o->tw[k], h = o->th[k];
        if (w) {
            sx = (double)w / (double)f->gsW;
            sy = (double)h / (double)f->gsH;
        } else {
            w = (uint32_t)ceil((double)f->gsW * sx);
            h = (uint32_t)ceil((double)f->gsH * sy);
        }
        any = ckRun(dump, f, sx, sy, w, h, sub) || any;
    }
    return any;
}
