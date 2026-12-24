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
static uint32_t s_with, s_without, s_missing;
static uint32_t s_jump;    /* __atomic: a save state was loaded */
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
    __atomic_store_n(&s_inForce, s_j.off ? 1u : 0u, __ATOMIC_RELAXED);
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
        const RdPpTag tag =
            rd_pp_begin(&s_j, stage, now, r->keep != 0, s_ready >= PPJ_READY && !otherBusy);
        r->ppTrial = tag.trial;
        r->ppSeq = tag.seq;
        r->ppStage = tag.stage;
        r->ppEpoch = tag.epoch;
        s_off = tag.off != 0u;
        s_ask = rd_pp_may_time(&s_j);
    } else {
        /* the tests' switch, as the attempts' (rd_ab.h) */
        const uint32_t k = s_alt++ % 4u;
        s_ask = true;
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
    if (counted && !r->keep) {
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
            rd__log("%s", l);
        }
        memset(&s_block, 0, sizeof(s_block));
    }
}

void rd__ppj_renderer(void)
{
    made();
    s_open = s_off = false;
    s_ready = 0;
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
    if (s_missing++ < 8u) {
        char t[256];
        rd__pipe_key_text(&own, t, sizeof(t));
        rd__log("VU pre-pass timed in play: a pipeline without it is not made (%s): no trial while "
                "pictures ask for it",
                t);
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
    const int w = snprintf(out, cap,
                           "VU pre-pass timed in play (%s): %u replays with it, %u without, %u "
                           "pipelines missing",
                           s_j.off ? "off" : "on", s_with, s_without, s_missing);
    return w < 0 ? 0u : (size_t)w < cap ? (size_t)w : cap - 1u;
}
