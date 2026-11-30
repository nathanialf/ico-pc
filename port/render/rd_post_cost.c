/* rd_post_cost.c: the rc bench's splits of the motion blur's and the
 * softening's cost (rd_post_cost.h says what and why). */
#include "rd_post_cost.h"

#include <stdio.h>

#include "rd_mblur_pass.h" /* rd__mblur_pass_on: the constant blend in place of the swap */
#include "rd_replay.h"

static int s_mode; /* RD_PC_*, the bench's alone */
static bool s_said[RD_PC_COUNT];

static const char *const kText[RD_PC_COUNT] = {
    [RD_PC_NONE] = "none",
    [RD_PC_MB_NO_DRAW] = "the motion blur's swap taken, its draw not drawn",
    [RD_PC_MB_OFF] = "the motion blur not drawn: no swap, no draw",
    [RD_PC_MB_NEAREST] =
        "the motion blur reading DISPLAY at the nearest texel (one load, not four)",
    [RD_PC_MB_NO_DISPLAY] = "the motion blur untextured at its blend: SCENE's old colour read, "
                            "DISPLAY not",
    [RD_PC_MB_NO_SCENE] = "the motion blur without its blend: DISPLAY over SCENE, no swap, "
                          "SCENE's old colour not read",
    [RD_PC_MB_COPY] = "the motion blur by a copy of SCENE into its snapshot, drawn into SCENE "
                      "(not the swap)",
    [RD_PC_MB_LOAD] = "the motion blur's pass after its swap begun loaded (not DONT_CARE)",
    [RD_PC_SOFT_ONE_TAP] = "the softening's read of SCENE into AA0 by one bilinear tap (not the "
                           "above-1x box)",
};

void rd__post_cost_force(int mode)
{
    s_mode = mode > RD_PC_NONE && mode < RD_PC_COUNT ? mode : RD_PC_NONE;
}

int rd__post_cost_mode(void)
{
    return s_mode;
}

const char *rd__post_cost_text(int mode)
{
    return mode >= 0 && mode < RD_PC_COUNT ? kText[mode] : "?";
}

/* the mode changed a draw: said once a mode */
static void taken(int mode)
{
    if (mode <= RD_PC_NONE || mode >= RD_PC_COUNT || s_said[mode]) {
        return;
    }
    s_said[mode] = true;
    rd__log("post cost: %s (the rc bench's row; replay %u; reported once)", kText[mode],
            g_rd.replayCounter);
}

bool rd__post_cost_mblur_state(RdDrawState *d)
{
    switch (s_mode) {
    case RD_PC_MB_OFF:
        taken(s_mode);
        return true;
    case RD_PC_MB_NEAREST:
        if (d->texEnabled && d->magFilter == RD_FILTER_LINEAR) {
            d->magFilter = RD_FILTER_NEAREST;
            d->minFilter = RD_FILTER_NEAREST;
            taken(s_mode);
        }
        return false;
    case RD_PC_MB_NO_DISPLAY:
        if (d->texEnabled && d->abe) {
            d->texEnabled = 0;
            taken(s_mode);
        }
        return false;
    case RD_PC_MB_NO_SCENE:
        if (d->abe) {
            d->abe = 0;
            taken(s_mode);
        }
        return false;
    default:
        return false;
    }
}

bool rd__post_cost_mblur_is(uint8_t post, int mode)
{
    if (post != RD_POST_MOTION_BLUR || s_mode != mode || mode == RD_PC_NONE) {
        return false;
    }
    taken(mode);
    return true;
}

bool rd__post_cost_soft_one_tap(const RdTargetRec *tc)
{
    if (s_mode != RD_PC_SOFT_ONE_TAP || !tc || tc != rd__target_rec(rd_target(RD_TARGET_AA0).id)) {
        return false;
    }
    taken(s_mode);
    return true;
}

bool rd__post_cost_mblur_swaps(void)
{
    const bool local =
        g_rd.profile.fxDstLocal && g_rd.fs[RD_FS_FX_LOCAL].id != 0 && g_rd.layoutLocal.id != 0;
    return g_rd.hasDevice && !local && !rd__mblur_pass_on() && g_rd.dstMode == RD_BLEND_EXACT_OFF &&
           !rd__uber_on();
}
