/*
 * port/render/rd_cmd_skip.c
 *
 * A VU draw's plan kept by its every input word (rd_cmd_skip.h), and the
 * plan itself (rd_replay_vu.c vuPlan's body, moved here whole).
 */
#include "rd_cmd_skip.h"
#include "rd_glow_source.h"
#include "rd_replay.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_native.h"    /* the cut rule's counts (rd__native_lerp_take) */
#include "rd_walk_cost.h" /* the 10 s line's clause */
#include "rd_zfirst.h"    /* an alpha-test split by depth first */

/* ------------------------------------------------------------- the plan */

int rd__cmdskip_plan_compute(const Replay *r, const RdStateBlock *s, const DrawSetup *ds,
                             uint8_t prog, uint8_t vs, bool plane, RdAlphaRange as,
                             RdDrawPass dp[8])
{
    /* The passes of a VU draw under state s (rd_replay_vu.c vuDraw): the
     * screen planner's, the alpha plan's under the command's As range, as
     * VU keys (vs, the program, vu_ps or vu_texa_ps, the clip plane, the
     * twin without the planes at a fractional scale), the exact blend's and
     * the two-pass blend's expansion; their count */
    RdDrawPass pl[3];
    /* a light source with the glow off: its own state (rd_glow_source.c) */
    RdStateBlock own;
    const int source = rd__glow_source_state(s, &own);
    s = source ? &own : s;
    int npl = rd__plan_screen_draw(s, RD_PRIM_TRIANGLES, RD_SPACE_WORLD, ds->tc->format,
                                   ds->depthFmt, pl);
    if (source != RD_GLOW_SOURCE_LIGHT) {            /* (its blend is no GS blend to leave out) */
        rd__plan_screen_draw_alpha(s, as, pl, &npl); /* the command's As range (doVuDraw) */
    }
    /* an alpha-test split noted, and drawn by depth first where that is on
       (rd_zfirst.h: three passes, the same bytes) */
    npl = rd__zf_plan(s, as, r->dateStNow != 0, pl, npl);
    for (int i = 0; i < npl; i++) {
        /* the meshes' main shader serves every program (RD_PROG_PRELIT);
         * the sprites' keeps the particles' program */
        pl[i].key.gs.program = vs == RD_VS_VU_MAIN ? RD_PROG_PRELIT : prog;
        pl[i].key.vs = vs;
        /* the planner's sprite_texa_ps becomes vu_texa_ps */
        pl[i].key.fs = pl[i].key.fs == RD_FS_SPRITE_TEXA ? RD_FS_VU_TEXA : RD_FS_VU;
        if (plane) {
            /* a clip plane (rd_chain.h): the pixels past it are discarded,
             * which the exact blend's storage path must know (rd_dst_read.c
             * passDiscards) */
            pl[i].flags |= ICO_DF_PLANE;
        }
        /* the pixel side at a fractional scale (rd_pixel_plan.c) */
        pl[i].key.fs = (uint8_t)rd__vu_pixel_fs((RdFsId)pl[i].key.fs, s, ds->tc, &pl[i]);
        if (source == RD_GLOW_SOURCE_LIGHT) {
            pl[i].key.fs = RD_FS_VU_SOURCE;
            pl[i].dstWant = 0; /* an add of the shader's own integer: exact as it is */
        }
    }
    /* the exact blend's passes, two passes without dual-source blend (the
       expansion takes two passes a call: depth first's third after them) */
    int m = rd__replay_expand_passes(r, pl, npl < 2 ? npl : 2, dp);
    if (npl == 3) {
        RdDrawPass ex[8];
        const int k = rd__replay_expand_passes(r, &pl[2], 1, ex);
        for (int i = 0; i < k && m < 8; i++) {
            dp[m++] = ex[i];
        }
    }
    return m;
}

/* ------------------------------------------------------------- the key */

static uint32_t floatBits(float f)
{
    uint32_t u;
    memcpy(&u, &f, sizeof(u));
    return u;
}

bool rd__cmdskip_key(const Replay *r, const RdStateBlock *s, const DrawSetup *ds, uint8_t prog,
                     uint8_t vs, bool plane, RdAlphaRange as, RdPlanKey *k)
{
    memset(k, 0, sizeof(*k));
    RdDrawState d = s->ds;
    d.test._pad = 0; /* (no reader) */
    _Static_assert(sizeof(d) == sizeof(k->ds), "RdDrawState is the key's seven words");
    memcpy(k->ds, &d, sizeof(k->ds));
    if (d.texEnabled) {
        k->tex = s->tex;
        const RdTexRec *t = rd__tex_rec(s->tex);
        if (t) {
            if (t->kind == RD_TEXKIND_IMAGE && rd__texel_is_coverage(t->format)) {
                return false; /* font_ps, font_sheet_ps: more of the record read */
            }
            k->texRec =
                1u | (uint32_t)t->kind << 8 | (uint32_t)t->format << 16 | (uint32_t)t->src << 24;
            k->texRec2 = (uint32_t)t->replacement | (uint32_t)t->gsLevels << 8 |
                         (uint32_t)t->gsReduced << 16;
        }
    }
    k->draw = (uint32_t)prog | (uint32_t)vs << 8 | (plane ? 1u << 16 : 0u);
    k->alpha = (uint32_t)as.lo | (uint32_t)as.hi << 8;
    k->colorFmt = (uint32_t)ds->tc->format;
    k->depthFmt = (uint32_t)ds->depthFmt;
    k->sx = floatBits(ds->tc->sx);
    k->sy = floatBits(ds->tc->sy);
    k->flags = (g_rd.profile.alphaPlan ? 1u << 0 : 0u) |
               (g_rd.profile.vuPlanesFrac ? 1u << 1 : 0u) | (g_rd.uber ? 1u << 2 : 0u) |
               (g_rd.uberPremul ? 1u << 3 : 0u) | (g_rd.uberDate ? 1u << 4 : 0u) |
               (g_rd.hasDevice ? 1u << 5 : 0u) | (rd__vu_np_made() ? 1u << 6 : 0u) |
               (g_rd.fsDstAtt[RD_FS_VU_NP].id ? 1u << 7 : 0u) |
               (g_rd.fsDstAtt[RD_FS_VU_TEXA_NP].id ? 1u << 8 : 0u) | (g_rd.noDual ? 1u << 9 : 0u) |
               (g_rd.passMerge ? 1u << 10 : 0u) | (g_rd.dynBlend ? 1u << 11 : 0u) |
               (rd__alpha_merge_on() ? 1u << 12 : 0u) | (r->passOpen ? 1u << 13 : 0u) |
               (r->passReadable ? 1u << 14 : 0u) | (r->passStorage ? 1u << 15 : 0u) |
               (r->dateStNow ? 1u << 16 : 0u) | (r->tileNow ? 1u << 17 : 0u) |
               (rd__zf_key_on() ? 1u << 18 : 0u);
    k->modes = (uint32_t)g_rd.dstMode | (uint32_t)g_rd.passSamples << 8;
    k->preset = (uint32_t)g_rd.settings.preset;
    const RdTargetRec *pc = rd__target_rec(r->passColor);
    if (pc) {
        k->passFmt = 1u | (uint32_t)pc->format << 8;
        k->passUsage = pc->dstUsage;
    }
    return true;
}

/* ------------------------------------------------------------- the memo */

typedef struct PlanSlot {
    RdPlanKey key;
    uint8_t used, np;
    uint8_t onePass, opaque; /* the planner's counts it added */
    uint8_t zf;              /* its alpha split's note (rd_zfirst.h rd__zf_last) */
    RdDrawPass dp[RD_CMDSKIP_PASSES];
} PlanSlot;

static PlanSlot *s_slot; /* RD_CMDSKIP_SLOTS of them, made on first use */
static int s_mode = -1, s_modeSet = -1, s_drop = -2;

/* this replay's counts, and the run's totals */
static uint32_t s_replay;
static bool s_any;
static uint32_t s_asked, s_kept, s_checked, s_differ;
static RdCmdSkipTotals s_tot;

int rd__cmdskip_mode(void)
{
    if (s_modeSet >= 0) {
        return s_modeSet;
    }
    if (s_mode < 0) {
        const char *e = getenv("ICO_RD_CMDSKIP");
        s_mode = e == NULL || strcmp(e, "1") == 0 ? RD_CMDSKIP_ON
                 : strcmp(e, "check") == 0        ? RD_CMDSKIP_CHECK
                                                  : RD_CMDSKIP_OFF;
        if (s_mode != RD_CMDSKIP_ON) {
            rd__log("VU plans: %s (ICO_RD_CMDSKIP=%s)",
                    s_mode == RD_CMDSKIP_CHECK ? "a kept plan planned again and compared"
                                               : "every plan planned, none kept",
                    e);
        }
    }
    return s_mode;
}

void rd__cmdskip_set_mode(int mode)
{
    s_modeSet = mode;
}

static int dropWord(void)
{
    if (s_drop == -2) {
        const char *e = getenv("ICO_RD_CMDSKIP_DROP");
        s_drop = e != NULL && e[0] != '\0' ? atoi(e) : -1;
        if (s_drop >= 0) {
            rd__log("VU plans: key word %d left out of the key (ICO_RD_CMDSKIP_DROP, the tests' "
                    "mutation)",
                    s_drop);
        }
    }
    return s_drop;
}

void rd__cmdskip_set_drop(int word)
{
    s_drop = word < 0 ? -1 : word;
}

void rd__cmdskip_forget(void)
{
    if (s_slot) {
        memset(s_slot, 0, sizeof(PlanSlot) * RD_CMDSKIP_SLOTS);
    }
}

/* the replay's counts into the totals and the 10 s line (the cut rule's
   look-ups since the last hand-over with them) */
static void handOver(void)
{
    uint64_t cutAsks = 0, cutSteps = 0;
    rd__native_lerp_take(&cutAsks, &cutSteps);
    if (!s_any && cutAsks == 0u) {
        return;
    }
    s_tot.replays += s_any ? 1u : 0u;
    s_tot.asked += s_asked;
    s_tot.kept += s_kept;
    s_tot.checked += s_checked;
    s_tot.differ += s_differ;
    s_tot.cutAsks += cutAsks;
    s_tot.cutSteps += cutSteps;
    rd_walk_cost_plans(s_any ? 1u : 0u, s_asked, s_kept, cutAsks, cutSteps);
    s_any = false;
    s_asked = s_kept = s_checked = s_differ = 0;
}

void rd_cmd_skip_totals(RdCmdSkipTotals *out)
{
    handOver();
    *out = s_tot;
}

static uint32_t slotOf(const RdPlanKey *k)
{
    /* every word times its own odd constant, summed (the products
       independent of each other), then mixed; the whole key is compared */
    const uint32_t *w = (const uint32_t *)(const void *)k;
    uint32_t h = 0;
    for (uint32_t i = 0; i < RD_CMDSKIP_KEY_WORDS; i++) {
        h += w[i] * (0x9E3779B1u + 2u * i);
    }
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    return (h >> 16) % RD_CMDSKIP_SLOTS;
}

static bool passSame(const RdDrawPass *a, const RdDrawPass *b)
{
    return memcmp(&a->key, &b->key, sizeof(a->key)) == 0 && a->flags == b->flags &&
           a->modeZ == b->modeZ && a->aref == b->aref && a->fix == b->fix && a->fixGs == b->fixGs &&
           a->dstWant == b->dstWant && a->csOnly == b->csOnly;
}

/* the planner's two counts (RdPerfRecord) as they stand */
static void counts(uint32_t *onePass, uint32_t *opaque)
{
    *onePass = g_rdPerf.alphaOnePass;
    *opaque = g_rdPerf.alphaOpaque;
}

int rd__cmdskip_plan(const Replay *r, const RdStateBlock *s, const DrawSetup *ds, uint8_t prog,
                     uint8_t vs, bool plane, RdAlphaRange as, RdDrawPass dp[8])
{
    if (s_replay != g_rd.replayCounter) {
        handOver();
        s_replay = g_rd.replayCounter;
    }
    s_any = true;
    s_asked++;
    const int mode = rd__cmdskip_mode();
    RdPlanKey k;
    if (mode == RD_CMDSKIP_OFF || !rd__cmdskip_key(r, s, ds, prog, vs, plane, as, &k)) {
        return rd__cmdskip_plan_compute(r, s, ds, prog, vs, plane, as, dp);
    }
    const int drop = dropWord();
    if (drop >= 0 && (uint32_t)drop < RD_CMDSKIP_KEY_WORDS) {
        ((uint32_t *)(void *)&k)[drop] = 0u; /* the tests' mutation */
    }
    if (!s_slot) {
        s_slot = calloc(RD_CMDSKIP_SLOTS, sizeof(PlanSlot));
        if (!s_slot) {
            return rd__cmdskip_plan_compute(r, s, ds, prog, vs, plane, as, dp);
        }
    }
    PlanSlot *e = &s_slot[slotOf(&k)];
    const bool hit = e->used && memcmp(&e->key, &k, sizeof(k)) == 0;
    if (hit && mode != RD_CMDSKIP_CHECK) {
        for (uint32_t i = 0; i < e->np; i++) {
            dp[i] = e->dp[i];
        }
        g_rdPerf.alphaOnePass += e->onePass;
        g_rdPerf.alphaOpaque += e->opaque;
        rd__zf_set_last(e->zf);
        s_kept++;
        return e->np;
    }
    uint32_t one0, opq0, one1, opq1;
    counts(&one0, &opq0);
    const int np = rd__cmdskip_plan_compute(r, s, ds, prog, vs, plane, as, dp);
    counts(&one1, &opq1);
    if (hit) {
        /* check: the kept plan against the one just planned */
        bool same = (int)e->np == np && e->onePass == one1 - one0 && e->opaque == opq1 - opq0;
        for (int i = 0; same && i < np; i++) {
            same = passSame(&e->dp[i], &dp[i]);
        }
        s_checked++;
        if (!same) {
            static bool logged; /* once a run */
            s_differ++;
            if (!logged) {
                logged = true;
                rd__log("VU plans: check: a kept plan differs from the one planned (%u passes "
                        "against %d; key: draw %08x alpha %08x tex %08x flags %08x modes %08x; "
                        "the planned one drawn)",
                        (unsigned)e->np, np, k.draw, k.alpha, k.tex, k.flags, k.modes);
            }
        }
        return np;
    }
    if (np >= 0 && np <= RD_CMDSKIP_PASSES && one1 - one0 <= 255u && opq1 - opq0 <= 255u) {
        e->key = k;
        e->used = 1;
        e->np = (uint8_t)np;
        e->onePass = (uint8_t)(one1 - one0);
        e->opaque = (uint8_t)(opq1 - opq0);
        e->zf = rd__zf_last();
        for (int i = 0; i < np; i++) {
            e->dp[i] = dp[i];
        }
    }
    return np;
}
