/* window_made.h: what is noted of a window the game just made (at the start,
 * or for a change of the Graphics API): its mode and Windowed size, and in
 * words where the mode came from, to window_video.h ico_window_video_made. */
#ifndef PORT_PLATFORM_WINDOW_MADE_H
#define PORT_PLATFORM_WINDOW_MADE_H

#include <SDL3/SDL.h>

/* once a new window is attached; nothing on Android and iOS, whose window
   is always the whole screen */
void window_made(SDL_Window *w);

#endif
