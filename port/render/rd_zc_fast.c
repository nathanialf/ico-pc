/* rd_zc_fast.c: the zero cut's sprite test from a footprint table
 * (rd_zc_fast.h says what and why). */
#include "rd_zc_fast.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h" /* RD_WRAP_CLAMP */

/* rd_zero_cut.c wrapIdx's rule: CLAMP clamps, every other mode repeats */
static uint32_t wrapAt(int32_t i, uint32_t n, uint8_t wrap)
{
    if (wrap == RD_WRAP_CLAMP) {
        return i < 0 ? 0u : (uint32_t)i >= n ? n - 1u : (uint32_t)i;
    }
    const int32_t m = i % (int32_t)n;
    return (uint32_t)(m < 0 ? m + (int32_t)n : m);
}

/* the table's index (0 .. n) of footprint origin i: CLAMP's origins left of
   0 read texel 0 twice (class 0), right of n - 1 texel n - 1 twice (the same
   texels as origin n - 1, class n); REPEAT's the origin modulo n, plus one */
static uint32_t classOf(int32_t i, uint32_t n, uint8_t wrap)
{
    if (wrap == RD_WRAP_CLAMP) {
        return i < 0 ? 0u : (uint32_t)i >= n - 1u ? n : (uint32_t)i + 1u;
    }
    const int32_t m = i % (int32_t)n;
    return (uint32_t)(m < 0 ? m + (int32_t)n : m) + 1u;
}

int rd_zc_fast_env(const char *env)
{
    const char *e = env ? env : getenv("ICO_RD_ZC_FAST"); /* the tests only: no config key */
    if (!e || !e[0]) {
        return 1;
    }
    if (strcmp(e, "sabotage") == 0) {
        return 2;
    }
    return e[0] == '0' ? 0 : 1;
}

bool rd_zc_foot_build(RdZcFoot *f, const RdZcImage *t)
{
    memset(f, 0, sizeof(*f));
    if (!t->px || t->w == 0u || t->h == 0u || t->w > 4096u || t->h > 4096u) {
        return false;
    }
    const uint32_t W = t->w + 1u, H = t->h + 1u;
    f->ff = malloc((size_t)W * H * 2u);
    if (!f->ff) {
        return false;
    }
    /* its number, never given twice in 2^32 tables: a kept answer is this table's alone */
    static uint32_t s_serial;
    f->serial = ++s_serial != 0u ? s_serial : ++s_serial;
    f->w = t->w;
    f->h = t->h;
    f->wrapS = t->wrapS;
    f->wrapT = t->wrapT;
    const bool sabotage = rd_zc_fast_env(NULL) == 2;
    /* each class's two texel columns and rows (origin c - 1) */
    for (uint32_t cj = 0; cj < H; cj++) {
        const int32_t j = (int32_t)cj - 1;
        const uint32_t ya = wrapAt(j, t->h, t->wrapT), yb = wrapAt(j + 1, t->h, t->wrapT);
        const uint8_t *ra = t->px + (size_t)ya * t->w * 4u, *rb = t->px + (size_t)yb * t->w * 4u;
        uint8_t *o = f->ff + (size_t)cj * W * 2u;
        for (uint32_t ci = 0; ci < W; ci++) {
            const int32_t i = (int32_t)ci - 1;
            const uint32_t xa = wrapAt(i, t->w, t->wrapS);
            const uint32_t xb = wrapAt(i + 1, t->w, t->wrapS);
            const uint8_t *q[4] = {ra + xa * 4u, ra + xb * 4u, rb + xa * 4u, rb + xb * 4u};
            uint8_t mtc = 0, mta = 0;
            for (int k = 0; k < 4; k++) {
                for (int c = 0; c < 3; c++) {
                    mtc = q[k][c] > mtc ? q[k][c] : mtc;
                }
                mta = q[k][3] > mta ? q[k][3] : mta;
            }
            /* the sabotage: every footprint's maxima halved (live texels lost) */
            o[2u * ci] = sabotage ? (uint8_t)(mtc >> 1) : mtc;
            o[2u * ci + 1u] = sabotage ? (uint8_t)(mta >> 1) : mta;
        }
    }
    for (int c = 0; c < 256; c++) {
        f->wholeFa[c] = -1;
    }
    for (uint32_t cj = 1; cj < H; cj++) {
        const uint8_t *o = f->ff + (size_t)cj * W * 2u;
        for (uint32_t ci = 1; ci < W; ci++) {
            const uint8_t c = o[2u * ci], a = o[2u * ci + 1u];
            if ((int16_t)a > f->wholeFa[c]) {
                f->wholeFa[c] = (int16_t)a;
            }
        }
    }
    return true;
}

void rd_zc_foot_free(RdZcFoot *f)
{
    free(f->ff);
    memset(f, 0, sizeof(*f));
}

void rd_zc_thresholds(const RdZcRule *r, uint32_t grey, uint32_t alpha, uint16_t thr[256])
{
    /* live(c, a) is an up-set in both: thr is non-increasing in c, a
       staircase walked once (at most 512 tests) */
    uint32_t a = 256u;
    for (uint32_t c = 0; c < 256u; c++) {
        while (a > 0u && rd_zc_live(r, c, a - 1u, grey, alpha)) {
            a--;
        }
        thr[c] = (uint16_t)a;
    }
}

static bool wholeLive(const RdZcFoot *f, const uint16_t thr[256])
{
    for (int c = 0; c < 256; c++) {
        if (f->wholeFa[c] >= 0 && (uint16_t)f->wholeFa[c] >= thr[c]) {
            return true;
        }
    }
    return false;
}

/* the footprints read since the start (rd__zc_box_work; the render thread's) */
static uint64_t s_read;

static bool liveAt(const uint8_t *row, uint32_t c, const uint16_t thr[256])
{
    return row[2u * c + 1u] >= thr[row[2u * c]];
}

/* the first live origin of a row in a .. b, b + 1 where none is */
static int32_t firstLive(const RdZcFoot *f, const uint16_t thr[256], const uint8_t *row, int32_t a,
                         int32_t b)
{
    const bool rep = f->wrapS != RD_WRAP_CLAMP;
    int32_t i = a;
    if (a <= b) {
        uint32_t c = classOf(a, f->w, f->wrapS);
        while (i <= b && !liveAt(row, c, thr)) {
            i++;
            c = !rep ? classOf(i, f->w, f->wrapS) : c == f->w ? 1u : c + 1u;
        }
        s_read += (uint64_t)((int64_t)i - a) + (i <= b ? 1u : 0u);
    }
    return i;
}

/* the last live origin of a row in a .. b, a - 1 where none is */
static int32_t lastLive(const RdZcFoot *f, const uint16_t thr[256], const uint8_t *row, int32_t a,
                        int32_t b)
{
    const bool rep = f->wrapS != RD_WRAP_CLAMP;
    int32_t i = b;
    if (a <= b) {
        uint32_t c = classOf(b, f->w, f->wrapS);
        while (i >= a && !liveAt(row, c, thr)) {
            i--;
            c = !rep ? classOf(i, f->w, f->wrapS) : c == 1u ? f->w : c - 1u;
        }
        s_read += (uint64_t)((int64_t)b - i) + (i >= a ? 1u : 0u);
    }
    return i;
}

bool rd_zc_live_box_fast(const RdZcFoot *f, const uint16_t thr[256], int32_t i0, int32_t j0,
                         int32_t i1, int32_t j1, int32_t out[4])
{
    /* from the edges inward: the rows above the first live one and under the
       last whole, of the rows between only what lies outside the columns
       already in the box */
    const size_t W = ((size_t)f->w + 1u) * 2u;
    int32_t top = j0, lo = 0, hi = 0;
    for (; top <= j1; top++) {
        const uint8_t *row = f->ff + classOf(top, f->h, f->wrapT) * W;
        lo = firstLive(f, thr, row, i0, i1);
        if (lo <= i1) {
            hi = lastLive(f, thr, row, lo, i1);
            break;
        }
    }
    if (top > j1) {
        return false;
    }
    int32_t bottom = j1;
    for (; bottom > top; bottom--) {
        const uint8_t *row = f->ff + classOf(bottom, f->h, f->wrapT) * W;
        const int32_t a = firstLive(f, thr, row, i0, i1);
        if (a <= i1) {
            const int32_t b = lastLive(f, thr, row, a, i1);
            lo = a < lo ? a : lo;
            hi = b > hi ? b : hi;
            break;
        }
    }
    for (int32_t j = top + 1; j < bottom && (lo > i0 || hi < i1); j++) {
        const uint8_t *row = f->ff + classOf(j, f->h, f->wrapT) * W;
        lo = firstLive(f, thr, row, i0, lo - 1);
        hi = lastLive(f, thr, row, hi + 1, i1);
    }
    out[0] = lo;
    out[1] = top;
    out[2] = hi;
    out[3] = bottom;
    return true;
}

/* ------------------------------------------------------ the kept cells */

/* What one footprint box of one table answers under one rule and grey, at
   every alpha at once (rd_zc_fast.h).  A sprite of a game's particle command
   reads one of a few cells of its image at a grey of 128, its alpha the only
   thing that changes from sprite to sprite and from picture to picture, and
   a footprint live at an alpha is live at every larger one: so one pass over
   the cell, each footprint's least live alpha, gives every alpha's box.
   Made at a key's second asking (the first is a scan at its own alpha: a
   sprite whose texels never come again pays for no table); a whole image's
   at its first (256 steps).  ZC_CELL_SETS sets of ZC_CELL_WAYS, the least
   recently used of its set put out; allocated at the first use, freed with
   the tables (rd__zc_foot_drop_all) */
#define ZC_CELL_SETS 64u
#define ZC_CELL_WAYS 4u
#define ZC_CELL_SPAN 4112 /* origins a side at most: four repeats of 1024 texels and the rims */

typedef struct ZcCell {
    uint32_t serial; /* RdZcFoot.serial; 0: empty */
    int32_t in[4];   /* i0, j0, i1, j1; the whole image: all 0 with whole set */
    uint8_t rule[4]; /* blend, fix, tcc, grey */
    uint8_t whole, made;
    uint16_t least;     /* the least alpha any footprint is live at, 256 none */
    uint32_t used;      /* the clock of its last use */
    int16_t at[256][4]; /* the live box at each alpha from least on, less i0, j0 */
} ZcCell;

static ZcCell *s_cells; /* ZC_CELL_SETS x ZC_CELL_WAYS, NULL: none yet */
static uint32_t s_cellClock;
static uint64_t s_ansFound, s_ansMade;

void rd__zc_box_work(uint64_t *found, uint64_t *made, uint64_t *read)
{
    *found = s_ansFound;
    *made = s_ansMade;
    *read = s_read;
}

/* k's cell: the kept one, or the one put out for it (its made 0); NULL: no
   memory */
static ZcCell *cellOf(const ZcCell *k)
{
    if (!s_cells) {
        s_cells = calloc((size_t)ZC_CELL_SETS * ZC_CELL_WAYS, sizeof(*s_cells));
        if (!s_cells) {
            return NULL;
        }
    }
    uint32_t h = k->serial * 0x9E3779B1u + k->whole;
    for (int n = 0; n < 4; n++) {
        h = (h ^ (uint32_t)k->in[n]) * 0x85EBCA6Bu;
        h ^= h >> 15;
    }
    for (int n = 0; n < 4; n++) {
        h = (h ^ k->rule[n]) * 0x01000193u;
    }
    ZcCell *set = &s_cells[((h ^ (h >> 16)) & (ZC_CELL_SETS - 1u)) * ZC_CELL_WAYS], *old = set;
    for (uint32_t w = 0; w < ZC_CELL_WAYS; w++) {
        ZcCell *e = &set[w];
        if (e->serial == k->serial && e->whole == k->whole &&
            memcmp(e->in, k->in, sizeof(k->in)) == 0 &&
            memcmp(e->rule, k->rule, sizeof(k->rule)) == 0) {
            e->used = ++s_cellClock;
            return e;
        }
        old = e->serial == 0u || (old->serial != 0u && e->used < old->used) ? e : old;
    }
    old->serial = 0;
    return old;
}

/* the least alpha a footprint (fc, fa) is live at under the rule and grey,
   256 none: rd_zc_live's arithmetic turned round, the term min((Cs F) >> 7,
   255) nonzero from Cs F = 128 on.  req[fc]: 128 times the least F that does,
   0 none */
static void leastF(const uint8_t rule[4], uint32_t req[256])
{
    for (uint32_t c = 0; c < 256u; c++) {
        const uint32_t cs = (c * rule[3]) >> 7 > 255u ? 255u : (c * rule[3]) >> 7;
        req[c] = cs == 0u ? 0u : (128u + cs - 1u) / cs * 128u;
    }
}

static uint32_t leastAlpha(const uint8_t rule[4], uint32_t req, uint32_t fa)
{
    if (req == 0u) {
        return 256u;
    }
    if (rule[0] != RD_BLEND_CS_AS_ADD_CD && rule[0] != RD_BLEND_CD_SUB_CS_AS) {
        return (uint32_t)rule[1] * 128u >= req ? 0u : 256u; /* FIX: at every alpha or at none */
    }
    if (rule[2] != RD_TCC_RGBA) {
        return req / 128u; /* the sprite's alpha is F */
    }
    if (fa == 0u) {
        return 256u;
    }
    const uint32_t a = (req + fa - 1u) / fa;
    return a > 255u ? 256u : a;
}

uint32_t rd_zc_least_alpha(const RdZcRule *r, uint32_t grey, uint32_t mtc, uint32_t mta)
{
    const uint8_t rule[4] = {r->blend, r->fix, r->tcc, (uint8_t)grey};
    uint32_t req[256];
    leastF(rule, req);
    return leastAlpha(rule, req[mtc], mta);
}

/* cell e's answers at every alpha from f; false: its box is past the span
   (asked again by scan) */
static bool cellMake(ZcCell *e, const RdZcFoot *f)
{
    uint32_t req[256];
    leastF(e->rule, req);
    uint32_t least = 256;
    if (e->whole) {
        for (uint32_t c = 0; c < 256u; c++) {
            if (f->wholeFa[c] >= 0) {
                const uint32_t a = leastAlpha(e->rule, req[c], (uint32_t)f->wholeFa[c]);
                least = a < least ? a : least;
            }
        }
        e->least = (uint16_t)least;
        e->made = 1;
        return true;
    }
    static uint16_t col[ZC_CELL_SPAN];
    const int32_t nx = e->in[2] - e->in[0] + 1, ny = e->in[3] - e->in[1] + 1;
    if (nx <= 0 || ny <= 0 || nx > ZC_CELL_SPAN || ny > ZC_CELL_SPAN) {
        return false;
    }
    /* first the edges at each least alpha alone, then for that alpha and all
       below it */
    for (int a = 0; a < 256; a++) {
        e->at[a][0] = e->at[a][1] = INT16_MAX;
        e->at[a][2] = e->at[a][3] = -1;
    }
    for (int32_t i = 0; i < nx; i++) {
        col[i] = 256;
    }
    const size_t W = ((size_t)f->w + 1u) * 2u;
    const bool rep = f->wrapS != RD_WRAP_CLAMP;
    for (int32_t j = 0; j < ny; j++) {
        const uint8_t *row = f->ff + classOf(e->in[1] + j, f->h, f->wrapT) * W;
        uint32_t c = classOf(e->in[0], f->w, f->wrapS), rowLeast = 256;
        for (int32_t i = 0; i < nx; i++) {
            const uint32_t a = leastAlpha(e->rule, req[row[2u * c]], row[2u * c + 1u]);
            rowLeast = a < rowLeast ? a : rowLeast;
            col[i] = a < col[i] ? (uint16_t)a : col[i];
            c = !rep ? classOf(e->in[0] + i + 1, f->w, f->wrapS) : c == f->w ? 1u : c + 1u;
        }
        if (rowLeast < 256u) {
            int16_t *b = e->at[rowLeast];
            b[1] = b[1] > (int16_t)j ? (int16_t)j : b[1];
            b[3] = (int16_t)j;
            least = rowLeast < least ? rowLeast : least;
        }
    }
    s_read += (uint64_t)nx * (uint64_t)ny;
    for (int32_t i = 0; i < nx; i++) {
        if (col[i] < 256u) {
            int16_t *b = e->at[col[i]];
            b[0] = b[0] > (int16_t)i ? (int16_t)i : b[0];
            b[2] = (int16_t)i;
        }
    }
    for (int a = 1; a < 256; a++) {
        int16_t *b = e->at[a];
        const int16_t *p = e->at[a - 1];
        b[0] = p[0] < b[0] ? p[0] : b[0];
        b[1] = p[1] < b[1] ? p[1] : b[1];
        b[2] = p[2] > b[2] ? p[2] : b[2];
        b[3] = p[3] > b[3] ? p[3] : b[3];
    }
    e->least = (uint16_t)least;
    e->made = 1;
    return true;
}

size_t rd__zc_cells_bytes(void)
{
    return s_cells ? (size_t)ZC_CELL_SETS * ZC_CELL_WAYS * sizeof(*s_cells) : 0u;
}

static void cellsFree(void)
{
    free(s_cells);
    s_cells = NULL;
}

/* rd_zero_cut.c's, the same arithmetic */
static int32_t floorDiv16(int32_t v)
{
    return v >= 0 ? v / 16 : -((-v + 15) / 16);
}

static void axisCut(int32_t a, int32_t b, float sa, float sb, uint32_t n, int32_t lo, int32_t hi,
                    int32_t o, int32_t pad, int32_t r0, int32_t r1, int32_t *x0, int32_t *x1)
{
    *x0 = r0;
    *x1 = r1;
    const double span = ((double)sb - (double)sa) * (double)n;
    if (fabs(span) < 1e-6 || a == b) {
        return;
    }
    const double ua = ((double)lo - 0.5) / (double)n, ub = ((double)hi + 2.5) / (double)n;
    const double ga = (double)a / 16.0, gb = (double)b / 16.0;
    const double pa = ga + (ua - (double)sa) / ((double)sb - (double)sa) * (gb - ga);
    const double pb = ga + (ub - (double)sa) / ((double)sb - (double)sa) * (gb - ga);
    const double lo2 = pa < pb ? pa : pb, hi2 = pa < pb ? pb : pa;
    if (!isfinite(lo2) || !isfinite(hi2)) {
        return;
    }
    const double c0 = floor(lo2) - (double)o - (double)pad;
    const double c1 = ceil(hi2) - (double)o + (double)pad;
    if (c0 > (double)r0) {
        *x0 = c0 > (double)r1 ? r1 + 1 : (int32_t)c0;
    }
    if (c1 < (double)r1) {
        *x1 = c1 < (double)r0 ? r0 - 1 : (int32_t)c1;
    }
}

/* what a sprite's footprints are asked with: the thresholds at hand (thr),
   or its rule, answered from its kept cell */
typedef struct ZcAsk {
    const uint16_t *thr;
    const RdZcRule *rule;
    uint8_t grey, alpha;
} ZcAsk;

/* whether a footprint of the box (whole: of the image) is live, and the live
   ones' box (whole: not set) */
static bool ask(const RdZcFoot *f, const ZcAsk *a, bool whole, const int32_t in[4], int32_t out[4])
{
    if (a->thr) {
        return whole ? wholeLive(f, a->thr)
                     : rd_zc_live_box_fast(f, a->thr, in[0], in[1], in[2], in[3], out);
    }
    ZcCell k;
    k.serial = f->serial;
    k.whole = whole;
    memset(k.in, 0, sizeof(k.in));
    if (!whole) {
        memcpy(k.in, in, sizeof(k.in));
    }
    /* the rule as far as the term reads it: added or subtracted alike, FIX or
       the texel's and the sprite's alpha */
    const bool as =
        a->rule->blend == RD_BLEND_CS_AS_ADD_CD || a->rule->blend == RD_BLEND_CD_SUB_CS_AS;
    k.rule[0] = as ? RD_BLEND_CS_AS_ADD_CD : RD_BLEND_CS_FIX_ADD_CD;
    k.rule[1] = as ? 0u : a->rule->fix;
    k.rule[2] = as ? a->rule->tcc : 0u;
    k.rule[3] = a->grey;
    ZcCell *e = cellOf(&k);
    bool made = e != NULL && e->serial != 0u && e->made != 0u;
    s_ansFound += made;
    s_ansMade += !made;
    if (e != NULL && !made) {
        /* a key asked before, or a whole image: every alpha worked out */
        const bool again = e->serial != 0u;
        e->serial = k.serial;
        e->whole = k.whole;
        memcpy(e->in, k.in, sizeof(k.in));
        memcpy(e->rule, k.rule, sizeof(k.rule));
        e->made = 0;
        e->used = s_cellClock;
        made = (again || whole) && cellMake(e, f);
    }
    if (!made) {
        uint16_t thr[256];
        rd_zc_thresholds(a->rule, a->grey, a->alpha, thr);
        return whole ? wholeLive(f, thr)
                     : rd_zc_live_box_fast(f, thr, in[0], in[1], in[2], in[3], out);
    }
    if (a->alpha < e->least) {
        return false;
    }
    if (!whole) {
        const int16_t *b = e->at[a->alpha];
        out[0] = in[0] + b[0];
        out[1] = in[1] + b[1];
        out[2] = in[0] + b[2];
        out[3] = in[1] + b[3];
    }
    return true;
}

static int spriteCut(const RdZcFoot *f, const ZcAsk *a, const RdZcSprite *s, bool minified,
                     int32_t ox, int32_t oy, int32_t pad, int32_t rect[4], int32_t box[4])
{
    const int32_t lx = s->c0x < s->c1x ? s->c0x : s->c1x, hx = s->c0x < s->c1x ? s->c1x : s->c0x;
    const int32_t ly = s->c0y < s->c1y ? s->c0y : s->c1y, hy = s->c0y < s->c1y ? s->c1y : s->c0y;
    rect[0] = floorDiv16(lx) - ox - RD_ZC_PAD;
    rect[1] = floorDiv16(ly) - oy - RD_ZC_PAD;
    rect[2] = -floorDiv16(-hx) - ox + RD_ZC_PAD;
    rect[3] = -floorDiv16(-hy) - oy + RD_ZC_PAD;
    const float su0 = s->s0 < s->s1 ? s->s0 : s->s1, su1 = s->s0 < s->s1 ? s->s1 : s->s0;
    const float tv0 = s->t0 < s->t1 ? s->t0 : s->t1, tv1 = s->t0 < s->t1 ? s->t1 : s->t0;
    const double fi0 = floor((double)su0 * f->w - 0.5) - 1.0,
                 fi1 = floor((double)su1 * f->w - 0.5) + 1.0;
    const double fj0 = floor((double)tv0 * f->h - 0.5) - 1.0,
                 fj1 = floor((double)tv1 * f->h - 0.5) + 1.0;
    int32_t live[4];
    if (minified || !isfinite(fi0) || !isfinite(fi1) || !isfinite(fj0) || !isfinite(fj1) ||
        fi1 - fi0 > 4.0 * f->w || fj1 - fj0 > 4.0 * f->h) {
        /* the whole image: only whether any footprint is live */
        if (!ask(f, a, true, NULL, NULL)) {
            return RD_ZC_DEAD;
        }
        memcpy(box, rect, 4 * sizeof(int32_t));
        return RD_ZC_WHOLE;
    }
    const int32_t in[4] = {(int32_t)fi0, (int32_t)fj0, (int32_t)fi1, (int32_t)fj1};
    if (!ask(f, a, false, in, live)) {
        return RD_ZC_DEAD;
    }
    axisCut(s->c0x, s->c1x, s->s0, s->s1, f->w, live[0], live[2], ox, pad, rect[0], rect[2],
            &box[0], &box[2]);
    axisCut(s->c0y, s->c1y, s->t0, s->t1, f->h, live[1], live[3], oy, pad, rect[1], rect[3],
            &box[1], &box[3]);
    if (box[0] > box[2] || box[1] > box[3]) {
        box[0] = box[2] = rect[0];
        box[1] = box[3] = rect[1];
        box[2] -= 1;
    }
    return memcmp(box, rect, 4 * sizeof(int32_t)) == 0 ? RD_ZC_WHOLE : RD_ZC_LIVE;
}

int rd_zc_sprite_cut_fast(const RdZcFoot *f, const uint16_t thr[256], const RdZcSprite *s,
                          bool minified, int32_t ox, int32_t oy, int32_t pad, int32_t rect[4],
                          int32_t box[4])
{
    const ZcAsk a = {thr, NULL, 0, 0};
    return spriteCut(f, &a, s, minified, ox, oy, pad, rect, box);
}

int rd_zc_sprite_cut_kept(const RdZcFoot *f, const RdZcRule *r, const RdZcSprite *s, bool minified,
                          int32_t ox, int32_t oy, int32_t pad, int32_t rect[4], int32_t box[4])
{
    const ZcAsk a = {NULL, r, s->grey, s->alpha};
    return spriteCut(f, &a, s, minified, ox, oy, pad, rect, box);
}

/* ------------------------------------------------------ the kept tables */

/* At most ZC_FOOT_KEPT tables and ZC_FOOT_KEPT_BYTES of tables and texel
   copies together (rd_zc_fast.h), the least recently used out first; all
   freed at rd_shutdown (the end, a device rebuild, a loss) */
#define ZC_FOOT_MAX_TEXELS (1024u * 1024u) /* a larger image takes the reference */

typedef struct ZcKept {
    RdZcFoot foot;
    uint8_t *texels; /* the bytes it was made from (w h 4) */
    uint64_t hash;   /* zcHash of those bytes */
    size_t bytes;    /* the table's and the copy's bytes */
    uint32_t used;   /* the clock of its last use */
} ZcKept;

static ZcKept s_kept[ZC_FOOT_KEPT];

static uint32_t s_clock, s_made, s_found, s_out;
static size_t s_keptBytes;

/* a 64-bit hash of n bytes, eight at a time over four lanes (the lookup's
   key; a match is still compared byte for byte) */
static uint64_t zcHash(const uint8_t *p, size_t n)
{
    const uint64_t K = 0x9E3779B97F4A7C15ull;
    uint64_t h[4] = {K, K ^ 1u, K ^ 2u, K ^ 3u};
    size_t i = 0;
    for (; i + 32u <= n; i += 32u) {
        for (int l = 0; l < 4; l++) {
            uint64_t w;
            memcpy(&w, p + i + 8u * (size_t)l, 8);
            h[l] = (h[l] ^ w) * K;
            h[l] ^= h[l] >> 29;
        }
    }
    uint64_t r = (uint64_t)n * K;
    for (; i < n; i++) {
        r = (r ^ p[i]) * 0x100000001B3ull;
    }
    for (int l = 0; l < 4; l++) {
        r = (r ^ h[l]) * K;
        r ^= r >> 31;
    }
    return r;
}

static void keptFree(ZcKept *k)
{
    if (k->foot.ff) {
        s_keptBytes -= k->bytes;
    }
    rd_zc_foot_free(&k->foot);
    free(k->texels);
    memset(k, 0, sizeof(*k));
}

/* the least recently used kept table (-1: none kept) */
static int keptOldest(void)
{
    int at = -1;
    for (int k = 0; k < ZC_FOOT_KEPT; k++) {
        if (s_kept[k].foot.ff && (at < 0 || s_kept[k].used < s_kept[at].used)) {
            at = k;
        }
    }
    return at;
}

/* which table a texture's texels at a stamp had (RdTexRec.texels: a number
   given once, moved by every change), so the hash and the compare are done
   once a change and not at every command */
typedef struct ZcStamp {
    uint64_t texels; /* 0: empty */
    uint32_t serial; /* the table's RdZcFoot.serial (put out: no table has it) */
    uint8_t wrapS, wrapT;
} ZcStamp;

#define ZC_STAMPS 16u

static ZcStamp s_stamp[ZC_STAMPS];
static uint32_t s_stampAt;
static uint64_t s_hashed; /* the texels' bytes read for a table since the start */

uint64_t rd__zc_foot_hashed(void)
{
    return s_hashed;
}

static const RdZcFoot *footOf(const RdZcImage *t);

const RdZcFoot *rd__zc_foot_of_texels(const RdZcImage *t, uint64_t texels)
{
    if (texels == 0u) {
        return footOf(t);
    }
    for (uint32_t n = 0; n < ZC_STAMPS; n++) {
        const ZcStamp *q = &s_stamp[n];
        if (q->texels != texels || q->wrapS != t->wrapS || q->wrapT != t->wrapT) {
            continue;
        }
        for (int k = 0; k < ZC_FOOT_KEPT; k++) {
            RdZcFoot *f = &s_kept[k].foot;
            if (f->ff && f->serial == q->serial && f->w == t->w && f->h == t->h) {
                s_kept[k].used = ++s_clock;
                s_found++;
                return f;
            }
        }
        s_stamp[n].texels = 0; /* put out since */
    }
    const RdZcFoot *f = footOf(t);
    if (f) {
        s_stamp[s_stampAt] = (ZcStamp){texels, f->serial, t->wrapS, t->wrapT};
        s_stampAt = (s_stampAt + 1u) % ZC_STAMPS;
    }
    return f;
}

const RdZcFoot *rd__zc_foot_of(const RdZcImage *t)
{
    return footOf(t);
}

static const RdZcFoot *footOf(const RdZcImage *t)
{
    if (!t->px || t->w == 0u || t->h == 0u || (uint64_t)t->w * t->h > ZC_FOOT_MAX_TEXELS) {
        return NULL;
    }
    const size_t bytes = (size_t)t->w * t->h * 4u;
    const uint64_t hash = zcHash(t->px, bytes);
    s_hashed += bytes;
    /* a table of the same size, wrap and hash whose texels are these bytes */
    for (int k = 0; k < ZC_FOOT_KEPT; k++) {
        RdZcFoot *f = &s_kept[k].foot;
        if (f->ff && s_kept[k].hash == hash && f->w == t->w && f->h == t->h &&
            f->wrapS == t->wrapS && f->wrapT == t->wrapT &&
            memcmp(s_kept[k].texels, t->px, bytes) == 0) {
            s_kept[k].used = ++s_clock;
            s_found++;
            return f;
        }
    }
    /* else made in an empty slot, the least recently used put out first
       until the count and the bytes fit */
    const size_t need = bytes + (size_t)(t->w + 1u) * (t->h + 1u) * 2u;
    if (need > ZC_FOOT_KEPT_BYTES) {
        return NULL;
    }
    int slot = -1;
    for (;;) {
        for (int k = 0; k < ZC_FOOT_KEPT && slot < 0; k++) {
            slot = s_kept[k].foot.ff ? -1 : k;
        }
        if (slot >= 0 && s_keptBytes + need <= ZC_FOOT_KEPT_BYTES) {
            break;
        }
        const int old = keptOldest();
        if (old < 0) {
            break; /* nothing kept: the slot is free and the bytes fit */
        }
        keptFree(&s_kept[old]);
        s_out++;
    }
    ZcKept *e = &s_kept[slot];
    keptFree(e);
    e->texels = malloc(bytes);
    if (!e->texels || !rd_zc_foot_build(&e->foot, t)) {
        keptFree(e);
        return NULL;
    }
    memcpy(e->texels, t->px, bytes);
    e->hash = hash;
    e->bytes = need;
    e->used = ++s_clock;
    s_keptBytes += need;
    s_made++;
    return &e->foot;
}

void rd__zc_foot_drop_all(void)
{
    for (int k = 0; k < ZC_FOOT_KEPT; k++) {
        keptFree(&s_kept[k]);
    }
    s_keptBytes = 0;
    memset(s_stamp, 0, sizeof(s_stamp));
    cellsFree();
}

void rd__zc_foot_kept(uint32_t *count, size_t *bytes)
{
    uint32_t n = 0;
    for (int k = 0; k < ZC_FOOT_KEPT; k++) {
        n += s_kept[k].foot.ff != NULL;
    }
    *count = n;
    *bytes = s_keptBytes;
}

void rd__zc_foot_take(uint32_t *made, uint32_t *found, uint32_t *out)
{
    *made = s_made;
    *found = s_found;
    *out = s_out;
    s_made = s_found = s_out = 0;
}

void rd__zc_foot_peek(uint32_t *made, uint32_t *found)
{
    *made = s_made;
    *found = s_found;
}
