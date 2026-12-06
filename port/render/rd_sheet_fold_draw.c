/* rd_sheet_fold_draw.c: a run of stacked additive sheets drawn as one draw
 * (rd_sheet_fold_draw.h says what and why). */
#include "rd_sheet_fold_draw.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_fog_ro.h" /* rd__fog_ro_open_for: SCENE's depth readable in the pass */
#include "rd_mesh.h"
#include "rd_replay.h"
#include "rd_sheet_price.h" /* the run finder (rd_sp_scan) */
#include "rd_thread.h"      /* rd__stats_here: the fold's draw counted */
#include "shaders_gen.h"    /* ico_find_shader */
#include "../shaders/shader_consts.h"
#include "vu1_ref/vu1_ref.h"

#define SFD_MODULE "sheet_fold_ps"

/* ------------------------------------------------------------ the pure part */

int rd_sfd_gate(uint32_t n, double sum, double uni, double tgt)
{
    return rd_sfd_gate_form(n, sum, uni, tgt, false);
}

int rd_sfd_gate_form(uint32_t n, double sum, double uni, double tgt, bool sabotage)
{
    if (n < RD_SFD_MIN_LAYERS) {
        return RD_SFD_WHY_LAYERS;
    }
    if (!(uni > 0.0) || (!sabotage && !(sum >= RD_SFD_OVERLAP * uni))) {
        return RD_SFD_WHY_OVERLAP;
    }
    if (!(tgt > 0.0) || !(uni * 2.0 >= tgt)) {
        return RD_SFD_WHY_UNION;
    }
    return RD_SFD_WHY_TAKEN;
}

const char *rd_sfd_why_text(int why)
{
    switch (why) {
    case RD_SFD_WHY_TAKEN:
        return "taken";
    case RD_SFD_WHY_LAYERS:
        return "fewer than 8 layers";
    case RD_SFD_WHY_OVERLAP:
        return "boxes under 4 times their union";
    case RD_SFD_WHY_UNION:
        return "union under half the target";
    default:
        return "?";
    }
}

static uint32_t fbits(double v)
{
    const float f = (float)v;
    uint32_t u;
    memcpy(&u, &f, 4);
    return u;
}

bool rd_sfd_tri(const double xy[3][2], const double v[3][6], uint32_t out[32])
{
    const double x1 = xy[1][0] - xy[0][0], y1 = xy[1][1] - xy[0][1];
    const double x2 = xy[2][0] - xy[0][0], y2 = xy[2][1] - xy[0][1];
    const double det = x1 * y2 - x2 * y1;
    if (!(fabs(det) > 0.0) || !isfinite(det)) {
        return false;
    }
    const double sg = det > 0.0 ? 1.0 : -1.0;
    memset(out, 0, 32 * sizeof(uint32_t));
    uint32_t tl = 0;
    for (int e = 0; e < 3; e++) {
        /* the edge from a to b, its coefficients from the corner of the
           lower index first so that the triangle across it (the same two
           corners) gets the exact negation */
        int a = e, b = (e + 1) % 3;
        const double *pa = xy[a], *pb = xy[b];
        const bool swap = pa[0] > pb[0] || (pa[0] == pb[0] && pa[1] > pb[1]);
        if (swap) {
            const double *t = pa;
            pa = pb;
            pb = t;
        }
        /* E(p) = (b - a) x (p - a), positive inside after the sign */
        double A = -(pb[1] - pa[1]), B = pb[0] - pa[0];
        double C = (pb[1] - pa[1]) * pa[0] - (pb[0] - pa[0]) * pa[1];
        const double s = swap ? -sg : sg;
        A *= s;
        B *= s;
        C *= s;
        /* the top-left rule (y down): a left edge (A > 0) or a top one */
        if (A > 0.0 || (A == 0.0 && B > 0.0)) {
            tl |= 1u << e;
        }
        out[4 * e + 0] = fbits(A);
        out[4 * e + 1] = fbits(B);
        out[4 * e + 2] = fbits(C);
    }
    out[3] = tl;
    /* the planes: value = a0 + gx x + gy y (x, y from the anchor) */
    double pl[6][3];
    for (int k = 0; k < 6; k++) {
        const double f1 = v[1][k] - v[0][k], f2 = v[2][k] - v[0][k];
        const double gx = (f1 * y2 - f2 * y1) / det;
        const double gy = (f2 * x1 - f1 * x2) / det;
        pl[k][0] = v[0][k] - gx * xy[0][0] - gy * xy[0][1];
        pl[k][1] = gx;
        pl[k][2] = gy;
    }
    for (int j = 0; j < 3; j++) {
        /* texels 3, 4, 5: colour a0 / gx / gy and S's */
        out[12 + 4 * j + 0] = fbits(pl[0][j]);
        out[12 + 4 * j + 1] = fbits(pl[1][j]);
        out[12 + 4 * j + 2] = fbits(pl[2][j]);
        out[12 + 4 * j + 3] = fbits(pl[3][j]);
    }
    /* texel 6: T a0 gx gy, Q a0; texel 7: Q gx gy */
    out[24] = fbits(pl[4][0]);
    out[25] = fbits(pl[4][1]);
    out[26] = fbits(pl[4][2]);
    out[27] = fbits(pl[5][0]);
    out[28] = fbits(pl[5][1]);
    out[29] = fbits(pl[5][2]);
    return true;
}

int rd_sfd_env(const char *env)
{
    const char *v = env ? env : getenv("ICO_RD_SHEET_FOLD");
    if (!v || !*v) {
        return -1;
    }
    if (strcmp(v, "0") == 0) {
        return 0;
    }
    if (strcmp(v, "1") == 0) {
        return 1;
    }
    if (strcmp(v, "held") == 0) {
        return 3;
    }
    return -1;
}

/* ------------------------------------------------ the renderer's part */

/* a member as the walk saw it */
typedef struct SfdMember {
    uint32_t idx;
    const RdCmd *c;
    RdStateBlock st;
    RdDrawState ds;
    uint32_t tex;
    uint8_t aa1;
} SfdMember;

/* what a member's alpha test leaves of it (sheet add's rule, rd_sheet_add.c
   noDepth): every pixel's colour written and no depth (SFD_A_COLOUR), or
   nothing written anywhere (SFD_A_NOTHING), or either per pixel (SFD_A_MIXED:
   not folded; SFD_A_DEPTH where it may write depth: the run refused, the
   later members test against it) */
enum { SFD_A_COLOUR = 0, SFD_A_NOTHING, SFD_A_MIXED, SFD_A_DEPTH };

static int alphaOf(const RdFrame *f, const SfdMember *m)
{
    const RdDrawState *d = &m->ds;
    const RdTestState *t = &d->test;
    const bool zw = d->zwrite != RD_ZWRITE_OFF;
    if (!t->ate || t->atst == RD_ATST_ALWAYS) {
        return zw ? SFD_A_DEPTH : SFD_A_COLOUR;
    }
    /* whether the test fails at every pixel, by the alpha plan's range */
    RdVuPayload p;
    memcpy(&p, f->payload + m->c->u[1], sizeof(p));
    const RdAlphaSrc src = {.kind = RD_ALPHA_SRC_VU,
                            .prog = p.prog,
                            .cmdType = m->c->type,
                            .f = f,
                            .c = m->c,
                            .mesh = rd__mesh_rec(m->c->u[0])};
    RdAlphaRange as;
    rd__alpha_range_of_draw(&m->st, &src, &as);
    const uint32_t lo = as.lo, hi = as.hi, ref = t->aref;
    bool fails = false;
    switch (t->atst) {
    case RD_ATST_NEVER:
        fails = true;
        break;
    case RD_ATST_LESS:
        fails = lo >= ref;
        break;
    case RD_ATST_LEQUAL:
        fails = lo > ref;
        break;
    case RD_ATST_EQUAL:
        fails = hi < ref || lo > ref;
        break;
    case RD_ATST_GEQUAL:
        fails = hi < ref;
        break;
    case RD_ATST_GREATER:
        fails = hi <= ref;
        break;
    case RD_ATST_NOTEQUAL:
        fails = lo == ref && hi == ref;
        break;
    default:
        break;
    }
    switch (t->afail) {
    case RD_AFAIL_FB_ONLY:
    case RD_AFAIL_RGB_ONLY:
        /* the colour written at every pixel; the depth by the passing ones */
        return !zw || fails ? SFD_A_COLOUR : SFD_A_DEPTH;
    case RD_AFAIL_KEEP:
        return fails ? SFD_A_NOTHING : zw ? SFD_A_DEPTH : SFD_A_MIXED;
    default:
        return SFD_A_DEPTH; /* ZB_ONLY: the depth written where it fails */
    }
}

/* refusals counted for the 10 s line (a run's, by reason) */
enum {
    SFD_R_NO_RUN = 0,
    SFD_R_GATE_LAYERS,
    SFD_R_GATE_OVERLAP,
    SFD_R_GATE_UNION,
    SFD_R_TEXTURE,
    SFD_R_PASS,
    SFD_R_DEPTH,
    SFD_R_COUNT
};

static const char *const k_refusal[SFD_R_COUNT] = {
    [SFD_R_NO_RUN] = "no run",
    [SFD_R_GATE_LAYERS] = "under 8 layers",
    [SFD_R_GATE_OVERLAP] = "boxes under 4 x union",
    [SFD_R_GATE_UNION] = "union under half",
    [SFD_R_TEXTURE] = "texture or sampler",
    [SFD_R_PASS] = "not in the fog's read-only pass",
    [SFD_R_DEPTH] = "a member writes depth",
};

static struct {
    int env;   /* rd_sfd_env, read once (-2 not yet) */
    int force; /* the bench's: 1, 0, -1 none */
    /* the table on the CPU and its texture */
    uint32_t *table;
    RhiTexture tex;
    RhiState texState;
    uint32_t rows; /* rows the plan wrote */
    bool pending;  /* planned, not uploaded yet */
    /* the plan (valid for the replay `replay` - 1) */
    uint32_t replay;
    int list;
    uint32_t count; /* the list's command count */
    uint32_t n;     /* folded members (layers) */
    uint32_t idx[RD_SFD_MAX_LAYERS];
    uint32_t members; /* the run's members */
    uint32_t first, last;
    uint32_t texId;
    uint8_t mag, min, wrapS, wrapT;
    uint32_t tilesX, tilesY;
    double grid[3]; /* the mask's origin (GS) and tile */
    double box[4];  /* the union box */
    double sum, uni;
    double visit; /* the layers a pixel's tile names, the union's mean */
    /* the replay's draw */
    uint32_t drawnAt; /* replay + 1 the fold was decided in */
    bool drawOk;
    bool began;      /* the fold's read-only pass begun for it (not the fog's) */
    uint32_t levels; /* the last fold's texture levels and sampler set */
    int set;
    /* the 10 s line's counts */
    uint64_t folded, foldedMembers, refused[SFD_R_COUNT], left;
    bool said;
    uint64_t foldedAll; /* every fold drawn (the self-test's count) */
    int test;           /* the self-test: 1 passed, 0 failed, -1 not run */
} s_sfd = {.env = -2, .force = -1, .list = -1, .test = -1};

/* a refusal counted, said once a run by reason */
static void refuse(int k, const char *what)
{
    static uint32_t said;
    s_sfd.refused[k]++;
    if (!((said >> k) & 1u)) {
        said |= 1u << k;
        rd__log("sheet fold: a run drawn as today: %s (%s; said once a run by reason)",
                k_refusal[k], what);
    }
}

static int envOf(void)
{
    if (s_sfd.env == -2) {
        s_sfd.env = rd_sfd_env(NULL);
    }
    return s_sfd.env;
}

void rd__sfd_force(int v)
{
    s_sfd.force = v < 0 ? -1 : v != 0;
}

bool rd__sfd_on(void)
{
    if (s_sfd.force >= 0) {
        return s_sfd.force == 1;
    }
    const int e = envOf();
    if (e == 0 || e == 3) {
        return false;
    }
    if (e == 1) {
        return true;
    }
    /* the default: a release candidate's, behind its start-up self-test
       (held: the same in any build, for the tests) */
    return (RD_SHEET_FOLD_DEFAULT || e == 3) && s_sfd.test == 1;
}

bool rd__sfd_held(void)
{
    const int e = envOf();
    return s_sfd.force < 0 && (RD_SHEET_FOLD_DEFAULT || e == 3) && e != 0 && e != 1 &&
           s_sfd.test != 1;
}

void rd__sfd_verdict(int verdict, const char *words)
{
    s_sfd.test = verdict;
    rd__log("sheet fold: a run of stacked additive sheets drawn as one draw (sheet_fold_ps): %s "
            "(self-test %s)",
            verdict == 1   ? "on"
            : verdict == 0 ? "off for the run"
                           : "held, tried again at the next start",
            words);
}

uint64_t rd__sfd_folded_count(void)
{
    return s_sfd.foldedAll;
}

void rd__sfd_last_form(bool *began, uint32_t *levels, const char **sampler)
{
    *began = s_sfd.began;
    *levels = s_sfd.levels;
    *sampler = s_sfd.set == 2 ? "anisotropic" : s_sfd.set ? "trilinear" : "one-level";
}

const char *rd__sfd_fs_name(int fs)
{
    return fs == RD_FS_ADR_FOLD ? SFD_MODULE : NULL;
}

void rd__sfd_shutdown(void)
{
    if (g_rd.fs[RD_FS_ADR_FOLD].id && g_rd.hasDevice) {
        rhi_destroy_shader(g_rd.fs[RD_FS_ADR_FOLD]);
    }
    g_rd.fs[RD_FS_ADR_FOLD] = (RhiShader){0};
    if (s_sfd.tex.id && g_rd.hasDevice) {
        rhi_destroy_texture(s_sfd.tex);
    }
    s_sfd.tex = (RhiTexture){0};
    free(s_sfd.table);
    s_sfd.table = NULL;
}

/* the walk: the run found, then its members' states */
typedef struct SfdWalk {
    RdSpScan scan;
    int list;
    uint32_t first, last, n;
    SfdMember m[RD_SFD_MAX_LAYERS];
} SfdWalk;

static void scanFn(void *user, int l, uint32_t i, const RdCmd *c, const RdStateBlock *st)
{
    rd_sp_scan_cmd(&((SfdWalk *)user)->scan, l, i, c, st);
}

static void memberFn(void *user, int l, uint32_t i, const RdCmd *c, const RdStateBlock *st)
{
    SfdWalk *w = user;
    if (l != w->list || i < w->first || i > w->last || c->type != RDC_MESH ||
        w->n >= RD_SFD_MAX_LAYERS) {
        return;
    }
    SfdMember *m = &w->m[w->n++];
    m->idx = i;
    m->c = c;
    m->st = *st;
    m->ds = st->ds;
    m->tex = st->tex;
    m->aa1 = st->aa1;
}

static float sfdRcp(float x)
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

static int32_t sfdFtoi4(float x)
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

/* vu_rgba's byte of a colour float (ftoi0, the low byte) */
static double sfdColour(float x)
{
    if (isnan(x)) {
        return 0.0;
    }
    const int32_t r = x >= 2147483648.0f ? INT32_MAX : x <= -2147483648.0f ? INT32_MIN : (int32_t)x;
    return (double)((uint32_t)r & 255u);
}

typedef struct SfdVtx {
    double gx, gy; /* GS pixels (the 12.4 grid) */
    uint32_t gz;
    double val[6]; /* R G B, S T Q (vu_prelit_vertex's) */
    bool ok;
} SfdVtx;

/* member m's layer into row `row` of the table: false where it cannot be
   folded (drawn as today) */
static bool layerOf(const RdFrame *f, const SfdMember *m, uint32_t row, double box[4])
{
    const RdCmd *c = m->c;
    const RdDrawState *d = &m->ds;
    if ((d->colorMask & 7u) != 7u || d->fbmsk != 0u || m->aa1 ||
        (d->test.ztst != RD_ZTST_ALWAYS && d->test.ztst != RD_ZTST_GEQUAL &&
         d->test.ztst != RD_ZTST_GREATER) ||
        (d->texFn != RD_TEXFN_MODULATE && d->texFn != RD_TEXFN_DECAL)) {
        return false;
    }
    RdVuPayload p;
    if ((uint64_t)c->u[1] + sizeof(p) + sizeof(RdVuBlock) > f->payloadSize) {
        return false;
    }
    memcpy(&p, f->payload + c->u[1], sizeof(p));
    const RdMeshRec *mr = rd__mesh_rec(c->u[0]);
    if (!mr || !mr->stream || !mr->vu || mr->batchCount == 0 || p.prog != RD_PROG_PRELIT ||
        mr->qwPerVertex != RD_VU_QW_PRELIT || c->b[2] == RD_VU_CLIP_SCISSOR) {
        return false;
    }
    const float (*mem)[4] = (const float (*)[4])(const void *)(f->payload + c->u[1] + sizeof(p));
    static const float bones[4][4];
    const uint32_t nv = mr->vertexCount, qpv = mr->qwPerVertex;
    uint32_t last = p.firstBatch + p.batchCount;
    if (last > mr->batchCount || p.batchCount == 0) {
        last = mr->batchCount;
    }
    if (p.firstBatch >= last || nv < 3u) {
        return false;
    }
    const RdVuBatchRec *b0 = &mr->batches[p.firstBatch], *b1 = &mr->batches[last - 1];
    const uint32_t end = rd__vu_sheet_end(mr, b1->firstIndex + b1->indexCount, rd__vu_extended());
    const uint32_t nt = end > b0->firstIndex ? (end - b0->firstIndex) / 3 : 0;
    uint32_t *rowp = s_sfd.table + (size_t)row * RD_SFD_TABLE_W * 4u;
    memset(rowp, 0, (size_t)RD_SFD_TABLE_W * 16u);
    uint32_t tris = 0, gz = 0;
    bool haveZ = false, haveAnchor = false;
    double ax = 0.0, ay = 0.0;
    box[0] = box[1] = 1e30;
    box[2] = box[3] = -1e30;
    for (uint32_t i = 0; i < nt && b0->firstIndex + 3 * i < mr->indexCount; i++) {
        const uint32_t k = (mr->index[b0->firstIndex + 3 * i] & ICO_VU_INDEX_MASK) >> 2;
        if (k < 2 || k >= nv || (rd__mesh_kick_mark(mr, k) & ICO_VU_MARK_HIDE)) {
            continue;
        }
        SfdVtx v[3];
        for (int e = 0; e < 3; e++) {
            const float (*q)[4] =
                (const float (*)[4])(mr->stream + (size_t)(k - 2u + (uint32_t)e) * qpv);
            float h[4], lo[4], hi[4];
            vu1ref_region_position(VU1REF_CARD_NORMAL, mem, bones, q, h, lo, hi);
            const float r = sfdRcp(h[3]);
            const int32_t gx = sfdFtoi4(h[0] * r), gy = sfdFtoi4(h[1] * r),
                          gzi = sfdFtoi4(h[2] * r);
            v[e].ok = h[3] > 0.0f && gzi >= 0 && gzi != INT32_MAX && gx >= 0 && gx <= 65535 &&
                      gy >= 0 && gy <= 65535;
            v[e].gx = gx / 16.0;
            v[e].gy = gy / 16.0;
            v[e].gz = (uint32_t)gzi;
            /* vu_prelit_vertex: STQ = (ST + (mem[2].xy, 0)) * q, q = 1 / w */
            const float s = (q[1][0] + mem[2][0]) * r, t = (q[1][1] + mem[2][1]) * r,
                        qq = (q[1][2] + 0.0f) * r;
            v[e].val[0] = sfdColour(q[2][0]);
            v[e].val[1] = sfdColour(q[2][1]);
            v[e].val[2] = sfdColour(q[2][2]);
            v[e].val[3] = s;
            v[e].val[4] = t;
            v[e].val[5] = qq;
        }
        if (!v[0].ok || !v[1].ok || !v[2].ok) {
            return false; /* a corner the GPU clips: the member drawn as today */
        }
        for (int e = 0; e < 3; e++) {
            if (!haveZ) {
                gz = v[e].gz;
                haveZ = true;
            } else if (v[e].gz != gz) {
                return false; /* one Z a layer */
            }
        }
        if (tris >= RD_SFD_MAX_TRIS) {
            return false;
        }
        if (!haveAnchor) {
            ax = v[0].gx;
            ay = v[0].gy;
            haveAnchor = true;
        }
        double xy[3][2], val[3][6];
        for (int e = 0; e < 3; e++) {
            xy[e][0] = v[e].gx - ax;
            xy[e][1] = v[e].gy - ay;
            memcpy(val[e], v[e].val, sizeof(val[e]));
        }
        if (!rd_sfd_tri(xy, (const double (*)[6])val,
                        rowp + (RD_SFD_HEAD_TEXELS + tris * RD_SFD_TRI_TEXELS) * 4u)) {
            continue; /* no area: no pixel */
        }
        tris++;
        for (int e = 0; e < 3; e++) {
            box[0] = fmin(box[0], v[e].gx);
            box[1] = fmin(box[1], v[e].gy);
            box[2] = fmax(box[2], v[e].gx);
            box[3] = fmax(box[3], v[e].gy);
        }
    }
    if (tris == 0) {
        return false;
    }
    rowp[0] = tris;
    rowp[1] = gz;
    rowp[2] = (uint32_t)d->blendFix | (uint32_t)d->test.ztst << 8 |
              (d->texFn == RD_TEXFN_DECAL ? 0x1000u : 0u);
    rowp[3] = fbits(ax);
    rowp[4] = fbits(box[0]);
    rowp[5] = fbits(box[1]);
    rowp[6] = fbits(box[2]);
    rowp[7] = fbits(box[3]);
    rowp[8] = fbits(ay);
    return true;
}

bool rd__sfd_frame_has(const RdFrame *f)
{
    if (!f || !g_rd.hasDevice) {
        return false;
    }
    SfdWalk *w = calloc(1, sizeof(*w));
    if (!w) {
        return false;
    }
    rd_sp_scan_reset(&w->scan, rd_target(RD_TARGET_SCENE).id);
    RdStateBlock st = f->startState;
    rd__walk(f, (int)f->keep, &st, scanFn, w);
    const bool has = rd_sp_scan_end(&w->scan) && w->scan.bestList >= 0;
    free(w);
    return has;
}

uint64_t rd__sfd_ring_bytes(const RdFrame *f, int keep)
{
    s_sfd.pending = false;
    s_sfd.replay = 0;
    s_sfd.list = -1;
    s_sfd.n = 0;
    /* planned where on, and for the bench's off row (its members counted) */
    if (!f || !g_rd.hasDevice || (!rd__sfd_on() && s_sfd.force != 0)) {
        return 0;
    }
    if (!ico_find_shader(SFD_MODULE) || !g_rd.layoutTex3.id) {
        refuse(SFD_R_PASS, "no sheet_fold_ps module or no group of three textures");
        return 0;
    }
    SfdWalk *w = calloc(1, sizeof(*w));
    if (!w) {
        return 0;
    }
    rd_sp_scan_reset(&w->scan, rd_target(RD_TARGET_SCENE).id);
    RdStateBlock st = f->startState;
    rd__walk(f, keep, &st, scanFn, w);
    if (!rd_sp_scan_end(&w->scan) || w->scan.bestList < 0) {
        refuse(SFD_R_NO_RUN, "no run of 4 stacked sheets in lists 4-6");
        free(w);
        return 0;
    }
    w->list = w->scan.bestList;
    w->first = w->scan.bestFirst;
    w->last = w->scan.bestLast;
    st = f->startState;
    rd__walk(f, keep, &st, memberFn, w);
    if (!s_sfd.table) {
        s_sfd.table = calloc((size_t)RD_SFD_TABLE_W * RD_SFD_TABLE_H * 4u, sizeof(uint32_t));
        if (!s_sfd.table) {
            free(w);
            return 0;
        }
    }
    /* the run's texture and sampler (the first member's): a game image, its
       level 0 alone or with the chain the Enhanced filter generates from it
       (rd_upload.c texLevels; the fold's tap takes the member's level,
       foldDraw); not a pack's replacement, the TIM2's own levels, or the
       Original preset's GS levels (rd_replay.c drawGsLevels) */
    const SfdMember *m0 = &w->m[0];
    const RdTexRec *t = rd__tex_rec(m0->tex);
    if (!t || t->kind != RD_TEXKIND_IMAGE || t->gsLevels > 1u || t->replacement ||
        (t->mipLevels > 1u && g_rd.settings.preset == RD_PRESET_ORIGINAL)) {
        refuse(SFD_R_TEXTURE, "the run's texture is not a game image with its level 0 alone or "
                              "the Enhanced filter's chain");
        free(w);
        return 0;
    }
    /* the layers (members past 32 drawn as today) */
    const RdTargetRec *sc = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    const double tw = sc ? (double)sc->w : 640.0, th = sc ? (double)sc->h : 448.0;
    const double clip[4] = {2048.0 - tw * 0.5, 2048.0 - th * 0.5, 2048.0 + tw * 0.5,
                            2048.0 + th * 0.5};
    double boxes[RD_SFD_MAX_LAYERS][4];
    double uni[4] = {1e30, 1e30, -1e30, -1e30}, sum = 0.0;
    uint32_t n = 0;
    bool depthWriter = false;
    for (uint32_t k = 0; k < w->n; k++) {
        const SfdMember *m = &w->m[k];
        if (m->tex != m0->tex || m->ds.magFilter != m0->ds.magFilter ||
            m->ds.minFilter != m0->ds.minFilter || m->ds.wrap.s != m0->ds.wrap.s ||
            m->ds.wrap.t != m0->ds.wrap.t) {
            continue;
        }
        const int a = alphaOf(f, m);
        if (a == SFD_A_DEPTH) {
            n = 0; /* a member may write depth: the run as today */
            depthWriter = true;
            break;
        }
        if (a != SFD_A_COLOUR) {
            continue; /* drawn as today (nothing written, or by pixel) */
        }
        double b[4];
        if (!layerOf(f, m, n, b)) {
            continue;
        }
        for (int e = 0; e < 4; e++) {
            boxes[n][e] = b[e];
        }
        const double cw = fmin(b[2], clip[2]) - fmax(b[0], clip[0]);
        const double ch = fmin(b[3], clip[3]) - fmax(b[1], clip[1]);
        sum += cw > 0.0 && ch > 0.0 ? cw * ch : 0.0;
        uni[0] = fmin(uni[0], fmax(b[0], clip[0]));
        uni[1] = fmin(uni[1], fmax(b[1], clip[1]));
        uni[2] = fmax(uni[2], fmin(b[2], clip[2]));
        uni[3] = fmax(uni[3], fmin(b[3], clip[3]));
        s_sfd.idx[n] = m->idx;
        n++;
    }
    if (depthWriter) {
        refuse(SFD_R_DEPTH, "a member's Z write is on where its alpha test may pass");
        free(w);
        return 0;
    }
    /* the mask's grid over the union box (clipped to the target), and the
       union's area as the tiles any layer's box touches.  sheet_fold_ps reads
       the tile of a pixel's 2 x 2 quad's first texel (its implicit tap's
       flow the quad's): each box is widened up and left by two texels for
       it in the mask (and the grid's origin with it), not in the gate */
    const double dx = sc && sc->sx > 0.0f ? 2.0 / sc->sx : 2.0;
    const double dy = sc && sc->sy > 0.0f ? 2.0 / sc->sy : 2.0;
    uni[0] = fmax(uni[0] - dx, clip[0]);
    uni[1] = fmax(uni[1] - dy, clip[1]);
    double tile = RD_SFD_TILE_GS;
    const double uw = uni[2] - uni[0], uh = uni[3] - uni[1];
    if (n && uw > 0.0 && uh > 0.0) {
        while (ceil(uw / tile) > (double)RD_SFD_TABLE_W || ceil(uh / tile) > RD_SFD_MAX_TILE_ROWS) {
            tile *= 2.0;
        }
    }
    const uint32_t tx = n && uw > 0.0 ? (uint32_t)ceil(uw / tile) : 0u;
    const uint32_t ty = n && uh > 0.0 ? (uint32_t)ceil(uh / tile) : 0u;
    uint32_t *mask = s_sfd.table + (size_t)RD_SFD_MAX_LAYERS * RD_SFD_TABLE_W * 4u;
    memset(mask, 0, (size_t)RD_SFD_MAX_TILE_ROWS * RD_SFD_TABLE_W * 16u);
    double uniArea = 0.0, visit = 0.0;
    for (uint32_t y = 0; y < ty; y++) {
        for (uint32_t x = 0; x < tx; x++) {
            const double x0 = uni[0] + x * tile, y0 = uni[1] + y * tile;
            uint32_t bits = 0, wide = 0;
            for (uint32_t l = 0; l < n; l++) {
                if (boxes[l][2] >= x0 && boxes[l][3] >= y0) {
                    bits |= (uint32_t)(boxes[l][0] <= x0 + tile && boxes[l][1] <= y0 + tile) << l;
                    wide |=
                        (uint32_t)(boxes[l][0] - dx <= x0 + tile && boxes[l][1] - dy <= y0 + tile)
                        << l;
                }
            }
            mask[((size_t)y * RD_SFD_TABLE_W + x) * 4u] = wide;
            if (bits) {
                const double a = fmin(tile, uni[2] - x0) * fmin(tile, uni[3] - y0);
                uniArea += a;
                visit += a * (double)__builtin_popcount(bits);
            }
        }
    }
    const int why = rd_sfd_gate(n, sum, uniArea, tw * th);
    s_sfd.sum = sum;
    s_sfd.uni = uniArea;
    s_sfd.visit = uniArea > 0.0 ? visit / uniArea : 0.0;
    s_sfd.members = w->scan.bestN;
    s_sfd.first = w->first;
    s_sfd.last = w->last;
    if (why != RD_SFD_WHY_TAKEN) {
        refuse(why == RD_SFD_WHY_LAYERS    ? SFD_R_GATE_LAYERS
               : why == RD_SFD_WHY_OVERLAP ? SFD_R_GATE_OVERLAP
                                           : SFD_R_GATE_UNION,
               rd_sfd_why_text(why));
        free(w);
        return 0;
    }
    s_sfd.list = w->list;
    s_sfd.count = f->lists[w->list].count;
    s_sfd.n = n;
    s_sfd.texId = m0->tex;
    s_sfd.mag = m0->ds.magFilter;
    s_sfd.min = m0->ds.minFilter;
    s_sfd.wrapS = m0->ds.wrap.s;
    s_sfd.wrapT = m0->ds.wrap.t;
    s_sfd.tilesX = tx;
    s_sfd.tilesY = ty;
    s_sfd.grid[0] = uni[0];
    s_sfd.grid[1] = uni[1];
    s_sfd.grid[2] = tile;
    memcpy(s_sfd.box, uni, sizeof(uni));
    s_sfd.rows = RD_SFD_MAX_LAYERS + ty;
    s_sfd.pending = true;
    s_sfd.replay = g_rd.replayCounter + 1u;
    free(w);
    const RhiLimits *lim = rhi_limits();
    const uint64_t pa = lim->copyRowPitchAlign ? lim->copyRowPitchAlign : 1u;
    const uint64_t pitch = ((uint64_t)RD_SFD_TABLE_W * 16u + pa - 1u) / pa * pa;
    return pitch * s_sfd.rows + (lim->copyOffsetAlign ? lim->copyOffsetAlign : 16u) + 16u;
}

void rd__sfd_upload(void)
{
    if (!s_sfd.pending || !g_rd.hasDevice) {
        return;
    }
    s_sfd.pending = false;
    if (!s_sfd.tex.id) {
        s_sfd.tex = rhi_create_texture(
            &(RhiTextureDesc){RD_SFD_TABLE_W, RD_SFD_TABLE_H, 1, RHI_FMT_RGBA32_UINT,
                              RHI_TEX_SAMPLED | RHI_TEX_COPY_DST, "rd sheet fold table", 0});
        s_sfd.texState = RHI_STATE_UNDEFINED;
        if (!s_sfd.tex.id) {
            s_sfd.replay = 0;
            return;
        }
    }
    const RhiLimits *lim = rhi_limits();
    const uint64_t pa = lim->copyRowPitchAlign ? lim->copyRowPitchAlign : 1u;
    const uint64_t pitch = ((uint64_t)RD_SFD_TABLE_W * 16u + pa - 1u) / pa * pa;
    const uint64_t oa = lim->copyOffsetAlign ? lim->copyOffsetAlign : 16u;
    const uint64_t off = rd__ring_alloc(pitch * s_sfd.rows, oa > 16u ? oa : 16u);
    if (off == ~0ull) {
        s_sfd.replay = 0; /* the ring full: drawn as today */
        return;
    }
    uint8_t *p = g_rd.ringMap[rd__ring_slot()] + off;
    for (uint32_t y = 0; y < s_sfd.rows; y++) {
        memcpy(p + (size_t)y * pitch, s_sfd.table + (size_t)y * RD_SFD_TABLE_W * 4u,
               (size_t)RD_SFD_TABLE_W * 16u);
    }
    const RhiCommandList cl = rd__replay_cl();
    rd__transition(cl, s_sfd.tex, &s_sfd.texState, RHI_STATE_COPY_DST);
    rhi_cmd_copy_buffer_to_texture(cl, g_rd.ring[rd__ring_slot()], off, (uint32_t)pitch, s_sfd.tex,
                                   0, (RhiRect){0, 0, RD_SFD_TABLE_W, s_sfd.rows});
    rd__transition(cl, s_sfd.tex, &s_sfd.texState, RHI_STATE_SHADER_READ);
}

/* the members' sampler (rd_replay.c texSampler for a game image): with
   the Enhanced filter on and the texture's generated chain, a linear
   minification samples trilinear (anisotropic under that option) over the
   chain; else the one-level sampler.  sheet_fold_ps taps it by SampleGrad
   with the member's footprint, so the level and filter are the member's */
static RhiSampler foldSampler(const RdTexRec *t)
{
    int i =
        (s_sfd.mag ? 1 : 0) | (s_sfd.min ? 2 : 0) | (s_sfd.wrapS ? 4 : 0) | (s_sfd.wrapT ? 8 : 0);
    s_sfd.set = 0;
    if (t->mipLevels > 1u && s_sfd.min == RD_FILTER_LINEAR && g_rd.filterUpgrade) {
        s_sfd.set =
            g_rd.filterUpgrade >= RD_FILTER_UPGRADE_ANISOTROPIC ? 2 : RD_SAMPLER_SET_MIP_LINEAR;
    }
    return g_rd.samplers[i + RD_SAMPLER_COUNT * s_sfd.set];
}

/* the fold's draw at the first folded member (r in its pass): false where
   it cannot be made (the run then drawn as today) */
static bool foldDraw(Replay *r)
{
    RdTargetRec *sc = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    if (!sc || !sc->color.id || r->st.color != rd_target(RD_TARGET_SCENE).id || !r->st.depth ||
        !sc->withDepth || !sc->depth.id || g_rd.passSamples > 1 ||
        g_rd.dstMode != RD_BLEND_EXACT_OFF) {
        refuse(SFD_R_PASS, "the member's target is not SCENE with its depth, or multisampled, or "
                           "the exact blend");
        return false;
    }
    const RdTexRec *t = rd__tex_rec(s_sfd.texId);
    if (!t || t->kind != RD_TEXKIND_IMAGE || !t->rhi.id || t->state != RHI_STATE_SHADER_READ ||
        s_sfd.texState != RHI_STATE_SHADER_READ) {
        refuse(SFD_R_TEXTURE, "the run's texture or the table not ready to sample");
        return false;
    }
    rd__replay_vu_flush(r); /* the merge's open run before the fold */
    DrawSetup ds;
    memset(&ds, 0, sizeof(ds));
    ds.tc = sc;
    ds.tdId = r->st.depth;
    ds.depthFmt = RHI_FMT_D32F_S8;
    ds.tex = ds.dateTex = g_rd.dummy;
    ds.tw = sc->tw;
    ds.th = sc->th;
    ds.screenCopy = 1;
    /* the fog's read-only depth pass open here, or one begun for the fold:
       the open pass ended and the next begun with SCENE's depth bound
       read-only (rd_fog_ro.c's "here" form, as doFog takes it); the draws
       after the run stay in it until one that writes the depth ends it */
    bool began = false;
    if (!(r->passOpen && rd__fog_ro_open_for(r))) {
        if (!rd__fog_ro_here(sc, sc, r->st.depth)) {
            refuse(SFD_R_PASS, "the fog's read-only depth pass is not open and cannot be begun "
                               "here (rd_fog_ro.c refused it)");
            return false;
        }
        rd__replay_end_pass(r);
        began = true;
    }
    if (!rd__replay_bind_draw(r, &ds).id || !r->passOpen || !rd__fog_ro_open_for(r)) {
        refuse(SFD_R_PASS, began ? "the read-only pass begun for the fold did not open"
                                 : "the pass at the first member is not the fog's read-only "
                                   "depth pass");
        return false;
    }
    if (!g_rd.fs[RD_FS_ADR_FOLD].id) {
        g_rd.fs[RD_FS_ADR_FOLD] = rd__make_shader(SFD_MODULE); /* at the first fold draw */
    }
    RdPipeKeyInt key = rd__post_key(RD_VS_FX_RECT, RD_FS_ADR_FOLD, sc->format);
    key.depthFmt = (uint8_t)RHI_FMT_D32F_S8;
    key.gs.ztst = RD_ZTST_ALWAYS;
    key.gs.zwrite = RD_ZWRITE_OFF;
    key.gs.blend = RD_BLEND_CS_FIX_ADD_CD; /* ONE / ONE: the sum added to SCENE */
    key.gs.nodual = 0;
    const RhiPipeline pipe = g_rd.fs[RD_FS_ADR_FOLD].id ? rd__get_pipeline(&key) : (RhiPipeline){0};
    if (!pipe.id) {
        refuse(SFD_R_PASS, "the fold's module or pipeline not made");
        return false;
    }
    RhiBinding b[4];
    memset(b, 0, sizeof(b));
    b[0].slot = 1;
    b[0].type = RHI_BIND_SAMPLED_TEXTURE;
    b[0].texture = t->rhi;
    b[0].aspect = RHI_ASPECT_COLOR;
    b[1].slot = 1;
    b[1].type = RHI_BIND_SAMPLER;
    b[1].sampler = foldSampler(t);
    b[2].slot = 2;
    b[2].type = RHI_BIND_SAMPLED_TEXTURE;
    b[2].texture = sc->depth;
    b[2].aspect = RHI_ASPECT_DEPTH;
    b[3].slot = 3;
    b[3].type = RHI_BIND_SAMPLED_TEXTURE;
    b[3].texture = s_sfd.tex;
    b[3].aspect = RHI_ASPECT_COLOR;
    const RhiBindGroup g2 = rd__replay_bind_group(g_rd.layoutTex3, b, 4);
    if (!g2.id) {
        refuse(SFD_R_PASS, "its texture group not made");
        return false;
    }
    const RhiCommandList cl = rd__replay_cl();
    IcoDrawCB cb;
    memset(&cb, 0, sizeof(cb)); /* GS Z 0: the fullscreen triangle at depth 0.0, test ALWAYS */
    cb.mode[0] = s_sfd.n;
    cb.mode[1] = s_sfd.tilesX;
    cb.mode[2] = RD_SFD_MAX_LAYERS;
    cb.param[0] = (float)s_sfd.grid[0];
    cb.param[1] = (float)s_sfd.grid[1];
    cb.param[2] = (float)(1.0 / s_sfd.grid[2]);
    cb.param[3] = (float)s_sfd.tilesY;
    rd__set_pipeline(cl, pipe, &key);
    rd__bind_uniform(cl, 0, r->frameBG);
    rd__bind_uniform(cl, 1, rd__draw_group(&cb));
    rhi_cmd_set_bind_group(cl, 2, g2);
    rd__replay_draw(cl, 3, 0, 1);
    rd__stats_here()->draws++;
    s_sfd.began = began;
    s_sfd.levels = t->mipLevels;
    return true;
}

bool rd__sfd_vu(Replay *r, const RdFrame *f, const RdCmd *c)
{
    if (s_sfd.list < 0 || s_sfd.replay != g_rd.replayCounter + 1u || !f ||
        f->lists[s_sfd.list].count != s_sfd.count) {
        return false;
    }
    const RdCmd *base = f->lists[s_sfd.list].cmds;
    if (c < base || c >= base + s_sfd.count) {
        return false;
    }
    const uint32_t i = (uint32_t)(c - base);
    bool member = false;
    for (uint32_t k = 0; k < s_sfd.n && !member; k++) {
        member = s_sfd.idx[k] == i;
    }
    if (!member) {
        return false;
    }
    if (s_sfd.force == 0) {
        g_rdPerf.rowReplaced++; /* the bench's off row: the member drawn as today, counted */
        return false;
    }
    if (s_sfd.drawnAt != s_sfd.replay) {
        s_sfd.drawnAt = s_sfd.replay;
        s_sfd.drawOk = foldDraw(r);
        if (s_sfd.drawOk) {
            s_sfd.folded++;
            s_sfd.foldedAll++;
            s_sfd.foldedMembers += s_sfd.n;
            if (!s_sfd.said) {
                s_sfd.said = true;
                rd__log(
                    "sheet fold: the run %d:%u..%u (%u sheets, %u folded) drawn as one draw "
                    "through %s in %s: boxes %.0f GS px^2, union "
                    "%.0f (%.2f x), mask %ux%u tiles of %.0f GS px naming %.2f layers a pixel (reported once "
                    "a run)",
                    s_sfd.list, s_sfd.first, s_sfd.last, s_sfd.members, s_sfd.n, SFD_MODULE,
                    s_sfd.began ? "a read-only depth pass begun for it"
                                : "the fog's read-only depth pass",
                    s_sfd.sum, s_sfd.uni, s_sfd.uni > 0.0 ? s_sfd.sum / s_sfd.uni : 0.0,
                    s_sfd.tilesX, s_sfd.tilesY, s_sfd.grid[2], s_sfd.visit);
            }
        }
    }
    if (!s_sfd.drawOk) {
        return false;
    }
    if (s_sfd.force >= 0) {
        g_rdPerf.rowReplaced++; /* the bench's count of the members folded */
    }
    return true;
}

void rd__sfd_line(void)
{
    uint64_t any = s_sfd.folded;
    for (int k = 0; k < SFD_R_COUNT; k++) {
        any += s_sfd.refused[k];
    }
    if (!any) {
        return;
    }
    char words[400];
    int n = 0;
    words[0] = '\0';
    for (int k = 0; k < SFD_R_COUNT && n >= 0 && (size_t)n < sizeof(words); k++) {
        n += snprintf(words + n, sizeof(words) - (size_t)n, "%s%s %llu", k ? ", " : "",
                      k_refusal[k], (unsigned long long)s_sfd.refused[k]);
    }
    fprintf(stderr,
            "window: sheet fold: %llu runs folded into one draw (%llu sheets) | drawn as "
            "today: %s\n",
            (unsigned long long)s_sfd.folded, (unsigned long long)s_sfd.foldedMembers, words);
    s_sfd.folded = s_sfd.foldedMembers = 0;
    memset(s_sfd.refused, 0, sizeof(s_sfd.refused));
}
