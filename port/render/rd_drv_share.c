/* rd_drv_share.c: the driver's recording time on the render thread
 * (rd_drv_share.h). */
#include "rd_drv_share.h"

#include <stdio.h>
#include <string.h>

/* the kinds' words, in RHI_DRV_* order */
static const char *const s_kind[RHI_DRV_KINDS] = {
    "draws", "pipeline binds", "descriptor sets", "state", "passes", "barriers", "copies", "other",
};

/* the block's sums: added by the render thread (rd__drv_note), taken and
   cleared by the log thread (rd__drv_block); each word on its own atomically
   (a picture's calls and time may fall in two blocks, never lost) */
static RdDrvSums s_block;

/* a count's change; a count below its earlier read is a new device's (the
   counts start at 0 at each rhi_init): all of it is new */
static uint64_t since(uint64_t now, uint64_t base)
{
    return now >= base ? now - base : now;
}

void rd_drv_sums_of(RdDrvSums *out, const RhiStats *now, const RhiStats *base)
{
    memset(out, 0, sizeof(*out));
    for (int k = 0; k < RHI_DRV_KINDS; k++) {
        out->ns[k] = since(now->driverNs[k], base->driverNs[k]);
        out->calls[k] = since(now->driverCalls[k], base->driverCalls[k]);
    }
    out->frames = since(now->driverFrames, base->driverFrames);
    out->seen = since(now->driverFramesSeen, base->driverFramesSeen);
    out->timerNs = since(now->driverTimerNs, base->driverTimerNs);
    out->timerSpans = since(now->driverTimerSpans, base->driverTimerSpans);
}

static void put(size_t n, size_t *at, int k)
{
    if (k > 0) {
        *at += (size_t)k < n - *at ? (size_t)k : n - *at - 1u;
    }
}

size_t rd_drv_words(char *out, size_t n, const RdDrvSums *s)
{
    if (n == 0u) {
        return 0;
    }
    out[0] = '\0';
    if (s->seen == 0u) {
        return 0;
    }
    size_t at = 0;
    if (s->frames == 0u) {
        put(n, &at,
            snprintf(out, n,
                     "the driver's recording on the render thread: none of the %llu "
                     "pictures timed",
                     (unsigned long long)s->seen));
        return at;
    }
    /* the timer's own cost a call: what two clock reads back to back took */
    const double timer = s->timerSpans ? (double)s->timerNs / (double)s->timerSpans : 0.0;
    const double f = (double)s->frames;
    double ms[RHI_DRV_KINDS], allMs = 0.0;
    uint64_t calls = 0;
    for (int k = 0; k < RHI_DRV_KINDS; k++) {
        const double ns = (double)s->ns[k] - timer * (double)s->calls[k];
        ms[k] = ns > 0.0 ? ns / f / 1e6 : 0.0;
        allMs += ms[k];
        calls += s->calls[k];
    }
    const double perCall = calls ? allMs * f * 1e3 / (double)calls : 0.0;
    put(n, &at,
        snprintf(out + at, n - at,
                 "the driver's recording on the render thread %.2f ms a picture (timed on %llu of "
                 "%llu pictures; %.0f calls a picture, %.2f us a call, the timer's own %.2f us a "
                 "call taken off):",
                 allMs, (unsigned long long)s->frames, (unsigned long long)s->seen,
                 (double)calls / f, perCall, timer / 1e3));
    bool first = true;
    for (int k = 0; k < RHI_DRV_KINDS && at + 1u < n; k++) {
        if (!s->calls[k]) {
            continue;
        }
        put(n, &at,
            snprintf(out + at, n - at, "%s %s %.2f (%.0f%s)", first ? "" : ",", s_kind[k], ms[k],
                     (double)s->calls[k] / f, first ? " calls" : ""));
        first = false;
    }
    put(n, &at,
        snprintf(out + at, n - at,
                 "; what a thread of its own for the driver's recording would take off the "
                 "render thread"));
    return at;
}

void rd__drv_note(const RhiStats *now, const RhiStats *last)
{
    RdDrvSums d;
    rd_drv_sums_of(&d, now, last);
    for (int k = 0; k < RHI_DRV_KINDS; k++) {
        __atomic_add_fetch(&s_block.ns[k], d.ns[k], __ATOMIC_RELAXED);
        __atomic_add_fetch(&s_block.calls[k], d.calls[k], __ATOMIC_RELAXED);
    }
    __atomic_add_fetch(&s_block.frames, d.frames, __ATOMIC_RELAXED);
    __atomic_add_fetch(&s_block.seen, d.seen, __ATOMIC_RELAXED);
    __atomic_add_fetch(&s_block.timerNs, d.timerNs, __ATOMIC_RELAXED);
    __atomic_add_fetch(&s_block.timerSpans, d.timerSpans, __ATOMIC_RELAXED);
}

void rd__drv_block(char *out, size_t n, size_t *at)
{
    RdDrvSums s;
    for (int k = 0; k < RHI_DRV_KINDS; k++) {
        s.ns[k] = __atomic_exchange_n(&s_block.ns[k], 0u, __ATOMIC_RELAXED);
        s.calls[k] = __atomic_exchange_n(&s_block.calls[k], 0u, __ATOMIC_RELAXED);
    }
    s.frames = __atomic_exchange_n(&s_block.frames, 0u, __ATOMIC_RELAXED);
    s.seen = __atomic_exchange_n(&s_block.seen, 0u, __ATOMIC_RELAXED);
    s.timerNs = __atomic_exchange_n(&s_block.timerNs, 0u, __ATOMIC_RELAXED);
    s.timerSpans = __atomic_exchange_n(&s_block.timerSpans, 0u, __ATOMIC_RELAXED);
    if (*at + 3u >= n || s.seen == 0u) {
        return;
    }
    out[*at] = ';';
    out[*at + 1u] = ' ';
    out[*at + 2u] = '\0';
    const size_t k = rd_drv_words(out + *at + 2u, n - *at - 2u, &s);
    if (k == 0u) {
        out[*at] = '\0';
        return;
    }
    *at += 2u + k;
}
