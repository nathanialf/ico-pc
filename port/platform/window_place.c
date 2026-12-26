/*
 * port/platform/window_place.c
 *
 * The start's window on a video driver without a window manager
 * (window_place.h; the rule is gl_switch_rule.c's).
 */
#include "window_place.h"

#include <stdio.h>
#include <SDL3/SDL.h>

#include "video_options.h"

/* set by window_start_place, after SDL's video start */
static int s_displayOnly;
static IcoWindowPlace s_last;
static int s_fresh; /* s_last not taken yet */

IcoWindowPlace window_start_place(int mode, int w, int h)
{
    const char *driver = SDL_GetCurrentVideoDriver();
    IcoDisplaySize sizes[32];
    int n = 0, deskW = 0, deskH = 0;

    s_displayOnly = ico_window_display_only(driver);
    if (s_displayOnly) {
        const SDL_DisplayID d = SDL_GetPrimaryDisplay();
        const SDL_DisplayMode *desk = d != 0 ? SDL_GetDesktopDisplayMode(d) : NULL;
        int count = 0;
        SDL_DisplayMode **list = d != 0 ? SDL_GetFullscreenDisplayModes(d, &count) : NULL;

        if (desk != NULL) {
            deskW = desk->w;
            deskH = desk->h;
        }
        for (int i = 0; list != NULL && i < count && n < (int)(sizeof sizes / sizeof sizes[0]);
             i++) {
            sizes[n].w = list[i]->w;
            sizes[n].h = list[i]->h;
            n++;
        }
        SDL_free(list);
    }
    const IcoWindowPlace p =
        ico_window_start_place(driver, mode, ICO_WINDOW_FULLSCREEN, w, h, deskW, deskH, sizes, n);
    static int said;

    s_last = p;
    s_fresh = 1;

    if (p.displayOnly && !said) {
        said = 1; /* once a start: Automatic's later tries open the same way */
        if (p.changed) {
            fprintf(stderr,
                    "window: the video driver %s has no window manager, so the game's window "
                    "is the display: opened fullscreen at the display's mode %dx%d in place of "
                    "the %s option's %dx%d window (%s, of %d listed; the option and the config "
                    "file are left as they are; Options > Display shows Fullscreen)\n",
                    driver, p.w, p.h, ico_video_window_mode_name(mode), w, h,
                    deskW > 0 && deskH > 0 ? "the display's desktop mode"
                    : n > 0                ? "the display's first listed mode"
                                           : "the display's mode is not known: SDL chooses",
                    n);
        } else {
            fprintf(stderr,
                    "window: the video driver %s has no window manager, so the game's window "
                    "is the display: fullscreen at %dx%d, as the option asks\n",
                    driver, p.w, p.h);
        }
    }
    return p;
}

int window_place_take(IcoWindowPlace *p)
{
    const int fresh = s_fresh;

    *p = s_last;
    s_fresh = 0;
    return fresh;
}

int window_place_display_only(void)
{
    return s_displayOnly;
}

int window_place_keeps(const char *modeName)
{
    if (!s_displayOnly) {
        return 0;
    }
    const char *driver = SDL_GetCurrentVideoDriver();

    fprintf(stderr,
            "window: Window mode %s asked: not applied, the video driver %s has no window "
            "manager and the game's window stays the display, fullscreen\n",
            modeName, driver != NULL ? driver : "(none)");
    return 1;
}
