/* rd_perf_split.c: the 10 s block's split lines (rd_perf_split.h). */
#include "rd_perf_split.h"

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

void rd_perf_split_reset(RdPerfSplit *s)
{
    memset(s, 0, sizeof(*s));
}

void rd_perf_split_record(RdPerfSplit *s, const RdPerfRecord *r)
{
    if (!r->gpuValid || !r->gpuStageValid) {
        return;
    }
    s->stageN++;
    if (r->gpuStageLeadNs > 0) {
        s->stageBefore++;
        s->stageLeadMs += (double)r->gpuStageLeadNs / 1e6;
    }
}

static void storeAdd(RdPerfSplit *s, const RdPerfPass *p, RdPerfSplitLabel label)
{
    const double c = (double)p->colorStoreKB, d = (double)p->depthStoreKB;
    s->colorKB += c;
    s->depthKB += d;
    if (c <= 0.0 && d <= 0.0) {
        return;
    }
    char name[sizeof(s->store[0].label)];
    if (label == NULL || label(p, name, sizeof name) <= 0) {
        snprintf(name, sizeof name, "piece");
    }
    for (uint32_t i = 0; i < s->storeN; i++) {
        RdPerfSplitStore *e = &s->store[i];
        if (e->target == p->target && strcmp(e->label, name) == 0) {
            e->colorKB += c;
            e->depthKB += d;
            return;
        }
    }
    if (s->storeN < RD_PERF_SPLIT_STORES) {
        RdPerfSplitStore *e = &s->store[s->storeN++];
        memcpy(e->label, name, sizeof e->label);
        e->target = p->target;
        e->colorKB = c;
        e->depthKB = d;
    }
}

void rd_perf_split_pieces(RdPerfSplit *s, const RdPerfPass *p, uint32_t n, RdPerfSplitLabel label)
{
    if (n == 0) {
        return;
    }
    s->timed++;
    bool levels = false;
    for (uint32_t i = 0; i < n; i++) {
        storeAdd(s, &p[i], label);
        const int k = (int)p[i].target - (int)RD_TARGET_SHADOW0;
        if (p[i].kind != RD_PERF_PASS_RENDER || k < 0 || k >= RD_PERF_SPLIT_LEVELS ||
            (p[i].sub != RD_PERF_SUB_SR_STEP && p[i].sub != RD_PERF_SUB_SR_TENT)) {
            continue;
        }
        levels = true;
        s->srPasses += 1.0;
        if (p[i].gpuUs >= 0.0f) {
            /* (a stamp missing: -1, no time; the pass still counted) */
            s->srMs[k][p[i].sub == RD_PERF_SUB_SR_TENT ? 1 : 0] += (double)p[i].gpuUs / 1000.0;
        }
    }
    s->srTimed += levels ? 1u : 0u;
}

int rd_perf_split_stage_text(const RdPerfSplit *s, char *buf, size_t n)
{
    Out o = outOf(buf, n);
    if (s->stageN == 0) {
        return 0;
    }
    put(&o,
        "VU pre-pass: the record of %u of %u replays ended before the one before ended (its end "
        "stamped at the compute stage",
        s->stageBefore, s->stageN);
    if (s->stageBefore > 0) {
        put(&o, ", by %.2f ms on average where it did", s->stageLeadMs / (double)s->stageBefore);
    }
    put(&o, "; a driver that writes that stamp at the pipeline's end reads 0 of %u)", s->stageN);
    return o.total;
}

int rd_perf_split_shadow_text(const RdPerfSplit *s, char *buf, size_t n)
{
    Out o = outOf(buf, n);
    if (s->srTimed == 0 || s->timed == 0) {
        return 0;
    }
    static const char *const kLevel[RD_PERF_SPLIT_LEVELS] = {"SHADOW0", "SHADOW1", "SHADOW2"};
    const double t = (double)s->timed;
    double all = 0.0;
    put(&o,
        "shadow levels a picture (%u timed replays, %u with the levels; GPU ms, each pass timed "
        "apart): ",
        s->timed, s->srTimed);
    for (int k = 0; k < RD_PERF_SPLIT_LEVELS; k++) {
        put(&o, "%s%s step %.2f ms, tent %.2f ms", k ? "; " : "", kLevel[k], s->srMs[k][0] / t,
            s->srMs[k][1] / t);
        all += s->srMs[k][0] + s->srMs[k][1];
    }
    put(&o, "; all %.2f ms in %.1f passes", all / t, s->srPasses / t);
    return o.total;
}

int rd_perf_split_store_text(const RdPerfSplit *s, RdPerfSplitName name, char *buf, size_t n)
{
    Out o = outOf(buf, n);
    if (s->timed == 0) {
        return 0;
    }
    const double t = (double)s->timed * 1024.0; /* KB a block into MB a picture */
    uint32_t order[RD_PERF_SPLIT_STORES];
    for (uint32_t i = 0; i < s->storeN; i++) {
        /* the largest first; equal ones as they came */
        const double v = s->store[i].colorKB + s->store[i].depthKB;
        uint32_t j = i;
        while (j > 0 && s->store[order[j - 1]].colorKB + s->store[order[j - 1]].depthKB < v) {
            order[j] = order[j - 1];
            j--;
        }
        order[j] = i;
    }
    put(&o,
        "stores a picture by target (%u timed replays; MB of colour/depth each piece's render "
        "passes stored, by its class and colour target, the largest first): ",
        s->timed);
    const uint32_t shown =
        s->storeN < RD_PERF_SPLIT_STORE_TOP ? s->storeN : RD_PERF_SPLIT_STORE_TOP;
    for (uint32_t i = 0; i < shown; i++) {
        const RdPerfSplitStore *e = &s->store[order[i]];
        const char *tn = name != NULL ? name(e->target) : NULL;
        if (e->target == RD_PERF_TARGET_NONE || tn == NULL) {
            put(&o, "%s%s %.1f/%.1f", i ? ", " : "", e->label, e->colorKB / t, e->depthKB / t);
        } else {
            put(&o, "%s%s %s %.1f/%.1f", i ? ", " : "", e->label, tn, e->colorKB / t,
                e->depthKB / t);
        }
    }
    if (shown == 0) {
        put(&o, "none");
    }
    put(&o, " (%u of %u%s; all %.1f/%.1f MB)", shown, s->storeN,
        s->storeN >= RD_PERF_SPLIT_STORES ? " kept, more summed in the whole" : "", s->colorKB / t,
        s->depthKB / t);
    return o.total;
}
