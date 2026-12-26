/* rd_pp_judge.c: the VU pre-pass timed in play (rd_pp_judge.h).  Pure: no
 * GPU, no clock, no renderer state. */
#include "rd_pp_judge.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static void line(RdPpJudge *j, const char *fmt, ...)
{
    if (j->lineN == RD_PP_LINES) { /* the oldest dropped (the renderer drains every replay) */
        j->lineHead = (j->lineHead + 1) % RD_PP_LINES;
        j->lineN--;
    }
    va_list ap;
    va_start(ap, fmt);
    (void)vsnprintf(j->lines[(j->lineHead + j->lineN) % RD_PP_LINES], RD_PP_LINE, fmt, ap);
    va_end(ap);
    j->lineN++;
}

bool rd_pp_take_line(RdPpJudge *j, char *out, size_t cap)
{
    if (j->lineN == 0 || cap == 0) {
        return false;
    }
    snprintf(out, cap, "%s", j->lines[j->lineHead]);
    j->lineHead = (j->lineHead + 1) % RD_PP_LINES;
    j->lineN--;
    return true;
}

void rd_pp_init(RdPpJudge *j, bool startOff)
{
    memset(j, 0, sizeof(*j));
    j->off = j->startOff = startOff;
    j->stage = j->from = -1;
}

double rd_pp_cost(double gpuMs, double cpuMs)
{
    return gpuMs > cpuMs ? gpuMs : cpuMs;
}

bool rd_pp_wanted(bool prepassOn, bool virtualDevice, bool forced)
{
    return prepassOn && virtualDevice && !forced;
}

bool rd_pp_title_scene(bool menu, int stage, int titleStage)
{
    return !menu && stage >= 0 && stage == titleStage;
}

/* a span's form by its place: with, without, without, with */
static bool spanOff(uint32_t span)
{
    return span % 4u == 1u || span % 4u == 2u;
}

static const char *word(bool off)
{
    return off ? "off" : "on";
}

static double medianOf(const double *v, uint32_t n)
{
    double s[RD_PP_PAIRS];
    for (uint32_t i = 0; i < n; i++) {
        uint32_t k = i;
        for (; k > 0 && s[k - 1u] > v[i]; k--) {
            s[k] = s[k - 1u];
        }
        s[k] = v[i];
    }
    return n == 0u ? 0.0 : n % 2u ? s[n / 2u] : 0.5 * (s[n / 2u - 1u] + s[n / 2u]);
}

static int memFind(const RdPpJudge *j, int32_t stage)
{
    for (int i = 0; i < j->nMem; i++) {
        if (j->mem[i].stage == stage) {
            return i;
        }
    }
    return -1;
}

/* the stage was timed: not again, the form in force its own */
static void memPut(RdPpJudge *j, int32_t stage, bool answered)
{
    if (j->nMem < RD_PP_STAGES && memFind(j, stage) < 0) {
        j->mem[j->nMem].stage = stage;
        j->mem[j->nMem].answered = answered;
        j->mem[j->nMem++].off = j->off;
    }
}

static void capCheck(RdPpJudge *j)
{
    if (j->trials >= RD_PP_TRIALS && !j->capSaid) {
        j->capSaid = true;
        line(
            j,
            "VU pre-pass timed in play: %u times, the most a renderer: a stage not timed keeps the "
            "last answer (%s)",
            (unsigned)RD_PP_TRIALS, word(j->off));
    }
}

/* a trial may still begin in the stage: not timed yet, nor cut short too often */
static bool stageLeft(const RdPpJudge *j, int32_t stage)
{
    return stage >= 0 && stage < RD_PP_STAGE_IDS && j->cut[stage] < RD_PP_CUTS &&
           memFind(j, stage) < 0;
}

/* the trial ends with no answer.  cut: something outside it ended it, so it is
   one of its stage's RD_PP_CUTS and, for the renderer's first RD_PP_TRIALS cuts,
   not of its RD_PP_TRIALS (a stage's own bound does not hold a run of new
   stages); timed: the stage is not timed again */
static void endUnanswered(RdPpJudge *j, const char *why, bool cut, bool timed)
{
    if (!j->t.active) {
        return;
    }
    line(j,
         "VU pre-pass timed in play, stage %ld: no answer (%s, %u pairs, %u left out): it stays %s",
         (long)j->t.stage, why, (unsigned)j->t.pairs, (unsigned)j->t.dropped, word(j->off));
    j->t.active = false;
    if (cut) {
        j->cut[j->t.stage]++;
        if (j->cuts < RD_PP_TRIALS) {
            j->trials--;
            if (++j->cuts == RD_PP_TRIALS) {
                line(j,
                     "VU pre-pass timed in play: %u trials cut short: from now on one cut short "
                     "counts as one of the renderer's %u",
                     (unsigned)j->cuts, (unsigned)RD_PP_TRIALS);
            }
        }
    }
    if (timed) {
        memPut(j, j->t.stage, false);
    }
    capCheck(j);
}

/* the picture before this one lasted until now: its time to its form's (in a
   trial, but the first of a span, which waits for the other form's) */
static void ratePicture(RdPpJudge *j, double nowMs, const RdPpTag *tag, bool keep)
{
    if (j->rate.open && j->t.active) {
        j->rate.ms[j->rate.off] += nowMs - j->rate.atMs;
        j->rate.n[j->rate.off]++;
    }
    j->rate.open = tag->trial != 0u && tag->seq % RD_PP_SPAN != 0u;
    j->rate.off = tag->off != 0u ? 1 : 0;
    j->rate.atMs = nowMs;
    if (!j->rate.after) {
        return;
    }
    if (nowMs - j->rate.afterMs < RD_PP_RATE_AFTER_MS) {
        j->rate.afterN += keep ? 0u : 1u;
        return;
    }
    j->rate.after = false;
    double r[2];
    for (int k = 0; k < 2; k++) {
        r[k] = j->rate.ms[k] > 0.0 ? j->rate.n[k] * 1000.0 / j->rate.ms[k] : 0.0;
    }
    line(j,
         "VU pre-pass timed in play, stage %ld: pictures a second: in the trial %.1f with it, %.1f "
         "without it; in the %.0f s after the answer %.1f (%s)",
         (long)j->rate.stage, r[0], r[1], RD_PP_RATE_AFTER_MS / 1000.0,
         j->rate.afterN * 1000.0 / (nowMs - j->rate.afterMs), word(j->off));
}

/* how far apart the pairs must be, and how many of them, at n pairs */
static void askedOf(uint32_t n, double *gain, uint32_t *need)
{
    *gain = n == RD_PP_CLEAR_PAIRS ? RD_PP_CLEAR : RD_PP_GAIN;
    *need = n == RD_PP_PAIRS ? RD_PP_FAVOUR : n;
}

static void answer(RdPpJudge *j, double nowMs)
{
    const uint32_t n = j->t.pairs;
    const bool clear = n == RD_PP_CLEAR_PAIRS;
    const double least = clear ? RD_PP_CLEAR : 0.0; /* a clear answer asks it of each pair */
    uint32_t dearer = 0, cheaper = 0;
    for (uint32_t i = 0; i < n; i++) {
        dearer += j->t.r[i] > least;
        cheaper += j->t.r[i] < -least;
    }
    const double med = medianOf(j->t.r, n);
    double gain;
    uint32_t need;
    askedOf(n, &gain, &need);
    const bool off = med >= gain && dearer >= need;
    const bool on = med <= -gain && cheaper >= need;
    if (n != RD_PP_PAIRS && !on && !off) {
        return; /* no clear or early answer: the trial goes on */
    }
    char end[128];
    const bool was = j->off;
    if (on || off) {
        j->off = off;
        j->from = j->t.stage;
        j->tied = false;
        j->settled = clear;
        if (off == was) {
            snprintf(end, sizeof(end), "it stays %s", word(off));
        } else {
            snprintf(end, sizeof(end), "%s from here (it was %s)", word(off), word(was));
        }
    } else {
        j->tied = j->from < 0;
        snprintf(end, sizeof(end),
                 "no clear difference (%.0f %% and %u of %u one way are asked): it stays %s",
                 RD_PP_GAIN * 100.0, (unsigned)RD_PP_FAVOUR, (unsigned)RD_PP_PAIRS, word(was));
    }
    double m[2][3];
    for (int f = 0; f < 2; f++) {
        for (int k = 0; k < 3; k++) {
            m[f][k] = medianOf(j->t.v[f][k], n);
        }
    }
    line(j,
         "VU pre-pass timed in play, stage %ld: %u pairs%s, a picture with it %.1f ms (GPU %.1f, "
         "render thread %.1f), without it %.1f ms (GPU %.1f, render thread %.1f); the median pair "
         "%.1f %% %s with it, %u of %u %s, %u left out: %s%s",
         (long)j->t.stage, (unsigned)n,
         clear              ? " (each at least 1.5 times apart: the clear answer)"
         : n == RD_PP_EARLY ? " (all one way: the early answer)"
                            : "",
         m[0][0], m[0][1], m[0][2], m[1][0], m[1][1], m[1][2], fabs(exp(med) - 1.0) * 100.0,
         med > 0.0 ? "dearer" : "cheaper", (unsigned)(med > 0.0 ? dearer : cheaper), (unsigned)n,
         med > 0.0 ? "dearer" : "cheaper", (unsigned)j->t.dropped, end,
         clear ? "; no other stage is timed" : "");
    j->t.active = false;
    j->answered = true;
    j->answerMs = nowMs;
    j->rate.after = true;
    j->rate.afterMs = nowMs;
    j->rate.afterN = 0;
    j->rate.stage = j->t.stage;
    memPut(j, j->t.stage, true);
    capCheck(j);
}

const char *rd_pp_why_none(const RdPpJudge *j, double nowMs, bool ready)
{
    return j->t.active                   ? "being timed"
           : j->stopped                  ? j->stopWhy
           : j->settled                  ? "answered clearly: no other stage is timed"
           : j->trials >= RD_PP_TRIALS   ? "this renderer's trials are used up"
           : !j->scenery || j->stage < 0 ? "no play, cutscene or title scene now"
           : memFind(j, j->stage) >= 0   ? "this stage was timed"
           : !stageLeft(j, j->stage) ? "this stage's trials were cut short: the next stage's turn"
           : j->answered && nowMs - j->answerMs < RD_PP_GAP_MS ? "too soon after the last answer"
           : nowMs - j->stageMs < RD_PP_START_MS               ? "the scenery has just begun"
           : !ready ? "too few pictures in a row had work for it and every pipeline made"
                    : "it begins with the next picture";
}

bool rd_pp_may_time(const RdPpJudge *j)
{
    return j->t.active || (!j->stopped && !j->settled && j->scenery && j->trials < RD_PP_TRIALS &&
                           stageLeft(j, j->stage));
}

bool rd_pp_may_on(const RdPpJudge *j)
{
    bool on = !j->off;
    for (int i = 0; i < j->nMem; i++) {
        on = on || (j->mem[i].answered && !j->mem[i].off);
    }
    return on || j->t.active || (!j->stopped && !j->settled && j->trials < RD_PP_TRIALS);
}

RdPpWay rd_pp_way(const RdPpJudge *j)
{
    return !j->off        ? RD_PP_WAY_ON_MEASURED /* nothing else turns it on */
           : j->from >= 0 ? RD_PP_WAY_OFF_MEASURED
           : j->tied      ? RD_PP_WAY_OFF_SAME
           : !j->t.active && (j->stopped || j->trials >= RD_PP_TRIALS) ? RD_PP_WAY_OFF_NEVER
                                                                       : RD_PP_WAY_OFF_UNTIMED;
}

RdPpTag rd_pp_begin(RdPpJudge *j, int32_t stage, double nowMs, bool keep, bool ready)
{
    if (stage != j->stage) {
        endUnanswered(j, "the stage ended", true, false);
        j->stage = stage;
        j->stageMs = nowMs;
        j->rate.after = false;
        const int m = memFind(j, stage);
        if (m >= 0 && j->mem[m].answered) { /* one given up has no form of its own */
            j->off = j->mem[m].off;
            j->from = stage;
        }
    }
    if (j->t.active && (j->t.pairs == RD_PP_CLEAR_PAIRS || j->t.pairs == RD_PP_EARLY ||
                        j->t.pairs == RD_PP_PAIRS)) {
        answer(j, nowMs);
    }
    if (j->t.active && j->t.seq >= RD_PP_GIVE_UP) {
        endUnanswered(j, "too few pictures could be compared", false, true);
    }
    if (!j->t.active && !j->stopped && !j->settled && j->scenery && ready &&
        j->trials < RD_PP_TRIALS && stageLeft(j, stage) && nowMs - j->stageMs >= RD_PP_START_MS &&
        (!j->answered || nowMs - j->answerMs >= RD_PP_GAP_MS)) {
        memset(&j->t, 0, sizeof(j->t));
        j->t.active = true;
        j->t.stage = stage;
        j->t.serial = ++j->serial;
        j->trials++;
        memset(&j->rate, 0, sizeof(j->rate));
        line(j, "VU pre-pass timed in play, stage %ld: a trial begins (it is %s)", (long)stage,
             word(j->off));
    }
    RdPpTag tag = {0, 0, stage, j->epoch, j->off};
    if (j->t.active && !keep) {
        tag.trial = j->t.serial;
        tag.seq = j->t.seq++;
        tag.off = spanOff(tag.seq / RD_PP_SPAN);
    }
    ratePicture(j, nowMs, &tag, keep);
    return tag;
}

/* the open span is over: paired with the one before it */
static void spanEnd(RdPpJudge *j)
{
    RdPpSpan *s = &j->t.span;
    if (!s->open) {
        return;
    }
    s->open = false;
    const bool odd = s->index % 2u != 0u;
    if (s->n < RD_PP_SPAN_LEAST) {
        /* its pair cannot be made: said once a pair */
        if (odd ? j->t.have && j->t.haveIndex + 1u == s->index : true) {
            j->t.dropped++;
        }
        j->t.have = false;
        return;
    }
    const double v[4] = {medianOf(s->cost, s->n), medianOf(s->gpu, s->n), medianOf(s->cpu, s->n),
                         s->tris / s->n};
    if (!odd) {
        j->t.have = true;
        j->t.haveIndex = s->index;
        memcpy(j->t.pend, v, sizeof(v));
        return;
    }
    if (!j->t.have || j->t.haveIndex + 1u != s->index) {
        j->t.have = false;
        return;
    }
    j->t.have = false;
    const double wMax = v[3] > j->t.pend[3] ? v[3] : j->t.pend[3];
    if (fabs(v[3] - j->t.pend[3]) > RD_PP_WORK_TOL * wMax || !(v[0] > 0.0) ||
        !(j->t.pend[0] > 0.0)) {
        j->t.dropped++;
        return;
    }
    if (j->t.pairs >= RD_PP_PAIRS) {
        return;
    }
    const bool off = spanOff(s->index);
    const double *with = off ? j->t.pend : v, *without = off ? v : j->t.pend;
    j->t.r[j->t.pairs] = log(with[0] / without[0]);
    for (int k = 0; k < 3; k++) {
        j->t.v[0][k][j->t.pairs] = with[k];
        j->t.v[1][k][j->t.pairs] = without[k];
    }
    j->t.pairs++;
}

void rd_pp_collect(RdPpJudge *j, const RdPpIn *in)
{
    if (!j->t.active || in->tag.trial != j->t.serial || in->tag.epoch != j->epoch ||
        j->t.pairs >= RD_PP_PAIRS) {
        return;
    }
    RdPpSpan *s = &j->t.span;
    const uint32_t index = in->tag.seq / RD_PP_SPAN, at = in->tag.seq % RD_PP_SPAN;
    if (s->open && s->index != index) {
        spanEnd(j); /* its last picture never came back */
    }
    if (!s->open) {
        memset(s, 0, sizeof(*s));
        s->open = true;
        s->index = index;
    }
    if (at != 0u && in->counted && in->gpuMs > 0.0 && in->tris > 0.0) {
        s->cost[s->n] = rd_pp_cost(in->gpuMs, in->cpuMs);
        s->gpu[s->n] = in->gpuMs;
        s->cpu[s->n] = in->cpuMs;
        s->tris += in->tris;
        s->n++;
    }
    if (at == RD_PP_SPAN - 1u) {
        spanEnd(j);
    }
}

void rd_pp_break(RdPpJudge *j, const char *why, double nowMs)
{
    endUnanswered(j, why, true, false);
    j->stageMs = nowMs;
    j->rate.after = false;
}

void rd_pp_scenery(RdPpJudge *j, bool scenery, double nowMs)
{
    if (!scenery || !j->scenery) { /* over, not there, or begins now */
        rd_pp_break(j, "the scenery ended", nowMs);
    }
    j->scenery = scenery;
}

void rd_pp_forget(RdPpJudge *j, bool startOff)
{
    const uint32_t serial = j->serial;
    const uint16_t epoch = (uint16_t)(j->epoch + 1u);
    const bool lost = j->lost;
    char why[RD_PP_WHY];
    memcpy(why, j->stopWhy, sizeof(why));
    rd_pp_init(j, startOff);
    j->serial = serial;
    j->epoch = epoch;
    if (lost) {
        j->lost = j->stopped = true;
        memcpy(j->stopWhy, why, sizeof(why));
    }
}

void rd_pp_stop(RdPpJudge *j, const char *why, bool lost)
{
    if (j->stopped && (j->lost || !lost)) {
        return; /* the first reason stands, a loss over a hang */
    }
    endUnanswered(j, why, false, false);
    j->stopped = true;
    j->lost = lost;
    snprintf(j->stopWhy, sizeof(j->stopWhy), "no more on this %s: %s", lost ? "start" : "renderer",
             why);
}

void rd_pp_block_add(RdPpBlock *b, bool off, double gpuMs, double cpuMs, double preMs,
                     double vertices, double slots, double tris)
{
    const int k = off ? 1 : 0;
    b->n[k]++;
    b->gpu[k] += gpuMs;
    b->cpu[k] += cpuMs;
    b->pre[k] += preMs;
    b->vertices[k] += vertices;
    b->slots[k] += slots;
    b->tris[k] += tris;
}

size_t rd_pp_block_text(const RdPpBlock *b, const RdPpJudge *j, char *out, size_t cap)
{
    char why[48], with[224] = "none", without[160] = "none";
    if (cap == 0) {
        return 0;
    }
    if (j->from >= 0) {
        snprintf(why, sizeof(why), "stage %ld's answer", (long)j->from);
    } else {
        snprintf(why, sizeof(why), "%s", j->tied ? "no clear difference" : "no answer yet");
    }
    if (b->n[0]) {
        const double n = b->n[0];
        snprintf(with, sizeof(with),
                 "%u, GPU %.1f ms, of it the pre-pass %.1f (%.1fk vertices, %.1fk triangle slots), "
                 "render thread %.1f ms, %.1fk triangles",
                 (unsigned)b->n[0], b->gpu[0] / n, b->pre[0] / n, b->vertices[0] / n / 1000.0,
                 b->slots[0] / n / 1000.0, b->cpu[0] / n, b->tris[0] / n / 1000.0);
    }
    if (b->n[1]) {
        const double n = b->n[1];
        snprintf(without, sizeof(without),
                 "%u, GPU %.1f ms, render thread %.1f ms, %.1fk triangles", (unsigned)b->n[1],
                 b->gpu[1] / n, b->cpu[1] / n, b->tris[1] / n / 1000.0);
    }
    const int w =
        snprintf(out, cap, "VU pre-pass in play: %s (%s)%s; pictures with it: %s; without it: %s",
                 word(j->off), why, j->t.active ? ", being timed" : "", with, without);
    return w < 0 ? 0u : (size_t)w < cap ? (size_t)w : cap - 1u;
}
