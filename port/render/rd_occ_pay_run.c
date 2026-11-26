/* rd_occ_pay_run.c: the occlusion test kept only where it pays, the
 * renderer's side (rd_occ_pay.h: the rule; rd_occ_pay.c: the decision).
 *
 * Threads: the game's step says whether the game is in play
 * (rd_occ_pay_play); the render thread reads it into each replay's record
 * (rd_vis.c rd__vis_frame) and asks whether the test runs
 * (rd__occ_pay_runs); the window's thread, which pops the records and
 * writes the 10 s block (rd_perf.c rd_perf_pop, rd_perf_backend_text), sums
 * the window and decides (rd__occ_pay_add, rd__occ_pay_block).  What
 * crosses a thread is an atomic: the play flag, the stage the test is left
 * out in, the test's forced decision and the report's counts. */
#include "rd_occ_pay.h"

#include <limits.h>
#include <stdio.h>
#include <string.h>

#include "rd_internal.h"

#define NO_STAGE INT32_MIN

static int s_play;                    /* __atomic: the game is in play (rd_occ_pay_play) */
static int32_t s_outStage = NO_STAGE; /* __atomic: the stage the test is left out in */
static int s_forced = -1;             /* __atomic: a test's decision (rd__occ_pay_set_forced) */
/* __atomic: the report's words (rd__occ_pay_key_text): windows measured,
   the changes, and whether it is left out now in s_outStage */
static uint32_t s_keyMeasured, s_keyLeftOuts, s_keyBackOns;

/* the window's thread's (rd_perf_pop, rd_perf_backend_text) */
static RdOccPay s_pay;
static bool s_made;
static RdOccPayWin s_win;
static bool s_winStage;                  /* s_win.stage holds a record's stage */
static char s_lastLine[RD_OCC_PAY_LINE]; /* the last decision line logged */

static void made(void)
{
    if (!s_made) {
        s_made = true;
        rd_occ_pay_init(&s_pay);
        memset(&s_win, 0, sizeof(s_win));
        s_win.play = true;
        s_win.stage = -1;
        s_winStage = false;
    }
}

void rd_occ_pay_play(int play)
{
    __atomic_store_n(&s_play, play != 0, __ATOMIC_RELEASE);
}

bool rd__occ_pay_in_play(void)
{
    return __atomic_load_n(&s_play, __ATOMIC_ACQUIRE) != 0;
}

bool rd__occ_pay_runs(int32_t stage, bool rule)
{
    const int forced = __atomic_load_n(&s_forced, __ATOMIC_ACQUIRE);
    if (forced >= 0) {
        return forced != 0;
    }
    if (!rule) {
        return true; /* [dev] cull set by hand, or a test's mode: as it says */
    }
    const int32_t out = __atomic_load_n(&s_outStage, __ATOMIC_ACQUIRE);
    return out == NO_STAGE || out != stage;
}

void rd__occ_pay_add(const RdPerfRecord *r)
{
    made();
    s_win.replays++;
    if (!(r->occPay & RD_OCC_PAY_REC_RULE)) {
        s_win.play = false;
        return;
    }
    s_win.ruled++;
    if (!(r->occPay & RD_OCC_PAY_REC_PLAY)) {
        s_win.play = false;
    }
    if (s_winStage && r->abStage != s_win.stage) {
        s_win.mixed = true;
    }
    s_win.stage = r->abStage;
    s_winStage = true;
    if (r->occPay & RD_OCC_PAY_REC_RAN) {
        s_win.tested++;
        s_win.testMs += r->cullHizMs;
        s_win.hidden += (double)r->cullOccluded;
    }
    if (r->gpuValid && r->occList0Kept > 0) {
        s_win.timed++;
        s_win.gpuMs += r->gpuListMs[0] + r->gpuPrepassMs;
        s_win.gpuDraws += (double)r->occList0Kept;
    }
    s_win.walkMs += r->walkListMs[0];
    s_win.walkDraws += (double)r->occList0Kept;
}

void rd__occ_pay_block(char *out, size_t cap, size_t *at)
{
    made();
    char line[RD_OCC_PAY_LINE];
    const int change = rd_occ_pay_window(&s_pay, &s_win, line, sizeof(line));
    if (change != RD_OCC_PAY_SAME && line[0]) {
        rd__log("%s", line);
        snprintf(s_lastLine, sizeof(s_lastLine), "%s", line);
    }
    __atomic_store_n(&s_outStage, s_pay.on ? NO_STAGE : s_pay.stage, __ATOMIC_RELEASE);
    __atomic_store_n(&s_keyMeasured, s_pay.measured, __ATOMIC_RELAXED);
    __atomic_store_n(&s_keyLeftOuts, s_pay.leftOuts, __ATOMIC_RELAXED);
    __atomic_store_n(&s_keyBackOns, s_pay.backOns, __ATOMIC_RELAXED);
    memset(&s_win, 0, sizeof(s_win));
    s_win.play = true;
    s_win.stage = -1;
    s_winStage = false;
    if (out && at && *at < cap) {
        *at += rd_occ_pay_state_text(&s_pay, out + *at, cap - *at);
    }
}

const char *rd__occ_pay_key_text(void)
{
    static char s_text[160];
    const uint32_t measured = __atomic_load_n(&s_keyMeasured, __ATOMIC_RELAXED);
    if (measured == 0) {
        return "";
    }
    const int32_t outStage = __atomic_load_n(&s_outStage, __ATOMIC_ACQUIRE);
    char now[48] = "on";
    if (outStage != NO_STAGE) {
        snprintf(now, sizeof(now), "left out in stage %d", (int)outStage);
    }
    snprintf(s_text, sizeof(s_text),
             " (the occlusion test measured in play over %u windows: left out %u, back on %u; "
             "now %s)",
             measured, __atomic_load_n(&s_keyLeftOuts, __ATOMIC_RELAXED),
             __atomic_load_n(&s_keyBackOns, __ATOMIC_RELAXED), now);
    return s_text;
}

const char *rd__occ_pay_last_line(void)
{
    return s_lastLine;
}

void rd__occ_pay_set_forced(int runs)
{
    __atomic_store_n(&s_forced, runs < 0 ? -1 : runs != 0, __ATOMIC_RELEASE);
    if (runs < 0) {
        s_made = false; /* every count forgotten */
        s_lastLine[0] = '\0';
        __atomic_store_n(&s_outStage, NO_STAGE, __ATOMIC_RELEASE);
        __atomic_store_n(&s_keyMeasured, 0u, __ATOMIC_RELAXED);
        __atomic_store_n(&s_keyLeftOuts, 0u, __ATOMIC_RELAXED);
        __atomic_store_n(&s_keyBackOns, 0u, __ATOMIC_RELAXED);
    }
}
