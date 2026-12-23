/*
 * port/platform/diag_patience.h
 *
 * The watchdog's side of an OpenGL driver that is slow and alive (issue 243;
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
    IcoGpuHangWatch call;
    double give_s; /* the driver's time now, 0: the hang limit holds */
    double hang_s;
    int open;        /* the render thread is inside a picture */
    int provisional; /* a loss noted for the wait in progress */
    unsigned long long returns, returns_seq;
} DiagPatience;

/* a poll: the limit for the render thread's picture (the hang limit, or the
   driver's time where it is longer) */
double diag_patience_limit(DiagPatience *p, double hang_s, int picture_open);

/* the picture's count after its watch's step (hung: it reached the limit):
   the lines while it waits and when it came back; at the hang limit note(1)
   once a wait (the loss, provisionally), note(0) when the driver came back.
   The seconds of a wait that came back, 0 none (not the game's time: the
   caller moves its own limits on by it) */
double diag_patience_step(DiagPatience *p, double counted_s, double limit_s, unsigned long long seq,
                          int hung, void (*note)(int on));

/* the driver's calls that came back, for the watch's mark (it changes with
   each), and whether one did since the last poll with picture seq in
   progress at both (the main thread waits for a picture that goes on) */
unsigned diag_patience_mark(DiagPatience *p, unsigned long long seq, int *moved);

/* a limit without a Main tick, longer while such a picture is in progress */
double diag_patience_tick_limit(const DiagPatience *p, unsigned int limit_s);

/* a poll of the call in progress, dt_s since the last one (counted 0: not
   counted): the seconds it has lasted when it is past the driver's time and
   the hang limit, once a call; else 0.  *inside: a call is in progress */
double diag_patience_call(DiagPatience *p, double hang_s, double dt_s, int counted, int *inside);

#endif /* ICO_PLATFORM_DIAG_PATIENCE_H */
