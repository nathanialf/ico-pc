/*
 * port/render/rd_bench_run.c
 *
 * The rc-only bench's loop over one kept frame (rd_bench_run.h).
 */
#include "rd_vu_pp_rows.h" /* PREPASS: its rows offered first where ROWS names them */
#include "rd_try_rows.h"   /* TRYREV: its rows first where ROWS names them */
#include "rd_bench_run.h"

#include "../platform/bench_rows.h" /* the host's choice of rows */
#include "rd_bench.h"
#include "rd_bench_why.h"
#include "rd_cost_split.h"   /* the baseline's traffic by piece */
#include "rd_date_cut.h"     /* the base replay's DATE snapshot copies */
#include "rd_gpuclock.h"     /* the calibration pass, the GPU clock's files */
#include "rd_live_held.h"    /* the picture check's history written back */
#include "rd_native.h"       /* the native draw's gate (the gated candidate) */
#include "rd_pass_order.h"   /* the baseline's pieces in their order */
#include "rd_nodiscard.h"    /* rd__pipeline_twin_tick (the priming's background pipelines) */
#include "rd_shadow_count.h" /* the count's form held for the run */
#include "rd_vfetch_rows.h"  /* the vertex fetch rows ranked */
#if ICO_DIAG179
#include "../platform/diag179_plan.h" /* IcoD179Res */
#include "rd_ab_run.h"                /* the judge's forced subject */
#include "rd_fastps.h"                /* the subjects' run lines */
#include "rd_onepass.h"
#include "rd_lamps.h" /* the lamps' 4-sample pass (the carry held on) */
#include "rd_vu_zero.h"
#include "rd_passring.h"
#include "rd_read_site.h" /* rd_read_display_here */
#include "rd_vis.h"       /* the occlusion test's mode */
#include "rhi_native.h"   /* the breadcrumbs */
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ROWS names any of TRYREV's rows (rd_try_rows.h): any one named offers them first */
static bool trNamed(const IcoBenchRows *rows)
{
    for (int k = 0; rows && k < RD_TR_ROWS; k++) {
        if (ico_bench_rows_offer(rows, rd__tr_name(k), ICO_BENCH_FAM_ADRENO)) {
            return true;
        }
    }
    return false;
}

/* PREPASS's rows named by ROWS (rd_vu_pp_rows.h: offered first) */
static bool ppNamed(const IcoBenchRows *rows)
{
    for (int k = 0; rows && k < RD_PPR_COUNT; k++) {
        if (ico_bench_rows_offer(rows, rd__ppr_name(k), 0u)) { /* by name alone */
            return true;
        }
    }
    return false;
}

static IcoBenchRun s_run;
static IcoBenchResult s_res[ICO_BENCH_VARIANTS];
static RdBenchVariant s_var[ICO_BENCH_VARIANTS];

/* each variant's timed records as bench_run_collect() met them and why one was left
   out (a pipeline made in its replay, its picture not presented, no picture
   time): the line under a row with no timed replay kept (emit), so a log
   says which of them took the row's every sample, or that no timed record
   came back at all (CI's asan and arm64 runs of rd_aura_cost_ab and
   rd_cost_split_ab: "the shadow levels at the scene's scale above the cap"
   had none, and the log could not say why) */
static struct {
    uint16_t timed, pipe, unshown, nopic;
    uint32_t made; /* the pipelines its left-out replays made */
} s_kept[ICO_BENCH_VARIANTS];

/* the replays posted in the frame's run: the block and timed place of each
   (-1: untimed: a variant's warm-ups, at most 1 + RD_BENCH_WARM_MORE), and
   when it was posted */
#define SEQ_MAX                                                                                    \
    (ICO_BENCH_BLOCKS * (ICO_BENCH_W + ICO_BENCH_K_MAX) + 6 * ICO_BENCH_VARIANTS +                 \
     2 * ICO_BENCH_PIC_ROUNDS_MAX * ICO_BENCH_VARIANTS + 64)

static struct {
    int16_t block;
    int8_t timed;
} s_seq[SEQ_MAX];

static double s_postMs[SEQ_MAX];
/* the GPU's clock (MHz, 0 not read) and busy percentage (-1 not read) when
   each replay was posted (rd_gpuclock.h rd_gpuclock_sample) */
static int16_t s_postMhz[SEQ_MAX], s_postBusy[SEQ_MAX];
static int s_posted, s_popped, s_prevQ;
static double s_prevStart;
/* the last replay before the frame's run (rd_perf_last_replay_work): a
   record of a replay up to it is not one of the run's, though it carries the
   bench's frame number.  A record is queued only when its frame slot comes
   round again (rd_perf.c rd__perf_collect_gpu), so the replays of the bench
   frame just before the run (the tool's two pictures before the bench,
   rd_bench_tool) were still pending when the run emptied the queue: popped
   by its first collect, they took the first two places, and every record of
   the run after them sat one block of the tool's two replays late (each
   row's line held the row before it's passes and draws; the host check:
   floor E's 27 passes were floor D's, the plain row without dual-source
   blending's 674 draws the baseline's, the crack fill off's one timed replay
   the shadow levels row's, with its pipelines made) */
static uint32_t s_replayBefore;

/* the picture check (bench_pic.h): each variant's tally, the reference and
   the picture read now, the kept frame being run (rd_bench_run_kept) */
static IcoBenchPicTally s_tally[ICO_BENCH_VARIANTS];
static uint8_t *s_ref, *s_cur;
static void heldOut(const RdBenchRunCb *cb);
static size_t s_picCap;
static const RdBenchKept *s_keptNow;

static struct {
    int ran, rounds, exact;
    uint32_t w, h;
    uint64_t refHash;
    const char *why; /* not run: why */
} s_pic;

/* the bench's records (its frame's number) in replay order, each made the
   sample of its replay */
/* the frame's baseline replays timed piece by piece (rd_pass_order.h), reset at its start */
static RdPassOrder s_order;

static void bench_run_collect(const RdBenchFrame *b)
{
    RdPerfRecord r;
    while (rd_perf_pop(&r)) {
        if (r.frame != b->f.number || r.replay <= s_replayBefore || s_popped >= s_posted) {
            continue; /* the game's own replays, or the frame's before its run */
        }
        const int q = s_popped++;
        double pic = -1.0;
        if (q > 0 && s_prevQ == q - 1 && s_prevStart > 0.0 && r.startMs > s_prevStart) {
            pic = r.startMs - s_prevStart;
        } else if (q > 0) {
            pic = s_postMs[q] - s_postMs[q - 1]; /* no start in the record: the posts' */
        }
        s_prevQ = q;
        s_prevStart = r.startMs;
        const int blk = s_seq[q].block, j = s_seq[q].timed;
        if (r.passTimed && blk >= 0 && blk < s_run.nBlocks && s_run.block[blk].variant == 0 &&
            r.pipelineCreates == 0) {
            /* a baseline replay timed piece by piece (one every 250 ms, rd_perf.c): its pieces
               into the frame's table (rd_pass_order.h) */
            const RdPerfPass *pp;
            const uint32_t pn = rd_perf_passes_of(r.replay, &pp);
            rd_pass_order_add(&s_order, pp, pn, r.gpuValid ? r.gpuMs : -1.0);
        }
        if (blk < 0 || j < 0 || blk >= s_run.nBlocks || j >= ICO_BENCH_K_MAX) {
            continue;
        }
        IcoBenchSample *s = &s_run.s[blk][j];
        memset(s, 0, sizeof(*s));
        s->pictureMs = (float)pic;
        s->gpuValid = r.gpuValid;
        s->gpuMs = (float)r.gpuMs;
        s->waitMs = (float)r.waitMs;
        s->passes = r.renderPasses;
        s->draws = r.draws;
        s->tris = r.vuTris;
        s->plan = (uint16_t)r.glowLight;
        s->noVolume = r.noVolumeKept;
        s->emptyComposites = (uint16_t)r.shadowBoxEmpty;
        s->merged = (uint16_t)r.shadowMerged;
        s->crackFills = (uint16_t)r.crackFillPasses;
        s->presentScene = (uint16_t)r.presentSceneShown;
        s->replaced = (uint16_t)(r.rowReplaced > 0xFFFFu ? 0xFFFFu : r.rowReplaced);
        /* the check counters (bench_plan.h IcoBenchSample) */
        s->loadMB = (float)((double)(r.colorLoadBytes + r.depthLoadBytes) / 1048576.0);
        s->storeMB = (float)((double)(r.colorStoreBytes + r.depthStoreBytes) / 1048576.0);
        s->areaMpx = (float)((double)r.passTexels / 1e6);
        s->excluded = r.pipelineCreates > 0 || !r.presented || pic <= 0.0;
        /* the calibration pass's time (rd_gpuclock.h) and the clock when it
           was posted */
        s->calValid = r.gpuCalValid;
        s->calMs = (float)r.gpuCalMs;
        s->mhz = s_postMhz[q];
        s->busy = s_postBusy[q];
        s->busyValid = s_postBusy[q] >= 0;
        s_run.excluded += s->excluded;
        {
            const int v = s_run.block[blk].variant;
            if (v >= 0 && v < ICO_BENCH_VARIANTS) {
                s_kept[v].timed = (uint16_t)(s_kept[v].timed + 1u);
                s_kept[v].pipe = (uint16_t)(s_kept[v].pipe + (r.pipelineCreates > 0 ? 1u : 0u));
                s_kept[v].made += (uint32_t)r.pipelineCreates;
                s_kept[v].unshown = (uint16_t)(s_kept[v].unshown + (r.presented ? 0u : 1u));
                s_kept[v].nopic = (uint16_t)(s_kept[v].nopic + (pic <= 0.0 ? 1u : 0u));
            }
        }
        if (s_run.ns[blk] < j + 1) {
            s_run.ns[blk] = (uint8_t)(j + 1);
        }
    }
}

static int stopNow(const RdBenchRunCfg *cfg, const RdBenchRunCb *cb)
{
    if (!g_rd.hasDevice || rhi_device_lost()) {
        return RD_BENCH_LOST;
    }
    if (cfg->capMs > 0.0 && rd__now_ms() - cfg->startMs > cfg->capMs) {
        return RD_BENCH_CAPPED;
    }
    return cb && cb->poll ? cb->poll(cb->user) : 0;
}

#if ICO_DIAG179
static struct {
    int sw, polls, inForce;
    int wide0, cut0[RD_CUT_COUNT], passes0, vis0;
    uint32_t used0;
} s_watch;

/* the why steps' ceiling the test build set (0: their own), and their time
   since it was last read */
static double s_d179WhyCap, s_d179WhySpent;

/* the warm-up after the gap (rd_bench_run_frame): its time and whether
   the picture time held still in it; its bounds */
#define RD_D179_WARM_LEAST_MS 500.0
#define RD_D179_WARM_MOST_MS 2000.0
#define RD_D179_WARM_TOL 0.05
#define RD_D179_WARM_POSTS 24
static double s_d179WarmMs;
static int s_d179WarmStable;

void rd_bench_d179_warm(double *ms, int *stable)
{
    *ms = s_d179WarmMs;
    *stable = s_d179WarmStable;
}

void rd_bench_d179_watch(int d179sw)
{
    memset(&s_watch, 0, sizeof(s_watch));
    s_watch.sw = d179sw;
    s_watch.wide0 = rhi_limits()->wideBarriers;
    for (int w = 0; w < RD_CUT_COUNT; w++) {
        s_watch.cut0[w] = rd__pass_cut_on(w);
    }
    s_watch.passes0 = rd_perf_passes_mode();
    s_watch.vis0 = rd__vis_mode();
    s_watch.used0 = rd__ab_bench_used();
}

/* the switch's own state now against the state before the step; -1 a
   switch with no state to read */
static int watchState(void)
{
    switch (s_watch.sw) {
    case ICO_D179_SW_PASSES:
        return rd_perf_passes_mode() != s_watch.passes0;
    case ICO_D179_SW_OCCLUSION:
        return rd__vis_mode() != s_watch.vis0;
    case ICO_D179_SW_SCOPES_NARROW:
        return s_watch.wide0 && !rhi_limits()->wideBarriers;
    case ICO_D179_SW_CUT_CARRY:
        return rd__pass_cut_on(RD_CUT_CARRY) != s_watch.cut0[RD_CUT_CARRY];
    case ICO_D179_SW_CUT_SKIP:
        return rd__pass_cut_on(RD_CUT_SKIP) != s_watch.cut0[RD_CUT_SKIP];
    case ICO_D179_SW_CUT_LAST:
        return rd__pass_cut_on(RD_CUT_LAST) != s_watch.cut0[RD_CUT_LAST];
    case ICO_D179_SW_AB_ZERO:
        return rd__ab_bench_forced() == RD_AB_ZERO;
    case ICO_D179_SW_AB_NODISCARD:
        return rd__ab_bench_forced() == RD_AB_NODISCARD;
    case ICO_D179_SW_AB_FASTPS:
        return rd__ab_bench_forced() == RD_AB_FASTPS;
    case ICO_D179_SW_AB_ND_CAMERA:
        return rd__ab_bench_forced() == RD_AB_ND_CAMERA;
    case ICO_D179_SW_AB_ONEPASS:
        return rd__ab_bench_forced() == RD_AB_ONEPASS;
    case ICO_D179_SW_COMPACT:
        return rd_bench_cmp_gate();
    default:
        return -1;
    }
}

#if ICO_DIAG179_DRYLOSS
static int s_dryFakeAt; /* the poll the dry run's loss fake fires at, 0 none */

void rd_bench_d179_dry_fake(int atPoll)
{
    s_dryFakeAt = atPoll;
}
#endif

static void watchPoll(void)
{
    const int st = watchState();
    s_watch.polls++;
    s_watch.inForce += st > 0;
#if ICO_DIAG179_DRYLOSS
    if (s_dryFakeAt > 0 && s_watch.polls >= s_dryFakeAt) {
        /* the dry run's fake: the device taken as lost between two replays
           (the backend's own fake: every later wait and submit sees it) */
        s_dryFakeAt = 0;
        rhi__test_lost_fake(true);
    }
#endif
}

void rd_bench_d179_watched(RdBenchD179Watch *out)
{
    out->polls = s_watch.polls;
    out->inForce = s_watch.inForce;
    out->used = rd__ab_bench_used() - s_watch.used0;
    out->observable = watchState() >= 0 || s_watch.sw == ICO_D179_SW_PASSES ||
                      s_watch.sw == ICO_D179_SW_OCCLUSION;
}

int rd_bench_d179_subject_text(int d179sw, char *out, size_t cap)
{
    if (cap == 0) {
        return 0;
    }
    out[0] = '\0';
    switch (d179sw) {
    case ICO_D179_SW_AB_ZERO:
        return rd__vu_zero_stats_text(out, cap);
    case ICO_D179_SW_AB_NODISCARD:
    case ICO_D179_SW_AB_ND_CAMERA:
        return rd__nd_stats_text(out, cap);
    case ICO_D179_SW_AB_FASTPS:
        return rd__fps_stats_text(out, cap);
    case ICO_D179_SW_AB_ONEPASS:
        return rd__op_stats_text(out, cap);
    default:
        return 0;
    }
}

int rd_bench_d179_subject_frame(int d179sw, char *out, size_t cap)
{
    static uint64_t s_draws, s_ref[RD_ND_REASONS];
    if (cap) {
        out[0] = '\0';
    }
    if (d179sw != ICO_D179_SW_AB_NODISCARD && d179sw != ICO_D179_SW_AB_ND_CAMERA) {
        return -1;
    }
    uint64_t draws, ref[RD_ND_REASONS];
    rd__nd_run_counts(&draws, ref);
    const uint64_t d = draws - s_draws;
    uint64_t r[RD_ND_REASONS], all = 0;
    int top = -1;
    for (int i = 1; i < RD_ND_REASONS; i++) {
        r[i] = ref[i] - s_ref[i];
        all += r[i];
        top = top < 0 || r[i] > r[top] ? (r[i] ? i : top) : top;
    }
    s_draws = draws;
    memcpy(s_ref, ref, sizeof(s_ref));
    if (d > 0u || all == 0u) {
        snprintf(out, cap, "%llu passes through the twins, %llu refused", (unsigned long long)d,
                 (unsigned long long)all);
        return 0;
    }
    char each[320];
    int at = 0;
    each[0] = '\0';
    for (int i = 1; i < RD_ND_REASONS && at >= 0 && (size_t)at < sizeof(each); i++) {
        if (r[i]) {
            at += snprintf(each + at, sizeof(each) - (size_t)at, "%s%s %llu", at ? ", " : "",
                           rd_nd_reason_name(i), (unsigned long long)r[i]);
        }
    }
    snprintf(out, cap, "not run on this frame: %llu passes refused for %s (%s)",
             (unsigned long long)all, top > 0 ? rd_nd_reason_name(top) : "?", each);
    return 1;
}

void rd_bench_d179_why_cap(double ms)
{
    s_d179WhyCap = ms;
}

double rd_bench_d179_why_spent(void)
{
    const double s = s_d179WhySpent;
    s_d179WhySpent = 0.0;
    return s;
}

int rd_bench_d179_refused(int d179sw, char *out, size_t cap)
{
    const int subject = d179sw == ICO_D179_SW_AB_ZERO        ? RD_AB_ZERO
                        : d179sw == ICO_D179_SW_AB_NODISCARD ? RD_AB_NODISCARD
                        : d179sw == ICO_D179_SW_AB_ND_CAMERA ? RD_AB_ND_CAMERA
                        : d179sw == ICO_D179_SW_AB_FASTPS    ? RD_AB_FASTPS
                        : d179sw == ICO_D179_SW_AB_ONEPASS   ? RD_AB_ONEPASS
                                                             : -1;
    if (subject < 0 || rd__ab_bench_triable(subject)) {
        return 0;
    }
    char line[512];
    (void)rd_bench_d179_subject_text(d179sw, line, sizeof(line));
    if (d179sw == ICO_D179_SW_AB_ND_CAMERA && rd__nd_on()) {
        /* the twins on, their camera class refused: the clipper check's verdict */
        snprintf(out, cap, "the clipper check: %s; %s", rd__nd_clipper_text(), line);
    } else {
        snprintf(out, cap, "%s", line);
    }
    return 1;
}

int rd_bench_d179_not_here(int d179sw, char *out, size_t cap)
{
    const char *w = NULL;
    if (d179sw == ICO_D179_SW_AB_ONEPASS) {
        /* a device with dual-source blending draws no pair in two passes:
           the one-pass blend has no subject (rd_onepass_run.c) */
        w = rd__op_not_applicable_text();
    } else if (d179sw == ICO_D179_SW_CUT_CARRY && rd__lamps_lowres_ms()) {
        /* the carry is held on while the lamps' 4-sample pass is in force
           (rd_pass_cut.c rd__pass_cut_on: WORK2's fill clear must reach
           that pass as its load op): the force cannot turn it off */
        w = "not applicable here: the clear carry is held on while the lamps' 4-sample pass is "
            "in force (the glow's lamps above 1x on this graphics chip), so it cannot be turned "
            "off";
    }
    if (w == NULL) {
        return 0;
    }
    snprintf(out, cap, "%s", w);
    return 1;
}

int rd_bench_d179_took(int d179sw, const RdBenchD179Watch *w, uint32_t takes)
{
    if (d179sw == ICO_D179_SW_COMPACT) {
        return w->inForce > 0 && takes > 0;
    }
    if (d179sw >= ICO_D179_SW_AB_ZERO && d179sw <= ICO_D179_SW_AB_ONEPASS) {
        return w->inForce > 0 && w->used > 0;
    }
    if (!w->observable) {
        return -1;
    }
    return w->inForce > 0;
}
#endif

/* the untimed replays of a variant after its first, at most, while one
   still makes pipelines (rd_bench_run_frame) */
#define RD_BENCH_WARM_MORE 4

static bool post(RdBenchFrame *b, int block, int timed)
{
    if (s_posted >= SEQ_MAX) {
        return false;
    }
    s_seq[s_posted].block = (int16_t)block;
    s_seq[s_posted].timed = (int8_t)timed;
    s_postMs[s_posted] = rd__now_ms();
    {
        int mhz = -1, busy = -1;
        rd_gpuclock_sample(&mhz, &busy);
        s_postMhz[s_posted] = (int16_t)(mhz > 0 && mhz < 32767 ? mhz : 0);
        s_postBusy[s_posted] = (int16_t)busy;
    }
    s_posted++;
#if ICO_DIAG179
    watchPoll(); /* the test build: the step's switch's state at this replay */
#endif
    if (!rd_bench_post(b)) {
        return false;
    }
    bench_run_collect(b);
    return true;
}

static void say(const RdBenchRunCb *cb, const char *text)
{
    if (cb && cb->line) {
        cb->line(cb->user, text);
    }
}

const char *rd_bench_stop_words(int stopped)
{
    switch (stopped) {
    case RD_BENCH_DONE:
        return "done";
    case RD_BENCH_SKIPPED:
        return "skipped by a tap";
    case RD_BENCH_LEFT:
        return "stopped: the game left the screen";
    case RD_BENCH_LOST:
        return "stopped: the device was lost or a replay could not be posted";
    case RD_BENCH_CAPPED:
        return "stopped at the bench's time cap";
    default:
        return "not run (no variant or no memory)";
    }
}

static void emit(const RdBenchFrame *b, const RdBenchRunCfg *cfg, const RdBenchRunCb *cb)
{
    static char line[4096];
    IcoBenchDrift drift;
    ico_bench_results(&s_run, s_res, &drift);
    /* the GPU stamps as the baseline's timed replays hold them: none timed
     * (a run skipped or stopped before its first block) is "not known", not
     * "no" (the phone's pause bench: skipped 0.2 s in, "GPU stamps no") */
    const int stamps = s_res[0].gpu.n > 0 ? 1 : (s_res[0].pic.n > 0 ? 0 : -1);
    ico_bench_head_line(line, sizeof(line), &s_run, b->commands, (uint32_t)(b->bytes / 1024u),
                        cfg->presentMode, stamps);
    say(cb, line);
    for (int v = 0; v < s_run.nVariants; v++) {
        ico_bench_variant_line(line, sizeof(line), &s_run, v, &s_res[v]);
        say(cb, line);
        if (s_res[v].ran == 0) {
            /* why its every timed replay was left out (s_kept) */
            snprintf(line, sizeof(line),
                     "bench: frame %d | %s: its timed replays: %u came back, %u made a pipeline "
                     "(%u pipelines), %u not presented, %u with no picture time",
                     s_run.frame, s_run.info[v].name, (unsigned)s_kept[v].timed,
                     (unsigned)s_kept[v].pipe, (unsigned)s_kept[v].made,
                     (unsigned)s_kept[v].unshown, (unsigned)s_kept[v].nopic);
            say(cb, line);
        }
    }
    ico_bench_drift_line(line, sizeof(line), &s_run, &drift);
    say(cb, line);
    int order[ICO_BENCH_VARIANTS];
    const int n = ico_bench_rank(&s_run, s_res, order, ICO_BENCH_VARIANTS);
    for (int from = 0; from < n; from += 6) {
        ico_bench_rank_line(line, sizeof(line), &s_run, s_res, order, n, from, 6);
        say(cb, line);
    }
    ico_bench_sum_line(line, sizeof(line), &s_run, s_res);
    say(cb, line);
    if (cb && cb->csv) {
        if (cfg->csvHeader) {
            ico_bench_csv_header(line, sizeof(line));
            cb->csv(cb->user, line);
        }
        for (int v = 0; v < s_run.nVariants; v++) {
            ico_bench_csv_row(line, sizeof(line), &s_run, v, &s_res[v], &drift);
            cb->csv(cb->user, line);
        }
    }
}

/* the DISPLAY target into s_cur (both buffers grown to it first) */
static bool readPicture(uint32_t *w, uint32_t *h)
{
    uint32_t tw = 0, th = 0;
    if (!rd_read_display_here(NULL, &tw, &th) || tw == 0 || th == 0) {
        return false;
    }
    const size_t need = (size_t)tw * th * 4u;
    if (need > s_picCap) {
        uint8_t *r = realloc(s_ref, need);
        if (r) {
            s_ref = r;
        }
        uint8_t *c = r ? realloc(s_cur, need) : NULL;
        if (c) {
            s_cur = c;
        }
        if (!r || !c) {
            return false;
        }
        s_picCap = need;
    }
    return rd_read_display_here(s_cur, w, h);
}

/* The picture check over the frame (bench_pic.h's head comment); 0 or the
   stop */
#if ICO_DIAG179
void rd_bench_d179_res(const RdBenchFrameSum *fs, int step, int frame, IcoD179Res *out)
{
    IcoD179Res r;
    memset(&r, 0, sizeof(r));
    r.step = (uint8_t)step;
    r.frame = (uint8_t)(frame >= 0 ? frame : 255);
    r.baseMs = (float)fs->res[0].pic.median;
    r.gpuBase = (float)fs->res[0].gpu.median;
    const int v = fs->nVariants > 1 ? 1 : 0;
    r.varMs = (float)fs->res[v].pic.median;
    r.gpuVar = (float)fs->res[v].gpu.median;
    r.lo = (float)fs->res[v].deltaLo;
    r.spread = (float)(fs->res[0].pic.q3 - fs->res[0].pic.q1);
    {
        /* the GPU's spread (its stamps valid: both medians read) */
        const double gb = fs->res[0].gpu.q3 - fs->res[0].gpu.q1;
        const double gv = fs->res[v].gpu.q3 - fs->res[v].gpu.q1;
        const int valid = fs->res[0].gpu.n > 0 && fs->res[v].gpu.n > 0;
        r.gpuSpread = valid ? (float)(gb > gv ? gb : gv) : 0.0f;
        if (valid && r.gpuSpread <= 0.0f) {
            r.gpuSpread = 0.001f; /* three equal samples: the smallest spread there is */
        }
    }
    r.hi = (float)fs->res[v].deltaHi;
    r.outside = (uint8_t)(v &&
                          (fs->res[v].pic.median < fs->res[0].pic.q1 ||
                           fs->res[v].pic.median > fs->res[0].pic.q3) &&
                          fs->res[v].deltaRounds > 0 &&
                          ((fs->res[v].deltaLo > 0.0) == (fs->res[v].deltaHi > 0.0)));
    r.priced = (uint8_t)(v && fs->info[v].priced);
    r.compared = (uint16_t)fs->tally[v].compared;
    r.differing = (uint16_t)fs->tally[v].differing;
    r.pixels = (uint32_t)(fs->tally[v].mostPixels > 0xFFFFFFFFull ? 0xFFFFFFFFull
                                                                  : fs->tally[v].mostPixels);
    if (v == 0) {
        r.varMs = r.baseMs;
        r.gpuVar = r.gpuBase;
    }
    *out = r;
}

void rd_bench_d179_crumbs(char *out, size_t cap)
{
    uint64_t began = 0, ended = 0;
    out[0] = '\0';
    if (rhi_vk_crumb_read(&began, &ended) != 0) {
        snprintf(out, cap, "no breadcrumb (not offered on this device)");
        return;
    }
    char a[256], b[256];
    snprintf(a, sizeof(a), "none since the step began");
    snprintf(b, sizeof(b), "none since the step began");
    for (uint32_t i = 0; i < rd_passring_count(); i++) {
        const RdPassRec *e = rd_passring_get(i);
        if (e == NULL) {
            continue;
        }
        if (began && (uint32_t)e->seq == (uint32_t)began) {
            (void)rd_passring_format(e, NULL, a, sizeof(a));
        }
        if (ended && (uint32_t)e->seq == (uint32_t)ended) {
            (void)rd_passring_format(e, NULL, b, sizeof(b));
        }
    }
    snprintf(out, cap, "the graphics chip began pass #%llu (%s) and finished pass #%llu (%s) last",
             (unsigned long long)began, a, (unsigned long long)ended, b);
}

static void (*s_sumFn)(void *user, const RdBenchFrameSum *s);
static void *s_sumUser;

void rd_bench_run_summary_set(void (*fn)(void *user, const RdBenchFrameSum *s), void *user)
{
    s_sumFn = fn;
    s_sumUser = user;
}
#endif

/* the sets with the picture check and the why: the candidates (and issue
   179's test build's one switch) */
static bool picSet(int set)
{
#if ICO_DIAG179
    if (set == RD_BENCH_SET_ONE) {
        return true;
    }
#endif
    return set == RD_BENCH_SET_CANDIDATES;
}

static int picPhase(RdBenchFrame *b, int frame, int frames, const RdBenchRunCfg *cfg,
                    const RdBenchRunCb *cb)
{
    char text[192];
    int order[ICO_BENCH_VARIANTS], ne = 0, stopped = 0;
    uint32_t rw = 0, rh = 0;
    memset(s_tally, 0, sizeof(s_tally));
    memset(&s_pic, 0, sizeof(s_pic));
    for (int v = 0; v < s_run.nVariants; v++) {
        if (v == 0 || s_run.info[v].exact) {
            order[ne++] = v;
            s_tally[v].exact = 1;
        }
    }
    s_pic.exact = ne - 1;
    if (cfg->picRounds <= 0 || !picSet(cfg->set)) {
        s_pic.why = "not asked (the parts' bench)";
        memset(s_tally, 0, sizeof(s_tally));
        return 0;
    }
    if (ne < 2) {
        s_pic.why = "no exact candidate on this frame";
    }
    int rounds = cfg->picRounds;
    for (int r = 0; r < rounds && !stopped; r++) {
        const double t0 = rd__now_ms();
        if (cb && cb->status) {
            snprintf(text, sizeof(text), "Checking the pictures: frame %d of %d, round %d of %d",
                     frame, frames, r + 1, rounds);
            cb->status(cb->user, text);
        }
        for (int i = 0; i < ne && !stopped; i++) {
            const int v = order[i];
            IcoBenchPicTally *t = &s_tally[v];
            (void)rd_bench_apply(b, &s_var[v]);
            /* the warm-up and the read replay, the second posted behind the
               first as play posts them */
            for (int j = 0; j < 2 && !stopped; j++) {
                if ((stopped = stopNow(cfg, cb)) == 0 && !post(b, -1, -1)) {
                    stopped = RD_BENCH_LOST;
                }
            }
            if (stopped) {
                break;
            }
            rd_bench_settle();
            uint32_t w = 0, h = 0;
            if (!readPicture(&w, &h)) {
                t->unread++;
                if (v == 0 && r == 0) {
                    s_pic.why = "the DISPLAY target could not be read back";
                    stopped = -1;
                }
                continue;
            }
            const size_t n = (size_t)w * h * 4u;
            const uint64_t hash = ico_bench_pic_hash(s_cur, n);
            if (v == 0 && r == 0) {
                memcpy(s_ref, s_cur, n);
                rw = w;
                rh = h;
                s_pic.w = w;
                s_pic.h = h;
                s_pic.refHash = hash;
                s_pic.ran = 1;
                continue;
            }
            const int repeat = v == 0 ? r : r + 1;
            const bool sized = w == rw && h == rh;
            const bool same = sized && hash == s_pic.refHash && memcmp(s_cur, s_ref, n) == 0;
            IcoBenchPicDiff d;
            memset(&d, 0, sizeof(d));
            if (!same) {
                if (sized) {
                    ico_bench_pic_diff(s_ref, s_cur, w, h, &d);
                } else {
                    d.x1 = w;
                    d.y1 = h;
                    d.pixels = (uint64_t)w * h; /* another size: every pixel */
                }
            }
            const int firstHere = !same && t->differing == 0;
            ico_bench_pic_note(t, repeat, same, &d);
            if (firstHere && cb && cb->picture && sized) {
                RdBenchPicSave sv;
                memset(&sv, 0, sizeof(sv));
                sv.frame = frame;
                sv.frames = frames;
                sv.kind = s_run.kind;
                sv.number = s_run.number;
                sv.key = s_var[v].sw;
                sv.name = s_var[v].name;
                sv.repeat = repeat;
                sv.ref = s_ref;
                sv.pic = s_cur;
                sv.w = w;
                sv.h = h;
                sv.diff = d;
                sv.refHash = s_pic.refHash;
                sv.picHash = hash;
                sv.frameBytes = s_keptNow ? s_keptNow->bytes : NULL;
                sv.frameLen = s_keptNow ? s_keptNow->len : 0;
                cb->picture(cb->user, &sv);
            }
        }
        if (r == 0 && !stopped) {
            /* the rounds from the first one's time */
            rounds = ico_bench_pic_rounds(rd__now_ms() - t0, cfg->picBudgetMs,
                                          ICO_BENCH_PIC_ROUNDS_LEAST < cfg->picRounds
                                              ? ICO_BENCH_PIC_ROUNDS_LEAST
                                              : cfg->picRounds,
                                          cfg->picRounds);
        }
        s_pic.rounds = r + 1;
    }
    return stopped > 0 ? stopped : 0;
}

/* The gated candidates (RdBenchVariant.gated: the native draw the other
   way, rd_bench.c): after the picture check, one warm-up and one read
   replay each, the picture held to the native draw's gate (rd_native.h
   rd_native_gate) against the baseline's first; a picture outside it is
   saved as a difference (RdBenchRunCb.picture) */
static int gatePhase(RdBenchFrame *b, int frame, const RdBenchRunCfg *cfg, const RdBenchRunCb *cb)
{
    int stopped = 0;
    if (!s_pic.ran) {
        return 0;
    }
    for (int v = 1; v < s_run.nVariants && !stopped; v++) {
        if (!s_var[v].gated) {
            continue;
        }
        (void)rd_bench_apply(b, &s_var[v]);
        for (int j = 0; j < 2 && !stopped; j++) {
            if ((stopped = stopNow(cfg, cb)) == 0 && !post(b, -1, -1)) {
                stopped = RD_BENCH_LOST;
            }
        }
        if (stopped) {
            break;
        }
        rd_bench_settle();
        char line[1024];
        uint32_t w = 0, h = 0;
        RdNativeGate g;
        IcoBenchPicDiff d;
        memset(&d, 0, sizeof(d));
        const bool read = readPicture(&w, &h) && w == s_pic.w && h == s_pic.h;
        const bool ok = read && rd_native_gate(s_cur, s_ref, w, h, w * 4u, &g);
        if (!ok) {
            snprintf(line, sizeof(line),
                     "bench: frame %d | %s | its picture against the baseline's by the native "
                     "draw's gate: not measured (the picture %s)",
                     frame, s_var[v].name, read ? "held no memory" : "not read at its size");
        } else {
            if (g.differ) {
                ico_bench_pic_diff(s_ref, s_cur, w, h, &d);
            }
            snprintf(line, sizeof(line),
                     "bench: frame %d | %s | its picture against the baseline's by the native "
                     "draw's gate: %llu of %llu pixels differ, the largest by %u levels, %llu "
                     "beyond %u%s, box %u,%u-%u,%u: %s",
                     frame, s_var[v].name, (unsigned long long)g.differ,
                     (unsigned long long)g.pixels, g.largest, (unsigned long long)g.wide,
                     RD_NATIVE_GATE_LEVELS, g.block ? ", a 2 x 2 block of them" : "", d.x0, d.y0,
                     d.x1, d.y1, g.holds ? "inside the gate" : "OUTSIDE the gate");
        }
        if (cb && cb->line) {
            cb->line(cb->user, line);
        }
        if (ok && !g.holds && cb && cb->picture) {
            RdBenchPicSave sv;
            memset(&sv, 0, sizeof(sv));
            sv.frame = frame;
            sv.frames = s_run.frames;
            sv.kind = s_run.kind;
            sv.number = s_run.number;
            sv.key = s_var[v].sw;
            sv.name = s_var[v].name;
            sv.repeat = 1;
            sv.ref = s_ref;
            sv.pic = s_cur;
            sv.w = w;
            sv.h = h;
            sv.diff = d;
            sv.refHash = s_pic.refHash;
            sv.picHash = ico_bench_pic_hash(s_cur, (size_t)w * h * 4u);
            sv.frameBytes = s_keptNow ? s_keptNow->bytes : NULL;
            sv.frameLen = s_keptNow ? s_keptNow->len : 0;
            cb->picture(cb->user, &sv);
        }
    }
    (void)rd_bench_apply(b, &s_var[0]);
    return stopped;
}

/* The condition (the "why" of a difference, its third step): for each exact
   variant with a difference, its read replays again with one factor changed
   at a time (each other exact candidate's switch of the frame set beside
   it), WHY_ROUNDS each; the differing count per factor, and the factor that
   takes the differences to 0 named (none or several: said so).  Bounded:
   variants x factors x WHY_ROUNDS x 2 replays; a tap or the cap stops it */
#define WHY_ROUNDS 6

/* each variant's line, said after the verdicts (picEmit) */
static char s_why[ICO_BENCH_VARIANTS][1024];
/* the why's steps 1 and 2 (rd_bench_why.h): where, and the draw's inputs;
   at most WHY_STEPS_MAX variants a frame, each within its own budget (at
   most RD_WHY_CEIL_MS; the whole bench's cap is not theirs: a why the cap
   cut short gave the owner no answer) */
#define WHY_STEPS_MAX 3
static RdWhyResult s_steps[WHY_STEPS_MAX];
static int s_stepsOf[WHY_STEPS_MAX], s_nSteps;

static int rd__why_factors_most(void); /* at the file's end */

/* the steps for variant v (A the baseline, B the variant: the baseline's
   own difference with itself both) */
static int whySteps(RdBenchFrame *b, int v, const RdBenchRunCb *cb)
{
    if (s_nSteps >= WHY_STEPS_MAX || s_var[v].sw == RD_BENCH_S_FAKE) {
        return 0; /* the tests' fake knocks a list out at every second application: no two
                     runs of it alike */
    }
    char head[ICO_BENCH_NAME_MAX + 64];
    snprintf(head, sizeof(head), "bench: frame %d | %.*s | ", s_run.frame,
             (int)sizeof(s_var[v].name) - 1, s_var[v].name);
    const RdWhyRun a = {&s_var[0], s_var[0].name};
    const RdWhyRun bb = {&s_var[v], s_var[v].name};
    const int i = s_nSteps++;
    s_stepsOf[i] = v;
#if ICO_DIAG179
    /* the test build's: the why's reserve left as their ceiling (a spent
       one still runs them for the least the why takes: its line says the
       budget was spent), their time counted against it */
    const double cap = s_d179WhyCap > 0.0 ? s_d179WhyCap : RD_WHY_CEIL_MS;
    const double t0 = rd__now_ms();
    const int r =
        rd_bench_why_steps(b, head, &a, &bb, false, cap < 1.0 ? 1.0 : cap, cb, &s_steps[i]);
    const double took = rd__now_ms() - t0;
    s_d179WhySpent += took;
    if (s_d179WhyCap > 0.0) {
        s_d179WhyCap = s_d179WhyCap > took + 1.0 ? s_d179WhyCap - took : 1.0;
    }
    return r;
#else
    return rd_bench_why_steps(b, head, &a, &bb, false, RD_WHY_CEIL_MS, cb, &s_steps[i]);
#endif
}

/* variant v's why line: the head, the verdict, then the factors' counts as
   many as fit (a cut list ends in "...") */
static void whyLine(char *line, size_t size, const char *verdict, const char *list, int tried,
                    int v)
{
    const int m = snprintf(line, size,
                           "bench: frame %d | %s | why (which condition, %d differing of %d as it "
                           "ran): %s%s%s",
                           s_run.frame, s_var[v].name, s_tally[v].differing, s_tally[v].compared,
                           verdict, tried > 0 ? "; " : "", tried > 0 ? list : "");
    if (m >= 0 && (size_t)m >= size && size > 4) {
        memcpy(line + size - 4, "...", 4); /* the terminator with it */
    }
}

static int whyPhase(RdBenchFrame *b, const RdBenchRunCfg *cfg, const RdBenchRunCb *cb)
{
    int stopped = 0;
    s_nSteps = 0;
    for (int v = 0; v < ICO_BENCH_VARIANTS; v++) {
        s_why[v][0] = '\0';
    }
    if (!s_pic.ran) {
        return 0;
    }
    for (int v = 0; v < s_run.nVariants && !stopped; v++) {
        if (!s_tally[v].exact || s_tally[v].differing == 0) {
            continue;
        }
        /* the factors' counts apart, the verdict before them in the line: with
           every exact row of the frame a factor, the list outgrows the line,
           and a cut list must not take the verdict with it */
        static char list[8192];
        size_t at = 0;
        int zero = 0, tried = 0, zeroAt = -1;
        list[0] = '\0';
        const int most = rd__why_factors_most();
        for (int f = 1; f < s_run.nVariants && !stopped && tried < most; f++) {
            const int sw = s_var[f].sw;
            if (f == v || !s_var[f].exact || sw == RD_BENCH_S_FAKE || sw == RD_BENCH_S_WHY_FAKE ||
                sw == s_var[v].sw) {
                continue;
            }
            if (sw >= RD_BENCH_S_PIPES_FRESH && sw <= RD_BENCH_S_HELD_TWICE) {
                continue; /* the lamp frames' undoings time a suspect: no factor of a difference */
            }
            int diff = 0, n = 0;
            for (int r = 0; r < WHY_ROUNDS && !stopped; r++) {
                (void)rd_bench_apply(b, &s_var[v]);
                rd_bench_switch_add(sw);
                for (int j = 0; j < 2 && !stopped; j++) {
                    if ((stopped = stopNow(cfg, cb)) == 0 && !post(b, -1, -1)) {
                        stopped = RD_BENCH_LOST;
                    }
                }
                if (stopped) {
                    break;
                }
                rd_bench_settle();
                uint32_t w = 0, h = 0;
                if (!readPicture(&w, &h)) {
                    continue;
                }
                const size_t bytes = (size_t)w * h * 4u;
                n++;
                diff += !(w == s_pic.w && h == s_pic.h && memcmp(s_cur, s_ref, bytes) == 0);
            }
            if (n == 0) {
                continue;
            }
            tried++;
            if (diff == 0) {
                zero++;
                zeroAt = f;
            }
            if (at < sizeof(list)) {
                at += (size_t)snprintf(list + at, sizeof(list) - at, "%swith %s: %d of %d differ",
                                       tried > 1 ? "; " : "", s_var[f].name, diff, n);
            }
        }
        if (!stopped) {
            stopped = whySteps(b, v, cb); /* where, and the draw's inputs (rd_bench_why.h) */
        }
        char verdict[ICO_BENCH_NAME_MAX + 64];
        if (tried == 0) {
            snprintf(verdict, sizeof(verdict), "no other factor on this frame to change");
        } else if (zero == 1) {
            snprintf(verdict, sizeof(verdict), "the condition: %s (it takes the differences to 0)",
                     s_var[zeroAt].name);
        } else if (zero > 1) {
            snprintf(verdict, sizeof(verdict),
                     "%d factors each take the differences to 0: no single condition", zero);
        } else {
            snprintf(verdict, sizeof(verdict),
                     "no factor takes the differences to 0: the condition is not among them");
        }
        whyLine(s_why[v], sizeof(s_why[0]), verdict, list, tried, v);
    }
    return stopped;
}

/* The picture check's history (rd_live_held.h rd_live_held_take): a frame
   whose picture reads the picture before (the motion blur's DISPLAY, the
   aura's FEED128 or FEED_HELD) drew each compared replay over what the
   replay before it left, so on the Pixel 4 XL every comparison of such a
   frame differed, the baseline against itself included.  The targets the
   frame reads before it writes them are read back once before the check,
   as the timed replays left them, and written back at the head of every
   replay of the check, the why's and the gated candidates' (rd_upload.c
   rd__live_held_restore_head, the live check's write back), so each starts
   from the same bytes.  ICO_RD_BENCH_HIST=0 (the tests' mutant, no config
   key) leaves them out. */
static struct {
    RhiBuffer up;
    bool on, skipped;
    int n, over;
    size_t bytes;
    const char *why;
    char names[384];
} s_hist;

static void histOn(const RdBenchFrame *b)
{
    memset(&s_hist, 0, sizeof(s_hist));
    rd_bench_settle();
    RdLiveHeld h;
    s_hist.n = rd_live_held_take(&b->f, &h, s_hist.names, sizeof(s_hist.names), &s_hist.over);
    if (s_hist.n <= 0) {
        s_hist.why = s_hist.n < 0 ? h.why : NULL;
        return;
    }
    const char *e = getenv("ICO_RD_BENCH_HIST");
    if (e != NULL && e[0] == '0') {
        free(h.bytes);
        s_hist.skipped = true;
        s_hist.why = "ICO_RD_BENCH_HIST=0, the tests' mutant";
        return;
    }
    s_hist.up = rhi_create_buffer(
        &(RhiBufferDesc){h.len, RHI_BUF_COPY_SRC, RHI_MEM_UPLOAD, "rd bench history"});
    uint8_t *m = s_hist.up.id ? rhi_map_buffer(s_hist.up) : NULL;
    if (m == NULL) {
        free(h.bytes);
        if (s_hist.up.id) {
            rhi_destroy_buffer(s_hist.up);
            s_hist.up = (RhiBuffer){0};
        }
        s_hist.why = "no memory for the write back's buffer";
        return;
    }
    memcpy(m, h.bytes, h.len);
    rhi_unmap_buffer(s_hist.up);
    s_hist.bytes = h.len;
    free(h.bytes);
    rd_live_held_restore_on(s_hist.up, &h); /* the entries; the bytes are the buffer's */
    s_hist.on = true;
}

/* off again, and the line: the targets, the replays that started from them */
static void histOff(const RdBenchRunCb *cb, int frame)
{
    rd_bench_settle();
    const char *why = NULL;
    const uint32_t done = s_hist.on ? rd_live_held_restore_status(&why) : 0u;
    rd_live_held_restore_off();
    if (s_hist.up.id) {
        rhi_destroy_buffer(s_hist.up); /* waits for the frames in flight (rhi.h) */
        s_hist.up = (RhiBuffer){0};
    }
    char line[768];
    if (s_hist.on) {
        snprintf(line, sizeof(line),
                 "bench: frame %d | the picture check's history: %d target%s bytes written back "
                 "before each compared replay (%s; %zu KB), %u replays started from them%s%s",
                 frame, s_hist.n, s_hist.n == 1 ? "'s" : "s'", s_hist.names, s_hist.bytes / 1024u,
                 done, why ? "; the last not: " : "", why ? why : "");
    } else if (s_hist.n == 0 && s_hist.over == 0) {
        snprintf(line, sizeof(line),
                 "bench: frame %d | the picture check's history: none (the frame reads no target "
                 "before it writes it)",
                 frame);
    } else {
        snprintf(line, sizeof(line),
                 "bench: frame %d | the picture check's history: not written back (%s): each "
                 "compared replay starts from what the one before left%s%s",
                 frame, s_hist.why ? s_hist.why : "?", s_hist.skipped ? " in " : "",
                 s_hist.skipped ? s_hist.names : "");
    }
    s_hist.on = false;
    say(cb, line);
}

/* the check's lines (after the timed ones) */
static void picEmit(const RdBenchRunCb *cb, RdBenchRunOut *out)
{
    static char line[1024];
    ico_bench_pic_check_line(line, sizeof(line), s_run.frame, s_pic.rounds, s_pic.exact, s_pic.w,
                             s_pic.h, s_pic.refHash, s_pic.ran ? NULL : s_pic.why);
    say(cb, line);
    if (!s_pic.ran && s_pic.why && strncmp(s_pic.why, "not asked", 9) == 0) {
        return;
    }
    for (int v = 0; v < s_run.nVariants; v++) {
        ico_bench_pic_verdict_line(line, sizeof(line), &s_run, v, s_res, &s_tally[v]);
        say(cb, line);
        if (s_why[v][0]) {
            say(cb, s_why[v]); /* the condition of its difference (whyPhase) */
        }
        for (int i = 0; i < s_nSteps; i++) {
            if (s_stepsOf[i] == v && s_steps[i].where[0]) {
                say(cb, s_steps[i].where); /* where it differs first (rd_bench_why.h) */
            }
            if (s_stepsOf[i] == v && s_steps[i].inputs[0]) {
                say(cb, s_steps[i].inputs); /* that draw's inputs */
            }
        }
        out->picCompared += s_tally[v].compared;
        out->picDiffering += s_tally[v].differing;
    }
}

/* the host's rows (../platform/bench_rows.h): the baseline and the rows sel
   takes, in their order (the floor's only where sel names them:
   ico_bench_rows_offer); the count */
/* the rows the variants are listed under (rd_bench_variants_rows): words and families, as
   chooseRows takes them */
static const IcoBenchRows *s_namedSel;

static int rowsNamed(const char *name, unsigned fam)
{
    return ico_bench_rows_offer(s_namedSel, name, fam);
}

/* listing: the variants about to be listed for a run under sel (NULL or "all": every row
   chooseRows takes, the floor's, the adreno and the vertex fetch rows not among them), so a row
   chooseRows would drop takes no place under the bench's cap of variants and is not counted
   left out past it (the experiment rows of the adreno family, rd_try_rows.h, filled the cap on
   a frame with no ROWS and pushed the tests' fake past it: rd_bench_pic_ab); 0: listing over */
static void listUnder(const IcoBenchRows *sel, int listing)
{
    s_namedSel = sel;
    rd_bench_variants_rows(listing ? rowsNamed : NULL);
    /* the vertex fetch rows listed only where ROWS takes them (rd_vfetch_rows.h) */
    uint32_t vf = 0;
    for (int k = 0; sel && k < RD_VF_ROWS; k++) {
        vf |= ico_bench_rows_offer(sel, rd__vf_name(k), ICO_BENCH_FAM_VFETCH) ? 1u << k : 0u;
    }
    rd__vf_listed(vf);
}

static int chooseRows(const IcoBenchRows *sel, RdBenchVariant *v, int n)
{
    int k = 0;
    for (int i = 0; i < n; i++) {
        if (i == 0 || ico_bench_rows_offer(sel, v[i].name, v[i].fam)) {
            if (k != i) {
                v[k] = v[i];
            }
            k++;
        }
    }
    return k;
}

int rd_bench_run_frame(RdBenchFrame *b, int frame, int frames, int kind, const RdBenchRunCfg *cfg,
                       const RdBenchRunCb *cb, RdBenchRunOut *out)
{
    const double t0 = rd__now_ms();
    char text[192];
    memset(out, 0, sizeof(*out));
    memset(&s_run, 0, sizeof(s_run));
    rd_pass_order_reset(&s_order);
    for (int bl = 0; bl < ICO_BENCH_BLOCKS; bl++) {
        for (int j = 0; j < ICO_BENCH_K_MAX; j++) {
            s_run.s[bl][j].excluded = 1; /* a replay whose record never came counts for nothing */
        }
    }
    s_posted = s_popped = 0;
    s_prevQ = -2;
    s_prevStart = 0.0;
    s_run.frame = frame;
    s_run.frames = frames;
    s_run.kind = kind;
    s_run.number =
        b->f.number >= RD_BENCH_NUMBER_BASE ? b->f.number - RD_BENCH_NUMBER_BASE : b->f.number;
    s_run.w = cfg->w < 1 ? 1 : cfg->w;
    s_run.rounds = cfg->rounds;
    s_run.every = cfg->every;
    const int most = cfg->k < 1 ? 1 : (cfg->k > ICO_BENCH_K_MAX ? ICO_BENCH_K_MAX : cfg->k);
    /* the frame's base replay, untimed, where a row's premise is what it
       draws (rd_cost_split.h rd__cost_split_wants_base: the DATE snapshots'
       row only where the frame copies one): settled, so its record is the
       game's (before s_replayBefore) and its copies counted */
    if (cfg->set == RD_BENCH_SET_CANDIDATES && rd__cost_split_wants_base(b)) {
        rd_bench_settle();
        const uint32_t c0 = rd__date_snapshot_copies();
        const bool base = rd_bench_post(b);
        rd_bench_settle();
        rd__cost_split_base(base ? rd__date_snapshot_copies() - c0 : UINT32_MAX);
    }
    /* TRYREV's rows first where ROWS names them (rd_try_rows.h) */
    rd__tr_first(cfg->rows && trNamed(cfg->rows));
    rd__ppr_first(cfg->rows && ppNamed(cfg->rows)); /* PREPASS's likewise */
    listUnder(cfg->rows, 1); /* the cap counts the rows the run takes alone */
    s_run.nVariants = rd_bench_variants_of(b, cfg->set, s_var, ICO_BENCH_VARIANTS);
    listUnder(NULL, 0);
    const int offered = s_run.nVariants;
    s_run.nVariants = chooseRows(cfg->rows, s_var, s_run.nVariants);
    s_run.pairs = cfg->pairs > 0 ? cfg->pairs : 0;
    for (int v = 0; v < s_run.nVariants; v++) {
        snprintf(s_run.info[v].name, sizeof(s_run.info[v].name), "%.*s",
                 (int)sizeof(s_run.info[v].name) - 1, s_var[v].name);
        s_run.info[v].knock = s_var[v].knock;
        s_run.info[v].sum = s_var[v].sum;
        s_run.info[v].exact = s_var[v].exact;
        s_run.info[v].priced = s_var[v].priced;
        s_run.info[v].removes = s_var[v].removes;
        s_run.info[v].pin = s_var[v].pin;
        s_run.info[v].fam = s_var[v].fam;
        s_run.info[v].floor = s_var[v].floor;
        s_run.info[v].replaces = s_var[v].replaces;
    }
    {
        /* what the frame was offered and what no variant holds (the
           Pixel 4 XL showed 64 of 64 on every play frame: the count the
           candidates give there, none left out; a row past a bound is said
           here, not dropped unseen) */
        const char *dv = "", *dr = "";
        const int left = rd_bench_dropped(&dv, &dr);
        static char line[1600];
        snprintf(line, sizeof(line),
                 "bench: frame %d | the variants: %d offered, the baseline and %d rows (the bench "
                 "holds %d); %d left out%s%s%s%s",
                 frame, s_run.nVariants, s_run.nVariants > 0 ? s_run.nVariants - 1 : 0,
                 ICO_BENCH_VARIANTS, left, left ? ": " : "", dv, dv[0] && dr[0] ? ", " : "", dr);
        say(cb, line);
        if (cfg->rows && cfg->rows->any) {
            char words[256];
            snprintf(line, sizeof(line),
                     "bench: frame %d | the rows chosen by the host (%s): %d of the %d offered "
                     "rows run, the baseline with them",
                     frame, ico_bench_rows_words(cfg->rows, words, sizeof(words)),
                     s_run.nVariants > 0 ? s_run.nVariants - 1 : 0, offered > 0 ? offered - 1 : 0);
            say(cb, line);
        }
    }
    memset(&s_pic, 0, sizeof(s_pic));
    memset(s_tally, 0, sizeof(s_tally));
    memset(s_why, 0, sizeof(s_why));
    memset(s_kept, 0, sizeof(s_kept));
    s_nSteps = 0;
    s_run.nBlocks = s_run.pairs > 0 ? ico_bench_schedule_pairs(s_run.nVariants, s_run.pairs,
                                                               s_run.block, ICO_BENCH_BLOCKS)
                                    : ico_bench_schedule(s_run.nVariants, s_run.rounds, s_run.every,
                                                         s_run.block, ICO_BENCH_BLOCKS);
    out->variants = s_run.nVariants;
    if (s_run.nVariants < 1 || s_run.nBlocks < 1) {
        out->stopped = RD_BENCH_FAILED;
        return out->stopped;
    }
#if ICO_DIAG179
    if (cfg->set == RD_BENCH_SET_ONE && s_run.nVariants < 2 &&
        rd_bench_one_switch() != RD_BENCH_S_NONE) {
        /* the test build: the step's switch does not apply on this frame
           (its detection, the variants' plan, alone): no replay */
        out->stopped = RD_BENCH_FAILED;
        return out->stopped;
    }
    if (cfg->d179PicOnly) {
        s_run.nBlocks = 0; /* the picture check alone: no timed block (diag179_plan.h) */
    }
#endif
    /* the records before the bench are the game's */
    rd_bench_settle();
    /* the shadow count's form held for the run, from its first replay to its
       last (rd__shadow_count_bench_hold): its check and its trial, which
       draw another form on replays the wall clock picks, wait for play (the
       host's rd_nodual_bench_ab_local on fx-mali-loss timed the one-pass row
       at 33 passes and 219 draws, the seven draws' pass, where the nearly
       same frame timed 32 and 212; rd_cost_split_ab, rd_aura_cost_ab and
       rd_post_cost_ab's row of the shadow levels above the cap made a
       pipeline in its one timed replay, "its timed replays: 1 came back, 1
       made a pipeline", after its check at its first untimed replay began
       the trial; which pipeline no log says).  Held, a row draws one form
       at every replay, and its untimed ones make what it draws */
    rd__shadow_count_bench_hold(true);
    /* the calibration pass at every replay's walk end, the same work each
       time (rd_gpuclock.h): held for the frame's run */
    rd__gpuclock_hold(cfg->cal != 0);
    while (rd_perf_pop(NULL)) {}
    {
        /* the threads idle: the last replay's number is final (its record
           may still be pending in its slot; bench_run_collect() passes over it) */
        RdReplayWork lw;
        s_replayBefore = rd_perf_last_replay_work(&lw) ? lw.replay : 0u;
    }
    const bool fadesOff = rd__fades_fold_off_save(); /* put back with the switches */
    rd__fold_bench_hold(true); /* a row's walk past the reduction latches neither fold */
    int stopped = 0;
    if (cb && cb->status) {
        snprintf(text, sizeof(text), "Measuring the picture: frame %d of %d, getting ready", frame,
                 frames);
        cb->status(cb->user, text);
    }
    /* every variant once, untimed: what it makes is made now */
    for (int v = 0; v < s_run.nVariants && !stopped; v++) {
        s_run.info[v].removed = rd_bench_apply(b, &s_var[v]);
        uint32_t made0 = rd__stats_here()->pipelineCreates;
        if ((stopped = stopNow(cfg, cb)) == 0 && !post(b, -1, -1)) {
            stopped = RD_BENCH_LOST;
        }
        /* the pipelines this variant's replay asked for in the background
           (the discard-free twins', the fast build's, the one-pass blend's,
           the lean entries': play makes them a batch between pictures) made
           now and waited for, with the variant's switch still in force, then
           the variant drawn once more with them, so its timed replays draw
           through them.  Left to the background, a batch lands on a later
           row's replay, whose record then holds a pipeline made (bench_run_collect():
           excluded), and with the tool's one timed replay a row that row
           "did not run" (the host check's lavapipe runs: the row after the
           no-dual rows' batches, every other row timed) */
        /* and again while a replay of it still makes pipelines, up to
           RD_BENCH_WARM_MORE more: a row whose work is decided over several
           replays (the shadow levels at the scene's scale above the cap: the
           shadow count's check at the first shadowed scene at the new size,
           then its forms each timed on a replay of its own) made a pipeline
           in its one timed replay, so it had no sample ("no timed replay
           kept") and the run exited 1 (every variant ran: N - 1 of N) */
        for (int more = 0; more <= RD_BENCH_WARM_MORE && !stopped; more++) {
            rd_bench_settle();
            if (v == 0 && more == 0) {
                heldOut(cb); /* the baseline's picture, before any candidate's */
            }
            for (int t = 0; t < 8; t++) {
                rd__pipeline_twin_tick(true);
            }
            const uint32_t made1 = rd__stats_here()->pipelineCreates;
            bool again = made1 != made0 && more < RD_BENCH_WARM_MORE;
#if ICO_DIAG179
            again = again || (more == 0 && cfg->set == RD_BENCH_SET_ONE); /* the test build */
#endif
            if (!again) {
                break;
            }
            made0 = made1;
            if ((stopped = stopNow(cfg, cb)) == 0 && !post(b, -1, -1)) {
                stopped = RD_BENCH_LOST;
            }
        }
    }
#if ICO_DIAG179
    /* the test build: after the idle gap before this frame (its gentle
       rules), the baseline replayed until its picture time holds still (the
       last three within RD_D179_WARM_TOL of each other), at least
       RD_D179_WARM_LEAST_MS and at most RD_D179_WARM_MOST_MS, so the GPU's
       clock is back up before the first timed block, alike for base and
       variant (diag179_plan.h, the sizing) */
    if (!stopped && cfg->set == RD_BENCH_SET_ONE && !cfg->d179PicOnly) {
        (void)rd_bench_apply(b, &s_var[0]);
        const double w0 = rd__now_ms();
        const int p0 = s_posted;
        s_d179WarmStable = 0;
        while (!stopped && s_posted - p0 < RD_D179_WARM_POSTS) {
            if ((stopped = stopNow(cfg, cb)) == 0 && !post(b, -1, -1)) {
                stopped = RD_BENCH_LOST;
                break;
            }
            const double took = rd__now_ms() - w0;
            if (s_posted - p0 >= 4) {
                const double a = s_postMs[s_posted - 1] - s_postMs[s_posted - 2];
                const double c = s_postMs[s_posted - 2] - s_postMs[s_posted - 3];
                const double e = s_postMs[s_posted - 3] - s_postMs[s_posted - 4];
                const double lo = a < c ? (a < e ? a : e) : (c < e ? c : e);
                const double hi = a > c ? (a > e ? a : e) : (c > e ? c : e);
                s_d179WarmStable = lo > 0.0 && hi <= lo * (1.0 + RD_D179_WARM_TOL);
            }
            if ((s_d179WarmStable && took >= RD_D179_WARM_LEAST_MS) ||
                took >= RD_D179_WARM_MOST_MS) {
                break;
            }
        }
        s_d179WarmMs = rd__now_ms() - w0;
    }
#endif
    /* the baseline's picture time, for K */
    double pictureMs = 0.0;
    if (!stopped) {
        (void)rd_bench_apply(b, &s_var[0]);
        rd__cost_traffic_arm(); /* one of these baselines' traffic by piece (rd_cost_split.h) */
        for (int j = 0; j < 3 && !stopped; j++) {
            if ((stopped = stopNow(cfg, cb)) == 0 && !post(b, -1, -1)) {
                stopped = RD_BENCH_LOST;
            }
        }
        if (!stopped && s_posted >= 3) {
            pictureMs = (s_postMs[s_posted - 1] - s_postMs[s_posted - 3]) / 2.0;
        }
    }
    s_run.k = cfg->frameBudgetMs > 0.0
                  ? ico_bench_k(pictureMs, s_run.nBlocks, s_run.w, cfg->frameBudgetMs,
                                most < ICO_BENCH_K_LEAST ? most : ICO_BENCH_K_LEAST, most)
                  : most;
    for (int bl = 0; bl < s_run.nBlocks && !stopped; bl++) {
        const int v = s_run.block[bl].variant;
        (void)rd_bench_apply(b, &s_var[v]); /* the threads idle first */
        bench_run_collect(b);
        if (cb && cb->status) {
            snprintf(text, sizeof(text), "Measuring the picture: frame %d of %d, %d %%", frame,
                     frames, (bl * 100) / s_run.nBlocks);
            cb->status(cb->user, text);
        }
        for (int j = 0; j < s_run.w + s_run.k && !stopped; j++) {
            if ((stopped = stopNow(cfg, cb)) != 0) {
                break;
            }
            if (!post(b, bl, j >= s_run.w ? j - s_run.w : -1)) {
                stopped = RD_BENCH_LOST;
            }
        }
    }
    /* the picture check, after every timed block (bench_pic.h), and the
       condition of each difference it found */
    const bool hist = !stopped && picSet(cfg->set) && cfg->picRounds > 0;
    if (hist) {
        histOn(b); /* every compared replay from the same history */
    }
    if (!stopped) {
        stopped = picPhase(b, frame, frames, cfg, cb);
        if (!stopped && picSet(cfg->set)) {
            if (cb && cb->status) {
                snprintf(text, sizeof(text), "Checking the pictures: frame %d of %d, why", frame,
                         frames);
                cb->status(cb->user, text);
            }
            stopped = whyPhase(b, cfg, cb);
        }
        if (!stopped && picSet(cfg->set)) {
            stopped = gatePhase(b, frame, cfg, cb);
        }
        if (hist) {
            histOff(cb, frame);
        }
    } else {
        s_pic.why = "the bench stopped before it";
    }
    /* the last records in: three baseline replays more (not where the app
       leaves or the device is gone) */
    (void)rd_bench_apply(b, &s_var[0]);
    if (stopped != RD_BENCH_LEFT && stopped != RD_BENCH_LOST) {
        for (int j = 0; j < 3; j++) {
            if (!post(b, -1, -1)) {
                break;
            }
        }
    }
    rd_bench_settle();
    bench_run_collect(b);
    rd_bench_switches_restore();
    rd__shadow_count_bench_hold(false);
    rd__gpuclock_hold(false);
    rd__fold_bench_hold(false);
    rd__fades_fold_off_restore(fadesOff); /* a row's left-out reduction is not the game's */
    (void)rd_bench_mask(&b->f, b->orig, b->cls, 0, 0); /* the commands whole again */
    emit(b, cfg, cb);
    {
        /* the baseline's traffic by piece, once a frame (rd_cost_split.h) */
        static char tl[4096], line[4160];
        if (rd__cost_traffic_line(tl, sizeof(tl)) > 0) {
            snprintf(line, sizeof(line), "bench: frame %d | %s", frame, tl);
            say(cb, line);
        }
    }
    {
        /* the baseline's pieces in their order with their median GPU times, once a frame
           (rd_pass_order.h; its replays timed piece by piece, one every 250 ms) */
        static char po[6144], line[6272];
        if (s_order.replays > 0) {
            rd_pass_order_text(&s_order, po, sizeof(po));
            snprintf(line, sizeof(line),
                     "bench: frame %d | passes in order (the baseline's replays timed piece by "
                     "piece, one every 250 ms): %s",
                     frame, po);
            say(cb, line);
        }
    }
    {
        /* the floor's account of the picture, a line a layer (bench_plan.h
           ico_bench_floor_line; none without a floor row) */
        static char line[1024];
        for (int i = 0; ico_bench_floor_line(line, sizeof(line), &s_run, s_res, i) > 0; i++) {
            say(cb, line);
        }
    }
    {
        /* the vertex fetch rows ranked (rd_vfetch_rows.h; none without one) */
        static char line[1024];
        const int lead = snprintf(line, sizeof(line), "bench: frame %d | ", s_run.frame);
        if (lead > 0 && (size_t)lead < sizeof(line) &&
            rd__vf_rank_line(line + lead, sizeof(line) - (size_t)lead, &s_run, s_res) > 0) {
            say(cb, line);
        }
    }
    /* the lamp frames' undoings (rd_bench_pipes.h): what each made again,
       placed or held on this frame, every one put back above */
    for (int v = 1; v < s_run.nVariants; v++) {
        IcoBenchUndo u;
        rd_bench_undo_of(s_var[v].sw, &u);
        if (u.kind != ICO_BENCH_UNDO_NONE) {
            char line[1024];
            (void)ico_bench_undo_line(line, sizeof(line), frame, s_var[v].name, &u);
            say(cb, line);
        }
    }
    if (picSet(cfg->set)) {
        picEmit(cb, out);
    }
#if ICO_DIAG179
    if (s_sumFn) {
        RdBenchFrameSum fs;
        memset(&fs, 0, sizeof(fs));
        fs.frame = frame;
        fs.frames = frames;
        fs.kind = kind;
        fs.number = s_run.number;
        fs.nVariants = s_run.nVariants;
        fs.info = s_run.info;
        fs.res = s_res;
        fs.tally = s_tally;
        fs.picRan = s_pic.ran;
        fs.refHash = s_pic.refHash;
        fs.w = s_pic.w;
        fs.h = s_pic.h;
        fs.stopped = stopped;
        s_sumFn(s_sumUser, &fs);
    }
    /* the test build: the picture check's two readbacks freed with their
       frame (issue 179's memory rule: none held between frames) */
    free(s_ref);
    free(s_cur);
    s_ref = s_cur = NULL;
    s_picCap = 0;
#endif
    out->ran = ico_bench_variants_ran(s_res, s_run.nVariants);
    out->stopped = stopped;
    out->ms = rd__now_ms() - t0;
    return stopped;
}

/* ------------------------------------------------------ the window's run */

int rd_bench_run_kept(const RdBenchKept *kept, int n, const char *tmpPath, const RdBenchRunCfg *cfg,
                      const RdBenchRunCb *cb, RdBenchRunOut *out, int *framesRun)
{
    static RdBenchFrame b;
    char text[256];
    int stopped = RD_BENCH_DONE;
    memset(out, 0, sizeof(*out));
    *framesRun = 0;
    const double t0 = rd__now_ms();
    RdBenchRunCfg c = *cfg;
    if (rd_gpuclock_env() == 0) {
        c.cal = 0; /* ICO_RD_BENCH_CAL=0: the calibration pass off (rd_gpuclock.h) */
    }
    if (!(c.startMs > 0.0)) {
        c.startMs = t0; /* the cap from here */
    }
    int i = 0;
    for (; i < n && stopped == RD_BENCH_DONE; i++) {
        if (i > 0 && c.capMs > 0.0 && rd__now_ms() - c.startMs > c.capMs) {
            stopped = RD_BENCH_CAPPED; /* the cap before this frame: not begun (held on) */
            break;
        }
        if (!rd_bench_frame_load(&b, kept[i].bytes, kept[i].len, tmpPath)) {
            snprintf(text, sizeof(text),
                     "bench: frame %d of %d: %s (frame %u, %zu bytes) could not be loaded again "
                     "(the lines above say why): passed over",
                     i + 1, n, ico_bench_kind_name(kept[i].kind), kept[i].number, kept[i].len);
            say(cb, text);
            continue;
        }
        b.f.number = RD_BENCH_NUMBER_BASE + kept[i].number;
        RdBenchRunOut one;
        if (b.statueDraws || b.guardDraws) {
            snprintf(text, sizeof(text),
                     "bench: frame %d of %d: the hall's models in it: the statue (%s*) %u draws, "
                     "the guards (%s*) %u draws",
                     i + 1, n, RD_BENCH_STATUE_PREFIX, b.statueDraws, RD_BENCH_GUARD_PREFIX,
                     b.guardDraws);
            say(cb, text);
        }
        {
            /* the effects the frame holds (its commands' classes), so a
               reader sees which effect's rows apply to it */
            static const struct {
                int cls;
                const char *name;
            } kFx[] = {{RD_BENCH_C_MOTION_BLUR, "the motion blur"},
                       {RD_BENCH_C_SOFTEN, "the softening"},
                       {RD_BENCH_C_AURA, "the aura"},
                       {RD_BENCH_C_FOG, "the fog"},
                       {RD_BENCH_C_REDUCTION, "the reduction"},
                       {RD_BENCH_C_DOF, "the depth of field"},
                       {RD_BENCH_C_PASTE, "the glow's paste"}};

            char fx[160] = "";
            size_t at = 0;
            for (size_t k = 0; k < sizeof(kFx) / sizeof(kFx[0]); k++) {
                if (b.classCount[kFx[k].cls] == 0) {
                    continue;
                }
                const int m = snprintf(fx + at, sizeof(fx) - at, "%s%s (%u)", at ? ", " : "",
                                       kFx[k].name, b.classCount[kFx[k].cls]);
                if (m < 0 || (size_t)m >= sizeof(fx) - at) {
                    break;
                }
                at += (size_t)m;
            }
            char line[384];
            snprintf(line, sizeof(line),
                     "bench: frame %d of %d: %s holds %s (commands of each); list 11 %s", i + 1, n,
                     ico_bench_kind_name(kept[i].kind), at ? fx : "none of the effects",
                     b.listActions[11] ? "drawn" : "empty");
            say(cb, line);
        }
        s_keptNow = &kept[i];
        stopped = rd_bench_run_frame(&b, i + 1, n, kept[i].kind, &c, cb, &one);
        s_keptNow = NULL;
        c.csvHeader = false; /* once a run */
        out->variants += one.variants;
        out->ran += one.ran;
        out->picCompared += one.picCompared;
        out->picDiffering += one.picDiffering;
        (*framesRun)++;
        rd_bench_frame_free(&b);
        if (stopped == RD_BENCH_FAILED) {
            stopped = RD_BENCH_DONE; /* that frame had nothing to run: the next one */
        }
    }
    out->stopped = stopped;
    out->ms = rd__now_ms() - t0;
    out->begun = i; /* the loop's next index: every frame before it was begun */
    if (stopped == RD_BENCH_CAPPED && i < n) {
        /* the frames the cap left for the next pause and their variants,
           each loaded once to count them (the ended line says both) */
        static RdBenchVariant v[ICO_BENCH_VARIANTS];
        const double w0 = rd__now_ms();
        for (int j = i; j < n; j++) {
            out->waitFrames++;
            if (rd_bench_frame_load(&b, kept[j].bytes, kept[j].len, tmpPath)) {
                rd__tr_first(c.rows && trNamed(c.rows));
                rd__ppr_first(c.rows && ppNamed(c.rows));
                listUnder(c.rows, 1); /* the cap counts the rows the run takes alone */
                out->waitVariants +=
                    chooseRows(c.rows, v, rd_bench_variants_of(&b, c.set, v, ICO_BENCH_VARIANTS));
                listUnder(NULL, 0);
                rd_bench_frame_free(&b);
            }
        }
        out->waitMs = rd__now_ms() - w0;
    }
    return stopped;
}

/* ------------------------------------------------- rd_replay_tool --bench */

static void toolLine(void *user, const char *text)
{
    (void)user;
    printf("%s\n", text);
}

static void toolCsv(void *user, const char *text)
{
    (void)user;
    printf("bench csv: %s\n", text);
}

/* --bench-candidates DIR: a variant's first difference, its two pictures */
typedef struct ToolPics {
    const char *dir, *dump;
    int saved;
} ToolPics;

static void toolPicture(void *user, const RdBenchPicSave *s)
{
    ToolPics *t = user;
    char ref[1024], pic[1024];
    if (!t || !t->dir) {
        return;
    }
    snprintf(ref, sizeof(ref), "%s/bench-f%d-v%d-ref.png", t->dir, s->frame, s->key);
    snprintf(pic, sizeof(pic), "%s/bench-f%d-v%d-pic.png", t->dir, s->frame, s->key);
    const bool ok = rd_write_png(ref, s->ref, s->w, s->h, s->w * 4u, 0) &&
                    rd_write_png(pic, s->pic, s->w, s->h, s->w * 4u, 0);
    t->saved += ok;
    printf("bench: frame %d | %s | the first difference saved: %s: %s and %s, the frame %s "
           "(repeat %d, box %u,%u-%u,%u, %llu pixels)\n",
           s->frame, s->name, ok ? "written" : "NOT written", ref, pic, t->dump ? t->dump : "?",
           s->repeat, s->diff.x0, s->diff.y0, s->diff.x1, s->diff.y1,
           (unsigned long long)s->diff.pixels);
}

/* one baseline replay presented, the output read into *px (grown) */
static bool toolPresented(RdBenchFrame *b, uint8_t **px, size_t *cap, uint32_t *w, uint32_t *h)
{
    if (!rd_bench_post(b)) {
        return false;
    }
    rd_bench_settle();
    const size_t need = (size_t)g_rd.presentOutW * g_rd.presentOutH * 4u;
    if (need == 0) {
        return false;
    }
    if (need > *cap) {
        uint8_t *g = realloc(*px, need);
        if (!g) {
            return false;
        }
        *px = g;
        *cap = need;
    }
    return rd_read_presented(*px, w, h);
}

int rd_bench_tool(const RdFrame *f, int k, bool present, const char *picDir, const char *dump)
{
    static RdBenchFrame b;
    if (!present || !f) {
        printf("bench: --bench needs a present (--present WxH): the picture is compared\n");
        return 1;
    }
    if (!rd_bench_frame_adopt(&b, f)) {
        printf("bench: the frame could not be prepared (no memory)\n");
        return 1;
    }
    b.f.number = RD_BENCH_NUMBER_BASE + f->number;
    uint8_t *px[4] = {NULL, NULL, NULL, NULL};
    size_t cap[4] = {0, 0, 0, 0};
    uint32_t w[4] = {0}, h[4] = {0};
    RdBenchVariant base;
    memset(&base, 0, sizeof(base));
    (void)rd_bench_apply(&b, &base);
    bool ok = toolPresented(&b, &px[0], &cap[0], &w[0], &h[0]) &&
              toolPresented(&b, &px[1], &cap[1], &w[1], &h[1]);
    RdBenchRunCfg cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.w = 1;
    cfg.k = k;
    cfg.rounds = 1;
    cfg.every = ICO_BENCH_EVERY;
    cfg.startMs = rd__now_ms();
    cfg.presentMode = "headless";
    cfg.csvHeader = true;
    /* the calibration pass (rd_gpuclock.h): off here unless ICO_RD_BENCH_CAL=1
       (the host's lavapipe runs keep their length); the files' line once */
    cfg.cal = rd_gpuclock_env() == 1;
    if (cfg.cal) {
        char line[1600];
        (void)rd_gpuclock_probe_line(line, sizeof(line));
        printf("%s\n", line);
    }
    ToolPics pics = {picDir, dump, 0};
    if (picDir) {
        cfg.set = RD_BENCH_SET_CANDIDATES;
        cfg.picRounds = ICO_BENCH_PIC_ROUNDS_LEAST; /* the tests' rounds, no budget cut */
        cfg.picBudgetMs = 1.0e12;
        /* the tests' ICO_RD_BENCH_PIC_ROUNDS=N (2 .. the least): fewer rounds where a test's
           frame has many exact candidates (rd_bench_pic_ab: two still count the fake's
           difference at every second application, 1 of 2) */
        const char *pr = getenv("ICO_RD_BENCH_PIC_ROUNDS");
        if (pr && atoi(pr) >= 2 && atoi(pr) < cfg.picRounds) {
            cfg.picRounds = atoi(pr);
        }
    }
    /* the tests' words (no config key): the paired schedule's alternations
       (ICO_RD_BENCH_PAIRED=N, 1 .. ICO_BENCH_PAIRS_MAX) and the rows chosen as
       the remote's bench-run ROWS chooses them (ICO_RD_BENCH_ROWS=ROWS) */
    static IcoBenchRows rows;
    const char *pe = getenv("ICO_RD_BENCH_PAIRED");
    const char *re = getenv("ICO_RD_BENCH_ROWS");
    if (pe && pe[0] >= '1' && pe[0] <= '9') {
        cfg.pairs = atoi(pe) > ICO_BENCH_PAIRS_MAX ? ICO_BENCH_PAIRS_MAX : atoi(pe);
    }
    if (re && re[0]) {
        char why[256];
        if (ico_bench_rows_parse(re, &rows, why, sizeof(why)) != 0) {
            printf("bench: ICO_RD_BENCH_ROWS refused: %s\n", why);
            for (int i = 0; i < 4; i++) {
                free(px[i]);
            }
            rd_bench_frame_free(&b);
            return 1;
        }
        cfg.rows = &rows;
    }
    RdBenchRunCb cb = {NULL, NULL, toolLine, toolCsv, &pics, picDir ? toolPicture : NULL, NULL};
    RdBenchRunOut out;
    memset(&out, 0, sizeof(out));
    if (ok) {
        (void)rd_bench_run_frame(&b, 1, 1, ICO_BENCH_PAUSE, &cfg, &cb, &out);
        ok = toolPresented(&b, &px[2], &cap[2], &w[2], &h[2]) &&
             toolPresented(&b, &px[3], &cap[3], &w[3], &h[3]);
    }
    int rc = 0;
    if (!ok) {
        printf("bench: a baseline picture could not be presented or read\n");
        rc = 1;
    } else {
        printf("bench: %s; every variant ran: %d of %d\n", rd_bench_stop_words(out.stopped),
               out.ran, out.variants);
        if (picDir) {
            printf("bench: the picture check: %d pictures compared, %d differing, %d differences "
                   "saved in %s\n",
                   out.picCompared, out.picDiffering, pics.saved, picDir);
        }
        if (out.stopped != RD_BENCH_DONE || out.ran != out.variants) {
            rc = 1;
        }
        const size_t bytes = (size_t)w[1] * h[1] * 4u;
        const bool steady = w[0] == w[1] && h[0] == h[1] && memcmp(px[0], px[1], bytes) == 0;
        if (!steady) {
            printf("bench: the frame's picture differs from one baseline replay to the next (a "
                   "feedback effect): the pictures before and after the bench not compared\n");
        } else if (w[3] != w[1] || h[3] != h[1] || memcmp(px[3], px[1], bytes) != 0) {
            size_t diff = 0;
            if (w[3] == w[1] && h[3] == h[1]) {
                for (size_t i = 0; i < bytes; i++) {
                    diff += px[3][i] != px[1][i];
                }
            }
            printf("bench: the picture after the bench differs from the one before it (%zu bytes "
                   "of %zu; %ux%u against %ux%u)\n",
                   diff, bytes, w[3], h[3], w[1], h[1]);
            rc = 1;
        } else {
            printf("bench: the picture after the bench: the same bytes as before it (%ux%u)\n",
                   w[1], h[1]);
        }
    }
    for (int i = 0; i < 4; i++) {
        free(px[i]);
    }
    rd_bench_frame_free(&b);
    return rc;
}

/* the tests' ICO_RD_BENCH_WHY_FACTORS=N (N >= 1; no config key): at most N factors tried a
   variant in the why's condition step (rd_bench_pic_ab: its fake differs at every second
   application whatever else changes, so a few factors give its verdict; each factor costs
   WHY_ROUNDS x 2 replays); unset, every exact factor of the frame */
static int rd__why_factors_most(void)
{
    const char *e = getenv("ICO_RD_BENCH_WHY_FACTORS");
    const int n = e ? atoi(e) : 0;
    return n >= 1 ? n : ICO_BENCH_VARIANTS;
}

/* the baseline's picture handed to cb->held (RdBenchRunCb.held): DISPLAY
   read after the frame's first untimed replay of the baseline, the threads
   idle; nothing read without the callback (the tool's runs) */
static void heldOut(const RdBenchRunCb *cb)
{
    uint32_t w = 0, h = 0;
    if (cb && cb->held && readPicture(&w, &h) && w > 0 && h > 0) {
        cb->held(cb->user, s_cur, w, h);
    }
}
