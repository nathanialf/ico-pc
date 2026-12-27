/*
 * port/platform/window_perf_rank.c
 *
 * The window's performance lines by scene (window_perf_rank.h).
 */
#include "window_perf_rank.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>

#include "attempt_ledger.h"
#include "card_route_host.h" /* card_route_poll */
#include "cpu_who.h"         /* who had the processor */
#include "diag_host.h"       /* ico_diag_uptime: the heartbeat's seconds */
#include "ico_gamestate.h"
#include "ico_thread.h" /* ico_thread_now_ms: the seconds' clock (perf_secs.h) */
#include "log_cost.h"
#include "perf_secs.h" /* pictures a second by stage */
#include "rd_perf_more.h"
#include "rd_perf_split.h"   /* the pre-pass's stage stamp, the shadow levels, the stores */
#include "rd_perf_tick.h"    /* a tick's first pictures and those between ticks apart */
#include "rd_overlap.h"      /* the gap in numbers */
#include "rd_ring.h"         /* the upload ring's size and use */
#include "rd_tex_need.h"     /* textures changed but not drawn */
#include "rd_tex_phases.h"   /* palette scrolls drawn from kept states */
#include "rd.h"              /* rd_vu_prepass_on */
#include "rd_ab.h"           /* rd_ab_scenery_of: the in-play judge's scenery */
#include "rd_ab_run.h"       /* rd_ab_scenery: the in-play judge */
#include "rd_pp_judge.h"     /* rd_pp_title_scene: the pre-pass's timing */
#include "rd_occ_pay.h"      /* rd_occ_pay_play: the occlusion test's measure in play */
#include "../core/region.h"  /* stage_title: the boot logo and title's stage */
#include "../game/capsule.h" /* ico_capsule_cost_line: the anchors in the block */
#include "rd_ledger.h"       /* the scene ledger: the stage in play */
#include "rd_list_draws.h"
#include "rd_perf_rank.h"
#include "rd_perf_where.h"    /* where the time went: one table a block */
#include "rd_ratecard.h"      /* rd_rate_card_get: the where table's last line */
#include "rd_submit_thread.h" /* rd_thread_submit_ahead_now */
#include "dump_zip.h"         /* the captures' scene-ledger.txt */
#include "report.h"           /* the report's scene-ledger.txt */
#include "rhi.h"
#include "subtitle_text.h"     /* ui_subtitle_shown */
#include "window_cutscene.h"   /* which cutscene the block was in */
#include "window_clock_trap.h" /* window_clock_trap_ranked */
#include "window_diag.h"       /* the place's name in the log */
#include "window_lines.h"      /* window_log_cost_part */
#include "slow_judge.h"        /* slow_judge_block_hz: what a block is judged against */
#include "window_present.h"    /* window_slow_target_hz: the rate in force */
#include "pic_log_live.h"      /* the per-picture table and the rate clause */
#include "window_stall.h"      /* window_stall_tally_take, the where table's texts */
#include "linux_clocks.h"
#include "window_thermal.h"    /* the phone's heat and clocks */
#include "window_view_block.h" /* what was in view in a slow block */

/* the window's thread and the lifecycle's (SDL's posting thread) both
   reach the block and the run: every entry point holds the lock */
static SDL_SpinLock s_lock;
static RdPerfRankBlock s_block;
static RdPerfRankRun s_run;
static double s_runSeconds; /* the blocks' seconds since the last profile */
static unsigned s_profiles; /* profiles written */
static uint64_t s_endNs;    /* the last profile at an end (the lifecycle's, the close's) */
/* the last byte-bound fit that held this run (its ms a MB): the estimates'
   rate in a block whose own fit has no spread */
static double s_mbMs;
/* the block in progress's scene: its steps' time by kind, the stage and its
   name at the last step (the window's thread reads the game's state) */
static SceneShare s_share;
static int s_stage;
static CutsceneNote s_cut; /* which cutscene (window_cutscene.h) */
static char s_stageName[64];
/* the last block's info (the target rate for a block in progress) */
static RdPerfRankInfo s_lastInfo;
static bool s_haveLast;
/* the last block's records, and those through the submit thread */
static uint32_t s_lastN, s_lastSubN;

/* the block's presented pictures' GPU spans in order, each timed pass by
   pass or not (rd_perf_rank_stamp_cost_text: what the stamps cost, each
   stamped picture against its neighbours) */
static float s_span[RD_PERF_RANK_STAMP_SEQ];
static uint8_t s_spanStamped[RD_PERF_RANK_STAMP_SEQ];
static uint32_t s_spanN;
/* the block's pictures drawn anew (keep frames left out): their GPU work in
   the block's 1 ms bins, for the keep frames' clause's median
   (pic_keep_clause) */
static uint32_t s_drawnHist[RD_PERF_RANK_BINS];

/* the cost counters' block (rd_perf_more.h): the costs and compare lines */
static RdPerfMore s_more;
/* the split lines' block (rd_perf_split.h) */
static RdPerfSplit s_split;
/* the tick split line's block (rd_perf_tick.h; its state and helpers at
   the file's end) */
static void tick_add(const RdPerfRecord *r);
static void tick_line(const char *scene);
static void tick_reset(void);

void window_perf_rank_record(const RdPerfRecord *r, double vuInvocations)
{
    SDL_LockSpinlock(&s_lock);
    rd_perf_rank_add_record(&s_block, r, vuInvocations);
    rd_perf_more_add(&s_more, r, rd_vu_prepass_of(r));
    rd_perf_split_record(&s_split, r);
    tick_add(r);
    /* the shadow cuts' rows count from the record (rd.h: their counters) */
    ico_attempt_fire(ICO_ATT_DATE_ONE, r->dateOneShared);
    ico_attempt_fire2(ICO_ATT_DATE_ONE, r->dateOneRefused);
    ico_attempt_fire(ICO_ATT_EMPTY_SKIP, r->emptySkipped);
    ico_attempt_fire(ICO_ATT_NO_VOLUME_BREAK, r->noVolumeBreak);
    /* the subpass read's DATE set-ups (rd_subpass_probe.c): the stencil
       bit's set-ups are the read's own only where the row is on */
    if (ico_attempt_state_of(ICO_ATT_SUBPASS) == ICO_ATT_ON) {
        ico_attempt_fire(ICO_ATT_SUBPASS, r->dateStencilTakes);
    }
    if (r->gpuValid && !r->keep) {
        /* the work as the block counts it (rd_perf_rank_add_record) */
        const double work = r->gpuMs - r->gpuDisplayWaitMs;
        const int bin = work >= (double)(RD_PERF_RANK_BINS - 1) ? RD_PERF_RANK_BINS - 1
                        : work > 0.0                            ? (int)work
                                                                : 0;
        s_drawnHist[bin]++;
    }
    if (r->presented && r->gpuValid && !r->keep && s_spanN < RD_PERF_RANK_STAMP_SEQ) {
        s_span[s_spanN] = (float)r->gpuMs;
        s_spanStamped[s_spanN++] = r->passTimed ? 1u : 0u;
    }
    SDL_UnlockSpinlock(&s_lock);
}

void window_perf_rank_pieces(const RdPerfRecord *r, const RdPerfPass *p, uint32_t n)
{
    SDL_LockSpinlock(&s_lock);
    rd_perf_rank_add_pieces(&s_block, r, p, n);
    rd_perf_split_pieces(&s_split, p, n, rd_perf_pass_label);
    SDL_UnlockSpinlock(&s_lock);
}

void window_perf_rank_step(SceneKind kind, int stage, uint64_t ns)
{
    const char *name = ico_gs_stage_name_of(stage);
    static int s_placeStage = -1; /* this function's thread alone */
    if (stage != s_placeStage) {
        s_placeStage = stage;
        window_diag_place(stage, name); /* the place's name in the log */
    }
    {
        /* the bridge program's new lines, with the time (card_route_host.h) */
        RdReplayWork w;
        card_route_poll(ico_diag_uptime(), rd_perf_last_replay_work(&w) ? w.replay : 0u);
    }
    SDL_LockSpinlock(&s_lock);
    window_scene_note(&s_share, kind, ns);
    window_cutscene_step(&s_cut, kind, stage, ui_subtitle_shown());
    if (stage != s_stage ||
        strncmp(s_stageName, name != NULL ? name : "", sizeof s_stageName - 1)) {
        s_stage = stage;
        snprintf(s_stageName, sizeof s_stageName, "%s", name != NULL ? name : "");
    }
    SDL_UnlockSpinlock(&s_lock);
    /* the stage into the seconds (perf_secs.h: a change cuts the block)
       and the stall lines' medians (window_stall.h: a new stage's own) */
    perf_secs_window_step(stage, ico_thread_now_ms());
    pic_log_window_step((int)kind, stage); /* the per-picture rows' stage (pic_log_live.h) */
    /* the in-play judge times its attempts in scenery alone: play or a
       cutscene, never the title, the logo or a menu, and never in the boot
       logo and title's stage whatever its layout (rd_ab.h rd_ab_scenery_of:
       with Skip the opening on that stage sits on the scene layout past
       the judge's 2 s) */
    window_view_block_step(kind == SCENE_PLAY, SDL_GetTicksNS()); /* the camera, once a second */
    rd_ab_scenery(rd_ab_scenery_of(kind == SCENE_PLAY || kind == SCENE_SCENE, stage,
                                   ico_region_cur()->stage_title));
    /* the pre-pass's timing (a virtual graphics device alone) takes the
       title's scene too (rd_pp_judge.h) */
    rd_ab_title_scene(rd_pp_title_scene(kind != SCENE_TITLE && kind != SCENE_OTHER &&
                                            kind != SCENE_SCENE && kind != SCENE_PLAY,
                                        stage, ico_region_cur()->stage_title));
    /* the occlusion test is measured in play alone (rd_occ_pay.h: a window
       of the 10 s block counts when every replay in it began in play) */
    rd_occ_pay_play(kind == SCENE_PLAY);
    window_stall_stage(stage);
    /* the scene ledger (rd_ledger.h) on the game's thread, the one that
       records the frames: a new stage writes the stage before's lines; the
       bug report takes the kept stages (report.h ico_report_set_ledger) */
    static bool s_ledgerSet;
    if (!s_ledgerSet) {
        s_ledgerSet = true;
        ico_report_set_ledger(rd_ledger_report_text);
        ico_dump_zip_set_ledger(rd_ledger_report_text); /* the captures' zips */
    }
    rd_ledger_scene(stage, name);
}

double window_perf_rank_upload_ms(unsigned replays)
{
    static uint64_t s_last; /* window_slow_scene_upload_ms's */
    RhiStats st;

    rhi_get_stats(&st);
    return window_slow_scene_upload_ms(&s_last, st.textureUploadNs, replays);
}

void window_perf_rank_slow_left(const SlowSceneBlock *b)
{
    char line[320];

    if (window_slow_scene_left(line, sizeof line, b) > 0) {
        fprintf(stderr, "window: %s\n", line);
    }
}

/* the scene's key (window_scene_key): the stage and its name on every kind,
   the keep frames when they were most of the block's pictures (the black
   boot, a held screen) */
static void sceneName(SceneKind kind, int stage, const char *stageName, char *buf, size_t n)
{
    const bool keep = s_block.n && 2u * s_block.keep > s_block.n;
    (void)window_scene_key(buf, n, kind, stage, stageName, keep);
}

/* The block's most expensive list's draws by fragment entry and DATE mode
   when it is not list 0 (rd_list_draws.h; issue 179's list 3 in the deja
   scene); the block's look-ups taken every block.  On a tile-based GPU the
   stretch before list 0 is list 0's (the classes line's "before list 0 +
   list 0") */
static void list_draws_line(char *line, size_t cap)
{
    static RdListDraws d;
    double ms[RD_LIST_COUNT];

    rd_list_draws_take(&d);
    if (s_block.gpuN == 0) {
        return;
    }
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        ms[l] = s_block.listMs[l] / (double)s_block.gpuN;
    }
    if (s_block.tiler) {
        ms[0] += s_block.uploadGpuMs / (double)s_block.gpuN;
    }
    const int pick = rd_list_draws_pick(ms, RD_LIST_COUNT);
    if (pick > 0 && rd_list_draws_text(&d, pick, ms[pick], rd_list_draws_fs_name, line, cap) > 0) {
        fprintf(stderr, "window: %s\n", line);
    }
}

/* the profile's lines; the caller holds the lock.  partial: the block in
   progress too (its own line), named from the steps so far */
static void profile(const char *why, bool partial)
{
    static char line[2400];
    if (s_run.count == 0 && !(partial && s_block.n)) {
        return;
    }
    s_profiles++;
    fprintf(stderr, "window: performance profile (%s, %u scenes, profile %u of the run):\n", why,
            s_run.count, s_profiles);
    for (uint32_t i = 0; i < s_run.count; i++) {
        (void)rd_perf_rank_profile_text(&s_run, i, line, sizeof line);
        fprintf(stderr, "window: %s\n", line);
    }
    if (partial && s_block.n) {
        char scene[RD_PERF_RANK_NAME];
        sceneName(window_scene_dominant(&s_share), s_stage, s_stageName, scene, sizeof scene);
        RdPerfRankInfo info;
        memset(&info, 0, sizeof(info));
        if (s_haveLast) {
            info = s_lastInfo;
        }
        info.scene = scene;
        info.presentedFps = rd_perf_rank_partial_fps(&s_block);
        info.gameFps = info.gameRateFps = 0.0; /* not counted between blocks */
        info.prepass = rd_vu_prepass_on();
        info.earlierMbMs = s_mbMs;
        static RdPerfRankVerdict v;
        rd_perf_rank_verdict(&s_block, &info, &v);
        (void)rd_perf_rank_partial_text(&s_block, &info, &v, line, sizeof line);
        fprintf(stderr, "window: %s\n", line);
    }
}

static void window_perf_rank_block_lines(const WindowPerfBlock *in);

/* The attempt ledger (attempt_ledger.h): its start line at the first
   block and again when a state changed (the first 8 changes, then every
   100th), its block line and the stalls' tally (stall_coincide.h) every
   block */
static void ledger_lines(void)
{
    static uint32_t s_serial;
    static unsigned s_starts;
    static int s_said;
    /* the start line is over 2 KB on every device class with v0.11.6's
       rows and their reasons (2054 to 2391 bytes measured over
       attempt_ledger_test's seven classes before the old robust-access
       row): a 2 KB buffer cut its last rows */
    static char text[4096];
    if (!s_said) {
        /* the slow-scene capture in two steps runs on every platform (its
           fallbacks counted by the capture, window_dump_auto.c) */
        ico_attempt_decide_capture();
    }
    {
        /* the Adreno attempt (rhi_pass_row.h): its state from the device's
           row, every block (a switch of the graphics API makes a device
           again); its count the block's growth of the passes begun as
           VkRenderPass objects, only while the row holds (the counters
           start from 0 when the backend is made again); its second the
           block's stalls (ico_attempt_block_text: the high queue
           priority's row that counted them was taken off, issues 215 and
           123) */
        static uint64_t s_passLast;
        const char *row = rhi_limits()->passObjectsRow;
        RhiStats st;
        rhi_get_stats(&st);
        ico_attempt_decide_pass_objects(row);
        if (row != NULL) {
            ico_attempt_fire(ICO_ATT_ADRENO_A, st.passObjects >= s_passLast
                                                   ? st.passObjects - s_passLast
                                                   : st.passObjects);
        }
        s_passLast = st.passObjects;
        /* the flat outputs reach the device only with the VU pre-pass on
           (the Adreno 740's is off by its device table; a self-test or
           the record can turn it off after the start) */
        ico_attempt_flat0_reach(rd_vu_prepass_on());
    }
    const uint32_t serial = ico_attempt_serial();
    if (!s_said || serial != s_serial) {
        s_serial = serial;
        s_said = 1;
        const unsigned n = ++s_starts;
        if (n <= 8u || n % 100u == 0u) {
            /* in parts that each fit the buffer (attempt_ledger.h
               ico_attempt_start_part): one line on every device class
               measured, a second where the rows' reasons outgrow it */
            for (int row = 0; row < ICO_ATT_COUNT;) {
                (void)ico_attempt_start_part(text, sizeof text, &row);
                fprintf(stderr, "window: %s%s\n", text, n > 1u ? " (a state changed)" : "");
            }
        }
    }
    char tally[512];
    const int stalls = window_stall_tally_take(tally, sizeof tally);
    if (ico_attempt_block_text(text, sizeof text, stalls) > 0) {
        fprintf(stderr, "window: %s\n", text);
    }
    if (tally[0] != '\0') {
        fprintf(stderr, "window: %s\n", tally);
    }
}

void window_perf_rank_block(const WindowPerfBlock *in)
{
    window_log_cost_mark("the display and slow scene lines"); /* before it (log_cost.h) */
    window_perf_rank_block_lines(in);
    {
        /* the replay capsule's anchors in the block: their copies stopped
           the host loop for this long (capsule.h), the pictures of those
           moments late by as much */
        char cap[256];

        if (ico_capsule_cost_line(cap, sizeof cap) > 0) {
            fprintf(stderr, "window: %s\n", cap);
        }
    }
    {
        /* the block's pictures a second by stage, then each second's GPU
           span, triangles, fixed-work passes and longest present interval,
           and the block's present intervals against the game's tick
           (perf_secs.h); the records before the first block dropped (in
           NULL) */
        static char secs[1024], more[2048], iv[512], ph[2048], th[512];
        const double tickMs = in != NULL && in->paceHz > 0 ? 1000.0 / (double)in->paceHz : 0.0;
        /* the phone's heat and clocks: once what is readable, then each
           second's and the block's (perf_secs.h, before its block ends) */
        window_thermal_open_line();
        linux_clocks_line(); /* on Linux: read now, once a block (linux_clocks.h) */
        (void)perf_secs_window_phone_lines(ico_thread_now_ms(), window_thermal_cpus(), ph,
                                           sizeof ph, th, sizeof th);
        if (perf_secs_window_block_lines(ico_thread_now_ms(), tickMs, secs, sizeof secs, more,
                                         sizeof more, iv, sizeof iv) > 0 &&
            in != NULL) {
            fprintf(stderr, "window: %s\n", secs);
            if (more[0] != '\0') {
                fprintf(stderr, "window: %s\n", more);
            }
            if (iv[0] != '\0') {
                fprintf(stderr, "window: %s\n", iv);
            }
            if (ph[0] != '\0') {
                fprintf(stderr, "window: %s\n", ph);
            }
            if (th[0] != '\0') {
                fprintf(stderr, "window: %s\n", th);
            }
        }
    }
    if (in != NULL) {
        ledger_lines();
    }
    {
        /* who had the processor (cpu_who.h): read at every block's end on
           this thread, said for play and cutscenes */
        static char who[768];

        if (cpu_who_block(in != NULL && (in->kind == SCENE_PLAY || in->kind == SCENE_SCENE), who,
                          sizeof who) > 0) {
            fprintf(stderr, "window: %s\n", who);
        }
    }
    window_log_cost_part(LOG_COST_RANK);
}

/* One table: where the block's time went (rd_perf_where.h), the
   attempts', the phone's and the stalls' texts from their owners, and the
   rate card of this start (rd_ratecard.h rd_rate_card_get: measured or
   read back on this thread at start-up and after a graphics API switch)
   for its last line */
static void where_lines(const RdPerfRankInfo *info, const RdPerfRankVerdict *v)
{
    static char attempts[1536], on[1400], phone[384], stalls[160], line[4096];
    static RdRateCard card;
    static RdPerfWhereRates rates;
    const char *aheadWhy = rd_thread_submit_ahead_off_why();
    (void)ico_attempt_on_text(on, sizeof on);
    snprintf(attempts, sizeof attempts, "submit ahead %s%s%s; %s",
             rd_thread_submit_ahead_now() ? "on" : "off",
             !rd_thread_submit_ahead_now() && aheadWhy != NULL ? " " : "",
             !rd_thread_submit_ahead_now() && aheadWhy != NULL ? aheadWhy : "", on);
    (void)window_stall_where_phone(phone, sizeof phone);
    (void)window_stall_where_stalls(stalls, sizeof stalls);
    rd_perf_where_rates_of(rd_rate_card_get(&card) ? &card : NULL,
                           rhi_backend_kind_name(rhi_backend()), &rates);
    const RdPerfWhereExtra x = {rd_perf_post_name,
                                attempts,
                                phone,
                                stalls,
                                &rates,
                                rhi_limits() != NULL && rhi_limits()->tiler};
    for (unsigned i = 0; i < RD_PERF_WHERE_LINES; i++) {
        if (rd_perf_where_text(&s_block, info, v, &x, i, line, sizeof line) > 0) {
            fprintf(stderr, "window: %s\n", line);
        }
    }
}

static void window_perf_rank_block_lines(const WindowPerfBlock *in)
{
    SDL_LockSpinlock(&s_lock);
    if (in == NULL || s_block.n == 0) {
        rd_perf_rank_block_reset(&s_block);
        memset(s_drawnHist, 0, sizeof s_drawnHist);
        rd_perf_more_reset(&s_more);
        rd_perf_split_reset(&s_split);
        window_view_block_end(false, false, 0, "", &s_more);
        tick_reset();
        window_scene_reset(&s_share);
        s_spanN = 0;
        s_lastN = s_lastSubN = 0;
        SDL_UnlockSpinlock(&s_lock);
        window_further_drop();
        {
            char none[8];
            (void)rd_overlap_block_take(none, sizeof none); /* the block's gap figures go too */
        }
        return; /* no replays: a movie, a pause in the background */
    }
    char scene[RD_PERF_RANK_NAME];
    sceneName(in->kind, in->stage, in->stage == s_stage ? s_stageName : "", scene, sizeof scene);
    const double gameRate = in->paceHz > 0 ? (double)in->paceHz / 2.0 : 0.0;
    RdPerfRankInfo info;
    memset(&info, 0, sizeof(info));
    info.scene = scene;
    info.presentedFps = in->presentedFps;
    info.gameFps = in->gameFps;
    info.gameRateFps = gameRate;
    info.targetFps = slow_judge_block_hz(in->original, gameRate, window_slow_target_hz());
    /* a tick's: a verdict holds them against the tick, two vsync steps */
    info.stepCpuMs = 2.0 * in->stepCpuMs;
    info.readWaits = in->readWaits;
    if (in->readWaits > 0 && in->gameFps > 0.0 && in->seconds > 0.0) {
        info.readWaitMs = in->readWaitMs / (in->gameFps * in->seconds);
        info.readWaitMeanMs = in->readWaitMs / in->readWaits;
    }
    info.tiler = rhi_limits()->tiler;
    info.prepass = rd_vu_prepass_on();
    info.earlierMbMs = s_mbMs;

    static RdPerfRankVerdict v;
    RdPerfRankRates rates;
    rd_perf_rank_verdict(&s_block, &info, &v);
    rd_perf_rank_rates(&s_block, s_mbMs, &rates);
    if (rates.smallGood) {
        s_mbMs = rates.mbMs; /* the next blocks' rate where their own fit fails */
    }

    static char line[4096], ranked[2400];
    double expectFps; /* what the block's times and the rate in force allow */
    {
        /* the rate clause (pic_log.h pic_rate_clause): the shown rate
           against what the pictures' times allow (with pictures between
           frames the game's two steps and the reads in series: (2P - S) /
           C a frame) and the rate in force, marked under 0.9 of the lower */
        size_t at = (size_t)rd_perf_rank_scene_text(&s_block, &info, &v, line, sizeof line);
        if (at < sizeof line) {
            at += window_cutscene_text(&s_cut, line + at, sizeof line - at);
        }
        const double frameMs = in->original || in->paceHz <= 0 ? 0.0
                               : in->paceHz == 50              ? 40.0
                                                               : 2.0 * 16.683333;

        expectFps = pic_rate_expected(s_block.gpuN ? v.workMs : -1.0, v.ownMs,
                                      window_slow_target_hz(), frameMs, info.stepCpuMs);
        if (at < sizeof line) {
            const size_t r = pic_rate_clause(info.presentedFps, s_block.gpuN ? v.workMs : -1.0,
                                             v.ownMs, window_slow_target_hz(), frameMs,
                                             info.stepCpuMs, line + at, sizeof line - at);
            /* the keep frames apart (a stage load's held picture): the
               pictures drawn anew's own GPU time, mean and median */
            (void)pic_keep_clause(s_block.keepGpuN, s_block.gpuN, v.keepWorkMs, v.drawnWorkMs,
                                  rd_perf_rank_hist_median(s_drawnHist), line + at + r,
                                  sizeof line - at - r);
        }
    }
    fprintf(stderr, "window: %s\n", line);
    window_further_line(info.presentedFps, expectFps);
    s_block.tiler = info.tiler; /* before list 0 and list 0 as one there */
    (void)rd_perf_rank_classes_text(&s_block, rd_perf_pass_label, 6, line, sizeof line);
    fprintf(stderr, "window: %s\n", line);
    list_draws_line(line, sizeof line);
    (void)rd_perf_rank_rates_text(&s_block, &rates, line, sizeof line);
    fprintf(stderr, "window: %s\n", line);
    (void)rd_perf_rank_slowest_text(&s_block, rd_perf_pass_label, 5, line, sizeof line);
    fprintf(stderr, "window: %s\n", line);
    if (rd_perf_rank_stamp_cost_text(s_span, s_spanStamped, s_spanN, line, sizeof line) > 0) {
        fprintf(stderr, "window: %s\n", line); /* both kinds in the block */
    }
    (void)rd_perf_rank_ranked_text(&info, &v, ranked, sizeof ranked);
    /* a CPU clock dip against the blocks before, with what the performance
       hint said (clock_trap.h; the owner's Pixel at one picture a tick) */
    window_clock_trap_ranked(ranked, sizeof ranked);
    if (v.below) {
        /* every block below the rate: the 10 s summaries are the rate limit */
        fprintf(stderr, "window: %s\n", ranked);
    }
    /* and what was in view in it, in play (view_block.h) */
    window_view_block_end(in->kind == SCENE_PLAY, v.below, in->stage, scene, &s_more);
    /* the costs a device's next change would cut, and the fields two logs
       of one scene are compared by (rd_perf_more.h) */
    if (rd_perf_more_cost_text(&s_more, line, sizeof line) > 0) {
        fprintf(stderr, "window: %s\n", line);
    }
    (void)rd_perf_more_compare_text(&s_more, scene, info.tiler, rhi_limits()->robustText, line,
                                    sizeof line);
    fprintf(stderr, "window: %s\n", line);
    rd_perf_more_reset(&s_more);
    /* the split lines (rd_perf_split.h): the VU pre-pass's end at the compute
       stage against the picture before's, the shadow levels by pass, the
       stores by target */
    if (rd_perf_split_stage_text(&s_split, line, sizeof line) > 0) {
        fprintf(stderr, "window: %s\n", line);
    }
    if (rd_perf_split_shadow_text(&s_split, line, sizeof line) > 0) {
        fprintf(stderr, "window: %s\n", line);
    }
    if (rd_perf_split_store_text(&s_split, rd_perf_target_name, line, sizeof line) > 0) {
        fprintf(stderr, "window: %s\n", line);
    }
    rd_perf_split_reset(&s_split);
    /* the block's shown pictures, a tick's first apart from those between
       ticks (rd_perf_tick.h; none without a picture with an alpha) */
    tick_line(scene);
    /* the gap in numbers (rd_overlap.h): pictures recorded and handed to the
       GPU while the one before ran, the uploads over an unfinished reader,
       the time from such a write's submission to that reader's end, on the
       CPU's clock */
    if (rd_overlap_block_take(line, sizeof line) > 0) {
        fprintf(stderr, "window: %s\n", line);
    }
    /* the textures whose content changes and comes back (rd_tex_phases.h) */
    if (rd_tex_phases_block(line, sizeof line) > 0) {
        fprintf(stderr, "window: %s\n", line);
    }
    /* and those no draw samples (rd_tex_need.h) */
    if (rd_tex_need_block(line, sizeof line) > 0) {
        fprintf(stderr, "window: %s\n", line);
    }
    /* the upload ring's size and use (rd_ring.h) */
    if (rd_ring_block(line, sizeof line) > 0) {
        fprintf(stderr, "window: %s\n", line);
    }
    where_lines(&info, &v);
    rd_perf_rank_run_add(&s_run, &s_block, &info, &v, in->seconds, ranked);
    s_lastInfo = info;
    s_lastInfo.scene = NULL; /* the block's own buffer */
    s_haveLast = true;
    s_lastN = s_block.n;
    s_lastSubN = s_block.subN;
    s_runSeconds += in->seconds;
    if (s_runSeconds >= 300.0) {
        s_runSeconds = 0.0;
        profile("every 300 s of the run", false);
    }
    rd_perf_rank_block_reset(&s_block);
    memset(s_drawnHist, 0, sizeof s_drawnHist);
    tick_reset();
    window_scene_reset(&s_share);
    s_spanN = 0;
    SDL_UnlockSpinlock(&s_lock);
}

void window_perf_rank_run_end(void)
{
    SDL_LockSpinlock(&s_lock);
    if (rd_perf_rank_profile_due(&s_endNs, SDL_GetTicksNS())) {
        profile("the run's end", true);
    }
    SDL_UnlockSpinlock(&s_lock);
}

void window_perf_rank_lifecycle(void *user, int terminating)
{
    (void)user;
    SDL_LockSpinlock(&s_lock);
    if (rd_perf_rank_profile_due(&s_endNs, SDL_GetTicksNS())) {
        profile(terminating ? "the app ending" : "the app going to the background", true);
    }
    SDL_UnlockSpinlock(&s_lock);
}

size_t window_perf_rank_cpu_note(char *out, size_t cap)
{
    SDL_LockSpinlock(&s_lock);
    const uint32_t n = s_lastN, sub = s_lastSubN;
    SDL_UnlockSpinlock(&s_lock);
    if (cap == 0) {
        return 0;
    }
    out[0] = '\0';
    if (sub == 0) {
        return 0;
    }
    const int w = snprintf(
        out, cap, "; the CPU adds the submit thread's submit and present in %u of %u replays", sub,
        n);
    if (w < 0) {
        out[0] = '\0';
        return 0;
    }
    return (size_t)w < cap ? (size_t)w : cap - 1;
}

/* The tick split line's block (rd_perf_tick.h): every record the window
   takes, the line after the perf scene line, reset with the block; under
   s_lock as the block's others */
static RdPerfTick s_tick;
static bool s_tickInit;

static void tick_reset(void)
{
    rd_perf_tick_reset(&s_tick);
    s_tickInit = true;
}

static void tick_add(const RdPerfRecord *r)
{
    if (!s_tickInit) {
        tick_reset();
    }
    rd_perf_tick_add(&s_tick, r);
}

static void tick_line(const char *scene)
{
    static char line[1024];

    if (s_tickInit && rd_perf_tick_text(&s_tick, scene, line, sizeof line) > 0) {
        fprintf(stderr, "window: %s\n", line);
    }
}
