/* resize_settle.c: a window being resized (resize_settle.h). */
#include "resize_settle.h"

#include <stdio.h>
#include <string.h>

static uint64_t since(uint64_t from, uint64_t now)
{
    return now > from ? now - from : 0;
}

void resize_settle_reset(ResizeSettle *r, int w, int h)
{
    memset(r, 0, sizeof(*r));
    r->useW = r->wantW = r->outW = w;
    r->useH = r->wantH = r->outH = h;
}

void resize_settle_event(ResizeSettle *r, int w, int h, uint64_t nowNs)
{
    if (!r->open) {
        r->open = 1;
        r->received = r->outputs = r->layouts = 0;
        r->seriesNs = r->layoutNs = nowNs;
    }
    r->received++;
    r->wantW = w;
    r->wantH = h;
    r->eventNs = nowNs;
}

int resize_settle_output_due(const ResizeSettle *r, uint64_t nowNs)
{
    if (r->wantW == r->outW && r->wantH == r->outH) {
        return 0;
    }
    /* a rebuild that costs little follows every size; a dear one leaves the
       pictures most of the time between two */
    return since(r->outputNs, nowNs) >= r->outputCostNs * (RESIZE_OUTPUT_SHARE - 1u);
}

void resize_settle_output_done(ResizeSettle *r, uint64_t startNs, uint64_t endNs)
{
    r->outW = r->wantW;
    r->outH = r->wantH;
    r->outputNs = endNs;
    r->outputCostNs = since(startNs, endNs);
    r->outputs++;
}

int resize_settle_layout_due(const ResizeSettle *r, uint64_t nowNs, double changeMs)
{
    uint64_t follow = RESIZE_FOLLOW_MS * 1000000ull;
    const uint64_t dear =
        changeMs > 0.0 ? (uint64_t)(changeMs * 1e6 * (double)RESIZE_FOLLOW_TIMES) : 0;

    if (r->wantW == r->useW && r->wantH == r->useH) {
        return 0;
    }
    if (dear > follow) {
        follow = dear;
    }
    return since(r->eventNs, nowNs) >= RESIZE_QUIET_MS * 1000000ull ||
           since(r->layoutNs, nowNs) >= follow;
}

void resize_settle_layout_done(ResizeSettle *r, uint64_t nowNs)
{
    r->useW = r->wantW;
    r->useH = r->wantH;
    r->layoutNs = nowNs;
    r->layouts++;
}

int resize_settle_over(ResizeSettle *r, uint64_t nowNs, char *out, unsigned cap)
{
    if (!r->open || r->wantW != r->useW || r->wantH != r->useH || r->wantW != r->outW ||
        r->wantH != r->outH || since(r->eventNs, nowNs) < RESIZE_QUIET_MS * 1000000ull) {
        return 0;
    }
    r->open = 0;
    const int n = snprintf(out, cap,
                           "%u sizes received in %.1f s, the last %dx%d: the output made again %u "
                           "times, the picture's own size %u times",
                           r->received, (double)since(r->seriesNs, r->eventNs) / 1e9, r->wantW,
                           r->wantH, r->outputs, r->layouts);
    if (r->held > 0 && n > 0 && (unsigned)n < cap) {
        snprintf(out + n, cap - (unsigned)n,
                 "; the last picture shown again %u times while the border was held", r->held);
    }
    r->held = 0;
    return 1;
}
