/* rd_held_make.h: pipelines made while the picture is held (issue 243).
 *
 * On a virtual graphics device (RhiLimits.firstDrawCompiles) a pipeline is
 * compiled at its first draw with the whole device standing still, and no
 * thread of ours can take that from the picture.  So what the start-up set
 * leaves out there and the picture can do without (a pass's lean and early
 * entries, whose stand-in draws the same picture; the pipelines of the draws
 * without the VU pre-pass, rd_pp_judge_run.h) is not made between two pictures
 * of play, as elsewhere (rd_pipeline.c rd__pipeline_twin_tick), but while a
 * stage load holds the picture (the keep frames).
 *
 * The rule, pure: nothing in a hold's first RD_HELD_LEAD_MS (the screen still
 * fades there), then one pipeline after a picture, and only while the time
 * spent making them in this hold is at most a quarter of the hold so far.  A slow
 * driver so makes few in a load and goes on in the next; the bound follows the
 * device's own times, and a hold grows by the last one made at the most. */
#ifndef PORT_RENDER_RD_HELD_MAKE_H
#define PORT_RENDER_RD_HELD_MAKE_H

#include <stdbool.h>
#include <stdint.h>

#define RD_HELD_LEAD_MS 500.0
#define RD_HELD_SHARE 4.0 /* of the hold so far: a quarter */

typedef struct RdHeldMake {
    bool held;      /* the last picture was a held one */
    double sinceMs; /* the hold's begin */
    double spentMs; /* making pipelines in it */
    double longestMs;
    uint32_t made; /* in it */
} RdHeldMake;

/* a picture was presented, a held one or not: true when a hold in which
   pipelines were made ended with it (*ended: that hold, for its line) */
bool rd_held_picture(RdHeldMake *h, bool keep, double nowMs, RdHeldMake *ended);
/* whether one may be made now */
bool rd_held_may(const RdHeldMake *h, double nowMs);
void rd_held_made(RdHeldMake *h, double ms);

#endif
