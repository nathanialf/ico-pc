/* rd_occ_pay.c: the occlusion test kept only where it pays (rd_occ_pay.h).
 * Pure: no GPU, no clock, no renderer state. */
#include "rd_occ_pay.h"

#include <stdio.h>
#include <string.h>

void rd_occ_pay_init(RdOccPay *p)
{
    memset(p, 0, sizeof(*p));
    p->on = true;
    p->stage = -1;
}

RdOccPayMeasure rd_occ_pay_measure(const RdOccPayWin *w)
{
    RdOccPayMeasure m;
    memset(&m, 0, sizeof(m));
    m.verdict = RD_OCC_PAY_V_NONE;
    /* the test in three quarters of the window's replays at least (a few
       records of the state before come in after a change: the queue) */
    const bool waits = w->timed == 0;
    const double gpuMs = waits ? w->waitMs : w->gpuMs;
    const double gpuDraws = waits ? w->waitDraws : w->gpuDraws;
    if (!w->play || w->mixed || w->tested < RD_OCC_PAY_MIN_TESTED ||
        (uint64_t)w->tested * 4u < (uint64_t)w->replays * 3u || (waits && w->waitTimed == 0) ||
        !(gpuDraws > 0.0) || !(w->testMs >= 0.0) || !(w->hidden >= 0.0) || !(gpuMs >= 0.0)) {
        return m;
    }
    m.waits = waits;
    m.cost = w->testMs / (double)w->tested;
    m.hidden = w->hidden / (double)w->tested;
    m.gpuRate = gpuMs / gpuDraws;
    m.walkRate = w->walkDraws > 0.0 && w->walkMs >= 0.0 ? w->walkMs / w->walkDraws : 0.0;
    m.saving = m.hidden * (m.gpuRate + m.walkRate);
    m.verdict = m.cost > RD_OCC_PAY_OFF_RATIO * m.saving     ? RD_OCC_PAY_V_COSTS
                : m.cost <= RD_OCC_PAY_KEEP_RATIO * m.saving ? RD_OCC_PAY_V_PAYS
                                                             : RD_OCC_PAY_V_EVEN;
    return m;
}

static void put(char *line, size_t cap, const char *s)
{
    if (line && cap) {
        snprintf(line, cap, "%s", s);
    }
}

/* "it took 2.61 ms of the render thread a picture and hid 6.0 draws, worth
   about 0.043 ms (0.0036 ms a draw of the GPU's list 0 and pre-pass, 0.0037
   of the render thread's walk)" */
static void numbers(const RdOccPayMeasure *m, char *out, size_t cap)
{
    snprintf(out, cap,
             "it took %.2f ms of the render thread a picture and hid %.1f draws, worth about "
             "%.3f ms (%.4f ms a draw of the GPU's list 0 and pre-pass%s, %.4f of the render "
             "thread's walk)",
             m->cost, m->hidden, m->saving, m->gpuRate,
             m->waits ? ", its waits for the walk taken out" : "", m->walkRate);
}

static bool inTable(int32_t stage)
{
    return stage >= 0 && (uint32_t)stage < RD_OCC_PAY_STAGES;
}

/* the decision's stage left: its verdict into its row (a stage outside the
   table keeps nothing) */
static void keep(RdOccPay *p)
{
    if (!inTable(p->stage)) {
        return;
    }
    RdOccPayKept *k = &p->kept[p->stage];
    memset(k, 0, sizeof(*k));
    if (p->leftOut) {
        k->leftOut = true;
        k->due = p->on;
        k->look = p->look;
        k->since = p->since;
        k->made = p->last;
    }
}

/* stage entered: its kept verdict taken again, or on with every count from
   0 (the stage before already kept) */
static int enter(RdOccPay *p, int32_t stage, char *line, size_t cap)
{
    char buf[RD_OCC_PAY_LINE];
    const int32_t was = p->stage;
    const bool wasOut = p->leftOut;
    p->stage = stage;
    p->costly = 0;
    p->settled = false;
    p->look = false;
    if (inTable(stage) && p->kept[stage].leftOut) {
        const RdOccPayKept k = p->kept[stage];
        p->on = k.due;
        p->leftOut = true;
        p->since = k.since;
        p->look = k.look;
        p->last = k.made;
        p->restores++;
        char nums[320], when[96];
        numbers(&k.made, nums, sizeof(nums));
        if (k.due) {
            snprintf(when, sizeof(when), "measured again in its next window of play");
        } else {
            const uint32_t left = RD_OCC_PAY_RECHECK - k.since;
            snprintf(when, sizeof(when), "measured again after %u more window%s of play", left,
                     left == 1u ? "" : "s");
        }
        snprintf(buf, sizeof(buf),
                 "cull: the occlusion test left out in stage %d again, the verdict kept from "
                 "earlier in the run: when it was made %s; %s",
                 (int)stage, nums, when);
        put(line, cap, buf);
        return RD_OCC_PAY_RESTORED;
    }
    p->on = true;
    p->leftOut = false;
    p->since = 0;
    if (!wasOut) {
        return RD_OCC_PAY_SAME;
    }
    if (inTable(was)) {
        snprintf(buf, sizeof(buf),
                 "cull: the occlusion test back on: stage %d is another stage (stage %d keeps its "
                 "verdict, left out, for the run), measured again",
                 (int)stage, (int)was);
    } else {
        snprintf(buf, sizeof(buf),
                 "cull: the occlusion test back on: stage %d is another stage (it was left out in "
                 "stage %d), measured again",
                 (int)stage, (int)was);
    }
    put(line, cap, buf);
    p->backOns++;
    return RD_OCC_PAY_BACK_ON;
}

int rd_occ_pay_window(RdOccPay *p, const RdOccPayWin *w, char *line, size_t cap)
{
    if (line && cap) {
        line[0] = '\0';
    }
    if (w->ruled == 0) {
        return RD_OCC_PAY_SAME; /* the rule had no say in it */
    }
    p->windows++;
    int change = RD_OCC_PAY_SAME;
    char buf[RD_OCC_PAY_LINE];
    if (w->stage >= 0 && w->stage != p->stage) {
        /* another stage: the one left keeps its verdict, the new one takes
           its own */
        keep(p);
        change = enter(p, w->stage, line, cap);
    } else if (w->stage >= 0 && w->mixed && !inTable(p->stage)) {
        /* a window over two stages that ends in a stage outside the table,
           the one of the decision: back on, every count from 0 (a stage in
           the table keeps its verdict: the render thread took each stage's
           own meanwhile) */
        if (p->leftOut) {
            snprintf(buf, sizeof(buf),
                     "cull: the occlusion test back on: the window went over another stage and "
                     "back to stage %d (it was left out there), measured again",
                     (int)p->stage);
            put(line, cap, buf);
            p->backOns++;
            change = RD_OCC_PAY_BACK_ON;
        }
        p->on = true;
        p->leftOut = false;
        p->settled = false;
        p->costly = 0;
        p->since = 0;
    }
    if (!w->play || w->mixed || w->stage < 0 || w->stage != p->stage) {
        return change; /* not a window of play in the decision's stage */
    }
    if (!p->on) {
        /* left out: a window in play towards the next measure */
        p->since++;
        if (p->since >= RD_OCC_PAY_RECHECK) {
            p->on = true; /* the next window measures it again */
        }
        return change;
    }
    const RdOccPayMeasure m = rd_occ_pay_measure(w);
    if (m.verdict == RD_OCC_PAY_V_NONE) {
        return change; /* on (or a measure) goes on into the next window */
    }
    p->measured++;
    p->last = m;
    char nums[320];
    numbers(&m, nums, sizeof(nums));
    if (p->leftOut) {
        /* the measure's window */
        p->since = p->look ? 2u : 0u; /* the look's two windows count: the next no later */
        p->look = false;
        if (m.verdict == RD_OCC_PAY_V_PAYS) {
            p->leftOut = false;
            p->settled = true;
            p->costly = 0;
            snprintf(buf, sizeof(buf),
                     "cull: the occlusion test back on in stage %d: measured again %s: within %.0f "
                     "times what it saves",
                     (int)p->stage, nums, RD_OCC_PAY_KEEP_RATIO);
            if (change == RD_OCC_PAY_RESTORED && line && cap && line[0]) {
                /* restored and measured in one window: both, in order */
                const size_t n = strlen(line);
                if (n + 1 < cap) {
                    snprintf(line + n, cap - n, "; then %s", buf + strlen("cull: "));
                }
            } else {
                put(line, cap, buf);
            }
            p->backOns++;
            return RD_OCC_PAY_BACK_ON;
        }
        p->on = false; /* costs or even: left out again */
        return change;
    }
    if (m.verdict != RD_OCC_PAY_V_COSTS) {
        p->costly = 0;
        p->settled = true;
        return change;
    }
    p->costly++;
    if (p->costly < RD_OCC_PAY_WINDOWS) {
        return change;
    }
    p->on = false;
    p->leftOut = true;
    p->settled = false;
    p->costly = 0;
    p->look = w->own;
    p->since = w->own ? RD_OCC_PAY_RECHECK - 1u : 0u;
    const uint32_t wait = RD_OCC_PAY_RECHECK - p->since;
    snprintf(buf, sizeof(buf),
             "cull: the occlusion test left out in stage %d: it cost more than %.0f times what it "
             "saved in %u windows of play in a row; in the last %s; %s %u window%s of play%s",
             (int)p->stage, RD_OCC_PAY_OFF_RATIO, RD_OCC_PAY_WINDOWS, nums,
             inTable(p->stage) ? "kept for the run, measured again after"
                               : "measured again in another stage or after",
             wait, wait == 1u ? "" : "s", inTable(p->stage) ? " in this stage" : "");
    put(line, cap, buf);
    p->leftOuts++;
    return RD_OCC_PAY_LEFT_OUT;
}

size_t rd_occ_pay_state_text(const RdOccPay *p, char *out, size_t cap)
{
    if (!out || cap == 0) {
        return 0;
    }
    out[0] = '\0';
    if (p->windows == 0 || p->stage < 0) {
        return 0; /* the rule never had a say, or no stage yet (the logo, a test) */
    }
    char last[96] = "not measured yet";
    if (p->measured) {
        snprintf(last, sizeof(last), "last measured %.2f ms against %.3f ms saved", p->last.cost,
                 p->last.saving);
    }
    int n;
    if (p->leftOut && p->on) {
        n = snprintf(out, cap, "; occlusion test: measured again in stage %d (left out; %s)",
                     (int)p->stage, last);
    } else if (p->leftOut) {
        n = snprintf(out, cap,
                     "; occlusion test: left out in stage %d (%s; measured again after %u more "
                     "window%s of play)",
                     (int)p->stage, last, RD_OCC_PAY_RECHECK - p->since,
                     RD_OCC_PAY_RECHECK - p->since == 1u ? "" : "s");
    } else {
        n = snprintf(out, cap,
                     "; occlusion test: on in stage %d (%s; %u of %u costly windows in a row)",
                     (int)p->stage, last, p->costly, RD_OCC_PAY_WINDOWS);
    }
    if (n < 0) {
        out[0] = '\0';
        return 0;
    }
    size_t at = (size_t)n < cap ? (size_t)n : cap - 1;
    uint32_t others = 0;
    for (uint32_t i = 0; i < RD_OCC_PAY_STAGES; i++) {
        others += (int32_t)i != p->stage && p->kept[i].leftOut;
    }
    if (others > 0u && at + 1 < cap) {
        n = snprintf(out + at, cap - at, "; kept for the run: left out in %u other %s", others,
                     others == 1u ? "stage" : "stages");
        if (n > 0) {
            at += (size_t)n < cap - at ? (size_t)n : cap - at - 1;
        }
    }
    return at;
}

bool rd_occ_pay_left_out_in(const RdOccPay *p, int32_t stage)
{
    if (stage < 0) {
        return false;
    }
    if (stage == p->stage) {
        return !p->on;
    }
    return inTable(stage) && p->kept[stage].leftOut && !p->kept[stage].due;
}

bool rd_occ_pay_first(const RdOccPay *p, int32_t stage)
{
    if (stage < 0) {
        return false;
    }
    if (stage == p->stage) {
        return p->leftOut ? p->look : !p->settled;
    }
    return !inTable(stage) || !p->kept[stage].leftOut || p->kept[stage].look;
}

bool rd_occ_pay_forget(RdOccPay *p, const char *why, char *line, size_t cap)
{
    if (line && cap) {
        line[0] = '\0';
    }
    uint32_t out = p->leftOut ? 1u : 0u;
    for (uint32_t i = 0; i < RD_OCC_PAY_STAGES; i++) {
        out += (int32_t)i != p->stage && p->kept[i].leftOut;
    }
    memset(p->kept, 0, sizeof(p->kept));
    p->on = true;
    p->leftOut = false;
    p->stage = -1; /* the next window's stage is entered as never seen */
    p->settled = false;
    p->look = false;
    p->costly = 0;
    p->since = 0;
    if (out == 0u) {
        return false;
    }
    p->forgets++;
    char buf[RD_OCC_PAY_LINE];
    snprintf(buf, sizeof(buf),
             "cull: the occlusion test's verdicts forgotten (%s): it was left out in %u %s; every "
             "stage measured again from the next window",
             why ? why : "the measure's basis changed", out, out == 1u ? "stage" : "stages");
    put(line, cap, buf);
    return true;
}
