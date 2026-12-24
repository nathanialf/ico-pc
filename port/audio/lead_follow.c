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
    l->strikes = 0;
    l->up = 0;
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
    if (size == 0 && l->no_help) {
        l->off = 1;
    }
    l->no_help = 0;
    l->size = size;
    ico_lead_rest(l);
}

/* A window's end: what it found, and l->up or l->no_help with proof */
static IcoLeadWhy window_end(IcoLead *l, const uint64_t over[ICO_LEAD_SIZES], int64_t lost_now,
                             int most)
{
    const uint64_t late = over[l->size] - l->at[l->size];
    IcoLeadWhy why = ICO_LEAD_FIRST;
    int i;

    if (late < ICO_LEAD_DRY) {
        why = ICO_LEAD_FEW;
    } else if (lost_now < ICO_LEAD_LOST_FRAMES) {
        why = ICO_LEAD_KEPT_UP;
    } else if (l->halves != 3) {
        why = ICO_LEAD_STRETCH;
    }
    if (why != ICO_LEAD_FIRST) {
        l->strikes = 0;
        l->up = 0; /* it went by while a moment was waited for */
        return why;
    }
    if (++l->strikes == 1) {
        memcpy(l->before, l->at, sizeof l->before);
        return why;
    }
    l->strikes = 1;
    if (l->size == ICO_LEAD_SIZES - 1) {
        l->no_help = lost_now >= l->lost_own * 3 / 4;
        why = l->no_help ? ICO_LEAD_NO_HELP : ICO_LEAD_LONGEST;
    } else if (l->size >= most) {
        why = ICO_LEAD_LONGEST;
    } else {
        for (i = l->size + 1; i < most; i++) {
            if (over[i] - l->before[i] <= 1) {
                break;
            }
        }
        if (l->size == 0) {
            l->lost_own = lost_now;
        }
        l->up = i;
        why = ICO_LEAD_UP;
    }
    memcpy(l->before, l->at, sizeof l->before);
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
        l->said = window_end(l, over, lost - l->lost_at, most);
        l->windows++;
        l->window = now;
        l->lost_at = lost;
        l->halves = 0;
        memcpy(l->at, over, sizeof l->at);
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
