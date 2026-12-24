/*
 * port/platform/test/window_events_test.c
 *
 * The window system's events that get a line of their own (window_events.h):
 * the theme with what it is now, a sound device in and out without its name
 * (it may hold the player's), the ones with no
 * more to say; none for the events that have their line elsewhere or come by
 * the hundred.
 */
#include "window_events.h"

#include <stdio.h>
#include <string.h>

static int failures;

/* a device with a name is up: its number and kind are said, its name is not */
static void test_no_device_name(void)
{
    SDL_Event e;
    int n = 0;
    SDL_AudioDeviceID *d;

    SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        printf("FAIL the dummy sound driver: %s\n", SDL_GetError());
        failures++;
        return;
    }
    for (int rec = 0; rec < 2; rec++) {
        d = rec ? SDL_GetAudioRecordingDevices(&n) : SDL_GetAudioPlaybackDevices(&n);
        if (d == NULL || n < 1 || SDL_GetAudioDeviceName(d[0]) == NULL) {
            printf("FAIL no named device\n");
            failures++;
            SDL_free(d);
            continue;
        }
        for (int k = 0; k < 2; k++) {
            char t[192], w[64];

            SDL_zero(e);
            e.type = k ? SDL_EVENT_AUDIO_DEVICE_FORMAT_CHANGED : SDL_EVENT_AUDIO_DEVICE_ADDED;
            e.adevice.which = d[0];
            e.adevice.recording = rec != 0;
            snprintf(w, sizeof w, " (%s %u)", rec ? "microphone" : "output", (unsigned)d[0]);
            if (!window_events_text(&e, t, sizeof t) || strcmp(t, w) != 0) {
                printf("FAIL \"%s\", want \"%s\"\n", t, w);
                failures++;
            }
        }
        SDL_free(d);
    }
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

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
    test_no_device_name();
    printf("window_events_test: %s\n", failures ? "FAILED" : "ok");
    return failures != 0;
}
