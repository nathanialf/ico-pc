/* rd_volume_pairs_plan.c: the shadow volumes' side quads that cancel, pure
 * (rd_volume_pairs_plan.h says what, when and how far it is exact). */
#include "rd_volume_pairs_plan.h"

#include <stdlib.h>
#include <string.h>

#include "rd_volume_bounds_plan.h" /* rd_vb_tri_wide, RD_VB_PRISM_TRIS */

typedef struct Slot {
    uint64_t k[4]; /* the sorted corner keys */
    uint32_t tri;  /* the quad's first triangle (its second is tri2) */
    uint32_t tri2;
    uint8_t used, inc, taken;
    uint64_t diag; /* the diagonal's two keys folded */
} Slot;

void rd_vp_scratch_free(RdVpScratch *s)
{
    free(s->byTag);
    free(s->drop);
    free(s->slots);
    memset(s, 0, sizeof(*s));
}

static uint32_t tagOf(const IcoSpriteVertex *v)
{
    return (uint32_t)v->rgba[0] | (uint32_t)v->rgba[1] << 8 | (uint32_t)v->rgba[2] << 16 |
           (uint32_t)v->rgba[3] << 24;
}

static uint64_t keyOf(const IcoSpriteVertex *v)
{
    return (uint64_t)v->x << 48 | (uint64_t)v->y << 32 | v->z;
}

static bool grow(RdVpScratch *s, uint32_t n)
{
    if (n > s->cap) {
        const uint32_t cap = n + n / 2u;
        uint32_t *b = realloc(s->byTag, sizeof(uint32_t) * cap);
        if (!b) {
            return false;
        }
        s->byTag = b;
        uint8_t *d = realloc(s->drop, cap);
        if (!d) {
            return false;
        }
        s->drop = d;
        s->cap = cap;
    }
    /* 3 quads a prism (n / 8 prisms), the table at most half full */
    uint32_t want = 16;
    while (want < (n / RD_VB_PRISM_TRIS) * 3u * 2u) {
        want *= 2u;
    }
    if (want > s->slotCap) {
        Slot *t = realloc(s->slots, sizeof(Slot) * want);
        if (!t) {
            return false;
        }
        s->slots = t;
        s->slotCap = want;
    }
    return true;
}

static bool inside(const IcoSpriteVertex *c, const int32_t lim[4])
{
    return !lim || (c->x >= lim[0] && c->y >= lim[1] && c->x <= lim[2] && c->y <= lim[3]);
}

/* the turn a -> b -> c: +1 or -1 when wide (rd_vb_tri_wide), 0 when not */
static int turn(const IcoSpriteVertex *a, const IcoSpriteVertex *b, const IcoSpriteVertex *c)
{
    if (!rd_vb_tri_wide(a->x, a->y, b->x, b->y, c->x, c->y)) {
        return 0;
    }
    const int64_t cross = ((int64_t)b->x - a->x) * ((int64_t)c->y - a->y) -
                          ((int64_t)b->y - a->y) * ((int64_t)c->x - a->x);
    return cross > 0 ? 1 : -1;
}

/* the quad of triangles p and q of v (their vertices): a candidate (rd_volume_pairs_plan.h)?
 * Its sorted keys in k and its diagonal folded in diag. */
static bool quadOf(const IcoSpriteVertex *p, const IcoSpriteVertex *q, const int32_t lim[4],
                   uint64_t k[4], uint64_t *diag)
{
    const IcoSpriteVertex *d[2] = {NULL, NULL}; /* the shared corners */
    const IcoSpriteVertex *o[2] = {NULL, NULL}; /* the far corner of p, of q */
    int nd = 0;
    for (int i = 0; i < 3; i++) {
        if (!inside(&p[i], lim) || !inside(&q[i], lim)) {
            return false;
        }
        int same = 0;
        for (int j = 0; j < 3; j++) {
            same += keyOf(&p[i]) == keyOf(&q[j]);
        }
        if (same > 1) {
            return false; /* a repeated corner in q */
        }
        if (same) {
            if (nd == 2) {
                return false;
            }
            d[nd++] = &p[i];
        } else if (o[0]) {
            return false; /* two corners of p not in q */
        } else {
            o[0] = &p[i];
        }
    }
    if (nd != 2 || !o[0] || keyOf(d[0]) == keyOf(d[1])) {
        return false;
    }
    for (int j = 0; j < 3; j++) {
        if (keyOf(&q[j]) != keyOf(d[0]) && keyOf(&q[j]) != keyOf(d[1])) {
            o[1] = &q[j];
        }
    }
    if (!o[1] || keyOf(o[1]) == keyOf(o[0])) {
        return false;
    }
    /* the outline A C B D, every turn wide and of one orientation */
    const IcoSpriteVertex *r[4] = {d[0], o[0], d[1], o[1]};
    const int t0 = turn(r[0], r[1], r[2]);
    if (t0 == 0) {
        return false;
    }
    for (int i = 1; i < 4; i++) {
        if (turn(r[i], r[(i + 1) & 3], r[(i + 2) & 3]) != t0) {
            return false;
        }
    }
    uint64_t u[4] = {keyOf(r[0]), keyOf(r[1]), keyOf(r[2]), keyOf(r[3])};
    for (int i = 1; i < 4; i++) {
        for (int j = i; j > 0 && u[j - 1] > u[j]; j--) {
            const uint64_t t = u[j];
            u[j] = u[j - 1];
            u[j - 1] = t;
        }
    }
    memcpy(k, u, sizeof(u));
    const uint64_t a = keyOf(d[0]), b = keyOf(d[1]);
    *diag = (a < b ? a : b) ^ ((a < b ? b : a) * 0x9E3779B97F4A7C15ull);
    return true;
}

static uint32_t hashOf(const uint64_t k[4])
{
    uint64_t h = 0x84222325CBF29CE4ull;
    for (int i = 0; i < 4; i++) {
        h ^= k[i];
        h *= 0x100000001B3ull;
        h ^= h >> 29;
    }
    return (uint32_t)(h ^ (h >> 32));
}

uint32_t rd_vp_cut(IcoSpriteVertex *v, uint32_t *nInc, uint32_t *nDec, const int32_t lim[4],
                   bool sabotage, RdVpScratch *s, RdVpStats *st)
{
    memset(st, 0, sizeof(*st));
    const uint32_t ni = *nInc, n = ni + *nDec;
    if (n == 0 || n % RD_VB_PRISM_TRIS || !grow(s, n)) {
        return 0;
    }
    uint32_t *byTag = s->byTag;
    for (uint32_t t = 0; t < n; t++) {
        byTag[t] = n;
    }
    for (uint32_t t = 0; t < n; t++) {
        const IcoSpriteVertex *p = &v[(size_t)t * 3u];
        const uint32_t tag = tagOf(p);
        if (tag == 0 || tag > n || byTag[tag - 1] != n || tagOf(&p[1]) != tag ||
            tagOf(&p[2]) != tag) {
            return 0; /* not Shadow.c's prisms */
        }
        byTag[tag - 1] = t;
    }
    const uint32_t np = n / RD_VB_PRISM_TRIS;
    st->prisms = np;
    Slot *tab = s->slots;
    const uint32_t mask = s->slotCap - 1u;
    memset(tab, 0, sizeof(Slot) * s->slotCap);
    memset(s->drop, 0, n);
    static const uint8_t kQuad[3][2] = {{0, 1}, {3, 4}, {6, 7}};
    for (uint32_t p = 0; p < np; p++) {
        for (int qi = 0; qi < 3; qi++) {
            const uint32_t a = byTag[p * RD_VB_PRISM_TRIS + kQuad[qi][0]];
            const uint32_t b = byTag[p * RD_VB_PRISM_TRIS + kQuad[qi][1]];
            const bool inc = a < ni;
            uint64_t k[4], diag;
            if (inc != (b < ni) || !quadOf(&v[(size_t)a * 3u], &v[(size_t)b * 3u], lim, k, &diag)) {
                continue;
            }
            st->quads++;
            /* an untaken quad of the other list with the same corners, else
             * this one entered */
            uint32_t h = hashOf(k) & mask;
            Slot *hit = NULL;
            while (tab[h].used) {
                if (!tab[h].taken && tab[h].inc != inc && memcmp(tab[h].k, k, sizeof(k)) == 0) {
                    hit = &tab[h];
                    break;
                }
                h = (h + 1u) & mask;
            }
            if (hit) {
                hit->taken = 1;
                st->pairs++;
                st->sameDiag += hit->diag == diag;
                if (!sabotage || hit->inc) {
                    s->drop[hit->tri] = s->drop[hit->tri2] = 1;
                }
                if (!sabotage || inc) {
                    s->drop[a] = s->drop[b] = 1;
                }
                continue;
            }
            Slot *e = &tab[h];
            memcpy(e->k, k, sizeof(k));
            e->tri = a;
            e->tri2 = b;
            e->used = 1;
            e->inc = inc;
            e->diag = diag;
        }
    }
    if (st->pairs == 0) {
        return 0;
    }
    /* the kept triangles moved down in place, each list in its order */
    uint32_t at = 0, keptInc = 0;
    for (uint32_t t = 0; t < n; t++) {
        if (s->drop[t]) {
            continue;
        }
        if (at != t) {
            memcpy(&v[(size_t)at * 3u], &v[(size_t)t * 3u], 3u * sizeof(IcoSpriteVertex));
        }
        at++;
        keptInc += t < ni;
    }
    st->dropped = n - at;
    *nInc = keptInc;
    *nDec = at - keptInc;
    return st->dropped;
}
