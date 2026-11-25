/*
 * port/input/touch_gate.c
 *
 * Which touch buttons a setting brings onto the screen (touch.h
 * ico_touch_gate_absent): L3 while Look at Yorda is not Off, R3 while
 * Camera reset is On. Touch has no stick to press, and those are the only
 * two features that read L3 and R3 (port/game/yorda_look.h,
 * camera_reset.h); with both Off, the default on every disc, the layout is
 * the one before the two buttons existed.
 *
 * The two settings are pushed in (ico_touch_gate_set: the device layer,
 * input_sdl.c, before every layout build and once a vsync), so the touch
 * code reads no options and links no library beyond ico_input's own
 * objects: the plain-C touch tests set the values themselves. Nothing
 * pushed is both Off.
 */
#include "touch.h"

#include "options.h" /* ICO_YORDA_LOOK_OFF only: a macro, nothing linked */

static int s_yordaLook = ICO_YORDA_LOOK_OFF, s_cameraReset;

void ico_touch_gate_set(int yordaLook, int cameraReset)
{
    s_yordaLook = yordaLook;
    s_cameraReset = cameraReset;
}

unsigned int ico_touch_gate_absent(void)
{
    unsigned int absent = ICO_TOUCH_GATED;

    if (s_yordaLook != ICO_YORDA_LOOK_OFF) {
        absent &= ~(1u << ICO_TOUCH_CTL_L3);
    }
    if (s_cameraReset) {
        absent &= ~(1u << ICO_TOUCH_CTL_R3);
    }
    return absent;
}
