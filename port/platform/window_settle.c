/*
 * port/platform/window_settle.c
 *
 * The window's size at start, read until it is settled (window_settle.h,
 * settle_size.h).
 */
#include "window_settle.h"

#include <stdio.h>
#include "settle_size.h"

#if defined(__ANDROID__) || defined(ICO_IOS)
/* the display's mode in pixels (0 when SDL has none) */
static void displayPixels(SDL_Window *window, int *dw, int *dh)
{
    const SDL_DisplayMode *dm = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window));
    *dw = *dh = 0;
    if (dm != NULL && dm->w > 0 && dm->h > 0) {
        const float k = dm->pixel_density > 0.0f ? dm->pixel_density : 1.0f;
        *dw = (int)((float)dm->w * k + 0.5f);
        *dh = (int)((float)dm->h * k + 0.5f);
    }
}
#endif

void window_settle(SDL_Window *window, int *w, int *h)
{
    *w = *h = 0;
#if defined(__ANDROID__) || defined(ICO_IOS)
    SettleSize s = {0};
    int result = SETTLE_WAIT;
    const Uint64 t0 = SDL_GetTicks();
    int dw = 0, dh = 0;
    for (;;) {
        /* the window's events: SDL takes the surface's new size from them */
        SDL_PumpEvents();
        if (!SDL_GetWindowSizeInPixels(window, w, h)) {
            *w = *h = 0;
        }
        displayPixels(window, &dw, &dh);
        result = settle_size_step(&s, SDL_GetTicks() - t0, *w, *h, dw, dh);
        if (result != SETTLE_WAIT) {
            break;
        }
        SDL_Delay(5);
    }
    fprintf(stderr,
            "window: start-up size: %dx%d pixels (%s; the display %dx%d; the first read %dx%d, "
            "%u reads, %u change%s, in %llu ms): the renderer and its start-up checks are made "
            "at it\n",
            *w, *h, settle_size_why(result), dw, dh, s.firstW, s.firstH, s.reads, s.changes,
            s.changes == 1 ? "" : "s", (unsigned long long)(SDL_GetTicks() - t0));
#else
    SDL_GetWindowSizeInPixels(window, w, h);
#endif
}
