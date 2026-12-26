/*
 * port/platform/window_video.c
 *
 * The fullscreen request and its readback (window_video.h).
 */
#include "window_video.h"
#include <stdio.h>
#include <string.h>

int ico_window_video_fullscreen(SDL_Window *w, int want, int *pxW, int *pxH)
{
    const char *what = want ? "on" : "off";
    int pw = 0, ph = 0;

    /* no mode set: SDL's borderless fullscreen at the desktop resolution
       (never an exclusive mode) */
    if (!SDL_SetWindowFullscreen(w, want != 0)) {
        fprintf(stderr, "window: fullscreen %s refused: %s\n", what, SDL_GetError());
    }
    /* the window manager answers later, and may say no: wait for it, then
       read what the window is rather than what was asked */
    SDL_SyncWindow(w);
    const int real = (SDL_GetWindowFlags(w) & SDL_WINDOW_FULLSCREEN) != 0;
    SDL_GetWindowSizeInPixels(w, &pw, &ph);
    fprintf(stderr, "window: fullscreen %s (window %dx%d pixels)%s\n", real ? "on" : "off", pw, ph,
            real != (want != 0) ? "; the window manager did not follow the request" : "");
    if (pxW != NULL) {
        *pxW = pw;
    }
    if (pxH != NULL) {
        *pxH = ph;
    }
    return real;
}

/* The window's mode.  The windowed rectangle is remembered
   when the window leaves the windowed state, and comes back with it. */
static int s_haveRect;
static int s_rectX, s_rectY, s_rectW, s_rectH;
static int s_maximizedByUs; /* Wayland's borderless is a maximised window */

static int s_askedBorderless; /* the last request was Borderless */

/* The window's size as the game asked for it, as the system gave it and as
   it is (window_video.h ico_window_video_made, ico_window_video_tick) */
static struct {
    int first;        /* ChromeOS: first shown in full screen, not out of it yet by the game */
    int madeW, madeH; /* the Windowed size it was made with */
    int askMode;      /* the game's last request, and its size (0: a mode without one) */
    int askW, askH;
    int sysW, sysH;      /* the last size that was not the game's request (0: none) */
    int fullW, fullH;    /* the size in full screen (0: not seen in it yet) */
    int mode, max, w, h; /* as last seen */
    int open;            /* changed, not settled yet */
    Uint64 changeNs;
} s_size;

static void asked(int mode, int w, int h)
{
    s_size.askMode = mode;
    s_size.askW = w;
    s_size.askH = h;
}

static const char *mode_name(int mode)
{
    return mode == ICO_WINDOWVIDEO_FULLSCREEN   ? "fullscreen"
           : mode == ICO_WINDOWVIDEO_BORDERLESS ? "borderless"
                                                : "windowed";
}

/* SDL's offscreen and dummy drivers have no window borders to take away,
   so SDL leaves the frameless flag alone there: the request stands in */
static int driver_has_borders(void)
{
    const char *d = SDL_GetCurrentVideoDriver();

    return d != NULL && strcmp(d, "offscreen") != 0 && strcmp(d, "dummy") != 0;
}

static int real_mode(SDL_Window *w)
{
    const SDL_WindowFlags f = SDL_GetWindowFlags(w);

    if (f & SDL_WINDOW_FULLSCREEN) {
        return ICO_WINDOWVIDEO_FULLSCREEN;
    }
    if (f & SDL_WINDOW_BORDERLESS) {
        return ICO_WINDOWVIDEO_BORDERLESS;
    }
    return (s_askedBorderless && !driver_has_borders()) ? ICO_WINDOWVIDEO_BORDERLESS
                                                        : ICO_WINDOWVIDEO_WINDOWED;
}

int ico_window_video_mode_now(SDL_Window *w)
{
    return real_mode(w);
}

static void leave_fullscreen(SDL_Window *w)
{
    if (SDL_GetWindowFlags(w) & SDL_WINDOW_FULLSCREEN) {
        if (!SDL_SetWindowFullscreen(w, false)) {
            fprintf(stderr, "window: leaving fullscreen refused: %s\n", SDL_GetError());
        }
        SDL_SyncWindow(w);
    }
}

static void remember_rect(SDL_Window *w)
{
    if (real_mode(w) != ICO_WINDOWVIDEO_WINDOWED || s_maximizedByUs) {
        return; /* not the windowed rectangle */
    }
    if (s_size.first) {
        return; /* ChromeOS's own size for it (ico_window_video_made) */
    }
    SDL_GetWindowPosition(w, &s_rectX, &s_rectY);
    SDL_GetWindowSize(w, &s_rectW, &s_rectH);
    s_haveRect = s_rectW > 0 && s_rectH > 0;
}

static int on_wayland(void)
{
    const char *d = SDL_GetCurrentVideoDriver();

    return d != NULL && strcmp(d, "wayland") == 0;
}

int ico_window_video_desktop_mode(SDL_Window *w)
{
    const SDL_DisplayID d = SDL_GetDisplayForWindow(w);
    const SDL_DisplayMode *m = d != 0 ? SDL_GetDesktopDisplayMode(d) : NULL;

#ifdef __APPLE__
    /* macOS: a set mode is a fullscreen without its own Space; the desktop
       fullscreen (NULL) is what Mac games use */
    (void)m;
    SDL_SetWindowFullscreenMode(w, NULL);
    return 0;
#endif
    /* SDL_SetWindowFullscreenMode takes one of the display's modes
       (SDL_video.h); the desktop mode SDL reports is one.  Without it, or
       refused, NULL: SDL's borderless fullscreen at the desktop
       resolution, the request of a driver that has no modes */
    if (m != NULL && SDL_SetWindowFullscreenMode(w, m)) {
        fprintf(stderr, "window: fullscreen asks the desktop's mode %dx%d at %.2f Hz (exclusive)\n",
                m->w, m->h, (double)m->refresh_rate);
        return 1;
    }
    fprintf(stderr,
            "window: fullscreen without a mode (the desktop's mode %s: %s); SDL's desktop "
            "fullscreen\n",
            m == NULL ? "is unknown" : "was refused", SDL_GetError());
    SDL_SetWindowFullscreenMode(w, NULL);
    return 0;
}

int ico_window_video_mode(SDL_Window *w, int mode, int *pxW, int *pxH)
{
    int pw = 0, ph = 0;

    if (mode < ICO_WINDOWVIDEO_WINDOWED || mode > ICO_WINDOWVIDEO_FULLSCREEN) {
        mode = ICO_WINDOWVIDEO_WINDOWED;
    }
    s_askedBorderless = mode == ICO_WINDOWVIDEO_BORDERLESS;
    asked(mode, 0, 0);
    if (mode == ICO_WINDOWVIDEO_FULLSCREEN) {
        remember_rect(w);
        if (s_maximizedByUs) {
            SDL_RestoreWindow(w);
            s_maximizedByUs = 0;
        }
        SDL_SetWindowBordered(w, true);
        /* the desktop's own mode: an exclusive fullscreen without a change
           of resolution or refresh rate */
        ico_window_video_desktop_mode(w);
        if (!SDL_SetWindowFullscreen(w, true)) {
            fprintf(stderr, "window: fullscreen refused: %s\n", SDL_GetError());
        }
    } else if (mode == ICO_WINDOWVIDEO_BORDERLESS) {
        remember_rect(w); /* before leaving fullscreen: that is not the windowed rectangle */
        leave_fullscreen(w);
        SDL_SetWindowBordered(w, false);
        if (on_wayland()) {
            /* a client cannot place its window there: maximised instead */
            fprintf(stderr, "window: borderless on Wayland: maximised without a frame\n");
            SDL_MaximizeWindow(w);
            s_maximizedByUs = 1;
        } else {
            SDL_Rect b;

            if (s_maximizedByUs) {
                SDL_RestoreWindow(w);
                s_maximizedByUs = 0;
            }
            if (SDL_GetDisplayBounds(SDL_GetDisplayForWindow(w), &b) && b.w > 0 && b.h > 0) {
                SDL_SetWindowPosition(w, b.x, b.y);
                SDL_SetWindowSize(w, b.w, b.h);
            } else {
                fprintf(stderr, "window: the display's bounds are unknown: %s\n", SDL_GetError());
            }
        }
    } else {
        const int full = real_mode(w) == ICO_WINDOWVIDEO_FULLSCREEN;

        leave_fullscreen(w);
        if (s_maximizedByUs) {
            SDL_RestoreWindow(w);
            s_maximizedByUs = 0;
        }
        SDL_SetWindowBordered(w, true);
        if (full) {
            SDL_GetWindowSize(w, &s_size.sysW, &s_size.sysH);
        }
        asked(mode, s_haveRect ? s_rectW : ICO_WINDOWVIDEO_W,
              s_haveRect ? s_rectH : ICO_WINDOWVIDEO_H);
        s_size.first = 0;
        if (s_haveRect) {
            SDL_SetWindowSize(w, s_rectW, s_rectH);
            SDL_SetWindowPosition(w, s_rectX, s_rectY);
        } else {
            SDL_SetWindowSize(w, ICO_WINDOWVIDEO_W, ICO_WINDOWVIDEO_H);
            SDL_SetWindowPosition(w, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
        }
    }
    /* the window manager answers later, and may say no: wait, then read what
       the window is rather than what was asked */
    SDL_SyncWindow(w);
    const int real = real_mode(w);
    SDL_GetWindowSizeInPixels(w, &pw, &ph);
    /* fullscreen: exclusive at a mode, or SDL's desktop fullscreen (what
       the window system made of the request: Wayland, gamescope and macOS
       handle a mode as they can) */
    const char *how = real != ICO_WINDOWVIDEO_FULLSCREEN ? ""
                      : SDL_GetWindowFullscreenMode(w) != NULL
                          ? ", the desktop's mode asked (exclusive)"
                          : ", desktop fullscreen";
    fprintf(stderr, "window: mode %s (window %dx%d pixels%s)%s\n", mode_name(real), pw, ph, how,
            real != mode ? "; the window manager did not follow the request" : "");
    if (pxW != NULL) {
        *pxW = pw;
    }
    if (pxH != NULL) {
        *pxH = ph;
    }
    return real;
}

void ico_window_video_made(SDL_Window *w, int mode, int width, int height, int chromeos,
                           const char *from)
{
    memset(&s_size, 0, sizeof(s_size));
    s_size.madeW = width;
    s_size.madeH = height;
    s_size.first = w != NULL && chromeos && on_wayland() && mode == ICO_WINDOWVIDEO_FULLSCREEN;
    s_size.mode = -1; /* the first tick sees a change: the start's own line */
    if (w != NULL && real_mode(w) == ICO_WINDOWVIDEO_FULLSCREEN) {
        SDL_GetWindowSize(w, &s_size.fullW, &s_size.fullH);
    }
    asked(mode, mode == ICO_WINDOWVIDEO_WINDOWED ? width : 0,
          mode == ICO_WINDOWVIDEO_WINDOWED ? height : 0);
    fprintf(stderr, "window: window mode %s, from %s; the Windowed size is %dx%d%s\n",
            mode_name(mode), from, s_haveRect ? s_rectW : width, s_haveRect ? s_rectH : height,
            s_size.first ? " (ChromeOS gives a window first shown in full screen the whole work "
                           "area instead: asked for once when full screen first ends)"
                         : "");
}

/* the settled size's line */
static void size_line(SDL_Window *w)
{
    char ask[64], sys[64] = "";
    int pw = 0, ph = 0;
    const char *how = s_size.askW > 0 && on_wayland()
                          ? "SDL holds the size asked for; Wayland does not confirm it"
                          : "as asked";

    SDL_GetWindowSizeInPixels(w, &pw, &ph);
    if (s_size.askW > 0) {
        snprintf(ask, sizeof(ask), "%s %dx%d", mode_name(s_size.askMode), s_size.askW, s_size.askH);
    } else {
        snprintf(ask, sizeof(ask), "%s", mode_name(s_size.askMode));
    }
    if (s_size.sysW > 0) {
        snprintf(sys, sizeof(sys), "; the last size not the game's %dx%d", s_size.sysW,
                 s_size.sysH);
    }
    if (s_size.mode != s_size.askMode) {
        how = "the mode was changed by the system or one of its keys, not by the game";
    } else if (s_size.askW > 0 && (s_size.w != s_size.askW || s_size.h != s_size.askH)) {
        how = "the size is the system's or the player's, not the one asked for";
    }
    fprintf(stderr,
            "window: size: %s%s %dx%d in use (%dx%d pixels, scale %.3g); the game last asked for "
            "%s%s: %s\n",
            mode_name(s_size.mode), s_size.max ? " maximised" : "", s_size.w, s_size.h, pw, ph,
            (double)SDL_GetWindowDisplayScale(w), ask, sys, how);
}

/* The size full screen gave way to is the work area's, not a snap's: over
   three quarters of the full screen's on both axes.  The largest snap a key
   or the window menu makes is two thirds of one axis (Chromium,
   chromeos/ui/frame/caption_buttons/snap_controller.h kTwoThirdSnapRatio);
   the shelf takes less than a quarter. */
static int nearly_full(void)
{
    return 4 * s_size.w > 3 * s_size.fullW && 4 * s_size.h > 3 * s_size.fullH;
}

/* ChromeOS's window out of full screen for the first time: the Windowed
   size, never more than the system gave.  1 when it asked. */
static int first_size(SDL_Window *w)
{
    int askW = s_haveRect ? s_rectW : s_size.madeW;
    int askH = s_haveRect ? s_rectH : s_size.madeH;

    s_size.first = 0;
    if (!nearly_full()) {
        fprintf(stderr,
                "window: size: out of full screen for the first time: the system gave %dx%d of "
                "the full screen's %dx%d, a part of the screen: left as it is\n",
                s_size.w, s_size.h, s_size.fullW, s_size.fullH);
        return 0;
    }
    askW = askW < s_size.w ? askW : s_size.w;
    askH = askH < s_size.h ? askH : s_size.h;
    asked(ICO_WINDOWVIDEO_WINDOWED, askW, askH);
    if (askW == s_size.w && askH == s_size.h) {
        return 0;
    }
    s_size.sysW = s_size.w;
    s_size.sysH = s_size.h;
    const bool ok = SDL_SetWindowSize(w, askW, askH);
    fprintf(stderr,
            "window: size: out of full screen for the first time: the system gave %dx%d, the "
            "Windowed size %dx%d asked%s%s\n",
            s_size.w, s_size.h, askW, askH, ok ? "" : "; refused: ", ok ? "" : SDL_GetError());
    return 1;
}

int ico_window_video_tick(SDL_Window *w, Uint64 nowNs)
{
    int cw = 0, ch = 0;

    if (w == NULL) {
        return 0;
    }
    const SDL_WindowFlags f = SDL_GetWindowFlags(w);
    const int mode = real_mode(w), max = (f & SDL_WINDOW_MAXIMIZED) != 0;

    if ((f & SDL_WINDOW_MINIMIZED) != 0 || !SDL_GetWindowSize(w, &cw, &ch)) {
        return 0;
    }
    if (mode != s_size.mode || max != s_size.max || cw != s_size.w || ch != s_size.h) {
        if (cw != s_size.askW || ch != s_size.askH) {
            s_size.sysW = cw;
            s_size.sysH = ch;
        }
        s_size.mode = mode;
        s_size.max = max;
        s_size.w = cw;
        s_size.h = ch;
        s_size.open = 1;
        s_size.changeNs = nowNs;
        if (mode == ICO_WINDOWVIDEO_FULLSCREEN) {
            s_size.fullW = cw;
            s_size.fullH = ch;
        }
        return 0;
    }
    if (!s_size.open || nowNs - s_size.changeNs < ICO_WINDOWVIDEO_QUIET_MS * 1000000ull) {
        return 0;
    }
    if (s_size.first && s_size.fullW > 0 && mode == ICO_WINDOWVIDEO_WINDOWED && !max &&
        first_size(w)) {
        s_size.changeNs = nowNs; /* its own line once the answer settled */
        return 1;
    }
    s_size.open = 0;
    size_line(w);
    return 0;
}

int ico_window_video_refit(SDL_Window *w)
{
    SDL_Rect b;
    int x = 0, y = 0, pw = 0, ph = 0;

    if (real_mode(w) != ICO_WINDOWVIDEO_BORDERLESS || on_wayland()) {
        return 0; /* Wayland's maximised window follows its display itself */
    }
    if (!SDL_GetDisplayBounds(SDL_GetDisplayForWindow(w), &b) || b.w <= 0 || b.h <= 0) {
        return 0;
    }
    SDL_GetWindowPosition(w, &x, &y);
    SDL_GetWindowSize(w, &pw, &ph);
    if (x == b.x && y == b.y && pw == b.w && ph == b.h) {
        return 0;
    }
    fprintf(stderr, "window: borderless refitted to its display (%dx%d at %d,%d)\n", b.w, b.h, b.x,
            b.y);
    SDL_SetWindowPosition(w, b.x, b.y);
    SDL_SetWindowSize(w, b.w, b.h);
    return 1;
}
