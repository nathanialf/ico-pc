/* rd_pp_judge_run.c: the VU pre-pass timed in play, the renderer's side
 * (rd_pp_judge_run.h).  Every call but rd__ppj_jump and rd__ppj_wanted on the
 * thread that replays. */
#include "rd_pp_judge_run.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h" /* first: rd_vu_compact.h asks for it */
#include "rd_ab.h"
#include "rd_ab_run.h"      /* rd__ab_in_game */
#include "rd_bench_pipes.h" /* rd__pipeline_cached */
#include "rd_nodiscard.h"   /* rd__pipeline_twin */
#include "rd_pp_judge.h"
#include "rd_start_checks.h"  /* rd__checks_idle */
#include "rd_vu_compact.h"    /* rd__attempt_selftest_name */
#include "rd_vu_skin_check.h" /* rd__vu_prepass_selftest_running */

#define PPJ_BLOCK_MS 10000.0
#define PPJ_READY 8u /* replays in a row with work and nothing missing before a trial */

static RdPpJudge s_j;
static RdPpBlock s_block;
static bool s_made;
static bool s_open;      /* a replay of a timed device is being made */
static bool s_off;       /* it is drawn without the pre-pass */
static bool s_ask;       /* its passes ask whether the other form's pipelines are made */
static uint32_t s_ready; /* replays in a row that could be compared */
static uint32_t s_alt;   /* ICO_RD_AB=alt's count */
static double s_blockMs; /* the 10 s line's last */
static uint32_t s_with, s_without, s_missing;
static uint32_t s_passes[2]; /* the record's render passes, by form (--stats) */
static uint32_t s_jump;      /* __atomic: a save state was loaded */
/* the commands the pre-pass would take, as the draws without it saw them last
   (rd__ppj_cmd_sig): whether every pipeline the pre-pass asks for them is made */
#define PPJ_CMDS 2048u /* a power of two; emptied at three quarters */

typedef struct CmdSeen {
    uint64_t sig;
    bool missing; /* a pipeline its draws asked for was not made */
    bool lacks;   /* one planned for it is not (this picture's look) */
} CmdSeen;

static CmdSeen s_cmd[PPJ_CMDS];

static uint32_t s_cmdN;
static uint64_t s_cmdSig; /* the command being drawn, 0 none */
static uint32_t s_cmdAsked, s_cmdMissing;
#define PPJ_OWN 128u
static RdPipeKeyInt s_own[PPJ_OWN]; /* the pipelines with it that pictures asked for */
static uint32_t s_ownN, s_inPlay,
    s_forced;          /* made between pictures; drawn without it for a new command */
static double s_ownMs; /* the first asked for */
static bool s_readySaid, s_failed;
#define PPJ_UNTIMED 120u /* pictures in a row without a GPU time: the device gives none */
static bool s_timed;     /* the device gives the pictures' GPU times */
static uint32_t s_untimed;
static bool s_untimedSaid;
static bool s_auto;        /* the judge decides (not ICO_RD_AB's fixed forms) */
static uint32_t s_inForce; /* __atomic: play draws without the pre-pass (rd_vu_prepass_on) */
static uint32_t s_way;     /* __atomic: RdPpWay (rd_scene_way) */
static bool s_virtual;     /* this start's device compiles behind a virtual one */

static void made(void)
{
    if (!s_made) {
        s_made = true;
        rd_pp_init(&s_j, true);
    }
}

bool rd__ppj_wanted(void)
{
    const char *env = getenv("ICO_RD_VU_PREPASS");
    return rd_pp_wanted(g_rd.vuPrepass, s_virtual, env != NULL && strcmp(env, "on") == 0);
}

bool rd__ppj_base_with(void)
{
    return g_rd.vuPrepass && !rd__ppj_wanted();
}

int rd_scene_way(void)
{
    return rd__ppj_wanted() ? (int)__atomic_load_n(&s_way, __ATOMIC_RELAXED) : RD_PP_WAY_NONE;
}

bool rd_vu_prepass_on(void)
{
    return g_rd.vuPrepass && __atomic_load_n(&s_inForce, __ATOMIC_RELAXED) == 0u;
}

bool rd_vu_prepass_of(const RdPerfRecord *r)
{
    return g_rd.vuPrepass && !r->ppOff;
}

static void inForce(void)
{
    __atomic_store_n(&s_inForce, rd__ppj_wanted() && s_j.off ? 1u : 0u, __ATOMIC_RELAXED);
    RdPpWay way = rd_pp_way(&s_j);
    if (way == RD_PP_WAY_OFF_UNTIMED && (s_failed || s_untimed >= PPJ_UNTIMED)) {
        way = RD_PP_WAY_OFF_NEVER; /* a pipeline cannot be made, or no GPU times */
    }
    __atomic_store_n(&s_way, (uint32_t)way, __ATOMIC_RELAXED);
}

static void drain(void)
{
    char l[RD_PP_LINE];
    while (rd_pp_take_line(&s_j, l, sizeof(l))) {
        rd__log("%s", l);
    }
    inForce();
}

void rd__ppj_jump(void)
{
    __atomic_store_n(&s_jump, 1u, __ATOMIC_RELEASE);
}

void rd__ppj_begin(RdPerfRecord *r, int32_t stage, bool scenery, int mode, bool otherBusy)
{
    made();
    s_open = s_off = false;
    /* the start-up checks' replays, also those of a display change in play:
       with it, whatever is in force, and none of them judged */
    if (!rd__ppj_wanted() || rd__vu_prepass_selftest_running() ||
        rd__attempt_selftest_name() != NULL || !rd__checks_idle()) {
        return;
    }
    const double now = rd__now_ms();
    if (__atomic_exchange_n(&s_jump, 0u, __ATOMIC_ACQ_REL) != 0u) {
        rd_pp_break(&s_j, "a save state was loaded", now);
    }
    if (mode == RD_AB_AUTO) {
        rd_pp_scenery(&s_j, scenery, now);
        const RdPpTag tag = rd_pp_begin(&s_j, stage, now, r->keep != 0,
                                        !s_failed && s_ready >= PPJ_READY && s_timed && !otherBusy);
        s_auto = true;
        r->ppTrial = tag.trial;
        r->ppSeq = tag.seq;
        r->ppStage = tag.stage;
        r->ppEpoch = tag.epoch;
        s_off = tag.off != 0u;
        s_ask = rd_pp_may_on(&s_j);
    } else {
        /* the tests' switch, as the attempts' (rd_ab.h) */
        const uint32_t k = s_alt++ % 4u;
        s_ask = true;
        s_auto = false;
        s_off = mode == RD_AB_FIXED_OFF || (mode == RD_AB_ALT && (k == 1u || k == 2u));
    }
    r->ppOff = s_off;
    s_open = true;
    drain();
}

void rd__ppj_end(void)
{
    if (!s_open) {
        return;
    }
    s_open = false;
    s_passes[s_off ? 1 : 0] += g_rdPerf.vuPrePasses;
    if (g_rdPerf.ppUsed && !g_rdPerf.ppUnmade) {
        s_ready = s_ready < PPJ_READY ? s_ready + 1u : s_ready;
        if (s_ready == PPJ_READY && s_auto && !s_readySaid && rd__ab_in_game()) {
            s_readySaid = true;
            /* one the pictures ask for no more (the start-up's, before the
               paths were settled) is not waited for */
            uint32_t n = 0;
            for (uint32_t i = 0; i < s_ownN; i++) {
                RdPipeKeyInt norm;
                if (rd__pipeline_cached(&s_own[i], &norm).id != 0u) {
                    s_own[n++] = s_own[i];
                }
            }
            s_ownN = n;
            if (s_ownN != 0u) { /* none asked for: nothing to say */
                rd__log("VU pre-pass timed in play: ready: the %u pipelines with it that the "
                        "pictures ask for are made, %.1f s after the first was asked for",
                        s_ownN, (rd__now_ms() - s_ownMs) / 1000.0);
            }
        }
    } else {
        s_ready = 0; /* nothing of it to draw either: a logo's or a movie's begins no trial */
    }
}

void rd__ppj_collect(const RdPerfRecord *r)
{
    if (!s_made || !rd__ppj_wanted()) {
        return;
    }
    const double gpuMs = rd_ab_scene_ms(r->gpuMs, r->gpuDisplayWaitMs, r->gpuPresentMs);
    /* readbackMs lies before the record's start, not in totalMs */
    const double own = r->totalMs - r->waitMs - r->acquireMs - r->presentMs;
    const double cpuMs = own > 0.0 ? own : 0.0;
    const bool timed = r->gpuValid && gpuMs > 0.0;
    if (timed) {
        s_timed = true;
        s_untimed = 0;
    } else if (r->ppUsed && s_untimed < PPJ_UNTIMED && ++s_untimed == PPJ_UNTIMED) {
        /* the render thread's time alone would not do: the GPU's work of a
           form is not in it, and that is what the forms differ in */
        s_timed = false;
        if (!s_untimedSaid) {
            s_untimedSaid = true;
            rd__log("VU pre-pass timed in play: the graphics device gives no GPU times (%u "
                    "pictures in a row): no trial without them, it stays %s",
                    s_untimed, s_j.off ? "off" : "on");
        }
    }
    const bool counted = r->ppUsed && !r->ppUnmade && timed;
    const RdPpIn in = {{r->ppTrial, r->ppSeq, r->ppStage, r->ppEpoch, r->ppOff},
                       counted,
                       gpuMs,
                       cpuMs,
                       (double)r->vuTris};
    rd_pp_collect(&s_j, &in);
    /* the line has the pre-pass's cost before the second set is made too */
    if ((counted || (r->ppUsed && !r->ppOff && timed)) && !r->keep) {
        rd_pp_block_add(&s_block, r->ppOff != 0, gpuMs, cpuMs, r->gpuPrepassMs, r->vuPreVertices,
                        r->vuTriSlots, r->vuTris);
    }
    const double now = rd__now_ms();
    if (s_blockMs <= 0.0) {
        s_blockMs = now;
    }
    if (now - s_blockMs >= PPJ_BLOCK_MS) {
        s_blockMs = now;
        if (s_block.n[0] + s_block.n[1] != 0u) {
            char l[512];
            (void)rd_pp_block_text(&s_block, &s_j, l, sizeof(l));
            const uint32_t left = rd__ppj_own_left();
            char more[160] = "";
            if (s_forced != 0u || s_inPlay != 0u) {
                snprintf(
                    more, sizeof(more),
                    "; drawn without it for a draw not seen before: %u; pipelines made between "
                    "pictures of play: %u (the run)",
                    s_forced, s_inPlay);
            }
            if (left != 0u && !s_j.t.active) {
                rd__log("%s; now: %u of the %u pipelines with it that pictures asked for still "
                        "to make, while a load holds the picture%s",
                        l, left, s_ownN, more);
            } else {
                rd__log("%s; now: %s%s", l, rd_pp_why_none(&s_j, now, s_ready >= PPJ_READY), more);
            }
        }
        memset(&s_block, 0, sizeof(s_block));
    }
}

void rd__ppj_renderer(void)
{
    made();
    s_open = s_off = false;
    s_ready = 0;
    rd__ppj_set_changed();
    s_ownN = 0;
    s_readySaid = s_failed = s_timed = false;
    s_untimed = 0;
    rd_pp_forget(&s_j, true);
    memset(&s_block, 0, sizeof(s_block));
    inForce();
}

void rd__ppj_decide(const RhiLimits *l)
{
    made();
    s_virtual = l != NULL && l->firstDrawCompiles;
    inForce();
    if (!s_virtual) {
        return; /* the device's own driver: never timed, and not a word of it */
    }
    if (!g_rd.vuPrepass) {
        rd__log("VU pre-pass timed in play: does not run here: the pre-pass is off %s, so there is "
                "no second way to time",
                g_rd.vuPrepassWhy);
    } else if (!rd__ppj_wanted()) {
        rd__log("VU pre-pass timed in play: does not run here: the settings ask for the pre-pass "
                "by name");
    } else {
        rd__log("VU pre-pass timed in play: this is a virtual graphics device, where what the "
                "pre-pass costs is not known before it is timed: the 3D scenes start without it, "
                "and it is kept only where it is timed the quicker (play, cutscenes and the "
                "title's scene; first the pipelines it draws with are made, while loads hold the "
                "picture)%s%s",
                s_j.stopped ? "; no trial: " : "", s_j.stopped ? s_j.stopWhy : "");
    }
}

void rd__ppj_stop(const char *why, bool lost)
{
    made();
    rd_pp_stop(&s_j, why, lost);
    if (rd__ppj_wanted()) {
        drain();
    }
}

bool rd__ppj_busy(void)
{
    return s_j.t.active;
}

bool rd__ppj_off(void)
{
    return s_open && s_off;
}

bool rd__ppj_asks(void)
{
    return s_open && s_auto && s_ask;
}

/* its place in the table (sig 0 there: free) */
static uint32_t cmdAt(uint64_t sig)
{
    uint32_t i = (uint32_t)(sig ^ sig >> 32) & (PPJ_CMDS - 1u);
    while (s_cmd[i].sig != 0u && s_cmd[i].sig != sig) {
        i = (i + 1u) & (PPJ_CMDS - 1u);
    }
    return i;
}

/* a pipeline with the pre-pass that is not made, among those asked for */
static void ownAsk(const RdPipeKeyInt *norm)
{
    if (!rd__ppj_own_has(norm) && s_ownN < PPJ_OWN) {
        s_ownMs = s_ownN == 0u ? rd__now_ms() : s_ownMs;
        s_own[s_ownN++] = *norm;
        s_readySaid = false;
    }
}

static uint64_t fnv(uint64_t h, const void *p, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        h = (h ^ ((const uint8_t *)p)[i]) * 1099511628211ull;
    }
    return h;
}

uint8_t rd__ppj_with_vs(uint8_t progVs)
{
    return progVs == RD_VS_VU_PARTICLE ? RD_VS_VU_PARTICLE_MAIN : RD_VS_VU_MAIN;
}

uint64_t rd__ppj_cmd_sig(const RdDrawState *ds, uint32_t color, uint32_t depth, uint8_t type,
                         uint8_t progVs, const RdPipeKeyInt *keys, uint32_t n)
{
    if (!rd__ppj_asks()) {
        return 0u;
    }
    /* the state but the samplers, FIX by the side of 0x80 it is on, the
       targets and the program; then the pipelines planned from them, the
       mesh's and the texture's alpha and the fade (rd_pp_ahead.c) */
    const uint8_t fix = ds->blendFix == 0u     ? 0u
                        : ds->blendFix < 128u  ? 1u
                        : ds->blendFix == 128u ? 2u
                                               : 3u;

    struct {
        RdTestState test;
        uint32_t color, depth, fbmsk;
        uint8_t b[16];
    } k;

    memset(&k, 0, sizeof(k));
    k.test = ds->test;
    k.color = color;
    k.depth = depth;
    k.fbmsk = ds->fbmsk;
    const uint8_t b[] = {ds->blend,    fix,      ds->abe,   ds->pabe, ds->fba,       ds->zwrite,
                         ds->colclamp, ds->texa, ds->texFn, ds->tcc,  ds->colorMask, ds->texEnabled,
                         type,         progVs};
    memcpy(k.b, b, sizeof(b));
    uint64_t h = fnv(1469598103934665603ull, &k, sizeof(k));
    /* the planned ones are asked for here, not only at its draws: a command
       left out of this picture (a cull, an effect that adds nothing now, a
       batch with no cut triangle) may draw in the next */
    bool lacks = false;
    for (uint32_t i = 0; i < n; i++) {
        RdPipeKeyInt norm;
        const bool have = rd__pipeline_cached(&keys[i], &norm).id != 0u;
        h = fnv(h, &norm, sizeof(norm)); /* as made: what the device sets by itself is out */
        if (!have && !rd__pipeline_gathering()) {
            lacks = true;
            g_rdPerf.ppUnmade = 1;
            s_missing++;
            ownAsk(&norm);
            rd__pipeline_twin_front(&keys[i]);
        }
    }
    h = h != 0u ? h : 1u;
    CmdSeen *e = &s_cmd[cmdAt(h)];
    if (e->sig == h) {
        e->lacks = lacks;
    }
    return h;
}

bool rd__ppj_cmd_known(uint64_t sig)
{
    if (s_off || sig == 0u) {
        return true; /* without it every draw's pipeline is the start-up set's */
    }
    const CmdSeen *e = &s_cmd[cmdAt(sig)];
    return e->sig == sig && !e->missing && !e->lacks;
}

void rd__ppj_cmd_begin(uint64_t sig)
{
    s_cmdSig = sig;
    s_cmdAsked = s_cmdMissing = 0;
}

void rd__ppj_cmd_end(void)
{
    if (s_cmdSig == 0u) {
        return;
    }
    if (s_cmdN >= PPJ_CMDS / 4u * 3u) {
        memset(s_cmd, 0, sizeof(s_cmd));
        s_cmdN = 0;
    }
    const uint32_t i = cmdAt(s_cmdSig);
    s_cmdN += s_cmd[i].sig == 0u;
    s_cmd[i].sig = s_cmdSig;
    /* one that asked for nothing this time keeps what an earlier picture found
       until everything asked for is made (it may stay left out) */
    s_cmd[i].missing =
        s_cmdAsked != 0u ? s_cmdMissing != 0u : s_cmd[i].missing && rd__ppj_own_left() != 0u;
    s_cmdSig = 0;
}

bool rd__ppj_skip(bool velocity, bool known)
{
    if (!s_open) {
        return false;
    }
    if (velocity) {
        g_rdPerf.ppUsed = 0; /* the record is needed: drawn with it, not one to time */
        g_rdPerf.ppOff = 0;
        g_rdPerf.ppUnmade = 1;
        s_off = false;
        return false;
    }
    if (!s_off && !known) {
        s_forced++;
        g_rdPerf.ppUsed = 0; /* it would make a pipeline: drawn without it, not one to time */
        g_rdPerf.ppOff = 1;
        g_rdPerf.ppUnmade = 1;
        s_off = true;
        return true;
    }
    g_rdPerf.ppUsed = 1;
    s_off ? s_without++ : s_with++;
    return s_off;
}

void rd__ppj_unmade(void)
{
    if (s_open) {
        g_rdPerf.ppUnmade = 1;
    }
}

void rd__ppj_pipeline(const RdPipeKeyInt *k, bool recorded, uint8_t progVs, uint8_t prog)
{
    /* asked while a trial is still to come or runs, and on the pictures
       drawn with the record; of a picture without it, for a command the
       pre-pass would take; a look-up, nothing is made here */
    if (!s_open || !s_ask || !(recorded || (s_off && s_cmdSig != 0u))) {
        return;
    }
    RdPipeKeyInt own = *k, norm;
    if (!recorded) {
        own.vs = rd__ppj_with_vs(progVs);
        own.gs.program = own.vs == RD_VS_VU_MAIN ? RD_PROG_PRELIT : prog;
    }
    s_cmdAsked++;
    if (rd__pipeline_cached(&own, &norm).id != 0u) {
        return;
    }
    g_rdPerf.ppUnmade = 1;
    s_missing++;
    s_cmdMissing++;
    if (!s_auto || rd__pipeline_gathering()) {
        return;
    }
    ownAsk(&norm);
    if (!recorded) {
        rd__pipeline_twin_front(&own); /* made at the next load, before the others */
        return;
    }
    /* a draw of a picture with it whose command asked for another key
       before: made now, by this draw */
    if (s_inPlay++ < 8u) {
        char t[256];
        rd__pipe_key_text(&own, t, sizeof(t));
        rd__log("VU pre-pass timed in play: a pipeline with it made between two pictures of "
                "play: its draw asked for another one until now (%s)",
                t);
    }
}

uint32_t rd__ppj_own_left(void)
{
    uint32_t left = 0;
    for (uint32_t i = 0; i < s_ownN; i++) {
        RdPipeKeyInt norm;
        left += rd__pipeline_cached(&s_own[i], &norm).id == 0u;
    }
    return left;
}

void rd__ppj_set_changed(void)
{
    /* other keys, perhaps: what the commands ask for is learnt again */
    memset(s_cmd, 0, sizeof(s_cmd));
    s_cmdN = 0;
    s_ready = 0;
}

bool rd__ppj_own_has(const RdPipeKeyInt *k)
{
    for (uint32_t i = 0; i < s_ownN; i++) {
        if (rd__pipe_key_equal(&s_own[i], k)) {
            return true;
        }
    }
    return false;
}

void rd__ppj_own_fault(const char *what)
{
    if (!s_failed) {
        s_failed = true;
        rd__log("VU pre-pass timed in play: no trial any more on this start, it stays %s: %s",
                s_j.off ? "off" : "on", what);
    }
}

size_t rd__ppj_stats_text(char *out, size_t cap)
{
    if (cap == 0) {
        return 0;
    }
    out[0] = '\0';
    if (!rd__ppj_wanted()) {
        return 0;
    }
    const int w =
        snprintf(out, cap,
                 "VU pre-pass timed in play (%s): %u replays with it, %u without, %u "
                 "pipelines missing; passes recorded: %u with it, %u without",
                 s_j.off ? "off" : "on", s_with, s_without, s_missing, s_passes[0], s_passes[1]);
    return w < 0 ? 0u : (size_t)w < cap ? (size_t)w : cap - 1u;
}
