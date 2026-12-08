/*
 * port/platform/window_gfx_restart.h
 *
 * The window's side of Android's renderer switch by a restart of the app
 * (gfx_trial.h has the route and its rules), and of the OpenGL ES probe that
 * decides whether the Graphics API row lists OpenGL ES (gles_probe.h).
 * Every call is on the window's thread (SDL's main thread, the host's own
 * stack: never a game fiber, so the restart's Java call is allowed).
 */
#ifndef ICO_PLATFORM_WINDOW_GFX_RESTART_H
#define ICO_PLATFORM_WINDOW_GFX_RESTART_H

/* --- the start ------------------------------------------------------------ */

/* Before the renderer is made (window_host.c ico_window_open): the trial
   marker read and acted on (gfx_trial_start; Android), and a [video]
   backend of OpenGL ES on a driver the probe's cache says cannot run it
   (Linux and Android): the renderer this start takes, backend when nothing
   changes it; *explicitOut is set to 1 when the marker chose it.  A line. */
const char *window_gfx_trial_start(const char *backend, int *explicitOut);

/* The renderer this start took is up (up 1) or did not start (0): the
   trial's marker moves on (ON_TRIAL, or BACK and the app started again).
   On Android a start on OpenGL ES that did not come up goes back by a
   restart too (SDL's window is not made again in the process).  Returns 1
   when the app was asked to start again (the caller ends the start: the
   process ends moments later), else 0. */
int window_gfx_start_result(int up, const char *backend);

/* --- the switch (window_switch.c's UiGraphicsHost on Android) ------------ */

/* Apply, Revert or the countdown's end between Vulkan and OpenGL ES on
   Android (gl_switch_rule.h ICO_WINDOW_RESTART): the moment saved, the
   marker written and the app started again; UI_GFX_SWITCH_PENDING while
   that runs, REFUSED when the moment cannot be saved (a popup says to
   change it from the title).  why is UI_GFX_WHY_*. */
int window_gfx_restart_begin(const char *name, int why);
/* The switch's result for the page (switchPoll) while one is under way:
   PENDING until the process ends, FAILED when the restart did not come. */
int window_gfx_restart_poll(void);
/* 1 while the page's switch is the restart's, until its answer is taken
   (window_gfx_restart_poll answering other than PENDING) */
int window_gfx_restart_active(void);
/* Keep after the restart: the marker and the switch's state deleted, the
   settings written. */
void window_gfx_trial_kept(void);

/* Once a pump (window_switch.c ico_window_switch_pump): the restart's
   steps, the trial start's load of the moment at the title, the failed
   popup, the countdown once the Graphics page is up, the probe's result. */
void window_gfx_restart_pump(void);
/* The trial start's state for the rc remote's status file (trial=):
   "none", "waiting-title", "loading", "opening" (the way to the countdown,
   gfx_trial.h), then "waiting-button" or "counting" (the page's countdown).
   window_gfx_trial_pending: 1 while the countdown is still to come. */
const char *window_gfx_trial_word(void);
int window_gfx_trial_pending(void);

/* --- the OpenGL ES probe ------------------------------------------------- */

/* After the renderer started (Linux and Android, a build that lists
   OpenGL ES, a renderer other than OpenGL ES running): the probe on a
   thread of its own (window_gles_probe.c). */
void window_gles_probe_start(void);
/* The probe's verdict now: gl_switch_rule.h ICO_GLES_PROBE_*. */
int window_gles_probe_verdict(void);
/* Once a pump: the result's line when it came (or the time limit's), the
   cache written; 1 when the verdict changed (the row's names again). */
int window_gles_probe_pump(void);
/* The cache's verdict for this device, without a context (the start's
   decision for a [video] backend of OpenGL ES): ICO_GLES_PROBE_PENDING when
   there is none; line gets the cache's words. */
int window_gles_probe_cached(char *line, unsigned n);

#endif /* ICO_PLATFORM_WINDOW_GFX_RESTART_H */
