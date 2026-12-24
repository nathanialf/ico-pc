/* start_change.h: when a display change shows its progress screen
 * (docs/port/DISPLAY.md, "A display change").
 *
 * A long change shows the screen from its first step to its last, on every
 * graphics API; a quick one shows none; and a screen that came up stays long
 * enough to be read.  Whether a change is long is known before it starts:
 * the renderer says what is about to run and what that took when it last ran
 * (rd.h rd_display_expected_ms).  Where that says quick, or nothing was
 * measured yet, and the change turns out long after all, the screen comes as
 * soon as the steps done say so.  A change that follows a window's new size
 * was not asked for in a menu: the picture stays, and the screen comes only
 * once it has run START_CHANGE_LATE_MS, unless its first step may hold the
 * whole device: then it is shown at once, like any other.  Pure: the caller's
 * clock. */
#ifndef PORT_PLATFORM_START_CHANGE_H
#define PORT_PLATFORM_START_CHANGE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* a change expected to take this or more is long */
#define START_CHANGE_LONG_MS 500.0
/* a change not expected to be is judged by its steps from here on ... */
#define START_CHANGE_JUDGE_MS 250.0
/* ... and is long whatever they say from here on */
#define START_CHANGE_LATE_MS 1000.0
/* a screen that came up is up at least this long: a title and a bar read */
#define START_CHANGE_READ_MS 700.0

typedef struct StartChange {
    uint64_t openNs, shownNs, lastNs;
    double expectMs;
    int known;   /* made before on this renderer: nothing of it runs again */
    int now;     /* its first step may hold the whole device: shown at once */
    int resized; /* it follows a window's new size */
    int draws;
    double heldMs; /* what the last draw was kept up past the work */
} StartChange;

/* the change's first progress call */
void start_change_open(StartChange *c, uint64_t nowNs, double expectMs, int known, int now,
                       int resized);
/* whether the call for step done of total draws the screen; the last one
 * (done == total) never does */
int start_change_due(const StartChange *c, uint32_t done, uint32_t total, uint64_t nowNs);
void start_change_drawn(StartChange *c, uint64_t nowNs);
/* at the last call: the time the screen has to stay yet, 0 with none up */
uint64_t start_change_hold_ns(const StartChange *c, uint64_t nowNs);
/* the log's line for the change that closes now: "the progress screen ..." */
void start_change_text(const StartChange *c, uint64_t nowNs, char *out, unsigned cap);

#ifdef __cplusplus
}
#endif

#endif
