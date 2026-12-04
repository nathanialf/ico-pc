/* rd_volume_bounds_plan.c: the shadow volumes' closed groups and their
 * depth ranges, pure (rd_volume_bounds_plan.h says what and why). */
#include "rd_volume_bounds_plan.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static uint32_t tagOf(const IcoSpriteVertex *v)
{
    return (uint32_t)v->rgba[0] | (uint32_t)v->rgba[1] << 8 | (uint32_t)v->rgba[2] << 16 |
           (uint32_t)v->rgba[3] << 24;
}

bool rd_vb_tri_wide(int32_t ax, int32_t ay, int32_t bx, int32_t by, int32_t cx, int32_t cy)
{
    const int64_t ux = (int64_t)bx - ax, uy = (int64_t)by - ay;
    const int64_t wx = (int64_t)cx - ax, wy = (int64_t)cy - ay;
    const int64_t cross = ux * wy - wx * uy;
    const double lu = sqrt((double)ux * (double)ux + (double)uy * (double)uy);
    const double lw = sqrt((double)wx * (double)wx + (double)wy * (double)wy);
    const double bound = 4.0 * 1.4142135623730951 * (lu + lw) + 16.0;
    return fabs((double)cross) > bound;
}

typedef struct Edge {
    uint32_t a, b; /* the end points' positions, x | y << 16, a < b */
    int32_t w;
} Edge;

static int edgeCmp(const void *p, const void *q)
{
    const Edge *e = p, *f = q;
    if (e->a != f->a) {
        return e->a < f->a ? -1 : 1;
    }
    return e->b < f->b ? -1 : (e->b > f->b ? 1 : 0);
}

static uint32_t posOf(const IcoSpriteVertex *v)
{
    return (uint32_t)v->x | (uint32_t)v->y << 16;
}

bool rd_vb_closed(const IcoSpriteVertex *v, const uint32_t *tri, const bool *inc, uint32_t n)
{
    if (n == 0 || n > RD_VB_PRISM_TRIS) {
        return false;
    }
    Edge e[RD_VB_PRISM_TRIS * 3];
    uint32_t m = 0;
    for (uint32_t k = 0; k < n; k++) {
        const IcoSpriteVertex *p = &v[(size_t)tri[k] * 3u];
        if (!rd_vb_tri_wide(p[0].x, p[0].y, p[1].x, p[1].y, p[2].x, p[2].y)) {
            return false; /* degenerate or thin: its facing is the snap's */
        }
        const int64_t cross = ((int64_t)p[1].x - p[0].x) * ((int64_t)p[2].y - p[0].y) -
                              ((int64_t)p[2].x - p[0].x) * ((int64_t)p[1].y - p[0].y);
        /* counter-clockwise (positive cross) corner order */
        const uint32_t c[3] = {posOf(&p[0]), posOf(cross > 0 ? &p[1] : &p[2]),
                               posOf(cross > 0 ? &p[2] : &p[1])};
        for (int j = 0; j < 3; j++) {
            uint32_t a = c[j], b = c[(j + 1) % 3];
            int32_t w = inc[k] ? 1 : -1;
            if (b < a) {
                const uint32_t t = a;
                a = b;
                b = t;
                w = -w;
            }
            e[m++] = (Edge){a, b, w};
        }
    }
    qsort(e, m, sizeof(Edge), edgeCmp);
    for (uint32_t i = 0; i < m;) {
        uint32_t j = i;
        int32_t sum = 0;
        while (j < m && e[j].a == e[i].a && e[j].b == e[i].b) {
            sum += e[j++].w;
        }
        if (sum != 0) {
            return false;
        }
        i = j;
    }
    return true;
}

typedef struct Prism {
    uint32_t zMin, zMax;
    uint32_t first; /* its triangles in the order array */
    bool closed;
} Prism;

static int prismCmp(const void *p, const void *q)
{
    const Prism *a = p, *b = q;
    if (a->zMin != b->zMin) {
        return a->zMin < b->zMin ? -1 : 1;
    }
    return a->first < b->first ? -1 : (a->first > b->first ? 1 : 0);
}

void rd_vb_bounds(float dMin, float dMax, float *lo, float *hi)
{
    double l = (double)dMin * (1.0 - 1.0 / 1024.0) - 1.0 / 1048576.0;
    double h = (double)dMax * (1.0 + 1.0 / 1024.0) + 1.0 / 1048576.0;
    *lo = (float)(l < 0.0 ? 0.0 : (l > 1.0 ? 1.0 : l));
    *hi = (float)(h > 1.0 ? 1.0 : (h < 0.0 ? 0.0 : h));
}

/* the triangles idx[0..n) of v appended to out at *at: the increments of
 * the set, then its decrements; their first vertex and vertex counts */
static void emit(const IcoSpriteVertex *v, uint32_t nInc, const uint32_t *idx, uint32_t n,
                 IcoSpriteVertex *out, uint32_t *at, RdVbGroup *g)
{
    for (int pass = 0; pass < 2; pass++) {
        const uint32_t first = *at;
        for (uint32_t k = 0; k < n; k++) {
            if ((idx[k] < nInc) != (pass == 0)) {
                continue;
            }
            memcpy(&out[(size_t)*at * 3u], &v[(size_t)idx[k] * 3u], 3u * sizeof(IcoSpriteVertex));
            (*at)++;
        }
        if (pass == 0) {
            g->incFirst = first * 3u;
            g->incCount = (*at - first) * 3u;
        } else {
            g->decFirst = first * 3u;
            g->decCount = (*at - first) * 3u;
        }
    }
}

bool rd_vb_plan(const IcoSpriteVertex *v, uint32_t nInc, uint32_t nDec, uint32_t maxGroups,
                const int32_t lim[4], RdVbPlan *plan, IcoSpriteVertex *out)
{
    memset(plan, 0, sizeof(*plan));
    const uint32_t n = nInc + nDec;
    if (n == 0 || maxGroups == 0 || maxGroups > RD_VB_GROUPS) {
        return false;
    }
    /* by tag: byTag[t] the triangle of tag t + 1, n when missing */
    uint32_t *byTag = malloc(sizeof(uint32_t) * n);
    uint32_t *order = malloc(sizeof(uint32_t) * n);
    const uint32_t np = n % RD_VB_PRISM_TRIS == 0 ? n / RD_VB_PRISM_TRIS : 0u;
    Prism *pr = malloc(sizeof(Prism) * (np ? np : 1u));
    if (!byTag || !order || !pr) {
        free(byTag);
        free(order);
        free(pr);
        return false;
    }
    bool tagged = np > 0;
    for (uint32_t t = 0; t < n; t++) {
        byTag[t] = n;
    }
    for (uint32_t t = 0; t < n && tagged; t++) {
        const IcoSpriteVertex *p = &v[(size_t)t * 3u];
        const uint32_t tag = tagOf(p);
        if (tag == 0 || tag > n || byTag[tag - 1] != n || tagOf(&p[1]) != tag ||
            tagOf(&p[2]) != tag) {
            tagged = false;
            break;
        }
        byTag[tag - 1] = t;
    }
    uint32_t at = 0, nc = 0;
    if (tagged) {
        plan->prisms = np;
        for (uint32_t p = 0; p < np; p++) {
            Prism *q = &pr[p];
            q->first = p * RD_VB_PRISM_TRIS;
            q->zMin = UINT32_MAX;
            q->zMax = 0;
            bool inc[RD_VB_PRISM_TRIS];
            bool inside = true;
            for (uint32_t k = 0; k < RD_VB_PRISM_TRIS; k++) {
                const uint32_t t = byTag[p * RD_VB_PRISM_TRIS + k];
                order[q->first + k] = t;
                inc[k] = t < nInc;
                for (int j = 0; j < 3; j++) {
                    const IcoSpriteVertex *c = &v[(size_t)t * 3u + (size_t)j];
                    q->zMin = c->z < q->zMin ? c->z : q->zMin;
                    q->zMax = c->z > q->zMax ? c->z : q->zMax;
                    if (lim && (c->x < lim[0] || c->y < lim[1] || c->x > lim[2] || c->y > lim[3])) {
                        inside = false;
                    }
                }
            }
            q->closed = inside && rd_vb_closed(v, &order[q->first], inc, RD_VB_PRISM_TRIS);
            nc += q->closed;
        }
        plan->closed = nc;
        /* the closed prisms first, in order of their least Z */
        Prism *cl = malloc(sizeof(Prism) * (nc ? nc : 1u));
        uint32_t *idx = malloc(sizeof(uint32_t) * n);
        if (!cl || !idx) {
            free(cl);
            free(idx);
            free(byTag);
            free(order);
            free(pr);
            memset(plan, 0, sizeof(*plan));
            return false;
        }
        uint32_t k = 0;
        for (uint32_t p = 0; p < np; p++) {
            if (pr[p].closed) {
                cl[k++] = pr[p];
            }
        }
        qsort(cl, nc, sizeof(Prism), prismCmp);
        const uint32_t g = nc < maxGroups ? nc : maxGroups;
        for (uint32_t gi = 0; gi < g; gi++) {
            const uint32_t p0 = (uint32_t)((uint64_t)nc * gi / g);
            const uint32_t p1 = (uint32_t)((uint64_t)nc * (gi + 1u) / g);
            RdVbGroup *grp = &plan->group[plan->groups++];
            grp->zMin = UINT32_MAX;
            grp->bounded = true;
            uint32_t m = 0;
            for (uint32_t p = p0; p < p1; p++) {
                grp->zMin = cl[p].zMin < grp->zMin ? cl[p].zMin : grp->zMin;
                grp->zMax = cl[p].zMax > grp->zMax ? cl[p].zMax : grp->zMax;
                for (uint32_t j = 0; j < RD_VB_PRISM_TRIS; j++) {
                    idx[m++] = order[cl[p].first + j];
                }
            }
            emit(v, nInc, idx, m, out, &at, grp);
        }
        /* the open prisms' triangles, in the strip's own order */
        uint32_t m = 0;
        for (uint32_t p = 0; p < np; p++) {
            if (!pr[p].closed) {
                for (uint32_t j = 0; j < RD_VB_PRISM_TRIS; j++) {
                    idx[m++] = order[pr[p].first + j];
                }
            }
        }
        if (m) {
            RdVbGroup *grp = &plan->group[plan->groups++];
            emit(v, nInc, idx, m, out, &at, grp);
            plan->openTris = m;
        }
        free(cl);
        free(idx);
    } else {
        /* not Shadow.c's prisms: the strip as it is, one open group */
        for (uint32_t t = 0; t < n; t++) {
            order[t] = t;
        }
        RdVbGroup *grp = &plan->group[plan->groups++];
        emit(v, nInc, order, n, out, &at, grp);
        plan->openTris = n;
    }
    free(byTag);
    free(order);
    free(pr);
    return true;
}

void rd_vb_prism(const int32_t x[6], const int32_t y[6], int s0, uint8_t corner[8][3], bool inc[8])
{
    static const uint8_t kStrip[10] = {0, 1, 3, 4, 5, 1, 2, 0, 5, 3};
    for (int i = 2; i < 10; i++) {
        const int src = i == 3 || i == 6 || i == 9 ? i - 1 : i;
        const int a = kStrip[src - 2], b = kStrip[src - 1], c = kStrip[src];
        const int64_t w = ((int64_t)x[b] - x[a]) * ((int64_t)y[c] - y[a]) -
                          ((int64_t)y[b] - y[a]) * ((int64_t)x[c] - x[a]);
        inc[i - 2] = (src & 1 ? -w : w) * s0 > 0;
        corner[i - 2][0] = kStrip[i - 2];
        corner[i - 2][1] = kStrip[i - 1];
        corner[i - 2][2] = kStrip[i];
    }
}
