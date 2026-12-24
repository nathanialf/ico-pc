/*
 * port/platform/window_long_call.h
 *
 * The window's side of long_call.h: the records' calls, the window's state
 * and events and the game thread's spans taken in, the lines written.
 * Everything on the window's thread; no call of the driver.
 */
#ifndef ICO_PLATFORM_WINDOW_LONG_CALL_H
#define ICO_PLATFORM_WINDOW_LONG_CALL_H

#include <SDL3/SDL.h>

#include "rd.h"

/* The window's state, read once a pump: a change is kept, and the end of a
   covered window (no event of its own has a line) is logged */
void window_long_call_state(SDL_Window *w);
/* A window event with a line (window_pump.c): kept for the lines */
void window_long_call_event(SDL_Window *w, const char *name);
/* The window's state in words, for the event's line: "selected",
   "not selected, covered" ... */
const char *window_state_text(SDL_Window *w, char *buf, size_t size);
/* A record as it pops (window_host.c perf_drain) */
void window_long_call_record(const RdPerfRecord *r);
/* The game's step of ms, and the pump of ms, that ended now */
void window_long_call_step(double ms);
void window_long_call_pump(double ms);
/* The 10 s block's lines */
void window_long_call_block(void);

#endif
