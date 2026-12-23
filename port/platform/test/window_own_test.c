/* window_own_test.c: the events of a second window kept from the game's
 * handlers (window_own.h, issue 243), on SDL's offscreen video driver.
 *
 * The game's window is 1104x828 and a hidden 1x1 window stands for the
 * OpenGL compile thread's, as gl_compile.c makes it.  A follower takes the
 * size of every pixel size event it is given, as window_host.c's handlers
 * do: after the second window's events it must still be the game's size.
 *
 * Exit 77 (skipped) when SDL has no offscreen video driver. */
#include "../window_own.h"
#include <stdio.h>

static int s_failures;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL " __VA_ARGS__);                                                           \
            printf("\n");                                                                          \
            s_failures++;                                                                          \
        }                                                                                          \
    } while (0)

typedef struct Seen {
    int w, h, sizes, others, closes, keys;
} Seen;

static void follow(Seen *s, const SDL_Event *e, SDL_WindowID game)
{
    if (e->type >= SDL_EVENT_WINDOW_FIRST && e->type <= SDL_EVENT_WINDOW_LAST &&
        e->window.windowID != game) {
        s->others++;
    }
    switch (e->type) {
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        s->w = e->window.data1;
        s->h = e->window.data2;
        s->sizes++;
        break;
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        s->closes++;
        break;
    case SDL_EVENT_KEY_DOWN:
        s->keys++;
        break;
    default:
        break;
    }
}

static void push(Uint32 type, SDL_WindowID id, int a, int b)
{
    SDL_Event e;
    SDL_zero(e);
    e.type = type;
    e.window.windowID = id;
    e.window.data1 = a;
    e.window.data2 = b;
    CHECK(SDL_PushEvent(&e), "SDL_PushEvent: %s", SDL_GetError());
}

int main(void)
{
    SDL_Event e;

    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        printf("SKIP window_own_test: SDL_Init(offscreen): %s\n", SDL_GetError());
        return 77;
    }
    SDL_Window *game = SDL_CreateWindow("game", 1104, 828, SDL_WINDOW_RESIZABLE);
    SDL_Window *hidden = SDL_CreateWindow("compile", 1, 1, SDL_WINDOW_HIDDEN);
    if (game == NULL || hidden == NULL) {
        printf("SKIP window_own_test: SDL_CreateWindow: %s\n", SDL_GetError());
        SDL_Quit();
        return 77;
    }
    const SDL_WindowID gameId = SDL_GetWindowID(game), otherId = SDL_GetWindowID(hidden);

    /* whatever the driver itself sent for both, then the reporter's order:
       the hidden window's size after the game's own */
    push(SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED, gameId, 1104, 828);
    push(SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED, otherId, 1, 1);
    push(SDL_EVENT_WINDOW_DISPLAY_CHANGED, otherId, 1, 0);
    push(SDL_EVENT_WINDOW_FOCUS_LOST, otherId, 0, 0);
    push(SDL_EVENT_WINDOW_CLOSE_REQUESTED, otherId, 0, 0);
    push(SDL_EVENT_KEY_DOWN, 0, 0, 0);
    {
        Seen s = {0};
        while (ico_window_poll(&e, game)) {
            follow(&s, &e, gameId);
        }
        CHECK(s.w == 1104 && s.h == 828, "the output followed another window: %dx%d", s.w, s.h);
        CHECK(s.sizes >= 1, "the game's own size event is missing");
        CHECK(s.others == 0, "%d events of another window came through", s.others);
        CHECK(s.closes == 0, "another window's close request came through");
        CHECK(s.keys == 1, "a key press was lost (%d)", s.keys);
    }

    /* the game's own close, and one of a window that is gone (the game's
       before a switch) */
    push(SDL_EVENT_WINDOW_CLOSE_REQUESTED, gameId, 0, 0);
    push(SDL_EVENT_WINDOW_CLOSE_REQUESTED, 4000, 0, 0);
    push(SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED, 4000, 640, 448);
    {
        Seen s = {0};
        while (ico_window_poll(&e, game)) {
            follow(&s, &e, gameId);
        }
        CHECK(s.closes == 2, "%d close requests of 2", s.closes);
        CHECK(s.sizes == 0, "a gone window's size came through");
    }

    /* by kind, as the screens before the window loop take them */
    push(SDL_EVENT_WINDOW_CLOSE_REQUESTED, otherId, 0, 0);
    push(SDL_EVENT_WINDOW_CLOSE_REQUESTED, gameId, 0, 0);
    push(SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED, gameId, 800, 600);
    CHECK(ico_window_take(&e, SDL_EVENT_WINDOW_CLOSE_REQUESTED, game) &&
              e.window.windowID == gameId,
          "the game's close request was not the one taken");
    CHECK(!ico_window_take(&e, SDL_EVENT_WINDOW_CLOSE_REQUESTED, game),
          "another window's close request was taken");
    CHECK(ico_window_poll(&e, game) && e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED &&
              e.window.data1 == 800,
          "the size event left in the queue is gone");

    /* no game window yet: nothing is held back */
    push(SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED, otherId, 1, 1);
    {
        /* the poll before left SDL's own mark in the queue: the first may end at it */
        const bool got = ico_window_poll(&e, NULL) || ico_window_poll(&e, NULL);
        CHECK(got && e.window.windowID == otherId, "an event was held back with no game window");
    }

    SDL_DestroyWindow(hidden);
    SDL_DestroyWindow(game);
    SDL_Quit();
    if (s_failures == 0) {
        printf("window_own_test: ok\n");
    }
    return s_failures != 0;
}
