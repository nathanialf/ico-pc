/* rd_change_plan.h: how long a display change is going to take, known before
 * it starts.
 *
 * The window shows its "Changing the display" screen for the whole of a long
 * change and not at all for a quick one, so it has to know which it is at the
 * change's first step.  Two things say so, neither of them the clock of the
 * change before:
 *   - a state this renderer was in already (the targets' sizes and the
 *     settings the checks' frames are drawn under, rd_check_kept.h
 *     rd__kept_state): its verdicts and its pipelines are kept, so nothing
 *     of it runs again and the change is quick;
 *   - else what is due: each check's own time from its last run here, scaled
 *     to the new size (rd_start_checks.h rd__checks_expect_ms), and the
 *     pipelines missing at the time one took in the last change.
 * The window reads it through rd.h rd_display_expected_ms. */
#ifndef RD_CHANGE_PLAN_H
#define RD_CHANGE_PLAN_H

#include <stdint.h>

/* a renderer begins: no state was in force on it, nothing measured */
void rd__plan_forget(void);
/* a change's pipelines and checks are about to be made, the targets made */
void rd__plan_begin(void);
/* the pipelines of the new state that are missing, before the first is made */
void rd__plan_pipelines(uint32_t missing);
/* they were made in ms (0 made: nothing) */
void rd__plan_made(uint32_t made, double ms);
/* the state in force has its verdicts and pipelines */
void rd__plan_known(void);

/* what a check takes at texels: a part that is always there and one by the
 * texels, from its last run (ms at `at` texels) and the last at another size
 * (wasAt 0: none) */
double rd__check_cost_at(double texels, double ms, double at, double wasMs, double wasAt);

#endif
