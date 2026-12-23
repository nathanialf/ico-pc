/*
 * port/platform/window_own.h
 *
 * Which window an SDL event is for (issue 243).  The game has more than one
 * SDL window: the OpenGL compile threads each hold a hidden one of 1x1
 * pixels (port/rhi/gl/gl_compile.c), and SDL sends that window's events
 * through the one queue the game reads.  Its size event, taken for the
 * game's, made the renderer's output one pixel for a picture or two at
 * every switch to OpenGL or OpenGL ES: the change screen drawn into it was
 * the bar's colour stretched over the window.
 *
 * SDL only, no game state: window_own_test drives it on SDL's offscreen
 * video driver.
 */
#ifndef ICO_PLATFORM_WINDOW_OWN_H
#define ICO_PLATFORM_WINDOW_OWN_H

#include <SDL3/SDL.h>
#include <stdbool.h>

/* false: a window event (SDL_EVENT_WINDOW_FIRST to SDL_EVENT_WINDOW_LAST:
   sizes, focus, shown, moved, close, all of them) of a window that is not
   game, which the game's handlers must not see.  true for every other
   event, with no game window (NULL), and for a close request whose window is
   gone: that was the game's own before a Graphics API switch made it anew,
   and the player's wish stands. */
bool ico_window_event_ours(const SDL_Event *e, SDL_Window *game);

/* SDL_PollEvent without the other windows' events; the first one passed
   over in a run is logged */
bool ico_window_poll(SDL_Event *e, SDL_Window *game);

/* the first queued event of type that is the game window's, taken from the
   queue (SDL_PeepEvents: nothing is pumped); the other windows' of that
   type are dropped on the way */
bool ico_window_take(SDL_Event *e, Uint32 type, SDL_Window *game);

#endif /* ICO_PLATFORM_WINDOW_OWN_H */
