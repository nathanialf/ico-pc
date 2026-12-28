/* rd_submit_thread.c: the pictures' submit and present on a thread of their
 * own (rd_submit_thread.h). */
#include "rd_submit_thread.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ico_thread.h"
#include "rd_device_rows.h" /* rd__device_value: the GPU's end first */
#include "rd_internal.h"
#include "rd_submit.h" /* rd__present_id_note */
#if ICO_DIAG179
#include "rd_bench_run.h" /* rd_bench_live_one: the test build's live phase */
#include "rd_thread.h"    /* rd_thread_drain */
#endif

static struct {
    IcoThread *th;
    IcoMutex *m;
    IcoCond *c; /* any change of the queue: both sides wait on it */
    RdSubmitQ q;
    bool quit;
    /* the queue not idle (the guard's busy and the heartbeat, no lock);
       written under the lock */
    int busy;
    void (*begin)(void *user);
    void *user;
    /* the longest job (its end, submit and present) finished since the last
       take, ns (rd_thread_submit_take_job_ns); under the lock */
    uint64_t jobMaxNs;
    /* the frame slots apart (rd_submit_thread.h "the slots"): set at the
       start, before the thread and the slot guard exist */
    bool apart;
    /* the pictures begun beside the other slot's job and the slot waits,
       ever (the lines' rate limit and the end's line); under the lock */
    uint64_t overlaps, slotWaits;
    double slotWaitMs;
    /* the GPU's end first (rd_submit_thread.h): wanted for this run's Frame
       rate Original jobs (the device table, the slots apart); set at the
       start, before the thread exists */
    bool gpuFirst;
    /* its verdict from the first presents (RD_GPU_FIRST_*; atomic: the
       tests' read), the samples so far (counted: waited and early,
       rd_submit_queue.h rd__sq_gf_class; atEnd: of those, waited) and the
       present mode it was taken under; the submit thread's own but the
       verdict */
    int verdict;
    unsigned counted, atEnd, verdicts;
    char verdictMode[32];
    /* while it is not taken: the submission of the last present job (the
       next long present's wait); the round's tally since the start or a
       present mode change (roundMode; timed: the Original presents timed,
       the rest by RD_GF_*, the last unknown's result, the samples' waits
       made; atomic where the tests read them), the sample lines written
       and the round's late line */
    uint64_t prevValue;
    char roundMode[32];
    unsigned timed, shortCalls, unknown, notOriginal, noPresent, waits;
    /* the long calls whose picture before had already finished (not
       counted), the reads of it before a call that failed (the call still
       eligible) */
    unsigned prevDone, readFailed;
    int32_t lastResult;
    unsigned lines;
    bool lateLogged;
    /* the ahead order (rd_submit_thread.h "ahead"): off for the run
       (RD_AHEAD_OFF_*, rd_submit_queue.h; atomic: the gate, the 10 s line
       and the tests read it; set by the start or by the submit thread) and
       its start line written; the present-call guard (the submit thread's);
       the waiter thread and its condition (made at the order's first job),
       and under the lock: a wait asked for (armed, for value), its return
       (done: result, endMs on rd's ms clock), the end asked (wQuit) */
    int aheadOff;
    bool aheadLogged;
    RdSqGuard guard;
    IcoThread *wth;
    IcoCond *wc;
    bool wArmed, wDone, wQuit;
    uint64_t wValue;
    int32_t wResult;
    double wEndMs;
    /* one picture on the GPU at a time (rd_submit_thread.h "one picture on
       the GPU at a time"): on for this start (the device table's
       ONE_AT_A_TIME, or a test's choice; set before the thread exists), and
       the last two jobs' submission values (rhi_last_submitted after their
       submits; [0] the newest, 0 none), read at each hand-over on every
       device (the 10 s line's clause) */
    bool one;
    uint64_t gpuPrev[2];
} s_st;

/* the ahead order's run-wide reads (no lock): in effect for the gate (set
   by the submit thread as it takes a job in that order, cleared as it
   takes one in the one-at-a-time order or turns the order off), the tests'
   choice (rd__submit_test_ahead: 0 held off, -1 none), the previous run's
   end that holds it off for this start (rd_thread_submit_ahead_prev; kept
   across the thread's restarts); the counts ever (rd__submit_ahead_tally:
   the waiter's waits, the presents made with a later picture submitted,
   the jobs submitted in the order and of them before the picture before's
   GPU end, the times it was turned off) */
static int s_aheadLive;
static int s_aheadForce = -1;
static char s_aheadPrev[256];
/* the order turned off in this process by what the run found (a loss, a
   failed submit or wait, the guard, the waiter not made: RD_AHEAD_OFF_*;
   NONE none): kept across the thread's restarts (a Graphics API switch by
   Apply, the tools' pause), so a later start of the thread in the same run
   keeps it off; the tests' fresh run clears it (rd__submit_test_ahead_fresh) */
static int s_aheadRunOff;
/* the window's "in effect" mark (rd_thread_submit_ahead_mark_fn) */
static void (*s_aheadMarkFn)(void);
static uint64_t s_aheadWaits, s_aheadPresents, s_aheadSubmits, s_aheadEarly, s_aheadOffs;
/* the guard's long calls by final class (RD_GD_*, rd_submit_queue.h) */
static uint64_t s_guardWaited, s_guardSlow, s_guardDone, s_guardBrief, s_guardFailed;
/* the order's off reason at the last start or since (the tests' read after
   the thread ended; RD_AHEAD_OFF_*) */
static int s_aheadLastOff;

/* the running job waits for its GPU end before its present, with no job
   queued behind it (rd_thread_submit_gpu_wait_alone, read with no lock):
   stored under the lock, as the queue's count it reads; the jobs that made
   the wait, ever (the tests' read, rd__submit_gpu_first_waits) */
static int s_waitAlone;
/* the running job, alone, in its present call with no earlier picture's GPU
   work running (one picture on the GPU at a time, a mailbox present:
   rd_thread_submit_present_alone): the gate does not skip for it, the
   hand-over waits for that call (rd_thread.c rd__replay_frame_post) */
static int s_presentAlone;
static uint64_t s_gpuFirstWaits;
/* rd_thread_submit_free_ns; noted for the job tail runs (its thread's own) */
static uint64_t s_freeNs;
static uint64_t s_ownNs; /* rd_thread_submit_own_ns */
static bool s_freeNoted;
/* of those, the waits the backend made and that returned true */
static uint64_t s_gpuFirstWaited;

/* the jobs queued or running of each frame slot (rd__sq_slot_jobs's
   count), for the slot guard's question without the lock (asked at every
   slot call of the render thread while this thread works): added at a
   post and taken at a finish, both under the lock as the queue's own; the
   finish's release store makes the job's writes the render thread's once
   it reads 0 with acquire */
static uint32_t s_slotJobs[RHI_FRAMES_IN_FLIGHT];

/* the cores the jobs ran on (cpu_place.h: atomic bins, no lock; kept
   across a restart of the thread) */
static CpuPlaceHist s_cores;

/* the calling thread is the submit thread; the ahead order's waiter (its
   one call, rhi_wait_value_ns, is the submit thread's as far as the call
   guard goes: rd_thread_on_submit) */
static _Thread_local bool t_onS;
static _Thread_local bool t_onW;
/* the render thread's list kept open for it (rd__submit_defer), posted at
   its job's end (rd__submit_post_pending) */
static _Thread_local bool t_kept;
static _Thread_local RdSubmitJob t_job;

/* the tests' seam (rd__submit_test_hook): kept apart from s_st, which a
   start clears */
static void (*s_testHook)(void);
/* and the faked GPU and driver (rd__submit_test_gpu), the rule's choice
   forced (rd__submit_test_gpu_first: -1 the device table's) */
static const RdSubmitTestGpu *s_gpuFake;
static int s_gpuFirstForce = -1;
/* one picture on the GPU at a time forced (rd__submit_test_one_at_a_time:
   -1 the device table's) */
static int s_oneForce = -1;

/* this file's clock: rd's, or the test's faked GPU's own
   (RdSubmitTestGpu.nowMs: a simulated clock) */
static double stNow(void)
{
    const RdSubmitTestGpu *fake = __atomic_load_n(&s_gpuFake, __ATOMIC_ACQUIRE);
    return fake != NULL && fake->nowMs != NULL ? fake->nowMs() : rd__now_ms();
}

void rd__submit_test_hook(void (*fn)(void))
{
    __atomic_store_n(&s_testHook, fn, __ATOMIC_RELEASE);
}

void rd__submit_test_gpu(const RdSubmitTestGpu *fake)
{
    __atomic_store_n(&s_gpuFake, fake, __ATOMIC_RELEASE);
}

int rd_thread_submit_gpu_first_verdict(void)
{
    return s_st.th != NULL && s_st.gpuFirst ? __atomic_load_n(&s_st.verdict, __ATOMIC_ACQUIRE)
                                            : RD_GPU_FIRST_OFF;
}

void rd__submit_test_gpu_first(int force)
{
    s_gpuFirstForce = force < 0 ? -1 : force >= 2 ? 2 : force != 0;
}

void rd__submit_test_one_at_a_time(int force)
{
    s_oneForce = force < 0 ? -1 : force != 0;
}

bool rd_thread_submit_one_at_a_time(void)
{
    return s_st.th != NULL && s_st.one;
}

void rd__submit_gpu_first_tally(RdGpuFirstTally *out)
{
    out->timed = __atomic_load_n(&s_st.timed, __ATOMIC_ACQUIRE);
    out->shortCalls = __atomic_load_n(&s_st.shortCalls, __ATOMIC_ACQUIRE);
    out->counted = __atomic_load_n(&s_st.counted, __ATOMIC_ACQUIRE);
    out->waited = __atomic_load_n(&s_st.atEnd, __ATOMIC_ACQUIRE);
    out->unknown = __atomic_load_n(&s_st.unknown, __ATOMIC_ACQUIRE);
    out->waits = __atomic_load_n(&s_st.waits, __ATOMIC_ACQUIRE);
    out->prevDone = __atomic_load_n(&s_st.prevDone, __ATOMIC_ACQUIRE);
    out->readFailed = __atomic_load_n(&s_st.readFailed, __ATOMIC_ACQUIRE);
}

uint64_t rd__submit_gpu_first_waits(void)
{
    return __atomic_load_n(&s_gpuFirstWaits, __ATOMIC_ACQUIRE);
}

uint64_t rd__submit_gpu_first_waited(void)
{
    return __atomic_load_n(&s_gpuFirstWaited, __ATOMIC_ACQUIRE);
}

/* the lists' ends and submits in rd__sq_tail_steps's order (the scene's,
   then the present's own); the present, its last step, is the caller's,
   timed apart */
void rd__submit_lists(const RdSubmitJob *j)
{
    RdSqStep st[RD_SQ_TAIL_MAX];
    const uint32_t n = rd__sq_tail_steps(j, st);
    for (uint32_t k = 0; k < n; k++) {
        if (st[k].what == RD_SQ_END) {
            rhi_end_commands((RhiCommandList){st[k].cl});
        } else if (st[k].what == RD_SQ_SUBMIT) {
            rhi_submit((RhiCommandList){st[k].cl});
        }
    }
}

/* the running job holds the next picture no longer: noted once a job, before
   the flag that says so is stored */
static void freeNote(void)
{
    if (!s_freeNoted) {
        s_freeNoted = true;
        __atomic_store_n(&s_freeNs, (uint64_t)(stNow() * 1e6), __ATOMIC_RELAXED);
    }
}

/* the GPU's end first: the job's wait for it begins (on) or ends; alone
   when no job is queued behind the running one */
static void gpuWaitPhase(bool on)
{
    if (!on) {
        __atomic_store_n(&s_waitAlone, 0, __ATOMIC_RELEASE);
        return;
    }
    ico_mutex_lock(s_st.m);
    if (s_st.q.count == 1u) {
        freeNote();
    }
    __atomic_store_n(&s_waitAlone, s_st.q.count == 1u ? 1 : 0, __ATOMIC_RELEASE);
    ico_mutex_unlock(s_st.m);
}

/* the one wait after a long present (rd_submit_thread.h "the GPU's end
   first"), for the previous present job's submission `prev`: the test's
   fake, else the backend's unbounded wait; 0 when it ended, else its
   result (rhi.h rhi_wait_value_ns) */
static int32_t gpuSampleWait(const RdSubmitTestGpu *fake, uint64_t prev)
{
    __atomic_add_fetch(&s_st.waits, 1u, __ATOMIC_RELEASE);
    if (fake != NULL && fake->sampleWait != NULL) {
        return fake->sampleWait() ? 0 : RHI_WAIT_NONE;
    }
    uint64_t ns = 0;
    return rhi_wait_value_ns(prev, &ns);
}

static const char *gpuClassName(uint8_t cls)
{
    return cls == RD_GF_WAITED  ? "returned at the end of GPU work"
           : cls == RD_GF_EARLY ? "early"
                                : "unknown (the wait failed)";
}

/* the round's tally into a line's words (the verdict's and the late one's) */
static void gpuTallyText(char *out, size_t size)
{
    snprintf(out, size,
             "%u presents timed: %u under %.1f ms (not counted), %u long calls with the picture "
             "before already finished (not counted), %u counted (%u returned at the end of GPU "
             "work, %u early), %u unknown (last result %d), %u reads of the picture before "
             "failed; %u jobs not Original, %u Original jobs without a present or a driver call",
             s_st.timed, s_st.shortCalls, RD_GPU_FIRST_CALL_MS, s_st.prevDone, s_st.counted,
             s_st.atEnd, s_st.counted - s_st.atEnd, s_st.unknown, (int)s_st.lastResult,
             s_st.readFailed, s_st.notOriginal, s_st.noPresent);
}

/* a timed present's class into the round's tally (RD_GF_*), and whether
   its read of the picture before failed */
static void gpuCount(uint8_t cls, int32_t result, int prevRead)
{
    __atomic_add_fetch(&s_st.timed, 1u, __ATOMIC_RELEASE);
    if (prevRead == -1) {
        __atomic_add_fetch(&s_st.readFailed, 1u, __ATOMIC_RELEASE);
    }
    if (cls == RD_GF_PREV_DONE) {
        __atomic_add_fetch(&s_st.prevDone, 1u, __ATOMIC_RELEASE);
    } else if (cls == RD_GF_SHORT) {
        __atomic_add_fetch(&s_st.shortCalls, 1u, __ATOMIC_RELEASE);
    } else if (cls == RD_GF_UNKNOWN) {
        __atomic_add_fetch(&s_st.unknown, 1u, __ATOMIC_RELEASE);
        s_st.lastResult = result;
    } else if (cls == RD_GF_WAITED || cls == RD_GF_EARLY) {
        if (cls == RD_GF_WAITED) {
            __atomic_add_fetch(&s_st.atEnd, 1u, __ATOMIC_RELEASE);
        }
        __atomic_add_fetch(&s_st.counted, 1u, __ATOMIC_RELEASE);
    }
}

/* the window's counts cleared (gpuVerdictTake), the verdict left undecided:
   the picture before's value, the round's mode and its late line kept */
static void gpuWindowClear(void)
{
    __atomic_store_n(&s_st.counted, 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&s_st.atEnd, 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&s_st.timed, 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&s_st.shortCalls, 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&s_st.unknown, 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&s_st.prevDone, 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&s_st.readFailed, 0u, __ATOMIC_RELEASE);
    s_st.notOriginal = s_st.noPresent = 0;
    s_st.lastResult = 0;
}

/* at RD_GPU_FIRST_SAMPLES counted the verdict: on with RD_GPU_FIRST_NEED
   or more at the end of GPU work, else off; its line.  The counts are a
   window of RD_GPU_FIRST_LATE timed presents: one that ends without a
   verdict (mostly short calls, or long ones too few) starts again from
   zero and the verdict stays undecided (the rule off for now), so the rare
   long call of a present that returns early (the owner's Pixel: the
   longest 1 to 4 ms of 300 a block) never adds up to 16, and a run that
   begins light still decides in its later GPU-bound scenes (the Mali-G52's
   stage 42, 155 s in); the first window's end has one line a round (a run
   and present mode) */
static void gpuVerdictTake(void)
{
    char tally[512];
    const char *mode = rhi_present_mode_name();
    if (s_st.counted < RD_GPU_FIRST_SAMPLES) {
        if (s_st.timed >= RD_GPU_FIRST_LATE) {
            if (!s_st.lateLogged) {
                s_st.lateLogged = true;
                gpuTallyText(tally, sizeof(tally));
                if (s_st.shortCalls * 2u >= s_st.timed) {
                    rd__log("submit thread: no verdict on the GPU's end first after %u Frame rate "
                            "Original presents (present mode %s; %s): the present calls are short "
                            "(%u of %u under %.1f ms): nothing decided, counted again from here "
                            "(every %u timed presents; the presents stay as they are meanwhile)",
                            s_st.timed, s_st.roundMode, tally, s_st.shortCalls, s_st.timed,
                            RD_GPU_FIRST_CALL_MS, (unsigned)RD_GPU_FIRST_LATE);
                } else {
                    rd__log("submit thread: no verdict on the GPU's end first after %u Frame rate "
                            "Original presents (present mode %s; %s): too few counted for one: "
                            "nothing decided, counted again from here (every %u timed presents; "
                            "the presents stay as they are meanwhile)",
                            s_st.timed, s_st.roundMode, tally, (unsigned)RD_GPU_FIRST_LATE);
                }
            }
            gpuWindowClear();
        }
        return;
    }
    const bool on = s_st.atEnd >= RD_GPU_FIRST_NEED;
    snprintf(s_st.verdictMode, sizeof(s_st.verdictMode), "%s", mode != NULL ? mode : "?");
    __atomic_store_n(&s_st.verdict, on ? RD_GPU_FIRST_ON : RD_GPU_FIRST_OFF, __ATOMIC_RELEASE);
    const unsigned n = ++s_st.verdicts;
    if (n <= 8u || n % 100u == 0u) {
        gpuTallyText(tally, sizeof(tally));
        rd__log("submit thread: %u of %u Frame rate Original presents returned at the end of GPU "
                "work (a call of %.1f ms or more after which the picture before's work was found "
                "ended within %.1f ms; %u needed; present mode %s; %s): %s (verdict %u of the "
                "run)",
                s_st.atEnd, s_st.counted, RD_GPU_FIRST_CALL_MS, RD_GPU_FIRST_NEAR_MS,
                (unsigned)RD_GPU_FIRST_NEED, s_st.verdictMode, tally,
                on ? "the driver's present waits for the GPU: each picture's GPU work is waited "
                     "for before its present from here on, outside the swapchain's lock"
                   : "the driver's present does not wait for the GPU: the presents stay as they "
                     "are, no wait before them",
                n);
    }
}

/* the round's tally cleared (a retake, or a present mode change while
   undecided), taken under `mode` */
static void gpuRoundClear(const char *mode)
{
    gpuWindowClear();
    s_st.prevValue = 0;
    s_st.lateLogged = false;
    snprintf(s_st.roundMode, sizeof(s_st.roundMode), "%s", mode != NULL ? mode : "?");
}

/* the verdict retaken where the present mode changed since it was taken
   (a FIFO present waits for the display, not for the GPU); while it is
   not taken, a present mode change starts the round again (its late line
   is the new mode's) */
static void gpuVerdictMode(void)
{
    const char *mode = rhi_present_mode_name();
    if (mode == NULL) {
        return;
    }
    if (__atomic_load_n(&s_st.verdict, __ATOMIC_RELAXED) == RD_GPU_FIRST_UNDECIDED) {
        if (strncmp(mode, s_st.roundMode, sizeof(s_st.roundMode)) != 0) {
            if (s_st.roundMode[0] != '\0') {
                rd__log("submit thread: the present mode is %s now (the GPU's end first's samples "
                        "were taken under %s): its samples start again",
                        mode, s_st.roundMode);
            }
            gpuRoundClear(mode);
        }
        return;
    }
    if (strncmp(mode, s_st.verdictMode, sizeof(s_st.verdictMode)) != 0) {
        rd__log("submit thread: the present mode is %s now (the verdict was taken under %s): the "
                "GPU's end first is decided again from the next presents",
                mode, s_st.verdictMode);
        gpuRoundClear(mode);
        __atomic_store_n(&s_st.verdict, RD_GPU_FIRST_UNDECIDED, __ATOMIC_RELEASE);
    }
}

/* a timed Original present while the verdict is not taken: under
   RD_GPU_FIRST_CALL_MS, or long with the picture before already finished
   as the call began (prevRead 1, the counter read just before it), nothing
   more; else the one wait for the previous present job's submission
   `prev` (0: none), its class, its line among the run's first
   RD_GPU_FIRST_LINES counted or unknown ones (the counter's instant reads
   of `prev` and `own` after the wait, read only), the verdict */
static void gpuSampleTake(RdSubmitJob *j, const RdSubmitTestGpu *fake, double callMs, uint64_t prev,
                          uint64_t own, int prevRead)
{
    int32_t r = 0;
    double waitMs = 0.0;
    const bool hasPrev = prev != 0;
    if (fake != NULL && fake->callMs != NULL) {
        callMs = fake->callMs(callMs); /* the test's own time of its driver's call */
    }
    if (callMs >= RD_GPU_FIRST_CALL_MS && hasPrev && prevRead != 1) {
        const double w0 = stNow();
        r = gpuSampleWait(fake, prev);
        waitMs = stNow() - w0;
        if (fake != NULL && fake->waitMs != NULL) {
            waitMs = fake->waitMs(waitMs); /* and of the wait after it */
        }
    }
    const uint8_t cls = rd__sq_gf_class(callMs, hasPrev, prevRead, r, waitMs);
    j->gfSample = cls;
    j->gfResult = r;
    j->gfPrevRead = (int8_t)prevRead;
    gpuCount(cls, r, prevRead);
    if ((cls == RD_GF_WAITED || cls == RD_GF_EARLY || cls == RD_GF_UNKNOWN) &&
        s_st.lines < RD_GPU_FIRST_LINES) {
        uint64_t p = prev, o = own;
        const int readPrev = rhi_submitted_finished(&p), readOwn = rhi_submitted_finished(&o);
        s_st.lines++;
        rd__log("submit thread: Frame rate Original sample %u (of the first %u logged): the "
                "picture before read %s as the present began; the present %.1f ms, then the wait "
                "for the picture before's GPU work %.1f ms (result %d); %s (%u counted, %u at the "
                "end of GPU work; %u long calls with the picture before already finished, %u "
                "reads failed); the counter read after the wait: the picture before's %d, its "
                "own %d (read only: 1 finished, 0 running, -1 not known)",
                s_st.lines, (unsigned)RD_GPU_FIRST_LINES,
                prevRead == 0 ? "running" : "not known (the read failed: the call still counted)",
                callMs, waitMs, (int)r, gpuClassName(cls), s_st.counted, s_st.atEnd, s_st.prevDone,
                s_st.readFailed, readPrev, readOwn);
    }
    gpuVerdictTake();
}

/* One picture on the GPU at a time (rd_submit_thread.h "one picture on
   the GPU at a time"): where the device table's ONE_AT_A_TIME holds (Arm's
   GPUs on Android, row arm-android), every job but the GPU's end first's
   samples (an Original job while its verdict is not taken: they time
   presents made with the picture before still running, so its round keeps
   the order it had); everywhere else no job (v0.11.16's order) */
static bool oneAtATime(const RdSubmitJob *j)
{
    return t_onS && s_st.one &&
           !(j->gpuFirst && s_st.gpuFirst &&
             __atomic_load_n(&s_st.verdict, __ATOMIC_RELAXED) == RD_GPU_FIRST_UNDECIDED);
}

/* A job's hand-over to the GPU, before its submits: the earlier pictures
   still on the GPU counted (the last two jobs' submissions read, no wait),
   and, one at a time, the wait for the picture before's GPU end (one
   unbounded wait on its submission, woken by that end: no poll), counted
   alone for the gate as the GPU's end first's wait is (the next picture is
   walked, acquired and recorded beside it); then the job's value kept.
   The count also goes with the job to its record (RdSubmitJob.onGpu, the
   per-picture table's on_gpu) */
/* the earlier pictures still on the GPU (the last two jobs' submissions
   read, no wait); *unknown where a read failed (the backend could not
   answer: the fence sync) */
static unsigned gpuOnCount(bool *unknown)
{
    unsigned on = 0;

    *unknown = false;
    for (int i = 0; i < 2; i++) {
        uint64_t v = s_st.gpuPrev[i];
        const int r = v != 0 ? rhi_submitted_finished(&v) : 1;

        if (r == 0) {
            on++;
        } else if (r < 0) {
            *unknown = true;
        }
    }
    return on;
}

static void gpuHandOver(RdSubmitJob *j, bool mayWait)
{
    bool unknown = false;
    unsigned on = gpuOnCount(&unknown);
    double waitMs = 0.0;
    bool waited = false;

    if (on != 0 && mayWait && oneAtATime(j)) {
        uint64_t ns = 0;
        const double a = stNow();

        gpuWaitPhase(true);
        /* counted as waited only where the backend made the wait (0): its
           RHI_WAIT_NONE returns at once, nothing held */
        waited = rhi_wait_value_ns(s_st.gpuPrev[0], &ns) == 0;
        gpuWaitPhase(false);
        waitMs = waited ? stNow() - a : 0.0;
        /* the count at the hand-over itself, after the wait: 0 where one at
           a time holds (the clause's evidence, "0 in N") */
        on = gpuOnCount(&unknown);
    }
    ico_mutex_lock(s_st.m);
    rd__sq_note_hand(&s_st.q, on, unknown, waited, waitMs);
    ico_mutex_unlock(s_st.m);
    j->onGpu = unknown ? 0u : (uint8_t)(on + 1u);
    rd__overlap_hand(&j->ov); /* the gap in numbers (rd_overlap.h), just before the submits */
}

/* after a job's submits: its value the newest */
static void gpuHandKeep(void)
{
    s_st.gpuPrev[1] = s_st.gpuPrev[0];
    s_st.gpuPrev[0] = rhi_last_submitted();
    rd__overlap_kept(s_st.gpuPrev[0]);
}

/* the present call of a job, one at a time, alone and on a mailbox
   swapchain (rd_thread_submit_present_alone; the lock taken there) */
static void presentPhase(const RdSubmitJob *j, bool on)
{
    if (!on) {
        __atomic_store_n(&s_presentAlone, 0, __ATOMIC_RELEASE);
        return;
    }
    if (!j->present || !oneAtATime(j) || !rhi_present_mailbox()) {
        return;
    }
    ico_mutex_lock(s_st.m);
    if (s_st.q.count == 1u) {
        freeNote();
    }
    __atomic_store_n(&s_presentAlone, s_st.q.count == 1u ? 1 : 0, __ATOMIC_RELEASE);
    ico_mutex_unlock(s_st.m);
}

static void presentCall(const RdSubmitJob *j)
{
    /* the even cadence's desired time for this present (0: any time) */
    rhi_present_desire(j->desiredMs > 0.0 ? (uint64_t)(j->desiredMs * 1e6) : 0u);
    const uint64_t before = rhi_present_last_id();
    rhi_present();
    rd__present_id_note(j->presentNo, before);
}

static void tail(RdSubmitJob *j)
{
    s_freeNoted = false;
    gpuHandOver(j, true);
    const double t0 = stNow();
    rd__submit_lists(j);
    gpuHandKeep();
    const double t1 = stNow();
    j->submitMs = t1 - t0;
    j->gfSample = RD_GF_NONE;
    j->gfResult = 0;
    j->gfPrevRead = -2;
    const RdSubmitTestGpu *fake = t_onS ? __atomic_load_n(&s_gpuFake, __ATOMIC_ACQUIRE) : NULL;
    if (fake != NULL && fake->submitted != NULL) {
        fake->submitted(); /* the test's GPU work begins */
    }
    const bool wanted = j->gpuFirst && t_onS;
    if (wanted && j->present) {
        gpuVerdictMode();
    }
    /* the rule wanted on this run and its verdict not taken: every job of
       the submit thread is in the round's tally, and the Original presents
       are timed (a job with a present, or the test's driver) */
    const bool round = s_st.gpuFirst && t_onS &&
                       __atomic_load_n(&s_st.verdict, __ATOMIC_RELAXED) == RD_GPU_FIRST_UNDECIDED;
    const bool presents = j->present || (fake != NULL && fake->present != NULL);
    const int verdict =
        wanted ? __atomic_load_n(&s_st.verdict, __ATOMIC_RELAXED) : RD_GPU_FIRST_OFF;
    const bool first = verdict == RD_GPU_FIRST_ON;
    const bool sample = round && wanted && presents;
    uint64_t own = 0, prev = 0;
    if (round && presents) {
        /* this job's own submission (an atomic load), the next long
           present's picture before */
        own = rhi_last_submitted();
        prev = s_st.prevValue;
        s_st.prevValue = own;
    }
    if (round && !sample) {
        j->gfSample = wanted ? (uint8_t)RD_GF_NO_PRESENT : (uint8_t)RD_GF_NOT_ORIGINAL;
        if (wanted) {
            s_st.noPresent++;
        } else {
            s_st.notOriginal++;
        }
    }
    if (first) {
        /* the GPU's end first (rd_submit_thread.h): the swapchain's lock is
           not held, so the render thread's next picture acquires and
           records beside this wait, and the game's gate does not count it
           as busy (rd_thread.c rd__thread_picture_busy); the present after
           it finds the picture's work done, and the picture before's (one
           queue: its counter reaches the newest submission last), so a
           present that returns at the end of either (the Mali-G52's, issue
           179) returns at once.  The next job is this queue's, after this
           present: the GPU holds one picture at a time */
        gpuWaitPhase(true);
        if (fake != NULL && fake->waitEnd != NULL) {
            fake->waitEnd(); /* the test's GPU end */
        }
        if (rhi_wait_submitted()) {
            __atomic_add_fetch(&s_gpuFirstWaited, 1u, __ATOMIC_RELEASE);
        }
        gpuWaitPhase(false);
        __atomic_add_fetch(&s_gpuFirstWaits, 1u, __ATOMIC_RELEASE);
    }
    {
        void (*hook)(void) = __atomic_load_n(&s_testHook, __ATOMIC_ACQUIRE);
        if (hook != NULL && t_onS) {
            hook(); /* the test's job that does not end: a driver's present that blocks */
        }
    }
    /* the witness, the one thing done just before the call: has the
       picture before's work already finished (a counter read, no wait)?
       Then a long call below was long for something else and is not
       counted.  The test's fake answers by its own clock */
    int prevRead = -2;
    if (sample && prev != 0) {
        if (fake != NULL && fake->prevFinished != NULL) {
            prevRead = fake->prevFinished();
        } else {
            uint64_t pv = prev;
            prevRead = rhi_submitted_finished(&pv);
        }
    }
    const double c0 = stNow();
    presentPhase(j, true);
    if (fake != NULL && fake->present != NULL) {
        fake->present(); /* the test's driver's present call (it may wait for the GPU) */
    }
    if (j->present) {
        presentCall(j);
    }
    presentPhase(j, false);
    const double c1 = stNow();
    rd__present_split_take(j, j->present);
    /* the present's time without the sample's wait after it (the wait is
       its own figure, in the sample's line) */
    j->presentMs = stNow() - t1;
    if (sample && j->presentSplit == 2u) {
        /* the lock taken but no driver call made (no swapchain, no
           acquired slot, a failed signal submit): not timed, not sampled */
        j->gfSample = RD_GF_NO_PRESENT;
        s_st.noPresent++;
    } else if (sample) {
        /* the driver's call where the backend timed it apart (not the
           swapchain lock's wait before it), else the whole present */
        const double callMs = rd__split_pacing_call_ms(j->presentSplit, j->presentCallMs, c1 - c0);
        gpuSampleTake(j, fake, callMs, prev, own, prevRead);
    }
}

/* a finished job's times into its replay's record and the render thread's
   block (on the thread that waited for it) */
static void apply(const RdSubmitJob *j)
{
    rd__perf_submit_times(j);
    rd__thread_note_submit(j->submitMs + j->presentMs);
}

/* ------------------------------------------------- the ahead order */

static const char *aheadWhyText(int code)
{
    switch (code) {
    case RD_AHEAD_OFF_LOST:
        return "the graphics device was lost";
    case RD_AHEAD_OFF_SUBMIT:
        return "a picture's submit failed";
    case RD_AHEAD_OFF_WAIT:
        return "a wait for a picture's GPU work failed";
    case RD_AHEAD_OFF_GUARD:
        return "4 of the last 16 present calls made with a later picture submitted waited for "
               "that picture's GPU work (a present that waits for all the work submitted)";
    case RD_AHEAD_OFF_THREAD:
        return "its waiting thread could not be made";
    case RD_AHEAD_OFF_TEST:
        return "a test's choice (rd__submit_test_ahead)";
    case RD_AHEAD_OFF_PREV:
        return "a start after one that lost the graphics device, hung its driver or was ended "
               "by the watchdog";
    case RD_AHEAD_OFF_ONE:
        return "one picture on the GPU at a time on this device (the device table's "
               "ONE_AT_A_TIME)";
    default:
        return NULL;
    }
}

/* the order off for the run, first reason only, with its line (what:
   the reason's numbers); the jobs already submitted finish as the
   one-at-a-time order's would (stMain).  Set before anything else is done
   with what was found: a device loss's handling (window_host.c
   device_lost_quit) drains this thread first, so it finds the order off */
static void aheadOffSet(int code, const char *what)
{
    int none = RD_AHEAD_OFF_NONE;
    if (!__atomic_compare_exchange_n(&s_st.aheadOff, &none, code, false, __ATOMIC_ACQ_REL,
                                     __ATOMIC_ACQUIRE)) {
        return;
    }
    __atomic_store_n(&s_aheadLive, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&s_aheadLastOff, code, __ATOMIC_RELEASE);
    __atomic_add_fetch(&s_aheadOffs, 1u, __ATOMIC_RELEASE);
    if (code != RD_AHEAD_OFF_TEST && code != RD_AHEAD_OFF_PREV) {
        int none2 = RD_AHEAD_OFF_NONE;
        (void)__atomic_compare_exchange_n(&s_aheadRunOff, &none2, code, false, __ATOMIC_ACQ_REL,
                                          __ATOMIC_ACQUIRE);
    }
    rd__log("submit thread: the next picture is not submitted ahead for the rest of this run: "
            "%s%s%s%s; "
            "back to one picture on the GPU at a time (each picture's GPU work waited for before "
            "its present, the next submitted after that present), the pictures already "
            "submitted presented first",
            aheadWhyText(code), what != NULL ? " (" : "", what != NULL ? what : "",
            what != NULL ? ")" : "");
}

/* the order wanted for job j (its post's choice, the run's state, the
   verdict on): read outside the lock on a copy (only this thread takes
   jobs).  The present mode is checked (gpuVerdictMode, as tail does) only
   with the verdict on, so a run whose verdict is not on goes through
   exactly the calls it made before this order existed */
static bool aheadWants(const RdSubmitJob *j)
{
    if (!j->gpuFirst || !t_onS || !s_st.gpuFirst ||
        __atomic_load_n(&s_st.aheadOff, __ATOMIC_ACQUIRE) != RD_AHEAD_OFF_NONE ||
        __atomic_load_n(&s_st.verdict, __ATOMIC_RELAXED) != RD_GPU_FIRST_ON) {
        return false;
    }
    if (rhi_device_lost()) {
        aheadOffSet(RD_AHEAD_OFF_LOST, NULL); /* a loss another thread found first */
        return false;
    }
    if (j->present) {
        gpuVerdictMode();
    }
    return __atomic_load_n(&s_st.verdict, __ATOMIC_RELAXED) == RD_GPU_FIRST_ON;
}

/* the waiter thread: one unbounded wait at a time for the held job's
   submission (s_st.wValue), its result and its return's time, nothing else
   (no queue call, no present, no counter of the backend but the wait's
   own: vk_cmd.c rhi_wait_value_ns, which the submit thread makes no more
   while the order runs); a quit asked while a wait is armed waits first */
static void waiterMain(void *u)
{
    (void)u;
    t_onW = true;
    ico_mutex_lock(s_st.m);
    for (;;) {
        while (!s_st.wArmed && !s_st.wQuit) {
            ico_cond_wait(s_st.wc, s_st.m);
        }
        if (!s_st.wArmed) {
            break;
        }
        const uint64_t value = s_st.wValue;
        ico_mutex_unlock(s_st.m);
        const RdSubmitTestGpu *fake = __atomic_load_n(&s_gpuFake, __ATOMIC_ACQUIRE);
        if (fake != NULL && fake->waitValue != NULL) {
            fake->waitValue(value); /* the test's GPU end of that job */
        }
        uint64_t ns = 0;
        const int32_t r = rhi_wait_value_ns(value, &ns);
        const double t = stNow();
        __atomic_add_fetch(&s_aheadWaits, 1u, __ATOMIC_RELEASE);
        ico_mutex_lock(s_st.m);
        s_st.wArmed = false;
        s_st.wDone = true;
        s_st.wResult = r;
        s_st.wEndMs = t;
        ico_cond_broadcast(s_st.c);
    }
    ico_mutex_unlock(s_st.m);
}

/* the waiter made (on the submit thread, at the order's first job): false
   and the order off where it cannot be */
static bool aheadWaiter(void)
{
    if (s_st.wth != NULL) {
        return true;
    }
    if (s_st.wc == NULL) {
        s_st.wc = ico_cond_create();
    }
    s_st.wth = s_st.wc != NULL ? ico_thread_create(waiterMain, NULL) : NULL;
    if (s_st.wth == NULL) {
        aheadOffSet(RD_AHEAD_OFF_THREAD, NULL);
        return false;
    }
    return true;
}

/* the waiter asked to wait for `value` (the lock held) */
static void aheadArm(uint64_t value)
{
    s_st.wValue = value;
    s_st.wDone = false;
    s_st.wArmed = true;
    ico_cond_broadcast(s_st.wc);
}

/* the ahead order's jobs on the submit thread: the held one (submitted,
   its GPU work waited for by the waiter, or here where the order went off
   with it submitted: self), the next (submitted behind it); each one's
   submit end (its presentMs from there, as tail's); the gap after the held
   job's GPU end while no next was submitted (its times, rd__sq_gap_parts) */
typedef struct Ahead {
    RdSubmitJob held, next;
    bool haveHeld, haveNext, heldSelf;
    double heldT1, nextT1;
    uint64_t heldValue, nextValue;
    bool gapOpen, gapNotPosted;
    double gapEnd, gapWake, gapPresented, gapFinished;
    /* the guard's call classed when the later picture's wait returns
       (RD_GD_PENDING: read running as the call returned): its call time,
       its return, the later picture's earliest GPU start */
    bool pend;
    double pendCallMs, pendReturn, pendLaterStart;
} Ahead;

/* a job's ends and submits (rd__sq_tail_steps, without the present) timed
   apart, the test's GPU begun (as tail), the job's submission value
   (rhi_last_submitted: the waiter's), the check of what the submits did
   (each of them moved the counter) */
static int aheadSubmit(RdSubmitJob *j, double *endMs, double *submitMs, uint64_t *value)
{
    const RdSubmitTestGpu *fake = __atomic_load_n(&s_gpuFake, __ATOMIC_ACQUIRE);
    gpuHandOver(j, false); /* counted: the ahead order hands over beside the picture before */
    const uint64_t v0 = rhi_last_submitted();
    RdSqStep st[RD_SQ_TAIL_MAX];
    const uint32_t n = rd__sq_tail_steps(j, st);
    double ends = 0.0, subs = 0.0;
    uint32_t submits = 0;
    const double t0 = stNow();
    for (uint32_t k = 0; k < n; k++) {
        const double a = stNow();
        if (st[k].what == RD_SQ_END) {
            rhi_end_commands((RhiCommandList){st[k].cl});
            ends += stNow() - a;
        } else if (st[k].what == RD_SQ_SUBMIT) {
            rhi_submit((RhiCommandList){st[k].cl});
            subs += stNow() - a;
            submits++;
        }
    }
    if (fake != NULL && fake->submitted != NULL) {
        const double a = stNow();
        fake->submitted(); /* the test's GPU work begins (its submit time) */
        subs += stNow() - a;
    }
    j->submitMs = stNow() - t0;
    gpuHandKeep();
    j->gfSample = RD_GF_NONE;
    j->gfResult = 0;
    j->gfPrevRead = -2;
    *endMs = ends;
    *submitMs = subs;
    *value = rhi_last_submitted();
    /* every submit of the job moved the counter (one that failed without a
       loss, out of memory, leaves it a step short) */
    return rd__sq_ahead_check_submit(v0, *value, submits, rhi_device_lost());
}

/* the later picture's submission read at once (the guard's): the test's
   fake by its clock, else the backend's counter (1 ended, 0 running, -1
   not known) */
static int aheadLaterRead(const RdSubmitTestGpu *fake, uint64_t value)
{
    if (fake != NULL && fake->laterFinished != NULL) {
        return fake->laterFinished(value);
    }
    uint64_t v = value;
    return value != 0 ? rhi_submitted_finished(&v) : -1;
}

/* a call's final class into the window (every call made with a later
   picture submitted takes its place there) and a long one's into the
   counts; the order off at the RD_AHEAD_GUARD_LONG-th counted one in the
   window of RD_AHEAD_GUARD_WINDOW */
static void aheadGuardClass(uint8_t cls, double callMs)
{
    uint64_t *n = cls == RD_GD_WAITED   ? &s_guardWaited
                  : cls == RD_GD_SLOW   ? &s_guardSlow
                  : cls == RD_GD_DONE   ? &s_guardDone
                  : cls == RD_GD_BRIEF  ? &s_guardBrief
                  : cls == RD_GD_FAILED ? &s_guardFailed
                                        : NULL;
    if (cls == RD_GD_PENDING) {
        return; /* not yet classed */
    }
    if (n != NULL) {
        /* a long call (a short one only takes its place in the window) */
        __atomic_add_fetch(n, 1u, __ATOMIC_RELEASE);
        ico_mutex_lock(s_st.m);
        rd__sq_note_guard_class(&s_st.q, cls);
        ico_mutex_unlock(s_st.m);
    }
    if (rd__sq_guard_note(&s_st.guard, rd__sq_guard_counts(cls)) &&
        __atomic_load_n(&s_st.aheadOff, __ATOMIC_ACQUIRE) == RD_AHEAD_OFF_NONE) {
        char what[160];
        snprintf(what, sizeof(what), "this call %.1f ms, %s; %u of %u such calls so far counted",
                 callMs,
                 cls == RD_GD_FAILED ? "a read or wait of the later picture failed"
                                     : "the later picture's work found ended at its return",
                 s_st.guard.longs, s_st.guard.calls);
        aheadOffSet(RD_AHEAD_OFF_GUARD, what);
    }
}

/* the held job's present (the test's hook and driver as tail's), timed: the
   present call (the backend's split where it times it, else the whole
   call) into the guard where a later picture is submitted (a->haveNext):
   the later picture's work read just before the call and just after it,
   the call classed (rd__sq_guard_class) or kept pending for the later
   picture's wait (a->pend); heldEnd, the held picture's GPU end as seen */
static void aheadPresent(RdSubmitJob *j, double t1, Ahead *a, double heldEnd)
{
    const RdSubmitTestGpu *fake = __atomic_load_n(&s_gpuFake, __ATOMIC_ACQUIRE);
    const bool later = a->haveNext;
    {
        void (*hook)(void) = __atomic_load_n(&s_testHook, __ATOMIC_ACQUIRE);
        if (hook != NULL) {
            hook(); /* the test's job that does not end */
        }
    }
    if (rhi_device_lost()) {
        aheadOffSet(RD_AHEAD_OFF_LOST, NULL);
    }
    const int readBefore = later ? aheadLaterRead(fake, a->nextValue) : -2;
    const double c0 = stNow();
    if (fake != NULL && fake->present != NULL) {
        fake->present(); /* the test's driver's present call */
    }
    if (j->present) {
        presentCall(j);
    }
    const double c1 = stNow();
    rd__present_split_take(j, j->present);
    j->presentMs = stNow() - t1;
    if (!later || (j->present && j->presentSplit == 2u)) {
        return; /* no later picture, or no driver call made: not the guard's */
    }
    const double callMs = rd__split_pacing_call_ms(j->presentSplit, j->presentCallMs, c1 - c0);
    __atomic_add_fetch(&s_aheadPresents, 1u, __ATOMIC_RELEASE);
    ico_mutex_lock(s_st.m);
    rd__sq_note_guard(&s_st.q, callMs);
    ico_mutex_unlock(s_st.m);
    if (callMs < RD_GPU_FIRST_CALL_MS || readBefore == 1) {
        aheadGuardClass(rd__sq_guard_class(callMs, readBefore, 0, false, 0, 0.0, c1, 0.0), callMs);
        return; /* short, or the later picture's work ended first: no read after */
    }
    const int readAfter = aheadLaterRead(fake, a->nextValue);
    const double laterStart = a->nextT1 > heldEnd ? a->nextT1 : heldEnd;
    const uint8_t cls =
        rd__sq_guard_class(callMs, readBefore, readAfter, false, 0, 0.0, c1, laterStart);
    if (cls == RD_GD_PENDING) {
        a->pend = true;
        a->pendCallMs = callMs;
        a->pendReturn = c1;
        a->pendLaterStart = laterStart;
        return;
    }
    aheadGuardClass(cls, callMs);
}

/* The ahead order's step (the lock held on entry and on return): true when
   it did something.  (1) The oldest job posted and not submitted, wanted
   in this order (aheadWants): ended and submitted at once, its value
   kept, the held one (the waiter armed for it) or the next (behind the
   held one; counted early when the held one's GPU end had not been seen
   by its submit's end, else its idle gap noted).  A job not wanted waits
   until no job of this order is left, then runs one at a time (stMain).
   (2) The held job's wait returned (or, the order off, made here as the
   one-at-a-time order makes it): its present, its finish, the next one
   held and the waiter armed for it.  Otherwise nothing (the caller waits
   on the queue's condition, which the waiter's return broadcasts). */
static bool aheadStep(Ahead *a)
{
    const RdSubmitJob *peek = a->haveNext ? NULL : rd__sq_peek_unsent(&s_st.q);
    if (peek != NULL) {
        const RdSubmitJob c = *peek;
        ico_mutex_unlock(s_st.m);
        const bool want = aheadWants(&c) && aheadWaiter();
        ico_mutex_lock(s_st.m);
        if (want) {
            RdSubmitJob j;
            (void)rd__sq_take_unsent(&s_st.q, &j);
            __atomic_store_n(&s_aheadLive, 1, __ATOMIC_RELEASE);
            const bool first = !s_st.aheadLogged;
            s_st.aheadLogged = true;
            ico_mutex_unlock(s_st.m);
            if (first) {
                rd__log("submit thread: the next picture is submitted ahead from here on (the "
                        "verdict on): each picture's lists are submitted as soon as it is "
                        "handed over, beside the picture before's wait for its GPU work, which a "
                        "thread of its own makes; that picture is presented once its work has "
                        "ended (the GPU holds up to two pictures, the swapchain's lock still not "
                        "held through a wait)");
                void (*mark)(void) = __atomic_load_n(&s_aheadMarkFn, __ATOMIC_ACQUIRE);
                if (mark != NULL) {
                    mark(); /* the install's "in effect" mark, before its first submit */
                }
            }
            const double taken = stNow();
            double endMs = 0.0, subMs = 0.0;
            uint64_t value = 0;
            const int check = aheadSubmit(&j, &endMs, &subMs, &value);
            const double t1 = stNow();
            __atomic_add_fetch(&s_aheadSubmits, 1u, __ATOMIC_RELEASE);
            if (check != RD_AHEAD_OFF_NONE) {
                char what[96];
                snprintf(what, sizeof(what),
                         "the submission counter at %llu after it, short of its submits",
                         (unsigned long long)value);
                aheadOffSet(check, check == RD_AHEAD_OFF_SUBMIT ? what : NULL);
            }
            ico_mutex_lock(s_st.m);
            if (a->haveHeld) {
                /* behind the held one: early when its GPU end was not seen
                   by the end of this submit */
                const bool early = !s_st.wDone || s_st.wEndMs >= t1;
                rd__sq_note_ahead(&s_st.q, early);
                if (early) {
                    __atomic_add_fetch(&s_aheadEarly, 1u, __ATOMIC_RELEASE);
                } else {
                    RdSqGap g;
                    rd__sq_gap_parts(s_st.wEndMs, 0.0, 0.0, 0.0, taken, taken + endMs, t1, &g);
                    rd__sq_note_gap(&s_st.q, &g, false);
                }
                a->next = j;
                a->nextT1 = t1;
                a->nextValue = value;
                a->haveNext = true;
            } else {
                if (a->gapOpen) {
                    /* the picture before already presented and finished:
                       the GPU idle from its end to this submit's */
                    RdSqGap g;
                    rd__sq_gap_parts(a->gapEnd, a->gapWake, a->gapPresented, a->gapFinished, taken,
                                     taken + endMs, t1, &g);
                    rd__sq_note_ahead(&s_st.q, false);
                    rd__sq_note_gap(&s_st.q, &g, a->gapNotPosted);
                    a->gapOpen = false;
                }
                a->held = j;
                a->heldT1 = t1;
                a->heldValue = value;
                a->haveHeld = true;
                a->heldSelf = false;
                if (__atomic_load_n(&s_st.aheadOff, __ATOMIC_ACQUIRE) == RD_AHEAD_OFF_NONE) {
                    aheadArm(value);
                } else {
                    a->heldSelf = true; /* turned off by its own submit: waited for here */
                }
            }
            return true;
        }
        a->gapOpen = false; /* the next job is not this order's: no gap of it */
        /* not in effect for the gate from here (a present mode change made
           the verdict undecided with a job held): the next picture is not
           handed over to wait behind the held one's present, which the
           gate would otherwise read as not busy */
        __atomic_store_n(&s_aheadLive, 0, __ATOMIC_RELEASE);
        if (!a->haveHeld) {
            return false; /* the one-at-a-time order takes it */
        }
    }
    if (!a->haveHeld || !(s_st.wDone || a->heldSelf)) {
        return false;
    }
    /* (2) the held job's GPU work ended */
    const double endSeen = a->heldSelf ? 0.0 : s_st.wEndMs;
    /* the held picture's GPU end as this thread knows it (the waiter's
       return, or the return of its own wait below; 0 none made): the next
       one's present time counts from it (rd__sq_present_from) */
    double heldEnd = endSeen;
    const int32_t result = s_st.wResult;
    const bool waited = !a->heldSelf;
    s_st.wDone = false;
    ico_mutex_unlock(s_st.m);
    const double wake = stNow();
    if (waited) {
        const int check = rd__sq_ahead_check_wait(result, rhi_device_lost());
        if (check != RD_AHEAD_OFF_NONE) {
            char what[64];
            snprintf(what, sizeof(what), "result %d", (int)result);
            aheadOffSet(check, check == RD_AHEAD_OFF_WAIT ? what : NULL);
        }
    } else {
        /* the order off with this job submitted: its wait as the
           one-at-a-time order makes it (tail's `first`) */
        const RdSubmitTestGpu *fake = __atomic_load_n(&s_gpuFake, __ATOMIC_ACQUIRE);
        if (__atomic_load_n(&s_st.verdict, __ATOMIC_RELAXED) == RD_GPU_FIRST_ON) {
            if (fake != NULL && fake->waitEnd != NULL) {
                fake->waitEnd();
            }
            if (rhi_wait_submitted()) {
                __atomic_add_fetch(&s_gpuFirstWaited, 1u, __ATOMIC_RELEASE);
            }
            __atomic_add_fetch(&s_gpuFirstWaits, 1u, __ATOMIC_RELEASE);
            heldEnd = stNow();
        }
    }
    if (a->pend) {
        /* the call before, pending on this picture's work (the later
           picture then): classed by this wait's return, as the samples'
           wait (RD_GPU_FIRST_NEAR_MS); after the order went off with it
           submitted, dropped */
        a->pend = false;
        if (waited) {
            aheadGuardClass(rd__sq_guard_class(a->pendCallMs, 0, 0, true, result, endSeen,
                                               a->pendReturn, a->pendLaterStart),
                            a->pendCallMs);
        }
    }
    RdSubmitJob j = a->held;
    aheadPresent(&j, a->heldT1, a, endSeen);
    const double presented = stNow();
    cpu_place_note(&s_cores, cpu_place_now());
    ico_mutex_lock(s_st.m);
    {
        const double ms = j.submitMs + j.presentMs;
        __atomic_store_n(&s_ownNs, (uint64_t)(j.submitMs * 1e6), __ATOMIC_RELAXED);
        const uint64_t ns = ms > 0.0 ? (uint64_t)(ms * 1e6) : 1u;
        s_st.jobMaxNs = ns > s_st.jobMaxNs ? ns : s_st.jobMaxNs;
    }
    rd__sq_finish_sent(&s_st.q, &j);
    __atomic_sub_fetch(&s_slotJobs[j.slot % RHI_FRAMES_IN_FLIGHT], 1u, __ATOMIC_RELEASE);
    if (rd__sq_idle(&s_st.q)) {
        __atomic_store_n(&s_st.busy, 0, __ATOMIC_RELEASE);
    }
    ico_cond_broadcast(s_st.c);
    const double finished = stNow();
    a->haveHeld = false;
    if (a->haveNext) {
        /* the next one held: its wait armed, or made here (the order off);
           its present time from the moment it became the GPU's current
           picture (the held one's end), not from its submit behind it: one
           GPU stall is then one long present, in its own picture's record,
           as with one picture at a time */
        a->held = a->next;
        a->heldT1 = rd__sq_present_from(a->nextT1, heldEnd);
        a->heldValue = a->nextValue;
        a->haveHeld = true;
        a->haveNext = false;
        a->heldSelf = __atomic_load_n(&s_st.aheadOff, __ATOMIC_ACQUIRE) != RD_AHEAD_OFF_NONE;
        if (!a->heldSelf) {
            aheadArm(a->heldValue);
        }
    } else if (waited && __atomic_load_n(&s_st.aheadOff, __ATOMIC_ACQUIRE) == RD_AHEAD_OFF_NONE) {
        /* the GPU idle until the next picture's submit: its gap open */
        a->gapOpen = true;
        a->gapNotPosted = s_st.q.count == 0;
        a->gapEnd = endSeen;
        a->gapWake = wake;
        a->gapPresented = presented;
        a->gapFinished = finished;
    }
    return true;
}

static void stMain(void *u)
{
    (void)u;
    t_onS = true;
    if (s_st.begin != NULL) {
        s_st.begin(s_st.user);
    }
    Ahead ahead;
    memset(&ahead, 0, sizeof(ahead));
    ico_mutex_lock(s_st.m);
    for (;;) {
        RdSubmitJob j;
        if (s_st.gpuFirst && aheadStep(&ahead)) {
            continue;
        }
        if (rd__sq_next(&s_st.q, &j)) {
            if (s_st.gpuFirst) {
                /* one at a time from here: the gate counts its present */
                __atomic_store_n(&s_aheadLive, 0, __ATOMIC_RELEASE);
            }
            ico_mutex_unlock(s_st.m);
            tail(&j);
            cpu_place_note(&s_cores, cpu_place_now());
            ico_mutex_lock(s_st.m);
            {
                const double ms = j.submitMs + j.presentMs;
                __atomic_store_n(&s_ownNs, (uint64_t)(j.submitMs * 1e6), __ATOMIC_RELAXED);
                const uint64_t ns = ms > 0.0 ? (uint64_t)(ms * 1e6) : 1u; /* 0 is "none" */

                s_st.jobMaxNs = ns > s_st.jobMaxNs ? ns : s_st.jobMaxNs;
            }
            rd__sq_finish(&s_st.q, &j);
            freeNote();
            __atomic_sub_fetch(&s_slotJobs[j.slot % RHI_FRAMES_IN_FLIGHT], 1u, __ATOMIC_RELEASE);
            if (rd__sq_idle(&s_st.q)) {
                /* what the job wrote is the other threads' once they read this */
                __atomic_store_n(&s_st.busy, 0, __ATOMIC_RELEASE);
            }
            ico_cond_broadcast(s_st.c);
            continue;
        }
        if (s_st.quit && rd__sq_idle(&s_st.q)) {
            break; /* what was queued ran first */
        }
        ico_cond_wait(s_st.c, s_st.m);
    }
    ico_cond_broadcast(s_st.c);
    ico_mutex_unlock(s_st.m);
}

/* the slot guard (rhi.h rhi_set_slot_guard): the render thread's slot
   call of `slot` runs beside this thread's work when no job of that slot is
   queued or running and it keeps no list of its own for this thread */
static bool slotFree(void *u, uint32_t slot)
{
    (void)u;
    return s_st.apart && !t_onS && !t_kept && rd_thread_on_render() &&
           __atomic_load_n(&s_slotJobs[slot % RHI_FRAMES_IN_FLIGHT], __ATOMIC_ACQUIRE) == 0;
}

static bool slotPending(void *u, uint32_t slot)
{
    (void)u;
    return __atomic_load_n(&s_slotJobs[slot % RHI_FRAMES_IN_FLIGHT], __ATOMIC_ACQUIRE) != 0;
}

static bool slotWorker(void *u)
{
    (void)u;
    return t_onS;
}

/* the slots apart, and why not (NULL: apart) */
static const char *apartWhy(const RhiLimits *l)
{
    const char *env = getenv("ICO_RD_SUBMIT_OVERLAP");
    if (env != NULL && strcmp(env, "0") == 0) {
        return "ICO_RD_SUBMIT_OVERLAP=0";
    }
    if (!l->slotOverlap) {
        return rhi_backend() == RHI_BACKEND_VULKAN
                   ? "the device's frame slots are not apart: no timeline semaphore, or "
                     "ICO_VK_SLOT_OVERLAP=0"
                   : "this graphics API keys its frame slot on one index";
    }
    return NULL;
}

/* where the GPU's end first's choice came from: the device table's row
   (the android row, issue 179), or a test's */
static const char *gpuFirstWhere(void)
{
    if (s_gpuFirstForce >= 0) {
        return "a test's choice (rd__submit_test_gpu_first)";
    }
    const RhiDeviceChoices *c = rhi_device_table_current();
    size_t n = 0;
    const RhiDeviceRow *rows = rhi_device_table_rows(&n);
    if (c != NULL && c->row[RHI_DC_PRESENT_FREE] >= 0 && (size_t)c->row[RHI_DC_PRESENT_FREE] < n) {
        return rows[c->row[RHI_DC_PRESENT_FREE]].id;
    }
    return "the device table";
}

/* the GPU's end first wanted for this run (rd_submit_thread.h): the device
   table's PRESENT_FREE, or a test's choice */
static bool gpuFirstWanted(void)
{
    return s_gpuFirstForce >= 0 ? s_gpuFirstForce != 0 : rd__device_value(RHI_DC_PRESENT_FREE) != 0;
}

/* where one picture on the GPU at a time came from: the device table's row
   (arm-android: Arm's GPUs on Android, the Mali-G52's logs the evidence),
   or a test's */
static const char *oneWhere(void)
{
    if (s_oneForce >= 0) {
        return "a test's choice (rd__submit_test_one_at_a_time)";
    }
    const RhiDeviceChoices *c = rhi_device_table_current();
    size_t n = 0;
    const RhiDeviceRow *rows = rhi_device_table_rows(&n);
    if (c == NULL || c->row[RHI_DC_ONE_AT_A_TIME] < 0 ||
        (size_t)c->row[RHI_DC_ONE_AT_A_TIME] >= n) {
        return "the device table";
    }
    const char *id = rows[c->row[RHI_DC_ONE_AT_A_TIME]].id;
    return strcmp(id, "arm-android") == 0
               ? "the device table's row arm-android: Arm's GPUs on Android, where the Mali-G52's "
                 "logs are the evidence; every other GPU keeps the order it had"
               : id;
}

/* one picture on the GPU at a time wanted for this start (the device
   table's ONE_AT_A_TIME, or a test's choice) */
static bool oneWanted(void)
{
    return s_oneForce >= 0 ? s_oneForce != 0 : rd__device_value(RHI_DC_ONE_AT_A_TIME) != 0;
}

#if ICO_DIAG179
/* issue 179's test build's live phase (rd_bench_run.h rd_bench_live_one):
   one picture at a time on (1) where the start could have it (its fence
   read works: the start's own check, oneNoSync / oneReadFailed), off (0),
   the start's own again (-1), with the threads drained.  Off is the
   release's own form without it: the ahead order the start held off for
   one at a time alone (RD_AHEAD_OFF_ONE) is opened, so the verdict decides
   it as it does in the release; a hold for any other reason stays */
static int s_oneStart = -1; /* the start's own, while the test build holds another */
static int s_aheadOffStart = -1;

int rd_bench_live_one(int mode)
{
    if (s_st.th == NULL) {
        return -1;
    }
    (void)rd_thread_drain();
    if (s_oneStart < 0) {
        s_oneStart = s_st.one ? 1 : 0;
        s_aheadOffStart = __atomic_load_n(&s_st.aheadOff, __ATOMIC_ACQUIRE);
    }
    uint64_t probe = 0;
    const bool readable = rhi_limits()->progressRead && rhi_limits()->slotOverlap &&
                          rhi_submitted_finished(&probe) >= 0;
    const bool able = s_oneStart == 1 || (oneWanted() && readable);
    const bool on = mode < 0 ? s_oneStart == 1 : (mode != 0 && able);
    __atomic_store_n(&s_st.one, on, __ATOMIC_RELEASE);
    /* the ahead order: held off for one at a time while it is on, open
       when it is off (where the start held it off for that alone) */
    const int cur = __atomic_load_n(&s_st.aheadOff, __ATOMIC_ACQUIRE);
    if (s_aheadOffStart == RD_AHEAD_OFF_ONE || s_aheadOffStart == RD_AHEAD_OFF_NONE) {
        if (on && cur == RD_AHEAD_OFF_NONE) {
            __atomic_store_n(&s_st.aheadOff, RD_AHEAD_OFF_ONE, __ATOMIC_RELEASE);
            __atomic_store_n(&s_aheadLive, 0, __ATOMIC_RELEASE);
        } else if (!on && cur == RD_AHEAD_OFF_ONE) {
            __atomic_store_n(&s_st.aheadOff, RD_AHEAD_OFF_NONE, __ATOMIC_RELEASE);
        }
    }
    if (mode < 0) {
        if (__atomic_load_n(&s_st.aheadOff, __ATOMIC_ACQUIRE) == RD_AHEAD_OFF_NONE ||
            __atomic_load_n(&s_st.aheadOff, __ATOMIC_ACQUIRE) == RD_AHEAD_OFF_ONE) {
            __atomic_store_n(&s_st.aheadOff, s_aheadOffStart, __ATOMIC_RELEASE);
        }
        s_oneStart = -1;
        s_aheadOffStart = -1;
    }
    return on ? 1 : 0;
}

int rd_bench_live_ahead_verdict(uint64_t *submitted)
{
    if (submitted) {
        *submitted = __atomic_load_n(&s_aheadSubmits, __ATOMIC_ACQUIRE);
    }
    if (s_st.th == NULL || !s_st.gpuFirst) {
        return -1;
    }
    return __atomic_load_n(&s_st.verdict, __ATOMIC_RELAXED) == RD_GPU_FIRST_UNDECIDED ? 0 : 1;
}

int rd_bench_live_ahead_open(void)
{
    if (s_st.th == NULL) {
        return -1;
    }
    return __atomic_load_n(&s_st.aheadOff, __ATOMIC_ACQUIRE) == RD_AHEAD_OFF_NONE ? 1 : 0;
}

void rd_bench_live_ahead_words(char *out, size_t cap)
{
    if (s_st.th == NULL) {
        snprintf(out, cap, "the ahead order: no submit thread");
        return;
    }
    const int off = __atomic_load_n(&s_st.aheadOff, __ATOMIC_ACQUIRE);
    const char *why = aheadWhyText(off);
    snprintf(out, cap, "the ahead order: %s%s%s",
             !s_st.gpuFirst ? "not wanted on this device (the GPU's end first is off)"
             : off == RD_AHEAD_OFF_NONE
                 ? (__atomic_load_n(&s_aheadLive, __ATOMIC_ACQUIRE) ? "submitting ahead"
                                                                    : "open (its verdict decides)")
                 : "held off: ",
             s_st.gpuFirst && off != RD_AHEAD_OFF_NONE && why ? why : "",
             s_st.gpuFirst && off != RD_AHEAD_OFF_NONE && !why ? "a reason not named" : "");
}
#endif

/* its line where it is wanted (none elsewhere: the desktop's log as
   before); on with the frame slots apart (notApart NULL), else why not */
static void gpuFirstLine(bool want, const char *notApart)
{
    if (s_st.gpuFirst) {
        rd__log(
            "submit thread: with Frame rate Original each picture's GPU work may be waited "
            "for before its present, outside the swapchain's lock (the next picture walked, "
            "acquired and recorded meanwhile, handed over instead of skipped as busy, "
            "submitted after that present: the GPU holds one picture at a time): decided "
            "from the first %u Original presents whose driver's call lasts %.1f ms or more "
            "and begins with the picture before's GPU work still running, on where %u or more of them returned at the end of GPU work (after each such "
            "call one wait for the picture before's GPU work, found ended within %.1f ms: a "
            "driver whose present waits for the GPU); shorter calls are only timed, and "
            "every %u timed presents without a verdict the counts start again (a driver "
            "whose present returns early keeps the presents as they are); %s, issue 179",
            (unsigned)RD_GPU_FIRST_SAMPLES, RD_GPU_FIRST_CALL_MS, (unsigned)RD_GPU_FIRST_NEED,
            RD_GPU_FIRST_NEAR_MS, (unsigned)RD_GPU_FIRST_LATE, gpuFirstWhere());
    } else if (want) {
        rd__log("submit thread: Frame rate Original's pictures present as before, their GPU "
                "work not waited for first (%s: the next picture's graphics calls wait for the "
                "submit thread anyway; %s)",
                notApart, gpuFirstWhere());
    }
}

/* the ahead order held off for this start, and why (its line; NULL: it may
   run once the verdict is on) and its code (*code, RD_AHEAD_OFF_*): the
   tests' choice; the order turned off earlier in this run (s_aheadRunOff:
   its own reason kept, the thread started again by a Graphics API switch);
   the loss ladder (port/rhi rhi_tile_rule.h ICO_LOSS_ROW: the starts in a
   row before this one that lost the graphics device or hung its driver,
   port/platform/diag_host.c); the previous run's end or the install's mark
   (rd_thread_submit_ahead_prev: the watchdog's end, port/platform/
   ahead_mark.h's block until the version changes) */
static const char *aheadHeldOff(char *buf, size_t size, int *code)
{
    if (s_st.one) {
        /* rd_submit_thread.h "one picture on the GPU at a time": every log
           of the Mali-G52 with two pictures queued shows single render
           passes stalling at 13-44 times their median, the logs with one at
           a time do not (a correlation, the Mali-G52's logs alone) */
        *code = RD_AHEAD_OFF_ONE;
        snprintf(buf, size,
                 "one picture on the GPU at a time on this device, %s: the next picture handed "
                 "to the GPU only once the one before has ended its GPU work",
                 oneWhere());
        return buf;
    }
    *code = RD_AHEAD_OFF_PREV;
    if (s_aheadForce == 0) {
        *code = RD_AHEAD_OFF_TEST;
        snprintf(buf, size, "a test's choice (rd__submit_test_ahead)");
        return buf;
    }
    const int runOff = __atomic_load_n(&s_aheadRunOff, __ATOMIC_ACQUIRE);
    if (runOff != RD_AHEAD_OFF_NONE && aheadWhyText(runOff) != NULL) {
        *code = runOff;
        snprintf(buf, size,
                 "turned off earlier in this run, before the graphics started again: %s; it "
                 "stays off until the game is started again",
                 aheadWhyText(runOff));
        return buf;
    }
    const char *row = getenv("ICO_LOSS_ROW");
    char *end = NULL;
    const unsigned long lost = row != NULL && row[0] != '\0' ? strtoul(row, &end, 10) : 0ul;
    if (lost > 0 && end != NULL && *end == '\0') {
        snprintf(buf, size,
                 "the loss ladder: %lu start%s in a row before this one lost the graphics device "
                 "or hung its driver, ICO_LOSS_ROW %lu, nothing written to the settings",
                 lost, lost == 1ul ? "" : "s", lost);
        return buf;
    }
    if (s_aheadPrev[0] != '\0') {
        snprintf(buf, size, "%s", s_aheadPrev);
        return buf;
    }
    return NULL;
}

/* the ahead order's start line where the GPU's end first is wanted: how it
   runs once the verdict is on, or why it is held off for this start (the
   order off from here: RD_AHEAD_OFF_TEST, _PREV) */
static void aheadStartLine(const char *off)
{
    if (off != NULL) {
        rd__log("submit thread: with the verdict on, the next picture is not submitted ahead "
                "this start (%s): one picture on the GPU at a time, each one's GPU work waited "
                "for before its present",
                off);
        return;
    }
    rd__log("submit thread: with the verdict on, the next picture is submitted ahead (its lists "
            "submitted as soon as it is handed over, beside the picture before's wait for its "
            "GPU work, which a thread of its own makes; the GPU holds up to two pictures); back "
            "to one at a time for the run after %u of the last %u present calls made with a "
            "later picture submitted waited for that picture's GPU work (a call of %.1f ms or "
            "more begun with that work running, found ended by its return or within %.1f ms "
            "of it, and lasting at least %.0f %% of that work's GPU time; a slow call while that "
            "work runs on is not counted, a failed read or wait of it is), a failed wait or "
            "submit, or a lost device; a start after one that lost the device, hung its driver "
            "or was ended by the watchdog keeps one at a time",
            (unsigned)RD_AHEAD_GUARD_LONG, (unsigned)RD_AHEAD_GUARD_WINDOW, RD_GPU_FIRST_CALL_MS,
            RD_GPU_FIRST_NEAR_MS, 100.0 * RD_AHEAD_GUARD_SHARE);
}

bool rd__submit_thread_start(void (*begin)(void *user), void *user)
{
    if (s_st.th != NULL) {
        return true;
    }
    const char *env = getenv("ICO_RD_SUBMIT_THREAD");
    const RhiLimits *l = g_rd.hasDevice ? rhi_limits() : NULL;
    const char *why = NULL;
    if (env != NULL && strcmp(env, "0") == 0) {
        why = "ICO_RD_SUBMIT_THREAD=0";
    } else if (l == NULL) {
        why = "no graphics device";
    } else if (l->singleThreadCommands) {
        why = "this graphics API takes every call on one thread";
    }
    if (why != NULL) {
        rd__log("submit thread: off (%s: the render thread submits and presents its pictures)",
                why);
        return false;
    }
    memset(&s_st, 0, sizeof(s_st));
    memset(s_slotJobs, 0, sizeof(s_slotJobs));
    rd__sq_init(&s_st.q);
    s_st.begin = begin;
    s_st.user = user;
    const char *notApart = apartWhy(l);
    s_st.apart = notApart == NULL;
    /* the GPU's end first: decided before the thread exists, read by the
       render thread's posts (rd__submit_defer) */
    const bool want = gpuFirstWanted();
    s_st.gpuFirst = want && s_st.apart;
    /* taken anew at every start (a test's 2: on from the start, the rule's
       own behaviour driven without its verdict) */
    s_st.verdict = s_gpuFirstForce == 2 ? RD_GPU_FIRST_ON : RD_GPU_FIRST_UNDECIDED;
    __atomic_store_n(&s_waitAlone, 0, __ATOMIC_RELEASE);
    /* the ahead order: held off for this start (decided before the thread
       exists, its line below) */
    /* one picture on the GPU at a time where the table (or a test) wants
       it and the backend can read the GPU's progress: with the fence sync
       every read is "not known" (rhi_submitted_finished -1), no hand-over
       could wait, and the present-alone gate's premise (no earlier GPU work
       before a present call) would not hold, so the order stays as it was.
       The backend's kind (RhiLimits.progressRead) tells the fence sync
       from a read that failed at the start (a lost device, the counter's
       read): the same order, its own line.  The hand-over's wait
       (rhi_wait_value_ns) is the timeline sync's with the frame slots
       apart alone (RhiLimits.slotOverlap; vk_cmd.c): with them one at a
       time (ICO_VK_SLOT_OVERLAP=0) it returns RHI_WAIT_NONE at once, so
       the rule is not in force there either.  The fence ring's wait
       (vkWaitForFences) is not used instead: its ring is the recording
       thread's state (rescanned and reset at every submit and frame slot
       wait, vk_sync.c), the slots are never apart without a timeline
       semaphore, so a wait there would hold the call guard and stop the
       next picture's acquire and recording behind it: not the order the
       rule is (the next picture walked, acquired and recorded meanwhile),
       and no log of a device without timeline semaphores shows the stall
       the rule answers */
    const bool oneWant = oneWanted();
    bool oneNoSync = false, oneReadFailed = false, oneNotApart = false;
    if (oneWant) {
        uint64_t probe = 0;
        oneNoSync = !l->progressRead;
        oneNotApart = !oneNoSync && !l->slotOverlap;
        oneReadFailed = !oneNoSync && !oneNotApart && rhi_submitted_finished(&probe) < 0;
    }
    s_st.one = oneWant && !oneNoSync && !oneNotApart && !oneReadFailed;
    char aheadWhy[512];
    int aheadCode = RD_AHEAD_OFF_NONE;
    const char *aheadOff =
        s_st.gpuFirst ? aheadHeldOff(aheadWhy, sizeof(aheadWhy), &aheadCode) : NULL;
    s_st.aheadOff = aheadOff == NULL ? RD_AHEAD_OFF_NONE : aheadCode;
    s_st.gpuPrev[0] = s_st.gpuPrev[1] = 0;
    __atomic_store_n(&s_presentAlone, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&s_aheadLastOff, s_st.aheadOff, __ATOMIC_RELEASE);
    __atomic_store_n(&s_aheadLive, 0, __ATOMIC_RELEASE);
    s_st.m = ico_mutex_create();
    s_st.c = ico_cond_create();
    s_st.th = s_st.m && s_st.c ? ico_thread_create(stMain, NULL) : NULL;
    if (s_st.th == NULL) {
        if (s_st.c) {
            ico_cond_destroy(s_st.c);
        }
        if (s_st.m) {
            ico_mutex_destroy(s_st.m);
        }
        memset(&s_st, 0, sizeof(s_st));
        rd__log("submit thread: off (the thread could not be made: the render thread submits "
                "and presents its pictures)");
        return false;
    }
    rd__log("submit thread: on (the pictures handed to the render thread are submitted and "
            "presented on a thread of their own, %s; [dev] submit_thread = false "
            "(ICO_RD_SUBMIT_THREAD=0) keeps them on the render thread)",
            rhi_backend_kind_name(rhi_backend()));
    gpuFirstLine(want, notApart);
    if (s_st.gpuFirst) {
        aheadStartLine(aheadOff);
    }
    if (oneNoSync || oneNotApart || oneReadFailed) {
        const bool vk = rhi_backend() == RHI_BACKEND_VULKAN;
        rd__log("submit thread: one picture on the GPU at a time: asked for by %s, not possible "
                "%s: %s, so no hand-over could wait for the picture before's GPU end; the "
                "pictures are handed over as before and the ahead order is not held off by it",
                oneWhere(), oneReadFailed || oneNotApart || !vk ? "this start" : "on this driver",
                oneNoSync && vk ? "no timeline semaphore (the fence sync: the backend can "
                                  "neither read the GPU's progress nor wait for one picture's "
                                  "end beside the recording thread)"
                : oneNoSync     ? "this graphics API cannot read the GPU's progress"
                : oneNotApart   ? "the frame slots one at a time (ICO_VK_SLOT_OVERLAP=0: the "
                                  "backend's wait for one picture's end is the timeline "
                                  "semaphore's with the slots apart)"
                                : "the GPU's progress could not be read at the start (the "
                                  "timeline semaphore's counter read failed, or the device is "
                                  "lost)");
    }
    if (s_st.one) {
        rd__log("submit thread: one picture on the GPU at a time: on (%s): each picture handed to "
                "the GPU only once the one before has ended its GPU work (one wait on its "
                "submission, woken by its end), the next picture walked, acquired and recorded "
                "meanwhile; a job alone in that wait or in a mailbox present call is not counted "
                "busy by Frame rate Original's gate",
                oneWhere());
    }
    if (s_st.apart) {
        static const RhiSlotGuard guard = {NULL, slotFree, slotPending, slotWorker};
        rhi_set_slot_guard(&guard);
        rd__log("submit thread: the frame slots apart (the render thread's next picture "
                "records while the one before is submitted and presented, and waits only for "
                "its own slot's picture two before; ICO_RD_SUBMIT_OVERLAP=0 keeps the "
                "submit thread's work and the render thread's graphics calls one at a time)");
    } else {
        rd__log("submit thread: the frame slots one at a time (%s: the render thread's next "
                "picture's first graphics call waits for the submit thread)",
                notApart);
    }
    return true;
}

void rd__submit_thread_stop(void)
{
    if (s_st.th == NULL) {
        return;
    }
    (void)rd_thread_submit_drain();
    ico_mutex_lock(s_st.m);
    s_st.quit = true;
    ico_cond_broadcast(s_st.c);
    ico_mutex_unlock(s_st.m);
    ico_thread_join(s_st.th);
    if (s_st.wth != NULL) {
        /* the ahead order's waiter: idle (the drain above waited for every
           job, each one's wait first) */
        ico_mutex_lock(s_st.m);
        s_st.wQuit = true;
        ico_cond_broadcast(s_st.wc);
        ico_mutex_unlock(s_st.m);
        ico_thread_join(s_st.wth);
    }
    if (s_st.wc != NULL) {
        ico_cond_destroy(s_st.wc);
    }
    __atomic_store_n(&s_aheadLive, 0, __ATOMIC_RELEASE);
    if (s_st.apart) {
        rhi_set_slot_guard(NULL); /* the thread idle: nothing asks it now */
    }
    rd__log("submit thread: ended (%llu pictures ended, submitted and presented there in all; "
            "%llu pictures of the render thread began while the one before was still being "
            "submitted, %llu waited for their own slot's picture two before, %.1f ms in all)",
            (unsigned long long)s_st.q.done, (unsigned long long)s_st.overlaps,
            (unsigned long long)s_st.slotWaits, s_st.slotWaitMs);
    ico_cond_destroy(s_st.c);
    ico_mutex_destroy(s_st.m);
    memset(&s_st, 0, sizeof(s_st));
}

bool rd_thread_submit_on(void)
{
    return s_st.th != NULL;
}

bool rd_thread_on_submit(void)
{
    return t_onS || t_onW;
}

bool rd_thread_submit_busy(void)
{
    if (s_st.th == NULL || t_onS) {
        return false;
    }
    return t_kept || __atomic_load_n(&s_st.busy, __ATOMIC_ACQUIRE) != 0;
}

bool rd_thread_submit_stale(void)
{
    if (s_st.th == NULL || t_onS) {
        return false;
    }
    if (s_st.apart && rd_thread_on_render()) {
        /* the counters this thread adds are the backend's late ones, added
           atomically (vk_cmd.c "Frame slots"): the render thread reads them
           live while it works */
        return false;
    }
    return __atomic_load_n(&s_st.busy, __ATOMIC_ACQUIRE) != 0;
}

bool rd_thread_submit_slots_apart(void)
{
    return s_st.th != NULL && s_st.apart;
}

bool rd_thread_submit_apart(void)
{
    return s_st.th != NULL && s_st.apart && !t_onS && !t_kept && rd_thread_on_render();
}

bool rd_thread_submit_unfinished(void)
{
    return __atomic_load_n(&s_st.busy, __ATOMIC_ACQUIRE) != 0;
}

bool rd_thread_submit_gpu_first(void)
{
    return s_st.th != NULL && s_st.gpuFirst;
}

bool rd_thread_submit_gpu_wait_alone(void)
{
    return __atomic_load_n(&s_waitAlone, __ATOMIC_ACQUIRE) != 0;
}

bool rd_thread_submit_present_alone(void)
{
    return __atomic_load_n(&s_presentAlone, __ATOMIC_ACQUIRE) != 0;
}

bool rd_thread_submit_ahead_now(void)
{
    return s_st.th != NULL && s_st.gpuFirst && __atomic_load_n(&s_aheadLive, __ATOMIC_ACQUIRE) != 0;
}

const char *rd_thread_submit_ahead_off_why(void)
{
    if (s_st.th == NULL || !s_st.gpuFirst) {
        return NULL;
    }
    return aheadWhyText(__atomic_load_n(&s_st.aheadOff, __ATOMIC_ACQUIRE));
}

void rd_thread_submit_ahead_prev(const char *why)
{
    snprintf(s_aheadPrev, sizeof(s_aheadPrev), "%s", why != NULL ? why : "");
}

void rd_thread_submit_ahead_mark_fn(void (*fn)(void))
{
    __atomic_store_n(&s_aheadMarkFn, fn, __ATOMIC_RELEASE);
}

void rd__submit_test_ahead(int force)
{
    s_aheadForce = force == 0 ? 0 : -1;
}

void rd__submit_test_ahead_fresh(void)
{
    __atomic_store_n(&s_aheadRunOff, RD_AHEAD_OFF_NONE, __ATOMIC_RELEASE);
}

void rd__submit_ahead_tally(RdAheadTally *out)
{
    out->waits = __atomic_load_n(&s_aheadWaits, __ATOMIC_ACQUIRE);
    out->presents = __atomic_load_n(&s_aheadPresents, __ATOMIC_ACQUIRE);
    out->submits = __atomic_load_n(&s_aheadSubmits, __ATOMIC_ACQUIRE);
    out->early = __atomic_load_n(&s_aheadEarly, __ATOMIC_ACQUIRE);
    out->offs = __atomic_load_n(&s_aheadOffs, __ATOMIC_ACQUIRE);
    out->guardWaited = __atomic_load_n(&s_guardWaited, __ATOMIC_ACQUIRE);
    out->guardSlow = __atomic_load_n(&s_guardSlow, __ATOMIC_ACQUIRE);
    out->guardDone = __atomic_load_n(&s_guardDone, __ATOMIC_ACQUIRE);
    out->guardBrief = __atomic_load_n(&s_guardBrief, __ATOMIC_ACQUIRE);
    out->guardFailed = __atomic_load_n(&s_guardFailed, __ATOMIC_ACQUIRE);
    out->off = __atomic_load_n(&s_aheadLastOff, __ATOMIC_ACQUIRE);
}

uint64_t rd_thread_submit_free_ns(void)
{
    return __atomic_load_n(&s_freeNs, __ATOMIC_RELAXED);
}

uint64_t rd_thread_submit_own_ns(void)
{
    return __atomic_load_n(&s_ownNs, __ATOMIC_RELAXED);
}

uint64_t rd_thread_submit_drain(void)
{
    if (s_st.th == NULL || t_onS) {
        return 0;
    }
    const bool onR = rd_thread_on_render();
    const double t0 = stNow();
    RdSubmitJob fin[RD_SUBMIT_DEPTH];
    uint32_t n = 0;
    bool waited = false;
    ico_mutex_lock(s_st.m);
    while (!rd__sq_idle(&s_st.q)) {
        waited = true;
        ico_cond_wait(s_st.c, s_st.m);
    }
    while (n < RD_SUBMIT_DEPTH && rd__sq_take_finished(&s_st.q, &fin[n])) {
        n++;
    }
    const double ms = stNow() - t0;
    if (waited) {
        rd__sq_note_wait(&s_st.q, ms, onR);
    }
    ico_mutex_unlock(s_st.m);
    for (uint32_t i = 0; i < n; i++) {
        apply(&fin[i]);
    }
    if (t_kept) {
        /* the list kept for the submit thread, needed now: here, after
           everything the thread had (the GPU's order kept) */
        t_kept = false;
        tail(&t_job);
        apply(&t_job);
        ico_mutex_lock(s_st.m);
        rd__sq_note_on_render(&s_st.q);
        ico_mutex_unlock(s_st.m);
    }
    return waited ? (uint64_t)(ms * 1e6) : 0;
}

/* the finished jobs' times into their records, here (the lock held only to
   take them) */
static void reap(void)
{
    RdSubmitJob fin[RD_SUBMIT_DEPTH];
    uint32_t n = 0;
    ico_mutex_lock(s_st.m);
    while (n < RD_SUBMIT_DEPTH && rd__sq_take_finished(&s_st.q, &fin[n])) {
        n++;
    }
    ico_mutex_unlock(s_st.m);
    for (uint32_t i = 0; i < n; i++) {
        apply(&fin[i]);
    }
}

uint64_t rd_thread_submit_wait_slot(uint32_t slot)
{
    if (s_st.th == NULL || t_onS) {
        return 0;
    }
    if (!rd_thread_submit_apart()) {
        return rd_thread_submit_drain();
    }
    slot %= RHI_FRAMES_IN_FLIGHT;
    const double t0 = stNow();
    bool waited = false;
    double ms = 0.0;
    uint64_t nWait = 0;
    ico_mutex_lock(s_st.m);
    if (!rd__sq_idle(&s_st.q) && rd__sq_slot_jobs(&s_st.q, slot) < s_st.q.count) {
        /* a job of the other slot (the picture before) runs or waits: this
           picture's graphics calls begin beside it */
        rd__sq_note_overlap(&s_st.q);
        s_st.overlaps++;
    }
    while (rd__sq_slot_jobs(&s_st.q, slot) != 0) {
        waited = true;
        ico_cond_wait(s_st.c, s_st.m);
    }
    if (waited) {
        ms = stNow() - t0;
        rd__sq_note_wait(&s_st.q, ms, true);
        nWait = ++s_st.slotWaits;
        s_st.slotWaitMs += ms;
    }
    ico_mutex_unlock(s_st.m);
    if (waited && (nWait <= 8u || nWait % 100u == 0u)) {
        rd__log("submit thread: the render thread's picture waited %.2f ms for frame slot %u's "
                "picture two before to be submitted and presented (%llu such waits so far)",
                ms, (unsigned)slot, (unsigned long long)nWait);
    }
    reap();
    return waited ? (uint64_t)(ms * 1e6) : 0;
}

void rd_thread_submit_reap(void)
{
    if (s_st.th == NULL || t_onS) {
        return;
    }
    reap();
}

uint64_t rd_thread_submit_take_present_ns(void)
{
    if (s_st.th == NULL) {
        return 0;
    }
    ico_mutex_lock(s_st.m);
    const uint64_t ns = rd__sq_take_present_ns(&s_st.q);
    ico_mutex_unlock(s_st.m);
    return ns;
}

uint64_t rd_thread_submit_take_job_ns(void)
{
    if (s_st.th == NULL) {
        return 0;
    }
    ico_mutex_lock(s_st.m);
    const uint64_t ns = s_st.jobMaxNs;
    s_st.jobMaxNs = 0;
    ico_mutex_unlock(s_st.m);
    return ns;
}

void rd_thread_submit_block_take(RdSubmitBlock *out)
{
    if (s_st.th == NULL) {
        memset(out, 0, sizeof(*out));
        return;
    }
    ico_mutex_lock(s_st.m);
    rd__sq_block_take(&s_st.q, out);
    ico_mutex_unlock(s_st.m);
}

bool rd__submit_defer(RhiCommandList cl, RhiCommandList cl2, bool present)
{
    if (s_st.th == NULL || t_onS || t_kept || cl.id == 0 || !rd_thread_on_render() ||
        !rd__thread_handed() || rd__capture_pending()) {
        return false;
    }
    memset(&t_job, 0, sizeof(t_job));
    t_job.cl = cl.id;
    t_job.cl2 = cl2.id;
    t_job.slot = (uint8_t)(rhi_frame_slot() % RHI_FRAMES_IN_FLIGHT);
    t_job.present = present && rd__present_will_show();
    /* the GPU's end first: a picture Frame rate Original handed over */
    t_job.gpuFirst = s_st.gpuFirst && rd__thread_original_job();
    t_job.replay = g_rdPerf.replay;
    t_job.desiredMs = g_rdPerf.desiredMs;
    t_job.presentNo = rd__present_no();
    rd__overlap_take(&t_job.ov); /* its record's note (rd_overlap.h) */
    t_kept = true;
    return true;
}

void rd__submit_post_pending(void)
{
    if (!t_kept) {
        return;
    }
    t_kept = false;
    ico_mutex_lock(s_st.m);
    uint64_t seq;
    while ((seq = rd__sq_post(&s_st.q, &t_job)) == 0 && !s_st.quit) {
        ico_cond_wait(s_st.c, s_st.m); /* full: RD_SUBMIT_DEPTH jobs before it */
    }
    if (seq != 0) {
        __atomic_add_fetch(&s_slotJobs[t_job.slot], 1u, __ATOMIC_RELAXED);
        __atomic_store_n(&s_st.busy, 1, __ATOMIC_RELEASE);
        /* a job behind the one in its GPU wait or its present call: that
           job is no longer the queue's last (rd_thread_submit_gpu_wait_alone,
           rd_thread_submit_present_alone; the gate then counts it busy) */
        __atomic_store_n(&s_waitAlone, 0, __ATOMIC_RELEASE);
        __atomic_store_n(&s_presentAlone, 0, __ATOMIC_RELEASE);
        ico_cond_broadcast(s_st.c);
        ico_mutex_unlock(s_st.m);
        return;
    }
    ico_mutex_unlock(s_st.m);
    tail(&t_job); /* the thread ends: here */
    apply(&t_job);
}

void rd_thread_submit_take_cores(CpuPlaceHist *out)
{
    cpu_place_take(&s_cores, out);
}
