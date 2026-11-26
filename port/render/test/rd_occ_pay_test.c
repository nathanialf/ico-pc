/* rd_occ_pay_test.c: the occlusion test kept only where it pays
 * (port/render/rd_occ_pay.h), pure: made-up windows of the 10 s block.
 *   - the measure: cost, hidden, the GPU's and the walk's rate a draw, the
 *     saving, from the window's sums; refused (no verdict) out of play, over
 *     two stages, with fewer than RD_OCC_PAY_MIN_TESTED replays with the
 *     test or under three quarters of the window's, without GPU times;
 *   - the Waterfall's bridge (issue 230's worst block: 3.02 ms, 6 hidden,
 *     list 0 0.83 ms and the pre-pass 1.01 ms over 515 draws, the walk 1.91
 *     ms): costs; left out at the second such window, its line's words and
 *     numbers; the render side's stage rule is rd_vis_test's;
 *   - many hidden draws: the elevator's best block (2.85 ms, 56 hidden,
 *     0.97 + 0.68 ms over 294 draws, the walk 1.27 ms) is between the
 *     margins: 100 such windows, still on; 56 hidden at 0.4 ms pays: on;
 *   - no flapping: 200 windows alternating costly and paying, costly and
 *     even, costly and not measured then costly (a row of two measured:
 *     left out once); random windows of one stage over 20000 windows: at
 *     most two changes in any RD_OCC_PAY_WINDOWS + RD_OCC_PAY_RECHECK + 1
 *     windows in a row, and every change spaced as the rule says;
 *   - measured again: left out, RD_OCC_PAY_RECHECK windows of play (pause
 *     windows between not counted) then a measure; it still costs: left out
 *     again with no line; it pays: back on with its line; a measure window
 *     out of play: the measure goes on;
 *   - another stage: back on at once with its line, every count from 0; a
 *     window over two stages too; a stage visited again measured again;
 *   - a window outside the rule ([dev] cull set by hand): nothing changes;
 *   - the 10 s state's text in each state, empty before any window. */
#include "rd_occ_pay.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../test/ico_check.h"

/* a window of 600 replays in play in stage, the test in each: cost ms and
   hidden draws a replay; list 0's GPU time and draws over 40 timed
   replays at gpuMs / draws a replay, the walk walkMs over every replay */
static RdOccPayWin win(int32_t stage, double cost, double hidden, double gpuMs, double walkMs,
                       double draws)
{
    RdOccPayWin w;
    memset(&w, 0, sizeof(w));
    w.replays = w.ruled = 600;
    w.play = true;
    w.stage = stage;
    w.tested = 600;
    w.testMs = cost * 600.0;
    w.hidden = hidden * 600.0;
    w.timed = 40;
    w.gpuMs = gpuMs * 40.0;
    w.gpuDraws = draws * 40.0;
    w.walkMs = walkMs * 600.0;
    w.walkDraws = draws * 600.0;
    return w;
}

/* the bridge's worst block (issue 230's log, prev:7187-7198) */
static RdOccPayWin bridge(int32_t stage)
{
    return win(stage, 3.02, 6.0, 0.83 + 1.01, 1.91, 515.0);
}

/* a window in play with the test left out (the render side's) */
static RdOccPayWin offWin(int32_t stage)
{
    RdOccPayWin w = win(stage, 0.0, 0.0, 0.83 + 1.01, 1.91, 515.0);
    w.tested = 0;
    w.testMs = w.hidden = 0.0;
    return w;
}

/* the elevator's best block in play (prev:55251: 56 hidden, 2.85 ms) */
static RdOccPayWin elevator(int32_t stage)
{
    return win(stage, 2.85, 56.0, 0.97 + 0.68, 1.27, 294.0);
}

/* a paying and an even window (ratios 2 and 7.5 against a saving of
   hidden x 0.01 ms) */
static RdOccPayWin pays(int32_t stage)
{
    return win(stage, 0.2, 10.0, 0.005 * 500.0, 0.005 * 500.0, 500.0);
}

static RdOccPayWin even(int32_t stage)
{
    return win(stage, 0.75, 10.0, 0.005 * 500.0, 0.005 * 500.0, 500.0);
}

static bool near(double a, double b)
{
    return fabs(a - b) <= 1e-9 * (fabs(a) + fabs(b) + 1.0);
}

static void checkMeasure(void)
{
    const RdOccPayWin b = bridge(22);
    RdOccPayMeasure m = rd_occ_pay_measure(&b);
    const double gpuRate = (0.83 + 1.01) / 515.0, walkRate = 1.91 / 515.0;
    CHECK(m.verdict == RD_OCC_PAY_V_COSTS && near(m.cost, 3.02) && near(m.hidden, 6.0) &&
              near(m.gpuRate, gpuRate) && near(m.walkRate, walkRate) &&
              near(m.saving, 6.0 * (gpuRate + walkRate)),
          "measure: the bridge: verdict %d, cost %g, hidden %g, rates %g %g, saving %g", m.verdict,
          m.cost, m.hidden, m.gpuRate, m.walkRate, m.saving);
    printf("  measure: the bridge costs %.2f ms against %.3f ms saved (%.0f times)\n", m.cost,
           m.saving, m.cost / m.saving);
    const RdOccPayWin e = elevator(34);
    m = rd_occ_pay_measure(&e);
    CHECK(m.verdict == RD_OCC_PAY_V_EVEN,
          "measure: the elevator's best is between the margins "
          "(verdict %d, %.1f times)",
          m.verdict, m.cost / m.saving);
    printf("  measure: the elevator's best costs %.2f ms against %.3f ms saved (%.1f times)\n",
           m.cost, m.saving, m.cost / m.saving);
    RdOccPayWin w = pays(1);
    CHECK(rd_occ_pay_measure(&w).verdict == RD_OCC_PAY_V_PAYS, "measure: pays");
    w = even(1);
    CHECK(rd_occ_pay_measure(&w).verdict == RD_OCC_PAY_V_EVEN, "measure: even");
    /* about the margins: 10.01 and 9.99, 5.01 and 4.99 times the saving
       (0.1 ms) */
    w = win(1, 1.001, 10.0, 0.005 * 500.0, 0.005 * 500.0, 500.0);
    CHECK(rd_occ_pay_measure(&w).verdict == RD_OCC_PAY_V_COSTS, "measure: 10.01 times costs");
    w = win(1, 0.999, 10.0, 0.005 * 500.0, 0.005 * 500.0, 500.0);
    CHECK(rd_occ_pay_measure(&w).verdict == RD_OCC_PAY_V_EVEN, "measure: 9.99 times is even");
    w = win(1, 0.501, 10.0, 0.005 * 500.0, 0.005 * 500.0, 500.0);
    CHECK(rd_occ_pay_measure(&w).verdict == RD_OCC_PAY_V_EVEN, "measure: 5.01 times is even");
    w = win(1, 0.499, 10.0, 0.005 * 500.0, 0.005 * 500.0, 500.0);
    CHECK(rd_occ_pay_measure(&w).verdict == RD_OCC_PAY_V_PAYS, "measure: 4.99 times pays");
    /* nothing hidden: any cost costs */
    w = win(1, 0.01, 0.0, 1.0, 1.0, 500.0);
    CHECK(rd_occ_pay_measure(&w).verdict == RD_OCC_PAY_V_COSTS, "measure: nothing hidden costs");
    /* the refusals */
    w = bridge(22);
    w.play = false;
    CHECK(rd_occ_pay_measure(&w).verdict == RD_OCC_PAY_V_NONE, "measure: out of play");
    w = bridge(22);
    w.mixed = true;
    CHECK(rd_occ_pay_measure(&w).verdict == RD_OCC_PAY_V_NONE, "measure: two stages");
    w = bridge(22);
    w.tested = RD_OCC_PAY_MIN_TESTED - 1u;
    w.replays = w.tested;
    CHECK(rd_occ_pay_measure(&w).verdict == RD_OCC_PAY_V_NONE, "measure: too few replays");
    w.tested = w.replays = RD_OCC_PAY_MIN_TESTED;
    CHECK(rd_occ_pay_measure(&w).verdict == RD_OCC_PAY_V_COSTS, "measure: just enough replays");
    w = bridge(22);
    w.tested = 449; /* of 600: under three quarters */
    CHECK(rd_occ_pay_measure(&w).verdict == RD_OCC_PAY_V_NONE, "measure: under three quarters");
    w.tested = 450;
    CHECK(rd_occ_pay_measure(&w).verdict == RD_OCC_PAY_V_COSTS, "measure: three quarters");
    w = bridge(22);
    w.timed = 0;
    CHECK(rd_occ_pay_measure(&w).verdict == RD_OCC_PAY_V_NONE, "measure: no GPU times");
    w = bridge(22);
    w.gpuDraws = 0.0;
    CHECK(rd_occ_pay_measure(&w).verdict == RD_OCC_PAY_V_NONE, "measure: no list-0 draws timed");
    w = offWin(22);
    CHECK(rd_occ_pay_measure(&w).verdict == RD_OCC_PAY_V_NONE, "measure: the test left out");
}

static void checkBridge(void)
{
    RdOccPay p;
    rd_occ_pay_init(&p);
    char line[RD_OCC_PAY_LINE], text[512];
    CHECK(p.on && !p.leftOut && p.stage == -1, "bridge: on at the start");
    CHECK(rd_occ_pay_state_text(&p, text, sizeof(text)) == 0 && text[0] == '\0',
          "bridge: no state text before a window");
    RdOccPayWin w = offWin(-1); /* the logo: no stage yet */
    w.play = false;
    CHECK(rd_occ_pay_window(&p, &w, line, sizeof(line)) == RD_OCC_PAY_SAME && p.windows == 1u &&
              rd_occ_pay_state_text(&p, text, sizeof(text)) == 0,
          "bridge: no state text before a stage");
    w = bridge(22);
    int c = rd_occ_pay_window(&p, &w, line, sizeof(line));
    CHECK(c == RD_OCC_PAY_SAME && line[0] == '\0' && p.on && p.costly == 1u && p.stage == 22,
          "bridge: the first costly window: still on (%d, costly %u)", c, p.costly);
    (void)rd_occ_pay_state_text(&p, text, sizeof(text));
    CHECK(strstr(text, "; occlusion test: on in stage 22 (last measured 3.02 ms against 0.044 ms "
                       "saved; 1 of 2 costly windows in a row)") == text,
          "bridge: the state on: %s", text);
    c = rd_occ_pay_window(&p, &w, line, sizeof(line));
    CHECK(c == RD_OCC_PAY_LEFT_OUT && !p.on && p.leftOut && p.leftOuts == 1u,
          "bridge: left out at the second (%d)", c);
    CHECK(strstr(line, "cull: the occlusion test left out in stage 22: it cost more than 10 times "
                       "what it saved in 2 windows of play in a row; in the last it took 3.02 ms "
                       "of the render thread a picture and hid 6.0 draws, worth about 0.044 ms") ==
                  line &&
              strstr(line, "(0.0036 ms a draw of the GPU's list 0 and pre-pass, 0.0037 of the "
                           "render thread's walk)") != NULL &&
              strstr(line, "measured again in another stage or after 18 windows of play") != NULL,
          "bridge: the line: %s", line);
    printf("  bridge: rd: %s\n", line);
    (void)rd_occ_pay_state_text(&p, text, sizeof(text));
    CHECK(strstr(text, "; occlusion test: left out in stage 22 (last measured 3.02 ms against "
                       "0.044 ms saved; measured again after 18 more windows of play)") == text,
          "bridge: the state left out: %s", text);
}

static void checkManyHidden(void)
{
    RdOccPay p;
    rd_occ_pay_init(&p);
    char line[RD_OCC_PAY_LINE];
    int changes = 0;
    for (int i = 0; i < 100; i++) {
        const RdOccPayWin w = elevator(34);
        changes += rd_occ_pay_window(&p, &w, line, sizeof(line)) != RD_OCC_PAY_SAME;
    }
    CHECK(changes == 0 && p.on && !p.leftOut && p.measured == 100u,
          "many hidden: the elevator's best 100 times: %d changes, on %d", changes, p.on);
    const RdOccPayWin w = win(34, 0.4, 56.0, 0.97 + 0.68, 1.27, 294.0);
    CHECK(rd_occ_pay_measure(&w).verdict == RD_OCC_PAY_V_PAYS &&
              rd_occ_pay_window(&p, &w, line, sizeof(line)) == RD_OCC_PAY_SAME && p.on,
          "many hidden: 56 draws hidden for 0.4 ms pays: on");
}

/* feed n windows, the changes counted */
static int feed(RdOccPay *p, const RdOccPayWin *w, int n)
{
    char line[RD_OCC_PAY_LINE];
    int changes = 0;
    for (int i = 0; i < n; i++) {
        changes += rd_occ_pay_window(p, w, line, sizeof(line)) != RD_OCC_PAY_SAME;
    }
    return changes;
}

static void checkNoFlap(void)
{
    char line[RD_OCC_PAY_LINE];
    RdOccPay p;
    /* costly, paying, costly, ... */
    rd_occ_pay_init(&p);
    int changes = 0;
    for (int i = 0; i < 200; i++) {
        const RdOccPayWin w = i % 2 ? pays(5) : bridge(5);
        changes += rd_occ_pay_window(&p, &w, line, sizeof(line)) != RD_OCC_PAY_SAME;
    }
    CHECK(changes == 0 && p.on, "no flapping: costly and paying alternate: %d changes", changes);
    /* costly, even, costly, ... */
    rd_occ_pay_init(&p);
    changes = 0;
    for (int i = 0; i < 200; i++) {
        const RdOccPayWin w = i % 2 ? even(5) : bridge(5);
        changes += rd_occ_pay_window(&p, &w, line, sizeof(line)) != RD_OCC_PAY_SAME;
    }
    CHECK(changes == 0 && p.on, "no flapping: costly and even alternate: %d changes", changes);
    /* costly, not measured (a pause, a window short of replays), costly:
       two measured in a row, left out */
    rd_occ_pay_init(&p);
    RdOccPayWin w = bridge(5);
    changes = feed(&p, &w, 1);
    w.play = false;
    changes += feed(&p, &w, 3);
    w = bridge(5);
    w.tested = 10;
    changes += feed(&p, &w, 1);
    CHECK(changes == 0 && p.on && p.costly == 1u, "no flapping: not measured keeps the row");
    w = bridge(5);
    CHECK(rd_occ_pay_window(&p, &w, line, sizeof(line)) == RD_OCC_PAY_LEFT_OUT,
          "no flapping: the second measured costly window leaves it out");

    /* random windows of one stage: the spacing of the changes */
    enum { N = 20000 };

    static int at[N];
    int nAt = 0;
    uint32_t rng = 2463534242u;
    rd_occ_pay_init(&p);
    for (int i = 0; i < N; i++) {
        rng ^= rng << 13;
        rng ^= rng >> 17;
        rng ^= rng << 5;
        const uint32_t k = rng % 5u;
        RdOccPayWin r = k == 0 ? bridge(7) : k == 1 ? pays(7) : k == 2 ? even(7) : bridge(7);
        if (k == 3) {
            r.play = false; /* a pause */
        }
        if (k == 4 || (!p.on && k != 3)) {
            r = offWin(7); /* the render side: no test while left out */
            if (p.on) {
                r = bridge(7);
            }
        }
        if (rd_occ_pay_window(&p, &r, line, sizeof(line)) != RD_OCC_PAY_SAME) {
            at[nAt++] = i;
        }
    }
    const int span = (int)(RD_OCC_PAY_WINDOWS + RD_OCC_PAY_RECHECK + 1u);
    int worst = 0;
    for (int a = 0; a < nAt; a++) {
        int n = 0;
        for (int b = a; b < nAt && at[b] < at[a] + span; b++) {
            n++;
        }
        worst = n > worst ? n : worst;
    }
    CHECK(nAt > 2 && worst <= 2,
          "no flapping: %d changes over %d random windows, at most %d in %d windows in a row", nAt,
          N, worst, span);
    printf("  no flapping: %d changes over %d random windows, at most %d in any %d in a row\n", nAt,
           N, worst, span);
}

static void checkRecheck(void)
{
    char line[RD_OCC_PAY_LINE], text[512];
    RdOccPay p;
    rd_occ_pay_init(&p);
    RdOccPayWin w = bridge(22);
    (void)feed(&p, &w, 2);
    CHECK(p.leftOut && !p.on, "recheck: left out");
    /* 17 windows of play and 5 of a pause: not yet */
    w = offWin(22);
    int changes = feed(&p, &w, (int)RD_OCC_PAY_RECHECK - 1);
    RdOccPayWin pause = offWin(22);
    pause.play = false;
    changes += feed(&p, &pause, 5);
    CHECK(changes == 0 && !p.on && p.since == RD_OCC_PAY_RECHECK - 1u,
          "recheck: not before %u windows of play (since %u)", RD_OCC_PAY_RECHECK, p.since);
    changes = feed(&p, &w, 1);
    CHECK(changes == 0 && p.on && p.leftOut, "recheck: measured in the next window");
    (void)rd_occ_pay_state_text(&p, text, sizeof(text));
    CHECK(strstr(text, "; occlusion test: measured again in stage 22 (left out; ") == text,
          "recheck: the state: %s", text);
    /* the measure window out of play: the measure goes on */
    changes = feed(&p, &pause, 2);
    CHECK(changes == 0 && p.on && p.leftOut, "recheck: a pause does not end the measure");
    /* it still costs: left out again, no line */
    w = bridge(22);
    const int c = rd_occ_pay_window(&p, &w, line, sizeof(line));
    CHECK(c == RD_OCC_PAY_SAME && line[0] == '\0' && !p.on && p.leftOut && p.since == 0u,
          "recheck: still costly: left out again (%d)", c);
    /* even at the measure: left out too */
    w = offWin(22);
    (void)feed(&p, &w, (int)RD_OCC_PAY_RECHECK);
    w = even(22);
    CHECK(p.on && rd_occ_pay_window(&p, &w, line, sizeof(line)) == RD_OCC_PAY_SAME && !p.on,
          "recheck: even at the measure: left out again");
    /* it pays: back on */
    w = offWin(22);
    (void)feed(&p, &w, (int)RD_OCC_PAY_RECHECK);
    w = pays(22);
    CHECK(p.on && rd_occ_pay_window(&p, &w, line, sizeof(line)) == RD_OCC_PAY_BACK_ON && p.on &&
              !p.leftOut && p.backOns == 1u,
          "recheck: pays at the measure: back on");
    CHECK(strstr(line, "cull: the occlusion test back on in stage 22: measured again it took 0.20 "
                       "ms of the render thread a picture and hid 10.0 draws, worth about 0.100 "
                       "ms") == line &&
              strstr(line, ": within 5 times what it saves") != NULL,
          "recheck: the line: %s", line);
    printf("  recheck: rd: %s\n", line);
}

static void checkStage(void)
{
    char line[RD_OCC_PAY_LINE];
    RdOccPay p;
    rd_occ_pay_init(&p);
    RdOccPayWin w = bridge(22);
    (void)feed(&p, &w, 2);
    CHECK(p.leftOut, "stage: left out in 22");
    /* a window of stage 23 (the render side runs the test there): back on
       at once, then judged as 23's first */
    w = pays(23);
    int c = rd_occ_pay_window(&p, &w, line, sizeof(line));
    CHECK(c == RD_OCC_PAY_BACK_ON && p.on && !p.leftOut && p.stage == 23 && p.costly == 0u,
          "stage: another stage: back on (%d)", c);
    CHECK(strcmp(line, "cull: the occlusion test back on: stage 23 is another stage (it was left "
                       "out in stage 22), measured again") == 0,
          "stage: the line: %s", line);
    printf("  stage: rd: %s\n", line);
    /* a costly window of 23, then 22 again: the row from 0, no line */
    w = bridge(23);
    (void)feed(&p, &w, 1);
    CHECK(p.costly == 1u, "stage: one costly in 23");
    w = bridge(22);
    c = rd_occ_pay_window(&p, &w, line, sizeof(line));
    CHECK(c == RD_OCC_PAY_SAME && p.stage == 22 && p.costly == 1u && p.on,
          "stage: 22 again: measured again from 0 (costly %u)", p.costly);
    /* left out in 22, a window over two stages (out of play: a change of
       room in a cutscene): back on */
    (void)feed(&p, &w, 1);
    CHECK(p.leftOut, "stage: left out in 22 again");
    w = offWin(22);
    w.mixed = true;
    w.play = false;
    c = rd_occ_pay_window(&p, &w, line, sizeof(line));
    CHECK(c == RD_OCC_PAY_BACK_ON && p.on && !p.leftOut, "stage: a window over two stages");
    /* 22, 23, 22: its own words, not "stage 22 is another stage" */
    CHECK(strcmp(line, "cull: the occlusion test back on: the window went over another stage and "
                       "back to stage 22 (it was left out there), measured again") == 0,
          "stage: the two-stage window's line: %s", line);
    /* left out, a window of another stage out of play: back on too */
    w = bridge(22);
    (void)feed(&p, &w, 2);
    w = offWin(30);
    w.play = false;
    c = rd_occ_pay_window(&p, &w, line, sizeof(line));
    CHECK(c == RD_OCC_PAY_BACK_ON && p.on && p.stage == 30, "stage: a cutscene of another stage");
}

static void checkRule(void)
{
    char line[RD_OCC_PAY_LINE], text[256];
    RdOccPay p;
    rd_occ_pay_init(&p);
    RdOccPayWin w = bridge(22);
    w.ruled = 0;
    w.play = false;
    const int changes = feed(&p, &w, 10);
    CHECK(changes == 0 && p.on && p.windows == 0u && p.stage == -1 &&
              rd_occ_pay_state_text(&p, text, sizeof(text)) == 0,
          "rule: windows outside the rule change nothing");
    (void)line;
}

int main(void)
{
    checkMeasure();
    checkBridge();
    checkManyHidden();
    checkNoFlap();
    checkRecheck();
    checkStage();
    checkRule();
    return ico_check_summary("rd_occ_pay_test");
}
