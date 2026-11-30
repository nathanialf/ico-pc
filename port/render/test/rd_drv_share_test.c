/* rd_drv_share_test.c: the driver's recording time's words and block
 * (port/render/rd_drv_share.c), CPU only, from made-up sums:
 *   - no picture seen: nothing; none timed: "none of the N pictures timed";
 *   - a block of two timed pictures in 16: each kind's milliseconds a
 *     picture with the timer's own cost a call taken off each call, the
 *     calls a picture and the time a call, word for word; a kind whose
 *     calls took less than the timer's cost at 0.00; a kind without calls
 *     left out;
 *   - the text cut to fit, ended;
 *   - the sums of two reads, and of a new device's (a count below its
 *     earlier read: taken whole);
 *   - two replays' notes summed into the block's words (the sums, not the
 *     last note), the block cleared after them: the next block writes
 *     nothing and leaves the text as it was. */
#include "rd_drv_share.h"

#include <string.h>

#include "../../test/ico_check.h"

/* frames timed of seen, the timer 50 ns a call (32 spans), draws 1444
 * calls at 1.55 us, pipeline binds 1348 at 1.05 us, other 4 at 30 ns */
static void block(RdDrvSums *s)
{
    memset(s, 0, sizeof(*s));
    s->frames = 2;
    s->seen = 16;
    s->timerSpans = 32;
    s->timerNs = 32u * 50u;
    s->calls[RHI_DRV_DRAW] = 1444;
    s->ns[RHI_DRV_DRAW] = 1444u * 1550u;
    s->calls[RHI_DRV_PIPELINE] = 1348;
    s->ns[RHI_DRV_PIPELINE] = 1348u * 1050u;
    s->calls[RHI_DRV_OTHER] = 4;
    s->ns[RHI_DRV_OTHER] = 4u * 30u;
}

static const char *const WANT =
    "the driver's recording on the render thread 1.76 ms a picture (timed on 2 of 16 pictures; "
    "1398 calls a picture, 1.26 us a call, the timer's own 0.05 us a call taken off): draws 1.08 "
    "(722 calls), pipeline binds 0.67 (674), other 0.00 (2); what a thread of its own for the "
    "driver's recording would take off the render thread";

static void checkWords(void)
{
    char out[1024];
    RdDrvSums s;
    memset(&s, 0, sizeof(s));
    memset(out, 'x', sizeof(out));
    CHECK(rd_drv_words(out, sizeof(out), &s) == 0u && out[0] == '\0', "no picture: %s", out);
    s.seen = 172;
    const size_t k = rd_drv_words(out, sizeof(out), &s);
    CHECK_STR(out, "the driver's recording on the render thread: none of the 172 pictures timed");
    CHECK(k == strlen(out), "none timed: length %zu of %zu", k, strlen(out));
    block(&s);
    const size_t n = rd_drv_words(out, sizeof(out), &s);
    CHECK_STR(out, WANT);
    CHECK(n == strlen(WANT), "block: length %zu, want %zu", n, strlen(WANT));
    CHECK(strstr(out, "state") == NULL && strstr(out, "passes") == NULL,
          "kinds without calls left out: %s", out);
}

static void checkCut(void)
{
    char out[41];
    RdDrvSums s;
    block(&s);
    memset(out, 'x', sizeof(out));
    const size_t n = rd_drv_words(out, sizeof(out), &s);
    CHECK(n == 40u && out[40] == '\0' && strncmp(out, WANT, 40) == 0, "cut to fit: %zu \"%.41s\"",
          n, out);
}

static void checkSums(void)
{
    RhiStats a, b;
    memset(&a, 0, sizeof(a));
    memset(&b, 0, sizeof(b));
    a.driverNs[RHI_DRV_DRAW] = 100;
    a.driverCalls[RHI_DRV_DRAW] = 3;
    a.driverFrames = 1;
    a.driverFramesSeen = 5;
    a.driverTimerNs = 64;
    a.driverTimerSpans = 16;
    b = a;
    b.driverNs[RHI_DRV_DRAW] = 350;
    b.driverCalls[RHI_DRV_DRAW] = 8;
    b.driverCalls[RHI_DRV_PASS] = 2;
    b.driverFrames = 2;
    b.driverFramesSeen = 13;
    b.driverTimerNs = 100;
    b.driverTimerSpans = 32;
    RdDrvSums d;
    rd_drv_sums_of(&d, &b, &a);
    CHECK(d.ns[RHI_DRV_DRAW] == 250u && d.calls[RHI_DRV_DRAW] == 5u &&
              d.calls[RHI_DRV_PASS] == 2u && d.frames == 1u && d.seen == 8u && d.timerNs == 36u &&
              d.timerSpans == 16u,
          "the change of two reads: ns %llu calls %llu/%llu frames %llu of %llu timer %llu/%llu",
          (unsigned long long)d.ns[RHI_DRV_DRAW], (unsigned long long)d.calls[RHI_DRV_DRAW],
          (unsigned long long)d.calls[RHI_DRV_PASS], (unsigned long long)d.frames,
          (unsigned long long)d.seen, (unsigned long long)d.timerNs,
          (unsigned long long)d.timerSpans);
    /* a new device: its counts from 0, below the earlier read */
    RhiStats c;
    memset(&c, 0, sizeof(c));
    c.driverCalls[RHI_DRV_DRAW] = 2;
    c.driverFramesSeen = 1;
    c.driverFrames = 1;
    rd_drv_sums_of(&d, &c, &b);
    CHECK(d.calls[RHI_DRV_DRAW] == 2u && d.seen == 1u && d.frames == 1u &&
              d.ns[RHI_DRV_DRAW] == 0u && d.calls[RHI_DRV_PASS] == 0u,
          "a new device's counts taken whole: calls %llu seen %llu frames %llu",
          (unsigned long long)d.calls[RHI_DRV_DRAW], (unsigned long long)d.seen,
          (unsigned long long)d.frames);
}

static void checkBlock(void)
{
    /* two replays: the block's sums are the made-up block's */
    RdDrvSums want;
    block(&want);
    RhiStats z, h, f;
    memset(&z, 0, sizeof(z));
    memset(&h, 0, sizeof(h));
    for (int k = 0; k < RHI_DRV_KINDS; k++) {
        h.driverNs[k] = want.ns[k] / 2u;
        h.driverCalls[k] = want.calls[k] / 2u;
    }
    h.driverFrames = 1;
    h.driverFramesSeen = 9;
    h.driverTimerNs = want.timerNs / 2u;
    h.driverTimerSpans = want.timerSpans / 2u;
    f = h;
    for (int k = 0; k < RHI_DRV_KINDS; k++) {
        f.driverNs[k] = want.ns[k];
        f.driverCalls[k] = want.calls[k];
    }
    f.driverFrames = want.frames;
    f.driverFramesSeen = want.seen;
    f.driverTimerNs = want.timerNs;
    f.driverTimerSpans = want.timerSpans;
    rd__drv_note(&h, &z);
    rd__drv_note(&f, &h);
    char text[1024] = "lead";
    size_t at = 4;
    rd__drv_block(text, sizeof(text), &at);
    CHECK(strncmp(text, "lead; ", 6) == 0 && strcmp(text + 6, WANT) == 0, "the block's words: %s",
          text);
    CHECK(at == strlen(text), "the block's length %zu of %zu", at, strlen(text));
    const size_t was = at;
    rd__drv_block(text, sizeof(text), &at);
    CHECK(at == was && strcmp(text + 6, WANT) == 0, "the block cleared: %zu %s", at, text);
}

int main(void)
{
    checkWords();
    checkCut();
    checkSums();
    checkBlock();
    return ico_check_summary("rd_drv_share_test");
}
