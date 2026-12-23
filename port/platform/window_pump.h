/*
 * port/platform/window_pump.h
 *
 * The event pump's long calls (issue 105), moved out of window_host.c (its
 * file size gate): the window's thread.
 */
#ifndef ICO_PLATFORM_WINDOW_PUMP_H
#define ICO_PLATFORM_WINDOW_PUMP_H

#include <SDL3/SDL.h>
#include <stdbool.h>
#include <stddef.h>

/* the parts of the pump the slow-pump line and the watchdog name */
#define PART_POLL "the system's messages and SDL's own work (SDL_PollEvent)"
#define PART_JOYSTICKS "the controllers' scan and update (SDL_UpdateJoysticks)"

/* the watchdog's description of a pump the system holds (diag_host.h
   ico_diag_set_os_wait_describe; the watchdog's thread: reads only) */
void pump_describe(char *out, size_t size);

/* A part of the pump that began at t0 (SDL_GetTicksNS): over 1 s
   (PUMP_WATCH_SLOW_NS), a line naming it with the window messages and SDL
   events before it */
void pump_slow(const char *part, Uint64 t0);

/* SDL_PollEvent without the events of windows that are not game
   (window_own.h), marked as a wait the system holds (the watchdog does not
   count it, diag_host.h ico_diag_os_wait_enter) and timed */
bool pump_poll(SDL_Event *e, SDL_Window *game);

#ifdef _WIN32
/* SDL_UpdateJoysticks, out of SDL_PollEvent on Windows
   (SDL_HINT_AUTO_UPDATE_JOYSTICKS, ico_window_open): the same */
void pump_joysticks(void);
/* window_host.c's [dev] joystick_directinput (ICO_JOYSTICK_DIRECTINPUT): 0
   when the config turned SDL's DirectInput controller scan off */
int window_joy_directinput(void);
#endif

/* The SDL events the slow-pump line lists (NULL: not listed: the ones that
   come by the hundred) */
const char *pump_event_name(Uint32 type);

/* The system's events worth a line of their own as they come: the
   window's focus and visibility, the displays, the joysticks */
void pump_event_line(const SDL_Event *e, const char *name);

#endif /* ICO_PLATFORM_WINDOW_PUMP_H */
