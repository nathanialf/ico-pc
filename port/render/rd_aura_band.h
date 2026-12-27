/* rd_aura_band.h: the start-up check of the aura's paste by its band alone
 * where there is no local read (rd_aura_band.c; the paste: rd_aura_paste.c,
 * rd_fx_plan.c fxAuraSplitSnap; docs/port/RENDER_POST.md "The aura's paste as
 * its constant part").
 *
 * The profile asks for the form on every class (RdProfile.auraBand).  The
 * check replays rd_aura_frame.h's chain twice on the device, the paste drawn
 * whole and drawn as its band through a copy of the band's rows, and compares
 * every row of SCENE at RD_AURA_BAND_COLS columns, all four channels.  One
 * texel wrong, or a replay that did not draw the form asked for, and the
 * paste is drawn whole for the run (auraBand off).  Where the device has the
 * local read the form is never drawn, and nothing runs. */
#ifndef PORT_RENDER_RD_AURA_BAND_H
#define PORT_RENDER_RD_AURA_BAND_H

#include <stdbool.h>
#include <stdint.h>

#define RD_AURA_BAND_COLS 16u /* two a cell of the frame's eight */

bool rd__aura_band_selftest(void);

/* -1 not run, 0 failed (the paste whole), 1 passed, 2 not applicable; *words
 * what the check found */
int rd__aura_band_state(const char **words);

/* the band arm of the check under ICO_RD_AURA_PASTE=sabotage: the band's rows
 * drawn as the alpha alone too, so the check must refuse */
bool rd__aura_band_sabotage(void);

#endif
