/*
 * port/render/rd_vis_cost.c
 *
 * The visibility test's cost line (rd_vis_cost.h), pure: no renderer
 * state.  rd_vis_cost_take lives with the sums in rd_vis.c.
 */
#include "rd_vis_cost.h"

#include <stdio.h>

static size_t put(char *out, size_t cap, size_t at, int n)
{
    if (n < 0) {
        return at;
    }
    return at + (size_t)n < cap ? at + (size_t)n : (cap ? cap - 1u : 0u);
}

size_t rd_vis_cost_text(const RdVisCostLine *l, char *out, size_t cap)
{
    size_t at = 0;

    if (cap == 0) {
        return 0;
    }
    out[0] = '\0';
    if (l->c.walks) {
        const double w = (double)l->c.walks;
        const double done = (double)l->c.corners / w, all = (double)l->c.cornersAll / w;
        at = put(out, cap, at,
                 snprintf(out, cap,
                          "render CPU: the culler %.2f ms a picture over %llu pictures, its "
                          "bounds %.0f corners worked out a picture of the full test's %.0f "
                          "(%.0f left out after a kept verdict)",
                          l->c.ms / w, (unsigned long long)l->c.walks, done, all,
                          all > done ? all - done : 0.0));
    } else {
        at = put(out, cap, at,
                 snprintf(out, cap, "render CPU: the culler did not run in the block"));
    }
    if (l->core >= 0 && l->coreMhz > 0.0) {
        at = put(out, cap, at,
                 snprintf(out + at, cap - at,
                          "; the render thread on core %d at %.0f MHz in the block", l->core,
                          l->coreMhz));
    } else if (l->core >= 0) {
        at = put(out, cap, at,
                 snprintf(out + at, cap - at,
                          "; the render thread on core %d, its clock not sampled here", l->core));
    } else {
        at = put(out, cap, at,
                 snprintf(out + at, cap - at, "; the render thread's core and clock not known"));
    }
    if (l->hint == RD_VIS_COST_HINT_ON) {
        at = put(out, cap, at,
                 snprintf(out + at, cap - at,
                          "; performance hints on (actual CPU %.2f / GPU %.2f ms of the %.2f ms "
                          "target over %u reports)",
                          l->hintCpuMs, l->hintGpuMs, l->hintTargetMs, l->hintReports));
    } else if (l->hint == RD_VIS_COST_HINT_OFF) {
        at = put(out, cap, at,
                 snprintf(out + at, cap - at,
                          "; performance hints off (no session: the start's line says why)"));
    } else {
        at = put(out, cap, at,
                 snprintf(out + at, cap - at, "; no performance hints on this system"));
    }
    if (l->c.proofsAsked && l->c.walks) {
        const double w = (double)l->c.walks;
        at = put(out, cap, at,
                 snprintf(out + at, cap - at,
                          "; the box proofs %.0f of %.0f asked worked out a picture",
                          (double)l->c.proofs / w, (double)l->c.proofsAsked / w));
    }
    return rd_walk_cost_text(&l->c.w, out, cap, at);
}
