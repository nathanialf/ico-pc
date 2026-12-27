/*
 * port/audio/lead_follow.c
 *
 * When the output device's period goes up and down (lead_follow.h).
 */
#include "lead_follow.h"

#include <string.h>

const int ico_lead_ms[ICO_LEAD_SIZES] = {0, 20, 30, 50, 70, 100};

void ico_lead_rest(IcoLead *l)
{
    l->window = 0;
    l->busy = 0;
}

void ico_lead_took(IcoLead *l, int size)
{
    const uint64_t quiet = l->quiet_ns != 0 ? l->quiet_ns : ICO_LEAD_QUIET_NS;

    if (size < l->size) {
        l->lowered = 1;
    } else if (size > l->size && l->lowered) {
        l->lowered = 0;
        l->quiet_ns = quiet < 8u * ICO_LEAD_QUIET_NS ? 2u * quiet : quiet;
    }
    if (size == 0 && l->no_help && ++l->useless >= 2) {
        l->off = 1;
    }
    l->no_help = 0;
    l->size = size;
    /* a film's limit gave less than was asked for: the rest after it */
    l->up = size > 0 && l->up > size ? l->up : 0;
    l->bad = 0;
    memset(l->found, 0, sizeof l->found);
    ico_lead_rest(l);
}

/* A window's end at `now`: what it found, and l->up or l->no_help with proof.
   A window that is not bad proves nothing against a bad one before it or a
   size asked for: both stand (ICO_LEAD_KEEP_NS). */
static IcoLeadWhy window_end(IcoLead *l, uint64_t now, const uint64_t over[ICO_LEAD_SIZES],
                             int64_t lost_now, int most)
{
    const int second = l->bad != 0 && now - l->bad <= ICO_LEAD_KEEP_NS;
    IcoLeadWhy why = ICO_LEAD_FIRST;
    int i;

    if (over[l->size] - l->at[l->size] < ICO_LEAD_DRY) {
        return ICO_LEAD_FEW;
    }
    if (lost_now < ICO_LEAD_LOST_FRAMES) {
        return ICO_LEAD_KEPT_UP;
    }
    if (l->halves != 3) {
        return ICO_LEAD_STRETCH;
    }
    if (l->busy != 0) {
        return ICO_LEAD_BUSY;
    }
    l->row = second && l->bad == l->window ? l->row + 1 : 1;
    if (second && l->size == ICO_LEAD_SIZES - 1) {
        l->no_help = l->row > 1 && lost_now >= (l->row > 2 ? l->up_least : l->up_most) * 3 / 4;
        why = l->no_help ? ICO_LEAD_NO_HELP : ICO_LEAD_LONGEST;
    } else if (second) {
        /* a film's limit is the caller's: what is needed stands for after it */
        for (i = l->size + 1; i < ICO_LEAD_SIZES - 1; i++) {
            if (l->late[i] + (over[i] - l->at[i]) <= 1) {
                break;
            }
        }
        l->up = i > l->up ? i : l->up;
        l->up_most = l->lost_bad > lost_now ? l->lost_bad : lost_now;
        l->up_least = l->lost_bad > lost_now ? lost_now : l->lost_bad;
        why = l->size >= most ? ICO_LEAD_LONGEST : ICO_LEAD_UP;
    }
    for (i = 0; i < ICO_LEAD_SIZES; i++) {
        l->late[i] = over[i] - l->at[i];
    }
    l->lost_bad = lost_now;
    l->bad = now;
    return why;
}

int ico_lead_look(IcoLead *l, uint64_t now, const uint64_t over[ICO_LEAD_SIZES], int64_t lost,
                  int most)
{
    const uint64_t quiet = l->quiet_ns != 0 ? l->quiet_ns : ICO_LEAD_QUIET_NS;
    int soon = 0;
    int i;

    if (l->window == 0) {
        l->window = now;
        l->lost_at = lost;
        l->halves = 0;
        memcpy(l->at, over, sizeof l->at);
        memcpy(l->seen, over, sizeof l->seen);
        for (i = 0; i < ICO_LEAD_SIZES; i++) {
            l->since[i] = now;
        }
    }
    if (over[l->size] != l->seen[l->size]) {
        l->halves |= now - l->window < ICO_LEAD_WINDOW_NS / 2 ? 1 : 2;
    }
    for (i = 0; i < ICO_LEAD_SIZES; i++) {
        if (over[i] != l->seen[i]) {
            l->seen[i] = over[i];
            l->since[i] = now;
        }
    }
    if (now - l->window >= ICO_LEAD_WINDOW_NS) {
        l->said_late = over[l->size] - l->at[l->size];
        l->said_lost = lost - l->lost_at;
        l->said_halves = (l->halves & 1) + (l->halves >> 1);
        l->said_busy = l->busy;
        l->said = window_end(l, now, over, lost - l->lost_at, most);
        l->found[l->said]++;
        l->windows++;
        l->window = now;
        l->lost_at = lost;
        l->halves = 0;
        l->busy = 0;
        memcpy(l->at, over, sizeof l->at);
    }
    if (l->bad != 0 && now - l->bad > ICO_LEAD_KEEP_NS) {
        l->bad = 0;
    }
    if (l->up != 0 && now - l->since[l->size] >= ICO_LEAD_KEEP_NS) {
        l->dropped = l->up;
        l->up = 0;
    }
    if (l->size > 0 && l->no_help) {
        return 0;
    }
    if (l->size > most) {
        return most;
    }
    for (i = 0; i < l->size && !soon; i++) {
        if (now - l->since[i] >= quiet) {
            return i;
        }
        /* a shorter one is nearly due: one open, not two */
        soon = now - l->since[i] >= quiet / 4 * 3;
    }
    return l->up > l->size && !l->off ? (l->up < most ? l->up : most) : l->size;
}
