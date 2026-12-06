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

/* the plane value = a0 + gx x + gy y through three corners (double) */
static bool planeOf(const double xy[3][2], const double f[3], double pl[3])
{
    const double x1 = xy[1][0] - xy[0][0], y1 = xy[1][1] - xy[0][1];
    const double x2 = xy[2][0] - xy[0][0], y2 = xy[2][1] - xy[0][1];
    const double det = x1 * y2 - x2 * y1;
    if (!(fabs(det) > 0.0)) {
        return false;
    }
    const double f1 = f[1] - f[0], f2 = f[2] - f[0];
    pl[1] = (f1 * y2 - f2 * y1) / det;
    pl[2] = (f2 * x1 - f1 * x2) / det;
    pl[0] = f[0] - pl[1] * xy[0][0] - pl[2] * xy[0][1];
    return true;
}

/* u = a + b x + c y by least squares over n points */
static bool fitMap(const double (*p)[3], uint32_t n, double m[3])
{
    double sx = 0, sy = 0, su = 0, sxx = 0, sxy = 0, syy = 0, sxu = 0, syu = 0;
    for (uint32_t i = 0; i < n; i++) {
        const double x = p[i][0], y = p[i][1], u = p[i][2];
        sx += x;
        sy += y;
        su += u;
        sxx += x * x;
        sxy += x * y;
        syy += y * y;
        sxu += x * u;
        syu += y * u;
    }
    /* centred normal equations */
    const double N = (double)n, mx = sx / N, my = sy / N, mu = su / N;
    const double cxx = sxx - N * mx * mx, cxy = sxy - N * mx * my, cyy = syy - N * my * my;
    const double cxu = sxu - N * mx * mu, cyu = syu - N * my * mu;
    const double det = cxx * cyy - cxy * cxy;
    if (!(fabs(det) > 0.0) || !isfinite(det)) {
        return false;
    }
    m[1] = (cxu * cyy - cyu * cxy) / det;
    m[2] = (cyu * cxx - cxu * cxy) / det;
    m[0] = mu - m[1] * mx - m[2] * my;
    return true;
}

static float wordF(uint32_t u);

/* the outline's edges alone at (x, y) (sheet_fold.hlsl sf_outline's loop) */
static bool outlineAt(const uint32_t *out, float x, float y)
{
    bool in = true, grp = false;
    for (uint32_t i = 0; i < RD_SFD_EDGES; i++) {
        const uint32_t *e = out + 4u * (7u + i);
        /* sheet_fold.hlsl's precise evaluation, in float */
        const float a = wordF(e[0]) * x + wordF(e[1]) * y + wordF(e[2]);
        grp = grp || a > 0.0f || (a == 0.0f && (e[3] & 1u) != 0u);
        if ((e[3] & 2u) == 0u) {
            in = in && grp;
            grp = false;
        }
    }
    return in;
}

/* the triangles' union at (x, y) (sheet_fold.hlsl sf_inside over each) */
static bool trianglesAt(const uint32_t (*out32)[32], uint32_t nt, float x, float y)
{
    for (uint32_t t = 0; t < nt; t++) {
        bool all = true;
        for (uint32_t e = 0; e < 3 && all; e++) {
            const float a = wordF(out32[t][4 * e]) * x + wordF(out32[t][4 * e + 1]) * y +
                            wordF(out32[t][4 * e + 2]);
            all = a > 0.0f || (a == 0.0f && ((out32[t][3] >> e) & 1u) != 0u);
        }
        if (all) {
            return true;
        }
    }
    return false;
}

bool rd_sfd_lean(const uint32_t (*out32)[32], const int32_t (*xy16)[3][2], const double (*v)[3][6],
                 uint32_t nt, double tw, double th, uint32_t *out, double *miss)
{
    *miss = 0.0;
    if (nt == 0u || nt > RD_SFD_MAX_TRIS) {
        return false;
    }
    memset(out + 4, 0, (RD_SFD_LVEC * 4u - 4u) * sizeof(uint32_t));

    /* the outline: the edges one triangle alone holds */
    enum { MAXE = RD_SFD_MAX_TRIS * 3 };

    int32_t ea[MAXE][2], eb[MAXE][2];
    uint32_t owner[MAXE], count[MAXE], ne = 0;
    int64_t triArea2 = 0;
    for (uint32_t t = 0; t < nt; t++) {
        const int32_t (*c)[2] = xy16[t];
        const int64_t det = (int64_t)(c[1][0] - c[0][0]) * (c[2][1] - c[0][1]) -
                            (int64_t)(c[2][0] - c[0][0]) * (c[1][1] - c[0][1]);
        triArea2 += det < 0 ? -det : det;
        for (uint32_t e = 0; e < 3; e++) {
            const int32_t *a = c[e], *b = c[(e + 1) % 3];
            uint32_t k = 0;
            for (; k < ne; k++) {
                if ((ea[k][0] == a[0] && ea[k][1] == a[1] && eb[k][0] == b[0] &&
                     eb[k][1] == b[1]) ||
                    (ea[k][0] == b[0] && ea[k][1] == b[1] && eb[k][0] == a[0] &&
                     eb[k][1] == a[1])) {
                    break;
                }
            }
            if (k == ne) {
                ea[k][0] = a[0];
                ea[k][1] = a[1];
                eb[k][0] = b[0];
                eb[k][1] = b[1];
                owner[k] = t * 4u + e;
                count[k] = 0;
                ne++;
            }
            count[k]++;
        }
    }
    uint32_t outer[MAXE], no = 0;
    for (uint32_t k = 0; k < ne; k++) {
        if (count[k] > 2u) {
            return false; /* an edge three triangles hold: not a sheet */
        }
        if (count[k] == 1u) {
            outer[no++] = k;
        }
    }
    if (no < 3u || no > RD_SFD_EDGES) {
        return false;
    }
    /* the loop: each edge followed from its end; every outline corner held
       by two outline edges */
    uint32_t loop[RD_SFD_EDGES];
    bool fwd[RD_SFD_EDGES], used[MAXE] = {false};
    loop[0] = outer[0];
    fwd[0] = true;
    used[0] = true;
    for (uint32_t i = 1; i < no; i++) {
        const uint32_t pk = loop[i - 1];
        const int32_t *end = fwd[i - 1] ? eb[pk] : ea[pk];
        uint32_t found = 0, at = 0;
        bool dir = true;
        for (uint32_t j = 0; j < no; j++) {
            const uint32_t k = outer[j];
            if (used[j]) {
                continue;
            }
            if (ea[k][0] == end[0] && ea[k][1] == end[1]) {
                found++;
                at = j;
                dir = true;
            } else if (eb[k][0] == end[0] && eb[k][1] == end[1]) {
                found++;
                at = j;
                dir = false;
            }
        }
        if (found != 1u) {
            return false;
        }
        used[at] = true;
        loop[i] = outer[at];
        fwd[i] = dir;
    }
    {
        const uint32_t k = loop[no - 1];
        const int32_t *end = fwd[no - 1] ? eb[k] : ea[k];
        if (end[0] != ea[loop[0]][0] || end[1] != ea[loop[0]][1]) {
            return false; /* not one closed outline */
        }
    }
    /* the outline's corners in order, its area: the triangles tile it */
    int32_t p[RD_SFD_EDGES][2];
    for (uint32_t i = 0; i < no; i++) {
        const uint32_t k = loop[i];
        p[i][0] = fwd[i] ? ea[k][0] : eb[k][0];
        p[i][1] = fwd[i] ? ea[k][1] : eb[k][1];
    }
    int64_t area2 = 0;
    for (uint32_t i = 0; i < no; i++) {
        const int32_t *a = p[i], *b = p[(i + 1) % no];
        area2 += (int64_t)a[0] * b[1] - (int64_t)b[0] * a[1];
    }
    if (area2 == 0 || (area2 < 0 ? -area2 : area2) != triArea2) {
        return false;
    }
    /* a corner is reflex where the turn there is against the outline's */
    bool reflex[RD_SFD_EDGES];
    for (uint32_t i = 0; i < no; i++) {
        const int32_t *a = p[i], *b = p[(i + 1) % no], *c = p[(i + 2) % no];
        const int64_t cr =
            (int64_t)(b[0] - a[0]) * (c[1] - b[1]) - (int64_t)(b[1] - a[1]) * (c[0] - b[0]);
        reflex[i] = area2 > 0 ? cr < 0 : cr > 0; /* the corner at the end of edge i */
    }
    uint32_t start = no;
    for (uint32_t i = 0; i < no && start == no; i++) {
        if (!reflex[(i + no - 1) % no]) {
            start = i; /* an edge that begins at a convex corner */
        }
    }
    if (start == no) {
        return false;
    }
    for (uint32_t i = 0; i < RD_SFD_EDGES; i++) {
        uint32_t *e = out + 4u * (7u + i);
        if (i >= no) {
            e[0] = fbits(0.0);
            e[1] = fbits(0.0);
            e[2] = fbits(1.0); /* always inside, closing its group */
            e[3] = 0;
            continue;
        }
        const uint32_t j = (start + i) % no, k = loop[j];
        const uint32_t t = owner[k] / 4u, ed = owner[k] % 4u;
        e[0] = out32[t][4 * ed + 0];
        e[1] = out32[t][4 * ed + 1];
        e[2] = out32[t][4 * ed + 2];
        e[3] = ((out32[t][3] >> ed) & 1u) | (reflex[j] ? 2u : 0u);
    }
    /* the corners where the edges alone and the triangles' union differ (a
       corner itself: the union's top-left rules there are its inner
       edges'): at most two, held as points where the answer is turned
       (words 11, 25 and 26, 27; none NaN, equal to nothing) */
    const uint32_t nan = 0x7FC00000u;
    out[11] = out[25] = out[26] = out[27] = nan;
    uint32_t turned = 0;
    for (uint32_t t = 0; t < nt; t++) {
        for (uint32_t c = 0; c < 3; c++) {
            const float x = (float)(xy16[t][c][0] / 16.0), y = (float)(xy16[t][c][1] / 16.0);
            if (outlineAt(out, x, y) == trianglesAt(out32, nt, x, y)) {
                continue;
            }
            bool seen = false;
            for (uint32_t k = 0; k < turned; k++) {
                seen = seen || (wordF(out[k ? 26 : 11]) == x && wordF(out[k ? 27 : 25]) == y);
            }
            if (seen) {
                continue;
            }
            if (turned >= 2u) {
                return false;
            }
            out[turned ? 26 : 11] = fbits(x);
            out[turned ? 27 : 25] = fbits(y);
            turned++;
        }
    }
    /* the colour: one plane through every corner; Q one value */
    uint32_t big = 0;
    double bigA = -1.0;
    double xy[RD_SFD_MAX_TRIS][3][2];
    for (uint32_t t = 0; t < nt; t++) {
        for (int c = 0; c < 3; c++) {
            xy[t][c][0] = xy16[t][c][0] / 16.0;
            xy[t][c][1] = xy16[t][c][1] / 16.0;
        }
        const double a = fabs((xy[t][1][0] - xy[t][0][0]) * (xy[t][2][1] - xy[t][0][1]) -
                              (xy[t][2][0] - xy[t][0][0]) * (xy[t][1][1] - xy[t][0][1]));
        if (a > bigA) {
            bigA = a;
            big = t;
        }
    }
    double col[3][3];
    for (int ch = 0; ch < 3; ch++) {
        const double f[3] = {v[big][0][ch], v[big][1][ch], v[big][2][ch]};
        if (!planeOf((const double (*)[2])xy[big], f, col[ch])) {
            return false;
        }
    }
    const double q0 = v[0][0][5];
    double pts[RD_SFD_MAX_TRIS * 3][3], ptt[RD_SFD_MAX_TRIS * 3][3];
    uint32_t np = 0;
    for (uint32_t t = 0; t < nt; t++) {
        for (int c = 0; c < 3; c++) {
            const double x = xy[t][c][0], y = xy[t][c][1];
            for (int ch = 0; ch < 3; ch++) {
                if (fabs(col[ch][0] + col[ch][1] * x + col[ch][2] * y - v[t][c][ch]) > 1e-3) {
                    return false;
                }
            }
            const double q = v[t][c][5];
            if (!(fabs(q - q0) <= 1e-6 * fabs(q0)) || !(fabs(q0) > 0.0)) {
                return false;
            }
            pts[np][0] = ptt[np][0] = x;
            pts[np][1] = ptt[np][1] = y;
            pts[np][2] = v[t][c][3] / q;
            ptt[np][2] = v[t][c][4] / q;
            np++;
        }
    }
    double mu[3], mv[3];
    if (!fitMap((const double (*)[3])pts, np, mu) || !fitMap((const double (*)[3])ptt, np, mv)) {
        return false;
    }
    for (uint32_t i = 0; i < np; i++) {
        const double du = fabs(mu[0] + mu[1] * pts[i][0] + mu[2] * pts[i][1] - pts[i][2]) * tw;
        const double dv = fabs(mv[0] + mv[1] * ptt[i][0] + mv[2] * ptt[i][1] - ptt[i][2]) * th;
        *miss = fmax(*miss, fmax(du, dv));
    }
    out[4] = fbits(mu[0]);
    out[5] = fbits(mu[1]);
    out[6] = fbits(mu[2]);
    out[8] = fbits(mv[0]);
    out[9] = fbits(mv[1]);
    out[10] = fbits(mv[2]);
    out[16] = fbits(col[0][0]);
    out[17] = fbits(col[0][1]);
    out[18] = fbits(col[0][2]);
    out[19] = fbits(col[1][0]);
    out[20] = fbits(col[1][1]);
    out[21] = fbits(col[1][2]);
    out[22] = fbits(col[2][0]);
    out[23] = fbits(col[2][1]);
    out[24] = fbits(col[2][2]);
    return *miss <= RD_SFD_MAP_MISS;
}

static float wordF(uint32_t u)
{
    float f;
    memcpy(&f, &u, 4);
    return f;
}

bool rd_sfd_lean_inside(const uint32_t *out, float x, float y)
{
    const bool turn = (x == wordF(out[11]) && y == wordF(out[25])) ||
                      (x == wordF(out[26]) && y == wordF(out[27]));
    return outlineAt(out, x, y) != turn;
}

int rd_sfd_outline_kind(const uint32_t *out, uint32_t *edges)
{
    uint32_t ne = 0, axis = 0;
    bool reflex = false;
    for (uint32_t i = 0; i < RD_SFD_EDGES; i++) {
        const uint32_t *e = out + (7u + i) * 4u;
        const float a = wordF(e[0]), b = wordF(e[1]);
        reflex = reflex || (e[3] & 2u) != 0u;
        if (a == 0.0f && b == 0.0f) {
            continue; /* an unused edge (always inside) */
        }
        ne++;
        axis += a == 0.0f || b == 0.0f;
    }
    *edges = ne;
    const bool turned = !isnan(wordF(out[11])) || !isnan(wordF(out[25])) ||
                        !isnan(wordF(out[26])) || !isnan(wordF(out[27]));
    if (ne != 4u || reflex || turned) {
        return 2;
    }
    return axis == 4u ? 0 : 1;
}

/* the layers of the n whose box meets r */
static uint32_t splitCount(const double (*box)[4], uint32_t n, const int32_t r[4], uint8_t *list)
{
    uint32_t c = 0;
    for (uint32_t l = 0; l < n; l++) {
        if (box[l][0] < r[2] && box[l][2] > r[0] && box[l][1] < r[3] && box[l][3] > r[1]) {
            if (list) {
                list[c] = (uint8_t)l;
            }
            c++;
        }
    }
    return c;
}

static double splitArea(const int32_t r[4])
{
    return (double)(r[2] - r[0]) * (double)(r[3] - r[1]);
}

void rd_sfd_split(const double (*box)[4], uint32_t n, const int32_t uni[4], uint32_t maxRegions,
                  RdSfdSplit *out)
{
    memset(out, 0, sizeof(*out));
    if (n > RD_SFD_MAX_LAYERS) {
        n = RD_SFD_MAX_LAYERS;
    }
    if (uni[2] <= uni[0] || uni[3] <= uni[1]) {
        return;
    }
    memcpy(out->rect[0], uni, sizeof(out->rect[0]));
    out->regions = 1;
    if (maxRegions > RD_SFD_MAX_REGIONS) {
        maxRegions = RD_SFD_MAX_REGIONS;
    }
    while (out->regions < maxRegions) {
        /* the best cut over every region: the most taps saved */
        double best = 0.0;
        int32_t bi = -1, bAxis = 0, bAt = 0;
        for (uint32_t i = 0; i < out->regions; i++) {
            const int32_t *r = out->rect[i];
            const double now = splitArea(r) * splitCount(box, n, r, NULL);
            for (uint32_t l = 0; l < n; l++) {
                for (int k = 0; k < 4; k++) {
                    const int axis = k & 1; /* 0 x, 1 y */
                    const double v = box[l][k];
                    const int32_t at = (int32_t)(k < 2 ? floor(v) : ceil(v));
                    if (at <= r[axis] || at >= r[axis + 2]) {
                        continue;
                    }
                    int32_t a[4], b[4];
                    memcpy(a, r, sizeof(a));
                    memcpy(b, r, sizeof(b));
                    a[axis + 2] = at;
                    b[axis] = at;
                    const double then = splitArea(a) * splitCount(box, n, a, NULL) +
                                        splitArea(b) * splitCount(box, n, b, NULL);
                    if (now - then > best) {
                        best = now - then;
                        bi = (int32_t)i;
                        bAxis = axis;
                        bAt = at;
                    }
                }
            }
        }
        if (bi < 0) {
            break;
        }
        int32_t *r = out->rect[bi], *s = out->rect[out->regions++];
        memcpy(s, r, sizeof(out->rect[0]));
        r[bAxis + 2] = bAt;
        s[bAxis] = bAt;
    }
    for (uint32_t i = 0; i < out->regions; i++) {
        out->count[i] = splitCount(box, n, out->rect[i], out->layer[i]);
    }
}

uint32_t rd_sfd_split_draws(const RdSfdSplit *s)
{
    uint32_t d = 0;
    for (uint32_t i = 0; i < s->regions; i++) {
        d += (s->count[i] + RD_SFD_SLOTS - 1u) / RD_SFD_SLOTS;
    }
    return d;
}

void rd_sfd_split_taps(const RdSfdSplit *s, double *mean, uint32_t *max)
{
    double sum = 0.0, area = 0.0;
    *max = 0;
    for (uint32_t i = 0; i < s->regions; i++) {
        const double a = splitArea(s->rect[i]);
        sum += a * s->count[i];
        area += a;
        *max = s->count[i] > *max ? s->count[i] : *max;
    }
    *mean = area > 0.0 ? sum / area : 0.0;
}

/* the forms' words for ICO_RD_SHEET_FOLD (RD_SFD_FORM_* order from LEAN) */
static const char *const k_formWord[RD_SFD_FORM_COUNT] = {
    [RD_SFD_FORM_LEAN] = "loop",
    [RD_SFD_FORM_SPLIT] = "split",
    [RD_SFD_FORM_SPLIT8] = "split8",
    [RD_SFD_FORM_S19] = "s19",
    [RD_SFD_FORM_S19_BRANCH] = "s19branch",
    [RD_SFD_FORM_S19_BOX] = "s19box",
    [RD_SFD_FORM_S19_BOX_TILE] = "s19boxtile",
    [RD_SFD_FORM_S19_BOX_LEVEL] = "s19boxlevel",
    [RD_SFD_FORM_SPLIT32] = "split32",
};

int rd_sfd_env_form(const char *env)
{
    const char *v = env ? env : getenv("ICO_RD_SHEET_FOLD");
    for (int k = RD_SFD_FORM_LEAN; v && k < RD_SFD_FORM_COUNT; k++) {
        if (strcmp(v, k_formWord[k]) == 0) {
            return k;
        }
    }
    return 0;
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
    if (strcmp(v, "1") == 0 || rd_sfd_env_form(v) != 0) {
        return 1;
    }
    if (strcmp(v, "held") == 0) {
        return 3;
    }
    return -1;
}

/* ------------------------------------------------ the renderer's part */

static int memberSet(const RdTexRec *t, int minFilter);
static double lodOf(const uint32_t *lw, const RdTexRec *t, const RdTargetRec *sc, int set);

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
    /* the lean form's block (RD_SFD_LVEC vec4 a layer: rd_sfd_lean), its
       layers refused and the UV map's largest miss (texels) */
    uint32_t lean[RD_SFD_MAX_LAYERS][RD_SFD_LVEC * 4u];
    uint32_t leanRefused;
    double leanMiss;
    int form; /* the drawn fold's RD_SFD_FORM_* */
    /* the plan's form, its layers folded (the straight forms take at most
       RD_SFD_K: the rest drawn as today), the split (the SPLIT forms) and
       its draws, the draws the last fold made; the outlines by kind
       (rd_sfd_outline_kind: boxes, turned rectangles, others) and the
       others' edges */
    int planForm;
    uint32_t nFold;
    RdSfdSplit split;
    uint32_t splitDraws, drawn;
    uint32_t kinds[3], otherEdges;
    double altTaps[2]; /* the split at 16 and 32 rectangles: taps a fragment, largest, draws */
    uint32_t altMax[2], altDraws[2];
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
    s_sfd.force = v < 0 ? -1 : v > 0 && v < RD_SFD_FORM_COUNT ? v : 0;
}

/* the form drawn: the bench's, else the default form */
static int formOf(void)
{
    static int envForm = -1;
    if (envForm < 0) {
        envForm = rd_sfd_env_form(NULL);
    }
    return s_sfd.force > 0 ? s_sfd.force : envForm > 0 ? envForm : RD_SFD_FORM_DEFAULT;
}

static bool formSplit(int form)
{
    return form == RD_SFD_FORM_SPLIT || form == RD_SFD_FORM_SPLIT8 || form == RD_SFD_FORM_SPLIT32;
}

static bool formStraight(int form)
{
    return form >= RD_SFD_FORM_S19 && form <= RD_SFD_FORM_S19_BOX_LEVEL;
}

static const char *const k_form[RD_SFD_FORM_COUNT] = {
    [0] = "none",
    [RD_SFD_FORM_LEAN] = "the lean form (a loop over the layers)",
    [RD_SFD_FORM_SPLIT] = "the split form (loop-free, a draw a region)",
    [RD_SFD_FORM_SPLIT8] = "the split form with every slot evaluated",
    [RD_SFD_FORM_S19] = "19 layers straight",
    [RD_SFD_FORM_S19_BRANCH] = "19 layers unrolled with the lean form's branches",
    [RD_SFD_FORM_S19_BOX] = "19 layers straight, each outline its box",
    [RD_SFD_FORM_S19_BOX_TILE] = "19 layers straight, each outline its box, the tile mask a weight",
    [RD_SFD_FORM_S19_BOX_LEVEL] = "19 layers straight, each outline its box, the taps SampleLevel",
    [RD_SFD_FORM_SPLIT32] = "the split form at 32 rectangles",
};

bool rd__sfd_on(void)
{
    if (s_sfd.force >= 0) {
        return s_sfd.force != 0;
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

void rd__sfd_last_form(bool *began, uint32_t *levels, const char **sampler, const char **form,
                       uint32_t *draws)
{
    *began = s_sfd.began;
    *levels = s_sfd.levels;
    *sampler = s_sfd.set == 2 ? "anisotropic" : s_sfd.set ? "trilinear" : "one-level";
    *form = k_form[s_sfd.form > 0 && s_sfd.form < RD_SFD_FORM_COUNT ? s_sfd.form : 0];
    *draws = s_sfd.drawn;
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
static bool layerOf(const RdFrame *f, const SfdMember *m, uint32_t row, double box[4], double tw,
                    double th)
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
    /* the lean form's inputs: each triangle's texels, corners in sixteenths
       from the anchor, values */
    static uint32_t t32[RD_SFD_MAX_TRIS][32];
    static int32_t t16[RD_SFD_MAX_TRIS][3][2];
    static double tval[RD_SFD_MAX_TRIS][3][6];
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
        uint32_t *tx = rowp + (RD_SFD_HEAD_TEXELS + tris * RD_SFD_TRI_TEXELS) * 4u;
        if (!rd_sfd_tri(xy, (const double (*)[6])val, tx)) {
            continue; /* no area: no pixel */
        }
        memcpy(t32[tris], tx, sizeof(t32[tris]));
        for (int e = 0; e < 3; e++) {
            /* the 12.4 grid's sixteenths, exact */
            t16[tris][e][0] = (int32_t)lround(xy[e][0] * 16.0);
            t16[tris][e][1] = (int32_t)lround(xy[e][1] * 16.0);
            memcpy(tval[tris][e], val[e], sizeof(tval[tris][e]));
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
    /* the lean form's layer: one outline, one colour plane, one UV map, or
       the member drawn as today */
    uint32_t *lw = s_sfd.lean[row];
    double miss = 0.0;
    if (!rd_sfd_lean((const uint32_t (*)[32])t32, (const int32_t (*)[3][2])t16,
                     (const double (*)[3][6])tval, tris, tw, th, lw, &miss)) {
        s_sfd.leanMiss = fmax(s_sfd.leanMiss, miss);
        s_sfd.leanRefused++;
        return false;
    }
    s_sfd.leanMiss = fmax(s_sfd.leanMiss, miss);
    lw[0] = gz;
    lw[1] = rowp[2];
    lw[2] = fbits(ax);
    lw[3] = fbits(ay);
    lw[12] = fbits(box[0]);
    lw[13] = fbits(box[1]);
    lw[14] = fbits(box[2]);
    lw[15] = fbits(box[3]);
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
    s_sfd.leanRefused = 0;
    s_sfd.leanMiss = 0.0;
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
        if (!layerOf(f, m, n, b, (double)t->w, (double)t->h)) {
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
    /* each layer's level for the lean tap: the members' own (the footprint a
       target pixel, the anisotropic sampler's count of probes), one number
       a layer (one UV map) */
    const int mset = memberSet(t, m0->ds.minFilter);
    for (uint32_t k = 0; k < n; k++) {
        s_sfd.lean[k][7] = fbits(lodOf(s_sfd.lean[k], t, sc, mset));
    }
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
    /* the form's plan: the layers folded, the outlines by kind, the split
       (SCENE's texels: GS x at (x - (2048 - w / 2)) sx - ox, each box
       widened by RD_SFD_REGION_MARGIN GS pixels, so a region names every
       layer that can reach a pixel of it; the regions tile the union's
       texels, so each pixel is drawn once) */
    s_sfd.planForm = formOf();
    s_sfd.nFold = formStraight(s_sfd.planForm) && n > RD_SFD_K ? RD_SFD_K : n;
    memset(s_sfd.kinds, 0, sizeof(s_sfd.kinds));
    s_sfd.otherEdges = 0;
    for (uint32_t k = 0; k < n; k++) {
        uint32_t ne = 0;
        const int kind = rd_sfd_outline_kind(s_sfd.lean[k], &ne);
        s_sfd.kinds[kind]++;
        s_sfd.otherEdges += kind == 2 ? ne : 0u;
    }
    memset(&s_sfd.split, 0, sizeof(s_sfd.split));
    memset(s_sfd.altTaps, 0, sizeof(s_sfd.altTaps));
    memset(s_sfd.altMax, 0, sizeof(s_sfd.altMax));
    memset(s_sfd.altDraws, 0, sizeof(s_sfd.altDraws));
    s_sfd.splitDraws = 1;
    if (formSplit(s_sfd.planForm) && sc) {
        const double sx = sc->sx > 0.0f ? sc->sx : 1.0, sy = sc->sy > 0.0f ? sc->sy : 1.0;
        const double gx0 = 2048.0 - tw * 0.5, gy0 = 2048.0 - th * 0.5, ox = sc->ox;
        const double mg = RD_SFD_REGION_MARGIN;
        double px[RD_SFD_MAX_LAYERS][4];
        for (uint32_t k = 0; k < n; k++) {
            px[k][0] = (boxes[k][0] - mg - gx0) * sx - ox;
            px[k][1] = (boxes[k][1] - mg - gy0) * sy;
            px[k][2] = (boxes[k][2] + mg - gx0) * sx - ox;
            px[k][3] = (boxes[k][3] + mg - gy0) * sy;
        }
        const int32_t pu[4] = {(int32_t)fmax(floor((uni[0] - mg - gx0) * sx - ox), 0.0),
                               (int32_t)fmax(floor((uni[1] - mg - gy0) * sy), 0.0),
                               (int32_t)fmin(ceil((uni[2] + mg - gx0) * sx - ox), (double)sc->tw),
                               (int32_t)fmin(ceil((uni[3] + mg - gy0) * sy), (double)sc->th)};
        /* the taps a fragment at 16 and 32 rectangles, for the line */
        for (int k = 0; k < 2; k++) {
            RdSfdSplit *alt = malloc(sizeof(*alt));
            if (alt) {
                rd_sfd_split((const double (*)[4])px, n, pu, k ? 32u : 16u, alt);
                rd_sfd_split_taps(alt, &s_sfd.altTaps[k], &s_sfd.altMax[k]);
                s_sfd.altDraws[k] = rd_sfd_split_draws(alt);
                free(alt);
            }
        }
        rd_sfd_split((const double (*)[4])px, n, pu,
                     s_sfd.planForm == RD_SFD_FORM_SPLIT32 ? 32u : RD_SFD_REGIONS, &s_sfd.split);
        s_sfd.splitDraws = rd_sfd_split_draws(&s_sfd.split);
        if (s_sfd.splitDraws == 0u || s_sfd.splitDraws > RD_SFD_MAX_DRAWS) {
            s_sfd.splitDraws = 0; /* drawn as today (foldDraw refuses) */
        }
    }
    const RhiLimits *lim = rhi_limits();
    const uint64_t pa = lim->copyRowPitchAlign ? lim->copyRowPitchAlign : 1u;
    const uint64_t pitch = ((uint64_t)RD_SFD_TABLE_W * 16u + pa - 1u) / pa * pa;
    /* the table, and the fold's blocks (DrawCB and the layers, a draw's) */
    return pitch * s_sfd.rows + (lim->copyOffsetAlign ? lim->copyOffsetAlign : 16u) + 16u +
           (uint64_t)(s_sfd.splitDraws ? s_sfd.splitDraws : 1u) *
               (sizeof(IcoDrawCB) + sizeof(s_sfd.lean) +
                (lim->uniformAlign ? lim->uniformAlign : 256u));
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

/* the members' sampler set (rd_replay.c texSampler for a game image): with
   the Enhanced filter on and the texture's generated chain, a linear
   minification samples trilinear (1) or anisotropic (2) over the chain;
   else the one-level sampler (0) */
static int memberSet(const RdTexRec *t, int minFilter)
{
    if (t->mipLevels > 1u && minFilter == RD_FILTER_LINEAR && g_rd.filterUpgrade) {
        return g_rd.filterUpgrade >= RD_FILTER_UPGRADE_ANISOTROPIC ? 2 : RD_SAMPLER_SET_MIP_LINEAR;
    }
    return 0;
}

/* a lean layer's level of detail (Vulkan's rho and, through the anisotropic
   sampler, its probe count: lambda = log2(rho max / N), N = min(ceil(rho
   max / rho min), the sampler's largest anisotropy)), clamped to the chain;
   0 for the one-level sampler (the magnification filter at 0, as the
   members' taps where lambda <= 0) */
static double lodOf(const uint32_t *lw, const RdTexRec *t, const RdTargetRec *sc, int set)
{
    if (set == 0 || t->mipLevels <= 1u || !sc || !(sc->sx > 0.0f) || !(sc->sy > 0.0f)) {
        return 0.0;
    }
    const double ux = wordF(lw[5]) * t->w / sc->sx, uy = wordF(lw[6]) * t->w / sc->sy;
    const double vx = wordF(lw[9]) * t->h / sc->sx, vy = wordF(lw[10]) * t->h / sc->sy;
    const double rx = hypot(ux, vx), ry = hypot(uy, vy);
    const double hi = fmax(rx, ry), lo = fmin(rx, ry);
    if (!(hi > 0.0)) {
        return 0.0;
    }
    double n = 1.0;
    if (set == 2) {
        const float a = rhi_limits()->maxAnisotropy;
        const double amax = a > 16.0f ? 16.0 : a < 1.0f ? 1.0 : (double)a;
        n = lo > 0.0 ? fmin(ceil(hi / lo), amax) : amax;
    }
    const double l = log2(hi / n);
    return l <= 0.0 ? 0.0 : fmin(l, (double)(t->mipLevels - 1u));
}

/* the members' sampler (rd_replay.c texSampler for a game image): with
   the Enhanced filter on and the texture's generated chain, a linear
   minification samples trilinear (anisotropic under that option) over the
   chain; else the one-level sampler.  sheet_fold_ps's implicit taps through
   it take the members' level and filter (one UV map a layer: its
   derivatives the members') */
static RhiSampler foldSampler(const RdTexRec *t)
{
    int i =
        (s_sfd.mag ? 1 : 0) | (s_sfd.min ? 2 : 0) | (s_sfd.wrapS ? 4 : 0) | (s_sfd.wrapT ? 8 : 0);
    /* every form's: the members' own sampler (S19_BOX_LEVEL's SampleLevel
       through it too) */
    s_sfd.set = memberSet(t, s_sfd.min);
    return g_rd.samplers[i + RD_SAMPLER_COUNT * s_sfd.set];
}

/* the reads a fragment of the run's box makes, counted on the CPU (the once
   a run line): r[0], r[1] the earlier form's (TABLE, the implicit tap: the depth,
   the tile mask, per layer the tile names its header, box and anchor, every
   triangle's three edges and the hit's five planes, and the layer's
   implicit tap) mean and largest texel fetches; r[2], r[3] the lean form's
   (the depth and a tap a layer whose box holds the pixel) mean and largest;
   r[4] the mean taps of the earlier form; r[5] the samples whose outline
   test (rd_sfd_lean_inside) and the triangles' (the table's edges) disagree,
   r[6] the samples; r[7], r[8] the LEVEL form's (the depth and a tap a layer
   whose outline holds the pixel: the depth test, not known here, cuts more)
   mean and largest */
static void readsOf(double r[9])
{
    memset(r, 0, 9 * sizeof(double));
    const double *u = s_sfd.box, tile = s_sfd.grid[2];
    const uint32_t *mask = s_sfd.table + (size_t)RD_SFD_MAX_LAYERS * RD_SFD_TABLE_W * 4u;
    double area = 0.0;
    for (uint32_t y = 0; y < s_sfd.tilesY; y++) {
        for (uint32_t x = 0; x < s_sfd.tilesX; x++) {
            const uint32_t bits = mask[((size_t)y * RD_SFD_TABLE_W + x) * 4u];
            double f = 2.0;
            for (uint32_t l = 0; l < s_sfd.n; l++) {
                if ((bits >> l) & 1u) {
                    const uint32_t tris = s_sfd.table[(size_t)l * RD_SFD_TABLE_W * 4u];
                    f += 3.0 + 3.0 * tris + 5.0 + 1.0;
                }
            }
            const double a =
                fmin(tile, u[2] - (u[0] + x * tile)) * fmin(tile, u[3] - (u[1] + y * tile));
            area += a;
            r[0] += a * f;
            r[1] = fmax(r[1], f);
            r[4] += a * __builtin_popcount(bits);
        }
    }
    r[0] = area > 0.0 ? r[0] / area : 0.0;
    r[4] = area > 0.0 ? r[4] / area : 0.0;
    /* the lean form's, at every second GS pixel's centre of the box */
    double cnt = 0.0, sum = 0.0, sumBox = 0.0;
    for (double y = floor(u[1]) + 0.5; y < u[3]; y += 2.0) {
        for (double x = floor(u[0]) + 0.5; x < u[2]; x += 2.0) {
            double f = 1.0, fb = 1.0;
            for (uint32_t l = 0; l < s_sfd.n; l++) {
                const uint32_t *lw = s_sfd.lean[l];
                if (x < wordF(lw[12]) || y < wordF(lw[13]) || x > wordF(lw[14]) ||
                    y > wordF(lw[15])) {
                    continue;
                }
                fb += 1.0;
                const float dx = (float)x - wordF(lw[2]), dy = (float)y - wordF(lw[3]);
                const bool in = rd_sfd_lean_inside(lw, dx, dy);
                /* the triangles' union by the table's edges */
                const uint32_t *row = s_sfd.table + (size_t)l * RD_SFD_TABLE_W * 4u;
                bool tri = false;
                for (uint32_t t = 0; t < row[0] && !tri; t++) {
                    const uint32_t *tx = row + (RD_SFD_HEAD_TEXELS + t * RD_SFD_TRI_TEXELS) * 4u;
                    bool all = true;
                    for (uint32_t e = 0; e < 3; e++) {
                        const float a = wordF(tx[4 * e]) * dx + wordF(tx[4 * e + 1]) * dy +
                                        wordF(tx[4 * e + 2]);
                        all = all && (a > 0.0f || (a == 0.0f && ((tx[3] >> e) & 1u)));
                    }
                    tri = all;
                }
                r[5] += in != tri;
                r[6] += 1.0;
                f += in ? 1.0 : 0.0;
            }
            sum += f;
            sumBox += fb;
            cnt += 1.0;
            r[8] = fmax(r[8], f);
            r[3] = fmax(r[3], fb);
        }
    }
    r[7] = cnt > 0.0 ? sum / cnt : 0.0;
    r[2] = cnt > 0.0 ? sumBox / cnt : 0.0;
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
    const int form = s_sfd.planForm;
    if (formSplit(form) && s_sfd.splitDraws == 0u) {
        refuse(SFD_R_PASS, "its split past the draws a fold makes");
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

    /* DrawCB's words (fx_rect_vs reads them) and the layers after them
       (sheet_fold.hlsl g_sfL), one block a draw: the whole fold's (LEAN and
       the straight forms: one draw over the members' scissor), or a
       region's slots (the SPLIT forms: a draw a region, or two where it
       names more than RD_SFD_SLOTS layers, its scissor the region's) */
    static struct {
        IcoDrawCB cb;
        uint32_t layer[RD_SFD_MAX_LAYERS][RD_SFD_LVEC * 4u];
    } blk;

    IcoDrawCB *cb = &blk.cb;
    memset(cb, 0, sizeof(*cb)); /* GS Z 0: the fullscreen triangle at depth 0.0, test ALWAYS */
    cb->mode[1] = s_sfd.tilesX;
    cb->mode[2] = RD_SFD_MAX_LAYERS;
    cb->mode[3] = (uint32_t)form;
    cb->param[0] = (float)s_sfd.grid[0];
    cb->param[1] = (float)s_sfd.grid[1];
    cb->param[2] = (float)(1.0 / s_sfd.grid[2]);
    cb->param[3] = (float)s_sfd.tilesY;
    /* the lean form's nearness of a 2 x 2 quad: two texels in GS pixels */
    cb->uvRect[0] = sc->sx > 0.0f ? 2.0f / sc->sx : 2.0f;
    cb->uvRect[1] = sc->sy > 0.0f ? 2.0f / sc->sy : 2.0f;
    rd__set_pipeline(cl, pipe, &key);
    rd__bind_uniform(cl, 0, r->frameBG);
    rhi_cmd_set_bind_group(cl, 2, g2);
    const RhiRect own = r->sc;
    uint32_t drawn = 0;
    const uint32_t regions = formSplit(form) ? s_sfd.split.regions : 1u;
    for (uint32_t i = 0; i < regions; i++) {
        const uint32_t count = formSplit(form) ? s_sfd.split.count[i] : s_sfd.nFold;
        RhiRect rc = own;
        if (formSplit(form)) {
            /* the region within the members' scissor */
            const int32_t *q = s_sfd.split.rect[i];
            const int32_t x0 = q[0] > own.x ? q[0] : own.x, y0 = q[1] > own.y ? q[1] : own.y;
            const int32_t x1 = q[2] < own.x + (int32_t)own.w ? q[2] : own.x + (int32_t)own.w;
            const int32_t y1 = q[3] < own.y + (int32_t)own.h ? q[3] : own.y + (int32_t)own.h;
            if (x1 <= x0 || y1 <= y0 || count == 0u) {
                continue;
            }
            rc = (RhiRect){x0, y0, (uint32_t)(x1 - x0), (uint32_t)(y1 - y0)};
            rhi_cmd_set_scissor(cl, &rc);
        }
        for (uint32_t c0 = 0; c0 < count || (c0 == 0u && count == 0u); c0 += RD_SFD_SLOTS) {
            const uint32_t k =
                formSplit(form) ? (count - c0 < RD_SFD_SLOTS ? count - c0 : RD_SFD_SLOTS) : count;
            cb->mode[0] = k;
            memset(blk.layer, 0, sizeof(blk.layer));
            for (uint32_t j = 0; j < k; j++) {
                const uint32_t l = formSplit(form) ? s_sfd.split.layer[i][c0 + j] : j;
                memcpy(blk.layer[j], s_sfd.lean[l], sizeof(s_sfd.lean[0]));
            }
            const RdUniform u = rd__draw_group_n(&blk, (uint32_t)sizeof(blk));
            if (!u.group.id) {
                if (formSplit(form)) {
                    rhi_cmd_set_scissor(cl, &own);
                }
                /* a fold half drawn cannot be undone: said, the members not drawn again */
                refuse(SFD_R_PASS, "its block not made (the ring full)");
                return drawn > 0u;
            }
            rd__bind_uniform(cl, 1, u);
            rd__replay_draw(cl, 3, 0, 1);
            rd__stats_here()->draws++;
            drawn++;
            if (!formSplit(form)) {
                break;
            }
        }
    }
    if (formSplit(form)) {
        rhi_cmd_set_scissor(cl, &own);
    }
    s_sfd.began = began;
    s_sfd.levels = t->mipLevels;
    s_sfd.form = form;
    s_sfd.drawn = drawn;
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
    for (uint32_t k = 0; k < s_sfd.nFold && !member; k++) {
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
            s_sfd.foldedMembers += s_sfd.nFold;
            if (!s_sfd.said) {
                s_sfd.said = true;
                double rd[9], taps = 0.0, layersMean = 0.0;
                uint32_t tapMax = 0;
                readsOf(rd);
                rd_sfd_split_taps(&s_sfd.split, &taps, &tapMax);
                for (uint32_t i = 0; i < s_sfd.split.regions; i++) {
                    layersMean += (double)s_sfd.split.count[i] / s_sfd.split.regions;
                }
                rd__log(
                    "sheet fold: the run %d:%u..%u (%u sheets, %u folded, %u left as today for "
                    "the form) drawn through %s (form %d: %s) in %s: boxes %.0f GS "
                    "px^2, union %.0f (%.2f x), mask %ux%u tiles of %.0f GS px naming %.2f layers "
                    "a pixel; one UV map a layer, its largest miss %.4f texels; texel reads a "
                    "fragment: the lean form's %.2f (largest %.0f: the depth and a tap a layer "
                    "whose box holds it), with taps behind the tests at most %.2f (largest %.0f), "
                    "the earlier form's %.2f (largest %.0f: the depth, the mask, %.2f taps and "
                    "the table); outline against the triangles: %.0f of %.0f samples differ; "
                    "%u draws; the split: %u regions naming %.2f layers a region (largest %u), "
                    "taps a fragment %.2f (largest %u; at 16 rectangles %.2f, largest %u, %u "
                    "draws; at 32 %.2f, largest %u, %u draws); outlines: %u boxes, %u turned "
                    "rectangles, %u others (%u edges) (reported once a run)",
                    s_sfd.list, s_sfd.first, s_sfd.last, s_sfd.members, s_sfd.nFold,
                    s_sfd.leanRefused + (s_sfd.n - s_sfd.nFold), SFD_MODULE, s_sfd.form,
                    k_form[s_sfd.form],
                    s_sfd.began ? "a read-only depth pass begun for it"
                                : "the fog's read-only depth pass",
                    s_sfd.sum, s_sfd.uni, s_sfd.uni > 0.0 ? s_sfd.sum / s_sfd.uni : 0.0,
                    s_sfd.tilesX, s_sfd.tilesY, s_sfd.grid[2], s_sfd.visit, s_sfd.leanMiss, rd[2],
                    rd[3], rd[7], rd[8], rd[0], rd[1], rd[4], rd[5], rd[6], s_sfd.drawn,
                    s_sfd.split.regions, layersMean, s_sfd.split.regions ? tapMax : 0u, taps,
                    tapMax, s_sfd.altTaps[0], s_sfd.altMax[0], s_sfd.altDraws[0], s_sfd.altTaps[1],
                    s_sfd.altMax[1], s_sfd.altDraws[1], s_sfd.kinds[0], s_sfd.kinds[1],
                    s_sfd.kinds[2], s_sfd.otherEdges);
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
