/* rhi_gl_sync_wait_test.c: the OpenGL backend's fence wait with a limit
 * (gl/gl_sync_wait.c, gl_device.c gl_wait_sync) on a stub fence and a fake
 * clock, CPU only: a fence that never signals ends at the limit (the GPU
 * hang limit, 15 s) in 50 ms slices with the pump between them and the 2 s
 * line once, instead of the loop without an end the rc2 code reading
 * found; one that signals after three slices returns at once with neither
 * line; a failed wait returns failed; no limit (the tests and tools) waits
 * out a 100 s fence in 1 s slices.
 * Issue 243 (rhi_patience.c, the hang limit 15 s): without evidence of a slow
 * and alive driver the limit is the hang limit, whatever came back within it;
 * on a device that compiles at a first draw it is 60 s: a fence that signals
 * after 25 s is no loss, its lines at 2 and 15 s, one that never signals ends
 * at 60 s, and after the 25 s the next may take 100 s, none more than 600 s;
 * that evidence is gone after 300 quick pictures in a row, when the start is
 * over and with the device, and a wait past the hang limit that came back on
 * another device (a compile that worked for 20 s) stretches it until then; the
 * calls the watchdog counts have a number each while they last.
 */
#include <stdio.h>
#include <string.h>

#include "gl/gl_sync_wait.h"
#include "rhi_patience.h"

static int fails;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                    \
            fails++;                                                                               \
        }                                                                                          \
    } while (0)

typedef struct Stub {
    uint64_t clock;    /* the fake clock, ns */
    uint32_t signalAt; /* the slice that signals (0: never) */
    int fail;          /* every wait fails */
    uint32_t waits, pumps, slows;
    uint64_t slowAt;
} Stub;

static GlswSlice stubWait(void *u, uint64_t timeoutNs)
{
    Stub *s = u;
    s->waits++;
    if (s->fail) {
        return GLSW_SLICE_FAILED;
    }
    if (s->signalAt != 0 && s->waits >= s->signalAt) {
        s->clock += timeoutNs / 2;
        return GLSW_SLICE_SIGNALED;
    }
    s->clock += timeoutNs; /* a wait that times out takes its whole timeout */
    return GLSW_SLICE_TIMEOUT;
}

static uint64_t stubNow(void *u)
{
    return ((Stub *)u)->clock;
}

static void stubPump(void *u, uint64_t heldNs)
{
    (void)heldNs;
    ((Stub *)u)->pumps++;
}

static void stubSlow(void *u, uint64_t heldNs)
{
    Stub *s = u;
    s->slows++;
    s->slowAt = heldNs;
}

#define MS 1000000ull
#define S 1000000000ull

static int s_told;

static void told(const char *what)
{
    s_told = what == NULL ? -1 : strcmp(what, "c, d") == 0 ? 1 : 2;
}

int main(void)
{
    {
        /* never signals: the GPU hang limit, 50 ms slices */
        Stub st = {1000 * S, 0, 0, 0, 0, 0, 0};
        const GlswOps ops = {&st, stubWait, stubNow, stubPump, stubSlow, 0};
        uint64_t held = 0;
        uint32_t n = 0;
        const GlswResult r = gl_sync_wait_limited(&ops, 15 * S, 50 * MS, &held, &n);
        CHECK(r == GLSW_LIMIT);
        CHECK(held >= 15 * S && held < 15 * S + 50 * MS);
        CHECK(n == 300);
        CHECK(st.slows == 1 && st.slowAt >= 2 * S && st.slowAt < 2 * S + 50 * MS);
        CHECK(st.pumps == n - 1); /* between slices, not after the last */
    }
    {
        /* signals in the third slice */
        Stub st = {0, 3, 0, 0, 0, 0, 0};
        const GlswOps ops = {&st, stubWait, stubNow, stubPump, stubSlow, 0};
        uint64_t held = 0;
        uint32_t n = 0;
        CHECK(gl_sync_wait_limited(&ops, 15 * S, 50 * MS, &held, &n) == GLSW_SIGNALED);
        CHECK(n == 3 && held == 125 * MS && st.slows == 0 && st.pumps == 2);
    }
    {
        /* a failed wait */
        Stub st = {0, 0, 1, 0, 0, 0, 0};
        const GlswOps ops = {&st, stubWait, stubNow, NULL, NULL, 0};
        uint32_t n = 0;
        CHECK(gl_sync_wait_limited(&ops, 15 * S, 50 * MS, NULL, &n) == GLSW_FAILED);
        CHECK(n == 1);
    }
    {
        /* no limit: a 100 s fence waited out in 1 s slices, the line once */
        Stub st = {0, 101, 0, 0, 0, 0, 0};
        const GlswOps ops = {&st, stubWait, stubNow, NULL, stubSlow, 0};
        uint64_t held = 0;
        CHECK(gl_sync_wait_limited(&ops, 0, S, &held, NULL) == GLSW_SIGNALED);
        CHECK(held == 100 * S + S / 2 && st.slows == 1 && st.slowAt == 2 * S);
    }
    /* the rule */
    CHECK(rhi_patience_rule(0, true, 25 * S) == 0);
    CHECK(rhi_patience_rule(15 * S, false, 0) == 15 * S);
    CHECK(rhi_patience_rule(15 * S, false, 15 * S) == 15 * S);
    CHECK(rhi_patience_rule(15 * S, false, 20 * S) == 80 * S);
    CHECK(rhi_patience_rule(60 * S, false, 25 * S) == 60 * S);
    CHECK(rhi_patience_rule(15 * S, true, 0) == 60 * S);
    CHECK(rhi_patience_rule(15 * S, true, 10 * S) == 60 * S);
    CHECK(rhi_patience_rule(15 * S, true, 25 * S) == 100 * S);
    CHECK(rhi_patience_rule(15 * S, true, 400 * S) == 600 * S);
    CHECK(rhi_patience_rule(200 * S, true, 0) == 800 * S);
    CHECK(rhi_patience_rule(15 * S, true, UINT64_MAX) == 600 * S);
    {
        /* any other device: the hang limit, as ever */
        rhi_patience_device(false);
        Stub st = {0, 500, 0, 0, 0, 0, 0};
        const GlswOps ops = {&st, stubWait, stubNow, stubPump, stubSlow, 15 * S};
        CHECK(gl_sync_wait_limited(&ops, rhi_patience_ns(15 * S), 50 * MS, NULL, NULL) ==
              GLSW_LIMIT);
        rhi_patience_note(12 * S);
        CHECK(rhi_patience_ns(15 * S) == 15 * S);
        rhi_patience_note(20 * S);
        CHECK(rhi_patience_ns(15 * S) == 80 * S);
    }
    rhi_patience_device(true);
    CHECK(rhi_patience_ns(15 * S) == 60 * S && rhi_patience_late());
    {
        /* 25 s, then signalled: a slow driver, no loss */
        Stub st = {0, 500, 0, 0, 0, 0, 0};
        const GlswOps ops = {&st, stubWait, stubNow, stubPump, stubSlow, 15 * S};
        uint64_t held = 0;
        CHECK(gl_sync_wait_limited(&ops, rhi_patience_ns(15 * S), 50 * MS, &held, NULL) ==
              GLSW_SIGNALED);
        CHECK(held > 24 * S && held < 26 * S);
        CHECK(st.slows == 2 && st.slowAt >= 15 * S && st.slowAt < 15 * S + 50 * MS);
        rhi_patience_note(held);
        rhi_patience_note(S);
        CHECK(rhi_patience_longest() == held);
        CHECK(rhi_patience_ns(15 * S) == 4 * held);
        /* quick pictures end it, a slow one among them starts their row again */
        for (uint32_t i = 0; i < RHI_PATIENCE_QUICK - 1u; i++) {
            rhi_patience_picture(16 * MS);
        }
        rhi_patience_picture(3 * S);
        for (uint32_t i = 0; i < RHI_PATIENCE_QUICK - 1u; i++) {
            rhi_patience_picture(16 * MS);
        }
        CHECK(rhi_patience_ns(15 * S) == 4 * held);
        rhi_patience_picture(16 * MS);
        CHECK(rhi_patience_ns(15 * S) == 60 * S);
        /* the start over */
        rhi_patience_note(held);
        rhi_patience_forget();
        CHECK(rhi_patience_ns(15 * S) == 60 * S);
    }
    {
        /* a dead driver */
        Stub st = {0, 0, 0, 0, 0, 0, 0};
        const GlswOps ops = {&st, stubWait, stubNow, stubPump, stubSlow, 15 * S};
        uint64_t held = 0;
        CHECK(gl_sync_wait_limited(&ops, rhi_patience_ns(15 * S), 50 * MS, &held, NULL) ==
              GLSW_LIMIT);
        CHECK(held >= 60 * S && held < 60 * S + 50 * MS && st.slows == 5); /* 2, 15, 30, 45, 60 */
    }
    {
        /* the calls that came back, and the calls the watchdog counts */
        const uint64_t n = rhi_patience_returns();
        rhi_patience_returned();
        CHECK(rhi_patience_returns() == n + 1u);
        CHECK(rhi_patience_call() == 0);
        rhi_patience_call_begin("a, b");
        const uint64_t a = rhi_patience_call();
        CHECK(a != 0 && rhi_patience_call() == a);
        rhi_patience_call_end();
        CHECK(rhi_patience_call() == 0);
        rhi_patience_call_begin("a, b");
        CHECK(rhi_patience_call() != 0 && rhi_patience_call() != a);
        CHECK(s_told == 0);
        rhi_patience_on_call(told);
        rhi_patience_call_end();
        rhi_patience_call_end();
        CHECK(s_told == -1);
        rhi_patience_call_begin("c, d");
        CHECK(s_told == 1);
        rhi_patience_call_end();
        rhi_patience_on_call(NULL);
        CHECK(rhi_patience_call() == 0);
    }
    rhi_patience_note(400 * S);
    rhi_patience_device(false);
    CHECK(rhi_patience_ns(15 * S) == 15 * S && !rhi_patience_late());
    if (fails) {
        printf("rhi_gl_sync_wait_test: %d check(s) failed\n", fails);
        return 1;
    }
    printf("rhi_gl_sync_wait_test: the limit, the slices, the pump and the 2 s line passed\n");
    return 0;
}
