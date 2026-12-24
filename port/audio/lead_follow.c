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
}

int ico_lead_look(IcoLead *l, uint64_t now, const uint64_t over[ICO_LEAD_SIZES], int64_t lost)
{
    const uint64_t quiet = l->quiet_ns != 0 ? l->quiet_ns : ICO_LEAD_QUIET_NS;
    int soon = 0;
    int64_t lost_now;
    int i;

    for (i = 0; i < ICO_LEAD_SIZES; i++) {
        if (l->window == 0 || over[i] != l->seen[i]) {
            l->seen[i] = over[i];
            l->since[i] = now;
        }
    }
    if (l->window == 0) {
        l->window = now;
        l->lost_at = lost;
        memcpy(l->at, over, sizeof l->at);
        return l->size;
    }
    for (i = 0; i < l->size && !soon; i++) {
        if (now - l->since[i] >= quiet) {
            l->lowered = 1;
            return i;
        }
        /* a shorter one is nearly due: one open, not two */
        soon = now - l->since[i] >= quiet / 4 * 3;
    }
    if (now - l->window < ICO_LEAD_WINDOW_NS) {
        return l->size;
    }
    if (over[l->size] - l->at[l->size] < ICO_LEAD_DRY) {
        l->strikes = 0;
    } else if (++l->strikes == 1) {
        memcpy(l->before, l->at, sizeof l->before);
    }
    lost_now = lost - l->lost_at;
    l->window = now;
    l->lost_at = lost;
    memcpy(l->at, over, sizeof l->at);
    if (l->strikes < 2 || l->off) {
        return l->size;
    }
    l->strikes = 0;
    if (l->size == ICO_LEAD_SIZES - 1) {
        if (lost_now < l->lost_own * 3 / 4) {
            return l->size;
        }
        l->off = 1;
        return 0;
    }
    if (l->size == 0) {
        l->lost_own = lost_now;
    }
    if (l->lowered) {
        l->lowered = 0;
        l->quiet_ns = quiet < 8u * ICO_LEAD_QUIET_NS ? 2u * quiet : quiet;
    }
    for (i = l->size + 1; i < ICO_LEAD_SIZES - 1; i++) {
        if (over[i] - l->before[i] <= 1) {
            break;
        }
    }
    return i;
}
