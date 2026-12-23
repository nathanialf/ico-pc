/*
 * port/platform/window_x_lost.h
 *
 * The end of the X server of the game's own bridge while the game runs
 * (card_bridge_x.h, issue 243).  Xlib's answer to a broken connection is
 * exit(1) on whichever thread met it, the render thread inside a GL call
 * among them: no settings saved, the end-of-run steps run under the other
 * threads' feet.  On a Wayland connection SDL turns the same into its quit
 * event.  So on the bridge's X server the broken connection is that here
 * too: a log line with what is left of the server and the bridge program, a
 * quit event, and the game ends as when its window is closed; a run that has
 * not ended by then in WINDOW_X_LOST_END_S (a thread held in a call that
 * waits for the server) is ended with its settings saved.
 *
 * Only on that server: on a desktop the X server's end is the session's.
 * libX11 1.7 or later (XSetIOErrorExitHandler; Debian 13 has 1.8); without
 * it Xlib's own way stays, with the log's line before it.
 */
#ifndef ICO_PLATFORM_WINDOW_X_LOST_H
#define ICO_PLATFORM_WINDOW_X_LOST_H

struct SDL_Window;

#define WINDOW_X_LOST_END_S 10

/* After the window was made or made again: nothing off the bridge's X
   server */
void window_x_lost_watch(struct SDL_Window *window);

#endif /* ICO_PLATFORM_WINDOW_X_LOST_H */
