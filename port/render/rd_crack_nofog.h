/* rd_crack_nofog.h: the crack fill in a picture without fog
 * (rd_crack_nofog.c; docs/port/RENDER_POST.md, "Without fog"). */
#ifndef RD_CRACK_NOFOG_H
#define RD_CRACK_NOFOG_H

#include <stdbool.h>

#include "rd_internal.h"

/* rd__store_plan_scan's start, once a replay, before the plan and the walk:
 * whether the fill may run (rd__crack_fill_may) and lists 0 to 6 of frame f
 * hold no fog but the world, drawn into SCENE with its depth written; never
 * in a frame the port makes itself (a start-up check's, the rate card's) or
 * one of a single object (the model viewer's) */
void rd__crack_nofog_scan(const RdFrame *f, int keep);
/* that verdict, this replay's: the store plan keeps SCENE's depth for the
 * fill's read, and rd__crack_fill_no_fog arms it */
bool rd__crack_nofog_wanted(void);
/* the bench, the threads idle: the frame whose rows it draws was recorded
 * with a fog (rd_bench_apply), so a row without the fog takes no fill of its
 * own; false when its switches are put back */
void rd__crack_nofog_bench(bool fog);

#endif
