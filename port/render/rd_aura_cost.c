/* rd_aura_cost.c: the rc bench's splits of the aura's move and of list 11
 * (rd_aura_cost.h says what and why). */
#include "rd_aura_cost.h"

#include <stdio.h>
#include <stdlib.h>

#include "rd_internal.h"

static int s_mode;       /* RD_AC_*, the bench's alone */
static bool s_loadArmed; /* RD_AC_NO_LOAD: SCENE's next pass begun without its loads */
static bool s_said[RD_AC_COUNT], s_keptSaid[RD_AC_COUNT];

static const char *const kText[RD_AC_COUNT] = {
    [RD_AC_NONE] = "none",
    [RD_AC_SPLIT] = "the aura's moved paste split by rows: the alpha alone over the rows its "
                    "source is proven alpha 0, the blend over the band's",
    [RD_AC_GS_TAPS] = "the aura's moved paste reading FEED128 by the GS's own taps (not the "
                      "above-1x kernel)",
    [RD_AC_UNBLENDED] = "the aura's moved paste with the blend off (its term written over SCENE)",
    [RD_AC_NO_SMALL] = "the aura at the shadow break without its small passes (the paste "
                       "alone)",
    [RD_AC_NO_PASTE] = "the aura at the shadow break without its paste (the small passes "
                       "alone)",
    [RD_AC_OPEN] = "FEED128 made readable right after the aura's small passes at the shadow "
                   "break (the moved paste in SCENE's open pass)",
    [RD_AC_NO_LOAD] = "SCENE begun again after the aura's small passes at the shadow break "
                      "without its loads",
    [RD_AC_L11_JOIN] = "list 11's draws that use no depth in the open pass on SCENE without its "
                       "depth (the local read's join, here without the local read)",
    [RD_AC_SNAP_PASTE] = "the aura's small passes at the shadow break, its paste by the "
                         "snapshot as in place",
    [RD_AC_UNTEXTURED] = "the aura's moved paste reading no texture (its RGBAQ alone)",
    [RD_AC_DUMMY_TEX] = "the aura's moved paste reading a 1 x 1 texture in FEED128's place",
    [RD_AC_NO_DEPTH] = "the aura's moved paste without a depth attached or tested",
    [RD_AC_NEAREST] = "the aura's moved paste by fx_frame_ps at the nearest texel (one load)",
    [RD_AC_NOLOAD] = ("the aura's moved paste by fx_frame_noload_ps (fx_frame_ps's addresses, "
                      "no texture read)"),
    [RD_AC_LEAN] = "the aura's moved paste by fx_aura_lerp_ps (its own entry)",
};

void rd__aura_cost_force(int mode)
{
    s_mode = mode > RD_AC_NONE && mode < RD_AC_COUNT ? mode : RD_AC_NONE;
    s_loadArmed = false;
}

int rd__aura_cost_mode(void)
{
    return s_mode;
}

const char *rd__aura_cost_text(int mode)
{
    return mode >= 0 && mode < RD_AC_COUNT ? kText[mode] : "?";
}

bool rd__aura_cost_take(int mode)
{
    if (mode <= RD_AC_NONE || mode >= RD_AC_COUNT || s_mode != mode) {
        return false;
    }
    if (!s_said[mode]) {
        s_said[mode] = true;
        rd__log("aura cost: %s (the rc bench's row; replay %u; reported once)", kText[mode],
                g_rd.replayCounter);
    }
    return true;
}

void rd__aura_cost_kept(int mode, const char *why)
{
    if (mode <= RD_AC_NONE || mode >= RD_AC_COUNT || s_mode != mode || s_keptSaid[mode]) {
        return;
    }
    s_keptSaid[mode] = true;
    rd__log("aura cost: %s: not taken on this frame: %s (the rc bench's row; replay %u; reported "
            "once)",
            kText[mode], why ? why : "?", g_rd.replayCounter);
}

bool rd__aura_cost_skip_small(void)
{
    return rd__aura_cost_take(RD_AC_NO_SMALL);
}

void rd__aura_cost_arm_load(void)
{
    s_loadArmed = s_mode == RD_AC_NO_LOAD;
}

void rd__aura_cost_pass(RhiRenderPassDesc *p, uint32_t cid)
{
    if (!s_loadArmed || s_mode != RD_AC_NO_LOAD || cid != rd_target(RD_TARGET_SCENE).id) {
        return;
    }
    s_loadArmed = false;
    if (!rd__aura_cost_take(RD_AC_NO_LOAD)) {
        return;
    }
    p->color[0].load = RHI_LOAD_DONT_CARE;
    if (p->depth.texture.id) {
        p->depth.depthLoad = RHI_LOAD_DONT_CARE;
        p->depth.stencilLoad = RHI_LOAD_DONT_CARE;
    }
}

bool rd__aura_cost_lost(void)
{
    const char *lr = getenv("ICO_LOSS_ROW");
    return lr != NULL && strtol(lr, NULL, 10) > 0;
}
