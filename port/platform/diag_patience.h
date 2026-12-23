/*
 * port/platform/diag_patience.h
 *
 * The watchdog's side of an OpenGL driver's time for one picture (issue 243;
 * diag_host.h ico_diag_set_driver_patience, whose functions this file
 * keeps; the arithmetic is gpu_hang.h's): called by diag_host.c's
 * watchdog_loop alone, on its thread.
 */
#ifndef ICO_PLATFORM_DIAG_PATIENCE_H
#define ICO_PLATFORM_DIAG_PATIENCE_H

#include "gpu_hang.h"

/* Zero-initialise. */
typedef struct DiagPatience {
    IcoPatienceWatch w;
    double give_s; /* the driver's time now, 0: the hang limit holds */
    double hang_s;
    int open; /* the render thread is inside a picture */
} DiagPatience;

/* a poll: the limit for the render thread's picture (the hang limit, or the
   driver's time where the backend has one) */
double diag_patience_limit(DiagPatience *p, double hang_s, int picture_open);

/* the picture's count after its watch's step (hung: it reached the limit):
   the lines while it waits and when it came back; the seconds of a wait
   that came back, 0 none (not the game's time: the caller moves its own
   limits on by it) */
double diag_patience_step(DiagPatience *p, double counted_s, double limit_s, unsigned long long seq,
                          int hung);

/* a limit without a Main tick, longer while such a picture is in progress */
double diag_patience_tick_limit(const DiagPatience *p, unsigned int limit_s);

#endif /* ICO_PLATFORM_DIAG_PATIENCE_H */
