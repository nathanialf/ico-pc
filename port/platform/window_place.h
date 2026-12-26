/*
 * port/platform/window_place.h
 *
 * The window the start makes where SDL's video driver has no window manager
 * (issue 253: kmsdrm on a handheld; gl_switch_rule.h ico_window_display_only
 * and ico_window_start_place decide, pure).  There the window is the
 * display, fullscreen at its mode, whatever the Window mode option says: the
 * start opens it so, a change of the option asks SDL for nothing, and the
 * option is never written for it (the config file keeps what the player
 * set).
 *
 * The cause: SDL's Vulkan surface under kmsdrm is a display plane, found by
 * looking for a display mode of the window's size and, failing that, making
 * one, which the driver may refuse (SDL 3.4 src/video/kmsdrm/
 * SDL_kmsdrmvulkan.c KMSDRM_Vulkan_CreateSurface: "Vulkan couldn't find a
 * predefined mode for that window size and couldn't create a suitable
 * mode").  The reporter's handheld (Rockchip RK3326, Mali-G31, one 640x480
 * mode) refused the default 960x720 window so and took a fullscreen one;
 * with every renderer left to Automatic nothing started there: Vulkan for
 * the surface, OpenGL for SDL's "Failed to create surfaces in _any_ format"
 * at the window, OpenGL ES for the driver's missing clip control.  A Vulkan
 * surface that still cannot be made leaves its reason for Automatic's line
 * and the failed-start box (vk_device.c: rhi_start_note, "the system could
 * not make a Vulkan surface on the game's window (<SDL's text>)").  Alt+Enter
 * does nothing there, the fullscreen event does not set the option, and the
 * Window mode row shows the window's state and cannot be stepped
 * (ui_settings_set_window_mode_fixed).  Not run on such a device.
 */
#ifndef ICO_PLATFORM_WINDOW_PLACE_H
#define ICO_PLATFORM_WINDOW_PLACE_H

#include "gl_switch_rule.h"

/* The window the start makes from the option's mode and the default size
   (ico_window_start_place over the primary display's desktop mode and its
   listed modes), after SDL's video start, on every try of the start.  Where
   the driver has no window manager and that is not what the option asks,
   one line a start:
     window: the video driver kmsdrm has no window manager, so the game's
     window is the display: opened fullscreen at the display's mode 640x480
     in place of the Windowed option's 960x720 window (the display's desktop
     mode, of 1 listed; the option and the config file are left as they are;
     Options > Display shows Fullscreen) */
IcoWindowPlace window_start_place(int mode, int w, int h);

/* The last window_start_place's window into p: 1 once after each, 0 then
   (the next window is a change of the Graphics API's) */
int window_place_take(IcoWindowPlace *p);

/* 1 where the last window_start_place found such a driver */
int window_place_display_only(void);

/* A change of the Window mode option to modeName: 1 where the window stays
   the display and nothing is to be asked of SDL (a windowed Vulkan surface
   there fails for the lack of a display mode of the window's size), with
   the line
     window: Window mode Windowed asked: not applied, the video driver
     kmsdrm has no window manager and the game's window stays the display,
     fullscreen
   else 0 */
int window_place_keeps(const char *modeName);

#endif
