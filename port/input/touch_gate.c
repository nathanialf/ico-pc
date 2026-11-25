/*
 * port/input/touch_gate.c
 *
 * Which touch buttons a setting brings onto the screen (touch.h
 * ico_touch_gate_absent): L3 while Look at Yorda is not Off, R3 while
 * Camera reset is On. Touch has no stick to press, and those are the only
 * two features that read L3 and R3 (port/game/yorda_look.h,
 * camera_reset.h); with both Off, the default on every disc, the layout is
 * the one before the two buttons existed.
 */
#include "touch.h"

#include "options.h"

unsigned int ico_touch_gate_absent(void)
{
    unsigned int absent = ICO_TOUCH_GATED;

    if (ico_opt_yorda_look() != ICO_YORDA_LOOK_OFF) {
        absent &= ~(1u << ICO_TOUCH_CTL_L3);
    }
    if (ico_opt_camera_reset()) {
        absent &= ~(1u << ICO_TOUCH_CTL_R3);
    }
    return absent;
}
