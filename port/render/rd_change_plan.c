/* rd_change_plan.c: what a display change will take (rd_change_plan.h). */
#include "rd_change_plan.h"

#include <stdio.h>
#include <string.h>

#include "rd_check_kept.h"
#include "rd_check_record.h"
#include "rd_check_state.h"
#include "rd_flat_hw.h"
#include "rd_internal.h"
#include "rd_start_checks.h"

#define KNOWN_MAX 64 /* the states kept, the oldest given up for a new one */

static struct {
    uint64_t state[KNOWN_MAX];
    uint8_t under[KNOWN_MAX][RD_CHECK_COUNT]; /* RD_UNDER_*, what each verdict there holds under */
    uint8_t said[KNOWN_MAX][RD_CHECK_COUNT];  /* and what it said: rd__check_verdict */
    uint8_t round[RD_CHECK_COUNT];            /* the same of the checks since the last note */
    uint64_t digest[RD_CHECK_COUNT];          /* what each check stood under at the last note */
    uint8_t verdict[RD_CHECK_COUNT];          /* and said then */
    RdCheckState stoodIn;                     /* the state noted last, by its parts */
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

/* the change's line that names a state: one used before that is not the same to
 * the last bit, or a new one beside the nearest of the ones used */
static void stateLine(int at)
{
    RdCheckState now;
    const RdCheckState *near = at >= 0 ? rd__cs_find(s_plan.state[at]) : NULL;
    uint32_t parts = 0;
    int least = 99;
    char values[600];
    rd__cs_read(&now);
    for (uint32_t i = 0; at < 0 && i < KNOWN_MAX && i < s_plan.n; i++) {
        const RdCheckState *s = rd__cs_find(s_plan.state[i]);
        int n = 0;
        for (uint32_t d = s != NULL ? rd__cs_diff(s, &now, false) : RD_CS_ALL; d != 0u; d >>= 1) {
            n += (int)(d & 1u);
        }
        if (s != NULL && n < least) {
            least = n;
            near = s;
        }
    }
    if (near == NULL) {
        return;
    }
    parts = rd__cs_diff(near, &now, at >= 0);
    parts &= RD_CS_DST - 1u; /* what the checks leave is no part of a state's number */
    if (parts == 0u || memcmp(near->size[0], now.size[0], sizeof(now.size[0])) != 0) {
        return; /* or a new size of SCENE's: the change's own line has it */
    }
    rd__cs_values(parts, near, &now, values, sizeof(values));
    if (at >= 0) {
        rd__log("display change: a state this run used before; what differs moves no point of the "
                "picture 1/256 of a pixel: %s",
                values);
    } else {
        rd__log(
            "display change: a state new to this run at a size it used; from the nearest one: %s",
            values);
    }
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
    stateLine(at);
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

/* check i in the state at, which the change did not ask for: the verdict in
 * force was judged in the state was, and the two differ in parts.  apart: the
 * verdicts of the checks before it are not what they were in this state.
 * Returns whether it is kept here now */
static bool stand(int i, int at, int was, uint32_t parts, bool apart, bool sameDigest)
{
    const uint8_t under = s_plan.under[was][i];
    const bool idle = under == RD_UNDER_IDLE;
    /* what is in force may not be what was judged in that state either: it was
       brought along there and that state kept its own */
    bool stands = !apart && !again(under) && s_plan.said[was][i] == rd__check_verdict(i) &&
                  rd__cs_carries(i, parts);
    bool carried = false;
    if (stands && !idle) {
        const bool mem = rd__kept_carry(i, s_plan.before);
        const bool rec = rd__ckr_carry(i, sameDigest);
        stands = carried = mem || rec;
    }
    s_plan.under[at][i] = stands ? under : RD_UNDER_AGAIN;
    s_plan.said[at][i] = (uint8_t)rd__check_verdict(i);
    return carried;
}

void rd__plan_known(void)
{
    const uint64_t state = rd__kept_state();
    if (!rhi_device_lost()) {
        RdCheckState now;
        int at = find(state);
        rd__cs_read(&now);
        if (at < 0) {
            at = (int)(s_plan.n++ % KNOWN_MAX);
            s_plan.state[at] = state;
            memset(s_plan.under[at], 0, sizeof(s_plan.under[at]));
            memset(s_plan.said[at], 0, sizeof(s_plan.said[at]));
        }
        const int was = s_plan.stood && s_plan.before != state ? find(s_plan.before) : -1;
        uint32_t parts = was >= 0 ? rd__cs_diff(&s_plan.stoodIn, &now, false) : 0u;
        const uint32_t differs = parts;
        bool apart = false;
        int carried = 0;
        char left[300] = "";
        rd__ckr_hold(true); /* the file read once, if at all */
        for (int i = 0; i < RD_CHECK_COUNT; i++) {
            const uint64_t digest = rd__checks_digest_of(i, true);
            const int verdict = rd__check_verdict(i);
            const uint8_t own = s_plan.under[at][i];
            if (s_plan.round[i] != RD_UNDER_NOTHING) {
                s_plan.under[at][i] = s_plan.round[i];
                s_plan.said[at][i] = (uint8_t)verdict;
            } else if (was >= 0 && own != RD_UNDER_NOTHING && !again(own)) {
                /* judged in this state before: that verdict stays its own,
                   and a change back takes it with the ones judged beside it */
                apart = apart || s_plan.said[at][i] != verdict;
            } else if (was >= 0 && s_plan.under[was][i] != RD_UNDER_NOTHING) {
                const bool kept = stand(i, at, was, parts, apart, digest == s_plan.digest[i]);
                carried += kept ? 1 : 0;
                if (s_plan.under[at][i] == RD_UNDER_AGAIN && rd__cs_row(i) &&
                    !(parts & RD_CS_SCENE)) {
                    const size_t n = strlen(left);
                    snprintf(left + n, sizeof(left) - n, "%s%s", n ? ", " : "", rd__check_name(i));
                }
            }
            /* for the checks after it in the table */
            parts |= s_plan.stood && verdict != s_plan.verdict[i] ? RD_CS_VERDICTS : 0u;
            s_plan.digest[i] = digest;
            s_plan.verdict[i] = (uint8_t)verdict;
        }
        rd__ckr_hold(false);
        if (carried > 0 || left[0] != '\0') {
            char values[400];
            rd__cs_values(differs, &s_plan.stoodIn, &now, values, sizeof(values));
            rd__log("display change: %d kept results stand for this state too, which differs in %s"
                    "%s%s",
                    carried, values[0] ? values : "nothing they depend on",
                    left[0] ? "; to run again when it comes back: " : "", left);
        }
        s_plan.before = state;
        s_plan.stoodIn = now;
        s_plan.stood = true;
    }
    memset(s_plan.round, 0, sizeof(s_plan.round));
}

uint8_t rd__plan_under(int check)
{
    const int at = find(rd__kept_state());
    return at >= 0 ? s_plan.under[at][check] : RD_UNDER_NOTHING;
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
