/* rd_occ_pay_run_test.c: the renderer's half of the occlusion test's rule
 * (port/render/rd_occ_pay_run.c: the 10 s window summed from each replay's
 * record, rd__occ_pay_add, and decided at the block's end,
 * rd__occ_pay_block), CPU only, with rd_occ_pay.c's decision.  Each case
 * feeds records through rd__occ_pay_add two blocks running and reads the
 * decision the render thread would read (rd__occ_pay_runs) and the 10 s
 * state; each is built so that the window summed wrongly decides the other
 * way (REVIEW-platform M1's mutations):
 *   - the bridge's costly records: left out at the second block (control);
 *   - the same records without the play bit (a pause): not measured, on;
 *   - without the rule bit ([dev] cull set by hand): not measured, on;
 *   - without the ran bit (the test did not run in them): not measured, on;
 *   - two stages in one window: not measured, on;
 *   - a window whose GPU saving is tiny but whose walk saving pays: on (the
 *     walk's part of the rate summed); its GPU part alone costs: a window
 *     without the walk's time leaves it out;
 *   - OpenGL's GPU times, which hold the waits for the walk: the walk not
 *     counted twice (a saving of twice its size would keep the test); with a
 *     busy time in some of the records, those alone;
 *   - a device without GPU times: the test stays on, said in one line a run;
 *   - a paying block after a costly one: the row of costly windows ends;
 *   - a pause block, then two costly ones: left out at the third (the
 *     window cleared at each block's end: carried over, it would stay out
 *     of play and never measure);
 *   - records that differ within a window: the sums, not the last record;
 *   - each stage's verdict kept: left out in 22, a block of 23 runs the test
 *     there while 22 stays left out; 22 again restored with its line, the
 *     recheck on its schedule after it, a paying measure back on;
 *   - rd__occ_pay_forget: every stage runs the test at once, the next
 *     block's line, that block's window not measured (one costly block
 *     after it is still on), a test's start taking a pending ask;
 *   - the stage's own first windows, at 20, 60 and 144 pictures a second: a
 *     costly test gone 22 s into the stage wherever the blocks fall, never
 *     before two blocks' time; a stage that hides nothing at first and pays
 *     from 4 or 12 s on keeps it; one that pays from 25 s on has it back
 *     within three windows; one that never pays is measured again on the
 *     blocks' schedule; one kept on by a measure is the blocks' alone;
 *   - the table's last row kept over a stage change, the first number past
 *     it forgotten as before the table. */
#include "rd_occ_pay.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "../../test/ico_check.h"
#include "rd_internal.h"

static char s_log[RD_OCC_PAY_LINE];

void rd__log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(s_log, sizeof(s_log), fmt, ap);
    va_end(ap);
}

static double s_now;

double rd__now_ms(void)
{
    return s_now;
}

static const uint8_t ALL = RD_OCC_PAY_REC_RAN | RD_OCC_PAY_REC_PLAY | RD_OCC_PAY_REC_RULE;

/* the Waterfall's bridge (issue 230's worst block): 3.02 ms, 6 hidden,
   list 0 0.83 ms and the pre-pass 1.01 ms over 515 draws, the walk 1.91 ms */
static RdPerfRecord bridge(int32_t stage, uint8_t bits)
{
    RdPerfRecord r;
    memset(&r, 0, sizeof(r));
    r.occPay = bits;
    r.abStage = stage;
    r.cullHizMs = 3.02;
    r.cullOccluded = 6;
    r.gpuValid = 1;
    r.gpuListMs[0] = 0.83;
    r.gpuPrepassMs = 1.01;
    r.occList0Kept = 515;
    r.walkListMs[0] = 1.91;
    return r;
}

/* the rule from its start (every count forgotten) */
static void fresh(void)
{
    rd__occ_pay_set_forced(-1);
    s_log[0] = '\0';
}

/* one block of n copies of r, then its end; the 10 s state into state */
static void block(const RdPerfRecord *r, int n, char *state, size_t cap)
{
    size_t at = 0;
    for (int i = 0; i < n; i++) {
        rd__occ_pay_add(r);
    }
    state[0] = '\0';
    rd__occ_pay_block(state, cap, &at);
}

static void checkControl(void)
{
    char st[512];
    fresh();
    const RdPerfRecord r = bridge(22, ALL);
    block(&r, 100, st, sizeof(st));
    CHECK(rd__occ_pay_runs(22, true), "control: on after one costly block: %s", st);
    block(&r, 100, st, sizeof(st));
    CHECK(!rd__occ_pay_runs(22, true) && strstr(st, "left out in stage 22") != NULL,
          "control: left out at the second: %s", st);
    CHECK(strstr(s_log, "left out in stage 22") != NULL, "control: its line: %s", s_log);
}

/* records the window must not measure: two blocks of the bridge's numbers
   with one bit missing or two stages: the test stays on, "not measured" */
static void checkNotMeasured(const char *what, uint8_t bits, bool twoStages)
{
    char st[512];
    fresh();
    for (int b = 0; b < 2; b++) {
        for (int i = 0; i < 100; i++) {
            const RdPerfRecord r = bridge(twoStages && i % 2 ? 23 : 22, bits);
            rd__occ_pay_add(&r);
        }
        size_t at = 0;
        st[0] = '\0';
        rd__occ_pay_block(st, sizeof(st), &at);
    }
    CHECK(rd__occ_pay_runs(22, true) && rd__occ_pay_runs(23, true), "%s: still on: %s", what, st);
    CHECK(s_log[0] == '\0', "%s: no line: %s", what, s_log);
    /* "not measured yet" (no state at all where no record was under the
       rule: no stage known) */
    CHECK(strstr(st, "last measured") == NULL, "%s: no window measured: %s", what, st);
}

/* the walk's part of the saving: 10 hidden draws a replay, the GPU at
   0.0002 ms a draw, the walk at 0.02 ms a draw (2.0 ms over 100 drawn):
   saving 0.202 ms against a 0.5 ms test, within 5 times: pays.  The GPU's
   part alone (0.002 ms) is 250 times: a window that lost the walk's sums
   would leave the test out at the second block */
static void checkWalk(void)
{
    char st[512];
    RdPerfRecord r;
    fresh();
    memset(&r, 0, sizeof(r));
    r.occPay = ALL;
    r.abStage = 7;
    r.cullHizMs = 0.5;
    r.cullOccluded = 10;
    r.gpuValid = 1;
    r.gpuListMs[0] = 0.01;
    r.gpuPrepassMs = 0.01;
    r.occList0Kept = 100;
    r.walkListMs[0] = 2.0;
    block(&r, 100, st, sizeof(st));
    block(&r, 100, st, sizeof(st));
    CHECK(rd__occ_pay_runs(7, true) && strstr(st, "on in stage 7") != NULL,
          "walk: the walk's saving keeps it on: %s", st);
    /* the same without the walk's time: costs, left out */
    fresh();
    r.walkListMs[0] = 0.0;
    block(&r, 100, st, sizeof(st));
    block(&r, 100, st, sizeof(st));
    CHECK(!rd__occ_pay_runs(7, true), "walk: without it, left out: %s", st);
}

/* OpenGL: 10 hidden draws a replay, list 0's walk 2.0 ms over 100 draws and
   its span 2.0 ms, the GPU waiting for the walk: 0.2 ms saved against 3.0 ms
   of test, 15 times: costs.  Walk and span added up: 0.4 ms, 7.5 times: even,
   the test kept on */
static void checkWaits(void)
{
    char st[512];
    RdPerfRecord r;
    fresh();
    memset(&r, 0, sizeof(r));
    r.occPay = ALL;
    r.abStage = 32;
    r.cullHizMs = 3.0;
    r.cullOccluded = 10;
    r.gpuValid = r.gpuWaits = 1;
    r.gpuListMs[0] = 2.0;
    r.occList0Kept = 100;
    r.walkListMs[0] = 2.0;
    block(&r, 100, st, sizeof(st));
    block(&r, 100, st, sizeof(st));
    CHECK(!rd__occ_pay_runs(32, true) && strstr(st, "3.00 ms against 0.200 ms saved") != NULL &&
              strstr(s_log, "pre-pass, its waits for the walk taken out") != NULL,
          "waits: the walk counted once: %s: %s", st, s_log);
    /* a GPU slower than the walk: what is over it is its own */
    fresh();
    r.gpuListMs[0] = 5.0;
    block(&r, 100, st, sizeof(st));
    CHECK(strstr(st, "3.00 ms against 0.500 ms saved") != NULL, "waits: a slow GPU: %s", st);
    /* the same stamps where a list is handed over whole: the GPU's work */
    fresh();
    r.gpuListMs[0] = 2.0;
    r.gpuWaits = 0;
    block(&r, 100, st, sizeof(st));
    block(&r, 100, st, sizeof(st));
    CHECK(rd__occ_pay_runs(32, true) && strstr(st, "3.00 ms against 0.400 ms saved") != NULL,
          "waits: none: %s", st);
    /* one replay in five with a busy time: 1.0 ms of the 2.0 */
    fresh();
    r.gpuWaits = 1;
    RdPerfRecord busy = r;
    busy.gpuBusyValid = 1;
    busy.gpuBusyListMs[0] = 1.0;
    for (int i = 0; i < 100; i++) {
        rd__occ_pay_add(i % 5 == 0 ? &busy : &r);
    }
    size_t at = 0;
    st[0] = '\0';
    rd__occ_pay_block(st, sizeof(st), &at);
    CHECK(strstr(st, "3.00 ms against 0.300 ms saved") != NULL, "waits: the busy times: %s", st);
}

/* no GPU times: never measured, on, one line a run */
static void checkUntimed(void)
{
    char st[512];
    fresh();
    RdPerfRecord r = bridge(22, ALL);
    r.gpuValid = 0;
    block(&r, 119, st, sizeof(st));
    CHECK(s_log[0] == '\0', "untimed: said after 119: %s", s_log);
    block(&r, 1, st, sizeof(st));
    CHECK(strcmp(s_log, "cull: the occlusion test not measured in play: the graphics device gives "
                        "no GPU times (120 pictures in a row): it stays on in stage 22, and as it "
                        "is in every other") == 0,
          "untimed: the line: %s", s_log);
    s_log[0] = '\0';
    const RdPerfRecord t = bridge(22, ALL);
    rd__occ_pay_add(&t);
    block(&r, 300, st, sizeof(st));
    CHECK(s_log[0] == '\0' && rd__occ_pay_runs(22, true), "untimed: said again: %s", s_log);
    /* a picture without a time now and then, and those out of play */
    fresh();
    for (int i = 0; i < 400; i++) {
        rd__occ_pay_add(i % 100 ? &r : &t);
    }
    r.occPay = RD_OCC_PAY_REC_RAN | RD_OCC_PAY_REC_RULE;
    block(&r, 300, st, sizeof(st));
    CHECK(s_log[0] == '\0', "untimed: said where times come: %s", s_log);
}

/* the window cleared at the block's end: costly, then paying (56 hidden for
   0.4 ms), then costly: never two costly windows in a row, so on; summed
   with the block before, the paying block would cost (the bridge's 3.02 ms
   averaged in) and make two in a row */
static void checkCleared(void)
{
    char st[512];
    RdPerfRecord pay;
    fresh();
    const RdPerfRecord cost = bridge(22, ALL);
    memset(&pay, 0, sizeof(pay));
    pay.occPay = ALL;
    pay.abStage = 22;
    pay.cullHizMs = 0.4;
    pay.cullOccluded = 56;
    pay.gpuValid = 1;
    pay.gpuListMs[0] = 0.97;
    pay.gpuPrepassMs = 0.68;
    pay.occList0Kept = 294;
    pay.walkListMs[0] = 1.27;
    block(&cost, 100, st, sizeof(st));
    block(&pay, 100, st, sizeof(st));
    CHECK(rd__occ_pay_runs(22, true) && strstr(st, "0 of 2 costly") != NULL,
          "cleared: the paying block ends the row: %s", st);
    block(&cost, 100, st, sizeof(st));
    CHECK(rd__occ_pay_runs(22, true), "cleared: one costly again, on: %s", st);
}

/* each block a window of its own: a pause block (no play bit), then two
   costly blocks in play: left out at the third block; a window carried
   over the block's end would stay "not in play" and never measure */
static void checkAfterPause(void)
{
    char st[512];
    fresh();
    const RdPerfRecord pause = bridge(22, RD_OCC_PAY_REC_RAN | RD_OCC_PAY_REC_RULE);
    const RdPerfRecord cost = bridge(22, ALL);
    block(&pause, 100, st, sizeof(st));
    block(&cost, 100, st, sizeof(st));
    CHECK(rd__occ_pay_runs(22, true), "after a pause: one costly block, on: %s", st);
    block(&cost, 100, st, sizeof(st));
    CHECK(!rd__occ_pay_runs(22, true), "after a pause: two costly blocks, left out: %s", st);
}

/* the window is the block's sums, not its last record: 99 costly records
   and one paying one last still cost; 99 paying and one costly last pay */
static void checkSums(void)
{
    char st[512];
    RdPerfRecord pay;
    fresh();
    const RdPerfRecord cost = bridge(22, ALL);
    pay = cost;
    pay.cullHizMs = 0.1;
    pay.cullOccluded = 60;
    for (int b = 0; b < 2; b++) {
        for (int i = 0; i < 99; i++) {
            rd__occ_pay_add(&cost);
        }
        rd__occ_pay_add(&pay);
        size_t at = 0;
        rd__occ_pay_block(st, sizeof(st), &at);
    }
    CHECK(!rd__occ_pay_runs(22, true), "sums: 99 costly and one paying last: left out: %s", st);
    fresh();
    for (int b = 0; b < 2; b++) {
        for (int i = 0; i < 99; i++) {
            rd__occ_pay_add(&pay);
        }
        rd__occ_pay_add(&cost);
        size_t at = 0;
        rd__occ_pay_block(st, sizeof(st), &at);
    }
    CHECK(rd__occ_pay_runs(22, true), "sums: 99 paying and one costly last: on: %s", st);
}

/* a paying record of stage (56 hidden for 0.4 ms) */
static RdPerfRecord paying(int32_t stage)
{
    RdPerfRecord r = bridge(stage, ALL);
    r.cullHizMs = 0.4;
    r.cullOccluded = 56;
    r.gpuListMs[0] = 0.97;
    r.gpuPrepassMs = 0.68;
    r.occList0Kept = 294;
    r.walkListMs[0] = 1.27;
    return r;
}

/* each stage's verdict kept for the run, as the render thread reads it */
static void checkKept(void)
{
    char st[512];
    fresh();
    const RdPerfRecord cost = bridge(22, ALL);
    block(&cost, 100, st, sizeof(st));
    block(&cost, 100, st, sizeof(st));
    CHECK(!rd__occ_pay_runs(22, true), "kept: left out in 22: %s", st);
    const RdPerfRecord pay23 = paying(23);
    block(&pay23, 100, st, sizeof(st));
    CHECK(!rd__occ_pay_runs(22, true) && rd__occ_pay_runs(23, true) &&
              strstr(st, "; occlusion test: on in stage 23 (") == st &&
              strstr(st, "; kept for the run: left out in 1 other stage") != NULL,
          "kept: in 23 the test runs, 22 still left out: %s", st);
    CHECK(strstr(s_log, "stage 22 keeps its verdict, left out, for the run") != NULL,
          "kept: the line at 23: %s", s_log);
    /* back in 22: the render side left the test out from its first replay
       (no ran bit): restored, its line */
    const RdPerfRecord off22 = bridge(22, RD_OCC_PAY_REC_PLAY | RD_OCC_PAY_REC_RULE);
    s_log[0] = '\0';
    block(&off22, 100, st, sizeof(st));
    CHECK(!rd__occ_pay_runs(22, true) &&
              strstr(s_log, "cull: the occlusion test left out in stage 22 again, the verdict kept "
                            "from earlier in the run: when it was made it took 3.02 ms") == s_log &&
              strstr(s_log, "measured again after 18 more windows of play") != NULL,
          "kept: 22 again: restored: %s", s_log);
    CHECK(strstr(st, "; occlusion test: left out in stage 22 (last measured 3.02 ms against 0.044 "
                     "ms saved; measured again after 17 more windows of play)") == st,
          "kept: the state after the restore: %s", st);
    /* the recheck on its schedule: 16 more blocks of play left out, then
       the 17th makes the next block a measure */
    for (int i = 0; i < 16; i++) {
        block(&off22, 100, st, sizeof(st));
    }
    CHECK(!rd__occ_pay_runs(22, true), "kept: not measured before its schedule: %s", st);
    block(&off22, 100, st, sizeof(st));
    CHECK(rd__occ_pay_runs(22, true) && strstr(st, "measured again in stage 22") != NULL,
          "kept: measured again on schedule after the restore: %s", st);
    /* it pays now: back on, and 22 is no longer kept as left out */
    const RdPerfRecord pay22 = paying(22);
    block(&pay22, 100, st, sizeof(st));
    CHECK(rd__occ_pay_runs(22, true) &&
              strstr(s_log, "cull: the occlusion test back on in stage 22: measured again") ==
                  s_log,
          "kept: the measure flips it: %s", s_log);
    block(&pay23, 100, st, sizeof(st));
    CHECK(rd__occ_pay_runs(22, true) && rd__occ_pay_runs(23, true) &&
              strstr(st, "kept for the run") == NULL,
          "kept: nothing left out anywhere: %s", st);
}

/* rd__occ_pay_forget: the render side at once, the decision at the block */
static void checkForget(void)
{
    char st[512];
    fresh();
    const RdPerfRecord c22 = bridge(22, ALL), c23 = bridge(23, ALL);
    block(&c22, 100, st, sizeof(st));
    block(&c22, 100, st, sizeof(st));
    block(&c23, 100, st, sizeof(st));
    block(&c23, 100, st, sizeof(st));
    CHECK(!rd__occ_pay_runs(22, true) && !rd__occ_pay_runs(23, true),
          "forget: left out in 22 and 23");
    rd__occ_pay_forget("the preset changed");
    CHECK(rd__occ_pay_runs(22, true) && rd__occ_pay_runs(23, true),
          "forget: the render thread runs the test from the next replay");
    s_log[0] = '\0';
    block(&c22, 100, st, sizeof(st));
    CHECK(strcmp(s_log,
                 "cull: the occlusion test's verdicts forgotten (the preset changed): it was "
                 "left out in 2 stages; every stage measured again from the next window") == 0,
          "forget: the line: %s", s_log);
    /* the window that held the change is not measured: no costly window in
       the row yet */
    CHECK(rd__occ_pay_runs(22, true) &&
              strstr(st, "; occlusion test: on in stage 22 (last measured 3.02 ms against 0.044 ms "
                         "saved; 0 of 2 costly windows in a row)") == st,
          "forget: its window not measured: %s", st);
    block(&c22, 100, st, sizeof(st));
    CHECK(rd__occ_pay_runs(22, true), "forget: one costly window after it: on: %s", st);
    block(&c22, 100, st, sizeof(st));
    CHECK(!rd__occ_pay_runs(22, true) && rd__occ_pay_runs(23, true),
          "forget: measured again from 0: left out in 22 at the second, 23 forgotten: %s", st);
    /* an ask with nothing left out: no line, and fresh() drops a pending one */
    fresh();
    rd__occ_pay_forget("the scene's resolution changed");
    block(&c22, 100, st, sizeof(st));
    CHECK(s_log[0] == '\0' && strstr(st, "not measured yet") != NULL,
          "forget: nothing left out: no line, the window not measured: %s", st);
    rd__occ_pay_forget("the scene's resolution changed");
    fresh();
    block(&c22, 100, st, sizeof(st));
    CHECK(strstr(st, "1 of 2 costly") != NULL, "forget: a test's start takes a pending ask: %s",
          st);
}

/* the table's bounds as the render thread reads them */
static void checkBounds(void)
{
    char st[512];
    fresh();
    const int32_t last = (int32_t)RD_OCC_PAY_STAGES - 1, past = (int32_t)RD_OCC_PAY_STAGES;
    const RdPerfRecord a = bridge(last, ALL), b = bridge(past, ALL), c = bridge(past + 1, ALL);
    block(&a, 100, st, sizeof(st));
    block(&a, 100, st, sizeof(st));
    block(&b, 100, st, sizeof(st));
    block(&b, 100, st, sizeof(st));
    CHECK(!rd__occ_pay_runs(last, true) && !rd__occ_pay_runs(past, true),
          "bounds: left out in %d and %d", last, past);
    block(&c, 100, st, sizeof(st));
    CHECK(!rd__occ_pay_runs(last, true) && rd__occ_pay_runs(past, true) &&
              rd__occ_pay_runs(past + 1, true) && rd__occ_pay_runs(-1, true),
          "bounds: %d kept, %d forgotten at the stage change as before", last, past);
    fresh();
    CHECK(rd__occ_pay_runs(last, true), "bounds: a test's start clears the table");
}

/* a stage entered enterMs into a block, played at fps for playS seconds: its
   test costs until paysMs of play, then pays; costly again from costsMs on.
   When the test was first left out and first back on after that, in s of the
   stage's play, -1 never */
typedef struct Stage {
    double fps, enterMs, paysMs, costsMs, playS;
} Stage;

static void playStage(const Stage *g, double *out, double *back)
{
    fresh();
    *out = *back = -1.0;
    const double t0 = s_now, enter = t0 + g->enterMs;
    double blockAt = t0 + 10000.0;
    const RdPerfRecord other = bridge(21, ALL);
    for (double t = t0; t < enter + g->playS * 1000.0; t += 1000.0 / g->fps) {
        s_now = t;
        if (t >= blockAt) {
            char st[512];
            size_t at = 0;
            rd__occ_pay_block(st, sizeof(st), &at);
            blockAt += 10000.0;
        }
        if (t < enter) {
            rd__occ_pay_add(&other);
            continue;
        }
        const double in = t - enter;
        RdPerfRecord r = in >= g->paysMs && in < g->costsMs ? paying(22) : bridge(22, ALL);
        const bool runs = rd__occ_pay_runs(22, true);
        if (!runs) {
            r.occPay &= (uint8_t)~RD_OCC_PAY_REC_RAN;
            r.cullHizMs = 0.0;
            r.cullOccluded = 0;
        }
        rd__occ_pay_add(&r);
        if (!runs && *out < 0.0) {
            *out = in / 1000.0;
        } else if (runs && *out >= 0.0 && *back < 0.0) {
            *back = in / 1000.0;
        }
    }
    s_now += 1000.0;
}

/* the stage's own first windows, wherever the blocks fall */
static void checkFirst(void)
{
    static const double kFps[3] = {20.0, 60.0, 144.0};
    const double never = 1e12;
    for (int f = 0; f < 3; f++) {
        for (double enter = 500.0; enter < 10000.0; enter += 3000.0) {
            double out, back;
            Stage g = {kFps[f], enter, never, never, 60.0};
            playStage(&g, &out, &back);
            CHECK(out >= 20.0 && out <= 22.5, "%.0f fps: costly: left out at %.1f s", g.fps, out);
            /* it hides nothing at first */
            for (int k = 0; k < 2; k++) {
                g.paysMs = k ? 12000.0 : 4000.0;
                g.playS = 60.0;
                playStage(&g, &out, &back);
                CHECK(out < 0.0, "%.0f fps: pays from %.0f s on: left out at %.1f s", g.fps,
                      g.paysMs / 1000.0, out);
            }
            /* it pays only after it was left out: back within three windows */
            g.paysMs = 25000.0;
            g.playS = 90.0;
            playStage(&g, &out, &back);
            CHECK(out > 0.0 && back > out && back <= 25.0 + 30.0 &&
                      strstr(s_log, "back on in stage 22") != NULL,
                  "%.0f fps: pays from 25 s on: out at %.1f s, back at %.1f s: %s", g.fps, out,
                  back, s_log);
        }
        /* kept on at 12 s, costly from 13 s on: two whole blocks, no less */
        for (double enter = 500.0; enter < 10000.0; enter += 3000.0) {
            double out, back;
            const Stage g = {kFps[f], enter, 0.0, 13000.0, 60.0};
            playStage(&g, &out, &back);
            CHECK(out >= 13.0 + 18.0, "%.0f fps: costly from 13 s on: left out at %.1f s", g.fps,
                  out);
        }
        printf("  %.0f fps: gone after 20 to 22.5 s, kept where it pays from 4 or 12 s on, back "
               "where it pays from 25 s on\n",
               kFps[f]);
    }
}

/* a first look that finds it costly still: then the blocks' schedule, the
   second measure no later than 18 windows from the first "out" */
static void checkSecond(void)
{
    fresh();
    const RdPerfRecord on = bridge(22, ALL),
                       off = bridge(22, RD_OCC_PAY_REC_PLAY | RD_OCC_PAY_REC_RULE);
    const double t0 = s_now;
    double turned[4] = {0};
    int n = 0;
    bool was = true;
    for (int i = 0; i < 20 * 240 && n < 4; i++) {
        s_now = t0 + 50.0 * i;
        if (i % 200 == 199) {
            char st[512];
            size_t at = 0;
            rd__occ_pay_block(st, sizeof(st), &at);
        }
        const bool runs = rd__occ_pay_runs(22, true);
        if (runs != was) {
            turned[n++] = (s_now - t0) / 1000.0;
            was = runs;
        }
        rd__occ_pay_add(runs ? &on : &off);
    }
    CHECK(n == 4 && turned[1] - turned[0] <= 10.5 && turned[2] - turned[1] <= 10.5 &&
              turned[3] - turned[0] >= 160.0 && turned[3] - turned[0] <= 180.5,
          "second: out %.1f, looked at %.1f, out %.1f, measured %.1f s", turned[0], turned[1],
          turned[2], turned[3]);
}

int main(void)
{
    checkFirst();
    checkSecond();
    checkControl();
    checkNotMeasured("not in play (a pause)", RD_OCC_PAY_REC_RAN | RD_OCC_PAY_REC_RULE, false);
    checkNotMeasured("not under the rule", RD_OCC_PAY_REC_RAN | RD_OCC_PAY_REC_PLAY, false);
    checkNotMeasured("the test not run", RD_OCC_PAY_REC_PLAY | RD_OCC_PAY_REC_RULE, false);
    checkNotMeasured("two stages in one window", ALL, true);
    checkWalk();
    checkWaits();
    checkUntimed();
    checkCleared();
    checkAfterPause();
    checkSums();
    checkKept();
    checkForget();
    checkBounds();
    return ico_check_summary("rd_occ_pay_run_test");
}
