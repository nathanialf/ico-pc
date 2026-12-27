/* rd_replay_sheettri.c: rd_replay_tool --sheet-tris WxH (a developer's measure for the
 * additive sheets unit, rd_sheet_add.h).
 *
 * The question: how many of lists 4-6's additive sheets' fragments a bound per triangle
 * would leave out, against the unit's bound per draw.  The candidates are rd_sheet_add.c's
 * (a list 4-6 MESH on SCENE drawn as Cs FIX + Cd, ABE, no PABE, no DATE, no PRIM.AA1,
 * COLCLAMP 1; the alpha proof and the depth rule are the unit's and not repeated here).
 * For each triangle the draw would rasterise (the index list as rd_replay_crack.c walks it,
 * the content table's hidden triangles left out, the extended picture's tiles drawn):
 *   - its corners through the CPU oracle (vu1ref_region_position) to GS pixels, then to
 *     SCENE's W x H texels (the GS height over H, centred on GS X 2048), the texel centres
 *     it covers counted with the GPU's fill rule (8 sub-pixel bits), cut by the GPU's clip
 *     where a corner has no GS position;
 *   - its vertex colour's largest: the three corners' colour qwords (a prelit stream) as
 *     vu_prelit_vertex converts them, plus one where they differ;
 *   - its texture's largest R, G or B inside its UV box (the corners' S and T plus the
 *     state's UV offset): at every GS level the texture holds (all of them, whatever the
 *     level the GS would pick), and at the base widened to the blocks of the largest
 *     generated level the triangle could select (its texels a SCENE texel at the corner
 *     whose texture is most squeezed, the affine map times the corners' w ratio, plus a
 *     level), each texel range widened by the bilinear neighbour and wrapped (REPEAT) or
 *     clamped as the state says;
 *   - b = (Cs FIX + 64) >> 7, the unit's measured "near" class (lavapipe's and the
 *     phone's self-test), Cs = MODULATE's min((T C) >> 7, 255), DECAL's T.
 * Triangles are left out smallest bound first under the unit's overlap rule: the summed
 * bound at every 64 x 64 GS pixel cell the triangle touches stays at most 2 (b = 0 always
 * taken), with the cells its box touches ("box") and, apart, the cells its covered texel
 * centres lie in ("covered").  The unit's own per-draw bound is printed beside it.
 *
 * The depth part (the question of the clouds hidden per pixel): SCENE's depth after lists
 * 0-3's draws that write it (VU meshes, skinned and grid draws, screen prims, SCENE's depth
 * clears; rd_replay_crack.c's walk, the corners' GS Z interpolated across the screen), and
 * each candidate's fragments tested GEQUAL against it: the fragments that fail, the
 * triangles every fragment of which fails, the writers in front, the candidate's GS Z and
 * the least depth under it; and those failing by the culler's margin (4096 + Z / 2^17,
 * rd_vis_hiz.c) inside one writer's interior (every texel within 2 GS pixels written by
 * the same draw: no seam between draws, no edge of the written depth) and inside one
 * group's (the draws of one mesh under the same model-to-GS rows, whose shared vertices
 * the GPU places alike).  A model, not a proof: the pixel grid of one scale.
 *
 * Lines ("<dump>: sheet tris: ..."): a line a candidate (list:index, mesh, program, FIX,
 * triangles, fragments, the per-draw bound, the fragments by triangle bound 0 / 1 / 2 /
 * more, those left out by the box and covered rules), a depth line for a candidate with a
 * failing fragment, then the totals. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_mesh.h"
#include "rd_replay_folddesign.h"
#include "rd_replay_sheettri.h"
#include "rd_sheet_add.h"
#include "rd_zhide.h"
#include "../vu1_ref/vu1_ref.h"
#include "../../shaders/shader_consts.h"

#define ST_GRID 64 /* RD_SADD_GRID */
#define ST_CELL 64 /* RD_SADD_CELL, GS pixels */
#define ST_SUB 8

typedef struct StTri {
    uint32_t draw;
    uint64_t frags, zfail, zinner[2];
    uint8_t bound, whole;
    uint8_t c0, r0, c1, r1;
    uint64_t cov[ST_GRID]; /* row r's covered cells */
} StTri;

typedef struct StDraw {
    int list;
    uint32_t idx;
    const char *name;
    int prog, prelit, fix, gsLevels, rev2Bound, rev2Why;
    uint32_t tris;
    uint64_t frags, byBound[4], outBox, outCov, outBoxTris, outCovTris;
    uint64_t zfail, zfailTris, zfailTrisFrags; /* failing GEQUAL on the CPU depth */
    /* failing inside one writer's interior [0], one group's [1] */
    uint64_t zinner[2], innerTris[2], innerTrisFrags[2];
    uint32_t top[3];
    uint64_t topN[3];
    double zmin, zmax; /* the candidate's fragments' GS Z */
    double occMin;     /* the least depth under its fragments */
    /* the texture account (BOAT42): the corners' UV range, the texture's size, and inside
       that range the texels whose term is 0 at the draw's largest vertex colour (the
       share in 1/1000) with the bounding box of the others, normalised */
    double uv[4];
    uint32_t vhi, texW, texH;
    int texFmt, emptyMil;
    double nz[4];
    char texName[24];
    /* the fold account (SHEETFOLD): the run of consecutive sheets it joins, its texture,
       its vertex colours alike, its corners' w alike, the first triangle's affine UV map
       (u, v = a + b x + c y over SCENE texels) and the largest miss of the others' corners
       against it in texels */
    uint32_t group, texId, foldOk;
    int texFn, colConst;
    double wlo, whi, map[6], mapDev;
    uint64_t pass;
    uint32_t layer; /* its index in its run (the fold design's mask bit) */
} StDraw;

typedef struct StModel {
    const char *dump;
    const RdFrame *f;
    uint32_t w, h;
    double s, ox, oy;
    int *cellX, *cellY;
    StTri *tris;
    uint32_t nTris, capTris;
    StDraw *draws;
    uint32_t nDraws, capDraws;
    /* SCENE's depth from lists 0-3's draws that write it (GS Z, 0 unwritten) and the
       writer (1 + its index in wr) */
    double *z;
    uint32_t *zw;

    struct {
        int list;
        uint32_t idx;
        const char *name;
        uint32_t group; /* 1 + the first writer of the same mesh and model-to-GS rows */
        float mat[4][4];
    } *wr;

    uint32_t nWr, capWr;
    uint32_t *hist; /* the current candidate's failing fragments by writer */
    /* 1 where every texel within 2 GS pixels has the same writer (one draw's interior: no
       seam between two draws, no edge of the written depth); made at the first candidate */
    uint8_t *inner; /* bit 0 by writer, bit 1 by group of writers (same mesh, same rows) */
    bool oom;
    /* the fold account: layers a pixel (all, passing GEQUAL), the frame's and the current
       run's; gap: an action not accounted since the last candidate */
    uint8_t *layAll, *layPass, *gAll, *gPass;
    uint32_t *gMask, *gPMask; /* the run's layers a texel (bit = StDraw.layer), passing */
    uint32_t nGroups;
    bool gap;
} StModel;

static float stRcp(float x)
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

static int32_t stFtoi4(float x)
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

static int64_t stFloorDiv(int64_t a, int64_t b)
{
    int64_t q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) {
        q--;
    }
    return q;
}

/* ---------------------------------------------------------- the raster */

typedef struct StCorner {
    double x, y, z, w;
} StCorner;

static int stClip(StCorner *p, int n, const double pl[4])
{
    StCorner q[16];
    int k = 0;
    for (int i = 0; i < n; i++) {
        const StCorner *a = &p[i], *b = &p[i + 1 < n ? i + 1 : 0];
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

static int stOwns(int64_t dx, int64_t dy)
{
    return dy > 0 || (dy == 0 && dx < 0);
}

/* t a candidate's triangle (counted, cells, tested against the depth; d its draw), or
   t NULL: a writer (wr) under the state st writes the depth */
static void stRasterTri(StModel *m, StTri *t, StDraw *d, const RdStateBlock *st, uint32_t wr,
                        int64_t x0, int64_t y0, double z0, int64_t x1, int64_t y1, double z1,
                        int64_t x2, int64_t y2, double z2)
{
    int64_t area = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0);
    if (area == 0) {
        return;
    }
    if (area < 0) {
        int64_t q = x1;
        x1 = x2;
        x2 = q;
        q = y1;
        y1 = y2;
        y2 = q;
        const double qz = z1;
        z1 = z2;
        z2 = qz;
        area = -area;
    }
    const double inv = 1.0 / (double)area;
    const int64_t S = (int64_t)1 << ST_SUB, H = S / 2;
    const int64_t minx = x0 < x1 ? (x0 < x2 ? x0 : x2) : (x1 < x2 ? x1 : x2);
    const int64_t maxx = x0 > x1 ? (x0 > x2 ? x0 : x2) : (x1 > x2 ? x1 : x2);
    const int64_t miny = y0 < y1 ? (y0 < y2 ? y0 : y2) : (y1 < y2 ? y1 : y2);
    const int64_t maxy = y0 > y1 ? (y0 > y2 ? y0 : y2) : (y1 > y2 ? y1 : y2);
    int64_t i0 = -stFloorDiv(-(minx - H), S), i1 = stFloorDiv(maxx - H, S);
    int64_t j0 = -stFloorDiv(-(miny - H), S), j1 = stFloorDiv(maxy - H, S);
    i0 = i0 < 0 ? 0 : i0;
    j0 = j0 < 0 ? 0 : j0;
    i1 = i1 >= (int64_t)m->w ? (int64_t)m->w - 1 : i1;
    j1 = j1 >= (int64_t)m->h ? (int64_t)m->h - 1 : j1;
    if (i0 > i1 || j0 > j1) {
        return;
    }
    const int64_t ax[3] = {x1, x2, x0}, ay[3] = {y1, y2, y0};
    const int64_t bx[3] = {x2, x0, x1}, by[3] = {y2, y0, y1};
    int own[3];
    for (int e = 0; e < 3; e++) {
        own[e] = stOwns(bx[e] - ax[e], by[e] - ay[e]);
    }
    for (int64_t j = j0; j <= j1; j++) {
        const int64_t py = j * S + H, px0 = i0 * S + H;
        int64_t E[3], dE[3];
        for (int e = 0; e < 3; e++) {
            E[e] = (bx[e] - ax[e]) * (py - ay[e]) - (by[e] - ay[e]) * (px0 - ax[e]);
            dE[e] = -(by[e] - ay[e]) * S;
        }
        const int cy = m->cellY[j];
        for (int64_t i = i0; i <= i1; i++) {
            if ((E[0] > 0 || (E[0] == 0 && own[0])) && (E[1] > 0 || (E[1] == 0 && own[1])) &&
                (E[2] > 0 || (E[2] == 0 && own[2]))) {
                const double z = ((double)E[0] * z0 + (double)E[1] * z1 + (double)E[2] * z2) * inv;
                const size_t at = (size_t)j * m->w + (size_t)i;
                if (t) {
                    const bool pass = z >= m->z[at];
                    m->layAll[at] += m->layAll[at] < 255u;
                    m->layPass[at] += pass && m->layPass[at] < 255u;
                    m->gAll[at] += m->gAll[at] < 255u;
                    m->gPass[at] += pass && m->gPass[at] < 255u;
                    if (d->layer < 32u) {
                        m->gMask[at] |= 1u << d->layer;
                        m->gPMask[at] |= (uint32_t)pass << d->layer;
                    }
                    d->pass += pass;
                    t->frags++;
                    t->cov[cy] |= 1ull << m->cellX[i];
                    d->zmin = z < d->zmin ? z : d->zmin;
                    d->zmax = z > d->zmax ? z : d->zmax;
                    d->occMin = m->z[at] < d->occMin ? m->z[at] : d->occMin;
                    if (z < m->z[at]) { /* GEQUAL fails */
                        t->zfail++;
                        const bool far = m->z[at] > z + 4096.0 + z / 131072.0;
                        t->zinner[0] += far && (m->inner[at] & 1u);
                        t->zinner[1] += far && (m->inner[at] & 2u);
                        if (m->zw[at]) {
                            m->hist[m->zw[at] - 1]++;
                        }
                    }
                } else if (!st->ds.test.zte || st->ds.test.ztst == RD_ZTST_ALWAYS ||
                           (st->ds.test.ztst == RD_ZTST_GEQUAL && z >= m->z[at]) ||
                           (st->ds.test.ztst == RD_ZTST_GREATER && z > m->z[at])) {
                    m->z[at] = z;
                    m->zw[at] = wr;
                }
            }
            E[0] += dE[0];
            E[1] += dE[1];
            E[2] += dE[2];
        }
    }
}

/* the triangle's corners (GS pixels at w 1, else homogeneous) rasterised into t */
static void stDrawTri(StModel *m, StTri *t, StDraw *d, const RdStateBlock *st, uint32_t wr,
                      const StCorner c[3])
{
    StCorner p[16];
    memcpy(p, c, 3 * sizeof(c[0]));
    int n = 3;
    if (!(c[0].w == 1.0 && c[1].w == 1.0 && c[2].w == 1.0)) {
        static const double kZ0[4] = {0, 0, 1, 0}, kZ1[4] = {0, 0, -1, 4294967296.0};
        static const double kW[4] = {0, 0, 0, 1};
        n = stClip(p, n, kZ0);
        n = stClip(p, n, kZ1);
        n = stClip(p, n, kW);
    }
    StCorner s[16];
    int k = 0;
    for (int i = 0; i < n; i++) {
        if (p[i].w > 0.0) {
            s[k++] = (StCorner){(p[i].x / p[i].w - m->ox) * m->s, (p[i].y / p[i].w - m->oy) * m->s,
                                p[i].z / p[i].w, 1.0};
        }
    }
    const double planes[4][4] = {{1, 0, 0, 64.0},
                                 {-1, 0, 0, (double)m->w + 64.0},
                                 {0, 1, 0, 64.0},
                                 {0, -1, 0, (double)m->h + 64.0}};
    for (int e = 0; e < 4 && k >= 3; e++) {
        k = stClip(s, k, planes[e]);
    }
    if (k < 3) {
        return;
    }
    int64_t X[16], Y[16];
    for (int i = 0; i < k; i++) {
        X[i] = llround(s[i].x * (double)(1 << ST_SUB));
        Y[i] = llround(s[i].y * (double)(1 << ST_SUB));
    }
    for (int i = 1; i + 1 < k; i++) {
        stRasterTri(m, t, d, st, wr, X[0], Y[0], s[0].z, X[i], Y[i], s[i].z, X[i + 1], Y[i + 1],
                    s[i + 1].z);
    }
}

/* ------------------------------------------------------------ the bounds */

static uint32_t stTexelMax(const uint8_t *px, uint32_t w, uint32_t h, int64_t i0, int64_t i1,
                           int64_t j0, int64_t j1, int wrapS, int wrapT)
{
    if (wrapS == RD_WRAP_REPEAT && i1 - i0 + 1 >= (int64_t)w) {
        i0 = 0;
        i1 = (int64_t)w - 1;
    }
    if (wrapT == RD_WRAP_REPEAT && j1 - j0 + 1 >= (int64_t)h) {
        j0 = 0;
        j1 = (int64_t)h - 1;
    }
    if (wrapS != RD_WRAP_REPEAT) { /* CLAMP: the edge texels stand for the rest */
        i0 = i0 < 0 ? 0 : (i0 >= (int64_t)w ? (int64_t)w - 1 : i0);
        i1 = i1 < 0 ? 0 : (i1 >= (int64_t)w ? (int64_t)w - 1 : i1);
    }
    if (wrapT != RD_WRAP_REPEAT) {
        j0 = j0 < 0 ? 0 : (j0 >= (int64_t)h ? (int64_t)h - 1 : j0);
        j1 = j1 < 0 ? 0 : (j1 >= (int64_t)h ? (int64_t)h - 1 : j1);
    }
    uint32_t mx = 0;
    for (int64_t j = j0; j <= j1; j++) {
        int64_t y = j;
        if (wrapT == RD_WRAP_REPEAT) {
            y = ((y % (int64_t)h) + (int64_t)h) % (int64_t)h;
        } else {
            y = y < 0 ? 0 : (y >= (int64_t)h ? (int64_t)h - 1 : y);
        }
        for (int64_t i = i0; i <= i1; i++) {
            int64_t x = i;
            if (wrapS == RD_WRAP_REPEAT) {
                x = ((x % (int64_t)w) + (int64_t)w) % (int64_t)w;
            } else {
                x = x < 0 ? 0 : (x >= (int64_t)w ? (int64_t)w - 1 : x);
            }
            const uint8_t *q = px + ((size_t)y * w + (size_t)x) * 4u;
            mx = q[0] > mx ? q[0] : mx;
            mx = q[1] > mx ? q[1] : mx;
            mx = q[2] > mx ? q[2] : mx;
        }
    }
    return mx;
}

/* the texture's largest R, G, B over the UV box [s0,s1] x [t0,t1] (normalised) at every
   GS level and at the base widened to 2^lg blocks; -1 where not bounded (no CPU texels) */
static int32_t stTexBox(const RdTexRec *t, const RdStateBlock *st, double s0, double s1, double t0,
                        double t1, int lg)
{
    if (!t || t->kind != RD_TEXKIND_IMAGE || !t->pixels || t->replacement ||
        t->format != RD_TEXEL_RGBA8 || t->sheetScale != 0u || !t->w || !t->h) {
        return -1;
    }
    if (!isfinite(s0) || !isfinite(s1) || !isfinite(t0) || !isfinite(t1)) {
        return -1;
    }
    const int ws = st->ds.wrap.s, wt = st->ds.wrap.t;
    uint32_t mx = 0;
    const int levels = rd__tex_own_levels(t) ? t->gsLevels : 1;
    const uint8_t *chain = t->gsChain;
    for (int l = 0; l < levels; l++) {
        const uint32_t w = t->w >> l ? t->w >> l : 1u, h = t->h >> l ? t->h >> l : 1u;
        const uint8_t *px = l == 0 ? t->pixels : chain;
        if (!px) {
            return -1;
        }
        int64_t i0 = (int64_t)floor(s0 * w - 0.5), i1 = (int64_t)floor(s1 * w - 0.5) + 1;
        int64_t j0 = (int64_t)floor(t0 * h - 0.5), j1 = (int64_t)floor(t1 * h - 0.5) + 1;
        if (l == 0 && lg > 0) {
            const int64_t B = (int64_t)1 << (lg > 20 ? 20 : lg);
            i0 = stFloorDiv(i0, B) * B - B;
            i1 = (stFloorDiv(i1, B) + 2) * B - 1;
            j0 = stFloorDiv(j0, B) * B - B;
            j1 = (stFloorDiv(j1, B) + 2) * B - 1;
        }
        const uint32_t v = stTexelMax(px, w, h, i0, i1, j0, j1, ws, wt);
        mx = v > mx ? v : mx;
        if (l > 0) {
            chain += (size_t)w * h * 4u;
        }
    }
    return (int32_t)mx;
}

static uint32_t stColour(float x)
{
    if (isnan(x)) {
        return 256u;
    }
    const int32_t r = x >= 2147483648.0f ? INT32_MAX : x <= -2147483648.0f ? INT32_MIN : (int32_t)x;
    return (uint32_t)r & 255u;
}

/* the texture account (BOAT42): inside the draw's UV range, the base texels whose term
   floor(Cs FIX / 128) is 0 in R, G and B (Cs = MODULATE's min((T C) >> 7, 255) at the draw's
   largest vertex colour C, DECAL's T), their share and the others' bounding box */
static void stTexAccount(StDraw *d, const RdTexRec *t, const RdStateBlock *st)
{
    if (!t) {
        return;
    }
    d->texW = t->w;
    d->texH = t->h;
    d->texFmt = t->format;
    memcpy(d->texName, t->name, sizeof(d->texName));
    d->texName[sizeof(d->texName) - 1] = 0;
    if (t->kind != RD_TEXKIND_IMAGE || !t->pixels || t->format != RD_TEXEL_RGBA8 || !t->w ||
        !t->h || d->uv[0] > d->uv[1]) {
        return;
    }
    const double s0 = d->uv[0] * t->w - 0.5, s1 = d->uv[1] * t->w + 0.5;
    const double t0 = d->uv[2] * t->h - 0.5, t1 = d->uv[3] * t->h + 0.5;
    if (!(s1 - s0 < 1e7 && t1 - t0 < 1e7)) {
        return;
    }
    const int64_t i0 = (int64_t)floor(s0), i1 = (int64_t)ceil(s1);
    const int64_t j0 = (int64_t)floor(t0), j1 = (int64_t)ceil(t1);
    uint64_t n = 0, z = 0;
    int64_t bx0 = INT64_MAX, bx1 = INT64_MIN, by0 = INT64_MAX, by1 = INT64_MIN;
    for (int64_t j = j0; j <= j1; j++) {
        int64_t y = j;
        if (st->ds.wrap.t == RD_WRAP_REPEAT) {
            y = ((y % (int64_t)t->h) + (int64_t)t->h) % (int64_t)t->h;
        } else {
            y = y < 0 ? 0 : (y >= (int64_t)t->h ? (int64_t)t->h - 1 : y);
        }
        for (int64_t i = i0; i <= i1; i++) {
            int64_t x = i;
            if (st->ds.wrap.s == RD_WRAP_REPEAT) {
                x = ((x % (int64_t)t->w) + (int64_t)t->w) % (int64_t)t->w;
            } else {
                x = x < 0 ? 0 : (x >= (int64_t)t->w ? (int64_t)t->w - 1 : x);
            }
            const uint8_t *px = t->pixels + ((size_t)y * t->w + (size_t)x) * 4u;
            int live = 0;
            for (int ch = 0; ch < 3; ch++) {
                uint32_t cs = st->ds.texFn == RD_TEXFN_DECAL ? px[ch] : (px[ch] * d->vhi) >> 7;
                cs = cs > 255u ? 255u : cs;
                live |= ((cs * (uint32_t)d->fix) >> 7) != 0u;
            }
            n++;
            if (!live) {
                z++;
            } else {
                bx0 = i < bx0 ? i : bx0;
                bx1 = i > bx1 ? i : bx1;
                by0 = j < by0 ? j : by0;
                by1 = j > by1 ? j : by1;
            }
        }
    }
    d->emptyMil = n ? (int)((z * 1000u + n / 2u) / n) : -1;
    if (bx0 <= bx1) {
        d->nz[0] = (double)bx0 / t->w;
        d->nz[1] = (double)(bx1 + 1) / t->w;
        d->nz[2] = (double)by0 / t->h;
        d->nz[3] = (double)(by1 + 1) / t->h;
    }
}

/* ------------------------------------------------------------ the draws */

typedef struct StVtx {
    float h[4];
    int32_t gx, gy, gz;
    int ok;
} StVtx;

static StTri *stAddTri(StModel *m)
{
    if (m->nTris == m->capTris) {
        const uint32_t cap = m->capTris ? m->capTris * 2u : 1024u;
        StTri *g = realloc(m->tris, (size_t)cap * sizeof(*g));
        if (!g) {
            m->oom = true;
            return NULL;
        }
        m->tris = g;
        m->capTris = cap;
    }
    StTri *t = &m->tris[m->nTris++];
    memset(t, 0, sizeof(*t));
    return t;
}

static bool stCandidate(int l, const RdCmd *c, const RdStateBlock *st)
{
    const RdDrawState *d = &st->ds;
    return l >= 4 && l <= 6 && c->type == RDC_MESH && st->color == RD_TARGET_SCENE + 1u && d->abe &&
           d->blend == RD_BLEND_CS_FIX_ADD_CD && !d->pabe && d->test.date == RD_DATE_OFF &&
           st->aa1 == 0u && d->colclamp;
}

static void stCellsOf(double lo0, double lo1, double hi0, double hi1, StTri *t)
{
    double c[4] = {floor(lo0 / ST_CELL), floor(lo1 / ST_CELL), floor(hi0 / ST_CELL),
                   floor(hi1 / ST_CELL)};
    for (int k = 0; k < 4; k++) {
        c[k] = c[k] < 0.0 ? 0.0 : (c[k] > ST_GRID - 1.0 ? ST_GRID - 1.0 : c[k]);
    }
    t->c0 = (uint8_t)c[0];
    t->r0 = (uint8_t)c[1];
    t->c1 = (uint8_t)c[2];
    t->r1 = (uint8_t)c[3];
}

static void stInner(StModel *m)
{
    const uint32_t w = m->w, h = m->h;
    const int R = (int)ceil(2.0 * m->s);
    uint32_t *lo = malloc((size_t)w * h * 4u), *hi = malloc((size_t)w * h * 4u);
    m->inner = calloc((size_t)w * h, 1);
    for (int g = 0; g < 2 && lo && hi && m->inner; g++) {
        for (uint32_t y = 0; y < h; y++) { /* rows: the window's least and largest writer */
            for (uint32_t x = 0; x < w; x++) {
                uint32_t a = UINT32_MAX, b = 0;
                for (int k = -R; k <= R; k++) {
                    const int64_t xx = (int64_t)x + k;
                    const int64_t xc =
                        xx < 0 ? 0
                               : (xx >= (int64_t)w ? (int64_t)w - 1 : xx); /* no sample beyond */
                    const uint32_t z = m->zw[(size_t)y * w + xc];
                    const uint32_t v = z && g ? m->wr[z - 1].group : z;
                    a = v < a ? v : a;
                    b = v > b ? v : b;
                }
                lo[(size_t)y * w + x] = a;
                hi[(size_t)y * w + x] = b;
            }
        }
        for (uint32_t y = 0; y < h; y++) {
            for (uint32_t x = 0; x < w; x++) {
                uint32_t a = UINT32_MAX, b = 0;
                for (int k = -R; k <= R; k++) {
                    const int64_t yy = (int64_t)y + k;
                    const int64_t yc = yy < 0 ? 0 : (yy >= (int64_t)h ? (int64_t)h - 1 : yy);
                    const uint32_t va = lo[(size_t)yc * w + x];
                    const uint32_t vb = hi[(size_t)yc * w + x];
                    a = va < a ? va : a;
                    b = vb > b ? vb : b;
                }
                m->inner[(size_t)y * w + x] |= (uint8_t)((a != 0u && a == b) << g);
            }
        }
    }
    if (!lo || !hi || !m->inner) {
        m->oom = true;
    }
    free(lo);
    free(hi);
}

/* the fold account (SHEETFOLD): the run just ended, its layers a pixel by the CPU depth */
static void stHist(const uint8_t *a, size_t n, char *out, size_t size)
{
    uint64_t hc[9] = {0};
    for (size_t i = 0; i < n; i++) {
        hc[a[i] > 8u ? 8u : a[i]]++;
    }
    int at = 0;
    for (int k = 1; k <= 8 && at < (int)size; k++) {
        at += snprintf(out + at, size - (size_t)at, "%s%d%s %llu", k > 1 ? ", " : "", k,
                       k == 8 ? "+" : "", (unsigned long long)hc[k]);
    }
}

static void stGroupEnd(StModel *m)
{
    const uint32_t g = m->nGroups;
    if (!g || m->oom) {
        return;
    }
    const size_t n = (size_t)m->w * m->h;
    uint64_t frags = 0, pass = 0, uni = 0, uniPass = 0, mixed = 0, mixedFrags = 0;
    uint32_t k = 0, kLive = 0, ready = 0, first = UINT32_MAX, last = 0;
    double zlo = 1e30, zhi = -1e30, dev = 0.0;
    char fixes[256];
    int fa = 0;
    for (uint32_t i = 0; i < m->nDraws; i++) {
        const StDraw *d = &m->draws[i];
        if (d->group != g) {
            continue;
        }
        k++;
        first = d->idx < first ? d->idx : first;
        last = d->idx;
        frags += d->frags;
        pass += d->pass;
        if (d->frags) {
            kLive++;
            zlo = fmin(zlo, d->zmin);
            zhi = fmax(zhi, d->zmax);
        }
        const bool rd = d->prelit && d->colConst && d->wlo == d->whi && d->mapDev >= 0.0 &&
                        d->mapDev < 0.01 && d->zmin == d->zmax && d->gsLevels <= 1;
        ready += rd;
        dev = fmax(dev, d->mapDev);
        printf("%s: sheet fold: run %u member %d:%u fix %d: frags %llu passing %llu, prelit %d, "
               "colour alike %d (largest %u), w %.6g..%.6g, GS Z %.0f..%.0f, affine miss %.4g, GS "
               "levels %d\n",
               m->dump, g, d->list, d->idx, d->fix, (unsigned long long)d->frags,
               (unsigned long long)d->pass, d->prelit, d->colConst, d->vhi, d->wlo, d->whi, d->zmin,
               d->zmax, d->mapDev, d->gsLevels);
        if (fa < (int)sizeof(fixes) - 8) {
            fa += snprintf(fixes + fa, sizeof(fixes) - (size_t)fa, "%s%d%s", k > 1 ? " " : "",
                           d->fix, rd ? "" : "*");
        }
    }
    for (size_t i = 0; i < n; i++) {
        uni += m->gAll[i] != 0u;
        uniPass += m->gPass[i] != 0u;
        if (m->gPass[i] && m->gPass[i] < m->gAll[i]) {
            mixed++;
            mixedFrags += m->gAll[i];
        }
    }
    char hAll[200], hPass[200];
    stHist(m->gAll, n, hAll, sizeof(hAll));
    stHist(m->gPass, n, hPass, sizeof(hPass));
    const StDraw *d0 = NULL;
    for (uint32_t i = 0; i < m->nDraws && !d0; i++) {
        d0 = m->draws[i].group == g ? &m->draws[i] : NULL;
    }
    printf("%s: sheet fold: run %u: %d:%u..%u %s tex %u fn %d, %u sheets (%u with fragments, %u "
           "fold-ready), FIX %s; frags %llu (passing GEQUAL %llu), union %llu (passing %llu), "
           "pixels where some layers pass and some fail %llu (%llu frags); GS Z %.0f..%.0f; "
           "largest affine miss %.4f texels; layers a pixel: %s; passing: %s\n",
           m->dump, g, d0 ? d0->list : -1, first, last, d0 ? d0->name : "?", d0 ? d0->texId : 0u,
           d0 ? d0->texFn : -1, k, kLive, ready, fixes, (unsigned long long)frags,
           (unsigned long long)pass, (unsigned long long)uni, (unsigned long long)uniPass,
           (unsigned long long)mixed, (unsigned long long)mixedFrags, zlo, zhi, dev, hAll, hPass);
    if (k >= 4u) {
        rd_replay_fold_design(m->dump, g, m->w, m->h, m->gMask, m->gPMask, k > 32u ? 32 : (int)k);
    }
    memset(m->gAll, 0, n);
    memset(m->gPass, 0, n);
    memset(m->gMask, 0, n * sizeof(uint32_t));
    memset(m->gPMask, 0, n * sizeof(uint32_t));
}

static bool stCand(StModel *m, int l, uint32_t idx, const RdCmd *c, const RdStateBlock *st)
{
    if (!stCandidate(l, c, st)) {
        return false;
    }
    if (!m->inner) {
        stInner(m);
        if (m->oom) {
            return false;
        }
    }
    const RdFrame *f = m->f;
    RdVuPayload p;
    if ((uint64_t)c->u[1] + sizeof(p) + sizeof(RdVuBlock) > f->payloadSize) {
        return false;
    }
    memcpy(&p, f->payload + c->u[1], sizeof(p));
    const RdMeshRec *mr = rd__mesh_rec(c->u[0]);
    if (!mr || !mr->stream || !mr->vu || mr->batchCount == 0 ||
        (p.prog != RD_PROG_PRELIT && p.prog != RD_PROG_LIT && p.prog != RD_PROG_LIT_SPEC &&
         p.prog != RD_PROG_REFLECT)) {
        return false;
    }
    if (m->nDraws == m->capDraws) {
        const uint32_t cap = m->capDraws ? m->capDraws * 2u : 64u;
        StDraw *g = realloc(m->draws, (size_t)cap * sizeof(*g));
        if (!g) {
            m->oom = true;
            return false;
        }
        m->draws = g;
        m->capDraws = cap;
    }
    StDraw *d = &m->draws[m->nDraws];
    memset(d, 0, sizeof(*d));
    d->list = l;
    d->idx = idx;
    d->name = mr->name;
    d->zmin = 1e30;
    d->zmax = -1e30;
    d->occMin = 1e30;
    if (m->nWr) {
        memset(m->hist, 0, (size_t)m->nWr * sizeof(uint32_t));
    }
    d->prog = p.prog;
    d->fix = st->ds.blendFix;
    d->texId = st->ds.texEnabled ? st->tex : 0u;
    d->texFn = st->ds.texFn;
    d->wlo = 1e30;
    d->whi = -1e30;
    d->mapDev = -1.0;
    {
        const StDraw *pr = m->nDraws ? &m->draws[m->nDraws - 1] : NULL;
        if (!pr || m->gap || pr->texId != d->texId || pr->texFn != d->texFn ||
            pr->prog != d->prog || pr->list != l) {
            stGroupEnd(m);
            m->nGroups++;
        }
        d->group = m->nGroups;
        d->layer = pr && pr->group == d->group ? pr->layer + 1u : 0u;
        m->gap = false;
    }
    const uint32_t qpv = mr->qwPerVertex, nv = mr->vertexCount;
    d->prelit = p.prog == RD_PROG_PRELIT && qpv == RD_VU_QW_PRELIT;
    const uint32_t stQw = qpv == RD_VU_QW_PRELIT ? 1u : 2u; /* ST: prelit 1, lit 2 */
    const RdTexRec *tex = st->ds.texEnabled ? rd__tex_rec(st->tex) : NULL;
    d->gsLevels = tex && rd__tex_own_levels(tex) ? tex->gsLevels : 0;
    d->uv[0] = d->uv[2] = 1e30;
    d->uv[1] = d->uv[3] = -1e30;
    d->emptyMil = -1;
    const float (*mem)[4] = (const float (*)[4])(const void *)(f->payload + c->u[1] + sizeof(p));
    static const float bones[4][4];
    StVtx *vx = calloc(nv ? nv : 1, sizeof(StVtx));
    if (!vx) {
        m->oom = true;
        return false;
    }
    float lo[4] = {0}, hi[4] = {0};
    uint32_t vlo = 255, vhi = 0;
    for (uint32_t v = 0; v < nv; v++) {
        const float (*q)[4] = (const float (*)[4])(mr->stream + (size_t)v * qpv);
        StVtx *o = &vx[v];
        vu1ref_region_position(VU1REF_CARD_NORMAL, mem, bones, q, o->h, lo, hi);
        const float r = stRcp(o->h[3]);
        o->gx = stFtoi4(o->h[0] * r);
        o->gy = stFtoi4(o->h[1] * r);
        o->gz = stFtoi4(o->h[2] * r);
        o->ok = o->h[3] > 0.0f && o->gz >= 0 && o->gz != INT32_MAX && o->gx != INT32_MAX &&
                o->gx != INT32_MIN && o->gy != INT32_MAX && o->gy != INT32_MIN;
        if (d->prelit) {
            for (int ch = 0; ch < 3; ch++) {
                const uint32_t a = stColour(q[2][ch]);
                vlo = a < vlo ? a : vlo;
                vhi = a > vhi ? a : vhi;
            }
        }
    }
    /* the unit's per-draw bound: whole base texture, every vertex */
    d->rev2Bound = -1;
    if (!d->prelit) {
        d->rev2Why = 2;
    } else if (tex && rd__tex_own_levels(tex)) {
        d->rev2Why = 1;
    } else {
        int32_t tm = tex ? stTexBox(tex, st, 0.0, 1.0, 0.0, 1.0, 20) : -2;
        if (tm == -1) {
            d->rev2Why = 1;
        } else {
            const uint32_t vm = vlo != vhi && vhi < 255u ? vhi + 1u : vhi;
            const uint32_t cs = rd_sadd_cs_max(tm < 0 ? -1 : tm, vm, st->ds.texFn);
            d->rev2Bound = (int)rd_sadd_term_bound(cs, d->fix, RD_SADD_ROUND_NEAR);
        }
    }
    /* the triangles (rd_replay_crack.c ckVuDraw's walk, the extended picture) */
    uint32_t last = p.firstBatch + p.batchCount;
    if (last > mr->batchCount || p.batchCount == 0) {
        last = mr->batchCount;
    }
    if (p.firstBatch < last) {
        const RdVuBatchRec *b0 = &mr->batches[p.firstBatch], *b1 = &mr->batches[last - 1];
        const uint32_t end = rd__vu_sheet_end(mr, b1->firstIndex + b1->indexCount, true);
        const uint32_t n = end > b0->firstIndex ? (end - b0->firstIndex) / 3 : 0;
        for (uint32_t i = 0; i < n && b0->firstIndex + 3 * i < mr->indexCount && !m->oom; i++) {
            const uint32_t k = (mr->index[b0->firstIndex + 3 * i] & ICO_VU_INDEX_MASK) >> 2;
            if (k < 2 || k >= nv || (rd__mesh_kick_mark(mr, k) & ICO_VU_MARK_HIDE)) {
                continue;
            }
            StTri *t = stAddTri(m);
            if (!t) {
                break;
            }
            t->draw = m->nDraws;
            const StVtx *a[3] = {&vx[k - 2], &vx[k - 1], &vx[k]};
            const bool ok = a[0]->ok && a[1]->ok && a[2]->ok;
            StCorner cs[3];
            double sx[3], sy[3], uu[3], tt[3];
            uint32_t tlo = 255, thi = 0;
            int nanCol = 0;
            for (int e = 0; e < 3; e++) {
                const uint32_t v = k - 2 + (uint32_t)e;
                const float (*q)[4] = (const float (*)[4])(mr->stream + (size_t)v * qpv);
                if (ok) {
                    cs[e] = (StCorner){a[e]->gx / 16.0, a[e]->gy / 16.0, (double)(uint32_t)a[e]->gz,
                                       1.0};
                } else {
                    cs[e] =
                        (StCorner){a[e]->h[0], a[e]->h[1], 16.0 * (double)a[e]->h[2], a[e]->h[3]};
                }
                sx[e] = (cs[e].x - m->ox) * m->s;
                sy[e] = (cs[e].y - m->oy) * m->s;
                uu[e] = (double)q[stQw][0] + st->uvOffset[0];
                tt[e] = (double)q[stQw][1] + st->uvOffset[1];
                d->uv[0] = fmin(d->uv[0], uu[e]);
                d->uv[1] = fmax(d->uv[1], uu[e]);
                d->uv[2] = fmin(d->uv[2], tt[e]);
                d->uv[3] = fmax(d->uv[3], tt[e]);
                if (d->prelit) {
                    for (int ch = 0; ch < 3; ch++) {
                        const uint32_t cv = stColour(q[2][ch]);
                        nanCol |= cv > 255u;
                        tlo = cv < tlo ? cv : tlo;
                        thi = cv > thi ? cv : thi;
                    }
                }
            }
            stDrawTri(m, t, d, st, 0, cs);
            for (int e = 0; e < 3; e++) {
                d->wlo = fmin(d->wlo, (double)a[e]->h[3]);
                d->whi = fmax(d->whi, (double)a[e]->h[3]);
            }
            if (ok) {
                const double det =
                    (sx[1] - sx[0]) * (sy[2] - sy[0]) - (sx[2] - sx[0]) * (sy[1] - sy[0]);
                const double tw = tex ? (double)tex->w : 1.0, th = tex ? (double)tex->h : 1.0;
                if (fabs(det) > 1e-9 && d->mapDev < 0.0) {
                    const double *q2[2] = {uu, tt};
                    for (int g = 0; g < 2; g++) {
                        const double v1 = q2[g][1] - q2[g][0], v2 = q2[g][2] - q2[g][0];
                        const double bx = (v1 * (sy[2] - sy[0]) - v2 * (sy[1] - sy[0])) / det;
                        const double by = (v2 * (sx[1] - sx[0]) - v1 * (sx[2] - sx[0])) / det;
                        d->map[3 * g + 1] = bx;
                        d->map[3 * g + 2] = by;
                        d->map[3 * g] = q2[g][0] - bx * sx[0] - by * sy[0];
                    }
                    d->mapDev = 0.0;
                } else if (d->mapDev >= 0.0) {
                    for (int e = 0; e < 3; e++) {
                        const double pu = d->map[0] + d->map[1] * sx[e] + d->map[2] * sy[e];
                        const double pv = d->map[3] + d->map[4] * sx[e] + d->map[5] * sy[e];
                        d->mapDev =
                            fmax(d->mapDev, fmax(fabs(pu - uu[e]) * tw, fabs(pv - tt[e]) * th));
                    }
                }
            } else {
                d->mapDev = 1e9;
            }
            d->tris++;
            d->frags += t->frags;
            d->zfail += t->zfail;
            for (int g = 0; g < 2; g++) {
                d->zinner[g] += t->zinner[g];
                if (t->frags && t->zinner[g] == t->frags) {
                    d->innerTris[g]++;
                    d->innerTrisFrags[g] += t->frags;
                }
            }
            if (t->frags && t->zfail == t->frags) {
                d->zfailTris++;
                d->zfailTrisFrags += t->frags;
            }
            if (ok) {
                stCellsOf(fmin(cs[0].x, fmin(cs[1].x, cs[2].x)),
                          fmin(cs[0].y, fmin(cs[1].y, cs[2].y)),
                          fmax(cs[0].x, fmax(cs[1].x, cs[2].x)),
                          fmax(cs[0].y, fmax(cs[1].y, cs[2].y)), t);
            } else {
                t->whole = 1;
            }
            /* the bound */
            int bound = 255;
            if (d->prelit && !nanCol) {
                int lg = 0;
                if (ok) {
                    /* the affine map's largest texels a SCENE texel, times the w ratio */
                    const double det =
                        (sx[1] - sx[0]) * (sy[2] - sy[0]) - (sx[2] - sx[0]) * (sy[1] - sy[0]);
                    const double tw = tex ? (double)tex->w : 1.0, th = tex ? (double)tex->h : 1.0;
                    double rho = 1e9;
                    if (fabs(det) > 1e-9) {
                        const double du1 = (uu[1] - uu[0]) * tw, du2 = (uu[2] - uu[0]) * tw;
                        const double dv1 = (tt[1] - tt[0]) * th, dv2 = (tt[2] - tt[0]) * th;
                        const double dudx = (du1 * (sy[2] - sy[0]) - du2 * (sy[1] - sy[0])) / det;
                        const double dudy = (du2 * (sx[1] - sx[0]) - du1 * (sx[2] - sx[0])) / det;
                        const double dvdx = (dv1 * (sy[2] - sy[0]) - dv2 * (sy[1] - sy[0])) / det;
                        const double dvdy = (dv2 * (sx[1] - sx[0]) - dv1 * (sx[2] - sx[0])) / det;
                        rho =
                            fmax(sqrt(dudx * dudx + dvdx * dvdx), sqrt(dudy * dudy + dvdy * dvdy));
                        double wmin = 1e30, wmax = 0.0;
                        for (int e = 0; e < 3; e++) {
                            const double ww = fabs((double)a[e]->h[3]);
                            wmin = ww < wmin ? ww : wmin;
                            wmax = ww > wmax ? ww : wmax;
                        }
                        rho *= wmin > 0.0 ? wmax / wmin : 1e9;
                    }
                    lg = rho <= 1.0 ? 1 : (int)ceil(log2(rho)) + 1;
                } else {
                    lg = 20;
                }
                const int32_t tm =
                    tex ? stTexBox(tex, st, fmin(uu[0], fmin(uu[1], uu[2])),
                                   fmax(uu[0], fmax(uu[1], uu[2])), fmin(tt[0], fmin(tt[1], tt[2])),
                                   fmax(tt[0], fmax(tt[1], tt[2])), lg)
                        : -2;
                if (tm != -1) {
                    const uint32_t vm = tlo != thi && thi < 255u ? thi + 1u : thi;
                    const uint32_t cs2 = rd_sadd_cs_max(tm < 0 ? -1 : tm, vm, st->ds.texFn);
                    bound = (int)rd_sadd_term_bound(cs2, d->fix, RD_SADD_ROUND_NEAR);
                }
            }
            t->bound = (uint8_t)(bound > 255 ? 255 : bound);
            d->byBound[bound > 2 ? 3 : bound] += t->frags;
        }
    }
    free(vx);
    d->colConst = vlo == vhi;
    d->vhi = vlo != vhi && vhi < 255u ? vhi + 1u : vhi;
    stTexAccount(d, tex, st);
    for (uint32_t w = 0; w < m->nWr; w++) {
        for (int r = 0; r < 3; r++) {
            if (m->hist[w] > d->topN[r]) {
                for (int q = 2; q > r; q--) {
                    d->topN[q] = d->topN[q - 1];
                    d->top[q] = d->top[q - 1];
                }
                d->topN[r] = m->hist[w];
                d->top[r] = w + 1u;
                break;
            }
        }
    }
    m->nDraws++;
    return true;
}

/* a writer's index (1 + in wr), 0 on no memory */
static uint32_t stAddWriter(StModel *m, int l, uint32_t idx, const char *name)
{
    if (m->nWr == m->capWr) {
        const uint32_t cap = m->capWr ? m->capWr * 2u : 256u;
        void *g = realloc(m->wr, (size_t)cap * sizeof(*m->wr));
        uint32_t *h = realloc(m->hist, (size_t)cap * sizeof(uint32_t));
        if (h) {
            m->hist = h;
        }
        if (g) {
            m->wr = g;
        }
        if (!g || !h) {
            m->oom = true;
            return 0;
        }
        m->capWr = cap;
    }
    m->wr[m->nWr].list = l;
    m->wr[m->nWr].idx = idx;
    m->wr[m->nWr].name = name;
    m->wr[m->nWr].group = m->nWr + 1u;
    memset(m->wr[m->nWr].mat, 0, sizeof(m->wr[m->nWr].mat));
    return ++m->nWr;
}

/* a list 0-3 VU draw that writes SCENE's depth (rd_replay_crack.c ckVuDraw's walk) */
static void stWriterVu(StModel *m, int l, uint32_t idx, const RdCmd *c, const RdStateBlock *st)
{
    const RdFrame *f = m->f;
    RdVuPayload p;
    if ((uint64_t)c->u[1] + sizeof(p) + sizeof(RdVuBlock) > f->payloadSize) {
        return;
    }
    memcpy(&p, f->payload + c->u[1], sizeof(p));
    int kind = -1;
    switch (p.prog) {
    case RD_PROG_PRELIT:
    case RD_PROG_LIT:
    case RD_PROG_LIT_SPEC:
    case RD_PROG_REFLECT:
        kind = c->type == RDC_MESH ? VU1REF_CARD_NORMAL : -1;
        break;
    case RD_PROG_SKIN:
    case RD_PROG_SKIN_SPEC:
        kind = c->type == RDC_SKINNED ? VU1REF_CARD_CLUSTER : -1;
        break;
    case RD_PROG_GRID:
    case RD_PROG_GRID_LIT:
        kind = c->type == RDC_GRID ? VU1REF_CARD_MESH : -1;
        break;
    default:
        break;
    }
    if (kind < 0) {
        return;
    }
    const float (*mem)[4] = (const float (*)[4])(const void *)(f->payload + c->u[1] + sizeof(p));
    static float bones[240][4];
    const float (*after)[4] = mem + 36;
    const uint64_t afterAt = (uint64_t)c->u[1] + sizeof(p) + sizeof(RdVuBlock);
    if (kind == VU1REF_CARD_CLUSTER) {
        const uint32_t nb = p.boneQw < 240u ? p.boneQw : 240u;
        if (afterAt + (uint64_t)nb * 16 > f->payloadSize) {
            return;
        }
        memset(bones, 0, sizeof(bones));
        memcpy(bones, after, (size_t)nb * 16);
    }
    const RdMeshRec *mr = NULL;
    uint32_t nv = 0, qpv = 0, nk = 0, vpb = 0, stride = 0;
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
        for (uint32_t bt = 0; kicks && bt < p.batchCount; bt++) {
            for (uint32_t v = 2; v < vpb; v++) {
                kicks[nk++] = bt * vpb + v;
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
        const uint32_t end = rd__vu_sheet_end(mr, b1->firstIndex + b1->indexCount, true);
        const uint32_t n = end > b0->firstIndex ? (end - b0->firstIndex) / 3 : 0;
        kicks = malloc((size_t)(n ? n : 1) * sizeof(uint32_t));
        for (uint32_t i = 0; kicks && i < n && b0->firstIndex + 3 * i < mr->indexCount; i++) {
            const uint32_t k = (mr->index[b0->firstIndex + 3 * i] & ICO_VU_INDEX_MASK) >> 2;
            if (k >= 2 && k < nv) {
                kicks[nk++] = k;
            }
        }
    }
    StVtx *vx = kicks ? calloc(nv ? nv : 1, sizeof(StVtx)) : NULL;
    const uint32_t wr = vx ? stAddWriter(m, l, idx, mr ? mr->name : "grid") : 0u;
    if (!wr) {
        m->oom = true;
        free(vx);
        free(kicks);
        return;
    }
    if (kind == VU1REF_CARD_NORMAL && mr) {
        memcpy(m->wr[wr - 1].mat, mem + 16, sizeof(m->wr[wr - 1].mat));
        for (uint32_t q = 0; q + 1u < wr; q++) {
            if (m->wr[q].name && strcmp(m->wr[q].name, mr->name) == 0 &&
                memcmp(m->wr[q].mat, m->wr[wr - 1].mat, sizeof(m->wr[q].mat)) == 0) {
                m->wr[wr - 1].group = m->wr[q].group;
                break;
            }
        }
    }
    float lo[4] = {0}, hi[4] = {0};
    for (uint32_t v = 0; v < nv; v++) {
        const float (*q)[4] =
            mr ? (const float (*)[4])(mr->stream + (size_t)v * qpv)
               : gridQw + (size_t)(v / vpb) * stride + 3 + (size_t)(v % vpb) * qpv;
        StVtx *o = &vx[v];
        vu1ref_region_position(kind, mem, (const float (*)[4])bones, q, o->h, lo, hi);
        const float r = stRcp(o->h[3]);
        o->gx = stFtoi4(o->h[0] * r);
        o->gy = stFtoi4(o->h[1] * r);
        o->gz = stFtoi4(o->h[2] * r);
        o->ok = o->h[3] > 0.0f && o->gz >= 0 && o->gz != INT32_MAX && o->gx != INT32_MAX &&
                o->gx != INT32_MIN && o->gy != INT32_MAX && o->gy != INT32_MIN;
    }
    for (uint32_t i = 0; i < nk; i++) {
        const uint32_t k = kicks[i];
        if (mr && (rd__mesh_kick_mark(mr, k) & ICO_VU_MARK_HIDE)) {
            continue;
        }
        const StVtx *a[3] = {&vx[k - 2], &vx[k - 1], &vx[k]};
        const bool ok = a[0]->ok && a[1]->ok && a[2]->ok;
        StCorner cs[3];
        for (int e = 0; e < 3; e++) {
            cs[e] =
                ok ? (StCorner){a[e]->gx / 16.0, a[e]->gy / 16.0, (double)(uint32_t)a[e]->gz, 1.0}
                   : (StCorner){a[e]->h[0], a[e]->h[1], 16.0 * (double)a[e]->h[2], a[e]->h[3]};
        }
        stDrawTri(m, NULL, NULL, st, wr, cs);
    }
    free(vx);
    free(kicks);
}

/* a list 0-3 screen-prim draw that writes SCENE's depth (rd_replay_crack.c ckScreenDraw) */
static void stWriterScreen(StModel *m, int l, uint32_t idx, const RdCmd *c, const RdStateBlock *st)
{
    const RdFrame *f = m->f;
    const uint32_t n = c->u[1];
    const int prim = c->b[0];
    if (n < 2 || (uint64_t)c->u[0] + (uint64_t)n * sizeof(RdScreenVtx) > f->payloadSize ||
        (prim != RD_PRIM_TRIANGLES && prim != RD_PRIM_TRIANGLE_STRIP &&
         prim != RD_PRIM_TRIANGLE_FAN && prim != RD_PRIM_SPRITES)) {
        return;
    }
    const uint32_t wr = stAddWriter(m, l, idx, prim == RD_PRIM_SPRITES ? "sprites" : "triangles");
    if (!wr) {
        return;
    }
    const uint8_t *base = f->payload + c->u[0];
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
        StCorner cs[4];
        for (int k = 0; k < corners; k++) {
            const int32_t x = v[k].x < 0 ? 0 : (v[k].x > 0xFFFF ? 0xFFFF : v[k].x);
            const int32_t y = v[k].y < 0 ? 0 : (v[k].y > 0xFFFF ? 0xFFFF : v[k].y);
            cs[k] = (StCorner){(double)x / 16.0, (double)y / 16.0, (double)v[k].z, 1.0};
        }
        stDrawTri(m, NULL, NULL, st, wr, cs);
        if (corners == 4) {
            const StCorner c2[3] = {cs[0], cs[2], cs[3]};
            stDrawTri(m, NULL, NULL, st, wr, c2);
        }
    }
}

static void stCmd(void *user, int l, uint32_t idx, const RdCmd *c, const RdStateBlock *st)
{
    StModel *m = user;
    if (m->oom) {
        return;
    }
    const uint32_t scene = RD_TARGET_SCENE + 1u;
    if (l <= 3 && c->type == RDC_CLEAR && c->u[0] == scene && c->b[4]) {
        for (size_t i = 0, n = (size_t)m->w * m->h; i < n; i++) {
            m->z[i] = (double)c->u[1];
            m->zw[i] = 0;
        }
        return;
    }
    if (l <= 3 && st->color == scene && st->depth == scene && st->ds.zwrite == RD_ZWRITE_ON) {
        if (c->type == RDC_MESH || c->type == RDC_SKINNED || c->type == RDC_GRID) {
            stWriterVu(m, l, idx, c, st);
        } else if (c->type == RDC_SCREEN) {
            stWriterScreen(m, l, idx, c, st);
        }
        return;
    }
    if (!stCand(m, l, idx, c, st) && c->type > RDC_STATE_LAST && c->type != RDC_AA1 &&
        c->type != RDC_OVERLAY_TEXT) {
        m->gap = true;
    }
}

/* ------------------------------------------------------------ the choice */

static bool stFits(const StTri *t, const uint8_t *acc, int cov, uint32_t b)
{
    for (int r = 0; r < ST_GRID; r++) {
        for (int cc = 0; cc < ST_GRID; cc++) {
            const bool in =
                t->whole || (cov ? ((t->cov[r] >> cc) & 1u) != 0u
                                 : (r >= t->r0 && r <= t->r1 && cc >= t->c0 && cc <= t->c1));
            if (in && acc[r * ST_GRID + cc] + b > RD_SADD_BUDGET) {
                return false;
            }
        }
    }
    return true;
}

static void stTake(const StTri *t, uint8_t *acc, int cov, uint32_t b)
{
    for (int r = 0; r < ST_GRID; r++) {
        for (int cc = 0; cc < ST_GRID; cc++) {
            const bool in =
                t->whole || (cov ? ((t->cov[r] >> cc) & 1u) != 0u
                                 : (r >= t->r0 && r <= t->r1 && cc >= t->c0 && cc <= t->c1));
            if (in) {
                acc[r * ST_GRID + cc] = (uint8_t)(acc[r * ST_GRID + cc] + b);
            }
        }
    }
}

static void stChoose(StModel *m, int cov, uint64_t *frags, uint64_t *tris, uint64_t *exact)
{
    static uint8_t acc[ST_GRID * ST_GRID];
    memset(acc, 0, sizeof(acc));
    *frags = *tris = *exact = 0;
    for (uint32_t b = 0; b <= RD_SADD_BUDGET; b++) {
        for (uint32_t i = 0; i < m->nTris; i++) {
            const StTri *t = &m->tris[i];
            if (t->bound != b || t->frags == 0u) {
                continue;
            }
            if (b > 0u && !stFits(t, acc, cov, b)) {
                continue;
            }
            if (b > 0u) {
                stTake(t, acc, cov, b);
            }
            StDraw *d = &m->draws[t->draw];
            if (cov) {
                d->outCov += t->frags;
                d->outCovTris++;
            } else {
                d->outBox += t->frags;
                d->outBoxTris++;
            }
            *frags += t->frags;
            *tris += 1u;
            *exact += b == 0u ? t->frags : 0u;
        }
    }
}

bool rd_replay_sheet_tris(const char *dump, const RdFrame *f, unsigned w, unsigned h)
{
    if (!f->gsW || !f->gsH || !w || !h) {
        fprintf(stderr, "%s: sheet tris: no GS size\n", dump);
        return false;
    }
    StModel m;
    memset(&m, 0, sizeof(m));
    m.dump = dump;
    m.f = f;
    m.w = w;
    m.h = h;
    m.s = (double)h / (double)f->gsH;
    m.ox = 2048.0 - (double)w / m.s * 0.5;
    m.oy = 2048.0 - (double)f->gsH * 0.5;
    m.cellX = malloc(w * sizeof(int));
    m.cellY = malloc(h * sizeof(int));
    m.z = calloc((size_t)w * h, sizeof(double));
    m.zw = calloc((size_t)w * h, sizeof(uint32_t));
    m.layAll = calloc((size_t)w * h, 1);
    m.layPass = calloc((size_t)w * h, 1);
    m.gAll = calloc((size_t)w * h, 1);
    m.gPass = calloc((size_t)w * h, 1);
    m.gMask = calloc((size_t)w * h, sizeof(uint32_t));
    m.gPMask = calloc((size_t)w * h, sizeof(uint32_t));
    if (!m.cellX || !m.cellY || !m.z || !m.zw || !m.layAll || !m.layPass || !m.gAll || !m.gPass ||
        !m.gMask || !m.gPMask) {
        free(m.gMask);
        free(m.gPMask);
        free(m.layAll);
        free(m.layPass);
        free(m.gAll);
        free(m.gPass);
        free(m.z);
        free(m.zw);
        free(m.cellX);
        free(m.cellY);
        return false;
    }
    for (unsigned i = 0; i < w; i++) {
        const int c = (int)floor(((i + 0.5) / m.s + m.ox) / ST_CELL);
        m.cellX[i] = c < 0 ? 0 : (c >= ST_GRID ? ST_GRID - 1 : c);
    }
    for (unsigned j = 0; j < h; j++) {
        const int c = (int)floor(((j + 0.5) / m.s + m.oy) / ST_CELL);
        m.cellY[j] = c < 0 ? 0 : (c >= ST_GRID ? ST_GRID - 1 : c);
    }
    rd__join_parts(f, (int)f->keep);
    RdStateBlock st = f->startState;
    rd__walk(f, (int)f->keep, &st, stCmd, &m);
    stGroupEnd(&m);
    bool ok = !m.oom;
    if (ok) {
        char hAll[200], hPass[200];
        stHist(m.layAll, (size_t)w * h, hAll, sizeof(hAll));
        stHist(m.layPass, (size_t)w * h, hPass, sizeof(hPass));
        printf("%s: sheet fold: the frame's candidates' layers a pixel: %s; passing GEQUAL: %s\n",
               dump, hAll, hPass);
    }
    uint64_t bf = 0, bt = 0, be = 0, cf = 0, ct = 0, ce = 0;
    if (ok) {
        stChoose(&m, 0, &bf, &bt, &be);
        stChoose(&m, 1, &cf, &ct, &ce);
    }
    uint64_t all = 0, byB[4] = {0}, nonPrelit = 0, rev2Frags = 0;
    uint32_t allTris = 0;
    uint64_t hidTris = 0, hidDraws = 0, innTris[2] = {0}, innDraws[2] = {0};
    /* the unit's own choice: per draw, the box of the draw's triangles */
    {
        static uint8_t acc[ST_GRID * ST_GRID];
        memset(acc, 0, sizeof(acc));
        for (uint32_t b = 0; ok && b <= RD_SADD_BUDGET; b++) {
            for (uint32_t k = 0; k < m.nDraws; k++) {
                StDraw *d = &m.draws[k];
                if (d->rev2Bound != (int)b) {
                    continue;
                }
                StTri u;
                memset(&u, 0, sizeof(u));
                u.c0 = u.r0 = 255;
                for (uint32_t i = 0; i < m.nTris; i++) {
                    const StTri *t = &m.tris[i];
                    if (t->draw != k) {
                        continue;
                    }
                    u.whole |= t->whole;
                    u.c0 = t->c0 < u.c0 ? t->c0 : u.c0;
                    u.r0 = t->r0 < u.r0 ? t->r0 : u.r0;
                    u.c1 = t->c1 > u.c1 ? t->c1 : u.c1;
                    u.r1 = t->r1 > u.r1 ? t->r1 : u.r1;
                }
                if (b > 0u && !stFits(&u, acc, 0, b)) {
                    continue;
                }
                if (b > 0u) {
                    stTake(&u, acc, 0, b);
                }
                rev2Frags += d->frags;
                d->rev2Why = -1; /* left out */
            }
        }
    }
    for (uint32_t k = 0; ok && k < m.nDraws; k++) {
        const StDraw *d = &m.draws[k];
        printf(
            "%s: sheet tris: %d:%u %s prog %d fix %d%s: %u tris, %llu frags; per-draw bound %d%s; "
            "frags by tri bound 0 %llu, 1 %llu, 2 %llu, >2 %llu; out box %u tris %llu, covered %u "
            "tris %llu\n",
            dump, d->list, d->idx, d->name, d->prog, d->fix, d->gsLevels > 1 ? " gs-levels" : "",
            d->tris, (unsigned long long)d->frags, d->rev2Bound,
            d->rev2Why == -1  ? " (out)"
            : d->rev2Why == 1 ? " (refused: texture)"
            : d->rev2Why == 2 ? " (refused: not prelit)"
                              : "",
            (unsigned long long)d->byBound[0], (unsigned long long)d->byBound[1],
            (unsigned long long)d->byBound[2], (unsigned long long)d->byBound[3],
            (unsigned)d->outBoxTris, (unsigned long long)d->outBox, (unsigned)d->outCovTris,
            (unsigned long long)d->outCov);
        printf("%s: sheet tris: %d:%u texture %s %ux%u fmt %d, vertex colour largest %u, uv "
               "%.4f..%.4f x %.4f..%.4f; texels of term 0 in that range %d/1000, the others' box "
               "%.4f..%.4f x %.4f..%.4f\n",
               dump, d->list, d->idx, d->texName, d->texW, d->texH, d->texFmt, d->vhi, d->uv[0],
               d->uv[1], d->uv[2], d->uv[3], d->emptyMil, d->nz[0], d->nz[1], d->nz[2], d->nz[3]);
        if (d->zfail) {
            char top[400];
            int at = 0;
            for (int r = 0; r < 3 && d->top[r]; r++) {
                const uint32_t q = d->top[r] - 1u;
                at += snprintf(top + at, sizeof(top) - (size_t)at, "%s%d:%u %s %llu", r ? ", " : "",
                               m.wr[q].list, m.wr[q].idx, m.wr[q].name,
                               (unsigned long long)d->topN[r]);
            }
            top[at] = 0;
            printf(
                "%s: sheet tris: %d:%u depth (CPU, lists 0-3's writers): %llu of %llu frags "
                "fail GEQUAL, %llu tris (%llu frags) wholly; its GS Z %.0f..%.0f, the least depth "
                "under it %.0f; in front: %s; inside one writer's interior with the margin %llu frags, "
                "%llu tris (%llu frags) wholly; inside one group's (same mesh and rows) %llu frags, %llu "
                "tris (%llu frags) wholly\n",
                dump, d->list, d->idx, (unsigned long long)d->zfail, (unsigned long long)d->frags,
                (unsigned long long)d->zfailTris, (unsigned long long)d->zfailTrisFrags, d->zmin,
                d->zmax, d->occMin, at ? top : "none", (unsigned long long)d->zinner[0],
                (unsigned long long)d->innerTris[0], (unsigned long long)d->innerTrisFrags[0],
                (unsigned long long)d->zinner[1], (unsigned long long)d->innerTris[1],
                (unsigned long long)d->innerTrisFrags[1]);
        }
        all += d->frags;
        allTris += d->tris;
        hidTris += d->zfailTrisFrags;
        for (int g = 0; g < 2; g++) {
            innTris[g] += d->innerTrisFrags[g];
            innDraws[g] += d->frags && d->zinner[g] == d->frags ? d->frags : 0u;
        }
        hidDraws += d->frags && d->zfail == d->frags ? d->frags : 0u;
        nonPrelit += d->prelit ? 0u : d->frags;
        for (int i = 0; i < 4; i++) {
            byB[i] += d->byBound[i];
        }
    }
    if (ok) {
        printf("%s: sheet tris: SCENE %ux%u: %u candidates, %u tris, %llu frags (%llu not prelit); "
               "by tri bound 0 %llu, 1 %llu, 2 %llu, >2 %llu; the unit's per-draw choice %llu; per "
               "tri, box cells: %llu tris, %llu frags (%llu exact); covered cells: %llu tris, %llu "
               "frags (%llu exact)\n",
               dump, w, h, m.nDraws, allTris, (unsigned long long)all,
               (unsigned long long)nonPrelit, (unsigned long long)byB[0],
               (unsigned long long)byB[1], (unsigned long long)byB[2], (unsigned long long)byB[3],
               (unsigned long long)rev2Frags, (unsigned long long)bt, (unsigned long long)bf,
               (unsigned long long)be, (unsigned long long)ct, (unsigned long long)cf,
               (unsigned long long)ce);
        printf(
            "%s: sheet tris: depth (CPU): frags of draws whose every fragment fails GEQUAL "
            "%llu; frags of triangles whose every fragment fails %llu; inside one writer's interior "
            "with the margin: draws %llu, triangles %llu; one group's: draws %llu, triangles %llu\n",
            dump, (unsigned long long)hidDraws, (unsigned long long)hidTris,
            (unsigned long long)innDraws[0], (unsigned long long)innTris[0],
            (unsigned long long)innDraws[1], (unsigned long long)innTris[1]);
        /* the rc bench rows' choice (rd_zhide.h): the lower bound, its least
           within the radius, the margin */
        RdZhideModel zm;
        /* the alpha plan as the device profiles have it (rd_profile.c: on), which a run
           without a device has not set */
        const bool planWas = g_rd.profile.alphaPlan;
        g_rd.profile.alphaPlan = true;
        const bool zok = rd_zhide_model(f, w, h, &zm);
        g_rd.profile.alphaPlan = planWas;
        printf(
            "%s: sheet tris: the bench rows' choice (rd_zhide.h): %u candidates, %llu frags; "
            "draws hidden %u (%llu frags); triangles hidden %u (%llu frags), marked hidden in "
            "every command of their mesh %u (%llu frags); depth writers %u sure, %u maybe (%u triangles of them sure)%s%s\n",
            dump, zm.nCmd, (unsigned long long)zm.candFrags, zm.draws,
            (unsigned long long)zm.drawFrags, zm.trisHidden, (unsigned long long)zm.triFrags,
            zm.nTri, (unsigned long long)zm.triFragsKept, zm.sureWrites, zm.mayWrites, zm.sureTris,
            zm.stopped ? "; stopped at a depth writer not drawn" : "", zok ? "" : "; no memory");
        rd_zhide_model_free(&zm);
    } else {
        fprintf(stderr, "%s: sheet tris: no memory\n", dump);
    }
    free(m.tris);
    free(m.draws);
    free(m.cellX);
    free(m.cellY);
    free(m.z);
    free(m.zw);
    free(m.wr);
    free(m.hist);
    free(m.inner);
    free(m.layAll);
    free(m.layPass);
    free(m.gAll);
    free(m.gPass);
    free(m.gMask);
    free(m.gPMask);
    return ok;
}
