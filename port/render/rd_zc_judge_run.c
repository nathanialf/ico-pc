/* rd_zc_judge_run.c: the zero cut's sprite check timed in play, the
 * renderer's side (rd_zc_judge.h).  Every call but rd__zcj_jump on the thread
 * that replays; the 10 s line reads s_state. */
#include <stdio.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_ab.h" /* rd_ab_scene_ms */
#include "rd_zc_judge.h"

static RdZcJudge s_j;
static bool s_made, s_open, s_off;
static bool s_applies;    /* the timing applies (the last replay's word) */
static uint32_t s_ready;  /* replays in a row with work */
static uint32_t s_jumped; /* __atomic: a save state was loaded */
#define ZCJ_UNTIMED 120u  /* pictures in a row without a GPU time: the device gives none */
static uint32_t s_untimed;
static uint64_t s_state; /* __atomic: rd_zcj_state, 0 where the timing does not apply */
static bool s_untimedSaid;

static void zcjMade(void)
{
    if (!s_made) {
        s_made = true;
        rd_zcj_init(&s_j);
    }
}

static void zcjDrain(void)
{
    char l[RD_ZCJ_LINE];
    while (rd_zcj_take_line(&s_j, l, sizeof(l))) {
        rd__log("%s", l);
    }
    __atomic_store_n(&s_state, s_applies ? rd_zcj_state(&s_j) : 0u, __ATOMIC_RELAXED);
}

void rd__zcj_begin(RdPerfRecord *r, int32_t stage, bool scenery, bool judged, bool busy)
{
    zcjMade();
    s_open = true;
    s_off = false;
    s_applies = judged;
    if (__atomic_exchange_n(&s_jumped, 0u, __ATOMIC_ACQ_REL) != 0u) {
        rd_zcj_break(&s_j, "a save state was loaded");
    }
    if (judged) {
        const RdZcjTag tag =
            rd_zcj_begin(&s_j, stage, scenery, rd__now_ms(), r->keep != 0,
                         s_ready >= RD_ZCJ_READY && !busy && s_untimed < ZCJ_UNTIMED);
        r->zcTrial = tag.trial;
        r->zcSeq = tag.seq;
        s_off = tag.off;
        r->zcOff = tag.off;
    } else {
        rd_zcj_break(&s_j, "the timing does not apply now");
    }
    zcjDrain();
}

void rd__zcj_end(void)
{
    if (s_open) {
        s_open = s_off = false;
        s_ready = g_rdPerf.zcSprites == 0u ? 0u : s_ready < RD_ZCJ_READY ? s_ready + 1u : s_ready;
    }
}

void rd__zcj_collect(const RdPerfRecord *r)
{
    const bool tiler = g_rd.hasDevice && rhi_limits()->tiler;
    /* OpenGL: the busy times where the replay has them, else the spans, which
       hold the GPU's waits for this thread */
    const bool busy = r->gpuWaits != 0u && r->gpuBusyValid != 0u;
    double cpuMs = 0.0, listMs = 0.0;
    for (int l = 4; l <= 6; l++) {
        cpuMs += r->walkListMs[l];
        listMs += busy ? r->gpuBusyListMs[l] : r->gpuListMs[l];
    }
    /* a tile-based GPU's stamps inside a pass fall at its end */
    const double gpuMs = !tiler ? listMs
                         : busy ? r->gpuBusySceneMs
                                : rd_ab_scene_ms(r->gpuMs, r->gpuDisplayWaitMs, r->gpuPresentMs);
    s_untimed = r->gpuValid ? 0u : s_untimed < ZCJ_UNTIMED ? s_untimed + 1u : s_untimed;
    if (s_untimed == ZCJ_UNTIMED && r->zcSprites != 0u && s_applies && !s_untimedSaid) {
        s_untimedSaid = true;
        rd__log("zero cut timed in play: the graphics device gives no GPU times (%u pictures in a "
                "row): no trial without them, the sprite check stays %s",
                s_untimed, s_j.off ? "off" : "on");
    }
    const RdZcjIn in = {{r->zcTrial, r->zcSeq, r->zcOff != 0u},
                        r->gpuValid != 0u && r->gpuResetSign == 0u,
                        cpuMs,
                        gpuMs,
                        r->totalMs - r->waitMs - r->acquireMs - r->presentMs,
                        busy ? r->gpuBusyMs : r->gpuMs - r->gpuDisplayWaitMs,
                        (double)r->zcSprites,
                        r->gpuWaits != 0u && !busy};
    rd_zcj_collect(&s_j, &in);
    zcjDrain();
}

bool rd__zcj_busy(void)
{
    return s_j.t.active;
}

bool rd__zcj_off(void)
{
    return s_open && s_off;
}

void rd__zcj_command(uint32_t n)
{
    if (s_open) {
        g_rdPerf.zcSprites += n;
    }
}

void rd__zcj_break(const char *why)
{
    zcjMade();
    rd_zcj_break(&s_j, why);
    zcjDrain();
}

void rd__zcj_jump(void)
{
    __atomic_store_n(&s_jumped, 1u, __ATOMIC_RELEASE);
}

void rd__zcj_renderer(void)
{
    zcjMade();
    s_open = s_off = false;
    s_ready = s_untimed = 0;
    s_untimedSaid = false;
    rd_zcj_forget(&s_j);
    zcjDrain();
}

void rd__zcj_lost(void)
{
    zcjMade();
    rd_zcj_lost(&s_j);
    zcjDrain();
}

size_t rd__zcj_state(char *out, size_t cap)
{
    return rd_zcj_state_text(__atomic_load_n(&s_state, __ATOMIC_RELAXED), out, cap);
}
