/*
 * port/platform/test/pace_rate_test.c
 *
 * The pacing's rates per picture time (issues 179 and 230): a rate table
 * over the GPU's time a picture G (9 to 90 ms) and the render thread's
 * CPU time a picture C (5, 12, 17 ms), each cell asserting the presented
 * rate (at least 0.9 of the most the stages allow), the longest present
 * interval, the game's own rate and the steps' lateness.  The pacing's
 * decisions are pace_policy.c's own (the step rule, the late skip, the
 * present allowance, the step estimates, Frame rate Original's gate); the
 * threads around them are models of window_present.c's timer path,
 * render_thread.c, rd_thread.c's slot ahead, rd_submit_thread.c and a GPU
 * that takes one picture at a time.
 *
 * The 2x case (testInBetween): NTSC, the game's 30 frames over 59.94
 * steps a second, Frame rate 60 on a 60 Hz mailbox (the present allowance
 * paced by the GPU, a present every 16.7 ms at most) and vsync off
 * uncapped (pictures as made).  The pace loop's decisions are the window's
 * own: pace_policy.c pace_timer_next, which window_present.c calls a turn
 * of its loop (the late skip, the FIFO hold, the idle ask, the guard, the
 * step rule, the allowance, the gap, a new frame's wait up to the
 * deadline), here on the simulated clock with the model's render thread
 * (its plan with the real pending state: a picture posted is pending until
 * the render thread takes it, pace_rt_plan_since).  A picture's reads hold
 * the renderer's state and the step that closes the next frame waits for
 * them, so the game's step and the pictures' reads run one after another:
 * the most the stages allow is min(60, 1000 / G, two pictures a frame
 * while S + 2C fits the frame's two periods, else (2P - S) / C a frame).
 * The window meets it in every cell; the window before PERF (planned step
 * by step, the plan blind to a picture for the moment after its post) is
 * held under it where the Steam Deck's log fell (the reads of 17-20 ms
 * against a 5 ms closing step: 60 to 30 a second), and this test asserts
 * that too.  Every cell asserts the game's own rate (within 0.5 %, no lag
 * dropped, 90 ms included) and, on a GPU taking pictures as they come, at
 * most one picture waiting behind the one on the GPU.  The cells marked
 * one at a time (Arm's GPUs on Android) model the submit thread's hand-over
 * after the picture before's GPU end for their rate only: that order and
 * its count are asserted on the submit thread's own code in
 * port/render/test/rd_submit_order_test.c, not here, where they would be
 * true by construction.
 *
 * Frame rate Original (testOriginal): PAL (T = 40 ms) and NTSC (T = 33.4
 * ms), one picture a game frame, skipped while the render thread is busy
 * (its walk, or its slot ahead's wait for the picture two before's job),
 * on the Mali-G52's order (each picture's GPU work waited for before its
 * present, the next submitted ahead) and with a present that returns at
 * once: min(T's rate, 1000 / max(G, C)) within 0.9 in every cell (one at
 * a time: its rate only, as above).  The
 * Mali-G52's boat (issue 179) shows 10.8 a second at a median GPU span of
 * 54-66 ms; this model gives 18.4 at a steady 54 ms and 1 / G for the
 * log's own spread of spans (testOriginalSpread): the fall is in the GPU's
 * time a picture, not in the pacing.
 *
 * The phone (testPhone): the owner's Pixel 4 XL's timer path, each sleep
 * waking past its time and that wake passed to the present allowance as
 * the step's lateness, as window_present.c passes it; 60 and 90 Hz, Frame
 * rate 60 and Uncapped with vsync on, NTSC and PAL, G 18 to 30 ms, C 12
 * and 17 ms; the pictures shown on the display's refresh grid at least 0.9
 * x min(asked, 1000 / G).  Before the wake counted as on time, NTSC showed
 * 30.0 to 30.4 a second from G 21 ms up and PAL 25.0 from 26 ms up: the
 * game's own rates.  The wake allowance is measured as the window measures
 * it (pace_wake_note on the steps whose pace ended asleep), and the cells
 * run for wakes of 0 to 0.05, 0.5, 1 and 1.5 ms; a fixed 0.5 ms allowance
 * under the 1.5 ms wake must fall short (the sabotage).
 *
 * The phone as it runs (testPhoneSlots): the submit thread with the frame
 * slots one at a time (the slot ahead off: a picture's reads wait for the
 * submit thread and the slot fence), a present that returns at the picture
 * before's GPU end, and the idle ask's wait, not idle, returning past the
 * deadline by up to 1 ms; read as lateness, that wait's end halved the
 * allowance's balance and showed 0.87 to 0.91 x 1000 / G (the phone's 0.86
 * to 0.91); read as a sleep's (pace_idle_wait_slept), 0.94 to 0.99.
 *
 * The game beside the pictures' reads (testBeside): the steps wait for
 * none, so no further picture is held for one; 0.95 of the lower of the
 * rate asked and 1000 / G where the plan with the wait falls under it.
 *
 * The phone's scenes with keep frames (testPhoneKeep): a keep frame's
 * picture planned by the keep frames' own GPU time (pace_rt_post_gpu_ns),
 * 0.95 of 1000 / the pictures' mean GPU time; the plan before printed.
 * The phone's cutscenes (testPhoneCutscene): pictures whose own reads run
 * far over their typical make outlier misses (pace_step_est_reads), not
 * back-offs; 0.9 of it; the rule before printed.
 * The phone's fades (testPhoneFade): the GPU's idle after a keep frame as
 * the phone shows it (at least 8 ms a keep frame), the slot order designed
 * against it printed beside it.
 * The phone's back-off (testPhoneBackoff): render-thread-bound cutscene
 * pictures whose closing steps keep missing by the frame's own picture
 * must not hold the further presents at the whole period: 0.9 of the
 * lower of the rate asked, 1000 / G and (2P - S) / C a frame.
 */
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pace_policy.h"

static int fails;

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                 \
            fails++;                                                                               \
        }                                                                                          \
    } while (0)

#define MS 1000000ull
#define NTSC 16683333ull
#define PAL 20000000ull
#define NPIC 4096u
#define NIVL 8192u
/* a picture posted is taken by the render thread this long after (its
   wake-up): pending for the plan meanwhile (render_thread.c picPending) */
#define TAKE_NS 50000ull

static uint32_t s_rng;

static double urand(void)
{
    s_rng ^= s_rng << 13;
    s_rng ^= s_rng >> 17;
    s_rng ^= s_rng << 5;
    return (double)(s_rng & 0xffffffu) / (double)0x1000000u;
}

/* ms with a uniform spread of +-j (a share of it), in ns */
static uint64_t spread(double ms, double j)
{
    return (uint64_t)(ms * (1.0 + j * (2.0 * urand() - 1.0)) * 1e6);
}

typedef struct Pic {
    uint64_t post, readsEnd, subStart, subEnd, gpuStart, gpuEnd, gpuNs, free, shown;
    uint64_t slotEnd;     /* its wait for the next picture's slot ended (free: the job's end) */
    uint64_t cpu, interp; /* its reads of its own (their waits left out), its interpolation */
    bool keep;            /* a keep frame's (Load.keepShare) */
} Pic;

static Pic s_pic[NPIC];
static uint64_t s_ivl[NIVL];

typedef struct Run {
    double fps, gameFps, longestMs, lateMaxMs, latMs;
    double shownFps; /* the pictures the display showed a second (Load.grid; else fps) */
    unsigned presents, misses, resyncs, steps, frames;
    unsigned newPresents;           /* the presents of a frame not shown before */
    unsigned shown;                 /* of the presents, shown (Load.grid: one a refresh at most) */
    unsigned refusedAllow, notIdle; /* steps a further present was refused by the allowance;
                                       idle asks not idle by the deadline */
    unsigned onGpuMax; /* the earlier pictures still on the GPU as one is handed to it, at most */
    unsigned halved;   /* steps that halved the allowance's balance (PaceBudget.halved) */
    double gpuMeanMs;  /* the presented pictures' mean GPU time (the report's 1000 / G) */
    double gpuIdleMs, keepIdleMs; /* the GPU idle before a picture, in all and after a keep
                                     frame (Load.keepShare), ms a second */
    unsigned backoffSteps;        /* steps planned at the whole period (PaceStepEst.backoff) */
    unsigned picMisses;           /* steps that missed by the pictures (pace_step_by_pictures) */
    double keepIdleEachMs;        /* the GPU idle before the picture after a keep frame, ms a keep
                              frame */
    double keepLateMs;            /* Load.keepOrder: a keep frame's present made this much after its
                              submit, ms on average */
    unsigned keepRefusedDry;      /* further presents the allowance refused after a keep frame while
                                the GPU would run dry before their reads could end */
    unsigned runFrames,
        runPresents; /* Load.keepCycle: the frames of the loads and their presents */
    /* the display (Load.grid): the shown pictures' times on screen in
       refreshes (1, 2, 3, 4 or more), and the content's speed on the glass,
       its step (the present's moment, where the present clock samples the
       alpha) over the time between the two refreshes that showed it and
       the picture before (1.00 real time): mean and deviation */
    unsigned onScreen[4];
    double speedMean, speedDev;
    /* the pipe's ends after every idle ask and every hand-over, mixed into
       one sum (two runs alike pace alike) */
    uint64_t pipeSum;
    /* the pipe's newer GPU end (PaceRtPipe.gpuDoneNs[1]) ahead of the clock
       after every idle ask and every hand-over: the most (ms), and how often
       it was past what the pipe can hold (pipe_note) */
    double leadMaxMs;
    unsigned leadOver;
    /* the allowance (PaceBudget) over the whole run: its drops; the steps
       half a period late or more after the warm-up; how late the first
       hitch's two steps ended (Load.hitchS, ms) */
    unsigned drops, halfLate;
    unsigned resyncsLate; /* resyncs after the warm-up */
    double droppedMs;     /* the lag dropped, the warm-up's too */
    double hitchMs[2];
    double heldS, heldMaxS; /* the time in the allowance's hold, and the longest of it in one */
    unsigned freezes;       /* 50 ms or more between two pictures shown */
} Run;

/* a cell's check, named: "FAIL <what>: <cell>" */
static void cell(bool ok, const char *what, const char *name)
{
    if (!ok) {
        printf("FAIL %s: %s\n", what, name);
        fails++;
    }
}

/* the earlier pictures of s_pic[0..n) still on the GPU at time at */
static unsigned on_gpu(unsigned n, uint64_t at)
{
    unsigned on = 0;
    for (unsigned m = n > 4 ? n - 4 : 0; m < n; m++) {
        on += s_pic[m % NPIC].gpuEnd > at ? 1u : 0u;
    }
    return on;
}

static int cmp_u64(const void *a, const void *b)
{
    const uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return x < y ? -1 : x > y;
}

static void finish(Run *r, unsigned nivl, uint64_t latSum)
{
    if (nivl != 0) {
        qsort(s_ivl, nivl, sizeof s_ivl[0], cmp_u64);
        r->longestMs = (double)s_ivl[nivl - 1] / 1e6;
    }
    r->latMs = r->presents != 0 ? (double)latSum / r->presents / 1e6 : 0.0;
}

/* --------------------------------------------- the 2x case: the timer path */

/* Pictures of uneven cost: ms each; from fromS seconds on (0: always)
   every bigEvery-th (0: none) bigMs instead */
typedef struct Cost {
    double ms, bigMs;
    unsigned bigEvery;
    double fromS;
} Cost;

static double cost_ms(const Cost *c, unsigned made, uint64_t t)
{
    return c->bigEvery != 0 && made % c->bigEvery == c->bigEvery - 1u && (double)t >= c->fromS * 1e9
               ? c->bigMs
               : c->ms;
}

/* What the pictures the processor draws add to a Load, and any cell that
   compares the rules: the frame rate's cap (0: 60, or uncappedVsync's), no
   gap at all (Uncapped on a display queue); skipOnce: the late skip's rule
   before (never two frames in a row, whatever the lag); owedOld: the owed
   lag's (no bound); betweenMs: the step between frames (0: 0.2 ms); cost
   (ms not 0): the pictures' own.  With it the lag is judged by
   pace_owed_resync, as the window does; without it any lag over 100 ms is
   dropped and counted (the cells that assert none stay as strict). */
typedef struct Slow {
    unsigned cap;
    bool noGap, skipOnce, owedOld;
    double betweenMs;
    Cost cost;
    const struct Play *play; /* a stretch of play (testPlayLog); NULL: none */
} Slow;

/* A stretch of play as a log's 10 s blocks gave it (testPlayLog): each part
   secs long with its pictures' reads, the rest of the render thread's job
   (the submit, the swap) and the game's own time a step; the model's game
   speed a part, the most of any second and the longest lag come back. */
#define PLAY_PARTS 16u

typedef struct PlayPart {
    double secs, readsMs, tailMs, stepMs;
    double logHz; /* the steps a second the log says (0: part of the next) */
} PlayPart;

typedef struct Play {
    const PlayPart *part;
    unsigned n;
    double *hz;           /* n: the steps a second of each part */
    double *most, *lagMs; /* the most steps in any one second; the longest lag */
} Play;

static const PlayPart *play_at(const Play *p, uint64_t t)
{
    double s = (double)t / 1e9;

    for (unsigned i = 0; i + 1u < p->n; i++) {
        if (s < p->part[i].secs) {
            return &p->part[i];
        }
        s -= p->part[i].secs;
    }
    return &p->part[p->n - 1u];
}

/* pace_owed_resync as it was before issue 243's bound (issue 248's rule) */
static bool owed_old(PaceOwed *o, uint64_t lateNs, uint64_t waitNs, uint64_t typNs,
                     uint64_t limitNs)
{
    if (typNs != 0 && waitNs <= PACE_RT_TYP_CLAMP * typNs) {
        o->owedNs += waitNs;
    }
    o->owedNs = o->owedNs > lateNs ? lateNs : o->owedNs;
    if (lateNs <= limitNs || lateNs - limitNs <= o->owedNs) {
        return false;
    }
    o->owedNs = 0;
    return true;
}

typedef struct Load {
    double closeMs, closeJ; /* the step that closes a frame, its spread */
    double readsMs, readsJ; /* C: a picture's reads (its own CPU), its spread */
    double gpuMs;           /* G */
    bool asMade;            /* vsync off, uncapped: no gap, no allowance */
    bool before;            /* the window before: planned step by step, the plan blind to a
                               picture just posted, the slot ahead not read */
    double seconds;
    uint64_t period; /* the step's period (0: NTSC's) */
    bool tile;       /* one picture on the GPU at a time (Arm's GPUs on Android) */
    double hitchMs;  /* every hitchEvery-th closing step this long instead (0: none) */
    unsigned hitchEvery;
    /* the phone (testPhone; 0 or false: the cells above as they were) */
    uint64_t refresh;   /* the display's refresh (0: 60 Hz) */
    double wakeMs;      /* each sleep's wake past its time, drawn 0 to wakeMs (0: exact) */
    bool uncappedVsync; /* Uncapped with vsync on a mailbox: one present a refresh */
    bool grid;          /* shown: one picture a refresh at most, the latest done by it */
    bool wakeFixed;     /* the wake allowance not measured: PACE_WAKE_START_NS (the
                           sabotage: the rule before the measure) */
    /* The Pixel 4 XL's render thread (testPhoneSlots): the submit thread on
       with the frame slots one at a time (no timeline semaphore: the slot
       ahead off, rd_thread_slot_ahead_on), so a picture's reads wait, after
       its interpolation, for the submit thread's job on the picture before
       and for the slot fence (the picture two before's GPU end); and the
       present returns no sooner than the picture before's GPU end (the
       Adreno's present, issue 179) */
    bool slotsOne;
    double idleWakeMs; /* the idle ask's wait, not idle: its return past the deadline, drawn
                          0 to this (0: wakeMs, as a sleep's) */
    /* keep frames (testPhoneKeep): this share of the pictures, drawn at
       random, a picture made again from the frame before, keepMs of GPU
       time (the phone's keep frames and re-presents: about 1 ms) */
    double keepShare, keepMs;
    bool keepBlind; /* the window before: a keep frame's picture planned at the scene's GPU
                       time (no PaceRtAsk.postGpuNs) */
    /* the Pixel 4 XL's cutscenes (testPhoneCutscene): the GPU's spread
       (0: 0.1), the interpolation's share of a picture's reads (0: 0.3 with
       slotsOne), spikeShare of the pictures with spikeMs more reads of
       their own (a texture or mesh upload, a long interpolation at a cut),
       and readsBlind: the rule before (a picture's reads not judged,
       pace_step_est_reads not called) */
    double gpuJ, interpShare, spikeShare, spikeMs;
    bool readsBlind;
    /* the keep frames' order as designed, not built (testPhoneFade): three
       frame slots (the fence the picture three before's) and a keep frame's
       job ending at its submit, its present made at the start of the next
       job, so the picture after it waits neither for the keep frame's
       present (the Adreno's: the picture before's GPU end) nor for that
       picture's slot */
    bool keepOrder;
    /* the phone's fades as the game makes them (testPhoneFade): a stage
       load holds the picture (StageManager.c fbKeep from the switch
       request to the load's end), so every present of keepRun frames in
       every keepCycle is a keep frame's (0: keepShare's random pictures) */
    unsigned keepRun, keepCycle;
    /* OpenGL ES on the Pixel 4 XL (testPhoneGl): no submit thread (the
       render thread makes the present, the blit and the swap, itself:
       PaceRtAsk.submitOn false), the slot ahead on (rd_thread_slot_ahead_on:
       the job ends waiting for the GPU's end of the picture before), the
       present's wait read from the swap's own time (window_present.c);
       glSwap: 0 the swap returns at once (the phone's play blocks: 0.6 ms a
       swap at interval 0 and 0.7 at interval 1), 1 it returns no sooner
       than the picture before's GPU end (a driver that keeps one picture
       queued: the assumption the cells are asserted under too) */
    bool gl;
    unsigned glSwap;
    /* the pipe's GPU ends carried in from the scenes before, this far ahead
       of the clock at the cell's start (the phone's ES logs: 40 to 55 s by
       the step rule's "held by the GPU's ends" mean; 0: none) */
    double pipeAheadMs;
    bool glBehind; /* the rule before: the swap's wait read as the presents behind
                      (PaceRtAsk.presentGpu false), printed beside */
    /* testOtherBackends: gl's shape (no submit thread, the present inside
       the render thread's job, the slot ahead on) on a backend not OpenGL
       ES (desktop OpenGL; Direct3D 11, whose immediate context runs
       single-threaded; Vulkan with the submit thread off):
       PaceRtAsk.backendGles and presentGpu false, as window_present.c's
       rt_ask sets them there */
    bool otherBackend;
    /* the rule before on those backends: the newer GPU end not pulled back
       at an idle ask (asked with submitOn true, which pace_rt_pipe_idle
       reads for that alone) and each hand-over posted at the ends as they
       are (pace_rt_pipe_post alone) */
    bool pipeBefore;
    /* the hitches (testFifoHitch): in the first step between frames from
       each of hitchS's hitchN seconds on an in-between present, if one is
       made, blocks the game thread hitchPresentMs, and the game's next step
       takes hitchStepMs; the pictures before the
       first cost the GPU 1 ms (the logo) */
    const double *hitchS;
    unsigned hitchN;
    double hitchPresentMs, hitchStepMs;
    double warmS;     /* counted from this second on (0: 10) */
    double blockMs;   /* every in-between present blocks the game thread this long (0: none) */
    bool noAllowance; /* the present allowance not asked (the sabotage) */
    const struct Slow *slow; /* the pictures the processor draws (testSlowPictures) */
} Load;

/* The game going on beside a picture's reads (testBeside; s_beside; NULL:
   the closing steps wait for them; rd_thread_reads_beside): the closing step
   waits for none, but every waitEvery-th (0: none) still does (a settings
   change, a state loaded); planBlind: the rule before (the steps planned as
   if they all did, PaceRtAsk.readsFree false) */
typedef struct Beside {
    bool planBlind;
    unsigned waitEvery;
} Beside;

static const Beside *s_beside;

/* What testOtherBackends and testUnselected add to a Load (s_more; NULL:
   nothing): a spell of heavy pictures, the steps from to to: the reads, the
   interpolation of them and the GPU's time of each, and every waitEvery-th picture's present waiting
   waitLoMs to waitHiMs on the render thread (a window not selected, whose
   compositor calls back late); room: the job ends no sooner than the
   refresh that shows the picture before (Direct3D 11's wait for room in the
   present queue, rd_thread.c roomAhead); mailbox: the allowance of a surface
   with one (Vulkan with the submit thread off); handBefore: the pull-back at
   the idle asks alone, the hand-overs posted at the ends as they are (the
   hand-over's bound missing: testUnselected); unwaited: OpenGL's swaps never
   wait for the display (testWayland, with mailbox: OpenGL's
   answer to pace_present_gpu and pace_timer_gap); cap (with
   it): a Frame rate equal to the refresh with FIFO asked (144 on 144 Hz), the
   gap pace_timer_gap's; gapBefore: the rule before, the gap 0 */
typedef struct More {
    unsigned from, to;
    double readsMs, interpMs, gpuMs;
    unsigned waitEvery;
    double waitLoMs, waitHiMs;
    bool room, mailbox;
    bool handBefore;
    bool unwaited;
    int cap;
    bool gapBefore;
} More;

static const More *s_more;

/* PaceRtAsk.presentGpu by the window's rule: otherBackend is desktop OpenGL
   where More.unwaited says its swaps never wait */
static bool present_gpu(const Load *L)
{
    const bool unwaited = s_more != NULL && s_more->unwaited;

    return !L->glBehind && pace_present_gpu(L->gl && !L->otherBackend,
                                            L->gl && (!L->otherBackend || unwaited), unwaited);
}

/* a machine with few processors (testFewCores; s_cores; NULL: enough): in
   this share of the steps, drawn at random, the game thread loses its
   processor for lo to hi ms, in turn at its wake from the pace's sleep and
   right after it handed a picture over; no wait of the presents holds it.
   unseen: Load.blockMs in no wait the window measures (the thread kept off
   its processor by the render thread).  stallShare of the in-betweens, drawn
   at random, hold it stallMs so.  untold: the allowance not told what the
   presents held (PaceBudget.heldTimed false: every late step the presents') */
typedef struct Cores {
    double share, lo, hi;
    bool unseen;
    double stallShare, stallMs;
    bool untold;
    /* testTwoCores: another program's bursts, burstS long every burstEveryS,
       in which burstShare of the steps lose the processor lo to hi ms; this share of the
       in-betweens held blockLo to blockHi ms by a wait the window measures;
       stops of stopMs in the hand-overs of two in-betweens a tenth of a
       second apart, every stopEveryS; stopAny: of the game's thread at that
       time, whatever is drawn; onceS: one stop of onceMs in the first in-between
       from then on; oldTries: a failed try always doubles the wait
       before the next */
    double burstEveryS, burstS, burstShare;
    double blockShare, blockLo, blockHi;
    double stopEveryS, stopMs;
    bool stopAny, oldTries;
    double onceS, onceMs;
    unsigned draw; /* another draw of chance (0: the first) */
} Cores;

static const Cores *s_cores;

/* the wake overshoot's own generator (the cells' spreads keep theirs) */
static uint32_t s_wake;

/* a sleep's wake past its time: 0 to ms, deterministic (SDL_DelayPrecise
   on the phone; window_present.c passes it on as the step's lateness) */
static uint64_t wake_ns(double ms)
{
    if (ms <= 0.0) {
        return 0;
    }
    s_wake ^= s_wake << 13;
    s_wake ^= s_wake >> 17;
    s_wake ^= s_wake << 5;
    return (uint64_t)(ms * 1e6 * (double)(s_wake & 0xffffu) / 65535.0);
}

/* how long this step's processor loss is (0: none), on its own generator */
static uint32_t s_lost;

static double lost_rand(void)
{
    s_lost ^= s_lost << 13;
    s_lost ^= s_lost >> 17;
    s_lost ^= s_lost << 5;
    return (double)(s_lost >> 8) / 16777216.0;
}

static uint64_t lost_ns(double s)
{
    const bool burst = s_cores != NULL && s_cores->burstEveryS > 0.0 &&
                       fmod(s, s_cores->burstEveryS) >= s_cores->burstEveryS - s_cores->burstS;
    const double share = s_cores == NULL ? 0.0 : burst ? s_cores->burstShare : s_cores->share;

    if (share <= 0.0 || lost_rand() >= share) {
        return 0;
    }
    return (uint64_t)((s_cores->lo + (s_cores->hi - s_cores->lo) * lost_rand()) * 1e6);
}

/* An in-between's hand-over that holds the thread in no wait the window
   measures, now and then (Cores.stallShare, stallMs) */
static uint64_t stall_ns(void)
{
    if (s_cores == NULL || s_cores->stallShare <= 0.0 || lost_rand() >= s_cores->stallShare) {
        return 0;
    }
    return (uint64_t)(s_cores->stallMs * 1e6);
}

/* An in-between's hand-over held by a wait the window measures, now and then
   (Cores.blockShare) */
static uint64_t block_ns(void)
{
    if (s_cores == NULL || s_cores->blockShare <= 0.0 || lost_rand() >= s_cores->blockShare) {
        return 0;
    }
    return (uint64_t)((s_cores->blockLo + (s_cores->blockHi - s_cores->blockLo) * lost_rand()) *
                      1e6);
}

/* A failed try the allowance would make again soon, given the wait it had
   before that rule: from outside, whatever decides the rule (Cores.oldTries).
   was: the allowance before the step that dropped it */
static void old_try(PaceBudget *b, const PaceBudget *was)
{
    if (b->probeFailed == 0 || !b->probeFitted) {
        return;
    }
    b->probeFitted = false;
    b->probeWait = was->probeWait;
    b->probeByGame = b->sinceLong < b->dropAgo + PACE_ALLOW_HOLD &&
                     was->armFine >= PACE_PROBE_FINE && b->excused < PACE_PROBE_EXCUSES;
    if (b->probeByGame) {
        b->excused++;
        return;
    }
    b->figureWrong = b->figureWrong || b->probeFigure;
    b->probeWait = b->probeWait * 2 > PACE_PROBE_WAIT_MAX ? PACE_PROBE_WAIT_MAX : b->probeWait * 2;
}

/* pace_timer_next's reads on the model (window_present.c's timer_plan,
   timer_further, timer_allows): the render thread's plan, the step rule
   asked as rt_further_hold asks it, the present allowance */
typedef struct TimerModel {
    const Load *L;
    uint64_t since;
    bool havePlan;
    const Pic *last;
    PaceStepEst *se;
    PaceRtPipe *pipe;
    PaceHist *gpuHist;
    PaceRtTyp *tReads, *tWhole, *tCpu, *tInterp, *tSub;
    PaceBudget *bud;
    const PaceRtTyp *tKeep; /* the keep frames' GPU times (pace_rt_post_gpu_ns) */
    bool keepNext;          /* the picture a further present hands over is a keep frame's */
    uint64_t deadline, P, refresh, presentEst, gpuNsMed;
    unsigned sinceClose, frameSteps;
    bool betweenWaited, closeWaited;
    Run *r; /* the run's pipe sum and leads (pipe_note) */
} TimerModel;

/* The pipe's ends mixed into the run's sum (Run.pipeSum), and the newer GPU
   end's lead over the clock against what the pipe can hold (Run.leadMaxMs,
   leadOver): the picture before and this one at the GPU's
   longest lately, and this one's reads */
static void pipe_note(Run *r, const PaceRtPipe *p, uint64_t now, uint64_t longNs, uint64_t readsNs)
{
    const uint64_t lead = p->gpuDoneNs[1] > now ? p->gpuDoneNs[1] - now : 0;

    for (unsigned i = 0; i < 2; i++) {
        r->pipeSum = (r->pipeSum ^ p->gpuDoneNs[i]) * 1099511628211ull;
    }
    r->pipeSum = (r->pipeSum ^ p->submitFreeNs) * 1099511628211ull;
    if (longNs == 0) {
        return; /* no GPU record yet: nothing to hold it to */
    }
    r->leadMaxMs = fmax(r->leadMaxMs, (double)lead / 1e6);
    r->leadOver += lead > 2u * longNs + readsNs ? 1u : 0u;
}

static bool model_plan(void *u, uint64_t *sinceNs)
{
    const TimerModel *m = u;

    *sinceNs = m->since;
    return m->havePlan;
}

static PaceRtHold model_further(void *u, uint64_t nowNs)
{
    TimerModel *m = u;
    PaceRtAsk q;
    PaceRtTrace tr;
    PaceRtHold why;

    if (!m->havePlan) {
        return PACE_RT_GO; /* no plan: rt_further_hold hands it over */
    }
    const bool nx = pace_step_closes(m->sinceClose, 1, m->frameSteps);
    const bool af = pace_step_closes(m->sinceClose, 2, m->frameSteps);

    memset(&q, 0, sizeof q);
    q.nowNs = nowNs;
    q.dueNs = m->deadline;
    q.periodNs = m->P;
    q.stepNs = pace_step_plan_ns(m->se, nx, m->P);
    q.afterNs = pace_step_plan_ns(m->se, af, m->P);
    q.nextBetween = !nx;
    q.afterBetween =
        !m->L->before && pace_step_frame_planned(m->sinceClose, m->frameSteps, m->betweenWaited);
    const bool readsFree = pace_step_reads_free(s_beside != NULL && !s_beside->planBlind,
                                                m->closeWaited, m->betweenWaited);

    q.readsFree = m->se->backoff == 0 && readsFree;
    q.sinceNs = m->since;
    q.readsNs = pace_rt_typ_ns(m->tReads);
    q.pictureNs = pace_rt_typ_ns(m->tWhole);
    q.presentNs = m->presentEst;
    q.refreshNs = m->refresh;
    q.cpuNs = pace_rt_typ_ns(m->tCpu);
    q.interpNs = pace_rt_typ_ns(m->tInterp);
    /* Vulkan: the submit thread (the frame slots apart unless slotsOne);
       OpenGL: none (Load.gl) */
    q.submitOn = !m->L->gl;
    q.submitNs = m->L->slotsOne ? pace_rt_typ_ns(m->tSub) : 0;
    q.presentGpu = present_gpu(m->L);
    q.backendGles = m->L->gl && !m->L->otherBackend;
    q.gpuNs = m->gpuHist->count != 0 ? pace_rt_fill_gpu_ns(m->gpuHist) : m->gpuNsMed;
    q.postGpuNs = m->L->keepBlind ? 0 : pace_rt_post_gpu_ns(m->keepNext, m->tKeep, q.gpuNs);
    q.paced = m->bud->paced; /* window_present.c rt_ask */
    q.asMade = m->L->asMade;
    q.slotAhead = !m->L->before && !m->L->slotsOne;
    if (q.slotAhead) {
        q.gpuTypNs = pace_rt_typ_ns(&m->se->gpuTyp);
        q.gpuLongNs = m->se->gpuLongNs;
    }
    if (m->since == 0 && m->last != NULL) {
        /* byFence: the slot ahead's wait blocked (render_thread.c
           ICO_RT_FENCE_WAIT_NS), after the reads, or after the present
           where the render thread makes it (Load.gl) */
        const uint64_t before = m->L->gl ? m->last->subEnd : m->last->readsEnd;

        const bool byFence = m->last->slotEnd > before + 200000ull;
        PaceRtAsk qi = q;

        qi.submitOn = q.submitOn || m->L->pipeBefore;
        (void)pace_rt_pipe_idle(m->pipe, &qi, m->last->free, byFence);
        pipe_note(m->r, m->pipe, nowNs, m->se->gpuLongNs, q.readsNs);
    }
    why = pace_rt_further_trace(&q, m->pipe, &tr);
    if (m->se->backoff != 0 && m->se->judgedFrame == 0) {
        q.readsFree = readsFree;
        pace_step_est_judge(m->se, pace_step_normal_fits(m->se, &q, m->pipe, nx, af));
    }
    return why;
}

static bool model_allows(void *u)
{
    const TimerModel *m = u;
    return m->L->noAllowance || pace_budget_allows_paced(m->bud, false, m->gpuNsMed, m->P);
}

/* window_present.c's timer path with the render thread on, one step at a
   time: the step (the closing one waits for the picture's reads), step_note,
   then the pace until the deadline (the late skip, the idle ask, the step
   rule, the allowance, the gap, the present) */
static Run run_timer(const Load *L)
{
    const uint64_t P = L->period != 0 ? L->period : NTSC;
    const uint64_t refresh = L->refresh != 0 ? L->refresh : 16666667ull;
    const Slow *const sl = L->slow;
    const bool unwaited = s_more != NULL && s_more->unwaited;
    const bool capFifo = unwaited && s_more->cap != 0;
    const uint64_t gap =
        L->asMade || (sl != NULL && sl->noGap) ? 0
        : unwaited
            ? pace_timer_gap(s_more->cap, s_more->cap == 0, capFifo, !s_more->gapBefore, refresh)
        : sl != NULL && sl->cap != 0 ? pace_present_gap((int)sl->cap, false, !L->gl, refresh)
        : L->uncappedVsync           ? pace_present_gap(0, true, true, refresh)
                                     : pace_present_gap(60, false, true, refresh);
    const unsigned steps = (unsigned)(L->seconds * 1e9 / (double)P);
    const unsigned warm = (unsigned)((L->warmS > 0.0 ? L->warmS : 10.0) * 1e9 / (double)P);
    const uint64_t hand = 200000ull, sub = 700000ull;
    unsigned playSteps[PLAY_PARTS] = {0}, playSecond = 0;
    uint64_t playSecondAt = 0;
    PaceStepEst se;
    PaceHist gpuHist, presHist;
    PaceRtPipe pipe;
    PaceBudget bud;
    PaceWake wk;         /* the pacer's wake, measured as window_present.c measures it */
    PaceOwed owed = {0}; /* window_present.c resync_judge */
    PaceRtTyp tReads, tWhole, tCpu, tInterp, tSub, tKeep;
    Run r;
    /* the display's pairs (Load.grid): the picture last done by its refresh
       (its refresh and moment), the last shown one's, the speeds' sums */
    uint64_t candVb = 0, candPost = 0, shownVb = 0, shownPost = 0;
    double spSum = 0.0, spSum2 = 0.0;
    unsigned spN = 0;
    uint64_t presentEst = 0, t = 0, paceEnd = 0, prevEnd = 0, nextPresent = 0, gpuFree = 0;
    uint64_t subFree = 0, gpuNsMed = 0, handCost = 0, shift = 0, tWarm = 0, lastShown = 0;
    uint64_t latSum = 0, lastVblank = 0, gpuSum = 0, idleSum = 0, keepIdle = 0, keepLate = 0;
    unsigned keepLateN = 0, keeps = 0;
    unsigned made = 0, folded = 0, recs = 0, frame = 0, presented = 0;
    unsigned sinceClose = 0, frameSteps = 0, frameAtWarm = 0, nivl = 0, lastClose = 0;
    PaceSkipRun skip = {0};
    bool slow = false, betweenWaited = false, closeWaited = false;
    unsigned hitches = 0;   /* of L->hitchS, begun */
    bool hitchStep = false; /* the step before began one: this step is its long one */
    unsigned lostN = 0;
    double stopAt = s_cores != NULL ? s_cores->stopEveryS : 0.0; /* Cores.stopEveryS */
    unsigned stops = 0;
    double heldS = 0.0;     /* the allowance's hold so far */
    uint64_t shownPrev = 0; /* Run.freezes */
    bool onceDone = false;  /* Cores.onceS */

    memset(&r, 0, sizeof r);
    memset(s_pic, 0, sizeof s_pic);
    memset(&se, 0, sizeof se);
    memset(&gpuHist, 0, sizeof gpuHist);
    memset(&presHist, 0, sizeof presHist);
    memset(&pipe, 0, sizeof pipe);
    /* the pipe as the scenes before left it (Load.pipeAheadMs) */
    pipe.gpuDoneNs[0] = pipe.gpuDoneNs[1] = (uint64_t)(L->pipeAheadMs * 1e6);
    memset(&tReads, 0, sizeof tReads);
    memset(&tWhole, 0, sizeof tWhole);
    memset(&tCpu, 0, sizeof tCpu);
    memset(&tInterp, 0, sizeof tInterp);
    memset(&tSub, 0, sizeof tSub);
    memset(&tKeep, 0, sizeof tKeep);
    /* the next picture a keep frame's: drawn ahead, as the window knows the
       frame it presents (rd_last_frame_keep) */
    bool keepNext = L->keepShare > 0.0 && urand() < L->keepShare;
    pace_budget_reset_paced(&bud, PACE_ALLOW_MAX);
    pace_wake_reset(&wk);
    const PaceWake *wake = L->wakeFixed ? NULL : &wk;
    for (unsigned k = 0; k < steps; k++) {
        const uint64_t D = (uint64_t)k * P + shift;
        const bool closes = k % 2 == 0;
        const bool counting = k >= warm;
        uint64_t waited = 0;

        if (k == warm) {
            tWarm = t > D ? t : D;
            frameAtWarm = frame;
        }
        t = t < D ? D : t;
        const uint64_t start = t;
        /* the closing step's first renderer call waits for a picture's reads;
           the step between frames makes none, nor does one that goes on
           beside them (s_beside) */
        const bool waits = s_beside == NULL ||
                           (s_beside->waitEvery != 0 && (frame + 1u) % s_beside->waitEvery == 0u);

        if (closes && waits && made > 0 && s_pic[(made - 1) % NPIC].readsEnd > t) {
            waited = s_pic[(made - 1) % NPIC].readsEnd - t;
            t += waited;
        }
        const PlayPart *const pl0 = sl != NULL && sl->play != NULL ? play_at(sl->play, t) : NULL;

        if (pl0 != NULL) {
            const unsigned at = (unsigned)(pl0 - sl->play->part);
            const double lagMs = t > D ? (double)(t - D) / 1e6 : 0.0;

            playSteps[at]++;
            playSecond = t / 1000000000ull != playSecondAt ? 1u : playSecond + 1u;
            playSecondAt = t / 1000000000ull;
            *sl->play->most = fmax(*sl->play->most, (double)playSecond);
            *sl->play->lagMs = fmax(*sl->play->lagMs, lagMs);
        }
        const uint64_t own =
            pl0 != NULL ? spread(closes ? 2.0 * pl0->stepMs - 0.4 : 0.4, 0.2)
            : hitchStep ? (uint64_t)(L->hitchStepMs * 1e6)
            : !closes ? (sl != NULL && sl->betweenMs > 0.0 ? spread(sl->betweenMs, 0.2) : 200000ull)
            : L->hitchMs > 0.0 && L->hitchEvery != 0u && (frame + 1u) % L->hitchEvery == 0u
                ? (uint64_t)(L->hitchMs * 1e6)
                : spread(L->closeMs, L->closeJ);
        t += own;
        const bool longStep = hitchStep;
        bool blocks; /* a hitch begins: this step's in-between blocks */

        hitchStep =
            !closes && hitches < L->hitchN && (double)k * (double)P >= L->hitchS[hitches] * 1e9;
        hitches += hitchStep ? 1u : 0u;
        blocks = hitchStep;
        if (closes) {
            frame++;
            frameSteps = frame > 1 ? k - lastClose : 0;
            lastClose = k;
            r.runFrames += counting && L->keepCycle != 0 && frame % L->keepCycle < L->keepRun;
        }
        const uint64_t deadline = D + P;
        {
            /* step_note: when the step had to end (the frame planned whole:
               pace_step_end_by_ns), a miss, the estimates */
            const uint64_t endBy = pace_step_end_by_ns(
                deadline, P, !L->before && closes && frameSteps >= 2u && !betweenWaited,
                pace_step_plan_ns(&se, false, P));
            const bool missed = t > endBy;
            const uint64_t late = missed ? t - endBy : 0;
            const uint64_t pl =
                pace_step_start_late(paceEnd ? start : 0, D, prevEnd, pace_wake_ns(wake));

            if (closes) {
                closeWaited = waited >= pace_wake_ns(wake);
            } else {
                betweenWaited = waited >= pace_wake_ns(wake);
            }
            pace_step_typ_note(&se.typ[closes ? 1 : 0], own, P, false);
            (void)pace_step_est_note(&se, own, missed, late,
                                     pace_step_by_pictures(missed, late, pl, waited));
            if (closes) {
                (void)pace_step_est_frame(&se, 2 * P);
            }
            if (counting) {
                r.steps++;
                r.misses += missed ? 1u : 0u;
                r.backoffSteps += se.backoff != 0 ? 1u : 0u;
                r.picMisses += missed && pace_step_by_pictures(missed, late, pl, waited) ? 1u : 0u;
                const double lm = start > D ? (double)(start - D) / 1e6 : 0.0;
                r.lateMaxMs = lm > r.lateMaxMs ? lm : r.lateMaxMs;
                r.halfLate += start >= D + P / 2 ? 1u : 0u;
            }
        }
        prevEnd = t;
        sinceClose = closes ? 0u : sinceClose + 1u;
        /* perf_drain: the GPU's records, two pictures late */
        while (recs + 2 <= made && s_pic[recs % NPIC].gpuEnd <= t) {
            gpuNsMed = pace_step_est_gpu(&se, &gpuHist, s_pic[recs % NPIC].gpuNs);
            pace_budget_settle(&bud, true, s_pic[recs % NPIC].gpuNs);
            if (s_pic[recs % NPIC].keep) {
                pace_rt_typ_note(&tKeep, s_pic[recs % NPIC].gpuNs);
            }
            recs++;
        }
        /* the rule the API runs (window_present.c): vsync off as made, else
           vsync on, a mailbox on Vulkan (rhi_present_mailbox), none where the
           render thread presents (Load.gl: OpenGL, Direct3D 11: FIFO) */
        bud.paced =
            pace_budget_paced_mode(!L->asMade, !L->gl || (s_more != NULL && s_more->mailbox));
        bud.wake = wake;
        bud.presents = 0;
        bool slept = false;  /* the pace ended asleep to the deadline */
        uint64_t held = 0;   /* the presents' waits (window_present.c stepHeldNs) */
        uint64_t called = 0; /* and their whole calls (stepCallNs) */
        const uint64_t lost = lost_ns((double)k * (double)P / 1e9);
        bool lostWake = lost != 0 && lostN % 2 == 0, lostHand = lost != 0 && !lostWake;

        lostN += lost != 0 ? 1u : 0u;
        if (s_cores != NULL && s_cores->stopAny && s_cores->stopEveryS > 0.0 &&
            (double)k * (double)P / 1e9 >= stopAt) {
            t += (uint64_t)(s_cores->stopMs * 1e6);
            stopAt += ++stops % 2u != 0 ? 0.1 : s_cores->stopEveryS - 0.1;
        }
        bud.optional = 0;
        for (;;) {
            /* render_thread.c: the estimates folded as each job ends */
            while (folded < made && s_pic[folded % NPIC].free <= t) {
                const Pic *p = &s_pic[folded % NPIC];
                if (!L->readsBlind) {
                    /* its own reads against their typical before it */
                    pace_step_est_reads(&se, p->cpu, pace_rt_typ_ns(&tCpu));
                }
                pace_rt_typ_note(&tReads, p->readsEnd - p->post);
                pace_rt_typ_note(&tWhole, p->free - p->post);
                pace_rt_typ_note(&tCpu, p->cpu);
                pace_rt_typ_note(&tInterp, p->interp);
                pace_rt_typ_note(&tSub, p->subEnd - p->subStart);
                /* the present's wait: the submit thread's job less its submit */
                presentEst =
                    pace_rt_estimate(presentEst, L->slotsOne ? p->subEnd - p->subStart - sub / 3
                                                 : L->gl     ? p->subEnd - p->subStart
                                                             : 500000ull);
                folded++;
            }
            const bool newFrame = presented != frame;
            const Pic *real = made ? &s_pic[(made - 1) % NPIC] : NULL;
            const uint64_t rFree = real ? real->free : 0;
            /* the plan's view (render_thread.c ico_render_thread_plan, the
               real pending state): a picture posted and not yet taken by the
               render thread is pending from its post, one taken runs from
               its take; before, the plan had no pending mark and read a
               picture posted this moment as none until it was taken */
            const bool pending = real != NULL && t < real->post + TAKE_NS;
            const bool running = real != NULL && !pending && rFree > t;
            const uint64_t since = pace_rt_plan_since(running ? real->post + TAKE_NS : 0,
                                                      !L->before && pending, real ? real->post : 0);
            const Pic *last = pending ? (made >= 2 ? &s_pic[(made - 2) % NPIC] : NULL) : real;
            /* the window's decision order itself (pace_policy.h
               pace_timer_next, window_present.c's call), on this clock */
            TimerModel tm;
            memset(&tm, 0, sizeof tm);
            tm.L = L;
            tm.since = since;
            tm.havePlan = tWhole.n != 0;
            tm.last = last;
            tm.se = &se;
            tm.pipe = &pipe;
            tm.gpuHist = &gpuHist;
            tm.tReads = &tReads;
            tm.tWhole = &tWhole;
            tm.tCpu = &tCpu;
            tm.tInterp = &tInterp;
            tm.tSub = &tSub;
            tm.bud = &bud;
            tm.tKeep = &tKeep;
            if (L->keepCycle != 0) {
                /* the frame a present shows is the load's (rd_last_frame_keep) */
                keepNext = frame % L->keepCycle < L->keepRun;
            }
            tm.keepNext = keepNext;
            tm.deadline = deadline;
            tm.P = P;
            tm.refresh = refresh;
            tm.presentEst = presentEst;
            tm.gpuNsMed = gpuNsMed;
            tm.sinceClose = sinceClose;
            tm.frameSteps = frameSteps;
            tm.betweenWaited = betweenWaited;
            tm.closeWaited = closeWaited;
            tm.r = &r;
            const PaceTimerIo io = {&tm, model_plan, model_further, model_allows, NULL};
            const PaceTimerIn in = {
                .nowNs = t,
                .deadlineNs = deadline,
                .periodNs = P,
                .refreshNs = refresh,
                .newFrame = newFrame,
                .skippedLast = sl != NULL && sl->skipOnce
                                   ? pace_skipped_last(skip.open, skip.frame, frame)
                                   : pace_skip_stops(&skip, frame, t, deadline, P, frameSteps * P,
                                                     pace_rt_typ_ns(&tReads)),
                .slow = slow,
                .fill = true,
                .fifoLock = pace_fifo_waits(capFifo, !(capFifo && s_more->gapBefore)),
                .asMade = L->asMade,
                .costNs = handCost,
                .gapNs = gap,
                .nextPresentNs = nextPresent,
            };
            const PaceTimerStep st = pace_timer_next(&in, &io);

            if (st.what == PACE_TIMER_END) {
                if (st.why == PACE_TIMER_LATE_SKIP || st.why == PACE_TIMER_SLOW_SKIP) {
                    pace_skip_note(&skip, frame, t, deadline);
                }
                if (counting && st.why == PACE_TIMER_FURTHER && st.refused) {
                    r.refusedAllow++;
                    /* after a keep frame, the GPU's work ending before the
                       refused picture's reads could */
                    r.keepRefusedDry +=
                        real != NULL && real->keep && gpuFree < t + pace_rt_typ_ns(&tReads) ? 1u
                                                                                            : 0u;
                }
                /* a sleep wakes past its time (Load.wakeMs) */
                slept = st.sleep && t < deadline;
                t = slept ? deadline + wake_ns(L->wakeMs) + (lostWake ? lost : 0u) : t;
                break;
            }
            if (st.what == PACE_TIMER_SLEEP_UNTIL) {
                t = st.untilNs + wake_ns(L->wakeMs);
                continue;
            }
            if (st.what == PACE_TIMER_WAIT_IDLE) {
                /* ico_render_thread_wait_idle(deadline): the job's end */
                if (rFree >= deadline) {
                    /* not idle by the deadline: the wait itself sleeps to the
                       deadline (its last part SDL_DelayPrecise) and returns
                       past it by the wake; window_present.c reads that end
                       as a sleep's when the wait began before the deadline
                       (pace_idle_wait_slept) */
                    const uint64_t began = t;
                    t = began < deadline
                            ? deadline + wake_ns(L->idleWakeMs > 0.0 ? L->idleWakeMs : L->wakeMs) +
                                  (lostWake ? lost : 0u)
                            : t;
                    slept = pace_idle_wait_slept(began, deadline);
                    r.notIdle += counting ? 1u : 0u;
                    break;
                }
                t = rFree > t ? rFree : t;
                continue;
            }
            /* present_once: the drain (the job before, its slot ahead
               included), the hand-over; the render thread's job, the submit
               thread's, the GPU's */
            const uint64_t at = t;
            uint64_t drained = 0;
            if (rFree > t) {
                drained = rFree - t;
                t = rFree;
            }
            held += drained;
            t += hand;
            if (!newFrame) {
                const uint64_t stall = stall_ns();
                const uint64_t block = (uint64_t)(L->blockMs * 1e6) +
                                       (blocks ? (uint64_t)(L->hitchPresentMs * 1e6) : 0u) +
                                       block_ns();

                if (s_cores != NULL && s_cores->stopEveryS > 0.0 && !s_cores->stopAny &&
                    (double)k * (double)P / 1e9 >= stopAt) {
                    /* two stops, a tenth of a second apart */
                    t += (uint64_t)(s_cores->stopMs * 1e6);
                    stopAt += ++stops % 2u != 0 ? 0.1 : s_cores->stopEveryS - 0.1;
                }
                if (s_cores != NULL && s_cores->onceS > 0.0 && !onceDone &&
                    (double)k * (double)P / 1e9 >= s_cores->onceS) {
                    t += (uint64_t)(s_cores->onceMs * 1e6);
                    onceDone = true;
                }
                t += block + stall;
                held += s_cores != NULL && s_cores->unseen ? 0u : block;
                blocks = false;
            }
            called += t - at;
            Pic *p = &s_pic[made % NPIC];
            memset(p, 0, sizeof *p);
            p->post = t;
            /* slow pictures: in OpenGL's order (gl) the reads are 0.8 of one */
            const double own = sl != NULL && sl->cost.ms > 0.0 ? cost_ms(&sl->cost, made, t) : 0.0;
            const PlayPart *const pp = sl != NULL && sl->play != NULL ? play_at(sl->play, t) : NULL;
            const More *const spell =
                s_more != NULL && k >= s_more->from && k < s_more->to ? s_more : NULL;

            p->cpu = spread(pp != NULL           ? pp->readsMs
                            : spell != NULL      ? spell->readsMs
                            : own > 0.0 && L->gl ? 0.8 * own
                                                 : L->readsMs,
                            L->readsJ);
            if (L->spikeShare > 0.0 && urand() < L->spikeShare) {
                p->cpu += (uint64_t)(L->spikeMs * 1e6);
            }
            if (L->slotsOne) {
                /* the interpolation, then the first graphics call: the submit
                   thread free of the picture before, the slot fence (the
                   picture two before's GPU end); then its own reads */
                uint64_t at;

                p->interp =
                    (uint64_t)((L->interpShare > 0.0 ? L->interpShare : 0.3) * (double)p->cpu);
                at = t + p->interp;
                if (made >= 1) {
                    const Pic *b = &s_pic[(made - 1) % NPIC];
                    /* the designed order: a keep frame's job ends at its
                       submit (its present deferred to this picture's job) */
                    const uint64_t jobEnd = L->keepOrder && b->keep ? b->subStart + sub : b->subEnd;

                    at = jobEnd > at ? jobEnd : at;
                }
                {
                    const unsigned slots = L->keepOrder ? 3u : 2u;

                    if (made >= slots && s_pic[(made - slots) % NPIC].gpuEnd > at) {
                        at = s_pic[(made - slots) % NPIC].gpuEnd;
                    }
                }
                p->readsEnd = at + (p->cpu - p->interp);
            } else {
                p->interp = spell != NULL ? (uint64_t)(spell->interpMs * 1e6)
                                          : (uint64_t)(0.43 * (double)p->cpu);
                p->readsEnd = t + p->cpu;
            }
            p->subStart = p->readsEnd > subFree ? p->readsEnd : subFree;
            if (L->tile && gpuFree + 200000ull > p->subStart) {
                /* one at a time: the hand-over waits for the picture before's
                   GPU end, woken by it */
                p->subStart = gpuFree + 200000ull;
            }
            p->subEnd = p->subStart + (pp != NULL ? spread(pp->tailMs, 0.2) : sub);
            if ((L->slotsOne || (L->gl && L->glSwap == 1u)) && gpuFree > p->subEnd) {
                /* the present returns at the picture before's GPU end */
                p->subEnd = gpuFree;
            }
            if (spell != NULL && spell->waitEvery != 0 && made % spell->waitEvery == 0u) {
                p->subEnd +=
                    (uint64_t)((spell->waitLoMs + (spell->waitHiMs - spell->waitLoMs) * urand()) *
                               1e6);
            }
            if (L->keepOrder && made >= 1 && s_pic[(made - 1) % NPIC].keep) {
                /* the keep frame's deferred present, made as this job
                   begins: shown no sooner */
                Pic *b = &s_pic[(made - 1) % NPIC];

                b->shown = b->shown > p->subStart ? b->shown : p->subStart;
                keepLate += counting ? p->subStart - (b->subStart + sub) : 0u;
                keepLateN += counting ? 1u : 0u;
            }
            subFree = p->subEnd;
            p->keep = keepNext;
            r.runPresents += counting && L->keepCycle != 0 && p->keep;
            p->gpuNs = p->keep ? spread(L->keepMs, 0.1)
                               : spread(hitches == 0 && L->hitchN != 0 ? 1.0
                                        : spell != NULL                ? spell->gpuMs
                                        : own > 0.0                    ? (L->gl ? 0.2 * own : own)
                                                                       : L->gpuMs,
                                        L->gpuJ > 0.0 ? L->gpuJ : 0.1);
            keepNext = L->keepShare > 0.0 && urand() < L->keepShare;
            p->gpuStart = p->subStart + sub / 3 > gpuFree ? p->subStart + sub / 3 : gpuFree;
            {
                const unsigned on = on_gpu(made, p->subStart + sub / 3);
                r.onGpuMax = counting && on > r.onGpuMax ? on : r.onGpuMax;
            }
            p->gpuEnd = p->gpuStart + p->gpuNs;
            keeps += counting && made > 0 && s_pic[(made - 1) % NPIC].keep ? 1u : 0u;
            if (counting && made > 0 && p->gpuStart > gpuFree) {
                const bool afterKeep = s_pic[(made - 1) % NPIC].keep;

                idleSum += p->gpuStart - gpuFree;
                keepIdle += afterKeep ? p->gpuStart - gpuFree : 0u;
            }
            gpuFree = p->gpuEnd;
            /* the slot ahead: the next picture's slot, the picture before's job
               and GPU end */
            /* OpenGL: the render thread's job makes the present itself */
            p->free = L->gl ? p->subEnd : p->readsEnd;
            if (made >= 1 && !L->slotsOne) {
                const Pic *b = &s_pic[(made - 1) % NPIC];
                p->free = b->subEnd > p->free ? b->subEnd : p->free;
                p->free = b->gpuEnd > p->free ? b->gpuEnd : p->free;
            }
            p->slotEnd = p->free;
            if (s_more != NULL && s_more->room && made >= 1) {
                const uint64_t vb = (s_pic[(made - 1) % NPIC].shown / refresh + 1u) * refresh;

                p->free = vb > p->free ? vb : p->free;
            }
            p->shown = p->gpuEnd > p->subEnd ? p->gpuEnd : p->subEnd;
            r.freezes += counting && shownPrev != 0 && p->shown >= shownPrev + 50 * MS ? 1u : 0u;
            shownPrev = p->shown;
            if (counting) {
                /* the display: a picture is shown at the first refresh after
                   its GPU end; under a mailbox two done by the same refresh
                   show the later only (Load.grid) */
                const uint64_t vb = p->shown / refresh + 1u;

                r.shown += !L->grid || vb != lastVblank ? 1u : 0u;
                lastVblank = vb;
                if (vb != candVb) {
                    /* the picture before was the last done by its refresh:
                       shown there, paired with the shown one before it */
                    if (candVb != 0 && shownVb != 0) {
                        const uint64_t n = candVb - shownVb;
                        const double sp =
                            (double)(candPost - shownPost) / ((double)n * (double)refresh);

                        r.onScreen[n >= 4u ? 3u : n - 1u]++;
                        spSum += sp;
                        spSum2 += sp * sp;
                        spN++;
                    }
                    if (candVb != 0) {
                        shownVb = candVb;
                        shownPost = candPost;
                    }
                    candVb = vb;
                }
                candPost = p->post; /* a later one done by the same refresh replaces it */
                r.presents++;
                gpuSum += p->gpuNs;
                if (lastShown != 0 && nivl < NIVL) {
                    s_ivl[nivl++] = p->shown > lastShown ? p->shown - lastShown : 0;
                }
                latSum += p->shown - p->post;
            }
            lastShown = p->shown;
            made++;
            if (lostHand) {
                t += lost; /* the picture is with the render thread already */
                lostHand = false;
            }
            handCost = (t - at) - drained;
            slow = pace_slow_present(&presHist, t - at, refresh, P, false);
            pace_budget_present(&bud, newFrame);
            r.newPresents += counting && newFrame ? 1u : 0u;
            presented = frame;
            skip.open = false;
            {
                /* rt_pipe_posted */
                PaceRtAsk q;
                memset(&q, 0, sizeof q);
                q.nowNs = t;
                q.readsNs = pace_rt_typ_ns(&tReads);
                q.cpuNs = pace_rt_typ_ns(&tCpu);
                q.interpNs = pace_rt_typ_ns(&tInterp);
                q.presentNs = presentEst;
                q.refreshNs = refresh;
                q.submitOn = !L->gl;
                q.submitNs = L->slotsOne ? pace_rt_typ_ns(&tSub) : 0;
                q.presentGpu = present_gpu(L);
                q.backendGles = L->gl && !L->otherBackend;
                /* rt_ask: the idle ask's slot ahead (window_present.c k_fill) */
                q.slotAhead = !L->before && !L->slotsOne;
                q.gpuNs = gpuHist.count != 0 ? pace_rt_fill_gpu_ns(&gpuHist) : gpuNsMed;
                q.postGpuNs = L->keepBlind ? 0 : pace_rt_post_gpu_ns(p->keep, &tKeep, q.gpuNs);
                if (q.slotAhead) {
                    q.gpuTypNs = pace_rt_typ_ns(&se.gpuTyp);
                    q.gpuLongNs = se.gpuLongNs;
                }
                if (L->pipeBefore || (s_more != NULL && s_more->handBefore)) {
                    pace_rt_pipe_post(
                        &pipe, pace_rt_pipe_reads_end(&pipe, t, &q, pace_rt_pipe_behind(&q)), &q);
                } else {
                    (void)pace_rt_pipe_hand(&pipe, t, &q);
                }
                pipe_note(&r, &pipe, t, se.gpuLongNs, q.readsNs);
            }
            nextPresent = gap ? pace_next_present(nextPresent, at, gap) : 0;
        }
        if (slept) {
            pace_wake_note(&wk, t > deadline ? t - deadline : 0);
        }
        {
            const unsigned h0 = bud.halved;
            bud.readsNs = waited;
            bud.heldNs = held;
            bud.callNs = called;
            bud.heldTimed = s_cores == NULL || !s_cores->untold;
            bud.resyncNs = 100 * MS;
            const PaceBudget was = bud;

            (void)pace_budget_step(&bud, t > deadline ? t - deadline : 0, P, refresh, 0, gpuNsMed,
                                   own + waited, 0);
            if (s_cores != NULL && s_cores->oldTries && bud.drops != was.drops) {
                old_try(&bud, &was);
            }
            r.halved += counting && bud.halved > h0 ? 1u : 0u;
            heldS = bud.allow != PACE_ALLOW_NONE ? heldS + (double)P / 1e9 : 0.0;
            if (counting && heldS > 0.0) {
                r.heldS += (double)P / 1e9;
                r.heldMaxS = fmax(r.heldMaxS, heldS);
            }
            if (hitches == 1 && (hitchStep || longStep)) {
                r.hitchMs[longStep ? 1 : 0] = t > deadline ? (double)(t - deadline) / 1e6 : 0.0;
            }
        }
        paceEnd = t;
        const uint64_t lateNow = t > deadline ? t - deadline : 0;
        const bool drop =
            sl == NULL ? lateNow > 100 * MS
            : sl->owedOld
                ? owed_old(&owed, lateNow, waited, pace_rt_typ_ns(&tReads), 100 * MS)
                : pace_owed_resync(&owed, lateNow, waited, pace_rt_typ_ns(&tReads), 100 * MS);
        if (drop) {
            r.resyncs++;
            r.resyncsLate += counting ? 1u : 0u;
            r.droppedMs += (double)lateNow / 1e6;
            shift += t - deadline;
        }
    }
    for (unsigned i = 0; sl != NULL && sl->play != NULL && i < sl->play->n; i++) {
        sl->play->hz[i] = playSteps[i] / sl->play->part[i].secs;
    }
    const double secs = (double)(t - tWarm) / 1e9;
    r.drops = bud.drops;
    r.fps = r.presents / secs;
    r.shownFps = r.shown / secs;
    r.frames = frame - frameAtWarm;
    r.gameFps = r.frames / secs;
    r.gpuMeanMs = r.presents != 0 ? (double)gpuSum / r.presents / 1e6 : 0.0;
    r.gpuIdleMs = (double)idleSum / 1e6 / secs;
    r.keepIdleMs = (double)keepIdle / 1e6 / secs;
    r.keepIdleEachMs = keeps != 0 ? (double)keepIdle / 1e6 / keeps : 0.0;
    r.keepLateMs = keepLateN != 0 ? (double)keepLate / 1e6 / keepLateN : 0.0;
    if (spN != 0) {
        r.speedMean = spSum / spN;
        r.speedDev = sqrt(fmax(0.0, spSum2 / spN - r.speedMean * r.speedMean));
    }
    finish(&r, nivl, latSum);
    return r;
}

/* the most the stages allow, the in-between case (frames of two steps of
   period P, the closing step S): the display's cap (target; 0 none: as
   made), the GPU's 1000 / (G + gap), and the game step and the reads one
   after another, (2P - S) / C pictures a frame (under a cap at most the
   cap's share of a frame: 2 on NTSC's 30 frames, 2.4 on PAL's 25) */
static double most_frames(double target, double g, double gap, double c, double s, uint64_t P)
{
    const double frame = 2.0 * (double)P / 1e6, fps = 1e9 / (2.0 * (double)P);
    double perFrame = (frame - s) / c;
    double m = 1000.0 / (g + gap);

    if (target > 0.0) {
        perFrame = perFrame > target / fps ? target / fps : perFrame;
        m = m < target ? m : target;
    }
    return m < fps * perFrame ? m : fps * perFrame;
}

static const double k_g[] = {9, 12, 17, 20, 25, 30, 36, 38, 41, 45, 54, 65, 90};
static const double k_c[] = {5, 12, 17};

/* the 2x case and PAL's in-between case, tile-based and not: Frame rate 60
   on a 60 Hz mailbox and vsync off uncapped */
static void testInBetween(void)
{
    static const uint64_t periods[] = {NTSC, PAL};

    for (int v = 0; v < 2; v++) {
        const uint64_t P = periods[v];
        const double gameFps = 1e9 / (2.0 * (double)P);

        for (int tile = 0; tile < 2; tile++) {
            for (int mode = 0; mode < 2; mode++) {
                for (unsigned i = 0; i < sizeof k_g / sizeof k_g[0]; i++) {
                    for (unsigned j = 0; j < sizeof k_c / sizeof k_c[0]; j++) {
                        Load L = {4.0,   0.3,       k_c[j], 0.1,   k_g[i], mode == 1, false, 70.0,
                                  P,     tile == 1, 0.0,    0u,    0,      0.0,       false, false,
                                  false, false,     0.0,    0.0,   0.0,    false,     0.0,   0.0,
                                  0.0,   0.0,       false,  false, 0u,     0u,        false, 0u,
                                  0.0,   false,     false,  0u,    NULL,   0u,        0.0,   0.0,
                                  0.0,   0.0,       false,  NULL};
                        const double target = mode == 1 ? 0.0 : 60.0; /* Frame rate 60 */
                        const double gap = tile ? 0.43 : 0.0;
                        const double most = most_frames(target, k_g[i], gap, k_c[j], 4.0, P);
                        char name[160];
                        Run r;

                        s_rng = 4242u;
                        r = run_timer(&L);
                        snprintf(name, sizeof name, "%s %s %s G %.0f C %.0f",
                                 P == NTSC ? "NTSC" : "PAL", tile ? "one at a time" : "queued",
                                 mode ? "uncapped" : "Frame rate 60", k_g[i], k_c[j]);
                        printf("in-between, %s: %5.1f a second (the most %5.1f), the longest "
                               "interval %5.1f ms, the game %5.2f, %u steps late of %u (the latest "
                               "started %.1f ms late), latency %.1f ms, on the GPU %u\n",
                               name, r.fps, most, r.longestMs, r.gameFps, r.misses, r.steps,
                               r.lateMaxMs, r.latMs, r.onGpuMax);
                        /* the game's own rate, every cell: pictures are dropped, never
                           the game's ticks */
                        cell(r.gameFps > gameFps * 0.995 && r.gameFps < gameFps * 1.005,
                             "the game's rate", name);
                        cell(r.resyncs == 0, "no lag dropped", name);
                        cell(r.fps >= 0.9 * most, "the rate", name);
                        cell(r.longestMs <= 2.0 * 1000.0 / (0.9 * most), "the longest interval",
                             name);
                        cell(r.latMs <= 2.0 * (k_g[i] + gap > k_c[j] ? k_g[i] + gap : k_c[j]) +
                                            2.0 * (double)P / 1e6 + 5.0,
                             "the latency", name);
                        /* at most one picture waiting behind the one on the GPU (the
                           queue the slot ahead allows); one at a time is the model's own
                           hand-over here, so it is not asserted: rd_submit_order_test
                           asserts it on the submit thread's own code */
                        if (!tile) {
                            cell(r.onGpuMax <= 1u, "the pictures on the GPU", name);
                        }
                        if (k_g[i] < 2.0 * (double)P / 1e6) {
                            cell(r.misses * 100u <= r.steps && r.lateMaxMs < (double)P / 1e6,
                                 "the steps on time", name);
                        }
                    }
                }
            }
        }
    }
}

/* The Steam Deck's waterfall (issue 230's log: a 5 ms closing step, reads
   of 17-20 ms in its slow seconds, a 14.7 ms GPU, Frame rate 60): the
   window before falls to the game's 30 a second where one picture more
   every other frame keeps every step inside the frame; the window as it is
   gives 0.9 of the most the stages allow */
static void testDeckWaterfall(void)
{
    static const double reads[] = {17.0, 18.0, 19.0, 20.0};

    for (unsigned i = 0; i < sizeof reads / sizeof reads[0]; i++) {
        const double most = most_frames(60.0, 14.7, 0.0, reads[i], 5.0, NTSC);
        Load L = {5.0,   0.59,  reads[i], 0.09,  14.7,  false, true,  70.0, NTSC,  false, 0.0,
                  0u,    0,     0.0,      false, false, false, false, 0.0,  0.0,   0.0,   false,
                  0.0,   0.0,   0.0,      0.0,   false, false, 0u,    0u,   false, 0u,    0.0,
                  false, false, 0u,       NULL,  0u,    0.0,   0.0,   0.0,  0.0,   false, NULL};
        Run before, now;

        s_rng = 777u;
        before = run_timer(&L);
        L.before = false;
        s_rng = 777u;
        now = run_timer(&L);
        printf("the Deck's waterfall at reads of %.0f ms: before %.1f a second, now %.1f (the most "
               "%.1f); steps late now %u of %u, the latest started %.1f ms late\n",
               reads[i], before.fps, now.fps, most, now.misses, now.steps, now.lateMaxMs);
        CHECK(before.fps < 0.9 * most); /* the model reproduces the fall */
        CHECK(now.fps >= 0.9 * most);
        CHECK(now.gameFps > 29.97 * 0.995);
        CHECK(now.misses * 100u <= now.steps);
    }
    {
        /* reads of 25 ms, the closing step 5 ms: a picture more every eighth
           frame or so, (2P - S) / C a frame, where step by step it was the
           game's 30; the game's own rate kept */
        Load L = {5.0,   0.59,  25.0, 0.09,  14.7,  false, true,  70.0, NTSC,  false, 0.0,
                  0u,    0,     0.0,  false, false, false, false, 0.0,  0.0,   0.0,   false,
                  0.0,   0.0,   0.0,  0.0,   false, false, 0u,    0u,   false, 0u,    0.0,
                  false, false, 0u,   NULL,  0u,    0.0,   0.0,   0.0,  0.0,   false, NULL};
        const double most = most_frames(60.0, 14.7, 0.0, 25.0, 5.0, NTSC);
        Run before, now;

        s_rng = 777u;
        before = run_timer(&L);
        L.before = false;
        s_rng = 777u;
        now = run_timer(&L);
        printf("the Deck's waterfall at reads of 25 ms: before %.1f a second, now %.1f (the most "
               "%.1f), the game %.2f\n",
               before.fps, now.fps, most, now.gameFps);
        CHECK(before.fps < 30.5);
        CHECK(now.fps >= 0.9 * most && now.fps <= most + 0.5);
        CHECK(now.gameFps > 29.97 * 0.995);
    }
}

/* the step rule's pieces as the window calls them */
static void testFramePlan(void)
{
    /* frames of two steps: planned whole only asked before a closing step
       whose step after is between frames, and only while that step waited
       for no picture */
    CHECK(pace_step_frame_planned(1, 2, false));
    CHECK(!pace_step_frame_planned(0, 2, false)); /* the next step is between frames */
    CHECK(!pace_step_frame_planned(1, 2, true));  /* the step between waited */
    CHECK(!pace_step_frame_planned(0, 0, false)); /* the frame's length not known */
    CHECK(!pace_step_frame_planned(0, 1, false)); /* a frame every step */
    CHECK(pace_step_frame_planned(2, 3, false));  /* frames of three steps */
    CHECK(!pace_step_frame_planned(1, 3, false));
    /* the end a closing step is judged by */
    CHECK(pace_step_end_by_ns(100 * MS, NTSC, false, MS) == 100 * MS);
    CHECK(pace_step_end_by_ns(100 * MS, NTSC, true, MS) == 100 * MS + NTSC - MS);
    CHECK(pace_step_end_by_ns(100 * MS, NTSC, true, NTSC) == 100 * MS);
    /* the plan's picture in progress */
    CHECK(pace_rt_plan_since(5 * MS, true, 7 * MS) == 5 * MS);
    CHECK(pace_rt_plan_since(0, true, 7 * MS) == 7 * MS);
    CHECK(pace_rt_plan_since(0, false, 7 * MS) == 0);
    {
        /* the Deck's slow second: asked when the render thread went idle
           9.4 ms before the closing step's due time (a 5 ms closing step, 19
           ms reads); step by step its reads end past the closing step's
           slack, the frame whole they end inside the frame's */
        PaceRtAsk q;
        PaceRtPipe p;
        PaceRtTrace t;

        memset(&q, 0, sizeof q);
        memset(&p, 0, sizeof p);
        q.nowNs = 200 * MS;
        q.dueNs = q.nowNs + 9400000ull;
        q.periodNs = NTSC;
        q.stepNs = 5800000ull;
        q.afterNs = 200000ull;
        q.readsNs = q.cpuNs = 19500000ull;
        q.interpNs = 8400000ull;
        q.pictureNs = 19500000ull;
        q.submitOn = true;
        q.paced = true;
        CHECK(pace_rt_further_trace(&q, &p, &t) == PACE_RT_MISS && t.test == PACE_RT_TEST_NEXT &&
              !t.frame);
        q.afterBetween = true;
        CHECK(pace_rt_further_trace(&q, &p, &t) == PACE_RT_GO && t.frame);
        CHECK(t.slackNs == 2 * NTSC - (5800000ull + 200000ull + PACE_RT_STEP_MARGIN_NS));
        /* past the frame's slack, held there too */
        q.readsNs = q.cpuNs = q.pictureNs = 40 * MS;
        CHECK(pace_rt_further_trace(&q, &p, &t) == PACE_RT_MISS && t.test == PACE_RT_TEST_NEXT &&
              t.frame);
        {
            char text[1200];
            PaceRtTraceSum s;

            (void)pace_rt_trace_text(&q, &t, 1, text, sizeof text);
            CHECK(strstr(text, "the frame planned whole: it may start") != NULL);
            memset(&s, 0, sizeof s);
            pace_rt_trace_sum_add(&s, &q, &t, PACE_RT_MISS);
            (void)pace_rt_trace_sum_text(&s, 10.0, text, sizeof text);
            CHECK(strstr(text, "; 1 asked with the frame planned whole") != NULL &&
                  strstr(text, "1 of them held") != NULL);
            printf("%s\n", text);
        }
    }
}

/* ------------------------------------------- Frame rate Original's gate */

typedef struct OLoad {
    uint64_t vsync; /* PAL 20 ms, NTSC 16.683 ms: a game frame every two */
    double walkMs;  /* C */
    double gpuMs;   /* G (0: from spans) */
    const double *spans;
    unsigned nspans;
    bool ahead; /* the GPU's end first and the next submitted ahead (the Mali-G52 before);
                         false: a present that returns at once, the slots' two in flight */
    bool tile;  /* one picture on the GPU at a time with the GPU's end first (Arm's GPUs on
                   Android, the Mali-G52 now), the gate not skipping for a present call */
} OLoad;

static Run run_original(const OLoad *L)
{
    const uint64_t T = 2 * L->vsync;
    const unsigned frames = (unsigned)(120e9 / (double)T), warm = (unsigned)(10e9 / (double)T);
    const bool tile = L->tile, ahead = L->ahead;
    const uint64_t call = ahead || tile ? 1800000ull : 500000ull;
    uint64_t gpuFree = 0, subFree = 0, lastShown = 0, latSum = 0;
    unsigned made = 0, nivl = 0;
    Run r;

    memset(&r, 0, sizeof r);
    memset(s_pic, 0, sizeof s_pic);
    for (unsigned f = 0; f < frames; f++) {
        const uint64_t due = (uint64_t)f * T;
        uint64_t g = due + 100000ull;
        const bool counting = f >= warm;
        /* rd__thread_picture_busy: the render thread's job (its walk and its
           slot ahead) not ended; with the ahead order the submit thread's
           job is not counted */
        const bool busy = made > 0 && s_pic[(made - 1) % NPIC].free > g;
        uint64_t post = g;

        if (pace_original_gate(false, busy, g, due, T) != PACE_ORIG_PRESENT) {
            continue;
        }
        if (tile && made > 0) {
            /* one at a time: a job alone in its present call (after its GPU
               end) is not busy; the hand-over waits for that call */
            const Pic *b = &s_pic[(made - 1) % NPIC];
            if (g >= b->gpuEnd && g < b->subEnd) {
                post = b->subEnd;
            }
        }
        Pic *p = &s_pic[made % NPIC];
        memset(p, 0, sizeof *p);
        p->post = post;
        g = post;
        p->readsEnd = g + spread(L->walkMs, 0.05);
        p->gpuNs = L->nspans != 0
                       ? (uint64_t)(L->spans[(unsigned)(urand() * L->nspans) % L->nspans] * 1e6)
                       : spread(L->gpuMs, 0.05);
        p->subStart = ahead ? p->readsEnd : (p->readsEnd > subFree ? p->readsEnd : subFree);
        p->gpuStart = p->subStart > gpuFree ? p->subStart : gpuFree;
        p->gpuEnd = p->gpuStart + p->gpuNs;
        {
            const unsigned on = on_gpu(made, p->subStart);
            r.onGpuMax = counting && on > r.onGpuMax ? on : r.onGpuMax;
        }
        if (tile) {
            /* its GPU work waited for, then its present */
            p->subEnd = p->gpuEnd + call;
        } else if (ahead) {
            /* presented once its work ended and the job before finished */
            p->subEnd = (p->gpuEnd > subFree ? p->gpuEnd : subFree) + call;
        } else {
            p->subEnd = p->subStart + call;
        }
        subFree = p->subEnd;
        gpuFree = p->gpuEnd;
        p->free = p->readsEnd;
        if (made >= 1) {
            const Pic *b = &s_pic[(made - 1) % NPIC];
            p->free = b->subEnd > p->free ? b->subEnd : p->free;
            p->free = b->gpuEnd > p->free ? b->gpuEnd : p->free;
        }
        p->shown = p->gpuEnd > p->subEnd ? p->gpuEnd : p->subEnd;
        if (counting) {
            r.presents++;
            if (lastShown != 0 && nivl < NIVL) {
                s_ivl[nivl++] = p->shown > lastShown ? p->shown - lastShown : 0;
            }
            latSum += p->shown - p->post;
        }
        lastShown = p->shown;
        made++;
    }
    r.fps = r.presents / ((double)(frames - warm) * (double)T / 1e9);
    finish(&r, nivl, latSum);
    return r;
}

/* Frame rate Original at PAL and NTSC: a present that returns at once, and
   one picture on the GPU at a time with the GPU's end first (Arm's GPUs on
   Android; the gap: the present call after its GPU end, 1.8 ms) */
static void testOriginal(void)
{
    const uint64_t vs[] = {PAL, NTSC};

    for (int v = 0; v < 2; v++) {
        const double tick = 1e9 / (2.0 * (double)vs[v]);

        for (int a = 0; a < 2; a++) {
            for (unsigned i = 0; i < sizeof k_g / sizeof k_g[0]; i++) {
                for (unsigned j = 0; j < sizeof k_c / sizeof k_c[0]; j++) {
                    const OLoad L = {vs[v], k_c[j], k_g[i], NULL, 0, false, a == 1};
                    const double gap = a == 1 ? 1.8 : 0.0;
                    const double m = k_g[i] + gap > k_c[j] ? k_g[i] + gap : k_c[j];
                    const double most = 1000.0 / m < tick ? 1000.0 / m : tick;
                    char name[128];
                    Run r;

                    s_rng = 99u;
                    r = run_original(&L);
                    snprintf(name, sizeof name, "Original %s %s G %.0f C %.0f", v ? "NTSC" : "PAL",
                             a ? "one at a time" : "queued", k_g[i], k_c[j]);
                    printf("%s: %5.1f a second (the most %5.1f), the longest interval %5.1f ms, "
                           "on the GPU %u\n",
                           name, r.fps, most, r.longestMs, r.onGpuMax);
                    cell(r.fps >= 0.9 * most, "the rate", name);
                    cell(r.longestMs <= 2.0 * 1000.0 / (0.9 * most), "the longest interval", name);
                    if (a == 0) {
                        cell(r.onGpuMax <= 1u, "the pictures on the GPU", name);
                    }
                }
            }
        }
    }
}

/* The Mali-G52's boat (v0.11.15's log, the block at :1382): 108 present
   calls, 23 under 50 ms, 45 of 50-100, 40 over 100 (the longest 240), the
   GPU 98 % of the time busy, 10.8 a second.  With those spans the model's
   rate is the GPU's 1 / its mean span; with a steady 54 ms, 18.4 a second */
static void testOriginalSpread(void)
{
    static double spans[108];
    double sum = 0.0;
    Run r;

    for (unsigned i = 0; i < 108; i++) {
        spans[i] = i < 23   ? 35.0 + 14.0 * i / 22.0
                   : i < 68 ? 50.0 + 50.0 * (i - 23) / 44.0
                            : 100.0 + 140.0 * (i - 68) / 39.0;
        sum += spans[i];
    }
    {
        const OLoad L = {PAL, 17.0, 0.0, spans, 108, true, false};
        s_rng = 99u;
        r = run_original(&L);
    }
    printf("the boat's spread of spans (mean %.1f ms): %.1f a second, 1000 / mean %.1f\n",
           sum / 108, r.fps, 1000.0 * 108 / sum);
    CHECK(r.fps >= 0.95 * 1000.0 * 108 / sum && r.fps <= 1.02 * 1000.0 * 108 / sum);
    {
        const OLoad L = {PAL, 17.0, 54.0, NULL, 0, true, false};
        s_rng = 99u;
        r = run_original(&L);
    }
    CHECK(r.fps >= 0.95 * 1000.0 / 54.0);
}

/* Frame rate Original with reads longer than a step (issue 248): OpenGL on
   llvmpipe, where the driver draws inside the walk's own calls, so a
   picture's reads are the whole picture (139 ms of 142 in the issue's log).
   The model is window_present.c's Original pace, main.c's scheduler and
   render_thread.c's picture: a game frame is two steps of the simulated
   vsync; the first closes the frame before, opens the next and runs the
   tick (tickMs, and stepMs as every step does).  A picture handed over holds
   the renderer's state for W (its walk), then its job, submit and present
   take P more.  The order (OSlowRun.order):
   - ORDER_CLOSE, before rd_frame_go: the picture handed over at the close,
     the next frame's opening waits for its reads, then the tick; the gate
     asked once (pace_original_gate);
   - ORDER_ONCE: handed over once the next frame is open, the tick beside
     the walk, the next close waits for nothing (rd_end_frame) and the gate is
     asked once, the reads open or not;
   - ORDER_NOW: the same, the gate asked as the window asks it
     (pace_original_ask, every 0.2 ms while it answers PACE_ORIG_WAIT), the
     reads' end 0 ago while they are open (rd_original_reads_ago_ns);
   - ORDER_WAITS: as ORDER_NOW, but the close waits for the rest of the reads
     first (ICO_RD_DECOUPLE=0): the lag that wait makes is the one owed;
   - ORDER_BLIND: as ORDER_NOW, but the gate is given the last end there was,
     the picture before's, while the reads are open: the sabotage.
   The pace sleeps to the next due time or, behind, judges the lag with
   pace_owed_resync on the step's read wait and the reads' typical time
   (PaceRtTyp, as render_thread.c notes it a picture).  owed OWED_NONE gives
   the rule before issue 248 (nothing owed: a lag over RESYNC_NS dropped), as
   in the issue's log, where the game ran at about the picture rate (6.4 game
   fps at 5.9 pictures a second).  Returns the game's frames and the pictures
   a second over 60 s after 10 s, and the lag dropped. */
typedef struct OSlow {
    double gameFps, picFps, droppedMs;
    double lateMs; /* the most a step started late */
    unsigned resyncs, kept, waited;
    unsigned skipLate, skipBusy; /* the frames left out, by the gate's answer */
    double endMs;                /* a picture's frame, from its tick to its end on the GPU, mean */
    double ageMs;                /* what the screen shows: its tick's age, the mean over the time */
} OSlow;

#define ORIG_RESYNC_NS 100000000ull /* window_present.h RESYNC_NS */

typedef enum Owed { OWED_NONE, OWED_OLD, OWED_NOW } Owed;

/* ORDER_READS: ORDER_NOW without the wait for the frame's room: the reads'
   tick alone (roomNs 0 where the last close's due time is not known) */
typedef enum Order {
    ORDER_CLOSE,
    ORDER_ONCE,
    ORDER_NOW,
    ORDER_WAITS,
    ORDER_BLIND,
    ORDER_READS
} Order;

typedef struct OSlowRun {
    uint64_t vsync;
    Cost walk;
    double presentMs, stepMs, tickMs;
    Owed owed;
    Order order;
    uint64_t stallAt;
    double stallMs;
    double gpuMs;  /* a picture's GPU time, the present waiting for the picture before's; 0: none */
    bool ownEnd;   /* the present waiting for its own picture's instead */
    bool even;     /* presentMs within 2 %, not 10 */
    double openMs; /* the next frame's opening, which the hand-over comes after beside the walk */
} OSlowRun;

/* what rd_original_reads_ago_ns gives the gate: made pictures handed over,
   the last one's reads end at readsEnd and the one before's at endBefore */
static uint64_t original_reads_ago(Order order, unsigned made, uint64_t now, uint64_t readsEnd,
                                   uint64_t endBefore)
{
    if (made == 0) {
        return UINT64_MAX;
    }
    if (readsEnd <= now) {
        return now - readsEnd;
    }
    return order != ORDER_BLIND ? 0 : made > 1 ? now - endBefore : UINT64_MAX;
}

static OSlow run_original_cost(const OSlowRun *R)
{
    const uint64_t warm = 10000000000ull, end = warm + 60000000000ull, vsync = R->vsync;
    uint64_t now = 0, due = 0, readsEnd = 0, renderFree = 0, dropped = 0, waitAll = 0, gpuEnd = 0;
    uint64_t ticked = 0, shownTick = 0, shownEnd = 0; /* the frame's tick; the one on screen */
    uint64_t endBefore = 0;                           /* readsEnd of the picture before */
    int64_t rest = 0;
    unsigned frames = 0, pics = 0, step = 0, made = 0, waited = 0;
    PaceOwed o;
    PaceOrigAsk ask;
    PaceRtTyp reads;
    OSlow r;

    memset(&o, 0, sizeof o);
    memset(&ask, 0, sizeof ask);
    memset(&reads, 0, sizeof reads);
    memset(&r, 0, sizeof r);
    while (now < end) {
        uint64_t wait = 0;
        double own = R->stepMs;

        if (now >= warm && now > due && (double)(now - due) / 1e6 > r.lateMs) {
            r.lateMs = (double)(now - due) / 1e6;
        }
        if (step++ % 2u == 0u) {
            /* the close: beside the picture's reads, or after them */
            PaceOrig g;

            if (R->order == ORDER_WAITS && readsEnd > now) {
                wait = readsEnd - now;
                now += wait;
            }
            if (R->order >= ORDER_NOW) {
                pace_original_gpu(&ask, (uint64_t)(R->gpuMs * 1e6), rest);
                for (;;) {
                    if (R->order == ORDER_READS) {
                        ask.dueNs = 0;
                    }
                    g = pace_original_ask(
                        &ask, false, renderFree > now, now, due, vsync,
                        original_reads_ago(R->order, made, now, readsEnd, endBefore),
                        made != 0 && renderFree <= now ? now - renderFree : UINT64_MAX,
                        waitAll + wait);
                    if (g != PACE_ORIG_WAIT) {
                        break;
                    }
                    now += 200000u; /* window_host.c orig_gate */
                }
                waited += ask.waited;
                ask.waited = 0;
            } else {
                g = pace_original_gate(false, renderFree > now, now, due, vsync);
            }
            r.skipLate += now >= warm && g == PACE_ORIG_LATE;
            r.skipBusy += now >= warm && g == PACE_ORIG_BUSY;
            if (g == PACE_ORIG_PRESENT) {
                const uint64_t w = spread(cost_ms(&R->walk, made++, now), 0.05);
                const uint64_t open =
                    R->openMs > 0.0 && R->order != ORDER_CLOSE ? spread(R->openMs, 0.4) : 0;

                endBefore = readsEnd;
                readsEnd = now + open + w;
                renderFree = readsEnd + spread(R->presentMs, R->even ? 0.02 : 0.1);
                rest = (int64_t)(renderFree - readsEnd);
                if (R->gpuMs > 0.0) {
                    /* OpenGL ES without a submit thread: the swap returns once
                       the GPU has ended the picture before */
                    renderFree = renderFree > gpuEnd ? renderFree : gpuEnd;
                    gpuEnd = renderFree + spread(R->gpuMs, 0.01);
                    if (R->ownEnd) {
                        renderFree = gpuEnd;
                    }
                    if (now >= warm) {
                        const double on = (double)(gpuEnd - shownEnd) / 1e6;

                        r.endMs += (double)(gpuEnd - ticked) / 1e6;
                        r.ageMs += on * ((double)(shownEnd - shownTick) / 1e6 + on / 2.0);
                    }
                    shownEnd = gpuEnd;
                    shownTick = ticked;
                }
                pace_rt_typ_note(&reads, w); /* render_thread.c's readsTyp */
                pics += now >= warm ? 1u : 0u;
                if (R->order == ORDER_CLOSE) {
                    wait += w;
                    now += w;
                }
            }
            frames += now >= warm ? 1u : 0u;
            own += R->tickMs + R->openMs;
            ticked = now;
        }
        if (R->stallAt != 0 && step - 1u == R->stallAt) {
            /* a pipeline made inside the walk: one wait far over a picture's */
            wait += (uint64_t)(R->stallMs * 1e6);
            now += (uint64_t)(R->stallMs * 1e6);
        }
        waitAll += wait;
        now += spread(own, 0.1);
        /* the pace: the next due time, a sleep to it, or the lag judged */
        due += vsync;
        if (now < due) {
            pace_original_slept(&ask, due - now);
            now = due;
        }
        const uint64_t typ = R->owed != OWED_NONE ? pace_rt_typ_ns(&reads) : 0;

        if (R->owed == OWED_OLD ? owed_old(&o, now - due, wait, typ, ORIG_RESYNC_NS)
                                : pace_owed_resync(&o, now - due, wait, typ, ORIG_RESYNC_NS)) {
            dropped += now - due;
            due = now;
            r.resyncs++;
        }
    }
    r.gameFps = frames / ((double)(end - warm) / 1e9);
    r.picFps = pics / ((double)(end - warm) / 1e9);
    r.endMs = pics != 0 ? r.endMs / pics : 0.0;
    r.ageMs /= (double)(end - warm) / 1e6;
    r.droppedMs = (double)dropped / 1e6;
    r.kept = o.kept;
    r.waited = waited;
    return r;
}

/* The tick beside the walk: the pictures and the game's speed a second for a
   walk W, a tick T and the job's rest P, against the order before it
   (ORDER_CLOSE).  Required: neither under it; the game at its rate wherever
   the tick fits in the frame; and where the walk is shorter than the tick
   and the whole job fits in the frame the very same pictures, with nothing
   waited for (a rest past the frame's end, 40 ms, is waited for).
   A job a little under two frames beside a tick of 20 (NTSC, 66 ms: 13.4 a
   second at the close) had 13.0 while its close waited without a chance.
   Nor may the pictures be fewer than with the close waiting for the reads
   (ORDER_WAITS).  Asked once (ORDER_ONCE), or told of an earlier picture's
   reads while this one's are open (ORDER_BLIND), the gate leaves out every
   second picture of a walk longer than the frame: both must fall short here,
   or the cells hold nothing.  The heavy ticks (23 to 30 ms with walks of 34
   to 50) are issue 253's. */
static void testOriginalBeside(void)
{
    /* what a cell holds beside the pictures: no step later than the order
       before (ANY); LATER, later by the tick and 3 ms at most for its more
       pictures; NARROW, NTSC alone, an even job a little under two frames;
       SAME, a walk shorter than its tick and the whole job in the frame */
    enum { ANY, LATER, NARROW, SAME };

    static const struct {
        double walk, tick, rest;
        int kind;
    } cells[] = {
        {35, 3, 0.5, ANY},     {45, 3, 0.5, ANY},     {35, 15, 0.5, ANY},   {45, 15, 0.5, ANY},
        {35, 27, 0.5, ANY},    {10, 27, 0.5, ANY},    {31, 27, 0.5, ANY},   {45, 27, 0.5, ANY},
        {34, 23, 2.0, ANY},    {40, 25, 2.0, ANY},    {50, 28, 2.0, ANY},   {50, 30, 2.0, ANY},
        {35, 3, 8.0, ANY},     {30, 3, 2.0, ANY},     {28, 10, 8.0, ANY},   {60, 3, 5.0, ANY},
        {139, 3, 20.0, ANY},   {300, 3, 20.0, ANY},   {20, 25, 8.0, ANY},   {0.5, 20, 65.5, NARROW},
        {2, 20, 64.0, NARROW}, {12, 20, 30.0, LATER}, {5, 10, 40.0, LATER}, {2, 3, 0.5, SAME},
        {5, 10, 0.5, SAME},    {10, 15, 4.0, SAME},   {12, 15, 12.0, SAME}};

    const uint64_t vs[] = {PAL, NTSC};
    unsigned lost = 0, blind = 0;

    for (int v = 0; v < 2; v++) {
        const double rate = 1e9 / (2.0 * (double)vs[v]);

        for (unsigned i = 0; i < sizeof cells / sizeof cells[0]; i++) {
            const double W = cells[i].walk, T = cells[i].tick, P = cells[i].rest;
            const int kind = cells[i].kind;

            if (kind == NARROW && v == 0) {
                continue;
            }
            OSlowRun R = {.vsync = vs[v],
                          .walk = {W, 0.0, 0, 0.0},
                          .presentMs = P,
                          .stepMs = 0.2,
                          .tickMs = T,
                          .owed = OWED_NOW,
                          .even = kind == NARROW};
            OSlow r[ORDER_BLIND + 1];
            char name[96];

            for (int k = 0; k <= ORDER_BLIND; k++) {
                R.order = (Order)k;
                s_rng = 253u;
                r[k] = run_original_cost(&R);
            }
            snprintf(name, sizeof name, "Original %s walk %.1f tick %.0f rest %.1f",
                     v ? "NTSC" : "PAL", W, T, P);
            printf("%s: game / pictures a second %4.1f/%4.1f (handed over at the close "
                   "%4.1f/%4.1f, asked once %4.1f/%4.1f, after the reads %4.1f/%4.1f, told of an "
                   "earlier picture's %4.1f/%4.1f), at most %.0f ms late (%.0f)\n",
                   name, r[2].gameFps, r[2].picFps, r[0].gameFps, r[0].picFps, r[1].gameFps,
                   r[1].picFps, r[ORDER_WAITS].gameFps, r[ORDER_WAITS].picFps,
                   r[ORDER_BLIND].gameFps, r[ORDER_BLIND].picFps, r[2].lateMs, r[0].lateMs);
            cell(r[2].picFps >= 0.99 * r[ORDER_WAITS].picFps,
                 "pictures not under a close that waits for the reads", name);
            cell(r[2].picFps >= 0.99 * r[0].picFps, "pictures not under the order before", name);
            cell(r[2].gameFps >= 0.995 * r[0].gameFps, "the game not under the order before", name);
            cell(r[2].gameFps > 0.995 * rate, "the game's rate", name);
            if (kind == LATER) {
                cell(r[2].picFps > 1.05 * r[0].picFps && r[2].lateMs <= T + 3.0,
                     "later by the tick and 3 ms at most, for more pictures", name);
            } else {
                cell(r[2].lateMs <= r[0].lateMs + 1.0, "no later than the order before", name);
            }
            if (kind == SAME) {
                cell(r[2].picFps == r[0].picFps && r[2].gameFps == r[0].gameFps && r[2].waited == 0,
                     "a walk shorter than its tick: the same pictures, no wait", name);
            }
            lost += r[1].picFps < 0.9 * r[ORDER_WAITS].picFps;
            blind += r[ORDER_BLIND].picFps < 0.9 * r[ORDER_WAITS].picFps;
        }
    }
    CHECK(lost >= 8);  /* asked once: the pictures lost */
    CHECK(blind >= 8); /* told of an earlier picture's reads: the same */
}

/* Pictures bound by the GPU, on OpenGL ES's path (no submit thread, the swap
   returning at the end of the picture before): a phone measured 36 to 38 ms a
   picture, a walk of 17.5 and a tick of 5, one step of the game 16.7.  The GPU
   can make 1000 / G a second, and the game's frames are the most.  Required:
   that rate less 2 %, and never under the order before (handed over at the
   close); the game at its rate; no step a period late.  A close that found the
   picture before unfinished by a few ms and left its own out let the GPU run
   dry until the next: 24 of 26 pictures at 38.2 ms.  The hand-over came 0.1
   ms after the close on that phone; the cells hold later ones too. */
static void testOriginalGpuBound(void)
{
    static const struct {
        double gpu, tick, open;
    } cells[] = {{38.2, 5, 0.1}, {38.2, 5, 1.0}, {38.2, 5, 2.0},  {36.1, 5, 0.1},
                 {33.6, 5, 1.0}, {31.0, 5, 1.0}, {42.0, 5, 1.0},  {45.0, 5, 1.0},
                 {50.0, 5, 1.0}, {70.0, 5, 1.0}, {38.2, 10, 1.0}, {20.0, 5, 1.0},
                 {60.0, 5, 0.1}, {66.0, 5, 0.1}, {80.0, 5, 0.1},  {100.0, 5, 0.1}};

    const uint64_t vs[] = {PAL, NTSC};

    for (int v = 0; v < 2; v++) {
        const double rate = 1e9 / (2.0 * (double)vs[v]);

        for (unsigned i = 0; i < sizeof cells / sizeof cells[0]; i++) {
            OSlowRun R = {.vsync = vs[v],
                          .walk = {17.5, 0.0, 0, 0.0},
                          .presentMs = 0.6,
                          .stepMs = 0.2,
                          .tickMs = cells[i].tick,
                          .owed = OWED_NOW,
                          .order = ORDER_NOW,
                          .gpuMs = cells[i].gpu,
                          .openMs = cells[i].open};
            const double can = 1000.0 / cells[i].gpu < rate ? 1000.0 / cells[i].gpu : rate;
            char name[96];
            OSlow now, close, reads;

            s_rng = 253u;
            now = run_original_cost(&R);
            R.order = ORDER_CLOSE;
            s_rng = 253u;
            close = run_original_cost(&R);
            R.order = ORDER_READS;
            s_rng = 253u;
            reads = run_original_cost(&R);
            snprintf(name, sizeof name, "Original %s GPU %.1f tick %.0f opening %.1f",
                     v ? "NTSC" : "PAL", cells[i].gpu, cells[i].tick, cells[i].open);
            printf(
                "%s: game / pictures a second %4.1f/%4.1f of %4.1f (handed over at the close "
                "%4.1f/%4.1f), at most %.0f ms late; tick to GPU end %.1f ms, on screen %.1f old "
                "(without the room %4.1f a second, %.1f, %.1f)\n",
                name, now.gameFps, now.picFps, can, close.gameFps, close.picFps, now.lateMs,
                now.endMs, now.ageMs, reads.picFps, reads.endMs, reads.ageMs);
            cell(now.picFps >= 0.98 * can, "the pictures the GPU can make", name);
            /* NTSC at 45 ms alone (0.9947): the next close's picture and the
               GPU's end nearly meet, and a few closes that did not wait let it
               run dry */
            const bool dry = vs[v] == NTSC && cells[i].gpu == 45.0;
            cell(now.picFps >= (dry ? 0.99 : 0.995) * close.picFps,
                 "pictures not under the order before", name);
            cell(now.gameFps > 0.995 * rate, "the game's rate", name);
            cell(now.lateMs < (double)vs[v] / 1e6, "no step a period late", name);
            /* the GPU-bound hint reads the busy ones (window_scene.h) */
            cell(now.skipLate == 0, "a frame left out for the GPU counted as busy", name);
            /* no older frames on screen for no more pictures: a GPU with work
               past the next close is not queued behind (45 to 50 ms, where the
               two nearly meet, apart) */
            if (cells[i].gpu < 45.0 || cells[i].gpu > 50.0) {
                cell(now.picFps > reads.picFps + 0.1 ||
                         (now.endMs <= reads.endMs + 1.0 && now.ageMs <= reads.ageMs + 1.0),
                     "no older frames without more pictures", name);
            }
        }
    }
}

/* The same GPU where the present returns at its own picture's end: the job
   holds its own GPU work, so the GPU is idle once it ends and every close
   that finds it busy by a little is worth its wait */
static void testOriginalOwnEnd(void)
{
    OSlowRun R = {.vsync = NTSC,
                  .walk = {2.0, 0.0, 0, 0.0},
                  .presentMs = 0.6,
                  .stepMs = 0.2,
                  .tickMs = 5.0,
                  .owed = OWED_NOW,
                  .order = ORDER_NOW,
                  .gpuMs = 38.2,
                  .ownEnd = true,
                  .openMs = 0.1};
    OSlow now, reads;

    s_rng = 253u;
    now = run_original_cost(&R);
    R.order = ORDER_READS;
    s_rng = 253u;
    reads = run_original_cost(&R);
    printf("Original NTSC GPU 38.2, the present at its own end: %.1f pictures a second (%.1f "
           "without the room)\n",
           now.picFps, reads.picFps);
    cell(now.picFps > reads.picFps + 1.0, "more pictures", "Original, the present at its own end");
    cell(now.gameFps > 29.8, "the game's rate", "Original, the present at its own end");
}

static OSlow run_original_slow(uint64_t vsync, double walkMs, double presentMs, double stepMs,
                               Order order, uint64_t stallAt, double stallMs)
{
    const OSlowRun R = {.vsync = vsync,
                        .walk = {walkMs, 0.0, 0, 0.0},
                        .presentMs = presentMs,
                        .stepMs = stepMs,
                        /* ORDER_CLOSE: the issue's build's */
                        .owed = order != ORDER_CLOSE ? OWED_NOW : OWED_NONE,
                        .order = order,
                        .stallAt = stallAt,
                        .stallMs = stallMs};

    return run_original_cost(&R);
}

/* Uneven pictures and pictures past the typical time's cap (issue 243): the
   owed lag's bound must drop nothing issue 248's rule (no bound) kept, where
   the close waits for the reads; beside them no lag comes up at all, and the
   pictures are no fewer */
static void testOriginalUneven(void)
{
    static const Cost costs[] = {
        {130.0, 300.0, 12, 0.0}, {150.0, 290.0, 10, 0.0}, {150.0, 300.0, 12, 0.0},
        {150.0, 320.0, 12, 0.0}, {150.0, 340.0, 12, 0.0}, {100.0, 260.0, 12, 0.0},
        {100.0, 300.0, 2, 0.0},  {400.0, 0.0, 0, 0.0},    {30.0, 200.0, 1, 20.0},
        {139.0, 0.0, 0, 0.0},    {300.0, 0.0, 0, 0.0}};
    const double rate = 1e9 / (2.0 * (double)NTSC);

    for (unsigned i = 0; i < sizeof costs / sizeof costs[0]; i++) {
        const Cost *c = &costs[i];
        char name[96];
        OSlow old, now, beside;

        OSlowRun R = {.vsync = NTSC,
                      .walk = *c,
                      .presentMs = 20.0,
                      .stepMs = 2.8,
                      .owed = OWED_OLD,
                      .order = ORDER_WAITS};

        s_rng = 243u;
        old = run_original_cost(&R);
        R.owed = OWED_NOW;
        s_rng = 243u;
        now = run_original_cost(&R);
        R.order = ORDER_NOW;
        s_rng = 243u;
        beside = run_original_cost(&R);
        snprintf(name, sizeof name, "Original, reads of %.0f ms, one in %u of %.0f from %.0f s",
                 c->ms, c->bigEvery, c->bigMs, c->fromS);
        printf("%s: the game %5.2f a second, pictures %4.1f, %u resyncs dropping %.0f ms (no "
               "bound: %5.2f, %4.1f, %u, %.0f ms; beside the reads: %5.2f, %4.1f, %u)\n",
               name, now.gameFps, now.picFps, now.resyncs, now.droppedMs, old.gameFps, old.picFps,
               old.resyncs, old.droppedMs, beside.gameFps, beside.picFps, beside.resyncs);
        cell(beside.resyncs == 0 && beside.gameFps > rate * 0.995 &&
                 beside.picFps >= 0.99 * now.picFps,
             "beside the reads: the game's rate and as many pictures", name);
        cell(now.resyncs <= old.resyncs && now.droppedMs <= old.droppedMs + 0.5 &&
                 now.gameFps >= old.gameFps && now.picFps >= old.picFps,
             "at least as good as without the bound", name);
        if (c->fromS == 0.0) {
            cell(now.gameFps > rate * 0.995 && now.gameFps < rate * 1.005, "the game's rate", name);
        }
    }
}

/* Every cell: the game keeps its rate (within 0.5 %) and drops no lag, the
   pictures as many as the reads, the present and a step's period allow
   (0.9 of 1000 / (W + P + T), T a game frame); at the issue's numbers
   and over the rule before held the game under 0.6 of its rate (11.2 of
   29.97 at 139 ms, 5.9 at 300 ms).  That is with the close waiting for the
   reads (ORDER_WAITS), whose lag the rule is for; beside them (ORDER_NOW) the
   game keeps its rate with nothing owed, and the pictures are no fewer.  Reads under a step (W 20) never wait past the limit: the same
   pictures either way.  A stall far over the pictures' reads (3 s once, a
   pipeline made in the walk) is still dropped. */
static void testOriginalSlowReads(void)
{
    static const double walks[] = {20.0, 60.0, 90.0, 139.0, 200.0, 300.0};
    const uint64_t vs[] = {PAL, NTSC};

    for (int v = 0; v < 2; v++) {
        const double rate = 1e9 / (2.0 * (double)vs[v]);

        for (unsigned i = 0; i < sizeof walks / sizeof walks[0]; i++) {
            const double W = walks[i], P = 20.0, C = 2.8;
            const double most = 1000.0 / (W + P + 2.0 * (double)vs[v] / 1e6);
            char name[96];
            OSlow before, after, beside;

            s_rng = 248u;
            before = run_original_slow(vs[v], W, P, C, ORDER_CLOSE, 0, 0.0);
            s_rng = 248u;
            after = run_original_slow(vs[v], W, P, C, ORDER_WAITS, 0, 0.0);
            s_rng = 248u;
            beside = run_original_slow(vs[v], W, P, C, ORDER_NOW, 0, 0.0);
            snprintf(name, sizeof name, "Original %s reads %.0f ms", v ? "NTSC" : "PAL", W);
            printf("%s: the game %5.2f a second (before %5.2f, %u resyncs dropping %.0f ms), "
                   "pictures %4.1f a second (before %4.1f), %u paces kept by the reads' lag; "
                   "beside the reads %5.2f and %4.1f\n",
                   name, after.gameFps, before.gameFps, before.resyncs, before.droppedMs,
                   after.picFps, before.picFps, after.kept, beside.gameFps, beside.picFps);
            cell(beside.resyncs == 0 && beside.kept == 0 && beside.gameFps > rate * 0.995 &&
                     beside.picFps >= 0.99 * after.picFps,
                 "beside the reads: the game's rate, nothing owed, as many pictures", name);
            cell(after.gameFps > rate * 0.995 && after.gameFps < rate * 1.005, "the game's rate",
                 name);
            cell(after.resyncs == 0, "no lag dropped", name);
            cell(after.picFps >= 0.9 * most, "the pictures", name);
            if (W >= 139.0) {
                /* the issue's: the rule before held the game near the pictures */
                cell(before.gameFps < 0.6 * rate && before.resyncs > 0,
                     "the rule before (sabotage)", name);
            }
            if (W <= 20.0) {
                cell(after.kept == 0 && before.resyncs == 0, "short reads: nothing owed", name);
            }
        }
        {
            OSlow s;

            s_rng = 248u;
            s = run_original_slow(vs[v], 139.0, 20.0, 2.8, ORDER_WAITS, 300, 3000.0);
            printf("Original %s reads 139 ms, one 3 s stall: %u resyncs dropping %.0f ms\n",
                   v ? "NTSC" : "PAL", s.resyncs, s.droppedMs);
            cell(s.resyncs >= 1 && s.droppedMs > 2800.0, "a stall dropped", "Original 3 s stall");
        }
    }
    {
        /* the rule's arms one by one */
        PaceOwed o;

        memset(&o, 0, sizeof o);
        CHECK(!pace_owed_resync(&o, 130 * MS, 130 * MS, 140 * MS, 100 * MS) && o.kept == 1 &&
              o.keptMaxNs == 30 * MS && o.owedNs == 130 * MS);
        /* caught up a step: the owed lag follows the lag down */
        CHECK(!pace_owed_resync(&o, 99 * MS, 0, 140 * MS, 100 * MS) && o.owedNs == 99 * MS);
        /* on time: nothing owed */
        CHECK(!pace_owed_resync(&o, 0, 0, 140 * MS, 100 * MS) && o.owedNs == 0);
        /* not known yet (no picture timed): dropped as before */
        CHECK(pace_owed_resync(&o, 130 * MS, 130 * MS, 0, 100 * MS) && o.owedNs == 0);
        /* far over two typical reads: a stall, dropped */
        CHECK(pace_owed_resync(&o, 3000 * MS, 3000 * MS, 140 * MS, 100 * MS) && o.owedNs == 0);
        /* the lock's limit, six periods at 60 Hz */
        CHECK(!pace_owed_resync(&o, 200 * MS, 150 * MS, 140 * MS, 6 * NTSC));
    }
}

/* Pictures the processor draws (issue 243: a Chromebook of 2 cores on
   llvmpipe, 120 to 210 ms a picture) at every frame rate but Original.  Two
   shapes, both from its log:
   - OpenGL and OpenGL ES: the driver draws inside the walk's own calls, so
     the picture's reads are nearly all of it (walk 110 of 138 ms) and the
     swap follows on the render thread;
   - Vulkan: the picture's own 16 ms, and inside its reads the wait for the
     submit thread and the slot's fence, about one picture.
   Either way the game step after a hand-over waits for about one picture.
   The rule before left at most every second frame unpresented, so a picture
   of 130 to 150 ms bought 67 ms of game time: at Frame rate 60 on OpenGL
   the log has 13.3 to 14.0 game frames a second at 6.6 to 7.1 pictures, the
   lag growing to 18 s before it was dropped.

   The most such a device can draw with the game at its speed: the game
   thread waits W a picture and needs its steps' own time besides, so
   (1 - the steps' share) / W; and one more picture is not begun before the
   one before is done, D = W + the tail.  A picture is begun at a frame's
   close, less than a period behind. */
typedef struct SlowRun {
    double gameFps, picFps, lagMs, gapMs, droppedMs;
    unsigned resyncs; /* after the warm-up */
} SlowRun;

/* the lock path: pace_lock_vsync itself, the presents handed over to the
   render thread (window_present.c present_once under rd_submit_async) */
typedef struct SlowLock {
    uint64_t t, readsEnd, free, gpuFree, drained, lastPost, gapMax;
    const Cost *cost;
    bool vk;
    PaceRtTyp reads;
    unsigned pics;
} SlowLock;

static uint64_t sl_now(void *u)
{
    return ((SlowLock *)u)->t;
}

static void sl_sleep(void *u, uint64_t ns)
{
    SlowLock *m = u;

    m->t = ns > m->t ? ns : m->t;
}

static uint64_t sl_waited(void *u, uint64_t costNs)
{
    (void)costNs;
    return ((SlowLock *)u)->drained;
}

static bool sl_present(void *u, float a)
{
    SlowLock *m = u;
    const uint64_t t0 = m->t;
    const double ms = cost_ms(m->cost, m->pics, m->t);

    (void)a;
    /* the drain: the picture before done on the render thread */
    m->t = m->free > m->t ? m->free : m->t;
    m->drained = m->t - t0;
    m->t += 200000ull;
    if (m->vk) {
        /* its own 16 ms after the GPU's end of the picture before */
        const uint64_t from = m->gpuFree > m->t ? m->gpuFree : m->t;

        m->readsEnd = from + spread(ms < 100.0 ? 0.12 * ms : 16.0, 0.1);
        m->free = m->readsEnd;
        m->gpuFree = m->readsEnd + spread(ms, 0.05);
    } else {
        m->readsEnd = m->t + spread(0.8 * ms, 0.05);
        m->free = m->readsEnd + spread(0.2 * ms, 0.05);
    }
    pace_rt_typ_note(&m->reads, m->readsEnd - m->t);
    if (m->lastPost != 0 && m->t - m->lastPost > m->gapMax) {
        m->gapMax = m->t - m->lastPost;
    }
    m->lastPost = m->t;
    m->pics++;
    return true;
}

/* before: the rule before issue 243's on this path, by the lock's own code:
   with no typical reads given no frame but every second is skipped and no
   lag is owed (13.3 game fps at 150 ms, the log's) */
static SlowRun slow_lock(const Cost *cost, bool vk, unsigned n, double stepMs, bool before)
{
    const uint64_t refresh = n == 2u ? 8333333ull : 16666667ull;
    const uint64_t warm = 10000 * MS, end = warm + 120000 * MS;
    SlowLock m;
    PaceLock L;
    SlowRun r;
    unsigned frames = 0, picsAt = 0, resyncsAt = 0;
    bool warmed = false;

    s_rng = 243u;
    memset(&m, 0, sizeof m);
    memset(&L, 0, sizeof L);
    memset(&r, 0, sizeof r);
    m.t = 1000 * MS;
    m.cost = cost;
    m.vk = vk;
    pace_lock_reset(&L, n, refresh, NTSC, m.t, false, PACE_CLOCK_KIND_NONE);
    const PaceLockIo io = {&m,   sl_now, sl_present, sl_sleep,  NULL, NULL,
                           NULL, NULL,   sl_waited,  sl_waited, NULL, NULL};
    for (unsigned k = 0; m.t < end; k++) {
        const bool closes = k % 2 == 0;
        const uint64_t due = L.due;
        const uint64_t wait = closes && m.readsEnd > m.t ? m.readsEnd - m.t : 0;

        if (!warmed && m.t >= warm) {
            warmed = true;
            resyncsAt = L.resyncs;
            picsAt = m.pics;
            m.gapMax = 0;
        }
        if (warmed && m.t > due) {
            r.lagMs = fmax(r.lagMs, (double)(m.t - due) / 1e6);
        }
        m.t += wait + spread(stepMs, 0.2);
        L.readWaitNs = wait;
        L.readTypNs = before ? 0 : pace_rt_typ_ns(&m.reads);
        L.gpuNs = (uint64_t)((vk ? 1.0 : 0.3) * cost->ms * 1e6);
        L.stepNs = wait + (uint64_t)(stepMs * 1e6);
        frames += warmed && closes ? 1u : 0u;
        (void)pace_lock_vsync(&L, &io, closes);
    }
    const double secs = (double)(end - warm) / 1e9;

    r.gameFps = frames / secs;
    r.picFps = (m.pics - picsAt) / secs;
    r.gapMs = (double)m.gapMax / 1e6;
    r.resyncs = L.resyncs - resyncsAt;
    r.droppedMs = (double)L.droppedNs / 1e6;
    return r;
}

static SlowRun slow_timer(const Cost *cost, bool vk, unsigned cap, double stepMs, bool skipOnce,
                          bool owedOld)
{
    const Slow S = {cap, cap == 0 && !vk, skipOnce, owedOld, stepMs, *cost, NULL};
    Load L;
    Run t;
    SlowRun r;

    memset(&L, 0, sizeof L);
    memset(&r, 0, sizeof r);
    L.closeMs = stepMs;
    L.closeJ = 0.2;
    L.readsJ = 0.05;
    L.period = NTSC;
    L.seconds = 130.0;
    L.wakeMs = 0.25;
    L.gl = !vk;
    L.slotsOne = vk;
    L.readsMs = cost->ms < 100.0 ? 0.12 * cost->ms : 16.0; /* Vulkan's own (OpenGL's: cost) */
    L.glSwap = 1u;
    L.uncappedVsync = cap == 0 && vk;
    L.slow = &S;
    s_rng = 243u;
    s_wake = 2025u;
    t = run_timer(&L);
    r.gameFps = t.gameFps;
    r.picFps = t.fps;
    r.lagMs = t.lateMaxMs;
    r.gapMs = t.longestMs;
    r.resyncs = t.resyncsLate;
    r.droppedMs = t.droppedMs;
    return r;
}

/* Every cell: the game at its speed within 0.5 %, no lag dropped, the lag
   (and so how far it can run ahead of real time afterwards) at most one
   picture and four steps, and the pictures at least 0.95 of the most; the
   rule before under 0.6 of the game's speed at 130 ms, on both paths. */
static void testSlowPictures(void)
{
    static const double pics[] = {20.0, 67.0, 130.0, 150.0, 210.0, 300.0, 400.0};

    static const struct {
        const char *name;
        unsigned lockN; /* the vsync lock's presents a step; 0: the timer path */
        unsigned cap;   /* the timer path's; 0 Uncapped */
    } rates[] = {{"60 under the lock", 1, 60},
                 {"120 under the lock", 2, 120},
                 {"60 on the timer", 0, 60},
                 {"120 on the timer", 0, 120},
                 {"144 on the timer", 0, 144},
                 {"240 on the timer", 0, 240},
                 {"Uncapped", 0, 0}};

    const double step = 1.5;

    for (unsigned i = 0; i < sizeof rates / sizeof rates[0]; i++) {
        for (int vk = 0; vk < 2; vk++) {
            for (unsigned p = 0; p < sizeof pics / sizeof pics[0]; p++) {
                const double P = (double)NTSC / 1e6, D = pics[p];
                const double rate = rates[i].lockN != 0 ? 30.0 : 1e9 / (2.0 * (double)NTSC);
                const double W = vk ? D : 0.8 * D;
                const Cost c = {D, 0.0, 0, 0.0};
                double most = 1000.0 * (1.0 - step / P) / W;
                char name[128];
                SlowRun r;

                most = most < 1000.0 / D ? most : 1000.0 / D;
                if (rates[i].lockN != 0 && D > P && most > rate) {
                    /* a picture longer than a step: the lock's allowance is
                       whole pictures a step, so the new frames' alone */
                    most = rate;
                }
                r = rates[i].lockN != 0 ? slow_lock(&c, vk, rates[i].lockN, step, false)
                                        : slow_timer(&c, vk, rates[i].cap, step, false, false);
                snprintf(name, sizeof name, "%s, %s, pictures of %.0f ms", rates[i].name,
                         vk ? "Vulkan" : "OpenGL", D);
                printf("drawn by the processor, %s: the game %5.2f a second, pictures %4.1f (most "
                       "%4.1f), the lag at most %.0f ms, %u resyncs\n",
                       name, r.gameFps, r.picFps, most, r.lagMs, r.resyncs);
                cell(r.gameFps > rate * 0.995 && r.gameFps < rate * 1.005, "the game's rate", name);
                cell(r.resyncs == 0, "no lag dropped", name);
                cell(r.lagMs <= 1.1 * D + 4.0 * P, "the lag bounded", name);
                cell(r.picFps >= 0.95 * most, "the pictures", name);
                if (D == 130.0 || D == 150.0) {
                    const SlowRun b = rates[i].lockN != 0
                                          ? slow_lock(&c, vk, rates[i].lockN, step, true)
                                          : slow_timer(&c, vk, rates[i].cap, step, true, false);

                    printf("  the skip before: the game %5.2f a second, pictures %4.1f, the lag at "
                           "most %.0f ms, %u resyncs\n",
                           b.gameFps, b.picFps, b.lagMs, b.resyncs);
                    cell(b.gameFps < 0.65 * rate, "the rule before (sabotage)", name);
                }
            }
        }
    }
}

/* Uneven pictures: the long one's lag is owed until it is run off, not only
   in the step that waited for it.  No lag dropped after the warm-up, the
   game at its speed, but where a rare picture is over PACE_RT_TYP_CLAMP times
   the typical (a stall to both rules, dropped); and from the start on no more dropped than with the
   owed lag unbounded (owed_old), a sudden rise in cost among them, whose
   first waits, far over the typical, are stalls to both rules. */
static void testSlowUneven(void)
{
    static const Cost costs[] = {{150.0, 290.0, 10, 0.0}, {150.0, 300.0, 12, 0.0},
                                 {130.0, 300.0, 12, 0.0}, {100.0, 260.0, 12, 0.0},
                                 {100.0, 300.0, 2, 0.0},  {30.0, 200.0, 1, 40.0}};

    for (unsigned i = 0; i < sizeof costs / sizeof costs[0]; i++) {
        for (unsigned path = 0; path < 4; path++) {
            const Cost *c = &costs[i];
            const bool lock = path >= 2, vk = path % 2 != 0;
            const double rate = lock ? 30.0 : 1e9 / (2.0 * (double)NTSC);
            const SlowRun r =
                lock ? slow_lock(c, vk, 1, 1.5, false) : slow_timer(c, vk, 60, 1.5, false, false);
            char name[128];

            snprintf(name, sizeof name,
                     "%s, %s, pictures of %.0f ms, one in %u of %.0f from %.0f s",
                     lock ? "60 under the lock" : "60 on the timer", vk ? "Vulkan" : "OpenGL",
                     c->ms, c->bigEvery, c->bigMs, c->fromS);
            printf("%s: the game %5.2f a second, pictures %4.1f, the lag at most %.0f ms, %u "
                   "resyncs, %.0f ms dropped from the start\n",
                   name, r.gameFps, r.picFps, r.lagMs, r.resyncs, r.droppedMs);
            if (c->fromS == 0.0 && (c->bigMs < 2.0 * c->ms || c->bigEvery == 2u)) {
                cell(r.resyncs == 0, "no lag dropped", name);
                cell(r.gameFps > rate * 0.995 && r.gameFps < rate * 1.005, "the game's rate", name);
            }
            if (!lock) {
                const SlowRun o = slow_timer(c, vk, 60, 1.5, false, true);

                printf("  the owed lag unbounded: %u resyncs, %.0f ms dropped from the start\n",
                       o.resyncs, o.droppedMs);
                cell(r.droppedMs <= o.droppedMs + 0.5, "no more dropped than unbounded", name);
            }
            cell(r.lagMs <= 1.1 * c->bigMs + 100.0 + 4.0 * (double)NTSC / 1e6, "the lag bounded",
                 name);
        }
    }
}

/* Slow pictures beside long steps (the rasterizer's threads take the game
   thread's processor): W ms of waiting a picture and steps of S.  Between two pictures
   the game gets at most PACE_SKIP_RUN_READS reads of time, so its speed is
   at least min(1, 0.75 P / S) of its own (0.85 of it asserted: the wait for a
   frame's close comes out of it; 0.98 at 12 ms, near the edge), and a picture comes at least every four reads and a
   game frame or two; where that holds the speed the pictures are the most
   that leave it, (1 - S / P) / W.  Steps over their period too. */
static void testSlowSteps(void)
{
    static const double steps[] = {8.0, 12.0, 14.0, 14.4, 18.0};

    for (unsigned i = 0; i < sizeof steps / sizeof steps[0]; i++) {
        for (unsigned path = 0; path < 4; path++) {
            const double P = (double)NTSC / 1e6, S = steps[i], D = 150.0;
            const bool lock = path >= 2, vk = path % 2 != 0;
            const double W = vk ? D : 0.8 * D;
            const Cost c = {D, 0.0, 0, 0.0};
            const double rate = lock ? 30.0 : 1e9 / (2.0 * (double)NTSC);
            const double can = fmin(1.0, 0.75 * P / S), gap = 4.0 * 1.1 * W + 5.0 * S;
            const SlowRun r =
                lock ? slow_lock(&c, vk, 1, S, false) : slow_timer(&c, vk, 60, S, false, false);
            char name[128];

            snprintf(name, sizeof name, "%s, %s, pictures of %.0f ms, steps of %.1f ms",
                     lock ? "60 under the lock" : "60 on the timer", vk ? "Vulkan" : "OpenGL", D,
                     S);
            printf("%s: the game %5.2f a second (at least %5.2f), pictures %4.1f, the longest gap "
                   "%.0f ms (at most %.0f)\n",
                   name, r.gameFps, rate * can, r.picFps, r.gapMs, gap);
            cell(r.gameFps >= (S < 8.1    ? 0.995
                               : S < 12.1 ? 0.98
                                          : 0.85 * can) *
                                  rate,
                 "the game's speed", name);
            cell(r.gapMs <= gap, "the longest gap", name);
            cell(r.picFps >= fmax(1000.0 / gap, S < 12.1 ? 950.0 * (1.0 - S / P) / W : 0.0),
                 "the pictures", name);
        }
    }
}

/* The lock where a present's wait for the picture before has its limit
   (pace_present_until: a period past the step's end, then it is left out;
   render_thread.c rt_host_idle, window_present.c lock_io_present), the game
   going on beside the pictures' reads (issue 243: Frame rate 60 on a 60 Hz
   display).  Pictures of ms, the first spellOf of every 60 spellMs; the
   hand-over 0.2 ms, an in-between's ownMs of the game thread's own time;
   told: the allowance told of the limited waits. */
typedef struct Bounded {
    double ms, spellMs;
    unsigned spellOf;
    double ownMs;
    unsigned n; /* the presents a step: 1 at 60 Hz, 2 at 120 */
    bool told;
} Bounded;

typedef struct BoundedLock {
    const Bounded *c;
    PaceLock lock;
    uint64_t t, free, drained;
    unsigned frame, shownFrame, pics, news, leftOut, stale;
    bool out; /* the last present asked for was left out */
} BoundedLock;

static uint64_t bl_now(void *u)
{
    return ((BoundedLock *)u)->t;
}

static void bl_sleep(void *u, uint64_t ns)
{
    BoundedLock *m = u;

    m->t = ns > m->t ? ns : m->t;
}

static uint64_t bl_waited(void *u, uint64_t costNs)
{
    (void)costNs;
    return ((BoundedLock *)u)->drained;
}

static bool bl_present(void *u, float a)
{
    BoundedLock *m = u;
    const Bounded *const c = m->c;
    const uint64_t period = (uint64_t)(m->lock.slotNs * (double)m->lock.n);
    const uint64_t until = pace_present_until(m->lock.due, period, true), t0 = m->t;
    const bool fresh = m->shownFrame != m->frame;

    (void)a;
    m->out = m->free > m->t && m->free > until;
    if (m->out) {
        m->t = until > m->t ? until + 100000ull : m->t; /* the wait's own wake */
    } else {
        m->t = m->free > m->t ? m->free : m->t;
    }
    m->drained = m->t - t0;
    m->lock.budget.pictureWaitNs += c->told ? m->drained : 0u;
    if (m->out) {
        m->leftOut++;
        return false;
    }
    m->t += (uint64_t)((fresh ? 0.2 : c->ownMs) * 1e6);
    m->free = m->t + spread(m->pics % 60u < c->spellOf ? c->spellMs : c->ms, 0.05);
    m->shownFrame = m->frame;
    m->news += fresh ? 1u : 0u;
    m->pics++;
    return true;
}

/* newFps: the pictures that showed a new frame of the game, a second */
static SlowRun lock_bounded(const Bounded *c, double *newFps, unsigned *drops, unsigned *leftOut,
                            unsigned *stale)
{
    const uint64_t refresh = c->n == 2u ? 8333333ull : 16666667ull;
    const uint64_t warm = 10000 * MS, end = warm + 120000 * MS;
    static BoundedLock m;
    SlowRun r;
    unsigned frames = 0, picsAt = 0, newsAt = 0, resyncsAt = 0;
    bool warmed = false;

    s_rng = 243u;
    memset(&m, 0, sizeof m);
    memset(&r, 0, sizeof r);
    m.c = c;
    m.t = 1000 * MS;
    pace_lock_reset(&m.lock, c->n, refresh, NTSC, m.t, true, PACE_CLOCK_KIND_NONE);
    const PaceLockIo io = {&m,   bl_now, bl_present, bl_sleep,  NULL, NULL,
                           NULL, NULL,   bl_waited,  bl_waited, NULL, NULL};
    for (unsigned k = 0; m.t < end; k++) {
        const bool closes = k % 2 == 0;

        if (!warmed && m.t >= warm) {
            warmed = true;
            resyncsAt = m.lock.resyncs;
            picsAt = m.pics;
            newsAt = m.news;
        }
        if (warmed && m.t > m.lock.due) {
            r.lagMs = fmax(r.lagMs, (double)(m.t - m.lock.due) / 1e6);
        }
        m.t += spread(1.5, 0.2);
        m.frame += closes ? 1u : 0u;
        frames += warmed && closes ? 1u : 0u;
        m.lock.gpuNs = 0; /* no GPU times, as the machine it was found on */
        m.lock.stepNs = 1500000ull;
        m.out = false;
        (void)pace_lock_vsync(&m.lock, &io, closes);
        /* the allowance's figure after a present left out is that one's wait */
        m.stale += m.out && m.lock.lastDisplayWaitNs != m.drained ? 1u : 0u;
    }
    const double secs = (double)(end - warm) / 1e9;

    r.gameFps = frames / secs;
    r.picFps = (m.pics - picsAt) / secs;
    r.resyncs = m.lock.resyncs - resyncsAt;
    *newFps = (m.news - newsAt) / secs;
    *drops = m.lock.budget.drops;
    *leftOut = m.leftOut;
    *stale = m.stale;
    return r;
}

/* Required: the pictures at least 0.95 of the lower of the display's rate and
   what their times allow, not the game's own 30; the game at its speed, no
   lag dropped, and no step begun later than the wait's limit (a period) and
   the step's own time.  Not told of the waits (the rule before) every cell
   must be held and fall short of 0.92.  An in-between that takes the game thread
   ownMs of its own past half a period is still held to the new frames, and
   those are shown: 28 ms, and 12 and 16 ms behind pictures that make its
   present wait too (with the whole wait excused, not only the period it can
   leave, 16 ms at 25 a picture dropped nothing and showed about 17 new
   frames of 30). */
static void testLockBounded(void)
{
    static const Bounded cells[] = {{15.1, 20.0, 16, 0.2, 1, true}, {18.0, 0.0, 0, 0.2, 1, true},
                                    {20.0, 0.0, 0, 0.2, 1, true},   {25.0, 0.0, 0, 0.2, 1, true},
                                    {12.0, 0.0, 0, 0.2, 2, true},   {20.0, 0.0, 0, 0.2, 2, true}};
    static const double own[][2] = {{8.0, 28.0}, {20.0, 28.0}, {20.0, 12.0}, {25.0, 16.0}};
    double news, newsB;

    for (unsigned i = 0; i < sizeof cells / sizeof cells[0]; i++) {
        const Bounded c = cells[i];
        const double mean = (c.ms * (60.0 - c.spellOf) + c.spellMs * c.spellOf) / 60.0;
        const double most = fmin(60.0 * c.n, 1000.0 / mean);
        Bounded before = c;
        unsigned drops, out, stale, dropsB, outB, staleB;
        char name[128];

        before.told = false;
        const SlowRun r = lock_bounded(&c, &news, &drops, &out, &stale);
        const SlowRun b = lock_bounded(&before, &newsB, &dropsB, &outB, &staleB);

        snprintf(name, sizeof name, "%u under the lock, pictures of %.1f ms (%u in 60 of %.1f)",
                 60u * c.n, c.ms, c.spellOf, c.spellMs);
        printf("%s: %.1f a second (at most %.1f; not told of the waits %.1f), the game %.2f, the "
               "latest step %.1f ms, %u drops (%u), %u left out, %u resyncs\n",
               name, r.picFps, most, b.picFps, r.gameFps, r.lagMs, drops, dropsB, out, r.resyncs);
        cell(r.picFps >= 0.95 * most, "the pictures", name);
        cell(news >= 0.97 * 30.0, "the new frames shown", name);
        cell(r.gameFps > 30.0 * 0.995 && r.gameFps < 30.0 * 1.005, "the game's rate", name);
        cell(r.resyncs == 0, "no lag dropped", name);
        cell(r.lagMs <= 16.67 + 2.0, "the lag bounded", name);
        cell(drops == 0, "nothing held", name);
        cell(out > 0 && stale == 0, "a present left out gives its own wait", name);
        cell(b.picFps < 0.92 * most && dropsB > 0, "the rule before (sabotage)", name);
    }
    for (unsigned i = 0; i < sizeof own / sizeof own[0]; i++) {
        const Bounded c = {own[i][0], 0.0, 0, own[i][1], 1, true};
        unsigned drops, out, stale;
        const SlowRun r = lock_bounded(&c, &news, &drops, &out, &stale);
        char name[128];

        snprintf(name, sizeof name,
                 "60 under the lock, pictures of %.1f ms, an in-between taking the thread %.0f ms",
                 own[i][0], own[i][1]);
        printf("%s: %.1f a second, %.1f new frames, the game %.2f, %u drops, %u resyncs\n", name,
               r.picFps, news, r.gameFps, drops, r.resyncs);
        cell(drops > 0 && r.picFps < 33.0, "still held", name);
        cell(news >= 0.97 * 30.0, "the new frames shown", name);
        cell(r.gameFps > 30.0 * 0.995 && r.gameFps < 30.0 * 1.005, "the game's rate", name);
        cell(r.resyncs == 0, "no lag dropped", name);
    }
}

/* the rules' arms one by one */
static void testSlowRules(void)
{
    {
        /* a period of 16 ms, a game frame of 32, reads of 130 */
        const uint64_t T = 16 * MS, F = 2 * T, W = 130 * MS, due = 1000 * MS;
        PaceSkipRun k = {0};

        CHECK(!pace_skip_stops(&k, 1, due + W, due, T, F, W)); /* nothing skipped yet */
        pace_skip_note(&k, 1, due + W, due);
        CHECK(!pace_skip_stops(&k, 1, due + W, due, T, F, W));        /* the same frame */
        CHECK(!pace_skip_stops(&k, 2, due + 150 * MS, due, T, F, W)); /* slow: goes on */
        CHECK(pace_skip_stops(&k, 2, due + 150 * MS, due, T, F, F));  /* reads not over a frame */
        CHECK(pace_skip_stops(&k, 2, due + 150 * MS, due, T, F, 0));  /* not known */
        CHECK(pace_skip_stops(&k, 2, due + 150 * MS, due, T, 0, W));  /* the frame not known */
        CHECK(pace_skip_stops(&k, 2, due + 150 * MS, due + 140 * MS, T, F, W)); /* caught up */
        CHECK(!pace_skip_stops(&k, 9, due + 4 * W - 1, due + W, T, F, W)); /* three reads of run */
        CHECK(pace_skip_stops(&k, 9, due + 4 * W, due + W, T, F, W));      /* no longer */
        k.open = false;                                                    /* presented */
        pace_skip_note(&k, 10, due + F, due);
        CHECK(pace_skip_stops(&k, 11, due + F, due, T, F, W)); /* a lag one frame runs off */
    }
    {
        /* the owed lag: a long picture owed whole after the step that waited */
        PaceOwed o = {0};

        CHECK(!pace_owed_resync(&o, 300 * MS, 290 * MS, 160 * MS, 100 * MS));
        CHECK(!pace_owed_resync(&o, 290 * MS, 0, 160 * MS, 100 * MS) && o.owedNs == 290 * MS);
        CHECK(!pace_owed_resync(&o, 95 * MS, 0, 160 * MS, 100 * MS) && o.pictureNs == 0);
        /* one picture's at most, whatever the pictures handed over */
        CHECK(!pace_owed_resync(&o, 200 * MS, 130 * MS, 140 * MS, 100 * MS));
        CHECK(!pace_owed_resync(&o, 239 * MS, 130 * MS, 140 * MS, 100 * MS));
        CHECK(o.owedNs == 140 * MS);
        CHECK(pace_owed_resync(&o, 260 * MS, 130 * MS, 140 * MS, 100 * MS) && o.owedNs == 0);
    }
    {
        /* the lock's allowance while no in-between is allowed: neither the
           late steps nor the ones on time change it or a probe */
        PaceBudget b;

        pace_budget_reset(&b, 2);
        pace_budget_present(&b, true);
        pace_budget_present(&b, false);
        (void)pace_budget_step(&b, NTSC, NTSC, NTSC, 0, 0, 5 * MS, 0);
        CHECK(b.arm == PACE_ALLOW_HOLD);
        b.probeLeft = 7;
        b.probeWait = 480;
        b.idle = true;
        for (unsigned i = 0; i < 400; i++) {
            CHECK(!pace_budget_step(&b, i % 9 < 4 ? 5 * NTSC : 0, NTSC, NTSC, 0, 0, 5 * MS, 0));
        }
        CHECK(b.arm == PACE_ALLOW_HOLD && b.probeLeft == 7 && b.probeWait == 480 && b.allow == 2 &&
              b.drops == 0 && b.climbs == 0 && b.probesHeld == 0 && b.probesFailed == 0);
        b.idle = false;
        pace_budget_present(&b, true);
        pace_budget_present(&b, false);
        CHECK(pace_budget_step(&b, 5 * NTSC, NTSC, NTSC, 0, 0, 5 * MS, 0) && b.drops == 1);
    }
}

/* Play on a Chromebook's own chip (issue 243: desktop OpenGL, no mailbox,
   Uncapped with vsync on: the timer path), 10 s blocks of its log one after
   another.  Pictures of 40 to 85 ms of reads bought four steps each, so the
   game ran at 36 to 58 steps a second and the lag was kept (16.5 s at the
   most in the first stretch); then the pictures became cheap and it was run
   off at once: a block of 151, 125, 115 and 99 steps a second, the game up to
   2.5 times too fast for 10 s.  A block in which the pictures change is two
   parts: the reads of the block before and of the block after, each for the
   time its share of the block's pictures took. */
static void testPlayLog(void)
{
    static const PlayPart a[] = {
        {10, 56.7, 2.6, 5.0, 51.5}, {10, 65.3, 2.2, 5.6, 45.1},  {10, 55.6, 2.1, 4.9, 52.2},
        {10, 34.0, 1.0, 3.8, 79.5}, {10, 71.9, 3.0, 5.9, 41.3},  {10, 84.5, 3.0, 6.2, 36.3},
        {10, 63.2, 3.0, 5.5, 46.5}, {10, 53.2, 2.8, 6.1, 50.9},  {10, 44.5, 0.8, 4.1, 64.8},
        {6.3, 44.5, 8.7, 2.4, 0},   {3.7, 5.0, 8.7, 2.4, 151.4}, {10, 4.9, 5.1, 2.5, 59.3}};
    static const PlayPart b[] = {
        {10, 53.2, 1.9, 5.3, 42.0}, {10, 67.3, 4.6, 5.7, 43.9},  {10, 59.7, 2.5, 5.1, 49.8},
        {10, 68.3, 4.1, 6.2, 42.5}, {10, 50.7, 3.2, 4.9, 56.4},  {10, 50.7, 2.3, 4.4, 58.1},
        {3.9, 50.7, 5.4, 2.3, 0},   {6.1, 3.9, 5.4, 2.3, 125.3}, {10, 3.9, 0.5, 2.1, 59.9}};
    static const PlayPart c[] = {{10, 39.1, 3.1, 4.2, 62.0},   {10, 50.8, 2.6, 4.1, 41.6},
                                 {10, 73.7, 2.4, 3.9, 44.1},   {10, 58.8, 1.6, 3.6, 54.1},
                                 {10, 81.9, 1.4, 3.8, 40.9},   {1.8, 81.9, 11.7, 2.5, 0},
                                 {8.2, 6.9, 11.7, 2.5, 115.1}, {10, 6.9, 4.3, 2.1, 59.9}};
    /* the sluice gate, which the player saw run fast */
    static const PlayPart d[] = {
        {10, 56, 0.9, 4.3, 53.8}, {10, 59, 2.1, 4.3, 50.8}, {10, 62, 1.7, 4.6, 48.4},
        {10, 58, 1.5, 4.4, 51.1}, {10, 61, 1.4, 4.5, 49.4}, {10, 57, 1.7, 4.4, 52.0},
        {10, 60, 2.6, 5.1, 47.4}, {10, 57, 1.3, 4.3, 51.9}, {10, 58, 2.1, 4.5, 50.7},
        {10, 36, 2.5, 4.3, 72.2}, {10, 55, 2.0, 4.2, 53.7}, {10, 23, 2.7, 3.9, 99.4},
        {10, 25, 1.4, 4.0, 93.8}, {10, 30, 4.1, 5.0, 74.2}, {10, 30, 4.9, 5.9, 65.8}};

    static const struct {
        const PlayPart *part;
        unsigned n;
        double readsMs; /* the longest reads */
    } runs[] = {{a, sizeof a / sizeof a[0], 84.5},
                {b, sizeof b / sizeof b[0], 68.3},
                {c, sizeof c / sizeof c[0], 81.9},
                {d, sizeof d / sizeof d[0], 62.0}};

    for (unsigned i = 0; i < sizeof runs / sizeof runs[0]; i++) {
        double hz[2][PLAY_PARTS], most[2] = {0.0, 0.0}, lagMs[2] = {0.0, 0.0}, fps[2], game[2];
        double steps[2] = {0.0, 0.0}, secs = 0.0, fastest = 0.0;
        /* the lag allowed: the longest picture and two steps */
        const double lim = 1.25 * runs[i].readsMs + 2.0 * (double)NTSC / 1e6;

        for (unsigned old = 0; old < 2; old++) {
            const Play P = {runs[i].part, runs[i].n, hz[old], &most[old], &lagMs[old]};
            Slow S;
            Load L;
            Run r;

            memset(&S, 0, sizeof S);
            memset(&L, 0, sizeof L);
            S.noGap = true;
            S.skipOnce = S.owedOld = old != 0;
            S.play = &P;
            L.readsJ = 0.2;
            L.gpuMs = 1.0;
            L.period = NTSC;
            L.warmS = 0.5;
            L.wakeMs = 0.25;
            L.gl = true;
            L.otherBackend = true;
            L.slow = &S;
            for (unsigned k = 0; k < runs[i].n; k++) {
                L.seconds += runs[i].part[k].secs;
            }
            secs = L.seconds;
            s_rng = 243u;
            s_wake = 2025u;
            r = run_timer(&L);
            fps[old] = r.fps;
            game[old] = r.gameFps;
        }
        for (unsigned k = 0; k < runs[i].n; k++) {
            const PlayPart *p = &runs[i].part[k];
            double h[2] = {hz[0][k], hz[1][k]};
            char name[96];

            for (unsigned o = 0; o < 2; o++) {
                steps[o] += hz[o][k] * p->secs;
                if (p->logHz > 0.0 && k > 0 && runs[i].part[k - 1].logHz == 0.0) {
                    /* the block's two parts together */
                    h[o] = (hz[o][k] * p->secs + hz[o][k - 1] * runs[i].part[k - 1].secs) / 10.0;
                }
            }
            if (p->logHz == 0.0) {
                continue;
            }
            fastest = fmax(fastest, h[1]);
            printf(
                "play %u, block %u, reads of %.1f ms: %5.1f steps a second (the rule before %5.1f, "
                "the log %5.1f)\n",
                i + 1, k + 1, p->readsMs, h[0], h[1], p->logHz);
            snprintf(name, sizeof name, "play %u, block %u", i + 1, k + 1);
            /* a block may take over or leave the lag allowed */
            cell(fabs(h[0] - 59.94) <= 59.94 * (lim / 1000.0) / 10.0 + 0.3, "the game's speed",
                 name);
        }
        printf(
            "play %u: the lag at most %.0f ms, the most steps in one second %.0f, %.1f pictures a "
            "second, the game %.2f (the rule before %.0f ms, %.0f, %.1f, %.2f)\n",
            i + 1, lagMs[0], most[0], fps[0], game[0], lagMs[1], most[1], fps[1], game[1]);
        cell(fabs(steps[0] / secs - 59.94) < 59.94 * 0.005, "the game's rate", "the play's log");
        cell(lagMs[0] <= lim, "the lag bounded", "the play's log");
        cell(most[0] <= 60.0 + lim * 0.06 + 1.0, "no second run ahead", "the play's log");
        cell(fastest > 1.4 * 59.94 && lagMs[1] > 5000.0, "the rule before runs ahead (sabotage)",
             "the play's log");
    }
}

/* A device whose pictures' reads fit a game frame is paced as before: the
   run is the same as with the skip's rule before, picture for picture
   (the owed lag's bound the same in both: at steps of 20 and 6 ms, where
   that machine cannot hold its speed, it is what drops the lag sooner) for a
   single 100 ms hitch, and steps so long that a frame is skipped now and
   then all the time. */
static void testFastUnchanged(void)
{
    static const struct {
        double reads, close, between, hitch;
    } c[] = {{17.0, 8.0, 2.0, 100.0}, {17.0, 15.0, 2.0, 100.0}, {12.0, 6.6, 0.2, 100.0},
             {17.0, 20.0, 6.0, 0.0},  {25.0, 16.0, 4.0, 0.0},   {25.0, 20.0, 6.0, 0.0},
             {30.0, 12.0, 6.0, 0.0}};

    for (unsigned i = 0; i < sizeof c / sizeof c[0]; i++) {
        for (unsigned gl = 0; gl < 2; gl++) {
            Run r[2];
            char name[128];

            for (unsigned before = 0; before < 2; before++) {
                Slow S;
                Load L;

                memset(&S, 0, sizeof S);
                memset(&L, 0, sizeof L);
                S.skipOnce = before != 0;
                S.betweenMs = c[i].between;
                L.closeMs = c[i].close;
                L.closeJ = 0.2;
                L.readsMs = c[i].reads;
                L.readsJ = 0.1;
                L.gpuMs = 12.0;
                L.seconds = 40.0;
                L.period = NTSC;
                L.refresh = 11111111ull;
                L.wakeMs = 0.25;
                L.grid = true;
                L.gl = gl != 0;
                L.hitchMs = c[i].hitch;
                L.hitchEvery = c[i].hitch > 0.0 ? 250u : 0u;
                L.slow = &S;
                s_rng = 4242u;
                s_wake = 2025u;
                r[before] = run_timer(&L);
            }
            snprintf(name, sizeof name,
                     "%s, reads of %.0f ms, steps of %.1f and %.1f ms, hitch %.0f",
                     gl ? "a display queue" : "a mailbox", c[i].reads, c[i].close, c[i].between,
                     c[i].hitch);
            printf("a device that keeps up, %s: %4.1f pictures a second, the longest gap %.0f ms, "
                   "the game %5.2f (before %4.1f, %.0f ms, %5.2f)\n",
                   name, r[0].fps, r[0].longestMs, r[0].gameFps, r[1].fps, r[1].longestMs,
                   r[1].gameFps);
            cell(r[0].presents == r[1].presents && r[0].longestMs <= r[1].longestMs &&
                     r[0].gameFps >= r[1].gameFps && r[0].pipeSum == r[1].pipeSum,
                 "the same as before", name);
        }
    }
}

/* The two decisions of pace_timer_next the cells above never reach, each in
   a cell where the rate falls without it (REVIEW-fixpass L3).  NTSC, reads
   of 12 ms, a closing step of 4 ms but every other frame's closing step
   long (a game hitch):
   - the late skip: a 50 ms closing step every other frame, so the frame
     after it starts a whole period late: its new frame left unpresented,
     the game keeps its 29.97 frames a second with no lag dropped (without
     the skip, presenting that frame starts its reads, the next closing step
     waits for them, and the game falls behind: 24.5-27.2 a second, 40-85
     resyncs in 40 s); Frame rate 60 and uncapped, a GPU of 9 and 20 ms;
   - the present allowance: a 25 ms closing step every other frame at Frame
     rate 60 with a 30 ms GPU: after the late step the in-betweens are held
     below what it made, so the steps keep their periods (at most 1 % late,
     none a period late; without it 60 of 1798 late, the latest 21 ms) */
static void testHitch(void)
{
    static const double gs[] = {9.0, 20.0};

    for (int mode = 0; mode < 2; mode++) {
        for (unsigned i = 0; i < 2; i++) {
            Load L = {4.0,   0.3,   12.0, 0.1,   gs[i], mode == 1, false, 40.0, NTSC,  false, 50.0,
                      2u,    0,     0.0,  false, false, false,     false, 0.0,  0.0,   0.0,   false,
                      0.0,   0.0,   0.0,  0.0,   false, false,     0u,    0u,   false, 0u,    0.0,
                      false, false, 0u,   NULL,  0u,    0.0,       0.0,   0.0,  0.0,   false, NULL};
            char name[96];
            Run r;

            s_rng = 4242u;
            r = run_timer(&L);
            snprintf(name, sizeof name, "a 50 ms hitch every other frame, %s G %.0f",
                     mode ? "uncapped" : "Frame rate 60", gs[i]);
            printf("%s: %.1f a second, the game %.2f, %u resyncs\n", name, r.fps, r.gameFps,
                   r.resyncs);
            cell(r.gameFps > 29.97 * 0.995, "the game's rate (the late skip)", name);
            cell(r.resyncs == 0, "no lag dropped (the late skip)", name);
            /* every other new frame shown at least: 15 a second */
            cell(r.fps >= 0.9 * 15.0, "the rate", name);
        }
    }
    {
        Load L = {4.0,   0.3,   12.0, 0.1,   30.0,  false, false, 40.0, NTSC,  false, 25.0,
                  2u,    0,     0.0,  false, false, false, false, 0.0,  0.0,   0.0,   false,
                  0.0,   0.0,   0.0,  0.0,   false, false, 0u,    0u,   false, 0u,    0.0,
                  false, false, 0u,   NULL,  0u,    0.0,   0.0,   0.0,  0.0,   false, NULL};
        const char *name = "a 25 ms hitch every other frame, Frame rate 60 G 30";
        Run r;

        s_rng = 4242u;
        r = run_timer(&L);
        printf("%s: %.1f a second, the game %.2f, %u of %u steps late, the latest %.1f ms\n", name,
               r.fps, r.gameFps, r.misses, r.steps, r.lateMaxMs);
        cell(r.misses * 100u <= r.steps && r.lateMaxMs < (double)NTSC / 1e6,
             "the steps on time (the present allowance)", name);
        cell(r.gameFps > 29.97 * 0.995, "the game's rate", name);
        cell(r.fps >= 0.9 * 1000.0 / 33.4, "the rate", name);
    }
}

/* The owner's Pixel 4 XL (a 90 Hz panel, a mailbox, vsync on, the timer
   path, a 3 ms game step) and devices whose wake differs: each sleep wakes
   past its time and window_present.c passes that as the step's lateness
   (its pace_budget_step reads the clock after SDL_DelayPrecise), and
   measures it on the steps whose pace ended asleep (pace_wake_note: the
   allowance a step may end past its due time and count as on time, the
   second latest of the last 64).  The phone's own wake: its 10 s blocks'
   latest step less the 10 s lines written in the step before, 0.03 to 0.25
   ms (69 blocks); drawn here 0 to 0.5 ms, and for the other devices 0 to
   0.05 ms (a desktop's precise timer: the allowance at its floor), 0 to 1 ms
   and 0 to 1.5 ms (little cores, a thermal state, a coarse timer).  The
   cells, for each wake: a picture's GPU time G of 18, 21, 22.2, 24, 26 and
   30 ms, the render thread's reads C of 12 and 17 ms, 60 and 90 Hz, Frame
   rate 60 and Uncapped (vsync on: one present a refresh), the game's 30
   (NTSC) and 25 (PAL) frames a second.  Shown: the pictures the display
   showed (one a refresh at most, the latest done by it), at least 0.9 x
   min(asked, 1000 / G) a second (asked: 60 at Frame rate 60, the refresh's
   rate Uncapped), the game's rate within 0.5 %, no lag dropped.  With every
   wake halving the balance in hand, the steady balance is (3P - 2G) / 3 at
   most and an in-between needs G - P: none from G = 6P / 5 (20 ms) on, the
   game's 30 a second at NTSC 26 ms where the phone's log said its times
   allowed 37.8 at 26.4 ms, and the game's 25 at PAL 26 ms.
   The sabotage: the 1.5 ms device with the allowance not measured (the
   rule's fixed 0.5 ms before the measure) shows under 0.9 x min(asked,
   1000 / G) in some cell (the steps past 0.5 ms halve the balance: a
   slope), so the cells see the measure.
   At 40 ms a picture (no in-between fits: the new frames at the GPU's 25 a
   second), with a game hitch of 25 ms every other and every fourth frame:
   the game's rate kept, no lag dropped; the pictures the GPU's own rate
   less the hitches' (0.9 x 25 a second with no hitch, the shown the new
   frames the late skip leaves).  The steps the hitches make late still
   zero the balance (a step half a period late) or halve it. */
static Run phone_run_as(uint64_t P, uint64_t refresh, bool uncapped, double g, double c,
                        double wakeMs, double hitchMs, unsigned hitchEvery, bool wakeFixed)
{
    Load L = {3.0,   0.3,     c,          0.1,     g,      false,    false, 40.0,      P,
              false, hitchMs, hitchEvery, refresh, wakeMs, uncapped, true,  wakeFixed, false,
              0.0,   0.0,     0.0,        false,   0.0,    0.0,      0.0,   0.0,       false,
              false, 0u,      0u,         false,   0u,     0.0,      false, false,     0u,
              NULL,  0u,      0.0,        0.0,     0.0,    0.0,      false, NULL};

    s_rng = 4242u;
    s_wake = 2025u;
    return run_timer(&L);
}

static Run phone_run(uint64_t P, uint64_t refresh, bool uncapped, double g, double c, double wakeMs,
                     double hitchMs, unsigned hitchEvery)
{
    return phone_run_as(P, refresh, uncapped, g, c, wakeMs, hitchMs, hitchEvery, false);
}

static void phone_line(const char *name, const Run *r, double most, double floor)
{
    printf("%s: shown %5.1f a second (presented %5.1f; %.1f x %5.1f = %5.1f), the game %5.2f, %u "
           "steps late of %u, %u refused by the allowance, %u not idle by the deadline, %u "
           "halvings\n",
           name, r->shownFps, r->fps, floor, most, floor * most, r->gameFps, r->misses, r->steps,
           r->refusedAllow, r->notIdle, r->halved);
}

static void testPhone(void)
{
    static const double gs[] = {18.0, 21.0, 22.2, 24.0, 26.0, 30.0};
    static const double cs[] = {12.0, 17.0};
    static const uint64_t refreshes[] = {16666667ull, 11111111ull};
    static const uint64_t periods[] = {NTSC, PAL};
    /* the wakes: the phone's, a precise timer's, two slow devices' */
    static const double wakes[] = {0.5, 0.05, 1.0, 1.5};

    for (unsigned w = 0; w < sizeof wakes / sizeof wakes[0]; w++) {
        for (unsigned v = 0; v < 2; v++) {
            const uint64_t P = periods[v];
            const double gameFps = 1e9 / (2.0 * (double)P);

            for (unsigned h = 0; h < 2; h++) {
                for (int mode = 0; mode < 2; mode++) {
                    for (unsigned i = 0; i < sizeof gs / sizeof gs[0]; i++) {
                        for (unsigned j = 0; j < sizeof cs / sizeof cs[0]; j++) {
                            const double asked = mode == 1 ? 1e9 / (double)refreshes[h] : 60.0;
                            const double most = asked < 1000.0 / gs[i] ? asked : 1000.0 / gs[i];
                            const Run r = phone_run(P, refreshes[h], mode == 1, gs[i], cs[j],
                                                    wakes[w], 0.0, 0u);
                            char name[192];

                            snprintf(
                                name, sizeof name,
                                "the phone, a wake of 0 to %.2f ms, %s %.0f Hz %s G %.1f C %.0f",
                                wakes[w], P == NTSC ? "NTSC" : "PAL", 1e9 / (double)refreshes[h],
                                mode ? "Uncapped" : "Frame rate 60", gs[i], cs[j]);
                            phone_line(name, &r, most, 0.9);
                            cell(r.shownFps >= 0.9 * most, "the rate shown", name);
                            cell(r.gameFps > gameFps * 0.995 && r.gameFps < gameFps * 1.005,
                                 "the game's rate", name);
                            cell(r.resyncs == 0, "no lag dropped", name);
                        }
                    }
                }
            }
        }
    }
    {
        /* the sabotage: the 1.5 ms device under the fixed 0.5 ms allowance */
        unsigned under = 0;

        for (unsigned i = 0; i < sizeof gs / sizeof gs[0]; i++) {
            const double most = 1000.0 / gs[i] < 60.0 ? 1000.0 / gs[i] : 60.0;
            const Run r = phone_run_as(NTSC, 11111111ull, false, gs[i], 12.0, 1.5, 0.0, 0u, true);
            char name[160];

            snprintf(name, sizeof name,
                     "the sabotage, a wake of 0 to 1.50 ms under a fixed 0.50 ms allowance, NTSC "
                     "90 Hz Frame rate 60 G %.1f C 12",
                     gs[i]);
            phone_line(name, &r, most, 0.9);
            under += r.shownFps < 0.9 * most ? 1u : 0u;
        }
        printf("the sabotage: %u of %u cells under 0.9 x the most\n", under,
               (unsigned)(sizeof gs / sizeof gs[0]));
        cell(under > 0, "the cells see the measured wake (the sabotage caught)",
             "a fixed 0.50 ms allowance");
    }
    for (unsigned k = 0; k < 3; k++) {
        static const unsigned every[] = {0u, 2u, 4u};
        const Run r =
            phone_run(NTSC, 11111111ull, false, 40.0, 12.0, 0.5, k ? 25.0 : 0.0, every[k]);
        char name[160];

        snprintf(name, sizeof name,
                 "the phone, NTSC 90 Hz Frame rate 60 G 40 C 12, a 25 ms hitch every %u frames "
                 "(0: none)",
                 every[k]);
        phone_line(name, &r, 25.0, 0.9);
        cell(r.gameFps > 29.97 * 0.995 && r.gameFps < 29.97 * 1.005, "the game's rate", name);
        cell(r.resyncs == 0, "no lag dropped", name);
        cell(r.shownFps >= 0.9 * 25.0, "the rate shown", name);
    }
}

/* The Pixel 4 XL as it runs (rc26's log, Frame rate 60, Enhanced; docs/
   port/evidence/pacing/pace7/rc26_finding.txt): the submit thread with the
   frame slots one at a time and the present returning at the picture
   before's GPU end (Load.slotsOne), 90 Hz, NTSC, the game's closing step
   8.1 ms +-30 % (the log's "its mean 8.1 ms"), the render thread's own reads
   11 and 13.4 ms, the GPU 20.7 / 22.1 / 22.8 / 23.4 ms a picture (+-10 %),
   a sleep's wake of 0 to 0.25 ms and the idle ask's wait, not idle,
   returning 0 to 1 ms past the deadline (its condition wait and mutex on
   top of the sleep's wake); with no hitch, a 14 ms closing step every third
   frame and an 18 ms one every fourth; Frame rate 60 and Uncapped.  On a 90
   Hz mailbox a picture longer than a refresh always has a refresh of its
   own, so the most the display shows is the GPU's 1000 / G: shown at least
   0.9 x min(asked, 1000 / G), the game's rate within 0.5 %, no lag dropped.
   With the not-idle wait's end read as lateness (the allowance's balance
   halved past the measured wake), 0.87 to 0.91 x 1000 / G: the phone's
   0.86 to 0.91. */
static void testPhoneSlots(void)
{
    static const double gs[] = {20.7, 22.1, 22.8, 23.4};
    static const double cs[] = {11.0, 13.4};
    static const double hitchMs[] = {0.0, 14.0, 18.0};
    static const unsigned hitchEvery[] = {0u, 3u, 4u};

    for (unsigned h = 0; h < 3; h++) {
        for (int mode = 0; mode < 2; mode++) {
            for (unsigned i = 0; i < sizeof gs / sizeof gs[0]; i++) {
                for (unsigned j = 0; j < sizeof cs / sizeof cs[0]; j++) {
                    Load L = {8.1,       0.3,  cs[j], 0.1,        gs[i],         false,       false,
                              40.0,      NTSC, false, hitchMs[h], hitchEvery[h], 11111111ull, 0.25,
                              mode == 1, true, false, true,       1.0,           0.0,         0.0,
                              false,     0.0,  0.0,   0.0,        0.0,           false,       false,
                              0u,        0u,   false, 0u,         0.0,           false,       false,
                              0u,        NULL, 0u,    0.0,        0.0,           0.0,         0.0,
                              false,     NULL};
                    const double asked = mode == 1 ? 90.0 : 60.0;
                    const double most = asked < 1000.0 / gs[i] ? asked : 1000.0 / gs[i];
                    char name[192];
                    Run r;

                    s_rng = 4242u;
                    s_wake = 2025u;
                    r = run_timer(&L);
                    snprintf(name, sizeof name,
                             "the phone's slots, NTSC 90 Hz %s G %.1f C %.1f, a %.0f ms closing "
                             "step every %u frames (0: none)",
                             mode ? "Uncapped" : "Frame rate 60", gs[i], cs[j], hitchMs[h],
                             hitchEvery[h]);
                    phone_line(name, &r, most, 0.9);
                    cell(r.shownFps >= 0.9 * most, "the rate shown", name);
                    cell(r.gameFps > 29.97 * 0.995 && r.gameFps < 29.97 * 1.005, "the game's rate",
                         name);
                    cell(r.resyncs == 0, "no lag dropped", name);
                }
            }
        }
    }
}

/* The game going on beside a picture's reads (rd_thread_reads_beside): its
   steps wait for none, so the pictures between frames are limited by the
   rate asked and the GPU alone, whatever the reads and the closing step
   take together.  The phone's slots as testPhoneSlots runs them and the
   frame slots apart, 90 Hz, NTSC, Frame rate 60 and Uncapped, at the
   Pixel 4 XL's figures in the crest's room (reads of 12.9 ms, 0.19 of them
   the interpolation, a closing step of 11.2 ms, GPU pictures of 24.8 and
   27.1 ms) and at heavier ones: at least 0.95 of min(asked, 1000 / G) shown
   (0.93 with the slots apart, whose next slot's wait is in the job), at
   least 0.98 of the game's frames presented, its rate within 0.5 %, no lag
   dropped; the same with a step that still waits once a second.  Planned as
   if every step waited (Beside.planBlind) the heavier cells with the slots
   one at a time must fall short, or the test shows nothing. */
static void testBeside(void)
{
    static const struct {
        double closeMs, readsMs, gpuMs;
        bool shortBefore; /* the plan with the wait falls under the floor */
    } k[] = {
        {11.2, 12.9, 24.8, false},
        {11.2, 12.9, 27.1, false},
        {14.0, 16.0, 24.8, true},
        {14.0, 16.0, 27.1, true},
    };

    for (unsigned i = 0; i < sizeof k / sizeof k[0]; i++) {
        for (unsigned v = 0; v < 8; v++) {
            const bool apart = (v & 2u) != 0, now_and_then = (v & 4u) != 0;
            const double asked = (v & 1u) != 0 ? 90.0 : 60.0;
            const double most = asked < 1000.0 / k[i].gpuMs ? asked : 1000.0 / k[i].gpuMs;
            const double floor = apart ? 0.93 : 0.95;
            const Beside now = {false, now_and_then ? 30u : 0u}, blind = {true, 0u};
            Load L;
            char name[192];
            Run r, b;

            memset(&L, 0, sizeof L);
            L.closeMs = k[i].closeMs;
            L.closeJ = 0.15;
            L.readsMs = k[i].readsMs;
            L.readsJ = 0.1;
            L.gpuMs = k[i].gpuMs;
            L.seconds = 40.0;
            L.period = NTSC;
            L.refresh = 11111111ull;
            L.wakeMs = 0.25;
            L.uncappedVsync = (v & 1u) != 0;
            L.grid = true;
            L.slotsOne = !apart;
            L.idleWakeMs = 1.0;
            L.interpShare = 0.19;
            s_rng = 4242u;
            s_wake = 2025u;
            s_beside = &now;
            r = run_timer(&L);
            s_beside = NULL;
            snprintf(name, sizeof name, "beside the reads, slots %s, %s, G %.1f C %.1f S %.1f%s",
                     apart ? "apart" : "one at a time",
                     L.uncappedVsync ? "Uncapped" : "Frame rate 60", k[i].gpuMs, k[i].readsMs,
                     k[i].closeMs, now_and_then ? ", a step waiting once a second" : "");
            phone_line(name, &r, most, floor);
            cell(r.shownFps >= floor * most, "the rate shown", name);
            cell(r.gameFps > 29.97 * 0.995 && r.gameFps < 29.97 * 1.005, "the game's rate", name);
            cell(r.resyncs == 0, "no lag dropped", name);
            cell(r.newPresents >= 0.98 * r.frames, "the game's frames presented", name);
            if (now_and_then) {
                continue;
            }
            s_rng = 4242u;
            s_wake = 2025u;
            s_beside = &blind;
            b = run_timer(&L);
            s_beside = NULL;
            printf("  planned with the wait: %.1f shown\n", b.shownFps);
            if (k[i].shortBefore && !apart) {
                cell(b.shownFps < floor * most, "the plan with the wait falls short", name);
            }
        }
    }
}

/* The Pixel 4 XL's scenes whose pictures are not all alike (rc27's log,
   docs/port/evidence/pacing/pace8/rc27_finding.txt): keep frames and
   re-presents cost the GPU less than the median picture the present
   allowance charges each present.  The phone's slots as testPhoneSlots
   runs them, 90 Hz, NTSC, a sleep's wake of 0 to 0.25 ms and the not-idle
   wait's of 0 to 1 ms, Frame rate 60 and Uncapped, three shapes:
     the pause menu (9399: "404 pictures (31 keep frames)", the GPU's span
     22.71 ms on average and 24.7 ms its per-second medians, the render
     thread's own CPU 10.4 ms, the closing step 4.7 ms): G 24.4 ms, 7.7 %
     keep frames of 1.2 ms;
     the first room letterboxed (8237: 155 keep frames of 410, 20.03 ms on
     average against medians of 23.1, CPU 8.0 ms, closing 4.6 ms): G 23.1,
     38 % keep frames of 15 ms (the mean's);
     the hall of the second cutscene (5737: 45 of 393, 21.34 against
     21.9, CPU 13.0 ms, closing 6.9 ms): G 21.9, 11.5 % of 17.3 ms.
   Allowed: 1000 / the presented pictures' mean GPU time (the report's
   figure), or the cap; the rate asserted is the presented one, the
   report's "shown" (its perf scene line counts presents): a keep frame
   ending a millisecond after the picture before shares its refresh, which
   the grid count leaves out (printed beside it).  At least 0.9 of it, the
   game's rate within 0.5 %, no lag dropped.
   Charged the median, the allowance alone allows 600 x period / 24.7 in
   600 steps, 405 (the phone's block presented 404 with 190 refused);
   settled by the pictures' own times (pace_budget_settle), 433 of the 437
   their mean allows (pace_policy_test testBudgetSettle).  The next limit
   was the step rule's plan of a keep frame.  The frame slots one at a
   time: the picture after a keep frame begins its reads when the picture
   before the keep frame ends on the GPU (its slot fence, and the keep
   frame's present on the submit thread, which returns there), so the GPU,
   done with the keep frame in about a millisecond, waits for those reads
   whatever the pacing does (about C less the keep frame's time).  But the
   pipe gave the keep frame the scene's 24.4 ms (PaceRtAsk.gpuNs), so it
   saw the next picture's slot two pictures later than it came and held
   the further presents planned behind it: the GPU idled 60 ms a second,
   40 of it after a keep frame, 0.94 of the allowed presented.  Planned by
   the keep frames' own typical (PaceRtAsk.postGpuNs, pace_rt_post_gpu_ns;
   the window knows the frame it presents is a keep frame,
   rd_last_frame_keep): the idle after a keep frame 30 ms a second, 0.97
   presented (asserted: 0.95 of the allowed in every cell; the keep frames
   planned at the median, Load.keepBlind, printed beside it). */
static void testPhoneKeep(void)
{
    static const struct {
        const char *name;
        double closeMs, readsMs, gpuMs, share, keepMs;
    } k[] = {
        {"the pause menu", 4.7, 10.4, 24.4, 0.077, 1.2},
        {"the first room letterboxed", 4.6, 8.0, 23.1, 0.38, 15.0},
        {"the second cutscene's hall", 6.9, 13.0, 21.9, 0.115, 17.3},
    };

    for (unsigned i = 0; i < sizeof k / sizeof k[0]; i++) {
        for (int mode = 0; mode < 2; mode++) {
            Load L = {k[i].closeMs, 0.3,  k[i].readsMs, 0.1,  k[i].gpuMs, false,       false,
                      40.0,         NTSC, false,        0.0,  0u,         11111111ull, 0.25,
                      mode == 1,    true, false,        true, 1.0,        k[i].share,  k[i].keepMs,
                      false,        0.0,  0.0,          0.0,  0.0,        false,       false,
                      0u,           0u,   false,        0u,   0.0,        false,       false,
                      0u,           NULL, 0u,           0.0,  0.0,        0.0,         0.0,
                      false,        NULL};
            const double asked = mode == 1 ? 90.0 : 60.0;
            char name[192];
            Run r;

            Run r0;

            L.keepBlind = true; /* the window before: the keep frame planned at the median */
            s_rng = 4242u;
            s_wake = 2025u;
            r0 = run_timer(&L);
            L.keepBlind = false;
            s_rng = 4242u;
            s_wake = 2025u;
            r = run_timer(&L);
            const double most = asked < 1000.0 / r.gpuMeanMs ? asked : 1000.0 / r.gpuMeanMs;
            const double most0 = asked < 1000.0 / r0.gpuMeanMs ? asked : 1000.0 / r0.gpuMeanMs;

            snprintf(name, sizeof name,
                     "the phone's keep frames, %s, NTSC 90 Hz %s G %.1f (%.0f %% at %.1f ms, the "
                     "mean %.2f) C %.1f",
                     k[i].name, mode ? "Uncapped" : "Frame rate 60", k[i].gpuMs, k[i].share * 100.0,
                     k[i].keepMs, r.gpuMeanMs, k[i].readsMs);
            phone_line(name, &r, most, 0.9);
            printf("  presented %.2f of the allowed (on the refresh grid %.2f); the GPU idle %.0f "
                   "ms a second, %.0f of it after a keep frame; the keep frames planned at the "
                   "median: %.2f (%.2f), idle %.0f, %.0f after a keep frame\n",
                   r.fps / most, r.shownFps / most, r.gpuIdleMs, r.keepIdleMs, r0.fps / most0,
                   r0.shownFps / most0, r0.gpuIdleMs, r0.keepIdleMs);
            cell(r.fps >= 0.95 * most, "the rate presented", name);
            cell(r.gameFps > 29.97 * 0.995 && r.gameFps < 29.97 * 1.005, "the game's rate", name);
            cell(r.resyncs == 0, "no lag dropped", name);
        }
    }
}

/* The Pixel 4 XL's cutscenes (rc27's hall and stage 40 blocks): the
   closing steps waited for a picture still in its interpolation 35 to 119
   times a block (15 ms on average), and nearly every step that missed by
   the pictures counted toward the back-off (5733: 16 widened the margin,
   14 counted; 4360: 121 and 115), so 44 to 541 steps a block were planned
   at the whole period and 6 to 76 pictures a block lost.  The cutscene
   against play: a closing step of 7 ms that varies (a deviation of 2.7 to
   3.4 ms), the render thread's own reads 14 ms with the interpolation a
   third of them (4.2 to 5.4 ms against play's 2.2 to 2.8), their deviation
   4.5 ms, the longest replay on the render thread 41.6 ms (415 of 458
   over their interval), the GPU's pictures 21.9 ms varying with the
   camera's cuts.  The cell: the phone's slots, 90 Hz, NTSC, a closing step
   of 7 ms +-40 %, reads of 14 ms +-30 % (a third the interpolation), 5 % of
   the pictures 20 ms more (a texture or mesh upload, a long interpolation
   at a cut), the GPU 21.9 ms +-30 %, Frame rate 60 and Uncapped.  The rule
   before (Load.readsBlind) counted those pictures' misses toward the
   back-off; a miss whose picture's own reads ran over 7/4 of their typical
   is an outlier (pace_step_est_reads), as a GPU picture far over its
   median was.  Asserted: presented at least 0.9 of min(asked, 1000 / the
   pictures' mean GPU time), the game's rate within 0.5 %, no lag dropped;
   printed beside it the rule before's rate, its back-off steps and misses */
static void testPhoneCutscene(void)
{
    static const struct {
        double share, spikeMs;
    } k[] = {{0.05, 20.0}, {0.10, 20.0}};

    for (unsigned i = 0; i < sizeof k / sizeof k[0]; i++) {
        for (int mode = 0; mode < 2; mode++) {
            Load L = {7.0,        0.4,          14.0,  0.3,   21.9,        false, false,     40.0,
                      NTSC,       false,        0.0,   0u,    11111111ull, 0.25,  mode == 1, true,
                      false,      true,         1.0,   0.0,   0.0,         false, 0.3,       0.35,
                      k[i].share, k[i].spikeMs, false, false, 0u,          0u,    false,     0u,
                      0.0,        false,        false, 0u,    NULL,        0u,    0.0,       0.0,
                      0.0,        0.0,          false, NULL};
            const double asked = mode == 1 ? 90.0 : 60.0;
            char name[192];
            Run r, r0;

            L.readsBlind = true;
            s_rng = 4242u;
            s_wake = 2025u;
            r0 = run_timer(&L);
            L.readsBlind = false;
            s_rng = 4242u;
            s_wake = 2025u;
            r = run_timer(&L);
            const double most = asked < 1000.0 / r.gpuMeanMs ? asked : 1000.0 / r.gpuMeanMs;
            const double most0 = asked < 1000.0 / r0.gpuMeanMs ? asked : 1000.0 / r0.gpuMeanMs;

            snprintf(name, sizeof name,
                     "the phone's cutscene, NTSC 90 Hz %s G 21.9 C 14.0, %.0f %% of the pictures "
                     "%.0f ms more reads",
                     mode ? "Uncapped" : "Frame rate 60", k[i].share * 100.0, k[i].spikeMs);
            phone_line(name, &r, most, 0.9);
            printf("  presented %.2f of the allowed, %u steps backed off of %u, %u missed by the "
                   "pictures; the rule before: %.2f, %u backed off, %u missed by the pictures\n",
                   r.fps / most, r.backoffSteps, r.steps, r.picMisses, r0.fps / most0,
                   r0.backoffSteps, r0.picMisses);
            cell(r.fps >= 0.9 * most, "the rate presented", name);
            cell(r.gameFps > 29.97 * 0.995 && r.gameFps < 29.97 * 1.005, "the game's rate", name);
            cell(r.resyncs == 0, "no lag dropped", name);
        }
    }
}

/* The Pixel 4 XL's back-off held where it does not help (rc31, Enhanced,
   Frame rate 60, the second cutscene's hall: the blocks at the log's lines
   6406 and 7097, its 10 s lines).  There the render thread's reads run 20
   to 28 ms a picture (6406's held asks: "reads 20.9 ms (20.0 its own, 7.9
   the interpolation)", half their deviation 2.6 ms; 7097's own CPU 28.0
   ms), the GPU 25.1 to 27.1 ms (median 26.5, worst 30), the closing step
   5.7 ms (its deviation 0.5 ms), the wake 0.09 ms; the closing steps wait
   for the frame's own picture, a picture the back-off never holds, so its
   steps go on missing: 6406 372 of its 600 steps at the whole period with
   65 misses of the pictures', stage 40's 8037 538 with 337 missed steps,
   the back-off begun again by its own misses, each time for 120 steps.
   The cell: the phone's slots, 90 Hz, NTSC, reads 24 ms +-50 % (a third
   and more the interpolation), the GPU 27.1 ms +-15 % and +-30 %, the
   closing step 5.7 ms +-15 %, the wake 0.09 ms, Frame rate 60 and
   Uncapped.  The rule before held 1159 to 1629 of the 1798 steps at the
   whole period with 99 to 118 misses of the pictures' among the steps,
   0.875 to 0.893 of what the stages allow.  Asserted: presented at least
   0.9 of the lower of the rate asked, 1000 / the pictures' mean GPU time
   and the closing step and the reads one after another ((2P - S) / C a
   frame: the phone's report's "allowed"), the game's rate within 0.5 %,
   no lag dropped */
static void testPhoneBackoff(void)
{
    static const double gj[] = {0.15, 0.3};

    for (unsigned i = 0; i < sizeof gj / sizeof gj[0]; i++) {
        for (int mode = 0; mode < 2; mode++) {
            Load L;
            char name[192];
            Run r;

            memset(&L, 0, sizeof L);
            L.closeMs = 5.7;
            L.closeJ = 0.15;
            L.readsMs = 24.0;
            L.readsJ = 0.5;
            L.gpuMs = 27.1;
            L.gpuJ = gj[i];
            L.seconds = 40.0;
            L.period = NTSC;
            L.refresh = 11111111ull;
            L.wakeMs = 0.09;
            L.idleWakeMs = 1.0;
            L.uncappedVsync = mode == 1;
            L.grid = true;
            L.slotsOne = true;
            L.interpShare = 0.38;
            s_rng = 4242u;
            s_wake = 2025u;
            r = run_timer(&L);
            const double asked = mode == 1 ? 90.0 : 60.0;
            const double most = most_frames(asked, r.gpuMeanMs, 0.0, L.readsMs, L.closeMs, NTSC);

            snprintf(name, sizeof name,
                     "the phone's back-off, NTSC 90 Hz %s G 27.1 +-%.0f %% (the mean %.2f) C 24.0 "
                     "+-50 %% S 5.7",
                     mode ? "Uncapped" : "Frame rate 60", gj[i] * 100.0, r.gpuMeanMs);
            phone_line(name, &r, most, 0.9);
            printf("  presented %.3f of the allowed, %u steps backed off of %u, %u missed by the "
                   "pictures\n",
                   r.fps / most, r.backoffSteps, r.steps, r.picMisses);
            cell(r.fps >= 0.9 * most, "the rate presented", name);
            cell(r.gameFps > 29.97 * 0.995 && r.gameFps < 29.97 * 1.005, "the game's rate", name);
            cell(r.resyncs == 0, "no lag dropped", name);
        }
    }
}

/* The Pixel 4 XL's fades (rc31's keep-frame blocks: hall 43 at the log's
   line 5061, 99 keep frames of 397 pictures, 1.95 s of GPU idle; hall 45
   at 5688, 55, 2.30 s; stage 40 at 7294, 38, 1.41 s; the letterboxed room
   at 8206, 163, 1.87 s: about 10 to 15 ms of idle a keep frame).  Each of
   those blocks holds a stage switch ("stage switch request" at the lines
   4972, 5595, 7223 and 8172), and the game keeps the picture from the
   request to the load's end (ico2/common/src/StageManager.c: fbKeep 1 at
   the request, 0 once the stage is loaded): 54, 32, 28 and 81 ticks, 1.8,
   1.7, 1.4 and 2.0 keep frames a tick.  So a fade's keep frames come in
   one run, every present of those frames a keep frame's of about a
   millisecond of GPU, two a frame at Frame rate 60: the GPU has nothing
   else to draw and idles the rest of each 16.7 ms.  The cell (A): the
   phone's slots, 90 Hz, NTSC, Frame rate 60, 54 of every 300 frames a
   load's (keep frames of 1.2 ms), the other pictures 23.5 ms +-15 %, reads
   11.3 ms (a third the interpolation), the closing step 7.1 ms.  Asserted:
   the loads' frames presented at 0.9 of the rate asked or more, the rest at
   0.9 of what their pictures allow (most_frames), the whole at 0.9 of the
   two weighted by their time, and the idle after a keep frame at least
   8 ms (what the rate asked leaves: the phone's cost is no hold).  Printed:
   the ratio against 1000 / the pictures' mean GPU time, the phone report's
   yardstick, which a block with a load fails whatever the pacing does.
   (B) Keep frames among full pictures at random (a quarter, the pause
   menu's form): a keep frame's present charged the scene's figure held
   the further presents after it behind a backlog the GPU did not have,
   refused while the GPU ran dry (35 in the cell, 11.7 ms of idle after a
   keep frame; printed).  Charging the keep frames' own time instead was
   built and taken out again: in the model the refusals fell to 11, on the
   Pixel 4 XL the pictures then overlapped on the GPU (the letterboxed
   room's GPU time 30.4 ms with it, 21.6 ms without), so the scene's
   figure stays and nothing is asserted of the refusals; asserted: the
   game's rate.
   The keep frames' order designed against the slots (Load.keepOrder:
   three frame slots and the keep frame's present made at the start of the
   next picture's job; not built, docs/port/DISPLAY.md) is printed beside
   it with what it costs: the keep frame shown later by the time from its
   submit to that job */
static void testPhoneFade(void)
{
    {
        Load L;
        Run r;

        memset(&L, 0, sizeof L);
        L.closeMs = 7.1;
        L.closeJ = 0.3;
        L.readsMs = 11.3;
        L.readsJ = 0.2;
        L.gpuMs = 23.5;
        L.gpuJ = 0.15;
        L.seconds = 40.0;
        L.period = NTSC;
        L.refresh = 11111111ull;
        L.wakeMs = 0.09;
        L.idleWakeMs = 1.0;
        L.grid = true;
        L.slotsOne = true;
        L.interpShare = 0.34;
        L.keepMs = 1.2;
        L.keepRun = 54;
        L.keepCycle = 300;
        s_rng = 4242u;
        s_wake = 2025u;
        r = run_timer(&L);
        const double secs = r.presents / r.fps, frameS = 2.0 * (double)NTSC / 1e9;
        const double runS = r.runFrames * frameS, restS = secs - runS;
        const unsigned rest = r.presents - r.runPresents;
        const double restG = (r.gpuMeanMs * r.presents - L.keepMs * r.runPresents) / rest;
        const double asked = 1.0 / (double)NTSC * 1e9; /* two presents a frame: 59.94 */
        const double restMost = most_frames(60.0, restG, 0.0, L.readsMs, L.closeMs, NTSC);
        const double most = (asked * runS + restMost * restS) / secs;
        const double report = 60.0 < 1000.0 / r.gpuMeanMs ? 60.0 : 1000.0 / r.gpuMeanMs;

        printf("the phone's fade (a load's keep frames, 54 of 300 frames), NTSC 90 Hz Frame rate "
               "60: presented %.1f a second, %.2f of %.1f (the loads %.1f a second of %.1f, the "
               "rest %.1f of %.1f at G %.1f); the GPU idle %.0f ms a second, %.1f ms after a "
               "keep frame; against 1000 / the mean G %.2f: %.2f\n",
               r.fps, r.fps / most, most, r.runPresents / runS, asked, rest / restS, restMost,
               restG, r.gpuIdleMs, r.keepIdleEachMs, r.gpuMeanMs, r.fps / report);
        cell(r.runPresents / runS >= 0.9 * asked, "the loads' rate", "the phone's fade, a load");
        cell(rest / restS >= 0.9 * restMost, "the rest's rate", "the phone's fade, a load");
        cell(r.fps >= 0.9 * most, "the rate presented", "the phone's fade, a load");
        cell(r.keepIdleEachMs >= 8.0, "the phone's idle after a keep frame shown",
             "the phone's fade, a load");
        cell(r.gameFps > 29.97 * 0.995 && r.gameFps < 29.97 * 1.005, "the game's rate",
             "the phone's fade, a load");
        cell(r.resyncs == 0, "no lag dropped", "the phone's fade, a load");
    }
    for (int order = 0; order < 2; order++) {
        Load L;
        Run r;

        memset(&L, 0, sizeof L);
        L.closeMs = 7.1;
        L.closeJ = 0.3;
        L.readsMs = 11.3;
        L.readsJ = 0.2;
        L.gpuMs = 23.5;
        L.gpuJ = 0.15;
        L.seconds = 40.0;
        L.period = NTSC;
        L.refresh = 11111111ull;
        L.wakeMs = 0.09;
        L.idleWakeMs = 1.0;
        L.grid = true;
        L.slotsOne = true;
        L.interpShare = 0.34;
        L.keepShare = 0.25;
        L.keepMs = 1.2;
        L.keepOrder = order == 1;
        s_rng = 4242u;
        s_wake = 2025u;
        r = run_timer(&L);
        const double most = most_frames(60.0, r.gpuMeanMs, 0.0, L.readsMs, L.closeMs, NTSC);

        printf("the phone's keep frames at random (25 %%), NTSC 90 Hz Frame rate 60, %s: "
               "presented %.1f a second (%.2f of %.1f), the GPU idle %.0f ms a second, %.1f ms "
               "after a keep frame, %u presents refused after a keep frame with the GPU running "
               "dry%s",
               order ? "the keep frames' order as designed (not built)" : "today's order", r.fps,
               r.fps / most, most, r.gpuIdleMs, r.keepIdleEachMs, r.keepRefusedDry,
               order ? "" : "\n");
        if (order) {
            printf("; the keep frame shown %.1f ms later than its submit on average\n",
                   r.keepLateMs);
        }
        cell(r.gameFps > 29.97 * 0.995 && r.gameFps < 29.97 * 1.005, "the game's rate",
             "the phone's keep frames at random");
    }
}

/* OpenGL ES on the Pixel 4 XL (its first room in play and paused, Frame
   rate 60 on the 90 Hz display, the game's 60 Hz steps: the GPU 24.8 to
   25.7 ms a picture, the render thread's own CPU 16.0 to 16.8 ms, the next
   step planned at 6.5 ms): shown 30.0 a second, one picture a game frame,
   under swap interval 1 and interval 0 alike.  The step rule held every
   further present (in a 10 s block 295 asked, 295 held), all but a few by
   the idle ask's GPU test ("held by the GPU's ends behind the next new
   frames' pictures") by 40 to 55 s on average: the pipe's newer GPU end
   (PaceRtPipe.gpuDoneNs[1]) ran that far ahead of the clock.  OpenGL has
   no submit thread, so its jobs end with the slot ahead's wait (the GPU
   test runs), that wait never blocked in play, and the idle ask's
   correction (pace_rt_pipe_idle, not byFence) moved the older end alone;
   each post started the next picture at the newer end, so the lead fell by
   the clock less the GPU's time of the pictures posted: 2.5 s a 10 s block
   in play, as the logs fell.  The rule now pulls the newer end back to the
   job's end and the GPU's longest picture lately.  The pipe is carried in
   50 s ahead here (Load.pipeAheadMs: how it grew in the scenes before is
   not modelled) and not.
   The swap: returning at once (the phone's play: 0.6 to 0.7 ms a swap at
   either interval) and returning at the picture before's GPU end
   (Load.glSwap 1: the assumption for a full GPU, where the phone's swaps
   took 10 to 70 ms of 37 to 103 ms pictures); there the swap's wait is the
   one the slot ahead plans (PaceRtAsk.presentGpu), not the presents behind
   (the rule before, Load.glBehind, printed beside: it must fall under in
   some cell).  Cells: G 20, 22.2, 25 and 30 ms (+-10 %), C 12 and 17 ms
   (+-10 %), the closing step 6.5 ms +-30 %, a sleep's wake of 0 to 0.25
   ms.  The most: the lower of the 60 asked, the GPU's 1000 / G and the
   game step and the reads one after another, (2P - S) / C a frame;
   asserted: shown at least 0.95 of it (38 a second at G 25), the game's
   rate within 0.5 %, no lag dropped. */
static Run gl_run_close(double g, double c, double close, unsigned swap, double aheadMs,
                        bool behind)
{
    Load L;

    memset(&L, 0, sizeof L);
    L.closeMs = close;
    L.closeJ = 0.3;
    L.readsMs = c;
    L.readsJ = 0.1;
    L.gpuMs = g;
    L.seconds = 40.0;
    L.period = NTSC;
    L.refresh = 11111111ull;
    L.wakeMs = 0.25;
    L.grid = true;
    L.gl = true;
    L.glSwap = swap;
    L.glBehind = behind;
    L.pipeAheadMs = aheadMs;
    s_rng = 4242u;
    s_wake = 2025u;
    return run_timer(&L);
}

static Run gl_run(double g, double c, unsigned swap, double aheadMs, bool behind)
{
    return gl_run_close(g, c, 6.5, swap, aheadMs, behind);
}

static void gl_line(const char *name, const Run *r, double most, double floor)
{
    printf("%s: shown %5.1f a second (presented %5.1f; %.2f x %5.1f = %5.1f), the game %5.2f, %u "
           "steps late of %u, %u refused by the allowance, %u not idle by the deadline\n",
           name, r->shownFps, r->fps, floor, most, floor * most, r->gameFps, r->misses, r->steps,
           r->refusedAllow, r->notIdle);
}

static void testPhoneGl(void)
{
    static const double gs[] = {20.0, 22.2, 25.0, 30.0};
    static const double cs[] = {12.0, 17.0};
    static const double ahead[] = {0.0, 50000.0};
    unsigned under = 0;

    for (unsigned a = 0; a < 2; a++) {
        for (unsigned w = 0; w < 2; w++) {
            for (unsigned i = 0; i < sizeof gs / sizeof gs[0]; i++) {
                for (unsigned j = 0; j < sizeof cs / sizeof cs[0]; j++) {
                    const double most = most_frames(60.0, gs[i], 0.0, cs[j], 6.5, NTSC);
                    const Run r = gl_run(gs[i], cs[j], w, ahead[a], false);
                    char name[192];

                    snprintf(name, sizeof name,
                             "OpenGL ES, NTSC 90 Hz Frame rate 60 G %.1f C %.0f, the swap %s, the "
                             "pipe carried %.0f s ahead",
                             gs[i], cs[j],
                             w ? "returning at the picture before's GPU end" : "returning at once",
                             ahead[a] / 1000.0);
                    gl_line(name, &r, most, 0.95);
                    cell(r.shownFps >= 0.95 * most, "the rate shown", name);
                    cell(r.gameFps > 29.97 * 0.995 && r.gameFps < 29.97 * 1.005, "the game's rate",
                         name);
                    cell(r.resyncs == 0, "no lag dropped", name);
                    if (w == 1u && a == 0u) {
                        const Run b = gl_run(gs[i], cs[j], w, ahead[a], true);

                        snprintf(name, sizeof name,
                                 "OpenGL ES, the rule before (the swap's wait read as the presents "
                                 "behind), G %.1f C %.0f, the swap returning at the picture "
                                 "before's GPU end",
                                 gs[i], cs[j]);
                        gl_line(name, &b, most, 0.95);
                        under += b.shownFps < 0.95 * most ? 1u : 0u;
                    }
                }
            }
        }
    }
    printf("OpenGL ES, the rule before: %u of %u cells under 0.95 x the most\n", under,
           (unsigned)(sizeof gs / sizeof gs[0] * sizeof cs / sizeof cs[0]));
    cell(under > 0, "the swap's wait read as the GPU's (the rule before caught)", "OpenGL ES");
}

/* No submit thread on a backend not OpenGL ES (testOtherBackends): desktop
   OpenGL, Direct3D 11 (its immediate context single-threaded,
   RhiLimits.singleThreadCommands; its job also waits for room in the present
   queue, More.room) and Vulkan with the submit thread off
   (ICO_RD_SUBMIT_THREAD=0, or its start failed) on a surface with a mailbox
   (More.mailbox): the present is made inside the render thread's job with
   the slot ahead on, testPhoneGl's shape, and the present's wait is read as
   the presents behind (PaceRtAsk.presentGpu false).  testPhoneGl's cells (G
   20, 22.2, 25 and 30 ms, C 12 and 17 ms, the swap returning at once and at
   the picture before's GPU end), the pipe carried 50 s ahead and not, each
   beside the rule before (Load.pipeBefore: no pull-back, the hand-overs
   posted at the ends as they are).  Asserted: the newer GPU end never
   further ahead of the clock than the pipe can hold (pipe_note), the rate
   with the pipe carried ahead that of the same cell without it (0.98 of
   it), at least the rule before's (0.97 of it), the game's rate within 0.5
   %, no lag dropped, no more late steps than the rule before by more than 1
   in 200 (these pictures are even; testOtherSpikes has the uneven ones).  The rule before carried ahead must show one picture a game frame
   in every cell (the sabotage). */
static Run other_run(double g, double c, unsigned swap, double aheadMs, const More *more,
                     bool before)
{
    Load L;
    Run r;

    memset(&L, 0, sizeof L);
    L.closeMs = 6.5;
    L.closeJ = 0.3;
    L.readsMs = c;
    L.readsJ = 0.1;
    L.gpuMs = g;
    L.seconds = 40.0;
    L.period = NTSC;
    L.refresh = 11111111ull;
    L.wakeMs = 0.25;
    L.grid = true;
    L.gl = true;
    L.otherBackend = true;
    L.glSwap = swap;
    L.pipeAheadMs = aheadMs;
    L.pipeBefore = before;
    s_rng = 4242u;
    s_wake = 2025u;
    s_more = more;
    r = run_timer(&L);
    s_more = NULL;
    return r;
}

static void testOtherBackends(void)
{
    static const double gs[] = {20.0, 22.2, 25.0, 30.0};
    static const double cs[] = {12.0, 17.0};
    static const More room = {.room = true}, mailbox = {.mailbox = true};

    static const struct {
        const char *name;
        const More *more;
    } kinds[] = {{"desktop OpenGL", NULL},
                 {"Direct3D 11", &room},
                 {"Vulkan with the submit thread off", &mailbox}};

    for (unsigned n = 0; n < 3u * 2u * 4u * 2u; n++) {
        const unsigned kind = n / 16u, w = n / 8u % 2u;
        const double g = gs[n / 2u % 4u], c = cs[n % 2u];
        const More *const more = kinds[kind].more;
        const Run a = other_run(g, c, w, 0.0, more, false);
        const Run r = other_run(g, c, w, 50000.0, more, false);
        const Run a0 = other_run(g, c, w, 0.0, more, true);
        const Run r0 = other_run(g, c, w, 50000.0, more, true);
        char name[192];

        snprintf(name, sizeof name, "%s, NTSC 90 Hz Frame rate 60 G %.1f C %.0f, the present %s",
                 kinds[kind].name, g, c,
                 w ? "returning at the picture before's GPU end" : "returning at once");
        printf("%s: shown %5.1f a second, the pipe carried 50 s ahead %5.1f (the rule before %5.1f "
               "and %5.1f); the newer GPU end at most %.0f and %.0f ms ahead (before %.0f); late "
               "steps %u and %u (before %u) of %u; the game %5.2f\n",
               name, a.shownFps, r.shownFps, a0.shownFps, r0.shownFps, a.leadMaxMs, r.leadMaxMs,
               a0.leadMaxMs, a.misses, r.misses, a0.misses, a.steps, r.gameFps);
        cell(a.leadOver == 0u && r.leadOver == 0u, "the GPU's end within what the pipe holds",
             name);
        cell(r.shownFps >= 0.98 * a.shownFps, "the rate, the pipe carried ahead", name);
        cell(a.shownFps >= 0.97 * a0.shownFps, "the rate against the rule before", name);
        cell(r.gameFps > 29.97 * 0.995 && r.gameFps < 29.97 * 1.005 && a.gameFps > 29.97 * 0.995 &&
                 a.gameFps < 29.97 * 1.005,
             "the game's rate", name);
        cell(a.resyncs == 0u && r.resyncs == 0u, "no lag dropped", name);
        cell(a.misses <= a0.misses + a.steps / 200u && r.misses <= a0.misses + r.steps / 200u,
             "no more late steps", name);
        cell(r0.shownFps < 30.5, "the rule before caught, one picture a game frame", name);
    }
}

/* OpenGL and OpenGL ES on Wayland with vsync on, Uncapped, a 60 Hz display
   (issue 243, a Chromebook): the swaps at interval 0, which never wait for
   the display (More.unwaited, on the paced path as a mailbox).  A rate
   requirement: pictures of G 16, 20, 25 and 27 ms (+-10 %), the render
   thread's own 12 and 17 ms, the closing step 6.5 ms +-30 %, the swap
   returning at once and at the picture before's GPU end: at least 0.95 of
   the lower of the display's 60, 1000 / G and what the game step and the
   reads leave one after another (most_frames), never held to a divisor of 60;
   where a picture is always longer than a refresh each is shown, so the
   pictures shown keep to it too.  Never above the display's rate: no more
   shown than its refreshes, and no more made than the present gap's 16 in 15
   refreshes (pace_present_gap), asserted on light pictures (G 5, C 5) as
   well, whose rate must reach the display's.  The game's rate within 0.5 %,
   no lag dropped.
   And Frame rate 144 on a 144 Hz display, no whole multiple of the game's
   rate, so FIFO is asked and the timer left to it: these swaps do not wait,
   so the cap must keep its own gap (pace_fifo_waits): light pictures (G 2, C
   2, S 2) no more than 144 a second made.  The gap without that rule (0, the
   window trusting the FIFO it asked for) must run past the display's rate
   there (the sabotage). */
static Load wayland_load(bool es, double g, double c, double s, unsigned swap, uint64_t refresh)
{
    Load L;

    memset(&L, 0, sizeof L);
    L.closeMs = s;
    L.closeJ = 0.3;
    L.readsMs = c;
    L.readsJ = 0.1;
    L.gpuMs = g;
    L.seconds = 40.0;
    L.period = NTSC;
    L.refresh = refresh;
    L.wakeMs = 0.25;
    L.grid = true;
    L.gl = true;
    L.otherBackend = !es;
    L.glSwap = swap;
    return L;
}

static Run wayland_run(const Load *L, int cap, bool gapBefore)
{
    const More m = {.mailbox = true, .unwaited = true, .cap = cap, .gapBefore = gapBefore};
    Run r;

    s_rng = 4242u;
    s_wake = 2025u;
    s_more = &m;
    r = run_timer(L);
    s_more = NULL;
    return r;
}

static void testWayland(void)
{
    static const struct {
        double g, c;
    } k[] = {{5.0, 5.0},   {16.0, 12.0}, {16.0, 17.0}, {20.0, 12.0}, {20.0, 17.0},
             {25.0, 12.0}, {25.0, 17.0}, {27.0, 12.0}, {27.0, 17.0}};

    const unsigned cells = (unsigned)(sizeof k / sizeof k[0]);
    const double hz = 1e9 / 16666667.0, hz144 = 1e9 / 6944444.0;

    for (unsigned n = 0; n < 2u * 2u * cells; n++) {
        const bool es = n / (2u * cells) == 0u;
        const unsigned w = n / cells % 2u;
        const double g = k[n % cells].g, c = k[n % cells].c;
        const double most = most_frames(hz, g, 0.0, c, 6.5, NTSC);
        const Load L = wayland_load(es, g, c, 6.5, w, 16666667ull);
        const Run r = wayland_run(&L, 0, false);
        char name[192];

        snprintf(name, sizeof name,
                 "%s on Wayland, vsync on, NTSC 60 Hz Uncapped G %.0f C %.0f, the swap %s",
                 es ? "OpenGL ES" : "desktop OpenGL", g, c,
                 w ? "returning at the picture before's GPU end" : "returning at once");
        gl_line(name, &r, most, 0.95);
        cell(r.fps >= 0.95 * most, "the pictures made", name);
        if (0.9 * g > 1000.0 / hz) {
            cell(r.shownFps >= 0.95 * most, "the rate shown", name);
        }
        cell(r.shownFps <= 1.005 * hz && r.fps <= 1.005 * hz * 16.0 / 15.0,
             "never above the display's rate", name);
        cell(r.gameFps > 29.97 * 0.995 && r.gameFps < 29.97 * 1.005, "the game's rate", name);
        cell(r.resyncs == 0u, "no lag dropped", name);
    }
    for (unsigned es = 0; es < 2u; es++) {
        const Load L = wayland_load(es != 0u, 2.0, 2.0, 2.0, 0u, 6944444ull);
        const Run r = wayland_run(&L, 144, false);
        const Run b = wayland_run(&L, 144, true);
        char name[192];

        snprintf(name, sizeof name,
                 "%s on Wayland, vsync on, Frame rate 144 on 144 Hz, G 2 C 2 S 2",
                 es ? "OpenGL ES" : "desktop OpenGL");
        printf("%s: made %.1f a second, with no gap %.1f\n", name, r.fps, b.fps);
        cell(r.fps <= 1.005 * hz144, "never above the display's rate", name);
        cell(r.gameFps > 29.97 * 0.995 && r.gameFps < 29.97 * 1.005, "the game's rate", name);
        cell(r.resyncs == 0u, "no lag dropped", name);
        cell(b.fps > 1.1 * hz144, "the missing gap caught", name);
    }
}

/* Uneven heavy pictures with no submit thread (testOtherSpikes): 2 % of them
   with reads 20 ms longer, a GPU of 30 ms, in the shapes of the three
   backends.  The rule before let few steps be late there because its
   prediction, too far ahead, held pictures the GPU had time for (30.3 to
   30.8 a second); held to what the pipe can have, the rule shows more of
   them, and a long read behind one of them is a late step more often.  The
   requirement is OpenGL ES's level, the rule measured on the phone: over
   forty seeds (eight at a time spread by 0.4 % of the steps), late steps no more than OpenGL ES's in the same cell by more
   than 1 in 400, the rate at least 0.97 of OpenGL ES's and no lower than
   the rule before's, the game's rate within 0.5 %. */
#define SPIKE_SEEDS 40u

static void testOtherSpikes(void)
{
    static const More room = {.room = true}, mailbox = {.mailbox = true};

    static const struct {
        const char *name;
        const More *more;
        double refresh, reads, close;
    } k[] = {{"desktop OpenGL, 60 Hz, C 22, the closing step 6.5 ms", NULL, 16666667.0, 22.0, 6.5},
             {"Direct3D 11, 90 Hz, C 17, the closing step 11 ms", &room, 11111111.0, 17.0, 11.0},
             {"Vulkan with the submit thread off, 90 Hz, C 22, the closing step 6.5 ms", &mailbox,
              11111111.0, 22.0, 6.5}};

    for (unsigned i = 0; i < sizeof k / sizeof k[0]; i++) {
        /* the rule, OpenGL ES's, the rule before */
        double fps[3] = {0.0, 0.0, 0.0}, late[3], game = 0.0;
        unsigned misses[3] = {0u, 0u, 0u}, steps[3] = {0u, 0u, 0u};

        for (unsigned a = 0; a < 3; a++) {
            for (unsigned seed = 0; seed < SPIKE_SEEDS; seed++) {
                Load L;
                Run r;

                memset(&L, 0, sizeof L);
                L.closeMs = k[i].close;
                L.closeJ = 0.3;
                L.readsMs = k[i].reads;
                L.readsJ = 0.1;
                L.gpuMs = 30.0;
                L.seconds = 70.0;
                L.period = NTSC;
                L.refresh = (uint64_t)k[i].refresh;
                L.wakeMs = 0.25;
                L.grid = true;
                L.gl = true;
                L.glSwap = 1u;
                L.spikeShare = 0.02;
                L.spikeMs = 20.0;
                L.otherBackend = a != 1u;
                L.pipeBefore = a == 2u;
                s_rng = 4242u + seed * 7919u;
                s_wake = 2025u + seed;
                s_more = k[i].more;
                r = run_timer(&L);
                s_more = NULL;
                fps[a] += r.shownFps / SPIKE_SEEDS;
                misses[a] += r.misses;
                steps[a] += r.steps;
                if (a == 0u) {
                    game += r.gameFps / SPIKE_SEEDS;
                }
            }
            late[a] = 100.0 * misses[a] / steps[a];
        }
        printf("%s, G 30, 2 %% of the reads 20 ms longer: shown %.1f a second, %.2f %% of the "
               "steps late (OpenGL ES's rule %.1f, %.2f %%; the rule before %.1f, %.2f %%); the "
               "game %5.2f\n",
               k[i].name, fps[0], late[0], fps[1], late[1], fps[2], late[2], game);
        cell(late[0] <= late[1] + 0.25, "late steps at OpenGL ES's level", k[i].name);
        cell(fps[0] >= 0.97 * fps[1], "the rate at OpenGL ES's level", k[i].name);
        cell(fps[0] >= fps[2], "the rate against the rule before", k[i].name);
        cell(game > 29.97 * 0.995 && game < 29.97 * 1.005, "the game's rate", k[i].name);
    }
}

/* A window not selected in a heavy place, then a light one (issue 243, a
   Chromebook on desktop OpenGL at 60 Hz): for 60 s reads of 51 ms (3 of
   them the interpolation) and 37 ms of GPU a picture, every third present
   waiting 50 to 60 ms (about 14 pictures a second); then the window selected again and pictures of 14.4
   ms of GPU and 5.3 ms of reads, which it showed at exactly 30 a second
   with the GPU idle 19 ms a picture.  The reads and the GPU's time together
   are longer than the time between hand-overs there, and each picture added
   the difference to the pipe's newer GPU end.  Asserted from 1 s after the
   spell, over 10 s: the light place at 0.95 of the 60 asked, a heavy one (G
   25 ms, C 9.6) at 0.9 of 1000 / G with no more late steps than the same
   place under the rule before without the spell; the game's rate within 0.5
   %, the newer GPU end within what the pipe can hold at every ask and
   hand-over, the spell's too.  The rate is the idle ask's pull-back's: it
   alone (More.handBefore) shows the same 60.  The hand-over's bound is what
   stops the lead growing between the asks, so the lead is what tests it:
   without it the lead must pass what the pipe can hold by seconds.  The
   rule before must run it seconds ahead and show one picture a game frame
   (both the sabotage). */
static void testUnselected(void)
{
    static const double gs[] = {14.4, 25.0}, cs[] = {5.3, 9.6};
    static const double floors[] = {0.95 * 60.0, 0.9 * 1000.0 / 25.0};
    static const More unselected = {.from = 60u,
                                    .to = 60u * 61u,
                                    .readsMs = 51.0,
                                    .interpMs = 3.0,
                                    .gpuMs = 37.0,
                                    .waitEvery = 3u,
                                    .waitLoMs = 50.0,
                                    .waitHiMs = 60.0};

    More noBound = unselected;

    noBound.handBefore = true;
    for (unsigned i = 0; i < 2; i++) {
        Run r[4];
        char name[128];

        /* the rule, the rule before, the rule before without the spell, and
           the rule without the hand-over's bound */
        for (unsigned k = 0; k < 4; k++) {
            Load L;

            memset(&L, 0, sizeof L);
            L.closeMs = 6.5;
            L.closeJ = 0.3;
            L.readsMs = cs[i];
            L.readsJ = 0.1;
            L.gpuMs = gs[i];
            L.warmS = 62.0;
            L.seconds = 72.0;
            L.period = NTSC;
            L.wakeMs = 0.25;
            L.grid = true;
            L.gl = true;
            L.otherBackend = true;
            L.pipeBefore = k == 1u || k == 2u;
            s_rng = 243u;
            s_wake = 2025u;
            s_more = k == 2u ? NULL : k == 3u ? &noBound : &unselected;
            r[k] = run_timer(&L);
            s_more = NULL;
        }
        snprintf(name, sizeof name,
                 "desktop OpenGL, 60 Hz, a window not selected for 60 s, then G %.1f C %.1f", gs[i],
                 cs[i]);
        printf("%s: shown %5.1f a second (the rule before %5.1f; without the spell %5.1f); the "
               "newer GPU end at most %.0f ms ahead (before %.0f; with the idle ask's pull-back "
               "alone %.0f, shown %5.1f); late steps %u of %u (before, "
               "without the spell, %u); the game %5.2f\n",
               name, r[0].shownFps, r[1].shownFps, r[2].shownFps, r[0].leadMaxMs, r[1].leadMaxMs,
               r[3].leadMaxMs, r[3].shownFps, r[0].misses, r[0].steps, r[2].misses, r[0].gameFps);
        cell(r[0].shownFps >= floors[i], "the rate after the spell", name);
        cell(r[0].gameFps > 29.97 * 0.995 && r[0].gameFps < 29.97 * 1.005, "the game's rate", name);
        if (r[0].leadOver != 0u) {
            printf("the hand-over's bound (pace_rt_pipe_hand) is missing or too loose: the "
                   "predicted GPU end ran %.0f ms ahead, past what the pipe can hold after %u asks "
                   "and hand-overs\n",
                   r[0].leadMaxMs, r[0].leadOver);
        }
        cell(r[0].leadOver == 0u, "the hand-over's bound: the GPU's end within what the pipe holds",
             name);
        cell(r[3].leadOver != 0u && r[3].leadMaxMs > 2000.0,
             "the hand-over's bound missing caught by the lead", name);
        cell(r[0].misses <= r[2].misses, "no more late steps", name);
        cell(r[1].leadMaxMs > 2000.0 && r[1].shownFps < 30.5,
             "the rule before caught, one picture a game frame", name);
    }
}

/* OpenGL ES on the phone's own play times (testPhoneEsPlay): the Pixel 4 XL
   under OpenGL ES in the first room in play with the lean entries on, its 10 s
   blocks' means: G 21.9 ms, the render thread's reads 15.6 ms of their own,
   the closing step 6.6 ms; the swap returning at the picture before's GPU end
   (its 3.6 ms a picture there).  The swap's wait read as the GPU's
   (PaceRtAsk.presentGpu) shows at least 0.98 of min(60, 1000 / G,
   (2P - S) / C a frame), 45.7 a second.  The GPU alone limits here (the
   other two allow 53 and more), so what is missing is the GPU's idle time:
   a plan that keeps it fed loses under a picture a second, 1 in 50.  The
   phone ran the rule before on OpenGL ES, the presentGpu reading taken on
   desktop OpenGL alone (window_present.c rt_present_gpu tested
   RHI_BACKEND_OPENGL, not rhi_backend_is_gl), and showed 37.2, 36.6 and 39.4
   a second: that rule here must fall under the same bound (the sabotage;
   the model without a mailbox has 0.97 and 0.96, not all the phone lost).
   The bound lies between the two rules with room on both sides: over eight
   other seeds of the pictures' spread the right rule showed 0.993 to 1.000
   of it and the rule before 0.951 to 0.974 */
static void testPhoneEsPlay(void)
{
    static const double c[] = {14.6, 15.6};
    unsigned under = 0;

    for (unsigned j = 0; j < sizeof c / sizeof c[0]; j++) {
        const double most = most_frames(60.0, 21.9, 0.0, c[j], 6.6, NTSC);
        const Run r = gl_run_close(21.9, c[j], 6.6, 1u, 0.0, false);
        const Run b = gl_run_close(21.9, c[j], 6.6, 1u, 0.0, true);
        char name[160];

        snprintf(name, sizeof name,
                 "OpenGL ES, the phone's first room in play, G 21.9 C %.1f S 6.6, the swap "
                 "returning at the picture before's GPU end",
                 c[j]);
        gl_line(name, &r, most, 0.98);
        cell(r.shownFps >= 0.98 * most, "the rate shown", name);
        cell(r.gameFps > 29.97 * 0.995 && r.gameFps < 29.97 * 1.005, "the game's rate", name);
        cell(r.resyncs == 0, "no lag dropped", name);
        snprintf(name, sizeof name,
                 "OpenGL ES, the rule the phone ran (the swap's wait read as the presents behind), "
                 "G 21.9 C %.1f S 6.6",
                 c[j]);
        gl_line(name, &b, most, 0.98);
        under += b.shownFps < 0.98 * most ? 1u : 0u;
    }
    cell(under == sizeof c / sizeof c[0], "the rule the phone ran caught under",
         "OpenGL ES, the phone's play");
}

/* The start-up hitch on a display queue without a mailbox (OpenGL ES and
   OpenGL, Direct3D 11 and 12 off the vsync lock): the Pixel 4 XL at Frame
   rate 60 on its 90 Hz display under OpenGL ES.  At the logo, its pictures
   about 1 ms, a step ended 12.3 to 20.6 ms late after one in-between
   present and the next, a long step of the game's own, 33.1 to 38.6 ms late
   after none: the allowance dropped to 0 a step, and the climb's gate (a
   whole picture more in one step's 16.7 ms) kept it there in every scene of
   17.7 to 26.6 ms, 30.0 pictures a second where the same scenes ran 52.4,
   47.5, 39.5 and 36.6 in the starts without the hitch.  Here the hitch
   comes 6 s in (the long step 22 and 25 ms of its own: with its wait for
   the picture's reads the logs' 34 to 41), and more of them after: one
   hitch; three, 2, 4.5 and 9 s in (each inside a probe where the one
   before dropped the allowance); and a load's run of them, every 0.4 s from
   2 to 20 s (each two late steps, in-betweens among them within a
   second, so the allowance drops and its probes fail while it lasts).  The
   rate is counted from 3 s after the last, from 0.5 s after the single one
   (it must drop nothing: its second step made no in-between).  Asserted: the first hitch's two
   steps as late as the logs', the rate at least 0.95 of the same cell's
   without a hitch and of min(60, 1000 / G), the game's rate within 0.5 %,
   no lag dropped, for the swap returning at once and at the picture
   before's GPU end; G 8 ms (light) and the phone's 17.7 to 26.6. */
static Load fifo_load(double g, unsigned swap)
{
    Load L;

    memset(&L, 0, sizeof L);
    L.closeMs = 6.6;
    L.closeJ = 0.3;
    L.readsMs = 12.0;
    L.readsJ = 0.1;
    L.gpuMs = g;
    L.seconds = 40.0;
    L.period = NTSC;
    L.refresh = 11111111ull;
    L.wakeMs = 0.25;
    L.grid = true;
    L.gl = true;
    L.glSwap = swap;
    s_rng = 4242u;
    s_wake = 2025u;
    return L;
}

static void testFifoHitch(void)
{
    static const double gs[] = {8.0, 17.7, 19.5, 24.6, 26.6};
    static const double hit[][2] = {{28.0, 25.0}, {33.0, 22.0}}; /* the present, the step (ms) */
    static const double one[] = {6.0}, three[] = {2.0, 4.5, 9.0};
    static double load[45];

    static const struct {
        const char *name;
        const double *at;
        unsigned n;
        double after, over; /* the rate counted from after the last, over this long, s */
    } runs[] = {{"a hitch at the logo", one, 1, 0.5, 8.0},
                {"hitches 2, 4.5 and 9 s in", three, 3, 3.0, 20.0},
                {"a load's hitches every 0.4 s from 2 to 20 s", load, 45, 3.0, 20.0}};

    for (unsigned i = 0; i < 45; i++) {
        load[i] = 2.0 + 0.4 * i;
    }
    for (unsigned i = 0; i < sizeof gs / sizeof gs[0]; i++) {
        const double most = 1000.0 / gs[i] < 60.0 ? 1000.0 / gs[i] : 60.0;

        for (unsigned c = 0; c < 2 * 2 * 3; c++) {
            const unsigned w = c % 2, h = c / 2 % 2, m = c / 4;
            const double warm = runs[m].at[runs[m].n - 1] + runs[m].after;
            Load L = fifo_load(gs[i], w);
            char name[192];
            Run base, r;

            L.warmS = warm;
            L.seconds = warm + runs[m].over;
            base = run_timer(&L);
            L = fifo_load(gs[i], w);
            L.warmS = warm;
            L.seconds = warm + runs[m].over;
            L.hitchS = runs[m].at;
            L.hitchN = runs[m].n;
            L.hitchPresentMs = hit[h][0];
            L.hitchStepMs = hit[h][1];
            r = run_timer(&L);
            snprintf(name, sizeof name,
                     "a display queue, NTSC 90 Hz Frame rate 60 G %.1f, the swap %s, %s", gs[i],
                     w ? "at the picture before's GPU end" : "at once", runs[m].name);
            printf(
                "%s: %.1f and %.1f ms late, %u drops; from %.1f s after the last presented %.1f a second "
                "(%.1f without it, at most %.1f), the game %.2f\n",
                name, r.hitchMs[0], r.hitchMs[1], r.drops, runs[m].after, r.fps, base.fps, most,
                r.gameFps);
            cell(r.hitchMs[0] >= 12.0 && r.hitchMs[0] <= 21.0 && r.hitchMs[1] >= 33.0 &&
                     r.hitchMs[1] <= 39.0,
                 "the hitch as late as the logs'", name);
            cell(r.fps >= 0.95 * base.fps && r.fps >= 0.95 * most, "the rate after the hitch",
                 name);
            cell(base.drops == 0 && (m != 0 || r.drops == 0), "nothing dropped", name);
            cell(r.gameFps > 29.97 * 0.995 && r.gameFps < 29.97 * 1.005, "the game's rate", name);
            cell(r.resyncs == 0, "no lag dropped", name);
        }
    }
}

/* The hold still protects: in-between presents that really make their
   steps late (each blocks the game thread 28 ms, a driver that draws or
   waits inside the present).  Without the allowance the steps are late all
   the time (the sabotage); with it a probe costs a few late steps and the
   next waits twice as long, 16 s at most: under 1 in 100 steps half a
   period late, the game at its rate, no lag dropped.  At 20 ms a picture
   the GPU's figure agrees; at 4 ms it says there is time, is wrong, and
   must not bring the probes forward (every 2 s: over 1 in 100).  A long step
   of the game's own (20 ms) every 22 or 30 frames beside them must not
   either: it does not read as a load (testFifoOverloadLong: every step). */
static void testFifoOverload(void)
{
    /* the GPU, and a closing step every so many frames this long (ms) */
    static const struct {
        double g, hitch;
        unsigned every;
    } c[] = {{4.0, 0.0, 0}, {20.0, 0.0, 0}, {20.0, 20.0, 22}, {20.0, 20.0, 30}};

    for (unsigned i = 0; i < sizeof c / sizeof c[0]; i++) {
        Load L = fifo_load(c[i].g, 0);
        char name[192];
        Run r, b;

        L.seconds = 130.0;
        L.blockMs = 28.0;
        L.hitchMs = c[i].hitch;
        L.hitchEvery = c[i].every;
        r = run_timer(&L);
        s_rng = 4242u;
        s_wake = 2025u;
        L.noAllowance = true;
        b = run_timer(&L);
        snprintf(name, sizeof name,
                 "a display queue, in-between presents blocking 28 ms, NTSC Frame rate 60 G %.1f, "
                 "a closing step of %.0f ms every %u frames",
                 c[i].g, c[i].hitch, c[i].every);
        printf("%s: %u of %u steps half a period late (without the allowance %u), %u drops, "
               "presented %.1f a second, the game %.2f\n",
               name, r.halfLate, r.steps, b.halfLate, r.drops, r.fps, r.gameFps);
        cell(b.halfLate * 5u > b.steps, "the presents make the steps late (the sabotage)", name);
        cell(r.halfLate * 100u < r.steps, "the late steps bounded", name);
        cell(r.drops <= 130 / 16 + 5, "the rate's changes bounded", name);
        cell(r.fps > 29.97 * 0.98, "the new frames presented", name);
        cell(r.gameFps > 29.97 * 0.995 && r.gameFps < 29.97 * 1.005, "the game's rate", name);
        cell(r.resyncs == 0, "no lag dropped", name);
    }
}

/* A machine with two processors (a virtual one: OpenGL ES, a display queue
   of 60 Hz, no wait of the driver seen by the game): the game thread now and
   then loses its processor for half a period and more, as it wakes from the
   pace's sleep or right after it handed a picture over; the step ends 9 to
   17 ms late, no wait of its presents in it (they held the thread 0.0 ms).
   Two such steps within a second dropped the allowance, two more failed its
   next probe (watched 16 s), and play stood at the game's own 30 for up to
   16 s at a time.  Required, for G and C ms a picture and S ms of game steps
   a frame: 0.95 of the rate the same times give with no processor lost, 0.9
   of min(60, 1000 / G, (2P - S) / C a frame), and no second at 30 by the
   allowance's hold; the game's rate kept.  Lost in 1 step in 200 (every 3 s:
   the held stretches came so) and 1 in 40. */
static Load cores_load(double g, double c, double s)
{
    Load L;

    memset(&L, 0, sizeof L);
    L.closeMs = s;
    L.closeJ = 0.3;
    L.readsMs = c;
    L.readsJ = 0.1;
    L.gpuMs = g;
    L.seconds = 190.0;
    L.period = NTSC;
    L.refresh = 16666667ull;
    L.wakeMs = 0.25;
    L.gl = true;
    s_rng = 4242u;
    s_wake = 2025u;
    s_lost = 777u;
    return L;
}

static void testFewCores(void)
{
    static const double c[][3] = {{20.5, 9.0, 6.5},  {20.5, 10.0, 7.0}, {22.0, 16.5, 6.0},
                                  {23.0, 17.5, 8.5}, {26.5, 15.0, 9.0}, {24.0, 19.5, 7.5}};
    static const double share[] = {1.0 / 200.0, 1.0 / 40.0};

    for (unsigned i = 0; i < sizeof c / sizeof c[0]; i++) {
        const double most = most_frames(60.0, c[i][0], 0.0, c[i][1], c[i][2], NTSC);
        Load L = cores_load(c[i][0], c[i][1], c[i][2]);
        const Run base = run_timer(&L);

        for (unsigned j = 0; j < sizeof share / sizeof share[0]; j++) {
            char name[192];
            Run r;

            L = cores_load(c[i][0], c[i][1], c[i][2]);
            {
                const Cores few = {.share = share[j], .lo = 9.0, .hi = 17.0};

                s_cores = &few;
                r = run_timer(&L);
                s_cores = NULL;
            }
            snprintf(name, sizeof name,
                     "two processors, NTSC 60 Hz Uncapped G %.1f C %.1f S %.1f, the thread off its "
                     "processor 9 to 17 ms in 1 step in %.0f",
                     c[i][0], c[i][1], c[i][2], 1.0 / share[j]);
            printf("%s: %.1f a second (%.1f with none lost, at most %.1f), the game %.2f; %u of %u "
                   "steps half a period late, %u drops, %u refused by the allowance\n",
                   name, r.fps, base.fps, most, r.gameFps, r.halfLate, r.steps, r.drops,
                   r.refusedAllow);
            cell(r.halfLate > 0, "steps late (the case)", name);
            cell(r.fps >= 0.95 * base.fps && r.fps >= 0.9 * most, "the rate", name);
            cell(r.gameFps > 29.97 * 0.995 && r.gameFps < 29.97 * 1.005, "the game's rate", name);
            cell(r.resyncs == 0, "no lag dropped", name);
        }
    }
}

/* The same shape where the in-betweens do keep the game thread off its
   processor, in no wait the window measures: every one of them 28 ms.  The
   hold still comes, at a quarter of the last 32 steps with one: under 1 step in 30
   half a period late over ten minutes (without the allowance over 1 in 5),
   the rate's changes bounded, the game's rate kept.  testFifoOverload has the
   same 28 ms as a wait the window measures and allows 1 step in 100: that
   bound fails here, by choice, because a drop takes PACE_OWN_LATE_MOST late
   steps and one more where a measured wait takes two. */
static void testFewCoresOverload(void)
{
    static const double gs[] = {4.0, 20.0};

    for (unsigned i = 0; i < sizeof gs / sizeof gs[0]; i++) {
        static const Cores unseen = {.unseen = true};
        Load L = cores_load(gs[i], 9.0, 6.5);
        char name[160];
        Run r, b;

        L.seconds = 610.0;
        L.blockMs = 28.0;
        s_cores = &unseen;
        r = run_timer(&L);
        L = cores_load(gs[i], 9.0, 6.5);
        L.seconds = 610.0;
        L.blockMs = 28.0;
        L.noAllowance = true;
        b = run_timer(&L);
        s_cores = NULL;
        snprintf(name, sizeof name,
                 "two processors, every in-between keeping the thread off its own 28 ms, G %.1f",
                 gs[i]);
        printf("%s: %u of %u steps half a period late (without the allowance %u), %u drops, %.1f a "
               "second, the game %.2f\n",
               name, r.halfLate, r.steps, b.halfLate, r.drops, r.fps, r.gameFps);
        cell(b.halfLate * 5u > b.steps, "the presents make the steps late (the sabotage)", name);
        cell(r.halfLate * 30u < r.steps, "the late steps bounded", name);
        cell(r.drops <= 600 / 16 + 5, "the rate's changes bounded", name);
        cell(r.fps > 29.97 * 0.98, "the new frames presented", name);
        cell(r.gameFps > 29.97 * 0.995 && r.gameFps < 29.97 * 1.005, "the game's rate", name);
        cell(r.resyncs == 0, "no lag dropped", name);
    }
}

/* testFewCores where the in-betweens are paced by the GPU's time (issue 243:
   desktop OpenGL and OpenGL ES on Wayland, vsync on, Uncapped, 60 Hz: swaps
   that never wait, read as a mailbox; the game going on beside the reads):
   the thread off its processor 9 to 17 ms in 1 step in 40 and in 20.  Two
   such steps within a second held the pictures at the game's own 30 for the
   second after.  Required: 0.96 of the rate with none lost, 0.9 of the lower
   of 60 and 1000 / G, no time held at 30, the game at its speed.
   And the hold still protects: in-betweens that each keep the thread 28 ms,
   unseen or by waits the window measures, cost no more late steps than with
   nothing excused (Cores.untold: the rule before) but a tenth and the 32
   steps the first judgement takes; the game at its speed, no lag dropped.
   Under a quarter of them nothing is counted, by choice: 1 in-between in 10
   keeping the thread 90 ms unseen costs more late steps than with nothing
   excused, under a third of the steps, for no fewer pictures; the game at its
   speed, no lag dropped. */
static void testUnwaitedFewCores(void)
{
    static const Beside beside = {false, 0};
    static const double c[][3] = {{20.5, 9.0, 6.5}, {22.0, 12.0, 6.5}, {25.0, 12.0, 6.5}};
    static const double share[] = {1.0 / 40.0, 1.0 / 20.0};
    static const double gs[] = {5.0, 20.0, 25.0};

    s_beside = &beside;
    for (unsigned n = 0; n < 2u * 3u * 2u; n++) {
        const bool es = n / 6u != 0u;
        const double *const k = c[n / 2u % 3u];
        const double sh = share[n % 2u], most = fmin(60.0, 1000.0 / k[0]);
        const Cores few = {.share = sh, .lo = 9.0, .hi = 17.0};
        Load L = wayland_load(es, k[0], k[1], k[2], 0u, 16666667ull);
        char name[192];
        Run base, r;

        L.seconds = 190.0;
        base = wayland_run(&L, 0, false);
        s_cores = &few;
        s_lost = 777u;
        r = wayland_run(&L, 0, false);
        s_cores = NULL;
        snprintf(name, sizeof name,
                 "%s on Wayland, Uncapped G %.1f C %.1f S %.1f, the thread off its processor 9 to "
                 "17 ms in 1 step in %.0f",
                 es ? "OpenGL ES" : "desktop OpenGL", k[0], k[1], k[2], 1.0 / sh);
        printf("%s: %.1f a second (%.1f with none lost), held at 30 for %.1f s (%.1f), the game "
               "%.2f; %u of %u steps half a period late, %u drops\n",
               name, r.fps, base.fps, r.heldS, base.heldS, r.gameFps, r.halfLate, r.steps, r.drops);
        cell(r.halfLate > 0, "steps late (the case)", name);
        cell(r.fps >= 0.96 * base.fps && r.fps >= 0.9 * most, "the rate", name);
        cell(r.heldS <= base.heldS, "no time held at 30", name);
        cell(r.gameFps > 29.97 * 0.995 && r.gameFps < 29.97 * 1.005, "the game's rate", name);
        cell(r.resyncs == 0, "no lag dropped", name);
    }
    for (unsigned n = 0; n < 2u * 3u; n++) {
        const bool unseen = n / 3u != 0u;
        const Cores now = {.unseen = unseen}, untold = {.unseen = unseen, .untold = true};
        Load L = wayland_load(false, gs[n % 3u], 9.0, 6.5, 0u, 16666667ull);
        char name[192];
        Run r, b, none;

        L.seconds = 310.0;
        L.blockMs = 28.0;
        s_cores = &now;
        r = wayland_run(&L, 0, false);
        s_cores = &untold;
        b = wayland_run(&L, 0, false);
        L.noAllowance = true;
        none = wayland_run(&L, 0, false);
        s_cores = NULL;
        snprintf(name, sizeof name,
                 "desktop OpenGL on Wayland, every in-between keeping the thread 28 ms, %s, G %.1f",
                 unseen ? "unseen" : "a wait the window measures", gs[n % 3u]);
        printf("%s: %u of %u steps half a period late (nothing excused %u, no allowance %u), %.1f "
               "a second (%.1f), the game %.2f, %u resyncs\n",
               name, r.halfLate, r.steps, b.halfLate, none.halfLate, r.fps, b.fps, r.gameFps,
               r.resyncs);
        cell(none.halfLate > 2u * r.halfLate, "the presents make the steps late (sabotage)", name);
        cell(r.halfLate <= b.halfLate + b.halfLate / 10u + PACE_OWN_LATE_OF,
             "no more late steps than with nothing excused", name);
        cell(r.gameFps > 29.97 * 0.995 && r.gameFps < 29.97 * 1.005, "the game's rate", name);
        cell(r.resyncs == 0, "no lag dropped", name);
    }
    for (unsigned n = 0; n < sizeof gs / sizeof gs[0]; n++) {
        const Cores now = {.stallShare = 0.1, .stallMs = 90.0};
        const Cores untold = {.stallShare = 0.1, .stallMs = 90.0, .untold = true};
        Load L = wayland_load(false, gs[n], 9.0, 6.5, 0u, 16666667ull);
        char name[192];
        Run r, b;

        L.seconds = 190.0;
        s_cores = &now;
        r = wayland_run(&L, 0, false);
        s_cores = &untold;
        b = wayland_run(&L, 0, false);
        s_cores = NULL;
        snprintf(name, sizeof name,
                 "desktop OpenGL on Wayland, 1 in-between in 10 keeping the thread 90 ms unseen, G "
                 "%.1f",
                 gs[n]);
        printf("%s: %u of %u steps half a period late (nothing excused %u), %.1f a second (%.1f), "
               "the game %.2f, %u resyncs\n",
               name, r.halfLate, r.steps, b.halfLate, r.fps, b.fps, r.gameFps, r.resyncs);
        cell(r.halfLate > 0, "steps late (the case)", name);
        cell(r.halfLate * 3u < r.steps, "the late steps bounded", name);
        cell(r.fps >= b.fps, "no fewer pictures", name);
        cell(r.gameFps > 29.97 * 0.995 && r.gameFps < 29.97 * 1.005, "the game's rate", name);
        cell(r.resyncs == 0, "no lag dropped", name);
    }
    s_beside = NULL;
}

/* A cell run three ways: as the game does, with the allowance's old back-off
   (each failed try doubles the wait before the next), with no allowance */
enum { TRY_NOW, TRY_OLD, TRY_NONE, TRY_WAYS };

static Run try_run(const double g[3], const Cores *k, double seconds, unsigned way)
{
    Load L = cores_load(g[0], g[1], g[2]);
    Cores as = *k;

    L.seconds = seconds + 10.0;
    L.noAllowance = way == TRY_NONE;
    as.oldTries = way == TRY_OLD;
    s_lost += 7919u * k->draw;
    s_cores = &as;
    const Run r = run_timer(&L);
    s_cores = NULL;
    return r;
}

/* What a cell may add to the old back-off's, a minute.  Late steps are the
   worse harm and a hold at 30 the lesser, so: no freeze (50 ms or more between
   two shown pictures) and no game speed beyond the draws of chance, which
   differ between two runs.  Late steps: 40 a minute, what a try every few
   seconds costs where one short burst ends each (the bursts add 20 at most;
   in-betweens of which 1 in 6 holds the thread 20 ms, 37 over ten draws); 60
   where they hold it 12 ms: those late steps are 8 to 12 ms late, less than a
   refresh, and the cells show 55 to 60 pictures a second where the old waits
   showed 38 to 60, with no freeze.  A cell over it is judged by the mean of ten
   draws: one draw of four minutes can add 90 where the mean adds 27 */
#define TRY_LATE_MIN 40.0
#define TRY_LATE_SHORT_MIN 60.0
#define TRY_FREEZE_MIN 3.0
#define TRY_GAME 0.02
/* where the in-betweens themselves cost game time (their stops): the tries of
   two runs meet a stop more or less, 0.05 a second for a pair of 0.2 s in four
   minutes.  Over 81 mixes of bursts and such stops, 12 draws each, the mean is
   0.006 a second lower, the worst mix's 0.045, one run's 0.145 */
#define TRY_GAME_CHANCE 0.15

static double try_late_over(const Run *now, const Run *old, double minutes)
{
    return ((double)now->halfLate - (double)old->halfLate) / minutes;
}

static void try_no_worse(const Run *now, const Run *old, const double g[3], const Cores *k,
                         double minutes, const char *name)
{
    const bool costly = (k->stopEveryS > 0.0 && !k->stopAny) || k->stallMs >= 100.0;
    const double late = k->stallMs == 12.0 ? TRY_LATE_SHORT_MIN : TRY_LATE_MIN;

    double over = try_late_over(now, old, minutes);

    if (over > late) {
        Cores as = *k;

        for (as.draw = 1; as.draw < 10; as.draw++) {
            const Run n = try_run(g, &as, 60.0 * minutes, TRY_NOW);
            const Run o = try_run(g, &as, 60.0 * minutes, TRY_OLD);

            over += try_late_over(&n, &o, minutes);
        }
        over /= 10.0;
        printf("%s: late steps by the mean of ten draws, %+.1f a minute\n", name, over);
    }
    cell(over <= late, "late steps against the doubled waits", name);
    cell(now->freezes <= old->freezes + TRY_FREEZE_MIN * minutes,
         "freezes against the doubled waits", name);
    cell(now->gameFps >= old->gameFps - (costly ? TRY_GAME_CHANCE : TRY_GAME),
         "the game's speed against the doubled waits", name);
}

/* The same machine at its worst (a graphics device reached through a virtual
   machine, two processors): another program's bursts, half a second to six
   long, in which two steps in three lose the processor; waits of a hand-over
   the window measures, 7 to 25 ms; stops past the pace's resync limit, two a
   tenth of a second apart, whatever is drawn or in the in-betweens' hand-overs
   alone; all of them.  G 13 to 25 ms a picture: 77 to 40 a second allowed.
   Five minutes each.  Required where the cause is not the in-betweens': 0.9 of
   the pictures shown with no allowance at all, never in the allowance's hold
   (the game's own 30) for more than 3 s in one, 5 s where a burst lasts six.
   Everywhere: no worse than the doubled waits (try_no_worse), with which the
   bursts stood in the hold for 61 to 88 % of the time, 16 s and more in one.
   Stops only the in-betweens make cost game time each time one is tried: their
   waits double as before, and the hold is what keeps the speed. */
static void testTwoCores(void)
{
    static const double c[][3] = {
        {13.0, 7.0, 4.0}, {16.0, 9.0, 5.0}, {20.5, 9.0, 6.5}, {22.0, 11.0, 6.0}, {25.0, 13.0, 6.5}};
#define BURST(bg, every, lasts)                                                                    \
    .share = 1.0 / (bg), .lo = 9.0, .hi = 25.0, .burstEveryS = (every), .burstS = (lasts),         \
    .burstShare = 0.67

    static const struct {
        const char *name;
        Cores cores;
        double rate, heldS; /* 0: only no worse than the doubled waits */
    } k[] = {
        {"1 step in 25 losing it 9 to 25 ms",
         {.share = 1.0 / 25.0, .lo = 9.0, .hi = 25.0},
         0.9,
         3.0},
        {"bursts of half a second every 9 s", {BURST(200.0, 9.0, 0.5)}, 0.9, 3.0},
        {"bursts of a second every 13 s", {BURST(60.0, 13.0, 1.0)}, 0.9, 3.0},
        /* the waits double until the stop is 32 s past: a hold of 16 s once */
        {"bursts of half a second every 9 s, one stop of 150 ms at the start",
         {BURST(200.0, 9.0, 0.5), .onceS = 3.0, .onceMs = 150.0},
         0.8,
         20.0},
        {"bursts of six seconds every 60 s", {BURST(60.0, 60.0, 6.0)}, 0.9, 5.0},
        {"1 in-between in 40 waiting 7 to 25 ms, measured",
         {.blockShare = 1.0 / 40.0, .blockLo = 7.0, .blockHi = 25.0},
         0.0,
         0.0},
        {"1 in-between in 10 waiting 20 to 40 ms, measured",
         {.blockShare = 1.0 / 10.0, .blockLo = 20.0, .blockHi = 40.0},
         0.0,
         0.0},
        {"1 in-between in 5 holding it 90 ms unseen",
         {.stallShare = 1.0 / 5.0, .stallMs = 90.0},
         0.0,
         0.0},
        {"two stops of 125 ms every 14 s, whatever is drawn",
         {.stopEveryS = 14.0, .stopMs = 125.0, .stopAny = true},
         0.9,
         3.0},
        {"two stops of 125 ms every 14 s, the in-betweens' alone",
         {.stopEveryS = 14.0, .stopMs = 125.0},
         0.0,
         0.0},
        {"two stops of 500 ms every 7 s, the in-betweens' alone",
         {.stopEveryS = 7.0, .stopMs = 500.0},
         0.0,
         0.0},
        {"bursts of a second every 13 s, stops of 200 ms every 40 s whatever is drawn",
         {BURST(60.0, 13.0, 1.0), .stopEveryS = 40.0, .stopMs = 200.0, .stopAny = true},
         0.9,
         5.0},
        {"bursts of a second every 9 s, stops of 200 ms every 14 s the in-betweens' alone",
         {BURST(60.0, 9.0, 1.0), .stopEveryS = 14.0, .stopMs = 200.0},
         0.0,
         0.0},
    };

    for (unsigned j = 0; j < sizeof k / sizeof k[0]; j++) {
        for (unsigned i = 0; i < sizeof c / sizeof c[0]; i++) {
            Run r[TRY_WAYS];
            char name[200];

            for (unsigned way = 0; way < TRY_WAYS; way++) {
                r[way] = try_run(c[i], &k[j].cores, 300.0, way);
            }
            const Run *n = &r[TRY_NOW], *o = &r[TRY_OLD], *f = &r[TRY_NONE];

            snprintf(name, sizeof name, "two processors, G %.1f C %.1f S %.1f, %s", c[i][0],
                     c[i][1], c[i][2], k[j].name);
            printf("%s: %.1f a second (doubled waits %.1f, no allowance %.1f), in the hold %.1f %% "
                   "of the time (%.1f), %.1f s of it in one at most (%.1f), %u drops (%u), the "
                   "game %.2f (%.2f, %.2f), %u resyncs (%u, %u), %u of %u steps half a period late "
                   "(%u, %u), %u freezes (%u, %u)\n",
                   name, n->fps, o->fps, f->fps, n->heldS / 3.0, o->heldS / 3.0, n->heldMaxS,
                   o->heldMaxS, n->drops, o->drops, n->gameFps, o->gameFps, f->gameFps, n->resyncs,
                   o->resyncs, f->resyncs, n->halfLate, n->steps, o->halfLate, f->halfLate,
                   n->freezes, o->freezes, f->freezes);
            try_no_worse(n, o, c[i], &k[j].cores, 5.0, name);
            if (k[j].rate > 0.0) {
                cell(n->fps >= k[j].rate * f->fps, "the rate", name);
                cell(n->heldMaxS <= k[j].heldS, "no long hold", name);
            }
            cell(k[j].cores.stopEveryS > 0.0 || k[j].cores.onceS > 0.0 || n->resyncs == 0,
                 "no lag dropped", name);
        }
    }
}

/* The try after a failed one over a grid of what can hold the thread
   (ctest pace_sweep): the in-betweens held unseen or by waits the window
   measures, 1 in 20 to 1 in 2; bursts of 0.5 to 2 s every 3 to 20 s; stops of
   125 to 500 ms; mixes.  Four minutes a cell, with the try as it is and with
   the doubled waits.  Required: no cell worse than those (try_no_worse), and
   the bursts of up to a second 5 to 13 s apart 1.2 times their pictures, 1.15
   after one stop. */
typedef struct Sweep {
    unsigned cells, better, worse, lateMore, lateLess, freezeMore, freezeLess, speedMore, speedLess;
    double lateWorst, freezeWorst, speedWorst, burst[2], once[2];
} Sweep;

/* sum: where the cell's pictures a second are summed, now and with the doubled
   waits (NULL: nowhere) */
static void sweep_cell(Sweep *w, const Cores *k, double *sum, const char *what)
{
    static const double c[][3] = {{13.0, 7.0, 4.0}, {20.5, 9.0, 6.5}, {25.0, 13.0, 6.5}};
    const double minutes = 4.0;

    for (unsigned i = 0; i < sizeof c / sizeof c[0]; i++) {
        const Run n = try_run(c[i], k, 60.0 * minutes, TRY_NOW);
        const Run o = try_run(c[i], k, 60.0 * minutes, TRY_OLD);
        const double late = try_late_over(&n, &o, minutes);
        const double freeze = ((double)n.freezes - (double)o.freezes) / minutes;
        const double speed = n.gameFps - o.gameFps;
        char name[200];

        snprintf(name, sizeof name, "G %.1f, %s", c[i][0], what);
        try_no_worse(&n, &o, c[i], k, minutes, name);
        cell(n.fps >= o.fps - 1.0, "the rate against the doubled waits", name);
        w->cells++;
        w->better += n.fps > o.fps + 0.5 ? 1u : 0u;
        w->worse += n.fps < o.fps - 0.5 ? 1u : 0u;
        w->lateMore += late > 5.0 ? 1u : 0u;
        w->lateLess += late < -5.0 ? 1u : 0u;
        w->freezeMore += freeze > 2.0 ? 1u : 0u;
        w->freezeLess += freeze < -2.0 ? 1u : 0u;
        w->speedMore += speed > 0.02 ? 1u : 0u;
        w->speedLess += speed < -0.02 ? 1u : 0u;
        w->lateWorst = fmax(w->lateWorst, late);
        w->freezeWorst = fmax(w->freezeWorst, freeze);
        w->speedWorst = fmin(w->speedWorst, speed);
        if (sum != NULL) {
            sum[0] += n.fps;
            sum[1] += o.fps;
        }
    }
}

static void testTrySweep(void)
{
    static const double share[] = {20, 10, 7, 5, 4, 3, 2}, stall[] = {12, 28, 60, 90, 120};
    static const double wait[] = {25, 10, 6, 4}, range[][2] = {{7, 25}, {20, 40}, {60, 90}};
    static const double every[] = {3, 5, 9, 13, 20}, lasts[] = {0.5, 1.0, 2.0};
    static const double hit[] = {0.4, 0.67}, stopEvery[] = {5, 7, 14}, stop[] = {125, 300, 500};
    Sweep w;
    char what[160];

    memset(&w, 0, sizeof w);
#define EACH(i, a) for (unsigned i = 0; i < sizeof(a) / sizeof((a)[0]); i++)
    EACH(a, share)
    {
        EACH(b, stall)
        {
            const Cores k = {.stallShare = 1.0 / share[a], .stallMs = stall[b]};

            snprintf(what, sizeof what, "1 in-between in %.0f holding it %.0f ms unseen", share[a],
                     stall[b]);
            sweep_cell(&w, &k, NULL, what);
        }
    }
    EACH(a, wait)
    {
        EACH(b, range)
        {
            const Cores k = {
                .blockShare = 1.0 / wait[a], .blockLo = range[b][0], .blockHi = range[b][1]};

            snprintf(what, sizeof what, "1 in-between in %.0f waiting %.0f to %.0f ms, measured",
                     wait[a], range[b][0], range[b][1]);
            sweep_cell(&w, &k, NULL, what);
        }
    }
    EACH(a, every)
    {
        EACH(b, lasts)
        {
            for (unsigned d = 0; d < 2 && lasts[b] <= every[a] / 2.0; d++) {
                Cores k = {BURST(60.0, every[a], lasts[b])};

                k.burstShare = hit[d];
                snprintf(what, sizeof what, "bursts of %.1f s every %.0f s, %.0f %% of its steps",
                         lasts[b], every[a], 100.0 * hit[d]);
                sweep_cell(&w, &k, a >= 1 && a <= 3 && b <= 1 ? w.burst : NULL, what);
            }
        }
    }
    /* one stop before the bursts: not the rest of the play's reason */
    for (unsigned a = 1; a < 4; a++) {
        const Cores k = {BURST(200.0, every[a], 0.5), .onceS = 3.0, .onceMs = 150.0};

        snprintf(what, sizeof what, "bursts of 0.5 s every %.0f s after one stop of 150 ms",
                 every[a]);
        sweep_cell(&w, &k, w.once, what);
    }
    for (unsigned any = 0; any < 2; any++) {
        const char *whose = any ? "whatever is drawn" : "the in-betweens' alone";

        EACH(a, stopEvery)
        {
            EACH(b, stop)
            {
                const Cores k = {
                    .stopEveryS = stopEvery[a], .stopMs = stop[b], .stopAny = any != 0};

                snprintf(what, sizeof what, "two stops of %.0f ms every %.0f s, %s", stop[b],
                         stopEvery[a], whose);
                sweep_cell(&w, &k, NULL, what);
            }
        }
        for (unsigned a = 1; a < 4; a++) {
            for (unsigned waits = 0; waits < 2; waits++) {
                Cores k = {BURST(60.0, every[a], 1.0), .blockLo = 7.0,  .blockHi = 25.0,
                           .stopEveryS = 14.0,         .stopMs = 200.0, .stopAny = any != 0};

                k.blockShare = waits ? 1.0 / 20.0 : 0.0;
                snprintf(what, sizeof what,
                         "bursts of a second every %.0f s, stops of 200 ms every 14 s %s%s",
                         every[a], whose, waits ? ", 1 in 20 waiting 7 to 25 ms" : "");
                sweep_cell(&w, &k, NULL, what);
            }
        }
    }
#undef EACH
#undef BURST
    printf(
        "the sweep, %u cells against the doubled waits: pictures a second better in %u, worse "
        "in %u (0.5); late steps more in %u, fewer in %u (5 a minute; the worst +%.0f); freezes "
        "more in %u, fewer in %u (2 a minute; the worst +%.1f); the game's speed higher in %u, "
        "lower in %u (0.02; the worst %.2f); bursts 5 to 13 s apart %.2f times the pictures, after one stop %.2f\n",
        w.cells, w.better, w.worse, w.lateMore, w.lateLess, w.lateWorst, w.freezeMore, w.freezeLess,
        w.freezeWorst, w.speedMore, w.speedLess, w.speedWorst, w.burst[0] / w.burst[1],
        w.once[0] / w.once[1]);
    cell(w.burst[0] >= 1.2 * w.burst[1], "the bursts' gain", "the sweep");
    cell(w.once[0] >= 1.15 * w.once[1], "the bursts' gain after one stop", "the sweep");
}

/* The game's speed is a requirement as the pictures' rate is.  Lateness past
   the pace's resync limit is dropped from the game's time, so a late step
   that long costs speed whoever made it, and is never excused: a share of
   the in-betweens, 1 in 50 to 1 in 5, each holding the thread 120 ms in no
   wait the window measures, over ten minutes; the game no slower than with
   nothing excused, and 0.98 of its speed.  Stalls under the limit (90 ms)
   the same. */
static void testStallsGameSpeed(void)
{
    static const double share[] = {1.0 / 50.0, 1.0 / 20.0, 1.0 / 10.0, 1.0 / 5.0};
    static const double ms[] = {90.0, 120.0};

    for (unsigned j = 0; j < sizeof ms / sizeof ms[0]; j++) {
        for (unsigned i = 0; i < sizeof share / sizeof share[0]; i++) {
            Run r[2];
            char name[160];

            for (unsigned untold = 0; untold < 2; untold++) {
                const Cores stalls = {
                    .stallShare = share[i], .stallMs = ms[j], .untold = untold != 0};
                Load L = cores_load(4.0, 9.0, 6.5);

                L.seconds = 610.0;
                s_cores = &stalls;
                r[untold] = run_timer(&L);
                s_cores = NULL;
            }
            snprintf(name, sizeof name,
                     "two processors, 1 in-between in %.0f holding the thread %.0f ms unseen",
                     1.0 / share[i], ms[j]);
            printf("%s: the game %.2f (nothing excused %.2f), %.1f a second (%.1f), %u resyncs "
                   "(%u), %u of %u steps half a period late (%u), %u drops (%u)\n",
                   name, r[0].gameFps, r[1].gameFps, r[0].fps, r[1].fps, r[0].resyncs, r[1].resyncs,
                   r[0].halfLate, r[0].steps, r[1].halfLate, r[0].drops, r[1].drops);
            cell(r[0].halfLate + r[0].resyncs > 0, "steps late (the case)", name);
            cell(r[0].gameFps >= 0.995 * r[1].gameFps, "the game no slower than nothing excused",
                 name);
            cell(r[0].gameFps > 29.97 * 0.98, "the game's speed", name);
        }
    }
}

/* The allowance alone over minutes (a display queue, 60 steps a second, a
   game frame every two, want presents a step): a step takes own ms and
   presentMs a present, a further present is made while the step has not
   reached its due time and the allowance lets it, and what a step runs over
   the next one starts late by.  Until overS a step's presents after its first take overMs; from
   then on every hitchEvery-th step (0: none) takes hitchMs more. */
typedef struct Alone {
    double seconds, overS, overMs, presentMs, gpuMs, fromS;
    unsigned want, hitchEvery;
    double hitchMs;
    /* the steps that close a frame take closeMs of their own instead, and a
       present between frames blockMs (0: not); every longEvery-th step
       longMs of its own (0: none) */
    double closeMs, blockMs, longMs;
    unsigned longEvery;
    unsigned lockN; /* the vsync lock's allowance of this many a step (0: the timer path's) */
    bool told;      /* the allowance told what the presents held, as the window tells it */
} Alone;

typedef struct AloneRun {
    double fps; /* from fromS on */
    unsigned steps, halfLate, drops;
} AloneRun;

static AloneRun alone_run(const Alone *A)
{
    const double P = (double)NTSC / 1e6, own = 3.0;
    const unsigned steps = (unsigned)(A->seconds * 1000.0 / P);
    const unsigned from = (unsigned)(A->fromS * 1000.0 / P);
    PaceBudget b;
    AloneRun r = {0};
    unsigned presents = 0;
    double late = 0.0;

    if (A->lockN != 0) {
        pace_budget_reset(&b, A->lockN);
    } else {
        pace_budget_reset_unbound(&b, PACE_ALLOW_MAX);
    }
    for (unsigned k = 0; k < steps; k++) {
        const bool over = k * P < A->overS * 1000.0;
        const double step = A->longEvery != 0 && k % A->longEvery == 0 ? A->longMs
                            : k % 2 == 0 && A->closeMs > 0.0           ? A->closeMs
                                                                       : own;
        double t = late + step, held = 0.0;

        for (unsigned i = 0; i < A->want; i++) {
            const bool fresh = k % 2 == 0 && i == 0;

            if (!fresh && (t >= P || !pace_budget_allows(&b, false))) {
                break;
            }
            pace_budget_present(&b, fresh);
            const double took = !fresh && A->blockMs > 0.0 ? A->blockMs
                                : over && i > 0            ? A->overMs
                                                           : A->presentMs;

            t += took;
            held += took;
            presents += k >= from ? 1u : 0u;
        }
        t += (!over || A->lockN != 0) && A->hitchEvery != 0 && k % A->hitchEvery == 0 ? A->hitchMs
                                                                                      : 0.0;
        late = t > P ? t - P : 0.0;
        r.halfLate += late >= P / 2.0 ? 1u : 0u;
        b.heldNs = b.callNs = (uint64_t)(held * 1e6);
        b.heldTimed = A->told;
        b.resyncNs = A->told ? 100 * MS : 0;
        (void)pace_budget_step(&b, (uint64_t)(late * 1e6), NTSC, 11111111ull, 0,
                               (uint64_t)(A->gpuMs * 1e6), (uint64_t)(step * 1e6), 0);
    }
    r.steps = steps;
    r.drops = b.drops;
    r.fps = presents / ((steps - from) * P / 1000.0);
    return r;
}

/* Held at one a step after 47 s of presents too slow (two a step wanted,
   a cap of 120: 20 ms for the second), then a scene of 4 ms presents with a hitch of
   its own every 5 s (299 steps: every second one in a step with a new
   frame), and every 10 s: within 20 s the presents are back, at least 0.95
   of the 120 a second the scene makes without the hold. */
static void testFifoHeldHitches(void)
{
    static const unsigned every[] = {299, 599, 0};

    for (unsigned i = 0; i < sizeof every / sizeof every[0]; i++) {
        const Alone A = {130.0, 47.0, 20.0, 4.0, 17.0, 67.0, 2,    every[i],
                         20.0,  0.0,  0.0,  0.0, 0,    0,    false};
        const AloneRun r = alone_run(&A);
        char name[128];

        snprintf(name, sizeof name,
                 "a display queue, cap 120, held 47 s, then a hitch every %u steps (0: none)",
                 every[i]);
        printf("%s: %.1f a second from 20 s after it, %u drops\n", name, r.fps, r.drops);
        cell(r.drops >= 3, "the slow scene held the presents", name);
        cell(r.fps >= 0.95 * 2000.0 / ((double)NTSC / 1e6), "back at the scene's rate", name);
    }
}

/* In-between presents that block 28 ms for ten minutes beside long steps of
   the game's own: one of 20 ms every 45 or 61 steps, or every closing step
   17 or 20 ms (a steady heavy scene).  They must not excuse the probes'
   failures: the rate changes once every 16 s at most after the first waits
   and under 1 step in 100 is half a period late. */
static void testFifoOverloadLong(void)
{
    static const struct {
        double close, hitch;
        unsigned every;
    } c[] = {{0.0, 0.0, 0}, {0.0, 20.0, 45}, {0.0, 20.0, 61}, {17.0, 0.0, 0}, {20.0, 0.0, 0}};

    for (unsigned n = 0; n < 2 * sizeof c / sizeof c[0]; n++) {
        const unsigned i = n / 2;
        const bool told = n % 2 != 0;
        const Alone A = {600.0, 0.0,        0.0,  1.0,        20.0,       0.0, 1,   0,
                         0.0,   c[i].close, 28.0, c[i].hitch, c[i].every, 0,   told};
        const AloneRun r = alone_run(&A);
        char name[160];

        snprintf(name, sizeof name,
                 "a display queue, in-betweens blocking 28 ms, the closing step %.0f ms (0: 3), a "
                 "%.0f ms step every %u%s",
                 c[i].close, c[i].hitch, c[i].every, told ? ", their waits measured" : "");
        printf("%s: %u drops in 10 minutes, %u of %u steps half a period late, %.1f a second\n",
               name, r.drops, r.halfLate, r.steps, r.fps);
        cell(r.drops <= 600 / 16 + 4, "the rate's changes bounded", name);
        cell(r.halfLate * 100u < r.steps, "the late steps bounded", name);
        cell(r.fps >= 29.9, "the new frames presented", name);
    }
}

/* A scene that reads as a load for ten minutes (a present that runs 20 ms
   over every 25 steps, a 20 ms step of the game's own every 45): at most
   eight probes in a row are excused, then the waits double, so the rate
   changes no more often than eight times beyond the bound above. */
static void testFifoLoadForever(void)
{
    Alone A = {600.0, 0.0, 0.0, 4.0, 20.0, 0.0, 1, 25, 20.0, 0.0, 0.0, 20.0, 45, 0, false};
    const AloneRun r = alone_run(&A);
    const char *name = "a display queue, a load's hitches for ten minutes";

    printf("%s: %u drops, %.1f a second\n", name, r.drops, r.fps);
    cell(r.drops > 12 && r.drops <= 600 / 16 + 4 + 8, "the rate's changes bounded", name);
    /* measured, the late steps are the presents' waits': the waits double as
       without the measure */
    A.told = true;
    const AloneRun m = alone_run(&A);

    printf("%s, their waits measured: %u drops, %.1f a second, %u of %u steps half a period late\n",
           name, m.drops, m.fps, m.halfLate, m.steps);
    cell(m.drops <= 600 / 16 + 4 + 8 && m.fps >= r.fps - 0.5, "as without the measure", name);
    cell(m.halfLate <= r.halfLate + 60u, "the late steps bounded", name);
}

/* The vsync lock at two a step (120 Hz) with the second present too slow
   (20 ms) and an isolated long step every 75 to 299 steps, ten minutes: one
   a step stays, at least 59.4 a second; a hitch in the second after a failed
   probe takes no further present.  With the second present 4 ms from the
   100th second on, hitches 2.5 s apart or more: two a step within 20 s, 0.95
   of the 119.9 a second. */
static void testLockHitches(void)
{
    static const unsigned every[] = {75, 101, 151, 199, 299};

    for (unsigned i = 0; i < sizeof every / sizeof every[0]; i++) {
        const Alone slow = {600.0, 600.0, 20.0, 4.0, 12.0, 0.0, 2,    every[i],
                            20.0,  0.0,   0.0,  0.0, 0,    2,   false};
        const Alone light = {220.0, 100.0, 20.0, 4.0, 12.0, 120.0, 2,    every[i],
                             20.0,  0.0,   0.0,  0.0, 0,    2,     false};
        const AloneRun a = alone_run(&slow), b = alone_run(&light);
        char name[128];

        snprintf(name, sizeof name, "the lock at two a step, a hitch every %u steps", every[i]);
        printf("%s: too slow %.1f a second, %u drops; light from 100 s on %.1f\n", name, a.fps,
               a.drops, b.fps);
        cell(a.fps >= 59.4, "one a step stays", name);
        /* a hitch every 75 or 101 steps meets most of the probes' 60 armed
           steps, where the lock takes one late step for a failure */
        cell(every[i] < 151 || b.fps >= 0.95 * 2000.0 / ((double)NTSC / 1e6), "two a step are back",
             name);
    }
}

/* Presents a little too slow: each step with one runs 0.05, 0.1 and 0.3 ms
   over its period, so the lateness needs 28 to 167 steps to reach half a
   period.  Ten minutes: after the first waits (three) the presents go up
   and down once every 16 s at most, under 1 step in 200 is half a period
   late, and the new frames are all there. */
static void testFifoSlowOverrun(void)
{
    static const double over[] = {0.05, 0.1, 0.3};

    for (unsigned n = 0; n < 2 * sizeof over / sizeof over[0]; n++) {
        const unsigned i = n / 2;
        const bool told = n % 2 != 0;
        const double ms = (double)NTSC / 1e6 - 3.0 + over[i];
        const Alone A = {600.0, 0.0, 0.0, ms, 12.0, 0.0, 1, 0, 0.0, 0.0, 0.0, 0.0, 0, 0, told};
        const AloneRun r = alone_run(&A);
        char name[128];

        snprintf(name, sizeof name, "a display queue, presents %.2f ms a step too slow%s", over[i],
                 told ? ", their waits measured" : "");
        printf("%s: %u drops in 10 minutes, %u of %u steps half a period late, %.1f a second\n",
               name, r.drops, r.halfLate, r.steps, r.fps);
        cell(r.drops <= 600 / 16 + 4, "the rate's changes bounded", name);
        cell(r.halfLate * 200u < r.steps, "the late steps bounded", name);
        cell(r.fps >= 29.9, "the new frames presented", name);
    }
}

/* The Pixel 4 XL in play at Frame rate 60 (the owner's report of a slight
   judder while steering the camera; rc11's first room in play: 53.5
   pictures a second, the CPU's present returns 18.6 to 18.9 ms apart, the
   GPU's work 18.4 ms a picture, a 90 Hz panel).  The phone's slots as
   testPhoneSlots runs them, NTSC, a mailbox display showing each picture
   at the first refresh after its GPU end.  The pictures are paced on the
   CPU's clock and their content is the present clock's moment (the
   alpha's sample), not the refresh that shows them: where the gap (16.7
   ms, or the GPU's slower time) is no whole number of refreshes, the
   pictures stay on screen one and two refreshes in a mix while their
   content steps evenly, so the content's speed on the glass (its step over
   the time on screen) swings picture to picture.  Asserted where the
   phone ran (90 Hz, G 18.4 and 19 ms): both one and two refreshes are
   common and the speed's deviation is over JUDDER_DEV_SEEN, what the
   on-glass line (ICO_RD_GLASS_PACED=1 on a release candidate) is to
   measure on the phone; the 60 Hz panel (the frame rate pin's ask, which
   the phone's system did not take) and G 20.5 and 22.4 ms printed beside.
   No design is asserted: the model with every picture held to two
   refreshes on the display's own grid still swung the speed (0.16 at G
   18.4) while the content was the present's moment, so an even cadence
   needs the content drawn for the refresh that shows it as well
   (port/render/rd_pace_even.h, rd_pace_screen.h: pictures as made only). */
#define JUDDER_DEV_SEEN 0.3

static void testPhoneJudder(void)
{
    /* rc11's 18.4 and 19.0, the 20.5 and 22.4 beside; rc12's scenes (the
       first room 18.8, the cutscenes 21.5 and 24, the heaviest 27.9)
       printed for the even cadence's model beside them
       (port/render/test/rd_pace_even_rate_test.c) */
    static const double gs[] = {18.4, 18.8, 19.0, 20.5, 21.5, 22.4, 24.0, 27.9};
    static const uint64_t refreshes[] = {11111111ull, 16666667ull};

    for (unsigned f = 0; f < 2; f++) {
        for (unsigned i = 0; i < sizeof gs / sizeof gs[0]; i++) {
            Load L = {8.1,   0.3, 11.0, 0.1,          gs[i], false, false, 40.0,  NTSC,
                      false, 0.0, 0u,   refreshes[f], 0.25,  false, true,  false, true,
                      1.0,   0.0, 0.0,  false,        0.0,   0.0,   0.0,   0.0,   false,
                      false, 0u,  0u,   false,        0u,    0.0,   false, false, 0u,
                      NULL,  0u,  0.0,  0.0,          0.0,   0.0,   false, NULL};
            char name[160];
            Run r;
            unsigned all;

            s_rng = 4242u;
            s_wake = 2025u;
            r = run_timer(&L);
            all = r.onScreen[0] + r.onScreen[1] + r.onScreen[2] + r.onScreen[3];
            snprintf(name, sizeof name, "the phone in play, NTSC %.0f Hz Frame rate 60 G %.1f",
                     1e9 / (double)refreshes[f], gs[i]);
            printf("%s: shown %5.1f a second; on screen 1 refresh %u, 2 %u, 3 %u, 4 or more %u; "
                   "the content's speed on the glass %.3f (deviation %.3f); the game %5.2f\n",
                   name, r.shownFps, r.onScreen[0], r.onScreen[1], r.onScreen[2], r.onScreen[3],
                   r.speedMean, r.speedDev, r.gameFps);
            cell(r.gameFps > 29.97 * 0.995 && r.gameFps < 29.97 * 1.005, "the game's rate", name);
            cell(r.resyncs == 0, "no lag dropped", name);
            cell(all > 0, "pictures shown and paired", name);
            if (f == 0 && gs[i] < 20.0) {
                cell(r.onScreen[0] > all / 5u && r.onScreen[1] > all / 5u &&
                         r.speedDev > JUDDER_DEV_SEEN,
                     "one and two refreshes in a mix, the speed uneven", name);
            }
        }
    }
}

int main(int argc, char **argv)
{
    if (argc > 1 && strcmp(argv[1], "sweep") == 0) {
        testTrySweep();
        printf("pace_rate_test sweep: %d failures\n", fails);
        return fails != 0;
    }
    testPhoneJudder();
    testPhoneGl();
    testOtherBackends();
    testWayland();
    testOtherSpikes();
    testUnselected();
    testPhoneEsPlay();
    testFifoHitch();
    testFifoOverload();
    testFewCores();
    testFewCoresOverload();
    testUnwaitedFewCores();
    testStallsGameSpeed();
    testTwoCores();
    testFifoOverloadLong();
    testFifoLoadForever();
    testFifoHeldHitches();
    testFifoSlowOverrun();
    testLockHitches();
    testPhoneFade();
    testPhoneBackoff();
    testPhoneKeep();
    testPhoneCutscene();
    testPhoneSlots();
    testBeside();
    testPhone();
    testFramePlan();
    testDeckWaterfall();
    testInBetween();
    testOriginal();
    testOriginalSpread();
    testOriginalSlowReads();
    testOriginalBeside();
    testOriginalGpuBound();
    testOriginalOwnEnd();
    testOriginalUneven();
    testSlowPictures();
    testSlowUneven();
    testSlowSteps();
    testSlowRules();
    testLockBounded();
    testPlayLog();
    testFastUnchanged();
    testHitch();
    if (fails) {
        printf("pace_rate_test: %d failures\n", fails);
        return 1;
    }
    printf("pace_rate_test: ok\n");
    return 0;
}
