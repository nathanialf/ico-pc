/*
 * port/platform/window_x_lost.c: see window_x_lost.h.
 */
#include "window_x_lost.h"

#include <SDL3/SDL.h>
#include <stdio.h>

#include "card_route_host.h"

#if defined(__linux__) && !defined(__ANDROID__) && !defined(ICO_HEADLESS)

#include <dlfcn.h>
#include <unistd.h>

#include "config.h"
#include "diag_host.h"
#include "last_run.h"

typedef int (*IoErrorHandler)(void *display);
typedef void (*IoErrorExitHandler)(void *display, void *data);

static SDL_AtomicInt s_lost;

static int SDLCALL end_late(void *data)
{
    (void)data;
    SDL_Delay(WINDOW_X_LOST_END_S * 1000);
    fprintf(stderr,
            "window: the game did not end within %d s of the X server's: ended here, the settings "
            "%s\n",
            WINDOW_X_LOST_END_S, ico_config_save() == 0 ? "saved" : "not saved");
    (void)last_run_end_async_first("ended by the end of its window bridge's X server", 0);
    _exit(1);
}

/* on the thread that met the broken connection, inside Xlib */
static int on_io_error(void *display)
{
    (void)display;
    if (SDL_AddAtomicInt(&s_lost, 1) == 0) {
        char left[256];
        SDL_Event quit;
        SDL_Thread *t;
        card_route_x11_ended(left, sizeof left);
        fprintf(stderr,
                "window: the connection to the X server of the game's own bridge broke: %s; the "
                "game ends as for a closed window\n",
                left);
        SDL_zero(quit);
        quit.type = SDL_EVENT_QUIT;
        (void)SDL_PushEvent(&quit);
        t = SDL_CreateThread(end_late, "ico_x_lost", NULL);
        SDL_DetachThread(t);
    }
    return 0;
}

/* Xlib calls this next, and exits when it is its own; the calls after the
   return find the connection marked as broken and do nothing */
static void on_io_error_exit(void *display, void *data)
{
    (void)display;
    (void)data;
}

void window_x_lost_watch(struct SDL_Window *window)
{
    static bool s_said;
    void *display, *lib;

    if (card_route_in_use() != 2 || window == NULL) {
        return;
    }
    display = SDL_GetPointerProperty(SDL_GetWindowProperties(window),
                                     SDL_PROP_WINDOW_X11_DISPLAY_POINTER, NULL);
    lib = dlopen("libX11.so.6", RTLD_LAZY | RTLD_NOLOAD); /* SDL's */
    if (display == NULL || lib == NULL) {
        return;
    }
    IoErrorHandler (*set)(IoErrorHandler);
    void (*setExit)(void *, IoErrorExitHandler, void *);
    *(void **)&set = dlsym(lib, "XSetIOErrorHandler");
    *(void **)&setExit = dlsym(lib, "XSetIOErrorExitHandler");
    if (set != NULL) {
        (void)set(on_io_error);
    }
    if (setExit != NULL) {
        setExit(display, on_io_error_exit, NULL);
    } else if (!s_said) {
        ico_diag_log("window: this system's Xlib ends the program itself when its X server ends "
                     "(older than 1.7)");
    }
    s_said = true;
    (void)dlclose(lib); /* SDL holds it */
}

#else

void window_x_lost_watch(struct SDL_Window *window)
{
    (void)window;
}

#endif
