/*
 * port/platform/window_patience.h
 *
 * The time a graphics driver is given for one call, handed to the watchdog
 * (diag_host.h ico_diag_set_driver_patience): on OpenGL and OpenGL ES the
 * one rule its fence waits follow (port/rhi/rhi_patience.h), since a driver
 * there may compile a program inside any draw or behind it (issue 243); on
 * the other graphics APIs 0, the GPU hang limit as it was.
 */
#ifndef ICO_PLATFORM_WINDOW_PATIENCE_H
#define ICO_PLATFORM_WINDOW_PATIENCE_H

/* the renderer is up: the watchdog reads the rule from here on, by the
   backend running at the time */
void window_patience_start(void);

/* the seconds for the backend running now, from the GPU hang limit hang_s
   (0: that limit holds) */
double window_patience_give(double hang_s);

/* the log's line for an OpenGL start ("" on another API), into a buffer of
   its own */
const char *window_patience_words(double hang_s);

#endif /* ICO_PLATFORM_WINDOW_PATIENCE_H */
