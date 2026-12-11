/* rd_vol_empty_plan.c: which prisms of a shadow volume strip hold no scene
 * point, pure (rd_vol_empty_plan.h says what and why). */
#include "rd_vol_empty_plan.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"           /* rd__gs_depth */
#include "rd_volume_bounds_plan.h" /* rd_vb_closed, RD_VB_PRISM_TRIS */

static uint32_t tagOf(const IcoSpriteVertex *v)
{
    return (uint32_t)v->rgba[0] | (uint32_t)v->rgba[1] << 8 | (uint32_t)v->rgba[2] << 16 |
           (uint32_t)v->rgba[3] << 24;
}

bool rd_ve_scratch_fit(RdVeScratch *s, size_t texels)
{
    if (s->state && s->texels >= texels) {
        return true;
    }
    free(s->state);
    s->state = calloc(texels ? texels : 1u, 1);
    s->texels = s->state ? texels : 0u;
    return s->state != NULL;
}

void rd_ve_scratch_free(RdVeScratch *s)
{
    free(s->state);
    free(s->touch);
    memset(s, 0, sizeof(*s));
}

uint64_t rd_ve_sig(const IcoSpriteVertex *v, uint32_t nInc, uint32_t nDec)
{
    uint64_t h = 0xCBF29CE484222325ull;
    const uint32_t head[2] = {nInc, nDec};
    const uint8_t *p = (const uint8_t *)head;
    for (size_t i = 0; i < sizeof(head); i++) {
        h = (h ^ p[i]) * 0x100000001B3ull;
    }
    p = (const uint8_t *)v;
    const size_t bytes = (size_t)(nInc + nDec) * 3u * sizeof(IcoSpriteVertex);
    for (size_t i = 0; i < bytes; i++) {
        h = (h ^ p[i]) * 0x100000001B3ull;
    }
    return h;
}

uint32_t rd_ve_prisms(const IcoSpriteVertex *v, uint32_t nInc, uint32_t nDec)
{
    const uint32_t n = nInc + nDec;
    if (n == 0 || n % RD_VB_PRISM_TRIS) {
        return 0;
    }
    const uint32_t np = n / RD_VB_PRISM_TRIS;
    if (np > RD_VE_PRISMS_MAX) {
        return 0;
    }
    uint8_t *seen = calloc(n, 1);
    if (!seen) {
        return 0;
    }
    uint32_t ok = np;
    for (uint32_t t = 0; t < n && ok; t++) {
        const uint32_t tag = tagOf(&v[(size_t)t * 3u]);
        if (tag == 0 || tag > n || seen[tag - 1u]) {
            ok = 0;
        } else {
            seen[tag - 1u] = 1;
        }
    }
    free(seen);
    return ok;
}

/* the touched texels' states put back to 0 */
static void untouch(RdVeScratch *s)
{
    for (size_t i = 0; i < s->n; i++) {
        s->state[s->touch[i]] = 0;
    }
    s->n = 0;
}

static bool touch(RdVeScratch *s, uint32_t at)
{
    if (s->n == s->cap) {
        const size_t cap = s->cap ? s->cap * 2u : 65536u;
        uint32_t *t = realloc(s->touch, cap * sizeof(uint32_t));
        if (!t) {
            return false;
        }
        s->touch = t;
        s->cap = cap;
    }
    s->touch[s->n++] = at;
    return true;
}

/* one face's conservative texels against the depth: false when one is
 * undecided or disagrees with what another face left there */
static bool faceClear(const IcoSpriteVertex *q, const RdVeDepth *d, RdVeScratch *s,
                      uint64_t *visits)
{
    double X[3], Y[3], Z[3];
    for (int k = 0; k < 3; k++) {
        X[k] = d->cx + ((double)q[k].x / 16.0 - 2048.0) * d->kx;
        Y[k] = d->cy + ((double)q[k].y / 16.0 - 2048.0) * d->ky;
        Z[k] = (double)rd__gs_depth(q[k].z, d->scale);
    }
    const double dx1 = X[1] - X[0], dy1 = Y[1] - Y[0], dx2 = X[2] - X[0], dy2 = Y[2] - Y[0];
    const double det = dx1 * dy2 - dx2 * dy1;
    if (det == 0.0) {
        return false; /* no plane: a closed prism's faces are wide, so not here */
    }
    const double a = ((Z[1] - Z[0]) * dy2 - (Z[2] - Z[0]) * dy1) / det;
    const double b = ((Z[2] - Z[0]) * dx1 - (Z[1] - Z[0]) * dx2) / det;
    const double m = (double)RD_VE_Z_EPS + (fabs(a) + fabs(b)) * RD_VE_GROW;
    const double g = 0.5 + RD_VE_GROW; /* the texel's half and the growth */
    double A[3], B[3], C[3];
    for (int e = 0; e < 3; e++) {
        const int i = e, j = (e + 1) % 3, k = (e + 2) % 3;
        A[e] = -(Y[j] - Y[i]);
        B[e] = X[j] - X[i];
        C[e] = -(A[e] * X[i] + B[e] * Y[i]);
        if (A[e] * X[k] + B[e] * Y[k] + C[e] < 0.0) {
            A[e] = -A[e];
            B[e] = -B[e];
            C[e] = -C[e];
        }
    }
    double ymin = Y[0], ymax = Y[0];
    for (int k = 1; k < 3; k++) {
        ymin = Y[k] < ymin ? Y[k] : ymin;
        ymax = Y[k] > ymax ? Y[k] : ymax;
    }
    double fy0 = ceil(ymin - g - 0.5), fy1 = floor(ymax + g - 0.5);
    fy0 = fy0 < 0.0 ? 0.0 : fy0;
    fy1 = fy1 > (double)d->th - 1.0 ? (double)d->th - 1.0 : fy1;
    for (double fy = fy0; fy <= fy1; fy += 1.0) {
        const double yc = fy + 0.5;
        double lo = -1e30, hi = 1e30;
        bool none = false;
        for (int e = 0; e < 3 && !none; e++) {
            const double r = -g * (fabs(A[e]) + fabs(B[e])) - B[e] * yc - C[e];
            if (A[e] > 0.0) {
                lo = fmax(lo, r / A[e]);
            } else if (A[e] < 0.0) {
                hi = fmin(hi, r / A[e]);
            } else if (r > 0.0) {
                none = true;
            }
        }
        if (none || lo > hi) {
            continue;
        }
        double fx0 = ceil(lo - 0.5), fx1 = floor(hi - 0.5);
        fx0 = fx0 < 0.0 ? 0.0 : fx0;
        fx1 = fx1 > (double)d->tw - 1.0 ? (double)d->tw - 1.0 : fx1;
        if (fx0 > fx1) {
            continue;
        }
        const uint32_t y = (uint32_t)fy, x0 = (uint32_t)fx0, x1 = (uint32_t)fx1;
        const float *row = d->z + (size_t)y * d->pitch;
        uint8_t *st = s->state + (size_t)y * d->tw;
        const double zr = Z[0] + a * (x0 + 0.5 - X[0]) + b * (yc - Y[0]);
        for (uint32_t x = x0; x <= x1; x++) {
            const double zc = zr + a * (double)(x - x0);
            const double sd = (double)row[x];
            uint8_t c;
            if (d->greater ? zc - m > sd : zc - m >= sd) {
                c = 1; /* in front: the face passes there */
            } else if (d->greater ? zc + m <= sd : zc + m < sd) {
                c = 2; /* behind: it fails */
            } else {
                *visits += x - x0 + 1u;
                return false; /* undecided */
            }
            if (st[x] == 0) {
                if (!touch(s, y * d->tw + x)) {
                    return false;
                }
                st[x] = c;
            } else if (st[x] != c) {
                *visits += x - x0 + 1u;
                return false; /* one face in front, another behind: a scene point inside */
            }
        }
        *visits += x1 - x0 + 1u;
    }
    return true;
}

bool rd_ve_measure(const IcoSpriteVertex *v, uint32_t nInc, uint32_t nDec, const RdVeDepth *d,
                   const int32_t lim[4], RdVeScratch *s, uint8_t *mask, uint32_t maskBytes,
                   bool sabotage, RdVeCounts *c)
{
    memset(c, 0, sizeof(*c));
    const uint32_t np = rd_ve_prisms(v, nInc, nDec);
    c->prisms = np;
    if (np == 0 || maskBytes * 8u < np || !d->z || !s->state || s->texels < (size_t)d->tw * d->th) {
        return false;
    }
    memset(mask, 0, maskBytes);
    const uint32_t n = nInc + nDec;
    uint32_t *tri = malloc((size_t)np * RD_VB_PRISM_TRIS * sizeof(uint32_t));
    bool *inc = malloc((size_t)np * RD_VB_PRISM_TRIS * sizeof(bool));
    if (!tri || !inc) {
        free(tri);
        free(inc);
        return false;
    }
    for (uint32_t t = 0; t < n; t++) {
        const uint32_t tag = tagOf(&v[(size_t)t * 3u]) - 1u;
        tri[tag] = t;
        inc[tag] = t < nInc;
    }
    for (uint32_t p = 0; p < np; p++) {
        const uint32_t *pt = &tri[p * RD_VB_PRISM_TRIS];
        bool inside = true;
        for (int k = 0; k < RD_VB_PRISM_TRIS && inside && lim; k++) {
            const IcoSpriteVertex *q = &v[(size_t)pt[k] * 3u];
            for (int j = 0; j < 3; j++) {
                inside = inside && q[j].x >= lim[0] && q[j].x <= lim[2] && q[j].y >= lim[1] &&
                         q[j].y <= lim[3];
            }
        }
        if (!inside || !rd_vb_closed(v, pt, &inc[p * RD_VB_PRISM_TRIS], RD_VB_PRISM_TRIS)) {
            continue; /* open, or a corner the GPU may clip: kept */
        }
        c->closed++;
        bool clear = true;
        for (int k = 0; k < RD_VB_PRISM_TRIS && clear && !sabotage; k++) {
            clear = faceClear(&v[(size_t)pt[k] * 3u], d, s, &c->texels);
        }
        untouch(s);
        if (clear) {
            mask[p >> 3] |= (uint8_t)(1u << (p & 7u));
            c->empty++;
        }
    }
    free(tri);
    free(inc);
    return true;
}

uint32_t rd_ve_drop(IcoSpriteVertex *v, uint32_t count[2], const uint8_t *mask, uint32_t maskBytes)
{
    const uint32_t n = (count[0] + count[1]) / 3u;
    const uint32_t np = rd_ve_prisms(v, count[0] / 3u, count[1] / 3u);
    /* the kept prisms numbered again 0, 1, ... in their order, so the strip
     * stays Shadow.c's form (tags 1 .. 8 k, each once) for the pairs' cut
     * and the closure plan after it (rd_volume_pairs_plan.c refuses a tag
     * past the strip's triangles) */
    uint32_t *renum = np ? malloc((size_t)np * sizeof(uint32_t)) : NULL;
    if (!np || !renum) {
        free(renum);
        return n; /* not Shadow.c's: nothing taken out */
    }
    uint32_t kept = 0;
    for (uint32_t p = 0; p < np; p++) {
        const bool out = p / 8u < maskBytes && (mask[p >> 3] >> (p & 7u) & 1u);
        renum[p] = out ? ~0u : kept++;
    }
    uint32_t at = 0, left[2] = {0, 0}, src = 0;
    for (int side = 0; side < 2; side++) {
        const uint32_t nt = count[side] / 3u;
        for (uint32_t t = 0; t < nt; t++, src++) {
            const uint32_t tag = tagOf(&v[(size_t)src * 3u]) - 1u;
            const uint32_t to = renum[tag / RD_VB_PRISM_TRIS];
            if (to == ~0u) {
                continue;
            }
            if (at != src) {
                memmove(&v[(size_t)at * 3u], &v[(size_t)src * 3u], 3u * sizeof(IcoSpriteVertex));
            }
            const uint32_t nt2 = to * RD_VB_PRISM_TRIS + tag % RD_VB_PRISM_TRIS + 1u;
            for (int j = 0; j < 3; j++) {
                IcoSpriteVertex *q = &v[(size_t)at * 3u + (uint32_t)j];
                q->rgba[0] = (uint8_t)nt2;
                q->rgba[1] = (uint8_t)(nt2 >> 8);
                q->rgba[2] = (uint8_t)(nt2 >> 16);
                q->rgba[3] = (uint8_t)(nt2 >> 24);
            }
            at++;
            left[side]++;
        }
    }
    free(renum);
    count[0] = left[0] * 3u;
    count[1] = left[1] * 3u;
    return at;
}
