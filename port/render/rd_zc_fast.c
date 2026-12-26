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

/* ------------------------------------------------------ the kept answers */

/* the live boxes last worked out (rd_zc_fast.h): direct-mapped, a fixed
   44 KB; an entry answers only for the whole key it was made from */
typedef struct ZcAnswer {
    uint32_t serial; /* RdZcFoot.serial; 0: empty */
    int32_t in[4];   /* i0, j0, i1, j1; the whole image: all 0 with whole set */
    uint8_t rule[5]; /* blend, fix, tcc, grey, alpha */
    uint8_t whole, live;
    int32_t box[4];
} ZcAnswer;

#define ZC_ANSWERS 1024u

static ZcAnswer s_ans[ZC_ANSWERS];
static uint64_t s_ansFound, s_ansMade;

static uint32_t answerAt(const ZcAnswer *k)
{
    uint32_t h = k->serial * 0x9E3779B1u + k->whole;
    for (int n = 0; n < 4; n++) {
        h = (h ^ (uint32_t)k->in[n]) * 0x85EBCA6Bu;
        h ^= h >> 15;
    }
    for (int n = 0; n < 5; n++) {
        h = (h ^ k->rule[n]) * 0x01000193u;
    }
    return (h ^ (h >> 16)) & (ZC_ANSWERS - 1u);
}

void rd__zc_box_work(uint64_t *found, uint64_t *made, uint64_t *read)
{
    *found = s_ansFound;
    *made = s_ansMade;
    *read = s_read;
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
   or its rule, the thresholds worked out only where no answer is kept */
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
    ZcAnswer k;
    memset(&k, 0, sizeof(k));
    k.serial = f->serial;
    k.whole = whole;
    if (!whole) {
        memcpy(k.in, in, sizeof(k.in));
    }
    k.rule[0] = a->rule->blend;
    k.rule[1] = a->rule->fix;
    k.rule[2] = a->rule->tcc;
    k.rule[3] = a->grey;
    k.rule[4] = a->alpha;
    ZcAnswer *e = &s_ans[answerAt(&k)];
    if (e->serial == k.serial && e->whole == k.whole && memcmp(e->in, k.in, sizeof(k.in)) == 0 &&
        memcmp(e->rule, k.rule, sizeof(k.rule)) == 0) {
        s_ansFound++;
    } else {
        uint16_t thr[256];
        rd_zc_thresholds(a->rule, a->grey, a->alpha, thr);
        k.live = whole ? wholeLive(f, thr)
                       : rd_zc_live_box_fast(f, thr, in[0], in[1], in[2], in[3], k.box);
        *e = k;
        s_ansMade++;
    }
    if (e->live && !whole) {
        memcpy(out, e->box, sizeof(e->box));
    }
    return e->live != 0u;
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

const RdZcFoot *rd__zc_foot_of(const RdZcImage *t)
{
    if (!t->px || t->w == 0u || t->h == 0u || (uint64_t)t->w * t->h > ZC_FOOT_MAX_TEXELS) {
        return NULL;
    }
    const size_t bytes = (size_t)t->w * t->h * 4u;
    const uint64_t hash = zcHash(t->px, bytes);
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
