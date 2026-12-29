/*
 * port/platform/pace_policy.h
 *
 * The window's "is a present slow" decision, free of SDL so a
 * unit test checks it. A present with vsync on blocks up to one display
 * refresh, so slow means a cost above max(refresh, period) + period / 2; with
 * an effects program loaded (ReShade, vkBasalt: rhi_injector_name() != NULL)
 * each present also runs the program's passes, so the threshold is
 * max(refresh, period) + refresh + period / 2.
 *
 * The cost is smoothed (the median of the last 8 presents, so one spike
 * changes nothing) and the state has hysteresis: it turns on after 3 presents
 * in a row above the threshold and off when the median falls below 80 % of it.
 */
#ifndef ICO_PLATFORM_PACE_POLICY_H
#define ICO_PLATFORM_PACE_POLICY_H

#include <limits.h>
#include <stdbool.h>
#include <stdint.h>

#define PACE_HIST_LEN 8
#define PACE_ENTER_COUNT 3

/* Zero-initialise before the first call. */
typedef struct PaceHist {
    uint64_t cost[PACE_HIST_LEN];
    unsigned count; /* valid entries, up to PACE_HIST_LEN */
    unsigned next;  /* where the next cost goes */
    unsigned over;  /* consecutive presents with the median above the threshold */
    bool slow;      /* the state last returned */
} PaceHist;

/* The slow threshold in nanoseconds. */
uint64_t pace_slow_threshold(uint64_t refreshNs, uint64_t periodNs, bool injector);

/* Records one present's cost and returns whether presents are slow now. */
bool pace_slow_present(PaceHist *h, uint64_t costNs, uint64_t refreshNs, uint64_t periodNs,
                       bool injector);

/* One cost into the history's ring (count and next only; over and slow
 * untouched) and the median of the last PACE_HIST_LEN: window_host.c's GPU
 * time a timed presented replay for the present allowance's GPU figure. */
uint64_t pace_hist_add(PaceHist *h, uint64_t costNs);

/* The mean of the history's costs (0: none) */
uint64_t pace_hist_mean(const PaceHist *h);

/* The GPU's time a picture the pipe plans the further pictures by under
 * the idle ask (pace_rt_fill): the larger of the records' median and their
 * mean.  The GPU's pictures come at its mean time when it is full, and its
 * times run longer than the median (rc33 :884: the median 20.5 ms, the mean
 * 21.9, the worst 37): a pipe planned by the median puts a further
 * picture where the next new frame's own picture then waits for the GPU. */
uint64_t pace_rt_fill_gpu_ns(const PaceHist *h);

/* The GPU's time between timed replays in a 10 s block (window_host.c
 * perf_drain; the line 'window: GPU between replays: ...',
 * pace_gpu_gap_text): each replay's GPU span (rd.h RdPerfRecord.gpuMs,
 * its first timestamp to its last) and its first stamp less the replay
 * before's last (gpuGapNs).  Over PACE_GPU_IDLE_NS the GPU was idle before
 * it (waiting for its submit: the CPU side); under 0 its first stamp was
 * written before the one before ended, so its span counts that end too and
 * the GPU's own time a replay is the span less the overlap.  A replay's
 * first stamp is a bottom-of-pipe stamp (the Vulkan backend's every
 * stamp), written once the earlier commands are done, so a driver that
 * keeps that rule shows no overlap and the step rule's GPU time a picture
 * (the median span less the display wait, PaceRtAsk.gpuNs; rd.h
 * rd_perf_pace_gpu_ms) is the GPU's whole time per picture without the
 * present's own list's wait for the window's image.  On a driver whose
 * stamps run ahead of that wait (a Mali: its first stamp of the present's
 * list is written before the acquire's semaphore is waited for) the wait
 * lands in the present figure instead and the pacing input holds it, as it
 * did before v0.10.5 (the same input, not a regression; the slow-scene
 * rule counts the present pass out for that reason, window_scene.h) */
#define PACE_GPU_IDLE_NS 50000ll

/* Issue 123: the gaps of the replays right after a present that blocked
 * (the GPU's time across the stall itself), the first PACE_GPU_GAP_STALLS
 * of a block kept */
#define PACE_GPU_GAP_STALLS 8u

typedef struct PaceGpuGap {
    unsigned n;       /* replays with a gap */
    unsigned idle;    /* of them, after an idle GPU */
    unsigned overlap; /* of them, begun before the one before ended */
    unsigned across;  /* of them, timed across replays without timestamps */
    uint64_t idleNs, idleMaxNs, overlapNs, spanNs;
    unsigned stalls; /* pace_gpu_gap_stall's, every one counted */
    /* pace_gpu_gap_keep's: the replays after a keep frame, and of them the
       ones after an idle GPU, their idle; keepRun* the same for the replays
       that are a keep frame's too (a stage load holds the picture: the GPU
       has nothing else to draw) */
    unsigned keepAfter, keepIdle, keepRun, keepRunIdle;
    uint64_t keepIdleNs, keepRunIdleNs;
    int64_t stallNs[PACE_GPU_GAP_STALLS];
} PaceGpuGap;

/* One replay's span and gap into the block's sums; skipped: the replays
   without timestamps between it and the timed one before
   (RdPerfRecord.gpuGapSkipped; the gap holds their GPU work too) */
void pace_gpu_gap_add(PaceGpuGap *g, uint64_t spanNs, int64_t gapNs, unsigned skipped);
/* The replay just added came after a keep frame's (window_host.c
   perf_drain: the record before it had keep set); its gap counted again,
   and apart when it is a keep frame's itself (keep) */
void pace_gpu_gap_keep(PaceGpuGap *g, int64_t gapNs, bool keep);
/* The gap of the replay after a present that blocked (window_stall.c) */
void pace_gpu_gap_stall(PaceGpuGap *g, int64_t gapNs);

/* "N timed replays after the one before: the GPU idle before I of them (A
 * ms on average, the longest L ms), K begun before the one before ended
 * (by O ms on average: their spans count that end too); the GPU's time a
 * replay past the one before's end E ms, its span S ms" ("" with none),
 * then "; C of them timed across untimed replays" when C is above 0,
 * "; K after a keep frame, the GPU idle before I of them (T s in all)" when
 * K is above 0, and
 * "; across the 3 stalls: the GPU was idle 301.2, 298.0, 310.5 ms before
 * the next replay" when stalls were noted (past PACE_GPU_GAP_STALLS: "the
 * first 8 of the 11 stalls"; a gap under 0 reads as its negative); the
 * length snprintf would write */
int pace_gpu_gap_text(const PaceGpuGap *g, char *out, unsigned len);
/* The buffer the window gives pace_gpu_gap_text (window_host.c perf_log):
   the longest text, every count at 10 digits and 8 stalls of -60 s, fits
   (pace_policy_test testGpuGap) */
#define PACE_GPU_GAP_TEXT_MAX 1024u

/* ------------------------------------------------------------------------
 * The present allowance (docs/port/DISPLAY_ALLOWANCE.md): the presents of a
 * frame already shown (the in-between ones, optional) a simulation step may
 * make, on the timer path and under the vsync lock alike, so the simulation
 * (and the audio, whose clock is the simulation's) never falls behind real
 * time for them.  A present of a new frame is always allowed (the
 * late-present skip, pace_late_skip, is the only rule that leaves one out).
 *
 * A step is late when it ends (the next step's start) half a period or more
 * past its due time and it made at least one optional present: a late step
 * of new frames only (a game hitch's catch-up, a load) is not the optional
 * presents' doing and no allowance would help it.  Excused: a step whose
 * last present waited a quarter of a refresh or more for the display and
 * that is less than a refresh late, as the lock's skip guard has it; that
 * lateness is the display's own wait, not the renderer being slow.  The
 * display's wait is the acquire and the present on Vulkan, D3D12 and
 * D3D11; on a backend whose fence waits hold it too (OpenGL: the driver
 * blocks in glClientWaitSync for FIFO's queue, RhiStats
 * .fenceWaitsHoldDisplay) the caller passes the whole wait.
 *
 * A drop needs lateness that lasts (issue 130, v0.9.1: one hitch held an
 * uncapped 4090 at 60 for the rest of the session): the first late step
 * only arms it (arm = PACE_ALLOW_HOLD), and a second late step while armed
 * (within PACE_ALLOW_HOLD steps of the one before) drops the allowance to
 * one below that step's presents (allow = presents - 1, no higher than
 * max), held there PACE_ALLOW_HOLD steps, armed again.  The second may be
 * a step of new frames only (the GPU's queue still behind the in-betweens
 * that armed it: the new frame's present waits for it): then one below the
 * arming step's presents, when that lowers the allowance (the timer path's
 * whole-number allowance asks more of such a step, below).  A failed
 * probe's drop back to the level held before it leaves nothing armed.  A machine late
 * every step (cap 120 with two presents a step that empty the audio's lead,
 * the GPU-bound lock at 30) drops at its second late step, one step after
 * v0.8.6's rule did.
 *
 * The climb is a probe, whatever the GPU's time, wherever the presents are
 * not paced by the GPU (below): under the lock (issue 126, v0.9.6) and on
 * the timer path.  probeWait steps on time after a drop (the hold's
 * PACE_ALLOW_HOLD among them; PACE_PROBE_WAIT at first) the allowance goes
 * straight back to where it started (max = n under the lock, unbound on the
 * timer path) and is watched (probeLeft).  A probe that fails (a drop
 * while watched: probeFailed the steps since the climb) doubles probeWait,
 * to PACE_PROBE_WAIT_MAX at most; one that holds sets it back to
 * PACE_PROBE_WAIT.  Under the lock it is watched PACE_ALLOW_CLIMB_STEP
 * steps and starts armed: one late step fails it.  On the timer path it is
 * watched PACE_PROBE_WAIT_MAX steps (presents a tenth of a millisecond too
 * slow a step need 80 steps and more to end one half a period late) and
 * takes the two late steps every drop takes, but one alone in its first
 * PACE_PROBE_FIRST steps when the probe before failed.  There
 *   - a late step of new frames only arms and confirms when its present
 *     itself made it half a period later (lateNs against prevLateNs + stepNs
 *     - periodNs) with an in-between made in the PACE_ALLOW_HOLD steps
 *     before: the new frame waited for the GPU behind it.  Else it is the
 *     game's own long step or what an earlier step left, one hitch either
 *     way, and neither counts against the presents nor as on time;
 *   - a probe failed by a load is made again after the same wait: a step of
 *     the game's own of a period or more (stepNs less readsNs) within
 *     PACE_ALLOW_HOLD steps of its late steps, and PACE_PROBE_FINE steps
 *     with an in-between on time between the two; PACE_PROBE_EXCUSES times
 *     in a row at most, so a scene of long steps cannot keep a machine that
 *     does not keep up at the first wait.
 *   - a probe that failed by a burst after a clean run is made again after
 *     PACE_PROBE_SOON steps, the hold alone, its wait not doubled.  All of:
 *     PACE_DROP_SHARE decided the drop (late past the presents' measured
 *     waits, no game time lost); of the probe's steps before its last
 *     PACE_OWN_LATE_OF, with an in-between or without, 1 in PACE_PROBE_CLEAN
 *     at most ended half a period late, and there were PACE_PROBE_CLEAN_MIN
 *     of them; and no step with an in-between lost game time in the last
 *     PACE_PROBE_LOST_FOR steps, or none since a probe last held (sinceLost).
 *     Another program's burst comes at once, after
 *     steps on time, and the doubled waits held play at the game's own 30
 *     for 16 s after it.  In-betweens that hold the thread themselves are
 *     late all through the probe, by waits the window measures, or by whole
 *     lost steps: those waits double as ever.
 * An isolated late step while held only pauses the count to the probe; a
 * drop starts it again.
 *
 * On the timer path's whole-number allowance a step half a period late past
 * what its presents are measured to have held the game thread (heldNs, the
 * caller's) has no wait of theirs to show for it.  What made it late is not
 * known (a late wake, or the processor lost in a hand-over that waited for
 * nothing, read the same), so it counts neither against the presents nor as
 * on time while it is rare: until a quarter of the last steps with an
 * in-between were such (PACE_OWN_LATE_MOST).  Never at the pace's resync
 * limit or past it (resyncNs): that lateness is dropped from the game's
 * time, and the game's speed is a requirement as the pictures' rate is.
 * Paced by the GPU's time (below) the same holds of a step with an
 * in-between, and a step of new frames only that is late so (and not by what
 * a step held against the presents left) confirms no armed drop (issue 243:
 * two such steps within a second held the pictures at the game's own 30 for
 * the second after).  There the climb is straight home after 60 steps, with
 * no probe and no doubled wait, so once a drop was decided by that quarter
 * the next late steps count as the presents' at once (ownStrict), until
 * PACE_OWN_LATE_OF steps with an in-between, the dropping one among them,
 * came with fewer late: in-betweens that keep the thread off its processor
 * in a quarter of their steps or more cost nine late steps once, and two a
 * second at most from then on.  The price: under a quarter nothing is ever
 * counted, so up to 7 in 32 steps with an in-between can end late, under the
 * resync limit, and the steps after them that catch up, for as long as it
 * lasts, for more pictures; the game's speed is kept.  Only heldNs is compared: a wait of the step for a picture's reads
 * (readsNs) is in neither path's comparison.
 * Read as the presents', two such
 * steps within a second every 5 to 15 s on a machine with two processors
 * failed one probe after another, and play stood at the game's own 30 for up
 * to 16 s at a time where its times allowed 38 to 49.
 *
 * The GPU's figure decides no climb.  It is the timed replay's stamp span
 * on every backend less its display wait (rd.h rd_perf_pace_gpu_ms: the
 * first stamp to the last, rd_perf.c rd__perf_collect_gpu), the GPU's waits
 * for the CPU's submissions in it: a 750 Ti reading 12 to 15 ms presented
 * 60 a second with 598 of 601 presents waiting for the display, yet a gate
 * (1 * 14 + 5 > 16.7) held the lock at 30 for up to 3600 steps.  And a
 * picture need not fit in one step: the GPU draws while the game steps, so
 * a phone at 17.7 to 26.6 ms a picture (OpenGL ES, FIFO) presents 52 to 36
 * a second with no step late, and the same gate, kept on the timer path
 * longer, held it at the game's own 30 for good after two late
 * steps at the logo.  The probe asks the machine itself: a failed one costs
 * its late steps, and presents that do not keep up on the timer path are
 * probed once every PACE_PROBE_WAIT_MAX steps (16 s) at most after the
 * first waits (and the excused probes).  The figure only brings the timer path's probe forward: while
 * probeWait is doubled, a probe is made every PACE_ALLOW_CLIMB_STEP steps
 * on time if the most presents a late step of this drop made (dropMost, no
 * more than max + 1) times gpuNs, and stepNs, fit the period (a scene that
 * became light), until a probe made with that time in hand has failed
 * (figureWrong, until one holds).
 *
 * A resync does not reset the allowance; a new lock, a frame rate change
 * and the window's pace reset do.  Cheap presents never end a step late,
 * and then nothing binds: the presents are what they were without it.
 *
 * Paced by the GPU (issue 130, v0.9.4: the timer path where a present
 * never waits for the display, vsync off or mailbox: pace_budget_paced_mode,
 * pace_budget_reset_paced; FIFO and the lock keep the whole-number
 * allowance above, a present there waits for the display's refresh and
 * that wait, not the GPU, sets the pace).  A whole number a step cannot say
 * "between 1 and 2": a card needing 8.3-16.7 ms a picture was held to 1 a
 * step, 60 a second, where it could present about 80; a phone needing 20 ms
 * a picture was held to the game's own 30 where it could present 50.  With
 * the GPU's time known (gpuNs > 0) the budget is a signed running balance
 * of GPU time, balanceNs, within [-periodNs, max(periodNs, gpuNs)]: every present (the
 * new frame's, always made, too) owes gpuNs, every step pays a period, and
 * an in-between present may start while
 *     balanceNs - (presents so far this step + 1) * gpuNs >= -periodNs
 * (pace_budget_allows_paced): the GPU's backlog never passes one period,
 * the latency bound.  At the step's end (pace_budget_step)
 *     balance' = clamp(balanceNs - presents * gpuNs + periodNs, -periodNs, max(periodNs, gpuNs)),
 * 0 after a late step (as above: half a period or more, not excused), a
 * positive one halved by a step that ended past its due time by less, and
 * by more than the pacer's wake (PaceBudget.wake, the device's own, measured
 * by pace_wake_note): the window reads the
 * clock after its sleep to the due time, so every step that slept ends a
 * little past it, and a balance halved by every wake stayed at (3P - 2G) / 3
 * at most, under the G - P an in-between needs from G = 6P / 5 (20 ms) on:
 * the game's 30 a second at any picture time from 20 ms to 33 ms.  No
 * step term: the simulation step runs while the GPU draws.  So the presents
 * average periodNs / gpuNs a step, the GPU's own pace, with a game frame
 * every two steps: 12 ms pictures 83 a second (1,1,2 a step), 9 ms 111,
 * 17 ms 58, 20 ms 50, 25 ms 40 (the new frames and one in-between every
 * six steps), 29 ms 34.5 (a picture's time in hand: with a period at most a
 * step after a new frame never had the time for one more, the new frames
 * only, issue 230's model); and no step is late by
 * the rule's own count.  The arm, drop and hold above stay as the safety
 * net (the held allowance binds as well as the budget); after the hold the
 * climb is straight home at the first step on time (the budget is the gate:
 * no probe, climbPaced).  With no GPU time (0) the whole-number allowance
 * and its probe are as above, balanceNs 0.
 * pacedTenths is the budget's presents a step in tenths, rounded
 * (periodNs * 10 / gpuNs, PACE_PACED_HIGH at 10 * PACE_ALLOW_MAX or more,
 * "not held"), pacedChanges counts its changes for the window's event
 * line.
 *
 * The wait for the picture before (the vsync lock).  A present first waits
 * for the render thread to finish the picture before, and that wait has a
 * limit on the lock's grid: pace_present_until, a period past the step's
 * end, then the present is left out.  The lateness it leaves therefore never
 * adds up and costs the game no speed, so it is not held against the
 * in-betweens: the step is judged by its lateness less what those waits left
 * (pictureLateNs: what they left of the step before and this step's own,
 * pictureWaitNs, no more than the limit leaves, pictureLimitNs, nor than the
 * whole lateness: a wait runs through the rest of the step first, and that
 * part is no lateness).  It is the measured wait
 * and no allowance: a present that takes the game thread's own time, or a
 * wait with no limit (the caller names only the limited one), counts as
 * before, at half a period.  Judged whole, such a step ended a period and
 * the pacer's wake late, always past the display's excuse of less than a
 * refresh: at Frame rate 60 on a 60 Hz display pictures of 15.1 ms with a
 * spell of slower ones fell to the game's own 30 a second for seconds at a
 * time, and pictures of 20 ms stood at 30 where 50 fit (issue 243).
 *
 * The disc's excuse (issue 126: the game thread waiting for a disc read, a
 * reporter's z: drive at 16 to 123 ms a read): a step that waited
 * discWaitNs for the disc (pace_budget_step; the window's step profile,
 * port/platform/host_loop.h cdWaitMs) and ended no later than that wait
 * and half a refresh is not late, whatever the path (the lock among them);
 * discExcused counts the late steps it excused.  The step's lateness
 * without the disc is still judged: a step later than its disc wait and
 * half a refresh is late as before. */
#define PACE_ALLOW_MAX 8
#define PACE_ALLOW_NONE UINT_MAX /* allow: no limit (the timer path before a drop) */
#define PACE_ALLOW_HOLD 60
#define PACE_ALLOW_CLIMB_STEP 60
/* the steps on time from a drop to its probe, at first and at most */
#define PACE_PROBE_WAIT (PACE_ALLOW_HOLD + PACE_ALLOW_CLIMB_STEP)
#define PACE_PROBE_WAIT_MAX 960
/* a probe failed by a load (the timer path): the steps on time with an
   in-between between its two late steps at least, and the probes read so in
   a row at most (120 steps' wait each and what the probe lasted: some 20 s) */
#define PACE_PROBE_FINE 3u
/* a probe after a failed one (the timer path): its first steps, in which one
   late step fails it */
#define PACE_PROBE_FIRST 4u
#define PACE_PROBE_EXCUSES 8u
/* the timer path's whole-number allowance: the steps late by half a period or
   more past what their presents are measured to have held the game thread
   (PaceBudget.heldNs), and under the resync limit, count against the
   in-betweens only from a quarter (PACE_OWN_LATE_MOST) of the last
   PACE_OWN_LATE_OF steps with one on: in-betweens that truly keep the thread
   off its processor make nearly each of their steps late (pace_rate_test
   testFewCoresOverload), a processor lost now and then one in tens
   (testFewCores).  Between the two, 1 late in 5 to 10, the share alone
   cannot tell them apart: it errs toward the pictures, since such steps cost
   evenness and no game time.  The price: a drop takes nine such steps where
   two measured waits take it (one after a failed probe) */
#define PACE_OWN_LATE_OF 32u
#define PACE_OWN_LATE_MOST (PACE_OWN_LATE_OF / 4u)
#define PACE_PACED_HIGH (10u * PACE_ALLOW_MAX) /* pacedTenths: the budget binds nothing */
#define PACE_PACED_UNKNOWN UINT_MAX            /* pacedTenths: no GPU time judged yet */

/* the wait after a probe that failed by a burst after a clean run: the hold
   alone */
#define PACE_PROBE_SOON PACE_ALLOW_HOLD
/* a clean run: 1 step in this many late at most, and this many steps at
   least (a second).  pace_rate_test's sweep: 1 in 10 lets in-betweens
   through of which 1 in 4 or 5 holds the thread 28 ms (twice the late steps),
   1 in 32 loses the gain where bursts are five seconds apart */
#define PACE_PROBE_CLEAN 20u
#define PACE_PROBE_CLEAN_MIN PACE_ALLOW_HOLD
/* how long game time lost with an in-between on keeps the waits doubling: 32 s
   of steps at 60, the longest wait and a whole probe after it.  It must end:
   under bursts every few seconds no probe holds, and one stop at a stage's
   load would keep the doubled waits for the rest of the play.  Shorter, stops
   only the in-betweens make are met again and again: over 756 mixes of bursts
   and such stops the game loses 0.51 frames a second at worst with 960 steps,
   0.12 with 1920 and with no end at all */
#define PACE_PROBE_LOST_FOR (2u * PACE_PROBE_WAIT_MAX)

/* what decided a drop (PaceBudget.dropWhy, the timer path's whole-number
   allowance; PACE_DROP_LATE elsewhere) */
typedef enum PaceDrop {
    PACE_DROP_LATE,  /* two late steps, the presents' waits not measured or not told apart */
    PACE_DROP_HELD,  /* two late steps the presents' waits, or lateness built up, account for */
    PACE_DROP_SHARE, /* a quarter of the last steps with an in-between late past those waits */
    PACE_DROP_LOST,  /* a step at the resync limit or past it */
    PACE_DROP_FIRST, /* one late step at the start of a probe after a failed one */
    PACE_DROPS
} PaceDrop;

typedef struct PaceBudget {
    unsigned allow, max;   /* presents allowed a step, the new frame's included (a new frame's
                              own present is always allowed): PACE_ALLOW_NONE unbound; the
                              ceiling a drop leaves it at most */
    bool unbind;           /* the allowance started unbound (the timer path): a climb returns
                              allow to PACE_ALLOW_NONE */
    unsigned hold, onTime; /* steps left held after a drop; steps on time since */
    unsigned arm;          /* steps left in which a late step drops (0: the next one arms) */
    unsigned presents;     /* this step's presents (new frames among them) */
    unsigned optional;     /* of them, of a frame already shown */
    unsigned refused;      /* optional presents refused (the caller counts) */
    unsigned drops, climbs, arms;
    unsigned lowest;       /* the lowest allow since the block's start (pace_budget_block) */
    uint64_t lateMaxNs;    /* the latest step since the block's start */
    uint64_t dropLateNs;   /* the last drop: how late its step ended */
    unsigned dropPresents; /* and its presents */
    uint64_t armLateNs;    /* the last late step (armed or dropped): how late, its presents */
    unsigned armPresents;
    uint64_t dropPrevLateNs;            /* the late step before the last drop's: how late, its */
    unsigned dropPrevPresents, dropAgo; /* presents, and how many steps before the drop it was */
    unsigned dropMost;      /* the most presents a late step of this drop made (0: not held) */
    unsigned sinceDrop;     /* steps since the last drop */
    bool climbPaced;        /* the last climb was a paced one, the budget its gate (false: a
                              probe) */
    unsigned probeWait;     /* steps on time from a drop to its probe (PACE_PROBE_WAIT, doubled
                              by a failed probe up to PACE_PROBE_WAIT_MAX) */
    unsigned probeLeft;     /* steps left in which a drop is the probe's failure (0: none
                              running) */
    unsigned probeFrom;     /* the allowance the running probe climbed from */
    unsigned probeSteps;    /* steps since the running probe's climb */
    uint32_t probeLateBits; /* its last PACE_OWN_LATE_OF steps, half a period late or not */
    unsigned probeLate;     /* and all of its steps that were */
    unsigned sinceLost;     /* steps since one with an in-between lost game time (UINT_MAX: none
                               since a probe last held) */
    unsigned sinceLong;     /* steps since the game's own last took a period or more */
    bool probeFitted; /* the last drop was a probe's by a burst after a clean run: its wait not
                         doubled (pace_policy.h, the probe) */
    bool probeByGame; /* the last failed probe read as a load's: its wait not doubled */
    unsigned armFine; /* steps on time with an in-between since the arming step */
    unsigned excused; /* probes read so since one held (PACE_PROBE_EXCUSES at most) */
    unsigned sinceOptional, optPresents; /* steps since the last with an in-between present, and
                                            that one's presents */
    uint64_t prevLateNs;                 /* how late the step before ended */
    uint64_t readsNs; /* the caller's, set before pace_budget_step, which clears it: the
                              step's waits for a picture's reads, in its stepNs */
    /* the caller's, set before pace_budget_step, which clears them: how long
       the step's presents held the game thread (pace_present_held_ns, over
       the step), how long their calls took whole, and whether that was
       measured (false: every late step is read as the presents') */
    uint64_t heldNs, callNs;
    bool heldTimed;
    uint64_t resyncNs; /* the caller's, standing: the lateness from which its pace drops
                          game time; a step that late is never excused (0: not known,
                          none is) */
    /* the lock's: pictureWaitNs the caller's present adds its wait for the
       render thread's picture before to, where that wait has a limit
       (pace_present_until; pace_budget_step clears it); pictureLimitNs the
       latest that limit leaves a step (pace_lock_vsync); pictureLateNs what
       such waits left of the last step's lateness; the steps half a period
       late that without them were not, and the most such waits left of one,
       since the block's start */
    uint64_t pictureWaitNs, pictureLimitNs, pictureLateNs;
    unsigned pictureLate;
    uint64_t pictureLateMaxNs;
    uint32_t ownLateBits; /* the last PACE_OWN_LATE_OF steps with an in-between (or late behind
                             one), the newest in bit 0: late past what its presents
                             held; a drop clears it */
    unsigned ownLate;     /* such steps not counted against the presents, since the block's start */
    uint64_t ownLateMaxNs; /* the latest of them, and its presents' calls */
    uint64_t ownLateCallNs;
    unsigned ownLateCalls;  /* of them, those whose presents' calls took half a period or more
                              (a long hand-over; the rest woke late or stepped long) */
    bool ownStrict;         /* paced: the last drop was by that quarter: such steps count as the
                              presents' until ownSeen reaches PACE_OWN_LATE_OF */
    bool prevOwn;           /* the last step was late and not held against the presents */
    unsigned ownSeen;       /* the steps with an in-between since the last drop, while strict */
    uint64_t dropPictureNs; /* the last drop: its step's wait for the picture before
                               (pictureWaitNs) */
    uint64_t dropHeldNs;    /* the last drop: how long its step's presents held the thread */
    bool dropHeldTimed;     /* and whether that was measured */
    PaceDrop dropWhy;       /* the last drop: what decided it (pace_budget_drop_text) */
    unsigned dropOwn;       /* of the last PACE_OWN_LATE_OF steps with an in-between, late past the
                              presents' waits */
    unsigned dropRun, dropRunLate; /* the failed probe's steps before its last
                                          PACE_OWN_LATE_OF, and the late ones of them */
    uint64_t
        dropLostNs; /* game time lost this long before it is alone why its wait doubled (0: not) */
    uint64_t dropCallNs, dropGpuNs;    /* its presents' calls, the GPU's time a picture */
    uint64_t dropWaitNs;               /* the steps on time to its probe, as time */
    unsigned probesHeld, probesFailed; /* since the block's start (pace_budget_block) */
    unsigned probeFailed;  /* the last drop: a failed probe's steps since its climb (0: not a
                              failed probe) */
    bool probeFigure;      /* the running probe was made with the GPU's time in hand by its
                              figure */
    bool figureWrong;      /* and such a probe failed: the figure brings no probe forward until
                              one holds */
    bool paced;            /* the in-betweens paced by the GPU's time when known (the timer
                             path, vsync off or mailbox: pace_budget_paced_mode) */
    int64_t balanceNs;     /* paced: the GPU time in hand (< 0 owed), within a period */
    unsigned pacedTenths;  /* paced: the budget's presents a step in tenths at the last step
                             with a GPU time (PACE_PACED_HIGH: not held; PACE_PACED_UNKNOWN) */
    unsigned pacedChanges; /* the changes of pacedTenths (the caller's event line) */
    unsigned discExcused;  /* late steps excused by the step's disc wait (the rule above) */
    unsigned halved;       /* paced: steps that halved the balance, since the block's start */
    unsigned wakeOnly;     /* paced: steps past their due time by the wake allowance at most (on
                              time), since the block's start; wakeMaxNs the most of them */
    uint64_t wakeMaxNs;
    /* paced, since the block's start (the 10 s part's ledger of the GPU's
       time): chargedNs the GPU time the step ends charged the balance for
       chargedPresents presents (each the GPU figure in force); ownNs the
       presented pictures' own GPU times as their records came
       (pace_budget_settle, ownCount of them); ceilNs the time in hand lost
       at the balance's ceiling, in ceilSteps steps; ceilRuleNs the part of
       it in steps whose in-betweens the step rule held (ruleHeld: the
       caller's, set before pace_budget_step, which clears it), ceilBackNs
       the part of that in steps planned at the whole period (backedOff: the
       caller's, set with ruleHeld; the back-off's cost to the GPU) */
    uint64_t chargedNs, ownNs, ceilNs, ceilRuleNs, ceilBackNs;
    unsigned chargedPresents, ownCount, ceilSteps;
    bool ruleHeld, backedOff;
    /* paced: the presents charged and not yet settled (at most
       PACE_SETTLE_MAX), the GPU figure the last step charged each, and
       the balance's bounds then (pace_budget_settle) */
    unsigned unsettled;
    uint64_t chargeNs;
    int64_t floorNs, ceilAtNs;
    const struct PaceWake *wake; /* the pacer's measured wake (the window sets it every step,
                                    as paced; NULL: PACE_WAKE_START_NS) */
    unsigned asMade;             /* the window's: vsync off and uncapped, pictures as made
                              (pace_rt_as_made): the allowance gates nothing, a
                              measurement; the pictures in flight at most (0: not) */
    bool idle;                   /* the lock's: no in-between allowed, a picture's reads longer
                                    than a game frame (pace_reads_slow): the step is not judged */
} PaceBudget;

/* allow = max, the counts cleared (the lock: max n). */
void pace_budget_reset(PaceBudget *b, unsigned max);

/* allow = PACE_ALLOW_NONE (nothing refused), max the ceiling after a drop,
 * the counts cleared (the timer path: max PACE_ALLOW_MAX). */
void pace_budget_reset_unbound(PaceBudget *b, unsigned max);

/* Whether a present may be made now: always for a new frame, else while the
 * step's presents are below the allowance. */
bool pace_budget_allows(const PaceBudget *b, bool newFrame);

/* The timer path's allowance paced by the GPU: pace_budget_reset_unbound
 * and paced (the rule above). */
void pace_budget_reset_paced(PaceBudget *b, unsigned max);

/* Whether the timer path's in-betweens are paced by the GPU (the window
 * sets PaceBudget.paced every step): a present that never waits for the
 * display, vsync off (immediate) or mailbox in use (rhi_present_mailbox:
 * never on D3D12, FIFO kept where the surface lacks it; OpenGL on Wayland
 * alone); not under FIFO. */
bool pace_budget_paced_mode(bool vsync, bool mailbox);

/* Whether a present may be made now on a paced allowance: always for a new
 * frame; else while the step's presents are below the allowance and, paced
 * with the GPU's time known (gpuNs > 0), while balanceNs - (presents + 1) *
 * gpuNs >= -periodNs.  Not paced, or gpuNs 0: as pace_budget_allows. */
bool pace_budget_allows_paced(const PaceBudget *b, bool newFrame, uint64_t gpuNs,
                              uint64_t periodNs);

/* The budget's presents a step in tenths, rounded: periodNs * 10 / gpuNs,
 * PACE_PACED_HIGH at or above it, PACE_PACED_UNKNOWN for gpuNs 0. */
unsigned pace_budget_paced_tenths(uint64_t gpuNs, uint64_t periodNs);

/* A present made (newFrame: of a frame not shown before). */
void pace_budget_present(PaceBudget *b, bool newFrame);

/* The step's end: lateNs how late the next step starts against its due time
 * (0: on time), periodNs the step's period, refreshNs a display refresh,
 * displayWaitNs the last present's wait for the display, gpuNs a presented
 * replay's GPU time (0: not known), stepNs the simulation step's own time
 * (its waits for a picture's reads in it, which the timer path's caller
 * names in readsNs),
 * discWaitNs the step's wait for the disc (0: none).  The rule above; the
 * step's presents cleared for the next.  True when the allowance changed. */
bool pace_budget_step(PaceBudget *b, uint64_t lateNs, uint64_t periodNs, uint64_t refreshNs,
                      uint64_t displayWaitNs, uint64_t gpuNs, uint64_t stepNs, uint64_t discWaitNs);

/* A presented picture's record (window_host.c perf_drain, two pictures
 * late): its own GPU time ownNs when timed (timed false: not), added to
 * the block's ledger (ownNs, ownCount), and the balance settled: a present
 * owes its own GPU time, not the figure its step's end charged it.  The
 * step's end charges each present the GPU figure in force, the median of
 * the last 8 timed replays (pace_hist_add), which no single picture's time
 * moves; but a scene's pictures are not all alike.  Keep frames and
 * re-presents (a picture made again from the frame before) cost the GPU
 * about a millisecond: the Pixel 4 XL's pause menu (rc27) had 31 of 404
 * pictures so, a mean span of 22.71 ms against per-second medians of 24.7,
 * and charged 24.7 a present the balance allowed 0.675 a step, 405 in 600
 * where the GPU's time allowed 440: it presented 404 and the GPU idled
 * 0.82 s in 10.  So when the record of a charged present comes, the
 * difference (the charge less its own time, either sign) goes back into
 * the balance, within its bounds of the step that charged it (a period
 * owed, max(period, G) in hand; time past the ceiling is the ledger's
 * loss).  Presents charged faster than records come are kept at most
 * PACE_SETTLE_MAX (8: four pictures in flight and their records two late);
 * a record with none charged (its present's step not ended yet) settles
 * nothing, and an untimed record settles its present at the charge. */
#define PACE_SETTLE_MAX 8u
void pace_budget_settle(PaceBudget *b, bool timed, uint64_t ownNs);

/* A new 10 s block: lowest = allow, lateMaxNs, halved, wakeOnly, wakeMaxNs,
 * probesHeld, probesFailed, ownLate, ownLateMaxNs, pictureLate,
 * pictureLateMaxNs and the ledger (chargedNs, ownNs, ceilNs and their counts) 0. */
void pace_budget_block(PaceBudget *b);

/* The allowance's event lines (window_host.c budget_lines writes them,
 * "window: " before, the first 8 then every 100th), from the step that
 * changed it and the window's last present: its whole time, its waits for
 * the GPU (the fence waits) and for the display, whether the fence waits
 * hold the display's (OpenGL), the GPU time a timed replay, the
 * simulation step's time and the step's period.  "GPU
 * span" names the GPU time where it is a timed replay's stamp span
 * (gpuIsSpan: the first stamp to the present's end, the GPU's waits for
 * the CPU in it), "GPU busy" where it is the GPU's busy time.
 *   PACE_BUDGET_TEXT_DROP: "presents held to A a step: the step ended L ms
 *     late after P presents, K steps after one L2 ms late after P2 (the
 *     last present C ms, waited F ms for the GPU and D ms for the display[,
 *     the fence waits included: OpenGL]; GPU span G ms a replay[, disc wait
 *     W ms]); back to H after W2 steps on time: a probe" (the step's disc
 *     wait, discNs, when it had one; W2 probeWait); a failed probe's drop
 *     "presents held to A a step: the step ended L ms late after P
 *     presents, the probe failed after K steps (the last present ...; GPU
 *     span G ms a replay); next probe after W2 steps[ (read as a
 *     load: not doubled)|, sooner if the GPU has the time]" (the timer
 *     path, the last while its figure is trusted)
 *   PACE_BUDGET_TEXT_CLIMB: "presents back to H (where they started) after
 *     S steps: a probe (GPU span G ms a replay, step T ms, period P ms)"
 *   PACE_BUDGET_TEXT_PACED: "presents paced by the GPU: N.N a step|not held
 *     (GPU span G ms a picture, period P ms)" (pacedTenths; not held at
 *     PACE_PACED_HIGH)
 * Where the drop's step waited for the render thread's picture before
 * (dropPictureNs) "D ms for the display" goes on " or the picture before"
 * (the last present's wait is one figure for both), and where the step's
 * such waits were more than D ", the step's presents W3 ms for it".
 * A drop whose step's presents were measured (dropHeldTimed) says after its
 * waits "; the step's presents held the game thread H2 ms", and at its end on
 * the timer path "; dropped " and what decided it (pace_budget_drop_text); a
 * failed probe's by a burst after a clean run " (a burst after a clean run: not
 * doubled)" after W2.
 * H "not held" on the timer path, "n a step" under the lock.
 * Paced with the GPU's time known (gpuNs > 0) the drop's ending is "back to
 * paced by the GPU after 60 steps on time" and the climb (climbPaced)
 * "presents back to paced by the GPU (where they started)
 * after S steps (GPU span G ms a picture, step T ms, period P ms)".  The
 * length written, as snprintf. */
typedef struct PaceBudgetWaits {
    uint64_t costNs, fenceNs, displayNs, gpuNs, stepNs, periodNs;
    bool fenceHoldsDisplay;
    bool gpuIsSpan;  /* gpuNs is a timed replay's stamp span ("GPU span"), else busy time */
    uint64_t discNs; /* the step's wait for the disc (0: none; the drop's ", disc wait") */
} PaceBudgetWaits;

enum { PACE_BUDGET_TEXT_DROP, PACE_BUDGET_TEXT_CLIMB, PACE_BUDGET_TEXT_PACED };

int pace_budget_event_text(const PaceBudget *b, int kind, const PaceBudgetWaits *w, char *out,
                           unsigned size);

/* The last drop: what decided it and the numbers that did: "by 9 of the last
 * 32 steps with a further picture late past the presents' waits (22.2 ms
 * late, waits 0.0 ms of the presents' calls 8.9 ms, pictures of 24.5 ms[; of
 * the try's first 277 steps 2 late[: a burst after a clean run]]); tried again
 * after 1.0 s on time".  The length, as snprintf. */
int pace_budget_drop_text(const PaceBudget *b, char *out, unsigned size);
/* what decided a drop, in a few words (the 10 s line's counts) */
const char *pace_drop_name(PaceDrop why);

/* The 10 s line's allowance part: "; presents held to A a step|presents
 * paced to N.N a step|presents not held (lowest L|not held, R refused, D
 * drops, C climbs, probes held H, failed F[; N steps half a period late past
 * their presents' own waits (at most M ms, its presents' calls C ms; K with
 * calls of half a period or more) not counted][; the balance halved by H steps late,
 * W steps past their due time by the wake alone (at most M ms), the wake allowance A ms
 * (pace_wake_text), the part of the late steps not counted after it too][;
 * N late steps not counted: without the wait for the picture before under
 * half a period late (that wait at most M ms of it, its limit L ms)]);
 * GPU span|busy G ms a timed replay|noGpu" with the block's counts (the totals less the given ones at
 * its start) and the GPU time (0: not known, noGpu said instead): the
 * median of the last 8 timed presented replays (window_host.c perf_drain),
 * not the block's mean; gpuIsSpan as PaceBudgetWaits.  "paced to" while
 * unbound, paced, the GPU's time known and pacedTenths under
 * PACE_PACED_HIGH.  With asMade set, "; vsync off, uncapped: pictures as
 * made (N in flight at most[, the GPU's time would pace them to N.N a
 * step]) (...)": the allowance refused nothing and is only measured.  The
 * bracketed part paced and not as made: the block's halvings of the
 * balance and its steps late by the wake alone, taken as on time
 * (pace_budget_step).  The length written, as snprintf. */
int pace_budget_block_text(const PaceBudget *b, unsigned refusedAt, unsigned dropsAt,
                           unsigned climbsAt, uint64_t gpuNs, bool gpuIsSpan, const char *noGpu,
                           char *out, unsigned size);

/* One present's wait for the display, the allowance's excuse: the acquire
 * and the present (dispNs) on a backend that keeps the display's wait
 * there, those and the fence waits (fenceNs) on one whose fence waits hold
 * it too (fenceHoldsDisplay: RhiStats.fenceWaitsHoldDisplay, OpenGL); never
 * more than the present's whole time costNs. */
uint64_t pace_display_wait(uint64_t dispNs, uint64_t fenceNs, uint64_t costNs,
                           bool fenceHoldsDisplay);

/* How long one present held the game thread (PaceBudget.heldNs, summed over
 * the step).  Made there, or waited for whole (handed false: the thread off,
 * a picture whose result is read right after it, as a capture's): all of
 * its time costNs.  Handed over: the waits measured inside the call, never
 * more than it: for the picture before, the display and the GPU (waitNs), a
 * picture's reads (readsNs), and the renderer's calls that waited for the
 * render thread or took OpenGL's context from it (guardNs).  Not seen, so
 * read as no wait: OpenGL's context let go before the hand-over, and the
 * locks held for a moment; a processor lost in the call reads the same. */
uint64_t pace_present_held_ns(bool handed, uint64_t costNs, uint64_t waitNs, uint64_t readsNs,
                              uint64_t guardNs);

/* The least time between two presents while the window presents between
 * game frames.  cap > 0: a frame rate limit, one present per 1/cap s.
 * uncappedVsync: frame rate "uncapped" with vsync on.  Then a sixteenth of
 * a refresh less than one display refresh (refreshNs), in mailbox mode and
 * under FIFO alike.  The gap counts from the start of the last present, and
 * late wake-ups and game steps only ever add to it, so the presents average
 * about one a refresh: under FIFO a present rarely finds the queue full and
 * waits, and in mailbox mode every refresh gets a new picture with few drawn
 * that the display never shows (a gap of exactly one refresh averaged a
 * little more than a refresh, and the display showed some pictures twice).
 * In mailbox mode never fewer than sixty a second whatever refresh the
 * display reports (a 4K screen reported 30 Hz while running at 60).
 * A numeric cap above the display's refresh in mailbox mode
 * (pace_cap_above_refresh: 120 on a 60 Hz screen) takes the same gap, one
 * present a refresh: the display shows one picture a refresh, and the
 * presents past it were drawn for nothing while they took the GPU time the
 * shown ones need.
 * 0 (no gap: back to back) otherwise, i.e. "uncapped" without vsync. */
uint64_t pace_present_gap(int cap, bool uncappedVsync, bool mailbox, uint64_t refreshNs);

/* Whether the presents are the timer of a cap equal to the refresh that takes
 * no vsync lock (capFifo: 144 on 144 Hz, FIFO asked): only where they do wait
 * for the display.  mailbox (rhi_present_mailbox): the backend presents
 * without waiting whatever was asked (OpenGL on Wayland), and the cap keeps
 * its own gap. */
bool pace_fifo_waits(bool capFifo, bool mailbox);

/* The timer path's gap: 0 where the presents are the timer (pace_fifo_waits),
 * else pace_present_gap; cap 0: Uncapped (uncapped) or none. */
uint64_t pace_timer_gap(int cap, bool uncapped, bool capFifo, bool mailbox, uint64_t refreshNs);

/* True when a numeric cap (cap > 0) asks for more presents than the
 * display's refresh in mailbox mode: 1e9 / cap below refreshNs and the cap
 * not equal to the refresh (pace_cap_equals_refresh: 60 on 59.94 or 60.00
 * is equal, not above).  Under FIFO (mailbox false) a present past the
 * refresh waits for the display, and the cap keeps its own gap. */
bool pace_cap_above_refresh(int cap, bool mailbox, uint64_t refreshNs);

/* True when a numeric frame rate limit (cap > 0) equals the display's rate:
 * within 0.5 Hz (60 on a 59.94 or 60.00 Hz screen, 120 on 119.88 or 120.00),
 * and up to 1.0 Hz above a reported rate of 100 Hz or more that is a whole
 * number: Windows reports whole numbers cut down, so a 143.9 Hz screen reads
 * 143 and a 239.8 Hz one 239, and 144 or 240 equals them.  Below 100 Hz the
 * 0.5 Hz holds: SDL 3.4 turns Windows' 29, 59 and 119 into x / 1.001
 * (src/video/windows/SDL_windowsmodes.c WIN_GetRefreshRate), so a reported
 * whole 59 is a true 59.00 Hz mode, and a cap of 60 locked to it would run
 * the game 1.7 % slow.
 * With vsync on such a limit takes the vsync lock below when it is a whole
 * multiple of the simulation's rate (60 and 120 on 59.94: the grid, FIFO
 * unless the present-wait clock is on, then mailbox), else the FIFO present
 * mode and no timer gap (144 on 59.94: the blocking present holds each
 * present to a vblank, and pace_fifo_hold holds back one that would return
 * past the deadline).  A limit that does not equal the refresh prefers
 * mailbox and keeps its own gap.  docs/port/DISPLAY.md "Pacing". */
bool pace_cap_equals_refresh(int cap, uint64_t refreshNs);

/* The display's intervals: the times of the display clock's vblanks, or
 * of the lock's present returns, against a slot (the refresh the display
 * reports), for window_host.c's 10 s display line and for the vsync
 * lock's vblank clock (PaceLock.vb: its measured refresh).  An interval
 * under half a slot is dropped (a wake-up that was not a new refresh; last
 * stays); one under
 * 1.5 slots is one refresh; one of 1.5 slots or more is late, and when it
 * is about k slots (k 2..3: under 3.5) it counts as k refreshes in the
 * mean; a longer one (a pause, the window off the screen) is missed and
 * left out of the mean.  min and max are of the intervals not dropped. */
typedef struct PaceIntervals {
    uint64_t last;      /* the last time added (0: none) */
    double sum;         /* the counted intervals' total (ns) */
    uint64_t min, max;  /* (ns; min 0: none) */
    unsigned n;         /* refreshes the sum spans */
    unsigned intervals; /* intervals not dropped */
    unsigned late;      /* intervals of 1.5 slots or more */
    unsigned missed;    /* of those, longer than 3.5 slots (not in the mean) */
} PaceIntervals;

/* ------------------------------------------------------------------------
 * The vsync lock: the simulation on a grid of the wall clock
 * (docs/port/DISPLAY.md "The vsync lock").
 *
 * With vsync on and the cap equal to the display's rate, when the cap is a
 * whole multiple n of the simulation's rate (1 % at most off: 60 or 120 on
 * 59.94, 50 or 100 on 50, pace_lock_presents) and n display refreshes are
 * within 1 % of the simulation's period (pace_grid_period_ok), the
 * simulation steps on a grid whose period is n refreshes: 16.667 ms on a
 * 60.00 Hz display, where the game then runs 0.1 % fast and the audio
 * follows (pace_lock_rate_ratio).  Each step is followed by exactly n
 * presents, the first at once, the others a refresh apart (the grid's
 * slots); the k-th present since the last game frame closed shows the
 * exact alpha k / (n * vsyncs per frame) (pace_lock_alpha).
 *
 * The grid's period is the refresh the display reports.  The OS clock and
 * the display's differ by tens of ppm (a picture shown twice or never every
 * few minutes), and a report can be off by more (Windows' 59.951 Hz for a
 * 59.940 Hz scan-out: 163 ppm).  Two display clocks take that away
 * (PaceLock.clockKind); the clock never steps the simulation itself, and
 * the loop never waits for it.
 *
 * PACE_CLOCK_KIND_SHOWN, the present-wait clock (PaceLockIo.shown:
 * VK_KHR_present_wait, a thread of the backend's waiting on each present
 * and noting when it reached the screen; mailbox): a phase-locked loop on
 * the pictures shown.  At each step the loop takes the presents the
 * display showed since the last one: the refresh that showed one, against
 * the slot it was presented in (the time a present is due on the grid, n a
 * period) and the wanted offset, wrapped to half a refresh, is the phase
 * error e; the steps move by PACE_GRID_KP * e (at most
 * PACE_GRID_NUDGE_MAX_NS a step) and the slot by PACE_GRID_KI * e, never
 * past 1 % of the reported refresh (past it the clock is not believed: it
 * is left and the slot goes back to the report).
 *
 * The wanted offset is the first one seen, moved a 64th of a refresh each
 * time a picture is shown a refresh later or earlier than the run of them
 * (the median of the last PACE_GRID_RING): the presents finish around a
 * refresh, so the grid moves away from it, the way the first such picture
 * says (later: its present finished just after the refresh, the grid
 * moves earlier against the refreshes; earlier: later) until
 * PACE_GRID_CLEAN pictures in a row are shown with the run, and half a
 * refresh at most (past it pictures are late for something else, and the
 * grid stays).  A present that started half a slot late (after a slow
 * step) or took a whole slot (a replay past its slot) is not counted.
 *
 * PACE_CLOCK_KIND_VBLANK, the vblank clock (PaceLockIo.vblank: Windows, a
 * thread on the window's output's vblanks, display_clock.h; FIFO): every
 * vblank noted goes into PaceLock.vb (pace_intervals_add against the
 * report: an interval of about k refreshes counts k, a wake-up under half
 * a refresh after the last is dropped).  Once PACE_VB_MIN refreshes are
 * in, the measured refresh Tm (measuredNs) is the mean over all of them
 * (the first and last vblank's times over the refreshes between, less any
 * long gap), and the two laws run:
 *   period: each step slot += (Tm - slot) * PACE_VB_KP_PERIOD; the clock is
 *     left (the slot back to the report) when Tm is more than 1 % off the
 *     report at its first use (a wrong output) or the slot is later, so a
 *     wrong clock never runs the game more than 1 % off its speed;
 *   phase: the step is wanted a slot / PACE_VB_OFFSET_DIV after a vblank
 *     (the most time before the next one: a picture finished within
 *     15/16 of a refresh of its step is never a refresh late, so a full
 *     queue cannot ratchet).  For each vblank v, ph = (v - due) mod slot
 *     (due: the last step's due time) and e = wrap_half(ph + slot / 16)
 *     less the moves still owed; e > 0 when the step is earlier against
 *     the vblanks than wanted, and the steps move later by
 *     e * PACE_VB_KP_PHASE (nudgeLeft, at most PACE_GRID_NUDGE_MAX_NS a
 *     step).  The first time PACE_VB_MIN refreshes are in, and again after
 *     a resync or a pause (the grid moved), the grid is moved by e at once
 *     (phaseSet; half a slot at most), so nothing is pulled in slowly.
 * The noted times carry the thread's wake-up (tens of us), so the step
 * sits that much more after the true vblank.
 *
 * Without a clock (PACE_CLOCK_KIND_NONE: Linux, macOS, Android, a clock
 * that did not start) the grid stays on the report.  The presents go
 * through mailbox (PaceLock.mailbox: a present never waits for the
 * display, which shows the newest finished picture at each refresh) only
 * with the present-wait clock; otherwise FIFO.  Under mailbox without a
 * clock the grid's phase against the refreshes is left where it starts,
 * and where the presents' ends straddle a refresh pictures repeat and drop
 * for the whole session, while FIFO shows them in order whatever the phase
 * (pace_loop_test testNoClockMode: 61 of 64 runs against 30 with one slip
 * each).  The steps never wait on a present's return: a FIFO return is not
 * a vblank (on NVIDIA with three images two presents return about 9 ms
 * apart and the next one about 32 ms later).
 *
 * FIFO: on the display's rate a present returns at once while the queue
 * has room.  Nothing is held back (pace_fifo_hold is not used under the
 * lock).  A present that waited a quarter of a slot or more (PaceLockIo.
 * waited: the backend's own acquire, present and fence-wait time where it
 * gives one, else the whole present) waited for a vblank (the queue was
 * full) and is counted (waited, waitedMaxNs).  The late-present skip
 * (pace_late_skip, as on the timer path): a new frame not presented yet
 * while the next step is a whole period or more late is left unpresented
 * (skippedLate), never two frames in a row unless a picture's reads are
 * longer than a game frame (pace_skip_stops), so a renderer slower than the frames (a GPU-bound phone) drops
 * pictures instead of the game falling behind until the lag is dropped.
 * The skip guard: a step
 * that ends past the next step's due time skips the rest of its presents
 * (a frame already shown), unless the present before waited for the
 * display and the step is less than a slot behind: then the lateness is
 * the display's own wait, the queue has pictures to show, and a skip is
 * what would make a picture shown twice.  A step a slot or more behind (a
 * slow GPU, a 30 ms step) still skips.
 * The present allowance (PaceBudget, PaceLock.budget, max n): after the
 * late-present skip and before the skip guard, a slot whose present would
 * show a frame already shown is refused (budget.refused) once the step has
 * made as many presents as the allowance; at 120 Hz with a GPU that needs
 * 12 ms a picture the second slot's present is dropped before the steps run
 * late (and a probe tries it again, 2 to 16 s apart: PaceBudget).  It is
 * not dropped for lateness that the presents' waits for the picture before
 * leave (PaceBudget.pictureWaitNs, which the caller's present adds to).  It is
 * refused as well while a picture's typical reads (readTypNs) are longer
 * than a game frame.  Judged only when the window says how long a present waited for the
 * display (PaceLockIo.displayWaited).
 *
 * Off the screen (PaceLockIo.visible false: minimised, hidden, occluded):
 * no presents, the grid goes on.  A step that ends past the next one's due
 * time presents nothing more that vsync but a new frame not shown yet;
 * more than PACE_LOCK_DEBT_VSYNCS periods behind, the lag is dropped
 * (counted) and the grid starts again from now.
 *
 * For the log: the first PACE_LOCK_TRACE_FIRST presents' intervals between
 * returns and, where the clock saw it, the time from the slot to the
 * refresh that showed it (pace_lock_trace_text); diagnostics only.
 */
#define PACE_LOCK_TRACE_FIRST 48
#define PACE_LOCK_DEBT_VSYNCS 6
/* presents whose id is still to come: a vsync's at 480 Hz; the oldest goes */
#define PACE_LOCK_WAITING 8
/* a measured rate block for the audio needs this many steps */
#define PACE_LOCK_RATE_MIN_STEPS 100
/* the display clock's loop */
#define PACE_GRID_KP (1.0 / 64.0)
#define PACE_GRID_KI (1.0 / 8192.0)
#define PACE_GRID_NUDGE_MAX_NS 20000.0
#define PACE_GRID_PENDING 16 /* presents not yet seen on the screen, the oldest dropped */
#define PACE_GRID_RING 31    /* the run's latencies */
#define PACE_GRID_RING_MIN 15
#define PACE_GRID_CLEAN 300 /* pictures with the run that end a move away */
/* the vblank clock's laws */
#define PACE_VB_MIN 64                 /* refreshes measured before the laws run */
#define PACE_VB_KP_PERIOD (1.0 / 64.0) /* the slot's share of Tm - slot a step */
#define PACE_VB_KP_PHASE (1.0 / 16.0)  /* the steps' move: this of each vblank's error */
#define PACE_VB_OFFSET_DIV 16          /* the step wanted slot / 16 after a vblank */

/* the display clock offered (pace_lock_reset) */
enum {
    PACE_CLOCK_KIND_NONE = 0, /* none: the grid on the report */
    PACE_CLOCK_KIND_SHOWN,    /* present wait (PaceLockIo.shown, presentId) */
    PACE_CLOCK_KIND_VBLANK    /* the output's vblanks (PaceLockIo.vblank) */
};

/* the display clock (PaceLock.clock) */
enum {
    PACE_CLOCK_NONE = 0,   /* none offered */
    PACE_CLOCK_ON,         /* in use */
    PACE_CLOCK_LEFT_ERROR, /* it stopped (a wait failed) */
    PACE_CLOCK_LEFT_PERIOD /* it gave a refresh more than 1 % off the report */
};

/* The lag the pictures' reads leave (issue 248).  A picture handed to the
 * render thread holds the renderer's state until its reads end (rd_thread.h:
 * its walk), and the game step's next renderer call waits for them
 * (rd__texlock_wait).  Where the walk is short (Vulkan, which records its
 * commands and leaves the work to the GPU) that wait is a few ms.  On
 * OpenGL the driver may do the GPU's work inside the walk's own calls: on
 * llvmpipe the walk is the whole picture (139 ms of a 142 ms picture in
 * the issue's log), so each picture handed over holds the step that
 * follows it about one picture, past the pacer's resync limit (RESYNC_NS,
 * or the lock's PACE_LOCK_DEBT_VSYNCS periods).  Dropped there, the lag is
 * game time lost at every picture: the game ran at the picture rate (6.4
 * game fps at 5.9 pictures a second; Vulkan on the same machine 30.0 at
 * 6.1).  Kept, it is run off as any late step's: the steps behind skip
 * their pictures (pace_original_gate's late arm, pace_late_skip, the
 * lock's late skip), the game keeps its rate and the pictures come at
 * about one per reads and step period.
 *
 * pace_owed_resync, at each pace's end: lateNs how far the next step is
 * behind its due time (0: on time), waitNs the game thread's waits for a
 * picture's reads since the last pace (rd_thread_read_wait_ns's growth),
 * typNs a picture's typical reads (render_thread.c's estimate; 0: not
 * known), limitNs the path's resync limit.  The wait is owed (o->owedNs)
 * when it is one picture's: not over PACE_RT_TYP_CLAMP times the typical
 * reads.  A wait far over them (a pipeline made inside the walk, a
 * stage's textures, the first pictures after a switch) is a stall, not a
 * picture: owed nothing, its lag dropped as before.  The owed lag never
 * exceeds the lag itself (a step on time owes nothing) nor one picture's
 * reads (the longer of the typical and of the waits since the lag was last
 * within the limit, o->pictureNs), so the lag kept is
 * bounded by the limit and one picture; and a resync
 * clears it.  True: drop the lag (lateNs over limitNs and the owed lag
 * together); a pace over the limit kept by the owed lag counts in
 * o->kept and its lag past the limit in o->keptMaxNs (the longest; the
 * caller clears it when read), for the 10 s line. */
typedef struct PaceOwed {
    uint64_t owedNs;    /* the lag the reads' waits left, still to run off */
    uint64_t pictureNs; /* the longest owed wait since the lag was within the limit */
    unsigned kept;      /* paces over the limit not dropped because of it */
    uint64_t keptMaxNs; /* the longest lag over the limit among them */
} PaceOwed;

bool pace_owed_resync(PaceOwed *o, uint64_t lateNs, uint64_t waitNs, uint64_t typNs,
                      uint64_t limitNs);

/* The frames the late skip left unpresented since the last present
 * (pace_late_skip, pace_skip_note, pace_skip_stops): zero with a present
 * (open false). */
typedef struct PaceSkipRun {
    bool open;       /* a frame was left unpresented and none presented since */
    uint32_t frame;  /* the last one's number */
    uint64_t lateNs; /* how far the next step was past its due time at the first */
    uint64_t fromNs; /* when the first was left out */
} PaceSkipRun;

/* The longest run without a picture, in a picture's typical reads */
#define PACE_SKIP_RUN_READS 3u

/* Zero-initialise, then pace_lock_reset. */
typedef struct PaceLock {
    unsigned n;         /* presents a step (pace_lock_presents) */
    uint64_t refreshNs; /* the display's refresh as reported */
    uint64_t periodNs;  /* the simulation's own period (the audio's nominal rate) */
    bool mailbox;       /* presents never wait (else FIFO; no pace_fifo_hold under the lock) */
    /* the grid */
    uint64_t due;   /* when the last step was due */
    double dueFrac; /* and the fraction of a ns */
    double slotNs;  /* a refresh as the grid has it: a period is n of them */
    /* frames */
    unsigned sinceClose; /* slots since the last game frame closed */
    unsigned perFrame;   /* simulated vsyncs per game frame (the last two closes'; 1..4) */
    unsigned vsyncsSinceClose;
    bool closeSeen;      /* a frame closed since the reset (perFrame is measured from the next) */
    bool framePresented; /* the last frame that closed was presented */
    bool onePicture;     /* the caller's, before each pace_lock_vsync: no frame twice (a faster
                            game short of time: the next group brings a new one) */
    bool frameHeld;      /* cleared at each close; not read (no pace_fifo_hold under the lock) */
    bool lastBlocked;    /* the last present waited a quarter of a slot or more (.waited) */
    /* the late-present skip (pace_late_skip): the closes since the reset, the
       frames left unpresented since the last present by their closes */
    uint32_t frames;
    PaceSkipRun skipRun;
    /* the display clock */
    int clockKind; /* PACE_CLOCK_KIND_* offered */
    int clock;     /* PACE_CLOCK_*: its state */
    uint64_t pendId[PACE_GRID_PENDING];
    double pendSlot[PACE_GRID_PENDING];  /* the slot it was presented in */
    bool pendLate[PACE_GRID_PENDING];    /* started half a slot past it or took a slot: not
                                            counted for the phase */
    double pendNudge[PACE_GRID_PENDING]; /* nudgeSum when it was made */
    unsigned pendCount;
    uint64_t lastId; /* the last present id seen */
    double target;   /* the wanted offset of a refresh after a slot (0 .. slot) */
    bool targetSet;
    double nudgeLeft;           /* the move the steps still owe (ns, later when above 0) */
    double nudgeSum;            /* the moves made since the reset */
    unsigned seen;              /* presents timed on the screen */
    unsigned seenNoTime;        /* presents the clock saw on the screen at a time not known */
    double lat[PACE_GRID_RING]; /* the run: from a slot to the refresh that showed it */
    unsigned latCount, latNext;
    /* presents whose id is still to come (PaceLockIo.presentNo), oldest
       first: the number, the slot, nudgeSum and the trace's entry then, and
       whether it began half a slot late */
    uint32_t waitNo[PACE_LOCK_WAITING];
    double waitSlot[PACE_LOCK_WAITING], waitNudge[PACE_LOCK_WAITING];
    unsigned waitTrace[PACE_LOCK_WAITING];
    bool waitLate[PACE_LOCK_WAITING];
    unsigned waitCount;
    unsigned late, early; /* pictures a refresh later or earlier than the run */
    int away;             /* the way the wanted offset moves (+1 later, -1 earlier, 0 none) */
    double awayMoved;     /* how far it moved that way (half a refresh at most) */
    unsigned clean;       /* pictures with the run since the last that was not */
    /* the vblank clock: every vblank noted since the reset against the
       report (vb.n refreshes over vb.sum ns), the refresh measured from
       them (0: fewer than PACE_VB_MIN yet), the grid moved onto them once
       (phaseSet; again after a resync or a pause), the last vblank's
       offset before its step (ns, above 0: the step after it) */
    PaceIntervals vb;
    double measuredNs;
    bool phaseSet;
    unsigned phaseSnaps;
    double vbPhaseNs;
    /* counts since the reset; waited: presents that waited a quarter of
       a slot or more (PaceLockIo.waited; FIFO: the queue was full, they
       waited for a vblank), waitedMaxNs the longest wait */
    unsigned presents, steps, waited, unshown, skipped, resyncs;
    unsigned skippedLate; /* new frames left unpresented by the late-present skip */
    uint64_t waitedMaxNs;
    uint64_t droppedNs; /* lag dropped (more than PACE_LOCK_DEBT_VSYNCS periods) */
    /* the rate block (pace_lock_rate_ratio) */
    uint64_t rateFirst, rateLast;
    unsigned rateSteps;
    bool rateClean; /* no lag dropped since rateFirst */
    /* the log's trace: each present's interval from the return before (us,
       0: none), its id and the time from its slot to the refresh that
       showed it (us, 0: not seen) */
    uint64_t lastReturn;
    uint32_t traceUs[PACE_LOCK_TRACE_FIRST], traceShowUs[PACE_LOCK_TRACE_FIRST];
    uint64_t traceId[PACE_LOCK_TRACE_FIRST];
    unsigned traceCount;
    bool traceLogged; /* the caller logged them */
    /* the present allowance: max n from the reset.  gpuNs (a presented
       replay's GPU time, 0: not known) and stepNs (the simulation step's
       own time) the caller sets before each pace_lock_vsync, and
       discWaitNs (the step's wait for the disc, the budget's excuse); the
       last present's wait for the display (PaceLockIo.displayWaited) */
    PaceBudget budget;
    uint64_t gpuNs, stepNs, lastDisplayWaitNs, discWaitNs;
    /* the lag the pictures' reads left (pace_owed_resync, issue 248): the
       caller sets readWaitNs (the game thread's waits for a picture's reads
       since its last call) and readTypNs (a picture's typical reads) before
       each pace_lock_vsync; a step past PACE_LOCK_DEBT_VSYNCS periods is
       dropped only past the owed lag as well */
    uint64_t readWaitNs, readTypNs;
    PaceOwed owed;
} PaceLock;

/* n for a cap equal to the refresh: round(cap * periodNs / 1e9) when the cap
 * is within 1 % of n simulated vsync rates, else 0 (144 or 75 on 59.94, 60
 * on 50: no whole multiple; the window steps on the simulation's grid). */
unsigned pace_lock_presents(int cap, uint64_t periodNs);

/* The period's sanity: n refreshes within 1 % of the simulation's period
 * (|n * refresh - period| < period / 100).  Else no lock (the game would
 * run more than 1 % off its speed). */
bool pace_grid_period_ok(unsigned n, uint64_t refreshNs, uint64_t periodNs);

/* The alpha of a present that lands k slots after the last frame closed:
 * k / (n * perFrame), 1 at most (0 when n or perFrame is 0). */
float pace_lock_alpha(unsigned k, unsigned n, unsigned perFrame);

/* A new lock (the first locked vsync, a new n, refresh or present mode, the
 * window back from the background): counts cleared, the grid from nowNs
 * (when the last step was due), its slot the reported refresh.  mailbox:
 * the swapchain presents in mailbox mode; clockKind: the display clock
 * offered (PACE_CLOCK_KIND_*: PaceLockIo.shown or .vblank). */
void pace_lock_reset(PaceLock *L, unsigned n, uint64_t refreshNs, uint64_t periodNs, uint64_t nowNs,
                     bool mailbox, int clockKind);

/* What the loop needs from the window (a fake one in pace_loop_test). */
typedef struct PaceLockIo {
    void *user;
    uint64_t (*now)(void *user);
    /* replays and presents at alpha; false: nothing presented (a movie on
       the output, nothing closed yet) */
    bool (*present)(void *user, float alpha);
    void (*sleepUntil)(void *user, uint64_t ns);
    /* false: the window is off the screen (minimised, hidden, occluded):
       no present.  NULL: always on it */
    bool (*visible)(void *user);
    /* the display clock (NULL: none): the id of the last present (0:
       none), and the next present the display showed, oldest first, with
       when it did (*ns 0: at a time not known): 1 one taken, 0 none yet, -1
       the clock stopped */
    uint64_t (*presentId)(void *user);
    int (*shown)(void *user, uint64_t *id, uint64_t *ns);
    /* the vblank clock (NULL: none): the next vblank noted, oldest first,
       *ns when (the now clock): 1 one taken, 0 none yet, -1 the clock
       stopped */
    int (*vblank)(void *user, uint64_t *ns);
    /* how long the last present waited, given its whole time costNs: the
       backend's own blocked time (the acquire, the present, fence waits)
       where it knows it.  NULL: costNs */
    uint64_t (*waited)(void *user, uint64_t costNs);
    /* how long the last present waited for the display alone (the acquire
       and the present; not the fence waits, which are the GPU behind),
       given its whole time: the present allowance's excuse.  NULL: the
       allowance is not judged (it stays n) */
    uint64_t (*displayWaited)(void *user, uint64_t costNs);
    /* a present made on another thread after `present` returned (the display
       clock alone; both NULL: presentId answers right after every one).
       presentNo: the last present's number where its id comes later, 0
       where presentId has it.  idTake: the next one made since, oldest
       first: its number, its id and how long it took from the call to its
       end; 1 one taken, 0 none yet */
    uint32_t (*presentNo)(void *user);
    int (*idTake)(void *user, uint32_t *no, uint64_t *id, uint64_t *tookNs);
} PaceLockIo;

/* One simulated vsync under the lock (L->n > 0), called right after its
 * step: the display clock's news taken, n presents in the step's slots,
 * then a sleep to the next step's due time on the grid, which it returns
 * (the caller steps at once). */
uint64_t pace_lock_vsync(PaceLock *L, const PaceLockIo *io, bool newFrame);

/* periods simulated vsyncs pass with no picture (a faster game's steps took
 * them, speed_group.h): the grid goes on by whole periods, its rate and phase
 * kept.  Returns the due time.  Called between vsyncs. */
uint64_t pace_lock_pass(PaceLock *L, unsigned periods);

/* The host paused for ns (a swapchain rebuilt at a frame rate change: the
 * device waited idle, the new chain made, its first picture drawn): the
 * grid and everything timed on it move by ns, so the pause is neither lag
 * to drop (a jump in game time) nor lag to catch up (a burst of steps).
 * Called between vsyncs, never inside pace_lock_vsync. */
void pace_lock_pause(PaceLock *L, uint64_t ns);

/* The first present on a swapchain made since the last one (swapchains:
 * the backend's count, RhiStats.swapchains, against *seen, which it
 * updates): what it cost over a refresh is the rebuild's (the first
 * acquire, the compositor taking the new chain: ~140 ms on NVIDIA's
 * Windows driver), a pause of the host for the caller to take out of the
 * pacing before it judges the lag.  Returns the pause: 0 for any other
 * present, or one within a refresh. */
uint64_t pace_first_present_pause(uint64_t swapchains, uint64_t *seen, uint64_t costNs,
                                  uint64_t refreshNs);

/* The trace as text: "16.67 (12.40) 16.66 (12.38) 1.20 ..." (ms since the
 * return before, and in brackets ms from the present's slot to the refresh
 * that showed it where the clock saw it).  Returns the presents written. */
unsigned pace_lock_trace_text(const PaceLock *L, char *buf, unsigned len);

/* The simulated vsync rate under the lock as the display's nominal
 * refresh gives it, over the simulation's: periodNs / (n * refreshNs), 1.001
 * for one present a step on a 60.00 Hz screen under 59.94 (1.0 when more
 * than 2 % from 1, or n or the refresh is 0).  The audio's ratio from the
 * lock's start, until the first measured block (pace_lock_rate_ratio), so
 * its queue does not grow by 0.1 % over the first 10 s. */
double pace_lock_nominal_ratio(const PaceLock *L);

/* The simulated vsync rate measured over the steps since the last call,
 * over the nominal (1e9 / periodNs): 1.001 on a 60.00 Hz display under a
 * 59.94 Hz simulation.  1.0 when lag was dropped in the block or the ratio
 * is more than 2 % from 1; either way a new block starts.  0 while a steady
 * block has fewer than PACE_LOCK_RATE_MIN_STEPS steps: it goes on (the
 * caller keeps its ratio). */
double pace_lock_rate_ratio(PaceLock *L);

/* Under FIFO with a refresh shorter than the simulation's period and no
 * lock (a cap of 144 on 59.94, 60 on PAL's 50; never under the lock):
 * whether the window holds this present back and sleeps to the deadline
 * because it would return on a vblank past it (a FIFO present returns on
 * the first vblank after it is made, on the last return's grid of
 * refreshes; one started just before the deadline would run the step a
 * refresh late).  Never a frame that is not shown yet once the
 * deadline has passed (the game behind: one present per new frame), and a
 * new frame is held back at most once (frameHeld: this frame was held
 * before), so a game whose step is about a period long still shows its
 * frames.  lastReturn 0: no present yet, nothing held. */
bool pace_fifo_hold(uint64_t nowNs, uint64_t lastReturnNs, uint64_t refreshNs, uint64_t deadlineNs,
                    bool frameShown, bool frameHeld);

/* Why a new frame was left unpresented (pace_late_skip). */
typedef enum PaceSkip {
    PACE_SKIP_NONE = 0,
    PACE_SKIP_LATE, /* the simulation a whole step period or more behind its grid */
    PACE_SKIP_SLOW  /* presents slow (pace_slow_present) */
} PaceSkip;

/* The late-present skip, on the timer path and under the vsync lock
 * (pace_lock_vsync, deadlineNs the next step's due time, the slow arm
 * not used): whether the window leaves a new frame
 * unpresented and runs the next step at once (the next present shows the
 * newer frame), so the simulation catches up with real time instead of
 * falling behind until the pacer drops the lag (a resync).  A present that
 * holds the next step back keeps the game below real time; on a renderer
 * that cannot present every frame in time (a GPU-bound phone at 2x) that is
 * the game in slow motion with a jump at every resync.  Not PACE_SKIP_NONE
 * only when all hold: the next step's due time has passed (nowNs >=
 * deadlineNs), the frame is not presented yet (newFrame), the frame before
 * it was presented (skippedLast false: never two frames in a row, so the
 * picture keeps at least every other frame, but where pictures are longer
 * than that, pace_skip_stops), and either
 * the simulation is a whole step period or more
 * behind (nowNs - deadlineNs >= periodNs: PACE_SKIP_LATE, the debt the
 * window's "step late" figure measures at the step's start) or presents are
 * slow (paceSlow, pace_slow_present: PACE_SKIP_SLOW).  The late arm comes
 * from the loop's own lateness, not the audio queue (on the device's clock
 * the audio keeps no queue that a late step drains), so it holds with or
 * without a sound device: a game behind real time is slow with or without
 * sound.  The same frame may be
 * left unpresented again at the next steps while the condition holds (a
 * game at 30 frames a second closes a frame every second step; skipping it
 * at one step and presenting it at the next saves nothing), until a newer
 * frame closes, which is then presented.  A single late present on a
 * renderer that keeps up (a FIFO return just past the deadline, less than a
 * period behind, presents not slow) never skips.  No step or audio is
 * dropped, only presents. */
PaceSkip pace_late_skip(bool newFrame, bool skippedLast, bool paceSlow, uint64_t nowNs,
                        uint64_t deadlineNs, uint64_t periodNs);

/* Until when a present waits for the render thread still on the picture
 * before, past which it is left out (render_thread.c rt_host_idle).  On the
 * timer path the step's deadline.  Under the vsync lock deadlineNs is when
 * the step was due, and the wait goes on to where pace_late_skip leaves a
 * new frame out, a period past the step's end: the render thread's job
 * holds the display's own wait there (a present or an acquire), and on a
 * quick device whose steps drift against the refresh it can end just past
 * the step.  The limit is a time on the lock's grid, which goes on by a
 * period a step whatever the pictures take, so the waits up to it do not
 * add up: the game is late by a period at most and keeps its speed */
static inline uint64_t pace_present_until(uint64_t deadlineNs, uint64_t periodNs, bool locked)
{
    return deadlineNs + (locked ? 2u * periodNs : 0u);
}

/* pace_late_skip's skippedLast: a frame was left unpresented and none
 * presented since (skipOpen; a present closes it), and it was an older frame
 * than the one now newest (skippedFrame != frame).  The same frame skipped
 * again is not "two in a row". */
bool pace_skipped_last(bool skipOpen, uint32_t skippedFrame, uint32_t frame);

/* A picture's typical reads (0: not known) are longer than a game frame
 * (0: not known): the pictures hold the game thread for longer than the
 * game has between two of them (issue 243: the processor draws). */
bool pace_reads_slow(uint64_t readsNs, uint64_t frameNs);

/* pace_late_skip's skippedLast as the window passes it: whether a newer
 * frame than the one last left unpresented is presented although the step
 * is still late.  True always (every second frame at least is presented,
 * pace_skipped_last) but where the pictures are slow (pace_reads_slow) and
 * the lag as the run began (r->lateNs) is more than a game frame, the most
 * one skipped frame could run off.  A picture of 130 to 150 ms there bought
 * four steps, 67 ms of game time: 13.3 game fps at Frame rate 60 on OpenGL,
 * the lag growing to seconds, then dropped or run off at once.  So there the
 * frames are left out until the step is less than a period behind, as Frame
 * rate Original's gate does, but for PACE_SKIP_RUN_READS typical reads at
 * most: the game's steps then have three quarters of the game thread's time
 * at least, enough for the game's speed while a step takes under 3/4 of
 * its period, and where they need more the game slows rather than the
 * pictures stop (a gap of about four pictures' reads at most).  That also
 * ends a run no present closes (the render thread not idle, off the
 * screen). */
bool pace_skip_stops(const PaceSkipRun *r, uint32_t frame, uint64_t nowNs, uint64_t deadlineNs,
                     uint64_t periodNs, uint64_t frameNs, uint64_t readsNs);

/* A step left frame unpresented. */
void pace_skip_note(PaceSkipRun *r, uint32_t frame, uint64_t nowNs, uint64_t deadlineNs);

/* Frame rate Original (no interpolation): rd_end_frame makes each game
 * frame's one picture.  The rule, a rate requirement: the game steps at the
 * disc's rate (50 or 59.94 a second) in real time whatever the GPU and the
 * display, and the pictures come as fast as the device makes them.
 *
 * With the render thread on, the picture is handed over (rd.h
 * RdReplayGate): the render thread walks it, the submit thread submits and
 * presents it, and the step goes on; its next renderer call waits only
 * for the picture's reads (the walk).  A present that blocks in the driver
 * (280 ms on a Mali-G52 in a scene) holds the swapchain's lock, which the
 * next picture's acquire takes, so a picture posted then would wait inside
 * its reads and the step with it.  pace_original_gate therefore skips a
 * frame (PACE_ORIG_BUSY, the last picture stays) while the render thread
 * or the submit thread is still busy with the picture before (busy): one
 * present in flight, the steps at the disc's rate, about 1000 / (walk +
 * present) pictures a second.
 *
 * Without the render thread (or under [dev] original_async = false) the
 * picture is replayed and presented inside the step, so a replay longer
 * than the step's period holds the simulation (and the audio, whose clock
 * it is) below the disc's rate; pace_original_present is that path's
 * rule, and pace_original_gate's late arm (PACE_ORIG_LATE) on both: a frame
 * is not replayed nor presented when, at the point its replay would start
 * (nowNs, inside the step), the step is a whole period or more past its
 * due time (dueNs, when the step was due to start): the late arm of
 * pace_late_skip.  A keep frame (keep: lists 11..12 drawn over the picture
 * before it, a fade or a menu) is always drawn, busy or late: it costs
 * little and the next keep frame draws over it (busy, it waits for the
 * picture before).  A skipped frame's step ends at once and pays back a
 * period of the debt; skipping only once the debt is a whole period wastes
 * none of the time, so the pictures float with their cost: about 1000 /
 * (picture ms + step ms) a second, all of them while a step and its
 * picture fit the period, while the steps keep their rate.  The lag behind
 * real time stays under a period plus one picture: the audio's lead (two
 * device periods, held back at 120 ms, out_sdl.c) is not reached for a
 * picture up to about 70 ms.  Unlike pace_late_skip there is no "never two
 * in a row": a skipped frame is never shown later (the next one is), and a
 * picture longer than two periods needs two skips to a present to keep the
 * rate.  dueNs 0 (the pacer not started): presented. */
typedef enum PaceOrig {
    PACE_ORIG_PRESENT = 0,
    PACE_ORIG_LATE,
    PACE_ORIG_BUSY,
    PACE_ORIG_WAIT /* pace_original_ask alone: busy, ask again */
} PaceOrig;

PaceOrig pace_original_gate(bool keep, bool busy, uint64_t nowNs, uint64_t dueNs,
                            uint64_t periodNs);
bool pace_original_present(bool keep, uint64_t nowNs, uint64_t dueNs, uint64_t periodNs);

/* The same gate where the game's tick runs beside the picture's walk (rd.h
 * rd_frame_go).  A picture handed over at the close held the tick for its
 * walk, so its job's rest (the list's post, the slot ahead, the submit and
 * the present) had the whole tick T to end in before the next close asked.
 * Beside the walk the close may come before the walk's end, and asking at
 * once left out every second picture of a walk longer than its tick.  So a
 * busy answer is PACE_ORIG_WAIT, ask again, until the reads' end is T ago
 * (readsAgoNs, the time since the last picture's reads ended; 0 while they are
 * open, for the close does not wait for them, and an earlier picture's end
 * given instead leaves out every second one again) or the step
 * is a whole period late, whichever is first: the picture before has the
 * time it had, never more, and the step's lag stays under a period plus a
 * tick's.  Where the walk and the tick after it fit in the frame, T is over
 * at the close.
 * Where the frame has time to spare, more is waited for: with pictures a
 * little longer on the GPU than a frame (38 ms against 33.4) the picture
 * before ends just after the close, and leaving this one out let the GPU run
 * dry until the next close (a phone showed 23.3 a second of the 26.2 its GPU
 * could make, 23.7 with the picture handed over at the close, and 25.7 with
 * this wait).  So a busy close also waits while the frame's
 * length (its due time less the last close's) still holds the longer of the
 * last picture's reads and T after it (roomNs): the next close is on time if
 * they take as long again, and the game keeps its rate.  Not where that wait
 * cannot succeed: the hand-over and the last ended job's length (jobNs) past
 * its end (a job of 66 ms, a tick of 20: 15.0 pictures a second, 13.1 with
 * the wait).
 * Nor where the GPU stays fed without it (pace_original_gpu): a picture
 * shown now only queues behind a GPU that has work anyway, and the screen
 * shows an older frame for no more pictures.  The GPU goes on for one
 * picture's time (gpuNs) after the last job's end, where that job held no
 * GPU work of its own (it was shorter than its reads and 0.9 of that time);
 * the next close's picture reaches the GPU a frame after this due time and
 * its own work later (the reads and restNs), and 1 ms is left between.  A
 * GPU time or a job not known: waited for, as above.  A close on time at its first ask that used its wait up is
 * PACE_ORIG_BUSY, a period late or not: the picture before was the cause,
 * not the step.  T: the time from the frame shown before to the close,
 * without the pace's sleeps, the host's pauses and the display changes (all
 * pace_original_slept) and the waits for pictures' reads (readWaitNs, their
 * sum since the start).  endedAgoNs: the time since the last picture's job
 * ended (UINT64_MAX: none), read where not busy.  dueNs 0: never
 * PACE_ORIG_WAIT.  pace_rate_test and rd_next_frame_test hold the rates. */
typedef struct PaceOrigAsk {
    uint64_t shownNs; /* the frame shown before: from here (0: none) */
    uint64_t sleptNs; /* the pace's sleeps since */
    uint64_t readsNs; /* readWaitNs then */
    uint64_t tickNs;  /* T, taken at the close's first ask */
    uint64_t dueNs;   /* the last close's due time (the frame's length from it) */
    uint64_t roomNs;  /* how late this close may be shown, the next on time */
    uint64_t jobNs;   /* the last ended job, from its frame's show to its end (0: not known) */
    uint64_t gpuNs;   /* a picture's GPU time (pace_original_gpu; 0: not known) */
    int64_t restNs;   /* the last job's own work after its reads, less its waits inside them */
    uint64_t firstNs; /* that ask; 0: no close is being asked about */
    unsigned waited;  /* the frames shown after a wait here, their time */
    uint64_t waitedNs;
} PaceOrigAsk;

PaceOrig pace_original_ask(PaceOrigAsk *a, bool keep, bool busy, uint64_t nowNs, uint64_t dueNs,
                           uint64_t periodNs, uint64_t readsAgoNs, uint64_t endedAgoNs,
                           uint64_t readWaitNs);
void pace_original_slept(PaceOrigAsk *a, uint64_t ns);
/* For the next ask: a picture's GPU time (0: not known) and the last job's
 * own work after its reads (its submit, not its present call) less the waits
 * inside them (the slot's fence, the acquire) */
void pace_original_gpu(PaceOrigAsk *a, uint64_t gpuNs, int64_t restNs);
/* A display change (its targets, pipelines and checks behind the progress
 * screen) held the step for changeNs, which is lateNs past its due time: how
 * far the due time moves, so the frame closed after it is judged by its own
 * time and not left out as late.  Never past now: the next step does not wait. */
uint64_t pace_change_pause(uint64_t changeNs, uint64_t lateNs);

/* The limiter's grid: when the present after one that started at startNs is
 * due.  nextPresent is when that one was due (0: none yet).  The result is
 * nextPresent + gap, so a late wake-up or a present held behind a game step
 * does not push every later present back; when startNs is more than a gap
 * past nextPresent (a stall) the grid restarts at startNs + gap. */
uint64_t pace_next_present(uint64_t nextPresent, uint64_t startNs, uint64_t gap);

/* The render thread (render_thread.h; docs/port/PLATFORM.md "The render
 * thread"): a picture handed over holds the renderer's state until its
 * reads end (its interpolation, the fence wait, the uploads and the walk:
 * rd_thread.h's hand-over), and every game-thread call that changes that
 * state waits for them; the next present waits for the whole picture
 * before it (the drain).  The game thread plans a further present of a
 * frame already shown by the render thread's times, which only the render
 * thread measures.
 *
 * pace_rt_estimate: the estimate after a picture took sampleNs (its present
 * call's wait, PACE_RT_BEHIND's): the sample when it is higher, else the
 * estimate falling by an eighth of the difference a picture (one slow
 * picture, a stage's textures uploaded, holds it a few pictures; 0: the
 * sample).  A recent maximum: the reads, the whole job, the interpolation
 * and the submit thread's job the rule plans by are typical times instead
 * (PaceRtTyp).
 *
 * pace_rt_busy_left: how long the render thread's picture in progress
 * still takes at nowNs: estNs less its time so far (sinceNs: when it
 * started, 0: none in progress; 0 once past the estimate). */
uint64_t pace_rt_estimate(uint64_t estNs, uint64_t sampleNs);
uint64_t pace_rt_busy_left(uint64_t nowNs, uint64_t sinceNs, uint64_t estNs);

/* The share of the deviation a typical time takes over its mean (PaceRtTyp,
 * PaceStepTyp): half the deviation (the square root of varNs), at most a
 * quarter of the mean.  Not the mean and one deviation: on the phone that
 * planned a step closing a frame of about 9 ms at 9.9-12.0 ms (a deviation
 * of 1-3 ms) and a picture's reads of about 10 ms at their recent longest,
 * 10-18 ms; the pictures' misses past a typical time are the back-off's
 * (PaceStepEst: the floor, the widened margin, the third miss's strict
 * plan), and the quarter keeps a run of long ones from planning every
 * frame at their longest. */
uint64_t pace_typ_share_ns(uint64_t meanNs, uint64_t varNs);

/* A render thread's time as the rule plans by (render_thread.c: a picture's
 * reads, its whole job, its reads less their waits, its interpolation, the
 * submit thread's job): a decaying mean, a sixteenth of the way a picture
 * (a picture's weight under 2 % after 60), its decaying variance, the plan
 * the mean and pace_typ_share_ns.  A sample over PACE_RT_TYP_CLAMP times the
 * mean whose sample before was not over it counts as that much (a spike: a
 * pipeline's first use, a stage's textures; it raises the plan by its share
 * only); two in a row are the scene's time and count in full.  Samples over
 * PACE_RT_TYP_MAX_NS count as that (a stall; and the square in range).  The
 * phone (rc11, a PowerVR phone's log): reads of 9.5-10.5 ms on average with
 * a deviation of about 2.5 ms planned at their recent longest, 10.2-17.7 ms,
 * the interpolation's 3.3-4.0 at 5.0-8.7 ms, held nearly every picture
 * between frames.  A recent maximum (pace_rt_estimate) stays for the
 * present call's wait, whose hold (PACE_RT_BEHIND) is for the long ones. */
#define PACE_RT_TYP_SHIFT 4u
#define PACE_RT_TYP_CLAMP 2u
#define PACE_RT_TYP_MAX_NS 250000000ull

typedef struct PaceRtTyp {
    uint64_t meanNs; /* the decaying mean (n 0: none yet) */
    uint64_t varNs;  /* its decaying variance, ns squared */
    unsigned n;      /* samples taken */
    bool over;       /* the last sample was over PACE_RT_TYP_CLAMP times the mean */
} PaceRtTyp;

/* One picture's time sampleNs (0 counts: an interpolation not made) */
void pace_rt_typ_note(PaceRtTyp *t, uint64_t sampleNs);
/* The typical time: the mean and its share of the deviation (0: no sample) */
uint64_t pace_rt_typ_ns(const PaceRtTyp *t);
/* The deviation (the square root of the variance), for the 10 s line */
uint64_t pace_rt_typ_dev_ns(const PaceRtTyp *t);

/* True when a further present of a frame already shown, handed over at
 * nowNs, would run into the next step: posted once the picture in progress
 * is done (busyLeftNs), its reads (readsNs) would end past the next step's
 * due time (deadlineNs: the step's calls would wait for them, the 10 s
 * line's read waits), or the whole picture (pictureNs) past that step's
 * end (deadlineNs + stepNs, the step's own time: the next new frame's
 * present would wait for it, the slot waits).  A new frame's present is
 * never held by it: every frame is shown. */
bool pace_rt_further_late(uint64_t nowNs, uint64_t deadlineNs, uint64_t stepNs, uint64_t busyLeftNs,
                          uint64_t readsNs, uint64_t pictureNs);

/* Why a further present of a frame already shown is held back by the
 * render thread's state (pace_rt_further_hold). */
typedef enum PaceRtHold {
    PACE_RT_GO = 0,  /* handed over */
    PACE_RT_LATE,    /* it would run into the next step (pace_rt_further_late) */
    PACE_RT_OVERRUN, /* the picture in progress ran past its estimate: when it ends is not known */
    PACE_RT_BEHIND,  /* the presents wait for the display or the GPU */
    PACE_RT_MISS     /* it would make a step miss its period (pace_rt_step_miss) */
} PaceRtHold;

/* A present that waits a refresh over this (half a refresh) or more is one
 * the display or the GPU is behind for: never the 0.1-0.7 ms a mailbox
 * present takes on a phone in play, always the 7-34 ms of a PowerVR
 * driver's present blocked behind the GPU's earlier pictures (the rc5 log
 * of the phone, a stage change) */
#define PACE_RT_BEHIND_DIV 2u

/* The render thread's hold on a further present handed over at nowNs.
 * paced (pace_budget_paced_mode: vsync off or mailbox, where a present
 * never waits for the display by design), first:
 *   PACE_RT_OVERRUN  a picture in progress (sinceNs, 0: none) has run
 *                    pictureNs or longer, past its estimate: its end, and
 *                    so the drain of the present posted now, is not known
 *                    (a present blocked, a pipeline compiled in its walk);
 *   PACE_RT_BEHIND   the presents' wait as estimated (presentNs: the
 *                    present call of the pictures handed over, by
 *                    pace_rt_estimate) is PACE_RT_BEHIND_DIV-th of a
 *                    refresh (refreshNs) or more: one more picture only
 *                    deepens the GPU's backlog, its present waits as long,
 *                    and the next new frame's present waits for it (the
 *                    slot waits).
 * then, in every mode, PACE_RT_LATE when pace_rt_further_late holds it
 * (busy left from sinceNs by pictureNs).  Under FIFO a present waits for
 * the display by design: only the last rule. */
PaceRtHold pace_rt_further_hold(uint64_t nowNs, uint64_t deadlineNs, uint64_t stepNs,
                                uint64_t sinceNs, uint64_t readsNs, uint64_t pictureNs,
                                uint64_t presentNs, uint64_t refreshNs, bool paced);

/* The step-deadline rule (docs/port/DISPLAY.md "Further presents
 * and the game step"): a further present of a frame already shown is held
 * only when it would make a game step miss its own period, not whenever its
 * reads would touch the next step.  A step that starts a few ms late, its
 * first renderer call waiting for the picture's reads, still ends inside
 * its period: the phone's step closing a frame takes 9 ms of its 16.7, the
 * one between frames under 1 ms.  The window's
 * timer path asks it in every mode (the paced holds above it as before;
 * with vsync off and the frame rate uncapped only the overrun one,
 * pace_rt_as_made); pace_rt_further_late and pace_rt_further_hold are the
 * rule before it (the reads by the next step's due time), kept for the model's
 * comparisons (pace_loop_test.c).
 *
 * The step may start late by up to its slack, period - (step + margin):
 * stepNs is the step's own time as planned (pace_step_plan_ns: the typical
 * time of its kind, closing a frame or between frames, with the margin's
 * widening after a miss of the pictures', the whole period while backed
 * off),
 * PACE_RT_STEP_MARGIN_NS the rest of a step's time the estimate does not
 * see (the pump between steps, the wake from the pacer's sleep, the audio
 * callback and the other threads taking the game thread's core, the
 * present's post: 0.1-0.5 ms each in a PowerVR phone's log). */
#define PACE_RT_STEP_MARGIN_NS 2000000ull

/* The step's own time (the window's step less its waits for a picture's
 * reads) as the rule plans by, and what a miss of its period does to the
 * plan.  A miss is the pictures' (pace_step_by_pictures) when their holds
 * on the step made it; else the game's own (its own step too long: a load,
 * a pipeline compile, a bug report's capture, the disc, or the lateness a
 * long step carries into the next start): counted, never changing the
 * plan, since the further presents' plan cannot help it.
 *
 * A miss of the pictures' is answered in proportion (rc9, a phone: misses
 * of 0.0-0.6 ms, each doubling a strict plan up to 1920 steps, kept the
 * rule before in force nearly all session at 30-41 presented fps where the
 * GPU made 34-45):
 *   - under PACE_STEP_MISS_FLOOR_NS (the rule's own margin, 2 ms) it
 *     changes nothing: scheduling noise the margin is there for;
 *   - over it, the rule's margin widens by the lateness (widenNs, added to
 *     the step's time the rule plans by: the next pictures are held that
 *     much earlier), decaying an eighth a step (under 1 us: gone);
 *   - a miss over it counts toward the back-off only when it was the
 *     plan's doing: it is judged PACE_STEP_JUDGE_AFTER + 1 steps (2) after
 *     its own, once the GPU's records of the pictures around it are in (a
 *     record comes when its frame slot is used again, RHI_FRAMES_IN_FLIGHT
 *     pictures later: window_host.c perf_drain, pace_step_est_gpu), and is
 *     an outlier miss, not counted, when one of the records that came from
 *     PACE_STEP_JUDGE_BEFORE steps (3) before its step to
 *     PACE_STEP_JUDGE_AFTER steps (1) after it took more than
 *     PACE_STEP_OUTLIER_NUM / PACE_STEP_OUTLIER_DEN (7/4) of the median of
 *     the PACE_HIST_LEN (8) records before it (the GPU's time a picture the
 *     rule plans the slot fences by, PaceRtAsk.gpuNs): a picture the GPU
 *     took far longer than the ones around it on the same scene, which no
 *     plan from the typical times can foresee (rc11, the owner's phone on
 *     the bridge: a median of 13.5 ms, single pictures at 26-39 ms, every
 *     pass slower by the same factor, and the back-offs they set off held
 *     the rate at 48 presented fps for 8 s at a time where it was 59);
 *   - only the third counted miss within PACE_STEP_MISS_WINDOW steps (300)
 *     plans the whole period (the rule before: a further present must end
 *     its reads by the next step's due time) for at most
 *     PACE_STEP_BACKOFF_STEPS steps (120), and the back-off ends on
 *     evidence before that: while backed off the first further present
 *     asked for each game frame is judged by the normal plan too
 *     (pace_step_normal_fits: the same reads, GPU time and margins), and
 *     once that picture would have fitted for pace_step_fit_frames frames
 *     in a row (PACE_STEP_FIT_NS, half a second, at the game's frame
 *     length: 15 at 30 frames a second) the back-off ends
 *     (pace_step_est_frame).  A frame whose picture would not have fitted
 *     (the normal plan holds it too, or the picture in progress ran past
 *     its estimate) or a counted miss starts the run again, so pictures
 *     that do not fit keep it to its limit.  Before this (v0.11.4) every
 *     miss over the floor counted and the back-off lasted 120 steps,
 *     doubled by each further one up to 480 (8 s), halved by 300 steps
 *     without one.
 * So a wrong estimate costs one late step and a few steps of a wider
 * margin; a slow picture of the GPU's costs its own lateness; a load that
 * keeps the pictures' misses coming costs at most 2 s of the strict plan
 * at a time, and half a second once the pictures fit again.  misses (every
 * one), pictureMisses, gameMisses, smallMisses (the pictures' under the
 * floor), widens, counted, outliers, backoffs, fitEnds and limitEnds count
 * for the log (the run's; the 10 s line keeps its own). */
#define PACE_STEP_MISS_FLOOR_NS PACE_RT_STEP_MARGIN_NS
#define PACE_STEP_MISS_WINDOW 300u
#define PACE_STEP_BACKOFF_STEPS 120u
#define PACE_STEP_JUDGE_BEFORE 3u
#define PACE_STEP_JUDGE_AFTER 1u
#define PACE_STEP_OUTLIER_NUM 7u
#define PACE_STEP_OUTLIER_DEN 4u
#define PACE_STEP_FIT_NS 500000000ull
/* the steps whose GPU records the judging keeps (a ring by the step they
   came after: PACE_STEP_JUDGE_BEFORE + PACE_STEP_JUDGE_AFTER + 2 at least)
   and the misses waiting to be judged (one a step, each two steps) */
#define PACE_STEP_PICS 8u
#define PACE_STEP_PENDING 4u
/* the most the margin widens to (a long miss plans the whole period while
   it decays) */
#define PACE_STEP_WIDEN_MAX_NS 100000000ull

/* The step's typical own time, for the steps of one kind (pace_step_typ_note):
 * a decaying mean (an eighth of the way a step of that kind) and its
 * deviation (the square root of the variance decaying the same way), the
 * plan the mean and the deviation's share (pace_typ_share_ns: half of it,
 * at most a quarter of the mean; the whole deviation planned the phone's
 * 9 ms step closing a frame at 9.9-12.0 ms).  The game's frame is two steps (a frame every two
 * vsyncs): the one that closes the frame carries the game's work (8-10 ms
 * on a PowerVR phone in play, every slow step of its log at the vsync
 * that closes a frame), the one between frames under 1 ms; a recent
 * maximum of both kinds (pace_rt_estimate) planned the short one at the
 * long one's time, and a mean of both kinds and its deviation would too
 * (4.75 + 4.25 ms).  So each kind has its own.  A step with the game's
 * loading work (disc reads, texture decodes, pipelines made: the ones
 * window_hold_line names) is left out, and so is a step over the period
 * whose kind's step before was not over it (an isolated long step: a bug
 * report's capture, a stall); two in a row are the scene's time and count.
 * skipped counts the steps left out (the caller's 10 s line). */
typedef struct PaceStepTyp {
    uint64_t meanNs; /* the decaying mean (0: none yet) */
    uint64_t varNs;  /* its decaying variance, ns squared */
    unsigned n;      /* samples taken */
    unsigned skipped;
    bool over; /* the last step of this kind was over the period */
} PaceStepTyp;

/* One step of t's kind, its own time ownNs (0: not known, nothing done),
 * load: it did the game's loading work */
void pace_step_typ_note(PaceStepTyp *t, uint64_t ownNs, uint64_t periodNs, bool load);
/* The kind's typical time: the mean and the deviation's share (0: no sample
 * yet) */
uint64_t pace_step_typ_ns(const PaceStepTyp *t);
/* The kind's deviation (the square root of the variance), for the 10 s line */
uint64_t pace_step_typ_dev_ns(const PaceStepTyp *t);

/* Whether the step ahead steps from now closes a game frame: the last
 * step closed one sinceClose steps ago (0: the step just run closed one),
 * a frame every frameSteps steps (0 or 1: every step) */
bool pace_step_closes(unsigned sinceClose, unsigned ahead, unsigned frameSteps);

/* A miss of the pictures' over the floor as judged: its step (the note's
   number, PaceStepEst.steps), its lateness, and the GPU's longest record
   among the pictures around it with the typical (the median of the 8
   before it) when it came (0, 0: no record) */
typedef struct PaceStepMiss {
    unsigned at;
    uint64_t lateNs, picNs, typNs;
} PaceStepMiss;

/* The GPU's records that came after one step's note (PaceStepEst.pic, by
   the step's number): the longest and the typical when it came, and the
   longest of those over 7/4 of their typical (0: none) */
typedef struct PaceStepPic {
    unsigned at;
    uint64_t maxNs, maxTypNs;
    uint64_t overNs, overTypNs;
    /* the render thread's pictures whose own reads ended after that step's
       note: the longest over 7/4 of their typical before it, with that
       typical (0: none; pace_step_est_reads) */
    uint64_t readsOverNs, readsOverTypNs;
} PaceStepPic;

/* What judged a miss (PaceStepEvent.judged) */
typedef enum PaceStepCount {
    PACE_STEP_UNJUDGED = 0, /* none judged at this note */
    PACE_STEP_COUNTED,      /* counted toward the back-off: no outlier around it */
    PACE_STEP_OUTLIER       /* an outlier miss: a GPU picture far over its typical around it, or
                               a picture's own reads on the render thread far over theirs */
} PaceStepCount;

/* Why a back-off ended (PaceStepEvent.ended) */
typedef enum PaceStepEnd {
    PACE_STEP_END_NONE = 0,
    PACE_STEP_END_FIT, /* the pictures between frames fitted pace_step_fit_frames frames in a row */
    PACE_STEP_END_LIMIT, /* PACE_STEP_BACKOFF_STEPS steps */
    PACE_STEP_END_MISS   /* its own steps missed by the pictures over the floor three times
                            within PACE_STEP_MISS_WINDOW steps: the whole period did not bring
                            them in on time */
} PaceStepEnd;

/* What the latest note (and the frame's fold after it) did, for the
   caller's lines (cleared by pace_step_est_note) */
typedef struct PaceStepEvent {
    PaceStepCount judged;
    PaceStepMiss miss; /* the miss judged (judged not PACE_STEP_UNJUDGED) */
    bool byReads;      /* an outlier by a picture's own reads (miss.picNs, typNs theirs): no
                          GPU record around it over its median's 7/4 */
    bool began;        /* a back-off began: its three misses PaceStepEst.cnt, the newest [0] */
    bool refused;      /* a third counted miss began none: a back-off ended by its own misses
                          lately (PaceStepEst.missRest) */
    PaceStepEnd ended;
    unsigned endSteps;  /* the ended back-off's steps */
    unsigned endFrames; /* the frames in a row whose picture between frames fitted */
} PaceStepEvent;

typedef struct PaceStepEst {
    /* the typical time by kind: [0] a step between frames, [1] one that
       closes a frame (pace_step_plan_ns plans by them) */
    PaceStepTyp typ[2];
    uint64_t estNs;      /* pace_rt_estimate of the step's own time (0: none yet) */
    uint64_t widenNs;    /* the margin's widening (0: none) */
    unsigned backoff;    /* steps left planned at the whole period (0: not backed off) */
    unsigned backoffRun; /* steps since the back-off began */
    unsigned steps;      /* the notes so far (a step's number) */
    unsigned recent;     /* the counted misses kept in cnt (0-3, newest first) */
    PaceStepMiss cnt[3]; /* the latest counted misses */
    PaceStepMiss pend[PACE_STEP_PENDING]; /* misses over the floor waiting to be judged */
    unsigned pending;
    PaceStepPic pic[PACE_STEP_PICS]; /* the GPU's records by the step they came after */
    unsigned judgedFrame; /* the game frame's first further present judged while backed off:
                             0 not yet, 1 it would have fitted, 2 it would not */
    unsigned fitRun;      /* frames in a row whose picture between frames would have fitted */
    unsigned misses;      /* steps that missed their period */
    unsigned pictureMisses, gameMisses; /* of them: the pictures', the game's own */
    unsigned smallMisses;               /* of the pictures': under the floor */
    unsigned widens;                    /* the pictures' over the floor (each widened the margin) */
    unsigned counted, outliers;         /* of those, judged: counted, outlier misses */
    unsigned readOutliers;              /* of the outliers: by a picture's reads alone */
    unsigned backoffs;                  /* back-offs begun (each a third counted miss) */
    unsigned fitEnds, limitEnds;        /* back-offs ended by the pictures fitting, at the limit */
    unsigned missEnds;    /* back-offs ended by their own steps' misses (PACE_STEP_END_MISS) */
    unsigned restRefused; /* third counted misses that began no back-off (missRest) */
    unsigned ownMiss[3];  /* the back-off's own steps missed by the pictures over the floor: the
                             latest three's numbers */
    unsigned ownMisses;   /* those since the back-off first began (a restart keeps them) */
    unsigned overAt;      /* the latest step missed by the pictures over the floor */
    bool missRest;        /* a back-off ended by its own misses and the pictures' misses over the
                             floor not yet stopped for PACE_STEP_MISS_WINDOW steps: a third
                             counted miss begins none */
    uint64_t missMaxNs;   /* the latest of them past its deadline */
    PaceStepEvent ev;
    /* the GPU's records (pace_step_est_gpu) as the idle ask plans the further
       pictures by them (PaceRtAsk.gpuTypNs, gpuLongNs): their typical time
       (PaceRtTyp: a decaying mean and half its deviation) and their longest
       lately (pace_rt_gpu_long) */
    PaceRtTyp gpuTyp;
    uint64_t gpuLongNs;
} PaceStepEst;

/* What one step's own miss did to the plan (pace_step_est_note) */
typedef enum PaceStepAct {
    PACE_STEP_NONE = 0, /* no miss of the pictures' */
    PACE_STEP_SMALL,    /* the pictures' miss under the floor: nothing changed */
    PACE_STEP_WIDEN     /* the margin widened by its lateness; judged two steps on */
} PaceStepAct;

/* One step: its own time ownNs (0: not known, the estimate kept); missed:
 * it ended lateNs past its deadline; byPictures: the pictures caused it
 * (pace_step_by_pictures), the rule above only then.  First the misses
 * PACE_STEP_JUDGE_AFTER + 1 steps old are judged (e->ev.judged; a third
 * counted one begins a back-off, e->ev.began), then the step itself (the
 * back-off counts down: at PACE_STEP_BACKOFF_STEPS it ends,
 * PACE_STEP_END_LIMIT).  The return is this step's own miss. */
PaceStepAct pace_step_est_note(PaceStepEst *e, uint64_t ownNs, bool missed, uint64_t lateNs,
                               bool byPictures);

/* One GPU record (window_host.c perf_drain: a timed presented replay's
 * time, rd_perf_pace_gpu_ms) into the history h and the judging's ring
 * (by the step it came after, e->steps); an outlier when h held
 * PACE_HIST_LEN records before it and it took more than 7/4 of their
 * median.  The median with it (the GPU's time a picture the rule plans
 * by, pace_hist_add's). */
uint64_t pace_step_est_gpu(PaceStepEst *e, PaceHist *h, uint64_t gpuNs);

/* One picture's own reads on the render thread (its job's reads less their
 * waits for the GPU's slot fence and the submit thread: render_thread.c's
 * fold, as each job ends) and their typical before it (pace_rt_typ_ns of
 * the render thread's PaceRtTyp; 0: not known), into the judging's ring by
 * the step it came after.  Over 7/4 of the typical (pace_step_reads_outlier)
 * it makes a miss around it an outlier miss, as a GPU picture far over its
 * median does: a picture the render thread took far longer than the ones
 * before it (a texture or mesh upload, a long interpolation at a camera
 * cut), whose reads no plan from the typical times can foresee, so the
 * step it held missed by the picture's time, not by the plan's.  The
 * Pixel 4 XL's cutscenes (rc27): the closing steps waited for a picture
 * still in its interpolation 35 to 119 times in a 10 s block (15 ms on
 * average), the steps that missed by the pictures counted toward the
 * back-off nearly all (14 of 16, 115 of 121), 44 to 541 steps a block
 * planned at the whole period, 6 to 76 pictures lost a block; the model's
 * cutscene (pace_rate_test testPhoneCutscene): 5 % of the pictures' reads
 * 20 ms over their typical held 28 % of the steps at the whole period */
void pace_step_est_reads(PaceStepEst *e, uint64_t ownNs, uint64_t typNs);
/* A picture's own reads far over their typical: over 7/4 of it (typNs 0:
   no) */
bool pace_step_reads_outlier(uint64_t ownNs, uint64_t typNs);

/* The counted misses within PACE_STEP_MISS_WINDOW steps of now (0-2: the
   third begins a back-off) */
unsigned pace_step_est_recent(const PaceStepEst *e);

/* The game frames in a row whose picture between frames must have fitted
 * to end a back-off: PACE_STEP_FIT_NS of frames of tickNs (rounded up, at
 * least 1; tickNs 0: frames of two NTSC steps, 15) */
unsigned pace_step_fit_frames(uint64_t tickNs);

/* While backed off, the first further present asked for a game frame:
 * fits, it would have fitted under the normal plan (pace_step_normal_fits);
 * a later one of the frame, or none backed off, changes nothing */
void pace_step_est_judge(PaceStepEst *e, bool fits);

/* A game frame closed (window_present.c step_note, after
 * pace_step_est_note): the frame before's judgement into the run (fitted:
 * one more; not: none; not judged: unchanged), and the back-off's end when
 * the run reaches pace_step_fit_frames(tickNs) (e->ev.ended
 * PACE_STEP_END_FIT).  Returns whether it ended. */
bool pace_step_est_frame(PaceStepEst *e, uint64_t tickNs);

/* The pacer's wake (docs/port/DISPLAY.md "The pacer's wake"): how far past
 * its due time a step that slept to it ends, the sleep's overshoot and the
 * pump after it (0.1 ms in a PowerVR phone's log, 0.03 to 0.25 ms in a
 * Pixel 4 XL's; little cores, a thermal state or a coarse timer more), not a
 * picture's.  The paced balance takes a step past its due time by no more
 * than it as on time (pace_budget_step), and a step's late start less it is
 * the presents' (pace_step_start_late).  Measured on the device: the window
 * notes each step whose pace ended by sleeping to the due time
 * (pace_wake_note: nothing else held it, so its lateness is the wake), and
 * the allowance is the second latest of the last PACE_WAKE_WINDOW such
 * steps (a high percentile, about the 97th: one outlier passes, a wake the
 * device keeps showing does not), within PACE_WAKE_FLOOR_NS (the clock's
 * read and the pump's least cost after a wake; a wake measured under it is
 * noise) and PACE_WAKE_CEIL_NS (a quarter of a 60 Hz step: past it a step
 * is late whatever the sleeps show, the allowance never hides a quarter
 * step's overrun); PACE_WAKE_START_NS (the allowance before the measure)
 * until PACE_WAKE_MIN sleeps are noted.  The 10 s line says the allowance
 * in force and where it came from (pace_budget_block_text). */
#define PACE_WAKE_WINDOW 64u
#define PACE_WAKE_MIN 16u
#define PACE_WAKE_FLOOR_NS 50000ull
#define PACE_WAKE_CEIL_NS 4000000ull
#define PACE_WAKE_START_NS 500000ull

typedef struct PaceWake {
    uint64_t ring[PACE_WAKE_WINDOW]; /* the last sleeps' wakes */
    unsigned n, at;                  /* held (at most PACE_WAKE_WINDOW), the next slot */
    uint64_t noted;                  /* noted in all */
    uint64_t rawNs;                  /* the window's second latest (its latest while one) */
    uint64_t estNs;                  /* the allowance: rawNs within the floor and ceiling,
                                        PACE_WAKE_START_NS under PACE_WAKE_MIN noted */
} PaceWake;

/* Empty: the allowance PACE_WAKE_START_NS (as a zeroed PaceWake). */
void pace_wake_reset(PaceWake *w);

/* A step whose pace ended by sleeping to its due time ended wakeNs past it. */
void pace_wake_note(PaceWake *w, uint64_t wakeNs);

/* The allowance in force (PACE_WAKE_START_NS for NULL or under
   PACE_WAKE_MIN noted). */
uint64_t pace_wake_ns(const PaceWake *w);

/* The pace ended in the idle ask's wait, the render thread not idle
   (window_present.c, ico_render_thread_wait_idle to the deadline): whether
   that end is a sleep's, its lateness the pacer's wake (noted by
   pace_wake_note, on time for the allowance within the measure).  A wait
   begun before the deadline sleeps to it itself (whole-ms condition waits,
   then SDL_DelayPrecise) and returns past it by its wake; begun at or past
   the deadline it slept nothing and its lateness is the step's.  Before,
   only a sleep after the wait counted, which never ran once the wait had
   reached the deadline: every step that ended not idle read its wake as
   lateness and halved the balance past the measured wake (the Pixel 4 XL,
   paused at Frame rate 60: 171 halvings, 237 refused, 285 not idle and no
   step late by its own work in a block, the GPU idle 1.45 s of the 10:
   37.0 shown where its 23.2 ms a picture allow 43.1) */
bool pace_idle_wait_slept(uint64_t beganNs, uint64_t deadlineNs);

/* Where the allowance came from, for the 10 s line: "the start value: N of
 * 16 sleeps measured", "the floor: the sleeps' R ms", "the ceiling: the
 * sleeps' R ms" or "the second latest of the last 64 sleeps' wakes".  The
 * length written, as snprintf. */
int pace_wake_text(const PaceWake *w, char *out, unsigned size);

/* The part of a step's late start the presents made: its start startNs past
 * the later of its due time and the step before's end (a step that ran late
 * carries its lateness into the next start: the game's, not the
 * pictures'), less the pacer's wake wakeNs (pace_wake_ns); 0 when not past
 * them. */
uint64_t pace_step_start_late(uint64_t startNs, uint64_t dueNs, uint64_t prevEndNs,
                              uint64_t wakeNs);

/* A step that missed its period by lateNs is the pictures' when it was held
 * by them (presentsLateNs, pace_step_start_late, plus waitedNs, its waits
 * for a picture's reads) for at least PACE_STEP_MISS_FLOOR_NS and would
 * have ended inside its period without that: lateNs <= presentsLateNs +
 * waitedNs.  A hold under the floor is noise (rc9: the presents 0.3-0.4 ms
 * past the step's start, no wait, the step 0.0-0.1 ms late): the game's */
bool pace_step_by_pictures(bool missed, uint64_t lateNs, uint64_t presentsLateNs,
                           uint64_t waitedNs);

/* The step's time the rule plans by: the estimate and the margin's
 * widening, or the whole period while backed off or before the first step
 * (at least the estimate) */
uint64_t pace_step_est_ns(const PaceStepEst *e, uint64_t periodNs);

/* The step's time the rule plans by for a step that closes a frame or not:
 * that kind's typical time (pace_step_typ_ns) and the margin's widening,
 * the whole period while backed off; pace_step_est_ns while the kind has
 * no sample yet */
uint64_t pace_step_plan_ns(const PaceStepEst *e, bool closes, uint64_t periodNs);

/* pace_step_plan_ns as if not backed off (the normal plan: the kind's
 * typical time and the widening; the estimate and the widening while the
 * kind has no sample, the whole period before the first step) */
uint64_t pace_step_plan_normal_ns(const PaceStepEst *e, bool closes, uint64_t periodNs);

/* The frame planned whole (issue 230; docs/port/DISPLAY.md "Further
 * presents and the game step").  A further picture's reads hold the
 * renderer's state, so the step that closes the next frame waits for them,
 * and the game step and the pictures' reads run one after another: two
 * pictures a frame need S + 2R inside the frame's two periods (S the
 * closing step, R a picture's reads).  Planned step by step, the closing
 * step had to end inside its own period, so after a held picture the next
 * one was held too as soon as S + 2R passed 3P - S - 2 ms, and the rate
 * fell from two pictures a frame to one at a step of the reads (the
 * Steam Deck's waterfall: 60 to 30 a second at reads of about 19 ms with a
 * 5 ms closing step, where one picture more every other frame, 45 a second,
 * kept every step inside the frame).  The step between frames after a
 * closing step makes no renderer call in play (it waited for no picture:
 * betweenWaited false), so it starts when the closing step ends and only
 * it has to end inside its own period: the closing step, the step between
 * (afterNs) and the margin share the frame's two periods.  True when the
 * next step closes a frame (sinceClose and frameSteps as
 * pace_step_closes), the frame's length is known and longer than a step,
 * the step after it closes none, and the last step between frames waited
 * for no picture's reads (a step between that did wait plans the next
 * frame step by step, as before).  window_present.c rt_ask
 * (PaceRtAsk.afterBetween). */
bool pace_step_frame_planned(unsigned sinceClose, unsigned frameSteps, bool betweenWaited);

/* Whether the game's steps wait for no picture's reads
 * (PaceRtAsk.readsFree; docs/port/DISPLAY.md "Further presents and the game
 * step"): the game thread goes on beside them (beside:
 * rd_thread_reads_beside), and neither the last step that closed a frame
 * (closeWaited) nor the last one between frames (betweenWaited) waited for
 * any.  A step can still wait (a settings change, a state loaded, the bound
 * of what is kept meanwhile): the steps after one that did are planned with
 * the wait until a step of its kind goes by without. */
bool pace_step_reads_free(bool beside, bool closeWaited, bool betweenWaited);

/* When the step that just ran must have ended (window_present.c
 * step_note's miss): its deadline; for a step that closed a frame planned
 * whole (frame: it closed one, the frame's length is known and longer than
 * a step, the step between before it waited for no picture), the frame's
 * end less the step between's plan (betweenNs), at least the deadline */
uint64_t pace_step_end_by_ns(uint64_t deadlineNs, uint64_t periodNs, bool frame,
                             uint64_t betweenNs);

/* The render thread's picture in progress for the plan (render_thread.c
 * ico_render_thread_plan, PaceRtAsk.sinceNs): the job's start as the
 * render thread wrote it (beatSinceNs), or, a picture posted that the
 * render thread has not taken yet (pending), the post's time (postNs);
 * 0: none.  Before this a picture posted a moment ago read as none until
 * the render thread woke: the ask right after each hand-over saw the
 * render thread idle, planned a further picture as if posted at once and
 * moved the pipe's reads' end back to the job before's (the Steam Deck's
 * log: 600 asks a block corrected by 15-24 ms each) */
uint64_t pace_rt_plan_since(uint64_t beatSinceNs, bool pending, uint64_t postNs);

/* The render thread's pipeline as the game thread predicts it (PaceRtPipe):
 * a picture handed over makes no graphics call for its interpolation
 * (interpNs), then waits for the submit thread to finish the picture
 * before it (its submit and present, submitNs: submitFreeNs) and for the
 * GPU to finish the picture two before it (the slot fences,
 * RHI_FRAMES_IN_FLIGHT 2 pictures in flight: gpuDoneNs[0]; the picture
 * before, gpuDoneNs[1], when the presents wait for the GPU, the driver's
 * back-pressure, with the submit thread off: pace_rt_pipe_behind), the
 * GPU finishing a picture every gpuNs (the window's GPU span; 0: not
 * known, no fence predicted), then reads cpuNs of its own (the reads less
 * those waits).  The reads end there, and never before the reads
 * as measured with their waits (readsNs). */
typedef struct PaceRtPipe {
    uint64_t submitFreeNs;
    uint64_t gpuDoneNs[2]; /* the older and the newer picture's predicted GPU end */
} PaceRtPipe;

/* A further present's question (the window's estimates; render_thread.h
 * IcoRtPlan, window_present.c) */
typedef struct PaceRtAsk {
    uint64_t nowNs;     /* when it would be handed over */
    uint64_t dueNs;     /* the next step's due time */
    uint64_t periodNs;  /* the step's period */
    uint64_t stepNs;    /* the next step's time to plan by (pace_step_plan_ns) */
    uint64_t afterNs;   /* the step after it's (0: stepNs) */
    bool nextBetween;   /* the next step closes no frame (false: it does, or not known) */
    bool afterBetween;  /* the frame planned whole (pace_step_frame_planned): the next step
                           closes a frame and the step after it is a step between frames that
                           waits for no picture */
    bool readsFree;     /* the steps wait for no picture's reads (pace_step_reads_free): no
                           further picture can make one late, and the rule's tests, each a step
                           starting late by such a wait, hold none */
    uint64_t sinceNs;   /* the render thread's picture in progress started (0: none) */
    uint64_t readsNs;   /* a picture's reads, waits included (the hand-over) */
    uint64_t pictureNs; /* its whole job on the render thread */
    uint64_t presentNs; /* its present call's wait */
    uint64_t refreshNs; /* the display's refresh (0: not known) */
    uint64_t cpuNs;     /* its reads less their waits (0: not known: readsNs alone) */
    uint64_t interpNs;  /* its interpolation, before its first graphics call */
    uint64_t submitNs;  /* the submit thread's job before the next picture (0: none, or
                           the frame slots apart: the next picture records meanwhile) */
    bool submitOn;      /* the submit thread runs (its present's wait is inside the job the
                           next picture waits for: pace_rt_pipe_behind) */
    uint64_t gpuNs;     /* the GPU's time a picture (0: not known) */
    /* The GPU's time of the picture this ask hands over, when it is known to
       differ from gpuNs (0: gpuNs): a keep frame's (lists 11 and 12 drawn
       over the picture held, or that picture shown again: about a
       millisecond on the Pixel 4 XL against a scene's 22 to 25 ms), its
       typical from the keep frames' own records (pace_rt_post_gpu_ns).
       pace_rt_pipe_post gives the picture this time; the step rule plans
       the pictures after it by it */
    uint64_t postGpuNs;
    bool paced;  /* vsync off or mailbox (pace_budget_paced_mode) */
    bool asMade; /* vsync off and uncapped (pace_rt_as_made) */
    /* The idle ask (slotAhead): the GPU's typical time a picture and its
       longest lately (PaceStepEst.gpuTyp, gpuLongNs; 0: not known) */
    uint64_t gpuTypNs, gpuLongNs;
    bool slotAhead; /* a picture's job ends waiting for the next picture's frame slot
                           (rd_thread_slot_ahead_on): its end the later of its reads' and the
                           GPU's end of the picture before it (the idle ask) */
    /* The present's wait is the GPU's back-pressure on the picture before
       (OpenGL ES's swap, and desktop OpenGL's where it never waits for the
       display, on Wayland: pace_present_gpu; false on every
       other backend, desktop OpenGL elsewhere among them), the wait the slot ahead's
       plan holds already (the job's end at the GPU's end of the newer
       picture, gpuDoneNs[1]): with slotAhead, neither PACE_RT_BEHIND nor the
       fence before (pace_rt_pipe_behind) is read from it */
    bool presentGpu;
    /* The backend is OpenGL ES (RHI_BACKEND_OPENGL_ES: window_present.c
       rt_ask), whatever the release candidate's switch for presentGpu says:
       its hand-overs keep the pipe's ends as they are (pace_rt_pipe_hand),
       corrected at the idle asks alone (pace_rt_pipe_cap_ns), the pacing
       measured on the Pixel 4 XL */
    bool backendGles;
} PaceRtAsk;

/* PaceRtAsk.presentGpu by the backend: OpenGL ES (es) always; desktop OpenGL
 * (gl: either OpenGL) where its swaps do not wait for the display (mailbox:
 * rhi_present_mailbox); no other backend, mailbox or not. */
bool pace_present_gpu(bool es, bool gl, bool mailbox);

/* When the reads of a picture handed over at postNs end (the pipeline p
 * and the estimates in q; behind: the presents wait for the GPU) */
uint64_t pace_rt_pipe_reads_end(const PaceRtPipe *p, uint64_t postNs, const PaceRtAsk *q,
                                bool behind);

/* A picture handed over whose reads end at readsEndNs: the submit thread
 * busy until readsEndNs + submitNs, the GPU's newer picture ending gpuNs
 * (postGpuNs where set: a keep frame's) after the later of those reads and
 * the picture before it (gpuNs 0: the GPU's ends kept) */
void pace_rt_pipe_post(PaceRtPipe *p, uint64_t readsEndNs, const PaceRtAsk *q);

/* A picture really handed over at postNs (window_present.c rt_pipe_posted):
 * the pipe's ends first held to what the pipe can hold, then the picture's
 * reads' end predicted (pace_rt_pipe_reads_end, pace_rt_pipe_behind) and
 * posted.  The rule: the prediction never runs further ahead of the clock
 * than the pictures in flight take, at their measured times, so a rate the
 * device can make is never refused for work the GPU does not have.
 *   With no submit thread (q->submitOn false, submitNs 0) the render thread
 * hands each picture to the GPU and presents it inside its own job, and a
 * hand-over drains the job before.  So at postNs that job is done
 * (submitFreeNs no later than postNs); with the slot ahead the GPU is done
 * with the picture before that one (gpuDoneNs[0] no later than postNs) and
 * has the job before's at most (gpuDoneNs[1] no later than its longest
 * picture lately after postNs); without the slot ahead both may still be on
 * it, one longest picture more each.  After the post the newer end is at
 * most that, the picture's own reads and its GPU time ahead.
 *   Before, each post started at the newer end the posts before it had
 * predicted, and with the presents behind (pace_rt_pipe_behind) put the
 * picture's reads after it too: wherever the reads and the GPU's time
 * together were longer than the time between hand-overs, every picture added
 * the difference.  A Chromebook on desktop OpenGL (reads of 51 ms, 37 ms of
 * GPU, some presents waiting 50 to 60 ms with its window not selected) ran
 * the prediction up by 35 s in 144 s, 276 s at the most, and every light
 * scene after it was held at one picture a game frame until the clock had
 * caught up (pace_rate_test testUnselected).
 *   OpenGL ES (q->backendGles) keeps its ends here and is corrected at its
 * idle asks, as measured on the phone; with the submit thread on the ends
 * are that thread's too, and are kept.  Returns how far the newer end was
 * cut (ns; 0: not at all). */
uint64_t pace_rt_pipe_hand(PaceRtPipe *p, uint64_t postNs, const PaceRtAsk *q);

/* The GPU's time a keep frame's picture is planned by (PaceRtAsk.postGpuNs):
 * keep, the picture handed over is a keep frame's (rd_last_frame_keep), and
 * keepTyp the keep frames' presented records' GPU times (pace_rt_typ_note,
 * the window's perf_drain).  0 (the picture planned at gpuNs, as every
 * other) when it is not a keep frame's, when no keep frame was timed yet,
 * or when the keep frames' typical is not under gpuNs.  The Pixel 4 XL's
 * frame slots one at a time (the submit thread on, no timeline semaphore):
 * the picture after a keep frame waits for the GPU end of the picture
 * before the keep frame (its slot fence, and the keep frame's present on
 * the submit thread returning there), so the pipe that gave the keep frame
 * the scene's 24.4 ms saw that picture's slot two pictures later than it
 * came, held the further presents planned behind it, and the GPU, done
 * with the keep frame in about a millisecond, idled (pace_rate_test
 * testPhoneKeep: 44 of the 68 ms a second the GPU idled in the pause menu
 * followed a keep frame) */
uint64_t pace_rt_post_gpu_ns(bool keep, const PaceRtTyp *keepTyp, uint64_t gpuNs);

/* The presents wait for the display or the GPU: the present call's wait
 * half a refresh or more (PACE_RT_BEHIND_DIV) */
bool pace_rt_behind(uint64_t presentNs, uint64_t refreshNs);

/* The present's wait read as the GPU's (PaceRtAsk.presentGpu): with the slot
 * ahead (slotAhead) and presentGpu, the present call's wait is the one the
 * slot ahead's plan holds, so no hold or fence is read from it */
bool pace_rt_present_planned(const PaceRtAsk *q);

/* The pipe's fence when it predicts a further picture's reads: the
 * picture before's (behind: the driver's back-pressure, a present that
 * waits for the GPU's earlier pictures, holding the render thread's next
 * picture) only with the submit thread off (q->submitNs 0) and the
 * presents behind (pace_rt_behind).  With the submit thread on, the
 * present and its wait are the submit thread's job (submitNs, the
 * pipeline's submitFreeNs): the next picture's first graphics call waits
 * for that already, and the slot fences stay at RHI_FRAMES_IN_FLIGHT
 * pictures in flight.  rc12 (the v0.9.8-rc12 test log
 * :648-:654, a phone, stage 6): the submit thread's present
 * waited 2.2 ms on average, its recent longest 7.6 ms, over half the 120
 * Hz refresh nearly all the block, so the pipe planned one picture in
 * flight: every further picture waited for the frame's own picture's 21.7
 * ms on the GPU, 581 held, 32.6 presented fps where the GPU makes 46
 * (docs/port/evidence/pacing/pace5/rc12_cells.out) */
bool pace_rt_pipe_behind(const PaceRtAsk *q);

/* Which end set a picture's predicted reads' end (pace_rt_pipe_reads_end):
 * the reads as measured (their waits in), or the later of its
 * interpolation, the submit thread free and the GPU's slot fence, then
 * its own reads past the interpolation */
typedef enum PaceRtBound {
    PACE_RT_BY_READS = 0, /* the reads as measured */
    PACE_RT_BY_INTERP,    /* its interpolation: no wait before its first graphics call */
    PACE_RT_BY_SUBMIT,    /* the submit thread busy with the picture before */
    PACE_RT_BY_FENCE      /* the GPU's slot fence */
} PaceRtBound;

#define PACE_RT_BOUNDS 4

/* A predicted reads' end and its parts (absolute times, the ask's clock) */
typedef struct PaceRtEnd {
    uint64_t measuredNs; /* the post and the reads as measured (readsNs) */
    uint64_t interpNs;   /* the post and the interpolation (0: cpuNs not known) */
    uint64_t submitNs;   /* the submit thread free (0: idle or none) */
    uint64_t fenceNs;    /* the slot fence waited for (0: none predicted) */
    uint64_t endNs;      /* the reads' end */
    PaceRtBound bound;
} PaceRtEnd;

/* pace_rt_pipe_reads_end with its parts in e */
uint64_t pace_rt_pipe_reads_end_parts(const PaceRtPipe *p, uint64_t postNs, const PaceRtAsk *q,
                                      bool behind, PaceRtEnd *e);

/* The test of pace_rt_step_miss that held a further present */
typedef enum PaceRtTest {
    PACE_RT_TEST_NONE = 0, /* none: handed over (or held before the rule) */
    PACE_RT_TEST_NEXT,     /* the next step would start past its slack */
    PACE_RT_TEST_AFTER,    /* the step after it, behind the next frame's picture */
    PACE_RT_TEST_GPU       /* with the slot ahead: a step between frames behind the GPU's end
                              of it or of the picture before it (the idle ask) */
} PaceRtTest;

/* pace_rt_step_miss's working, every input's use and every intermediate
 * (absolute times, the ask's clock): the decision trace of a further
 * present (window_present.c, the log line pace_rt_trace_text) */
typedef struct PaceRtTrace {
    uint64_t busyLeftNs; /* the picture in progress's time left */
    uint64_t postNs;     /* the further picture handed over */
    uint64_t tailNs;     /* its job past its reads (pictureNs - readsNs) */
    uint64_t slackNs;    /* the next step's slack, period - (stepNs + margin) */
    uint64_t slackBNs;   /* the step after's */
    bool behind;         /* the presents' wait half a refresh or more (pace_rt_behind) */
    bool fenceBefore;    /* the pipe waited for the picture before's fence (pace_rt_pipe_behind) */
    PaceRtEnd reads;     /* the further picture's reads */
    /* the second test (afterAsked: it ran): the next step's end with the
       further picture and without, the next frame's picture posted, its
       reads with and without, the step after's start with and without */
    bool afterAsked;
    uint64_t endANs, endA0Ns, newPostNs, startBNs, startB0Ns;
    PaceRtEnd newReads, newReads0;
    /* The idle ask's test (gpuAsked: it ran; PACE_RT_TEST_GPU): the further
       picture's job end, the GPU's end of it at its longest lately, and the
       latest starts of the steps between frames after the next two new
       frames' pictures */
    bool gpuAsked;
    uint64_t jobEndNs, gpuEndNs, limitANs, limitBNs;
    /* planned with the frame whole (PaceRtAsk.afterBetween): slackNs is the
       frame's, and no test of the step after it */
    bool frame;
    /* no step waits for the reads (PaceRtAsk.readsFree): no test asked */
    bool readsFree;
    PaceRtTest test; /* the test that held it */
} PaceRtTrace;

/* pace_rt_step_miss with the pipe's fence chosen by behind (true: the
 * picture before's) and its working in t (not NULL) */
bool pace_rt_step_trace(const PaceRtAsk *q, const PaceRtPipe *p, uint64_t busyLeftNs, bool behind,
                        PaceRtTrace *t);

/* True when a further present handed over once the picture in progress is
 * done (busyLeftNs) would make a step miss its period: the next step,
 * which starts when the further picture's reads end (or at its due time),
 * would start later than its slack past its due time; or, when the next
 * step closes a frame (not nextBetween), the step after it, behind the
 * next new frame's own picture (posted when the next step ends, after the
 * further picture's whole job; never held, every frame is shown), would
 * start later than its slack past its due time, and later than it would
 * without the further picture.  Each step's slack is its own: period -
 * (its time + PACE_RT_STEP_MARGIN_NS), stepNs the next one's, afterNs the
 * one after's, 0 when the step needs the whole period (then only the
 * further picture's own delay is held).  When the next step closes no
 * frame there is no new frame's picture after it, and the step after it
 * starts past its due time only by the next one's end, which the first
 * test keeps inside the period.
 * False when the steps wait for no picture's reads (q->readsFree): what a
 * further picture leaves on the render thread and the GPU then falls on the
 * next new frame's hand-over alone, which the pace waits for up to the
 * step's deadline (pace_timer_next), and the present allowance holds the
 * pictures to the GPU's rate.
 *
 * Over the game's frame (two steps at 60 Hz) this is the frame's budget:
 * the step closing a frame (its work, 9 ms on a phone) may start late by
 * its own slack (period less its time and the margin, 5-6 ms), the step
 * between (under 1 ms) by most of its period; a frame's two pictures
 * chain the closing step, the frame's own picture's reads, its submit and
 * the further picture's reads, and the lateness that chain leaves past the
 * frame's period carries into the next frame until a further picture is
 * held: no step ends past its period, the lag stays under the closing
 * step's slack, and the sound, up to 120 ms ahead of the game, is never
 * held back by it (docs/port/DISPLAY.md "Further presents and the game
 * step"). */
bool pace_rt_step_miss(const PaceRtAsk *q, const PaceRtPipe *p, uint64_t busyLeftNs);

/* The render thread's hold on a further present (the window, every mode):
 * paced, first PACE_RT_OVERRUN as pace_rt_further_hold (the present's drain
 * would hold the game thread for a picture whose end is not known: the
 * fences bound the GPU's pictures, not the render thread's job), then,
 * unless asMade or the submit thread on (submitOn, or a job of its own
 * before the next picture, submitNs: as pace_rt_pipe_behind reads it),
 * PACE_RT_BEHIND; then
 * PACE_RT_MISS by pace_rt_step_miss.  With the submit thread on the
 * present's wait is inside the submit thread's job, which the next
 * picture's first graphics call already waits for and the pipe predicts
 * (pace_rt_pipe_behind), so the presents waiting half a refresh hold
 * nothing by themselves: rc14 (the v0.9.8-rc14 test log
 * :639) had them so in 703 of 1027 asks, which on the paced
 * path (Android's defaults, vsync on with Frame rate 60 on a 120 Hz
 * mailbox) held every further present, 30 a second for 30 game frames
 * (pace_loop testDefaults). */
PaceRtHold pace_rt_further_ask(const PaceRtAsk *q, const PaceRtPipe *p);

/* pace_rt_further_ask with the rule's working in t (not NULL; zeroed, its
 * test PACE_RT_TEST_NONE when held before the rule or handed over) */
PaceRtHold pace_rt_further_trace(const PaceRtAsk *q, const PaceRtPipe *p, PaceRtTrace *t);

/* The back-off's evidence (PaceStepEst, pace_step_est_judge): whether the
 * further present asked as q (planned by the back-off's whole period)
 * would be handed over by the normal plan, the same ask with the next
 * step and the step after planned by pace_step_plan_normal_ns (nextCloses,
 * afterCloses: whether they close a frame) and judged by
 * pace_rt_further_trace on the pipe p: PACE_RT_GO */
bool pace_step_normal_fits(const PaceStepEst *e, const PaceRtAsk *q, const PaceRtPipe *p,
                           bool nextCloses, bool afterCloses);

/* The decision trace of a further present held by the rule (q the ask, t
 * its working; n the hold's number in the 10 s block), every time against
 * the next step's due time, the line after "window: step rule: ":
 *   held (hold 3 in this 10 s block): asked 9.4 ms before the next step's
 *   due time, the picture in progress done in 0.0 ms, posted at -9.3; its
 *   reads would end at +6.3 ms, set by the GPU's slot fence (the picture
 *   before's: the presents wait 7.6 ms at the longest lately, half a
 *   refresh or more, the submit thread off) [the measured reads -0.2, the
 *   interpolation -6.1, the submit thread free -1.6, the fence +0.9, then
 *   5.4 ms of its own]; the next step closes a frame, planned at 9.2 ms
 *   and the 2.0 ms margin: it may start 5.5 ms late; held: its start
 *   past that by 0.8 ms; [the step after: ...]; the inputs: reads 9.1 ms
 *   (8.6 its own, 3.2 the interpolation), the whole job 9.2, the submit
 *   thread's part 7.7, the GPU 21.7 a picture, the period 16.7
 * The length snprintf gives (out NUL-terminated within len). */
int pace_rt_trace_text(const PaceRtAsk *q, const PaceRtTrace *t, unsigned n, char *out,
                       unsigned len);

/* The rule's asks in a 10 s block, for the line after them: how many, how
 * many held by which test and by how much past its slack, which end set
 * the held ones' reads' end, how often the presents were behind and the
 * fence the picture before's; the inputs' sums (means at the line) */
typedef struct PaceRtTraceSum {
    unsigned asks, held, byNext, byAfter, byGpu, behind, fenceBefore;
    unsigned bound[PACE_RT_BOUNDS];              /* of the held ones */
    uint64_t overNextNs, overAfterNs, overGpuNs; /* past the slack, summed by test */
    /* The idle ask: the waits for the render thread before an ask (and those not
       idle by the step's deadline), their time; the asks whose pipe was
       corrected by what had ended (pace_rt_pipe_idle), by how much */
    unsigned fillWaits, fillLate, fixes;
    uint64_t fillWaitNs, fixNs;
    uint64_t busyLeftNs, readsNs, cpuNs, interpNs, submitNs, gpuNs, presentNs, stepNs, afterNs;
    /* the asks planned with the frame whole (PaceRtTrace.frame), of them held */
    unsigned frames, framesHeld;
    unsigned readsFree; /* the asks with no step waiting for the reads (PaceRtTrace.readsFree) */
    /* The idle asks whose pipe's newer GPU end was pulled back
       (pace_rt_pipe_cap_ns), by how much */
    unsigned caps;
    uint64_t capNs;
    /* The hand-overs that cut it to what the pipe can hold
       (pace_rt_pipe_hand), by how much, and the most of one */
    unsigned hands;
    uint64_t handNs, handMaxNs;
} PaceRtTraceSum;

/* One ask of the rule (why its answer: PACE_RT_MISS held by t->test) */
void pace_rt_trace_sum_add(PaceRtTraceSum *s, const PaceRtAsk *q, const PaceRtTrace *t,
                           PaceRtHold why);

/* The idle ask's events into the block's sums: a wait for the render thread
 * before an ask (waitNs; late: not idle by the step's deadline, no ask), a
 * pipe corrected at an ask (fixNs: how far pace_rt_pipe_idle moved its ends;
 * 0 counts nothing) */
void pace_rt_trace_sum_fill(PaceRtTraceSum *s, uint64_t waitNs, bool late);
void pace_rt_trace_sum_fix(PaceRtTraceSum *s, uint64_t fixNs);
/* An idle ask's pull-back of the pipe's newer GPU end (pace_rt_pipe_cap_ns;
 * 0 counts nothing): "; the newer GPU end pulled back to the job's end and the
 * GPU's longest picture lately in N asks (X ms on average)" */
void pace_rt_trace_sum_cap(PaceRtTraceSum *s, uint64_t capNs);
/* A hand-over's cut of the newer GPU end (pace_rt_pipe_hand's; 0 counts
 * nothing): "; the newer GPU end cut to the pictures the GPU can have at N
 * hand-overs (X ms on average, at most Y)", with no ask in the block too */
void pace_rt_trace_sum_hand(PaceRtTraceSum *s, uint64_t cutNs);

/* The block's line after "window: step rule: " (nothing asked: the
 * count, the waits and the hand-overs' cuts alone):
 *   in 10 s 1214 further presents asked of the rule, 581 held by a step's
 *   period (575 the next step's start past its slack, by 6.1 ms on
 *   average; 6 the step after's, by 1.2 ms), 633 passed by the rule; the held
 *   ones' reads ended by the measured reads 10, the interpolation 3, the
 *   submit thread 50, the GPU's slot fence 518; the presents waited half
 *   a refresh or more in 1100 asks (the fence of the picture before
 *   predicted in 0: the submit thread on); the asks' means: the picture in
 *   progress done in 2.1 ms, reads 9.1 ms (8.6 its own, 3.2 the
 *   interpolation), the submit thread's part 7.7 ms, the GPU 21.7 ms a
 *   picture, the present's wait 7.6 ms at the longest lately, the next
 *   step planned at 5.0 ms, the step after at 5.0 ms
 * The length snprintf gives; with every part it fits PACE_RT_SUM_TEXT_MAX. */
#define PACE_RT_SUM_TEXT_MAX 2816
int pace_rt_trace_sum_text(const PaceRtTraceSum *s, double seconds, char *out, unsigned len);

/* Vsync off and the frame rate uncapped, the timer path (no FIFO lock),
 * the render thread on: pictures as they are made, as on a PC with vsync
 * off.  No allowance refusal (the allowance a measurement only) and no
 * PACE_RT_BEHIND hold; the step-deadline rule and the overrun hold stay,
 * and the GPU's own back-pressure (the slot fences, RHI_FRAMES_IN_FLIGHT
 * pictures in flight at most) is the limit.  Frame rate Original never
 * presents a frame again and vsync on keeps its rules: false there. */
bool pace_rt_as_made(bool vsync, bool uncapped, bool fifoLock, bool renderThread);

/* Further presents asked of the rule with the render thread idle (the idle ask,
 * docs/port/DISPLAY.md "Further presents and the game step"; window_present.c
 * on the timer path with the render thread on, every mode).  A further
 * present handed over while a picture is in progress waits in its drain for
 * that picture's whole job, and with the frame slots' wait ahead
 * (rd_thread.c slotAhead) the job ends only when the GPU has ended the
 * picture before it: the rule planned that end by the job's typical time
 * (PaceRtAsk.pictureNs), which mixes jobs that waited for a full GPU with
 * jobs that did not.  On the owner's Pixel in the opening (rc33 :880-:881, a
 * GPU of 21 ms a picture) the typical job was 19-23 ms: a picture asked
 * just after the step between frames was planned to start 2.9 ms past the
 * next step's due time where the pipe's own fence said its slot would be
 * free 3.7 ms before it (rc33 :814), and the presents ran up to 12.7 ms past
 * a step's start (rc33 :820: a hand-over waiting in its drain for a job
 * longer than planned), the misses that began the back-offs (290 of 600
 * steps planned at the whole period in that block, rc33 :880).  So the pace asks only with
 * no picture in progress:
 *   PACE_FILL_ASK   the render thread idle (sinceNs 0): ask the rule now;
 *   PACE_FILL_WAIT  a picture in progress: wait for its job's end (at most
 *                   to deadlineNs: past it, none this step), then ask;
 *   PACE_FILL_NONE  the deadline passed.
 * The rule then plans a post at nowNs exactly, and the hand-over never
 * waits in its drain: a further present never holds the game thread past
 * the time the rule allowed. */
typedef enum PaceFill { PACE_FILL_ASK = 0, PACE_FILL_WAIT, PACE_FILL_NONE } PaceFill;

/* The window's build default (window_present.c): 1, the idle ask on every
 * platform with the render thread on, on the timer path (not under the vsync
 * lock, not at Frame rate Original); a build with -DPACE_FILL_DEFAULT=0 asks
 * as before (the variant to compare on a phone).  No config key. */
#ifndef PACE_FILL_DEFAULT
#define PACE_FILL_DEFAULT 1
#endif

PaceFill pace_rt_fill(uint64_t nowNs, uint64_t sinceNs, uint64_t deadlineNs);

/* The GPU's longest picture lately for the idle ask's test (PaceRtAsk.gpuLongNs),
 * one GPU record (window_host.c perf_drain) at a time: the record when it is
 * longer, else falling a PACE_RT_GPU_LONG_DECAY-th of the way to it (a
 * picture 20 ms over the others still counts 5.5 ms over them 40 pictures
 * later, about a second at the opening's 40 a second).  The phone's GPU
 * takes single pictures far over its median (rc33 :774: the median 20.5 ms,
 * the worst 36), and a further picture that leaves the GPU a picture behind
 * puts the next one on a step: a maximum that forgot them within 8
 * pictures (pace_rt_estimate) planned the backlog by 31-33 ms where the
 * model's 50 ms pictures came (pace_loop_test testFill) */
#define PACE_RT_GPU_LONG_DECAY 32u
uint64_t pace_rt_gpu_long(uint64_t estNs, uint64_t sampleNs);

/* The pipe (PaceRtPipe) at an ask with the render thread idle (q->nowNs),
 * corrected by what is known: the render thread's last job ended at
 * jobEndNs (0, or later than now: now), by its wait for the next picture's
 * frame slot (byFence: the slot ahead blocked) or by its reads.
 *   - the picture before's reads (submitFreeNs, when no submit thread's job
 *     comes before the next picture: q->submitNs 0) ended by then;
 *   - with the slot ahead (q->slotAhead), byFence: the GPU's end of the
 *     picture whose slot the next picture takes (gpuDoneNs[0]) was then,
 *     and the picture after it (gpuDoneNs[1]) ends at least q->gpuNs later;
 *     not byFence: that GPU end was no later than then;
 *   - with the slot ahead and no submit thread (q->submitOn false: the
 *     render thread hands each picture to the GPU and presents it inside its
 *     own job: OpenGL, OpenGL ES, Direct3D 11, whose job may end later still
 *     by its wait for room in the present queue, and Vulkan with the submit
 *     thread off), the newer picture (gpuDoneNs[1]) went to the GPU before
 *     the job ended and the older one was done by then: it ends no later
 *     than the GPU's longest picture lately (q->gpuLongNs, at least
 *     q->gpuNs) after that end, and is pulled back to it
 *     (pace_rt_pipe_cap_ns: by how much).  Without it the newer end was
 *     never pulled back and each post started the next picture there: on
 *     OpenGL ES the Pixel 4 XL's pipe ran 40 to 55 s ahead of the clock, on
 *     desktop OpenGL a Chromebook's up to 276 s, and the GPU test held every
 *     further present (one picture a game frame, pace_rate_test testPhoneGl,
 *     testOtherBackends).
 * The pipe predicts by the median GPU time and the typical reads; the
 * GPU's own times run longer than the median (rc33 :884: the median 20.5
 * ms, the mean 21.9, the worst 37), so its ends drift early under a
 * full GPU and late after a hold (rc33 :853: a further picture held by the
 * submit thread free at +1.7 ms with the render thread idle).  Each ask
 * starts from the last observed end instead.  Returns how far the ends
 * moved in all (ns; 0: none moved), for the block's line. */
uint64_t pace_rt_pipe_idle(PaceRtPipe *p, const PaceRtAsk *q, uint64_t jobEndNs, bool byFence);

/* How far pace_rt_pipe_idle(p, q, jobEndNs, ...) pulls the newer GPU end
 * back (ns; 0: not at all), asked before it for the block's line */
uint64_t pace_rt_pipe_cap_ns(const PaceRtPipe *p, const PaceRtAsk *q, uint64_t jobEndNs);

/* The counts cleared; last kept, so the interval across two blocks counts
 * in the second (zero the struct to forget it too). */
void pace_intervals_reset(PaceIntervals *s);

/* One time ns (any monotonic clock, above 0) against slotNs. */
void pace_intervals_add(PaceIntervals *s, uint64_t ns, uint64_t slotNs);

/* The mean interval a refresh (ns; 0 with none). */
double pace_intervals_mean(const PaceIntervals *s);

/* A measured refresh against the reported one in ppm: positive when the
 * measured refresh is longer (a grid on the report runs faster than the
 * display); 0 when either is 0. */
double pace_ppm(double measuredNs, double reportedNs);

/* The 10 s line's display clock part under the lock ("display timing on:
 * K presents timed, phase nudge +M ms, L late, E early", "display clock
 * vblank (output NAME, measured T ms, slot +P ppm, phase +F ms)", ...,
 * "display clock off"; docs/port/DISPLAY.md), the counts the block's (the
 * totals less the given ones at its start), output the vblank clock's
 * output name.  The length written, as snprintf. */
int pace_lock_timing_text(const PaceLock *L, const char *output, unsigned seenAt, double nudgeAt,
                          unsigned lateAt, unsigned earlyAt, char *out, unsigned size);

/* The pictures the display showed, from a swapchain's own counts (DXGI's
 * frame statistics: PresentCount and PresentRefreshCount of the last
 * picture shown): over two samples, shown = the presents shown between,
 * refreshes = the refreshes between, and when more refreshes passed than
 * pictures were shown the difference is pictures shown again (repeats).
 * A count that went back (a new swapchain) or a gap of more than
 * PACE_SHOWN_GAP refreshes (a pause) starts again from that sample
 * (resets). */
#define PACE_SHOWN_GAP 240u

/* Zero-initialise. */
typedef struct PaceShown {
    uint64_t lastPresent, lastRefresh;
    bool have; /* lastPresent and lastRefresh hold a sample */
    unsigned shown, refreshes, repeats, resets;
} PaceShown;

void pace_shown_add(PaceShown *s, uint64_t presentCount, uint64_t presentRefresh);

/* Resolution "auto" (video_options.h ICO_RES_AUTO).  The window
 * feeds each present's cost (the GPU time of a replay when the backend has
 * timestamps, else its CPU time without the acquire and the present, which
 * wait for the display) into a PaceSamples; every PACE_AUTO_WINDOW_NS it asks
 * pace_auto_resolution_step for the scene scale and starts a new window.
 *
 * The rule: when the median cost over the window (at least
 * PACE_AUTO_WINDOW_NS of samples, at least PACE_AUTO_MIN_SAMPLES of them)
 * is above 70 % of the frame budget (1/60 s, or the frame rate cap's
 * period), the scale steps down once: the window's own size (scale 0) goes
 * to the largest of 3x, 2x, 1x below the window's scale, Nx to (N-1)x and
 * anything above 3x straight to 3x;
 * never below 1x, never back up, and at most once per PACE_AUTO_WINDOW_NS
 * (lastStepNs). */
#define PACE_AUTO_SAMPLES 256
#define PACE_AUTO_MIN_SAMPLES 8
#define PACE_AUTO_WINDOW_NS 2000000000ull

/* Zero-initialise (or pace_samples_reset) before the first sample. */
typedef struct PaceSamples {
    uint64_t cost[PACE_AUTO_SAMPLES]; /* a ring: the newest PACE_AUTO_SAMPLES */
    unsigned count;                   /* valid entries, up to PACE_AUTO_SAMPLES */
    unsigned next;                    /* where the next cost goes */
    uint64_t firstNs;                 /* the window's start (0: its first sample's time) */
    uint64_t lastNs;                  /* the newest sample's time */
    uint64_t budgetNs;                /* the frame budget the costs are held against */
    uint64_t lastStepNs;              /* when the scale last stepped (0: never) */
} PaceSamples;

/* A new window starting at nowNs: the samples dropped; budgetNs and
   lastStepNs kept. */
void pace_samples_reset(PaceSamples *s, uint64_t nowNs);

/* One present's cost at time nowNs (any monotonic clock in ns, above 0). */
void pace_samples_add(PaceSamples *s, uint64_t nowNs, uint64_t costNs);

/* The timer path's next move (window_present.c window_present_pace: one
 * call a turn of its loop, the decision order the window ships; the rate
 * model pace_rate_test drives this same function on its simulated clock).
 * In order:
 *   1. the late skip (pace_late_skip): a new frame a whole period late, or
 *      presents slow, is left unpresented (END, why PACE_TIMER_LATE_SKIP or
 *      _SLOW_SKIP, skip set; no sleep);
 *   2. the FIFO hold (pace_fifo_hold, fifoLock with a refresh shorter than
 *      the period): END _FIFO_HOLD, sleep to the deadline;
 *   3. the idle ask (a frame already shown, fill, before the deadline, not
 *      slow, on the screen): the render thread's plan shows a picture in
 *      progress (pace_rt_fill PACE_FILL_WAIT): WAIT_IDLE, why _NOT_IDLE
 *      (the caller waits for the render thread up to the deadline: idle,
 *      it asks again; not idle, the step ends);
 *   4. a further present (a frame already shown): the guard (the deadline
 *      passed, slow, off the screen, or the hand-over's cost past the
 *      deadline without fifoLock), else the step rule (io->further), else
 *      the present allowance (io->allows, not asked as made): END _FURTHER,
 *      sleep (guard, rtWhy: the step rule's answer, PACE_RT_GO for the
 *      allowance; refused: the allowance's);
 *   5. the gap (gapNs, nextPresentNs ahead): its wake past the deadline END
 *      _GAP, sleep; else SLEEP_UNTIL it;
 *   6. the even cadence, as made only (io->even, its hold from now in ms;
 *      over 0.01): its wake past the deadline END _EVEN, sleep; else
 *      SLEEP_UNTIL it;
 *   7. a new frame (not under fifoLock) with a picture in progress in the
 *      plan (sinceNs not 0): WAIT_IDLE, why _NEW_NOT_IDLE (the frame waits
 *      for the render thread only up to the deadline);
 *   8. PRESENT.
 * io->plan: the render thread's plan (false: none), its sinceNs
 * (render_thread.h ico_render_thread_plan); io->further the step rule's
 * answer for a further picture handed over at nowNs (window_present.c
 * rt_further_hold); io->allows the present allowance (pace_budget_allows_
 * paced); io->even NULL: none.  No side effect: the caller counts and logs
 * by what it returns. */
typedef enum PaceTimerDo {
    PACE_TIMER_PRESENT = 0,
    PACE_TIMER_END,         /* the step ends here (why); sleep: to the deadline first */
    PACE_TIMER_WAIT_IDLE,   /* wait for the render thread up to the deadline, then ask again */
    PACE_TIMER_SLEEP_UNTIL, /* sleep to untilNs, then ask again */
} PaceTimerDo;

typedef enum PaceTimerWhy {
    PACE_TIMER_NONE = 0,
    PACE_TIMER_LATE_SKIP,
    PACE_TIMER_SLOW_SKIP,
    PACE_TIMER_FIFO_HOLD,
    PACE_TIMER_NOT_IDLE,
    PACE_TIMER_FURTHER,
    PACE_TIMER_GAP,
    PACE_TIMER_EVEN,
    PACE_TIMER_NEW_NOT_IDLE,
} PaceTimerWhy;

typedef struct PaceTimerIn {
    uint64_t nowNs, deadlineNs, periodNs, refreshNs;
    bool newFrame;    /* the newest frame not presented yet */
    bool skippedLast; /* pace_skip_stops of the frame */
    bool slow, offScreen;
    bool fill;             /* the idle ask (PACE_FILL_DEFAULT) */
    bool fifoLock;         /* the FIFO cap lock: a blocking present */
    bool asMade;           /* pace_rt_as_made: no allowance, the even cadence */
    uint64_t lastReturnNs; /* pace_fifo_hold's */
    bool heldNext;         /* the frame after this one held once (pace_fifo_hold) */
    uint64_t costNs;       /* the guard's: a further present's cost on this thread */
    uint64_t gapNs, nextPresentNs;
} PaceTimerIn;

typedef struct PaceTimerIo {
    void *user;
    bool (*plan)(void *user, uint64_t *sinceNs);
    PaceRtHold (*further)(void *user, uint64_t nowNs);
    bool (*allows)(void *user);
    double (*even)(void *user, uint64_t nowNs);
} PaceTimerIo;

typedef struct PaceTimerStep {
    PaceTimerDo what;
    PaceTimerWhy why;
    bool sleep;       /* END: sleep to the deadline (if before it) */
    PaceSkip skip;    /* _LATE_SKIP / _SLOW_SKIP */
    bool guard;       /* _FURTHER: the guard's */
    PaceRtHold rtWhy; /* _FURTHER: the step rule's (PACE_RT_GO: not it) */
    bool refused;     /* _FURTHER: the present allowance's */
    uint64_t untilNs; /* SLEEP_UNTIL */
} PaceTimerStep;

PaceTimerStep pace_timer_next(const PaceTimerIn *in, const PaceTimerIo *io);

/* The median of the samples (0 with none). */
uint64_t pace_samples_median(const PaceSamples *s);

/* The scene scale resolution "auto" should have: currentScale (0 = the
 * window's size, else N) or the next step down.  windowScale is the
 * window's size against the game's 1x (the presentation box's height over
 * 448), to know which step is below the window's own. */
int pace_auto_resolution_step(const PaceSamples *s, int currentScale, float windowScale);

/* The windowScale pace_auto_resolution_step takes under a temporal upscaler
 * (port/render/rd_upscale.h) of ratio upscaleRatio (the display scale over
 * the scene's, 1..3; 0 none): the display stays the window's, the scene is
 * drawn at the window's scale over the ratio, so the steps start below
 * that: windowScale / upscaleRatio (windowScale itself without one).  The
 * step's result is then the cap on the scene's scale
 * (RdSettings.upscaleRenderCap), not the Resolution. */
float pace_auto_window_scale(float windowScale, float upscaleRatio);

#endif /* ICO_PLATFORM_PACE_POLICY_H */
