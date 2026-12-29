/*
 * port/platform/pace_policy.c
 *
 * The slow-present decision (pace_policy.h).
 */
#include "pace_policy.h"

#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

uint64_t pace_slow_threshold(uint64_t refreshNs, uint64_t periodNs, bool injector)
{
    if (injector) {
        /* one refresh more than the plain threshold */
        return (refreshNs > periodNs ? refreshNs : periodNs) + refreshNs + periodNs / 2;
    }
    return (refreshNs > periodNs ? refreshNs : periodNs) + periodNs / 2;
}

bool pace_cap_above_refresh(int cap, bool mailbox, uint64_t refreshNs)
{
    return cap > 0 && mailbox && refreshNs > 0 && 1000000000ull / (uint64_t)cap < refreshNs &&
           !pace_cap_equals_refresh(cap, refreshNs);
}

uint64_t pace_present_gap(int cap, bool uncappedVsync, bool mailbox, uint64_t refreshNs)
{
    /* a cap above the refresh in mailbox mode: as "uncapped", one present
       a refresh (the display shows no more) */
    if (uncappedVsync || pace_cap_above_refresh(cap, mailbox, refreshNs)) {
        /* one present a refresh, but never fewer than sixty a second: a
           display can report a refresh it is not running at (a 4K screen
           running at 60 Hz can report 30.0 Hz, and one present per
           reported refresh would halve what the screen shows), and sixty
           a second on a true 30 Hz screen costs little. A sixteenth of a refresh early: the sleep's
           overshoot and a game step that a due present lands in only make
           a present later, and the gap counts from the last present's
           start, so a gap of exactly one refresh averaged more than one */
        /* Only in mailbox mode, where a present never blocks: under FIFO a
           present past the screen's own rate waits for the next refresh and
           would hold the game's step with it. */
        const uint64_t sixty = 16666667ull;
        const uint64_t r = mailbox && refreshNs > sixty ? sixty : refreshNs;
        return r - r / 16;
    }
    return cap > 0 ? 1000000000ull / (uint64_t)cap : 0;
}

bool pace_fifo_waits(bool capFifo, bool mailbox)
{
    return capFifo && !mailbox;
}

uint64_t pace_timer_gap(int cap, bool uncapped, bool capFifo, bool mailbox, uint64_t refreshNs)
{
    return pace_fifo_waits(capFifo, mailbox)
               ? 0
               : pace_present_gap(cap, uncapped && mailbox, mailbox, refreshNs);
}

bool pace_cap_equals_refresh(int cap, uint64_t refreshNs)
{
    if (cap <= 0 || refreshNs == 0) {
        return false;
    }
    /* the reported rate in mHz, rounded */
    const uint64_t mhz = (1000000000000ull + refreshNs / 2) / refreshNs;
    const uint64_t frac = mhz % 1000;
    const uint64_t c = (uint64_t)cap * 1000ull;
    /* a whole number (to 0.01 Hz) of 100 Hz or more may be a rate cut down:
       up to 1 Hz above it (below, SDL reports 59 as 59.94: a whole 59 is a
       true 59.00 Hz mode) */
    const uint64_t above = mhz >= 99990 && (frac <= 10 || frac >= 990) ? 1000 : 500;

    return c + 500 >= mhz && c <= mhz + above;
}

bool pace_fifo_hold(uint64_t nowNs, uint64_t lastReturnNs, uint64_t refreshNs, uint64_t deadlineNs,
                    bool frameShown, bool frameHeld)
{
    if (lastReturnNs == 0 || refreshNs == 0 || nowNs < lastReturnNs) {
        return false;
    }
    /* a new frame: shown once the deadline has passed, held at most once */
    if (!frameShown && (nowNs >= deadlineNs || frameHeld)) {
        return false;
    }
    /* the vblank a present made now returns on */
    const uint64_t k = (nowNs - lastReturnNs) / refreshNs + 1;

    return lastReturnNs + k * refreshNs > deadlineNs;
}

PaceSkip pace_late_skip(bool newFrame, bool skippedLast, bool paceSlow, uint64_t nowNs,
                        uint64_t deadlineNs, uint64_t periodNs)
{
    if (nowNs < deadlineNs || !newFrame || skippedLast) {
        return PACE_SKIP_NONE;
    }
    /* a whole step period or more behind the grid */
    if (periodNs > 0 && nowNs - deadlineNs >= periodNs) {
        return PACE_SKIP_LATE;
    }
    return paceSlow ? PACE_SKIP_SLOW : PACE_SKIP_NONE;
}

bool pace_skipped_last(bool skipOpen, uint32_t skippedFrame, uint32_t frame)
{
    return skipOpen && skippedFrame != frame;
}

bool pace_reads_slow(uint64_t readsNs, uint64_t frameNs)
{
    return frameNs != 0 && readsNs > frameNs;
}

void pace_skip_note(PaceSkipRun *r, uint32_t frame, uint64_t nowNs, uint64_t deadlineNs)
{
    if (!r->open) {
        r->open = true;
        r->lateNs = nowNs > deadlineNs ? nowNs - deadlineNs : 0;
        r->fromNs = nowNs;
    }
    r->frame = frame;
}

bool pace_skip_stops(const PaceSkipRun *r, uint32_t frame, uint64_t nowNs, uint64_t deadlineNs,
                     uint64_t periodNs, uint64_t frameNs, uint64_t readsNs)
{
    if (!pace_skipped_last(r->open, r->frame, frame)) {
        return false;
    }
    if (!pace_reads_slow(readsNs, frameNs) || r->lateNs <= frameNs) {
        return true; /* every second frame at least */
    }
    /* less than a period behind: caught up; or the game has had its share */
    return nowNs < deadlineNs + periodNs || nowNs - r->fromNs >= PACE_SKIP_RUN_READS * readsNs;
}

bool pace_original_present(bool keep, uint64_t nowNs, uint64_t dueNs, uint64_t periodNs)
{
    if (keep || dueNs == 0 || nowNs <= dueNs) {
        return true;
    }
    /* a whole period behind, as pace_late_skip's late arm */
    return nowNs - dueNs < periodNs;
}

PaceOrig pace_original_gate(bool keep, bool busy, uint64_t nowNs, uint64_t dueNs, uint64_t periodNs)
{
    if (keep) {
        return PACE_ORIG_PRESENT; /* drawn over the picture before: always */
    }
    if (!pace_original_present(false, nowNs, dueNs, periodNs)) {
        return PACE_ORIG_LATE;
    }
    /* the picture before still walked or presented: this one would wait for
       its present inside its reads, and the step with it */
    return busy ? PACE_ORIG_BUSY : PACE_ORIG_PRESENT;
}

/* How late a close may hand its picture over with the next close still on
   time (pace_policy.h): the frame less the longer of the last picture's reads
   and the tick, which run beside each other; 0 where one is not known */
static uint64_t original_room(const PaceOrigAsk *a, uint64_t nowNs, uint64_t dueNs,
                              uint64_t periodNs, uint64_t readsAgoNs)
{
    const uint64_t frame = a->dueNs != 0 && dueNs > a->dueNs ? dueNs - a->dueNs : 0;

    if (frame > 4u * periodNs || a->shownNs == 0 || readsAgoNs >= nowNs ||
        nowNs - readsAgoNs < a->shownNs) {
        return 0; /* a load or a resync between; or no reads since the picture */
    }
    const uint64_t reads = nowNs - readsAgoNs - a->shownNs;
    const uint64_t used = reads > a->tickNs ? reads : a->tickNs;

    return frame > used ? frame - used : 0;
}

/* Leaving out the frame of a close due at dueNs lets the GPU run dry, or
   that is not known (pace_policy.h "the GPU stays fed"): the picture before,
   ended at its job's end, goes on for gpuNs after it where the job held no
   GPU work of its own; the next close's picture reaches the GPU after its
   reads and rest.  0.9: the GPU's time varies by a few per cent */
static bool original_dry(const PaceOrigAsk *a, uint64_t nowNs, uint64_t dueNs, uint64_t frameNs,
                         uint64_t readsNs)
{
    if (a->gpuNs == 0 || a->jobNs == 0 || frameNs == 0 ||
        a->jobNs >= readsNs + a->gpuNs / 10u * 9u) {
        return true;
    }
    const uint64_t jobEnd = a->shownNs + a->jobNs;
    const uint64_t dry = (jobEnd > nowNs ? jobEnd : nowNs) + a->gpuNs;
    const int64_t own = (int64_t)readsNs + a->restNs;

    return dueNs + frameNs + (own > 0 ? (uint64_t)own : 0u) + 1000000u > dry;
}

void pace_original_gpu(PaceOrigAsk *a, uint64_t gpuNs, int64_t restNs)
{
    a->gpuNs = gpuNs;
    a->restNs = restNs;
}

PaceOrig pace_original_ask(PaceOrigAsk *a, bool keep, bool busy, uint64_t nowNs, uint64_t dueNs,
                           uint64_t periodNs, uint64_t readsAgoNs, uint64_t endedAgoNs,
                           uint64_t readWaitNs)
{
    const bool again = a->firstNs != 0;
    if (!again) {
        const uint64_t out = a->sleptNs + (readWaitNs - a->readsNs);
        const uint64_t all = a->shownNs != 0 && nowNs > a->shownNs ? nowNs - a->shownNs : 0;

        a->firstNs = nowNs;
        a->tickNs = all > out ? all - out : 0;
        a->roomNs = original_room(a, nowNs, dueNs, periodNs, readsAgoNs);
        const uint64_t frame = a->dueNs != 0 && dueNs > a->dueNs ? dueNs - a->dueNs : 0;
        a->dueNs = dueNs;
        const uint64_t longest = a->roomNs < periodNs ? a->roomNs : periodNs;
        if (a->jobNs != 0 && a->shownNs + a->jobNs > dueNs + longest) {
            a->roomNs = 0; /* a job as long as the last would not end in the wait */
        } else if (a->roomNs != 0 &&
                   !original_dry(a, nowNs, dueNs, frame, nowNs - readsAgoNs - a->shownNs)) {
            a->roomNs = 0; /* the GPU has work past the next close's picture */
        }
    }
    const PaceOrig g = pace_original_gate(keep, busy, nowNs, dueNs, periodNs);

    if (g == PACE_ORIG_BUSY && dueNs != 0 &&
        (readsAgoNs < a->tickNs || nowNs < dueNs + a->roomNs)) {
        return PACE_ORIG_WAIT;
    }
    if (g == PACE_ORIG_PRESENT) {
        /* the job of the frame shown before, ended (a keep frame shown over a
           busy one: not known) */
        const bool ended = a->shownNs != 0 && !busy && endedAgoNs < nowNs - a->shownNs;
        a->jobNs = ended ? nowNs - endedAgoNs - a->shownNs : 0;
        if (nowNs > a->firstNs) {
            a->waited++;
            a->waitedNs += nowNs - a->firstNs;
        }
        a->shownNs = nowNs;
        a->sleptNs = 0;
        a->readsNs = readWaitNs;
    }
    a->firstNs = 0;
    /* on time and busy at its first ask, the wait used up: the picture
       before's doing (also where that one ended in the last 0.2 ms) */
    return g == PACE_ORIG_LATE && again ? PACE_ORIG_BUSY : g;
}

void pace_original_slept(PaceOrigAsk *a, uint64_t ns)
{
    a->sleptNs += ns;
}

uint64_t pace_change_pause(uint64_t changeNs, uint64_t lateNs)
{
    return changeNs < lateNs ? changeNs : lateNs;
}

bool pace_owed_resync(PaceOwed *o, uint64_t lateNs, uint64_t waitNs, uint64_t typNs,
                      uint64_t limitNs)
{
    /* one picture's reads waited for: owed; a stall far over them: not */
    if (typNs != 0 && waitNs <= PACE_RT_TYP_CLAMP * typNs) {
        o->owedNs += waitNs;
        o->pictureNs = waitNs > o->pictureNs ? waitNs : o->pictureNs;
    }
    {
        /* one picture's at most, the longest waited for since the lag was
           last within the limit: pictures handed over before the lag of the
           one before is run off do not add up to seconds, and the steps after
           a long picture, which wait for nothing, still owe it whole */
        const uint64_t most = o->pictureNs > typNs ? o->pictureNs : typNs;

        o->owedNs = o->owedNs > most ? most : o->owedNs;
    }
    if (o->owedNs > lateNs) {
        o->owedNs = lateNs; /* run off as far as the steps caught up */
    }
    if (lateNs <= limitNs) {
        o->pictureNs = 0;
        return false;
    }
    if (lateNs - limitNs <= o->owedNs) {
        o->kept++;
        if (lateNs - limitNs > o->keptMaxNs) {
            o->keptMaxNs = lateNs - limitNs;
        }
        return false;
    }
    o->owedNs = o->pictureNs = 0;
    return true;
}

uint64_t pace_next_present(uint64_t nextPresent, uint64_t startNs, uint64_t gap)
{
    const uint64_t n = nextPresent + gap;

    if (nextPresent == 0 || startNs > n) {
        return startNs + gap;
    }
    return n;
}

uint64_t pace_rt_estimate(uint64_t estNs, uint64_t sampleNs)
{
    if (sampleNs >= estNs) {
        return sampleNs;
    }
    return estNs - (estNs - sampleNs) / 8u;
}

uint64_t pace_rt_busy_left(uint64_t nowNs, uint64_t sinceNs, uint64_t estNs)
{
    if (sinceNs == 0 || nowNs < sinceNs) {
        return sinceNs == 0 ? 0 : estNs;
    }
    const uint64_t done = nowNs - sinceNs;

    return done < estNs ? estNs - done : 0;
}

bool pace_rt_further_late(uint64_t nowNs, uint64_t deadlineNs, uint64_t stepNs, uint64_t busyLeftNs,
                          uint64_t readsNs, uint64_t pictureNs)
{
    const uint64_t post = nowNs + busyLeftNs;

    return post + readsNs > deadlineNs || post + pictureNs > deadlineNs + stepNs;
}

PaceRtHold pace_rt_further_hold(uint64_t nowNs, uint64_t deadlineNs, uint64_t stepNs,
                                uint64_t sinceNs, uint64_t readsNs, uint64_t pictureNs,
                                uint64_t presentNs, uint64_t refreshNs, bool paced)
{
    if (paced) {
        if (sinceNs != 0 && nowNs >= sinceNs && nowNs - sinceNs >= pictureNs) {
            return PACE_RT_OVERRUN;
        }
        if (refreshNs != 0 && presentNs * PACE_RT_BEHIND_DIV >= refreshNs) {
            return PACE_RT_BEHIND;
        }
    }
    return pace_rt_further_late(nowNs, deadlineNs, stepNs,
                                pace_rt_busy_left(nowNs, sinceNs, pictureNs), readsNs, pictureNs)
               ? PACE_RT_LATE
               : PACE_RT_GO;
}

/* A record over 7/4 of its typical (the median of the 8 before it) */
static bool step_outlier(uint64_t ns, uint64_t typNs)
{
    return typNs != 0 && ns * PACE_STEP_OUTLIER_DEN > typNs * PACE_STEP_OUTLIER_NUM;
}

/* The latest two counted misses within PACE_STEP_MISS_WINDOW steps of
   step now (0-2) */
static unsigned step_recent_at(const PaceStepEst *e, unsigned now)
{
    unsigned n = 0;

    for (unsigned i = 0; i < e->recent && i < 2u; i++) {
        n += now - e->cnt[i].at <= PACE_STEP_MISS_WINDOW ? 1u : 0u;
    }
    return n;
}

unsigned pace_step_est_recent(const PaceStepEst *e)
{
    return step_recent_at(e, e->steps);
}

/* Judge the pending miss m (its step's records from PACE_STEP_JUDGE_BEFORE
   steps before to PACE_STEP_JUDGE_AFTER after are in): an outlier miss, or
   counted (a third within the window begins a back-off) */
static void step_judge(PaceStepEst *e, PaceStepMiss m)
{
    uint64_t overNs = 0, overTyp = 0, readsNs = 0, readsTyp = 0;

    m.picNs = m.typNs = 0;
    for (unsigned d = 0; d <= PACE_STEP_JUDGE_BEFORE + PACE_STEP_JUDGE_AFTER; d++) {
        /* the steps m.at - BEFORE .. m.at + AFTER (none before the first) */
        if (m.at + d < PACE_STEP_JUDGE_BEFORE) {
            continue;
        }
        const unsigned at = m.at + d - PACE_STEP_JUDGE_BEFORE;
        const PaceStepPic *p = &e->pic[at % PACE_STEP_PICS];

        if (p->at != at) {
            continue; /* no record came after that step */
        }
        if (p->maxNs > m.picNs) {
            m.picNs = p->maxNs;
            m.typNs = p->maxTypNs;
        }
        if (p->overNs > overNs) {
            overNs = p->overNs;
            overTyp = p->overTypNs;
        }
        if (p->readsOverNs > readsNs) {
            readsNs = p->readsOverNs;
            readsTyp = p->readsOverTypNs;
        }
    }
    e->ev.miss = m;
    if (overNs != 0 || readsNs != 0) {
        /* a picture the GPU took far longer than the ones before it, or one
           whose own reads on the render thread were far longer than theirs:
           not the plan's doing (the GPU's named where both) */
        e->ev.judged = PACE_STEP_OUTLIER;
        e->ev.miss.picNs = overNs != 0 ? overNs : readsNs;
        e->ev.miss.typNs = overNs != 0 ? overTyp : readsTyp;
        e->outliers++;
        e->readOutliers += overNs == 0 ? 1u : 0u;
        e->ev.byReads = overNs == 0;
        {
            /* nor the margin: its widening by this miss taken back, as it
               decayed since (an eighth a step) */
            uint64_t left = m.lateNs;

            for (unsigned i = m.at; i != e->steps; i++) {
                left -= left / 8u;
            }
            e->widenNs = e->widenNs > left ? e->widenNs - left : 0;
            e->widenNs = e->widenNs < 1000u ? 0u : e->widenNs;
        }
        return;
    }
    e->ev.judged = PACE_STEP_COUNTED;
    e->counted++;
    /* the plan's doing: evidence against the pictures fitting */
    e->fitRun = 0;
    /* the two before it within the window of its own step */
    const bool third = step_recent_at(e, m.at) == 2u;

    e->cnt[2] = e->cnt[1];
    e->cnt[1] = e->cnt[0];
    e->cnt[0] = m;
    e->recent = e->recent < 3u ? e->recent + 1u : 3u;
    if (third && e->missRest) {
        /* a back-off ended by its own steps' misses and those misses have
           not stopped for a window since: the whole period would not bring
           these steps in on time either */
        e->restRefused++;
        e->ev.refused = true;
    } else if (third) {
        /* the third counted within the window: the whole period, at most
           PACE_STEP_BACKOFF_STEPS steps (again from the start when backed
           off already; its own misses counted from its first start) */
        e->backoffs++;
        e->ownMisses = e->backoff != 0 ? e->ownMisses : 0u;
        e->backoff = PACE_STEP_BACKOFF_STEPS;
        e->backoffRun = 0;
        e->judgedFrame = 0;
        e->ev.began = true;
    }
}

PaceStepAct pace_step_est_note(PaceStepEst *e, uint64_t ownNs, bool missed, uint64_t lateNs,
                               bool byPictures)
{
    const bool over = missed && byPictures && lateNs >= PACE_STEP_MISS_FLOOR_NS;

    memset(&e->ev, 0, sizeof(e->ev));
    e->steps++;
    if (ownNs != 0) {
        e->estNs = pace_rt_estimate(e->estNs, ownNs);
    }
    /* the widening decays an eighth a step */
    e->widenNs -= e->widenNs / 8u;
    e->widenNs = e->widenNs < 1000u ? 0u : e->widenNs;
    /* the misses whose records are in: the oldest first (one a step, so at
       most one is due; a full queue judges its oldest early) */
    while (e->pending != 0 &&
           (e->steps - e->pend[0].at > PACE_STEP_JUDGE_AFTER || e->pending == PACE_STEP_PENDING)) {
        const PaceStepMiss m = e->pend[0];

        e->pending--;
        memmove(&e->pend[0], &e->pend[1], e->pending * sizeof(e->pend[0]));
        step_judge(e, m);
    }
    if (missed) {
        e->misses++;
        e->missMaxNs = lateNs > e->missMaxNs ? lateNs : e->missMaxNs;
        if (byPictures) {
            e->pictureMisses++;
            e->smallMisses += over ? 0u : 1u;
        } else {
            e->gameMisses++;
        }
    }
    if (over) {
        /* the margin wider by the lateness at once; whether it counts
           toward the back-off once the records around it are in */
        e->widens++;
        e->widenNs += lateNs;
        e->widenNs = e->widenNs > PACE_STEP_WIDEN_MAX_NS ? PACE_STEP_WIDEN_MAX_NS : e->widenNs;
        e->pend[e->pending].at = e->steps;
        e->pend[e->pending].lateNs = lateNs;
        e->pend[e->pending].picNs = e->pend[e->pending].typNs = 0;
        e->pending++;
    }
    /* The back-off holds only while it brings the steps in on time: a
       back-off whose own steps miss by the pictures as often as the steps
       that began it (the third over the floor within PACE_STEP_MISS_WINDOW
       steps of its own) ends, and none begins again until the pictures'
       misses over the floor stop for a window (pace_policy.h
       PaceStepEst.missRest) */
    if (over) {
        e->overAt = e->steps;
    } else if (e->missRest && e->steps - e->overAt > PACE_STEP_MISS_WINDOW) {
        e->missRest = false;
    }
    if (over && e->backoff != 0 && !e->ev.began) {
        e->ownMiss[2] = e->ownMiss[1];
        e->ownMiss[1] = e->ownMiss[0];
        e->ownMiss[0] = e->steps;
        e->ownMisses++;
        if (e->ownMisses >= 3u && e->steps - e->ownMiss[2] <= PACE_STEP_MISS_WINDOW) {
            e->backoffRun++;
            e->missEnds++;
            e->missRest = true;
            e->ev.ended = PACE_STEP_END_MISS;
            e->ev.endSteps = e->backoffRun;
            e->ev.endFrames = e->fitRun;
            e->backoff = 0;
            e->fitRun = 0;
            e->judgedFrame = 0;
            e->recent = 0;
        }
    }
    if (e->backoff != 0 && !e->ev.began) {
        /* a step of the back-off: at its limit it ends */
        e->backoffRun++;
        if (--e->backoff == 0) {
            e->limitEnds++;
            e->ev.ended = PACE_STEP_END_LIMIT;
            e->ev.endSteps = e->backoffRun;
            e->ev.endFrames = e->fitRun;
            e->fitRun = 0;
            e->judgedFrame = 0;
        }
    }
    return over ? PACE_STEP_WIDEN : missed && byPictures ? PACE_STEP_SMALL : PACE_STEP_NONE;
}

unsigned pace_step_fit_frames(uint64_t tickNs)
{
    const uint64_t t = tickNs != 0 ? tickNs : 33366667ull; /* two NTSC steps */
    const uint64_t n = (PACE_STEP_FIT_NS + t - 1u) / t;

    return n != 0 ? (unsigned)n : 1u;
}

void pace_step_est_judge(PaceStepEst *e, bool fits)
{
    if (e->backoff != 0 && e->judgedFrame == 0) {
        /* the frame's first: the picture the back-off holds.  A later ask
           of the same frame comes only because it was held, with the GPU
           drained by the hold, a state the normal plan never reaches: the
           model's sustained 20 ms overload ended 27 back-offs in 30 s by
           such asks, each followed by new misses, 1.3 % fewer pictures than
           v0.11.4 (pace_loop_test testBackoffEvidence) */
        e->judgedFrame = fits ? 1u : 2u;
    }
}

bool pace_step_est_frame(PaceStepEst *e, uint64_t tickNs)
{
    const unsigned v = e->judgedFrame;

    e->judgedFrame = 0;
    if (e->backoff == 0) {
        e->fitRun = 0;
        return false;
    }
    if (v == 1u) {
        e->fitRun++;
    } else if (v == 2u) {
        e->fitRun = 0;
    }
    if (e->fitRun < pace_step_fit_frames(tickNs)) {
        return false;
    }
    /* the pictures between frames would have fitted half a second of
       frames in a row: the normal plan again */
    e->fitEnds++;
    e->ev.ended = PACE_STEP_END_FIT;
    e->ev.endSteps = e->backoffRun;
    e->ev.endFrames = e->fitRun;
    e->backoff = 0;
    e->fitRun = 0;
    return true;
}

uint64_t pace_step_start_late(uint64_t startNs, uint64_t dueNs, uint64_t prevEndNs, uint64_t wakeNs)
{
    const uint64_t ref = dueNs > prevEndNs ? dueNs : prevEndNs;

    return startNs > ref + wakeNs ? startNs - ref - wakeNs : 0;
}

void pace_wake_reset(PaceWake *w)
{
    memset(w, 0, sizeof(*w));
}

void pace_wake_note(PaceWake *w, uint64_t wakeNs)
{
    w->ring[w->at] = wakeNs;
    w->at = (w->at + 1u) % PACE_WAKE_WINDOW;
    w->n += w->n < PACE_WAKE_WINDOW ? 1u : 0u;
    w->noted++;
    /* the window's two latest */
    uint64_t a = 0, b = 0;
    for (unsigned i = 0; i < w->n; i++) {
        const uint64_t v = w->ring[i];
        if (v > a) {
            b = a;
            a = v;
        } else if (v > b) {
            b = v;
        }
    }
    w->rawNs = w->n >= 2u ? b : a;
    if (w->noted < PACE_WAKE_MIN) {
        w->estNs = PACE_WAKE_START_NS;
    } else {
        w->estNs = w->rawNs < PACE_WAKE_FLOOR_NS  ? PACE_WAKE_FLOOR_NS
                   : w->rawNs > PACE_WAKE_CEIL_NS ? PACE_WAKE_CEIL_NS
                                                  : w->rawNs;
    }
}

uint64_t pace_wake_ns(const PaceWake *w)
{
    return w != NULL && w->noted >= PACE_WAKE_MIN ? w->estNs : PACE_WAKE_START_NS;
}

bool pace_idle_wait_slept(uint64_t beganNs, uint64_t deadlineNs)
{
    return beganNs < deadlineNs;
}

int pace_wake_text(const PaceWake *w, char *out, unsigned size)
{
    if (w == NULL || w->noted < PACE_WAKE_MIN) {
        return snprintf(out, size, "the start value: %u of %u sleeps measured",
                        w != NULL ? (unsigned)w->noted : 0u, PACE_WAKE_MIN);
    }
    if (w->rawNs < PACE_WAKE_FLOOR_NS || w->rawNs > PACE_WAKE_CEIL_NS) {
        return snprintf(out, size, "the %s: the sleeps' %.2f ms",
                        w->rawNs < PACE_WAKE_FLOOR_NS ? "floor" : "ceiling",
                        (double)w->rawNs / 1e6);
    }
    return snprintf(out, size, "the second latest of the last %u sleeps' wakes", w->n);
}

bool pace_step_by_pictures(bool missed, uint64_t lateNs, uint64_t presentsLateNs, uint64_t waitedNs)
{
    const uint64_t held = presentsLateNs + waitedNs;

    return missed && held >= PACE_STEP_MISS_FLOOR_NS && lateNs <= held;
}

uint64_t pace_step_est_ns(const PaceStepEst *e, uint64_t periodNs)
{
    if (e->estNs == 0 || e->backoff != 0) {
        return e->estNs > periodNs ? e->estNs : periodNs;
    }
    return e->estNs + e->widenNs;
}

/* the integer square root (floor) */
static uint64_t isqrt_u64(uint64_t v)
{
    uint64_t r = 0, bit = (uint64_t)1 << 62;

    while (bit > v) {
        bit >>= 2;
    }
    while (bit != 0) {
        if (v >= r + bit) {
            v -= r + bit;
            r = (r >> 1) + bit;
        } else {
            r >>= 1;
        }
        bit >>= 2;
    }
    return r;
}

void pace_step_typ_note(PaceStepTyp *t, uint64_t ownNs, uint64_t periodNs, bool load)
{
    if (ownNs == 0) {
        return;
    }
    if (load) {
        t->skipped++;
        return;
    }
    if (ownNs > periodNs) {
        if (!t->over) {
            /* an isolated long step: the game's, left out */
            t->over = true;
            t->skipped++;
            return;
        }
    } else {
        t->over = false;
    }
    /* kept in range for the square (a step past four periods is the
       game's stall either way) */
    const uint64_t x = ownNs > 4u * periodNs ? 4u * periodNs : ownNs;

    if (t->n == 0) {
        t->meanNs = x;
        t->varNs = 0;
    } else {
        const uint64_t d = x > t->meanNs ? x - t->meanNs : t->meanNs - x;

        t->meanNs = x > t->meanNs ? t->meanNs + d / 8u : t->meanNs - d / 8u;
        t->varNs = t->varNs - t->varNs / 8u + d * d * 7u / 64u;
    }
    t->n++;
}

uint64_t pace_typ_share_ns(uint64_t meanNs, uint64_t varNs)
{
    const uint64_t half = isqrt_u64(varNs) / 2u;
    const uint64_t quarter = meanNs / 4u;

    return half < quarter ? half : quarter;
}

uint64_t pace_step_typ_ns(const PaceStepTyp *t)
{
    return t->n != 0 ? t->meanNs + pace_typ_share_ns(t->meanNs, t->varNs) : 0;
}

void pace_rt_typ_note(PaceRtTyp *t, uint64_t sampleNs)
{
    uint64_t x = sampleNs > PACE_RT_TYP_MAX_NS ? PACE_RT_TYP_MAX_NS : sampleNs;

    if (t->n == 0) {
        t->meanNs = x;
        t->varNs = 0;
        t->over = false;
        t->n = 1;
        return;
    }
    if (x > PACE_RT_TYP_CLAMP * t->meanNs) {
        if (!t->over) {
            /* a spike: counted at the clamp, its share only */
            t->over = true;
            x = PACE_RT_TYP_CLAMP * t->meanNs;
        }
    } else {
        t->over = false;
    }
    {
        const uint64_t w = 1ull << PACE_RT_TYP_SHIFT;
        const uint64_t d = x > t->meanNs ? x - t->meanNs : t->meanNs - x;

        t->meanNs = x > t->meanNs ? t->meanNs + (d >> PACE_RT_TYP_SHIFT)
                                  : t->meanNs - (d >> PACE_RT_TYP_SHIFT);
        t->varNs = t->varNs - (t->varNs >> PACE_RT_TYP_SHIFT) + d * d * (w - 1u) / (w * w);
    }
    t->n++;
}

uint64_t pace_rt_typ_ns(const PaceRtTyp *t)
{
    return t->n != 0 ? t->meanNs + pace_typ_share_ns(t->meanNs, t->varNs) : 0;
}

uint64_t pace_rt_typ_dev_ns(const PaceRtTyp *t)
{
    return t->n != 0 ? isqrt_u64(t->varNs) : 0;
}

uint64_t pace_step_typ_dev_ns(const PaceStepTyp *t)
{
    return t->n != 0 ? isqrt_u64(t->varNs) : 0;
}

bool pace_step_closes(unsigned sinceClose, unsigned ahead, unsigned frameSteps)
{
    return frameSteps <= 1u || (sinceClose + ahead) % frameSteps == 0;
}

uint64_t pace_step_plan_ns(const PaceStepEst *e, bool closes, uint64_t periodNs)
{
    if (e->backoff != 0) {
        return pace_step_est_ns(e, periodNs);
    }
    return pace_step_plan_normal_ns(e, closes, periodNs);
}

uint64_t pace_step_plan_normal_ns(const PaceStepEst *e, bool closes, uint64_t periodNs)
{
    const PaceStepTyp *t = &e->typ[closes ? 1 : 0];

    if (t->n == 0) {
        return e->estNs == 0 ? periodNs : e->estNs + e->widenNs;
    }
    return pace_step_typ_ns(t) + e->widenNs;
}

bool pace_step_frame_planned(unsigned sinceClose, unsigned frameSteps, bool betweenWaited)
{
    return frameSteps >= 2u && !betweenWaited && pace_step_closes(sinceClose, 1, frameSteps) &&
           !pace_step_closes(sinceClose, 2, frameSteps);
}

bool pace_step_reads_free(bool beside, bool closeWaited, bool betweenWaited)
{
    return beside && !closeWaited && !betweenWaited;
}

uint64_t pace_step_end_by_ns(uint64_t deadlineNs, uint64_t periodNs, bool frame, uint64_t betweenNs)
{
    if (!frame || betweenNs >= periodNs) {
        return deadlineNs;
    }
    return deadlineNs + (periodNs - betweenNs);
}

uint64_t pace_rt_plan_since(uint64_t beatSinceNs, bool pending, uint64_t postNs)
{
    if (beatSinceNs != 0) {
        return beatSinceNs;
    }
    return pending && postNs != 0 ? postNs : 0;
}

bool pace_rt_behind(uint64_t presentNs, uint64_t refreshNs)
{
    return refreshNs != 0 && presentNs * PACE_RT_BEHIND_DIV >= refreshNs;
}

bool pace_rt_pipe_behind(const PaceRtAsk *q)
{
    /* with the submit thread off the present's wait is the render thread's own
       and the picture before's fence binds; with it on (a job before the next
       picture, or the frame slots apart) that wait is inside the submit thread's
       job and two pictures stay in flight */
    return q->submitNs == 0 && !q->submitOn && !pace_rt_present_planned(q) &&
           pace_rt_behind(q->presentNs, q->refreshNs);
}

uint64_t pace_rt_pipe_reads_end_parts(const PaceRtPipe *p, uint64_t postNs, const PaceRtAsk *q,
                                      bool behind, PaceRtEnd *e)
{
    const uint64_t measured = postNs + q->readsNs;

    memset(e, 0, sizeof(*e));
    e->measuredNs = measured;
    e->endNs = measured;
    e->bound = PACE_RT_BY_READS;
    if (q->cpuNs == 0) {
        return measured;
    }
    /* the interpolation, then the first graphics call: the submit thread
       idle, the fence of the picture two before (one before, behind) */
    uint64_t at = postNs + q->interpNs;
    PaceRtBound by = PACE_RT_BY_INTERP;

    e->interpNs = at;
    e->submitNs = p->submitFreeNs;
    if (p->submitFreeNs > at) {
        at = p->submitFreeNs;
        by = PACE_RT_BY_SUBMIT;
    }
    if (q->gpuNs != 0) {
        const uint64_t fence = behind ? p->gpuDoneNs[1] : p->gpuDoneNs[0];

        e->fenceNs = fence;
        if (fence > at) {
            at = fence;
            by = PACE_RT_BY_FENCE;
        }
    }
    const uint64_t end = at + (q->cpuNs > q->interpNs ? q->cpuNs - q->interpNs : 0);

    if (end > measured) {
        e->endNs = end;
        e->bound = by;
    }
    return e->endNs;
}

uint64_t pace_rt_pipe_reads_end(const PaceRtPipe *p, uint64_t postNs, const PaceRtAsk *q,
                                bool behind)
{
    PaceRtEnd e;

    return pace_rt_pipe_reads_end_parts(p, postNs, q, behind, &e);
}

void pace_rt_pipe_post(PaceRtPipe *p, uint64_t readsEndNs, const PaceRtAsk *q)
{
    p->submitFreeNs = readsEndNs + q->submitNs;
    if (q->gpuNs != 0) {
        const uint64_t start = readsEndNs > p->gpuDoneNs[1] ? readsEndNs : p->gpuDoneNs[1];

        p->gpuDoneNs[0] = p->gpuDoneNs[1];
        p->gpuDoneNs[1] = start + (q->postGpuNs != 0 ? q->postGpuNs : q->gpuNs);
    }
}

uint64_t pace_rt_pipe_hand(PaceRtPipe *p, uint64_t postNs, const PaceRtAsk *q)
{
    const uint64_t longNs = q->gpuLongNs > q->gpuNs ? q->gpuLongNs : q->gpuNs;
    uint64_t cut = 0;

    if (!q->submitOn && q->submitNs == 0 && !q->backendGles && longNs != 0) {
        /* what the pipe can hold as this picture goes in: its job before
           done, and the pictures still on the GPU at their longest */
        const uint64_t older = postNs + (q->slotAhead ? 0u : longNs);
        const uint64_t newer = older + longNs;

        if (p->submitFreeNs > postNs) {
            p->submitFreeNs = postNs;
        }
        if (p->gpuDoneNs[0] > older) {
            p->gpuDoneNs[0] = older;
        }
        if (p->gpuDoneNs[1] > newer) {
            cut = p->gpuDoneNs[1] - newer;
            p->gpuDoneNs[1] = newer;
        }
    }
    pace_rt_pipe_post(p, pace_rt_pipe_reads_end(p, postNs, q, pace_rt_pipe_behind(q)), q);
    return cut;
}

uint64_t pace_rt_post_gpu_ns(bool keep, const PaceRtTyp *keepTyp, uint64_t gpuNs)
{
    const uint64_t k = keep ? pace_rt_typ_ns(keepTyp) : 0;

    return k != 0 && k < gpuNs ? k : 0;
}

bool pace_rt_step_trace(const PaceRtAsk *q, const PaceRtPipe *p, uint64_t busyLeftNs, bool behind,
                        PaceRtTrace *t)
{
    const uint64_t need = q->stepNs + PACE_RT_STEP_MARGIN_NS;
    const uint64_t slack = q->periodNs > need ? q->periodNs - need : 0;
    /* the step after's own slack */
    const uint64_t needB = (q->afterNs != 0 ? q->afterNs : q->stepNs) + PACE_RT_STEP_MARGIN_NS;
    const uint64_t slackB = q->periodNs > needB ? q->periodNs - needB : 0;
    const uint64_t due = q->dueNs, period = q->periodNs;
    const uint64_t post = q->nowNs + busyLeftNs;

    memset(t, 0, sizeof(*t));
    t->busyLeftNs = busyLeftNs;
    t->postNs = post;
    t->slackNs = slack;
    t->slackBNs = slackB;
    t->behind = pace_rt_behind(q->presentNs, q->refreshNs);
    t->fenceBefore = behind;
    const uint64_t readsEnd = pace_rt_pipe_reads_end_parts(p, post, q, behind, &t->reads);
    const uint64_t tail = q->pictureNs > q->readsNs ? q->pictureNs - q->readsNs : 0;
    /* The idle ask (q->slotAhead): the picture in flight before the further one
       (gpuDoneNs[1]) may run past the pipe's plan by the GPU's typical time
       over it, or, with a GPU that a frame's own pictures fill (a frame of
       two periods shorter than the typical picture and a slow picture's
       excess), by its longest lately over it: there a further picture
       leaves the GPU a picture behind for many frames and a slow picture
       among them lands on a step (pace_loop_test testFill) */
    const uint64_t longNs = q->gpuLongNs > q->gpuNs ? q->gpuLongNs : q->gpuNs;
    const uint64_t typNs = q->gpuTypNs > q->gpuNs ? q->gpuTypNs : q->gpuNs;
    const bool gpuFull = 2u * period < typNs + (longNs - q->gpuNs);
    const uint64_t gpuEnd =
        q->gpuNs != 0 ? p->gpuDoneNs[1] + (gpuFull ? longNs : typNs) - q->gpuNs : 0;
    /* its job's end: with the slot ahead the later of its reads' and the
       GPU's end of the picture before it (the wait for the slot the next
       picture takes), not the typical job's, which mixes jobs that waited
       for a full GPU with jobs that did not */
    const uint64_t pictureEnd =
        q->slotAhead ? (readsEnd > gpuEnd ? readsEnd : gpuEnd) : readsEnd + tail;

    t->tailNs = tail;
    /* The frame planned whole (q->afterBetween, pace_step_frame_planned): the
       next step closes a frame and the step between after it waits for no
       picture, so the closing step may end past its own period while the
       step between still ends inside its own: the two steps and the margin
       share the frame's two periods.  Step by step, the closing step had to
       end inside its own period, and the rate fell from two pictures a
       frame to one where the reads passed that by a little (the Steam
       Deck's waterfall, issue 230: 60 to 30 a second at reads of 19 ms) */
    const bool frame = !q->nextBetween && q->afterBetween;
    if (frame) {
        const uint64_t needF = q->stepNs + q->afterNs + PACE_RT_STEP_MARGIN_NS;

        t->frame = true;
        t->slackNs = 2u * period > needF ? 2u * period - needF : 0;
    }
    if (q->readsFree) {
        /* no step waits for the reads: every test below is one starting
           late by that wait */
        t->readsFree = true;
        return false;
    }
    /* the next step starts when the reads end */
    if (readsEnd > due + t->slackNs) {
        t->test = PACE_RT_TEST_NEXT;
        return true;
    }
    if (q->slotAhead && q->gpuNs != 0) {
        /* The idle ask: with the slot ahead a new frame's present waits in its
           drain for the job before it, which ends with the GPU's end of the
           picture before that one.  The further picture's job ends at
           pictureEnd; the GPU ends the further picture itself at gpuF (at the
           GPU's longest lately).  The first closing step from here (due, or
           the one after a step between) posts its new frame's picture after
           the further picture's job: the step between after it starts no
           sooner (when the next step is between frames: the test below for
           a closing next step is the one after it).  The closing step after
           that posts the next new frame's picture after that picture's job,
           which ends no sooner than gpuF: the step between after that one
           starts no sooner.  Each must start within its own slack (the step
           between's plan).  A GPU nearly full with the new frames' pictures
           (30 ms of its 33.4) otherwise carries a further picture's 30 ms
           into the frames after it, and the next slow GPU picture lands on a
           step (pace_loop_test testFill) */
        const uint64_t closeAt = q->nextBetween ? due + period : due;
        const uint64_t slackBetween = q->nextBetween ? slack : slackB;
        const uint64_t gpuF = pictureEnd + longNs;

        t->gpuAsked = true;
        t->jobEndNs = pictureEnd;
        t->gpuEndNs = gpuF;
        t->limitANs = closeAt + period + slackBetween;
        t->limitBNs = closeAt + 3u * period + slackBetween;
        if ((q->nextBetween && pictureEnd > t->limitANs) || gpuF > t->limitBNs) {
            t->test = PACE_RT_TEST_GPU;
            return true;
        }
    }
    if (q->nextBetween) {
        /* the next step closes no frame: no new frame's picture after it,
           and the step after starts past its due time only by the next
           one's end, inside the period by the test above */
        return false;
    }
    /* the step after it, behind the next new frame's picture: posted when
       the next step ends, once the further picture's job is done */
    const uint64_t endA = (readsEnd > due ? readsEnd : due) + q->stepNs;
    const uint64_t endA0 = due + q->stepNs; /* without the further picture */
    PaceRtPipe after = *p;

    pace_rt_pipe_post(&after, readsEnd, q);
    const uint64_t newPost = pictureEnd > endA ? pictureEnd : endA;
    const uint64_t newEnd = pace_rt_pipe_reads_end_parts(&after, newPost, q, behind, &t->newReads);
    const uint64_t newEnd0 = pace_rt_pipe_reads_end_parts(p, endA0, q, behind, &t->newReads0);
    /* the step between after it: behind the new frame's picture's reads,
       or, the frame planned whole, behind that picture's hand-over alone
       (the closing step's end and the further picture's job: the step
       between waits for no picture) */
    const uint64_t laterB = frame ? newPost : newEnd;
    const uint64_t laterB0 = frame ? endA0 : newEnd0;
    const uint64_t startB = laterB > due + period ? laterB : due + period;
    const uint64_t startB0 = laterB0 > due + period ? laterB0 : due + period;

    t->afterAsked = true;
    t->endANs = endA;
    t->endA0Ns = endA0;
    t->newPostNs = newPost;
    t->startBNs = startB;
    t->startB0Ns = startB0;
    if (startB > startB0 && startB > due + period + slackB) {
        t->test = PACE_RT_TEST_AFTER;
        return true;
    }
    return false;
}

bool pace_rt_step_miss(const PaceRtAsk *q, const PaceRtPipe *p, uint64_t busyLeftNs)
{
    PaceRtTrace t;

    return pace_rt_step_trace(q, p, busyLeftNs, pace_rt_pipe_behind(q), &t);
}

PaceRtHold pace_rt_further_trace(const PaceRtAsk *q, const PaceRtPipe *p, PaceRtTrace *t)
{
    memset(t, 0, sizeof(*t));
    if (q->paced) {
        if (q->sinceNs != 0 && q->nowNs >= q->sinceNs && q->nowNs - q->sinceNs >= q->pictureNs) {
            return PACE_RT_OVERRUN;
        }
        /* the presents behind: with the submit thread off the present's
           wait blocks the render thread, and the next post's drain with
           it; with it on that wait is the submit thread's job, which the
           next picture's first graphics call waits for already and the
           step rule's pipe predicts (pace_rt_pipe_behind) */
        if (!q->asMade && q->submitNs == 0 && !q->submitOn && !pace_rt_present_planned(q) &&
            pace_rt_behind(q->presentNs, q->refreshNs)) {
            return PACE_RT_BEHIND;
        }
    }
    return pace_rt_step_trace(q, p, pace_rt_busy_left(q->nowNs, q->sinceNs, q->pictureNs),
                              pace_rt_pipe_behind(q), t)
               ? PACE_RT_MISS
               : PACE_RT_GO;
}

PaceRtHold pace_rt_further_ask(const PaceRtAsk *q, const PaceRtPipe *p)
{
    PaceRtTrace t;

    return pace_rt_further_trace(q, p, &t);
}

bool pace_step_normal_fits(const PaceStepEst *e, const PaceRtAsk *q, const PaceRtPipe *p,
                           bool nextCloses, bool afterCloses)
{
    PaceRtAsk n = *q;
    PaceRtTrace t;

    n.stepNs = pace_step_plan_normal_ns(e, nextCloses, q->periodNs);
    n.afterNs = pace_step_plan_normal_ns(e, afterCloses, q->periodNs);
    return pace_rt_further_trace(&n, p, &t) == PACE_RT_GO;
}

/* the trace's text: a time against the due time, signed ms */
static double rel_ms(uint64_t at, uint64_t due)
{
    return at >= due ? (double)(at - due) / 1e6 : -(double)(due - at) / 1e6;
}

static double ns_ms(uint64_t ns)
{
    return (double)ns / 1e6;
}

/* snprintf onto out at *at, the length kept as snprintf's */
#ifdef __GNUC__
static void trace_put(char *out, unsigned len, int *at, const char *fmt, ...)
    __attribute__((format(printf, 4, 5)));
#endif

static void trace_put(char *out, unsigned len, int *at, const char *fmt, ...)
{
    va_list ap;
    const unsigned used = *at < 0 ? len : (unsigned)*at;
    int n;

    va_start(ap, fmt);
    n = vsnprintf(used < len ? out + used : NULL, used < len ? len - used : 0, fmt, ap);
    va_end(ap);
    if (n > 0 && *at >= 0) {
        *at += n;
    }
}

static const char *bound_words(PaceRtBound b)
{
    switch (b) {
    case PACE_RT_BY_INTERP:
        return "its interpolation (no wait before its first graphics call)";
    case PACE_RT_BY_SUBMIT:
        return "the submit thread, busy with the picture before";
    case PACE_RT_BY_FENCE:
        return "the GPU's slot fence";
    default:
        return "the reads as measured";
    }
}

/* a predicted reads' end and its parts, against due */
static void trace_end(char *out, unsigned len, int *at, const PaceRtEnd *e, uint64_t due,
                      const PaceRtAsk *q)
{
    trace_put(out, len, at, "%+.1f ms, set by %s [the measured reads %+.1f", rel_ms(e->endNs, due),
              bound_words(e->bound), rel_ms(e->measuredNs, due));
    if (e->interpNs != 0) {
        trace_put(out, len, at, ", the interpolation %+.1f", rel_ms(e->interpNs, due));
        if (e->submitNs != 0) {
            trace_put(out, len, at, ", the submit thread free %+.1f", rel_ms(e->submitNs, due));
        } else {
            trace_put(out, len, at, ", the submit thread idle");
        }
        if (e->fenceNs != 0) {
            trace_put(out, len, at, ", the fence %+.1f", rel_ms(e->fenceNs, due));
        } else {
            trace_put(out, len, at, ", no fence predicted");
        }
        trace_put(out, len, at, ", then %.1f ms of its own",
                  ns_ms(q->cpuNs > q->interpNs ? q->cpuNs - q->interpNs : 0));
    } else {
        trace_put(out, len, at, "; its own reads not known");
    }
    trace_put(out, len, at, "]");
}

int pace_rt_trace_text(const PaceRtAsk *q, const PaceRtTrace *t, unsigned n, char *out,
                       unsigned len)
{
    const uint64_t due = q->dueNs;
    int at = 0;

    if (len != 0) {
        out[0] = '\0';
    }
    trace_put(out, len, &at,
              "held (hold %u in this 10 s block): asked %.1f ms %s the next step's "
              "due time, the picture in progress done in %.1f ms, posted at %+.1f; its reads would "
              "end at ",
              n, ns_ms(q->nowNs <= due ? due - q->nowNs : q->nowNs - due),
              q->nowNs <= due ? "before" : "after", ns_ms(t->busyLeftNs), rel_ms(t->postNs, due));
    trace_end(out, len, &at, &t->reads, due, q);
    if (q->gpuNs != 0) {
        trace_put(out, len, &at,
                  "; the fence the picture %s's: the presents wait %.1f ms at "
                  "the longest lately, %s half a refresh%s",
                  t->fenceBefore ? "before" : "two before", ns_ms(q->presentNs),
                  t->behind ? "at or over" : "under",
                  t->behind && !t->fenceBefore ? ", that wait the submit thread's" : "");
    }
    if (t->frame) {
        trace_put(out, len, &at,
                  "; the next step closes a frame, planned at %.1f ms, the step between after it "
                  "at %.1f ms (it waited for no picture) and the %.1f ms margin, the frame planned "
                  "whole: it may start %.1f ms late",
                  ns_ms(q->stepNs), ns_ms(q->afterNs), ns_ms(PACE_RT_STEP_MARGIN_NS),
                  ns_ms(t->slackNs));
    } else {
        trace_put(out, len, &at,
                  "; the next step %s, planned at %.1f ms and the %.1f ms margin: it "
                  "may start %.1f ms late",
                  q->nextBetween ? "is between frames" : "closes a frame or is not known",
                  ns_ms(q->stepNs), ns_ms(PACE_RT_STEP_MARGIN_NS), ns_ms(t->slackNs));
    }
    if (t->test == PACE_RT_TEST_NEXT) {
        trace_put(out, len, &at, "; held: its start past that by %.1f ms",
                  rel_ms(t->reads.endNs, due + t->slackNs));
    } else if (t->test == PACE_RT_TEST_GPU) {
        trace_put(out, len, &at,
                  "; its job would end at %+.1f (a new frame's picture after it waits for "
                  "that), the GPU end it at %+.1f at its longest lately (%.1f ms a picture; the "
                  "new frame's picture after the next waits for that): the steps between frames "
                  "after them may start by %+.1f and %+.1f; held: past them by %.1f ms",
                  rel_ms(t->jobEndNs, due), rel_ms(t->gpuEndNs, due),
                  ns_ms(q->gpuLongNs > q->gpuNs ? q->gpuLongNs : q->gpuNs),
                  rel_ms(t->limitANs, due), rel_ms(t->limitBNs, due),
                  t->gpuEndNs > t->limitBNs ? rel_ms(t->gpuEndNs, t->limitBNs)
                                            : rel_ms(t->jobEndNs, t->limitANs));
    } else if (t->afterAsked) {
        trace_put(out, len, &at,
                  "; the step after: the next step ends at %+.1f (%+.1f without the "
                  "further picture), the next frame's picture posted at %+.1f, its reads end at ",
                  rel_ms(t->endANs, due), rel_ms(t->endA0Ns, due), rel_ms(t->newPostNs, due));
        trace_end(out, len, &at, &t->newReads, due, q);
        trace_put(out, len, &at,
                  " (%+.1f without); the step after starts at %+.1f against %+.1f "
                  "without, planned at %.1f ms: it may start %.1f ms past its due time %+.1f",
                  rel_ms(t->newReads0.endNs, due), rel_ms(t->startBNs, due),
                  rel_ms(t->startB0Ns, due), ns_ms(q->afterNs != 0 ? q->afterNs : q->stepNs),
                  ns_ms(t->slackBNs), rel_ms(due + q->periodNs, due));
        if (t->test == PACE_RT_TEST_AFTER) {
            trace_put(out, len, &at, "; held: its start past that by %.1f ms",
                      rel_ms(t->startBNs, due + q->periodNs + t->slackBNs));
        }
    }
    trace_put(out, len, &at,
              "; the inputs: reads %.1f ms (%.1f its own, %.1f the interpolation), "
              "the whole job %.1f, the submit thread's part %.1f, the GPU %.1f a picture, the "
              "period %.1f",
              ns_ms(q->readsNs), ns_ms(q->cpuNs), ns_ms(q->interpNs), ns_ms(q->pictureNs),
              ns_ms(q->submitNs), ns_ms(q->gpuNs), ns_ms(q->periodNs));
    return at;
}

void pace_rt_trace_sum_add(PaceRtTraceSum *s, const PaceRtAsk *q, const PaceRtTrace *t,
                           PaceRtHold why)
{
    s->asks++;
    s->behind += t->behind ? 1u : 0u;
    s->fenceBefore += t->fenceBefore ? 1u : 0u;
    s->busyLeftNs += t->busyLeftNs;
    s->readsNs += q->readsNs;
    s->cpuNs += q->cpuNs;
    s->interpNs += q->interpNs;
    s->submitNs += q->submitNs;
    s->gpuNs += q->gpuNs;
    s->presentNs += q->presentNs;
    s->stepNs += q->stepNs;
    s->afterNs += q->afterNs != 0 ? q->afterNs : q->stepNs;
    s->frames += t->frame ? 1u : 0u;
    s->readsFree += t->readsFree ? 1u : 0u;
    if (why != PACE_RT_MISS) {
        return;
    }
    s->held++;
    s->framesHeld += t->frame ? 1u : 0u;
    if (t->test == PACE_RT_TEST_NEXT) {
        s->byNext++;
        s->bound[t->reads.bound]++;
        s->overNextNs += t->reads.endNs - (q->dueNs + t->slackNs);
    } else if (t->test == PACE_RT_TEST_AFTER) {
        s->byAfter++;
        s->bound[t->newReads.bound]++;
        s->overAfterNs += t->startBNs - (q->dueNs + q->periodNs + t->slackBNs);
    } else if (t->test == PACE_RT_TEST_GPU) {
        s->byGpu++;
        s->overGpuNs +=
            t->gpuEndNs > t->limitBNs ? t->gpuEndNs - t->limitBNs : t->jobEndNs - t->limitANs;
    }
}

void pace_rt_trace_sum_fill(PaceRtTraceSum *s, uint64_t waitNs, bool late)
{
    s->fillWaits++;
    s->fillLate += late ? 1u : 0u;
    s->fillWaitNs += waitNs;
}

void pace_rt_trace_sum_fix(PaceRtTraceSum *s, uint64_t fixNs)
{
    if (fixNs != 0) {
        s->fixes++;
        s->fixNs += fixNs;
    }
}

/* The hand-overs' cuts (pace_rt_pipe_hand), last in the block's line */
static void sum_hand_text(const PaceRtTraceSum *s, char *out, unsigned len, int *at)
{
    if (s->hands != 0) {
        trace_put(out, len, at,
                  "; the newer GPU end cut to the pictures the GPU can have at %u hand-overs "
                  "(%.1f ms on average, at most %.1f)",
                  s->hands, ns_ms(s->handNs) / s->hands, ns_ms(s->handMaxNs));
    }
}

int pace_rt_trace_sum_text(const PaceRtTraceSum *s, double seconds, char *out, unsigned len)
{
    const double n = s->asks != 0 ? (double)s->asks : 1.0;
    int at = 0;

    if (len != 0) {
        out[0] = '\0';
    }
    trace_put(out, len, &at, "in %.0f s %u further presents asked of the rule", seconds, s->asks);
    if (s->asks == 0) {
        if (s->fillWaits != 0) {
            trace_put(out, len, &at,
                      "; %u waits for the render thread before an ask (%.1f ms on average), "
                      "%u not idle by the step's deadline",
                      s->fillWaits, ns_ms(s->fillWaitNs) / s->fillWaits, s->fillLate);
        }
        sum_hand_text(s, out, len, &at);
        return at;
    }
    trace_put(
        out, len, &at,
        ", %u held by a step's period (%u the next step's start past its "
        "slack, by %.1f ms on average; %u the step after's, by %.1f ms), %u passed by the rule; "
        "the held ones' reads ended by the measured reads %u, the interpolation %u, the "
        "submit thread %u, the GPU's slot fence %u; the presents waited half a refresh or "
        "more in %u asks (the fence of the picture before predicted in %u%s); the asks' "
        "means: the picture in progress done in %.1f ms, reads %.1f ms (%.1f its own, %.1f "
        "the interpolation), the submit thread's part %.1f ms, the GPU %.1f ms a picture, "
        "the present's wait %.1f ms at the longest lately, the next step planned at %.1f "
        "ms, the step after at %.1f ms",
        s->held, s->byNext, s->byNext != 0 ? ns_ms(s->overNextNs) / s->byNext : 0.0, s->byAfter,
        s->byAfter != 0 ? ns_ms(s->overAfterNs) / s->byAfter : 0.0, s->asks - s->held,
        s->bound[PACE_RT_BY_READS], s->bound[PACE_RT_BY_INTERP], s->bound[PACE_RT_BY_SUBMIT],
        s->bound[PACE_RT_BY_FENCE], s->behind, s->fenceBefore,
        s->behind > s->fenceBefore ? ": the rest the submit thread's wait" : "",
        ns_ms(s->busyLeftNs) / n, ns_ms(s->readsNs) / n, ns_ms(s->cpuNs) / n,
        ns_ms(s->interpNs) / n, ns_ms(s->submitNs) / n, ns_ms(s->gpuNs) / n,
        ns_ms(s->presentNs) / n, ns_ms(s->stepNs) / n, ns_ms(s->afterNs) / n);
    if (s->frames != 0) {
        /* The frame planned whole (pace_step_frame_planned) */
        trace_put(out, len, &at,
                  "; %u asked with the frame planned whole (the step between after the next "
                  "step waited for no picture: the closing step and it share the frame's two "
                  "periods), %u of them held",
                  s->frames, s->framesHeld);
    }
    if (s->readsFree != 0) {
        trace_put(out, len, &at,
                  "; %u asked with no step waiting for a picture's reads (none of them held)",
                  s->readsFree);
    }
    if (s->byGpu != 0) {
        /* The idle ask's test (pace_rt_step_trace PACE_RT_TEST_GPU) */
        trace_put(out, len, &at,
                  "; %u more held by the GPU's ends behind the next new frames' pictures, by "
                  "%.1f ms on average",
                  s->byGpu, ns_ms(s->overGpuNs) / s->byGpu);
    }
    if (s->fillWaits != 0 || s->fixes != 0) {
        /* The idle ask (pace_rt_fill, pace_rt_pipe_idle) */
        trace_put(out, len, &at,
                  "; asked with the render thread idle: %u waits for it before an ask (%.1f "
                  "ms on average; %u not idle by the step's deadline, none asked), the pipe's "
                  "ends corrected by what had ended in %u asks (%.1f ms on average)",
                  s->fillWaits, s->fillWaits != 0 ? ns_ms(s->fillWaitNs) / s->fillWaits : 0.0,
                  s->fillLate, s->fixes, s->fixes != 0 ? ns_ms(s->fixNs) / s->fixes : 0.0);
    }
    if (s->caps != 0) {
        /* no submit thread (pace_rt_pipe_idle, pace_rt_pipe_cap_ns) */
        trace_put(out, len, &at,
                  "; the newer GPU end pulled back to the job's end and the GPU's longest "
                  "picture lately in %u asks (%.1f ms on average)",
                  s->caps, ns_ms(s->capNs) / s->caps);
    }
    sum_hand_text(s, out, len, &at);
    return at;
}

bool pace_rt_as_made(bool vsync, bool uncapped, bool fifoLock, bool renderThread)
{
    return !vsync && uncapped && !fifoLock && renderThread;
}

uint64_t pace_rt_gpu_long(uint64_t estNs, uint64_t sampleNs)
{
    if (sampleNs >= estNs) {
        return sampleNs;
    }
    return estNs - (estNs - sampleNs) / PACE_RT_GPU_LONG_DECAY;
}

PaceFill pace_rt_fill(uint64_t nowNs, uint64_t sinceNs, uint64_t deadlineNs)
{
    if (nowNs >= deadlineNs) {
        return PACE_FILL_NONE;
    }
    return sinceNs != 0 ? PACE_FILL_WAIT : PACE_FILL_ASK;
}

/* |a - b| */
static uint64_t abs_diff(uint64_t a, uint64_t b)
{
    return a > b ? a - b : b - a;
}

uint64_t pace_rt_pipe_idle(PaceRtPipe *p, const PaceRtAsk *q, uint64_t jobEndNs, bool byFence)
{
    const uint64_t end = jobEndNs != 0 && jobEndNs <= q->nowNs ? jobEndNs : q->nowNs;
    const PaceRtPipe was = *p;

    if (q->submitNs == 0 && p->submitFreeNs > end) {
        /* the reads of the picture before ended with its job (no submit
           thread's job before the next picture) */
        p->submitFreeNs = end;
    }
    if (q->slotAhead) {
        if (byFence) {
            /* its job ended when the GPU ended the picture whose slot the
               next picture takes: that end is known, and the picture after
               it (the one before the next, gpuDoneNs[1]) ends a picture's
               time later at the earliest */
            p->gpuDoneNs[0] = end;
            if (q->gpuNs != 0 && p->gpuDoneNs[1] < end + q->gpuNs) {
                p->gpuDoneNs[1] = end + q->gpuNs;
            }
        } else if (p->gpuDoneNs[0] > end) {
            /* its slot was free when its reads ended: that GPU end is past */
            p->gpuDoneNs[0] = end;
        }
        /* no submit thread: the newer picture went to the GPU inside the
           job, the older one done by its end; the newer ends no later than
           the GPU's longest picture lately after it (pace_policy.h) */
        p->gpuDoneNs[1] -= pace_rt_pipe_cap_ns(p, q, jobEndNs);
    }
    return abs_diff(was.submitFreeNs, p->submitFreeNs) +
           abs_diff(was.gpuDoneNs[0], p->gpuDoneNs[0]) +
           abs_diff(was.gpuDoneNs[1], p->gpuDoneNs[1]);
}

/* the median of n costs (n <= PACE_AUTO_SAMPLES; 0 with none) */
static uint64_t median_of(const uint64_t *cost, unsigned n)
{
    uint64_t v[PACE_AUTO_SAMPLES];
    unsigned i, j;
    if (n == 0) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        v[i] = cost[i];
    }
    for (i = 1; i < n; i++) {
        const uint64_t x = v[i];
        for (j = i; j > 0 && v[j - 1] > x; j--) {
            v[j] = v[j - 1];
        }
        v[j] = x;
    }
    /* an even count: the mean of the middle two */
    return n % 2 ? v[n / 2] : v[n / 2 - 1] / 2 + v[n / 2] / 2;
}

static uint64_t median(const PaceHist *h)
{
    return median_of(h->cost, h->count);
}

bool pace_slow_present(PaceHist *h, uint64_t costNs, uint64_t refreshNs, uint64_t periodNs,
                       bool injector)
{
    const uint64_t thr = pace_slow_threshold(refreshNs, periodNs, injector);
    uint64_t med;

    h->cost[h->next] = costNs;
    h->next = (h->next + 1) % PACE_HIST_LEN;
    if (h->count < PACE_HIST_LEN) {
        h->count++;
    }
    med = median(h);
    if (h->slow) {
        if (med < thr / 10 * 8) {
            h->slow = false;
            h->over = 0;
        }
    } else if (med > thr) {
        if (++h->over >= PACE_ENTER_COUNT) {
            h->slow = true;
        }
    } else {
        h->over = 0;
    }
    return h->slow;
}

uint64_t pace_hist_add(PaceHist *h, uint64_t costNs)
{
    h->cost[h->next] = costNs;
    h->next = (h->next + 1) % PACE_HIST_LEN;
    if (h->count < PACE_HIST_LEN) {
        h->count++;
    }
    return median(h);
}

uint64_t pace_hist_mean(const PaceHist *h)
{
    uint64_t sum = 0;

    for (unsigned i = 0; i < h->count; i++) {
        sum += h->cost[i];
    }
    return h->count != 0 ? sum / h->count : 0;
}

uint64_t pace_rt_fill_gpu_ns(const PaceHist *h)
{
    const uint64_t med = median(h), mean = pace_hist_mean(h);

    return mean > med ? mean : med;
}

uint64_t pace_step_est_gpu(PaceStepEst *e, PaceHist *h, uint64_t gpuNs)
{
    /* the typical: the median of the full history before this record */
    const uint64_t typ = h->count >= PACE_HIST_LEN ? median(h) : 0;
    PaceStepPic *p = &e->pic[e->steps % PACE_STEP_PICS];

    if (p->at != e->steps) {
        memset(p, 0, sizeof(*p));
        p->at = e->steps;
    }
    if (gpuNs > p->maxNs) {
        p->maxNs = gpuNs;
        p->maxTypNs = typ;
    }
    if (step_outlier(gpuNs, typ) && gpuNs > p->overNs) {
        p->overNs = gpuNs;
        p->overTypNs = typ;
    }
    /* The idle ask's GPU times (PaceRtAsk.gpuTypNs, gpuLongNs) */
    pace_rt_typ_note(&e->gpuTyp, gpuNs);
    e->gpuLongNs = pace_rt_gpu_long(e->gpuLongNs, gpuNs);
    return pace_hist_add(h, gpuNs);
}

bool pace_step_reads_outlier(uint64_t ownNs, uint64_t typNs)
{
    return step_outlier(ownNs, typNs);
}

void pace_step_est_reads(PaceStepEst *e, uint64_t ownNs, uint64_t typNs)
{
    PaceStepPic *p = &e->pic[e->steps % PACE_STEP_PICS];

    if (p->at != e->steps) {
        memset(p, 0, sizeof(*p));
        p->at = e->steps;
    }
    if (step_outlier(ownNs, typNs) && ownNs > p->readsOverNs) {
        p->readsOverNs = ownNs;
        p->readsOverTypNs = typNs;
    }
}

void pace_gpu_gap_add(PaceGpuGap *g, uint64_t spanNs, int64_t gapNs, unsigned skipped)
{
    g->n++;
    g->across += skipped != 0;
    g->spanNs += spanNs;
    if (gapNs > PACE_GPU_IDLE_NS) {
        g->idle++;
        g->idleNs += (uint64_t)gapNs;
        g->idleMaxNs = (uint64_t)gapNs > g->idleMaxNs ? (uint64_t)gapNs : g->idleMaxNs;
    } else if (gapNs < 0) {
        const uint64_t o = (uint64_t)(-gapNs);

        g->overlap++;
        g->overlapNs += o < spanNs ? o : spanNs;
    }
}

void pace_gpu_gap_keep(PaceGpuGap *g, int64_t gapNs, bool keep)
{
    g->keepAfter++;
    g->keepRun += keep ? 1u : 0u;
    if (gapNs > PACE_GPU_IDLE_NS) {
        g->keepIdle++;
        g->keepIdleNs += (uint64_t)gapNs;
        g->keepRunIdle += keep ? 1u : 0u;
        g->keepRunIdleNs += keep ? (uint64_t)gapNs : 0u;
    }
}

void pace_gpu_gap_stall(PaceGpuGap *g, int64_t gapNs)
{
    if (g->stalls < PACE_GPU_GAP_STALLS) {
        g->stallNs[g->stalls] = gapNs;
    }
    g->stalls++;
}

int pace_gpu_gap_text(const PaceGpuGap *g, char *out, unsigned len)
{
    char across[64] = "", keep[192] = "", stalls[224] = "";

    if (len != 0) {
        out[0] = '\0';
    }
    if (g->n == 0) {
        return 0;
    }
    const double n = (double)g->n;

    if (g->across != 0) {
        snprintf(across, sizeof across, "; %u of them timed across untimed replays", g->across);
    }
    if (g->keepAfter != 0) {
        snprintf(keep, sizeof keep,
                 "; %u after a keep frame (%u of them keep frames too), the GPU idle before %u "
                 "of them (%.2f s in all, %.2f s before the %u keep frames')",
                 g->keepAfter, g->keepRun, g->keepIdle, ns_ms(g->keepIdleNs) / 1e3,
                 ns_ms(g->keepRunIdleNs) / 1e3, g->keepRunIdle);
    }
    if (g->stalls != 0) {
        const unsigned kept = g->stalls < PACE_GPU_GAP_STALLS ? g->stalls : PACE_GPU_GAP_STALLS;
        size_t at;

        if (g->stalls > PACE_GPU_GAP_STALLS) {
            snprintf(
                stalls, sizeof stalls,
                "; after the first %u of the %u presents blocked over 50 ms: the GPU was idle ",
                kept, g->stalls);
        } else {
            snprintf(stalls, sizeof stalls,
                     "; after the %u present%s blocked over 50 ms: the GPU was idle ", g->stalls,
                     g->stalls == 1 ? "" : "s");
        }
        at = strlen(stalls);
        for (unsigned i = 0; i < kept && at < sizeof stalls; i++) {
            const int w = snprintf(stalls + at, sizeof stalls - at, "%s%.1f", i ? ", " : "",
                                   (double)g->stallNs[i] / 1e6);
            if (w < 0) {
                break;
            }
            at += (size_t)w;
        }
        if (at < sizeof stalls) {
            snprintf(stalls + at, sizeof stalls - at, " ms before the next replay");
        }
    }
    return snprintf(
        out, len,
        "%u timed replays after the one before: the GPU idle before %u of them (%.1f "
        "ms on average, the longest %.1f ms), %u begun before the one before ended "
        "(by %.1f ms on average: their spans count that end too); the GPU's time a "
        "replay past the one before's end %.2f ms, its span %.2f ms%s%s%s",
        g->n, g->idle, g->idle != 0 ? ns_ms(g->idleNs) / g->idle : 0.0, ns_ms(g->idleMaxNs),
        g->overlap, g->overlap != 0 ? ns_ms(g->overlapNs) / g->overlap : 0.0,
        ns_ms(g->spanNs - g->overlapNs) / n, ns_ms(g->spanNs) / n, across, keep, stalls);
}

/* the present allowance (pace_policy.h PaceBudget) */
void pace_budget_reset(PaceBudget *b, unsigned max)
{
    *b = (PaceBudget){0};
    b->allow = b->max = b->lowest = max;
    b->probeWait = PACE_PROBE_WAIT;
    b->sinceLong = b->sinceOptional = b->sinceLost = UINT_MAX;
}

void pace_budget_reset_unbound(PaceBudget *b, unsigned max)
{
    *b = (PaceBudget){0};
    b->max = max;
    b->allow = b->lowest = PACE_ALLOW_NONE;
    b->unbind = true;
    b->probeWait = PACE_PROBE_WAIT;
    b->sinceLong = b->sinceOptional = b->sinceLost = UINT_MAX;
}

bool pace_budget_allows(const PaceBudget *b, bool newFrame)
{
    return newFrame || b->presents < b->allow;
}

void pace_budget_reset_paced(PaceBudget *b, unsigned max)
{
    pace_budget_reset_unbound(b, max);
    b->paced = true;
    b->pacedTenths = PACE_PACED_UNKNOWN;
}

bool pace_budget_paced_mode(bool vsync, bool mailbox)
{
    /* a present never waits for the display: vsync off (immediate) or
       mailbox; FIFO's blocking present keeps the whole-number allowance */
    return !vsync || mailbox;
}

bool pace_budget_allows_paced(const PaceBudget *b, bool newFrame, uint64_t gpuNs, uint64_t periodNs)
{
    if (newFrame) {
        return true;
    }
    if (b->presents >= b->allow) {
        return false;
    }
    /* one more picture leaves the GPU's backlog within a period */
    return !b->paced || gpuNs == 0 ||
           b->balanceNs - ((int64_t)b->presents + 1) * (int64_t)gpuNs >= -(int64_t)periodNs;
}

unsigned pace_budget_paced_tenths(uint64_t gpuNs, uint64_t periodNs)
{
    uint64_t t;

    if (gpuNs == 0) {
        return PACE_PACED_UNKNOWN;
    }
    t = (periodNs * 20 / gpuNs + 1) / 2;
    return t >= PACE_PACED_HIGH ? PACE_PACED_HIGH : (unsigned)t;
}

void pace_budget_present(PaceBudget *b, bool newFrame)
{
    b->presents++;
    if (!newFrame) {
        b->optional++;
    }
}

/* whether the presents this drop's late steps made at most leave the GPU
   the time by its figure (the timer path; past max is unbound, max + 1
   presents' worth at most; no GPU time known: no) */
static bool budget_gpu_has_time(const PaceBudget *b, uint64_t gpuNs, uint64_t stepNs,
                                uint64_t periodNs)
{
    const unsigned k = b->dropMost == 0 || b->dropMost > b->max ? b->max + 1 : b->dropMost;

    return b->unbind && gpuNs > 0 && k * gpuNs + stepNs < periodNs;
}

/* a step on time after the hold: whether the probe is due (pace_policy.h
   PaceBudget), the steps on time the probe's wait less the hold; on the
   timer path every PACE_ALLOW_CLIMB_STEP of them when the GPU has the time
   by a figure no failed probe has shown wrong, and with the hold itself
   after a probe a burst ended after a clean run (PACE_PROBE_SOON) */
static bool budget_probe_due(const PaceBudget *b, bool gpuHasTime)
{
    if (b->probeWait <= PACE_PROBE_SOON) {
        return true;
    }
    if (b->onTime >= PACE_ALLOW_CLIMB_STEP && b->onTime + PACE_ALLOW_HOLD >= b->probeWait) {
        return true;
    }
    return gpuHasTime && !b->figureWrong && b->onTime % PACE_ALLOW_CLIMB_STEP == 0;
}

/* the probe: straight back to where the allowance started whatever the
   GPU's time.  Under the lock it is watched for PACE_ALLOW_CLIMB_STEP
   steps and starts armed (one late step in them fails it); on the timer
   path for PACE_PROBE_WAIT_MAX steps, so that presents a little too slow,
   whose lateness takes seconds to reach half a period, fail it too, and not
   armed: two late steps fail it, as any drop's, one alone being a hitch;
   but after a failed one a late step among its first PACE_PROBE_FIRST does,
   where presents that block show at once and a hitch hardly falls */
static void budget_probe(PaceBudget *b, bool gpuHasTime)
{
    b->probeFrom = b->allow;
    b->allow = b->unbind ? PACE_ALLOW_NONE : b->max;
    b->climbs++;
    b->climbPaced = false;
    b->dropMost = 0;
    b->arm = !b->unbind                       ? PACE_ALLOW_CLIMB_STEP
             : b->probeWait > PACE_PROBE_WAIT ? PACE_PROBE_FIRST
                                              : 0;
    b->probeLeft = b->unbind ? PACE_PROBE_WAIT_MAX : PACE_ALLOW_CLIMB_STEP;
    b->probeSteps = 0;
    b->probeLateBits = 0;
    b->probeLate = 0;
    b->probeFigure = gpuHasTime;
    b->onTime = 0;
}

/* paced with the GPU's time known (pace_policy.h): the climb is straight
   home, the budget its gate */
static void budget_paced_home(PaceBudget *b)
{
    b->allow = PACE_ALLOW_NONE;
    b->climbPaced = true;
    b->climbs++;
    b->dropMost = 0;
    b->onTime = 0;
}

bool pace_budget_step(PaceBudget *b, uint64_t lateNs, uint64_t periodNs, uint64_t refreshNs,
                      uint64_t displayWaitNs, uint64_t gpuNs, uint64_t stepNs, uint64_t discWaitNs)
{
    const unsigned before = b->allow;
    /* what the waits for the picture before left of this step's lateness
       (pace_policy.h: they have a limit on the lock's grid, and can leave
       no more than it: a wait's part inside the step is no lateness), and
       the rest, the lateness that is judged */
    const uint64_t waits = b->pictureLateNs + b->pictureWaitNs;
    const uint64_t left =
        b->pictureLimitNs != 0 && waits > b->pictureLimitNs ? b->pictureLimitNs : waits;
    const uint64_t byPicture = left < lateNs ? left : lateNs;
    const uint64_t judgedNs = lateNs - byPicture;
    /* the display's own wait, less than a refresh late: not the renderer
       (the lock's skip guard's exception).  Paced (vsync off or mailbox,
       Vulkan: the fence waits are counted apart), also a step late by no
       more than that wait and a refresh: a mailbox present blocked on a
       phone's compositor, excused while it lasts; not
       under FIFO or the lock, where OpenGL's fence waits count as the
       display's and the wait cannot tell a slow card apart */
    const bool excused = displayWaitNs * 4 >= refreshNs &&
                         (lateNs < refreshNs || (b->paced && lateNs <= displayWaitNs + refreshNs));
    /* the game thread waited for the disc in the step, and the step ended
       no later than that wait and half a refresh: the disc's, not the
       renderer's (pace_policy.h, the disc's excuse) */
    const bool excusedDisc = discWaitNs > 0 && judgedNs <= discWaitNs + refreshNs / 2;
    /* late at all, and late with an optional present (only that arms) */
    const bool lateBare = periodNs > 0 && judgedNs >= periodNs / 2 && !excused;
    const bool late = lateBare && !excusedDisc;
    /* the timer path with vsync off and the GPU's time known: the
       in-betweens paced by it (pace_policy.h) */
    const bool pacedGpu = b->paced && gpuNs > 0;
    /* the timer path's whole-number allowance */
    const bool whole = b->unbind && !pacedGpu;
    /* where the step would have ended had its presents taken no time, from
       the lateness it began with; the step's own time, less its waits for a
       picture's reads (readsNs, the caller's) */
    const uint64_t begun = b->prevLateNs + stepNs;
    const uint64_t bare = begun > periodNs ? begun - periodNs : 0;
    const uint64_t own = stepNs > b->readsNs ? stepNs - b->readsNs : 0;
    /* there a late step of new frames only is the in-betweens' when its own
       present made it half a period later (it waited for the GPU, behind
       the in-between of a moment before) and holding them lower would help;
       else it is the game's own long step, or lateness an earlier step left,
       one hitch either way */
    const bool behindOne = whole && late && b->optional == 0 && b->presents > 0 &&
                           lateNs >= bare + periodNs / 2 && b->sinceOptional <= PACE_ALLOW_HOLD &&
                           (b->allow == PACE_ALLOW_NONE || b->optPresents - 1 < b->allow);
    /* there a step half a period late past what its presents are measured to
       have held the game thread, with no wait of theirs in that: not held
       against the in-betweens while it is rare (PACE_OWN_LATE_MOST).
       Lateness the presents built up over steps counts: it passes half a
       period by less than their holds.  So does lateness the pace drops from
       the game's time (resyncNs): the game's speed is lost with it.  Paced
       by the GPU too, for the steps with an in-between */
    const bool ownPast = b->unbind && late && b->heldTimed && lateNs >= b->heldNs + periodNs / 2 &&
                         lateNs < b->resyncNs;
    const bool ownLate = ownPast && (b->optional > 0 || behindOne);
    /* paced, once a drop was decided by their share: the presents' at once */
    const bool strict = pacedGpu && b->ownStrict;
    /* paced, a late step of new frames only past its presents' holds, and
       not by what a step held against the presents left: it confirms no
       armed drop */
    const bool ownFresh = pacedGpu && ownPast && b->optional == 0 && !strict &&
                          (b->prevLateNs < periodNs / 2 || b->prevOwn);
    if (b->optional > 0 || behindOne) {
        b->ownLateBits = b->ownLateBits << 1 | (ownLate ? 1u : 0u);
    }
    const unsigned ownCount = (unsigned)__builtin_popcount(b->ownLateBits);
    const bool rare = ownLate && !strict && ownCount < PACE_OWN_LATE_MOST;
    const bool behind = behindOne && !rare;
    /* the presents a late step is held against: its own, or the in-between
       step's it waited behind (only such a step arms) */
    const unsigned against = b->optional > 0 ? b->presents : behind ? b->optPresents : 0;
    const bool lateOptional = late && !rare && (b->optional > 0 || behind);
    /* under the lock and paced a late step of new frames only confirms an
       armed drop when one below the arming step's presents lowers the
       allowance */
    const unsigned armBelow = b->armPresents > 0 ? b->armPresents - 1 : 0;
    const bool lowers =
        b->optional > 0 || behind ||
        (!whole && !ownFresh && (b->allow == PACE_ALLOW_NONE || armBelow < b->allow));

    b->prevOwn = rare || ownFresh;
    b->pictureLateNs = byPicture;
    if (periodNs > 0 && lateNs >= periodNs / 2 && !excused && !lateBare && !b->idle) {
        b->pictureLate++;
        b->pictureLateMaxNs = byPicture > b->pictureLateMaxNs ? byPicture : b->pictureLateMaxNs;
    }

    if (b->idle && !pacedGpu) {
        /* no in-between was allowed: nothing to arm, drop or probe; the
           allowance, its hold and a probe's watch stay as they are */
        b->lateMaxNs = lateNs > b->lateMaxNs ? lateNs : b->lateMaxNs;
        b->prevLateNs = lateNs;
        b->readsNs = b->heldNs = b->callNs = b->pictureWaitNs = 0;
        b->heldTimed = false;
        b->presents = b->optional = 0;
        b->ruleHeld = b->backedOff = false;
        return false;
    }
    if (pacedGpu) {
        b->probeLeft = 0; /* no probe here: one left running from a path before is over */
    }
    if (lateNs > b->lateMaxNs) {
        b->lateMaxNs = lateNs;
    }
    if (lateBare && excusedDisc) {
        b->discExcused++;
    }
    if (rare || (ownFresh && b->arm > 0)) {
        b->ownLate++;
        b->ownLateCalls += b->callNs >= periodNs / 2 ? 1u : 0u;
        if (lateNs > b->ownLateMaxNs) {
            b->ownLateMaxNs = lateNs;
            b->ownLateCallNs = b->callNs;
        }
    }
    if (b->sinceDrop < UINT_MAX) {
        b->sinceDrop++;
    }
    if (b->probeLeft > 0) {
        b->probeSteps++;
        /* every step, those a long one left late with no in-between too */
        const bool halfLate = periodNs > 0 && lateNs >= periodNs / 2;

        b->probeLateBits = b->probeLateBits << 1 | (halfLate ? 1u : 0u);
        b->probeLate += halfLate ? 1u : 0u;
    }
    if ((b->optional > 0 || behindOne) && b->resyncNs != 0 && lateNs >= b->resyncNs) {
        b->sinceLost = 0;
    } else if (b->sinceLost < UINT_MAX) {
        b->sinceLost++;
    }
    /* the game's own step a period or longer: late whatever the presents did */
    b->sinceLong = own >= periodNs ? 0 : b->sinceLong < UINT_MAX ? b->sinceLong + 1 : UINT_MAX;
    if (late && !rare && b->arm > 0 && lowers) {
        /* what decided it, for the log (pace_budget_drop_text) */
        b->dropWhy = !b->heldTimed || !b->unbind                 ? PACE_DROP_LATE
                     : strict && ownLate                         ? PACE_DROP_LATE
                     : b->resyncNs != 0 && lateNs >= b->resyncNs ? PACE_DROP_LOST
                     : ownLate                                   ? PACE_DROP_SHARE
                     : b->probeLeft > 0 && b->probeWait > PACE_PROBE_WAIT &&
                             b->probeSteps <= PACE_PROBE_FIRST
                         ? PACE_DROP_FIRST
                         : PACE_DROP_HELD;
        b->dropOwn = ownCount;
        b->ownStrict = pacedGpu && (b->ownStrict || b->dropWhy == PACE_DROP_SHARE);
        b->ownSeen = 0;
        b->dropPictureNs = b->pictureWaitNs;
        b->dropGpuNs = gpuNs;
        b->dropCallNs = b->callNs;
        b->dropRun = b->probeSteps > PACE_OWN_LATE_OF ? b->probeSteps - PACE_OWN_LATE_OF : 0;
        b->dropRunLate = b->probeLate - (unsigned)__builtin_popcount(b->probeLateBits);
        /* the second late step while armed: the lateness lasts.  One below
           this step's presents, or with new frames only in it the arming
           step's; held */
        unsigned allow = against > 0 ? against - 1 : armBelow;

        if (allow > b->max) {
            allow = b->max;
        }
        if (b->allow == PACE_ALLOW_NONE || allow < b->allow) {
            b->allow = allow;
        }
        b->dropAgo = PACE_ALLOW_HOLD - b->arm + 1;
        b->dropPrevLateNs = b->armLateNs;
        b->dropPrevPresents = b->armPresents;
        if (b->armPresents > b->dropMost) {
            b->dropMost = b->armPresents;
        }
        if (b->presents > b->dropMost) {
            b->dropMost = b->presents;
        }
        b->arm = PACE_ALLOW_HOLD;
        if (b->probeLeft > 0) {
            /* a failed probe: the next one waits twice as long; not on the
               timer path when it reads as a load: a long step of the game's
               own among or near its late steps, and in-betweens on time
               between the two (presents too slow make the next one late as
               well), PACE_PROBE_EXCUSES times at most until one holds */
            b->probeFailed = b->probeSteps;
            b->probeLeft = 0;
            b->probesFailed++;
            /* or when a burst ended it after a clean run: what made its last
               steps late is not shown to be the in-betweens' cost, so it is
               made again soon */
            const bool burst = whole && b->dropWhy == PACE_DROP_SHARE &&
                               b->dropRun >= PACE_PROBE_CLEAN_MIN &&
                               b->dropRunLate * PACE_PROBE_CLEAN <= b->dropRun;
            const bool lost = b->sinceLost < PACE_PROBE_LOST_FOR;

            b->probeFitted = burst && !lost;
            b->dropLostNs = burst && lost ? b->sinceLost * periodNs : 0;
            b->probeByGame = !b->probeFitted && b->unbind &&
                             b->sinceLong < b->dropAgo + PACE_ALLOW_HOLD &&
                             b->armFine >= PACE_PROBE_FINE && b->excused < PACE_PROBE_EXCUSES;
            if (b->probeFitted) {
                b->probeWait = PACE_PROBE_SOON;
            } else if (b->probeByGame) {
                b->excused++;
            } else {
                b->figureWrong = b->figureWrong || b->probeFigure;
                b->probeWait =
                    b->probeWait * 2 > PACE_PROBE_WAIT_MAX ? PACE_PROBE_WAIT_MAX : b->probeWait * 2;
            }
            /* back at the level held before it (or under): nothing armed,
               one hitch there does not take a further present */
            b->arm = b->allow <= b->probeFrom ? 0 : PACE_ALLOW_HOLD;
        } else {
            b->probeFailed = 0;
            b->probeFitted = false;
        }
        b->dropWaitNs = (pacedGpu ? PACE_ALLOW_HOLD : b->probeWait) * periodNs;
        b->hold = PACE_ALLOW_HOLD;
        b->armFine = 0;
        b->onTime = 0;
        b->sinceDrop = 0;
        b->drops++;
        b->dropLateNs = lateNs;
        b->dropPresents = b->presents;
        b->dropHeldNs = b->heldNs;
        b->dropHeldTimed = b->heldTimed;
        b->ownLateBits = 0; /* the probe after it is judged on its own steps */
        if (b->allow < b->lowest) {
            b->lowest = b->allow;
        }
        if (against > 0) {
            /* the next drop's step before is this one */
            b->armLateNs = lateNs;
            b->armPresents = against;
        }
    } else if (lateOptional) {
        /* the first late step: armed, nothing dropped (one hitch does not
           bind); not a step on time, but the count to the probe goes on after
           it: a hitch every few seconds must not keep the presents held */
        b->arm = PACE_ALLOW_HOLD;
        b->armLateNs = lateNs;
        b->armPresents = against;
        b->armFine = 0;
        b->arms++;
    } else if (whole && late) {
        /* late, and not by the in-betweens: neither a step on time nor one
           against them; the hold, the count to the probe and a probe's watch
           wait for the steps on time */
        if (b->arm > 0) {
            b->arm--;
        }
    } else {
        if (b->optional > 0 && b->armFine < UINT_MAX) {
            b->armFine++;
        }
        if (b->arm > 0) {
            b->arm--;
        }
        if (b->probeLeft > 0 && --b->probeLeft == 0) {
            /* the probe held */
            b->probeWait = PACE_PROBE_WAIT;
            b->figureWrong = false;
            b->excused = 0;
            b->sinceLost = UINT_MAX;
            b->probesHeld++;
        }
        if (b->hold > 0) {
            b->hold--;
            if (b->hold == 0 && pacedGpu && b->allow != PACE_ALLOW_NONE) {
                /* paced with the GPU's time known: the budget is the gate,
                   straight home at the hold's last step */
                budget_paced_home(b);
            }
        } else if (pacedGpu && b->allow != PACE_ALLOW_NONE) {
            /* the hold ended while the GPU's time was not known */
            budget_paced_home(b);
        } else if (b->allow != PACE_ALLOW_NONE && (b->allow < b->max || b->unbind)) {
            const bool hasTime = budget_gpu_has_time(b, gpuNs, own, periodNs);

            b->onTime++;
            if (budget_probe_due(b, hasTime)) {
                budget_probe(b, hasTime);
            }
        }
    }
    if (pacedGpu) {
        /* the balance: less the step's presents' GPU time (the new frame's
           included), a period more for the next step, owed at most a period
           (the latency bound) and in hand at most a period or a picture's GPU
           time, the larger: with a GPU slower than a period a picture, a
           period in hand never covered an in-between after the new frame's
           own present, and from 2P - G < G - P on (29 ms against 16.7) none
           came at all, 30 a second where the GPU makes 34 (issue 230's
           model); a late step owes nothing, one past its due time by less
           halves what is left, but not one past it by no more than the
           pacer's wake (pace_wake_ns, the device's measured): the window reads the clock
           after its sleep to the due time, so a step whose presents held
           nothing still ends a little past it.  Halved on every wake, the
           steady balance was (3P - 2G) / 3 at most against the G - P an
           in-between needs: none from G = 6P / 5 (20 ms) on, the game's 30
           a second where a phone's pictures of 26.4 ms allowed 37.8.  The
           wake on that phone: its block's latest step less the 10 s lines
           written in the step before, 0.03 to 0.25 ms in 69 blocks */
        const int64_t p = (int64_t)periodNs;
        const int64_t hi = (int64_t)gpuNs > p ? (int64_t)gpuNs : p;
        int64_t bal = b->balanceNs - (int64_t)b->presents * (int64_t)gpuNs + p;
        const unsigned tenths = pace_budget_paced_tenths(gpuNs, periodNs);

        const uint64_t wake = pace_wake_ns(b->wake);

        b->chargedNs += (uint64_t)b->presents * gpuNs;
        b->chargedPresents += b->presents;
        /* the presents' records settle them (pace_budget_settle) */
        b->unsettled += b->presents;
        b->unsettled = b->unsettled > PACE_SETTLE_MAX ? PACE_SETTLE_MAX : b->unsettled;
        b->chargeNs = gpuNs;
        b->floorNs = -p;
        b->ceilAtNs = hi;
        if (bal > hi) {
            /* time in hand past the ceiling: lost to the GPU (the ledger) */
            b->ceilNs += (uint64_t)(bal - hi);
            b->ceilRuleNs += b->ruleHeld ? (uint64_t)(bal - hi) : 0u;
            b->ceilBackNs += b->ruleHeld && b->backedOff ? (uint64_t)(bal - hi) : 0u;
            b->ceilSteps++;
        }
        bal = bal > hi ? hi : bal < -p ? -p : bal;
        if (late) {
            bal = 0;
        } else if (lateNs > wake && !excused && !excusedDisc) {
            if (bal > 0) {
                bal /= 2;
                b->halved++;
            }
        } else if (lateNs > 0 && lateNs <= wake) {
            b->wakeOnly++;
            b->wakeMaxNs = lateNs > b->wakeMaxNs ? lateNs : b->wakeMaxNs;
        }
        b->balanceNs = bal;
        if (tenths != b->pacedTenths) {
            b->pacedTenths = tenths;
            b->pacedChanges++;
        }
    } else {
        b->balanceNs = 0;
    }
    if (b->optional > 0) {
        b->sinceOptional = 0;
        b->optPresents = b->presents;
        if (b->ownStrict && ++b->ownSeen >= PACE_OWN_LATE_OF && ownCount < PACE_OWN_LATE_MOST) {
            b->ownStrict = false; /* in-betweens on time again: a late step alone is a hitch */
        }
    } else if (b->sinceOptional < UINT_MAX) {
        b->sinceOptional++;
    }
    b->prevLateNs = lateNs;
    b->readsNs = b->heldNs = b->callNs = b->pictureWaitNs = 0;
    b->heldTimed = false;
    b->presents = 0;
    b->optional = 0;
    b->ruleHeld = b->backedOff = false;
    return b->allow != before;
}

void pace_budget_settle(PaceBudget *b, bool timed, uint64_t ownNs)
{
    if (timed) {
        b->ownNs += ownNs;
        b->ownCount++;
    }
    if (b->unsettled == 0) {
        return; /* nothing charged: its present's step has not ended */
    }
    b->unsettled--;
    if (!timed || !b->paced || b->chargeNs == 0) {
        return;
    }
    /* the present owes its own time: the charge less it back */
    int64_t bal = b->balanceNs + (int64_t)b->chargeNs - (int64_t)ownNs;

    if (bal > b->ceilAtNs) {
        b->ceilNs += (uint64_t)(bal - b->ceilAtNs);
        bal = b->ceilAtNs;
    }
    b->balanceNs = bal < b->floorNs ? b->floorNs : bal;
}

void pace_budget_block(PaceBudget *b)
{
    b->chargedNs = b->ownNs = b->ceilNs = b->ceilRuleNs = b->ceilBackNs = 0;
    b->chargedPresents = b->ownCount = b->ceilSteps = 0;
    b->lowest = b->allow;
    b->lateMaxNs = 0;
    b->halved = 0;
    b->wakeOnly = 0;
    b->wakeMaxNs = 0;
    b->probesHeld = b->probesFailed = 0;
    b->ownLate = 0;
    b->ownLateMaxNs = b->ownLateCallNs = 0;
    b->ownLateCalls = 0;
    b->pictureLate = 0;
    b->pictureLateMaxNs = 0;
}

static double ms_of(uint64_t ns)
{
    return (double)ns / 1e6;
}

const char *pace_drop_name(PaceDrop why)
{
    static const char *const names[PACE_DROPS] = {"late steps", "waits of the presents",
                                                  "a quarter of the steps late", "game time lost",
                                                  "the first steps of a new try"};

    return (unsigned)why < PACE_DROPS ? names[why] : "";
}

int pace_budget_drop_text(const PaceBudget *b, char *out, unsigned size)
{
    char why[128], fit[144] = "";

    switch (b->dropWhy) {
    case PACE_DROP_HELD:
        snprintf(why, sizeof(why),
                 "2 late steps within %u that the presents' waits or slow build-up account for",
                 PACE_ALLOW_HOLD);
        break;
    case PACE_DROP_SHARE:
        snprintf(why, sizeof(why),
                 "%u of the last %u steps with a further picture late past the presents' "
                 "waits",
                 b->dropOwn, PACE_OWN_LATE_OF);
        break;
    case PACE_DROP_LOST:
        snprintf(why, sizeof(why), "a step %.0f ms late or more, game time lost",
                 ms_of(b->resyncNs));
        break;
    case PACE_DROP_FIRST:
        snprintf(why, sizeof(why), "a late step in the first %u of a new try", PACE_PROBE_FIRST);
        break;
    default:
        snprintf(why, sizeof(why), "2 late steps within %u%s", PACE_ALLOW_HOLD,
                 b->ownStrict ? ", soon after a quarter of them were" : "");
        break;
    }
    if (b->probeFailed != 0) {
        const int n = snprintf(
            fit, sizeof(fit), "; of the try's first %u steps %u late%s", b->dropRun, b->dropRunLate,
            b->probeFitted || b->dropLostNs != 0 ? ": a burst after a clean run" : "");

        if (b->dropLostNs != 0 && n > 0 && (unsigned)n < sizeof(fit)) {
            snprintf(fit + n, sizeof(fit) - (unsigned)n, ", but game time lost %.1f s before",
                     ms_of(b->dropLostNs) / 1e3);
        }
    }
    return snprintf(out, size,
                    "by %s (%.1f ms late, waits %.1f ms of the presents' calls %.1f ms, pictures "
                    "of %.1f ms%s); tried again after %.1f s on time",
                    why, ms_of(b->dropLateNs), ms_of(b->dropHeldNs), ms_of(b->dropCallNs),
                    ms_of(b->dropGpuNs), fit, ms_of(b->dropWaitNs) / 1e3);
}

static int event_text(const PaceBudget *b, int kind, const PaceBudgetWaits *w, char *out,
                      unsigned size)
{
    char home[24], to[24];
    const bool pacedGpu = b->paced && w->gpuNs > 0;
    const char *gpu = w->gpuIsSpan ? "GPU span" : "GPU busy";

    if (b->unbind) {
        snprintf(home, sizeof(home), "not held");
    } else {
        snprintf(home, sizeof(home), "%u a step", b->max);
    }
    if (kind == PACE_BUDGET_TEXT_PACED) {
        if (b->pacedTenths >= PACE_PACED_HIGH) {
            snprintf(to, sizeof(to), "not held");
        } else {
            snprintf(to, sizeof(to), "%u.%u a step", b->pacedTenths / 10, b->pacedTenths % 10);
        }
        return snprintf(out, size,
                        "presents paced by the GPU: %s (%s %.1f ms a picture, period %.1f ms)", to,
                        gpu, ms_of(w->gpuNs), ms_of(w->periodNs));
    }
    if (kind == PACE_BUDGET_TEXT_DROP) {
        char waits[400], after[96], disc[40] = "", own[72] = "", picture[80] = "";

        if (w->discNs > 0) {
            snprintf(disc, sizeof(disc), ", disc wait %.1f ms", ms_of(w->discNs));
        }
        if (b->dropHeldTimed) {
            snprintf(own, sizeof(own), "; the step's presents held the game thread %.1f ms",
                     ms_of(b->dropHeldNs));
        }
        if (b->dropPictureNs > w->displayNs + 100000u) {
            /* more than the last present's own: the step had others */
            snprintf(picture, sizeof(picture), ", the step's presents %.1f ms for it",
                     ms_of(b->dropPictureNs));
        }
        snprintf(waits, sizeof(waits),
                 "(the last present %.1f ms, waited %.1f ms for the GPU and %.1f ms for the "
                 "display%s%s%s; %s %.1f ms a replay%s%s)",
                 ms_of(w->costNs), ms_of(w->fenceNs), ms_of(w->displayNs),
                 b->dropPictureNs != 0 ? " or the picture before" : "", picture,
                 w->fenceHoldsDisplay ? ", the fence waits included: OpenGL" : "", gpu,
                 ms_of(w->gpuNs), disc, own);
        if (pacedGpu) {
            snprintf(after, sizeof(after), "back to paced by the GPU after %u steps on time",
                     PACE_ALLOW_HOLD);
        } else if (b->probeFailed > 0) {
            return snprintf(out, size,
                            "presents held to %u a step: the step ended %.1f ms late after %u "
                            "presents, the probe failed after %u steps %s; next probe after %u "
                            "steps%s",
                            b->allow, ms_of(b->dropLateNs), b->dropPresents, b->probeFailed, waits,
                            b->probeWait,
                            b->probeFitted   ? " (a burst after a clean run: not doubled)"
                            : b->probeByGame ? " (read as a load: not doubled)"
                            : b->unbind && !b->figureWrong ? ", sooner if the GPU has the time"
                                                           : "");
        } else {
            snprintf(after, sizeof(after), "back to %s after %u steps on time: a probe", home,
                     b->probeWait);
        }
        return snprintf(out, size,
                        "presents held to %u a step: the step ended %.1f ms late after %u "
                        "presents, %u steps after one %.1f ms late after %u %s; %s",
                        b->allow, ms_of(b->dropLateNs), b->dropPresents, b->dropAgo,
                        ms_of(b->dropPrevLateNs), b->dropPrevPresents, waits, after);
    }
    if (b->climbPaced) {
        return snprintf(out, size,
                        "presents back to paced by the GPU (where they started) after %u steps (%s "
                        "%.1f ms a picture, step %.1f ms, period %.1f ms)",
                        b->sinceDrop, gpu, ms_of(w->gpuNs), ms_of(w->stepNs), ms_of(w->periodNs));
    }
    /* the probe: the GPU's time reported, not judged */
    return snprintf(out, size,
                    "presents back to %s (where they started) after %u steps: a probe (%s %.1f ms "
                    "a replay, step %.1f ms, period %.1f ms)",
                    home, b->sinceDrop, gpu, ms_of(w->gpuNs), ms_of(w->stepNs), ms_of(w->periodNs));
}

int pace_budget_event_text(const PaceBudget *b, int kind, const PaceBudgetWaits *w, char *out,
                           unsigned size)
{
    char why[400];
    const int n = event_text(b, kind, w, out, size);

    if (kind != PACE_BUDGET_TEXT_DROP || (b->dropWhy == PACE_DROP_LATE && !b->ownStrict) || n < 0 ||
        (unsigned)n >= size) {
        return n;
    }
    pace_budget_drop_text(b, why, sizeof(why));
    return n + snprintf(out + n, size - (unsigned)n, "; dropped %s", why);
}

int pace_budget_block_text(const PaceBudget *b, unsigned refusedAt, unsigned dropsAt,
                           unsigned climbsAt, uint64_t gpuNs, bool gpuIsSpan, const char *noGpu,
                           char *out, unsigned size)
{
    char held[144], lowest[24], gpu[72], wake[960], from[96];
    int at = 0;

    /* the timer path before its first drop, or back where it started:
       unbound, nothing held */
    if (b->asMade != 0) {
        /* vsync off, uncapped: the GPU's own back-pressure is the limit,
           the allowance's pace only measured */
        if (b->paced && gpuNs != 0 && b->pacedTenths < PACE_PACED_HIGH) {
            snprintf(held, sizeof(held),
                     "vsync off, uncapped: pictures as made (%u in flight at most, the GPU's "
                     "time would pace them to %u.%u a step)",
                     b->asMade, b->pacedTenths / 10, b->pacedTenths % 10);
        } else {
            snprintf(held, sizeof(held),
                     "vsync off, uncapped: pictures as made (%u in flight at most)", b->asMade);
        }
    } else if (b->allow == PACE_ALLOW_NONE && b->paced && gpuNs != 0 &&
               b->pacedTenths < PACE_PACED_HIGH) {
        snprintf(held, sizeof(held), "presents paced to %u.%u a step", b->pacedTenths / 10,
                 b->pacedTenths % 10);
    } else if (b->allow == PACE_ALLOW_NONE) {
        snprintf(held, sizeof(held), "presents not held");
    } else {
        snprintf(held, sizeof(held), "presents held to %u a step", b->allow);
    }
    if (b->lowest == PACE_ALLOW_NONE) {
        snprintf(lowest, sizeof(lowest), "not held");
    } else {
        snprintf(lowest, sizeof(lowest), "%u", b->lowest);
    }
    if (gpuNs != 0) {
        /* gpuNs is the median of the last PACE_HIST_LEN timed replays
           (pace_hist_add): not the block's mean the replays line gives
           (issue 179's v0.11.13 log: 7.9 ms here, 26.71 ms a replay there) */
        snprintf(gpu, sizeof(gpu), "%s %.1f ms (the median of the last %u timed replays)",
                 gpuIsSpan ? "GPU span" : "GPU busy", ms_of(gpuNs), (unsigned)PACE_HIST_LEN);
    } else {
        snprintf(gpu, sizeof(gpu), "%s", noGpu);
    }
    if (b->paced && b->asMade == 0) {
        /* paced by the GPU: the balance's halvings and the steps past
           their due time by the wake alone (pace_budget_step), the block's */
        (void)pace_wake_text(b->wake, from, sizeof(from));
        at = snprintf(
            wake, sizeof(wake),
            "; the balance halved by %u steps late, %u steps past their due time by the "
            "wake alone (at most %.2f ms), the wake allowance %.2f ms (%s); charged %.2f s "
            "for %u presents, their own %.2f s (%u timed), %.2f s lost at its ceiling in "
            "%u steps (%.2f s where the step rule held, %.2f s of it backed off)",
            b->halved, b->wakeOnly, ms_of(b->wakeMaxNs), ms_of(pace_wake_ns(b->wake)), from,
            ms_of(b->chargedNs) / 1e3, b->chargedPresents, ms_of(b->ownNs) / 1e3, b->ownCount,
            ms_of(b->ceilNs) / 1e3, b->ceilSteps, ms_of(b->ceilRuleNs) / 1e3,
            ms_of(b->ceilBackNs) / 1e3);
    } else {
        wake[0] = '\0';
    }
    if (b->ownLate != 0 && at >= 0 && (unsigned)at < sizeof(wake)) {
        /* the timer path: late steps with no wait of their presents to show
           for it (pace_budget_step) */
        snprintf(wake + at, sizeof(wake) - (unsigned)at,
                 "; %u steps half a period late past their presents' own waits (at most %.1f ms, "
                 "its presents' calls %.1f ms; %u with calls of half a period or more) not counted",
                 b->ownLate, ms_of(b->ownLateMaxNs), ms_of(b->ownLateCallNs), b->ownLateCalls);
    } else if (b->pictureLate != 0 && at == 0) {
        /* the lock: late, and not without the waits for the picture before */
        snprintf(wake, sizeof(wake),
                 "; %u late steps not counted: without the wait for the picture before under half "
                 "a period late (that wait at most %.1f ms of it, its limit %.1f ms)",
                 b->pictureLate, ms_of(b->pictureLateMaxNs), ms_of(b->pictureLimitNs));
    }
    return snprintf(out, size,
                    "; %s (lowest %s, %u refused, %u drops, %u climbs, probes held %u, failed "
                    "%u%s); %s",
                    held, lowest, b->refused - refusedAt, b->drops - dropsAt, b->climbs - climbsAt,
                    b->probesHeld, b->probesFailed, wake, gpu);
}

int pace_lock_timing_text(const PaceLock *L, const char *output, unsigned seenAt, double nudgeAt,
                          unsigned lateAt, unsigned earlyAt, char *out, unsigned size)
{
    int n;

    if (L->clockKind == PACE_CLOCK_KIND_SHOWN && L->clock == PACE_CLOCK_ON) {
        n = snprintf(out, size,
                     "display timing on: %u presents timed, phase nudge %+.3f ms, %u late, %u "
                     "early",
                     L->seen - seenAt, (L->nudgeSum - nudgeAt) / 1e6, L->late - lateAt,
                     L->early - earlyAt);
    } else if (L->clockKind == PACE_CLOCK_KIND_SHOWN) {
        n = snprintf(out, size, "display timing %s",
                     L->clock == PACE_CLOCK_LEFT_ERROR ? "stopped"
                                                       : "left (its refresh was off the report)");
    } else if (L->clockKind == PACE_CLOCK_KIND_VBLANK && L->clock == PACE_CLOCK_ON) {
        if (L->measuredNs > 0.0) {
            /* the slot against the report (+: longer), and the step's
               offset after the last vblank (+: after it) */
            n = snprintf(out, size,
                         "display clock vblank (output %s, measured %.4f ms, slot %+.0f ppm, "
                         "phase %+.2f ms)",
                         output, L->measuredNs / 1e6, pace_ppm(L->slotNs, (double)L->refreshNs),
                         L->vbPhaseNs / 1e6);
        } else {
            n = snprintf(out, size, "display clock vblank (output %s, measuring)", output);
        }
    } else if (L->clockKind == PACE_CLOCK_KIND_VBLANK) {
        n = snprintf(out, size, "display clock %s",
                     L->clock == PACE_CLOCK_LEFT_ERROR ? "stopped"
                                                       : "left (its interval was off the report)");
    } else {
        n = snprintf(out, size, "display clock off");
    }
    return n;
}

uint64_t pace_display_wait(uint64_t dispNs, uint64_t fenceNs, uint64_t costNs,
                           bool fenceHoldsDisplay)
{
    const uint64_t w = fenceHoldsDisplay ? dispNs + fenceNs : dispNs;

    return w < costNs ? w : costNs;
}

uint64_t pace_present_held_ns(bool handed, uint64_t costNs, uint64_t waitNs, uint64_t readsNs,
                              uint64_t guardNs)
{
    const uint64_t w = waitNs + readsNs + guardNs;

    return handed && w < costNs ? w : costNs;
}

/* resolution "auto": the cost samples */
void pace_samples_reset(PaceSamples *s, uint64_t nowNs)
{
    s->count = s->next = 0;
    s->firstNs = s->lastNs = nowNs;
}

void pace_samples_add(PaceSamples *s, uint64_t nowNs, uint64_t costNs)
{
    if (s->firstNs == 0) {
        s->firstNs = nowNs;
    }
    s->lastNs = nowNs;
    s->cost[s->next] = costNs;
    s->next = (s->next + 1) % PACE_AUTO_SAMPLES;
    if (s->count < PACE_AUTO_SAMPLES) {
        s->count++;
    }
}

uint64_t pace_samples_median(const PaceSamples *s)
{
    return median_of(s->cost, s->count);
}

int pace_auto_resolution_step(const PaceSamples *s, int currentScale, float windowScale)
{
    if (s->count < PACE_AUTO_MIN_SAMPLES || s->lastNs - s->firstNs < PACE_AUTO_WINDOW_NS ||
        s->budgetNs == 0) {
        return currentScale;
    }
    if (s->lastStepNs != 0 && s->lastNs - s->lastStepNs < PACE_AUTO_WINDOW_NS) {
        return currentScale;
    }
    /* over 70 % of the budget */
    if (pace_samples_median(s) * 10 <= s->budgetNs * 7) {
        return currentScale;
    }
    if (currentScale <= 0) {
        /* the window's size: the largest of 3x, 2x, 1x below it (a window
           at 1x or less has nothing below it: the scene is never smaller
           than the game's own) */
        for (int n = 3; n >= 1; n--) {
            if ((float)n < windowScale - 0.05f) {
                return n;
            }
        }
        return currentScale;
    }
    if (currentScale > 3) {
        return 3;
    }
    return currentScale > 1 ? currentScale - 1 : 1;
}

float pace_auto_window_scale(float windowScale, float upscaleRatio)
{
    return upscaleRatio >= 1.0f ? windowScale / upscaleRatio : windowScale;
}

/* ------------------------------------------------------------ the vsync lock */

unsigned pace_lock_presents(int cap, uint64_t periodNs)
{
    if (cap <= 0 || periodNs == 0) {
        return 0;
    }
    /* cap / simulated rate = cap * period / 1e9 */
    const uint64_t x = (uint64_t)cap * periodNs;
    const uint64_t n = (x + 500000000ull) / 1000000000ull;

    if (n == 0) {
        return 0;
    }
    /* within 1 % of n rates: |x - n e9| <= x / 100 */
    const uint64_t d = x > n * 1000000000ull ? x - n * 1000000000ull : n * 1000000000ull - x;
    return d * 100 <= x ? (unsigned)n : 0;
}

bool pace_grid_period_ok(unsigned n, uint64_t refreshNs, uint64_t periodNs)
{
    if (n == 0 || refreshNs == 0 || periodNs == 0) {
        return false;
    }
    const uint64_t p = (uint64_t)n * refreshNs;
    const uint64_t d = p > periodNs ? p - periodNs : periodNs - p;

    return d * 100 < periodNs;
}

float pace_lock_alpha(unsigned k, unsigned n, unsigned perFrame)
{
    if (n == 0 || perFrame == 0) {
        return 0.0f;
    }
    const unsigned d = n * perFrame;

    return k >= d ? 1.0f : (float)k / (float)d;
}

void pace_lock_reset(PaceLock *L, unsigned n, uint64_t refreshNs, uint64_t periodNs, uint64_t nowNs,
                     bool mailbox, int clockKind)
{
    *L = (PaceLock){0};
    L->n = n;
    L->refreshNs = refreshNs;
    L->periodNs = periodNs;
    L->mailbox = mailbox;
    L->clockKind = clockKind;
    L->clock = clockKind != PACE_CLOCK_KIND_NONE ? PACE_CLOCK_ON : PACE_CLOCK_NONE;
    L->due = nowNs;
    L->slotNs = (double)refreshNs;
    L->perFrame = 2; /* a game frame every two vsyncs until two closes are seen */
    L->rateClean = true;
    pace_budget_reset(&L->budget, n);
}

/* fmod without libm: the remainder of x / s with the sign of x */
static double rem_of(double x, double s)
{
    return x - s * (double)(int64_t)(x / s);
}

/* e wrapped to (-s/2, s/2] */
static double wrap_half(double e, double s)
{
    e = rem_of(e, s);
    if (e > s / 2) {
        e -= s;
    } else if (e <= -s / 2) {
        e += s;
    }
    return e;
}

static void pend_pop(PaceLock *L)
{
    for (unsigned i = 1; i < L->pendCount; i++) {
        L->pendId[i - 1] = L->pendId[i];
        L->pendSlot[i - 1] = L->pendSlot[i];
        L->pendLate[i - 1] = L->pendLate[i];
        L->pendNudge[i - 1] = L->pendNudge[i];
    }
    if (L->pendCount > 0) {
        L->pendCount--;
    }
}

static void pend_push(PaceLock *L, uint64_t id, double slot, bool late)
{
    if (L->pendCount == PACE_GRID_PENDING) {
        pend_pop(L); /* the oldest: never seen, not waited for again */
    }
    L->pendId[L->pendCount] = id;
    L->pendSlot[L->pendCount] = slot;
    L->pendLate[L->pendCount] = late;
    L->pendNudge[L->pendCount] = L->nudgeSum;
    L->pendCount++;
}

/* the display clock is left: the slot back to the report */
static void clock_leave(PaceLock *L, int why)
{
    L->clock = why;
    L->pendCount = 0;
    L->waitCount = 0;
    L->nudgeLeft = 0.0;
    L->slotNs = (double)L->refreshNs;
}

static double median_lat(const PaceLock *L)
{
    double v[PACE_GRID_RING];
    unsigned i, j;
    const unsigned n = L->latCount;

    for (i = 0; i < n; i++) {
        v[i] = L->lat[i];
    }
    for (i = 1; i < n; i++) {
        const double x = v[i];
        for (j = i; j > 0 && v[j - 1] > x; j--) {
            v[j] = v[j - 1];
        }
        v[j] = x;
    }
    return n ? v[n / 2] : 0.0;
}

/* the display clock saw the oldest pending present on the screen at the
   refresh at t */
static void clock_seen(PaceLock *L, uint64_t t)
{
    const double s = L->slotNs;
    /* the refresh's offset after the slot the present was made in (the
       grid then: the moves made since are in nudgeSum's difference) */
    double ph = rem_of((double)t - L->pendSlot[0] - (L->nudgeSum - L->pendNudge[0]), s);

    if (ph < 0.0) {
        ph += s;
    }
    L->seen++;
    if (!L->targetSet) {
        /* the phase found, once the moves still owed are made */
        L->target = rem_of(ph - L->nudgeLeft, s);
        if (L->target < 0.0) {
            L->target += s;
        }
        L->targetSet = true;
    }
    /* the error left once the moves the steps still owe are made */
    const double e = wrap_half(ph - L->nudgeLeft - L->target, s);

    L->nudgeLeft += PACE_GRID_KP * e;
    L->slotNs += PACE_GRID_KI * e;
    const double away = L->slotNs - (double)L->refreshNs;

    if ((away < 0.0 ? -away : away) * 100.0 > (double)L->refreshNs) {
        clock_leave(L, PACE_CLOCK_LEFT_PERIOD);
        return;
    }
    const double lat = (double)t - L->pendSlot[0];

    for (unsigned i = 0; i < L->traceCount; i++) {
        if (L->traceId[i] == L->pendId[0] && lat > 0.0) {
            L->traceShowUs[i] = lat / 1000.0 > 4e9 ? 0xffffffffu : (uint32_t)(lat / 1000.0);
        }
    }
    if (L->pendLate[0]) {
        return; /* after a slow step: late for that, not for the phase */
    }
    /* a picture a refresh later or earlier than the run: the presents
       finish near a refresh; the wanted offset moves away from it, the
       way the first such picture says (later: the grid earlier) until
       PACE_GRID_CLEAN pictures in a row are shown with the run.  With the
       ends straddling a refresh the run's median takes either side, and a
       way chosen each time went back and forth */
    if (L->latCount >= PACE_GRID_RING_MIN) {
        const double med = median_lat(L);
        const int off = lat > med + s / 2 ? 1 : (lat < med - s / 2 ? -1 : 0);

        if (off != 0) {
            if (off > 0) {
                L->late++;
            } else {
                L->early++;
            }
            if (L->away == 0) {
                L->away = off;
                L->awayMoved = 0.0;
            }
            L->clean = 0;
            /* half a refresh at most: past it the pictures are late for
               something else than the phase (a slow GPU), and the grid
               stays */
            if (L->awayMoved < s / 2) {
                L->awayMoved += s / 64.0;
                L->target = rem_of(L->target + (double)L->away * s / 64.0, s);
                if (L->target < 0.0) {
                    L->target += s;
                }
            }
        } else if (L->away != 0 && ++L->clean >= PACE_GRID_CLEAN) {
            L->away = 0;
        }
    }
    L->lat[L->latNext] = lat;
    L->latNext = (L->latNext + 1) % PACE_GRID_RING;
    if (L->latCount < PACE_GRID_RING) {
        L->latCount++;
    }
}

/* a present's id known: waited for on the screen, from its slot (nudge:
   nudgeSum as it was made, trace: its entry in the log's trace) */
static void id_known(PaceLock *L, uint64_t id, double slot, double nudge, bool late, unsigned trace)
{
    if (id <= L->lastId) {
        return;
    }
    L->lastId = id;
    if (trace < L->traceCount) {
        L->traceId[trace] = id;
    }
    pend_push(L, id, slot, late);
    L->pendNudge[L->pendCount - 1u] = nudge;
}

static void wait_pop(PaceLock *L)
{
    L->waitCount--;
    for (unsigned i = 0; i < L->waitCount; i++) {
        L->waitNo[i] = L->waitNo[i + 1u];
        L->waitSlot[i] = L->waitSlot[i + 1u];
        L->waitNudge[i] = L->waitNudge[i + 1u];
        L->waitTrace[i] = L->waitTrace[i + 1u];
        L->waitLate[i] = L->waitLate[i + 1u];
    }
}

/* the ids of the presents made on another thread since the last call, each
   to its present by the number; one of a present dropped here (a reset, a
   resync) is nobody's */
static void ids_take(PaceLock *L, const PaceLockIo *io)
{
    uint32_t no = 0;
    uint64_t id = 0, tookNs = 0;

    while (io->idTake != NULL && io->idTake(io->user, &no, &id, &tookNs) != 0) {
        while (L->waitCount != 0 && (int32_t)(L->waitNo[0] - no) < 0) {
            wait_pop(L); /* it showed nothing: no id came */
        }
        if (L->waitCount != 0 && L->waitNo[0] == no) {
            id_known(L, id, L->waitSlot[0], L->waitNudge[0],
                     L->waitLate[0] || (double)tookNs >= L->slotNs, L->waitTrace[0]);
            wait_pop(L);
        }
    }
}

/* the display clock's news: each present it saw on the screen since the
   last call, oldest first */
static void clock_take(PaceLock *L, const PaceLockIo *io)
{
    uint64_t id, t;
    int r;

    while (L->clock == PACE_CLOCK_ON && (r = io->shown(io->user, &id, &t)) != 0) {
        if (r < 0) {
            clock_leave(L, PACE_CLOCK_LEFT_ERROR);
            break;
        }
        /* presents before it that it never named: not timed */
        while (L->pendCount > 0 && L->pendId[0] < id) {
            pend_pop(L);
        }
        if (L->pendCount == 0 || L->pendId[0] != id) {
            continue; /* not one of the lock's (made before its reset) */
        }
        if (t != 0) {
            clock_seen(L, t);
        } else {
            L->seenNoTime++;
        }
        if (L->clock == PACE_CLOCK_ON) {
            pend_pop(L);
        }
    }
}

/* the grid moved by e ns (the vblank clock's one move onto the vblanks):
   the last step's due time, and the rate block's start with it, so the
   move is no rate */
static void due_move(PaceLock *L, double e)
{
    const double at = L->dueFrac + e;
    const double whole = at >= 0.0 ? (double)(uint64_t)at : -(double)(uint64_t)(1.0 - at);

    L->due = (uint64_t)((int64_t)L->due + (int64_t)whole);
    L->dueFrac = at - whole;
    if (L->rateFirst != 0) {
        L->rateFirst = (uint64_t)((int64_t)L->rateFirst + (int64_t)whole);
    }
}

/* the vblank clock's news: each vblank noted since the last call, oldest
   first (PaceLock.vb), then the period law once for the step */
static void vblank_take(PaceLock *L, const PaceLockIo *io)
{
    const double rep = (double)L->refreshNs;
    uint64_t v;
    int r;

    while (L->clock == PACE_CLOCK_ON && (r = io->vblank(io->user, &v)) != 0) {
        if (r < 0) {
            clock_leave(L, PACE_CLOCK_LEFT_ERROR);
            return;
        }
        pace_intervals_add(&L->vb, v, L->refreshNs);
        if (L->vb.n < PACE_VB_MIN) {
            continue;
        }
        if (L->measuredNs == 0.0) {
            /* the first use: an interval more than 1 % off the report is
               another output's (or no vblank at all) */
            const double tm = pace_intervals_mean(&L->vb);
            const double off = tm - rep;

            if ((off < 0.0 ? -off : off) * 100.0 > rep) {
                L->measuredNs = tm;
                clock_leave(L, PACE_CLOCK_LEFT_PERIOD);
                return;
            }
        }
        L->measuredNs = pace_intervals_mean(&L->vb);
        /* the phase: the vblank's offset after the last step against the
           wanted one (the step slot / 16 after a vblank); e > 0: the step
           is to move later */
        const double sl = L->slotNs;
        double ph = rem_of((double)v - ((double)L->due + L->dueFrac), sl);

        if (ph < 0.0) {
            ph += sl;
        }
        L->vbPhaseNs = wrap_half(-ph, sl);
        if (!L->phaseSet) {
            /* once: the grid onto the vblanks at once */
            due_move(L, wrap_half(ph + sl / PACE_VB_OFFSET_DIV, sl));
            L->nudgeLeft = 0.0;
            L->phaseSet = true;
            L->phaseSnaps++;
            continue;
        }
        L->nudgeLeft +=
            wrap_half(ph + sl / PACE_VB_OFFSET_DIV - L->nudgeLeft, sl) * PACE_VB_KP_PHASE;
    }
    if (L->clock != PACE_CLOCK_ON || L->measuredNs == 0.0) {
        return;
    }
    /* the period: the slot toward the measured refresh, never past 1 % of
       the report */
    L->slotNs += (L->measuredNs - L->slotNs) * PACE_VB_KP_PERIOD;
    const double away = L->slotNs - rep;

    if ((away < 0.0 ? -away : away) * 100.0 > rep) {
        clock_leave(L, PACE_CLOCK_LEFT_PERIOD);
    }
}

/* a present's interval from the one before, for the log */
static void lock_trace(PaceLock *L, uint64_t returnNs)
{
    if (L->traceCount >= PACE_LOCK_TRACE_FIRST) {
        return;
    }
    const uint64_t us =
        L->lastReturn != 0 && returnNs > L->lastReturn ? (returnNs - L->lastReturn) / 1000u : 0;

    L->traceUs[L->traceCount] = us > 0xffffffffu ? 0xffffffffu : (uint32_t)us;
    L->traceShowUs[L->traceCount] = 0;
    L->traceId[L->traceCount] = 0; /* id_known */
    L->traceCount++;
}

static int ms_text(char *buf, unsigned len, const char *fmt, uint32_t us)
{
    const unsigned frac = (us % 1000u + 5u) / 10u;

    return snprintf(buf, len, fmt, us / 1000u, frac > 99u ? 99u : frac);
}

unsigned pace_lock_trace_text(const PaceLock *L, char *buf, unsigned len)
{
    unsigned at = 0, i;

    if (len == 0) {
        return 0;
    }
    buf[0] = '\0';
    for (i = 0; i < L->traceCount; i++) {
        char one[48];
        int w = ms_text(one, sizeof one, i ? " %u.%02u" : "%u.%02u", L->traceUs[i]);

        if (L->traceShowUs[i] != 0 && w > 0) {
            w += ms_text(one + w, sizeof one - (unsigned)w, " (%u.%02u)", L->traceShowUs[i]);
        }
        if (w < 0 || (unsigned)w >= len - at) {
            break;
        }
        memcpy(buf + at, one, (size_t)w + 1u);
        at += (unsigned)w;
    }
    return i;
}

/* a step at dueNs: counted, and the rate block's */
static void lock_step(PaceLock *L, uint64_t dueNs)
{
    L->steps++;
    if (L->rateSteps == 0 && L->rateFirst == 0) {
        L->rateFirst = dueNs;
    } else {
        L->rateSteps++;
    }
    L->rateLast = dueNs;
}

uint64_t pace_lock_vsync(PaceLock *L, const PaceLockIo *io, bool newFrame)
{
    uint64_t now = io->now(io->user);
    const double period = L->slotNs * (double)L->n;

    ids_take(L, io); /* before the clock's news: it names the presents by them */
    if (L->clock == PACE_CLOCK_ON && L->clockKind == PACE_CLOCK_KIND_SHOWN && io->shown != NULL) {
        clock_take(L, io);
    } else if (L->clock == PACE_CLOCK_ON && L->clockKind == PACE_CLOCK_KIND_VBLANK &&
               io->vblank != NULL) {
        vblank_take(L, io);
    }
    L->vsyncsSinceClose++;
    if (newFrame) {
        const unsigned v = L->vsyncsSinceClose;

        L->frames++;
        /* the first close since the reset ends no whole frame: perFrame
           stays (two) until the next */
        if (L->closeSeen) {
            L->perFrame = v < 1 ? 1 : (v > 4 ? 4 : v);
        }
        L->closeSeen = true;
        L->vsyncsSinceClose = 0;
        L->sinceClose = 0;
        L->framePresented = false;
        L->frameHeld = false;
    }
    /* the next step: a period on, moved by what the clock asks (a little a
       step) */
    double nudge = L->nudgeLeft;

    if (nudge > PACE_GRID_NUDGE_MAX_NS) {
        nudge = PACE_GRID_NUDGE_MAX_NS;
    } else if (nudge < -PACE_GRID_NUDGE_MAX_NS) {
        nudge = -PACE_GRID_NUDGE_MAX_NS;
    }
    L->nudgeLeft -= nudge;
    L->nudgeSum += nudge;
    const double off = L->dueFrac + period + nudge; /* above 0: a period is ms, a nudge us */
    uint64_t next = L->due + (uint64_t)off;
    double nextFrac = off - (double)(uint64_t)off;

    if (pace_owed_resync(&L->owed, now > next ? now - next : 0, L->readWaitNs, L->readTypNs,
                         (uint64_t)(PACE_LOCK_DEBT_VSYNCS * period))) {
        /* far behind (a stage load), past what the pictures' reads left
           (pace_owed_resync): the lag is dropped and the grid starts again
           from now; the presents in flight were on the old one */
        L->resyncs++;
        L->droppedNs += now - next;
        L->rateClean = false;
        L->due = now - (uint64_t)period;
        L->dueFrac = 0.0;
        next = now;
        nextFrac = 0.0;
        L->pendCount = 0;
        L->waitCount = 0;
        L->latCount = L->latNext = 0;
        L->phaseSet = false;         /* the vblank clock moves the new grid onto them again */
        L->budget.pictureLateNs = 0; /* what a wait left was of the old grid */
    }
    L->budget.presents = 0; /* the step's presents (a resync keeps the allowance) */
    L->budget.optional = 0;
    /* how late the presents' waits for the picture before can leave a step
       (pace_present_until from its due time, a period before its end) */
    L->budget.pictureLimitNs = pace_present_until(0, (uint64_t)period, true) - (uint64_t)period;
    /* a picture's reads longer than a game frame: no in-between (below), so
       the allowance has nothing to judge (PaceBudget.idle) */
    const uint64_t frameNs = (uint64_t)(period * (double)L->perFrame);

    L->budget.idle = pace_reads_slow(L->readTypNs, frameNs);
    for (unsigned j = 0; j < L->n; j++) {
        /* the slot: the step's due time for the first present, a refresh
           apart for the others */
        const double so = L->dueFrac + (double)j * L->slotNs;
        const uint64_t slot = L->due + (uint64_t)so;
        const float a = pace_lock_alpha(L->sinceClose + 1, L->n, L->perFrame);

        L->sinceClose++;
        if (j > 0 && io->now(io->user) < slot) {
            io->sleepUntil(io->user, slot);
        }
        now = io->now(io->user);
        if (io->visible != NULL && !io->visible(io->user)) {
            /* off the screen: no present, nothing to wait for */
            L->unshown++;
            L->pendCount = 0;
            L->waitCount = 0;
            continue;
        }
        /* the late-present skip (pace_late_skip, the timer path's rule): a
           frame not presented yet while the next step is already a whole
           period late is left unpresented, the same frame again and the
           ones after it too where a picture's reads are longer than a game
           frame (pace_skip_stops, on the closes' count); the steps catch up instead of falling
           behind until the lag is dropped */
        if (pace_late_skip(!L->framePresented,
                           pace_skip_stops(&L->skipRun, L->frames, now, next, (uint64_t)period,
                                           frameNs, L->readTypNs),
                           false, now, next, (uint64_t)period) != PACE_SKIP_NONE) {
            pace_skip_note(&L->skipRun, L->frames, now, next);
            L->skippedLate++;
            continue;
        }
        /* the present allowance (PaceBudget): a frame already shown is
           presented again only while the step's presents are below it.  A
           refused slot is a slot passed, as a skipped one: the next
           present's alpha stays the grid's */
        /* Nor while a picture's reads take longer than a game frame: the
           new frames' own pictures already take all the game thread leaves,
           and one more is handed over behind the reads of the one before
           (its probe cost the game two pictures' lag at once, dropped) */
        if (io->displayWaited != NULL &&
            (!pace_budget_allows(&L->budget, !L->framePresented) ||
             (L->framePresented && (L->budget.idle || L->onePicture)))) {
            L->budget.refused++;
            continue;
        }
        if (now >= next && L->framePresented &&
            (!L->lastBlocked || (double)(now - next) >= L->slotNs)) {
            /* behind: no picture again until the step.  Not after a
               present that waited for the display while less than a slot
               behind (the skip guard): the step is late by the display's
               own wait, the queue has pictures to show, and the skip
               would be the picture shown twice */
            L->skipped++;
            continue;
        }
        /* FIFO: no hold (pace_fifo_hold) under the lock. The hold judges
           the next vblank from the last present's return, and on NVIDIA's
           Vulkan a return is not a vblank (and present_once's time holds
           the replay's fence waits): it would hold back presents at cap
           60, each a repeated picture. A present that returns past the
           next step makes that step late by less than a slot, and its
           pictures keep their exact grid alphas, so nothing is seen. */
        const bool fresh = !L->framePresented;

        if (!io->present(io->user, a)) {
            /* nothing presented; a present left out still waited, and the
               allowance reads that wait, not an earlier present's */
            if (io->displayWaited != NULL) {
                L->lastDisplayWaitNs = io->displayWaited(io->user, io->now(io->user) - now);
            }
            continue;
        }
        const uint64_t ret = io->now(io->user);
        const bool ids = L->clock == PACE_CLOCK_ON && L->clockKind == PACE_CLOCK_KIND_SHOWN;
        const uint32_t no = ids && io->presentNo != NULL ? io->presentNo(io->user) : 0;
        const uint64_t id = ids && no == 0 && io->presentId != NULL ? io->presentId(io->user) : 0;
        /* the time it waited (the backend's own where it knows it) */
        const uint64_t waitNs = io->waited != NULL ? io->waited(io->user, ret - now) : ret - now;

        L->presents++;
        L->framePresented = true;
        L->skipRun.open = false;
        if (io->displayWaited != NULL) {
            pace_budget_present(&L->budget, fresh);
            L->lastDisplayWaitNs = io->displayWaited(io->user, ret - now);
        }
        const unsigned trace = L->traceCount; /* its entry, where the trace takes one */

        lock_trace(L, ret);
        L->lastReturn = ret;
        L->lastBlocked = (double)waitNs * 4.0 >= L->slotNs;
        if (L->lastBlocked) {
            /* FIFO's queue was full: counted (the log), and the skip guard */
            L->waited++;
            if (waitNs > L->waitedMaxNs) {
                L->waitedMaxNs = waitNs;
            }
        }
        /* not counted for the phase: a present that started half a slot late
           (a slow step) or took a whole slot (a replay past its slot; at 4K
           one of 9 to 15 ms at 60 Hz is the normal run): its picture is late
           for that */
        const bool lateStart = (double)(now > slot ? now - slot : 0) * 2.0 >= L->slotNs;

        if (no != 0) {
            /* its present is still to be made (ids_take) */
            if (L->waitCount == PACE_LOCK_WAITING) {
                wait_pop(L);
            }
            L->waitNo[L->waitCount] = no;
            L->waitSlot[L->waitCount] = (double)L->due + so;
            L->waitNudge[L->waitCount] = L->nudgeSum;
            L->waitTrace[L->waitCount] = trace;
            L->waitLate[L->waitCount] = lateStart;
            L->waitCount++;
        } else {
            ids_take(L, io); /* the ones made before it first */
            id_known(L, id, (double)L->due + so, L->nudgeSum,
                     lateStart || (double)(ret - now) >= L->slotNs, trace);
        }
    }
    if (io->displayWaited != NULL) {
        /* the step ends now: how late the next one starts */
        now = io->now(io->user);
        (void)pace_budget_step(&L->budget, now > next ? now - next : 0, (uint64_t)period,
                               (uint64_t)L->slotNs, L->lastDisplayWaitNs, L->gpuNs, L->stepNs,
                               L->discWaitNs);
    }
    io->sleepUntil(io->user, next);
    L->due = next;
    L->dueFrac = nextFrac;
    lock_step(L, next);
    return next;
}

uint64_t pace_lock_pass(PaceLock *L, unsigned periods)
{
    for (unsigned i = 0; i < periods; i++) {
        const double off = L->dueFrac + L->slotNs * (double)L->n;

        L->due += (uint64_t)off;
        L->dueFrac = off - (double)(uint64_t)off;
        lock_step(L, L->due);
    }
    return L->due;
}

void pace_lock_pause(PaceLock *L, uint64_t ns)
{
    L->due += ns;
    if (L->lastReturn != 0) {
        L->lastReturn += ns;
    }
    if (L->rateFirst != 0) {
        L->rateFirst += ns;
    }
    if (L->rateLast != 0) {
        L->rateLast += ns;
    }
    for (unsigned i = 0; i < L->pendCount; i++) {
        L->pendSlot[i] += (double)ns;
    }
    for (unsigned i = 0; i < L->waitCount; i++) {
        L->waitSlot[i] += (double)ns;
    }
    L->phaseSet = false; /* the vblank clock moves the grid onto them again */
}

uint64_t pace_first_present_pause(uint64_t swapchains, uint64_t *seen, uint64_t costNs,
                                  uint64_t refreshNs)
{
    if (swapchains == *seen) {
        return 0;
    }
    *seen = swapchains;
    return costNs > refreshNs ? costNs - refreshNs : 0;
}

double pace_lock_nominal_ratio(const PaceLock *L)
{
    if (L->n == 0 || L->refreshNs == 0 || L->periodNs == 0) {
        return 1.0;
    }
    const double r = (double)L->periodNs / ((double)L->n * (double)L->refreshNs);

    return r > 1.02 || r < 0.98 ? 1.0 : r;
}

double pace_lock_rate_ratio(PaceLock *L)
{
    double ratio = 1.0;

    if (L->rateClean && L->rateSteps < PACE_LOCK_RATE_MIN_STEPS) {
        return 0.0; /* too short yet: the block goes on */
    }
    if (L->rateClean && L->rateLast > L->rateFirst && L->periodNs != 0) {
        ratio = (double)L->rateSteps * (double)L->periodNs / (double)(L->rateLast - L->rateFirst);
        if (ratio > 1.02 || ratio < 0.98) {
            ratio = 1.0;
        }
    }
    /* a new block from the last step */
    L->rateFirst = L->rateLast;
    L->rateSteps = 0;
    L->rateClean = true;
    return ratio;
}

void pace_intervals_reset(PaceIntervals *s)
{
    const uint64_t last = s->last;

    *s = (PaceIntervals){0};
    s->last = last;
}

void pace_intervals_add(PaceIntervals *s, uint64_t ns, uint64_t slotNs)
{
    if (ns == 0 || slotNs == 0) {
        return;
    }
    if (s->last == 0 || ns <= s->last) {
        s->last = ns;
        return;
    }
    const uint64_t d = ns - s->last;

    if (d * 2 < slotNs) {
        return; /* not a new refresh: last stays */
    }
    s->last = ns;
    s->intervals++;
    if (s->min == 0 || d < s->min) {
        s->min = d;
    }
    if (d > s->max) {
        s->max = d;
    }
    if (d * 2 < slotNs * 3) {
        s->n++;
        s->sum += (double)d;
        return;
    }
    s->late++;
    if (d * 2 < slotNs * 7) {
        /* about 2 or 3 slots: that many refreshes */
        s->n += d * 2 < slotNs * 5 ? 2u : 3u;
        s->sum += (double)d;
    } else {
        s->missed++;
    }
}

double pace_intervals_mean(const PaceIntervals *s)
{
    return s->n ? s->sum / (double)s->n : 0.0;
}

double pace_ppm(double measuredNs, double reportedNs)
{
    if (measuredNs <= 0.0 || reportedNs <= 0.0) {
        return 0.0;
    }
    return (measuredNs / reportedNs - 1.0) * 1e6;
}

void pace_shown_add(PaceShown *s, uint64_t presentCount, uint64_t presentRefresh)
{
    if (s->have && presentCount == s->lastPresent && presentRefresh == s->lastRefresh) {
        return; /* no picture shown since */
    }
    if (s->have && presentCount > s->lastPresent && presentRefresh >= s->lastRefresh &&
        presentRefresh - s->lastRefresh <= PACE_SHOWN_GAP) {
        const uint64_t dp = presentCount - s->lastPresent;
        const uint64_t dr = presentRefresh - s->lastRefresh;

        s->shown += (unsigned)dp;
        s->refreshes += (unsigned)dr;
        if (dr > dp) {
            s->repeats += (unsigned)(dr - dp);
        }
    } else if (s->have) {
        s->resets++; /* went back, a gap, or refreshes with no picture */
    }
    s->lastPresent = presentCount;
    s->lastRefresh = presentRefresh;
    s->have = true;
}

PaceTimerStep pace_timer_next(const PaceTimerIn *in, const PaceTimerIo *io)
{
    PaceTimerStep st;
    const uint64_t now = in->nowNs, due = in->deadlineNs;

    memset(&st, 0, sizeof(st));
    st.what = PACE_TIMER_END;
    st.rtWhy = PACE_RT_GO;
    /* 1. the late skip */
    st.skip = pace_late_skip(in->newFrame, in->skippedLast, in->slow, now, due, in->periodNs);
    if (st.skip != PACE_SKIP_NONE) {
        st.why = st.skip == PACE_SKIP_LATE ? PACE_TIMER_LATE_SKIP : PACE_TIMER_SLOW_SKIP;
        return st;
    }
    /* 2. the FIFO hold */
    if (in->fifoLock && in->refreshNs < in->periodNs &&
        pace_fifo_hold(now, in->lastReturnNs, in->refreshNs, due, !in->newFrame, in->heldNext)) {
        st.why = PACE_TIMER_FIFO_HOLD;
        st.sleep = true;
        return st;
    }
    /* 3. the idle ask */
    if (!in->newFrame && in->fill && now < due && !in->slow && !in->offScreen) {
        uint64_t since = 0;

        if (io->plan != NULL && io->plan(io->user, &since) &&
            pace_rt_fill(now, since, due) == PACE_FILL_WAIT) {
            st.what = PACE_TIMER_WAIT_IDLE;
            st.why = PACE_TIMER_NOT_IDLE;
            return st;
        }
    }
    /* 4. a further present: the guard, the step rule, the allowance */
    if (!in->newFrame) {
        st.guard =
            now >= due || in->slow || in->offScreen || (!in->fifoLock && now + in->costNs > due);
        st.rtWhy = st.guard || io->further == NULL ? PACE_RT_GO : io->further(io->user, now);
        if (!st.guard && st.rtWhy == PACE_RT_GO && !in->asMade && io->allows != NULL) {
            st.refused = !io->allows(io->user);
        }
        if (st.guard || st.rtWhy != PACE_RT_GO || st.refused) {
            st.why = PACE_TIMER_FURTHER;
            st.sleep = true;
            return st;
        }
    }
    /* 5. the gap */
    if (in->gapNs != 0 && in->nextPresentNs != 0 && now < in->nextPresentNs) {
        if (in->nextPresentNs >= due) {
            st.why = PACE_TIMER_GAP;
            st.sleep = true;
            return st;
        }
        st.what = PACE_TIMER_SLEEP_UNTIL;
        st.untilNs = in->nextPresentNs;
        return st;
    }
    /* 6. the even cadence, as made */
    if (in->asMade && io->even != NULL) {
        const double holdMs = io->even(io->user, now);

        if (holdMs > 0.01) {
            const uint64_t wake = now + (uint64_t)(holdMs * 1e6);

            if (wake >= due) {
                st.why = PACE_TIMER_EVEN;
                st.sleep = true;
                return st;
            }
            st.what = PACE_TIMER_SLEEP_UNTIL;
            st.untilNs = wake;
            return st;
        }
    }
    /* 7. a new frame waits for the render thread up to the deadline only */
    if (in->newFrame && !in->fifoLock) {
        uint64_t since = 0;

        if (io->plan != NULL && io->plan(io->user, &since) && since != 0) {
            st.what = PACE_TIMER_WAIT_IDLE;
            st.why = PACE_TIMER_NEW_NOT_IDLE;
            return st;
        }
    }
    st.what = PACE_TIMER_PRESENT;
    return st;
}

bool pace_present_gpu(bool es, bool gl, bool mailbox)
{
    return es || (gl && mailbox);
}

bool pace_rt_present_planned(const PaceRtAsk *q)
{
    return q->slotAhead && q->presentGpu;
}

uint64_t pace_rt_pipe_cap_ns(const PaceRtPipe *p, const PaceRtAsk *q, uint64_t jobEndNs)
{
    const uint64_t end = jobEndNs != 0 && jobEndNs <= q->nowNs ? jobEndNs : q->nowNs;
    const uint64_t longNs = q->gpuLongNs > q->gpuNs ? q->gpuLongNs : q->gpuNs;

    if (!q->slotAhead || q->submitOn || longNs == 0 || p->gpuDoneNs[1] <= end + longNs) {
        return 0;
    }
    return p->gpuDoneNs[1] - (end + longNs);
}

void pace_rt_trace_sum_cap(PaceRtTraceSum *s, uint64_t capNs)
{
    if (capNs != 0) {
        s->caps++;
        s->capNs += capNs;
    }
}

void pace_rt_trace_sum_hand(PaceRtTraceSum *s, uint64_t cutNs)
{
    if (cutNs != 0) {
        s->hands++;
        s->handNs += cutNs;
        s->handMaxNs = cutNs > s->handMaxNs ? cutNs : s->handMaxNs;
    }
}
