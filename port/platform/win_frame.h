/*
 * port/platform/win_frame.h
 *
 * Who draws the frame of the game's window (its title bar, which moves it)
 * in this Linux session, and which of SDL's window systems is asked first
 * for it (issue 243: from v0.12.7 on a Chromebook's windowed window had no
 * title bar).
 *
 * On X11 the window manager draws it.  On Wayland one of three does:
 *  - the compositor, for a program that asks through xdg-decoration
 *    (zxdg_decoration_manager_v1); SDL asks wherever it is offered
 *    (SDL 3.4.18, SDL_waylandvideo.c handle_registry_global,
 *    SDL_waylandwindow.c);
 *  - libdecor inside the program, when the system has the library and one of
 *    its plugins (SDL_waylandvideo.c Wayland_LoadLibdecor: loaded by name,
 *    where the compositor offers no xdg-decoration); the game ships none;
 *  - nobody.
 *
 * ChromeOS, read in its sources at HEAD:
 *  - its compositor has xdg-decoration and draws the frame of a window that
 *    asks (components/exo/wayland/server.cc, xdg_shell.cc
 *    WaylandXdgToplevelDecoration; the default is the client's own, none),
 *    and the same through its own zaura_surface.set_frame;
 *  - its window bridge for Linux programs, sommelier, hands a Wayland
 *    program neither: sl_registry_handler passes on the globals it knows and
 *    no other, xdg-decoration is not one of them, and zaura_shell it keeps
 *    for itself (vm_tools/sommelier/sommelier.cc);
 *  - for a program that opens an X11 window the bridge is the window manager
 *    itself and asks ChromeOS for the frame (sommelier-window.cc
 *    sl_window_update: zaura_surface_set_frame, NORMAL where the window has
 *    not asked to be without; sommelier.cc PROPERTY_MOTIF_WM_HINTS).
 * https://chromium.googlesource.com/chromium/src/+/HEAD/components/exo/wayland/
 * https://chromium.googlesource.com/chromiumos/platform2/+/HEAD/vm_tools/sommelier/
 * Debian's image for ChromeOS has no libdecor.
 *
 * So on ChromeOS X11 is asked first when the session's Wayland offers no
 * frame of either kind, the X server answers and the graphics device's
 * render node does not open: the processor draws then either way.  Where it
 * opens Wayland stays first, for the chip is reached there, and whether the
 * session's X server hands it on is not known beforehand.  A start on the game's own
 * way to the graphics chip (card_route.h) opens a Wayland window and has no
 * title bar: the form with an X server of its own, which has one
 * (card_bridge_x.h), is held out (CARD_ROUTE_X11_WINDOW).
 *
 * The pure parts and the socket's reader are tested over made-up sessions
 * (win_frame_test).
 */
#ifndef ICO_PLATFORM_WIN_FRAME_H
#define ICO_PLATFORM_WIN_FRAME_H

#include <stddef.h>

#include "win_bridge.h"

typedef enum WinFrameLibdecor {
    WIN_FRAME_LIBDECOR_NONE = 0,  /* the library does not load */
    WIN_FRAME_LIBDECOR_NO_PLUGIN, /* it does, with no plugin beside it: it draws no frame */
    WIN_FRAME_LIBDECOR_DRAWS,
} WinFrameLibdecor;

typedef struct WinFrameFacts {
    int cros;       /* ChromeOS's Linux environment */
    int asked;      /* SDL_VIDEODRIVER or SDL_VIDEO_DRIVER names a driver */
    int chipRoute;  /* this start's window goes through the game's own bridge to the chip: 1 a
                       Wayland one, 2 an X11 one */
    int nodeOpens;  /* the graphics device's render node opens for this user: the usual way to the
                       chip, on Wayland */
    WbSock wayland; /* the session's Wayland socket */
    int globals;    /* how many globals it named */
    int decoration; /* zxdg_decoration_manager_v1 is one */
    int whole;      /* its list was read to the end */
    WinFrameLibdecor libdecor;
    WbSock x; /* DISPLAY's socket (asked only when X11 could be wanted for the frame) */
} WinFrameFacts;

/* 1 when a Wayland window of this session has a frame as far as the facts
   say; a list not read to the end names no lack (1) */
int win_frame_on_wayland(const WinFrameFacts *f);
/* 1: ask X11 before Wayland, for the frame.  Called once without x (not
   asked: WB_SOCK_NOT_SET) it says with -1 that x is needed to decide. */
int win_frame_x11_first(const WinFrameFacts *f);
/* The log's line for the facts and the decision; its length */
size_t win_frame_line(const WinFrameFacts *f, int x11First, char *out, size_t size);

/* Reads a Wayland socket's list of globals (wl_registry.global) up to its
   end (the answer to wl_display.sync) or for limitMs, into f's wayland,
   globals, decoration and whole; Linux, elsewhere WB_SOCK_NOT_SET. */
void win_frame_read_globals(const char *path, int limitMs, WinFrameFacts *f);
/* Whether libdecor loads as SDL loads it and has a plugin; name NULL: the
   library SDL asks for. */
WinFrameLibdecor win_frame_libdecor(const char *name);

#endif /* ICO_PLATFORM_WIN_FRAME_H */
