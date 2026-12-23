/*
 * port/platform/diag_patience.h
 *
 * The watchdog's judgement of the render thread's picture, and of an OpenGL
 * driver that is slow and alive (issue 243; diag_host.h
 * ico_diag_set_driver_patience, whose functions this file keeps; the
 * arithmetic is gpu_hang.h's).  Called by diag_host.c's watchdog_loop alone,
 * on its thread; every time is the caller's, so the tests use a clock of
 * their own (test/diag_patience_test.c).
 *
 * The rule:
 *   - no evidence of such a driver (every phone and PC as it starts): the GPU
 *     hang limit for one picture, whatever returns meanwhile;
 *   - with it: a total for one picture, the larger of ICO_PATIENCE_TOTAL
 *     times the hang limit and the time the driver has for one call
 *     (rhi_patience.h).  Calls that come back do not move the total.  They
 *     move the hang limit's count: a driver that lets no call back for the
 *     hang limit's time is said to stand, and the loss is noted provisionally.
 */
#ifndef ICO_PLATFORM_DIAG_PATIENCE_H
#define ICO_PLATFORM_DIAG_PATIENCE_H

#include "gpu_hang.h"

#define ICO_PATIENCE_TOTAL 4.0

/* Zero-initialise. */
typedef struct DiagPatience {
    IcoRenderHangWatch picture;
    IcoPatienceWatch w;
    IcoGpuHangWatch call;
    double give_s; /* the total for a picture now, 0: the hang limit holds */
    double hang_s;
    double silent_s; /* since the last call that came back, in this picture */
    int open;        /* the render thread is inside a picture */
    int provisional; /* a loss noted for the wait in progress */
    unsigned long long returns, seq;
    unsigned mark;
} DiagPatience;

/* one poll of the watchdog */
typedef struct DiagPicturePoll {
    double hang_s;                /* the GPU hang limit, 0 off */
    unsigned long long seq, done; /* the picture in progress (0 none), the last finished */
    unsigned mark;                /* changes when a pipeline begins or ends */
    int creating;                 /* inside a pipeline's creation, which has its own limits */
    double dt_s;                  /* since the last poll */
    int counted;                  /* the poll came in time (gpu_hang.h) */
} DiagPicturePoll;

typedef struct DiagPictureSays {
    int hung;         /* the picture reached its limit: once */
    double limit_s;   /* that limit */
    double counted_s; /* the picture's time so far */
    double back_s;    /* a call that came back after this long, 0 none: not the
                         game's time, so the caller moves its limits on by it */
    int alive;        /* a call came back inside a picture that has time left:
                         the main thread waits for one that goes on */
} DiagPictureSays;

/* note(1): the loss noted provisionally, once a wait, when no call has come
   back for the hang limit's time; note(0): taken back.  A driver that came
   back because the backend gave the device up keeps the note. */
DiagPictureSays diag_patience_picture(DiagPatience *p, const DiagPicturePoll *in,
                                      void (*note)(int on));

/* a limit without a Main tick, longer while such a picture is in progress */
double diag_patience_tick_limit(const DiagPatience *p, unsigned int limit_s);

/* the moment the limit for the first Main tick counts from: start, or now
   when something moved (moved) on a device that compiles at a first draw */
double diag_patience_start(const DiagPatience *p, double start, double now, int moved);

/* a poll of the call in progress, dt_s since the last one (counted 0: not
   counted): the seconds it has lasted when it is past the driver's time and
   the hang limit, once a call; else 0.  *inside: a call is in progress */
double diag_patience_call(DiagPatience *p, double hang_s, double dt_s, int counted, int *inside);

#endif /* ICO_PLATFORM_DIAG_PATIENCE_H */
