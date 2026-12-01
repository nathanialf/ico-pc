/*
 * port/platform/window_settle.h
 *
 * The window's size at start, read until it is settled before the renderer
 * and its start-up checks are made at it (settle_size.h decides; Android and
 * iOS only, where the window is made before the system bars are hidden).
 */
#ifndef ICO_PLATFORM_WINDOW_SETTLE_H
#define ICO_PLATFORM_WINDOW_SETTLE_H

#include <SDL3/SDL.h>

/* The window's pixel size into *w, *h.  Android and iOS: the window's
   events taken and its size read every 5 ms until settle_size_step says it
   is settled (at once at the display's size; else after 250 ms without a
   change, at most 1500 ms), with one line:
     window: start-up size: 3040x1440 pixels (the display's size; the first
     read 3040x1286, 4 reads, 1 change, in 21 ms): the renderer and its
     start-up checks are made at it
   Elsewhere: the size read once, no line */
void window_settle(SDL_Window *window, int *w, int *h);

#endif
