/*
 * port/platform/further_held.c: which rule kept play under the rate its
 * measured times allow (further_held.h).
 */
#include "further_held.h"

#include <stdio.h>

void further_held_note(FurtherHeld *f, FurtherRule rule, uint64_t leftNs)
{
    if ((unsigned)rule < FURTHER_RULES) {
        f->by[rule].steps++;
        f->by[rule].leftNs += leftNs;
    }
}

void further_held_step(FurtherHeld *f, uint64_t periodNs, bool dropped)
{
    f->steps++;
    f->ns += periodNs;
    f->droppedNs += dropped ? periodNs : 0u;
}

void further_held_drop(FurtherHeld *f, PaceDrop why)
{
    if ((unsigned)why < PACE_DROPS) {
        f->drops[why]++;
    }
}

size_t further_held_text(const FurtherHeld *f, double shownFps, double expectFps,
                         const char *lastDrop, uint64_t sinceNs, char *out, size_t cap)
{
    static const char *const names[FURTHER_RULES] = {
        "the present allowance", "the step rule", "the picture before not done by the step's end",
        "the slow present's guard"};
    const bool under = expectFps > 0.0 && shownFps * 10.0 < expectFps * 9.0;
    unsigned most = 0;

    if (cap != 0) {
        out[0] = '\0';
    }
    if (f->steps == 0 || (!under && f->droppedNs == 0)) {
        return 0;
    }
    for (unsigned i = 1; i < FURTHER_RULES; i++) {
        most = f->by[i].steps > f->by[most].steps ? i : most;
    }
    char times[96];

    if (expectFps > 0.0) {
        snprintf(times, sizeof times, "%.1f a second shown where the times allow %.1f (%.1f under)",
                 shownFps, expectFps, expectFps > shownFps ? expectFps - shownFps : 0.0);
    } else {
        snprintf(times, sizeof times, "%.1f a second shown, the pictures not timed", shownFps);
    }
    /* the drops by what decided them, and the last one's numbers */
    char drops[256] = "", last[480] = "";
    unsigned count = 0, at = 0;

    for (unsigned i = 0; i < PACE_DROPS; i++) {
        count += f->drops[i];
    }
    if (count != 0) {
        at = (unsigned)snprintf(drops, sizeof drops, "; %u drops:", count);
        for (unsigned i = 0, k = 0; i < PACE_DROPS && at < sizeof drops; i++) {
            if (f->drops[i] != 0) {
                at += (unsigned)snprintf(drops + at, sizeof drops - at, "%s %u by %s",
                                         k++ != 0 ? "," : "", f->drops[i],
                                         pace_drop_name((PaceDrop)i));
            }
        }
    }
    if (lastDrop != NULL && (f->droppedNs != 0 || count != 0)) {
        snprintf(last, sizeof last, "; the last drop, %.1f s before, %s", (double)sinceNs / 1e9,
                 lastDrop);
    }
    const int n = snprintf(
        out, cap,
        "held under the times: %s over %.1f s; the present allowance was dropped for %.1f s of it "
        "(%.0f %%); "
        "steps with no picture: %u by %s (%.2f s left in them), %u by %s (%.2f s), %u with %s "
        "(%.2f s), %u by %s (%.2f s); most by %s%s%s",
        times, (double)f->ns / 1e9, (double)f->droppedNs / 1e9,
        100.0 * (double)f->droppedNs / (double)f->ns, f->by[0].steps, names[0],
        (double)f->by[0].leftNs / 1e9, f->by[1].steps, names[1], (double)f->by[1].leftNs / 1e9,
        f->by[2].steps, names[2], (double)f->by[2].leftNs / 1e9, f->by[3].steps, names[3],
        (double)f->by[3].leftNs / 1e9, f->by[most].steps != 0 ? names[most] : "none of them", drops,
        last);

    if (n < 0 || (size_t)n >= cap) {
        if (cap != 0) {
            out[0] = '\0';
        }
        return 0;
    }
    return (size_t)n;
}
