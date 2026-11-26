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
    if (!w->play || w->mixed || w->tested < RD_OCC_PAY_MIN_TESTED ||
        (uint64_t)w->tested * 4u < (uint64_t)w->replays * 3u || w->timed == 0 ||
        !(w->gpuDraws > 0.0) || !(w->testMs >= 0.0) || !(w->hidden >= 0.0) || !(w->gpuMs >= 0.0)) {
        return m;
    }
    m.cost = w->testMs / (double)w->tested;
    m.hidden = w->hidden / (double)w->tested;
    m.gpuRate = w->gpuMs / w->gpuDraws;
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
             "%.3f ms (%.4f ms a draw of the GPU's list 0 and pre-pass, %.4f of the render "
             "thread's walk)",
             m->cost, m->hidden, m->saving, m->gpuRate, m->walkRate);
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
    if (w->stage >= 0 && (w->stage != p->stage || w->mixed)) {
        /* another stage: on, every count from 0 */
        if (p->leftOut && w->stage != p->stage) {
            snprintf(buf, sizeof(buf),
                     "cull: the occlusion test back on: stage %d is another stage (it was left "
                     "out in stage %d), measured again",
                     (int)w->stage, (int)p->stage);
            put(line, cap, buf);
            p->backOns++;
            change = RD_OCC_PAY_BACK_ON;
        } else if (p->leftOut) {
            /* a window over two stages that ends in the stage it was left
               out in (22, 23, 22): the other stage was entered meanwhile */
            snprintf(buf, sizeof(buf),
                     "cull: the occlusion test back on: the window went over another stage and "
                     "back to stage %d (it was left out there), measured again",
                     (int)p->stage);
            put(line, cap, buf);
            p->backOns++;
            change = RD_OCC_PAY_BACK_ON;
        }
        p->stage = w->stage;
        p->on = true;
        p->leftOut = false;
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
    char nums[256];
    numbers(&m, nums, sizeof(nums));
    if (p->leftOut) {
        /* the measure's window */
        p->since = 0;
        if (m.verdict == RD_OCC_PAY_V_PAYS) {
            p->leftOut = false;
            p->costly = 0;
            snprintf(buf, sizeof(buf),
                     "cull: the occlusion test back on in stage %d: measured again %s: within %.0f "
                     "times what it saves",
                     (int)p->stage, nums, RD_OCC_PAY_KEEP_RATIO);
            put(line, cap, buf);
            p->backOns++;
            return RD_OCC_PAY_BACK_ON;
        }
        p->on = false; /* costs or even: left out again */
        return change;
    }
    if (m.verdict != RD_OCC_PAY_V_COSTS) {
        p->costly = 0;
        return change;
    }
    p->costly++;
    if (p->costly < RD_OCC_PAY_WINDOWS) {
        return change;
    }
    p->on = false;
    p->leftOut = true;
    p->costly = 0;
    p->since = 0;
    snprintf(buf, sizeof(buf),
             "cull: the occlusion test left out in stage %d: it cost more than %.0f times what it "
             "saved in %u windows of play in a row; in the last %s; measured again in another "
             "stage or after %u windows of play",
             (int)p->stage, RD_OCC_PAY_OFF_RATIO, RD_OCC_PAY_WINDOWS, nums, RD_OCC_PAY_RECHECK);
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
                     "windows of play)",
                     (int)p->stage, last, RD_OCC_PAY_RECHECK - p->since);
    } else {
        n = snprintf(out, cap,
                     "; occlusion test: on in stage %d (%s; %u of %u costly windows in a row)",
                     (int)p->stage, last, p->costly, RD_OCC_PAY_WINDOWS);
    }
    if (n < 0) {
        out[0] = '\0';
        return 0;
    }
    return (size_t)n < cap ? (size_t)n : cap - 1;
}
