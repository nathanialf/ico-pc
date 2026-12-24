/* resize_settle.h: a window being resized (docs/port/DISPLAY.md, "A window
 * being resized").
 *
 * The output follows each size at once, so the picture always fills the
 * window, scaled from the size the scene is made at.  The scene's own size,
 * its checks and its pipelines follow once, when the sizes stop coming: never
 * in the middle of a drag, whose pictures they would hold up.
 * Pure: the caller's clock. */
#ifndef PORT_PLATFORM_RESIZE_SETTLE_H
#define PORT_PLATFORM_RESIZE_SETTLE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* no new size for this long: settled (a hand that drags sends one a frame,
 * and pauses for less than this on the way) */
#define RESIZE_QUIET_MS 500u
/* the output is made again at most one part in this many of the time */
#define RESIZE_OUTPUT_SHARE 4u

typedef struct ResizeSettle {
    int useW, useH;   /* the scene's size is made for (0: none yet) */
    int wantW, wantH; /* the last one received */
    int outW, outH;   /* the output's */
    uint64_t eventNs, seriesNs, outputNs, outputCostNs;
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
/* the scene is to follow wantW x wantH */
int resize_settle_layout_due(const ResizeSettle *r, uint64_t nowNs);
void resize_settle_layout_done(ResizeSettle *r);
/* the series ended (once): its line for the log */
int resize_settle_over(ResizeSettle *r, uint64_t nowNs, char *out, unsigned cap);

#ifdef __cplusplus
}
#endif

#endif
