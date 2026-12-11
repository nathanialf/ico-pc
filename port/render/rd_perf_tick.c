/* rd_perf_tick.c: the 10 s block's tick split line (rd_perf_tick.h). */
#include "rd_perf_tick.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

typedef struct Out {
    char *buf;
    size_t n, at;
    int total;
} Out;

static void put(Out *o, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    char *dst = o->at < o->n ? o->buf + o->at : NULL;
    const int k = vsnprintf(dst, dst != NULL ? o->n - o->at : 0, fmt, ap);
    va_end(ap);
    if (k > 0) {
        o->total += k;
        o->at += (size_t)k;
    }
}

static Out outOf(char *buf, size_t n)
{
    Out o = {buf, n, 0, 0};
    if (buf != NULL && n > 0) {
        buf[0] = '\0';
    }
    return o;
}

static void binAdd(uint32_t *hist, double ms)
{
    /* a time on a bin's edge in decimal (20.0 ms) in its own bin, not the
       one below by the division's rounding */
    const double b = ms > 0.0 ? ms / RD_PERF_TICK_BIN_MS + 1e-6 : 0.0;
    const int i = b >= (double)(RD_PERF_TICK_BINS - 1) ? RD_PERF_TICK_BINS - 1 : (int)b;
    hist[i]++;
}

/* the bins' median: the middle of the bin holding it */
static double binMedian(const uint32_t *hist)
{
    uint64_t all = 0;
    for (int i = 0; i < RD_PERF_TICK_BINS; i++) {
        all += hist[i];
    }
    uint64_t at = 0;
    for (int i = 0; all != 0 && i < RD_PERF_TICK_BINS; i++) {
        at += hist[i];
        if (2u * at >= all) {
            return ((double)i + 0.5) * RD_PERF_TICK_BIN_MS;
        }
    }
    return 0.0;
}

void rd_perf_tick_reset(RdPerfTick *t)
{
    memset(t, 0, sizeof(*t));
    t->prevSide = -1;
}

void rd_perf_tick_add(RdPerfTick *t, const RdPerfRecord *r)
{
    if (!r->presented) {
        return;
    }
    const int side = r->keep || r->alpha < 0.0f ? -1
                     : r->firstOfTick           ? RD_PERF_TICK_FIRST
                                                : RD_PERF_TICK_BETWEEN;
    /* the picture before's time: up to this picture's start */
    if (t->havePrev && t->prevSide >= 0) {
        const double dt = r->startMs - t->prevStartMs;
        if (dt > 0.0 && dt <= RD_PERF_TICK_GAP_MS) {
            RdPerfTickSide *p = &t->side[t->prevSide];
            p->picN++;
            p->picMs += dt;
            binAdd(p->picHist, dt);
        }
    }
    t->havePrev = true;
    t->prevSide = side;
    t->prevStartMs = r->startMs;
    if (side < 0) {
        t->other++;
        return;
    }
    RdPerfTickSide *s = &t->side[side];
    s->n++;
    if (side == RD_PERF_TICK_BETWEEN) {
        t->tweenShadow += (r->tweenPrice & RD_TWEEN_TOOK_SHADOW) != 0u;
        t->tweenWarp += (r->tweenPrice & RD_TWEEN_TOOK_WARP) != 0u;
        t->tweenHold += (r->tweenPrice & RD_TWEEN_TOOK_HOLD) != 0u;
    } else {
        t->tweenTake += (r->tweenPrice & RD_TWEEN_TOOK_TAKE) != 0u;
    }
    if (r->gpuValid) {
        double work = r->gpuMs - r->gpuDisplayWaitMs;
        work = work > 0.0 ? work : 0.0;
        s->gpuN++;
        s->workMs += work;
        binAdd(s->workHist, work);
    }
}

static void tweenText(Out *o, const RdPerfTick *t); /* at the file's end */

static void sideText(Out *o, const RdPerfTickSide *s, const char *what)
{
    put(o, "%s %u (", what, s->n);
    if (s->gpuN > 0) {
        put(o, "GPU work %.1f ms a picture, median %.2f ms, %u timed; ", s->workMs / s->gpuN,
            binMedian(s->workHist), s->gpuN);
    } else {
        put(o, "GPU work not timed; ");
    }
    if (s->picN > 0) {
        put(o, "picture time %.1f ms, median %.2f ms, %u with one)", s->picMs / s->picN,
            binMedian(s->picHist), s->picN);
    } else {
        put(o, "no picture time)");
    }
}

int rd_perf_tick_text(const RdPerfTick *t, const char *scene, char *buf, size_t n)
{
    Out o = outOf(buf, n);
    if (t->side[RD_PERF_TICK_FIRST].n + t->side[RD_PERF_TICK_BETWEEN].n == 0) {
        return 0;
    }
    put(&o, "perf ticks: %s: ", scene != NULL ? scene : "-");
    sideText(&o, &t->side[RD_PERF_TICK_FIRST], "a tick's first pictures");
    sideText(&o, &t->side[RD_PERF_TICK_BETWEEN], ", the pictures between ticks");
    put(&o,
        "; %u shown with no alpha (keep frames, a tick's picture with none between) left out; "
        "GPU work: the GPU span less the display wait (the scene line's G); picture time: from "
        "the picture's replay start to the next shown picture's",
        t->other);
    tweenText(&o, t);
    return o.total;
}

/* the bins' q-th fraction (0..1): the middle of the bin holding it */
static double binAt(const uint32_t *hist, double q)
{
    uint64_t all = 0;
    for (int i = 0; i < RD_PERF_TICK_BINS; i++) {
        all += hist[i];
    }
    uint64_t at = 0;
    for (int i = 0; all != 0 && i < RD_PERF_TICK_BINS; i++) {
        at += hist[i];
        if ((double)at >= q * (double)all) {
            return ((double)i + 0.5) * RD_PERF_TICK_BIN_MS;
        }
    }
    return 0.0;
}

static void spreadText(Out *o, const RdPerfTickSide *s, const char *what)
{
    if (s->picN > 0) {
        put(o, "%s 10th percentile %.2f ms, 90th %.2f ms", what, binAt(s->picHist, 0.1),
            binAt(s->picHist, 0.9));
    } else {
        put(o, "%s none", what);
    }
}

static void tweenText(Out *o, const RdPerfTick *t)
{
    if (t->tweenShadow + t->tweenWarp + t->tweenHold + t->tweenTake == 0) {
        return;
    }
    put(o,
        "; the pricing forms between ticks: %u of the pictures between ticks without list 3's "
        "shadow window, %u drawn as the stub, %u with the tick's shadow levels held; %u of a "
        "tick's first pictures took the stub's copy; picture time spread: ",
        t->tweenShadow, t->tweenWarp, t->tweenHold, t->tweenTake);
    spreadText(o, &t->side[RD_PERF_TICK_FIRST], "a tick's first pictures");
    spreadText(o, &t->side[RD_PERF_TICK_BETWEEN], "; the pictures between ticks");
}
