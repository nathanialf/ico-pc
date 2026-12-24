/* rd_change_plan.c: what a display change will take (rd_change_plan.h). */
#include "rd_change_plan.h"

#include <string.h>

#include "rd_check_kept.h"
#include "rd_internal.h"
#include "rd_start_checks.h"

#define KNOWN_MAX 64 /* the states kept, the oldest given up for a new one */

static struct {
    uint64_t state[KNOWN_MAX];
    uint32_t n; /* noted in all */
    bool known; /* the change's state is one of them */
    double checksMs;
    uint32_t missing;
    double pipeMs; /* one pipeline's time in the last change that made some */
} s_plan;

static bool has(uint64_t state)
{
    const uint32_t n = s_plan.n < KNOWN_MAX ? s_plan.n : KNOWN_MAX;
    for (uint32_t i = 0; i < n; i++) {
        if (s_plan.state[i] == state) {
            return true;
        }
    }
    return false;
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
    s_plan.known = has(rd__kept_state());
    s_plan.checksMs = s_plan.known ? 0.0 : rd__checks_expect_ms();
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
    if (!has(state) && !rhi_device_lost()) {
        s_plan.state[s_plan.n++ % KNOWN_MAX] = state;
    }
}

double rd_display_expected_ms(bool *known)
{
    if (known != NULL) {
        *known = s_plan.known;
    }
    return s_plan.checksMs + (double)s_plan.missing * s_plan.pipeMs;
}
