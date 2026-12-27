/* rd_zhide_model.c: which list 4-6 draws and triangles SCENE's depth hides
 * wholly, worked out on the CPU once per rc bench frame (rd_zhide.h), and
 * the bench's switch for its two rows (rd__zhide_bench_set).  Only the rc
 * bench (rd_bench.c) and rd_replay_tool --sheet-tris call it: a release
 * does not link it.
 *
 * The raster is rd_replay_tool --sheet-tris's (tools/rd_replay_sheettri.c):
 * each vertex through the CPU oracle (vu1ref_region_position) to GS
 * pixels, then to SCENE's texels (the GS height over h, centred on GS X
 * 2048), texel centres counted with the GPU's fill rule at 8 sub-pixel
 * bits, a triangle with a corner without a GS position clipped in
 * homogeneous space.  What it adds over the tool's count is the safety of
 * a choice: SCENE's depth is a lower bound (a draw that may not write a
 * texel never raises it; RD_ZHIDE_RADIUS's least covers a texel the GPU
 * and the CPU place differently at an edge), the culler's margin, and a
 * triangle the GPU may clip is never hidden. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_hold.h" /* rd__hold_mesh_changed: what a mesh draws changed */
#include "rd_mesh.h"
#include "rd_tex.h"
#include "rd_vu_share.h" /* rd__vu_share_free: the shared list made again */ /* the texels' alpha after TEXA: rdtex_alpha_range */
#include "rd_zhide.h"
#include "../vu1_ref/vu1_ref.h"
#include "../../shaders/shader_consts.h"

#define ZH_SUB 8

typedef struct ZhCorner {
    double x, y, z, w;
} ZhCorner;

typedef struct ZhVtx {
    float h[4];
    int32_t gx, gy, gz;
    int ok;
} ZhVtx;

/* a VU mesh command's triangle range in its mesh's list */
typedef struct ZhUse {
    uint32_t mesh, first, n;
} ZhUse;

typedef struct ZhHid {
    uint32_t cmd;   /* in m->out->cmd before the sort: its candidate's place */
    uint32_t first; /* the triangle's first index */
    uint64_t frags; /* its fragments on the CPU */
} ZhHid;

typedef struct Zm {
    const RdFrame *f;
    uint32_t w, h;
    double s, ox, oy;
    uint32_t *lb; /* SCENE's depth, a lower bound (GS Z, floored) */
    uint32_t *er; /* its least within RD_ZHIDE_RADIUS (made again after a write) */
    uint32_t *tmp;
    bool erDirty;
    /* the triangle being tested */
    uint64_t tFrags;
    bool tPass; /* a fragment that may pass */
    RdZhideModel *out;
    uint32_t capCmd;
    ZhHid *hid;
    uint32_t nHid, capHid;
    ZhUse *use;
    uint32_t nUse, capUse;
    struct ZhL0Acc *acc; /* list 0's fill counted (rd_zhide_l0), else NULL */
} Zm;

/* rd_zhide_l0's count of the list 0 draw being drawn (on), its depth test,
   whether its depth write is left out of the bound (noWrite: Z write off),
   the triangle's and the draw's fragments and passes, the draw's fragment
   box and depth range */
typedef struct ZhL0Acc {
    bool on, noWrite, tPass;
    uint8_t ztst;
    uint64_t dFrags, dPass, tFrags;
    double zmin, zmax;
    int64_t bx0, by0, bx1, by1;
    uint32_t tris, trisHidden;
    uint32_t trisMaybe; /* the draw's triangles not proven to write every fragment */
    uint64_t triHidFrags;
    uint16_t *pxFrags, *pxPass; /* the account's per-texel counters (rd_zhide_l0_opt), or NULL */
    RdZhideGeo geo;             /* the draw's triangles by what reaches the raster */
} ZhL0Acc;

static bool zhide_grow(void **p, uint32_t *cap, uint32_t n, size_t size)
{
    if (n < *cap) {
        return true;
    }
    const uint32_t c = *cap ? *cap * 2u : 256u;
    void *g = realloc(*p, (size_t)c * size);
    if (!g) {
        return false;
    }
    *p = g;
    *cap = c;
    return true;
}

static float zhRcp(float x)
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

static int32_t zhFtoi4(float x)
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

static int64_t zhFloorDiv(int64_t a, int64_t b)
{
    int64_t q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) {
        q--;
    }
    return q;
}

static int zhClip(ZhCorner *p, int n, const double pl[4])
{
    ZhCorner q[16];
    int k = 0;
    for (int i = 0; i < n; i++) {
        const ZhCorner *a = &p[i], *b = &p[i + 1 < n ? i + 1 : 0];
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

static uint32_t zFloor(double z)
{
    return z <= 0.0 ? 0u : (z >= 4294967295.0 ? 0xFFFFFFFFu : (uint32_t)z);
}

/* the least of lb within RD_ZHIDE_RADIUS, rows then columns */
static void erode(Zm *m)
{
    const int R = RD_ZHIDE_RADIUS;
    const uint32_t w = m->w, h = m->h;
    for (uint32_t y = 0; y < h; y++) {
        const uint32_t *row = m->lb + (size_t)y * w;
        for (uint32_t x = 0; x < w; x++) {
            uint32_t a = 0xFFFFFFFFu;
            for (int k = -R; k <= R; k++) {
                const int64_t xx = (int64_t)x + k;
                if (xx >= 0 && xx < (int64_t)w && row[xx] < a) {
                    a = row[xx];
                }
            }
            m->tmp[(size_t)y * w + x] = a;
        }
    }
    for (uint32_t y = 0; y < h; y++) {
        for (uint32_t x = 0; x < w; x++) {
            uint32_t a = 0xFFFFFFFFu;
            for (int k = -R; k <= R; k++) {
                const int64_t yy = (int64_t)y + k;
                if (yy >= 0 && yy < (int64_t)h && m->tmp[(size_t)yy * w + x] < a) {
                    a = m->tmp[(size_t)yy * w + x];
                }
            }
            m->er[(size_t)y * w + x] = a;
        }
    }
    m->erDirty = false;
}

/* hidden at texel at by GS Z z: the least depth near it in front of z by
   the culler's margin (rd_vis_hiz.c: 4096 + Z / 2^17) */
static bool zHides(const Zm *m, size_t at, double z)
{
    return (double)m->er[at] > z + 4096.0 + z / 131072.0;
}

/* how a draw writes SCENE's depth (wr): 0 a candidate's test, 1 surely
   under GEQUAL or GREATER (the larger), 2 surely under ALWAYS, 3 maybe under
   GEQUAL or GREATER (nothing known: the bound stays), 4 maybe under ALWAYS
   (the smaller) */
static void zhRasterTri(Zm *m, int wr, int64_t x0, int64_t y0, double z0, int64_t x1, int64_t y1,
                        double z1, int64_t x2, int64_t y2, double z2)
{
    int64_t area = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0);
    ZhL0Acc *acc = m->acc && m->acc->on && wr != 0 ? m->acc : NULL;
    if (area == 0 || (wr == 3 && !acc)) {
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
    const int64_t S = (int64_t)1 << ZH_SUB, H = S / 2;
    const int64_t minx = x0 < x1 ? (x0 < x2 ? x0 : x2) : (x1 < x2 ? x1 : x2);
    const int64_t maxx = x0 > x1 ? (x0 > x2 ? x0 : x2) : (x1 > x2 ? x1 : x2);
    const int64_t miny = y0 < y1 ? (y0 < y2 ? y0 : y2) : (y1 < y2 ? y1 : y2);
    const int64_t maxy = y0 > y1 ? (y0 > y2 ? y0 : y2) : (y1 > y2 ? y1 : y2);
    /* a candidate's test reaches every texel centre within one texel of the
       triangle (the GPU's placing may light one the CPU's does not: a
       sliver's), its fragments counted by the fill rule alone */
    const int64_t D = wr == 0 ? S : 0;
    int64_t i0 = -zhFloorDiv(-(minx - D - H), S), i1 = zhFloorDiv(maxx + D - H, S);
    int64_t j0 = -zhFloorDiv(-(miny - D - H), S), j1 = zhFloorDiv(maxy + D - H, S);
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
    int64_t grow_[3];
    for (int e = 0; e < 3; e++) {
        const int64_t dx = bx[e] - ax[e], dy = by[e] - ay[e];
        own[e] = dy > 0 || (dy == 0 && dx < 0);
        grow_[e] = D ? (int64_t)ceil(sqrt((double)dx * dx + (double)dy * dy) * (double)D) : 0;
    }
    for (int64_t j = j0; j <= j1; j++) {
        const int64_t py = j * S + H, px0 = i0 * S + H;
        int64_t E[3], dE[3];
        for (int e = 0; e < 3; e++) {
            E[e] = (bx[e] - ax[e]) * (py - ay[e]) - (by[e] - ay[e]) * (px0 - ax[e]);
            dE[e] = -(by[e] - ay[e]) * S;
        }
        for (int64_t i = i0; i <= i1; i++) {
            const bool in = (E[0] > 0 || (E[0] == 0 && own[0])) &&
                            (E[1] > 0 || (E[1] == 0 && own[1])) &&
                            (E[2] > 0 || (E[2] == 0 && own[2]));
            if (D && !in && E[0] + grow_[0] >= 0 && E[1] + grow_[1] >= 0 && E[2] + grow_[2] >= 0) {
                /* within a texel of the triangle, not covered: tested alone */
                const double z = ((double)E[0] * z0 + (double)E[1] * z1 + (double)E[2] * z2) * inv;
                m->tPass = m->tPass || !zHides(m, (size_t)j * m->w + (size_t)i, z);
            }
            if (in) {
                const double z = ((double)E[0] * z0 + (double)E[1] * z1 + (double)E[2] * z2) * inv;
                const size_t at = (size_t)j * m->w + (size_t)i;
                if (wr == 0) {
                    m->tFrags++;
                    m->tPass = m->tPass || !zHides(m, at, z);
                } else {
                    const uint32_t v = zFloor(z);
                    uint32_t *d = &m->lb[at];
                    if (acc) {
                        /* list 0's fill (rd_zhide_l0): the test against the bound */
                        const bool p = acc->ztst == RD_ZTST_ALWAYS ||
                                       (acc->ztst == RD_ZTST_GEQUAL && v >= *d) ||
                                       (acc->ztst == RD_ZTST_GREATER && v > *d);
                        acc->dFrags++;
                        acc->tFrags++;
                        acc->dPass += p;
                        acc->tPass = acc->tPass || p;
                        if (acc->pxFrags) {
                            acc->pxFrags[at] += acc->pxFrags[at] != 0xFFFFu;
                            acc->pxPass[at] += p && acc->pxPass[at] != 0xFFFFu;
                        }
                        acc->zmin = z < acc->zmin ? z : acc->zmin;
                        acc->zmax = z > acc->zmax ? z : acc->zmax;
                        acc->bx0 = i < acc->bx0 ? i : acc->bx0;
                        acc->by0 = j < acc->by0 ? j : acc->by0;
                        acc->bx1 = i > acc->bx1 ? i : acc->bx1;
                        acc->by1 = j > acc->by1 ? j : acc->by1;
                    }
                    if (wr != 3 && !(acc && acc->noWrite)) {
                        *d = wr == 1 ? (v > *d ? v : *d) : wr == 2 ? v : (v < *d ? v : *d);
                        m->erDirty = true;
                    }
                }
            }
            E[0] += dE[0];
            E[1] += dE[1];
            E[2] += dE[2];
        }
    }
}

/* the triangle's corners (GS pixels at w 1, else homogeneous) rasterised;
   false where nothing of it is left inside the guard planes */
static bool zhDrawTri(Zm *m, int wr, const ZhCorner c[3], double box[4])
{
    ZhCorner p[16];
    memcpy(p, c, 3 * sizeof(c[0]));
    int n = 3;
    if (!(c[0].w == 1.0 && c[1].w == 1.0 && c[2].w == 1.0)) {
        static const double kZ0[4] = {0, 0, 1, 0}, kZ1[4] = {0, 0, -1, 4294967296.0};
        static const double kW[4] = {0, 0, 0, 1};
        n = zhClip(p, n, kZ0);
        n = zhClip(p, n, kZ1);
        n = zhClip(p, n, kW);
    }
    ZhCorner s[16];
    int k = 0;
    for (int i = 0; i < n; i++) {
        if (p[i].w > 0.0) {
            s[k++] = (ZhCorner){(p[i].x / p[i].w - m->ox) * m->s, (p[i].y / p[i].w - m->oy) * m->s,
                                p[i].z / p[i].w, 1.0};
        }
    }
    const double planes[4][4] = {{1, 0, 0, 64.0},
                                 {-1, 0, 0, (double)m->w + 64.0},
                                 {0, 1, 0, 64.0},
                                 {0, -1, 0, (double)m->h + 64.0}};
    for (int e = 0; e < 4 && k >= 3; e++) {
        k = zhClip(s, k, planes[e]);
    }
    if (k < 3) {
        return false;
    }
    int64_t X[16], Y[16];
    double bx0 = 1e30, by0 = 1e30, bx1 = -1e30, by1 = -1e30;
    for (int i = 0; i < k; i++) {
        X[i] = llround(s[i].x * (double)(1 << ZH_SUB));
        Y[i] = llround(s[i].y * (double)(1 << ZH_SUB));
        bx0 = fmin(bx0, s[i].x);
        by0 = fmin(by0, s[i].y);
        bx1 = fmax(bx1, s[i].x);
        by1 = fmax(by1, s[i].y);
    }
    if (box) {
        box[0] = bx0;
        box[1] = by0;
        box[2] = bx1;
        box[3] = by1;
    }
    for (int i = 1; i + 1 < k; i++) {
        zhRasterTri(m, wr, X[0], Y[0], s[0].z, X[i], Y[i], s[i].z, X[i + 1], Y[i + 1], s[i + 1].z);
    }
    return true;
}

static void zhVertex(int kind, const float (*mem)[4], const float (*bones)[4], const float (*q)[4],
                     ZhVtx *o)
{
    float lo[4] = {0}, hi[4] = {0};
    vu1ref_region_position(kind, mem, bones, q, o->h, lo, hi);
    const float r = zhRcp(o->h[3]);
    o->gx = zhFtoi4(o->h[0] * r);
    o->gy = zhFtoi4(o->h[1] * r);
    o->gz = zhFtoi4(o->h[2] * r);
    o->ok = o->h[3] > 0.0f && o->gz >= 0 && o->gz != INT32_MAX && o->gx != INT32_MAX &&
            o->gx != INT32_MIN && o->gy != INT32_MAX && o->gy != INT32_MIN;
}

/* the account's count of one triangle (RdZhideGeo): its corners cs (GS positions where ok),
   the samples the raster gave it, its kick k (its vertices k - 2 .. k marked in seen) */
static void zhGeo(const Zm *m, RdZhideGeo *g, const ZhCorner cs[3], bool ok, uint64_t frags,
                  uint8_t *seen, uint32_t k)
{
    g->tris++;
    for (uint32_t e = 0; seen && e < 3; e++) {
        g->vertices += !seen[k - 2u + e];
        seen[k - 2u + e] = 1;
    }
    if (!ok) {
        g->clip++;
        return;
    }
    double x[3], y[3];
    for (int e = 0; e < 3; e++) {
        x[e] = (cs[e].x - m->ox) * m->s;
        y[e] = (cs[e].y - m->oy) * m->s;
    }
    const double x0 = fmin(x[0], fmin(x[1], x[2])), x1 = fmax(x[0], fmax(x[1], x[2]));
    const double y0 = fmin(y[0], fmin(y[1], y[2])), y1 = fmax(y[0], fmax(y[1], y[2]));
    if (x1 < 0.0 || y1 < 0.0 || x0 > (double)m->w || y0 > (double)m->h) {
        g->off++;
        return;
    }
    if (frags == 0u) {
        g->zero++;
        return;
    }
    const double a = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
    g->cw += a > 0.0;
    g->ccw += a < 0.0;
    g->flat += a == 0.0;
}

static ZhCorner zhCorner(const ZhVtx *a, bool ok)
{
    return ok ? (ZhCorner){a->gx / 16.0, a->gy / 16.0, (double)(uint32_t)a->gz, 1.0}
              : (ZhCorner){a->h[0], a->h[1], 16.0 * (double)a->h[2], a->h[3]};
}

/* a mesh command's triangle range: its mesh's first index and count */
static bool meshRange(const RdMeshRec *mr, const RdVuPayload *p, uint32_t *first, uint32_t *n)
{
    uint32_t last = p->firstBatch + p->batchCount;
    if (last > mr->batchCount || p->batchCount == 0) {
        last = mr->batchCount;
    }
    if (p->firstBatch >= last) {
        return false;
    }
    const RdVuBatchRec *b0 = &mr->batches[p->firstBatch], *b1 = &mr->batches[last - 1];
    const uint32_t end = rd__vu_sheet_end(mr, b1->firstIndex + b1->indexCount, true);
    *first = b0->firstIndex;
    *n = end > b0->firstIndex ? (end - b0->firstIndex) / 3 : 0;
    if (*first + 3u * *n > mr->indexCount) {
        *n = *first < mr->indexCount ? (mr->indexCount - *first) / 3u : 0u;
    }
    return true;
}

/* the alpha test passes for every As in lo..hi (gs_alpha_pass) */
static bool alphaPasses(uint32_t atst, uint32_t aref, uint32_t lo, uint32_t hi)
{
    switch (atst) {
    case RD_ATST_ALWAYS:
        return true;
    case RD_ATST_LESS:
        return hi < aref;
    case RD_ATST_LEQUAL:
        return hi <= aref;
    case RD_ATST_EQUAL:
        return lo == aref && hi == aref;
    case RD_ATST_GEQUAL:
        return lo >= aref;
    case RD_ATST_GREATER:
        return lo > aref;
    case RD_ATST_NOTEQUAL:
        return hi < aref || lo > aref;
    default:
        return false;
    }
}

/* the least As the texture lookup gives over the UV box [s0,s1] x [t0,t1]
   (normalised) at every GS level and at the base widened to 2^lg texel
   blocks (the level a fragment may pick, a filter's neighbour), through
   TEXA (rdtex_alpha_range); false where not bounded */
static bool texBoxAlpha(const RdTexRec *t, const RdStateBlock *st, double s0, double s1, double t0,
                        double t1, int lg, uint8_t *lo)
{
    if (!t || t->kind != RD_TEXKIND_IMAGE || !t->pixels || t->replacement ||
        t->format != RD_TEXEL_RGBA8 || t->sheetScale != 0u || !t->w || !t->h || !isfinite(s0) ||
        !isfinite(s1) || !isfinite(t0) || !isfinite(t1)) {
        return false;
    }
    RdTexAlphaScan scan;
    rdtex_alpha_scan_begin(&scan);
    const int levels = rd__tex_own_levels(t) ? t->gsLevels : 1;
    const uint8_t *chain = t->gsChain;
    for (int l = 0; l < levels; l++) {
        const uint32_t w = t->w >> l ? t->w >> l : 1u, h = t->h >> l ? t->h >> l : 1u;
        const uint8_t *px = l == 0 ? t->pixels : chain;
        if (!px) {
            return false;
        }
        int64_t i0 = (int64_t)floor(s0 * w - 0.5), i1 = (int64_t)floor(s1 * w - 0.5) + 1;
        int64_t j0 = (int64_t)floor(t0 * h - 0.5), j1 = (int64_t)floor(t1 * h - 0.5) + 1;
        if (l == 0 && lg > 0) {
            const int64_t B = (int64_t)1 << (lg > 20 ? 20 : lg);
            i0 = zhFloorDiv(i0, B) * B - B;
            i1 = (zhFloorDiv(i1, B) + 2) * B - 1;
            j0 = zhFloorDiv(j0, B) * B - B;
            j1 = (zhFloorDiv(j1, B) + 2) * B - 1;
        }
        const bool rs = st->ds.wrap.s == RD_WRAP_REPEAT, rt = st->ds.wrap.t == RD_WRAP_REPEAT;
        if ((rs && i1 - i0 + 1 >= (int64_t)w) || (!rs && (i0 < 0 || i1 >= (int64_t)w))) {
            i0 = rs ? 0 : (i0 < 0 ? 0 : i0);
            i1 = rs ? (int64_t)w - 1 : (i1 >= (int64_t)w ? (int64_t)w - 1 : i1);
        }
        if ((rt && j1 - j0 + 1 >= (int64_t)h) || (!rt && (j0 < 0 || j1 >= (int64_t)h))) {
            j0 = rt ? 0 : (j0 < 0 ? 0 : j0);
            j1 = rt ? (int64_t)h - 1 : (j1 >= (int64_t)h ? (int64_t)h - 1 : j1);
        }
        for (int64_t j = j0; j <= j1 && j0 <= j1; j++) {
            const int64_t y = rt ? ((j % (int64_t)h) + (int64_t)h) % (int64_t)h : j;
            for (int64_t i = i0; i <= i1; i++) {
                const int64_t x = rs ? ((i % (int64_t)w) + (int64_t)w) % (int64_t)w : i;
                rdtex_alpha_scan(&scan, px + ((size_t)y * w + (size_t)x) * 4u, 1);
            }
        }
        if (l > 0) {
            chain += (size_t)w * h * 4u;
        }
    }
    uint8_t hi = 255;
    return scan.any && rdtex_alpha_range(&scan, (RdTexSrc)t->src, st->ds.texa, lo, &hi) != 0;
}

/* a draw that writes SCENE's depth: how (zhRasterTri's wr); sure where no
   test can drop a fragment's depth: no DATE, and no alpha test, or one that
   writes depth on failing too (ZB_ONLY), or one that passes over the alpha
   plan's range of the draw's As (rd_alpha_plan.c, src as doVuDraw or
   doScreen give it) */
/* rd_zhide_l0_opt's assumePass: every alpha test taken as passing (the account's lower bound) */
static bool s_zhAssumePass;

static int writeKind(const RdStateBlock *st, const RdAlphaSrc *src)
{
    const RdTestState *t = &st->ds.test;
    const bool always = !t->zte || t->ztst == RD_ZTST_ALWAYS;
    if (t->zte && t->ztst == RD_ZTST_NEVER) {
        return 3;
    }
    bool sure = t->date == RD_DATE_OFF;
    if (sure && !s_zhAssumePass && t->ate && t->atst != RD_ATST_ALWAYS &&
        t->afail != RD_AFAIL_ZB_ONLY) {
        RdAlphaRange r = {0, 255};
        rd__alpha_range_of_draw(st, src, &r);
        sure = alphaPasses(t->atst, t->aref, r.lo, r.hi);
    }
    return sure ? (always ? 2 : 1) : (always ? 4 : 3);
}

/* a VU draw: a writer (wr 1..4), or a candidate (wr 0, out set) */
static void zhVu(Zm *m, int wr, const RdCmd *c, const RdStateBlock *st, RdZhideCmd *cand)
{
    const RdFrame *f = m->f;
    RdVuPayload p;
    if ((uint64_t)c->u[1] + sizeof(p) + sizeof(RdVuBlock) > f->payloadSize) {
        m->out->stopped = m->out->stopped || wr != 0;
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
        kind = c->type == RDC_SKINNED && wr != 0 ? VU1REF_CARD_CLUSTER : -1;
        break;
    case RD_PROG_GRID:
    case RD_PROG_GRID_LIT:
        kind = c->type == RDC_GRID && wr != 0 ? VU1REF_CARD_MESH : -1;
        break;
    default:
        break;
    }
    if (kind < 0) {
        m->out->stopped = m->out->stopped || wr != 0; /* a writer not drawn here */
        return;
    }
    if (wr != 0) {
        const RdAlphaSrc as = {.kind = RD_ALPHA_SRC_VU,
                               .prog = p.prog,
                               .cmdType = c->type,
                               .f = f,
                               .c = c,
                               .mesh = c->type == RDC_GRID ? NULL : rd__mesh_rec(c->u[0])};
        wr = writeKind(st, &as);
        m->out->sureWrites += wr == 1 || wr == 2;
        m->out->mayWrites += wr == 3 || wr == 4;
    }
    const float (*mem)[4] = (const float (*)[4])(const void *)(f->payload + c->u[1] + sizeof(p));
    static float bones[240][4];
    const float (*after)[4] = mem + 36;
    const uint64_t afterAt = (uint64_t)c->u[1] + sizeof(p) + sizeof(RdVuBlock);
    if (kind == VU1REF_CARD_CLUSTER) {
        const uint32_t nb = p.boneQw < 240u ? p.boneQw : 240u;
        if (afterAt + (uint64_t)nb * 16 > f->payloadSize) {
            m->out->stopped = true;
            return;
        }
        memset(bones, 0, sizeof(bones));
        memcpy(bones, after, (size_t)nb * 16);
    }
    const RdMeshRec *mr = NULL;
    uint32_t nv = 0, qpv = 0, nk = 0, vpb = 0, stride = 0, first = 0;
    uint32_t *kicks = NULL;
    const float (*gridQw)[4] = NULL;
    if (c->type == RDC_GRID) {
        vpb = p.vertsPerBatch;
        qpv = p.qwPerVertex;
        stride = 3 + vpb * qpv + 1;
        if (vpb < 3 || qpv == 0 || p.batchCount == 0 ||
            (uint64_t)p.batchCount * stride > p.streamQw ||
            afterAt + ((uint64_t)p.boneQw + p.streamQw) * 16 > f->payloadSize) {
            m->out->stopped = true;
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
        uint32_t n = 0;
        if (!mr || !mr->stream || !mr->vu || mr->batchCount == 0 ||
            !meshRange(mr, &p, &first, &n)) {
            m->out->stopped = m->out->stopped || wr != 0;
            return;
        }
        nv = mr->vertexCount;
        qpv = mr->qwPerVertex;
        kicks = malloc((size_t)(n ? n : 1) * sizeof(uint32_t));
        for (uint32_t i = 0; kicks && i < n; i++) {
            /* the triangle i: its kick, or 0 (not drawn) */
            const uint32_t k = (mr->index[first + 3 * i] & ICO_VU_INDEX_MASK) >> 2;
            kicks[nk++] =
                k >= 2 && k < nv && !(rd__mesh_kick_mark(mr, k) & ICO_VU_MARK_HIDE) ? k : 0u;
        }
    }
    ZhVtx *vx = kicks ? calloc(nv ? nv : 1, sizeof(ZhVtx)) : NULL;
    if (!vx) {
        m->out->oom = true;
        free(kicks);
        return;
    }
    for (uint32_t v = 0; v < nv; v++) {
        const float (*q)[4] =
            mr ? (const float (*)[4])(mr->stream + (size_t)v * qpv)
               : gridQw + (size_t)(v / vpb) * stride + 3 + (size_t)(v % vpb) * qpv;
        zhVertex(kind, mem, (const float (*)[4])bones, q, &vx[v]);
    }
    if (wr == 0 && m->erDirty) {
        erode(m);
    }
    /* a writer the alpha test may drop: each triangle proven apart (the
       vertices' least As, the texels' least in its UV box) */
    const RdTestState *ts = &st->ds.test;
    const bool triProof = (wr == 3 || wr == 4) && mr && ts->date == RD_DATE_OFF && ts->ate &&
                          (ts->atst == RD_ATST_GEQUAL || ts->atst == RD_ATST_GREATER) &&
                          (qpv == RD_VU_QW_PRELIT || qpv == RD_VU_QW_LIT);
    uint8_t vlo = 0;
    if (triProof) {
        RdStateBlock vs = *st;
        vs.ds.texEnabled = 0; /* the vertices' As alone */
        RdAlphaRange r = {0, 255};
        rd__alpha_range_of_draw(&vs,
                                &(RdAlphaSrc){.kind = RD_ALPHA_SRC_VU,
                                              .prog = p.prog,
                                              .cmdType = c->type,
                                              .f = f,
                                              .c = c,
                                              .mesh = mr},
                                &r);
        vlo = r.lo;
    }
    const bool texA = st->ds.texEnabled && st->ds.tcc == RD_TCC_RGBA;
    const RdTexRec *tex = triProof && texA ? rd__tex_rec(st->tex) : NULL;
    const uint32_t stQw = qpv == RD_VU_QW_PRELIT ? 1u : 2u; /* ST: prelit 1, lit 2 */
    /* the account's distinct vertices (zhGeo) */
    uint8_t *seen = m->acc && m->acc->on && wr != 0 ? calloc(nv ? nv : 1, 1) : NULL;
    bool all = true;
    uint64_t frags = 0;
    for (uint32_t i = 0; i < nk; i++) {
        const uint32_t k = kicks[i];
        if (k < 2) {
            continue;
        }
        const ZhVtx *a[3] = {&vx[k - 2], &vx[k - 1], &vx[k]};
        const bool ok = a[0]->ok && a[1]->ok && a[2]->ok;
        const ZhCorner cs[3] = {zhCorner(a[0], ok), zhCorner(a[1], ok), zhCorner(a[2], ok)};
        if (wr != 0) {
            int k2 = ok ? wr : (wr <= 2 ? wr + 2 : wr); /* a clipped corner: may write less */
            if (ok && triProof && (!texA || tex)) {
                uint8_t as = vlo;
                if (texA) {
                    double uu[3], tt[3], sx[3], sy[3], wmin = 1e30, wmax = 0.0;
                    for (int e = 0; e < 3; e++) {
                        const float (*q)[4] =
                            (const float (*)[4])(mr->stream + (size_t)(k - 2 + (uint32_t)e) * qpv);
                        uu[e] = (double)q[stQw][0] + st->uvOffset[0];
                        tt[e] = (double)q[stQw][1] + st->uvOffset[1];
                        sx[e] = (cs[e].x - m->ox) * m->s;
                        sy[e] = (cs[e].y - m->oy) * m->s;
                        const double ww = fabs((double)a[e]->h[3]);
                        wmin = ww < wmin ? ww : wmin;
                        wmax = ww > wmax ? ww : wmax;
                    }
                    /* the affine map's largest texels a SCENE texel, times the w ratio */
                    const double det =
                        (sx[1] - sx[0]) * (sy[2] - sy[0]) - (sx[2] - sx[0]) * (sy[1] - sy[0]);
                    double rho = 1e9;
                    if (fabs(det) > 1e-9 && wmin > 0.0) {
                        const double du1 = (uu[1] - uu[0]) * tex->w, du2 = (uu[2] - uu[0]) * tex->w;
                        const double dv1 = (tt[1] - tt[0]) * tex->h, dv2 = (tt[2] - tt[0]) * tex->h;
                        const double dudx = (du1 * (sy[2] - sy[0]) - du2 * (sy[1] - sy[0])) / det;
                        const double dudy = (du2 * (sx[1] - sx[0]) - du1 * (sx[2] - sx[0])) / det;
                        const double dvdx = (dv1 * (sy[2] - sy[0]) - dv2 * (sy[1] - sy[0])) / det;
                        const double dvdy = (dv2 * (sx[1] - sx[0]) - dv1 * (sx[2] - sx[0])) / det;
                        rho =
                            fmax(sqrt(dudx * dudx + dvdx * dvdx), sqrt(dudy * dudy + dvdy * dvdy)) *
                            (wmax / wmin);
                    }
                    const int lg = rho <= 1.0 ? 1 : (rho > 1e6 ? 20 : (int)ceil(log2(rho)) + 1);
                    uint8_t tlo = 0;
                    const bool known = texBoxAlpha(
                        tex, st, fmin(uu[0], fmin(uu[1], uu[2])), fmax(uu[0], fmax(uu[1], uu[2])),
                        fmin(tt[0], fmin(tt[1], tt[2])), fmax(tt[0], fmax(tt[1], tt[2])), lg, &tlo);
                    const uint32_t mod = ((uint32_t)tlo * vlo) >> 7; /* gs_tfx_mod */
                    as = !known                           ? 0u
                         : st->ds.texFn == RD_TEXFN_DECAL ? tlo
                                                          : (uint8_t)(mod > 255u ? 255u : mod);
                }
                if (alphaPasses(ts->atst, ts->aref, as, 255u)) {
                    k2 = wr == 3 ? 1 : 2; /* every fragment passes: a sure write */
                    m->out->sureTris++;
                }
            }
            ZhL0Acc *acc = m->acc && m->acc->on ? m->acc : NULL;
            if (acc) {
                acc->tFrags = 0;
                acc->tPass = false;
            }
            zhDrawTri(m, k2, cs, NULL);
            if (acc) {
                zhGeo(m, &acc->geo, cs, ok, acc->tFrags, seen, k);
            }
            if (acc && (k2 == 3 || k2 == 4)) {
                acc->trisMaybe++;
            }
            if (acc && acc->tFrags) {
                acc->tris++;
                acc->trisHidden += !acc->tPass;
                acc->triHidFrags += acc->tPass ? 0u : acc->tFrags;
            }
            continue;
        }
        m->tFrags = 0;
        m->tPass = false;
        const bool inside = zhDrawTri(m, 0, cs, NULL);
        /* a corner without a GS position: hidden only where nothing of it is
           left inside the frustum and the guard planes (no fragment either way) */
        bool hid = ok ? !m->tPass : !inside;
        frags += m->tFrags;
        all = all && hid;
        if (hid && zhide_grow((void **)&m->hid, &m->capHid, m->nHid, sizeof(ZhHid))) {
            m->hid[m->nHid++] = (ZhHid){m->out->nCmd, first + 3u * i, m->tFrags};
            m->out->trisHidden++;
            m->out->triFrags += m->tFrags;
        } else if (hid) {
            m->out->oom = true;
        }
    }
    if (wr == 0 && cand) {
        cand->hidden = (uint8_t)(all && frags > 0);
        m->out->candFrags += frags;
        if (cand->hidden) {
            m->out->draws++;
            m->out->drawFrags += frags;
        }
    }
    free(seen);
    free(vx);
    free(kicks);
}

/* a screen-prim draw that writes SCENE's depth (rd_replay_crack.c ckScreenDraw) */
static void zhScreen(Zm *m, const RdCmd *c, const RdStateBlock *st)
{
    const RdFrame *f = m->f;
    const uint32_t n = c->u[1];
    const int prim = c->b[0];
    if (n < 2 || (uint64_t)c->u[0] + (uint64_t)n * sizeof(RdScreenVtx) > f->payloadSize) {
        m->out->stopped = m->out->stopped || n >= 2;
        return;
    }
    const RdAlphaSrc as = {.kind = RD_ALPHA_SRC_SCREEN,
                           .cmdType = c->type,
                           .f = f,
                           .c = c,
                           .v = (const RdScreenVtx *)(const void *)(f->payload + c->u[0]),
                           .n = n};
    const int wr = writeKind(st, &as);
    m->out->sureWrites += wr == 1 || wr == 2;
    m->out->mayWrites += wr == 3 || wr == 4;
    if (prim != RD_PRIM_TRIANGLES && prim != RD_PRIM_TRIANGLE_STRIP &&
        prim != RD_PRIM_TRIANGLE_FAN && prim != RD_PRIM_SPRITES) {
        return; /* points and lines: a writer of a few texels, lowering nothing here */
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
        ZhCorner cs[4];
        for (int k = 0; k < corners; k++) {
            const int32_t x = v[k].x < 0 ? 0 : (v[k].x > 0xFFFF ? 0xFFFF : v[k].x);
            const int32_t y = v[k].y < 0 ? 0 : (v[k].y > 0xFFFF ? 0xFFFF : v[k].y);
            cs[k] = (ZhCorner){(double)x / 16.0, (double)y / 16.0, (double)v[k].z, 1.0};
        }
        zhDrawTri(m, wr, cs, NULL);
        if (corners == 4) {
            const ZhCorner c2[3] = {cs[0], cs[2], cs[3]};
            zhDrawTri(m, wr, c2, NULL);
        }
    }
}

static bool isCandidate(int l, const RdCmd *c, const RdStateBlock *st)
{
    const uint32_t scene = RD_TARGET_SCENE + 1u;
    const RdTestState *t = &st->ds.test;
    return l >= 4 && c->type == RDC_MESH && st->color == scene && st->depth == scene && t->zte &&
           (t->ztst == RD_ZTST_GEQUAL || t->ztst == RD_ZTST_GREATER) && t->date == RD_DATE_OFF &&
           st->aa1 == 0u;
}

static void zhCmd(void *user, int l, uint32_t idx, const RdCmd *c, const RdStateBlock *st)
{
    (void)idx;
    Zm *m = user;
    RdZhideModel *o = m->out;
    if (o->oom) {
        return;
    }
    const uint32_t scene = RD_TARGET_SCENE + 1u;
    if (c->type == RDC_MESH) {
        /* every use of a mesh: a triangle is made a point only where every
           command that draws it has it hidden */
        const RdMeshRec *mr = rd__mesh_rec(c->u[0]);
        RdVuPayload p;
        uint32_t first = 0, n = 0;
        if (mr && mr->batchCount && (uint64_t)c->u[1] + sizeof(p) <= m->f->payloadSize) {
            memcpy(&p, m->f->payload + c->u[1], sizeof(p));
            if (meshRange(mr, &p, &first, &n) &&
                zhide_grow((void **)&m->use, &m->capUse, m->nUse, sizeof(ZhUse))) {
                m->use[m->nUse++] = (ZhUse){c->u[0], first, n};
            }
        }
    }
    if (c->type == RDC_CLEAR && c->u[0] == scene && c->b[4]) {
        const uint32_t v = zFloor((double)c->u[1]);
        for (size_t i = 0, n = (size_t)m->w * m->h; i < n; i++) {
            m->lb[i] = v;
        }
        m->erDirty = true;
        return;
    }
    if (c->type == RDC_COPY && c->u[1] == scene) {
        o->stopped = true; /* a copy into SCENE: its depth not known here */
        return;
    }
    if (!o->stopped && isCandidate(l, c, st)) {
        if (!zhide_grow((void **)&o->cmd, &m->capCmd, o->nCmd, sizeof(RdZhideCmd))) {
            o->oom = true;
            return;
        }
        RdZhideCmd *k = &o->cmd[o->nCmd];
        memset(k, 0, sizeof(*k));
        k->key = rd__zhide_key(c);
        zhVu(m, 0, c, st, k);
        o->nCmd++;
    }
    if (st->depth != scene || st->ds.zwrite != RD_ZWRITE_ON || c->type < RDC_CLEAR ||
        c->type == RDC_CLEAR || c->type == RDC_COPY || c->type == RDC_EXACT_BLEND ||
        c->type == RDC_SHADOW_RESET || c->type == RDC_SHADOW_RESOLVE || rd__cmd_is_state(c->type)) {
        return;
    }
    if (c->type == RDC_MESH || c->type == RDC_SKINNED || c->type == RDC_GRID) {
        zhVu(m, 1, c, st, NULL);
    } else if (c->type == RDC_SCREEN) {
        zhScreen(m, c, st);
    } else if (!(st->ds.test.zte && st->ds.test.ztst == RD_ZTST_NEVER)) {
        o->stopped = true; /* particles, world prims, a post record: not drawn here */
    }
}

static int keyCmp(const void *a, const void *b)
{
    const uint64_t x = ((const RdZhideCmd *)a)->key, y = ((const RdZhideCmd *)b)->key;
    return x < y ? -1 : x > y;
}

static int triCmp(const void *a, const void *b)
{
    const RdZhideTri *x = a, *y = b;
    if (x->mesh != y->mesh) {
        return x->mesh < y->mesh ? -1 : 1;
    }
    return x->first < y->first ? -1 : x->first > y->first;
}

static bool triHas(const RdZhideModel *o, uint32_t mesh, uint32_t first)
{
    const RdZhideTri k = {mesh, first};
    return bsearch(&k, o->tri, o->nTri, sizeof(k), triCmp) != NULL;
}

/* the triangles hidden in every command of their mesh: a hidden one is
   kept where its (mesh, first) was hidden as many times as it is drawn */
static void intersect(Zm *m)
{
    RdZhideModel *o = m->out;
    if (!m->nHid) {
        return;
    }
    RdZhideTri *all = malloc((size_t)m->nHid * sizeof(*all));
    o->tri = malloc((size_t)m->nHid * sizeof(*o->tri));
    if (!all || !o->tri) {
        free(all);
        o->oom = true;
        return;
    }
    for (uint32_t i = 0; i < m->nHid; i++) {
        all[i] = (RdZhideTri){(uint32_t)(o->cmd[m->hid[i].cmd].key >> 32), m->hid[i].first};
    }
    qsort(all, m->nHid, sizeof(*all), triCmp);
    for (uint32_t i = 0; i < m->nHid;) {
        uint32_t j = i;
        while (j < m->nHid && triCmp(&all[i], &all[j]) == 0) {
            j++;
        }
        uint32_t drawn = 0;
        for (uint32_t u = 0; u < m->nUse; u++) {
            const ZhUse *us = &m->use[u];
            drawn += us->mesh == all[i].mesh && all[i].first >= us->first &&
                     all[i].first < us->first + 3u * us->n;
        }
        if (drawn == j - i) {
            o->tri[o->nTri++] = all[i];
        }
        i = j;
    }
    free(all);
}

bool rd_zhide_model(const RdFrame *f, uint32_t w, uint32_t h, RdZhideModel *out)
{
    memset(out, 0, sizeof(*out));
    if (!f || !f->gsW || !f->gsH || !w || !h) {
        return false;
    }
    Zm m;
    memset(&m, 0, sizeof(m));
    m.f = f;
    m.w = out->w = w;
    m.h = out->h = h;
    m.s = (double)h / (double)f->gsH;
    m.ox = 2048.0 - (double)w / m.s * 0.5;
    m.oy = 2048.0 - (double)f->gsH * 0.5;
    m.out = out;
    const size_t n = (size_t)w * h;
    m.lb = calloc(n, 4);
    m.er = calloc(n, 4);
    m.tmp = calloc(n, 4);
    bool ok = m.lb && m.er && m.tmp;
    if (ok) {
        rd__join_parts(f, (int)f->keep);
        RdStateBlock st = f->startState;
        rd__walk(f, (int)f->keep, &st, zhCmd, &m);
        ok = !out->oom;
    }
    if (ok) {
        /* the candidates' places are their walk order in m.hid: the tris
           first, then the sort by key */
        intersect(&m);
        ok = !out->oom;
    }
    if (ok) {
        qsort(out->tri, out->nTri, sizeof(*out->tri), triCmp);
        /* each candidate's points, and their fragments (counted at the
           candidate's own test, in walk order) */
        for (uint32_t k = 0; k < out->nCmd; k++) {
            RdZhideCmd *c = &out->cmd[k];
            const uint32_t mesh = (uint32_t)(c->key >> 32);
            for (uint32_t i = 0; i < m.nHid; i++) {
                if (m.hid[i].cmd == k && triHas(out, mesh, m.hid[i].first)) {
                    c->points++;
                    out->triFragsKept += m.hid[i].frags;
                }
            }
        }
        qsort(out->cmd, out->nCmd, sizeof(*out->cmd), keyCmp);
    }
    free(m.lb);
    free(m.er);
    free(m.tmp);
    free(m.hid);
    free(m.use);
    if (!ok) {
        rd_zhide_model_free(out);
        out->oom = true;
    }
    return ok;
}

void rd_zhide_model_free(RdZhideModel *m)
{
    free(m->cmd);
    free(m->tri);
    memset(m, 0, sizeof(*m));
}

/* ------------------------------------------------------------ the bench */

/* the kept model (the frame it is of), the marks the triangles row changed
   (each mesh's mark bytes as they were) */
static struct {
    const void *payload;
    uint32_t number;
    bool made;
    RdZhideModel m;

    struct {
        uint32_t mesh;
        uint8_t *mark; /* as it was (NULL: none) */
        uint32_t markCount;
    } *saved;

    uint32_t nSaved;
    int mode;
} s_zb;

/* mr's marks changed: its stream and marks uploaded again, its shared list
   made again at its next upload (rd_vu_share.h: a batch with a hidden kick
   keeps the original list), what holds a mesh's draws told */
static void marksChanged(RdMeshRec *mr)
{
    rd__vu_share_free(mr);
    mr->shareTried = 0;
    mr->gpuDirty = 1;
    mr->gpuIndexDirty = 1;
}

static void putBack(void)
{
    for (uint32_t i = 0; i < s_zb.nSaved; i++) {
        RdMeshRec *mr = rd__mesh_rec(s_zb.saved[i].mesh);
        if (mr) {
            free(mr->kickMark);
            mr->kickMark = s_zb.saved[i].mark;
            mr->markCount = s_zb.saved[i].markCount;
            marksChanged(mr);
        } else {
            free(s_zb.saved[i].mark);
        }
    }
    if (s_zb.nSaved) {
        rd__hold_mesh_changed();
    }
    free(s_zb.saved);
    s_zb.saved = NULL;
    s_zb.nSaved = 0;
}

/* the triangles row: each kept triangle marked as the content table marks
   its hidden ones (ICO_VU_MARK_HIDE: drawn nowhere, every path's rule) */
static void markHidden(void)
{
    RdZhideModel *o = &s_zb.m;
    s_zb.saved = calloc(o->nTri ? o->nTri : 1u, sizeof(*s_zb.saved));
    if (!s_zb.saved) {
        return;
    }
    bool skip = false;
    for (uint32_t i = 0; i < o->nTri; i++) {
        RdMeshRec *mr = rd__mesh_rec(o->tri[i].mesh);
        /* a stream written since its creation (the frame may draw an older
           version than the live one: uploading it again would change what is
           drawn), a scratch or replaced mesh, a content table sheet: left as
           it is, its commands counting none */
        const bool steady = mr && mr->index && mr->vertexCount && !mr->transient && !mr->replaced &&
                            mr->verFrame == 0u && !mr->hist[0].stream && !mr->hist[1].stream &&
                            mr->tiledFrom == 0u;
        if (!steady || o->tri[i].first >= mr->indexCount) {
            for (uint32_t k = 0; k < o->nCmd; k++) {
                o->cmd[k].points =
                    (uint32_t)(o->cmd[k].key >> 32) == o->tri[i].mesh ? 0u : o->cmd[k].points;
            }
            continue;
        }
        if (s_zb.nSaved == 0 || s_zb.saved[s_zb.nSaved - 1].mesh != o->tri[i].mesh) {
            /* a mesh's first (the list is sorted by mesh): its marks kept, a
               byte a vertex made where it had fewer */
            uint8_t *mk = calloc(mr->vertexCount, 1);
            skip = mk == NULL;
            if (skip) {
                continue;
            }
            if (mr->kickMark) {
                memcpy(mk, mr->kickMark,
                       mr->markCount < mr->vertexCount ? mr->markCount : mr->vertexCount);
            }
            s_zb.saved[s_zb.nSaved].mesh = o->tri[i].mesh;
            s_zb.saved[s_zb.nSaved].mark = mr->kickMark;
            s_zb.saved[s_zb.nSaved].markCount = mr->markCount;
            s_zb.nSaved++;
            mr->kickMark = mk;
            mr->markCount = mr->vertexCount;
            marksChanged(mr);
        } else if (skip) {
            continue;
        }
        const uint32_t k = (mr->index[o->tri[i].first] & ICO_VU_INDEX_MASK) >> 2;
        /* the mark is the kick's: only a kick no other triangle of the list
           names (its one place is the one proven hidden) */
        uint32_t places = 0;
        for (uint32_t t = 0; t + 2u < mr->indexCount && places < 2u; t += 3u) {
            places += ((mr->index[t] & ICO_VU_INDEX_MASK) >> 2) == k;
        }
        if (k < mr->markCount && places == 1u) {
            mr->kickMark[k] |= ICO_VU_MARK_HIDE;
        }
    }
    if (s_zb.nSaved) {
        rd__hold_mesh_changed();
    }
}

void rd__zhide_bench_set(const RdFrame *f, int mode)
{
    rd__zhide_arm(RD_ZHIDE_OFF, NULL, 0);
    if (s_zb.mode == RD_ZHIDE_TRIS) {
        putBack();
    }
    s_zb.mode = RD_ZHIDE_OFF;
    if (mode == RD_ZHIDE_OFF || !f) {
        return;
    }
    if (!s_zb.made || s_zb.payload != (const void *)f->payload || s_zb.number != f->number) {
        rd_zhide_model_free(&s_zb.m);
        const RdTargetRec *t = rd__target_rec(RD_TARGET_SCENE + 1u);
        const uint32_t w = t && t->tw ? t->tw : f->gsW, h = t && t->th ? t->th : f->gsH;
        (void)rd_zhide_model(f, w, h, &s_zb.m);
        s_zb.payload = f->payload;
        s_zb.number = f->number;
        s_zb.made = true;
        char line[256];
        rd__zhide_bench_text(line, sizeof(line));
        rd__log("%s", line);
    }
    if (s_zb.m.oom) {
        return;
    }
    s_zb.mode = mode;
    if (mode == RD_ZHIDE_TRIS) {
        markHidden();
    }
    rd__zhide_arm(mode, s_zb.m.cmd, s_zb.m.nCmd);
}

int rd__zhide_bench_text(char *out, size_t cap)
{
    if (!cap) {
        return 0;
    }
    out[0] = '\0';
    if (!s_zb.made) {
        return 0;
    }
    const RdZhideModel *m = &s_zb.m;
    return snprintf(
        out, cap,
        "bench: hidden by depth (SCENE %ux%u, CPU): %u list 4-6 candidates, %llu "
        "fragments; draws hidden %u (%llu fragments); triangles hidden %u (%llu "
        "fragments), marked %u (%llu fragments); depth writers %u sure, %u maybe (%u triangles of them sure)%s%s",
        m->w, m->h, m->nCmd, (unsigned long long)m->candFrags, m->draws,
        (unsigned long long)m->drawFrags, m->trisHidden, (unsigned long long)m->triFrags, m->nTri,
        (unsigned long long)m->triFragsKept, m->sureWrites, m->mayWrites, m->sureTris,
        m->stopped ? "; stopped at a depth writer not drawn here" : "",
        m->oom ? "; no memory" : "");
}

/* ------------------------------------------------ list 0's fill (rd_zhide.h rd_zhide_l0) */

typedef struct ZhL0Rec {
    const RdCmd *c;
    RdStateBlock st;
    uint32_t idx;
    uint8_t vu;     /* a VU draw on SCENE the model draws */
    uint8_t qual;   /* may move (rd_zhide.h: the order's rule); 2 before the raster: if
                      every triangle is proven to pass the alpha test */
    uint32_t maybe; /* its triangles not proven to write every fragment */
    uint8_t alpha;  /* qualifies with an alpha test (AFAIL KEEP) */
    uint64_t frags, pass;
    double zmin, zmax;
    int64_t bx0, by0, bx1, by1;
    RdZhideGeo geo;
} ZhL0Rec;

typedef struct ZhL0Walk {
    Zm *m;
    ZhL0Rec *rec;
    uint32_t n, cap;
    bool oom;
} ZhL0Walk;

static int l0Qualifies(const RdFrame *f, const RdCmd *c, const RdStateBlock *st, uint8_t *alpha)
{
    const uint32_t scene = RD_TARGET_SCENE + 1u;
    const RdTestState *t = &st->ds.test;
    const bool vu = c->type == RDC_MESH || c->type == RDC_SKINNED || c->type == RDC_GRID;
    const bool at = t->ate && t->atst != RD_ATST_ALWAYS;
    *alpha = at;
    if (!(vu && st->color == scene && st->depth == scene && t->zte &&
          (t->ztst == RD_ZTST_GEQUAL || t->ztst == RD_ZTST_GREATER) &&
          st->ds.zwrite == RD_ZWRITE_ON && !st->ds.abe && t->date == RD_DATE_OFF && st->aa1 == 0u &&
          st->ds.colorMask == 0xFu && st->ds.fbmsk == 0u)) {
        return false;
    }
    if (!at || t->afail == RD_AFAIL_KEEP || s_zhAssumePass) {
        return true; /* every fragment written whole, or not at all (or the test taken as passing) */
    }
    /* another AFAIL: only where the alpha test passes every As the draw gives */
    RdVuPayload p;
    if ((uint64_t)c->u[1] + sizeof(p) > f->payloadSize) {
        return false;
    }
    memcpy(&p, f->payload + c->u[1], sizeof(p));
    const RdAlphaSrc as = {.kind = RD_ALPHA_SRC_VU,
                           .prog = p.prog,
                           .cmdType = c->type,
                           .f = f,
                           .c = c,
                           .mesh = c->type == RDC_GRID ? NULL : rd__mesh_rec(c->u[0])};
    RdAlphaRange r = {0, 255};
    rd__alpha_range_of_draw(st, &as, &r);
    return alphaPasses(t->atst, t->aref, r.lo, r.hi) ? 1 : 2; /* 2: by its triangles */
}

/* one list 0 command into the bound, its fill counted where it is a VU draw on SCENE */
static void l0Draw(Zm *m, ZhL0Rec *r)
{
    const uint32_t scene = RD_TARGET_SCENE + 1u;
    const RdCmd *c = r->c;
    const RdStateBlock *st = &r->st;
    ZhL0Acc *a = m->acc;
    const bool vu = c->type == RDC_MESH || c->type == RDC_SKINNED || c->type == RDC_GRID;
    r->vu = vu && st->color == scene && st->depth == scene;
    if (!r->vu) {
        zhCmd(m, 0, r->idx, c, st);
        return;
    }
    const RdTestState *t = &st->ds.test;
    a->on = true;
    a->noWrite = st->ds.zwrite != RD_ZWRITE_ON;
    a->ztst = !t->zte ? (uint8_t)RD_ZTST_ALWAYS : t->ztst;
    a->dFrags = a->dPass = 0;
    a->trisMaybe = 0;
    memset(&a->geo, 0, sizeof(a->geo));
    a->zmin = 1e30;
    a->zmax = -1e30;
    a->bx0 = a->by0 = INT64_MAX;
    a->bx1 = a->by1 = INT64_MIN;
    if (a->noWrite) {
        zhVu(m, 1, c, st, NULL); /* drawn for its fill, the bound left */
    } else {
        zhCmd(m, 0, r->idx, c, st);
    }
    a->on = false;
    r->frags = a->dFrags;
    r->pass = a->dPass;
    r->maybe = a->trisMaybe;
    r->geo = a->geo;
    r->zmin = a->zmin;
    r->zmax = a->zmax;
    r->bx0 = a->bx0;
    r->by0 = a->by0;
    r->bx1 = a->bx1;
    r->by1 = a->by1;
}

static void l0Collect(void *user, int l, uint32_t idx, const RdCmd *c, const RdStateBlock *st)
{
    ZhL0Walk *w = user;
    if (l != 0 || w->oom || rd__cmd_is_state(c->type) || c->type == RDC_NOP) {
        return;
    }
    if (!zhide_grow((void **)&w->rec, &w->cap, w->n, sizeof(ZhL0Rec))) {
        w->oom = true;
        return;
    }
    ZhL0Rec *r = &w->rec[w->n++];
    memset(r, 0, sizeof(*r));
    r->c = c;
    r->st = *st;
    r->idx = idx;
    r->qual = (uint8_t)l0Qualifies(w->m->f, c, st, &r->alpha);
}

/* a pair that keeps its order: their boxes (2 texels wider) meet and their
   depth ranges (the culler's margin wider) meet */
static bool l0Conflict(const ZhL0Rec *a, const ZhL0Rec *b)
{
    if (!a->frags || !b->frags) {
        return false;
    }
    if (a->bx1 + 2 < b->bx0 || b->bx1 + 2 < a->bx0 || a->by1 + 2 < b->by0 || b->by1 + 2 < a->by0) {
        return false;
    }
    const double ma = 4096.0 + a->zmax / 131072.0 + 1.0, mb = 4096.0 + b->zmax / 131072.0 + 1.0;
    return !(a->zmin - ma > b->zmax + mb || b->zmin - mb > a->zmax + ma);
}

/* the order: each run of qualifying draws front to back (the greatest Z
   first) where exact (exact) or by depth alone (!exact); out the record
   indexes, moved the draws not at their place */
static uint32_t l0Order(const ZhL0Rec *rec, uint32_t n, bool exact, uint32_t *out, bool *done)
{
    uint32_t moved = 0, k = 0;
    for (uint32_t i = 0; i < n;) {
        if (!rec[i].qual) {
            out[k++] = i++;
            continue;
        }
        uint32_t j = i;
        while (j < n && rec[j].qual) {
            j++;
        }
        for (uint32_t q = i; q < j; q++) {
            done[q] = false;
        }
        for (uint32_t emitted = 0; emitted < j - i; emitted++) {
            int64_t best = -1;
            for (uint32_t q = i; q < j; q++) {
                if (done[q]) {
                    continue;
                }
                bool free_ = true;
                for (uint32_t e = i; exact && e < q && free_; e++) {
                    free_ = done[e] || !l0Conflict(&rec[e], &rec[q]);
                }
                const double zq = rec[q].frags ? rec[q].zmax : -1e30;
                if (free_ && (best < 0 || zq > (rec[best].frags ? rec[best].zmax : -1e30))) {
                    best = q;
                }
            }
            done[best] = true;
            moved += (uint32_t)best != i + emitted;
            out[k++] = (uint32_t)best;
        }
        i = j;
    }
    return moved;
}

static bool zhL0Run(const RdFrame *f, uint32_t w, uint32_t h, const uint8_t *cut, uint32_t cutN,
                    const RdZhideL0Opt *opt, RdZhideL0 *out);

bool rd_zhide_l0(const RdFrame *f, uint32_t w, uint32_t h, const uint8_t *cut, uint32_t cutN,
                 RdZhideL0 *out)
{
    return rd_zhide_l0_opt(f, w, h, cut, cutN, NULL, out);
}

bool rd_zhide_l0_opt(const RdFrame *f, uint32_t w, uint32_t h, const uint8_t *cut, uint32_t cutN,
                     const RdZhideL0Opt *opt, RdZhideL0 *out)
{
    s_zhAssumePass = opt && opt->assumePass;
    const bool ok = zhL0Run(f, w, h, cut, cutN, opt, out);
    s_zhAssumePass = false;
    return ok;
}

static bool zhL0Run(const RdFrame *f, uint32_t w, uint32_t h, const uint8_t *cut, uint32_t cutN,
                    const RdZhideL0Opt *opt, RdZhideL0 *out)
{
    memset(out, 0, sizeof(*out));
    if (!f || !f->gsW || !f->gsH || !w || !h) {
        return false;
    }
    RdZhideModel dummy;
    memset(&dummy, 0, sizeof(dummy));
    ZhL0Acc acc;
    memset(&acc, 0, sizeof(acc));
    Zm m;
    memset(&m, 0, sizeof(m));
    m.f = f;
    m.w = w;
    m.h = h;
    m.s = (double)h / (double)f->gsH;
    m.ox = 2048.0 - (double)w / m.s * 0.5;
    m.oy = 2048.0 - (double)f->gsH * 0.5;
    m.out = &dummy;
    m.acc = &acc;
    const size_t np = (size_t)w * h;
    m.lb = calloc(np, 4);
    m.er = calloc(np, 4);
    m.tmp = calloc(np, 4);
    ZhL0Walk wk = {.m = &m};
    bool ok = m.lb && m.er && m.tmp;
    if (ok) {
        rd__join_parts(f, (int)f->keep);
        RdStateBlock st = f->startState;
        rd__walk(f, (int)f->keep, &st, l0Collect, &wk);
        ok = !wk.oom;
    }
    uint32_t *ord = ok ? malloc((size_t)(wk.n ? wk.n : 1) * sizeof(uint32_t)) : NULL;
    bool *done = ok ? calloc(wk.n ? wk.n : 1, 1) : NULL;
    ok = ok && ord && done;
    /* three walks of list 0 alone: today's order, the exact front to back
       order, the order by depth alone */
    for (int pass = 0; ok && pass < 3; pass++) {
        memset(m.lb, 0, np * 4);
        m.nUse = 0;
        if (pass == 0) {
            for (uint32_t i = 0; i < wk.n; i++) {
                ord[i] = i;
            }
        } else {
            const uint32_t mv = l0Order(wk.rec, wk.n, pass == 1, ord, done);
            if (pass == 1) {
                out->movedExact = mv;
            } else {
                out->movedDepth = mv;
            }
        }
        acc.tris = acc.trisHidden = 0;
        acc.triHidFrags = 0;
        const bool counted = pass == 0 && opt && opt->frags && opt->pass;
        acc.pxFrags = counted ? opt->frags : NULL;
        acc.pxPass = counted ? opt->pass : NULL;
        uint64_t qPass = 0, allPass = 0;
        for (uint32_t k = 0; k < wk.n; k++) {
            ZhL0Rec *r = &wk.rec[ord[k]];
            l0Draw(&m, r);
            allPass += r->pass;
            qPass += r->qual == 1 ? r->pass : 0u;
            if (pass != 0 || !r->vu) {
                continue;
            }
            if (opt && opt->draw) {
                opt->draw(opt->user, r->c, &r->st, r->frags, r->pass);
            }
            if (opt && opt->geo) {
                opt->geo(opt->user, r->c, &r->geo);
            }
            out->draws++;
            out->frags += r->frags;
            if (r->frags) {
                out->zLo = out->frags == r->frags || r->zmin < out->zLo ? r->zmin : out->zLo;
                out->zHi = out->frags == r->frags || r->zmax > out->zHi ? r->zmax : out->zHi;
            }
            if (r->frags && !r->pass) {
                out->drawsHidden++;
                out->drawHidFrags += r->frags;
            }
            if (cut && r->idx < cutN && cut[r->idx]) {
                out->hizDraws++;
                out->hizFrags += r->frags;
            }
        }
        if (pass == 0) {
            /* a draw whose alpha test is proven by its triangles alone: movable
               where every triangle is proven (each writes every fragment) */
            qPass = 0;
            for (uint32_t k = 0; k < wk.n; k++) {
                ZhL0Rec *r = &wk.rec[k];
                r->qual = r->qual == 2 ? (uint8_t)(r->maybe == 0u) : r->qual;
                out->qualDraws += r->qual;
                out->qualAlpha += r->qual && r->alpha;
                out->qualFrags += r->qual ? r->frags : 0u;
                qPass += r->qual ? r->pass : 0u;
            }
            out->pass = allPass;
            out->qualPass = qPass;
            out->tris = acc.tris;
            out->trisHidden = acc.trisHidden;
            out->triHidFrags = acc.triHidFrags;
        } else if (pass == 1) {
            out->passExact = allPass;
            out->qualPassExact = qPass;
        } else {
            out->passDepth = allPass;
            out->qualPassDepth = qPass;
        }
    }
    out->stopped = dummy.stopped;
    out->sureWrites = dummy.sureWrites / 3u; /* three walks */
    out->mayWrites = dummy.mayWrites / 3u;
    out->sureTris = dummy.sureTris / 3u;
    out->cmds = wk.n;
    free(ord);
    free(done);
    free(wk.rec);
    free(m.lb);
    free(m.er);
    free(m.tmp);
    free(m.hid);
    free(m.use);
    return ok && !dummy.oom;
}
