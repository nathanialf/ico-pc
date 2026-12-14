/* video_start.c: starting SDL's video system with a second try (video_start.h). */
#include "video_start.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>

#if defined(__linux__) && !defined(__ANDROID__) && defined(__x86_64__)
/* X11 first: the window, fullscreen and pacing rules of this build were
 * checked on X11 (and on XWayland on Wayland desktops); SDL's own order
 * would take Wayland first on a compositor with the fifo-v1 protocol
 * (SDL_waylandvideo.c Wayland_IsPreferred).  Wayland when X11 opens no
 * display, and whenever the player asks for it by name. */
#define VIDEO_START_ORDER "x11,wayland"
#else
#define VIDEO_START_ORDER NULL
#endif

static char s_failure[512];

const char *ico_video_start_default_order(void)
{
    return VIDEO_START_ORDER;
}

const char *ico_video_start_failure(void)
{
    return s_failure;
}

size_t ico_video_start_failure_text(char *out, size_t cap, const char *asked, const char *askedErr,
                                    const char *tried, const char *triedErr)
{
    int n;

    if (!out || cap == 0) {
        return 0;
    }
    if (!askedErr || !askedErr[0]) {
        askedErr = "no reason given";
    }
    if (!triedErr || !triedErr[0]) {
        triedErr = "no reason given";
    }
    if ((!asked || !asked[0]) && tried && tried[0]) {
        n = snprintf(out, cap, "No display could be opened (tried: %s: %s)", tried, triedErr);
    } else if (!asked || !asked[0]) {
        n = snprintf(out, cap, "No display could be opened (%s)", triedErr);
    } else {
        n = snprintf(out, cap, "No display could be opened (asked for: %s: %s; then tried: %s: %s)",
                     asked, askedErr, tried && tried[0] ? tried : "the system's own choice",
                     triedErr);
    }
    if (n < 0) {
        out[0] = '\0';
        return 0;
    }
    return (size_t)n < cap ? (size_t)n : cap - 1;
}

/* the drivers SDL's own choice goes through: every one in the library but
 * those it takes by name only (SDL_nullvideo.c, SDL_offscreenvideo.c) */
static void own_choice_names(char *out, size_t cap)
{
    size_t at = 0;

    out[0] = '\0';
    for (int i = 0; i < SDL_GetNumVideoDrivers(); i++) {
        const char *d = SDL_GetVideoDriver(i);

        if (!d || strcmp(d, "offscreen") == 0 || strcmp(d, "dummy") == 0 ||
            strcmp(d, "evdev") == 0) {
            continue;
        }
        const int n = snprintf(out + at, cap - at, "%s%s", at ? ", " : "", d);

        if (n < 0 || (size_t)n >= cap - at) {
            out[at] = '\0';
            break;
        }
        at += (size_t)n;
    }
}

/* drops a request by name for this process: SDL's copy of the environment
 * (its hints read that one), the process's own (a library that reads it
 * later, and SDL's hint for a program this one starts) and the hint */
static void drop_request(void)
{
    SDL_Environment *env = SDL_GetEnvironment();

    if (env != NULL) {
        SDL_UnsetEnvironmentVariable(env, "SDL_VIDEO_DRIVER");
        SDL_UnsetEnvironmentVariable(env, "SDL_VIDEODRIVER");
    }
    SDL_unsetenv_unsafe("SDL_VIDEO_DRIVER");
    SDL_unsetenv_unsafe("SDL_VIDEODRIVER");
    SDL_ResetHint(SDL_HINT_VIDEO_DRIVER);
}

bool ico_video_start_orders(const char *who, const char *first, const char *second)
{
    char asked[96] = "", from[64] = "", what[224], err1[192] = "", err2[192] = "", tried[160];
    bool own = false; /* the order in force is this build's, not the player's */

    if (!who) {
        who = "window";
    }
    s_failure[0] = '\0';
    if (SDL_WasInit(SDL_INIT_VIDEO) & SDL_INIT_VIDEO) {
        return SDL_InitSubSystem(SDL_INIT_VIDEO); /* up already: one more hold on it */
    }
    const char *h = SDL_GetHint(SDL_HINT_VIDEO_DRIVER);

    if (h != NULL && h[0] != '\0') {
        snprintf(asked, sizeof asked, "%s", h);
        const char *var = SDL_getenv("SDL_VIDEO_DRIVER") != NULL  ? "SDL_VIDEO_DRIVER"
                          : SDL_getenv("SDL_VIDEODRIVER") != NULL ? "SDL_VIDEODRIVER"
                                                                  : NULL;
        if (var != NULL) {
            snprintf(from, sizeof from, "asked for by %s in the environment", var);
        } else {
            snprintf(from, sizeof from, "asked for by a hint");
        }
    } else if (first != NULL && first[0] != '\0' &&
               SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, first, SDL_HINT_DEFAULT)) {
        own = true;
        snprintf(asked, sizeof asked, "%s", first);
        snprintf(from, sizeof from, "this build's order");
    }
    const bool up = SDL_InitSubSystem(SDL_INIT_VIDEO);

    if (own) {
        /* SDL has read the order: the hint goes back to the environment's
           (none), so a later start does not take it for a request by name */
        char keep[192];

        snprintf(keep, sizeof keep, "%s", up ? "" : SDL_GetError());
        SDL_ResetHint(SDL_HINT_VIDEO_DRIVER);
        if (!up) {
            SDL_SetError("%s", keep);
        }
    }
    if (up) {
        const char *drv = SDL_GetCurrentVideoDriver();

        if (own) {
            fprintf(stderr,
                    "%s: video: SDL's %s video driver, from this build's order \"%s\" (nothing "
                    "asked for by name; SDL_VIDEODRIVER in the environment names another)\n",
                    who, drv != NULL ? drv : "(none)", asked);
        } else if (asked[0] != '\0') {
            fprintf(stderr, "%s: video: SDL's %s video driver, as \"%s\" %s\n", who,
                    drv != NULL ? drv : "(none)", asked, from);
        }
        return true;
    }
    snprintf(err1, sizeof err1, "%s", SDL_GetError());
    if (asked[0] == '\0') {
        /* SDL's own choice found nothing: there is no other order to try */
        ico_video_start_failure_text(s_failure, sizeof s_failure, NULL, NULL, NULL, err1);
        fprintf(stderr, "%s: video: no display could be opened by SDL's own choice: %s\n", who,
                err1);
        return false;
    }
    if (own) {
        snprintf(what, sizeof what, "this build's order \"%s\" opened no display", asked);
    } else {
        snprintf(what, sizeof what, "SDL's \"%s\" video driver, %s, did not start", asked, from);
    }
    fprintf(stderr, "%s: video: %s (%s); trying again with %s\n", who, what, err1,
            second != NULL && second[0] != '\0' ? second : "SDL's own choice");
    drop_request();
    if (second != NULL && second[0] != '\0') {
        SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, second, SDL_HINT_DEFAULT);
        snprintf(tried, sizeof tried, "%s", second);
    } else {
        own_choice_names(tried, sizeof tried);
    }
    const bool up2 = SDL_InitSubSystem(SDL_INIT_VIDEO);

    snprintf(err2, sizeof err2, "%s", up2 ? "" : SDL_GetError());
    if (second != NULL && second[0] != '\0') {
        SDL_ResetHint(SDL_HINT_VIDEO_DRIVER);
    }
    if (up2) {
        const char *drv = SDL_GetCurrentVideoDriver();

        if (own) {
            fprintf(stderr, "%s: video: the display opened with SDL's %s video driver instead\n",
                    who, drv != NULL ? drv : "(none)");
        } else {
            fprintf(stderr,
                    "%s: video: the display opened with SDL's %s video driver instead; the "
                    "request for \"%s\" is dropped for this run\n",
                    who, drv != NULL ? drv : "(none)", asked);
        }
        return true;
    }
    /* the build's own order is not something the player asked for */
    ico_video_start_failure_text(s_failure, sizeof s_failure, own ? NULL : asked, err1, tried,
                                 err2);
    fprintf(stderr, "%s: video: %s\n", who, s_failure);
    SDL_SetError("%s", err2);
    return false;
}

bool ico_video_start(const char *who)
{
    return ico_video_start_orders(who, VIDEO_START_ORDER, NULL);
}
