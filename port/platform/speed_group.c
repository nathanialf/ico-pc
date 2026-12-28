/*
 * port/platform/speed_group.c
 *
 * The game steps of one pace (speed_group.h).
 */
#include "speed_group.h"

#include <stdio.h>

static void speed_group_close(SpeedGroup *g)
{
    g->last = g->steps > 0 ? g->steps : 1;
    g->factor = g->steps = g->shown = 0;
}

unsigned speed_group_pictures(int cap, uint64_t refreshNs, uint64_t periodNs)
{
    const double shown = refreshNs != 0 ? (double)periodNs / (double)refreshNs : 1.0;
    const double asked = cap > 0 ? (double)cap * (double)periodNs / 1e9 : shown;
    const double n = asked < shown ? asked : shown;

    /* 60 on 59.94 is one a period, not two */
    return n <= 1.0 ? 1u : (unsigned)(n + 0.98);
}

SpeedPictures speed_group_measured(uint64_t costNs, uint64_t waitNs, uint64_t pictureNs,
                                   uint64_t presentNs, int cap, uint64_t refreshNs,
                                   uint64_t periodNs)
{
    SpeedPictures p;

    p.firstNs = costNs > waitNs ? costNs - waitNs : 0;
    /* the next present waits for the render thread's picture */
    p.eachNs = pictureNs > presentNs + p.firstNs ? pictureNs - presentNs : p.firstNs;
    p.count = speed_group_pictures(cap, refreshNs, periodNs);
    return p;
}

void speed_group_start(SpeedGroup *g, uint64_t nowNs)
{
    g->startNs = nowNs;
}

/* the time the pictures take that a period of one step (of stepNs) has room
   for; the first always counts (a group of one step makes it too).  By the
   step's time and not the clock: a group that began late leaves the same room
   and so catches up */
static uint64_t speed_group_after(SpeedPictures p, uint64_t stepNs, uint64_t periodNs)
{
    if (p.count == 0) {
        return 0;
    }
    const uint64_t used = stepNs + p.firstNs;
    const uint64_t room = used < periodNs ? periodNs - used : 0;
    uint64_t further = p.count - 1u;

    if (p.eachNs != 0 && room / p.eachNs < further) {
        further = room / p.eachNs;
    }
    return p.firstNs + further * p.eachNs;
}

bool speed_group_more(SpeedGroup *g, int factor, uint64_t nowNs, uint64_t dueNs, uint64_t periodNs,
                      SpeedPictures pics)
{
    g->costs[0] = g->costs[1];
    g->costs[1] = g->startNs != 0 && nowNs > g->startNs ? nowNs - g->startNs : 0;
    g->startNs = 0;
    if (g->factor == 0) {
        if (factor < 2) {
            speed_group_close(g);
            return false;
        }
        g->factor = factor;
        g->afterNs = speed_group_after(pics, g->costs[1], periodNs);
    }
    g->steps++;
    /* a factor that went down ends the group; one that went up is the next's */
    const int want = factor < g->factor ? (factor < 1 ? 1 : factor) : g->factor;
    const bool full = g->steps >= want;
    const uint64_t end = dueNs + periodNs;
    const bool over = dueNs == 0 || nowNs >= end || nowNs + g->costs[0] + g->afterNs > end;

    if (!full && !over) {
        g->startNs = nowNs;
        return true;
    }
    g->groups++;
    g->wanted += (unsigned)(want > g->steps ? want : g->steps);
    g->made += (unsigned)g->steps;
    g->held += full ? 0u : 1u;
    g->blockFactor = g->factor > g->blockFactor ? g->factor : g->blockFactor;
    speed_group_close(g);
    return false;
}

uint64_t speed_group_due(const SpeedGroup *g, uint64_t dueNs, uint64_t periodNs)
{
    return dueNs != 0 && g->steps > 0 ? dueNs + periodNs : dueNs;
}

bool speed_group_leave(const SpeedGroup *g, bool keep)
{
    return !keep && g->steps > 0 && g->shown > 0;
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
                     "%dx: %u of %u steps made, %.2f times the disc's speed; %u of %u periods had "
                     "no time for the rest",
                     g->blockFactor, g->made, g->wanted, (double)g->made / (double)g->groups,
                     g->held, g->groups);
    }
    g->groups = g->wanted = g->made = g->held = 0;
    g->blockFactor = 0;
    return n > 0 ? (size_t)n : 0u;
}
