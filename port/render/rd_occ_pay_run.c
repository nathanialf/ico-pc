/* rd_occ_pay_run.c: the occlusion test kept only where it pays, the
 * renderer's side (rd_occ_pay.h: the rule; rd_occ_pay.c: the decision).
 *
 * Threads: the game's step says whether the game is in play
 * (rd_occ_pay_play); the render thread reads it into each replay's record
 * (rd_vis.c rd__vis_frame) and asks whether the test runs
 * (rd__occ_pay_runs); the window's thread, which pops the records and
 * writes the 10 s block (rd_perf.c rd_perf_pop, rd_perf_backend_text), sums
 * the window and decides (rd__occ_pay_add, rd__occ_pay_block); whoever
 * changes the measure's basis asks for every verdict to be forgotten
 * (rd__occ_pay_forget: the game's thread, the render thread).  What crosses
 * a thread is an atomic: the play flag, the decision's stage the test is
 * left out in, the kept stages it is left out in (a bit each), the forget
 * asks and the test's forced decision. */
#include "rd_occ_pay.h"

#include <limits.h>
#include <stdio.h>
#include <string.h>

#include "rd_internal.h"

#define NO_STAGE INT32_MIN

static int s_play;                    /* __atomic: the game is in play (rd_occ_pay_play) */
static int32_t s_outStage = NO_STAGE; /* __atomic: the stage the test is left out in */
static int s_forced = -1;             /* __atomic: a test's decision (rd__occ_pay_set_forced) */
#define OUT_WORDS ((RD_OCC_PAY_STAGES + 63u) / 64u)
static uint64_t
    s_outBits[OUT_WORDS];       /* __atomic: the stages of the table the test is left out in */
static uint32_t s_forgetAsk;    /* __atomic: rd__occ_pay_forget's count */
static const char *s_forgetWhy; /* __atomic: the last ask's why (a literal) */

/* the window's thread's (rd_perf_pop, rd_perf_backend_text) */
static RdOccPay s_pay;
static bool s_made;
static RdOccPayWin s_win;
static bool s_winStage;                  /* s_win.stage holds a record's stage */
static char s_lastLine[RD_OCC_PAY_LINE]; /* the last decision line logged */
static uint32_t s_forgetSeen;            /* the asks taken (closeWindow) */
static int32_t s_runStage = NO_STAGE;    /* the last records' stage, all in its play */
static double s_runMs;                   /* its first one popped at */
static bool s_own;                       /* the window is one of the stage's own first ones */
static double s_ownMs;                   /* and began then */
static uint32_t s_untimed;               /* replays of play in a row without a GPU time */
static bool s_untimedSaid;               /* its line is out (once a run) */

static void newWindow(void)
{
    memset(&s_win, 0, sizeof(s_win));
    s_win.play = true;
    s_win.stage = -1;
    s_winStage = false;
}

static void made(void)
{
    if (!s_made) {
        s_made = true;
        rd_occ_pay_init(&s_pay);
        newWindow();
        s_runStage = NO_STAGE;
        s_own = false;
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
    if (out != NO_STAGE && out == stage) {
        return false;
    }
    if (stage < 0 || (uint32_t)stage >= RD_OCC_PAY_STAGES) {
        return true; /* outside the table: the decision's stage alone */
    }
    const uint64_t bits = __atomic_load_n(&s_outBits[(uint32_t)stage / 64u], __ATOMIC_ACQUIRE);
    return ((bits >> ((uint32_t)stage % 64u)) & 1u) == 0u;
}

/* every stage runs the test (a forget asked, the tests' start) */
static void clearOut(void)
{
    __atomic_store_n(&s_outStage, NO_STAGE, __ATOMIC_RELEASE);
    for (uint32_t i = 0; i < OUT_WORDS; i++) {
        __atomic_store_n(&s_outBits[i], 0u, __ATOMIC_RELEASE);
    }
}

void rd__occ_pay_forget(const char *why)
{
    __atomic_store_n(&s_forgetWhy, why, __ATOMIC_RELEASE);
    (void)__atomic_add_fetch(&s_forgetAsk, 1u, __ATOMIC_SEQ_CST);
    /* publish's fence pairs with this one: publish either sees the ask, or
       its bits are before this clear's in each word's order (a store
       buffer on x86 cannot hold its bits past the clear) */
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    clearOut(); /* from the next replay, before the block's end forgets */
}

/* the decision for the render thread: the decision's stage and each kept
   stage the test is left out in */
static void publish(void)
{
    __atomic_store_n(&s_outStage, s_pay.on ? NO_STAGE : s_pay.stage, __ATOMIC_RELEASE);
    for (uint32_t i = 0; i < OUT_WORDS; i++) {
        uint64_t bits = 0;
        for (uint32_t b = 0; b < 64u && i * 64u + b < RD_OCC_PAY_STAGES; b++) {
            if (rd_occ_pay_left_out_in(&s_pay, (int32_t)(i * 64u + b))) {
                bits |= (uint64_t)1u << b;
            }
        }
        __atomic_store_n(&s_outBits[i], bits, __ATOMIC_RELEASE);
    }
    /* an ask that came in meanwhile: its clear holds until the next block
       forgets.  The fence orders the stores above before the load below
       (release and acquire alone do not: on x86 the load may pass them in
       the store buffer, read the old count, and the bits land after the
       forget's clear); with rd__occ_pay_forget's fence, a forget either is
       seen here or clears after these bits */
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    if (__atomic_load_n(&s_forgetAsk, __ATOMIC_ACQUIRE) != s_forgetSeen) {
        clearOut();
    }
}

/* the window's end: the decision (its line logged), a new window */
static void closeWindow(void)
{
    char line[RD_OCC_PAY_LINE];
    const uint32_t ask = __atomic_load_n(&s_forgetAsk, __ATOMIC_ACQUIRE);
    if (ask != s_forgetSeen) {
        /* the basis changed in this window: every verdict forgotten, the
           window (replays of both sides of the change) not measured */
        s_forgetSeen = ask;
        if (rd_occ_pay_forget(&s_pay, __atomic_load_n(&s_forgetWhy, __ATOMIC_ACQUIRE), line,
                              sizeof(line))) {
            rd__log("%s", line);
            snprintf(s_lastLine, sizeof(s_lastLine), "%s", line);
        }
        s_win.play = false;
    }
    const int change = rd_occ_pay_window(&s_pay, &s_win, line, sizeof(line));
    if (change != RD_OCC_PAY_SAME && line[0]) {
        rd__log("%s", line);
        snprintf(s_lastLine, sizeof(s_lastLine), "%s", line);
    }
    publish();
    newWindow();
}

/* no GPU times: no window is ever measured, said once a run */
static void noteUntimed(const RdPerfRecord *r)
{
    s_untimed = r->gpuValid ? 0u : s_untimed < RD_OCC_PAY_UNTIMED ? s_untimed + 1u : s_untimed;
    if (s_untimed == RD_OCC_PAY_UNTIMED && !s_untimedSaid) {
        s_untimedSaid = true;
        rd__log("cull: the occlusion test not measured in play: the graphics device gives no GPU "
                "times (%u pictures in a row): it stays %s in stage %d, and as it is in every "
                "other",
                s_untimed, rd_occ_pay_left_out_in(&s_pay, r->abStage) ? "left out" : "on",
                (int)r->abStage);
    }
}

/* the replay's GPU time over list 0 and the pre-pass (rd_occ_pay.h) */
static void addGpu(const RdPerfRecord *r)
{
    if (!r->gpuValid || r->occList0Kept == 0) {
        return;
    }
    if (r->gpuWaits && !r->gpuBusyValid) {
        const double over = r->gpuListMs[0] - r->walkListMs[0];
        s_win.waitTimed++;
        s_win.waitMs += (over > 0.0 ? over : 0.0) + r->gpuPrepassMs;
        s_win.waitDraws += (double)r->occList0Kept;
        return;
    }
    s_win.timed++;
    s_win.gpuMs +=
        r->gpuWaits ? r->gpuBusyListMs[0] + r->gpuBusyPrepassMs : r->gpuListMs[0] + r->gpuPrepassMs;
    s_win.gpuDraws += (double)r->occList0Kept;
}

void rd__occ_pay_add(const RdPerfRecord *r)
{
    made();
    const uint8_t both = RD_OCC_PAY_REC_RULE | RD_OCC_PAY_REC_PLAY;
    const bool play = (r->occPay & both) == both && r->abStage >= 0;
    const double now = rd__now_ms();
    if (!play || r->abStage != s_runStage) {
        s_runStage = play ? r->abStage : NO_STAGE;
        s_runMs = now;
        s_own = false;
    }
    if (play && !s_own && now - s_runMs >= RD_OCC_PAY_SETTLE_MS &&
        rd_occ_pay_first(&s_pay, r->abStage)) {
        newWindow(); /* what came before is not measured */
        s_own = s_win.own = true;
        s_ownMs = now;
    } else if (s_own && now - s_ownMs >= RD_OCC_PAY_BLOCK_MS) {
        closeWindow();
        s_own = s_win.own = rd_occ_pay_first(&s_pay, r->abStage);
        s_ownMs = now;
        if (!s_own && s_pay.on) {
            s_win.play = false; /* the rest of this block is no whole window: not measured */
        }
    }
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
    addGpu(r);
    if (play) {
        noteUntimed(r);
    }
    s_win.walkMs += r->walkListMs[0];
    s_win.walkDraws += (double)r->occList0Kept;
}

void rd__occ_pay_block(char *out, size_t cap, size_t *at)
{
    made();
    if (__atomic_load_n(&s_forgetAsk, __ATOMIC_ACQUIRE) != s_forgetSeen) {
        s_runStage = NO_STAGE; /* the stage begins anew */
        s_own = false;
    }
    if (!s_own) {
        closeWindow();
    }
    if (out && at && *at < cap) {
        *at += rd_occ_pay_state_text(&s_pay, out + *at, cap - *at);
    }
}

const char *rd__occ_pay_last_line(void)
{
    return s_lastLine;
}

void rd__occ_pay_set_forced(int runs)
{
    __atomic_store_n(&s_forced, runs < 0 ? -1 : runs != 0, __ATOMIC_RELEASE);
    if (runs < 0) {
        s_made = false; /* every count and kept verdict forgotten */
        s_lastLine[0] = '\0';
        s_untimed = 0u;
        s_untimedSaid = false;
        s_forgetSeen = __atomic_load_n(&s_forgetAsk, __ATOMIC_ACQUIRE); /* asks before: taken */
        clearOut();
    }
}
