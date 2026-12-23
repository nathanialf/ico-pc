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
 * The wait is reported on a fine clock where the limit's is coarse (Windows),
 * and moves the switch's watch only with evidence of a slow and alive driver.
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

#define MS 1000000ull
#define S 1000000000ull

typedef struct Stub {
    uint64_t clock;    /* the fake clock, ns */
    uint32_t signalAt; /* the slice that signals (0: never) */
    int fail;          /* every wait fails */
    uint32_t waits, pumps, slows;
    uint64_t slowAt;
    uint32_t moves;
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

/* the coarse clock Windows has for the limit: a step each 15.625 ms */
static uint64_t stubCoarse(void *u)
{
    return stubNow(u) / 15625000ull * 15625000ull;
}

/* a clock that counts an hour's sleep in the second slice */
static uint64_t stubSlept(void *u)
{
    return stubNow(u) + (((Stub *)u)->waits >= 2 ? 3600 * S : 0);
}

static void stubMoved(void *u)
{
    ((Stub *)u)->moves++;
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

static int s_told;

static void told(const char *what)
{
    s_told = what == NULL ? -1 : strcmp(what, "c, d") == 0 ? 1 : 2;
}

int main(void)
{
    {
        /* never signals: the GPU hang limit, 50 ms slices */
        Stub st = {.clock = 1000 * S};
        const GlswOps ops = {
            .user = &st, .wait = stubWait, .now = stubNow, .pump = stubPump, .slow = stubSlow};
        uint64_t held = 0;
        uint32_t n = 0;
        const GlswResult r = gl_sync_wait_limited(&ops, 15 * S, 50 * MS, &held, NULL, &n);
        CHECK(r == GLSW_LIMIT);
        CHECK(held >= 15 * S && held < 15 * S + 50 * MS);
        CHECK(n == 300);
        CHECK(st.slows == 1 && st.slowAt >= 2 * S && st.slowAt < 2 * S + 50 * MS);
        CHECK(st.pumps == n - 1); /* between slices, not after the last */
    }
    {
        /* signals in the third slice */
        Stub st = {.signalAt = 3};
        const GlswOps ops = {
            .user = &st, .wait = stubWait, .now = stubNow, .pump = stubPump, .slow = stubSlow};
        uint64_t held = 0;
        uint32_t n = 0;
        CHECK(gl_sync_wait_limited(&ops, 15 * S, 50 * MS, &held, NULL, &n) == GLSW_SIGNALED);
        CHECK(n == 3 && held == 125 * MS && st.slows == 0 && st.pumps == 2);
    }
    {
        /* a failed wait */
        Stub st = {.fail = 1};
        const GlswOps ops = {.user = &st, .wait = stubWait, .now = stubNow};
        uint32_t n = 0;
        CHECK(gl_sync_wait_limited(&ops, 15 * S, 50 * MS, NULL, NULL, &n) == GLSW_FAILED);
        CHECK(n == 1);
    }
    {
        /* no limit: a 100 s fence waited out in 1 s slices, the line once */
        Stub st = {.signalAt = 101};
        const GlswOps ops = {.user = &st, .wait = stubWait, .now = stubNow, .slow = stubSlow};
        uint64_t held = 0;
        CHECK(gl_sync_wait_limited(&ops, 0, S, &held, NULL, NULL) == GLSW_SIGNALED);
        CHECK(held == 100 * S + S / 2 && st.slows == 1 && st.slowAt == 2 * S);
    }
    {
        /* the limit's clock is coarse, the wait is reported on the fine one: a
           3 ms wait is under a quarter of a 60 Hz refresh (4.17 ms) wherever
           the coarse clock's step falls, a 5 ms one is over it */
        for (uint32_t at = 0; at < 16; at++) {
            for (uint32_t ms = 3; ms <= 5; ms += 2) {
                Stub st = {.clock = 1000 * S + at * MS, .signalAt = 1};
                const GlswOps ops = {
                    .user = &st, .wait = stubWait, .now = stubCoarse, .fine = stubNow};
                uint64_t held = 1, waited = 0;
                CHECK(gl_sync_wait_limited(&ops, 15 * S, 2 * ms * MS, &held, &waited, NULL) ==
                      GLSW_SIGNALED);
                CHECK(waited == ms * MS);
                CHECK(held == 0 || held == 15625000ull);
            }
        }
        /* and the limit stays the first clock's: a sleep of an hour that only the
           fine one counts is no hang */
        Stub st = {.clock = 1000 * S, .signalAt = 3};
        const GlswOps ops = {.user = &st, .wait = stubWait, .now = stubNow, .fine = stubSlept};
        uint64_t held = 0, waited = 0;
        CHECK(gl_sync_wait_limited(&ops, 15 * S, 50 * MS, &held, &waited, NULL) == GLSW_SIGNALED);
        CHECK(held == 125 * MS && waited == 3600 * S + 125 * MS);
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
        Stub st = {.signalAt = 500};
        const GlswOps ops = {.user = &st,
                             .wait = stubWait,
                             .now = stubNow,
                             .pump = stubPump,
                             .slow = stubSlow,
                             .againNs = 15 * S};
        CHECK(gl_sync_wait_limited(&ops, rhi_patience_ns(15 * S), 50 * MS, NULL, NULL, NULL) ==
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
        Stub st = {.signalAt = 500};
        const GlswOps ops = {.user = &st,
                             .wait = stubWait,
                             .now = stubNow,
                             .pump = stubPump,
                             .slow = stubSlow,
                             .againNs = 15 * S};
        uint64_t held = 0;
        CHECK(gl_sync_wait_limited(&ops, rhi_patience_ns(15 * S), 50 * MS, &held, NULL, NULL) ==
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
        Stub st = {.signalAt = 0};
        const GlswOps ops = {.user = &st,
                             .wait = stubWait,
                             .now = stubNow,
                             .pump = stubPump,
                             .slow = stubSlow,
                             .againNs = 15 * S};
        uint64_t held = 0;
        CHECK(gl_sync_wait_limited(&ops, rhi_patience_ns(15 * S), 50 * MS, &held, NULL, NULL) ==
              GLSW_LIMIT);
        CHECK(held >= 60 * S && held < 60 * S + 50 * MS && st.slows == 5); /* 2, 15, 30, 45, 60 */
    }
    {
        /* a dead fence inside a switch, which the switch's watch counts too: on a
           device with no evidence of a slow and alive driver the fence is no
           progress for the watch; with evidence it is, so the wait is left to its
           own limit */
        for (int kind = 0; kind < 4; kind++) {
            const uint64_t hang = kind == 3 ? 0 : 15 * S;
            const bool alive = kind == 1 || kind == 2;
            rhi_patience_device(kind == 1);
            rhi_patience_note(kind == 2 ? 20 * S : 12 * S);
            CHECK(rhi_patience_alive(hang) == alive);
            Stub st = {.signalAt = 0};
            const GlswOps ops = {.user = &st,
                                 .wait = stubWait,
                                 .now = stubNow,
                                 .pump = stubPump,
                                 .moved = stubMoved,
                                 .alive = rhi_patience_alive(hang)};
            CHECK(gl_sync_wait_limited(&ops, 90 * S, 50 * MS, NULL, NULL, NULL) == GLSW_LIMIT);
            CHECK(st.pumps == 1799 && st.moves == (alive ? st.pumps : 0u));
        }
        rhi_patience_device(true);
        CHECK(rhi_patience_alive(0)); /* the limit off */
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
