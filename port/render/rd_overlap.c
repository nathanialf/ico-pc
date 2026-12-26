/* rd_overlap.c: the gap in numbers, the pure rule (rd_overlap.h). */
#include "rd_overlap.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* a picture's state at the last read: done, running, not known */
enum { ST_RUNNING = 0, ST_DONE = 1, ST_UNKNOWN = -1 };

static RdOverlapPic *at(RdOverlap *o, uint64_t seq)
{
    if (seq == 0) {
        return NULL;
    }
    RdOverlapPic *p = &o->pic[seq % RD_OV_OPEN];
    return p->seq == seq ? p : NULL;
}

static uint64_t oldest(const RdOverlap *o)
{
    return o->seq >= RD_OV_OPEN ? o->seq - (RD_OV_OPEN - 1) : 1u;
}

void rd_overlap_reset(RdOverlap *o)
{
    memset(o, 0, sizeof(*o));
}

void rd_overlap_block_reset(RdOverlap *o)
{
    memset(&o->b, 0, sizeof(o->b));
}

/* the state the last read gave an open picture (one not ended and not
   read: running, or not known when the read before it failed) */
static int8_t stateOf(const RdOverlapPic *p)
{
    return p->endMs > 0.0 ? (int8_t)ST_DONE : p->state;
}

static void sample(RdOverlapBlock *b, double ms, uint8_t how)
{
    if (ms < 0.0) {
        ms = 0.0;
    }
    if (b->gapN < RD_OV_GAPS) {
        b->gap[b->gapN] = (float)ms;
        b->gapHow[b->gapN] = how;
        b->gapN++;
    }
    if (b->gapAll == 0 || ms < b->gapMinMs) {
        b->gapMinMs = ms;
    }
    b->gapAll++;
    b->gapWait += how == RD_OV_END_WAIT;
}

/* p into the block: its readers ended (or never to be seen) */
static void count(RdOverlap *o, RdOverlapPic *p)
{
    RdOverlapBlock *b = &o->b;
    p->done = true;
    b->pictures++;
    b->recRunning +=
        p->n.beforeAtRecord == RD_OV_BEFORE_RUNNING || p->n.beforeAtRecord == RD_OV_BEFORE_QUEUED;
    b->recQueued += p->n.beforeAtRecord == RD_OV_BEFORE_QUEUED;
    b->recUnknown += p->n.beforeAtRecord == RD_OV_BEFORE_UNKNOWN;
    b->subRunning += p->beforeAtSubmit == RD_OV_BEFORE_RUNNING;
    b->subUnknown += p->beforeAtSubmit == RD_OV_BEFORE_UNKNOWN;
    if (p->n.inPlace) {
        b->inPlacePics++;
        b->inPlaceBytes += p->n.inPlaceBytes;
    }
    for (int k = 0; k < RD_OV_KINDS; k++) {
        if (p->n.writes[k] == 0) {
            continue;
        }
        b->pics[k]++;
        b->bytes[k] += p->n.bytes[k];
        if (p->reader[k] == 0) {
            continue;
        }
        b->over[k]++;
        b->overBytes[k] += p->n.bytes[k];
        if (k == RD_OV_MESH && p->n.inPlace) {
            b->inPlaceOver++;
            b->inPlaceOverBytes += p->n.inPlaceBytes;
        }
        const RdOverlapPic *r = at(o, p->reader[k]);
        if (r && r->endMs > 0.0) {
            sample(b, r->endMs - p->submitMs, r->endHow);
        }
    }
}

/* every open picture whose readers have all ended counted */
static void settle(RdOverlap *o)
{
    for (uint64_t s = oldest(o); s <= o->seq; s++) {
        RdOverlapPic *p = at(o, s);
        if (!p || p->done) {
            continue;
        }
        bool ready = true;
        for (int k = 0; k < RD_OV_KINDS && ready; k++) {
            const RdOverlapPic *r = at(o, p->reader[k]);
            ready = p->reader[k] == 0 || !r || r->endMs > 0.0;
        }
        if (ready) {
            count(o, p);
        }
    }
}

void rd_overlap_observe(RdOverlap *o, double nowMs, bool blocked, RdOverlapReadFn read, void *user)
{
    RdOverlapPic *ended[RD_OV_OPEN];
    int ne = 0;
    int8_t after = ST_RUNNING; /* the state of the ones after the read stopped */
    bool stopped = false;
    for (uint64_t s = oldest(o); o->seq && s <= o->seq; s++) {
        RdOverlapPic *p = at(o, s);
        if (!p || p->endMs > 0.0) {
            continue;
        }
        if (stopped) {
            p->state = after;
            continue;
        }
        if (p->value == 0 && !p->unnumbered) {
            /* its submits not made yet: running (later ones too) */
            p->state = ST_RUNNING;
            stopped = true;
            after = ST_RUNNING;
            continue;
        }
        /* no number to read: not known, never "running" */
        const int r = read && p->value != 0 ? read(p->value, user) : -1;
        if (r == 1) {
            p->endMs = nowMs > 0.0 ? nowMs : 1e-9;
            p->endHow = RD_OV_END_READ;
            p->state = ST_DONE;
            ended[ne++] = p;
            continue;
        }
        p->state = r == 0 ? (int8_t)ST_RUNNING : (int8_t)ST_UNKNOWN;
        after = p->state;
        stopped = true;
    }
    /* the ends counted: the newest one a blocked wait's (its number is what
       the wait waited for), the others bounded by this read */
    for (int i = 0; i < ne; i++) {
        if (blocked && i == ne - 1) {
            ended[i]->endHow = RD_OV_END_WAIT;
            o->b.endsWait++;
        } else {
            o->b.endsRead++;
        }
    }
    settle(o);
}

uint8_t rd_overlap_before(RdOverlap *o, double nowMs, bool queued, RdOverlapReadFn read, void *user)
{
    if (queued) {
        return RD_OV_BEFORE_QUEUED;
    }
    rd_overlap_observe(o, nowMs, false, read, user);
    const RdOverlapPic *p = at(o, o->seq);
    if (!p) {
        return RD_OV_BEFORE_NONE;
    }
    const int8_t st = stateOf(p);
    return st == ST_DONE      ? (uint8_t)RD_OV_BEFORE_DONE
           : st == ST_RUNNING ? (uint8_t)RD_OV_BEFORE_RUNNING
                              : (uint8_t)RD_OV_BEFORE_UNKNOWN;
}

/* the newest earlier picture (before seq) that reads kind k's buffer for
   n's writes, 0 none held */
static uint64_t readerOf(RdOverlap *o, uint64_t seq, int k, const RdOverlapNote *n)
{
    for (uint64_t s = seq; s-- > oldest(o) && s > 0;) {
        const RdOverlapPic *p = at(o, s);
        if (!p) {
            continue;
        }
        const bool reads = k == RD_OV_MESH  ? p->n.arenaReads != 0
                           : k == RD_OV_TEX ? true
                                            : p->n.record != 0 && p->n.slot == n->slot;
        if (reads) {
            return s;
        }
    }
    return 0;
}

void rd_overlap_hand(RdOverlap *o, const RdOverlapNote *n, double nowMs, RdOverlapReadFn read,
                     void *user)
{
    rd_overlap_observe(o, nowMs, false, read, user);
    const RdOverlapPic *prev = at(o, o->seq);
    const uint8_t before = !prev                         ? (uint8_t)RD_OV_BEFORE_NONE
                           : stateOf(prev) == ST_DONE    ? (uint8_t)RD_OV_BEFORE_DONE
                           : stateOf(prev) == ST_RUNNING ? (uint8_t)RD_OV_BEFORE_RUNNING
                                                         : (uint8_t)RD_OV_BEFORE_UNKNOWN;
    const uint64_t seq = o->seq + 1u;
    RdOverlapPic *p = &o->pic[seq % RD_OV_OPEN];
    if (p->seq != 0 && !p->done) {
        count(o, p); /* pushed out before its readers were seen to end */
    }
    if (p->seq != 0 && p->endMs <= 0.0) {
        o->b.endsUnseen++;
    }
    memset(p, 0, sizeof(*p));
    p->n = *n;
    p->seq = seq;
    p->submitMs = nowMs;
    p->beforeAtSubmit = before;
    for (int k = 0; k < RD_OV_KINDS; k++) {
        if (n->writes[k] == 0) {
            continue;
        }
        const uint64_t r = readerOf(o, seq, k, n);
        const RdOverlapPic *rp = at(o, r);
        if (rp && stateOf(rp) == ST_RUNNING) {
            p->reader[k] = r;
        }
    }
    p->state = ST_RUNNING;
    o->seq = seq;
}

void rd_overlap_kept(RdOverlap *o, uint64_t value)
{
    RdOverlapPic *p = at(o, o->seq);
    if (p && p->value == 0) {
        p->value = value;
        p->unnumbered = value == 0;
    }
}

const RdOverlapPic *rd_overlap_newest(const RdOverlap *o)
{
    const RdOverlapPic *p = &o->pic[o->seq % RD_OV_OPEN];
    return o->seq && p->seq == o->seq ? p : NULL;
}

static int cmpFloat(const void *a, const void *b)
{
    const float x = *(const float *)a, y = *(const float *)b;
    return x < y ? -1 : x > y ? 1 : 0;
}

bool rd_overlap_gap_stats(const RdOverlapBlock *b, double *minMs, double *medianMs)
{
    if (b->gapN == 0) {
        return false;
    }
    float v[RD_OV_GAPS];
    memcpy(v, b->gap, sizeof(float) * b->gapN);
    qsort(v, b->gapN, sizeof(float), cmpFloat);
    *minMs = b->gapMinMs;
    *medianMs = b->gapN % 2u ? (double)v[b->gapN / 2u]
                             : ((double)v[b->gapN / 2u - 1u] + (double)v[b->gapN / 2u]) / 2.0;
    return true;
}

int rd_overlap_text(const RdOverlapBlock *b, char *out, size_t size)
{
    if (b->pictures == 0) {
        if (size) {
            out[0] = '\0';
        }
        return 0;
    }
    if (b->subRunning == 0 && b->endsWait == 0 && b->endsRead == 0 &&
        b->subUnknown + b->recUnknown > 0) {
        return snprintf(out, size,
                        "the gap in numbers: not known (%u pictures; the backend cannot read a "
                        "submission's end without waiting for it)",
                        b->pictures);
    }
    int n = snprintf(out, size,
                     "the gap in numbers (%u pictures; the CPU's monotonic clock: each picture's "
                     "first submit call against the end of the picture before as the CPU saw it, "
                     "by the frame slot's wait that blocked until it in %u, by the first counter "
                     "read that found it done in %u (a bound: at most that read late), not seen "
                     "in %u): recorded while the picture before was unfinished %u (of them %u not "
                     "yet handed to the GPU), submitted while it was unfinished %u",
                     b->pictures, b->endsWait, b->endsRead, b->endsUnseen, b->recRunning,
                     b->recQueued, b->subRunning);
    if (n >= 0 && (size_t)n < size && b->subUnknown + b->recUnknown > 0) {
        n += snprintf(out + n, size - (size_t)n, " (not known at %u hand-overs, %u records)",
                      b->subUnknown, b->recUnknown);
    }
    if (n >= 0 && (size_t)n < size) {
        n += snprintf(out + n, size - (size_t)n,
                      "; written while an earlier picture that reads the same buffer was "
                      "unfinished: mesh ranges again %u of %u pictures (%llu of %llu KB), "
                      "textures in place %u of %u (%llu of %llu KB), the VU record %u of %u",
                      b->over[RD_OV_MESH], b->pics[RD_OV_MESH],
                      (unsigned long long)(b->overBytes[RD_OV_MESH] / 1024u),
                      (unsigned long long)(b->bytes[RD_OV_MESH] / 1024u), b->over[RD_OV_TEX],
                      b->pics[RD_OV_TEX], (unsigned long long)(b->overBytes[RD_OV_TEX] / 1024u),
                      (unsigned long long)(b->bytes[RD_OV_TEX] / 1024u), b->over[RD_OV_REC],
                      b->pics[RD_OV_REC]);
    }
    double lo = 0.0, med = 0.0;
    if (n >= 0 && (size_t)n < size) {
        if (rd_overlap_gap_stats(b, &lo, &med)) {
            n += snprintf(out + n, size - (size_t)n,
                          "; from such a write's submission to that picture's end: shortest "
                          "%.2f ms, median %.2f ms (%u writes, %u of them against an end seen by "
                          "a blocked wait)",
                          lo, med, b->gapAll, b->gapWait);
        } else {
            n += snprintf(out + n, size - (size_t)n,
                          "; from such a write's submission to that picture's end: no such "
                          "write with its reader's end seen");
        }
    }
    if (n >= 0 && (size_t)n < size) {
        n += snprintf(out + n, size - (size_t)n,
                      "; mesh ranges written again in place while an earlier picture that may "
                      "read them through the vertex stage was unfinished %u of %u pictures "
                      "(%llu of %llu KB)",
                      b->inPlaceOver, b->inPlacePics,
                      (unsigned long long)(b->inPlaceOverBytes / 1024u),
                      (unsigned long long)(b->inPlaceBytes / 1024u));
    }
    return n;
}
