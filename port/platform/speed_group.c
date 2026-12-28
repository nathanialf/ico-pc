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
        g->heard = 1; /* the first step's vsync */
    }
    g->steps++;
    g->ownNs += own;
    /* a factor that went down is the group's; one that went up is the next's */
    g->blockFactor = g->factor > g->blockFactor ? g->factor : g->blockFactor;
    g->factor = factor < g->factor ? (factor < 1 ? 1 : factor) : g->factor;

    const bool off = g->factor < 2 || dueNs == 0;
    const uint64_t gone = dueNs != 0 && nowNs > dueNs ? nowNs - dueNs : 0;
    /* a mean step near a period or over it: no speed to gain, 1x's schedule */
    const bool alone = g->steps == 1 && 2u * (g->costs[0] + g->costs[1]) >= 3u * periodNs;
    const unsigned span = alone ? 1u : speed_group_span(gone + pictureNs, periodNs);
    const uint64_t end = (uint64_t)span * periodNs;
    const bool full = (unsigned)g->steps >= (unsigned)g->factor * span;
    const bool last = nowNs + g->costs[0] > g->beginNs + SPEED_GROUP_PERIODS(g->factor) * periodNs;
    /* no speed to reach: a picture as soon as it costs little */
    const bool cheap = gone + g->costs[0] + pictureNs > end && 4u * g->ownNs >= 3u * end &&
                       !speed_group_reaches(g, gone, periodNs, pictureNs);

    if (!off && !alone && !full && !last && !cheap) {
        /* real time (the audio's vsync, the popups' clock): one a period */
        g->quiet = g->heard >= gone / periodNs + 1u + g->owed;
        g->heard += g->quiet ? 0u : 1u;
        speed_group_start(g, nowNs, waitedNs);
        return true;
    }
    g->owed = span + g->owed > g->heard ? span + g->owed - g->heard : 0u;
    g->owed = g->owed > SPEED_GROUP_SPAN_MAX ? SPEED_GROUP_SPAN_MAX : g->owed;
    g->groups++;
    g->spans += span;
    g->made += (unsigned)g->steps;
    g->wanted += off || full ? (unsigned)g->steps : (unsigned)g->factor * span;
    g->cut += off || full ? 0u : 1u;
    g->longest = span > g->longest ? span : g->longest;
    speed_group_close(g, span);
    return false;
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
                     "%dx: %u of %u steps made, %.2f times the disc's speed; a picture after each "
                     "of %u groups of steps, %u periods in all and %u at the longest; %u groups "
                     "short of steps",
                     g->blockFactor, g->made, g->wanted, (double)g->made / (double)g->spans,
                     g->groups, g->spans, g->longest, g->cut);
    }
    g->made = g->wanted = g->spans = g->groups = g->cut = g->longest = 0;
    g->blockFactor = 0;
    return n > 0 ? (size_t)n : 0u;
}
