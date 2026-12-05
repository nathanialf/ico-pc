/* rd_glow_rows.c: the glow's paste onto SCENE over the rows its glow can
 * reach (rd_glow_rows.h; docs/port/RENDER_PERF_3.md, "The glow's paste over
 * its rows"). */
#include "rd_glow_rows.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_glow_blur.h" /* RD_GLOW_BLUR_TAPS */
#include "rd_lamps.h"     /* rd__lamps_lit_rows_after, the roles */
#include "rd_late_pass.h" /* rd__fx_defer_on */
#include "rd_replay.h"

static const char *const kWhy[RD_GROWS_WHY_COUNT] = {
    [RD_GROWS_WHY_NONE] = "over its rows",
    [RD_GROWS_WHY_OFF] = "off",
    [RD_GROWS_WHY_PLAN] = "not a lamps picture or WORK2's rows not known",
    [RD_GROWS_WHY_FORM] = "the reduction, eye blur or paste of another form",
    [RD_GROWS_WHY_BLUR] = "the blur pairs not drawn by the glow blur",
    [RD_GROWS_WHY_LATE] = "the paste deferred",
    [RD_GROWS_WHY_WHOLE] = "the bound holds every row",
    [RD_GROWS_WHY_PASS] = "the other draws of its pass reach every tile row",
};

const char *rd__glow_rows_why_text(int why)
{
    return why >= 0 && why < RD_GROWS_WHY_COUNT ? kWhy[why] : "?";
}

/* ------------------------------------------------------------- the bound */

/* the source rows [*a, *b] a window of GS texels [lo, hi] reads in a source
 * of n rows at s texels a GS row: under CLAMP the window clamped to the
 * rows; under REPEAT (fx_axis: wrapped on the period per, then clamped to
 * the n rows) the same where the window stays inside [0, per) (no texel
 * wraps), else false (the caller takes the source whole) */
static bool srcRows(double lo, double hi, uint32_t n, double s, bool clamp, uint32_t per,
                    int64_t *a, int64_t *b)
{
    int64_t ra = (int64_t)floor(lo * s), rb = (int64_t)floor(hi * s);
    if (ra < 0 || rb >= (int64_t)n) {
        if (!clamp && (ra < 0 || per == 0u || rb >= (int64_t)per)) {
            return false;
        }
        ra = ra < 0 ? 0 : ra;
        rb = rb >= (int64_t)n ? (int64_t)n - 1 : rb;
        ra = ra >= (int64_t)n ? (int64_t)n - 1 : ra;
        rb = rb < 0 ? 0 : rb;
    }
    *a = ra;
    *b = rb;
    return true;
}

static bool anyLit(const uint8_t *src, int64_t a, int64_t b)
{
    for (int64_t i = a; i <= b; i++) {
        if (src[i]) {
            return true;
        }
    }
    return false;
}

bool rd__glow_rows_map(const RdGlowRowsMap *m, const uint8_t *src, uint8_t *out, uint32_t n,
                       double ds, double slack)
{
    const double row = slack > 0.0 ? 1.0 : 0.0; /* a texel of the target's each side */
    if (!(m->y1 > m->y0) || !(m->v1 != m->v0) || m->n == 0u || !(m->s > 0.0) || !(ds > 0.0) ||
        !isfinite(m->y0) || !isfinite(m->y1) || !isfinite(m->v0) || !isfinite(m->v1)) {
        return false;
    }
    const bool whole = anyLit(src, 0, (int64_t)m->n - 1);
    const double k = (m->v1 - m->v0) / (m->y1 - m->y0);
    for (uint32_t r = 0; r < n; r++) {
        /* the GS rows of texel row r, one texel more each side (the
           target's jitter, the half-line, the sample point inside it) */
        double g0 = ((double)r - row) / ds, g1 = ((double)r + 1.0 + row) / ds;
        if (g1 <= m->y0 || g0 >= m->y1) {
            out[r] = 0; /* not drawn by the sprite: as it was (the caller's) */
            continue;
        }
        g0 = g0 < m->y0 ? m->y0 : g0;
        g1 = g1 > m->y1 ? m->y1 : g1;
        double va = m->v0 + (g0 - m->y0) * k, vb = m->v0 + (g1 - m->y0) * k;
        if (va > vb) {
            const double t = va;
            va = vb;
            vb = t;
        }
        /* one GS texel more each side: the bilinear's second row, the
           above-1x box's edge texels */
        int64_t a, b;
        if (!srcRows(va - slack, vb + slack, m->n, m->s, m->clamp, m->per, &a, &b)) {
            out[r] = whole ? 1u : 0u;
            continue;
        }
        out[r] = anyLit(src, a, b) ? 1u : 0u;
    }
    return true;
}

/* the down pass of the glow blur: row y reads, for each tap of weight
   above 0, the two rows around y + 0.5 + off (the second where the
   point's fraction is not 0; eps of slack each side where the coordinate
   is not exact); a row outside [0, n) is not the chain's (lit) */
static void blurRows(const float *off, const float *w, uint32_t taps, const uint8_t *src,
                     uint8_t *out, uint32_t n, double eps)
{
    for (uint32_t y = 0; y < n; y++) {
        bool lit = false;
        for (uint32_t t = 0; t < taps && !lit; t++) {
            if (!(w[y * taps + t] > 0.0f)) {
                continue;
            }
            const double c = (double)y + (double)off[y * taps + t];
            const int64_t a = (int64_t)floor(c - eps);
            const int64_t b = (int64_t)floor(c + eps) + (eps > 0.0 || c != floor(c) ? 1 : 0);
            lit = a < 0 || b >= (int64_t)n || anyLit(src, a, b);
        }
        /* a row's own reduction kept too (a bench row that leaves the
           down pass out leaves WORK0 as the reduction wrote it) */
        out[y] = lit || src[y] ? 1u : 0u;
    }
}

int rd__glow_rows_bound(const RdGlowRowsIn *in, bool sabotage, uint32_t *y0, uint32_t *y1)
{
    *y0 = 0;
    *y1 = in->th;
    const uint32_t n2 = in->red.n;
    if (in->th == 0u || in->th > 65536u || n2 == 0u || n2 > 65536u || in->h0 == 0u ||
        in->h0 > RD_GLOW_ROWS_MAXN || in->h3 == 0u || in->h3 > RD_GLOW_ROWS_MAXN ||
        in->litY0 > in->litY1 || in->litY1 > n2 || in->eye.n != in->h0 || in->paste.n != in->h3 ||
        (in->taps && (!in->off || !in->w)) || !(in->sy > 0.0)) {
        return RD_GROWS_WHY_FORM;
    }
    uint8_t *w2 = calloc(n2, 1), *a = calloc(in->h0, 1), *b = calloc(in->h0, 1);
    uint8_t *w3 = calloc(in->h3, 1), *sc = calloc(in->th, 1);
    int why = RD_GROWS_WHY_NONE;
    if (!w2 || !a || !b || !w3 || !sc) {
        why = RD_GROWS_WHY_FORM;
        goto done;
    }
    memset(w2 + in->litY0, 1, in->litY1 - in->litY0);
    /* the reduction and the eye blur cover their targets: every row is the
       map's (a row the map leaves out keeps the chain's 0 nowhere: lit) */
    const double slack = in->tight ? 0.0 : 1.0;
    if (!rd__glow_rows_map(&in->red, w2, a, in->h0, 1.0, slack) ||
        !(in->red.y0 <= 0.0 && in->red.y1 >= (double)in->h0) ||
        !(in->eye.y0 <= 0.0 && in->eye.y1 >= (double)in->h3)) {
        why = RD_GROWS_WHY_FORM;
        goto done;
    }
    if (in->taps) {
        /* the across pass samples each row at its texel centre: a row of
           slack on each side for a sampler that rounds the centre off */
        const bool slackRows = !in->tight && !in->exact;
        for (uint32_t y = 0; y < in->h0 && slackRows; y++) {
            b[y] = (uint8_t)(a[y] || (y > 0u && a[y - 1u]) || (y + 1u < in->h0 && a[y + 1u]));
        }
        if (slackRows) {
            memcpy(a, b, in->h0);
        }
        blurRows(in->off, in->w, in->taps, a, b, in->h0, slackRows ? 1.0 / 64.0 : 0.0);
    } else {
        memcpy(b, a, in->h0);
    }
    if (!rd__glow_rows_map(&in->eye, b, w3, in->h3, 1.0, slack) ||
        !rd__glow_rows_map(&in->paste, w3, sc, in->th, in->sy, slack)) {
        why = RD_GROWS_WHY_FORM;
        goto done;
    }
    uint32_t lo = in->th, hi = 0;
    for (uint32_t r = 0; r < in->th; r++) {
        if (sc[r]) {
            lo = r < lo ? r : lo;
            hi = r + 1u;
        }
    }
    if (lo >= hi) {
        *y0 = *y1 = 0; /* nothing lit: the paste adds nothing anywhere */
        goto done;
    }
    if (sabotage) {
        lo += (hi - lo) / 2u; /* the bound's first half dropped */
    }
    *y0 = lo;
    *y1 = hi;
    if (lo == 0u && hi == in->th) {
        why = RD_GROWS_WHY_WHOLE;
    }
done:
    free(w2);
    free(a);
    free(b);
    free(w3);
    free(sc);
    return why;
}

/* ------------------------------------------------------------- the switch */

static struct {
    int env;   /* -2 not read */
    int asked; /* -1 not decided */
    int force; /* the bench: -1 none */
    /* this replay's walk */
    uint32_t replay;
    bool redOk, eyeOk, pasteOk, blurOk;
    uint8_t formBad;
    RdGlowRowsMap red, eye, paste;
    uint32_t h0, h3;
    float *off, *w;
    uint32_t taps, offN;
    bool exact;
    /* the answer for this replay's paste */
    uint32_t ansReplay;
    bool ansValid, ans, ansCounted;
    int ansWhy, ansRaw; /* the answer, and the verdict before the switch */
    uint32_t ansAll;
    int32_t ay0;
    uint32_t ah;
    /* since start */
    uint64_t taken, kept, rowsKept, rowsAll, why[RD_GROWS_WHY_COUNT];
    bool said[RD_GROWS_WHY_COUNT], saidTaken;
} s_gr = {.env = -2, .asked = -1, .force = -1};

/* the 10 s block's counts */
static struct {
    uint64_t taken, kept, rowsKept, rowsAll, why[RD_GROWS_WHY_COUNT];
} s_grb;

int rd__glow_rows_env(void)
{
    if (s_gr.env == -2) {
        const char *e = getenv("ICO_RD_GLOW_ROWS"); /* the tests' word: no config key */
        s_gr.env = e == NULL || e[0] == '\0'                      ? -1
                   : strcmp(e, "1") == 0 || strcmp(e, "on") == 0  ? 1
                   : strcmp(e, "0") == 0 || strcmp(e, "off") == 0 ? 0
                   : strcmp(e, "sabotage") == 0                   ? 2
                                                                  : -1;
        if (e != NULL && e[0] != '\0' && s_gr.env < 0) {
            rd__log("glow rows: ICO_RD_GLOW_ROWS=%s is none of 0, 1, sabotage: unset", e);
        }
    }
    return s_gr.env;
}

static bool asked(void)
{
    if (s_gr.asked < 0) {
        const int e = rd__glow_rows_env();
        const char *lr = getenv("ICO_LOSS_ROW");
        const bool lost = e < 0 && lr != NULL && strtol(lr, NULL, 10) > 0;
        s_gr.asked = (e >= 1 || (e < 0 && RD_GLOW_ROWS_DEFAULT)) && !lost ? 1 : 0;
        rd__log("glow rows: %s (%s): in a lamps picture the glow's paste onto SCENE begins its "
                "pass over the rows its glow can reach (the lamps' rows of WORK2 carried through "
                "the reduction, the blur's taps, the eye blur and the paste on the CPU), where "
                "the pass area is on; the same bytes",
                s_gr.asked ? "on" : "off",
                e == 0                 ? "ICO_RD_GLOW_ROWS=0"
                : e == 1               ? "ICO_RD_GLOW_ROWS=1"
                : e == 2               ? "ICO_RD_GLOW_ROWS=sabotage: the bound's first half dropped"
                : lost                 ? "the loss ladder: a start after a lost one"
                : RD_GLOW_ROWS_DEFAULT ? "the build's default, on in a release"
                                       : "the build's default");
    }
    return s_gr.asked != 0;
}

bool rd__glow_rows_on(void)
{
    return s_gr.force >= 0 ? s_gr.force == 1 : asked();
}

void rd__glow_rows_force(int v)
{
    s_gr.force = v < 0 ? -1 : (v ? 1 : 0);
}

void rd__glow_rows_init(void)
{
    s_gr.replay = 0;
    s_gr.redOk = s_gr.eyeOk = s_gr.pasteOk = s_gr.blurOk = false;
    s_gr.ansValid = false;
    s_gr.taken = s_gr.kept = s_gr.rowsKept = s_gr.rowsAll = 0;
    memset(s_gr.why, 0, sizeof(s_gr.why));
    memset(s_gr.said, 0, sizeof(s_gr.said));
    s_gr.saidTaken = false;
    memset(&s_grb, 0, sizeof(s_grb));
}

/* --------------------------------------------------------------- the walk */

static void walkReset(void)
{
    if (s_gr.replay != g_rd.replayCounter) {
        s_gr.replay = g_rd.replayCounter;
        s_gr.redOk = s_gr.eyeOk = s_gr.pasteOk = s_gr.blurOk = false;
        s_gr.formBad = 0;
        s_gr.ansValid = s_gr.ansCounted = false;
    }
}

/* a sprite's rows: its rect over its target (GS pixels from the 12.4
   origin), its UVs over its source (GS texels) */
static bool spriteMap(const Replay *r, const RdFrame *f, const RdCmd *c, uint32_t srcId,
                      RdGlowRowsMap *m)
{
    RdPostRec p;
    if (!f->payload || (uint64_t)c->u[1] + sizeof(p) > f->payloadSize) {
        return false;
    }
    memcpy(&p, f->payload + c->u[1], sizeof(p));
    const RdTargetRec *src = rd__target_rec(srcId);
    if (!src || src->th == 0u || !(src->sy > 0.0f)) {
        return false;
    }
    const double oy = 16.0 * (2048.0 - (double)(r->st.gsH >> 1));
    m->y0 = ((double)p.rect[1] - oy) / 16.0;
    m->y1 = ((double)p.rect[3] - oy) / 16.0;
    m->v0 = (double)p.uv[1] / 16.0;
    m->v1 = (double)p.uv[3] / 16.0;
    m->n = src->th;
    m->s = (double)src->sy;
    m->clamp = r->st.ds.wrap.t == RD_WRAP_CLAMP;
    /* blurAux1's period: the float product and its round half to even */
    const float per = rintf(p.scalar[1] * src->sy);
    m->per = per >= 1.0f && per < 16777216.0f ? (uint32_t)per : 0u;
    return m->y1 > m->y0 && m->v1 != m->v0;
}

void rd__glow_rows_sprite(const Replay *r, const RdFrame *f, const RdCmd *c)
{
    if (c->type != RDC_POST_STUB || rd__glow_light_plan() != RD_GLOW_LIGHT_LAMPS) {
        return;
    }
    walkReset();
    const int role = rd__glow_light_role(g_rdStoreOrd);
    const RdTargetRec *dst = rd__target_rec(r->st.color);
    if (role == RD_GLOW_ROLE_REDUCTION) {
        s_gr.redOk =
            dst && dst->sy == 1.0f && spriteMap(r, f, c, (uint32_t)RD_TARGET_WORK2 + 1u, &s_gr.red);
        s_gr.h0 = dst ? dst->th : 0u;
        s_gr.formBad |= s_gr.redOk ? 0u : 1u;
    } else if (role == RD_GLOW_ROLE_EYE) {
        s_gr.eyeOk = dst && dst->sy == 1.0f && !r->st.ds.abe &&
                     spriteMap(r, f, c, (uint32_t)RD_TARGET_WORK0 + 1u, &s_gr.eye);
        s_gr.h3 = dst ? dst->th : 0u;
        s_gr.formBad |= s_gr.eyeOk ? 0u : 2u;
    } else if (role == RD_GLOW_ROLE_PASTE) {
        s_gr.pasteOk = spriteMap(r, f, c, (uint32_t)RD_TARGET_WORK3 + 1u, &s_gr.paste);
        s_gr.formBad |= s_gr.pasteOk ? 0u : 4u;
    }
}

static bool pow2(uint32_t v)
{
    return v != 0u && (v & (v - 1u)) == 0u;
}

void rd__glow_rows_blur(const uint8_t *table, uint32_t tw, uint32_t axisRow, uint32_t h0,
                        uint32_t th0, uint32_t th1)
{
    if (rd__glow_light_plan() != RD_GLOW_LIGHT_LAMPS) {
        return;
    }
    walkReset();
    s_gr.blurOk = false;
    if (!table || h0 == 0u || h0 > tw || h0 > RD_GLOW_ROWS_MAXN) {
        return;
    }
    const uint32_t need = h0 * RD_GLOW_BLUR_TAPS;
    if (s_gr.offN < need) {
        float *o = realloc(s_gr.off, need * sizeof(float));
        if (o) {
            s_gr.off = o;
        }
        float *w = realloc(s_gr.w, need * sizeof(float));
        if (w) {
            s_gr.w = w;
        }
        if (!o || !w) {
            return;
        }
        s_gr.offN = need;
    }
    /* as fx_glowblur_ps decodes it: weight (hi 256 + lo) / 65535, offset
       (hi 256 + lo) / 256 - 64 */
    for (uint32_t i = 0; i < h0; i++) {
        for (uint32_t k = 0; k < RD_GLOW_BLUR_TAPS; k++) {
            const uint8_t *t = table + ((size_t)(axisRow + k) * tw + i) * 4u;
            s_gr.w[i * RD_GLOW_BLUR_TAPS + k] = (float)(t[0] * 256u + t[1]) * (1.0f / 65535.0f);
            s_gr.off[i * RD_GLOW_BLUR_TAPS + k] =
                (float)(t[2] * 256u + t[3]) * (1.0f / 256.0f) - 64.0f;
        }
    }
    s_gr.taps = RD_GLOW_BLUR_TAPS;
    /* the shader's row coordinate (y + 0.5 + off, off a multiple of 1/256)
       over a power-of-two height is exact in float: no sub-texel slack */
    s_gr.exact = pow2(th0) && pow2(th1);
    s_gr.blurOk = true;
}

/* the verdict for this replay's paste on tc, the switch aside */
static int verdict(const RdTargetRec *tc, uint32_t *y0, uint32_t *y1)
{
    uint32_t a = 0, b = 0;
    if (rd__glow_light_plan() != RD_GLOW_LIGHT_LAMPS ||
        rd__lamps_lit_rows_after(&a, &b) != RD_LAMPS_LIT_ROWS) {
        return RD_GROWS_WHY_PLAN;
    }
    if (s_gr.replay != g_rd.replayCounter || !s_gr.redOk || !s_gr.eyeOk || !s_gr.pasteOk ||
        s_gr.formBad) {
        return RD_GROWS_WHY_FORM;
    }
    if (!s_gr.blurOk) {
        return RD_GROWS_WHY_BLUR;
    }
    if (rd__fx_defer_on()) {
        return RD_GROWS_WHY_LATE;
    }
    const RdGlowRowsIn in = {
        .litY0 = a,
        .litY1 = b,
        .red = s_gr.red,
        .h0 = s_gr.h0,
        .taps = s_gr.taps,
        .off = s_gr.off,
        .w = s_gr.w,
        .exact = s_gr.exact,
        .eye = s_gr.eye,
        .h3 = s_gr.h3,
        .paste = s_gr.paste,
        .th = tc->th,
        .sy = (double)tc->sy,
        .tight = false,
    };
    return rd__glow_rows_bound(&in, rd__glow_rows_env() == 2, y0, y1);
}

static void count(int why, uint32_t kept, uint32_t all)
{
    if (why == RD_GROWS_WHY_NONE) {
        s_gr.taken++;
        s_grb.taken++;
    } else {
        s_gr.kept++;
        s_grb.kept++;
        s_gr.why[why]++;
        s_grb.why[why]++;
    }
    s_gr.rowsKept += kept;
    s_gr.rowsAll += all;
    s_grb.rowsKept += kept;
    s_grb.rowsAll += all;
}

bool rd__glow_rows_area(uint32_t ord, const RdTargetRec *tc, int32_t *y0, uint32_t *h)
{
    if (!tc || rd__glow_light_plan() != RD_GLOW_LIGHT_LAMPS ||
        ord != rd__glow_light_role_ord(RD_GLOW_ROLE_PASTE)) {
        return false; /* not this replay's paste: the pass as the scan has it */
    }
    walkReset();
    if (s_gr.ansValid && s_gr.ansReplay == g_rd.replayCounter) {
        *y0 = s_gr.ay0;
        *h = s_gr.ah;
        return s_gr.ans; /* asked again (the crack fill's land, the begin): counted at the begin */
    }
    uint32_t a = 0, b = tc->th;
    int why = verdict(tc, &a, &b);
    s_gr.ansRaw = why;
    if (why == RD_GROWS_WHY_NONE && !rd__glow_rows_on()) {
        why = RD_GROWS_WHY_OFF;
    }
    if (why != RD_GROWS_WHY_NONE) {
        a = 0;
        b = tc->th;
    }
    s_gr.ansValid = true;
    s_gr.ansCounted = false;
    s_gr.ansReplay = g_rd.replayCounter;
    s_gr.ans = why == RD_GROWS_WHY_NONE;
    s_gr.ansWhy = why;
    s_gr.ansAll = tc->th;
    s_gr.ay0 = (int32_t)a;
    s_gr.ah = b - a;
    *y0 = s_gr.ay0;
    *h = s_gr.ah;
    return s_gr.ans;
}

void rd__glow_rows_begun(uint32_t ord, bool took)
{
    if (!s_gr.ansValid || s_gr.ansCounted || s_gr.ansReplay != g_rd.replayCounter ||
        ord != rd__glow_light_role_ord(RD_GLOW_ROLE_PASTE)) {
        return; /* not this replay's paste, or counted at its pass's begin already */
    }
    s_gr.ansCounted = true;
    int why = s_gr.ansWhy;
    if (why == RD_GROWS_WHY_NONE && !took) {
        why = RD_GROWS_WHY_PASS; /* the pass's other draws (or its size) kept it whole */
    }
    if (s_gr.force >= 0 && s_gr.ansRaw == RD_GROWS_WHY_NONE && (s_gr.force == 0 || took)) {
        /* the bench's row turned this paste: on, its pass begun over the bound; off, a
           paste with a bound kept whole */
        g_rdPerf.rowReplaced++;
    }
    uint32_t kept = s_gr.ah;
    if (why != RD_GROWS_WHY_NONE) {
        kept = s_gr.ansAll;
        if (why != RD_GROWS_WHY_OFF && !s_gr.said[why]) {
            s_gr.said[why] = true;
            rd__log("glow rows: the glow's paste kept whole: %s (frame %u, reported once for "
                    "this reason)",
                    kWhy[why], g_rd.replayCounter);
        }
    } else if (!s_gr.saidTaken) {
        s_gr.saidTaken = true;
        rd__log("glow rows: the glow's paste over SCENE's rows %d to %u of %u alone (the lamps' "
                "rows of WORK2 through the chain's reach), frame %u (reported once)",
                s_gr.ay0, (uint32_t)s_gr.ay0 + s_gr.ah, s_gr.ansAll, g_rd.replayCounter);
    }
    count(why, kept, s_gr.ansAll);
}

/* ------------------------------------------------------------- the lines */

static void whyWords(const uint64_t *w, char *out, size_t size)
{
    snprintf(out, size,
             "%llu off, %llu not a lamps picture, %llu form, %llu blur, %llu late, %llu "
             "every row, %llu its pass",
             (unsigned long long)w[RD_GROWS_WHY_OFF], (unsigned long long)w[RD_GROWS_WHY_PLAN],
             (unsigned long long)w[RD_GROWS_WHY_FORM], (unsigned long long)w[RD_GROWS_WHY_BLUR],
             (unsigned long long)w[RD_GROWS_WHY_LATE], (unsigned long long)w[RD_GROWS_WHY_WHOLE],
             (unsigned long long)w[RD_GROWS_WHY_PASS]);
}

void rd__glow_rows_line(void)
{
    if (s_grb.taken == 0 && s_grb.kept == s_grb.why[RD_GROWS_WHY_OFF]) {
        memset(&s_grb, 0, sizeof(s_grb));
        return;
    }
    char w[200];
    whyWords(s_grb.why, w, sizeof(w));
    fprintf(stderr,
            "window: glow rows: %llu of %llu glow pastes over their rows (%llu of %llu SCENE rows "
            "kept), %llu whole (%s)\n",
            (unsigned long long)s_grb.taken, (unsigned long long)(s_grb.taken + s_grb.kept),
            (unsigned long long)s_grb.rowsKept, (unsigned long long)s_grb.rowsAll,
            (unsigned long long)s_grb.kept, w);
    memset(&s_grb, 0, sizeof(s_grb));
}

void rd__glow_rows_text(char *out, size_t size)
{
    char w[200];
    whyWords(s_gr.why, w, sizeof(w));
    snprintf(out, size,
             "glow rows %s: %llu glow pastes over their rows (%llu of %llu SCENE rows kept), %llu "
             "whole (%s)",
             rd__glow_rows_on() ? "on" : "off", (unsigned long long)s_gr.taken,
             (unsigned long long)s_gr.rowsKept, (unsigned long long)s_gr.rowsAll,
             (unsigned long long)s_gr.kept, w);
}

void rd__glow_rows_counts(uint64_t *taken, uint64_t *kept, uint64_t *rowsKept, uint64_t *rowsAll)
{
    if (taken) {
        *taken = s_gr.taken;
    }
    if (kept) {
        *kept = s_gr.kept;
    }
    if (rowsKept) {
        *rowsKept = s_gr.rowsKept;
    }
    if (rowsAll) {
        *rowsAll = s_gr.rowsAll;
    }
}
