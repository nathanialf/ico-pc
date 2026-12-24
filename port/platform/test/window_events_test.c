/*
 * port/platform/test/window_events_test.c
 *
 * The window system's events that get a line of their own (window_events.h):
 * the theme with what it is now, a sound device in and out, the ones with no
 * more to say; none for the events that have their line elsewhere or come by
 * the hundred.
 */
#include "window_events.h"

#include <stdio.h>
#include <string.h>

static int failures;

static void want(Uint32 type, bool line, const char *text)
{
    SDL_Event e;
    char t[192] = "x";

    SDL_zero(e);
    e.type = type;
    e.adevice.which = 7;
    if (window_events_text(&e, t, sizeof t) != line || strcmp(t, text) != 0) {
        printf("FAIL event %#x: \"%s\", want \"%s\"\n", (unsigned)type, t, text);
        failures++;
    }
}

int main(void)
{
    /* no video driver up: the theme is not known */
    want(SDL_EVENT_SYSTEM_THEME_CHANGED, true, " (now not known)");
    want(SDL_EVENT_AUDIO_DEVICE_REMOVED, true, " (output 7)");
    want(SDL_EVENT_WINDOW_MAXIMIZED, true, "");
    want(SDL_EVENT_WINDOW_LEAVE_FULLSCREEN, true, "");
    want(SDL_EVENT_KEYMAP_CHANGED, true, "");
    want(SDL_EVENT_LOW_MEMORY, true, "");
    want(SDL_EVENT_WINDOW_FOCUS_LOST, false, "");
    want(SDL_EVENT_WINDOW_MOVED, false, "");
    want(SDL_EVENT_MOUSE_MOTION, false, "");
    want(SDL_EVENT_KEY_DOWN, false, "");
    printf("window_events_test: %s\n", failures ? "FAILED" : "ok");
    return failures != 0;
}
