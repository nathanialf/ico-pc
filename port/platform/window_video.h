/*
 * port/platform/window_video.h
 *
 * The window's mode requests and what came of them. SDL only, no game
 * state, so port/platform/test/window_video_test.c drives them on SDL's
 * offscreen video driver; window_host.c is the caller.
 */
#ifndef ICO_PLATFORM_WINDOW_VIDEO_H
#define ICO_PLATFORM_WINDOW_VIDEO_H

#include <SDL3/SDL.h>

/* The window modes; the values equal video_options.h's ICO_WINDOW_*. */
enum {
    ICO_WINDOWVIDEO_WINDOWED = 0,
    ICO_WINDOWVIDEO_BORDERLESS = 1,
    ICO_WINDOWVIDEO_FULLSCREEN = 2
};

/* The Windowed size a window is first made with: 4:3, three times 320 x 240 */
#define ICO_WINDOWVIDEO_W 960
#define ICO_WINDOWVIDEO_H 720

/* the window's mode as SDL has it */
int ico_window_video_mode_now(SDL_Window *w);
/* (tests): production calls ico_window_video_mode.  Asks SDL for borderless
   fullscreen at the desktop resolution (want 1) or the window back (want
   0), waits for the window system's answer (SDL_SyncWindow: the request is
   asynchronous and can be denied), logs what the window became and its
   size in pixels, and returns the real state: 1 fullscreen, 0 windowed.
   pxW and pxH (may be NULL) receive the pixel size read back. A refused
   request is logged with SDL's reason. */
int ico_window_video_fullscreen(SDL_Window *w, int want, int *pxW, int *pxH);
/* Sets the fullscreen mode the window takes when it goes fullscreen: its
   display's desktop mode (SDL_GetDesktopDisplayMode: the resolution and
   refresh rate the desktop already has), which makes SDL's fullscreen an
   exclusive one (SDL_SetWindowFullscreenMode) without a mode change.  When
   the desktop mode is unknown or SDL refuses it, NULL (SDL's borderless
   desktop fullscreen).  Logs which; returns 1 for the desktop mode, 0 for
   NULL.  Applies at once to a window already fullscreen. */
int ico_window_video_desktop_mode(SDL_Window *w);
/* Puts the window in mode: FULLSCREEN is an exclusive fullscreen at the
   desktop's own mode (ico_window_video_desktop_mode);
   BORDERLESS a frameless window over its display (on Wayland, which does
   not let a window place itself, a frameless maximised one); WINDOWED the
   framed window at the rectangle it had before it left the windowed state.
   Waits for the window system, logs, and returns the real mode and the
   pixel size as ico_window_video_fullscreen does. */
int ico_window_video_mode(SDL_Window *w, int mode, int *pxW, int *pxH);
/* A window was made (the start, a change of the Graphics API) in mode at
   width x height, the Windowed size, and is attached; from says in words
   where the mode came from, for the line "window: window mode M, from ...".
   chromeos: the session is ChromeOS's.

   There, on Wayland, by Chromium's source a window first shown in full
   screen gets the size of the whole work area as its windowed size,
   whatever size it was made at (components/exo/shell_surface_base.cc at
   95faed352be0: restore_bounds is the work area clamped to the size of the
   content, which is the full screen's; ash/wm/default_state.cc at
   d0831ae437c6: UpdateBoundsFromState gives it back when full screen ends),
   and a windowed window's size is the program's to choose (exo
   ShellSurface::GetWidgetBounds follows the surface).  So the Windowed size
   is asked for once, the first time full screen ends by the system's own
   key (ico_window_video_tick), and by the same source ChromeOS keeps the
   window's size itself from then on.  A window that comes out of full
   screen snapped to a side is the player's choice and is left alone:
   ChromeOS names no such state to a Wayland program, so it is told by its
   size (nearly the full screen's on both axes, or not). */
void ico_window_video_made(SDL_Window *w, int mode, int width, int height, int chromeos,
                           const char *from);
/* Once a pump of the game's loop: when the window's mode or size has been
   still for ICO_WINDOWVIDEO_QUIET_MS after a change, the request above where
   it is due, and one line with the size in use, the size the game last asked
   for and the last size that was not the game's.  1 when it asked for a
   size. */
#define ICO_WINDOWVIDEO_QUIET_MS 500u
int ico_window_video_tick(SDL_Window *w, Uint64 nowNs);
/* A borderless window moved to another display (or whose display changed
   size): fits it to the display again.  1 when it did. */
int ico_window_video_refit(SDL_Window *w);

#endif /* ICO_PLATFORM_WINDOW_VIDEO_H */
