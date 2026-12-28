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

bool speed_group_more(SpeedGroup *g, int factor, uint64_t nowNs, uint64_t dueNs, uint64_t periodNs)
{
    if (g->factor == 0) {
        if (factor < 2) {
            speed_group_close(g);
            return false;
        }
        g->factor = factor;
    }
    g->steps++;
    /* a factor that went down ends the group; one that went up is the next's */
    const int want = factor < g->factor ? (factor < 1 ? 1 : factor) : g->factor;
    const bool full = g->steps >= want;
    const bool over = dueNs == 0 || nowNs >= dueNs + periodNs;

    if (!full && !over) {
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
