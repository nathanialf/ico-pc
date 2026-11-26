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
 *   - a stage's verdict kept for the run: another stage runs the test, the
 *     one left keeps its verdict (the render side's word for each stage);
 *     back in it, left out at once with its line and the numbers it was
 *     made from, the count towards its measure going on (a pause not
 *     counted), measured on schedule and flipped by a paying measure; a
 *     measure due when the stage was left taken in its first window again;
 *     a window over two stages that ends in the decision's stage changes
 *     nothing; random visits of three stages: no flapping in any stage;
 *   - the basis changed (rd_occ_pay_forget): every verdict and the row
 *     forgotten, the line with the stages left out, none when none was;
 *   - stages outside the table (RD_OCC_PAY_STAGES and over): as before it,
 *     another stage back on at once with its line, every count from 0, a
 *     window over two stages too, a stage visited again measured again;
 *     the table's last row kept, the first number past it not;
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
              strstr(line, "; kept for the run, measured again after 18 windows of play in this "
                           "stage") != NULL,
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

/* stages outside the table (RD_OCC_PAY_STAGES and over) behave as before
   the table: a stage change forgets the verdict */
static void checkStageOutside(void)
{
    char line[RD_OCC_PAY_LINE];
    RdOccPay p;
    rd_occ_pay_init(&p);
    RdOccPayWin w = bridge(222);
    (void)feed(&p, &w, 1);
    CHECK(rd_occ_pay_window(&p, &w, line, sizeof(line)) == RD_OCC_PAY_LEFT_OUT && p.leftOut &&
              strstr(line, "; measured again in another stage or after 18 windows of play") !=
                  NULL &&
              strstr(line, "kept for the run") == NULL,
          "outside: left out in 222, nothing kept: %s", line);
    /* a window of stage 223 (the render side runs the test there): back on
       at once, then judged as 223's first */
    w = pays(223);
    int c = rd_occ_pay_window(&p, &w, line, sizeof(line));
    CHECK(c == RD_OCC_PAY_BACK_ON && p.on && !p.leftOut && p.stage == 223 && p.costly == 0u,
          "outside: another stage: back on (%d)", c);
    CHECK(strcmp(line, "cull: the occlusion test back on: stage 223 is another stage (it was "
                       "left out in stage 222), measured again") == 0,
          "outside: the line: %s", line);
    printf("  outside: rd: %s\n", line);
    CHECK(!rd_occ_pay_left_out_in(&p, 222) && !rd_occ_pay_left_out_in(&p, 223),
          "outside: 222 not kept");
    /* a costly window of 223, then 222 again: the row from 0, no line */
    w = bridge(223);
    (void)feed(&p, &w, 1);
    CHECK(p.costly == 1u, "outside: one costly in 223");
    w = bridge(222);
    c = rd_occ_pay_window(&p, &w, line, sizeof(line));
    CHECK(c == RD_OCC_PAY_SAME && p.stage == 222 && p.costly == 1u && p.on,
          "outside: 222 again: measured again from 0 (costly %u)", p.costly);
    /* left out in 222, a window over two stages (out of play: a change of
       room in a cutscene): back on */
    (void)feed(&p, &w, 1);
    CHECK(p.leftOut, "outside: left out in 222 again");
    w = offWin(222);
    w.mixed = true;
    w.play = false;
    c = rd_occ_pay_window(&p, &w, line, sizeof(line));
    CHECK(c == RD_OCC_PAY_BACK_ON && p.on && !p.leftOut, "outside: a window over two stages");
    /* 222, 223, 222: its own words, not "stage 222 is another stage" */
    CHECK(strcmp(line, "cull: the occlusion test back on: the window went over another stage and "
                       "back to stage 222 (it was left out there), measured again") == 0,
          "outside: the two-stage window's line: %s", line);
    /* left out, a window of another stage out of play: back on too */
    w = bridge(222);
    (void)feed(&p, &w, 2);
    w = offWin(230);
    w.play = false;
    c = rd_occ_pay_window(&p, &w, line, sizeof(line));
    CHECK(c == RD_OCC_PAY_BACK_ON && p.on && p.stage == 230,
          "outside: a cutscene of another stage");
    /* the table's last row and the first number past it */
    rd_occ_pay_init(&p);
    const int32_t last = (int32_t)RD_OCC_PAY_STAGES - 1, past = (int32_t)RD_OCC_PAY_STAGES;
    w = bridge(last);
    (void)feed(&p, &w, 2);
    w = bridge(past);
    (void)feed(&p, &w, 2);
    CHECK(p.leftOut && p.stage == past && rd_occ_pay_left_out_in(&p, last) &&
              rd_occ_pay_left_out_in(&p, past),
          "bounds: left out in %d (kept) and %d (the decision's)", last, past);
    w = offWin(last);
    c = rd_occ_pay_window(&p, &w, line, sizeof(line));
    CHECK(c == RD_OCC_PAY_RESTORED && !p.on && p.leftOut && !rd_occ_pay_left_out_in(&p, past),
          "bounds: %d restored (%d), %d forgotten", last, c, past);
    w = offWin(past);
    c = rd_occ_pay_window(&p, &w, line, sizeof(line));
    CHECK(c == RD_OCC_PAY_BACK_ON && p.on && !p.leftOut && rd_occ_pay_left_out_in(&p, last),
          "bounds: %d again starts on (%d), %d still kept", past, c, last);
    CHECK(!rd_occ_pay_left_out_in(&p, -1) && !rd_occ_pay_left_out_in(&p, 100000),
          "bounds: no stage and a huge one: the test runs");
}

/* a stage's verdict kept for the run */
static void checkKeep(void)
{
    char line[RD_OCC_PAY_LINE], text[512];
    RdOccPay p;
    rd_occ_pay_init(&p);
    RdOccPayWin w = bridge(22);
    (void)feed(&p, &w, 2);
    w = offWin(22);
    (void)feed(&p, &w, 5); /* 5 windows of play towards the measure */
    CHECK(p.leftOut && !p.on && p.since == 5u, "keep: left out in 22, 5 windows on");
    /* stage 23: the test runs there, 22 keeps its verdict */
    w = pays(23);
    int c = rd_occ_pay_window(&p, &w, line, sizeof(line));
    CHECK(c == RD_OCC_PAY_BACK_ON && p.on && !p.leftOut && p.stage == 23, "keep: stage 23 on (%d)",
          c);
    CHECK(strcmp(line, "cull: the occlusion test back on: stage 23 is another stage (stage 22 "
                       "keeps its verdict, left out, for the run), measured again") == 0,
          "keep: the line: %s", line);
    printf("  keep: rd: %s\n", line);
    CHECK(rd_occ_pay_left_out_in(&p, 22) && !rd_occ_pay_left_out_in(&p, 23),
          "keep: the render side: left out in 22, on in 23");
    (void)rd_occ_pay_state_text(&p, text, sizeof(text));
    CHECK(strstr(text, "; occlusion test: on in stage 23 (") == text &&
              strstr(text, "; kept for the run: left out in 1 other stage") != NULL,
          "keep: the state: %s", text);
    /* 40 windows in 23 and a window over two stages that ends in 23: 22
       still kept, its count where it was */
    (void)feed(&p, &w, 40);
    RdOccPayWin m = offWin(23);
    m.mixed = true;
    CHECK(rd_occ_pay_window(&p, &m, line, sizeof(line)) == RD_OCC_PAY_SAME && p.stage == 23 &&
              p.on && rd_occ_pay_left_out_in(&p, 22) && p.kept[22].since == 5u,
          "keep: 23 for 40 windows: 22 kept (since %u)", p.kept[22].since);
    /* back to 22: left out at once, its line with the numbers it was made
       from, the count going on from 5 */
    w = offWin(22);
    c = rd_occ_pay_window(&p, &w, line, sizeof(line));
    CHECK(c == RD_OCC_PAY_RESTORED && !p.on && p.leftOut && p.stage == 22 && p.since == 6u &&
              p.restores == 1u && rd_occ_pay_left_out_in(&p, 22),
          "keep: 22 again: left out at once (%d, since %u)", c, p.since);
    CHECK(strcmp(line, "cull: the occlusion test left out in stage 22 again, the verdict kept "
                       "from earlier in the run: when it was made it took 3.02 ms of the render "
                       "thread a picture and hid 6.0 draws, worth about 0.044 ms (0.0036 ms a "
                       "draw of the GPU's list 0 and pre-pass, 0.0037 of the render thread's "
                       "walk); measured again after 13 more windows of play") == 0,
          "keep: the restore's line: %s", line);
    printf("  keep: rd: %s\n", line);
    (void)rd_occ_pay_state_text(&p, text, sizeof(text));
    CHECK(strstr(text, "; occlusion test: left out in stage 22 (last measured 3.02 ms against "
                       "0.044 ms saved; measured again after 12 more windows of play)") == text &&
              strstr(text, "kept for the run") == NULL,
          "keep: the state after the restore: %s", text);
    /* a window over 23 and back to 22 (22, 23, 22): nothing changes, no
       line (the render side took each stage's own verdict meanwhile) */
    m = offWin(22);
    m.mixed = true;
    c = rd_occ_pay_window(&p, &m, line, sizeof(line));
    CHECK(c == RD_OCC_PAY_SAME && line[0] == '\0' && !p.on && p.leftOut && p.since == 6u,
          "keep: 22, 23, 22 in one window: still left out (%d): %s", c, line);
    /* the recheck on schedule: 11 more windows of play (and a pause) not
       yet, the 12th makes the next window a measure */
    (void)feed(&p, &w, 11);
    RdOccPayWin pause = offWin(22);
    pause.play = false;
    (void)feed(&p, &pause, 3);
    CHECK(!p.on && p.since == RD_OCC_PAY_RECHECK - 1u, "keep: not measured before its schedule");
    (void)feed(&p, &w, 1);
    CHECK(p.on && p.leftOut && !rd_occ_pay_left_out_in(&p, 22),
          "keep: measured again on schedule after the restore");
    /* the measure pays: the verdict flips, back on, nothing kept after */
    w = pays(22);
    c = rd_occ_pay_window(&p, &w, line, sizeof(line));
    CHECK(c == RD_OCC_PAY_BACK_ON && p.on && !p.leftOut &&
              strstr(line, "cull: the occlusion test back on in stage 22: measured again") == line,
          "keep: the measure after a restore flips it (%d): %s", c, line);
    w = pays(23);
    (void)feed(&p, &w, 1);
    w = bridge(22);
    c = rd_occ_pay_window(&p, &w, line, sizeof(line));
    CHECK(c == RD_OCC_PAY_SAME && p.on && !p.leftOut && p.costly == 1u && p.restores == 1u,
          "keep: 22 back on is not kept as left out: on, judged from 0 (%d)", c);

    /* a measure due when the stage is left: taken at the re-entry */
    rd_occ_pay_init(&p);
    w = bridge(40);
    (void)feed(&p, &w, 2);
    w = offWin(40);
    (void)feed(&p, &w, (int)RD_OCC_PAY_RECHECK);
    CHECK(p.on && p.leftOut, "due: the measure due in 40");
    w = pays(41);
    (void)feed(&p, &w, 3);
    CHECK(!rd_occ_pay_left_out_in(&p, 40), "due: the render side runs the test in 40");
    w = bridge(40);
    c = rd_occ_pay_window(&p, &w, line, sizeof(line));
    /* the entry window is the measure: still costly, left out again */
    CHECK(c == RD_OCC_PAY_RESTORED && !p.on && p.leftOut && p.since == 0u &&
              strstr(line, "; measured again in its next window of play") != NULL,
          "due: 40 again: measured in its first window (%d): %s", c, line);
    /* and the measure can flip it: left 41 with a due measure, it pays */
    w = offWin(40);
    (void)feed(&p, &w, (int)RD_OCC_PAY_RECHECK);
    w = pays(41);
    (void)feed(&p, &w, 1);
    w = pays(40);
    c = rd_occ_pay_window(&p, &w, line, sizeof(line));
    CHECK(c == RD_OCC_PAY_BACK_ON && p.on && !p.leftOut &&
              strstr(line, "cull: the occlusion test left out in stage 40 again, the verdict kept "
                           "from earlier in the run: ") == line &&
              strstr(line, "; measured again in its next window of play; then the occlusion test "
                           "back on in stage 40: measured again it took 0.20 ms") != NULL,
          "due: a paying measure at the re-entry: back on, both in the line (%d): %s", c, line);
    printf("  due: rd: %s\n", line);

    /* stages in the table, random visits: per stage at most two decision
       changes in any RD_OCC_PAY_WINDOWS + RD_OCC_PAY_RECHECK + 1 of its
       windows (a restore is not a decision) */
    enum { N = 20000, S = 3 };

    static int at[S][N];
    int nAt[S] = {0, 0, 0}, seen[S] = {0, 0, 0};
    uint32_t rng = 88172645u;
    rd_occ_pay_init(&p);
    int stage = 0;
    for (int i = 0; i < N; i++) {
        rng ^= rng << 13;
        rng ^= rng >> 17;
        rng ^= rng << 5;
        if (rng % 7u == 0u) {
            stage = (int)((rng >> 8) % S);
        }
        const int32_t st = 60 + stage;
        const uint32_t k = (rng >> 4) % 4u;
        RdOccPayWin r = k == 0 || k == 3 ? bridge(st) : k == 1 ? pays(st) : even(st);
        if (rd_occ_pay_left_out_in(&p, st)) {
            r = offWin(st); /* the render side: no test while left out */
        }
        const int32_t before = p.stage;
        c = rd_occ_pay_window(&p, &r, line, sizeof(line));
        if (before == st && (c == RD_OCC_PAY_LEFT_OUT || c == RD_OCC_PAY_BACK_ON)) {
            at[stage][nAt[stage]++] = seen[stage];
        }
        seen[stage]++;
    }
    const int span = (int)(RD_OCC_PAY_WINDOWS + RD_OCC_PAY_RECHECK + 1u);
    int worst = 0, total = 0;
    for (int q = 0; q < S; q++) {
        total += nAt[q];
        for (int a = 0; a < nAt[q]; a++) {
            int n = 0;
            for (int b = a; b < nAt[q] && at[q][b] < at[q][a] + span; b++) {
                n++;
            }
            worst = n > worst ? n : worst;
        }
    }
    CHECK(total > 6 && worst <= 2 && p.restores > 0u,
          "keep: no flapping over three stages: %d changes, at most %d in %d of a stage's windows, "
          "%u restores",
          total, worst, span, p.restores);
    printf("  keep: %d changes over %d windows of three stages, at most %d in any %d of a stage's, "
           "%u restores\n",
           total, N, worst, span, p.restores);
}

/* the measure's basis changed: every verdict forgotten */
static void checkForget(void)
{
    char line[RD_OCC_PAY_LINE], text[512];
    RdOccPay p;
    rd_occ_pay_init(&p);
    CHECK(!rd_occ_pay_forget(&p, "the preset changed", line, sizeof(line)) && line[0] == '\0',
          "forget: nothing left out: no line");
    RdOccPayWin w = bridge(22);
    (void)feed(&p, &w, 2);
    w = bridge(30);
    (void)feed(&p, &w, 2);
    CHECK(rd_occ_pay_left_out_in(&p, 22) && rd_occ_pay_left_out_in(&p, 30),
          "forget: left out in 22 and 30");
    w = bridge(31);
    (void)feed(&p, &w, 1); /* a costly window in the row */
    CHECK(rd_occ_pay_forget(&p, "the preset changed", line, sizeof(line)) && p.forgets == 1u,
          "forget: two stages left out: true");
    CHECK(strcmp(line,
                 "cull: the occlusion test's verdicts forgotten (the preset changed): it was "
                 "left out in 2 stages; every stage measured again from the next window") == 0,
          "forget: the line: %s", line);
    printf("  forget: rd: %s\n", line);
    CHECK(!rd_occ_pay_left_out_in(&p, 22) && !rd_occ_pay_left_out_in(&p, 30) && p.on &&
              !p.leftOut && p.costly == 0u && p.stage == -1,
          "forget: every stage runs the test, the row from 0");
    (void)rd_occ_pay_state_text(&p, text, sizeof(text));
    CHECK(text[0] == '\0', "forget: no state before the next window's stage: %s", text);
    /* 31 again: one costly window does not leave it out (its row was
       forgotten); 22 again: on, judged from 0, no restore */
    w = bridge(31);
    int c = rd_occ_pay_window(&p, &w, line, sizeof(line));
    CHECK(c == RD_OCC_PAY_SAME && p.on && p.costly == 1u, "forget: 31's row from 0 (%d)", c);
    w = bridge(22);
    c = rd_occ_pay_window(&p, &w, line, sizeof(line));
    CHECK(c == RD_OCC_PAY_SAME && p.on && !p.leftOut && p.restores == 0u && line[0] == '\0',
          "forget: 22 again starts on (%d): %s", c, line);
    /* the decision's own stage alone left out: one stage */
    (void)feed(&p, &w, 1);
    CHECK(p.leftOut && rd_occ_pay_forget(&p, NULL, line, sizeof(line)) &&
              strstr(line, "(the measure's basis changed): it was left out in 1 stage;") != NULL,
          "forget: one stage, no why: %s", line);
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
    checkStageOutside();
    checkKeep();
    checkForget();
    checkRule();
    return ico_check_summary("rd_occ_pay_test");
}
