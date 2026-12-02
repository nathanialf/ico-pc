/* rd_alpha_drop.c: the shadow composites' alpha passes not drawn where SCENE's
 * alpha is written again before anything reads it (rd_alpha_drop.h says what,
 * why and the proof's rules; docs/port/RENDER_PERF.md, "The composites' alpha
 * passes not drawn").
 *
 *   rd_adrop_effect, rd_adrop_bit_safe, rd_adrop_proof_*  pure (the tests')
 *   rd__adrop_scan_*   the proof over a replay's commands (rd_store_plan.c)
 *   rd__adrop_take     rd_replay.c doScreen: the pair drawn as its colour
 *                      pass where the proof held */
#include "rd_alpha_drop.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_shadow_box.h"

static const char *const kWhy[RD_ADROP_WHY_COUNT] = {
    [RD_ADROP_WHY_NONE] = "not drawn",
    [RD_ADROP_WHY_OFF] = "off",
    [RD_ADROP_WHY_AD] = "a blend reads SCENE's alpha",
    [RD_ADROP_WHY_TEX] = "SCENE read as a texture",
    [RD_ADROP_WHY_FOG] = "the fog first",
    [RD_ADROP_WHY_BIT] = "DATE reads a bit the composite could change",
    [RD_ADROP_WHY_UNKNOWN] = "an action not modelled",
    [RD_ADROP_WHY_END] = "no overwrite before the replay's end",
    [RD_ADROP_WHY_WINDOW] = "a pass window",
    [RD_ADROP_WHY_UNPLANNED] = "not in the scan",
};

const char *rd__adrop_why_text(int why)
{
    return why >= 0 && why < RD_ADROP_WHY_COUNT ? kWhy[why] : "?";
}

int rd__adrop_env(const char *env)
{
    const char *e = env ? env : getenv("ICO_RD_ALPHA_DROP"); /* the tests only: no config key */
    if (!e || !e[0]) {
        return -1;
    }
    if (strcmp(e, "sabotage") == 0) {
        return 2;
    }
    return e[0] == '0' ? 0 : 1;
}

/* ------------------------------------------------------------ the pure part */

static bool readsAd(const RdDrawState *d)
{
    return d->abe && (d->blend == RD_BLEND_CS_AD_ADD_CD || d->blend == RD_BLEND_CD_SUB_CS_AD ||
                      d->blend == RD_BLEND_LERP_AD);
}

/* the post sprite writes As at every texel of the frame whatever the
 * destination held (rd_alpha_drop.h: the overwrite) */
static bool overwrites(const RdStateBlock *st, const RdPostRec *p)
{
    const RdDrawState *d = &st->ds;
    const RdTestState *t = &d->test;
    if (!(d->colorMask & 8u) || (d->fbmsk & 0xFF000000u) != 0u || t->date != RD_DATE_OFF) {
        return false;
    }
    if (t->ate && t->atst != RD_ATST_ALWAYS && t->afail != RD_AFAIL_FB_ONLY) {
        return false; /* a fragment that fails keeps the destination's alpha */
    }
    if (st->depth != 0u && t->zte && t->ztst != RD_ZTST_ALWAYS) {
        return false;
    }
    if (st->gsW == 0u || st->gsH == 0u || st->scissor[0] > 0 || st->scissor[1] > 0 ||
        st->scissor[2] < (int32_t)st->gsW - 1 || st->scissor[3] < (int32_t)st->gsH - 1) {
        return false;
    }
    /* every GS pixel's block from either half-line origin (rd_replay.c
     * blurCoversTarget's, with both) */
    const int64_t ox = 16 * (2048 - (int64_t)(st->gsW >> 1));
    const int64_t oy = 16 * (2048 - (int64_t)(st->gsH >> 1));
    const int64_t x0 = (int64_t)p->rect[0], y0 = (int64_t)p->rect[1];
    const int64_t x1 = (int64_t)p->rect[2], y1 = (int64_t)p->rect[3];
    return x0 <= ox && x1 > ox + 16 * ((int64_t)st->gsW - 1) && y0 <= oy &&
           y1 > oy + 8 + 16 * ((int64_t)st->gsH - 1);
}

int rd_adrop_effect(const RdCmd *c, const RdStateBlock *st, const RdPostRec *p, uint32_t T,
                    uint32_t texTarget, bool texDepth, int *why)
{
    *why = RD_ADROP_WHY_NONE;
    const bool onT = st->color == T;
    const bool texT = texTarget == T && !texDepth;
    switch (c->type) {
    case RDC_NOP:
    case RDC_OVERLAY_TEXT:
    case RDC_COPY:
    case RDC_EXACT_BLEND:
    case RDC_WORLD_PRIMS: /* not replayed (rd_store_plan.c) */
    case RDC_CLEAR:       /* no read; not taken as an overwrite */
    case RDC_SHADOW_RESET:
    case RDC_SHADOW_STRIP:
        return RD_ADROP_E_NONE;
    case RDC_SHADOW_RESOLVE:
        if (onT) {
            *why = RD_ADROP_WHY_UNKNOWN;
            return RD_ADROP_E_READ;
        }
        return RD_ADROP_E_NONE;
    case RDC_SCREEN:
    case RDC_MESH:
    case RDC_SKINNED:
    case RDC_GRID:
    case RDC_PARTICLES:
        if (texT) {
            *why = RD_ADROP_WHY_TEX;
            return RD_ADROP_E_READ;
        }
        if (onT && readsAd(&st->ds)) {
            *why = RD_ADROP_WHY_AD;
            return RD_ADROP_E_READ;
        }
        return onT && st->ds.test.date != RD_DATE_OFF ? RD_ADROP_E_MSB : RD_ADROP_E_NONE;
    case RDC_POST_STUB:
        if (c->b[0] == RD_POST_FOG) {
            if (onT || texT) {
                *why = RD_ADROP_WHY_FOG;
                return RD_ADROP_E_READ;
            }
            return RD_ADROP_E_NONE;
        }
        if (!rd__is_blur_kind(c->b[0])) {
            return RD_ADROP_E_NONE; /* a stub: not replayed */
        }
        if (texT || (p && p->src == T)) {
            *why = RD_ADROP_WHY_TEX;
            return RD_ADROP_E_READ;
        }
        if (!onT) {
            return RD_ADROP_E_NONE;
        }
        if (readsAd(&st->ds)) {
            *why = RD_ADROP_WHY_AD;
            return RD_ADROP_E_READ;
        }
        if (st->ds.test.date != RD_DATE_OFF) {
            return RD_ADROP_E_MSB;
        }
        return p && overwrites(st, p) ? RD_ADROP_E_OVERWRITE : RD_ADROP_E_NONE;
    default:
        if (onT || texT) {
            *why = RD_ADROP_WHY_UNKNOWN;
            return RD_ADROP_E_READ;
        }
        return RD_ADROP_E_NONE;
    }
}

bool rd_adrop_bit_safe(const RdStateBlock *st)
{
    const RdTestState *t = &st->ds.test;
    return t->date == RD_DATE_DEST_ALPHA_0 && !st->ds.fba && t->ate && t->afail == RD_AFAIL_KEEP;
}

void rd_adrop_proof_reset(RdAdropProof *p)
{
    memset(p, 0, sizeof(*p));
}

void rd_adrop_proof_open(RdAdropProof *p, uint32_t ord, uint32_t target, bool bitSafe)
{
    if (p->n > 0 && p->target != target) {
        rd_adrop_proof_end(p, RD_ADROP_WHY_UNKNOWN); /* composites on two targets */
    }
    p->target = target;
    if (p->n >= RD_ADROP_MAX) {
        return; /* not named: drawn (RD_ADROP_WHY_UNPLANNED) */
    }
    p->c[p->n].ord = ord;
    p->c[p->n].bitSafe = bitSafe;
    p->c[p->n].open = true;
    p->c[p->n].msb = false;
    p->c[p->n].why = RD_ADROP_WHY_NONE;
    p->n++;
}

void rd_adrop_proof_event(RdAdropProof *p, int e, int why)
{
    for (uint32_t i = 0; i < p->n; i++) {
        if (!p->c[i].open) {
            continue;
        }
        if (e == RD_ADROP_E_OVERWRITE) {
            p->c[i].open = false; /* proven: why stays NONE */
        } else if (e == RD_ADROP_E_READ) {
            p->c[i].open = false;
            p->c[i].why = (uint8_t)why;
        } else if (e == RD_ADROP_E_MSB && !p->c[i].bitSafe) {
            p->c[i].open = false;
            p->c[i].why = RD_ADROP_WHY_BIT;
        } else if (e == RD_ADROP_E_MSB) {
            p->c[i].msb = true;
        }
    }
}

void rd_adrop_proof_end(RdAdropProof *p, int why)
{
    for (uint32_t i = 0; i < p->n; i++) {
        if (p->c[i].open) {
            p->c[i].open = false;
            p->c[i].why = (uint8_t)why;
        }
    }
}

int rd_adrop_proof_verdict(const RdAdropProof *p, uint32_t ord, bool *msb)
{
    if (msb) {
        *msb = false;
    }
    for (uint32_t i = 0; i < p->n; i++) {
        if (p->c[i].ord == ord) {
            if (msb) {
                *msb = p->c[i].msb;
            }
            return p->c[i].open ? RD_ADROP_WHY_END : p->c[i].why;
        }
    }
    return RD_ADROP_WHY_UNPLANNED;
}

/* ------------------------------------------------------------ the renderer */

static struct {
    int env;   /* rd__adrop_env, read at init */
    long lost; /* ICO_LOSS_ROW */
    int force; /* the bench's: -1, 0, 1 */
    bool inited, said, saidState;
    RdAdropProof proof;
    bool valid;          /* the scan ran ... */
    uint32_t scanReplay; /* ... for this replay (g_rd.replayCounter at its end) */
    uint32_t replay;
    /* this replay's and the run's: pairs seen, not drawn, already in one
     * pass, and the drawn ones by reason */
    uint32_t rPairs, rDropped, rOne;
    uint64_t pairs, dropped, one, why[RD_ADROP_WHY_COUNT];
} s_ad = {.env = -1, .force = -1};

/* the 10 s block's (__atomic: the render thread adds, the window's line
 * takes) */
static struct {
    uint64_t pairs, dropped, one, why[RD_ADROP_WHY_COUNT];
} s_blk;

static void lazyInit(void)
{
    if (!s_ad.inited) {
        rd__adrop_init();
    }
}

static bool wanted(void)
{
    lazyInit();
    if (s_ad.lost > 0) {
        return false;
    }
    if (s_ad.force >= 0) {
        return s_ad.force == 1;
    }
    return s_ad.env >= 1 || (s_ad.env < 0 && RD_ALPHA_DROP_DEFAULT);
}

bool rd__adrop_on(void)
{
    return wanted();
}

void rd__adrop_force(int v)
{
    lazyInit();
    s_ad.force = v < 0 ? -1 : (v ? 1 : 0);
}

void rd__adrop_init(void)
{
    const int force = s_ad.inited ? s_ad.force : -1;
    memset(&s_ad, 0, sizeof(s_ad));
    s_ad.inited = true;
    s_ad.force = force;
    s_ad.env = rd__adrop_env(NULL);
    const char *row = getenv("ICO_LOSS_ROW");
    s_ad.lost = row != NULL ? strtol(row, NULL, 10) : 0;
    s_ad.lost = s_ad.lost > 0 ? s_ad.lost : 0;
    if (s_ad.lost > 0) {
        rd__log("alpha drop: the shadow composites' alpha passes: off (for this start: the loss "
                "ladder, %ld start%s in a row before this one lost the graphics device or hung "
                "its driver, ICO_LOSS_ROW %ld; nothing written to the settings)",
                s_ad.lost, s_ad.lost == 1 ? "" : "s", s_ad.lost);
    } else if (s_ad.env == 0) {
        rd__log("alpha drop: ICO_RD_ALPHA_DROP=0: every shadow composite's alpha pass drawn");
    } else if (s_ad.env == 2) {
        rd__log("alpha drop: ICO_RD_ALPHA_DROP=sabotage: a composite's alpha pass not drawn where "
                "the proof refused it (a target must differ)");
    }
}

void rd__adrop_scan_begin(const RdFrame *f)
{
    (void)f;
    rd_adrop_proof_reset(&s_ad.proof);
    s_ad.valid = false;
}

void rd__adrop_scan_cmd(const RdFrame *f, const RdCmd *c, const RdStateBlock *st, bool state,
                        uint32_t ord)
{
    RdAdropProof *p = &s_ad.proof;
    if (c->type == RDC_UPSCALE_POINT) {
        /* a state command that reads SCENE for the upscaler (rd_upscale.h) */
        rd_adrop_proof_event(p, RD_ADROP_E_READ, RD_ADROP_WHY_UNKNOWN);
        return;
    }
    if (state) {
        return;
    }
    if (p->n > 0) {
        RdPostRec rec, *pr = NULL;
        if (c->type == RDC_POST_STUB && f && f->payload) {
            memcpy(&rec, f->payload + c->u[1], sizeof(rec));
            pr = &rec;
        }
        const RdTexRec *tv = st->tex ? rd__tex_rec(st->tex) : NULL;
        const bool isTarget = tv && tv->kind == RD_TEXKIND_TARGET;
        int why = 0;
        const int e = rd_adrop_effect(c, st, pr, p->target, isTarget ? tv->target : 0u,
                                      isTarget && tv->view == RD_VIEW_DEPTH, &why);
        rd_adrop_proof_event(p, e, why);
    }
    uint32_t src = 0;
    if (c->type == RDC_SCREEN && rd__shadow_box_role(ord, &src) == 3 /* ROLE_COMPOSITE */) {
        rd_adrop_proof_open(p, ord, st->color, rd_adrop_bit_safe(st));
    }
}

void rd__adrop_scan_end(void)
{
    rd_adrop_proof_end(&s_ad.proof, g_rdWin.first ? RD_ADROP_WHY_WINDOW : RD_ADROP_WHY_END);
    if (g_rdWin.first) {
        /* a pass window reads targets mid-frame: every composite drawn */
        for (uint32_t i = 0; i < s_ad.proof.n; i++) {
            s_ad.proof.c[i].why = RD_ADROP_WHY_WINDOW;
        }
    }
    s_ad.valid = true;
    s_ad.scanReplay = g_rd.replayCounter;
}

static void add(uint64_t *blk, uint64_t *run, uint64_t v)
{
    __atomic_fetch_add(blk, v, __ATOMIC_RELAXED);
    *run += v;
}

void rd__adrop_take(RdDrawPass *ex, int *ne)
{
    uint32_t hi = 255u;
    if (ex == NULL || ne == NULL || !g_rd.noDual || !rd__shadow_box_comp_alpha(&hi)) {
        return;
    }
    if (s_ad.replay != g_rd.replayCounter) {
        s_ad.replay = g_rd.replayCounter;
        s_ad.rPairs = s_ad.rDropped = s_ad.rOne = 0;
    }
    if (*ne == 1) {
        s_ad.rOne++;
        add(&s_blk.one, &s_ad.one, 1u); /* the one-pass blend took it first */
        return;
    }
    if (*ne != 2 || !rd__no_dual_second(ex, 1) || ex[1].key.gs.colorMask != 8u ||
        (ex[0].key.gs.colorMask & 8u) != 0u) {
        return;
    }
    s_ad.rPairs++;
    add(&s_blk.pairs, &s_ad.pairs, 1u);
    int why = RD_ADROP_WHY_OFF;
    if (wanted()) {
        bool msb = false;
        why = s_ad.valid && s_ad.scanReplay == g_rd.replayCounter
                  ? rd_adrop_proof_verdict(&s_ad.proof, g_rdStoreOrd, &msb)
                  : RD_ADROP_WHY_UNPLANNED;
        if (why == RD_ADROP_WHY_NONE && msb && hi > 127u) {
            /* the top-bit rule needs As under 0x80 (the shadow box's bound
             * for this composite in this replay: 255 once a level came
             * brighter than the scan read) */
            why = RD_ADROP_WHY_BIT;
        }
    }
    const bool drop = why == RD_ADROP_WHY_NONE || (s_ad.env == 2 && why != RD_ADROP_WHY_OFF);
    if (!drop) {
        add(&s_blk.why[why], &s_ad.why[why], 1u);
        return;
    }
    *ne = 1; /* the colour pass alone */
    s_ad.rDropped++;
    add(&s_blk.dropped, &s_ad.dropped, 1u);
    if (!s_ad.said) {
        s_ad.said = true;
        rd__log("alpha drop: a shadow composite's alpha pass not drawn, frame %u (command %u: "
                "SCENE's alpha written again before any read%s; reported once)",
                g_rd.replayCounter, g_rdStoreOrd,
                why != RD_ADROP_WHY_NONE ? ", ICO_RD_ALPHA_DROP=sabotage" : "");
    }
}

static int whyText(char *out, size_t cap, const uint64_t *w)
{
    int at = 0;
    bool any = false;
    for (int i = 1; i < RD_ADROP_WHY_COUNT && at >= 0 && (size_t)at < cap; i++) {
        if (w[i] == 0u) {
            continue;
        }
        at += snprintf(out + at, cap - (size_t)at, "%s%s %llu", any ? ", " : "", kWhy[i],
                       (unsigned long long)w[i]);
        any = true;
    }
    if (!any && cap > 0) {
        at = snprintf(out, cap, "none");
    }
    return at;
}

void rd__adrop_line(void)
{
    uint64_t w[RD_ADROP_WHY_COUNT];
    const uint64_t pairs = __atomic_exchange_n(&s_blk.pairs, 0, __ATOMIC_RELAXED);
    const uint64_t dropped = __atomic_exchange_n(&s_blk.dropped, 0, __ATOMIC_RELAXED);
    const uint64_t one = __atomic_exchange_n(&s_blk.one, 0, __ATOMIC_RELAXED);
    for (int i = 0; i < RD_ADROP_WHY_COUNT; i++) {
        w[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
    }
    if (pairs + one == 0u) {
        return;
    }
    char why[384];
    (void)whyText(why, sizeof(why), w);
    fprintf(stderr,
            "window: alpha drop: %llu shadow composites' alpha passes not drawn of %llu (%llu "
            "already in one pass; drawn: %s)\n",
            (unsigned long long)dropped, (unsigned long long)pairs, (unsigned long long)one, why);
}

int rd__adrop_stats_text(char *out, size_t cap)
{
    char why[384];
    (void)whyText(why, sizeof(why), s_ad.why);
    const bool now = s_ad.replay == g_rd.replayCounter;
    return snprintf(out, cap,
                    "alpha drop %s: %u of %u composites' alpha passes not drawn (%u already in one "
                    "pass); the run: %llu of %llu (%llu already in one pass; drawn: %s)",
                    wanted() ? "on" : "off", now ? s_ad.rDropped : 0u, now ? s_ad.rPairs : 0u,
                    now ? s_ad.rOne : 0u, (unsigned long long)s_ad.dropped,
                    (unsigned long long)s_ad.pairs, (unsigned long long)s_ad.one, why);
}

void rd__adrop_run_counts(uint64_t *pairs, uint64_t *dropped, uint64_t *why)
{
    /* written on the replaying thread (plain adds); read between replays */
    *pairs = s_ad.pairs;
    *dropped = s_ad.dropped;
    for (int i = 0; i < RD_ADROP_WHY_COUNT; i++) {
        why[i] = s_ad.why[i];
    }
}
