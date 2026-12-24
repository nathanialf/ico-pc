/*
 * port/platform/window_events.c
 *
 * The window system's other events, in words (window_events.h).
 */
#include "window_events.h"

#include <stdio.h>

bool window_events_text(const SDL_Event *e, char *buf, size_t size)
{
    buf[0] = '\0';
    switch (e->type) {
    case SDL_EVENT_SYSTEM_THEME_CHANGED: {
        const SDL_SystemTheme t = SDL_GetSystemTheme();

        snprintf(buf, size, " (now %s)",
                 t == SDL_SYSTEM_THEME_DARK    ? "dark"
                 : t == SDL_SYSTEM_THEME_LIGHT ? "light"
                                               : "not known");
        return true;
    }
    case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED: {
        SDL_Window *w = SDL_GetWindowFromID(e->window.windowID);

        if (w != NULL) {
            snprintf(buf, size, " (now %.3g)", (double)SDL_GetWindowDisplayScale(w));
        }
        return true;
    }
    case SDL_EVENT_AUDIO_DEVICE_ADDED:
    case SDL_EVENT_AUDIO_DEVICE_REMOVED:
    case SDL_EVENT_AUDIO_DEVICE_FORMAT_CHANGED: {
        /* the kind and SDL's number, never the name: headsets carry their
           owner's, and logs are shared */
        snprintf(buf, size, " (%s %u)", e->adevice.recording ? "microphone" : "output",
                 (unsigned)e->adevice.which);
        return true;
    }
    case SDL_EVENT_LOW_MEMORY:
    case SDL_EVENT_LOCALE_CHANGED:
    case SDL_EVENT_KEYMAP_CHANGED:
    case SDL_EVENT_WINDOW_MAXIMIZED:
    case SDL_EVENT_WINDOW_ENTER_FULLSCREEN:
    case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN:
    case SDL_EVENT_WINDOW_HDR_STATE_CHANGED:
    case SDL_EVENT_WINDOW_ICCPROF_CHANGED:
    case SDL_EVENT_RENDER_DEVICE_RESET:
    case SDL_EVENT_RENDER_DEVICE_LOST:
        return true;
    default:
        return false;
    }
}
