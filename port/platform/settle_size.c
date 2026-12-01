/* settle_size.c: when the window's size at start is settled (settle_size.h). */
#include "settle_size.h"

int settle_size_step(SettleSize *s, uint64_t nowMs, int w, int h, int dw, int dh)
{
    if (!s->started) {
        s->started = 1;
        s->firstW = s->w = w;
        s->firstH = s->h = h;
        s->firstMs = s->sinceMs = nowMs;
    } else if (w != s->w || h != s->h) {
        s->w = w;
        s->h = h;
        s->sinceMs = nowMs;
        s->changes++;
    }
    s->reads++;
    if (w > 0 && h > 0 && dw > 0 && dh > 0 && ((w == dw && h == dh) || (w == dh && h == dw))) {
        return SETTLE_DISPLAY;
    }
    if (w > 0 && h > 0 && nowMs - s->sinceMs >= SETTLE_HOLD_MS) {
        return SETTLE_HELD;
    }
    if (nowMs - s->firstMs >= SETTLE_BOUND_MS) {
        return SETTLE_BOUND;
    }
    return SETTLE_WAIT;
}

const char *settle_size_why(int result)
{
    switch (result) {
    case SETTLE_DISPLAY:
        return "the display's size";
    case SETTLE_HELD:
        return "held 250 ms, not the display's size";
    case SETTLE_BOUND:
        return "still changing at the bound of 1500 ms";
    default:
        return "not settled";
    }
}
