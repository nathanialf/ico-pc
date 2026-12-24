/* start_change.c: when a display change shows its progress screen
 * (start_change.h). */
#include "start_change.h"

#include <stdio.h>
#include <string.h>

#include "start_screen.h" /* START_DRAW_EVERY_MS */

static double ms_between(uint64_t from, uint64_t to)
{
    return to > from ? (double)(to - from) / 1e6 : 0.0;
}

void start_change_open(StartChange *c, uint64_t nowNs, double expectMs, int known, int now,
                       int resized)
{
    memset(c, 0, sizeof(*c));
    c->openNs = nowNs;
    c->expectMs = expectMs;
    c->known = known;
    c->now = now;
    c->resized = resized;
}

int start_change_due(const StartChange *c, uint32_t done, uint32_t total, uint64_t nowNs)
{
    const double ms = ms_between(c->openNs, nowNs);

    if (total == 0 || done >= total) {
        return 0;
    }
    if (c->draws > 0) {
        return ms_between(c->lastNs, nowNs) >= START_DRAW_EVERY_MS;
    }
    if (c->now) {
        return 1; /* a resize too: the next call may come seconds later */
    }
    if (c->resized) {
        return ms >= START_CHANGE_LATE_MS;
    }
    if (c->expectMs >= START_CHANGE_LONG_MS || ms >= START_CHANGE_LATE_MS) {
        return 1;
    }
    /* the steps left at the pace of the ones done */
    return done > 0 && ms >= START_CHANGE_JUDGE_MS &&
           ms * (double)(total - done) / (double)done >= START_CHANGE_LONG_MS;
}

void start_change_drawn(StartChange *c, uint64_t nowNs)
{
    if (c->draws++ == 0) {
        c->shownNs = nowNs;
    }
    c->lastNs = nowNs;
}

uint64_t start_change_hold_ns(const StartChange *c, uint64_t nowNs)
{
    const double up = ms_between(c->shownNs, nowNs);

    return c->draws > 0 && up < START_CHANGE_READ_MS ? (uint64_t)((START_CHANGE_READ_MS - up) * 1e6)
                                                     : 0;
}

void start_change_text(const StartChange *c, uint64_t nowNs, char *out, unsigned cap)
{
    char why[128];

    if (c->known) {
        snprintf(why, sizeof(why), "made before in this run, expected quick");
    } else if (c->expectMs > 0.0) {
        snprintf(why, sizeof(why), "expected %.0f ms", c->expectMs);
    } else {
        snprintf(why, sizeof(why), "nothing measured to expect a time from");
    }
    if (c->resized) {
        const size_t n = strlen(why);

        snprintf(why + n, sizeof(why) - n, "; for a window's new size");
    }
    if (c->draws == 0) {
        snprintf(out, cap, "no progress screen: %.0f ms (%s)", ms_between(c->openNs, nowNs), why);
        return;
    }
    snprintf(out, cap,
             "the progress screen first drawn %.0f ms after the change's first step, removed after "
             "%.0f ms on screen, %d times drawn, %.0f ms of it to be read (%s)",
             ms_between(c->openNs, c->shownNs), ms_between(c->shownNs, nowNs), c->draws, c->heldMs,
             why);
}
