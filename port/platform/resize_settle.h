/* resize_settle.h: a window being resized (docs/port/DISPLAY.md, "A window
 * being resized").
 *
 * The output follows each size at once, so the picture always fills the
 * window, scaled from the size the scene is made at.  The scene's own size,
 * its checks and its pipelines follow once, when the sizes stop coming; in a
 * drag that does not stop, at a distance set by what the last change cost
 * here, so that following takes a set share of the time on any device.
 * Pure: the caller's clock. */
#ifndef PORT_PLATFORM_RESIZE_SETTLE_H
#define PORT_PLATFORM_RESIZE_SETTLE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* no new size for this long: settled (a hand that drags sends one a frame,
 * and pauses for less than this on the way) */
#define RESIZE_QUIET_MS 250u
/* a size that goes on changing is followed at most this often ... */
#define RESIZE_FOLLOW_MS 1000u
/* ... and no more often than this many times the last change's own time */
#define RESIZE_FOLLOW_TIMES 5u
/* the output is made again at most one part in this many of the time */
#define RESIZE_OUTPUT_SHARE 4u

typedef struct ResizeSettle {
    int useW, useH;   /* the scene's size is made for (0: none yet) */
    int wantW, wantH; /* the last one received */
    int outW, outH;   /* the output's */
    uint64_t eventNs, seriesNs, layoutNs, outputNs, outputCostNs;
    int open; /* a series: sizes received since the last settled one */
    unsigned received, outputs, layouts;
    unsigned held; /* pictures shown again from inside the system's own loop */
} ResizeSettle;

/* the size in use, with nothing waiting (the renderer made at it) */
void resize_settle_reset(ResizeSettle *r, int w, int h);
/* a size event */
void resize_settle_event(ResizeSettle *r, int w, int h, uint64_t nowNs);
/* the output is to be made again at wantW x wantH */
int resize_settle_output_due(const ResizeSettle *r, uint64_t nowNs);
void resize_settle_output_done(ResizeSettle *r, uint64_t startNs, uint64_t endNs);
/* the scene is to follow wantW x wantH; changeMs: how long the last display
 * change took (below 0: none measured) */
int resize_settle_layout_due(const ResizeSettle *r, uint64_t nowNs, double changeMs);
void resize_settle_layout_done(ResizeSettle *r, uint64_t nowNs);
/* the series ended (once): its line for the log */
int resize_settle_over(ResizeSettle *r, uint64_t nowNs, char *out, unsigned cap);

#ifdef __cplusplus
}
#endif

#endif
