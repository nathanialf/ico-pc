/*
 * port/platform/window_own.c: see window_own.h.
 */
#include "window_own.h"
#include <stdio.h>

bool ico_window_event_ours(const SDL_Event *e, SDL_Window *game)
{
    if (e->type < SDL_EVENT_WINDOW_FIRST || e->type > SDL_EVENT_WINDOW_LAST || game == NULL ||
        e->window.windowID == SDL_GetWindowID(game)) {
        return true;
    }
    return e->type == SDL_EVENT_WINDOW_CLOSE_REQUESTED &&
           SDL_GetWindowFromID(e->window.windowID) == NULL;
}

static void passed_over(const SDL_Event *e)
{
    static bool s_said;
    if (!s_said) {
        s_said = true;
        fprintf(stderr,
                "window: an event of another window of this process passed over (kind 0x%x, its "
                "values %d and %d); more are not logged\n",
                (unsigned)e->type, (int)e->window.data1, (int)e->window.data2);
    }
}

bool ico_window_poll(SDL_Event *e, SDL_Window *game)
{
    while (SDL_PollEvent(e)) {
        if (ico_window_event_ours(e, game)) {
            return true;
        }
        passed_over(e);
    }
    return false;
}

bool ico_window_take(SDL_Event *e, Uint32 type, SDL_Window *game)
{
    while (SDL_PeepEvents(e, 1, SDL_GETEVENT, type, type) == 1) {
        if (ico_window_event_ours(e, game)) {
            return true;
        }
        passed_over(e);
    }
    return false;
}
