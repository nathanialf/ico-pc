/*
 * port/platform/window_present.c
 *
 * The window's presentation loop (window_present.h): the pace after each
 * simulation step, under the vsync lock or on the timer path, and the one
 * present it makes at a time.
 */
#include "window_present.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "audio_host.h"
#include "diag_host.h"
#include "display_clock.h"
#include "further_held.h"
#include "host_loop.h"
#include "rd.h"
#include "rd_submit.h"
#include "rd_tex.h"
#include "rd_thread.h"
#include "render_thread.h"
#include "rhi.h"
#include "slow_judge.h"
#include "ui_fps.h"
#include "video_options.h"
#include "window_disc.h"
#include "window_lines.h"
#include "window_speed.h" /* Game speed */
#include "window_start.h" /* the start-up screen ends at the first game frame */
#include "pic_log_live.h" /* the per-picture table's held rows */
#ifdef __ANDROID__
#include "android/gpu_driver_android.h"
#endif

/* the names window_host.c's code has for the shared state */
#define s_pres g_windowPres
#define s_deadline g_windowDeadline

WindowPres g_windowPres;
Uint64 g_windowDeadline;

static int s_pollRestarted; /* the poll's restart at the first game frame, once */

/* The idle ask (pace_policy.h pace_rt_fill, PACE_FILL_DEFAULT): a further present
   asked of the rule only with the render thread idle, the pipe planned by
   the GPU's mean and corrected by what has ended, the slot ahead's job end */
static const bool k_fill = PACE_FILL_DEFAULT != 0;

/* The pacer more than RESYNC_NS behind: the lag is dropped (counted) */
static void resync(Uint64 now)
{
    s_pres.statResyncs++;
    s_pres.statDropped += now - s_deadline;
    s_deadline = now;
}

/* pace_owed_resync's inputs (issue 248): the game thread's waits for the
   pictures' reads since the last call (rd_thread_read_wait_ns) and a
   picture's typical reads (the render thread's estimate; 0: not known) */
static void reads_owed_in(uint64_t *waitNs, uint64_t *typNs)
{
    const uint64_t t = rd_thread_read_wait_ns();
    IcoRtPlan p;

    *waitNs = t >= s_pres.owedWaitAt ? t - s_pres.owedWaitAt : 0;
    s_pres.owedWaitAt = t;
    *typNs = ico_render_thread_plan(&p) ? p.readsNs : 0;
}

/* The timer paths' pace end: the lag dropped when more than RESYNC_NS
   behind, past what the pictures' reads left (pace_owed_resync) */
static void resync_judge(Uint64 now)
{
    uint64_t waitNs, typNs;
    const unsigned kept = s_pres.owed.kept;

    reads_owed_in(&waitNs, &typNs);
    if (pace_owed_resync(&s_pres.owed, now > s_deadline ? now - s_deadline : 0, waitNs, typNs,
                         RESYNC_NS)) {
        resync(now);
    }
    s_pres.statKept += s_pres.owed.kept - kept;
    if (s_pres.owed.keptMaxNs > s_pres.statKeptNs) {
        s_pres.statKeptNs = s_pres.owed.keptMaxNs;
    }
    s_pres.owed.keptMaxNs = 0;
}

/* The display changes since the last call (rd.h rd_display_change_take_ns): at
   Frame rate Original a pause of the host, at the close they came before and at
   the pace; at the other rates the resync has it, as before */
void window_change_paused(bool original)
{
    const Uint64 ns = rd_display_change_take_ns(), now = SDL_GetTicksNS();

    if (ns == 0 || !original || s_deadline == 0) {
        return;
    }
    const Uint64 pause = pace_change_pause(ns, now > s_deadline ? now - s_deadline : 0);

    window_pace_paused(pause);
    window_orig_slept(ns - pause);
}

/* A game frame closed in the step before this pace: its time is closeAt
   (when that step was due) */
static int frame_seen(Uint64 closeAt)
{
    const uint32_t fn = rd_frame_number();

    if (fn == s_pres.frame) {
        return 0;
    }
    s_pres.frame = fn;
    s_pres.tickPrev = s_pres.tickAt;
    s_pres.tickAt = closeAt;
    if (!s_pollRestarted) {
        /* the first game frame (the opening scene follows it)
           restarts the surface-size poll's every-present spell */
        s_pollRestarted = 1;
        rhi_surface_poll_restart();
        /* and ends the start-up screen: its line, the record of the
           start's times (window_start.h) */
        window_start_finish();
    }
    s_pres.statFrames++;
    return 1;
}

static bool rt_present_gpu(void); /* at the file's end */

bool window_fifo_waits(void)
{
    return pace_fifo_waits(s_pres.fifoLock != 0, rhi_present_mailbox());
}

/* The steps wait for no picture's reads (pace_policy.h pace_step_reads_free) */
static bool steps_reads_free(void)
{
    return pace_step_reads_free(rd_thread_reads_beside(), s_pres.closeWaited, s_pres.betweenWaited);
}

/* The rule's question at now from the render thread's estimates p */
static void rt_ask(PaceRtAsk *q, const IcoRtPlan *p, Uint64 now, Uint64 refresh, Uint64 period,
                   bool asMade)
{
    memset(q, 0, sizeof(*q));
    q->nowNs = now;
    q->dueNs = s_deadline;
    q->periodNs = period;
    /* each step by its own kind: the next one and the one after, closing a
       frame or between frames (pace_policy.h pace_step_plan_ns) */
    {
        const bool next = pace_step_closes(s_pres.sinceClose, 1, s_pres.frameSteps);
        const bool after = pace_step_closes(s_pres.sinceClose, 2, s_pres.frameSteps);

        q->stepNs = pace_step_plan_ns(&s_pres.stepEst, next, period);
        q->afterNs = pace_step_plan_ns(&s_pres.stepEst, after, period);
        q->nextBetween = !next;
        /* the frame planned whole: the closing step and the step between
           after it, which waited for no picture last time, share the frame's
           two periods (pace_policy.h pace_step_frame_planned) */
        q->afterBetween =
            pace_step_frame_planned(s_pres.sinceClose, s_pres.frameSteps, s_pres.betweenWaited);
        /* what the steps wait for: no picture's reads while the game goes on
           beside them and the last steps did.  Not in a back-off: three
           counted misses the pictures made say that they hold the steps
           (rt_further_hold judges its end by the steps' waits alone) */
        q->readsFree = s_pres.stepEst.backoff == 0 && steps_reads_free();
    }
    q->sinceNs = p->sinceNs;
    q->readsNs = p->readsNs;
    q->pictureNs = p->pictureNs;
    q->presentNs = p->presentNs;
    q->refreshNs = refresh;
    q->cpuNs = p->cpuNs;
    q->interpNs = p->interpNs;
    q->submitNs = p->submitNs;
    q->submitOn = p->submitOn;
    q->gpuNs = s_pres.gpuNs;
    q->paced = s_pres.budget.paced;
    q->asMade = asMade;
    if (k_fill) {
        /* The idle ask: the pipe by the larger of the GPU records' median and
           mean (pace_rt_fill_gpu_ns); with the slot ahead the jobs' ends by
           the GPU's (PaceRtAsk.slotAhead) and its typical and longest
           lately (PaceStepEst.gpuTyp, gpuLongNs) */
        if (s_pres.gpuHist.count != 0) {
            q->gpuNs = pace_rt_fill_gpu_ns(&s_pres.gpuHist);
        }
        q->slotAhead = p->slotAhead;
        /* OpenGL ES's swap: its wait the GPU's on the picture before, which
           the slot ahead plans (pace_policy.h PaceRtAsk.presentGpu) */
        q->presentGpu = rt_present_gpu();
        /* OpenGL ES's hand-overs keep the pipe's ends, corrected at its idle
           asks alone (pace_policy.h PaceRtAsk.backendGles), not switched by
           the above */
        q->backendGles = rhi_backend() == RHI_BACKEND_OPENGL_ES;
        if (q->slotAhead) {
            q->gpuTypNs = pace_rt_typ_ns(&s_pres.stepEst.gpuTyp);
            q->gpuLongNs = s_pres.stepEst.gpuLongNs;
        }
    }
    /* the picture a present makes now: a keep frame's planned by the keep
       frames' own GPU time (pace_policy.h pace_rt_post_gpu_ns) */
    q->postGpuNs = pace_rt_post_gpu_ns(rd_last_frame_keep(), &s_pres.keepTyp, q->gpuNs);
}

/* A further present of a frame already shown, handed to the render thread
   now (pace_policy.h pace_rt_further_ask): held when it would make a game
   step miss its period (PACE_RT_MISS, only while the steps wait for a
   picture's reads, PaceRtAsk.readsFree: the next step, whose first renderer
   call waits for them, or the one after it, behind the next new
   frame's own picture, would start later than its slack past its due
   time), not whenever it would touch the next step.  Its cost on this
   thread (s_pres.cost) is only the hand-over; the render thread's own
   times are its estimates (render_thread.h ico_render_thread_plan), the
   step's its own (s_pres.stepEst), the pipeline's the prediction from the
   presents handed over (s_pres.rtPipe) with the GPU's time a picture
   (s_pres.gpuNs).  Paced (vsync off or mailbox), also held while the
   picture in progress runs past its estimate (PACE_RT_OVERRUN: the drain
   would hold this thread for an end not known) and, unless the pictures
   go as made (vsync off, uncapped: pace_rt_as_made) or the submit thread
   runs (its job holds the present's wait), while the presents wait for
   the display or the GPU (PACE_RT_BEHIND).  Never with the thread
   off or in sync mode, where the cost is the whole picture.  Every ask
   and the rule's working go to the 10 s line and the decision trace
   (render_thread.h ico_render_thread_note_ask).  The hold's why,
   PACE_RT_GO for none */
static PaceRtHold rt_further_hold(Uint64 now, Uint64 refresh, Uint64 period, bool asMade)
{
    IcoRtPlan p;
    PaceRtAsk q;
    PaceRtTrace t;

    if (!ico_render_thread_plan(&p)) {
        return PACE_RT_GO;
    }
    rt_ask(&q, &p, now, refresh, period, asMade);
    if (k_fill && p.sinceNs == 0) {
        /* The idle ask: asked with the render thread idle (the pace waited for
           it): the pipe's ends of the pictures done are what is known of
           them (pace_policy.h pace_rt_pipe_idle), counted for the block */
        ico_render_thread_note_cap(pace_rt_pipe_cap_ns(&s_pres.rtPipe, &q, p.endNs));
        ico_render_thread_note_fix(pace_rt_pipe_idle(&s_pres.rtPipe, &q, p.endNs, p.byFence));
    }
    const PaceRtHold why = pace_rt_further_trace(&q, &s_pres.rtPipe, &t);

    if (why == PACE_RT_GO || why == PACE_RT_MISS) {
        ico_render_thread_note_ask(&q, &t, (int)why);
    }
    if (s_pres.stepEst.backoff != 0 && s_pres.stepEst.judgedFrame == 0) {
        /* backed off: whether the frame's first further picture, the one
           the back-off holds, would have fitted under the normal plan: the
           back-off's evidence (pace_policy.h PaceStepEst,
           pace_step_normal_fits), what the steps wait for as it is without
           the back-off */
        q.readsFree = steps_reads_free();
        pace_step_est_judge(
            &s_pres.stepEst,
            pace_step_normal_fits(&s_pres.stepEst, &q, &s_pres.rtPipe,
                                  pace_step_closes(s_pres.sinceClose, 1, s_pres.frameSteps),
                                  pace_step_closes(s_pres.sinceClose, 2, s_pres.frameSteps)));
    }
    return why;
}

/* The even cadence (rd.h rd_present_even_hold): for a further present, the
   time from now at which the step rule (rt_further_hold's question, asked
   of the pure rule at later times, pace_rt_further_trace) would first hold
   one handed over then, within limitNs; 0 when it would not (or holds it
   now: the guard's own) */
static double even_rule_ms(Uint64 now, Uint64 limitNs, Uint64 refresh, Uint64 period, bool asMade)
{
    IcoRtPlan p;
    PaceRtAsk q;
    PaceRtTrace t;

    if (!ico_render_thread_plan(&p)) {
        return 0.0;
    }
    for (Uint64 dt = 0; dt <= limitNs; dt += 500000ull) {
        rt_ask(&q, &p, now + dt, refresh, period, asMade);
        if (pace_rt_further_trace(&q, &s_pres.rtPipe, &t) != PACE_RT_GO) {
            return dt == 0 ? 0.0 : (double)dt / 1e6;
        }
    }
    return 0.0;
}

/* A present handed to the render thread at now: the pipeline's prediction
   (pace_policy.h PaceRtPipe) takes it, its reads' end by the estimates */
static void rt_pipe_posted(Uint64 now, Uint64 refresh, Uint64 period)
{
    IcoRtPlan p;
    PaceRtAsk q;

    if (!ico_render_thread_plan(&p)) {
        memset(&s_pres.rtPipe, 0, sizeof(s_pres.rtPipe));
        return;
    }
    rt_ask(&q, &p, now, refresh, period, false);
    {
        /* the plan's reading of the submit thread, when it changes (the
           log says which fence the further pictures were planned by) */
        static int s_on = -1;

        if ((int)q.submitOn != s_on) {
            s_on = (int)q.submitOn;
            if (q.submitOn) {
                fprintf(stderr,
                        "window: step rule: the submit thread on (%s): the further pictures "
                        "planned with two pictures in flight, the present's wait the submit "
                        "thread's (none held for it)\n",
                        q.submitNs != 0 ? "the next picture waits for its job"
                                        : "the frame slots apart");
            } else {
                fprintf(stderr,
                        "window: step rule: the submit thread off: the further pictures "
                        "planned with the picture before's fence while the presents wait "
                        "half a refresh or more (held then on the paced path: mailbox, or vsync "
                        "off with a cap); the GPU's predicted ends held to the pictures it can "
                        "have, at its longest picture lately, at each idle ask%s\n",
                        q.backendGles ? "" : " and each hand-over");
            }
        }
    }
    /* the pipe's ends held to what it can hold first, with no submit thread
       (pace_policy.h pace_rt_pipe_hand), the cut counted for the block */
    ico_render_thread_note_hand(pace_rt_pipe_hand(&s_pres.rtPipe, now, &q));
}

/* A miss's GPU time for the lines: "the GPU's longest picture around it
   X ms against a typical Y ms" (no record: not known) */
static void step_pic_text(char *out, size_t n, const PaceStepMiss *m)
{
    if (m->picNs == 0) {
        snprintf(out, n, "the GPU's times around it not known");
    } else if (m->typNs == 0) {
        snprintf(out, n, "the GPU's longest picture around it %.1f ms, no typical yet",
                 (double)m->picNs / 1e6);
    } else {
        snprintf(out, n, "the GPU's longest picture around it %.1f ms against a typical %.1f ms",
                 (double)m->picNs / 1e6, (double)m->typNs / 1e6);
    }
}

/* What the step rule's note judged, began and ended (pace_policy.h
   PaceStepEvent): an outlier miss, a counted one, a back-off's start with
   its three misses and its end, each its own line, the first 8 then every
   100th */
static void step_events(const PaceStepEst *e, uint64_t tickNs)
{
    const PaceStepEvent *ev = &e->ev;
    char a[112], b[112], c[112];

    if (ev->judged == PACE_STEP_OUTLIER && ev->byReads) {
        ico_log_limited("window: step rule reads outlier miss",
                        "window: step rule: an outlier miss, not counted toward the back-off: the "
                        "miss %u steps ago (late by %.1f ms) came with a picture whose own reads "
                        "on the render thread took %.1f ms against a typical %.1f ms (over %u/%u "
                        "of it, among the pictures from %u steps before it to %u after); %u "
                        "outlier misses so far (%u by a picture's reads), %u counted",
                        e->steps - ev->miss.at, (double)ev->miss.lateNs / 1e6,
                        (double)ev->miss.picNs / 1e6, (double)ev->miss.typNs / 1e6,
                        PACE_STEP_OUTLIER_NUM, PACE_STEP_OUTLIER_DEN, PACE_STEP_JUDGE_BEFORE,
                        PACE_STEP_JUDGE_AFTER, e->outliers, e->readOutliers, e->counted);
    } else if (ev->judged == PACE_STEP_OUTLIER) {
        ico_log_limited("window: step rule outlier miss",
                        "window: step rule: an outlier miss, not counted toward the back-off: the "
                        "miss %u steps ago (late by %.1f ms) came with a picture the GPU took %.1f "
                        "ms against a typical %.1f ms (over %u/%u of the median of the %u before "
                        "it, among the pictures from %u steps before it to %u after); %u outlier "
                        "misses so far, %u counted",
                        e->steps - ev->miss.at, (double)ev->miss.lateNs / 1e6,
                        (double)ev->miss.picNs / 1e6, (double)ev->miss.typNs / 1e6,
                        PACE_STEP_OUTLIER_NUM, PACE_STEP_OUTLIER_DEN, (unsigned)PACE_HIST_LEN,
                        PACE_STEP_JUDGE_BEFORE, PACE_STEP_JUDGE_AFTER, e->outliers, e->counted);
    } else if (ev->judged == PACE_STEP_COUNTED && ev->began) {
        step_pic_text(a, sizeof(a), &e->cnt[0]);
        step_pic_text(b, sizeof(b), &e->cnt[1]);
        step_pic_text(c, sizeof(c), &e->cnt[2]);
        ico_log_limited("window: step rule back-off",
                        "window: step rule: back-off of at most %u steps after the third miss the "
                        "pictures caused within %u steps, each counted (no outlier picture around "
                        "it): %u steps ago late by %.1f ms (%s), %u steps ago late by %.1f ms "
                        "(%s), %u steps ago late by %.1f ms (%s): the pictures between frames "
                        "planned at the whole period until a frame's picture between frames "
                        "would have fitted the normal plan %u frames in a row; %u such back-offs "
                        "so far, %u misses of the pictures' (%u under %.0f ms, %u counted, %u "
                        "outliers), %u the game's own",
                        PACE_STEP_BACKOFF_STEPS, PACE_STEP_MISS_WINDOW, e->steps - e->cnt[0].at,
                        (double)e->cnt[0].lateNs / 1e6, a, e->steps - e->cnt[1].at,
                        (double)e->cnt[1].lateNs / 1e6, b, e->steps - e->cnt[2].at,
                        (double)e->cnt[2].lateNs / 1e6, c, pace_step_fit_frames(tickNs),
                        e->backoffs, e->pictureMisses, e->smallMisses,
                        (double)PACE_STEP_MISS_FLOOR_NS / 1e6, e->counted, e->outliers,
                        e->gameMisses);
    } else if (ev->judged == PACE_STEP_COUNTED) {
        step_pic_text(a, sizeof(a), &ev->miss);
        ico_log_limited("window: step rule counted miss",
                        "window: step rule: the miss %u steps ago (late by %.1f ms) counted toward "
                        "the back-off (%s: no outlier); %u counted in the last %u steps (the "
                        "third begins it)",
                        e->steps - ev->miss.at, (double)ev->miss.lateNs / 1e6, a,
                        pace_step_est_recent(e), PACE_STEP_MISS_WINDOW);
    }
    if (ev->ended == PACE_STEP_END_FIT) {
        ico_log_limited("window: step rule back-off end",
                        "window: step rule: back-off ended after %u steps: the pictures between "
                        "frames fitted in %u consecutive frames (half a second of %.1f ms "
                        "frames); %u ended so, %u at the limit",
                        ev->endSteps, ev->endFrames, (double)tickNs / 1e6, e->fitEnds,
                        e->limitEnds);
    } else if (ev->ended == PACE_STEP_END_LIMIT) {
        ico_log_limited("window: step rule back-off end",
                        "window: step rule: back-off ended at its limit of %u steps (the pictures "
                        "between frames fitted in the last %u consecutive frames of the %u "
                        "needed); %u ended so, %u by the pictures fitting",
                        PACE_STEP_BACKOFF_STEPS, ev->endFrames, pace_step_fit_frames(tickNs),
                        e->limitEnds, e->fitEnds);
    } else if (ev->ended == PACE_STEP_END_MISS) {
        ico_log_limited("window: step rule back-off end",
                        "window: step rule: back-off ended after %u steps: its own steps missed "
                        "by the pictures 3 times within %u steps, as often as the steps that "
                        "began it (the whole period did not bring them in on time); none begins "
                        "again until the pictures' misses over %.0f ms stop for %u steps; %u "
                        "ended so",
                        ev->endSteps, PACE_STEP_MISS_WINDOW, (double)PACE_STEP_MISS_FLOOR_NS / 1e6,
                        PACE_STEP_MISS_WINDOW, e->missEnds);
    }
    if (ev->refused) {
        ico_log_limited("window: step rule back-off refused",
                        "window: step rule: a third counted miss within %u steps began no "
                        "back-off: one ended by its own steps' misses and the pictures' misses "
                        "over %.0f ms have not stopped for %u steps since; %u so far",
                        PACE_STEP_MISS_WINDOW, (double)PACE_STEP_MISS_FLOOR_NS / 1e6,
                        PACE_STEP_MISS_WINDOW, e->restRefused);
    }
}

/* The step that ran before this pace (the timer path, s_deadline its
   deadline now): its own time (the step less its waits for a picture's
   reads) into the step's estimate, a miss of its period into the plan
   (pace_policy.h PaceStepEst: nothing under the floor, the margin widened
   over it, judged two steps on by the GPU's times around it: an outlier
   miss, or counted, the whole period after the third counted in the
   window until the pictures between frames fit again), a closed frame's
   judgement into the back-off's evidence (pace_step_est_frame), all into
   the 10 s line; with the further presents planned by the render thread
   each miss and what was judged, begun and ended is named, the first 8
   then every 100th */
static void step_note(Uint64 period, bool closed)
{
    const Uint64 now = SDL_GetTicksNS();
    const uint64_t waits = rd_thread_read_wait_ns();
    const uint64_t waited = waits >= s_pres.readWaitAt ? waits - s_pres.readWaitAt : 0;
    const Uint64 prevEnd = s_pres.stepEndAt;

    s_pres.readWaitAt = waits;
    s_pres.stepEndAt = now;
    s_pres.stepReadsNs = waited;
    if (s_pres.paceEnd == 0) {
        return; /* no step measured yet */
    }
    const uint64_t own = s_pres.stepNs > waited ? s_pres.stepNs - waited : 0;
    /* when it had to end: its deadline, or for a step that closed a frame
       planned whole (the step between before it waited for no picture) the
       frame's end less the step between's plan (pace_policy.h
       pace_step_end_by_ns): the closing step may end past its own period by
       design there, and only the step between has to fit its own.  Only
       where further pictures are planned (interpolation on): Frame rate
       Original's steps are judged as before */
    const Uint64 endBy = pace_step_end_by_ns(s_deadline, period,
                                             closed && s_pres.frameSteps >= 2u &&
                                                 !s_pres.betweenWaited && rd_interpolation_active(),
                                             pace_step_plan_ns(&s_pres.stepEst, false, period));
    const bool missed = now > endBy;
    const uint64_t late = missed ? now - endBy : 0;

    if (closed) {
        s_pres.closeWaited = waited >= pace_wake_ns(&s_pres.wake);
    } else {
        /* the frame after it is planned whole only while the step between
           waits for no picture's reads (pace_step_frame_planned) */
        s_pres.betweenWaited = waited >= pace_wake_ns(&s_pres.wake);
    }
    const bool backedOff = s_pres.stepEst.backoff != 0;
    /* whose miss: the pictures' only when their holds on this step (the
       presents' run past its due time, its waits for a picture's reads)
       made it, by at least the floor (2 ms); a long step of the game's own
       (a load, a compile, a bug report's capture, the disc), the lateness
       one carries into the next start, or a hold under the floor, is the
       game's and changes nothing */
    const uint64_t presentsLate = pace_step_start_late(s_pres.paceEnd, s_deadline - period, prevEnd,
                                                       pace_wake_ns(&s_pres.wake));
    const bool byPictures = pace_step_by_pictures(missed, late, presentsLate, waited);
    /* the step's typical time by its kind (closing a frame or between
       frames), the game's loading work left out: disc reads, texture
       decodes, pipelines made in the step (window_host.c keeps their counts
       at the last pace's end; window_hold_line names the same) */
    bool load;
    {
        IcoStepProfile prof;
        const RdTexCacheStats *tc = rdtex_stats();
        const RdStats *rs = rd_get_stats();

        ico_host_step_profile(&prof);
        load = prof.cdReads != 0 || prof.loading != 0 ||
               (tc != NULL && tc->decodes != s_pres.decodes) ||
               (rs != NULL && rs->pipelineCreates != s_pres.pipeCreates);
    }
    PaceStepTyp *typ = &s_pres.stepEst.typ[closed ? 1 : 0];
    const unsigned skipped0 = typ->skipped;

    pace_step_typ_note(typ, own, period, load);
    {
        /* a picture whose own reads ran far over their typical since the
           last step: a miss around it is the picture's, not the plan's
           (pace_policy.h pace_step_est_reads) */
        uint64_t rOwn, rTyp;

        if (ico_render_thread_take_reads_over(&rOwn, &rTyp)) {
            pace_step_est_reads(&s_pres.stepEst, rOwn, rTyp);
        }
    }
    const PaceStepAct act = pace_step_est_note(&s_pres.stepEst, own, missed, late, byPictures);
    const PaceStepEst *e = &s_pres.stepEst;
    /* the game's frame length (as the pace's tick): the back-off's evidence
       is half a second of frames */
    uint64_t tick = s_pres.tickPrev ? s_pres.tickAt - s_pres.tickPrev : 2 * period;

    tick = tick < period ? period : (tick > 4 * period ? 4 * period : tick);
    if (closed) {
        (void)pace_step_est_frame(&s_pres.stepEst, tick);
    }
    ico_render_thread_note_step(
        waited, missed, late, backedOff, pace_step_plan_ns(&s_pres.stepEst, true, period),
        pace_step_plan_ns(&s_pres.stepEst, false, period), e->widenNs, e->typ[1].meanNs,
        pace_step_typ_dev_ns(&e->typ[1]), typ->skipped != skipped0, (int)act, &e->ev);
    if (!rd_interpolation_active() || ico_render_thread_mode() != FM_MODE_ON) {
        return;
    }
    step_events(e, tick);
    if (!missed) {
        return;
    }
    /* what the miss did to the plan (pace_policy.h PaceStepEst) */
    if (act == PACE_STEP_WIDEN) {
        ico_log_limited("window: step rule margin",
                        "window: step rule: the margin widened by %.1f ms to %.1f ms after a miss "
                        "the pictures caused (late by %.1f ms, %.1f ms of it waiting for a "
                        "picture, %.1f ms the presents ran past the step's start; %u counted "
                        "toward the back-off in the last %u steps): the next pictures are held "
                        "that much earlier, the widening falling an eighth a step; whether it "
                        "counts is judged in %u steps, by the GPU's times of the pictures around "
                        "it; %u misses of the pictures' so far (%u under %.0f ms), %u the game's "
                        "own",
                        (double)late / 1e6, (double)e->widenNs / 1e6, (double)late / 1e6,
                        (double)waited / 1e6, (double)presentsLate / 1e6, pace_step_est_recent(e),
                        PACE_STEP_MISS_WINDOW, PACE_STEP_JUDGE_AFTER + 1u, e->pictureMisses,
                        e->smallMisses, (double)PACE_STEP_MISS_FLOOR_NS / 1e6, e->gameMisses);
    } else if (act == PACE_STEP_SMALL) {
        ico_log_limited("window: step rule small miss",
                        "window: step rule: a miss the pictures caused under %.0f ms (late by %.1f "
                        "ms, %.1f ms of it waiting for a picture, %.1f ms the presents ran past "
                        "the step's start): inside the rule's margin, nothing changed; %u such "
                        "misses so far, %u of the pictures' in all, %u the game's own",
                        (double)PACE_STEP_MISS_FLOOR_NS / 1e6, (double)late / 1e6,
                        (double)waited / 1e6, (double)presentsLate / 1e6, e->smallMisses,
                        e->pictureMisses, e->gameMisses);
    } else {
        ico_log_limited("window: step missed its period",
                        "window: the game step missed its period by %.1f ms (it took %.1f "
                        "ms, %.1f ms of it waiting for a picture, %.1f ms the presents ran past "
                        "its start): the game's own time, not the pictures': the pictures "
                        "between frames are planned as before (%u such misses so far, %u the "
                        "pictures')",
                        (double)late / 1e6, (double)s_pres.stepNs / 1e6, (double)waited / 1e6,
                        (double)presentsLate / 1e6, e->gameMisses, e->pictureMisses);
    }
}

/* One rd_present at alpha a, timed (s_pres.cost) and counted; false when
   nothing was presented.  Its waits from the backend's counts: the
   display's (s_pres.displayWaitNs), the GPU's (fenceWaitNs) and both for
   the lock (lockWaitNs) */
static int present_once(float a, Uint64 refresh, Uint64 period)
{
    RhiStats before, st;
    /* the replay's waits for the render thread's picture before (rd_submit.h) */
    const uint64_t handWait0 = rd_submit_waited_ns();
    /* the presents handed over that failed there, known at this one's
       drain (rd_thread.h) */
    const uint32_t failed0 = rd_thread_failed_presents();
    /* and this thread's waits for a picture's reads inside the hand-over */
    const uint64_t readWait0 = rd_thread_read_wait_ns();
    /* and its renderer calls' waits for the render thread there (the UI's
       layers collected before the hand-over) */
    const uint64_t guardWait0 = ico_render_thread_guard_ns();

    rhi_get_stats(&before);
    Uint64 t0 = SDL_GetTicksNS();
    ico_diag_present_enter();
    /* the present whole on the render thread, the interpolation included
       (rd_thread.h): returns once it is handed over, after the one before
       it finished */
    const int ok = rd_present_post(a);
    ico_diag_present_leave();
    const Uint64 now = SDL_GetTicksNS();
    {
        /* the picture handed over before this one failed on the render
           thread: it was counted as presented, so the block's count takes
           it back (the frame rate counter and the lock's slot keep it) */
        static unsigned s_failLines;
        const uint32_t lost = rd_thread_failed_presents() - failed0;

        if (lost != 0) {
            s_pres.statPresents = s_pres.statPresents > lost ? s_pres.statPresents - lost : 0;
            s_failLines += lost;
            if (s_failLines <= 8 || s_failLines % 100 == 0) {
                fprintf(stderr,
                        "window: render thread: a picture handed over was not presented (%u so "
                        "far): taken out of the block's present count\n",
                        rd_thread_failed_presents());
            }
        }
    }

    s_pres.cost = now - t0;
    {
        /* the first present on a swapchain made since the last one (a
           frame rate change's rebuild in video_apply, a size event,
           fullscreen, a rebuild this present found necessary): what it
           took past a refresh (the first acquire, the compositor taking
           the new chain: ~140 ms on NVIDIA's Windows driver) is the
           rebuild's, a pause of the host.  Under the lock it is paused out
           after this pace (pace_lock_vsync keeps its own due time); on
           the timer path now, before the deadline is judged (applied after
           the pace, the lag would be judged first and dropped: a resync, a
           black screen, at most frame rate changes) */
        rhi_get_stats(&st);
        const Uint64 pause =
            pace_first_present_pause(st.swapchains, &s_pres.swapchains, s_pres.cost, refresh);

        if (pause != 0 && s_pres.lockN != 0) {
            s_pres.pausePendingNs += pause;
        } else if (pause != 0) {
            window_pace_paused(pause);
            t0 += pause; /* the present as if it started a refresh before its return */
        }
        s_pres.cost -= pause; /* the present's own time, a refresh: what the history and the
                                 loop's judgement of the next present see */
    }
    {
        /* The idle ask's guard: the hand-over's own time, less its wait for the
           render thread's picture before (the drain) */
        const Uint64 drain = rd_submit_waited_ns() - handWait0;

        s_pres.handCost = s_pres.cost > drain ? s_pres.cost - drain : 0;
    }
    s_pres.stepCallNs += s_pres.cost;
    if (!ok) {
        /* left out: the render thread still on the picture before at the
           step's end (rd_thread.h "a slow picture"); the wait for it is no
           cost of this present's */
        s_pres.leftOut = rd_present_left_out();
        s_pres.stepHeldNs += s_pres.leftOut ? s_pres.handCost : s_pres.cost;
        /* its waits, as a present's handed over (below): for the picture
           before alone, not the last present's figures again */
        s_pres.lockWaitNs = s_pres.displayWaitNs = s_pres.cost - s_pres.handCost;
        s_pres.fenceWaitNs = 0;
        return 0;
    }
    /* how long it waited: the backend's own blocked time in it (Vulkan:
       the acquire, the present and the fence waits; D3D12: the frame
       latency wait, Present and the fence waits), which leaves out the
       replay's own CPU time; the whole present where the backend times
       nothing (then all of it the display's).  Never more than the present
       (a rebuild's first present is paused out above).  The acquire and the
       present are the display's (FIFO's full queue), the fence waits the
       GPU's: the present allowance excuses the first only, or the whole
       wait where the fence waits hold the display's (pace_display_wait:
       OpenGL with vsync on, issue 126) */
    s_pres.fenceHoldsDisplay = st.fenceWaitsHoldDisplay && s_pres.vsync;
    if (rd_submit_async()) {
        /* handed to the render thread, its present still to come (the
           counters are the hand-over's, rhi.h rhi_set_call_guard): the
           display's wait is the acquire counted since the last hand-over
           and this present's wait for the render thread's picture before
           (its present with no submit thread, and the wait for room in the
           present queue made at its end, Direct3D 11's frame latency wait,
           rd_thread.h rd__room_ahead_take; with the submit thread the drain
           is the render thread's alone), the GPU's the fence waits; never
           more than the present */
        const Uint64 disp = (st.acquireNs - before.acquireNs) + (rd_submit_waited_ns() - handWait0);
        const Uint64 fence = st.fenceWaitNs - before.fenceWaitNs;

        s_pres.lockWaitNs = disp + fence < s_pres.cost ? disp + fence : s_pres.cost;
        s_pres.displayWaitNs =
            pace_display_wait(disp, fence, s_pres.cost, s_pres.fenceHoldsDisplay);
        s_pres.fenceWaitNs = fence < s_pres.cost ? fence : s_pres.cost;
    } else if (st.presents != before.presents &&
               st.acquireNs + st.presentNs + st.fenceWaitNs != 0) {
        const Uint64 disp = (st.acquireNs - before.acquireNs) + (st.presentNs - before.presentNs);
        const Uint64 fence = st.fenceWaitNs - before.fenceWaitNs;

        s_pres.lockWaitNs = disp + fence < s_pres.cost ? disp + fence : s_pres.cost;
        s_pres.displayWaitNs =
            pace_display_wait(disp, fence, s_pres.cost, s_pres.fenceHoldsDisplay);
        s_pres.fenceWaitNs = fence < s_pres.cost ? fence : s_pres.cost;
    } else {
        s_pres.lockWaitNs = s_pres.cost;
        s_pres.displayWaitNs = s_pres.cost;
        s_pres.fenceWaitNs = 0;
    }
    /* how long it held this thread, for the present allowance (pace_policy.h
       PaceBudget.heldNs, pace_present_held_ns) */
    s_pres.stepHeldNs += pace_present_held_ns(rd_submit_async(), s_pres.cost, s_pres.lockWaitNs,
                                              rd_thread_read_wait_ns() - readWait0,
                                              ico_render_thread_guard_ns() - guardWait0);
    if (s_pres.presentInfoPending) {
        /* the present that took F12's armed capture (photo_pump names it) */
        s_pres.presentInfoHave = rd_last_present_info(&s_pres.presentInfo);
        s_pres.presentInfoPending = 0;
    }
    /* the cost smoothed over the last presents, with hysteresis;
       a present is slower with an effects program loaded */
    s_pres.paceSlow = pace_slow_present(&s_pres.paceHist, s_pres.cost, refresh, period,
                                        rhi_injector_name() != NULL);
    /* the start-up log line, after the cost */
    window_boot_log(a);
    s_pres.lastPresent = t0;
    s_pres.lastReturn = now;
    s_pres.presentedFrame = s_pres.frame;
    s_pres.statPresents++;
    ui_fps_present();
#ifdef __ANDROID__
    ico_gpu_driver_android_presented(); /* the driver's trial */
#endif
    return 1;
}

/* the vsync lock's window side (pace_policy.h PaceLockIo) */
typedef struct LockIoCtx {
    Uint64 refresh, period;
} LockIoCtx;

static uint64_t lock_io_now(void *u)
{
    (void)u;
    return SDL_GetTicksNS();
}

static bool lock_io_present(void *u, float a)
{
    const LockIoCtx *c = u;

    /* its waits: present_once (lockWaitNs, displayWaitNs) */
    const bool fresh = s_pres.presentedFrame != s_pres.frame;
    const uint64_t waited0 = ico_render_thread_present_waited_ns();
    const int ok = present_once(a, c->refresh, c->period);

    /* its wait for the picture before, made or left out: the lateness it
       leaves is not the in-betweens' (pace_policy.h PaceBudget) */
    s_pres.lock.budget.pictureWaitNs += ico_render_thread_present_waited_ns() - waited0;
    if (!ok) {
        s_pres.lockLeftOut[fresh ? 1 : 0] += s_pres.leftOut ? 1u : 0u;
        return false;
    }
    /* the timer path's late skip closes with any present (pace_late_skip):
       back on it after the lock, its next frame may be skipped again */
    s_pres.skipRun.open = false;
    window_disp_present(c->refresh); /* the display line's counts */
    return true;
}

/* the lock's rule for a present that waited for the display: the wait
   lock_io_present measured */
static uint64_t lock_io_waited(void *u, uint64_t costNs)
{
    (void)u;
    (void)costNs;
    return s_pres.lockWaitNs;
}

/* the present allowance's excuse: the last present's wait for the display
   alone (present_once) */
static uint64_t lock_io_display_waited(void *u, uint64_t costNs)
{
    (void)u;
    (void)costNs;
    return s_pres.displayWaitNs;
}

/* The present allowance's events after a pace_budget_step (its counts
   before given): the drop, climb and GPU budget lines
   (pace_budget_event_text), the first 8 then every 100th */
static void budget_lines(const PaceBudget *b, unsigned drops, unsigned climbs, unsigned paced,
                         Uint64 period)
{
    const PaceBudgetWaits w = {s_pres.cost,
                               s_pres.fenceWaitNs,
                               s_pres.displayWaitNs,
                               s_pres.gpuNs,
                               s_pres.stepNs,
                               period,
                               s_pres.fenceHoldsDisplay,
                               true,
                               window_disc_wait_ns()};
    char t[1024];

    if (b->drops != drops) {
        pace_budget_event_text(b, PACE_BUDGET_TEXT_DROP, &w, t, sizeof(t));
        /* the failed probes counted apart from the first drops */
        if (b->probeFailed != 0) {
            ico_log_limited("window: presents probe failed", "window: %s", t);
        } else {
            ico_log_limited("window: presents held", "window: %s", t);
        }
    }
    if (b->climbs != climbs) {
        pace_budget_event_text(b, PACE_BUDGET_TEXT_CLIMB, &w, t, sizeof(t));
        ico_log_limited("window: presents back", "window: %s", t);
    }
    if (b->pacedChanges != paced) {
        pace_budget_event_text(b, PACE_BUDGET_TEXT_PACED, &w, t, sizeof(t));
        ico_log_limited("window: presents paced", "window: %s", t);
    }
}

/* the window on the screen: off it, nothing is presented */
static bool lock_io_visible(void *u)
{
    (void)u;
    return !s_pres.offScreen;
}

static void lock_io_sleep(void *u, uint64_t ns)
{
    const Uint64 now = SDL_GetTicksNS();

    (void)u;
    if (now < ns) {
        SDL_DelayPrecise(ns - now);
    }
}

/* the display's timing of presents (rhi_present_timing) */
static uint64_t lock_io_present_id(void *u)
{
    (void)u;
    return rhi_present_last_id();
}

/* a picture handed over: its present is made on another thread, and its id
   comes with one of the next vsyncs (rd_submit.h rd_present_id_take) */
static uint32_t lock_io_present_no(void *u)
{
    (void)u;
    return rd_present_posted_no();
}

static int lock_io_id_take(void *u, uint32_t *no, uint64_t *id, uint64_t *tookNs)
{
    RdPresentId p;

    (void)u;
    if (!rd_present_id_take(&p)) {
        return 0;
    }
    *no = p.no;
    *id = p.id;
    *tookNs = p.tookNs;
    return 1;
}

static int lock_io_shown(void *u, uint64_t *id, uint64_t *ns)
{
    (void)u;
    return rhi_present_timing_next(id, ns);
}

/* the vblank clock (display_clock.h): the next vblank noted */
static int lock_io_vblank(void *u, uint64_t *ns)
{
    const LockIoCtx *c = u;

    return window_disp_take(c->refresh, ns);
}

/* Words for the lock's display clock (PaceLock.clockKind and .clock), for
   the lock's first line and its changes */
static const char *lock_clock_words(const PaceLock *L, char *buf, size_t len)
{
    char name[64];

    if (L->clockKind == PACE_CLOCK_KIND_SHOWN) {
        switch (L->clock) {
        case PACE_CLOCK_ON:
            return "display timing in use";
        case PACE_CLOCK_LEFT_ERROR:
            return "display timing stopped (a wait on a present failed); presenting fifo until "
                   "the display settings change";
        default:
            return "display timing left (it gave a refresh more than 1 % off the one the "
                   "display reports); presenting fifo until the display settings change";
        }
    }
    if (L->clockKind == PACE_CLOCK_KIND_VBLANK) {
        switch (L->clock) {
        case PACE_CLOCK_ON:
            snprintf(buf, len, "display clock vblank (output %s)",
                     ico_display_clock_name(name, sizeof(name)));
            return buf;
        case PACE_CLOCK_LEFT_ERROR:
            return "display clock stopped (a wait for a vblank failed); the grid on the "
                   "reported refresh until the display or the settings change";
        default:
            snprintf(buf, len,
                     "display clock left (its interval was off the report: %.4f ms against "
                     "%.4f); the grid on the reported refresh until the display or the "
                     "settings change",
                     L->measuredNs / 1e6, (double)L->refreshNs / 1e6);
            return buf;
        }
    }
    return s_pres.clockGone ? "display clock off (display timing left earlier: fifo until the "
                              "display settings change)"
                            : "display clock off";
}

/* presents carry ids for the display's timing only under the lock with the
   timing in use (rhi_present_timing_use) */
static void timing_use(int on)
{
    if (on != s_pres.timingUse) {
        s_pres.timingUse = on;
        rhi_present_timing_use(on != 0);
    }
}

/* the lock's slots without a present in one step: a row each in the
   per-picture table (a count that went back, a reset, adds none) */
static void lock_rows(bool newFrame, int rule, unsigned now, unsigned before)
{
    if (now > before) {
        pic_log_window_hold(newFrame, rule, now - before);
    }
}

/* One simulated vsync under the vsync lock (pace_policy.h): n presents in
   the step's slots, then the next step's due time on the grid.  s_deadline
   is when the step was due. */
static void pace_locked(unsigned n, Uint64 period)
{
    LockIoCtx ctx;
    const int clock = rhi_present_timing();
    const PaceLockIo io = {&ctx,
                           lock_io_now,
                           lock_io_present,
                           lock_io_sleep,
                           lock_io_visible,
                           clock ? lock_io_present_id : NULL,
                           clock ? lock_io_shown : NULL,
                           lock_io_vblank,
                           lock_io_waited,
                           lock_io_display_waited,
                           clock ? lock_io_present_no : NULL,
                           clock ? lock_io_id_take : NULL};
    char words[256];

    ctx.refresh = window_refresh_ns(period);
    ctx.period = period;
    s_pres.statVsyncs++;
    if (s_pres.lockN != n || s_pres.lockRefresh != ctx.refresh ||
        s_pres.lockMailbox != (int)rhi_present_mailbox()) {
        /* the display's counts for the log, and its vblank clock (Windows) */
        window_disp_lock_start();
        /* a new lock: from the last step's due time, on the present-wait
           clock (mailbox) when the backend times presents, else on the
           vblank clock when it runs (FIFO either way: video_settings),
           else on the reported refresh alone */
        const int kind = clock && !s_pres.clockGone                       ? PACE_CLOCK_KIND_SHOWN
                         : window_disp_clock() == 1 && !s_pres.vblankGone ? PACE_CLOCK_KIND_VBLANK
                                                                          : PACE_CLOCK_KIND_NONE;

        pace_lock_reset(&s_pres.lock, n, ctx.refresh, period, s_deadline, rhi_present_mailbox(),
                        kind);
        s_pres.lockN = n;
        s_pres.lockRefresh = ctx.refresh;
        s_pres.lockMailbox = rhi_present_mailbox();
        s_pres.lockClock = s_pres.lock.clock;
        s_pres.lockResyncs = 0;
        s_pres.lockDroppedNs = 0;
        s_pres.lockNudgeAt = 0.0;
        s_pres.lockSeenAt = s_pres.lockLateAt = s_pres.lockEarlyAt = 0;
        s_pres.lockWaitedAt = s_pres.lockSkippedAt = 0;
        s_pres.lockSkippedLateAt = 0;
        if (s_pres.budgetAtOf == &s_pres.lock.budget) {
            /* the lock's allowance started again (pace_lock_reset) */
            s_pres.budgetRefusedAt = s_pres.budgetDropsAt = s_pres.budgetClimbsAt = 0;
        }
        s_pres.lockWaitNs = 0;
        s_pres.nextPresent = 0;
        {
            static unsigned s_lines;
            double dwmHz;
            uint64_t dwmNs;

            if (s_lines++ < 8) {
                fprintf(stderr,
                        "window: vsync lock: the game steps every %.4f ms (%u refresh%s of "
                        "%.4f ms), %u present%s a step, present mode %s, %s\n",
                        (double)(n * ctx.refresh) / 1e6, n, n == 1 ? "" : "es",
                        (double)ctx.refresh / 1e6, n, n == 1 ? "" : "s", rhi_present_mode_name(),
                        lock_clock_words(&s_pres.lock, words, sizeof(words)));
                /* the compositor's refresh against SDL's (Windows; the
                   primary display's: a cross-check, not a clock) */
                if (ico_display_dwm_refresh(&dwmHz, &dwmNs)) {
                    fprintf(stderr,
                            "window: vsync lock: DWM reports %.3f Hz (%.4f ms); SDL reports "
                            "%.3f Hz (%.4f ms)\n",
                            dwmHz, (double)dwmNs / 1e6, 1e9 / (double)ctx.refresh,
                            (double)ctx.refresh / 1e6);
                }
            }
        }
        /* the audio at the display's nominal rate until the first
           measured block (the 10 s line) */
        s_pres.audioRatio = pace_lock_nominal_ratio(&s_pres.lock);
        ico_audio_set_rate_ratio(s_pres.audioRatio);
    }
    /* the present mode the lock wants: mailbox with the display's timing,
       FIFO without (video_settings) */
    if ((clock && !s_pres.clockGone) != s_pres.mailbox) {
        s_pres.presentModeApply = 1;
    }
    timing_use(s_pres.lock.clockKind == PACE_CLOCK_KIND_SHOWN &&
               s_pres.lock.clock == PACE_CLOCK_ON);
    /* the frame closed in the step that was due at s_deadline */
    const int newFrame = frame_seen(s_deadline);

    window_disp_vsync(ctx.refresh); /* the display clock's vblanks since the last vsync */
    /* the present allowance's GPU figure (pace_policy.h PaceBudget) */
    s_pres.lock.gpuNs = s_pres.gpuNs;
    s_pres.lock.stepNs = s_pres.stepNs;
    s_pres.lock.onePicture = window_speed_periods() > 1u; /* as timer_further */
    s_pres.lock.discWaitNs = window_disc_wait_ns();
    /* the pictures' reads waited for since the last pace (pace_owed_resync) */
    reads_owed_in(&s_pres.lock.readWaitNs, &s_pres.lock.readTypNs);
    const unsigned keptAt = s_pres.lock.owed.kept;
    const unsigned drops = s_pres.lock.budget.drops, climbs = s_pres.lock.budget.climbs;

    /* the per-picture table: a row a slot the lock left without a present,
       by its counts' growth (pace_policy.h PaceLock; a slot whose present
       found nothing to show, a movie, has none) */
    const unsigned lateAt = s_pres.lock.skippedLate, refusedAt = s_pres.lock.budget.refused;
    const unsigned behindAt = s_pres.lock.skipped, offAt = s_pres.lock.unshown;
    const unsigned outAt = s_pres.lockLeftOut[0], newOutAt = s_pres.lockLeftOut[1];

    s_deadline = pace_lock_vsync(&s_pres.lock, &io, newFrame != 0);
    lock_rows(true, PIC_RULE_LOCK_LATE_SKIP, s_pres.lock.skippedLate, lateAt);
    lock_rows(false, PIC_RULE_LOCK_ALLOWANCE, s_pres.lock.budget.refused, refusedAt);
    lock_rows(false, PIC_RULE_LOCK_BEHIND, s_pres.lock.skipped, behindAt);
    lock_rows(false, PIC_RULE_LOCK_OFF_SCREEN, s_pres.lock.unshown, offAt);
    lock_rows(false, PIC_RULE_LOCK_NOT_IDLE, s_pres.lockLeftOut[0], outAt);
    lock_rows(true, PIC_RULE_LOCK_NEW_NOT_IDLE, s_pres.lockLeftOut[1], newOutAt);
    /* the lock's step (pace_lock_vsync) */
    budget_lines(&s_pres.lock.budget, drops, climbs, s_pres.lock.budget.pacedChanges,
                 (Uint64)(s_pres.lock.slotNs * (double)s_pres.lock.n));
    /* the lag the lock dropped, as the resync lines count it */
    s_pres.statResyncs += s_pres.lock.resyncs - s_pres.lockResyncs;
    s_pres.statDropped += s_pres.lock.droppedNs - s_pres.lockDroppedNs;
    s_pres.lockResyncs = s_pres.lock.resyncs;
    s_pres.lockDroppedNs = s_pres.lock.droppedNs;
    s_pres.statKept += s_pres.lock.owed.kept - keptAt;
    if (s_pres.lock.owed.keptMaxNs > s_pres.statKeptNs) {
        s_pres.statKeptNs = s_pres.lock.owed.keptMaxNs;
    }
    s_pres.lock.owed.keptMaxNs = 0;
    if (s_pres.lock.clock != s_pres.lockClock) {
        /* the display clock stopped or was not believed: the present-wait
           clock's mailbox goes to FIFO until the next settings change; the
           vblank clock's grid stays on the report (already FIFO) until the
           display or the settings change */
        static unsigned s_lines;

        s_pres.lockClock = s_pres.lock.clock;
        if (s_lines++ < 16) {
            fprintf(stderr, "window: vsync lock: %s\n",
                    lock_clock_words(&s_pres.lock, words, sizeof(words)));
        }
        if (s_pres.lock.clock != PACE_CLOCK_ON && s_pres.lock.clockKind == PACE_CLOCK_KIND_SHOWN) {
            s_pres.clockGone = 1;
            s_pres.presentModeApply = 1;
        } else if (s_pres.lock.clock != PACE_CLOCK_ON) {
            s_pres.vblankGone = 1;
        }
    }
    /* the first presents of each lock (a few locks a session), for the
       log: diagnostics only */
    if (!s_pres.lock.traceLogged && s_pres.lock.traceCount >= PACE_LOCK_TRACE_FIRST &&
        s_pres.lock.steps >= PACE_LOCK_TRACE_FIRST + 30) {
        static unsigned s_traces;

        s_pres.lock.traceLogged = true;
        if (s_traces++ < 8) {
            char t[PACE_LOCK_TRACE_FIRST * 20];
            const unsigned k = pace_lock_trace_text(&s_pres.lock, t, sizeof t);

            fprintf(stderr,
                    "window: vsync lock, the first %u presents (ms since the one before; in "
                    "brackets ms from the time it was due to the refresh that showed it, where "
                    "the display said): %s\n",
                    k, t);
        }
    }
    window_pace_log(SDL_GetTicksNS());
}

/* The window is off the screen: minimised, hidden, occluded, or 0x0
   pixels (a Vulkan swapchain cannot be made); its presents do not wait for
   the display */
static int window_off_screen(void)
{
    int w = 0, h = 0;

    SDL_Window *const win = window_sdl();

    if (win == NULL) {
        return 0;
    }
    if (SDL_GetWindowFlags(win) &
        (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN | SDL_WINDOW_OCCLUDED)) {
        return 1;
    }
    SDL_GetWindowSizeInPixels(win, &w, &h);
    return w <= 0 || h <= 0;
}

/* pace_timer_next's reads of the render thread, the step rule, the
   allowance and the even cadence for window_present_pace */
typedef struct TimerIo {
    Uint64 refresh, period, tick;
    bool asMade;
} TimerIo;

static bool timer_plan(void *u, uint64_t *sinceNs)
{
    IcoRtPlan p;

    (void)u;
    if (!ico_render_thread_plan(&p)) {
        return false;
    }
    *sinceNs = p.sinceNs;
    return true;
}

static PaceRtHold timer_further(void *u, uint64_t nowNs)
{
    const TimerIo *t = u;

    /* A faster game short of time: the same frame again would hold the render
       thread when the next group brings a new one, and its steps wait for it
       where they wait for the reads (pace_step_reads_free) */
    if (window_speed_periods() > 1u) {
        return PACE_RT_MISS;
    }
    return rt_further_hold(nowNs, t->refresh, t->period, t->asMade);
}

static bool timer_allows(void *u)
{
    const TimerIo *t = u;

    return pace_budget_allows_paced(&s_pres.budget, false, s_pres.gpuNs, t->period);
}

static double timer_even(void *u, uint64_t nowNs)
{
    const TimerIo *t = u;
    const double untilMs = nowNs < s_deadline ? (double)(s_deadline - nowNs) / 1e6 : 0.0;
    double holdMs = rd_present_even_hold(untilMs, (double)t->tick / 1e6, 0.0);

    if (holdMs > 0.01 && s_pres.presentedFrame == s_pres.frame) {
        /* a further picture: asked again with the time the step rule would
           hold it from (the plan moves it before that where its refreshes
           go round the game's tick) */
        const double ruleMs = even_rule_ms(nowNs, (Uint64)(holdMs * 1e6) + 1000000ull, t->refresh,
                                           t->period, t->asMade);

        if (ruleMs > 0.0) {
            holdMs = rd_present_even_hold(untilMs, (double)t->tick / 1e6, ruleMs);
        }
    }
    return holdMs;
}

/* the rule that held a further present (the per-picture table's rule,
   pic_log.h): the guard's part, else the step rule's test, else the
   present allowance */
static int pic_further_rule(bool guard, Uint64 now, PaceRtHold rtWhy)
{
    if (guard) {
        return now >= s_deadline  ? PIC_RULE_DEADLINE
               : s_pres.paceSlow  ? PIC_RULE_SLOW
               : s_pres.offScreen ? PIC_RULE_OFF_SCREEN
                                  : PIC_RULE_COST;
    }
    switch (rtWhy) {
    case PACE_RT_LATE:
        return PIC_RULE_STEP_LATE;
    case PACE_RT_OVERRUN:
        return PIC_RULE_STEP_OVERRUN;
    case PACE_RT_BEHIND:
        return PIC_RULE_STEP_BEHIND;
    case PACE_RT_MISS:
        return PIC_RULE_STEP_MISS;
    default:
        return PIC_RULE_ALLOWANCE;
    }
}

/* the block's steps with no picture, by the rule that held it, and its line
   (further_held.h; window_perf_rank.c, with the rates it judged) */
static FurtherHeld s_further;

void window_further_line(double shownFps, double expectFps)
{
    const PaceBudget *const b = &s_pres.budget;
    char t[1400], why[400];

    pace_budget_drop_text(b, why, sizeof(why));
    if (further_held_text(&s_further, shownFps, expectFps, b->drops != 0 ? why : NULL,
                          s_pres.budgetDropAt != 0 ? SDL_GetTicksNS() - s_pres.budgetDropAt : 0, t,
                          sizeof(t)) != 0) {
        fprintf(stderr, "window: %s\n", t);
    }
    window_further_drop();
}

void window_further_drop(void)
{
    s_further = (FurtherHeld){0};
}

uint64_t window_speed_picture_ns(void)
{
    if (window_speed_now() < 2 || !rd_interpolation_active() || s_pres.offScreen) {
        return 0;
    }
    return s_pres.cost > s_pres.lockWaitNs ? s_pres.cost - s_pres.lockWaitNs : 0;
}

void window_speed_paced(Uint64 period)
{
    const Uint64 passed = (Uint64)(window_speed_periods() - 1u) * period;
    const uint64_t waits = rd_thread_read_wait_ns();

    /* one step's time and the waits: on the timer path those step_note takes
       off, under the lock (no step_note) the group's own */
    s_pres.stepNs =
        window_speed_step_ns() + (s_pres.lockN != 0            ? window_speed_wait_ns()
                                  : waits >= s_pres.readWaitAt ? waits - s_pres.readWaitAt
                                                               : 0);
    if (passed == 0) {
        return;
    }
    /* the frame's length stays a period: the group's last two frames are
       blended over the one it is shown in */
    s_pres.tickAt += s_pres.tickAt != 0 ? passed : 0;
    s_pres.tickPrev += s_pres.tickPrev != 0 ? passed : 0;
    s_deadline = s_pres.lockN != 0 ? pace_lock_pass(&s_pres.lock, window_speed_periods() - 1u)
                                   : s_deadline + passed;
}

void window_present_pace(int hz)
{
    /* PAL 50 Hz: 20 ms; NTSC 59.94 Hz: 16.683 ms (host_loop.c's simulated
       periods) */
    const Uint64 period = hz == 50 ? 20000000ull : 16683333ull;
    Uint64 now;

    window_change_paused(!rd_interpolation_active());
    s_pres.capAboveNs = 0; /* the timer path below sets it while the clamp holds */
    /* off the screen: the lock does not judge the presents (they return at
       once); back on it, the lock starts again from an empty queue */
    {
        const int off = window_off_screen();

        if (off != s_pres.offScreen) {
            static unsigned s_lines; /* a window that flickers: the first few */

            if (s_lines++ < 20) {
                fprintf(stderr, "window: %s the screen\n", off ? "off" : "back on");
            }
            if (!off) {
                s_pres.lockN = 0; /* pace_locked resets the lock */
            }
            s_pres.offScreen = off;
        }
    }

    /* the vsync lock: the cap equals the refresh and is a whole multiple
       of the simulation's rate (60 or 120 on 59.94), n refreshes within 1 %
       of its period (video_settings decided it for the rate the last pace
       had: a new rate decides again) */
    if (hz != s_pres.paceHz) {
        /* video_settings took NTSC before the first pace */
        if ((hz == 50) != (s_pres.paceHz == 50)) {
            s_pres.presentModeApply = 1;
        }
        s_pres.paceHz = hz;
    }
    {
        const unsigned n = s_pres.gridLock && rd_interpolation_active()
                               ? pace_lock_presents(s_pres.framerate, period)
                               : 0;
        if (n > 0 && pace_grid_period_ok(n, window_refresh_ns(period), period)) {
            /* the vsync lock is never as made, and the as-made decision
               below is not reached on this path: declared here each step as
               the paced timer path does (rd_present_as_made(false): the GPU
               queue's model, the own timer and the screen's model emptied,
               no display times chained or read).  Left as made after a
               switch from Uncapped, a stale present-clock value (a timer
               present that failed before it was taken) gave the first locked
               picture the as-made rules' moment, and the rules' models
               carried the pre-lock pictures into the next as-made run
               (rd_pace_gpu_test testLockTransition); s_pres.asMade 0 so a
               return to as made logs its line and starts its allowance again */
            s_pres.asMade = 0;
            s_pres.pictureNs = 0; /* one picture a refresh (slow_judge.h) */
            rd_present_as_made(false);
            pace_locked(n, period);
            return;
        }
        if (s_pres.lockN != 0 || s_pres.budget.max == 0) {
            /* off the lock (or the first pace): the timer path's allowance
               starts again */
            window_timer_budget_reset();
        }
        s_pres.lockN = 0;
        timing_use(0); /* the presents below as without the timing */
        window_disp_clock_stop();
    }
    /* vsync off, uncapped, the render thread on: pictures as made, the
       allowance a measurement (pace_policy.h pace_rt_as_made); in or out
       of it the allowance starts again */
    const bool asMade =
        pace_rt_as_made(s_pres.vsync != 0, s_pres.framerate == ICO_FRAMERATE_UNCAPPED,
                        window_fifo_waits(), ico_render_thread_mode() == FM_MODE_ON);
    if ((int)asMade != s_pres.asMade) {
        s_pres.asMade = asMade;
        window_timer_budget_reset();
        fprintf(stderr,
                asMade ? "window: vsync off, uncapped: pictures between frames as the render "
                         "thread and the GPU make them (%u in flight at most); each held only "
                         "when it would make a game step miss its period\n"
                       : "window: pictures between frames paced by the present allowance and "
                         "the display (%u in flight at most)\n",
                (unsigned)RHI_FRAMES_IN_FLIGHT);
    }
    s_pres.budget.asMade = asMade ? (unsigned)RHI_FRAMES_IN_FLIGHT : 0u;
    rd_present_as_made(asMade); /* the alpha from the hand-over (rd_rebase.h) */
    s_pres.budget.presents = 0; /* the step's presents (pace_budget_step) */
    s_pres.budget.optional = 0;
    s_pres.stepHeldNs = s_pres.stepCallNs = 0;
    /* paced by the GPU's time: vsync off or mailbox in use (pace_policy.h) */
    s_pres.budget.paced = pace_budget_paced_mode(s_pres.vsync, rhi_present_mailbox());
    s_pres.budget.wake = &s_pres.wake; /* the device's measured wake (pace_wake_ns) */
    s_deadline += period;
    s_pres.statVsyncs++;
    const int newFrame = frame_seen(s_deadline - period);

    step_note(period, newFrame != 0);
    /* the game's frame in steps: the closes apart (pace_policy.h
       pace_step_closes); past four (a load, a pause) not known, every
       step then planned as one that closes a frame */
    if (newFrame) {
        const unsigned n = s_pres.tickPrev != 0 && s_pres.tickAt > s_pres.tickPrev
                               ? (unsigned)((s_pres.tickAt - s_pres.tickPrev + period / 2) / period)
                               : 0u;

        s_pres.frameSteps = n <= 4u ? n : 0u;
        s_pres.sinceClose = 0;
        if (!rd_interpolation_active() && s_pres.frameSteps != 0u) {
            /* one picture a game frame: the interval slow pictures are
               judged against (slow_judge.h; the last known through a load) */
            s_pres.pictureNs = (Uint64)s_pres.frameSteps * period;
        }
    } else {
        s_pres.sinceClose++;
    }
    if (!rd_interpolation_active()) {
        /* framerate "original": rd_end_frame made the frame's one picture
           (handed over to the render thread, or replayed inside the step);
           the picture is held until the next.  That present's start-up log
           line (the frame whole: t 1) */
        if (newFrame) {
            window_boot_log(1.0f);
            /* the first present on a swapchain made since the last one is
               the rebuild's past a refresh (as present_once), paused out
               before the deadline is judged: what the step itself spent on
               the picture (its hand-over, or its replay inside the step;
               rd.h rd_frame_post_last_take), not the replay's own time,
               which a picture handed over spends off the step */
            RhiStats st;
            const double stepMs = s_pres.postHave ? s_pres.post.ms : 0.0;

            rhi_get_stats(&st);
            window_pace_paused(pace_first_present_pause(st.swapchains, &s_pres.swapchains,
                                                        (Uint64)(stepMs * 1e6),
                                                        window_refresh_ns(period)));
        }
        now = SDL_GetTicksNS();
        window_orig_step(now >= s_deadline);
        if (now < s_deadline) {
            SDL_DelayPrecise(s_deadline - now);
            window_orig_slept(SDL_GetTicksNS() - now);
        }
        resync_judge(now);
        window_pace_log(SDL_GetTicksNS());
        return;
    }
    /* the simulation keeps its vsync cadence in simulated time; until
       this vsync's deadline the window presents as often as vsync (and the
       framerate cap) allow, each present at alpha = the real time since the
       last frame closed over the tick, between the last two frames (one
       tick of latency). A frame closes inside the step before this call:
       its time is the start of this vsync period. */
    /* a present with vsync on blocks up to one display refresh; that wait is
       not the renderer being slow. A 60 Hz display under the 59.94 Hz
       simulation (refresh 16.67 ms against the 16.68 ms period) sits on
       that edge and would fall back to one present per game frame. Slow:
       a present costing over a refresh plus half a period (pace_policy.h:
       smoothed, with hysteresis, higher with an effects program). */
    Uint64 gap;
    const Uint64 refresh = window_refresh_ns(period);
    {
        /* "uncapped" under a mailbox swapchain (vsync on, or off with no
           immediate mode: Android's compositor blocks a present once its
           queue is full): one a refresh.  Immediate: back to back
           (pace_present_gap) */
        const int uncappedMailbox =
            s_pres.framerate == ICO_FRAMERATE_UNCAPPED && rhi_present_mailbox();
        gap = pace_timer_gap(s_pres.framerate, uncappedMailbox != 0, s_pres.fifoLock != 0,
                             rhi_present_mailbox(), refresh);
        s_pres.pictureNs = gap; /* a cap's gap (slow_judge.h), 0: a refresh */
        if (!gap) {
            s_pres.nextPresent = 0;
        }
        if (uncappedMailbox && !s_pres.vsync && !s_pres.mailboxOffLogged) {
            s_pres.mailboxOffLogged = 1;
            fprintf(stderr, "window: vsync off: the display offers no immediate mode; uncapped "
                            "presents once a refresh (mailbox)\n");
        }
        /* a cap above the refresh in mailbox mode presents once a refresh
           as "uncapped" does (pace_policy.h pace_cap_above_refresh): the
           display shows no more, and the rest took the shown ones' GPU time */
        if (!window_fifo_waits() &&
            pace_cap_above_refresh(s_pres.framerate, rhi_present_mailbox(), refresh)) {
            static unsigned s_lines;

            s_pres.capAboveNs = refresh;
            if (!s_pres.capAboveLogged && s_lines < 16) {
                s_lines++;
                fprintf(stderr,
                        "window: frame rate %d is above the display's %.2f Hz: presenting once a "
                        "refresh (mailbox)\n",
                        s_pres.framerate, 1e9 / (double)refresh);
            }
            s_pres.capAboveLogged = 1;
        }
    }
    Uint64 tick = s_pres.tickPrev ? s_pres.tickAt - s_pres.tickPrev : 2 * period;
    tick = tick < period ? period : (tick > 4 * period ? 4 * period : tick);
    /* the per-picture table's row for a step that ended with no present:
       the rule that ended it (pic_log.h PIC_RULE_*), and whether a new
       frame was waiting (an L row) or its frame was already shown (H) */
    int picWhy = PIC_RULE_NONE;
    bool picNew = false;
    unsigned picShown = 0;
    /* the pace ended by sleeping to the deadline: the step's lateness is
       the pacer's wake alone (pace_wake_note) */
    bool slept = false;
    TimerIo tio = {refresh, period, tick, asMade};
    /* a picture's typical reads (pace_skip_stops) */
    IcoRtPlan rtPlan;
    const uint64_t readsTypNs = ico_render_thread_plan(&rtPlan) ? rtPlan.readsNs : 0;
    const PaceTimerIo io = {&tio, timer_plan, timer_further, timer_allows, timer_even};

    for (;;) {
        now = SDL_GetTicksNS();
        /* The decision order (pace_policy.h pace_timer_next, the one the
           rate model pace_rate_test drives):
           the late-present skip (pace_late_skip): a new frame behind the
           deadline is left unpresented (the next step at once; the next
           present shows the newer frame) when the next step is already a
           whole period late (the step debt: now against its due time,
           s_deadline, as "step late" measures it) or presents are slow;
           never two frames in a row, the same frame again while it holds,
           but where a picture's reads are longer than a game frame
           (pace_skip_stops); with or without sound.  The vsync lock has
           the late arm too (pace_lock_vsync).  No step or audio is dropped,
           only presents.
           Under FIFO with a cap that is not a whole multiple of the
           simulation's rate (144 on 59.94, 60 on PAL's 50) and a refresh
           shorter than the period: no present that would return on a
           vblank past the deadline (a FIFO present returns on the first
           vblank after it is made; starting one just before the deadline
           blocked a whole refresh and ran the step late).  A new frame is
           held back (to the next vsync) at most once and never once the
           deadline has passed (pace_fifo_hold).
           The idle ask (pace_rt_fill): with a picture in progress the
           further present is neither asked nor handed over: the pace waits
           for the render thread (at most to the deadline; not idle by then,
           none this step) and asks again, so the rule plans its post at the
           time it is made and the hand-over never waits in its drain past
           what the rule allowed.
           Nor a further present of a frame already shown that would end
           past the deadline (the guard: the hand-over's own cost), or make
           a step miss its period (rt_further_hold), or pass the present
           allowance (pace_policy.h PaceBudget: after a step that ended half
           a period late, the in-betweens a step are held below what that
           step made; paced, one more only while the GPU has the time for
           it; not with the pictures as made, where the GPU's own
           back-pressure, the slot fences, is the limit and the allowance
           only measures); off the screen: no present again.
           The gap (pace_next_present), the even cadence (rd.h
           rd_present_even_hold, rd_pace_even.h; off by default,
           ICO_RD_PACE_EVEN=1: with pictures as made the hand-over held
           until its picture's GPU end is due a refresh before the refresh
           it is aimed at).
           A new frame's hand-over waits for the render thread's picture
           before, whose job ends with the slot ahead (the GPU's end of the
           picture before it), only up to this step's deadline: not idle by
           then, the frame is not presented this step (the next step's pace
           asks again, with it or a newer one).  Before, its drain waited
           past the deadline, so a GPU slower than two frames a picture held
           the game step itself (the 2x model at 90 ms a picture: 18.9 game
           frames a second, issue 230's model); the pictures are dropped
           instead, the game's own rate kept.  Counted with the idle ask's
           waits (not idle by the deadline: none asked) */
        const PaceTimerIn in = {
            .nowNs = now,
            .deadlineNs = s_deadline,
            .periodNs = period,
            .refreshNs = refresh,
            .newFrame = s_pres.presentedFrame != s_pres.frame,
            /* a faster game's group brings a newer frame to every pace: held or
               skipped "once" it would be every time, and it has waited a group */
            .skippedLast = window_speed_grouped() ||
                           pace_skip_stops(&s_pres.skipRun, s_pres.frame, now, s_deadline, period,
                                           s_pres.frameSteps * period, readsTypNs),
            .slow = s_pres.paceSlow != 0,
            .offScreen = s_pres.offScreen != 0,
            .fill = k_fill,
            .fifoLock = window_fifo_waits(),
            .asMade = asMade,
            .lastReturnNs = s_pres.lastReturn,
            .heldNext = window_speed_grouped() || s_pres.heldFrame == s_pres.frame + 1u,
            .costNs = k_fill ? s_pres.handCost : s_pres.cost,
            .gapNs = gap,
            .nextPresentNs = s_pres.nextPresent,
        };
        const PaceTimerStep st = pace_timer_next(&in, &io);

        if (st.what == PACE_TIMER_SLEEP_UNTIL) {
            SDL_DelayPrecise(st.untilNs - now);
            continue;
        }
        if (st.what == PACE_TIMER_WAIT_IDLE) {
            const bool idle = ico_render_thread_wait_idle(s_deadline);
            const Uint64 after = SDL_GetTicksNS();

            ico_render_thread_note_fill(after - now, !idle);
            if (!idle) {
                picWhy =
                    st.why == PACE_TIMER_NEW_NOT_IDLE ? PIC_RULE_NEW_NOT_IDLE : PIC_RULE_NOT_IDLE;
                picNew = st.why == PACE_TIMER_NEW_NOT_IDLE;
                if (picShown == 0) {
                    further_held_note(&s_further, FURTHER_NOT_IDLE,
                                      now < s_deadline ? s_deadline - now : 0);
                }
                if (after < s_deadline) {
                    SDL_DelayPrecise(s_deadline - after);
                }
                /* the wait slept to the deadline itself when it began before
                   it: its end is a sleep's (pace_policy.h
                   pace_idle_wait_slept) */
                slept = pace_idle_wait_slept(now, s_deadline);
                break;
            }
            continue;
        }
        if (st.what == PACE_TIMER_END) {
            picNew = in.newFrame;
            switch (st.why) {
            case PACE_TIMER_LATE_SKIP:
            case PACE_TIMER_SLOW_SKIP:
                pace_skip_note(&s_pres.skipRun, s_pres.frame, now, s_deadline);
                if (st.why == PACE_TIMER_LATE_SKIP) {
                    s_pres.statSkipLate++;
                    picWhy = PIC_RULE_LATE_SKIP;
                } else {
                    s_pres.statSkipSlow++;
                    picWhy = PIC_RULE_SLOW_SKIP;
                }
                break;
            case PACE_TIMER_FIFO_HOLD:
                if (in.newFrame) {
                    s_pres.heldFrame = s_pres.frame + 1u;
                }
                picWhy = PIC_RULE_FIFO_HOLD;
                break;
            case PACE_TIMER_FURTHER:
                if (st.rtWhy != PACE_RT_GO) {
                    ico_render_thread_note_held((int)st.rtWhy);
                }
                if (st.refused) {
                    s_pres.budget.refused++;
                }
                /* the ledger's part lost at the ceiling under the step rule */
                s_pres.budget.ruleHeld = !st.guard && st.rtWhy != PACE_RT_GO;
                s_pres.budget.backedOff = s_pres.stepEst.backoff != 0;
                picWhy = pic_further_rule(st.guard, now, st.rtWhy);
                if (picShown == 0 && now < s_deadline) {
                    further_held_note(&s_further,
                                      st.guard                 ? FURTHER_GUARD
                                      : st.rtWhy != PACE_RT_GO ? FURTHER_STEP
                                                               : FURTHER_ALLOWANCE,
                                      s_deadline - now);
                }
                break;
            case PACE_TIMER_GAP:
                picWhy = PIC_RULE_GAP;
                break;
            default:
                picWhy = PIC_RULE_EVEN;
                break;
            }
            if (st.sleep && now < s_deadline) {
                SDL_DelayPrecise(s_deadline - now);
                slept = true;
            }
            break;
        }
        /* alpha from the present clock (the measured time smoothed
           to the presents' steady cadence) against the simulated time the
           frame closed; the raw measured time jittered with the step and
           the sleeps before the present */
        float a = rd_present_clock_alpha(&s_pres.clock, (double)now / 1e6,
                                         (double)s_pres.tickAt / 1e6, (double)tick / 1e6,
                                         (double)(window_fifo_waits() ? refresh : gap) / 1e6);

        if (s_pres.legacyAlpha) {
            /* ICO_RD_S2_LEGACY=1: the raw measured time, without the clock */
            const double r =
                now > s_pres.tickAt ? (double)(now - s_pres.tickAt) / (double)tick : 0.0;
            a = (float)(r > 0.999 ? 0.999 : r);
        }
        const bool fresh = s_pres.presentedFrame != s_pres.frame;
        const int ok = present_once(a, refresh, period);
        now = SDL_GetTicksNS();
        if (ok) {
            s_pres.skipRun.open = false;
            pace_budget_present(&s_pres.budget, fresh);
            rt_pipe_posted(now, refresh, period);
            picShown++;
        }
        if (!ok) {
            /* the render thread still on the picture before at the
               deadline (rd_present_left_out), as the idle ask's; else a movie
               on the output, or nothing closed yet: no row */
            picWhy = !s_pres.leftOut ? PIC_RULE_NONE
                     : fresh         ? PIC_RULE_NEW_NOT_IDLE
                                     : PIC_RULE_NOT_IDLE;
            picNew = s_pres.leftOut && fresh;
            if (now < s_deadline) {
                SDL_DelayPrecise(s_deadline - now);
                slept = true;
            }
            break;
        }
        s_pres.nextPresent =
            gap ? pace_next_present(s_pres.nextPresent, s_pres.lastPresent, gap) : 0;
    }
    if (picWhy != PIC_RULE_NONE && (picShown == 0 || pic_rule_after_present(picWhy))) {
        /* the step presented nothing (why), or presented and then the step
           rule or the allowance held the next (pic_log.h
           pic_rule_after_present) */
        pic_log_window_hold(picNew, picWhy, 1u);
    }
    now = SDL_GetTicksNS();
    {
        /* the present allowance: the step ends now (a resync keeps it) */
        const unsigned drops = s_pres.budget.drops, climbs = s_pres.budget.climbs;
        const unsigned paced = s_pres.budget.pacedChanges;

        if (slept) {
            /* the device's wake, measured (pace_policy.h pace_wake_note) */
            pace_wake_note(&s_pres.wake, now > s_deadline ? now - s_deadline : 0);
        }
        s_pres.budget.readsNs = s_pres.stepReadsNs;
        s_pres.budget.heldNs = s_pres.stepHeldNs;
        s_pres.budget.callNs = s_pres.stepCallNs;
        s_pres.budget.heldTimed = true;
        s_pres.budget.resyncNs = RESYNC_NS;
        (void)pace_budget_step(&s_pres.budget, now > s_deadline ? now - s_deadline : 0, period,
                               refresh, s_pres.displayWaitNs, s_pres.gpuNs, s_pres.stepNs,
                               window_disc_wait_ns());
        further_held_step(&s_further, period, !asMade && s_pres.budget.allow != PACE_ALLOW_NONE);
        if (!asMade && s_pres.budget.drops != drops) {
            further_held_drop(&s_further, s_pres.budget.dropWhy);
            s_pres.budgetDropAt = now;
        }
        if (!asMade) {
            /* as made the allowance holds nothing: its drop, climb and
               pace lines would say it did (its 10 s part says what it measured) */
            budget_lines(&s_pres.budget, drops, climbs, paced, period);
        }
    }
    window_pace_log(now);
    resync_judge(now);
}

/* --- what slow pictures and steps are judged against (slow_judge.h) ----- */

double window_slow_replay_ms(void)
{
    static Uint64 s_refresh = ~(Uint64)0, s_picture = ~(Uint64)0;
    static double s_key = -1.0;
    static unsigned s_lines;
    const Uint64 refresh = window_refresh_ns(0);

    if (refresh != s_refresh || s_pres.pictureNs != s_picture || s_pres.slowMs != s_key) {
        /* a change of the interval in force (a frame rate, a display):
           said, the first 8 times then every 100th */
        s_refresh = refresh;
        s_picture = s_pres.pictureNs;
        s_key = s_pres.slowMs;
        s_lines++;
        if (s_lines <= 8u || s_lines % 100u == 0u) {
            char text[320];

            (void)slow_judge_text(text, sizeof(text), refresh, s_pres.pictureNs, s_pres.slowMs);
            fprintf(stderr, "window: %s (change %u of the run)\n", text, s_lines);
        }
    }
    return slow_judge_replay_ms(refresh, s_pres.pictureNs);
}

double window_slow_step_ms(void)
{
    return slow_judge_step_ms(s_pres.slowMs, window_refresh_ns(0), s_pres.pictureNs);
}

double window_slow_target_hz(void)
{
    return slow_judge_target_hz(window_refresh_ns(0), s_pres.pictureNs);
}

double window_block_game_fps(double sec)
{
    /* the close before this block's first: the last block's last close
       (0: the first block, counted over its wall time) */
    static Uint64 s_first;
    const double fps = slow_judge_game_fps(s_pres.statFrames, s_first, s_pres.tickAt, sec);

    s_first = s_pres.tickAt;
    return fps;
}

/* The present's wait read as the GPU's (pace_policy.h PaceRtAsk.presentGpu):
   OpenGL ES alone, the backend it was proven on (the Pixel 4 XL: without it
   the phone planned every further picture's reads after the picture before's
   fence and showed 37 a second where its times allow 45.6), and desktop
   OpenGL where its swaps wait for no refresh (rhi_present_mailbox: Wayland,
   pace_present_gpu).  What such a swap takes is mostly the driver's and the
   GPU's, but not only: Mesa at interval 0 can wait for the compositor to
   answer the commit before (platform_wayland.c, a wl_display sync), so a busy
   compositor can lengthen it, and a step can then end late, which the
   overrun hold and the back-off answer.  Desktop OpenGL elsewhere reads its
   swap as the presents behind, as every other backend and as before.
   The render thread makes the swap inside its job, the driver
   holding it while the GPU has the picture before (the Pixel 4 XL's swaps
   took 10 to 70 ms where its GPU was the limit, 37 to 103 ms a picture; 0.6
   ms in play at 25 ms a picture), the wait the
   slot ahead's plan holds already.  A release candidate's
   ICO_PACE_GL_SWAP_GPU=0 reads it as the presents behind, as before (the
   price of this reading on a phone).  Each reading logged once */
static bool rt_present_gpu(void)
{
    static int s_off = -1, s_said;
    const RhiBackendKind kind = rhi_backend();
    const bool gpu = pace_present_gpu(kind == RHI_BACKEND_OPENGL_ES, rhi_backend_is_gl(kind),
                                      rhi_present_mailbox());

    if (s_off < 0) {
        s_off = 0;
#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
        {
            const char *e = getenv("ICO_PACE_GL_SWAP_GPU");

            s_off = e != NULL && strcmp(e, "0") == 0 ? 1 : 0;
        }
#endif
    }
    if (gpu && !s_said) {
        s_said = 1;
#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
        if (s_off) {
            fprintf(stderr,
                    "window: step rule: ICO_PACE_GL_SWAP_GPU=0 (a release candidate's "
                    "switch): OpenGL ES's swap's wait read as the presents behind, as "
                    "before (half a refresh or more holds the further presents on the "
                    "paced path and plans the next reads after the picture before's "
                    "fence); the pipe's newer GPU end still pulled back at each idle ask\n");
        }
#endif
        if (!s_off) {
            fprintf(stderr,
                    "window: step rule: %s: the swap's wait read as the GPU's on the picture "
                    "before, which the slot ahead's plan holds (no further present held as the "
                    "presents behind for it); with no submit thread the pipe's newer GPU end "
                    "pulled back at each idle ask to the job's end and the GPU's longest picture "
                    "lately\n",
                    rhi_backend_kind_name(kind));
        }
    }
    return gpu && !s_off;
}
