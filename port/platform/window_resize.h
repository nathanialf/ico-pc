/* window_resize.h: the window's pixel size on its way to the renderer
 * (docs/port/DISPLAY.md, "A window being resized"): the output follows each
 * size, the scene's size the last one once it settled (resize_settle.h).
 * The window's thread. */
#ifndef PORT_PLATFORM_WINDOW_RESIZE_H
#define PORT_PLATFORM_WINDOW_RESIZE_H

#include <SDL3/SDL.h>

/* a renderer about to be made at w x h: nothing waits */
void window_resize_made(int w, int h);
/* the size the scene is made for; w x h with none noted yet */
void window_resize_in_use(int w, int h, int *useW, int *useH);
/* a size event */
void window_resize_event(int w, int h);
/* once a pump: what is due.  now: both at once (the start, the window back
   from the background) */
void window_resize_pump(int now);
/* a window was made in mode at w x h (window_host.c window_create): start 1
   at the start, 0 for a change of the Graphics API (window_video.h
   ico_window_video_made) */
void window_resize_window_made(SDL_Window *win, int mode, int w, int h, int start);
/* a start-up picture, before the game's loop pumps: the window's mode and
   size watched (ico_window_video_tick; window_resize_pump does it too) */
void window_resize_start_picture(void);
/* the renderer's output followed a swapchain the system made at another
   size (rd_output_followed): a size like an event's */
void window_resize_followed(void);
/* inside ico_window_pump's event loop (window_resize_watch) */
void window_resize_polling(int on);
/* an SDL event watch: the picture while the system holds the window */
bool SDLCALL window_resize_watch(void *userdata, SDL_Event *event);
/* the display change that starts now follows a window's new size, not a
   choice in a menu; window_resize_chosen: a choice came into force */
int window_resize_caused(void);
void window_resize_chosen(void);

/* window_host.c: the options and the size in use to the renderer; the touch
   zones made again */
void window_resize_apply(void);
void window_resize_touch(void);

#endif
