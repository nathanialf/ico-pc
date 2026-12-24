/* window_start.h: the window's start-up screen and its change screen
 * (start_screen.h for the state and layout, start_screen_draw.h for the
 * renderer's drawer; docs/port/PLATFORM.md, "The start-up screen").
 *
 * The start (window_start_begin before the game's renderer starts, to
 * window_start_finish at the game's first frame): one bar over the
 * segments, OpenGL's shaders (gl_start_screen.c counts them into the same
 * state), the self-tests, the pipeline set and, on Android, the disc and
 * game data and "Starting the game" (main_host.c).  Its weights come from
 * the last start's times on this device and graphics API
 * (logs/start_times.txt, start_screen.h StartRecord), else the defaults;
 * its line at the end gives each segment's time and the weights used.
 *
 * A change (window_start_change_open .. _close): "Changing the display" or
 * "Changing the graphics", the same component with its title line and a
 * bar of its own.  Before either is open (the loss bisect's screens), the
 * caller's title and phase are drawn as a change's. */
#ifndef PORT_PLATFORM_WINDOW_START_H
#define PORT_PLATFORM_WINDOW_START_H

#include <stdint.h>

#include "start_screen_draw.h"

#ifdef __cplusplus
extern "C" {
#endif

struct SDL_Window;

/* the start's screen opened on backend (the graphics API's name, the
   record's key): the record read, its weights logged */
void window_start_begin(const char *backend);
/* whether the start's screen is open (begun, not finished) */
int window_start_open(void);
/* a segment's progress on the screen in force (begun when it was not;
   total 0: not known) */
void window_start_segment(int seg, uint32_t done, uint32_t total);
void window_start_end_segment(int seg);
/* a planned segment that does not run (a lazy start's pipeline set) */
void window_start_skip(int seg);
/* the segment's cache was empty (cold 1: every pipeline compiled) or
   loaded, before its first step: its weight is that case's
   (start_screen.h start_screen_set_cold) */
void window_start_set_cold(int seg, int cold);
/* Android's first-start phase ("copy", "hash", ...) and its percentage */
void window_start_data_phase(const char *word, int pct);
/* the start's end (the game's first frame): the line, the record when the
   screen was drawn, the hidden event, the picture freed.  Once. */
void window_start_finish(void);

/* a change's screen: title, the segments planned (1 << START_SEG_*) */
void window_start_change_open(const char *title, unsigned planMask);
void window_start_change_close(void);
/* The progress screen of a display change (start_change.h): its first
   progress call gives what the renderer expects; _due whether a call draws,
   _drew after its draw, _hold at the last call how long the screen has to
   stay up yet to be read, _said the change's line in the log. */
void window_start_change_plan(double expectMs, int known, int now, int resized);
int window_start_change_due(uint32_t done, uint32_t total);
void window_start_change_drew(void);
uint64_t window_start_change_hold(void);
void window_start_change_said(void);

/* The view of one draw in window w (its safe area): the screen in force, the caller's title, phase and
   notes (in the start, the title is not drawn and the phase and notes go
   to the lines under the centre; NULL ones are left out), pct the bar when
   no screen is open (< 0: empty).  allowCancel: Android's "Press Back to
   stop" joins the lines when there are other lines. */
void window_start_view(StartView *v, struct SDL_Window *w, const char *title, const char *phase,
                       int pct, int allowCancel, const char *note0, const char *note1);
/* after a draw of the view: the screen's first draw makes the shown event;
   the draws' pace (start_screen.h StartPace) takes it, and a redraw asked
   is taken */
void window_start_drawn(void);

/* Whether a draw is due now on the screen in force (start_screen.h
   start_pace_due: after START_DRAW_AFTER_MS, then every
   START_DRAW_EVERY_MS or at once when a redraw was asked).  With no screen
   open (the loss bisect's) the same rule from the first ask.  The callers
   are the places the main thread can draw (window_host.c start_pulse and
   the pipeline set's wait). */
int window_start_due(void);
/* whether a start or change screen is open (the screen in force) */
int window_start_shown_screen(void);
/* the step the start is in now (the start's line names the one the
   longest gap between two draws fell in) */
void window_start_step(const char *step);

#ifdef __cplusplus
}
#endif

#endif /* PORT_PLATFORM_WINDOW_START_H */
