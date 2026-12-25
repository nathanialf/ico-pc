/* rd_change_plan.c: what a display change will take (rd_change_plan.h). */
#include "rd_change_plan.h"

#include <string.h>

#include "rd_check_kept.h"
#include "rd_check_record.h"
#include "rd_flat_hw.h"
#include "rd_internal.h"
#include "rd_start_checks.h"

#define KNOWN_MAX 64 /* the states kept, the oldest given up for a new one */

static struct {
    uint64_t state[KNOWN_MAX];
    uint8_t under[KNOWN_MAX][RD_CHECK_COUNT]; /* RD_UNDER_*, what each verdict there holds under */
    uint8_t round[RD_CHECK_COUNT];            /* the same of the checks since the last note */
    uint64_t digest[RD_CHECK_COUNT];          /* what each check stood under at the last note */
    uint32_t n;                               /* noted in all */
    uint64_t before;                          /* the state noted last (stood) */
    bool stood;                               /* a state was noted */
    bool known; /* the change runs nothing: its state is one of them */
    double checksMs;
    uint32_t missing;
    double pipeMs; /* one pipeline's time in the last change that made some */
} s_plan;

/* the state's place, -1 none */
static int find(uint64_t state)
{
    const uint32_t n = s_plan.n < KNOWN_MAX ? s_plan.n : KNOWN_MAX;
    for (uint32_t i = 0; i < n; i++) {
        if (s_plan.state[i] == state) {
            return (int)i;
        }
    }
    return -1;
}

/* whether a verdict of a state noted is not taken now: judged under another
   level of the second-source guard, or not kept */
static bool again(uint8_t under)
{
    return under == RD_UNDER_AGAIN ||
           (under >= RD_UNDER_LEVEL && under != RD_UNDER_LEVEL + rd__flat_hw_guard_level());
}

double rd__check_cost_at(double texels, double ms, double at, double wasMs, double wasAt)
{
    double perTexel = 0.0;
    if (wasAt > 0.0 && wasAt != at) {
        perTexel = (ms - wasMs) / (at - wasAt);
    } else if (texels > at && at > 0.0) {
        perTexel = 0.5 * ms / at; /* one size measured: half of it taken as the texels' */
    }
    if (!(perTexel > 0.0)) {
        return ms > wasMs || !(wasAt > 0.0) ? ms : wasMs; /* noise: the dearer of the two */
    }
    const double v = ms + perTexel * (texels - at);
    const double least = 0.25 * ms;
    return v > least ? v : least;
}

void rd__plan_forget(void)
{
    memset(&s_plan, 0, sizeof(s_plan));
}

void rd__plan_begin(void)
{
    const int at = find(rd__kept_state());
    bool runs[RD_CHECK_COUNT];
    int n = 0;
    for (int i = 0; i < RD_CHECK_COUNT; i++) {
        runs[i] = at < 0 || again(s_plan.under[at][i]);
        n += runs[i] && rd__check_display_due(i) ? 1 : 0;
    }
    s_plan.known = at >= 0 && n == 0;
    s_plan.checksMs = n > 0 ? rd__checks_expect_ms(runs) : 0.0;
    s_plan.missing = 0;
}

void rd__plan_pipelines(uint32_t missing)
{
    s_plan.missing = missing;
}

void rd__plan_made(uint32_t made, double ms)
{
    if (made > 0u && ms > 0.0) {
        s_plan.pipeMs = ms / (double)made;
    }
}

void rd__plan_known(void)
{
    const uint64_t state = rd__kept_state();
    if (!rhi_device_lost()) {
        int at = find(state);
        if (at < 0) {
            at = (int)(s_plan.n++ % KNOWN_MAX);
            s_plan.state[at] = state;
            memset(s_plan.under[at], 0, sizeof(s_plan.under[at]));
        }
        const int was = s_plan.stood && s_plan.before != state ? find(s_plan.before) : -1;
        int carried = 0;
        for (int i = 0; i < RD_CHECK_COUNT; i++) {
            const uint64_t digest = rd__checks_digest_of(i, true);
            if (s_plan.round[i] != RD_UNDER_NOTHING) {
                s_plan.under[at][i] = s_plan.round[i];
            } else if (was >= 0 && s_plan.under[was][i] != RD_UNDER_NOTHING) {
                const uint8_t under = s_plan.under[was][i];
                bool stands = under == RD_UNDER_IDLE;
                if (!stands && !again(under)) {
                    const bool mem = rd__kept_carry(i, s_plan.before);
                    const bool rec = rd__ckr_carry(i, digest == s_plan.digest[i]);
                    stands = mem || rec;
                    carried += stands ? 1 : 0;
                }
                s_plan.under[at][i] = stands ? under : RD_UNDER_AGAIN;
            }
            s_plan.digest[i] = digest;
        }
        if (carried > 0) {
            rd__log("display change: %d kept results stand for this state too: SCENE has the size "
                    "they were judged at",
                    carried);
        }
        s_plan.before = state;
        s_plan.stood = true;
    }
    memset(s_plan.round, 0, sizeof(s_plan.round));
}

void rd__plan_judged(int check, uint8_t under)
{
    s_plan.round[check] = under;
}

void rd__plan_gone(uint64_t state, int check)
{
    const int at = find(state);
    if (at >= 0) {
        s_plan.under[at][check] = RD_UNDER_AGAIN;
    }
}

void rd__plan_gone_all(int check)
{
    for (int i = 0; i < KNOWN_MAX; i++) {
        s_plan.under[i][check] = RD_UNDER_AGAIN;
    }
    s_plan.round[check] = RD_UNDER_AGAIN;
}

double rd_display_expected_ms(bool *known)
{
    if (known != NULL) {
        *known = s_plan.known;
    }
    return s_plan.checksMs + (double)s_plan.missing * s_plan.pipeMs;
}
