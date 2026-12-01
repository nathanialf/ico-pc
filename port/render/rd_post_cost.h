/* rd_post_cost.h: the rc bench's splits of the motion blur's and the
 * softening's cost (port/render/rd_post_cost.c; docs/port/RENDER_PERF.md,
 * "The bench's splits of the motion blur and the softening").
 *
 * Why.  On the Pixel 4 XL (Adreno 640, no local read) the log measured the
 * motion blur's one full-target draw at 22 to 30 ms in its swap form and
 * the softening at about 60 ms a picture, where the fog's full-target draw
 * is 0.2 ms; a lean shader for either changed little.  What the time is
 * spent on cannot be read from the code (docs/port/RENDER_PERF.md, "What a
 * full-target post draw reads").  Each mode here takes one part away on a
 * kept frame, so the bench's rows (rd_bench.c rd_bench_candidates) measure
 * what that part costs on the device:
 *   RD_PC_MB_NO_DRAW     the motion blur's swap (or copy) taken, its draw
 *                        not drawn: its pass (and that pass's store) gone
 *   RD_PC_MB_OFF         no swap and no draw: the whole effect off
 *   RD_PC_MB_NEAREST     DISPLAY read at the nearest texel: one load a
 *                        fragment, not the GS bilinear's four
 *   RD_PC_MB_NO_DISPLAY  DISPLAY's four loads left out (RGBAQ for Cs), the
 *                        draw otherwise as it is: in fx_mblur_forms_ps
 *                        (rd_mblur_forms.c RD_MBF_NO_TEX) where its module
 *                        and self-test allow; else untextured at the same
 *                        blend (fx_sprite_ps: fx_mblur_ps refuses an
 *                        untextured draw, so that form also prices the
 *                        general entry)
 *   RD_PC_MB_NO_SCENE    the snapshot's load left out (Cd 0), the swap and
 *                        the draw otherwise as they are: in fx_mblur_forms_ps
 *                        (RD_MBF_NO_DST) where it allows; else no blend
 *                        (DISPLAY over SCENE, no swap), which fx_mblur_ps
 *                        refuses, so fx_plain_ps (rd_fx_plain.c, a module
 *                        holding the above-1x kernels) drew it: rc31's
 *                        +15.8 ms row priced that entry and a pass loaded,
 *                        not the read
 *   RD_PC_MB_COPY        SCENE copied into its snapshot and the draw made
 *                        into SCENE itself (rd_replay.c takeSnap), not the
 *                        swap: the same bytes (ICO_RD_SNAP_SWAP=0's form)
 *   RD_PC_MB_LOAD        the pass after the swap begun with SCENE's new
 *                        colour loaded (not DONT_CARE): the same bytes
 *   RD_PC_SOFT_ONE_TAP   the softening's read of SCENE into AA0 by one
 *                        hardware bilinear tap (as at 1x), not the above-1x
 *                        area box of 8 or 9 by 7 or 8 loads
 * The softening's other rows knock its commands out by class (rd_bench.h
 * RD_BENCH_C_SOFT_*), which needs no mode.  Every mode but COPY and LOAD
 * changes the picture: priced, timed only.
 *
 * Set by the bench alone (rd__post_cost_force, restored to RD_PC_NONE after
 * each variant): no config key, no player setting.  The first draw a mode
 * changes is logged once a mode ("post cost: ..."), the tests' proof that
 * the row did what it says. */
#ifndef PORT_RENDER_RD_POST_COST_H
#define PORT_RENDER_RD_POST_COST_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    RD_PC_NONE = 0,
    RD_PC_MB_NO_DRAW,
    RD_PC_MB_OFF,
    RD_PC_MB_NEAREST,
    RD_PC_MB_NO_DISPLAY,
    RD_PC_MB_NO_SCENE,
    RD_PC_MB_COPY,
    RD_PC_MB_LOAD,
    RD_PC_SOFT_ONE_TAP,
    RD_PC_COUNT
};

/* the bench (rd_bench.c): a mode, RD_PC_NONE back */
void rd__post_cost_force(int mode);
int rd__post_cost_mode(void);
/* what the mode does, for its line */
const char *rd__post_cost_text(int mode);
/* said once a mode: the first draw a mode changed (rd_mblur_forms.c says its
   own rows NO_DISPLAY and NO_SCENE through it) */
void rd__post_cost_taken(int mode);

/* rd_replay.c doBlurSpriteDraw, a motion blur's state copy d before its
   flags are made: NEAREST, NO_DISPLAY and NO_SCENE change d; true for OFF
   (draw nothing, no swap) */
bool rd__post_cost_mblur_state(RdDrawState *d);
/* whether mode is in force on a motion blur (post: the command's kind),
   noted as taken when it is */
bool rd__post_cost_mblur_is(uint8_t post, int mode);
/* rd_fx_plan.c rd__sprite_above1x: true where SOFT_ONE_TAP takes the
   above-1x kernel off a draw into AA0 (noted) */
bool rd__post_cost_soft_one_tap(const RdTargetRec *tc);

/* where the motion blur takes the swap on this device (no local read, the
   constant blend off, no exact blend, no GS state as shader data): the
   rows of the swap's parts are offered there */
bool rd__post_cost_mblur_swaps(void);

#ifdef __cplusplus
}
#endif

#endif
