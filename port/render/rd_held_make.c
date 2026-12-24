/* rd_held_make.c: pipelines made while the picture is held, the rule
 * (rd_held_make.h) */
#include "rd_held_make.h"

#include <string.h>

bool rd_held_picture(RdHeldMake *h, bool keep, double nowMs, RdHeldMake *ended)
{
    if (keep) {
        if (!h->held) {
            memset(h, 0, sizeof(*h));
            h->held = true;
            h->sinceMs = nowMs;
        }
        return false;
    }
    const bool any = h->held && h->made != 0u;
    if (any) {
        *ended = *h;
    }
    memset(h, 0, sizeof(*h));
    return any;
}

bool rd_held_may(const RdHeldMake *h, double nowMs)
{
    const double held = nowMs - h->sinceMs;
    return h->held && held >= RD_HELD_LEAD_MS && h->spentMs * RD_HELD_SHARE <= held;
}

void rd_held_made(RdHeldMake *h, double ms)
{
    h->made++;
    h->spentMs += ms > 0.0 ? ms : 0.0;
    h->longestMs = ms > h->longestMs ? ms : h->longestMs;
}
