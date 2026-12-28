/* rd_zero_cut.c: lists 4-6's additive and subtractive VU work that adds
 * nothing to SCENE's colour left undrawn where SCENE's alpha is written
 * again before anything reads it (rd_zero_cut.h says what, why and the
 * rules).
 *
 *   rd_zc_state_kind .. rd_zc_runs   pure (rd_zero_cut_test calls them alone)
 *   rd__zc_scan_*     the proof over a replay's commands (rd_store_plan.c)
 *   rd__zc_skip       rd_replay_vu.c doVuDraw: a command not drawn, or a
 *                     particle command's runs worked out (rd__zc_runs_of)
 *   rd__zc_selftest   the unit against the whole draws on the device, byte
 *                     for byte (the file's end) */
#include "rd_zero_cut.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_alpha_drop.h" /* rd_adrop_effect: what a command does to SCENE's alpha */
#include "rd_mesh.h"
#include "rd_nodiscard.h" /* the twins' queue: rd__pipeline_twin_* */
#include "shader_consts.h"
#include "rd_rc_words.h" /* RD_RC_DEFAULT_WORDS */
#include "rd_zc_fast.h"  /* the sprite test from a footprint table */
#include "rd_zc_judge.h" /* the sprite check timed in play */

/* ------------------------------------------------------------ the pure part */

int rd_zc_state_kind(uint8_t type, const RdDrawState *d)
{
    if (!d->abe || d->pabe || d->test.date != RD_DATE_OFF || d->zwrite != RD_ZWRITE_OFF) {
        return RD_ZC_KIND_NONE;
    }
    const bool fixForm = d->blend == RD_BLEND_CS_FIX_ADD_CD || d->blend == RD_BLEND_CD_SUB_CS_FIX;
    const bool asForm = d->blend == RD_BLEND_CS_AS_ADD_CD || d->blend == RD_BLEND_CD_SUB_CS_AS;
    if (type == RDC_MESH) {
        return fixForm && d->blendFix == 0u ? RD_ZC_KIND_MESH0 : RD_ZC_KIND_NONE;
    }
    if (type == RDC_PARTICLES && (fixForm || asForm)) {
        return RD_ZC_KIND_SPRITES;
    }
    return RD_ZC_KIND_NONE;
}

static uint32_t mod7(uint32_t a, uint32_t b)
{
    const uint32_t v = (a * b) >> 7;
    return v > 255u ? 255u : v;
}

bool rd_zc_live(const RdZcRule *r, uint32_t mtc, uint32_t mta, uint32_t grey, uint32_t alpha)
{
    const uint32_t cs = mod7(mtc, grey);
    uint32_t f = r->fix;
    if (r->blend == RD_BLEND_CS_AS_ADD_CD || r->blend == RD_BLEND_CD_SUB_CS_AS) {
        f = r->tcc == RD_TCC_RGBA ? mod7(mta, alpha) : alpha;
    }
    return mod7(cs, f) != 0u;
}

static uint32_t wrapIdx(int32_t i, uint32_t n, uint8_t wrap)
{
    if (wrap == RD_WRAP_CLAMP) {
        return i < 0 ? 0u : (uint32_t)i >= n ? n - 1u : (uint32_t)i;
    }
    const int32_t m = i % (int32_t)n;
    return (uint32_t)(m < 0 ? m + (int32_t)n : m);
}

bool rd_zc_live_box(const RdZcImage *t, const RdZcRule *r, uint32_t grey, uint32_t alpha,
                    int32_t i0, int32_t j0, int32_t i1, int32_t j1, int32_t out[4])
{
    bool any = false;
    for (int32_t j = j0; j <= j1; j++) {
        const uint32_t ya = wrapIdx(j, t->h, t->wrapT), yb = wrapIdx(j + 1, t->h, t->wrapT);
        for (int32_t i = i0; i <= i1; i++) {
            const uint32_t xa = wrapIdx(i, t->w, t->wrapS), xb = wrapIdx(i + 1, t->w, t->wrapS);
            const uint8_t *q[4] = {
                t->px + ((size_t)ya * t->w + xa) * 4u, t->px + ((size_t)ya * t->w + xb) * 4u,
                t->px + ((size_t)yb * t->w + xa) * 4u, t->px + ((size_t)yb * t->w + xb) * 4u};
            uint32_t mtc = 0, mta = 0;
            for (int k = 0; k < 4; k++) {
                for (int c = 0; c < 3; c++) {
                    mtc = q[k][c] > mtc ? q[k][c] : mtc;
                }
                mta = q[k][3] > mta ? q[k][3] : mta;
            }
            if (!rd_zc_live(r, mtc, mta, grey, alpha)) {
                continue;
            }
            if (!any) {
                out[0] = out[2] = i;
                out[1] = out[3] = j;
                any = true;
            } else {
                out[0] = i < out[0] ? i : out[0];
                out[2] = i > out[2] ? i : out[2];
                out[1] = j < out[1] ? j : out[1];
                out[3] = j > out[3] ? j : out[3];
            }
        }
    }
    return any;
}

static int32_t floorDiv16(int32_t v)
{
    return v >= 0 ? v / 16 : -((-v + 15) / 16);
}

/* the live interval along one axis: corners at GS a, b (1/16) with ST sa,
   sb; texels n; live footprint origins lo..hi -> the GS pixel interval
   (window, inclusive, padded) inside [r0, r1] */
static void axisCut(int32_t a, int32_t b, float sa, float sb, uint32_t n, int32_t lo, int32_t hi,
                    int32_t o, int32_t pad, int32_t r0, int32_t r1, int32_t *x0, int32_t *x1)
{
    *x0 = r0;
    *x1 = r1;
    const double span = ((double)sb - (double)sa) * (double)n;
    if (fabs(span) < 1e-6 || a == b) {
        return; /* one texel column across the sprite: no cut on this axis */
    }
    /* origin i covers texel coordinates [i + 0.5, i + 1.5); one texel more
       on each side */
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

int rd_zc_sprite_cut(const RdZcImage *t, const RdZcRule *r, const RdZcSprite *s, bool minified,
                     int32_t ox, int32_t oy, int32_t pad, int32_t rect[4], int32_t box[4])
{
    const int32_t lx = s->c0x < s->c1x ? s->c0x : s->c1x, hx = s->c0x < s->c1x ? s->c1x : s->c0x;
    const int32_t ly = s->c0y < s->c1y ? s->c0y : s->c1y, hy = s->c0y < s->c1y ? s->c1y : s->c0y;
    rect[0] = floorDiv16(lx) - ox - RD_ZC_PAD;
    rect[1] = floorDiv16(ly) - oy - RD_ZC_PAD;
    rect[2] = -floorDiv16(-hx) - ox + RD_ZC_PAD;
    rect[3] = -floorDiv16(-hy) - oy + RD_ZC_PAD;
    /* the texels the sprite reaches: its ST range, bilinear origins one more
       on each side */
    const float su0 = s->s0 < s->s1 ? s->s0 : s->s1, su1 = s->s0 < s->s1 ? s->s1 : s->s0;
    const float tv0 = s->t0 < s->t1 ? s->t0 : s->t1, tv1 = s->t0 < s->t1 ? s->t1 : s->t0;
    const double fi0 = floor((double)su0 * t->w - 0.5) - 1.0,
                 fi1 = floor((double)su1 * t->w - 0.5) + 1.0;
    const double fj0 = floor((double)tv0 * t->h - 0.5) - 1.0,
                 fj1 = floor((double)tv1 * t->h - 0.5) + 1.0;
    int32_t live[4];
    if (minified || !isfinite(fi0) || !isfinite(fi1) || !isfinite(fj0) || !isfinite(fj1) ||
        fi1 - fi0 > 4.0 * t->w || fj1 - fj0 > 4.0 * t->h) {
        /* every texel of the image may be read (levels; a sprite repeating
           the image more than four times): live where any texel can add */
        if (!rd_zc_live_box(t, r, s->grey, s->alpha, 0, 0, (int32_t)t->w - 1, (int32_t)t->h - 1,
                            live)) {
            return RD_ZC_DEAD;
        }
        memcpy(box, rect, 4 * sizeof(int32_t));
        return RD_ZC_WHOLE;
    }
    if (!rd_zc_live_box(t, r, s->grey, s->alpha, (int32_t)fi0, (int32_t)fj0, (int32_t)fi1,
                        (int32_t)fj1, live)) {
        return RD_ZC_DEAD;
    }
    axisCut(s->c0x, s->c1x, s->s0, s->s1, t->w, live[0], live[2], ox, pad, rect[0], rect[2],
            &box[0], &box[2]);
    axisCut(s->c0y, s->c1y, s->t0, s->t1, t->h, live[1], live[3], oy, pad, rect[1], rect[3],
            &box[1], &box[3]);
    if (box[0] > box[2] || box[1] > box[3]) {
        /* the sabotage's shrink past the box: nothing of it drawn */
        box[0] = box[2] = rect[0];
        box[1] = box[3] = rect[1];
        box[2] -= 1;
    }
    return memcmp(box, rect, 4 * sizeof(int32_t)) == 0 ? RD_ZC_WHOLE : RD_ZC_LIVE;
}

static int64_t meetArea(const int32_t *a, const int32_t *b)
{
    const int64_t x0 = a[0] > b[0] ? a[0] : b[0], x1 = a[2] < b[2] ? a[2] : b[2];
    const int64_t y0 = a[1] > b[1] ? a[1] : b[1], y1 = a[3] < b[3] ? a[3] : b[3];
    return x1 < x0 || y1 < y0 ? 0 : (x1 - x0 + 1) * (y1 - y0 + 1);
}

static bool inside(const int32_t *a, const int32_t *u)
{
    return a[0] >= u[0] && a[1] >= u[1] && a[2] <= u[2] && a[3] <= u[3];
}

/* the areas worked out since the start (rd__zc_runs_areas; the render thread's) */
static uint64_t s_areas;

uint64_t rd__zc_runs_areas(void)
{
    return s_areas;
}

uint32_t rd_zc_runs(const int32_t (*rect)[4], const int32_t (*box)[4], const uint8_t *live,
                    uint32_t n, uint32_t maxRuns, uint32_t runCost, RdZcRun *out)
{
    /* the live sprites' indices */
    static uint32_t idx[RD_ZC_SPRITES];
    uint32_t m = 0;
    for (uint32_t k = 0; k < n && k < RD_ZC_SPRITES; k++) {
        if (live[k]) {
            idx[m++] = k;
        }
    }
    if (m == 0 || n > RD_ZC_SPRITES) {
        if (m == 0 && n <= RD_ZC_SPRITES) {
            return 0;
        }
        /* past the table: one run over every sprite, the union of the boxes */
        uint32_t lo = UINT32_MAX, hi = 0;
        int32_t u[4] = {0, 0, -1, -1};
        bool any = false;
        for (uint32_t k = 0; k < n; k++) {
            if (!live[k]) {
                continue;
            }
            lo = k < lo ? k : lo;
            hi = k;
            if (!any) {
                memcpy(u, box[k], sizeof(u));
                any = true;
            } else {
                u[0] = box[k][0] < u[0] ? box[k][0] : u[0];
                u[1] = box[k][1] < u[1] ? box[k][1] : u[1];
                u[2] = box[k][2] > u[2] ? box[k][2] : u[2];
                u[3] = box[k][3] > u[3] ? box[k][3] : u[3];
            }
        }
        if (!any) {
            return 0;
        }
        out[0].first = lo;
        out[0].count = hi - lo + 1u;
        memcpy(out[0].box, u, sizeof(u));
        return 1;
    }
    maxRuns = maxRuns < 1u ? 1u : maxRuns > RD_ZC_RUNS ? RD_ZC_RUNS : maxRuns;
    /* cost of the run over live sprites a .. b - 1 (idx), every sprite
       between drawn under its box; best[g][b] the least cost of the first b
       live sprites in g runs */
    static int64_t best[RD_ZC_RUNS + 1][RD_ZC_SPRITES + 1];
    static uint16_t from[RD_ZC_RUNS + 1][RD_ZC_SPRITES + 1];
    /* least[b]: the live sprites b .. m - 1 cost at least their own boxes,
       whatever run holds them */
    static int64_t least[RD_ZC_SPRITES + 1];
    static uint16_t part[RD_ZC_SPRITES]; /* the run's sprites reaching out of its box */
    for (uint32_t g = 0; g <= maxRuns; g++) {
        for (uint32_t b = 0; b <= m; b++) {
            best[g][b] = INT64_MAX;
        }
    }
    least[m] = 0;
    for (uint32_t b = m; b-- > 0u;) {
        least[b] = least[b + 1u] + meetArea(rect[idx[b]], box[idx[b]]);
    }
    s_areas += m;
    /* one run over all of them; where two runs at the sprites' own boxes
       would not cost less, no choice of more runs does */
    int32_t all[4];
    memcpy(all, box[idx[0]], sizeof(all));
    for (uint32_t k = 1; k < m; k++) {
        const int32_t *bb = box[idx[k]];
        all[0] = bb[0] < all[0] ? bb[0] : all[0];
        all[1] = bb[1] < all[1] ? bb[1] : all[1];
        all[2] = bb[2] > all[2] ? bb[2] : all[2];
        all[3] = bb[3] > all[3] ? bb[3] : all[3];
    }
    int64_t whole = (int64_t)runCost; /* the least cost of a choice for all of them so far */
    for (uint32_t k = idx[0]; k <= idx[m - 1]; k++) {
        whole += meetArea(rect[k], all);
    }
    s_areas += idx[m - 1] + 1u - idx[0];
    if (whole <= 2 * (int64_t)runCost + least[0]) {
        out[0].first = idx[0];
        out[0].count = idx[m - 1] - idx[0] + 1u;
        memcpy(out[0].box, all, sizeof(all));
        return 1;
    }
    best[0][0] = 0;
    for (uint32_t a = 0; a < m; a++) {
        int64_t before = INT64_MAX;
        for (uint32_t g = 1; g <= maxRuns; g++) {
            before = best[g - 1][a] < before ? best[g - 1][a] : before;
        }
        if (before == INT64_MAX) {
            continue; /* no choice ends here that could still be the least */
        }
        int32_t u[4];
        memcpy(u, box[idx[a]], sizeof(u));
        /* the sprites idx[a] .. next - 1 under u: those inside it cost their
           rectangle for good (inner: u only grows), the others (part) are
           worked out again where u grows */
        int64_t inner = (int64_t)runCost, outer = 0;
        uint32_t next = idx[a], np = 0;
        for (uint32_t b = a + 1; b <= m; b++) {
            const int32_t *bb = box[idx[b - 1]];
            if (bb[0] < u[0] || bb[1] < u[1] || bb[2] > u[2] || bb[3] > u[3]) {
                u[0] = bb[0] < u[0] ? bb[0] : u[0];
                u[1] = bb[1] < u[1] ? bb[1] : u[1];
                u[2] = bb[2] > u[2] ? bb[2] : u[2];
                u[3] = bb[3] > u[3] ? bb[3] : u[3];
                outer = 0;
                s_areas += np;
                uint32_t q = 0;
                for (uint32_t k = 0; k < np; k++) {
                    const int32_t *rr = rect[part[k]];
                    const int64_t area = meetArea(rr, u);
                    if (inside(rr, u)) {
                        inner += area;
                    } else {
                        outer += area;
                        part[q++] = part[k];
                    }
                }
                np = q;
            }
            s_areas += idx[b - 1] + 1u - next;
            for (; next <= idx[b - 1]; next++) {
                const int64_t area = meetArea(rect[next], u);
                if (inside(rect[next], u)) {
                    inner += area;
                } else {
                    outer += area;
                    part[np++] = (uint16_t)next;
                }
            }
            const int64_t cost = inner + outer;
            /* a longer run costs at least the box of each sprite it takes
               more, so from here on none of a's runs is in a least choice */
            if (before + cost + least[b] > whole) {
                break;
            }
            for (uint32_t g = 1; g <= maxRuns; g++) {
                if (best[g - 1][a] == INT64_MAX) {
                    continue;
                }
                const int64_t v = best[g - 1][a] + cost;
                if (v < best[g][b]) {
                    best[g][b] = v;
                    from[g][b] = (uint16_t)a;
                }
            }
            if (b == m) {
                for (uint32_t g = 1; g <= maxRuns; g++) {
                    whole = best[g][m] < whole ? best[g][m] : whole;
                }
            }
        }
    }
    uint32_t g = 1;
    for (uint32_t k = 2; k <= maxRuns; k++) {
        if (best[k][m] < best[g][m]) {
            g = k;
        }
    }
    const uint32_t runs = g;
    uint32_t b = m;
    for (; g > 0; g--) {
        const uint32_t a = from[g][b];
        RdZcRun *o = &out[g - 1];
        o->first = idx[a];
        o->count = idx[b - 1] - idx[a] + 1u;
        memcpy(o->box, box[idx[a]], sizeof(o->box));
        for (uint32_t k = a + 1; k < b; k++) {
            const int32_t *bb = box[idx[k]];
            o->box[0] = bb[0] < o->box[0] ? bb[0] : o->box[0];
            o->box[1] = bb[1] < o->box[1] ? bb[1] : o->box[1];
            o->box[2] = bb[2] > o->box[2] ? bb[2] : o->box[2];
            o->box[3] = bb[3] > o->box[3] ? bb[3] : o->box[3];
        }
        b = a;
    }
    return runs;
}

int rd_zc_env(const char *env)
{
    const char *e = env ? env : getenv("ICO_RD_ZERO_CUT"); /* the tests only: no config key */
    if (!e || !e[0]) {
        return -1;
    }
    if (strcmp(e, "sabotage") == 0) {
        return 2;
    }
    if (strcmp(e, "held") == 0) {
        return 3;
    }
    return e[0] == '0' ? 0 : 1;
}

/* ------------------------------------------------------- the renderer's part */

enum { ZC_OFF = 0, ZC_HELD, ZC_ON };

/* why a candidate was drawn whole: the proof's (rd_alpha_drop.h
   RD_ADROP_WHY_*, 1 .. RD_ADROP_WHY_COUNT - 1), then the draw's own */
enum {
    ZC_WHY_TEXTURE = RD_ADROP_WHY_COUNT, /* not a plain RGBA32 image (levels, a pack, TEXA, ...) */
    ZC_WHY_STREAM,                       /* a sprite's numbers not finite */
    ZC_WHY_COUNT
};

static const char *whyText(int why)
{
    if (why == ZC_WHY_TEXTURE) {
        return "its texture not a plain RGBA32 image";
    }
    if (why == ZC_WHY_STREAM) {
        return "a sprite's numbers not finite";
    }
    return rd__adrop_why_text(why);
}

static struct {
    int env;
    long lost;
    int state;
    bool forced;
    int force; /* the rc bench's row: -1 none, 0 every command drawn whole */
    int test;
    bool testing, holding;
    char why[1200];
    /* the replay's proof: candidates' ordinals in order, their verdicts */
    uint32_t n, open0, scanReplay;
    bool valid, full;
    uint32_t ord[RD_ZC_MAX];
    uint8_t verdict[RD_ZC_MAX];
    /* the command rd__zc_skip just cut (its runs for rd__zc_runs_of) */
    const RdCmd *cutCmd;
    uint32_t cutReplay, nRuns;
    RdZcRun runs[RD_ZC_RUNS];
    /* the run's counts: meshes not drawn, particle commands not drawn,
       sprites not drawn, particle commands cut (and their runs), kept
       whole by why; the self-test's */
    uint64_t meshes, cmds, sprites, cut, runsDrawn, boxed, kept[ZC_WHY_COUNT];
    uint64_t selfMeshes, selfSprites, selfBoxed;
    uint32_t pictureAt, testedAt; /* the replays last counted (picture, cutTimed) */
    uint32_t footMade, footFound; /* the sprite test's tables over the run (rd_zc_fast.h) */
} s_zc = {.env = -1, .force = -1, .test = -1};

static struct {
    uint64_t meshes, cmds, sprites, cut, runs, pictures, replays, kept[ZC_WHY_COUNT];
    /* the particle commands' own CPU (cutSprites), its longest command, the
       live boxes kept and worked out, the footprints read, the runs' areas */
    uint64_t tested; /* the pictures with one */
    uint64_t ns, worstNs, boxFound, boxMade, read, areas;
    uint64_t checked, asked; /* the commands tested and their sprites */
    uint64_t left;           /* commands drawn whole: the check timed in play is off for them */
} s_blk;

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

static void stateLine(void)
{
    rd__log("zero cut: lists 4-6's additive and subtractive VU work that adds nothing to SCENE's "
            "colour (meshes at FIX 0, particle sprites whose texels add no level, the texels of "
            "the rest outside their live boxes) not drawn where SCENE's alpha is written again "
            "before any read: %s",
            s_zc.why);
}

void rd__zc_init(void)
{
    const int force = s_zc.force;
    memset(&s_zc, 0, sizeof(s_zc));
    memset(&s_blk, 0, sizeof(s_blk));
    s_zc.force = force;
    s_zc.test = -1;
    s_zc.env = rd_zc_env(NULL);
    const char *row = getenv("ICO_LOSS_ROW");
    s_zc.lost = row != NULL ? strtol(row, NULL, 10) : 0;
    s_zc.lost = s_zc.lost > 0 ? s_zc.lost : 0;
    const bool asked = s_zc.env >= 1 || (s_zc.env < 0 && RD_ZERO_CUT_DEFAULT);
    if (s_zc.lost > 0) {
        s_zc.state = ZC_OFF;
        snprintf(s_zc.why, sizeof(s_zc.why),
                 "off for this start: the loss ladder, %ld start%s in a row before this one lost "
                 "the graphics device or hung its driver, ICO_LOSS_ROW %ld, nothing written to "
                 "the settings",
                 s_zc.lost, s_zc.lost == 1 ? "" : "s", s_zc.lost);
    } else if (!asked) {
        s_zc.state = ZC_OFF;
        snprintf(s_zc.why, sizeof(s_zc.why), "off (%s)",
                 s_zc.env == 0 ? "ICO_RD_ZERO_CUT=0"
                               : "RD_ZERO_CUT_DEFAULT 0, a release's default");
    } else if (!g_rd.hasDevice) {
        s_zc.state = ZC_OFF;
        snprintf(s_zc.why, sizeof(s_zc.why), "off (no device)");
    } else if (s_zc.env == 1) {
        s_zc.state = ZC_ON;
        s_zc.forced = true;
        snprintf(s_zc.why, sizeof(s_zc.why), "on (ICO_RD_ZERO_CUT=1, the tests: no self-test)");
    } else {
        s_zc.state = ZC_HELD;
        snprintf(s_zc.why, sizeof(s_zc.why),
                 "held until its start-up self-test passes (%s; it draws nothing of its own, "
                 "the last start-up check)",
                 s_zc.env == 2   ? "ICO_RD_ZERO_CUT=sabotage: every live box twelve GS pixels "
                                   "smaller, the self-test must refuse"
                 : s_zc.env == 3 ? "ICO_RD_ZERO_CUT=held"
                                 : RD_RC_DEFAULT_WORDS);
    }
    stateLine();
}

/* taking commands in this replay: on (or the self-test's on arm), not the
   bench's row */
static bool taking(void)
{
    if (s_zc.holding) {
        return s_zc.testing;
    }
    return s_zc.state == ZC_ON && s_zc.force != 0;
}

bool rd__zc_on(void)
{
    return s_zc.state == ZC_ON;
}

bool rd__zc_judged(void)
{
    return s_zc.state == ZC_ON && !s_zc.forced && s_zc.force < 0 && !s_zc.holding;
}

int rd__zc_test_state(void)
{
    return s_zc.forced ? 1 : s_zc.test;
}

void rd__zc_force(int v)
{
    s_zc.force = v < 0 ? -1 : (v ? 1 : 0);
}

static uint32_t sceneId(void)
{
    return rd_target(RD_TARGET_SCENE).id;
}

/* ----------------------------------------------------------------- proof */

/* the proof runs only where its verdicts can be read: held (the self-test's
   replays) or on; off (a release's default, a failed check, the loss ladder)
   nothing reads them, so nothing is scanned (valid stays false) */
static bool scanning(void)
{
    return s_zc.state != ZC_OFF;
}

void rd__zc_scan_begin(const RdFrame *f)
{
    (void)f;
    s_zc.n = 0;
    s_zc.open0 = 0;
    s_zc.full = false;
    s_zc.valid = false;
}

/* every open candidate closed with why (RD_ADROP_WHY_NONE: proven) */
static void closeOpen(uint8_t why)
{
    for (uint32_t i = s_zc.open0; i < s_zc.n; i++) {
        s_zc.verdict[i] = why;
    }
    s_zc.open0 = s_zc.n;
}

void rd__zc_scan_cmd(const RdFrame *f, const RdCmd *c, const RdStateBlock *st, bool state,
                     uint32_t ord, int l)
{
    if (!scanning()) {
        return;
    }
    if (c->type == RDC_UPSCALE_POINT) {
        closeOpen(RD_ADROP_WHY_UNKNOWN); /* a state command that reads SCENE (rd_upscale.h) */
        return;
    }
    if (state) {
        return;
    }
    const uint32_t T = sceneId();
    if (s_zc.open0 < s_zc.n) {
        RdPostRec rec, *pr = NULL;
        if (c->type == RDC_POST_STUB && f && f->payload) {
            memcpy(&rec, f->payload + c->u[1], sizeof(rec));
            pr = &rec;
        }
        const RdTexRec *tv = st->tex ? rd__tex_rec(st->tex) : NULL;
        const bool isTarget = tv && tv->kind == RD_TEXKIND_TARGET;
        int why = 0;
        const int e = rd_adrop_effect(c, st, pr, T, isTarget ? tv->target : 0u,
                                      isTarget && tv->view == RD_VIEW_DEPTH, &why);
        if (e == RD_ADROP_E_OVERWRITE) {
            closeOpen(RD_ADROP_WHY_NONE);
        } else if (e == RD_ADROP_E_READ) {
            closeOpen((uint8_t)why);
        } else if (e == RD_ADROP_E_MSB) {
            closeOpen(RD_ADROP_WHY_BIT); /* DATE reads the top bit a cut texel would have set */
        }
    }
    if (l < 4 || l > 6 || st->color != T || T == 0u ||
        rd_zc_state_kind(c->type, &st->ds) == RD_ZC_KIND_NONE) {
        return;
    }
    if (s_zc.n >= RD_ZC_MAX) {
        s_zc.full = true; /* not named: drawn whole (RD_ADROP_WHY_UNPLANNED) */
        return;
    }
    s_zc.ord[s_zc.n] = ord;
    s_zc.verdict[s_zc.n] = RD_ADROP_WHY_END;
    s_zc.n++;
}

void rd__zc_scan_end(void)
{
    if (!scanning()) {
        return;
    }
    closeOpen(g_rdWin.first ? RD_ADROP_WHY_WINDOW : RD_ADROP_WHY_END);
    if (g_rdWin.first) {
        for (uint32_t i = 0; i < s_zc.n; i++) {
            s_zc.verdict[i] = RD_ADROP_WHY_WINDOW; /* a pass window reads targets mid-frame */
        }
    }
    s_zc.valid = true;
    s_zc.scanReplay = g_rd.replayCounter;
}

static int verdictOf(uint32_t ord)
{
    if (!s_zc.valid || s_zc.scanReplay != g_rd.replayCounter) {
        return RD_ADROP_WHY_UNPLANNED;
    }
    uint32_t lo = 0, hi = s_zc.n;
    while (lo < hi) {
        const uint32_t mid = (lo + hi) / 2u;
        if (s_zc.ord[mid] < ord) {
            lo = mid + 1u;
        } else {
            hi = mid;
        }
    }
    return lo < s_zc.n && s_zc.ord[lo] == ord ? s_zc.verdict[lo] : RD_ADROP_WHY_UNPLANNED;
}

/* ------------------------------------------------------------------ take */

static void kept(int why)
{
    if (!s_zc.holding) {
        s_zc.kept[why]++;
        blkAdd(&s_blk.kept[why], 1u);
    }
}

static void picture(void)
{
    if (!s_zc.holding && s_zc.pictureAt != g_rd.replayCounter) {
        s_zc.pictureAt = g_rd.replayCounter;
        blkAdd(&s_blk.pictures, 1u);
    }
}

static float bitsF(uint32_t u)
{
    float f;
    memcpy(&f, &u, 4);
    return f;
}

static int32_t ftoi(float x)
{
    if (!(x >= -2147483648.0f)) {
        return INT32_MIN; /* NaN and below */
    }
    if (x >= 2147483648.0f) {
        return INT32_MAX;
    }
    return (int32_t)x;
}

/* vu_particle.hlsl vu_mat: c0 v.x + c1 v.y + c2 v.z + c3 w, in that order */
static void mat4(const float (*m)[4], int at, const float v[4], float w, float out[4])
{
    for (int k = 0; k < 4; k++) {
        float a = m[at][k] * v[0];
        a = a + m[at + 1][k] * v[1];
        a = a + m[at + 2][k] * v[2];
        a = a + m[at + 3][k] * w;
        out[k] = a;
    }
}

/* the sprites' table of a particle command being cut */
static struct {
    int32_t rect[RD_ZC_SPRITES][4], box[RD_ZC_SPRITES][4];
    uint8_t live[RD_ZC_SPRITES];
} s_spr;

/* the image st's texture is, as the sprites sample it; false where the
   unit does not bound it */
static bool imageOf(const RdStateBlock *st, RdZcImage *img, bool *mips, uint64_t *texels)
{
    const RdDrawState *d = &st->ds;
    if (!d->texEnabled || d->texFn != RD_TEXFN_MODULATE) {
        return false;
    }
    const RdTexRec *t = rd__tex_rec(st->tex);
    if (!t || t->kind != RD_TEXKIND_IMAGE || !t->pixels || t->replacement || t->refused ||
        t->format != RD_TEXEL_RGBA8 || t->src != RD_TEXSRC_RGBA32 || rd__tex_own_levels(t) ||
        t->sheetScale != 0u || t->w == 0u || t->h == 0u ||
        (t->mipLevels > 1u && t->mipBuiltBoost != 0u)) {
        return false;
    }
    img->px = t->pixels;
    img->w = t->w;
    img->h = t->h;
    img->wrapS = d->wrap.s;
    img->wrapT = d->wrap.t;
    *mips = t->mipLevels > 1u;
    *texels = t->texels;
    return true;
}

/* the particle command's sprites cut: RD_ZC_DEAD (none drawn), RD_ZC_LIVE
   (runs in s_zc.runs), RD_ZC_WHOLE (drawn whole, *why) */
static int cutSprites(const RdFrame *f, const RdCmd *c, const RdStateBlock *st,
                      const float (*mem)[4], const RdTargetRec *tc, int *why)
{
    RdZcImage img;
    bool mips = false;
    uint64_t texels = 0;
    if (!imageOf(st, &img, &mips, &texels)) {
        *why = ZC_WHY_TEXTURE;
        return RD_ZC_WHOLE;
    }
    RdVuPayload p;
    if (!f->payload || c->u[1] + sizeof(p) + sizeof(RdVuBlock) > f->payloadSize) {
        *why = ZC_WHY_STREAM;
        return RD_ZC_WHOLE;
    }
    memcpy(&p, f->payload + c->u[1], sizeof(p));
    const uint64_t at =
        (uint64_t)c->u[1] + sizeof(p) + sizeof(RdVuBlock) + (uint64_t)p.boneQw * 16u;
    const uint32_t n = p.vertsPerBatch;
    if (p.prog != RD_PROG_PARTICLE || at + (uint64_t)(6u + 2u * n) * 16u > f->payloadSize ||
        n > RD_ZC_SPRITES) {
        *why = ZC_WHY_STREAM;
        return RD_ZC_WHOLE;
    }
    const uint8_t *q = f->payload + at;
    float clipMin[4], clipMax[4], k[4];
    memcpy(clipMin, q + 3 * 16, 16);
    memcpy(clipMax, q + 4 * 16, 16);
    memcpy(k, q + 5 * 16, 16);
    const RdZcRule rule = {st->ds.blend, st->ds.blendFix, st->ds.tcc};
    const int32_t ox = 2048 - (int32_t)(st->gsW >> 1), oy = 2048 - (int32_t)(st->gsH >> 1);
    const int32_t pad = s_zc.env == 2 ? RD_ZC_SABOTAGE_PAD : RD_ZC_PAD;
    /* the image's footprint table (rd_zc_fast.h; NULL: the reference at
       every sprite) */
    const RdZcFoot *foot = NULL;
    if (rd_zc_fast_env(NULL) != 0) {
        uint32_t m0 = 0, f0 = 0;
        rd__zc_foot_peek(&m0, &f0);
        foot = rd__zc_foot_of_texels(&img, texels);
        uint32_t m1 = 0, f1 = 0;
        rd__zc_foot_peek(&m1, &f1);
        s_zc.footMade += m1 - m0;
        s_zc.footFound += f1 - f0;
    }
    uint32_t live = 0, boxed = 0;
    for (uint32_t i = 0; i < n; i++) {
        float a[4], b[4];
        uint32_t bb[4];
        memcpy(a, q + (6u + 2u * i) * 16u, 16);
        memcpy(bb, q + (7u + 2u * i) * 16u, 16);
        memcpy(b, bb, 16);
        s_spr.live[i] = 0;
        if ((bb[3] & 0x7F800000u) == 0u) {
            continue; /* a zero alpha: the VU skips it (vu_particle) */
        }
        float h[4], e[4];
        mat4(mem, 16, a, 1.0f, h);
        const float sz = (0.0f + a[3]) * k[0];
        const float ev[4] = {sz, sz, 0.0f, 1.0f};
        mat4(mem, 20, ev, 1.0f, e);
        if (clipMin[3] >= 0.0f && h[3] <= 0.0f) {
            continue; /* not shown: w outside the window from below */
        }
        const float rq = 1.0f / h[3];
        const float p0x = (h[0] - e[0]) * rq, p0y = (h[1] - e[1]) * rq;
        const float p1x = (h[0] + e[0]) * rq, p1y = (h[1] + e[1]) * rq;
        if (!isfinite(p0x) || !isfinite(p0y) || !isfinite(p1x) || !isfinite(p1y) ||
            fabsf(p0x) > 65536.0f || fabsf(p1x) > 65536.0f || fabsf(p0y) > 65536.0f ||
            fabsf(p1y) > 65536.0f || !isfinite(b[0]) || !isfinite(b[1]) || !isfinite(k[1]) ||
            !isfinite(k[2])) {
            *why = ZC_WHY_STREAM;
            return RD_ZC_WHOLE;
        }
        RdZcSprite s;
        s.c0x = ftoi(p0x * 16.0f);
        s.c0y = ftoi(p0y * 16.0f);
        s.c1x = ftoi(p1x * 16.0f);
        s.c1y = ftoi(p1y * 16.0f);
        s.s0 = b[0];
        s.t0 = b[1];
        s.s1 = b[0] + k[1];
        s.t1 = b[1] + k[2];
        s.grey = (uint8_t)(ftoi(b[2]) & 255);
        s.alpha = (uint8_t)(ftoi(b[3]) & 255);
        /* texels a target pixel on each axis: more than half on a texture
           with generated levels may sample them */
        const float gw = fabsf((float)(s.c1x - s.c0x)) / 16.0f * tc->sx;
        const float gh = fabsf((float)(s.c1y - s.c0y)) / 16.0f * tc->sy;
        const bool minified =
            mips && (gw < 1.0f || gh < 1.0f || fabsf(k[1]) * (float)img.w > 0.5f * gw ||
                     fabsf(k[2]) * (float)img.h > 0.5f * gh);
        int v;
        if (foot) {
            v = rd_zc_sprite_cut_kept(foot, &rule, &s, minified, ox, oy, pad, s_spr.rect[i],
                                      s_spr.box[i]);
        } else {
            v = rd_zc_sprite_cut(&img, &rule, &s, minified, ox, oy, pad, s_spr.rect[i],
                                 s_spr.box[i]);
        }
        if (v == RD_ZC_DEAD) {
            continue;
        }
        s_spr.live[i] = 1;
        live++;
        boxed += v == RD_ZC_LIVE;
    }
    if (live == 0u) {
        s_zc.nRuns = 0;
        return RD_ZC_DEAD;
    }
    /* a run costs 1/256 of the window's GS pixels: a split pays for itself */
    const uint32_t runCost = (st->gsW * st->gsH) / 256u;
    s_zc.nRuns = rd_zc_runs((const int32_t (*)[4])s_spr.rect, (const int32_t (*)[4])s_spr.box,
                            s_spr.live, n, RD_ZC_RUNS, runCost, s_zc.runs);
    if (s_zc.nRuns == 1u && s_zc.runs[0].first == 0u && s_zc.runs[0].count == n && boxed == 0u &&
        live == n) {
        *why = RD_ADROP_WHY_NONE;
        return RD_ZC_WHOLE; /* nothing to leave out: drawn as it is */
    }
    if (s_zc.holding) {
        s_zc.selfSprites += n - live;
        s_zc.selfBoxed += boxed;
    } else {
        s_zc.sprites += n - live;
        blkAdd(&s_blk.sprites, n - live);
    }
    return RD_ZC_LIVE;
}

/* a particle command's sprites, 0 where its payload is not whole */
static uint32_t spritesOf(const RdFrame *f, const RdCmd *c)
{
    RdVuPayload p;
    if (!f->payload || c->u[1] + sizeof(p) > f->payloadSize) {
        return 0;
    }
    memcpy(&p, f->payload + c->u[1], sizeof(p));
    return p.vertsPerBatch;
}

/* cutSprites, its time and work in the 10 s line (two clock reads a particle
   command) */
static int cutTimed(const RdFrame *f, const RdCmd *c, const RdStateBlock *st, const float (*mem)[4],
                    const RdTargetRec *tc, int *why)
{
    uint64_t f0 = 0, m0 = 0, r0 = 0, f1 = 0, m1 = 0, r1 = 0;
    rd__zc_box_work(&f0, &m0, &r0);
    const uint64_t a0 = rd__zc_runs_areas();
    const double t0 = rd__now_ms();
    const int v = cutSprites(f, c, st, mem, tc, why);
    const double ms = rd__now_ms() - t0;
    if (!s_zc.holding) {
        const uint64_t ns = ms > 0.0 ? (uint64_t)(ms * 1e6) : 0u;
        rd__zc_box_work(&f1, &m1, &r1);
        if (s_zc.testedAt != g_rd.replayCounter) {
            s_zc.testedAt = g_rd.replayCounter;
            blkAdd(&s_blk.tested, 1u);
        }
        blkAdd(&s_blk.ns, ns);
        blkAdd(&s_blk.checked, 1u);
        blkAdd(&s_blk.asked, spritesOf(f, c));
        if (ns > __atomic_load_n(&s_blk.worstNs, __ATOMIC_RELAXED)) {
            __atomic_store_n(&s_blk.worstNs, ns, __ATOMIC_RELAXED);
        }
        blkAdd(&s_blk.boxFound, f1 - f0);
        blkAdd(&s_blk.boxMade, m1 - m0);
        blkAdd(&s_blk.read, r1 - r0);
        blkAdd(&s_blk.areas, rd__zc_runs_areas() - a0);
    }
    return v;
}

bool rd__zc_skip(const RdFrame *f, const RdCmd *c, const RdStateBlock *st, const float (*mem)[4],
                 const RdTargetRec *tc)
{
    s_zc.cutCmd = NULL;
    if (!taking() || (c->type != RDC_MESH && c->type != RDC_PARTICLES)) {
        return false;
    }
    const int kind = rd_zc_state_kind(c->type, &st->ds);
    if (kind == RD_ZC_KIND_NONE || st->color != sceneId()) {
        return false;
    }
    const int why = verdictOf(g_rdStoreOrd);
    if (why != RD_ADROP_WHY_NONE) {
        kept(why);
        return false;
    }
    if (kind == RD_ZC_KIND_MESH0) {
        picture();
        if (s_zc.holding) {
            s_zc.selfMeshes++;
        } else {
            s_zc.meshes++;
            blkAdd(&s_blk.meshes, 1u);
        }
        return true;
    }
    if (mem == NULL || tc == NULL || f == NULL) {
        return false;
    }
    if (!s_zc.holding) {
        rd__zcj_command(spritesOf(f, c));
        if (rd__zcj_off()) {
            blkAdd(&s_blk.left, 1u);
            return false; /* where it was timed the dearer: the same picture without it */
        }
    }
    int whole = RD_ADROP_WHY_NONE;
    const int v = cutTimed(f, c, st, mem, tc, &whole);
    if (v == RD_ZC_WHOLE) {
        if (whole != RD_ADROP_WHY_NONE) {
            kept(whole);
        }
        return false;
    }
    picture();
    if (v == RD_ZC_DEAD) {
        if (!s_zc.holding) {
            s_zc.cmds++;
            blkAdd(&s_blk.cmds, 1u);
        }
        return true;
    }
    s_zc.cutCmd = c;
    s_zc.cutReplay = g_rd.replayCounter;
    if (!s_zc.holding) {
        s_zc.cut++;
        s_zc.runsDrawn += s_zc.nRuns;
        blkAdd(&s_blk.cut, 1u);
        blkAdd(&s_blk.runs, s_zc.nRuns);
    }
    return false;
}

bool rd__zc_runs_of(const RdCmd *c, RdZcRun *runs, uint32_t *n)
{
    if (c == NULL || c != s_zc.cutCmd || s_zc.cutReplay != g_rd.replayCounter || s_zc.nRuns == 0u) {
        return false;
    }
    memcpy(runs, s_zc.runs, (size_t)s_zc.nRuns * sizeof(runs[0]));
    *n = s_zc.nRuns;
    s_zc.cutCmd = NULL;
    return true;
}

bool rd__zc_frame_has(const RdFrame *f)
{
    if (!f) {
        return false;
    }
    RdStateBlock st = f->startState;
    const uint32_t T = sceneId();
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        const RdCmdList *list = &f->lists[l];
        for (uint32_t i = 0; i < list->count; i++) {
            const RdCmd *c = &list->cmds[i];
            if (rd__apply_state(&st, c)) {
                continue;
            }
            if (l >= 4 && l <= 6 && st.color == T &&
                rd_zc_state_kind(c->type, &st.ds) != RD_ZC_KIND_NONE) {
                return true;
            }
        }
    }
    return false;
}

static int keptWords(const uint64_t *k, char *out, size_t cap)
{
    int at = 0;
    bool any = false;
    for (int i = 1; i < ZC_WHY_COUNT && at >= 0 && (size_t)at < cap; i++) {
        if (k[i] == 0u) {
            continue;
        }
        at += snprintf(out + at, cap - (size_t)at, "%s%s %llu", any ? ", " : "", whyText(i),
                       (unsigned long long)k[i]);
        any = true;
    }
    if (!any && cap > 0) {
        at = snprintf(out, cap, "none");
    }
    return at;
}

void rd__zc_line(void)
{
    uint64_t k[ZC_WHY_COUNT];
    const uint64_t meshes = __atomic_exchange_n(&s_blk.meshes, 0, __ATOMIC_RELAXED);
    const uint64_t cmds = __atomic_exchange_n(&s_blk.cmds, 0, __ATOMIC_RELAXED);
    const uint64_t sprites = __atomic_exchange_n(&s_blk.sprites, 0, __ATOMIC_RELAXED);
    const uint64_t cut = __atomic_exchange_n(&s_blk.cut, 0, __ATOMIC_RELAXED);
    const uint64_t runs = __atomic_exchange_n(&s_blk.runs, 0, __ATOMIC_RELAXED);
    const uint64_t pics = __atomic_exchange_n(&s_blk.pictures, 0, __ATOMIC_RELAXED);
    const uint64_t tested = __atomic_exchange_n(&s_blk.tested, 0, __ATOMIC_RELAXED);
    const uint64_t ns = __atomic_exchange_n(&s_blk.ns, 0, __ATOMIC_RELAXED);
    const uint64_t worst = __atomic_exchange_n(&s_blk.worstNs, 0, __ATOMIC_RELAXED);
    const uint64_t boxFound = __atomic_exchange_n(&s_blk.boxFound, 0, __ATOMIC_RELAXED);
    const uint64_t boxMade = __atomic_exchange_n(&s_blk.boxMade, 0, __ATOMIC_RELAXED);
    const uint64_t rd = __atomic_exchange_n(&s_blk.read, 0, __ATOMIC_RELAXED);
    const uint64_t areas = __atomic_exchange_n(&s_blk.areas, 0, __ATOMIC_RELAXED);
    const uint64_t checked = __atomic_exchange_n(&s_blk.checked, 0, __ATOMIC_RELAXED);
    const uint64_t asked = __atomic_exchange_n(&s_blk.asked, 0, __ATOMIC_RELAXED);
    const uint64_t left = __atomic_exchange_n(&s_blk.left, 0, __ATOMIC_RELAXED);
    uint64_t keptAll = left;
    for (int i = 0; i < ZC_WHY_COUNT; i++) {
        k[i] = __atomic_exchange_n(&s_blk.kept[i], 0, __ATOMIC_RELAXED);
        keptAll += k[i];
    }
    uint32_t made = 0, found = 0, out = 0, keptN = 0;
    size_t keptB = 0;
    rd__zc_foot_take(&made, &found, &out); /* the sprite test's tables (rd_zc_fast.h) */
    rd__zc_foot_kept(&keptN, &keptB);
    if (s_zc.state == ZC_OFF || (pics == 0u && keptAll == 0u)) {
        return;
    }
    char words[600], timed[200];
    (void)keptWords(k, words, sizeof(words));
    const char *bar = rd__zcj_state(timed, sizeof(timed)) != 0u ? " | " : "";
    fprintf(
        stderr,
        "window: zero cut: %llu pictures left out lists 4-6's zero work: %llu meshes at FIX 0 "
        "and %llu particle commands not drawn, %llu sprites not drawn, %llu particle "
        "commands cut into %llu runs under their live boxes' scissors | drawn whole "
        "(commands): %s | footprint tables: %u made, %u found, %u put out by the bound; "
        "%u kept now, %.1f MiB (at most %u and %u MiB) | the cut's own CPU: %.2f ms a picture "
        "over %llu that tested a particle command, the longest command %.2f ms (%llu commands of %.1f sprites); live boxes: %llu from a "
        "kept cell, %llu worked out (%.1f k footprints read); %.1f k areas worked out for the "
        "runs; the kept cells take %.1f MiB%s%s; particle commands drawn without the check: %llu\n",
        (unsigned long long)pics, (unsigned long long)meshes, (unsigned long long)cmds,
        (unsigned long long)sprites, (unsigned long long)cut, (unsigned long long)runs, words, made,
        found, out, keptN, (double)keptB / (1024.0 * 1024.0), (unsigned)ZC_FOOT_KEPT,
        (unsigned)(ZC_FOOT_KEPT_BYTES / (1024u * 1024u)),
        tested != 0u ? (double)ns / 1e6 / (double)tested : 0.0, (unsigned long long)tested,
        (double)worst / 1e6, (unsigned long long)checked,
        checked != 0u ? (double)asked / (double)checked : 0.0, (unsigned long long)boxFound,
        (unsigned long long)boxMade, (double)rd / 1e3, (double)areas / 1e3,
        (double)rd__zc_cells_bytes() / (1024.0 * 1024.0), bar, timed, (unsigned long long)left);
}

int rd__zc_stats_text(char *out, size_t cap)
{
    char words[600];
    (void)keptWords(s_zc.kept, words, sizeof(words));
    return snprintf(out, cap,
                    "zero cut: %llu meshes at FIX 0 not drawn, %llu particle commands not drawn, "
                    "%llu sprites not drawn, %llu particle commands cut into %llu runs | drawn "
                    "whole: %s | %s | footprint tables: %u made, %u found",
                    (unsigned long long)s_zc.meshes, (unsigned long long)s_zc.cmds,
                    (unsigned long long)s_zc.sprites, (unsigned long long)s_zc.cut,
                    (unsigned long long)s_zc.runsDrawn, words, s_zc.why, s_zc.footMade,
                    s_zc.footFound);
}

/* ------------------------------------------------------------ the self-test
 * A frame on SCENE: its clear (colour 20 30 40 80, depth 0); in list 5 a
 * band mesh at FIX 0 (Cs FIX + Cd, Z write off) over the top rows; in list 6
 * a particle command of 24 sprites (a 6 x 4 grid, 60 GS pixels across, Z
 * write off, GEQUAL against the clear) of a 16 x 16 puff (RGB 255 and A 128
 * at its centre, falling off outward, A 128 only near the centre) under Cs
 * As + Cd at grey 128 and alphas 0 .. 23 (sprite k alpha k; grey 0 at every
 * seventh from 3: a sprite that adds nothing though shown); in list 7
 * cleanUpFB's first sprite (RD_POST_FLARE, untextured, rgba 0, Cs As + Cd,
 * ZTST ALWAYS, the whole window: SCENE's alpha written whole).  Drawn
 * without the unit, with it, without again; every texel compared; passed
 * where the three agree, the mesh was not drawn, sprites were left out and
 * at least one run was boxed; "not run" where its frame did not reach it. */
#define ZC_SPR 24
/* under half the sprite's 60 pixels, so at 1x no sprite samples a smaller level where the
   texture has them (cutSprites' minified): the cut has its runs to box at every scale */
#define ZC_TEX 16
#define ZC_MAKE_ROUNDS 5

static void qw4(float *d, float x, float y, float z, float w)
{
    d[0] = x;
    d[1] = y;
    d[2] = z;
    d[3] = w;
}

static void zcBlock(RdVuBlock *b)
{
    float (*m)[4] = b->mem;
    memset(b, 0, sizeof(*b));
    qw4(m[0], 0, 0, 0, 1);
    qw4(m[1], 4095, 4095, 0, 16777215);
    qw4(m[3], bitsF(0x8000u), bitsF(0x302EC000u), bitsF(0x512u), 0);
    qw4(m[4], 16, 0, 0, 0);
    qw4(m[5], 0, 16, 0, 0);
    qw4(m[6], 2048, 2048, 3145728, 1);
    qw4(m[7], 0, 0, -3145728, 0);
    qw4(m[8], 1024, 0, 0, 0);
    qw4(m[9], 0, 1024, 0, 0);
    qw4(m[10], 0, 0, 1048576, 0);
    qw4(m[11], 2048, 2048, 1048576, 1);
    for (int i = 0; i < 4; i++) {
        m[12 + i][i] = 1.0f;
        m[24 + i][i] = 1.0f;
    }
    memcpy(m[16], m[4], 4 * sizeof(m[0]));
    qw4(m[20], 0.015625f, 0, 0, 0);
    qw4(m[21], 0, 0.015625f, 0, 0);
    qw4(m[22], 0, 0, 2, 1);
    qw4(m[23], 0, 0, -3, 0);
}

static RdTex zcTexture(void)
{
    static uint8_t px[ZC_TEX * ZC_TEX * 4];
    for (int y = 0; y < ZC_TEX; y++) {
        for (int x = 0; x < ZC_TEX; x++) {
            const float dx = ((float)x + 0.5f) / (float)ZC_TEX - 0.5f;
            const float dy = ((float)y + 0.5f) / (float)ZC_TEX - 0.5f;
            float r = sqrtf(dx * dx + dy * dy) * 2.0f;
            r = r > 1.0f ? 1.0f : r;
            const float f = (1.0f - r) * (1.0f - r);
            uint8_t *p = &px[(y * ZC_TEX + x) * 4];
            p[0] = (uint8_t)(255.0f * f);
            p[1] = (uint8_t)(200.0f * f);
            p[2] = (uint8_t)(150.0f * f);
            p[3] = (uint8_t)(r < 0.3f ? 128.0f : 127.0f * f);
        }
    }
    return rd_create_texture_src(ZC_TEX, ZC_TEX, px, RD_TEXSRC_RGBA32, "rd zero cut self-test");
}

/* a band over the window's top rows: GS Y 1840 .. 1880, X 1700 .. 2396 */
static RdMesh zcMesh(void)
{
    static float q[1 + 6 * RD_VU_QW_PRELIT][4];
    static const float kCorner[6][2] = {{-1, -1}, {1, -1}, {-1, 1}, {1, -1}, {1, 1}, {-1, 1}};
    qw4(q[0], bitsF(0x8000u | 6u), bitsF(0x30064000u), bitsF(0x512u), 0);
    uint32_t at = 1;
    for (int v = 0; v < 6; v++) {
        const float gx = 2048.0f + 348.0f * kCorner[v][0], gy = 1860.0f + 20.0f * kCorner[v][1];
        const float z = 2.0f;
        qw4(q[at++], (gx - 2048.0f) * z / 16.0f, (gy - 2048.0f) * z / 16.0f, z, 1.0f);
        qw4(q[at++], kCorner[v][0] > 0.0f ? 1.0f : 0.0f, kCorner[v][1] > 0.0f ? 1.0f : 0.0f, 1.0f,
            v % 3 == 0 ? 0.0f : 1.0f);
        qw4(q[at++], 200.0f, 180.0f, 160.0f, 127.0f);
    }
    const RdVuBatchDesc batch = {0, 0, 0};
    const RdVuMeshDesc d = {(const float (*)[4])q,
                            at,
                            RD_VU_QW_PRELIT,
                            1,
                            &batch,
                            0,
                            "rd zero cut self-test",
                            NULL,
                            0,
                            0};
    return rd_create_vu_mesh(&d);
}

static bool zcTexState(RdFrame *f, int list, RdTex tex, uint8_t blend, uint8_t fix)
{
    RdCmd *b = rd__st_push(f, list, RDC_BLEND);
    if (!b) {
        return false;
    }
    b->b[0] = blend;
    b->b[1] = fix;
    b->b[2] = 1;
    if (!rd__st_push1(f, list, RDC_ZWRITE, RD_ZWRITE_OFF) || !rd__st_push1(f, list, RDC_FBA, 0) ||
        !rd__st_push1(f, list, RDC_PABE, 0) || !rd__st_test(f, list, RD_TEST_Z_GEQUAL)) {
        return false;
    }
    RdCmd *c = rd__st_push(f, list, RDC_TEXTURE);
    if (!c) {
        return false;
    }
    c->u[0] = tex.id;
    c->b[0] = RD_TEXFN_MODULATE;
    c->b[1] = RD_TCC_RGBA;
    c = rd__st_push(f, list, RDC_FILTER);
    if (!c) {
        return false;
    }
    c->b[0] = RD_FILTER_LINEAR;
    c->b[1] = RD_FILTER_LINEAR;
    c->u[0] = 0;
    c = rd__st_push(f, list, RDC_WRAP);
    if (!c) {
        return false;
    }
    c->b[0] = RD_WRAP_CLAMP;
    c->b[1] = RD_WRAP_CLAMP;
    return true;
}

static bool zcPushMesh(RdFrame *f, RdMesh mesh)
{
    uint8_t buf[sizeof(RdVuPayload) + sizeof(RdVuBlock)];
    RdVuPayload p;
    RdVuBlock vu;
    memset(&p, 0, sizeof(p));
    p.code = 34;
    p.clip = RD_VU_CLIP_NONE;
    p.prog = RD_PROG_PRELIT;
    p.batchCount = 1;
    p.qwPerVertex = RD_VU_QW_PRELIT;
    zcBlock(&vu);
    memcpy(buf, &p, sizeof(p));
    memcpy(buf + sizeof(p), &vu, sizeof(vu));
    const uint32_t off = rd__frame_payload(f, buf, (uint32_t)sizeof(buf));
    RdCmd *c = rd__st_push(f, 5, RDC_MESH);
    if (!c) {
        return false;
    }
    c->b[0] = p.prog;
    c->b[1] = p.code;
    c->b[2] = p.clip;
    c->u[0] = mesh.id;
    c->u[1] = off;
    c->u[2] = (uint32_t)sizeof(buf);
    c->keyLo = 1u;
    return true;
}

static bool zcPushSprites(RdFrame *f)
{
    float q[6 + 2 * ZC_SPR][4];
    memset(q, 0, sizeof(q));
    q[0][0] = bitsF(ZC_SPR);
    qw4(q[3], 1024.0f, 1024.0f, 0.0f, 0.1f);
    qw4(q[4], 3071.0f, 3071.0f, 0.0f, 100000.0f);
    qw4(q[5], 1.0f, 1.0f, 1.0f, 0.0f); /* size scale, du, dv: the whole puff */
    const float z = 2.0f;
    for (int k = 0; k < ZC_SPR; k++) {
        const int col = k % 6, row = k / 6;
        const float gx = 2048.0f + ((float)col - 2.5f) * 100.0f;
        const float gy = 2048.0f + ((float)row - 1.5f) * 80.0f;
        /* GS half extent (size / 64) / z = 30 */
        qw4(q[6 + 2 * k], (gx - 2048.0f) * z / 16.0f, (gy - 2048.0f) * z / 16.0f, z, 3840.0f);
        qw4(q[7 + 2 * k], 0.0f, 0.0f, k % 7 == 3 ? 0.0f : 128.0f, (float)k);
    }
    RdVuPayload p;
    RdVuBlock vu;
    memset(&p, 0, sizeof(p));
    p.code = 18;
    p.clip = RD_VU_CLIP_REGION;
    p.prog = RD_PROG_PARTICLE;
    p.vertsPerBatch = ZC_SPR;
    p.qwPerVertex = RD_VU_QW_PARTICLE;
    p.streamQw = 6 + 2 * ZC_SPR;
    zcBlock(&vu);
    uint8_t buf[sizeof(RdVuPayload) + sizeof(RdVuBlock) + sizeof(q)];
    memcpy(buf, &p, sizeof(p));
    memcpy(buf + sizeof(p), &vu, sizeof(vu));
    memcpy(buf + sizeof(p) + sizeof(vu), q, sizeof(q));
    const uint32_t off = rd__frame_payload(f, buf, (uint32_t)sizeof(buf));
    RdCmd *c = rd__st_push(f, 6, RDC_PARTICLES);
    if (!c) {
        return false;
    }
    c->b[0] = p.prog;
    c->b[1] = p.code;
    c->b[2] = p.clip;
    c->u[1] = off;
    c->u[2] = (uint32_t)sizeof(buf);
    c->keyLo = 2u;
    return true;
}

/* cleanUpFB's first sprite (the frames' list 7 command, rd_alpha_drop.h's
   overwrite): SCENE's alpha written whole */
static bool zcPushOverwrite(RdFrame *f, uint32_t scene, uint32_t w, uint32_t h)
{
    bool ok = rd__st_target(f, 7, scene, w, h) && rd__st_push(f, 7, RDC_COLORMASK) != NULL &&
              rd__st_test(f, 7, RD_TEST_Z_ALWAYS) &&
              rd__st_push1(f, 7, RDC_ZWRITE, RD_ZWRITE_OFF) && rd__st_push1(f, 7, RDC_PABE, 0);
    RdCmd *c = ok ? rd__st_push(f, 7, RDC_ALPHA) : NULL;
    if (c) {
        c->b[0] = RD_BLEND_CS_AS_ADD_CD;
        c->b[1] = 0;
    }
    ok = c && rd__st_push(f, 7, RDC_TEXTURE_OFF) && rd__st_push1(f, 7, RDC_ABE, 1) &&
         rd__st_push1(f, 7, RDC_SHADE, 0);
    RdPostRec p;
    memset(&p, 0, sizeof(p));
    p.exactInt = 1;
    p.rect[0] = (float)(0x8000 - (int32_t)w * 8);
    p.rect[1] = (float)(0x8000 - (int32_t)h * 8);
    p.rect[2] = (float)(0x8000 + (int32_t)w * 8);
    p.rect[3] = (float)(0x8000 + (int32_t)h * 8);
    p.scalar[0] = 1024.0f;
    p.scalar[1] = 1024.0f;
    p.scalar[2] = 1.0f;
    p.lutOffset = ~0u;
    c = ok ? rd__st_push(f, 7, RDC_POST_STUB) : NULL;
    if (c) {
        c->b[0] = RD_POST_FLARE;
        c->u[1] = rd__frame_payload(f, &p, (uint32_t)sizeof(p));
        c->u[2] = (uint32_t)sizeof(p);
    }
    return c != NULL;
}

static bool zcFrame(RdFrame *f, uint32_t scene, uint32_t w, uint32_t h, RdMesh mesh, RdTex tex)
{
    memset(f, 0, sizeof(*f));
    rd__reset_state_block(&f->startState);
    f->gsW = w;
    f->gsH = h;
    bool ok = rd__st_target(f, 0, scene, w, h);
    RdCmd *c = ok ? rd__st_push(f, 0, RDC_CLEAR) : NULL;
    if (c) {
        c->u[0] = scene;
        c->b[0] = 0x20;
        c->b[1] = 0x30;
        c->b[2] = 0x40;
        c->b[3] = 0x80;
        c->b[4] = 1;
        c->u[1] = 0;
    }
    ok = ok && c && rd__st_push1(f, 0, RDC_COLCLAMP, 1) && rd__st_push1(f, 0, RDC_SHADE, 1) &&
         rd__st_push1(f, 0, RDC_TEXA, RD_TEXA_80_80);
    ok = ok && zcTexState(f, 5, tex, RD_BLEND_CS_FIX_ADD_CD, 0) && zcPushMesh(f, mesh);
    ok = ok && rd__st_push1(f, 6, RDC_SHADE, 0) &&
         zcTexState(f, 6, tex, RD_BLEND_CS_AS_ADD_CD, 0x80) && zcPushSprites(f);
    ok = ok && zcPushOverwrite(f, scene, w, h);
    return ok;
}

static bool zcReplayRead(const RdFrame *f, RdTargetRec *t, uint8_t *px, size_t size)
{
    if (!rd__replay_frame(f, 0, false) || rhi_device_lost()) {
        return false;
    }
    return rd__read_rhi_texture(t->color, &t->colorState, t->tw, t->th, px, size) &&
           !rhi_device_lost();
}

/* the frame's pipelines made before the compared replays (rd_vu_early.c
   vezGatherAll's form) */
static void zcGatherAll(const RdFrame *f)
{
    rd__replay_set_window(UINT32_MAX, 0);
    rd__pipeline_gather(true);
    (void)rd__replay_frame(f, 0, false);
    rd__pipeline_gather(false);
    rd__replay_set_window(0, 0);
    rhi_wait_idle();
    if (!rhi_device_lost()) {
        bool stopped = false;
        (void)rd__pipeline_create_gathered(&stopped);
    }
    for (int round = 0; round < ZC_MAKE_ROUNDS && !rhi_device_lost(); round++) {
        (void)rd__replay_frame(f, 0, false);
        rhi_wait_idle();
        if (rd__pipeline_twin_queued() == 0u) {
            break;
        }
        (void)rd__pipeline_twin_make_all();
    }
}

static void zcVerdict(bool pass, const char *words)
{
    s_zc.test = pass ? 1 : 0;
    s_zc.state = pass ? ZC_ON : ZC_OFF;
    snprintf(s_zc.why, sizeof(s_zc.why), "%s (self-test %s)", pass ? "on" : "off for the run",
             words);
    stateLine();
}

bool rd__zc_selftest(void)
{
    if (!g_rd.inited || !g_rd.hasDevice || s_zc.state != ZC_HELD) {
        return true; /* off, or forced on: nothing to check */
    }
    RdTargetRec *t = rd__target_rec(sceneId());
    if (t == NULL || !t->color.id || !t->withDepth || t->format != RHI_FMT_RGBA8_UNORM) {
        s_zc.test = -1;
        snprintf(s_zc.why, sizeof(s_zc.why),
                 "held (self-test not run: no SCENE target with a depth to run it on)");
        stateLine();
        return true;
    }
    const double t0 = rd__now_ms();
    const RdMesh mesh = zcMesh();
    const RdTex tex = zcTexture();
    const uint32_t scene = sceneId();
    const size_t size = (size_t)t->tw * t->th * 4u;
    uint8_t *a = malloc(size), *b = malloc(size), *c = malloc(size);
    static RdFrame f;
    const bool built =
        mesh.id && tex.id && a && b && c && zcFrame(&f, scene, t->w, t->h, mesh, tex);
    const uint32_t pipeMark = rd__pipeline_mark();
    const bool wasBlocked = g_rd.msaaBlocked;
    g_rd.msaaBlocked = true;
    bool okA = false, okB = false, okC = false;
    size_t differ = 0, first = 0, unsteady = 0, drawn = 0;
    s_zc.selfMeshes = s_zc.selfSprites = s_zc.selfBoxed = 0;
    if (built) {
        s_zc.holding = true;
        s_zc.testing = true; /* the on arm's draws gathered too */
        zcGatherAll(&f);
        s_zc.testing = false;
        okC = zcReplayRead(&f, t, c, size);
        s_zc.testing = true;
        s_zc.selfMeshes = s_zc.selfSprites = s_zc.selfBoxed = 0;
        okA = okC && zcReplayRead(&f, t, a, size);
        s_zc.testing = false;
        okB = okA && zcReplayRead(&f, t, b, size);
        s_zc.holding = false;
        if (okA && okB && okC) {
            for (size_t k = 0; k < size; k += 4u) {
                unsteady += memcmp(b + k, c + k, 4) != 0;
                drawn += b[k] != 0x20u || b[k + 1] != 0x30u || b[k + 2] != 0x40u;
                if (memcmp(a + k, b + k, 4) != 0 && differ++ == 0u) {
                    first = k;
                }
            }
        }
    }
    g_rd.msaaBlocked = wasBlocked;
    rd__pipeline_twin_forget_queued();
    char words[900];
    bool pass = false, notRun = false;
    if (!built || !okA || !okB || !okC) {
        notRun = true;
        snprintf(words, sizeof(words), "not run: %s",
                 !built              ? "its frame could not be built"
                 : rhi_device_lost() ? "the device was lost in its replays"
                                     : "a replay or the readback failed");
    } else if (unsteady != 0u) {
        notRun = true;
        snprintf(words, sizeof(words),
                 "not run: its frame drawn twice without the unit gave %zu of %ux%u texels apart "
                 "(no verdict)",
                 unsteady, t->tw, t->th);
    } else if (differ != 0u) {
        const uint8_t *x = a + first, *y = b + first;
        snprintf(words, sizeof(words),
                 "failed: %zu of %ux%u texels differ, the first at texel %zu: %02X%02X%02X%02X "
                 "for %02X%02X%02X%02X (%llu meshes not drawn, %llu sprites not drawn, %llu "
                 "boxed)%s",
                 differ, t->tw, t->th, first / 4u, x[0], x[1], x[2], x[3], y[0], y[1], y[2], y[3],
                 (unsigned long long)s_zc.selfMeshes, (unsigned long long)s_zc.selfSprites,
                 (unsigned long long)s_zc.selfBoxed,
                 s_zc.env == 2 ? ", ICO_RD_ZERO_CUT=sabotage" : "");
    } else if (drawn == 0u || s_zc.selfMeshes == 0u || s_zc.selfSprites == 0u ||
               s_zc.selfBoxed == 0u) {
        /* its frame did not reach the unit: no verdict, never "failed" */
        notRun = true;
        snprintf(words, sizeof(words),
                 "not run: its frame did not reach it (%zu texels drawn, %llu meshes not drawn, "
                 "%llu sprites not drawn, %llu boxed)",
                 drawn, (unsigned long long)s_zc.selfMeshes, (unsigned long long)s_zc.selfSprites,
                 (unsigned long long)s_zc.selfBoxed);
    } else {
        pass = true;
        snprintf(words, sizeof(words),
                 "passed: the same bytes on %ux%u texels, %zu drawn, %llu mesh not drawn, %llu "
                 "sprites not drawn, %llu cut to their live boxes, in %.1f ms",
                 t->tw, t->th, drawn, (unsigned long long)s_zc.selfMeshes,
                 (unsigned long long)s_zc.selfSprites, (unsigned long long)s_zc.selfBoxed,
                 rd__now_ms() - t0);
    }
    rd__frame_free(&f);
    const uint32_t released = rd__pipeline_forget_since(pipeMark);
    if (mesh.id) {
        rd_destroy_vu_mesh(mesh);
    }
    if (tex.id) {
        rd_destroy_texture(tex);
    }
    t->clearPending = 1; /* the next replay starts SCENE from its clear */
    free(a);
    free(b);
    free(c);
    if (pass) {
        const size_t at = strlen(words);
        snprintf(words + at, sizeof(words) - at, ", its %u pipelines released", (unsigned)released);
    }
    if (notRun) {
        s_zc.test = -1;
        snprintf(s_zc.why, sizeof(s_zc.why),
                 "held (self-test %s; tried again at the next start: nothing left out until it "
                 "passes)",
                 words);
        stateLine();
        return true;
    }
    zcVerdict(pass, words);
    return pass;
}
