/*
 * port/platform/desktop_host.h
 *
 * The window host's side of the applications-menu entry (desktop_icon.h):
 * this machine's data folder, program path, icon and platform given to the
 * pure functions, and the name the window carries.  Linux desktops; every
 * other platform has the fixed name alone.
 */
#ifndef ICO_PLATFORM_DESKTOP_HOST_H
#define ICO_PLATFORM_DESKTOP_HOST_H

#include <SDL3/SDL.h>

#if defined(__linux__) && !defined(__ANDROID__)

/* SDL_SetAppMetadata for the game, before SDL's video starts: its name,
   version (NULL: none) and the id the window carries (ico_desktop_icon_id). */
void ico_desktop_host_metadata(const char *version);

/* Extras > Add to the applications menu.  The program is the one Add to
   Steam starts: the AppImage file when run from one.  The picture is the
   icon the title screen's capture made; before it exists the entry is
   written without one.  UI_DESKTOP_* (port/ui/settings.h). */
int ico_desktop_host_press(void);

/* An entry an earlier press wrote is brought up to date: at the start
   (start 1) and when the title's capture has just made an icon (start 0).
   On ChromeOS an entry that needs its new id waits at the start while a
   capture is due, for ChromeOS may keep the first letter it reads. */
void ico_desktop_host_refresh(int start);

/* The window is gone: an entry still waiting gets its new id now, and one
   under an earlier id goes. */
void ico_desktop_host_close(void);

#else

static inline void ico_desktop_host_metadata(const char *version)
{
    SDL_SetAppMetadata("ICO PC", version, "com.defnf.icopc");
}

#endif

#endif
