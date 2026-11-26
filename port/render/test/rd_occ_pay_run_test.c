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
 *   - a paying block after a costly one: the row of costly windows ends;
 *   - a pause block, then two costly ones: left out at the third (the
 *     window cleared at each block's end: carried over, it would stay out
 *     of play and never measure);
 *   - records that differ within a window: the sums, not the last record. */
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

int main(void)
{
    checkControl();
    checkNotMeasured("not in play (a pause)", RD_OCC_PAY_REC_RAN | RD_OCC_PAY_REC_RULE, false);
    checkNotMeasured("not under the rule", RD_OCC_PAY_REC_RAN | RD_OCC_PAY_REC_PLAY, false);
    checkNotMeasured("the test not run", RD_OCC_PAY_REC_PLAY | RD_OCC_PAY_REC_RULE, false);
    checkNotMeasured("two stages in one window", ALL, true);
    checkWalk();
    checkCleared();
    checkAfterPause();
    checkSums();
    return ico_check_summary("rd_occ_pay_run_test");
}
