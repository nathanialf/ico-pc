/*
 * port/audio/lead_follow.h
 *
 * How long the output device's period has to be so that a late audio thread
 * leaves no hole.  The device plays what one callback hands it while it
 * waits for the next, so a callback that comes later than a period is a
 * hole, whatever the stream still holds: the same late thread carries the
 * stream's queue to the device.  A machine that keeps running the thread
 * late (a virtual machine whose processors are shared) needs a longer
 * period; it costs delay, so only what was measured is asked for.
 *
 * Up: when at least ICO_LEAD_DRY callbacks were later than the period in
 * each of two ICO_LEAD_WINDOW_NS in a row, to the shortest size that covers
 * all but one of those, else to the longest.  A few late callbacks change
 * nothing.  The longest is 100 ms: the driver refills a stream's half ring
 * of about 325 ms between callbacks, a film's sound ring holds 123 ms, and
 * every sound comes later by the period.
 * Down: to the shortest size no callback was later than for ICO_LEAD_QUIET_NS
 * (doubled, up to eight times that, whenever it went up again after that).
 * A longest size that lost as much as the device's own did is no help: back
 * to the device's own for good (until another device).
 *
 * The decision only; out_sdl.c measures, and opens the device again.  Main
 * thread.
 */
#ifndef ICO_PORT_AUDIO_LEAD_FOLLOW_H
#define ICO_PORT_AUDIO_LEAD_FOLLOW_H

#include <stdint.h>

#define ICO_LEAD_SIZES 6 /* 0: the device's own period */
#define ICO_LEAD_WINDOW_NS 10000000000u
#define ICO_LEAD_DRY 4
#define ICO_LEAD_QUIET_NS 120000000000u

/* the sizes in ms; [0] is 0, the device's own */
extern const int ico_lead_ms[ICO_LEAD_SIZES];

typedef struct IcoLead {
    int size;          /* in use */
    int off;           /* no longer asked (refused, or no help) */
    int strikes;       /* windows in a row with ICO_LEAD_DRY */
    int lowered;       /* since the start */
    uint64_t quiet_ns; /* before the next step down; 0: ICO_LEAD_QUIET_NS */
    uint64_t window;   /* its start, 0: none yet */
    int64_t lost_at;
    int64_t lost_own; /* of the window that sent it up from its own period */
    uint64_t at[ICO_LEAD_SIZES], before[ICO_LEAD_SIZES];  /* over[] at the window's start and the
                                                            start of the one before */
    uint64_t seen[ICO_LEAD_SIZES], since[ICO_LEAD_SIZES]; /* over[] and when it last rose */
} IcoLead;

/* Now `now` ns; over[i]: the callbacks so far that came more than size i
   after they were due; `lost`: the device's lost time so far.  The size to
   use from here (l->size: no change; the caller sets it once it changed). */
int ico_lead_look(IcoLead *l, uint64_t now, const uint64_t over[ICO_LEAD_SIZES], int64_t lost);
/* The windows begin again (a resume, a device opened). */
void ico_lead_rest(IcoLead *l);

#endif
