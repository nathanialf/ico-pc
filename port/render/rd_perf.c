/* rd_perf.c: the per-replay performance records (rd.h RdPerfRecord).
 *
 * A record is filled while a replay runs (rd_replay.c adds its CPU phases
 * and counts to g_rdPerf), closed by rd__perf_end with the RHI's counters
 * since the previous record, and then waits in a slot per frame in flight
 * for its GPU timestamps: rhi_wait_frame of the replay RHI_FRAMES_IN_FLIGHT
 * later recycles the slot the record's commands used, and rhi_read_timestamps
 * then reads them without waiting (rd__perf_collect_gpu).  Finished records
 * queue for rd_perf_pop (the window's per-frame CSV and its 10 s line, the
 * replay tool, rd_perf_test).
 *
 * The timestamps a replay writes, in the order it wrote them, and for each
 * the picture effect (rd__perf_post) whose work it ends, travel with the
 * record; the collection walks them in that order, so a list's time is the
 * sum of its stretches and each stretch also counts for its effect.
 *
 * The lists' timestamps also mark the walk: RD_PERF_TS_LISTS its start,
 * the last list's its end, so rd__replay_list says which list a draw is
 * recorded in, each list's CPU time (RdPerfRecord.walkListMs), and a walk
 * over WALK_SLOW_MS gets the line of what took its time (walkBreakdown).
 *
 * The pieces (rd__perf_pass, "the passes" below) time a replay's GPU work
 * pass by pass. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ico_thread.h"
#include "rd_ab.h" /* rd_ab_scene_ms */
#include "rd_ab_run.h"
#include "rd_change_line.h"
#include "rd_even.h"
#include "rd_glass.h"
#include "rd_pace_gpu.h"
#include "rd_pace_even.h"
#include "rd_pace_rules.h"
#include "rd_internal.h"
#include "rd_cpu_phase.h" /* a release candidate's split of the begin */
#include "rd_hold.h"
#include "rd_passring.h"
#include "rd_perf_clock.h"
#include "rd_health.h"
#include "rd_perf_gap.h"
#include "rd_perf_hooks.h"
#include "rd_list_draws.h"
#include "rd_perf_rare.h"
#include "rd_check_diag.h" /* a bound pipeline's origin words (the new pipelines' line) */
#include "rd_plain_camera.h"
#include "rd_shadow_box.h"
#include "rd_shadow_count.h" /* the count's trial (rd__shadow_count_trial) */
#include "rd_shadow_tile.h"
#include "rd_no_volume.h"
#include "rd_shot_late.h"
#include "rd_live_pic.h"
#include "rd_stencil_selftest.h"
#include "rd_occ_pay.h"  /* the occlusion test kept where it pays (issue 230) */
#include "rd_drawjoin.h" /* the draw joins' sums and clause */
#include "rd_gpuclock.h" /* the rc bench's calibration taken out of the picture's time */
#include "rd_vis.h"
#include "rd_drv_share.h" /* the driver's recording time on the render thread */
#include "rd_vu_skin_check.h"
#include "rd_vu_record.h"     /* rd__vu_record_compute: the pre-pass by compute */
#include "rd_present_scene.h" /* rd__present_scene_pass_note: a DISPLAY pass the skip left */

RdPerfRecord g_rdPerf;

#define RD_PERF_QUEUE 64

static RdPerfRecord s_queue[RD_PERF_QUEUE];

static uint32_t s_head, s_count;

/* the records waiting for their timestamps, by rhi_frame_slot */
static RdPerfRecord s_pending[RHI_FRAMES_IN_FLIGHT];

static bool s_pendingValid[RHI_FRAMES_IN_FLIGHT];
/* g_rd.replayCounter at the pending record's end: the skin check's replay
   number for the same replay (rd__vu_skin_reset_seen), which also counts
   the renderer's own frames (the start-up self-tests) the records do not */
static uint32_t s_pendingCounter[RHI_FRAMES_IN_FLIGHT];

static RhiStats s_last;

static bool s_haveLast;

static double s_interpMs, s_readbackMs, s_t0;

static uint32_t s_replay;

static uint32_t s_pipelineCreates;

/* the walk (RD_PERF_TS_LISTS to the last list's stamp): inside it, and at
   its start the pipelines' time and count and the RHI's counters
   (walkBreakdown) */
static bool s_inLists;
/* the walk's start (RD_PERF_TS_PREPASS) and end (rd__perf_walk_end): the
   pipelines made at first use (their time and count) and the RHI's stats */
static double s_walkPipeMs, s_walkEndPipeMs;
static uint32_t s_walkPipes, s_walkEndPipes;
static RhiStats s_walkStats, s_walkEndStats;
/* g_rd.above1xDraws at the replay's start (RdPerfRecord.a1xDraws) */
static uint32_t s_a1xDraws;

/* the list and effect timestamps of one replay (indices below
   RD_PERF_TS_PASS0): their indices in the order written, and for each index
   the effect (RD_PERF_POST_*, -1 none) of the stretch it ends */
typedef struct PerfStamps {
    uint8_t order[RD_PERF_TS_PASS0];
    int8_t post[RD_PERF_TS_PASS0];
    uint32_t count;
    uint32_t written; /* bit i: index i written */
    bool stage;       /* RD_PERF_TS_PREPASS_STAGE written (outside the order) */
    bool issue;       /* every stamp asked for its issue time (issueTimes) */
} PerfStamps;

/* the last record whose stamps asked for their issue times had a busy clock */
static bool s_busyClock;

_Static_assert(RD_PERF_TS_COUNT < RD_PERF_TS_PASS0 && RD_PERF_TS_PASS0 <= 32u,
               "the list and effect stamps fit PerfStamps.written");
_Static_assert(RD_PERF_TS_PASS0 + 2u <= RHI_MAX_TIMESTAMPS, "room for a piece and its end");
_Static_assert(RD_PERF_TS_PASS0 + RD_PERF_PASS_MAX < RD_PERF_TS_PREPASS_STAGE,
               "the pieces' last end below the pre-pass's compute-stage stamp");

/* the walk's list timing: the CPU clock at the lists' start or the last
   list's end */
static double s_listMs0;

static PerfStamps s_stamps; /* the replay being recorded */

static PerfStamps s_pendingStamps[RHI_FRAMES_IN_FLIGHT];

/* every timestamp index of the replay being recorded (the list and effect
   stamps and the pieces'), in the order recorded, and the same of the
   records waiting for their slot: the slot's clock names the stamps by it
   (rd_perf_clock.h) */
static uint8_t s_ord[RHI_MAX_TIMESTAMPS];
static uint32_t s_ordN;
static uint8_t s_pendingOrd[RHI_FRAMES_IN_FLIGHT][RHI_MAX_TIMESTAMPS];
static uint32_t s_pendingOrdN[RHI_FRAMES_IN_FLIGHT];

static void ordAdd(uint32_t index)
{
    if (s_ordN < RHI_MAX_TIMESTAMPS && index < RHI_MAX_TIMESTAMPS) {
        s_ord[s_ordN++] = (uint8_t)index;
    }
}

static int s_post = -1;    /* the effect the work being recorded belongs to */
static uint32_t s_nextTs;  /* the next free index above RD_PERF_TS_COUNT */
static bool s_postPartial; /* an effect change found no free index */

/* rd_perf_post_name: rd_perf_more.c (the breaks' effects name them too) */

static const char *const s_passKindNames[RD_PERF_PASS_KIND_COUNT] = {
    "uploads",        "VU pre-pass", "render pass",  "copy",          "snapshot", "DATE snapshot",
    "fog depth read", "exact blend", "MSAA resolve", "stencil clear", "present",  "display wait",
};

const char *rd_perf_pass_kind_name(int kind)
{
    return kind >= 0 && kind < RD_PERF_PASS_KIND_COUNT ? s_passKindNames[kind] : "none";
}

double rd_perf_pace_gpu_ms(const RdPerfRecord *r)
{
    if (!r->gpuValid) {
        return 0.0;
    }
    const double ms = r->gpuMs - r->gpuDisplayWaitMs; /* rd.h: the wait is not GPU work */
    return ms > 0.0 ? ms : 0.0;
}

const char *rd_perf_pass_kind_display(int kind, bool tiler)
{
    /* on a tile-based GPU the stamp that ends the uploads lands at an
       arbitrary point inside a fixed amount of work (the figures before
       list 0 and list 0's trade at a constant sum, issue 179), so the stretch
       is named for where it ends */
    if (tiler && kind == RD_PERF_PASS_UPLOAD) {
        return "before list 0";
    }
    return rd_perf_pass_kind_name(kind);
}

static bool tiler_names(void)
{
    return g_rd.hasDevice && rhi_limits()->tiler;
}

int rd_perf_pass_label(const RdPerfPass *p, char *buf, size_t n)
{
    if (p->kind == RD_PERF_PASS_RENDER) {
        if (p->post >= 0 && p->post < RD_PERF_POST_COUNT) {
            return snprintf(buf, n, "%s", rd_perf_post_name(p->post));
        }
        if (p->target == RD_PERF_TARGET_SHADOW_COUNT) {
            return snprintf(buf, n, "shadow"); /* "shadow count 848x448" */
        }
        return snprintf(buf, n, "list %d", (int)p->list);
    }
    return snprintf(buf, n, "%s", rd_perf_pass_kind_display(p->kind, tiler_names()));
}

int rd__perf_post_of_kind(uint32_t kind)
{
    switch (kind) {
    case RD_POST_REDUCTION:
        return RD_PERF_POST_REDUCTION;
    case RD_POST_FOG:
        return RD_PERF_POST_FOG;
    case RD_POST_MOTION_BLUR:
        return RD_PERF_POST_MOTION_BLUR;
    case RD_POST_AURA:
        return RD_PERF_POST_AURA;
    case RD_POST_FLARE:
    case RD_POST_BLOOM:
    case RD_POST_EYE_BLUR:
        return RD_PERF_POST_GLOW;
    case RD_POST_DOF:
        return RD_PERF_POST_DOF;
    default:
        return -1;
    }
}

/* the queues' lock: the render thread closes the records, the game thread
 * takes them (rd_perf_pop, rd_perf_passes_of; rd_thread.h).  Made before
 * the render thread starts (rd__perf_lock_init) */
static IcoMutex *s_qLock;

void rd__perf_lock_init(void)
{
    if (!s_qLock) {
        s_qLock = ico_mutex_create();
    }
}

static void qLock(void)
{
    if (s_qLock) {
        ico_mutex_lock(s_qLock);
    }
}

static void qUnlock(void)
{
    if (s_qLock) {
        ico_mutex_unlock(s_qLock);
    }
}

static void push(const RdPerfRecord *r)
{
    qLock();
    if (s_count == RD_PERF_QUEUE) {
        s_head = (s_head + 1) % RD_PERF_QUEUE; /* the oldest is dropped */
        s_count--;
    }
    s_queue[(s_head + s_count) % RD_PERF_QUEUE] = *r;
    s_count++;
    qUnlock();
}

/* Direct3D 11's submit writes of the records popped since the last
 * rd_perf_backend_text, and their count; the re-shown presents and the
 * rendered ones that pasted the held glow among them; the draw merge's
 * draws (RdPerfRecord vuMergeIn, vuMergeGpu, vuMergeAlone) and why draws
 * stayed apart (vuMergeBlocked); the fused scissor pairs (vuFusePairs,
 * vuFuseSame, vuFuseKept) */
static uint64_t s_backendBytes;
static uint32_t s_backendReplays, s_reshownReplays, s_glowHeldReplays;
static void rd__perf_backend_span(double startMs);
static double rd__perf_backend_rate(uint64_t bytes, uint32_t replays);
static uint64_t s_mergeIn, s_mergeGpu, s_mergeAlone, s_mergeBlocked[5];
static uint64_t s_fusePairs, s_fuseSame, s_fuseKept[RD_VU_FUSE_WHY_COUNT];
/* the visibility test (rd_vis.c; RdPerfRecord cull*) */
static RdPerfCullSum s_cull;
/* the VU draws without side bands for want of facing data, by why
 * (RdPerfRecord.vuBesideNoFacing, RD_VU_NOFACE_*) */
static uint64_t s_besideNoFacing[RD_VU_NOFACE_COUNT];
/* the VU draws with side bands and card verdicts (RdPerfRecord.vuBesideCards) */
static uint64_t s_besideCards;
/* the VU draws under the camera rule (RdPerfRecord.vuCameraDraws) */
static uint64_t s_cameraDraws;
/* on the device's plain set (RdPerfRecord.vuPlainCamera, vuPlainKept) */
static uint64_t s_plainCamera, s_plainKept;
/* the store plan's (RdPerfRecord storePasses, storeDepthDropped,
 * storeColorDropped) and the replays it planned */
static uint64_t s_storePasses, s_storeDepth, s_storeColor;
/* the passes cut (rd_pass_cut.c; RdPerfRecord clearsCarried, clearsSkipped,
 * storeLastDropped) */
static uint64_t s_cutCarried, s_cutSkipped, s_cutLast, s_cutLastWhy[RD_LAST_WHY_COUNT];
static uint32_t s_storePlanned;
/* the shadow volumes in the scene's pass (rd_shadow_merge.c; RdPerfRecord
 * shadowMerged, shadowMergeArmed, shadowClearSkipped) and the shadow resets
 * replayed */
static uint64_t s_smMerged, s_smArmed, s_smResets, s_smClears;
/* the store plan's keep as the last planned record had it (RdPerfRecord
 * storeKept, storeKeptTarget, storeKeptFrame) */
static uint8_t s_storeKept, s_storeKeptTarget;
static uint32_t s_storeKeptFrame;
/* the planned replays that dropped no depth store with a depth bound, by
 * why (RdPerfRecord.storeWhy, RD_STORE_WHY_*) */
static uint32_t s_storeWhy[RD_STORE_WHY_COUNT];
/* the pipeline cache by family as the last record popped had it
 * (RdPerfRecord.pipeFamily, uber) */
static uint16_t s_pipeFamily[RD_PERF_PIPE_FAMILIES];
static uint8_t s_pipeUber;
/* the barriers that held fragment work (RhiStats.holdSites: Vulkan's
 * vk_cmd.c vkr_hold_note) by kind and site, summed over the replays since
 * the last summary; written at each replay's end (rd__perf_end, the render
 * thread), read and cleared by rd_perf_backend_text, both under qLock */
static uint64_t s_holdAcc[2][RHI_HOLD_SITES];
static uint32_t s_holdReplays;

bool rd_perf_pop(RdPerfRecord *out)
{
    qLock();
    if (s_count == 0) {
        qUnlock();
        return false;
    }
    s_backendBytes += s_queue[s_head].backendWriteBytes;
    s_backendReplays++;
    rd__perf_backend_span(s_queue[s_head].startMs);
    s_reshownReplays += s_queue[s_head].reshown;
    s_glowHeldReplays += s_queue[s_head].glowHeld && !s_queue[s_head].reshown;
    s_mergeIn += s_queue[s_head].vuMergeIn;
    s_mergeGpu += s_queue[s_head].vuMergeGpu;
    s_mergeAlone += s_queue[s_head].vuMergeAlone;
    for (int k = 0; k < 5; k++) {
        s_mergeBlocked[k] += s_queue[s_head].vuMergeBlocked[k];
    }
    s_fusePairs += s_queue[s_head].vuFusePairs;
    rd_perf_cull_add(&s_cull, &s_queue[s_head]);
    rd__occ_pay_add(&s_queue[s_head]); /* the occlusion test's window (rd_occ_pay.h) */
    rd__dj_add(&s_queue[s_head]);      /* the draw joins' sums (rd_drawjoin.h) */
    for (int k = 0; k < RD_VU_NOFACE_COUNT; k++) {
        s_besideNoFacing[k] += s_queue[s_head].vuBesideNoFacing[k];
    }
    s_besideCards += s_queue[s_head].vuBesideCards;
    s_cameraDraws += s_queue[s_head].vuCameraDraws;
    s_plainCamera += s_queue[s_head].vuPlainCamera;
    s_plainKept += s_queue[s_head].vuPlainKept;
    s_fuseSame += s_queue[s_head].vuFuseSame;
    for (int k = 0; k < RD_VU_FUSE_WHY_COUNT; k++) {
        s_fuseKept[k] += s_queue[s_head].vuFuseKept[k];
    }
    s_cutCarried += s_queue[s_head].clearsCarried;
    s_cutSkipped += s_queue[s_head].clearsSkipped;
    s_cutLast += s_queue[s_head].storeLastDropped;
    s_smMerged += s_queue[s_head].shadowMerged;
    s_smArmed += s_queue[s_head].shadowMergeArmed;
    s_smResets += s_queue[s_head].shadowOne + s_queue[s_head].shadowSeven;
    s_smClears += s_queue[s_head].shadowClearSkipped;
    for (int k = 0; k < RD_LAST_WHY_COUNT; k++) {
        s_cutLastWhy[k] += s_queue[s_head].lastStoreWhy[k];
    }
    s_storePasses += s_queue[s_head].storePasses;
    s_storeDepth += s_queue[s_head].storeDepthDropped;
    s_storeColor += s_queue[s_head].storeColorDropped;
    rd__date_cut_pop(&s_queue[s_head]);    /* DATE's passes and snapshots (rd_date_cut.c) */
    rd__stencil_cut_pop(&s_queue[s_head]); /* the stencil outside the window */
    rd__shadow_box_pop(&s_queue[s_head]);  /* the shadows over the volumes' box */
    rd__shadow_tile_pop(&s_queue[s_head]); /* the shadow composites over the tile mask */
    rd__no_volume_pop(&s_queue[s_head]);   /* a shadow window with no volume */
    s_storePlanned += s_queue[s_head].storePlanMode != 0;
    if (s_queue[s_head].storeWhy < RD_STORE_WHY_COUNT) {
        s_storeWhy[s_queue[s_head].storeWhy]++;
    }
    if (s_queue[s_head].storePlanMode != 0) {
        s_storeKept = s_queue[s_head].storeKept;
        s_storeKeptTarget = s_queue[s_head].storeKeptTarget;
        s_storeKeptFrame = s_queue[s_head].storeKeptFrame;
    }
    memcpy(s_pipeFamily, s_queue[s_head].pipeFamily, sizeof(s_pipeFamily));
    s_pipeUber = s_queue[s_head].uber;
    if (out) {
        *out = s_queue[s_head];
    }
    s_head = (s_head + 1) % RD_PERF_QUEUE;
    s_count--;
    qUnlock();
    return true;
}

bool rd__perf_gpu_ms_of(uint32_t replay, double *ms)
{
    bool found = false;
    qLock();
    for (uint32_t k = 0; k < s_count; k++) {
        const RdPerfRecord *r = &s_queue[(s_head + k) % RD_PERF_QUEUE];
        if (r->replay == replay) {
            if (r->gpuValid) {
                *ms = r->gpuMs;
                found = true;
            }
            break;
        }
    }
    qUnlock();
    return found;
}

static const char *const kAreaWhy[RD_AREA_WHY_COUNT] = {
    "no scan of its commands",
    "a clear as its load",
    "MSAA",
    "a storage pass",
    "begun where no area starts",
    "a 3D draw",
    "the fog",
    "a shadow command",
    "a post sprite",
    "a flat draw under DATE or the wrap",
    "nothing drawn",
    "its draws cover the picture",
};

static const char *const kLastWhy[RD_LAST_WHY_COUNT] = {
    "no scan",
    "MSAA, the exact blend, GS state as shader data, the pass split or a pass window",
    "begun outside a draw on its colour and depth",
    "the depth cleared, not loaded",
    "a shadow window open",
    "a command the store plan does not know",
    "a DATE draw",
    "a draw reading its own target, a depth or a target not ready",
    "COLCLAMP 0's wrap",
    "a post sprite",
    "the fog with a probe, an edge read or not on the local read",
    "a draw on another target",
    "a clear, a copy or another action",
};

void rd_perf_why_text(char *buf, size_t size, int which, const uint64_t *counts, double replays)
{
    if (!buf || size == 0) {
        return;
    }
    buf[0] = '\0';
    const int count = which ? RD_LAST_WHY_COUNT : RD_AREA_WHY_COUNT;
    const char *const *words = which ? kLastWhy : kAreaWhy;
    uint64_t all = 0;
    for (int k = 0; k < count; k++) {
        all += counts[k];
    }
    if (!all || !(replays > 0.0)) {
        return;
    }
    const bool one = replays == 1.0; /* the tool's: whole numbers */
    size_t at = 0;
    int n = one ? snprintf(buf, size, "%llu %s (", (unsigned long long)all,
                           which ? "last stores kept" : "passes kept whole")
                : snprintf(buf, size, "%.1f %s a replay (", (double)all / replays,
                           which ? "last stores kept" : "passes kept whole");
    at = n > 0 && (size_t)n < size ? (size_t)n : size - 1;
    bool first = true;
    for (int k = 0; k < count && at < size - 1; k++) {
        if (!counts[k]) {
            continue;
        }
        n = one ? snprintf(buf + at, size - at, "%s%llu %s", first ? "" : ", ",
                           (unsigned long long)counts[k], words[k])
                : snprintf(buf + at, size - at, "%s%.1f %s", first ? "" : ", ",
                           (double)counts[k] / replays, words[k]);
        at += n > 0 && (size_t)n < size - at ? (size_t)n : size - 1 - at;
        first = false;
    }
    if (at < size - 1) {
        snprintf(buf + at, size - at, ")");
    }
}

void rd_perf_cull_add(RdPerfCullSum *s, const RdPerfRecord *r)
{
    s->draws += r->cullDraws;
    s->skipped += r->cullSkipped;
    s->frustum += r->cullFrustum;
    s->occluded += r->cullOccluded;
    s->ms += r->cullMs;
    s->hizMs += r->cullHizMs;
    s->settleMs += r->cullHizSettleMs;
    s->collectMs += r->cullHizCollectMs;
    s->alphaMs += r->cullHizAlphaMs;
    s->vertMs += r->cullHizVertMs;
    s->rasterMs += r->cullHizRasterMs;
    s->testMs += r->cullHizTestMs;
    s->verts += r->cullHizVerts;
    s->trisRead += r->cullHizTrisRead;
    s->trisKept += r->cullHizTrisKept;
    s->cells += r->cullHizCells;
    s->tested += r->cullHizTested;
    s->overBudget += r->cullHizOverBudget;
    s->cacheHits += r->cullHizCacheHits;
    s->cacheDraws += r->cullHizCacheDraws;
    for (int k = 0; k < RD_PERF_HIZ_OCC; k++) {
        s->occ[k] += r->cullHizOcc[k];
    }
}

void rd_perf_cull_text(char *buf, size_t size, const RdPerfCullSum *s, double replays)
{
    if (!buf || size == 0) {
        return;
    }
    buf[0] = '\0';
    if (!s->draws || !(replays > 0.0)) {
        return;
    }
    const double n = replays;
    int k = snprintf(buf, size,
                     "; cull: %.0f of %.0f scene draws skipped a replay (%.0f frustum, "
                     "%.0f occluded), %.2f ms (occlusion %.2f) (%s)",
                     (double)s->skipped / n, (double)s->draws / n, (double)s->frustum / n,
                     (double)s->occluded / n, s->ms / n, s->hizMs / n,
                     rd__vis_profile_default() ? "profile default" : "[dev] cull");
    size_t at = k > 0 && (size_t)k < size ? (size_t)k : size - 1;
    uint64_t cands = 0;
    for (int j = 0; j < RD_PERF_HIZ_OCC; j++) {
        cands += s->occ[j];
    }
    if (!cands && !(s->collectMs > 0.0) && !s->tested) {
        return; /* the occlusion test did not run (frustum, a list other than 0 first) */
    }
    /* after "(occlusion H)", so tools/cull_log_compare.py's CULL_RE still
       reads the part before: the collect (the decodes' settle before it
       apart: in neither figure), its alpha proofs and vertex pass, the
       raster, the occludees' test, the candidates by reason */
    k = snprintf(buf + at, size - at,
                 "; occlusion: collect %.2f ms (settle %.2f, alpha %.2f, vertices %.2f ms for %.0f "
                 "vertices, %.0f triangles kept of %.0f; cache %.0f of %.0f draws), raster %.2f "
                 "ms (%.0f cells), test %.2f ms (%.0f draws tested); occluders used %.0f, refused: "
                 "state/chain/target/bound/program/alpha/small/no-tri "
                 "%.0f/%.0f/%.0f/%.0f/%.0f/%.0f/%.0f/%.0f; past the budget %.0f",
                 s->collectMs / n, s->settleMs / n, s->alphaMs / n, s->vertMs / n,
                 (double)s->verts / n, (double)s->trisKept / n, (double)s->trisRead / n,
                 (double)s->cacheHits / n, (double)s->cacheDraws / n, s->rasterMs / n,
                 (double)s->cells / n, s->testMs / n, (double)s->tested / n, (double)s->occ[0] / n,
                 (double)s->occ[1] / n, (double)s->occ[2] / n, (double)s->occ[3] / n,
                 (double)s->occ[4] / n, (double)s->occ[5] / n, (double)s->occ[6] / n,
                 (double)s->occ[7] / n, (double)s->occ[8] / n, (double)s->overBudget / n);
    (void)k;
}

/* "; barriers holding fragment work per replay: ..." (the replays since the
 * last summary; nothing when none held any) at *at of out, then cleared */
static void holdText(char *out, size_t n, size_t *at)
{
    static const char *const site[RHI_HOLD_SITES] = {
        "the lists' opening",       "the held-back barriers", "the passes' and copies' own",
        "the buffer copies' waits", "the global barriers",    "the external compute's",
    };
    uint64_t acc[2][RHI_HOLD_SITES];
    qLock();
    memcpy(acc, s_holdAcc, sizeof(acc));
    const uint32_t replays = s_holdReplays;
    memset(s_holdAcc, 0, sizeof(s_holdAcc));
    s_holdReplays = 0;
    qUnlock();
    uint64_t sum[2] = {0, 0};
    for (int i = 0; i < RHI_HOLD_SITES; i++) {
        sum[0] += acc[RHI_HOLD_KIND_VERTEX][i];
        sum[1] += acc[RHI_HOLD_KIND_COPY][i];
    }
    if (!replays || (!sum[0] && !sum[1]) || *at >= n) {
        return;
    }
    const double r = (double)replays;
    int k = snprintf(out + *at, n - *at,
                     "; barriers holding fragment work per replay: %.2f before vertex or compute "
                     "work, %.2f before copies only (vertex/copy by site:",
                     (double)sum[0] / r, (double)sum[1] / r);
    *at += k > 0 && (size_t)k < n - *at ? (size_t)k : 0;
    bool first = true;
    for (int i = 0; i < RHI_HOLD_SITES && *at < n; i++) {
        if (!acc[RHI_HOLD_KIND_VERTEX][i] && !acc[RHI_HOLD_KIND_COPY][i]) {
            continue;
        }
        k = snprintf(out + *at, n - *at, "%s %s %.2f/%.2f", first ? "" : ",", site[i],
                     (double)acc[RHI_HOLD_KIND_VERTEX][i] / r,
                     (double)acc[RHI_HOLD_KIND_COPY][i] / r);
        *at += k > 0 && (size_t)k < n - *at ? (size_t)k : 0;
        first = false;
    }
    k = snprintf(out + *at, n - *at, ")");
    *at += k > 0 && (size_t)k < n - *at ? (size_t)k : 0;
}

const char *rd_perf_backend_text(void)
{
    static char s_text[4608];
    size_t at = 0;
    s_text[0] = '\0';
    if (s_backendBytes && s_backendReplays && rhi_backend() == RHI_BACKEND_OPENGL_ES) {
        /* OpenGL ES's replacements (port/rhi/gl/gl_es_fall.c): the bytes
           the buffers' CPU copies sent and the vertex textures were filled
           with, a replay and a second over the replays' starts */
        at = (size_t)snprintf(s_text, sizeof(s_text),
                              "; OpenGL ES's replacements uploaded %.0f KB a replay (buffer "
                              "copies and vertex textures), %.0f KB/s",
                              (double)s_backendBytes / s_backendReplays / 1024.0,
                              rd__perf_backend_rate(s_backendBytes, s_backendReplays) / 1024.0);
    } else if (s_backendBytes && s_backendReplays) {
        at = (size_t)snprintf(s_text, sizeof(s_text),
                              "; Direct3D 11 submits wrote %.0f KB to the GPU",
                              (double)s_backendBytes / s_backendReplays / 1024.0);
    }
    if (s_reshownReplays) {
        /* the replays above are counted with these: a re-shown present is a replay of no passes */
        const int n = snprintf(s_text + at, sizeof(s_text) - at,
                               "; %u presents re-shown without a replay ([dev] still_represent)",
                               s_reshownReplays);
        at += n > 0 && (size_t)n < sizeof(s_text) - at ? (size_t)n : 0;
    }
    if (s_glowHeldReplays) {
        /* rendered between-tick presents that pasted the tick's glow (rd_glow_hold.c) */
        const int n = snprintf(s_text + at, sizeof(s_text) - at,
                               "; %u between-tick pictures pasted the tick's glow without its "
                               "chain ([dev] glow_redraw)",
                               s_glowHeldReplays);
        at += n > 0 && (size_t)n < sizeof(s_text) - at ? (size_t)n : 0;
    }
    if ((s_mergeIn || s_mergeAlone) && s_backendReplays) {
        /* the draw merge (rd_replay_vu.c): per replay, the VU draws joined
           into GPU draws of two or more, those GPU draws, the draws alone,
           and what kept a draw from the run before it (vuMergeNote's first
           differing key, as rd_replay_tool --stats prints it) */
        const double n = (double)s_backendReplays;
        const int k =
            snprintf(s_text + at, sizeof(s_text) - at,
                     "; VU merge: %.0f draws a replay in %.0f GPU draws, %.0f alone (kept apart by "
                     "pipeline %.0f, texture group %.0f, DrawCB %.0f, split/DATE/dst %.0f, "
                     "scissor/FrameCB %.0f) ([dev] vu_merge)",
                     (double)s_mergeIn / n, (double)s_mergeGpu / n, (double)s_mergeAlone / n,
                     (double)s_mergeBlocked[0] / n, (double)s_mergeBlocked[1] / n,
                     (double)s_mergeBlocked[2] / n, (double)s_mergeBlocked[3] / n,
                     (double)s_mergeBlocked[4] / n);
        at += k > 0 && (size_t)k < sizeof(s_text) - at ? (size_t)k : 0;
    }
    if (s_cull.draws && s_backendReplays) {
        /* the visibility test (rd_vis.c): per replay, the scene draws it
           turned into NOPs of the VU draw commands, by which test, and its
           CPU time, the occlusion test's (rd_vis_hiz.c) share of it, and
           that share by part */
        char cull[640];
        rd_perf_cull_text(cull, sizeof(cull), &s_cull, (double)s_backendReplays);
        const int k = snprintf(s_text + at, sizeof(s_text) - at, "%s", cull);
        at += k > 0 && (size_t)k < sizeof(s_text) - at ? (size_t)k : 0;
    }
    /* the block is the occlusion test's window: its decision and state
       ("; occlusion test: on in stage 22 (...)"; rd_occ_pay.h) */
    rd__occ_pay_block(s_text, sizeof(s_text), &at);
    /* the draw joins (rd_drawjoin.h): the two-pass runs drawn pass by pass,
       the sets bound together, and what dynamic depth state and bind groups
       kept across pictures would reach ("; draw joins: ...") */
    rd__dj_block(s_text, sizeof(s_text), &at, s_backendReplays);
    uint64_t noFacing = 0;
    for (int k = 0; k < RD_VU_NOFACE_COUNT; k++) {
        noFacing += s_besideNoFacing[k];
    }
    if (s_cameraDraws && s_backendReplays) {
        /* the camera rule (rd_replay_vu.c vuSource; [dev] region_rule =
           camera): the draws whose triangles the PS2 drops are drawn
           clipped when they face the eye (a report shows the rule was in
           force where something near the camera shows or not) */
        const int k = snprintf(s_text + at, sizeof(s_text) - at,
                               "; region rule: the camera's: %.0f VU draws a replay drawn by "
                               "the camera rule (the PS2's drops that face the eye drawn)",
                               (double)s_cameraDraws / (double)s_backendReplays);
        at += k > 0 && (size_t)k < sizeof(s_text) - at ? (size_t)k : 0;
    }
    {
        /* the device's plain set (rd_plain_camera.h, issue 123): the
           meshes and grids the camera rule held, the skinned draws that
           kept the PS2's drops (issue 163); nothing on other devices */
        const size_t k = rd__plain_camera_text(s_text + at, sizeof(s_text) - at, s_plainCamera,
                                               s_plainKept, s_backendReplays);
        at += k < sizeof(s_text) - at ? k : 0;
    }
    if (noFacing) {
        /* the side bands or the camera rule (rd_replay_vu.c vuDropMode):
           the draws that kept the PS2's drops because their mesh has no
           facing data, by why (RD_VU_NOFACE_*): a report shows why a wall
           near the camera still opens, or the sides of the picture are
           empty, where they should not be */
        const int k = snprintf(
            s_text + at, sizeof(s_text) - at,
            "; %s: %llu draws without facing data (%llu prelit rebuilt without the "
            "EE's table: a save state or a morph, %llu model pack replacements, %llu copies, "
            "%llu other)",
            s_cameraDraws ? "camera rule" : "side bands", (unsigned long long)noFacing,
            (unsigned long long)s_besideNoFacing[RD_VU_NOFACE_NO_TABLE],
            (unsigned long long)s_besideNoFacing[RD_VU_NOFACE_REPLACED],
            (unsigned long long)s_besideNoFacing[RD_VU_NOFACE_COPY],
            (unsigned long long)s_besideNoFacing[RD_VU_NOFACE_OTHER]);
        at += k > 0 && (size_t)k < sizeof(s_text) - at ? (size_t)k : 0;
    }
    if (s_besideCards) {
        /* the side bands' draws with card verdicts (rd_replay_vu.c
           vuSource): their cards stay off the sides of the picture as off
           its middle (issue 189: a mist quad the PS2 dropped, drawn only
           beside the picture, showed as bars) */
        const int k = snprintf(s_text + at, sizeof(s_text) - at,
                               "; side bands: %llu draws with cards (kept off the sides)",
                               (unsigned long long)s_besideCards);
        at += k > 0 && (size_t)k < sizeof(s_text) - at ? (size_t)k : 0;
    }
    uint64_t kept = 0;
    for (int k = 0; k < RD_VU_FUSE_WHY_COUNT; k++) {
        kept += s_fuseKept[k];
    }
    if ((s_fusePairs || s_fuseSame || kept) && s_backendReplays) {
        /* code 36's pairs (rd_replay_vu.c vuFuseVerdict): per replay, fused,
           under one pipeline already, kept apart and why */
        const double n = (double)s_backendReplays;
        const int k = snprintf(
            s_text + at, sizeof(s_text) - at,
            "; VU fuse: %.0f pairs a replay fused, %.0f one pipeline already, %.0f kept "
            "apart (fuse off %.0f, no merge build %.0f, passes %.0f, dst/DATE %.0f, blend "
            "form %.0f, no planes %.0f, plans differ %.0f) ([dev] vu_fuse)",
            (double)s_fusePairs / n, (double)s_fuseSame / n, (double)kept / n,
            (double)s_fuseKept[RD_VU_FUSE_OFF] / n, (double)s_fuseKept[RD_VU_FUSE_BUILD] / n,
            (double)s_fuseKept[RD_VU_FUSE_PASSES] / n, (double)s_fuseKept[RD_VU_FUSE_DST] / n,
            (double)s_fuseKept[RD_VU_FUSE_BLEND] / n, (double)s_fuseKept[RD_VU_FUSE_PLANES] / n,
            (double)s_fuseKept[RD_VU_FUSE_PLANS] / n);
        at += k > 0 && (size_t)k < sizeof(s_text) - at ? (size_t)k : 0;
    }
    if (s_storePasses && s_backendReplays) {
        /* the store plan (rd_replay.c): per replay, the depth stores (and
           loads) dropped and the colour stores dropped, of the walk's
           passes; "planned" when a replay of them planned */
        const double n = (double)s_backendReplays;
        /* the keep in force at the last planned replay: its depths, the
           first one's target and the frame that kept it (rd_store_plan.c) */
        char kept[128] = "";
        if (s_storePlanned && s_storeKept) {
            snprintf(kept, sizeof(kept),
                     "; %u depths' stores kept (a read before the clear or a readback), %s's "
                     "since frame %u",
                     s_storeKept, rd_perf_target_name(s_storeKeptTarget), s_storeKeptFrame);
        }
        /* the planned replays that dropped nothing, and the reason most of
           them had (rd_store_plan.c planNothingDropped) */
        char none[128] = "";
        uint32_t nNone = 0, nMost = 0;
        int most = RD_STORE_WHY_NONE;
        for (int w = RD_STORE_WHY_NONE + 1; w < RD_STORE_WHY_COUNT; w++) {
            nNone += s_storeWhy[w];
            if (s_storeWhy[w] > nMost) {
                nMost = s_storeWhy[w];
                most = w;
            }
        }
        if (nNone) {
            snprintf(none, sizeof(none), "; nothing dropped in %u replays, %u of them: %s", nNone,
                     nMost, rd__store_why_text(most));
        }
        const int k =
            snprintf(s_text + at, sizeof(s_text) - at,
                     "; stores: %.0f depth and %.0f colour stores dropped a replay of "
                     "%.0f passes (%s%s%s; [dev] store_plan)",
                     (double)s_storeDepth / n, (double)s_storeColor / n, (double)s_storePasses / n,
                     s_storePlanned ? "planned" : "every store kept", kept, none);
        at += k > 0 && (size_t)k < sizeof(s_text) - at ? (size_t)k : 0;
    }
    rd__stencil_cut_text(s_text, sizeof(s_text), &at); /* "; stencil: ..." */
    rd__shadow_box_text(s_text, sizeof(s_text), &at);  /* "; shadow box: ..." */
    rd__shadow_tile_text(s_text, sizeof(s_text), &at); /* "; shadow tiles: ..." */
    rd__no_volume_text(s_text, sizeof(s_text), &at);   /* "; no volume: ..." */
    rd__date_cut_text(s_text, sizeof(s_text), &at);    /* "; DATE: ..." (rd_date_cut.c) */
    if (s_backendReplays &&
        (s_cutCarried || s_cutSkipped || s_cutLast || rd__pass_cut_on(RD_CUT_CARRY) ||
         rd__pass_cut_on(RD_CUT_SKIP) || rd__pass_cut_on(RD_CUT_LAST))) {
        /* the passes cut (rd_pass_cut.c): per replay, the clears the next
           pass took as its load (a pass fewer each), the clears not drawn,
           the depth stores dropped at the last touch (in "stores" too) */
        const double n = (double)s_backendReplays;
        const int k =
            snprintf(s_text + at, sizeof(s_text) - at,
                     "; passes cut: %.1f clears taken by the next pass, %.1f clears "
                     "skipped, %.1f depth stores dropped at the last touch a replay "
                     "([dev] clear_carry, clear_skip, last_store)",
                     (double)s_cutCarried / n, (double)s_cutSkipped / n, (double)s_cutLast / n);
        at += k > 0 && (size_t)k < sizeof(s_text) - at ? (size_t)k : 0;
        /* why the others kept it (RD_LAST_WHY_*): "; 0.7 last stores kept a
           replay (0.5 a DATE draw, 0.2 a post sprite)" */
        char why[512];
        rd_perf_why_text(why, sizeof why, 1, s_cutLastWhy, n);
        if (why[0]) {
            const int w = snprintf(s_text + at, sizeof(s_text) - at, "; %s", why);
            at += w > 0 && (size_t)w < sizeof(s_text) - at ? (size_t)w : 0;
        }
    }
    if (s_backendReplays && (s_smMerged || s_smArmed || s_smClears || rd__shadow_merge_on())) {
        /* the shadow volumes in the scene's pass (rd_shadow_merge.c): per
           replay, the counts resolved, how many of them had their volumes
           drawn in the scene's open pass (a pass fewer each), the passes
           that stored their stencil for it, the count targets' new-target
           clears not drawn */
        const double n = (double)s_backendReplays;
        const int k = snprintf(s_text + at, sizeof(s_text) - at,
                               "; shadow volumes in the scene's pass: %.1f of %.1f counts, %.1f "
                               "passes armed, %.1f count clears not drawn a replay",
                               (double)s_smMerged / n, (double)s_smResets / n,
                               (double)s_smArmed / n, (double)s_smClears / n);
        at += k > 0 && (size_t)k < sizeof(s_text) - at ? (size_t)k : 0;
    }
    holdText(s_text, sizeof(s_text), &at); /* before the families' tail, which ends the text */
    /* the driver's recording time on the render thread, its timed pictures'
       (rd_drv_share.h: "; the driver's recording on the render thread ...") */
    rd__drv_block(s_text, sizeof(s_text), &at);
    if (s_backendReplays) {
        /* the pipelines made so far by family (rd_uber.c rd__uber_perf_note:
           where GS state as shader data shrinks the set, which part) */
        uint32_t total = 0;
        for (int f = 0; f < RD_PERF_PIPE_FAMILIES; f++) {
            total += s_pipeFamily[f];
        }
        for (int f = 0; f < RD_PERF_PIPE_FAMILIES && total; f++) {
            const int k = snprintf(s_text + at, sizeof(s_text) - at, "%s%s %u",
                                   f ? ", " : "; pipelines made by family: ",
                                   rd__pipe_family_name((RdKeyFamily)f), s_pipeFamily[f]);
            at += k > 0 && (size_t)k < sizeof(s_text) - at ? (size_t)k : 0;
        }
        if (total) {
            snprintf(s_text + at, sizeof(s_text) - at, " (%u%s)", total,
                     s_pipeUber ? ", GS state as shader data" : "");
        }
    }
    s_backendBytes = 0;
    s_backendReplays = 0;
    rd__perf_backend_span(-1.0);
    s_reshownReplays = 0;
    s_glowHeldReplays = 0;
    s_mergeIn = s_mergeGpu = s_mergeAlone = 0;
    memset(s_mergeBlocked, 0, sizeof(s_mergeBlocked));
    s_fusePairs = s_fuseSame = 0;
    memset(s_fuseKept, 0, sizeof(s_fuseKept));
    memset(&s_cull, 0, sizeof(s_cull));
    memset(s_besideNoFacing, 0, sizeof(s_besideNoFacing));
    s_besideCards = 0;
    s_cameraDraws = 0;
    s_plainCamera = s_plainKept = 0;
    s_cutCarried = s_cutSkipped = s_cutLast = 0;
    memset(s_cutLastWhy, 0, sizeof(s_cutLastWhy));
    s_smMerged = s_smArmed = s_smResets = s_smClears = 0;
    s_storePasses = s_storeDepth = s_storeColor = 0;
    s_storePlanned = 0;
    memset(s_storeWhy, 0, sizeof(s_storeWhy));
    return s_text;
}

/* ------------------------------------------------------------ the passes
 * The replay names each piece of GPU work as it begins it, outside any
 * render pass (rd__perf_pass: the uploads, the VU pre-pass, every render
 * pass, copy, snapshot, DATE snapshot, the fog's depth read, the exact
 * blend, the MSAA resolves, the present; rd.h RD_PERF_PASS_*), and every
 * replay counts them by kind (RdPerfRecord.passKinds, passEffects).  A
 * timed replay also writes a timestamp at each piece's start
 * (RD_PERF_TS_PASS0 + its index, keeping the held-back barriers held, so
 * the barriers recorded are those of an untimed replay) and one after the
 * last (rd__perf_pass_end), and keeps each piece's draws and pipeline binds
 * (the RHI's counters between two starts) and the CPU time the replay took
 * to record it; the piece's GPU time is its stamp to the next one's
 * (rd__perf_collect_gpu, RHI_FRAMES_IN_FLIGHT replays later), and its
 * record waits in a queue of RD_PERF_PASS_QUEUE for rd_perf_passes_of.
 * Timed: every replay with [dev] perf_passes (ICO_RD_PERF_PASSES=1), else
 * the first replay at least RD_PERF_PASS_EVERY_MS after the last timed one
 * (at most 40 in a 10 s block: the window's summary).  Not on iOS (as the
 * effects' stamps, rd__perf_post).  A replay that begins more pieces than
 * RD_PERF_PASS_MAX times the later ones with the last
 * (RdPerfRecord.passPartial). */
#define RD_PERF_PASS_QUEUE 8u

typedef struct PassTable {
    uint32_t replay;
    uint32_t count;
    bool closed; /* rd__perf_pass_end wrote the stamp after the last piece */
    RdPerfPass pass[RD_PERF_PASS_MAX];
    /* the stamps the times were read from (rd__perf_passes_stamps; passFinish) */
    RdPerfPassStamps stamps;
} PassTable;

static bool s_passesMode;            /* every replay timed */
static bool s_noListStamps;          /* [dev] perf_list_stamps = false (stamp) */
static bool s_passOn;                /* the replay being recorded is timed */
static double s_passLastMs = -1.0e9; /* the last timed replay's start */
static PassTable s_passRec;          /* the replay being recorded */
static PassTable s_passPending[RHI_FRAMES_IN_FLIGHT];
static PassTable s_passQueue[RD_PERF_PASS_QUEUE];
static uint32_t s_passHead, s_passCount;
static RhiStats s_passStats; /* the RHI's counters at the open piece's start */
static double s_passCpu0;    /* the CPU clock at the open piece's start */
/* a stalled replay's list 0 (rd_perf_rare.h; below rd__perf_rare_pipeline) */
static RdPerfRareReplay s_rareRec, s_rarePending[RHI_FRAMES_IN_FLIGHT];
static RdPerfRareBlock s_rareBlock;
static int s_rareBlockNew; /* __atomic: the window's block ended */
/* the pipelines new to a hang (rd_perf_rare.h): every pipeline the replay
   being recorded binds, its slot's copy, and the run's first binds */
static RdPerfRareReplay s_bindRec, s_bindPending[RHI_FRAMES_IN_FLIGHT];
static RdPerfFirstMap s_firstMap;

void rd__perf_passes_init(void)
{
    /* at the device's start (rd__gpu_init): the picture's two lists
       (rd_submit.c rd__submit_frame; issue 179) */
    rd__log("present: the present's pass is a list of its own, submitted after the scene's; only "
            "its submit waits for the display's image (Vulkan: the acquire semaphore at "
            "COLOR_ATTACHMENT_OUTPUT)");
    rd__passring_pipeline_hook(rd__perf_rare_pipeline); /* list 0's pipelines (rd_perf_rare.h) */
    const char *env = getenv("ICO_RD_PERF_PASSES");
    s_passesMode = env && env[0] == '1';
    const char *lists = getenv("ICO_RD_PERF_LIST_STAMPS");
    s_noListStamps = lists && lists[0] == '0';
    if (s_noListStamps) {
        rd__log("GPU list and effect timestamps: off ([dev] perf_list_stamps = false, "
                "ICO_RD_PERF_LIST_STAMPS=0): no stamp inside a render pass; the GPU total of a "
                "present and the passes' times stay, the lists' and effects' read 0");
    }
#ifdef ICO_IOS
    rd__log("GPU pass timing: off on iOS");
    return;
#endif
    if (!rhi_timestamps_supported()) {
        rd__log("GPU pass timing: off (no GPU timestamps)");
    } else if (s_passesMode) {
        rd__log("GPU pass timing: every replay, each pass timed apart ([dev] perf_passes = true, "
                "ICO_RD_PERF_PASSES=1; the window writes ico-pc-passes.csv)");
    } else {
        rd__log("GPU pass timing: one replay every %.0f ms, each pass timed apart, for the 10 s "
                "summary; [dev] perf_passes = true times every replay",
                RD_PERF_PASS_EVERY_MS);
    }
}

bool rd__perf_pass_on(void)
{
    return s_passOn;
}

void rd__set_perf_passes(bool on)
{
    s_passesMode = on;
}

void rd__set_perf_list_stamps(bool on)
{
    s_noListStamps = !on;
}

bool rd__perf_list_stamps_on(void)
{
    return !s_noListStamps;
}

bool rd_perf_passes_mode(void)
{
    return s_passesMode;
}

#ifndef ICO_IOS
/* rd_perf_passes_arm's: every replay timed (no CSV); set on the window's
   thread, read at each replay's start on the render thread */
static bool s_passesArmed;
#endif

bool rd_perf_passes_arm(bool on)
{
#ifdef ICO_IOS
    (void)on;
    return false;
#else
    if (!g_rd.hasDevice || !rhi_timestamps_supported() || s_passesMode ||
        (on && !rd_perf_passes_arm_backend(rhi_backend(), true))) {
        return false;
    }
    return __atomic_exchange_n(&s_passesArmed, on, __ATOMIC_RELAXED) != on;
#endif
}

static uint16_t clamp16(uint32_t v)
{
    return v > 65535u ? (uint16_t)65535u : (uint16_t)v;
}

/* the open piece's counters and CPU time end here */
static void passClose(const RhiStats *st, double nowMs)
{
    if (s_passRec.count == 0) {
        return;
    }
    RdPerfPass *p = &s_passRec.pass[s_passRec.count - 1];
    p->draws = (uint32_t)(st->draws - s_passStats.draws);
    p->pipelineBinds = (uint32_t)(st->pipelineBinds - s_passStats.pipelineBinds);
    p->entryBinds = (uint32_t)(st->entryBinds - s_passStats.entryBinds);
    p->entrySkipped = (uint32_t)(st->entryBindsSkipped - s_passStats.entryBindsSkipped);
    /* the attachment bytes its passes asked for (rhi_traffic.h: counted on
       the CPU as the passes began) */
#define KB(field) (uint32_t)((st->field - s_passStats.field + 512u) / 1024u)
    p->colorLoadKB = KB(passColorLoadBytes);
    p->colorStoreKB = KB(passColorStoreBytes);
    p->depthLoadKB = KB(passDepthLoadBytes);
    p->depthStoreKB = KB(passDepthStoreBytes);
    p->clearKB = KB(passClearBytes);
    p->copyKB = KB(copyTextureBytes);
#undef KB
    p->kTexels = (uint32_t)((st->passPixels - s_passStats.passPixels + 500u) / 1000u);
    p->cpuUs = (float)((nowMs - s_passCpu0) * 1000.0);
}

static uint8_t passTarget(uint32_t id)
{
    if (id == 0) {
        return RD_PERF_TARGET_NONE;
    }
    if (id == RD_PERF_ID_RECORD) {
        return RD_PERF_TARGET_RECORD;
    }
    if (id == RD_PERF_ID_WINDOW) {
        return RD_PERF_TARGET_WINDOW;
    }
    if (id == RD_PERF_ID_ROWBOX) {
        return RD_PERF_TARGET_ROWBOX;
    }
    if (id == RD_PERF_ID_SHADOW_COUNT) {
        return RD_PERF_TARGET_SHADOW_COUNT;
    }
    return rd__target_code(id);
}

void rd__perf_pass(RhiCommandList cl, int kind, uint32_t target, uint32_t w, uint32_t h, int post)
{
    if (kind < 0 || kind >= RD_PERF_PASS_KIND_COUNT) {
        return;
    }
    if (g_rdPerf.passKinds[kind] < UINT16_MAX) {
        g_rdPerf.passKinds[kind]++;
    }
    if (kind == RD_PERF_PASS_RENDER && post >= 0 && post < RD_PERF_POST_COUNT &&
        g_rdPerf.passEffects[post] < UINT16_MAX) {
        g_rdPerf.passEffects[post]++;
    }
    rd__perf_hooks_pass(kind, passTarget(target), post); /* SCENE's breaks (rd_perf_hooks.h) */
    if (kind == RD_PERF_PASS_RENDER) {
        rd__present_scene_pass_note(target); /* a DISPLAY pass the skip left (rd_present_scene.h) */
    }
    if (!s_passOn) {
        return;
    }
    if (s_passRec.count >= RD_PERF_PASS_MAX) {
        g_rdPerf.passPartial = 1; /* timed with the piece before */
        return;
    }
    const double now = rd__now_ms();
    RhiStats st;
    rhi_get_stats(&st);
    passClose(&st, now);
    rhi_cmd_write_timestamp(cl, (RD_PERF_TS_PASS0 + s_passRec.count) | RHI_TIMESTAMP_KEEP_BARRIERS |
                                    RHI_TIMESTAMP_ISSUE_TIME);
    ordAdd(RD_PERF_TS_PASS0 + s_passRec.count);
    RdPerfPass *p = &s_passRec.pass[s_passRec.count++];
    memset(p, 0, sizeof(*p));
    p->kind = (uint8_t)kind;
    p->target = passTarget(target);
    p->list = (int8_t)rd__replay_list();
    p->post = (int8_t)(post >= 0 && post < RD_PERF_POST_COUNT ? post : -1);
    p->w = clamp16(w);
    p->h = clamp16(h);
    p->gpuUs = -1.0f;
    s_passStats = st;
    s_passCpu0 = now;
}

void rd__perf_pass_area(const RhiRect *area)
{
    if (!s_passOn || s_passRec.count == 0 || s_passRec.closed || !area || g_rdPerf.passPartial) {
        return; /* (a full record opened no piece: the last is another's) */
    }
    RdPerfPass *p = &s_passRec.pass[s_passRec.count - 1u];
    p->ax = clamp16(area->x > 0 ? (uint32_t)area->x : 0u);
    p->ay = clamp16(area->y > 0 ? (uint32_t)area->y : 0u);
    p->aw = clamp16(area->w);
    p->ah = clamp16(area->h);
}

void rd__perf_pass_sub(int sub)
{
    if (!s_passOn || s_passRec.count == 0 || s_passRec.closed || g_rdPerf.passPartial) {
        return; /* as rd__perf_pass_area */
    }
    s_passRec.pass[s_passRec.count - 1u].sub = (uint8_t)(sub > 0 && sub < 256 ? sub : 0);
}

void rd__perf_pass_end(RhiCommandList cl)
{
    if (!s_passOn || s_passRec.count == 0 || s_passRec.closed) {
        return;
    }
    RhiStats st;
    rhi_get_stats(&st);
    passClose(&st, rd__now_ms());
    rhi_cmd_write_timestamp(cl, (RD_PERF_TS_PASS0 + s_passRec.count) | RHI_TIMESTAMP_KEEP_BARRIERS |
                                    RHI_TIMESTAMP_ISSUE_TIME);
    ordAdd(RD_PERF_TS_PASS0 + s_passRec.count);
    s_passRec.closed = true;
}

/* a timed replay's pieces, their GPU times from its slot's stamps (and
   their busy times from its busy clock, nb 0 without one), into the queue
   (the oldest dropped when nobody takes them) */
static void passFinish(PassTable *t, const uint64_t *ts, uint32_t n, const uint64_t *busy,
                       uint32_t nb, uint64_t recordBegin, uint64_t recordLast)
{
    {
        /* the stamps themselves, for rd__perf_passes_stamps: the record's
           GPU time is recordLast - recordBegin, the pieces' times the
           steps from the first piece's stamp to the one after the last */
        const uint32_t a = RD_PERF_TS_PASS0, b = a + t->count;
        memset(&t->stamps, 0, sizeof(t->stamps));
        t->stamps.replay = t->replay;
        t->stamps.recordBeginNs = recordBegin;
        t->stamps.recordLastNs = recordLast;
        t->stamps.piecesBeginNs = t->count > 0 && a < n ? ts[a] : 0;
        t->stamps.piecesEndNs = t->count > 0 && t->closed && b < n ? ts[b] : 0;
    }
    for (uint32_t k = 0; k < t->count; k++) {
        const uint32_t a = RD_PERF_TS_PASS0 + k, b = a + 1u;
        RdPerfPass *p = &t->pass[k];
        p->gpuUs = -1.0f;
        p->gpuBusyUs = 0.0f;
        p->busyValid = 0;
        if (b < n && ts[a] != 0 && ts[b] != 0 && ts[b] >= ts[a] &&
            (k + 1u < t->count || t->closed)) {
            p->gpuUs = (float)((double)(ts[b] - ts[a]) / 1e3);
            if (b < nb && busy[a] != 0 && busy[b] >= busy[a]) {
                p->gpuBusyUs = (float)((double)(busy[b] - busy[a]) / 1e3);
                p->busyValid = 1;
            }
        }
    }
    rd__live_pic_pieces(t->pass,
                        t->count); /* the flicker watch's own pass's time (rd_live_pic.h) */
    qLock();
    if (s_passCount == RD_PERF_PASS_QUEUE) {
        s_passHead = (s_passHead + 1u) % RD_PERF_PASS_QUEUE;
        s_passCount--;
    }
    PassTable *q = &s_passQueue[(s_passHead + s_passCount) % RD_PERF_PASS_QUEUE];
    q->replay = t->replay;
    q->count = t->count;
    q->closed = t->closed;
    q->stamps = t->stamps;
    memcpy(q->pass, t->pass, (size_t)t->count * sizeof(t->pass[0]));
    s_passCount++;
    qUnlock();
}

/* the stamps of the pieces rd_perf_passes_of returns, kept for
   rd__perf_passes_stamps (under the queue's lock; at the end) */
static void passOutStamps(const RdPerfPassStamps *st);

uint32_t rd_perf_passes_of(uint32_t replay, const RdPerfPass **out)
{
    /* a copy: the render thread may write the slot again meanwhile */
    static PassTable s_passOut;
    uint32_t n = 0;
    *out = NULL;
    qLock();
    while (s_passCount) {
        const PassTable *t = &s_passQueue[s_passHead];
        if (t->replay > replay) {
            break; /* a later replay's: kept for its record */
        }
        s_passHead = (s_passHead + 1u) % RD_PERF_PASS_QUEUE;
        s_passCount--;
        if (t->replay == replay) {
            s_passOut.count = t->count;
            passOutStamps(&t->stamps);
            memcpy(s_passOut.pass, t->pass, (size_t)t->count * sizeof(t->pass[0]));
            *out = s_passOut.pass;
            n = t->count;
            break;
        }
    }
    qUnlock();
    return n;
}

/* the last timed record's last timestamp and its replay, for the next
   one's gpuGapNs (rd_perf_gap.h; a new device's clock starts again) */
static RdPerfGap s_gap;
static double s_gapStartMs; /* that replay's start on the CPU's clock */

/* the driver itself says that another machine draws (rhi.h): its clock is that
   machine's (rd_perf_clock.h rd_perf_reset_sign_clockless) */
static bool virtualDevice(void)
{
    const RhiLimits *l = rhi_limits();
    return l != NULL && l->firstDrawCompiles;
}

void rd__perf_reset(void)
{
    s_head = s_count = 0;
    memset(&s_gap, 0, sizeof(s_gap));
    memset(s_pendingValid, 0, sizeof(s_pendingValid));
    memset(s_pendingStamps, 0, sizeof(s_pendingStamps));
    s_haveLast = false;
    s_interpMs = s_readbackMs = 0.0;
    s_passHead = s_passCount = 0;
    s_passOn = false;
    s_busyClock = false;
    s_passLastMs = -1.0e9;
}

void rd__perf_interp_ms(double ms)
{
    s_interpMs += ms;
    rd__thread_note_interp(ms); /* the render thread's 10 s numbers */
}

/* the alpha of the present about to replay (rd_present) */
static float s_alpha = -1.0f;

static uint8_t s_first;

void rd__perf_alpha(float alpha, int firstOfTick)
{
    s_alpha = alpha;
    s_first = (uint8_t)(firstOfTick != 0);
}

/* the next replay is a re-shown present (rd_reshow.c) */
static uint8_t s_reshownNext;

void rd__perf_reshown(void)
{
    s_reshownNext = 1;
}

/* the next replay pastes the tick's held glow (rd_glow_hold.c) */
static uint8_t s_glowHeldNext;

void rd__perf_glow_held(void)
{
    s_glowHeldNext = 1;
}

void rd__perf_readback_ms(double ms)
{
    s_readbackMs += ms;
}

/* g_rdPerf is a replay's record being made: rd__perf_begin to rd__perf_end */
static bool s_recOpen;

void rd__perf_rebase(void)
{
    if (!s_recOpen && s_haveLast && g_rd.hasDevice) {
        rhi_get_stats(&s_last);
    }
}

void rd__perf_begin(const RdFrame *f, int keep, bool present)
{
    memset(&g_rdPerf, 0, sizeof(g_rdPerf));
    rd__live_pic_frame(f, s_alpha); /* the live check's frame between ticks (rd_live_pic.h) */
    rd__perf_hooks_begin();         /* the cost counters' state (rd_perf_hooks.h) */
    s_recOpen = true;
    g_rdPerf.replay = ++s_replay;
    g_rdPerf.frame = f ? f->number : 0;
    g_rdPerf.keep = (uint8_t)(keep != 0);
    g_rdPerf.presented = (uint8_t)present;
    /* the in-play judge's arms for this replay, kept in its record so its
       GPU span is judged as the arm it was recorded with (rd_ab_run.h) */
    rd__ab_begin(&g_rdPerf);
    /* the submit thread's times set it again when they come */
    g_rdPerf.presentThread = rd__thread_in_step_now() ? RD_PRESENT_IN_STEP : RD_PRESENT_ELSEWHERE;
    g_rdPerf.interpolated = (uint8_t)(s_interpMs > 0.0);
    g_rdPerf.interpMs = s_interpMs;
    g_rdPerf.readbackMs = s_readbackMs; /* since the previous replay */
    g_rdPerf.alpha = s_alpha;
    if (s_alpha >= 0.0f) {
        /* a present handed over: its drain's stamps (rd_even.h) */
        rd_even_hand_take(&g_rdPerf.evenAskMs, &g_rdPerf.evenHandMs);
    }
    {
        /* its rules' alphas for the on-glass line (rd_pace_rules.h) */
        RdRuleNote rn;
        rd_pace_rules_take(&rn);
        _Static_assert(sizeof g_rdPerf.ruleAlpha / sizeof g_rdPerf.ruleAlpha[0] == RD_RULE_COUNT,
                       "a record's alpha for every rule");
        for (int i = 0; i < RD_RULE_COUNT; i++) {
            g_rdPerf.ruleAlpha[i] = rn.alpha[i];
        }
        g_rdPerf.rule = rn.rule;
        g_rdPerf.ruleTickMs = rn.tickMs;
        g_rdPerf.screenEndMs = rn.screenEndMs;
        g_rdPerf.screenAtMs = rn.screenAtMs;
        g_rdPerf.desiredMs = rn.desiredMs;
    }
    g_rdPerf.firstOfTick = s_first;
    g_rdPerf.reshown = s_reshownNext;
    g_rdPerf.glowHeld = s_glowHeldNext;
    s_reshownNext = 0;
    s_glowHeldNext = 0;
    s_alpha = -1.0f;
    s_first = 0;
    s_interpMs = s_readbackMs = 0.0;
    if (!s_haveLast && g_rd.hasDevice) {
        rhi_get_stats(&s_last);
        s_haveLast = true;
    }
    s_pipelineCreates = rd__stats_here()->pipelineCreates;
    s_a1xDraws = g_rd.above1xDraws;
    memset(&s_stamps, 0, sizeof(s_stamps));
    s_ordN = 0;
    s_post = -1;
    s_nextTs = RD_PERF_TS_COUNT;
    s_postPartial = false;
    s_t0 = rd__now_ms();
    g_rdPerf.startMs = s_t0;
    s_listMs0 = s_t0;
    s_passRec.count = 0;
    s_passRec.closed = false;
    s_passRec.replay = g_rdPerf.replay;
    rd_perf_rare_replay_reset(&s_rareRec, g_rdPerf.replay);
    rd_perf_rare_replay_reset(&s_bindRec, g_rdPerf.replay);
    s_passOn = false;
#ifndef ICO_IOS
    if (g_rd.hasDevice && rhi_timestamps_supported() &&
        (s_passesMode || __atomic_load_n(&s_passesArmed, __ATOMIC_RELAXED) ||
         s_t0 - s_passLastMs >= RD_PERF_PASS_EVERY_MS)) {
        s_passOn = true;
        s_passLastMs = s_t0;
    }
#endif
}

/* a submit job's present split into a record (rd.h RdPerfRecord.presentSplit ...) */
static void presentSplitInto(RdPerfRecord *r, const RdSubmitJob *j)
{
    r->presentSplit = (uint8_t)j->presentSplit;
    r->presentLockMs = j->presentLockMs;
    r->presentCallMs = j->presentCallMs;
    r->presentPollMs = j->presentPollMs;
    r->presentEndMs = j->presentEndMs;
    r->glassId = j->glassId;
    r->presentThread = RD_PRESENT_ON_SUBMIT;
    r->handOnGpu = j->onGpu; /* the pictures on the GPU at its hand-over, + 1 */
}

void rd__perf_submit_times(const RdSubmitJob *j)
{
    const uint32_t replay = j->replay;
    const double submitMs = j->submitMs, presentMs = j->presentMs;
    if (replay == 0) {
        return;
    }
    if (g_rdPerf.replay == replay) {
        g_rdPerf.submitMs = submitMs;
        g_rdPerf.presentMs = presentMs;
        presentSplitInto(&g_rdPerf, j);
        if (!s_recOpen) {
            g_rdPerf.totalMs += submitMs + presentMs; /* rd_last_replay_ms */
        }
    }
    for (uint32_t i = 0; i < RHI_FRAMES_IN_FLIGHT; i++) {
        if (s_pendingValid[i] && s_pending[i].replay == replay) {
            /* rd__perf_end left it here: the submit's times were not in it */
            s_pending[i].submitMs = submitMs;
            s_pending[i].presentMs = presentMs;
            presentSplitInto(&s_pending[i], j);
            s_pending[i].totalMs += submitMs + presentMs;
        }
    }
}

void rd__present_split_take(RdSubmitJob *j, bool presented)
{
    RhiPresentSplit sp;
    j->presentSplit = 0;
    j->presentLockMs = j->presentCallMs = j->presentPollMs = j->presentEndMs = 0.0;
    j->glassId = 0;
    if (!presented) {
        return;
    }
    j->presentEndMs = rd__now_ms();
    if (g_rd.hasDevice) {
        uint64_t id = 0;
        (void)rhi_present_glass(&id, NULL, NULL, 0); /* this thread's last present's id */
        j->glassId = (uint32_t)id;
    }
    if (g_rd.hasDevice && rhi_present_split(&sp)) {
        /* 2: the lock only, no present call made; 3: timed for the log alone */
        j->presentSplit = !sp.called ? 2u : sp.logOnly ? 3u : 1u;
        j->presentLockMs = (double)sp.lockNs / 1e6;
        j->presentCallMs = (double)sp.callNs / 1e6;
        j->presentPollMs = (double)sp.pollNs / 1e6;
    }
}

/* the GPU's time between this replay and the timed one before (rd.h
   RdPerfRecord.gpuGapNs): across the untimed replays between (counted in
   gpuGapSkipped: a stall's neighbours are the ones that come without
   stamps), within 60 s (a clock that jumped is no gap) */
static void gpuGap(RdPerfRecord *r, uint64_t t0, uint64_t last)
{
    int64_t gap;
    uint32_t skipped;

    uint64_t back;
    static uint32_t s_backLogged;
    static double s_backMs; /* the last one's, on the CPU's clock */
    const double now = rd__now_ms(), wallMs = now - s_gapStartMs;
    const uint64_t lastWas = s_gap.lastNs;

    s_gapStartMs = r->startMs;
    if (rd_perf_gap_step_ex(&s_gap, r->replay, t0, last, &gap, &skipped, &back)) {
        if (virtualDevice() && rd_perf_gap_jumped((double)gap / 1e6, wallMs)) {
            return; /* the clock jumped ahead between the two: no gap */
        }
        r->gpuGapNs = gap;
        r->gpuGapSkipped = skipped;
        r->gpuGapValid = 1;
    } else if (back != 0) {
        r->gpuGapBackNs = back;
        const uint32_t n = ++s_backLogged;
        if (n <= 8u || n % 100u == 0u) {
            char line[512];
            rd_perf_gap_back_text(virtualDevice(), back, r->replay, n, lastWas, t0,
                                  n > 1u ? (now - s_backMs) / 1000.0 : 0, line, sizeof(line));
            rd__log("%s", line);
        }
        s_backMs = now;
    }
}

/* a stamp index's name for the slot's clock line (rd_perf_clock.h); user:
   the replay's pieces when it was timed pass by pass, else NULL */
static void clockName(uint32_t index, void *user, char *buf, size_t n)
{
    const PassTable *t = user;
    if (index == RD_PERF_TS_PREPASS_STAGE) {
        snprintf(buf, n, "the VU pre-pass's end at the compute stage");
    } else if (index >= RD_PERF_TS_PASS0) {
        const uint32_t k = index - RD_PERF_TS_PASS0;
        if (t != NULL && k < t->count) {
            /* its target and size, and the draws of the pieces before it
               (a stop inside a list: how far the replay had come) */
            char label[96];
            const RdPerfPass *q = &t->pass[k];
            uint32_t before = 0;
            rd_perf_pass_label(q, label, sizeof label);
            for (uint32_t j = 0; j < k; j++) {
                before += t->pass[j].draws;
            }
            snprintf(buf, n,
                     "the start of piece %u of %u, %s %s %ux%u (%u draws before it, %u in it)", k,
                     t->count, label, rd_perf_target_name(q->target), (unsigned)q->w,
                     (unsigned)q->h, before, q->draws);
        } else if (t != NULL && k == t->count) {
            snprintf(buf, n, "the end of its last piece (%u)", t->count);
        } else {
            snprintf(buf, n, "piece %u", k);
        }
    } else if (index == RD_PERF_TS_BEGIN) {
        snprintf(buf, n, "its start");
    } else if (index == RD_PERF_TS_LISTS) {
        snprintf(buf, n, "list 0's start");
    } else if (index >= RD_PERF_TS_LIST0 && index < RD_PERF_TS_LIST0 + RD_LIST_COUNT) {
        snprintf(buf, n, "list %u's end", index - RD_PERF_TS_LIST0);
    } else if (index == RD_PERF_TS_PRESENT) {
        snprintf(buf, n, "the present's end");
    } else if (index == RD_PERF_TS_PREPASS) {
        snprintf(buf, n, "the VU pre-pass's start");
    } else if (index == RD_PERF_TS_PRESENT_BEGIN) {
        snprintf(buf, n, "the present's list's start");
    } else if (index == RD_PERF_TS_LATE) {
        snprintf(buf, n, "the texture uploads' start, after the VU pre-pass");
    } else {
        snprintf(buf, n, "effect stamp %u", index);
    }
}

/* ------------------------------------------ a stalled replay's list 0
 * (rd_perf_rare.h): the replay being recorded keeps list 0's pipelines,
 * its slot keeps them until its clock is read, and the window's block
 * counts the replays each was seen in (reset at the block's end) */

void rd__perf_rare_pipeline(uint32_t id, uint8_t vs, uint8_t fs, uint8_t dst)
{
    if (s_recOpen && s_inLists && rd__passring_list_now() == 0) {
        rd_perf_rare_replay_add(&s_rareRec, id, vs, fs, dst);
    }
}

void rd_perf_rare_block_end(void)
{
    __atomic_store_n(&s_rareBlockNew, 1, __ATOMIC_RELAXED);
}

/* rd__perf_end's: the replay's list 0 into the block and its slot */
static void rareEnd(uint32_t slot)
{
    if (__atomic_exchange_n(&s_rareBlockNew, 0, __ATOMIC_RELAXED)) {
        rd_perf_rare_block_reset(&s_rareBlock);
    }
    rd_perf_rare_block_add(&s_rareBlock, &s_rareRec);
    s_rarePending[slot] = s_rareRec;
    s_bindPending[slot] = s_bindRec;
}

void rd__perf_bind_note(uint32_t id, uint8_t vs, uint8_t fs)
{
    if (!s_recOpen || id == 0u) {
        return;
    }
    const int list = rd__passring_list_now();
    rd_perf_rare_replay_add(&s_bindRec, id, vs, fs, list >= 0 && list < 255 ? (uint8_t)list : 255u);
    (void)rd_perf_first_note(&s_firstMap, id, g_rdPerf.replay);
}

/* how a bound pipeline was made (rd_check_diag.h): the pipeline cache's
   origin words, or a unit's own object outside it */
static void bindOrigin(uint32_t id, char *out, size_t cap)
{
    RdPipeOrigin o;
    if (rd__pipeline_origin(id, &o)) {
        rd__cdiag_origin_text(&o, out, cap);
    } else {
        snprintf(out, cap, "outside the pipeline cache (a unit's own object)");
    }
}

void rd__perf_rare_stall(uint32_t slot, uint32_t replay, uint32_t k)
{
    if (k == 0 || slot >= RHI_FRAMES_IN_FLIGHT || s_rarePending[slot].replay != replay) {
        return;
    }
    char line[1536];
    rd_perf_rare_text(&s_rareBlock, &s_rarePending[slot], RD_PERF_RARE_PCT, rd__vs_name,
                      rd__fs_name, line, sizeof line);
    rd__log("%s (stall line %u of the run)", line, k);
    if (s_bindPending[slot].replay == replay) {
        /* every list's pipelines new to it, with how each was made (the
           Pixel 4 XL's hangs at new pipelines' first draws, LOSS3) */
        rd_perf_rare_new_text(&s_bindPending[slot], &s_firstMap, rd__vs_name, rd__fs_name,
                              bindOrigin, line, sizeof line);
        rd__log("%s (stall line %u of the run)", line, k);
    }
}

/* the slot's clock against the CPU's into the record, and its line on a
   long wait, a second run, a stamp the GPU never wrote (a stalled replay:
   the first 32, then every 10th) or a counter restart alone (the first 8,
   then every 100th, on its own count: rd_perf_clock.h rd_perf_clock_due) */
/* The spans the game was not presenting (rd.h rd_perf_idle_note: any
   thread), the count at the last record's end, and at each pending
   record's end the count at the end of the replay before it: a note since
   then is a span with no GPU work before that replay (rd_perf_idle) */
static uint32_t s_idleNotes; /* __atomic */
static uint32_t s_endNotes;
static uint32_t s_pendingNotes[RHI_FRAMES_IN_FLIGHT];

void rd_perf_idle_note(void)
{
    __atomic_fetch_add(&s_idleNotes, 1u, __ATOMIC_RELEASE);
}

/* the replay collected last: its number and its end as its slot's wait saw
   it (rd_perf_clock.h RdPerfIdleIn) */
static struct {
    uint32_t replay;
    double endMs;
    bool exact;
} s_prevEnd;

/* clockNote's: the replay's submissions, its first unwritten stamp's
   name, whether the GPU was idle before it and its sign of a reset (the
   record's gpu* fields: rd.h).  A few stores a replay; the submissions'
   contents and the name only for a stalled replay's verdict */
static void clockSubs(RdPerfRecord *r, uint32_t slot, const RdPerfClockIn *in,
                      const RdPerfClockVerdict *v)
{
    const RhiTimestampClock *c = in->clk;
    static const RdPerfSubMap k_map = {RD_PERF_TS_LIST0, RD_LIST_COUNT, RD_PERF_TS_PASS0,
                                       RD_PERF_TS_PRESENT, RD_PERF_TS_PRESENT_BEGIN};
    r->gpuFirstSubmitMs = (double)c->firstSubmitNs / 1e6;
    r->gpuSignalMs = v->doneValid == 1   ? (double)c->waitEndNs / 1e6
                     : v->doneValid == 2 ? (double)c->waitBeginNs / 1e6
                                         : 0.0;
    r->gpuSubAll = (uint8_t)(c->submits > 255u ? 255u : c->submits);
    r->gpuSubN = (uint8_t)(c->subN < RD_PERF_SUBS ? c->subN : RD_PERF_SUBS);
    r->gpuSubHung = (uint8_t)rd_perf_subs_judge(in, v, &k_map, v->stall, r->gpuSub, RD_PERF_SUBS);
    if (v->missing > 0 && v->firstMissing >= 0) {
        clockName((uint32_t)v->firstMissing, in->user, r->gpuFirstMissing,
                  sizeof r->gpuFirstMissing);
    }
    const RdPerfIdleIn idleIn = {r->gpuFirstSubmitMs, s_prevEnd.endMs, s_prevEnd.exact,
                                 s_prevEnd.replay != 0 && s_prevEnd.replay + 1u == r->replay,
                                 __atomic_load_n(&s_idleNotes, __ATOMIC_ACQUIRE) !=
                                     s_pendingNotes[slot]};
    double idleMs = 0.0;
    const int idle = r->gpuGapBackNs != 0 ? rd_perf_idle(&idleIn, &idleMs) : 0;
    r->gpuResetSign = (uint8_t)rd_perf_reset_sign(v->missing, v->ranTwice, r->gpuGapBackNs, idle);
    r->gpuIdleMs = idle == 1 ? idleMs : 0.0;
    s_prevEnd.replay = r->replay;
    s_prevEnd.endMs = r->gpuSignalMs;
    s_prevEnd.exact = v->doneValid == 1;
}

static void clockNote(RdPerfRecord *r, uint32_t slot, const RhiTimestampClock *clk,
                      const uint64_t *ts, uint32_t n)
{
    static RdPerfClockLines s_lines;
    const RdPerfClockIn in = {clk,
                              ts,
                              n,
                              s_pendingOrd[slot],
                              s_pendingOrdN[slot],
                              r->replay,
                              r->gpuGapBackNs,
                              clockName,
                              r->passTimed ? (void *)&s_passPending[slot] : NULL};
    RdPerfClockVerdict v;
    rd_perf_clock_judge(&in, &v);
    r->gpuLateValid = (uint8_t)v.lateValid;
    r->gpuLateMs = v.lateMs;
    r->gpuRanTwice = (uint8_t)v.ranTwice;
    r->gpuStampsMissing = (uint16_t)(v.missing > 65535u ? 65535u : v.missing);
    r->gpuSlotWaitMs = v.waitMs;
    r->gpuDoneMs = v.doneMs;
    r->gpuDoneValid = (uint8_t)v.doneValid;
    clockSubs(r, slot, &in, &v);
    if (!v.report) {
        return;
    }
    const uint32_t k = rd_perf_clock_due(&s_lines, &v);
    if (k != 0) {
        char line[2048];
        rd_perf_clock_text(&in, &v, line, sizeof line);
        if (r->gpuResetSign == RD_RESET_IDLE && r->gpuIdleMs >= 0.0) {
            rd__log("%s; submitted %.1f ms after the replay before had ended: the GPU idle, not a "
                    "sign of a reset (%s line %u of the run)",
                    line, r->gpuIdleMs, v.stall ? "stall" : "restart", k);
        } else if (r->gpuResetSign == RD_RESET_IDLE) {
            rd__log("%s; after a span the game was not presenting (a pause, a capture, the app "
                    "away): the GPU idle, not a sign of a reset (%s line %u of the run)",
                    line, v.stall ? "stall" : "restart", k);
        } else {
            rd__log("%s (%s line %u of the run)", line, v.stall ? "stall" : "restart", k);
        }
    }
    if (v.stall) {
        rd__perf_rare_stall(slot, r->replay, k); /* the hung list's pipelines (rd_perf_rare.h) */
    }
}

/* timestamps of the slot just recycled: the replay RHI_FRAMES_IN_FLIGHT ago */
void rd__perf_collect_gpu(void)
{
    /* called inside a replay, after rd__wait_frame waited on the slot's
       fence: the record pending in this RHI frame slot (rhi_frame_slot) is
       the one rd__perf_end left there the last time the slot was used,
       RHI_FRAMES_IN_FLIGHT frames ago */
    const uint32_t slot = rhi_frame_slot();
    if (g_rd.hasDevice) {
        rd__shot_late_collect(slot);    /* the state picture this slot copied (rd_shot_late.h) */
        rd__live_pic_collect(slot);     /* the live picture check's (rd_live_pic.h) */
        rd__hold_collect(slot);         /* the paused scene's feedback readback (rd_hold.h) */
        rd__shadow_count_collect(slot); /* the shadow count's check (rd_shadow_count.h) */
    }
    if (!s_pendingValid[slot]) {
        return;
    }
    RdPerfRecord *r = &s_pending[slot];
    const PerfStamps *ps = &s_pendingStamps[slot];
    s_pendingValid[slot] = false;
    uint64_t ts[RHI_MAX_TIMESTAMPS];
    uint32_t n = g_rd.hasDevice ? rhi_read_timestamps(ts, RHI_MAX_TIMESTAMPS) : 0;
    if (n > RD_PERF_TS_BEGIN && ts[RD_PERF_TS_BEGIN] != 0 && virtualDevice()) {
        uint64_t most = ts[RD_PERF_TS_BEGIN];
        for (uint32_t k = 0; k < ps->count; k++) {
            most = ps->order[k] < n && ts[ps->order[k]] > most ? ts[ps->order[k]] : most;
        }
        if (rd_perf_gap_jumped((double)(most - ts[RD_PERF_TS_BEGIN]) / 1e6,
                               rd__now_ms() - r->startMs)) {
            n = 0; /* the clock jumped ahead in this picture: as one without stamps */
        }
    }
    /* the busy clock (OpenGL): the same stamps without the GPU's waits for
       the CPU */
    uint64_t busy[RHI_MAX_TIMESTAMPS];
    const uint32_t nb = n ? rhi_read_timestamps_busy(busy, RHI_MAX_TIMESTAMPS) : 0;
    uint64_t recordBegin = 0, recordLast = 0; /* the stamps gpuMs is read from (passFinish) */
    if (n > RD_PERF_TS_BEGIN && ts[RD_PERF_TS_BEGIN] != 0) {
        const uint64_t t0 = ts[RD_PERF_TS_BEGIN];
        uint64_t prev = t0, last = t0;
        uint32_t lastIndex = RD_PERF_TS_BEGIN;
        double stretch = 0.0; /* since the last RD_PERF_TS_* stamp */
        double own = 0.0;     /* the same by the busy clock, where it has one */
        double notScene = 0.0;
        r->gpuWaits = (uint8_t)rhi_backend_is_gl(rhi_backend());
        bool prepass = false; /* RD_PERF_TS_PREPASS came: LISTS ends the pre-pass */
        bool late = false;    /* RD_PERF_TS_LATE came: LISTS ends the late uploads */
        for (uint32_t k = 0; k < ps->count; k++) {
            const uint32_t i = ps->order[k];
            if (i == RD_PERF_TS_BEGIN || i >= n || ts[i] == 0 || ts[i] < prev) {
                continue;
            }
            const double ms = (double)(ts[i] - prev) / 1e6;
            if (ps->post[i] >= 0 && ps->post[i] < RD_PERF_POST_COUNT) {
                r->gpuPostMs[ps->post[i]] += ms;
            }
            stretch += ms;
            if (i < nb && lastIndex < nb && busy[lastIndex] != 0 && busy[i] >= busy[lastIndex]) {
                own += (double)(busy[i] - busy[lastIndex]) / 1e6;
            }
            if (i == RD_PERF_TS_PREPASS) {
                r->gpuUploadMs = stretch;
                prepass = true;
            } else if (i == RD_PERF_TS_LATE) {
                /* the texture uploads after the pre-pass (rd_upload_late.h)
                   count as uploads, as when they came before it */
                if (prepass) {
                    r->gpuPrepassMs = stretch;
                    r->gpuBusyPrepassMs = own;
                } else {
                    r->gpuUploadMs = stretch;
                }
                late = true;
            } else if (i == RD_PERF_TS_LISTS) {
                if (late) {
                    r->gpuUploadMs += stretch;
                } else if (prepass) {
                    r->gpuPrepassMs = stretch;
                    r->gpuBusyPrepassMs = own;
                } else {
                    r->gpuUploadMs = stretch;
                }
            } else if (i == RD_PERF_TS_PRESENT) {
                r->gpuPresentMs = stretch;
                notScene += own;
            } else if (i == RD_PERF_TS_PRESENT_BEGIN) {
                r->gpuDisplayWaitMs = stretch; /* the last list's end to the present's list */
                notScene += own;
            } else if (i >= RD_PERF_TS_LIST0 && i < RD_PERF_TS_LIST0 + RD_LIST_COUNT) {
                r->gpuListMs[i - RD_PERF_TS_LIST0] = stretch;
                r->gpuBusyListMs[i - RD_PERF_TS_LIST0] = own;
            }
            if (i < RD_PERF_TS_COUNT) {
                stretch = own = 0.0;
            }
            prev = last = ts[i];
            lastIndex = i;
        }
        r->gpuMs = (double)(last - t0) / 1e6;
        r->gpuValid = 1;
        recordBegin = t0;
        recordLast = last;
        rd__gpuclock_collect(r, ts, n); /* the rc bench's calibration taken out (rd_gpuclock.h) */
        /* the timed replay before's last stamp, before gpuGap makes this one
           the last: the pre-pass's end at the compute stage against it
           (RD_PERF_TS_PREPASS_STAGE, outside the order above) */
        const uint64_t beforeLast = s_gap.lastNs;
        gpuGap(r, t0, last);
        const uint32_t st = RD_PERF_TS_PREPASS_STAGE;
        if (ps->stage && st < n && ts[st] != 0 && r->gpuGapValid && r->gpuGapSkipped == 0) {
            r->gpuStageValid = 1;
            r->gpuStageLeadNs = (int64_t)(beforeLast - ts[st]);
        }
        if (lastIndex < nb && busy[RD_PERF_TS_BEGIN] != 0 &&
            busy[lastIndex] >= busy[RD_PERF_TS_BEGIN]) {
            r->gpuBusyMs = (double)(busy[lastIndex] - busy[RD_PERF_TS_BEGIN]) / 1e6;
            r->gpuBusySceneMs = rd_ab_scene_ms(r->gpuBusyMs, 0.0, notScene);
            r->gpuBusyValid = 1;
        }
        if (ps->issue) {
            s_busyClock = r->gpuBusyValid != 0;
        }
    }
    /* the slot's clock (Vulkan) */
    RhiTimestampClock clk;
    double endMs = 0.0, submitMs = 0.0;
    if (g_rd.hasDevice && rhi_read_timestamp_clock(&clk)) {
        clockNote(r, slot, &clk, ts, n);
        if (rd_perf_reset_counted(r->gpuResetSign)) {
            /* the GPU's own sign of a reset, the stall lines' test
               (rd_perf_clock.h rd_perf_reset_sign: a counter restart after
               a span with no GPU work is not one): the skin check skips a
               readback in its span (rd_vu_skin_check.h rd__skin_skip) */
            rd__vu_skin_reset_seen(s_pendingCounter[slot]);
        }
        submitMs = (double)clk.firstSubmitNs / 1e6;
        if (r->gpuDoneValid != 0) {
            /* the GPU's end on the CPU's clock (rd__now_ms's): the slot
               wait's end when it blocked, its start (a bound) when it
               blocked under 0.05 ms (rd_perf_clock.c); none when not */
            endMs = (double)(r->gpuDoneValid == 1 ? clk.waitEndNs : clk.waitBeginNs) / 1e6;
        }
    } else if (r->gpuGapBackNs != 0) {
        /* no slot clock (OpenGL, Direct3D): a counter restart judged by the
           notes alone, and on a virtual device by what its clock is */
        const bool noted = __atomic_load_n(&s_idleNotes, __ATOMIC_ACQUIRE) != s_pendingNotes[slot];
        r->gpuResetSign =
            (uint8_t)rd_perf_reset_sign_clockless(r->gpuGapBackNs, noted, virtualDevice());
        r->gpuIdleMs = noted ? -1.0 : 0.0;
    }
    /* the picture-health report (rd_health.h, issue 179): counts and a
       compare a record, nothing switched */
    rd__health_note(r);
    if (r->alpha >= 0.0f) {
        /* a present into the evenness line (rd_even.h): no clock read */
        const RdEvenPic ep = {r->frame,      r->alpha, r->evenAskMs,
                              r->evenHandMs, endMs,    r->gpuDoneValid == 1};
        rd_even_picture(&ep);
        /* and into the GPU queue's model (rd_pace_gpu.h): handed over only */
        const RdPaceGpuSample ps = {r->evenHandMs, submitMs, r->gpuValid ? r->gpuMs : 0.0, endMs,
                                    r->gpuDoneValid == 1};
        rd_pace_gpu_measure(&ps);
    }
    /* the even cadence's self-check: the presents' acquire and present
       call with a desired time against those without (rd_pace_even.h) */
    rd_pace_even_note_present(r->acquireMs +
                                  rd__split_pacing_call_ms(r->presentSplit, r->presentCallMs, 0.0),
                              r->desiredMs > 0.0);
    if (r->glassId != 0) {
        /* the content's speed on the glass (rd_glass.h): the display's
           times read back since, then this picture */
        const RdGlassPic gp = {r->glassId,
                               r->frame,
                               r->alpha,
                               {r->ruleAlpha[0], r->ruleAlpha[1], r->ruleAlpha[2], r->ruleAlpha[3]},
                               r->rule,
                               r->ruleTickMs,
                               r->evenHandMs,
                               endMs,
                               r->gpuDoneValid == 1,
                               r->screenEndMs,
                               r->screenAtMs};
        rd_glass_picture(&gp);
    }
    /* no stamps: the next timed record's gap is measured across this one
       (gpuGapSkipped) */
    if (r->passTimed) {
        passFinish(&s_passPending[slot], ts, n, busy, nb, recordBegin, recordLast);
        /* the shadow count's trial (rd_shadow_count.c): its list 3 time */
        rd__shadow_count_trial(s_passPending[slot].replay, s_passPending[slot].pass,
                               s_passPending[slot].count);
    }
    rd__ab_collect(r); /* the in-play judge: its span under the arm it was recorded with */
    push(r);
}

double rd_last_replay_ms(void)
{
    return g_rdPerf.totalMs;
}

int rd__replay_list(void)
{
    return s_inLists ? rd__passring_list_now() : -1;
}

/* A walk over WALK_SLOW_MS: what in it took the time, one line, the first
 * 8 then every 100th (the host's rate limiter's rule; the renderer does
 * not link it), and every one over WALK_LONG_MS, which a player sees as a
 * stop however many came before it: the pipelines made at first use (rd__get_pipeline), the
 * textures and buffers made (the RHI's createNs: memory and objects), each
 * from the walk's start (RD_PERF_TS_PREPASS: the vertex pre-pass, then the
 * lists) to its end (rd__perf_walk_end, the present recorded), the window
 * walkMs covers, and the rest.  Texture decodes run in the game's step and
 * the replay's texture and mesh uploads in its upload phase, before the
 * walk.  On a virtual graphics device the longest single draw or copy call
 * too, with its pipeline (RhiStats.slowCallTake). */
#define WALK_SLOW_MS 500.0
#define WALK_LONG_MS 2000.0

bool rd__walk_line_due(double walkMs, uint32_t nth)
{
    return nth <= 8u || nth % 100u == 0u || walkMs > WALK_LONG_MS;
}

static void walkBreakdown(const RdPerfRecord *r)
{
    static uint32_t s_slow;
    const RhiStats *s = &s_walkEndStats;
    const double pipeMs = s_walkEndPipeMs - s_walkPipeMs;
    const double createMs = (double)(s->createNs - s_walkStats.createNs) / 1e6;
    const double rest = r->walkMs - pipeMs - createMs;

    if (!rd__walk_line_due(r->walkMs, ++s_slow)) {
        return;
    }
    char call[128] = "", longest[192] = "";
    if (s->slowCallTake) {
        const double ms = s->slowCallTake(call, sizeof(call));
        snprintf(longest, sizeof(longest), "; the longest single call %.1f ms: %s", ms, call);
    }
    rd__log("slow walk %.1f ms (replay %u, frame %u): pipelines made %.1f ms (%u), textures and "
            "buffers made %.1f ms (%llu and %llu), the rest %.1f ms (%u so far%s)%s",
            r->walkMs, r->replay, r->frame, pipeMs, s_walkEndPipes - s_walkPipes, createMs,
            (unsigned long long)(s->texturesCreated - s_walkStats.texturesCreated),
            (unsigned long long)(s->buffersCreated - s_walkStats.buffersCreated),
            rest > 0.0 ? rest : 0.0, s_slow,
            s_slow == 8u ? "; from here every 100th is written, and any over 2 s" : "", longest);
}

/* rd_perf_last_replay_work's note: written by the thread that replays
   (rd__perf_end), read by any; seq is odd while a write is in progress.
   Every field is read and written with the atomic builtins */
static struct {
    uint32_t seq, replay, frame, vuTris, vuPreVertices;
} s_work;

static void workNote(const RdPerfRecord *r)
{
    const uint32_t seq = __atomic_load_n(&s_work.seq, __ATOMIC_RELAXED);

    __atomic_store_n(&s_work.seq, seq + 1u, __ATOMIC_RELAXED);
    __atomic_thread_fence(__ATOMIC_RELEASE);
    __atomic_store_n(&s_work.replay, r->replay, __ATOMIC_RELAXED);
    __atomic_store_n(&s_work.frame, r->frame, __ATOMIC_RELAXED);
    __atomic_store_n(&s_work.vuTris, r->vuTris, __ATOMIC_RELAXED);
    __atomic_store_n(&s_work.vuPreVertices, r->vuPreVertices, __ATOMIC_RELAXED);
    __atomic_store_n(&s_work.seq, seq + 2u, __ATOMIC_RELEASE);
}

bool rd_perf_last_replay_work(RdReplayWork *out)
{
    const uint32_t s1 = __atomic_load_n(&s_work.seq, __ATOMIC_ACQUIRE);

    if (s1 & 1u) {
        return false;
    }
    out->replay = __atomic_load_n(&s_work.replay, __ATOMIC_RELAXED);
    out->frame = __atomic_load_n(&s_work.frame, __ATOMIC_RELAXED);
    out->vuTris = __atomic_load_n(&s_work.vuTris, __ATOMIC_RELAXED);
    out->vuPreVertices = __atomic_load_n(&s_work.vuPreVertices, __ATOMIC_RELAXED);
    __atomic_thread_fence(__ATOMIC_ACQUIRE);
    return __atomic_load_n(&s_work.seq, __ATOMIC_RELAXED) == s1 && out->replay != 0;
}

void rd__perf_end(void)
{
    RdPerfRecord *r = &g_rdPerf;
    rd__live_pic_frame(NULL, 0.0f);
    s_recOpen = false;
    rd__ab_end();         /* no arm read after it (rd_ab_run.h) */
    rd__perf_hooks_end(); /* the last break's loads */
    workNote(r);          /* its CPU-side counts are final here, its GPU times come later */
    rd__change_picture(); /* the first one after a display change: its line */
    r->totalMs = rd__now_ms() - s_t0 + r->interpMs;
    r->pipelineCreates = rd__stats_here()->pipelineCreates - s_pipelineCreates;
    r->a1xDraws = g_rd.above1xDraws - s_a1xDraws;
    rd__uber_perf_note(r); /* the pipeline cache by family (the 10 s summary) */
    if (g_rd.hasDevice) {
        RhiStats s;
        rhi_get_stats(&s);
#define D(field) (uint32_t)(s.field - s_last.field)
        r->buffersCreated = D(buffersCreated);
        r->buffersDestroyed = D(buffersDestroyed);
        r->texturesCreated = D(texturesCreated);
        r->texturesDestroyed = D(texturesDestroyed);
        r->memoryAllocs = D(memoryAllocs);
        r->memoryFrees = D(memoryFrees);
        r->bindGroups = D(bindGroups);
        r->pipelineBinds = D(pipelineBinds);
        r->dynamicSets = D(dynamicSets);
        r->blendEqOffSets = D(blendEqOffSets);
        r->dualLeftovers = D(dualLeftovers);
        r->bindGroupBinds = D(bindGroupBinds);
        r->bindGroupCalls = D(bindGroupCalls);
        r->bindGroupOffsetBinds = D(bindGroupOffsetBinds);
        r->pipelineBindsSkipped = D(pipelineBindsSkipped);
        r->bindGroupBindsSkipped = D(bindGroupBindsSkipped);
        r->stateSetsSkipped = D(stateSetsSkipped);
        r->draws = D(draws);
        r->renderPasses = D(renderPasses);
        r->barriers = D(barriers);
        r->copies = D(copies);
        r->dispatches = D(dispatches);
        r->passObjects = D(passObjects);
        r->fenceWaits = D(fenceWaits);
        r->waitIdles = D(waitIdles);
        r->readbacks = D(readbacks);
        r->submits = D(submits);
#undef D
        qLock();
        for (int k = 0; k < 2; k++) {
            for (int i = 0; i < RHI_HOLD_SITES; i++) {
                s_holdAcc[k][i] += s.holdSites[k][i] - s_last.holdSites[k][i];
            }
        }
        s_holdReplays++;
        qUnlock();
        r->fenceWaitMs = (double)(s.fenceWaitNs - s_last.fenceWaitNs) / 1e6;
        r->backendWriteBytes = s.uploadWriteBytes - s_last.uploadWriteBytes;
        r->colorLoadBytes = s.passColorLoadBytes - s_last.passColorLoadBytes;
        r->colorStoreBytes = s.passColorStoreBytes - s_last.passColorStoreBytes;
        r->depthLoadBytes = s.passDepthLoadBytes - s_last.passDepthLoadBytes;
        r->depthStoreBytes = s.passDepthStoreBytes - s_last.passDepthStoreBytes;
        r->clearBytes = s.passClearBytes - s_last.passClearBytes;
        r->passTexels = s.passPixels - s_last.passPixels;
        r->copyBytes = s.copyTextureBytes - s_last.copyTextureBytes;
        r->passUntracked = (uint32_t)(s.passUntracked - s_last.passUntracked);
        if (r->walkMs > WALK_SLOW_MS) {
            walkBreakdown(r);
        }
        rd__drv_note(&s, &s_last); /* the driver's recording time (rd_drv_share.h) */
        s_last = s;
    }
    s_inLists = false;
    const uint32_t slot = rhi_frame_slot();
    if (s_pendingValid[slot]) {
        s_pending[slot].passTimed = 0; /* its pieces are dropped with its times */
        push(&s_pending[slot]);        /* its timestamps never came: queued without */
    }
    r->gpuPostPartial = (uint8_t)s_postPartial;
    r->passTimed = (uint8_t)(s_passOn && s_passRec.count > 0);
    r->passCount = (uint16_t)(r->passTimed ? s_passRec.count : 0u);
    if (r->passTimed) {
        PassTable *t = &s_passPending[slot];
        t->replay = s_passRec.replay;
        t->count = s_passRec.count;
        t->closed = s_passRec.closed;
        memcpy(t->pass, s_passRec.pass, (size_t)s_passRec.count * sizeof(s_passRec.pass[0]));
    }
    s_passOn = false;
    rareEnd(slot);
    rd__list_draws_replay_end(); /* its lists' draws by entry (rd_list_draws.h) */
    s_pending[slot] = *r;
    s_pendingStamps[slot] = s_stamps;
    memcpy(s_pendingOrd[slot], s_ord, s_ordN);
    s_pendingOrdN[slot] = s_ordN;
    s_pendingCounter[slot] = g_rd.replayCounter;
    /* the notes up to the replay before's end (rd_perf_idle) */
    s_pendingNotes[slot] = s_endNotes;
    s_endNotes = __atomic_load_n(&s_idleNotes, __ATOMIC_ACQUIRE);
    s_pendingValid[slot] = true;
}

/* Whether this replay's stamps ask for their issue times (rhi.h
   RHI_TIMESTAMP_ISSUE_TIME: the busy clock): one timed pass by pass, and a
   picture of the sprite check's trial, which sets the render thread's time
   against the GPU's (rd_zc_judge.h), once the driver has shown that it has
   such a clock */
static bool issueTimes(void)
{
    return s_passOn || (g_rdPerf.zcTrial != 0u && s_busyClock);
}

/* timestamp index, ending a stretch of effect s_post.  The effects' own
   (index RD_PERF_TS_COUNT and above) leave the barriers held back by the
   backend where they are, so the replay records the barriers it would
   without them */
static void stamp(RhiCommandList cl, uint32_t index)
{
    if (!g_rd.hasDevice || index >= RD_PERF_TS_PASS0 || (s_stamps.written & (1u << index))) {
        return;
    }
    /* [dev] perf_list_stamps = false: only the stamps written outside every
       render pass (the replay's start, the pre-pass's, the lists' start, the
       present's end; not the present's list's start, whose stretch would
       then hold the lists: the display wait reads 0), for the A/B of what a stamp inside an open pass costs
       a tile-based GPU (one that ends the pass there and begins it again) */
    if (s_noListStamps && index != RD_PERF_TS_BEGIN && index != RD_PERF_TS_LISTS &&
        index != RD_PERF_TS_PREPASS && index != RD_PERF_TS_LATE && index != RD_PERF_TS_PRESENT) {
        return;
    }
    /* each stamp's issue time too, for the busy clock (rhi.h
       RHI_TIMESTAMP_ISSUE_TIME: it may hold the CPU on OpenGL, so not in
       every replay) */
    if (s_stamps.count == 0u) {
        s_stamps.issue = issueTimes(); /* one word a replay: all of its stamps or none */
    }
    const uint32_t issue = s_stamps.issue ? RHI_TIMESTAMP_ISSUE_TIME : 0u;
    rhi_cmd_write_timestamp(
        cl, (index >= RD_PERF_TS_COUNT ? index | RHI_TIMESTAMP_KEEP_BARRIERS : index) | issue);
    s_stamps.written |= 1u << index;
    s_stamps.order[s_stamps.count++] = (uint8_t)index;
    ordAdd(index);
    s_stamps.post[index] = (int8_t)s_post;
}

/* The VU pre-pass's end at the compute stage (rd_internal.h
   RD_PERF_TS_PREPASS_STAGE), with the stamp that ends the pre-pass and just
   before it: Vulkan under the narrow barrier scopes (rhi.h
   RhiLimits.wideBarriers false: where the record may run beside the picture
   before's fragment work; under the wide ones, every Mali and Adreno, the
   lists stay as they were), the pre-pass on, its record by compute and some
   of it dispatched this replay, its start stamped.  The barriers held back
   stay held back (the list's barriers are those of a list without it) and it
   joins no order: a timestamp orders no work, so the picture and the GPU's
   order are the same with it */
static void stageStamp(RhiCommandList cl)
{
    if (!g_rd.hasDevice || s_stamps.stage || !(s_stamps.written & (1u << RD_PERF_TS_PREPASS)) ||
        rhi_backend() != RHI_BACKEND_VULKAN || rhi_limits()->wideBarriers || !rd_vu_prepass_on() ||
        !rd__vu_record_compute() || g_rdPerf.vuPrePasses == 0) {
        /* (a pre-pass that dispatched nothing: its stamp would end nothing) */
        return;
    }
    rhi_cmd_write_timestamp(cl, RD_PERF_TS_PREPASS_STAGE | RHI_TIMESTAMP_KEEP_BARRIERS |
                                    RHI_TIMESTAMP_COMPUTE_STAGE);
    s_stamps.stage = true;
}

void rd__perf_stamp(RhiCommandList cl, uint32_t index)
{
    if (index == RD_PERF_TS_BEGIN) {
        rd_cpu_mark_begin(RD_CPU_UB_COMMANDS); /* rhi_begin_commands, before (rd_cpu_phase.h) */
    }
    if (index == RD_PERF_TS_LATE || index == RD_PERF_TS_LISTS) {
        stageStamp(cl); /* the pre-pass's end */
    }
    stamp(cl, index);
    if (index == RD_PERF_TS_BEGIN) {
        rd_cpu_mark_begin(RD_CPU_UB_STAMP);
    }
    s_post = -1;
    if (index >= RD_PERF_TS_LIST0 && index < RD_PERF_TS_LIST0 + RD_LIST_COUNT) {
        /* the list's CPU time: from the lists' start or the list before */
        const double now = rd__now_ms();
        g_rdPerf.walkListMs[index - RD_PERF_TS_LIST0] = now - s_listMs0;
        s_listMs0 = now;
    }
    if (index == RD_PERF_TS_PREPASS) {
        /* the walk starts: the vertex pre-pass, then the lists */
        s_walkPipeMs = s_walkEndPipeMs = rd__pipeline_create_ms();
        s_walkPipes = s_walkEndPipes = rd__stats_here()->pipelineCreates;
        if (g_rd.hasDevice) {
            rhi_get_stats(&s_walkStats);
            if (s_walkStats.slowCallTake) {
                (void)s_walkStats.slowCallTake(NULL, 0); /* the walk's own from here */
            }
            s_walkEndStats = s_walkStats;
        }
    } else if (index == RD_PERF_TS_LISTS) {
        s_listMs0 = rd__now_ms(); /* list 0's CPU time starts */
        s_inLists = true;
    } else if (index == RD_PERF_TS_LIST0 + RD_LIST_COUNT - 1) {
        s_inLists = false; /* the last list done: the present's draws follow */
    }
}

void rd__perf_walk_end(void)
{
    s_walkEndPipeMs = rd__pipeline_create_ms();
    s_walkEndPipes = rd__stats_here()->pipelineCreates;
    if (g_rd.hasDevice) {
        rhi_get_stats(&s_walkEndStats);
    }
}

void rd__perf_post(RhiCommandList cl, int post)
{
#ifdef ICO_IOS
    return; /* Automatic resolution needs frame timings, not per-effect timestamps. */
#endif
    if (post == s_post || !g_rd.hasDevice) {
        return;
    }
    if (s_nextTs >= RD_PERF_TS_PASS0) {
        s_postPartial = true;
        return;
    }
    stamp(cl, s_nextTs++);
    s_post = post;
}

/* ------------------------------------------------- the pieces as text
 * The window's ico-pc-passes.csv (rd_perf_pass_csv_*) and its 10 s
 * summary (rd_perf_pass_agg_*, rd_perf_pass_kinds_text); pure: no device,
 * no renderer state (rd_perf_test's text checks). */
int rd_perf_pass_csv_header(char *buf, size_t n)
{
    return snprintf(buf, n,
                    "replay,frame,pass,kind,list,effect,target,width,height,draws,pipeline_binds,"
                    "gpu_us,cpu_us\n");
}

int rd_perf_pass_csv_line(uint32_t replay, uint32_t frame, uint32_t index, const RdPerfPass *p,
                          char *buf, size_t n)
{
    return snprintf(buf, n, "%u,%u,%u,%s,%d,%s,%s,%u,%u,%u,%u,%.1f,%.1f\n", replay, frame, index,
                    rd_perf_pass_kind_name(p->kind), (int)p->list, rd_perf_post_name(p->post),
                    rd_perf_target_name(p->target), (unsigned)p->w, (unsigned)p->h, p->draws,
                    p->pipelineBinds, (double)p->gpuUs, (double)p->cpuUs);
}

/* a piece under this GPU time counts as small (the tilers' fixed cost of a
   render pass is about 0.05 to 0.15 ms) */
#define RD_PERF_PASS_SMALL_US 50.0f

void rd_perf_pass_agg_reset(RdPerfPassAgg *a)
{
    memset(a, 0, sizeof(*a));
}

void rd_perf_pass_agg_add(RdPerfPassAgg *a, const RdPerfPass *p, uint32_t n)
{
    a->replays++;
    uint32_t full = 0; /* the replay's largest render pass */
    for (uint32_t k = 0; k < n; k++) {
        const uint32_t ar = (uint32_t)p[k].w * p[k].h;
        full = p[k].kind == RD_PERF_PASS_RENDER && ar > full ? ar : full;
    }
    RdPerfPassAggEntry *last = NULL; /* the entry of the piece before */
    for (uint32_t k = 0; k < n; k++) {
        const RdPerfPass *q = &p[k];
        const double ms = q->gpuUs >= 0.0f ? (double)q->gpuUs / 1e3 : 0.0;
        const bool wait = q->kind == RD_PERF_PASS_WAIT; /* no pass: its time only */
        a->passes += wait ? 0u : 1u;
        a->gpuMs += ms;
        a->entryBinds += q->entryBinds;
        a->entrySkipped += q->entrySkipped;
        if (!wait && q->gpuUs >= 0.0f && q->gpuUs < RD_PERF_PASS_SMALL_US) {
            a->small++;
            a->smallMs += ms;
        }
        RdPerfPassAggEntry *e = NULL;
        for (uint32_t i = 0; i < a->count; i++) {
            RdPerfPassAggEntry *c = &a->e[i];
            if (c->kind == q->kind && c->target == q->target && c->list == q->list &&
                c->post == q->post && c->w == q->w && c->h == q->h) {
                e = c;
                break;
            }
        }
        if (!e) {
            if (a->count == RD_PERF_PASS_AGG_MAX) {
                a->dropped++;
                last = NULL;
                continue;
            }
            e = &a->e[a->count++];
            memset(e, 0, sizeof(*e));
            e->kind = q->kind;
            e->target = q->target;
            e->list = q->list;
            e->post = q->post;
            e->w = q->w;
            e->h = q->h;
        }
        e->passes++;
        e->draws += q->draws;
        e->gpuMs += ms;
        e->cpuMs += (double)q->cpuUs / 1e3;
        if (k > 0 && last != e) {
            const RdPerfPass *b = &p[k - 1];
            e->prevKind = b->kind;
            e->prevTarget = b->target;
            e->prevList = b->list;
            e->prevPost = b->post;
            e->prevW = b->w;
            e->prevH = b->h;
            e->prevN++;
            e->prevFull +=
                b->kind == RD_PERF_PASS_RENDER && full != 0 && (uint32_t)b->w * b->h == full;
        }
        last = e;
        if (q->busyValid) {
            e->busyMs += (double)q->gpuBusyUs / 1e3;
            e->busyN++;
            a->busyMs += (double)q->gpuBusyUs / 1e3;
            a->busySpanMs += ms;
        }
    }
}

int rd_perf_pass_agg_text(const RdPerfPassAgg *a, unsigned top, char *buf, size_t n)
{
    return rd_perf_pass_agg_text_ex(a, top, false, false, buf, n);
}

int rd_perf_pass_agg_text_ex(const RdPerfPassAgg *a, unsigned top, bool tiler, bool before,
                             char *buf, size_t n)
{
    if (n == 0) {
        return 0;
    }
    buf[0] = '\0';
    if (a->replays == 0) {
        return snprintf(buf, n, "no replay timed");
    }
    const double r = (double)a->replays;
    /* a tile-based GPU: the uploads' entry joins list 0's largest (a copy;
       the entries' own sums stay for rd_perf_pass_agg_mean) */
    static RdPerfPassAggEntry ent[RD_PERF_PASS_AGG_MAX];
    const uint32_t count = a->count;
    memcpy(ent, a->e, (size_t)count * sizeof(ent[0]));
    bool used[RD_PERF_PASS_AGG_MAX];
    memset(used, 0, sizeof(used));
    int joined = -1;
    if (tiler) {
        int up = -1;
        for (uint32_t i = 0; i < count; i++) {
            if (ent[i].kind == RD_PERF_PASS_UPLOAD) {
                up = (int)i;
            } else if (ent[i].kind == RD_PERF_PASS_RENDER && ent[i].list == 0 && ent[i].post < 0 &&
                       ent[i].target != RD_PERF_TARGET_SHADOW_COUNT &&
                       (joined < 0 || ent[i].gpuMs > ent[joined].gpuMs)) {
                joined = (int)i;
            }
        }
        if (up >= 0 && joined >= 0) {
            ent[joined].gpuMs += ent[up].gpuMs;
            ent[joined].passes += ent[up].passes;
            ent[joined].busyMs += ent[up].busyMs;
            ent[joined].prevKind = ent[up].prevKind; /* what came before the stretch */
            ent[joined].prevTarget = ent[up].prevTarget;
            ent[joined].prevList = ent[up].prevList;
            ent[joined].prevPost = ent[up].prevPost;
            ent[joined].prevW = ent[up].prevW;
            ent[joined].prevH = ent[up].prevH;
            ent[joined].prevN = ent[up].prevN;
            ent[joined].prevFull = ent[up].prevFull;
            used[up] = true; /* not listed on its own */
        } else {
            joined = -1;
        }
    }
    size_t at = 0;
    unsigned shown = 0;
    for (; shown < top && shown < count; shown++) {
        int best = -1;
        for (uint32_t i = 0; i < count; i++) {
            if (!used[i] && (best < 0 || ent[i].gpuMs > ent[best].gpuMs)) {
                best = (int)i;
            }
        }
        if (best < 0) {
            break;
        }
        used[best] = true;
        const RdPerfPassAggEntry *e = &ent[best];
        /* with its target: the shadow count's label is "shadow" (rd_perf_pass_label) */
        const RdPerfPass lp = {
            .kind = e->kind, .target = e->target, .list = e->list, .post = e->post};
        char label[40], passes[32] = "";
        if (best == joined) {
            snprintf(label, sizeof(label), "before list 0 + list 0");
        } else {
            rd_perf_pass_label(&lp, label, sizeof(label));
        }
        const double pr = (double)e->passes / r;
        if (pr < 0.95 || pr > 1.05) {
            snprintf(passes, sizeof(passes), " %.1f passes", pr);
        }
        char busy[32] = "", draws[32] = "";
        if (e->busyN) {
            snprintf(busy, sizeof(busy), " (busy %.2f)", e->busyMs / r);
        }
        if (e->kind != RD_PERF_PASS_WAIT) {
            /* the display wait: "display wait window 1280x720 38.40 ms" */
            snprintf(draws, sizeof(draws), " %.0f draws", (double)e->draws / r);
        }
        char after[160] = "";
        if (before && e->prevN) {
            const RdPerfPass bp = {.kind = e->prevKind,
                                   .target = e->prevTarget,
                                   .list = e->prevList,
                                   .post = e->prevPost};
            char bl[32];
            rd_perf_pass_label(&bp, bl, sizeof(bl));
            snprintf(
                after, sizeof(after),
                " after %s %s %ux%u (the last seen; the piece before was full size in %llu of %llu)",
                bl, rd_perf_target_name(e->prevTarget), (unsigned)e->prevW, (unsigned)e->prevH,
                (unsigned long long)e->prevFull, (unsigned long long)e->prevN);
        }
        const int w = snprintf(buf + at, n - at, "%s%s %s %ux%u%s%s %.2f ms%s%s", shown ? ", " : "",
                               label, rd_perf_target_name(e->target), (unsigned)e->w,
                               (unsigned)e->h, passes, draws, e->gpuMs / r, busy, after);
        if (w < 0 || (size_t)w >= n - at) {
            at = n - 1;
            break;
        }
        at += (size_t)w;
    }
    if (at + 1 < n) {
        /* OpenGL: the timed replays' busy time beside the span of the same
           pieces (the span also counts the GPU's waits for the CPU) */
        char busy[160] = "";
        int b = 0;
        if (a->entryBinds) {
            /* OpenGL: the groups' entries whose binding point already held
               them (gl_cmd.c gl_bind_groups skips their binds) */
            b = snprintf(busy, sizeof(busy),
                         "; group entries %.0f a timed replay, %.0f already bound",
                         (double)a->entryBinds / r, (double)a->entrySkipped / r);
        }
        if (a->busySpanMs > 0.0 && b >= 0 && (size_t)b < sizeof(busy)) {
            snprintf(busy + b, sizeof(busy) - (size_t)b,
                     "; GPU busy %.2f ms, span %.2f ms a timed replay", a->busyMs / r,
                     a->busySpanMs / r);
        }
        snprintf(buf + at, n - at,
                 " (%u of %.1f passes a replay, %u timed replays; passes under 0.05 ms: %.1f a "
                 "replay, %.2f ms%s)",
                 shown, (double)a->passes / r, a->replays, (double)a->small / r, a->smallMs / r,
                 busy);
    }
    return (int)strlen(buf);
}

bool rd_perf_pass_agg_mean(const RdPerfPassAgg *a, const RdPerfPass *p, double *ms)
{
    for (uint32_t i = 0; i < a->count; i++) {
        const RdPerfPassAggEntry *c = &a->e[i];
        if (c->kind == p->kind && c->target == p->target && c->list == p->list &&
            c->post == p->post && c->w == p->w && c->h == p->h && c->passes != 0) {
            *ms = c->gpuMs / (double)c->passes;
            return true;
        }
    }
    return false;
}

int rd_perf_pass_grow_text(const RdPerfPassAgg *a, const RdPerfPass *p, uint32_t count,
                           uint32_t replay, double presentMs, int gpuValid, double gpuMs,
                           double blockGpuMs, unsigned top, char *buf, size_t n)
{
    if (n == 0) {
        return 0;
    }
    buf[0] = '\0';
    if (count > RD_PERF_PASS_MAX) {
        count = RD_PERF_PASS_MAX;
    }
    char gpu[96];
    if (!gpuValid) {
        snprintf(gpu, sizeof(gpu), "GPU not timed");
    } else if (blockGpuMs < 0.0) {
        snprintf(gpu, sizeof(gpu), "GPU %.1f ms, the block's first", gpuMs);
    } else {
        snprintf(gpu, sizeof(gpu), "GPU %.1f ms against the block's %.1f", gpuMs, blockGpuMs);
    }
    size_t at = 0;
    int w = snprintf(buf, n, "stalled replay %u (present %.0f ms, %s): ", replay, presentMs, gpu);
#define ADD(...)                                                                                   \
    do {                                                                                           \
        if (w < 0 || (size_t)w >= n - at) {                                                        \
            return (int)strlen(buf);                                                               \
        }                                                                                          \
        at += (size_t)w;                                                                           \
        w = snprintf(buf + at, n - at, __VA_ARGS__);                                               \
    } while (0)
    /* The display wait apart (RD_PERF_PASS_WAIT: the present's own list
       alone waits for the window's image, rd_submit.c): a stall there is
       the display holding the image, not a slow GPU.  A record without
       one (a replay that did not present, or one from before the present
       had a list of its own) keeps the first render pass apart instead:
       the acquire's wait (COLOR_ATTACHMENT_OUTPUT) landed inside its
       stamps.  The other timed pieces summed against their block means */
    int first = -1;
    bool waitPiece = false;
    for (uint32_t i = 0; i < count; i++) {
        if (p[i].kind == RD_PERF_PASS_WAIT && p[i].gpuUs >= 0.0f) {
            first = (int)i;
            waitPiece = true;
            break;
        }
    }
    for (uint32_t i = 0; first < 0 && i < count; i++) {
        if (p[i].kind == RD_PERF_PASS_RENDER && p[i].gpuUs >= 0.0f) {
            first = (int)i;
        }
    }
    if (first >= 0) {
        double m, otherMs = 0.0, otherMean = 0.0;
        unsigned others = 0;
        char fm[48] = "", om[40] = "";
        for (uint32_t i = 0; i < count; i++) {
            if ((int)i == first || p[i].gpuUs < 0.0f) {
                continue;
            }
            others++;
            otherMs += (double)p[i].gpuUs / 1e3;
            if (rd_perf_pass_agg_mean(a, &p[i], &m)) {
                otherMean += m;
            }
        }
        const bool mean = a->replays != 0 && rd_perf_pass_agg_mean(a, &p[first], &m);
        if (waitPiece) {
            if (mean) {
                snprintf(fm, sizeof(fm), " (the block's %.1f)", m);
            }
            ADD("the display wait %.1f ms%s", (double)p[first].gpuUs / 1e3, fm);
        } else {
            if (mean) {
                snprintf(fm, sizeof(fm), "the block's %.1f: ", m);
            }
            ADD("the first pass %.1f ms (%sit waits for the display's image)",
                (double)p[first].gpuUs / 1e3, fm);
        }
        if (a->replays != 0) {
            snprintf(om, sizeof(om), " (the block's %.1f)", otherMean);
        }
        if (others) {
            ADD(", the other %u timed passes %.1f ms%s", others, otherMs, om);
        }
        ADD("; ");
    }
    /* the most expensive pieces, each with the block's mean of one like it */
    bool used[RD_PERF_PASS_MAX];
    memset(used, 0, sizeof(used));
    for (unsigned k = 0; k < top; k++) {
        int best = -1;
        for (uint32_t i = 0; i < count; i++) {
            if (!used[i] && p[i].gpuUs >= 0.0f && (best < 0 || p[i].gpuUs > p[best].gpuUs)) {
                best = (int)i;
            }
        }
        if (best < 0) {
            break;
        }
        used[best] = true;
        const RdPerfPass *q = &p[best];
        char label[32], mean[40] = "";
        double m;
        rd_perf_pass_label(q, label, sizeof(label));
        if (a->replays != 0) {
            if (rd_perf_pass_agg_mean(a, q, &m)) {
                snprintf(mean, sizeof(mean), " (the block's %.1f)", m);
            } else {
                snprintf(mean, sizeof(mean), " (new to the block)");
            }
        }
        ADD("%s%s %s %ux%u %.1f ms%s", k ? ", " : "", label, rd_perf_target_name(q->target),
            (unsigned)q->w, (unsigned)q->h, (double)q->gpuUs / 1e3, mean);
    }
    if (a->replays == 0) {
        ADD("; no timed replay in the block before it to compare");
        ADD("%s", "");
        return (int)strlen(buf);
    }
    /* the pieces against their block means */
    unsigned compared = 0, over = 0, small = 0, fresh = 0, untimed = 0;
    double restMax = 0.0;
    for (uint32_t i = 0; i < count; i++) {
        double m;
        if (p[i].gpuUs < 0.0f) {
            untimed++;
        } else if (!rd_perf_pass_agg_mean(a, &p[i], &m)) {
            fresh++;
        } else if (m * 1e3 < (double)RD_PERF_PASS_SMALL_US) {
            small++;
        } else {
            const double ratio = (double)p[i].gpuUs / 1e3 / m;
            compared++;
            if (ratio > 2.0) {
                over++;
            } else if (ratio > restMax) {
                restMax = ratio;
            }
        }
    }
    ADD("; %u of %u passes over 2x their block mean", over, compared);
    if (over < compared) {
        ADD(", the rest within %.1fx", restMax);
    }
    if (small) {
        ADD("; %u under 0.05 ms left out", small);
    }
    if (fresh) {
        ADD("; %u new to the block", fresh);
    }
    if (untimed) {
        ADD("; %u not timed", untimed);
    }
    ADD(" (%u timed replays in the block so far)", a->replays);
    ADD("%s", "");
#undef ADD
    return (int)strlen(buf);
}

bool rd_perf_passes_arm_backend(int kind, bool presentSplit)
{
    /* Vulkan (MoltenVK's too): its stamps are written by the GPU and the
       record carries the present split the stall lines are for.  OpenGL
       reads each armed stamp's issue time with glGetInteger64v, which may
       hold the CPU (rhi.h RHI_TIMESTAMP_ISSUE_TIME): never there, nor on
       Direct3D, which has no split either */
    return presentSplit && (kind == RHI_BACKEND_VULKAN || kind == RHI_BACKEND_METAL);
}

int rd_perf_passes_arm_text(uint32_t replay, double presentMs, const char *backend, char *buf,
                            size_t n)
{
    return snprintf(buf, n,
                    "every replay timed pass by pass from here on %s (a present blocked %.0f ms "
                    "at replay %u): the next stalled replay's passes are compared with the block's "
                    "(then one replay every 250 ms again, or after 3 blocks with no present "
                    "blocking)",
                    backend ? backend : "?", presentMs, replay);
}

int rd_perf_pass_kinds_text(const double kinds[RD_PERF_PASS_KIND_COUNT],
                            const double effects[RD_PERF_POST_COUNT], double replays, char *buf,
                            size_t n)
{
    const double r = replays > 0.0 ? replays : 1.0;
    double all = 0.0, fx = 0.0;
    for (int k = 0; k < RD_PERF_PASS_KIND_COUNT; k++) {
        all += k != RD_PERF_PASS_WAIT ? kinds[k] : 0.0; /* the display wait is no pass */
    }
    for (int p = 0; p < RD_PERF_POST_COUNT; p++) {
        fx += effects[p];
    }
    if (n == 0) {
        return 0;
    }
    size_t at = 0;
    int w = snprintf(buf, n, "%.1f: render passes %.1f (lists %.1f", all / r,
                     kinds[RD_PERF_PASS_RENDER] / r, (kinds[RD_PERF_PASS_RENDER] - fx) / r);
#define ADD(...)                                                                                   \
    do {                                                                                           \
        if (w < 0 || (size_t)w >= n - at) {                                                        \
            return (int)strlen(buf);                                                               \
        }                                                                                          \
        at += (size_t)w;                                                                           \
        w = snprintf(buf + at, n - at, __VA_ARGS__);                                               \
    } while (0)
    for (int p = 0; p < RD_PERF_POST_COUNT; p++) {
        if (effects[p] > 0.0) {
            ADD(", %s %.1f", rd_perf_post_name(p), effects[p] / r);
        }
    }
    ADD(")");
    for (int k = 0; k < RD_PERF_PASS_KIND_COUNT; k++) {
        if (k != RD_PERF_PASS_RENDER && k != RD_PERF_PASS_WAIT && kinds[k] > 0.0) {
            ADD(", %s %.1f", rd_perf_pass_kind_display(k, tiler_names()), kinds[k] / r);
        }
    }
#undef ADD
    return (int)strlen(buf);
}

/* the first and the last start (rd's ms clock) of the replays the backend's
 * bytes were summed over (rd_perf_pop); startMs below 0 begins a window */
static double s_backendFirstMs = -1.0, s_backendLastMs;

static void rd__perf_backend_span(double startMs)
{
    if (startMs < 0.0) {
        s_backendFirstMs = -1.0;
        return;
    }
    if (s_backendFirstMs < 0.0) {
        s_backendFirstMs = startMs;
    }
    s_backendLastMs = startMs;
}

/* bytes a second: a replay's mean times the replays a second between the
 * first start and the last (0 with fewer than two replays) */
static double rd__perf_backend_rate(uint64_t bytes, uint32_t replays)
{
    const double spanMs = s_backendLastMs - s_backendFirstMs;
    if (replays < 2u || s_backendFirstMs < 0.0 || spanMs <= 0.0) {
        return 0.0;
    }
    return (double)bytes / replays * ((double)(replays - 1u) * 1000.0 / spanMs);
}

/* ---------------------------------------- the pieces' stamps (the tests) */

static RdPerfPassStamps s_passOutStamps;

static void passOutStamps(const RdPerfPassStamps *st)
{
    s_passOutStamps = *st;
}

bool rd__perf_passes_stamps(RdPerfPassStamps *out)
{
    qLock();
    *out = s_passOutStamps;
    qUnlock();
    return out->piecesBeginNs != 0 && out->piecesEndNs != 0 && out->recordBeginNs != 0;
}
