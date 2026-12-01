/* rd_aura_cost.c: the rc bench's splits of the aura's move and of list 11
 * (rd_aura_cost.h says what and why). */
#include "rd_aura_cost.h"

#include <stdio.h>
#include <stdlib.h>

#include "rd_internal.h"

static int s_mode; /* RD_AC_*, the bench's alone */
static bool s_said[RD_AC_COUNT], s_keptSaid[RD_AC_COUNT];

static const char *const kText[RD_AC_COUNT] = {
    [RD_AC_NONE] = "none",
    [RD_AC_SPLIT] = "the aura's moved paste split by rows: the alpha alone over the rows its "
                    "source is proven alpha 0, the blend over the band's",
    [RD_AC_GS_TAPS] = "the aura's moved paste reading FEED128 by the GS's own taps (not the "
                      "above-1x kernel)",
    [RD_AC_UNBLENDED] = "the aura's moved paste with the blend off (its term written over SCENE)",
    [RD_AC_L11_JOIN] = "list 11's draws that use no depth in the open pass on SCENE without its "
                       "depth (the local read's join, here without the local read)",
};

void rd__aura_cost_force(int mode)
{
    s_mode = mode > RD_AC_NONE && mode < RD_AC_COUNT ? mode : RD_AC_NONE;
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

bool rd__aura_cost_lost(void)
{
    const char *lr = getenv("ICO_LOSS_ROW");
    return lr != NULL && strtol(lr, NULL, 10) > 0;
}
