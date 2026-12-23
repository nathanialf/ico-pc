/*
 * port/platform/window_patience.h
 *
 * An OpenGL driver that is slow and alive, for the watchdog (diag_host.h
 * ico_diag_set_driver_patience): the one rule the backend's fence waits
 * follow (port/rhi/rhi_patience.h); on the other graphics APIs, and on a
 * driver without such evidence, 0: the GPU hang limit as it was.
 */
#ifndef ICO_PLATFORM_WINDOW_PATIENCE_H
#define ICO_PLATFORM_WINDOW_PATIENCE_H

/* the renderer is up: the watchdog reads the rule from here on, by the
   backend running at the time; on a device that compiles at a program's first
   draw the watchdog's thread runs from here (the start-up set's calls are
   under it), and a line says so */
void window_patience_start(void);

/* the start is over: its long waits are no evidence for play */
void window_patience_start_over(void);

/* the seconds for the backend running now, from the GPU hang limit hang_s
   (0: that limit holds) */
double window_patience_give(double hang_s);

/* rd's note of the pipeline it makes, for the crash report's activity note:
   on such a device it begins with ICO_FIRST_DRAW_NOTE (gpu_hang.h), into a
   buffer of its own, and each one begun or ended is progress for the
   watchdog; elsewhere note as it is */
const char *window_patience_note(const char *note);

#endif /* ICO_PLATFORM_WINDOW_PATIENCE_H */
