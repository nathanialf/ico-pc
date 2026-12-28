/* rd_zc_judge.c: the zero cut's sprite check timed in play (rd_zc_judge.h).
 * Pure: no GPU, no clock, no renderer state. */
#include "rd_zc_judge.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static void line(RdZcJudge *j, const char *fmt, ...)
{
    if (j->lineN == RD_ZCJ_LINES) { /* the oldest dropped (the renderer drains every replay) */
        j->lineHead = (j->lineHead + 1) % RD_ZCJ_LINES;
        j->lineN--;
    }
    va_list ap;
    va_start(ap, fmt);
    (void)vsnprintf(j->lines[(j->lineHead + j->lineN) % RD_ZCJ_LINES], RD_ZCJ_LINE, fmt, ap);
    va_end(ap);
    j->lineN++;
}

bool rd_zcj_take_line(RdZcJudge *j, char *out, size_t cap)
{
    if (j->lineN == 0 || cap == 0) {
        return false;
    }
    snprintf(out, cap, "%s", j->lines[j->lineHead]);
    j->lineHead = (j->lineHead + 1) % RD_ZCJ_LINES;
    j->lineN--;
    return true;
}

void rd_zcj_init(RdZcJudge *j)
{
    memset(j, 0, sizeof(*j));
    j->stage = -1;
}

static const char *word(bool off)
{
    return off ? "off" : "on";
}

static bool inTable(int32_t stage)
{
    return stage >= 0 && (uint32_t)stage < RD_ZCJ_STAGES;
}

static double zcjMedian(const double *v, uint32_t n)
{
    double s[RD_ZCJ_PAIRS];
    for (uint32_t i = 0; i < n; i++) {
        uint32_t k = i;
        for (; k > 0 && s[k - 1u] > v[i]; k--) {
            s[k] = s[k - 1u];
        }
        s[k] = v[i];
    }
    return n == 0u ? 0.0 : n % 2u ? s[n / 2u] : 0.5 * (s[n / 2u - 1u] + s[n / 2u]);
}

void rd_zcj_break(RdZcJudge *j, const char *why)
{
    j->inMs = 0.0;
    if (!j->t.active) {
        return;
    }
    j->t.active = false;
    line(j,
         "zero cut timed in play, stage %ld: no answer (%s, %u pairs, %u left out): the sprite "
         "check stays %s",
         (long)j->stage, why, (unsigned)j->t.pairs, (unsigned)j->t.dropped, word(j->off));
}

/* the trial's pairs, where they are enough: true, an answer was given */
static void zcjAnswer(RdZcJudge *j)
{
    const uint32_t n = j->t.pairs;
    if (n != RD_ZCJ_EARLY && n < RD_ZCJ_PAIRS) {
        return;
    }
    uint32_t dearer = 0, cheaper = 0;
    for (uint32_t i = 0; i < n; i++) {
        dearer += j->t.d[i] > 0.0;
        cheaper += j->t.d[i] < 0.0;
    }
    const double med = zcjMedian(j->t.d, n);
    const uint32_t need = n == RD_ZCJ_EARLY ? RD_ZCJ_EARLY : RD_ZCJ_FAVOUR;
    uint32_t sure = 0;
    for (uint32_t i = 0; i < n; i++) {
        sure += j->t.sure[i] > 0.0;
    }
    bool off = zcjMedian(j->t.sure, n) > 0.0 && sure >= need, on = med < 0.0 && cheaper >= need;
    const bool unsure = !off && med > 0.0 && dearer >= need; /* dearer, were the waits none */
    /* the GPU's own word, where it is the larger part of the picture */
    uint32_t saves = 0;
    for (uint32_t i = 0; i < n; i++) {
        saves += j->t.g[i] < 0.0;
    }
    const bool leans = j->t.gpuAll > j->t.cpuAll && zcjMedian(j->t.g, n) < 0.0;
    const bool kept = off && leans && saves >= need;
    if (kept) {
        off = false;
        on = true;
    }
    if (n == RD_ZCJ_EARLY && ((!off && !on) || (off && leans))) {
        return; /* the trial goes on */
    }
    const bool was = j->off;
    j->off = off || (was && !on);
    j->t.active = false;
    j->answers++;
    j->at[j->stage].set = 1;
    j->at[j->stage].off = j->off;
    j->at[j->stage].waitMs = RD_ZCJ_AGAIN_MS;
    char end[256];
    if (kept) {
        snprintf(end, sizeof(end),
                 "but the GPU is the limit here and does less with it (%u of %u): the check %s on "
                 "here",
                 (unsigned)saves, (unsigned)n, was ? "is" : "stays");
    } else if (unsure) {
        snprintf(end, sizeof(end),
                 "but the GPU's times hold its waits for the render thread, and without the check "
                 "it may have worked longer than the check cost: not decided, the check stays %s "
                 "here",
                 word(was));
    } else if (!off && !on) {
        snprintf(end, sizeof(end), "no clear difference: the check stays %s here", word(was));
    } else {
        snprintf(end, sizeof(end), "the check %s %s here%s", j->off == was ? "stays" : "is",
                 word(j->off), j->off == was ? "" : " from now on");
    }
    const double k = 1.0 / (double)n;
    line(j,
         "zero cut timed in play, stage %ld: %u pairs%s, lists 4-6 with the sprite check %.2f ms "
         "(render thread %.2f, GPU %.2f), without it %.2f ms (%.2f, %.2f)%s; the median pair %.2f "
         "ms %s with it, %u of %u, %u left out: %s",
         (long)j->stage, (unsigned)n, n == RD_ZCJ_EARLY ? " (all one way)" : "",
         (j->t.cpu[0] + j->t.gpu[0]) * k, j->t.cpu[0] * k, j->t.gpu[0] * k,
         (j->t.cpu[1] + j->t.gpu[1]) * k, j->t.cpu[1] * k, j->t.gpu[1] * k,
         j->t.waits != 0u ? ", the GPU's with its waits for the render thread" : "", fabs(med),
         med > 0.0 ? "dearer" : "cheaper", (unsigned)(med > 0.0 ? dearer : cheaper), (unsigned)n,
         (unsigned)j->t.dropped, end);
}

/* the arms' order (rd_zc_judge.h): the parity of the bits of n */
static bool oddBits(uint32_t n)
{
    bool odd = false;
    for (; n != 0u; n &= n - 1u) {
        odd = !odd;
    }
    return odd;
}

RdZcjTag rd_zcj_begin(RdZcJudge *j, int32_t stage, bool scenery, double nowMs, bool keep,
                      bool ready)
{
    if (stage != j->stage) {
        rd_zcj_break(j, "the stage ended");
        j->stage = stage;
        if (inTable(stage) && j->at[stage].set) {
            j->off = j->at[stage].off != 0u;
        }
    } else if (!scenery) {
        rd_zcj_break(j, "the scenery ended");
    }
    const double step = nowMs - j->lastMs;
    if (scenery && j->scenery && step > 0.0) {
        j->inMs += step;
        if (inTable(stage) && j->at[stage].waitMs > 0.0) {
            j->at[stage].waitMs -= step;
        }
    }
    j->lastMs = nowMs;
    j->scenery = scenery;
    if (j->t.active && j->t.seq >= RD_ZCJ_GIVE_UP) {
        const double in = j->inMs;
        rd_zcj_break(j, "too few pictures could be compared");
        j->inMs = in;
        j->at[stage].waitMs = RD_ZCJ_AGAIN_MS;
    }
    if (!j->t.active && scenery && ready && !keep && inTable(stage) && j->inMs >= RD_ZCJ_START_MS &&
        !(j->at[stage].waitMs > 0.0)) {
        memset(&j->t, 0, sizeof(j->t));
        j->t.active = true;
        j->serial++;
        j->trials++;
    }
    RdZcjTag tag = {0, 0, j->off};
    if (j->t.active && !keep) {
        tag.trial = j->serial;
        tag.seq = j->t.seq++;
        tag.off = oddBits(tag.seq);
    }
    return tag;
}

void rd_zcj_collect(RdZcJudge *j, const RdZcjIn *in)
{
    if (!j->t.active || in->tag.trial != j->serial) {
        return;
    }
    if (in->tag.seq % 2u == 0u) {
        j->t.have = true;
        j->t.haveSeq = in->tag.seq;
        j->t.pend = *in;
        return;
    }
    const RdZcjIn *p = &j->t.pend;
    const bool both = j->t.have && j->t.haveSeq + 1u == in->tag.seq;
    j->t.have = false;
    const double more = p->sprites > in->sprites ? p->sprites : in->sprites;
    if (!both || !p->timed || !in->timed || !(p->sprites > 0.0) || !(in->sprites > 0.0) ||
        p->waits != in->waits || fabs(p->sprites - in->sprites) > RD_ZCJ_WORK_TOL * more) {
        j->t.dropped++;
        return;
    }
    const RdZcjIn *with = in->tag.off ? p : in, *without = in->tag.off ? in : p;
    j->t.g[j->t.pairs] = with->gpuMs - without->gpuMs;
    j->t.cpuAll += with->cpuAllMs + without->cpuAllMs;
    j->t.gpuAll += with->gpuAllMs + without->gpuAllMs;
    const double d = with->cpuMs + with->gpuMs - without->cpuMs - without->gpuMs;
    j->t.sure[j->t.pairs] = in->waits ? with->cpuMs - without->cpuMs - without->gpuMs : d;
    j->t.waits += in->waits;
    j->t.d[j->t.pairs++] = d;
    j->t.cpu[0] += with->cpuMs;
    j->t.gpu[0] += with->gpuMs;
    j->t.cpu[1] += without->cpuMs;
    j->t.gpu[1] += without->gpuMs;
    zcjAnswer(j);
}

void rd_zcj_forget(RdZcJudge *j)
{
    const uint32_t serial = j->serial; /* no record of an earlier renderer is a trial's */
    const bool off = j->lost && j->off;
    rd_zcj_init(j);
    j->serial = serial;
    j->off = off;
}

void rd_zcj_lost(RdZcJudge *j)
{
    rd_zcj_break(j, "the graphics device was lost");
    j->lost = true;
}

/* bit 0 a state at all, 1 off, 3-4 how the arm came about, the
   stage and one, the answers and the trials (16 bits each) */
uint64_t rd_zcj_state(const RdZcJudge *j)
{
    const uint64_t how = j->t.active                                ? 0u
                         : inTable(j->stage) && j->at[j->stage].set ? 1u
                         : j->answers > 0u                          ? 2u
                                                                    : 3u;
    return 1u | (uint64_t)j->off << 1 | how << 3 |
           (uint64_t)((uint32_t)(j->stage + 1) & 0xFFFFu) << 16 |
           (uint64_t)(j->answers & 0xFFFFu) << 32 | (uint64_t)(j->trials & 0xFFFFu) << 48;
}

size_t rd_zcj_state_text(uint64_t v, char *out, size_t cap)
{
    static const char *const kHow[4] = {"being timed", "its answer",
                                        "the last answer, not timed here yet", "not timed yet"};
    if (cap == 0) {
        return 0;
    }
    out[0] = '\0';
    if (v == 0u) {
        return 0;
    }
    const int n = snprintf(
        out, cap, "the sprite check timed in play: %s in stage %d (%s; %u answers of %u trials)",
        word((v & 2u) != 0u), (int)(v >> 16 & 0xFFFFu) - 1, kHow[v >> 3 & 3u],
        (unsigned)(v >> 32 & 0xFFFFu), (unsigned)(v >> 48));
    return n < 0 ? 0u : (size_t)n < cap ? (size_t)n : cap - 1u;
}
