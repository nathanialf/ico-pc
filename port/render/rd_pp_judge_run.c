/* rd_pp_judge_run.c: the VU pre-pass timed in play, the renderer's side
 * (rd_pp_judge_run.h).  Every call but rd__ppj_jump and rd__ppj_wanted on the
 * thread that replays. */
#include "rd_pp_judge_run.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h" /* first: rd_vu_compact.h asks for it */
#include "rd_ab.h"
#include "rd_bench_pipes.h" /* rd__pipeline_cached */
#include "rd_nodiscard.h"   /* rd__pipeline_twin */
#include "rd_pp_judge.h"
#include "rd_vu_compact.h"    /* rd__attempt_selftest_name */
#include "rd_vu_skin_check.h" /* rd__vu_prepass_selftest_running */

#define PPJ_BLOCK_MS 10000.0
#define PPJ_READY 8u /* replays in a row with work and nothing missing before a trial */

static RdPpJudge s_j;
static RdPpBlock s_block;
static bool s_made, s_inexact;
static bool s_open;      /* a replay of a timed device is being made */
static bool s_off;       /* it is drawn without the pre-pass */
static bool s_ask;       /* its passes ask whether the other form's pipelines are made */
static uint32_t s_ready; /* replays in a row that could be compared */
static uint32_t s_alt;   /* ICO_RD_AB=alt's count */
static double s_blockMs; /* the 10 s line's last */
static uint32_t s_with, s_without, s_missing, s_said;
static uint32_t s_passes[2]; /* the record's render passes, by form (--stats) */
static uint32_t s_jump;      /* __atomic: a save state was loaded */
#define PPJ_SECOND 256u
static RdPipeKeyInt s_second[PPJ_SECOND]; /* the second set (rd__vu_second_keys) */
static double s_secondMs;                 /* when it was first listed */
static uint32_t s_secondN, s_secondAt;    /* its size; the first not looked at */
static bool s_secondStale = true, s_secondMade, s_secondFailed;
static bool s_auto;        /* the judge decides (not ICO_RD_AB's fixed forms) */
static uint32_t s_inForce; /* __atomic: play draws without the pre-pass (rd_vu_prepass_on) */

static void made(void)
{
    if (!s_made) {
        s_made = true;
        rd_pp_init(&s_j);
    }
}

bool rd__ppj_wanted(void)
{
    const char *env = getenv("ICO_RD_VU_PREPASS");
    const RhiLimits *l = g_rd.hasDevice ? rhi_limits() : NULL;
    return rd_pp_wanted(g_rd.vuPrepass, l != NULL && l->firstDrawCompiles,
                        env != NULL && strcmp(env, "on") == 0, !s_inexact);
}

void rd__ppj_inexact(bool inexact)
{
    s_inexact = inexact;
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
    __atomic_store_n(&s_inForce, s_j.off && s_secondMade ? 1u : 0u, __ATOMIC_RELAXED);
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
    /* the start-up tests compare the two forms themselves */
    if (!rd__ppj_wanted() || rd__vu_prepass_selftest_running() ||
        rd__attempt_selftest_name() != NULL) {
        return;
    }
    const double now = rd__now_ms();
    if (__atomic_exchange_n(&s_jump, 0u, __ATOMIC_ACQ_REL) != 0u) {
        rd_pp_break(&s_j, "a save state was loaded", now);
    }
    if (mode == RD_AB_AUTO) {
        rd_pp_scenery(&s_j, scenery, now);
        const RdPpTag tag = rd_pp_begin(&s_j, stage, now, r->keep != 0,
                                        s_secondMade && s_ready >= PPJ_READY && !otherBusy);
        s_auto = true;
        r->ppTrial = tag.trial;
        r->ppSeq = tag.seq;
        r->ppStage = tag.stage;
        r->ppEpoch = tag.epoch;
        s_off = tag.off != 0u && s_secondMade; /* a renderer made again: the set first */
        s_ask = rd_pp_may_time(&s_j);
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
    } else if (g_rdPerf.ppUnmade) {
        s_ready = 0;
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
    const bool counted = r->ppUsed && !r->ppUnmade && r->gpuValid && gpuMs > 0.0;
    const RdPpIn in = {{r->ppTrial, r->ppSeq, r->ppStage, r->ppEpoch, r->ppOff},
                       counted,
                       gpuMs,
                       cpuMs,
                       (double)r->vuTris};
    rd_pp_collect(&s_j, &in);
    /* the line has the pre-pass's cost before the second set is made too */
    if ((counted || (r->ppUsed && !r->ppOff && r->gpuValid && gpuMs > 0.0)) && !r->keep) {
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
            char w[96] = "";
            if (!s_secondMade) {
                snprintf(w, sizeof(w),
                         "; not timed yet: the pipelines without it are made while a load holds "
                         "the picture");
            }
            rd__log("%s%s", l, s_secondFailed ? "" : w);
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
    rd_pp_forget(&s_j);
    memset(&s_block, 0, sizeof(s_block));
    inForce();
}

void rd__ppj_lost(void)
{
    made();
    rd_pp_stop(&s_j);
    drain();
}

bool rd__ppj_busy(void)
{
    return s_j.t.active;
}

bool rd__ppj_off(void)
{
    return s_open && s_off;
}

bool rd__ppj_skip(bool velocity)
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
       drawn without the record; a look-up, nothing is made here */
    if (!s_open || !(recorded || s_off) || !s_ask) {
        return;
    }
    RdPipeKeyInt own = *k, norm;
    if (recorded) {
        own.vs = progVs;
        own.gs.program = prog;
    }
    if (rd__pipeline_cached(&own, &norm).id != 0u) {
        return;
    }
    g_rdPerf.ppUnmade = 1;
    s_missing++;
    if (s_auto && !rd__pipeline_gathering()) {
        (void)rd__pipeline_twin(&own); /* asked for: made at the next load, before the rest */
    }
    if (s_secondMade && s_said++ < 8u) {
        char t[256];
        rd__pipe_key_text(&own, t, sizeof(t));
        rd__log("VU pre-pass timed in play: a pipeline without it is in neither set (%s): made at "
                "the next load, no trial while pictures ask for it",
                t);
    }
}

void rd__ppj_set_changed(void)
{
    s_secondStale = true;
}

bool rd__ppj_second_has(const RdPipeKeyInt *k)
{
    for (uint32_t i = 0; i < s_secondN; i++) {
        if (rd__pipe_key_equal(&s_second[i], k)) {
            return true;
        }
    }
    return false;
}

void rd__ppj_second_fault(const char *what)
{
    if (!s_secondFailed) {
        s_secondFailed = true;
        rd__log("VU pre-pass timed in play: never on this start, the pre-pass stays on: %s", what);
    }
}

bool rd__ppj_second_next(bool mayMake, RdPipeKeyInt *out)
{
    if (s_secondFailed || !rd__ppj_wanted()) {
        s_secondMade = false;
        return false;
    }
    if (!s_auto || (!rd_pp_may_time(&s_j) && !s_j.off)) {
        return false; /* nothing will be timed: none is needed */
    }
    if (s_secondStale) {
        const uint32_t was = s_secondN;
        const uint32_t n = rd__vu_second_keys(s_second, PPJ_SECOND);
        s_secondStale = false;
        s_secondN = n < PPJ_SECOND ? n : PPJ_SECOND;
        s_secondAt = 0;
        s_secondMade = false;
        s_secondMs = s_secondMs > 0.0 ? s_secondMs : rd__now_ms();
        if (was != s_secondN) {
            rd__log("VU pre-pass timed in play: %u pipelines without it to make while a load "
                    "holds the picture (none at the start-up screen); until they are ready the "
                    "pre-pass stays on and nothing is timed",
                    s_secondN);
        }
    }
    if (s_secondMade || s_secondN == 0u) {
        return false;
    }
    for (; s_secondAt < s_secondN; s_secondAt++) {
        RdPipeKeyInt norm;
        if (rd__pipeline_cached(&s_second[s_secondAt], &norm).id == 0u) {
            *out = s_second[s_secondAt];
            return mayMake;
        }
    }
    s_secondMade = true;
    rd__log(
        "VU pre-pass timed in play: the second set is ready: the %u pipelines without it are "
        "made, %.1f s after the first picture; it is timed from the next scene of play or cutscene that "
        "has work for it",
        s_secondN, (rd__now_ms() - s_secondMs) / 1000.0);
    return false;
}

bool rd__ppj_second_ready(void)
{
    return s_secondMade;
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
