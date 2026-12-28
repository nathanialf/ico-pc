/*
 * port/platform/speed_group.c
 *
 * The game steps of one pace (speed_group.h).
 */
#include "speed_group.h"

#include <stdio.h>

void speed_group_start(SpeedGroup *g, uint64_t nowNs, uint64_t waitedNs)
{
    g->startNs = nowNs;
    g->waitedNs = waitedNs;
}

/* the whole periods that ns from the due time reaches into, 1 at least */
static unsigned speed_group_span(uint64_t ns, uint64_t periodNs)
{
    const uint64_t n = periodNs != 0 ? (ns + periodNs - 1u) / periodNs : 1u;

    return n < 1u ? 1u : n > SPEED_GROUP_SPAN_MAX ? SPEED_GROUP_SPAN_MAX : (unsigned)n;
}

/* the same for a group that ends short of its steps: up to five twelfths of a
   period over a whole number it stands for that number, and the next group
   begins that much late (under the half period from which the pace counts a
   step as late); else that time would be slept away */
static unsigned speed_group_span_cut(uint64_t ns, uint64_t periodNs)
{
    const unsigned n = speed_group_span(ns, periodNs);

    return n > 1u && ns <= (uint64_t)(n - 1u) * periodNs + periodNs * 5u / 12u ? n - 1u : n;
}

/* what the next step is taken to cost: the step two before it, the last one
   while that is not known */
static uint64_t speed_group_next(const SpeedGroup *g)
{
    return g->costs[0] != 0 ? g->costs[0] : g->costs[1];
}

/* after the group's first step: with steps like the last two it comes, by its
   latest end, to a moment with more steps than periods */
static bool speed_group_gains(const SpeedGroup *g, uint64_t nowNs, uint64_t goneNs,
                              uint64_t periodNs, uint64_t pictureNs)
{
    const unsigned most = SPEED_GROUP_PERIODS(g->factor);
    const uint64_t left = g->beginNs + most * periodNs;
    const uint64_t next = speed_group_next(g);
    uint64_t t = nowNs;

    for (unsigned n = 1; n <= (unsigned)g->factor * most; n++) {
        const uint64_t cost = n % 2u != 0 ? next : g->costs[1];

        if (n > speed_group_span_cut(goneNs + (t - nowNs) + pictureNs, periodNs)) {
            return true;
        }
        if (t + cost > left) {
            return false;
        }
        t += cost;
    }
    return true;
}

/* the group so far at its mean step would have its factor's steps and the
   picture by its latest end; goneNs: since its due time */
static bool speed_group_reaches(const SpeedGroup *g, uint64_t goneNs, uint64_t periodNs,
                                uint64_t pictureNs)
{
    const uint64_t most = SPEED_GROUP_PERIODS(g->factor);
    const uint64_t rest = goneNs > g->ownNs ? goneNs - g->ownNs : 0; /* the waits, a late start */
    const uint64_t steps = g->ownNs / (uint64_t)g->steps * (uint64_t)g->factor * most;

    return rest + steps + pictureNs <= most * periodNs;
}

static void speed_group_close(SpeedGroup *g, unsigned periods)
{
    g->last = g->steps > 0 ? g->steps : 1;
    g->periods = periods;
    g->factor = g->steps = g->shown = 0;
    g->quiet = false;
    g->startNs = 0;
}

bool speed_group_more(SpeedGroup *g, int factor, uint64_t nowNs, uint64_t dueNs, uint64_t periodNs,
                      uint64_t pictureNs, uint64_t waitedNs)
{
    const uint64_t took = g->startNs != 0 && nowNs > g->startNs ? nowNs - g->startNs : 0;
    const uint64_t waits = waitedNs > g->waitedNs ? waitedNs - g->waitedNs : 0;
    const uint64_t own = took > waits ? took - waits : 0;

    g->costs[0] = g->costs[1];
    g->costs[1] = own;
    if (g->factor == 0) {
        if (factor < 2) {
            g->owed = 0;
            speed_group_close(g, 1u);
            return false;
        }
        g->factor = factor;
        g->beginNs = nowNs - took;
        g->ownNs = 0;
        g->waitNs = 0;
        g->heard = 1; /* the first step's vsync */
    }
    g->steps++;
    g->ownNs += own;
    g->waitNs += took - own;
    /* a factor that went down is the group's; one that went up is the next's */
    g->blockFactor = g->factor > g->blockFactor ? g->factor : g->blockFactor;
    g->factor = factor < g->factor ? (factor < 1 ? 1 : factor) : g->factor;

    const bool off = g->factor < 2 || dueNs == 0;
    const uint64_t gone = dueNs != 0 && nowNs > dueNs ? nowNs - dueNs : 0;
    const uint64_t next = speed_group_next(g);
    /* no speed to gain: 1x's schedule */
    const bool alone = g->steps == 1 && (next + g->costs[1] >= 2u * periodNs ||
                                         !speed_group_gains(g, nowNs, gone, periodNs, pictureNs));
    const unsigned whole = speed_group_span(gone + pictureNs, periodNs);
    const unsigned part = alone ? 1u : speed_group_span_cut(gone + pictureNs, periodNs);
    const uint64_t end = (uint64_t)part * periodNs;
    const bool full = !alone && (unsigned)g->steps >= (unsigned)g->factor * whole;
    const bool last = nowNs + next > g->beginNs + SPEED_GROUP_PERIODS(g->factor) * periodNs;
    /* N out of reach: a picture as soon as it costs little and the group is
       ahead of the disc */
    const bool cheap = gone + pictureNs + next > end && (unsigned)g->steps > part &&
                       4u * g->ownNs >= 3u * end &&
                       !speed_group_reaches(g, gone, periodNs, pictureNs);

    if (!off && !alone && !full && !last && !cheap) {
        /* real time (the audio's vsync, the popups' clock): one a period */
        g->quiet = (int64_t)g->heard >= (int64_t)(gone / periodNs) + 1 + g->owed;
        g->heard += g->quiet ? 0u : 1u;
        speed_group_start(g, nowNs, waitedNs);
        return true;
    }
    const unsigned span = full || off ? whole : part;
    const int owed = (int)span + g->owed - (int)g->heard;
    const int bound = (int)SPEED_GROUP_SPAN_MAX;

    g->owed = owed > bound ? bound : owed < -bound ? -bound : owed;
    g->groups++;
    g->spans += span;
    g->made += (unsigned)g->steps;
    g->wanted += off || full ? (unsigned)g->steps : (unsigned)g->factor * span;
    g->cut += off || full || alone ? 0u : 1u;
    g->alone += !off && alone ? 1u : 0u;
    g->longest = span > g->longest ? span : g->longest;
    speed_group_close(g, span);
    return false;
}

void speed_group_pause(SpeedGroup *g, uint64_t ns)
{
    g->startNs += g->startNs != 0 ? ns : 0;
    g->beginNs += ns; /* read in an open group only, set by its first step */
}

uint64_t speed_group_step_ns(const SpeedGroup *g)
{
    return g->costs[0] > g->costs[1] ? g->costs[0] : g->costs[1];
}

uint64_t speed_group_due(const SpeedGroup *g, uint64_t dueNs, uint64_t periodNs)
{
    return dueNs != 0 && g->steps > 0 ? dueNs + SPEED_GROUP_PERIODS(g->factor) * periodNs : dueNs;
}

bool speed_group_leave(const SpeedGroup *g, bool keep, bool busy)
{
    return !keep && (busy || (g->steps > 0 && g->shown > 0));
}

void speed_group_shown(SpeedGroup *g)
{
    g->shown++;
}

size_t speed_group_block(SpeedGroup *g, char *out, size_t cap)
{
    int n = 0;

    if (cap != 0) {
        out[0] = '\0';
    }
    if (g->groups != 0) {
        n = snprintf(out, cap,
                     "%dx: %u of %u steps made, %.2f times the disc's speed; %u groups of steps, "
                     "%u periods in all and %u at the longest; %u groups short of steps, %u of one "
                     "step (too long for any speed to gain)",
                     g->blockFactor, g->made, g->wanted, (double)g->made / (double)g->spans,
                     g->groups, g->spans, g->longest, g->cut, g->alone);
    }
    g->made = g->wanted = g->spans = g->groups = g->cut = g->longest = g->alone = 0;
    g->blockFactor = 0;
    return n > 0 ? (size_t)n : 0u;
}
