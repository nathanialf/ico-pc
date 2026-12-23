/*
 * port/platform/card_bridge_x.h
 *
 * The other form of the game's own window bridge on ChromeOS's Linux
 * (card_bridge.h, card_route.h): the same program as the bridge of an X
 * server of the game's own, so the game's window is an X11 one and ChromeOS
 * draws its frame (win_frame.h), while the graphics chip is still reached
 * through the primary node (held out: CARD_ROUTE_X11_WINDOW in card_route.h
 * is 0, and no start opens it):
 *     <program> -X --glamor --force-drm-device=<card> \
 *               --enable-linux-dmabuf --stable-scaling --enable-xshape \
 *               --no-exit-with-child --xwayland-cmd-prefix=<this program> \
 *               <this program>
 * the form of ChromeOS's own service for X11 programs (sommelier-x@.service)
 * with the node named.  In -X mode the program starts an X server
 * (Xwayland), is its window manager, and once the server is up starts the
 * program named last with DISPLAY set.
 *
 * Both programs it starts are this one again, told apart by their
 * arguments (card_bridge_x_child_main, dispatched at the top of main):
 *  - without arguments: writes DISPLAY to the pipe the game reads
 *    (card_bridge_x_ready) and ends;
 *  - with arguments, the X server's command line: becomes the X server, in a
 *    user and mount namespace of its own in which the render node's name
 *    leads to the primary node.  The X server is told the primary node and
 *    looks for the render node of the same device, which it prefers
 *    (hw/xwayland/xwayland-glamor-gbm.c xwl_drm_handle_device).
 *    ChromeOS's, Xwayland 1.20.14, tries to open that one first and keeps
 *    the primary node when it does not open; Debian 13's, 24.1.6, takes it
 *    unopened, fails on it and goes on without DRI3, on the processor (both
 *    seen in the replica).  With both names on the primary node every
 *    version keeps that one and has the bridge authenticate it, and so do
 *    its clients through DRI3.  The namespace is that process's alone: no
 *    file is changed and no right is asked for; where Linux allows none a
 *    line says so and the X server starts without it.
 *
 * Linux only.  The C library only; tested with fake bridge programs
 * (card_route_test).
 */
#ifndef ICO_PLATFORM_CARD_BRIDGE_X_H
#define ICO_PLATFORM_CARD_BRIDGE_X_H

#include <stddef.h>

#include "card_bridge.h"

/* what a child of the bridge program is told: "<fd> <card> <render node>" */
#define CARD_BRIDGE_X_ENV "ICO_CARD_BRIDGE_X"

/* Starts it: 0 with b filled (b->clientFd: the pipe card_bridge_x_ready
   reads), -1 with why.  self: this program's own file. */
int card_bridge_x_start(const char *program, const char *self, const char *card, const char *render,
                        const char *logPath, CardBridge *b, char *why, size_t size);
/* Waits for the X server: 1 with its display (":1") in display and the pipe
   closed; 0 when the bridge program ended (collected) or named none within
   limitMs, how says which.  Afterwards card_bridge_alive and
   card_bridge_stop as for the other form; it never ends by itself. */
int card_bridge_x_ready(CardBridge *b, int limitMs, char *display, size_t displaySize, char *how,
                        size_t size);
/* Removes what the bridge program leaves in the runtime folder for its
   display once it was stopped (a socket for input methods and its lock,
   sommelier.cc sl_handle_display_ready_event) */
void card_bridge_x_files(const char *display);
/* a file of this name and the game's process number holds its display while
   the X server runs */
#define CARD_BRIDGE_X_MARK "ico-pc-x-"
/* The same for runs that ended without that (killed): the count */
int card_bridge_x_sweep(void);
/* The bridge's own children (CARD_BRIDGE_X_ENV is set): does not return as
   the X server; else the exit status */
int card_bridge_x_child_main(int argc, char **argv);

#endif /* ICO_PLATFORM_CARD_BRIDGE_X_H */
