/*
 * port/platform/test/card_route_live.c
 *
 * A hand-run stand-in for the game's window start on ChromeOS's Linux, for
 * a machine or a replica where the game itself cannot be started (no disc
 * there): the game's own card_route_host.c, card_bridge.c, gfx_check.c,
 * gpu_access_linux.c, win_bridge.c and video_start.c, called in the order
 * window_host.c and start_guard_host.c call them, with a window of SDL's
 * and a clear colour for the game's renderer.  Not a ctest (it needs a
 * session and ChromeOS's bridge program), not shipped.
 *
 *     card_route_live <logs folder> [automatic|opengl|opengles|vulkan]
 *                     [--switch] [--hold <seconds>]
 *
 * It prints every line the game would log (the route's lines begin
 * "window: route:"), draws 30 pictures (a colour that changes), and with
 * --switch closes its window and opens one on the other of OpenGL and
 * OpenGL ES, as a change of the Graphics API does; --hold keeps drawing
 * for that long (for a picture of the screen, or to end it from outside).
 * The check's processes are this program again (the game's own check).
 * docs/port/TESTING_PROGRAMS.md says how it is used.
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "../card_bridge_x.h"
#include "../card_route.h"
#include "../card_route_host.h"
#include "../gles_library.h"
#include "../gpu_access_linux.h"
#include "../start_guard.h"
#include "../video_start.h"

static const char *s_logs = ".";
static const char *s_chosen; /* NULL: Automatic */

/* --- what the game's other files give card_route_host.c -------------------- */

void ico_diag_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    printf("\n");
    fflush(stdout);
}

void ico_diag_step(const char *fmt, ...)
{
    va_list ap;
    printf("step: ");
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    printf("\n");
    fflush(stdout);
}

void ico_diag_watchdog_pause(int paused)
{
    (void)paused;
}

const char *ico_diag_version(void)
{
    return "card_route_live";
}

const char *ico_config_get_string(const char *key, const char *fallback)
{
    return strcmp(key, "video.backend") == 0 && s_chosen != NULL ? s_chosen : fallback;
}

int ico_host_logs_dir(char *out, size_t size)
{
    return snprintf(out, size, "%s", s_logs) < (int)size ? 0 : -1;
}

static bool have(const char *name)
{
    return strcmp(name, "opengl") == 0 || strcmp(name, "opengles") == 0 ||
           strcmp(name, "vulkan") == 0;
}

/* --- a window and its pictures ---------------------------------------------- */

typedef const unsigned char *(*GetStringFn)(unsigned name);
typedef void (*ClearColorFn)(float r, float g, float b, float a);
typedef void (*ClearFn)(unsigned mask);
typedef void (*FinishFn)(void);

static int window_run(const char *api, int pictures, double holdS)
{
    const int es = strcmp(api, "opengles") == 0;
    SDL_Window *w;
    SDL_GLContext ctx;
    GetStringFn getString;
    ClearColorFn clearColor;
    ClearFn clear;
    FinishFn finish;
    const char *renderer;
    char words[260];
    Uint64 t0;
    int n = 0;

    SDL_GL_ResetAttributes();
    if (es) {
        const char *lib = ico_gles_library_system();
        if (ico_gles_library_needs_hint(lib)) {
            SDL_SetHint(SDL_HINT_OPENGL_LIBRARY, lib);
            printf("live: OpenGL ES's library: %s\n", lib);
        }
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    } else {
        SDL_ResetHint(SDL_HINT_OPENGL_LIBRARY);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    }
    w = SDL_CreateWindow("ICO", 640, 448, SDL_WINDOW_OPENGL);
    if (w == NULL) {
        printf("live: no window for %s: %s\n", api, SDL_GetError());
        return 1;
    }
    ctx = SDL_GL_CreateContext(w);
    if (ctx == NULL) {
        printf("live: no context for %s: %s\n", api, SDL_GetError());
        SDL_DestroyWindow(w);
        return 1;
    }
    getString = (GetStringFn)SDL_GL_GetProcAddress("glGetString");
    clearColor = (ClearColorFn)SDL_GL_GetProcAddress("glClearColor");
    clear = (ClearFn)SDL_GL_GetProcAddress("glClear");
    finish = (FinishFn)SDL_GL_GetProcAddress("glFinish");
    if (getString == NULL || clearColor == NULL || clear == NULL || finish == NULL) {
        printf("live: %s's entry points are not there\n", api);
        return 1;
    }
    renderer = (const char *)getString(0x1F01 /* GL_RENDERER */);
    /* window_host.c: window_soft_start once the renderer is up */
    card_route_renderer_up(api, renderer);
    card_route_start_over();
    printf("live: window up on %s, video driver %s, renderer %s%s\n", api,
           SDL_GetCurrentVideoDriver(), renderer != NULL ? renderer : "(none)",
           card_route_words(words, sizeof words));
    fflush(stdout);
    (void)SDL_GL_SetSwapInterval(0);
    t0 = SDL_GetTicks();
    while (n < pictures || (double)(SDL_GetTicks() - t0) < holdS * 1000.0) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_QUIT) {
                holdS = 0.0;
                pictures = 0;
            }
        }
        /* orange for OpenGL ES, blue for OpenGL, a third channel that moves */
        clearColor(es ? 1.0f : 0.1f, 0.5f, es ? 0.1f : 1.0f, 1.0f);
        clear(0x4000 /* GL_COLOR_BUFFER_BIT */);
        finish();
        if (!SDL_GL_SwapWindow(w)) {
            printf("live: picture %d was not presented: %s\n", n, SDL_GetError());
            break;
        }
        n++;
        if (holdS > 0.0) {
            SDL_Delay(30);
        }
    }
    printf("live: %d pictures presented on %s in %.2f s\n", n, api,
           (double)(SDL_GetTicks() - t0) / 1000.0);
    fflush(stdout);
    SDL_GL_DestroyContext(ctx);
    SDL_DestroyWindow(w);
    return 0;
}

int main(int argc, char **argv)
{
    const char *backend, *other;
    double hold = 0.0;
    int doSwitch = 0, onRoute, rc;
    bool up;

    if (getenv(CARD_BRIDGE_X_ENV) != NULL) {
        return card_bridge_x_child_main(argc, argv);
    }
    if (getenv(CARD_ROUTE_CHECK_ENV) != NULL) {
        return card_route_check_child_main(); /* main_host.c does the same */
    }
    if (argc < 2) {
        fprintf(stderr, "usage: card_route_live <logs folder> [automatic|opengl|opengles|vulkan] "
                        "[--switch] [--hold <seconds>]\n");
        return 2;
    }
    s_logs = argv[1];
    for (int i = 2; i < argc; i++) {
        if (strcmp(argv[i], "--switch") == 0) {
            doSwitch = 1;
        } else if (strcmp(argv[i], "--hold") == 0 && i + 1 < argc) {
            hold = strtod(argv[++i], NULL);
        } else if (strcmp(argv[i], "automatic") != 0) {
            s_chosen = argv[i];
        }
    }
    /* window_host.c: the device's access, then the start's API (Automatic
       starts on Vulkan), which the route may change */
#if ICO_GPU_ACCESS_BUILD
    ico_gpu_access_start();
#endif
    backend = card_route_begin(s_chosen != NULL ? s_chosen : "vulkan", have);
    /* start_guard_host.c start_guard_video_start */
    onRoute = card_route_before_video();
    {
        const IcoGpuAccessFacts *f = ico_gpu_access_current();
        const char *usual = start_guard_base_order(f != NULL && f->cros);
        up = false;
        while (onRoute) {
            up = ico_video_start_orders("card_route_live", onRoute == 2 ? "x11" : "wayland",
                                        onRoute == 2 ? "x11" : NULL);
            if (!card_route_after_video(up ? SDL_GetCurrentVideoDriver() : NULL)) {
                break;
            }
            if (up) {
                SDL_QuitSubSystem(SDL_INIT_VIDEO);
                up = false;
            }
            onRoute = card_route_before_video();
        }
        if (!up) {
            up = ico_video_start_orders("card_route_live", usual, NULL);
        }
    }
    if (!up) {
        printf("live: SDL's video did not start: %s\n", ico_video_start_failure());
        return 1;
    }
    /* this stand-in has no Vulkan renderer: OpenGL in its place, as
       Automatic's walk goes on to on such a system */
    if (strcmp(backend, "vulkan") == 0) {
        backend = "opengl";
    }
    rc = window_run(backend, 30, hold);
    if (rc == 0 && doSwitch) {
        other = strcmp(backend, "opengles") == 0 ? "opengl" : "opengles";
        printf("live: the Graphics API changes to %s: the window closes and opens again\n", other);
        rc = window_run(other, 30, 0.0);
        if (rc == 0) {
            printf("live: and back to %s\n", backend);
            rc = window_run(backend, 30, 0.0);
        }
    }
    SDL_Quit();
    printf("live: ended with %d\n", rc);
    return rc;
}
