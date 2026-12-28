/*
 * port/platform/speed_group.h
 *
 * The rule of a faster game (Game speed, issue 274): how many game steps the
 * host runs for one pace.
 *
 * One pace of the window (window_present_pace) belongs to one period of the
 * disc's rate (20 ms at 50 Hz, 16.683 ms at 59.94) and at 1x to one step of
 * the game.  At a factor N it belongs to a group of up to N steps: the wanted
 * tick rate is N times the disc's, the period and with it every pacing rule
 * (pictures, vsync lock, present allowance, late skip, resync) stay as they
 * are.  So there is one scheduler, and more ticks, not more pictures.
 *
 * A rate requirement, no fixed sequence: a group always has its first step,
 * the one 1x would have, and takes a further one only while the period it
 * belongs to is not over.  A device too slow for N makes the steps that fit
 * and shows its pictures; it never falls behind real time for the factor,
 * and a slow period is not made up in a later one.  At 1x the group is one
 * step and the answer is always false: the schedule without this file.
 *
 * Pure: port/platform/test/speed_group_test.c.
 */
#ifndef ICO_PLATFORM_SPEED_GROUP_H
#define ICO_PLATFORM_SPEED_GROUP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct SpeedGroup {
    int factor; /* the group's, taken at its first step; 0 between groups */
    int steps;  /* the steps the group has so far */
    int last;   /* the steps of the group that ended last (1 at 1x) */
    int shown;  /* the group's pictures (speed_group_leave) */
    /* the 10 s block's, faster groups only */
    unsigned groups, wanted, made, held; /* held: groups ended by the time */
    int blockFactor;                     /* the highest factor in it */
} SpeedGroup;

/* After each step: true when another step of the group runs now, before any
   pace; false when the group is over and the window paces.  factor: the
   speed in force (below 2: one step).  A factor that goes down in the group
   ends it at the step it has.  dueNs: when the group's first step was due,
   0 not known (one step). */
bool speed_group_more(SpeedGroup *g, int factor, uint64_t nowNs, uint64_t dueNs, uint64_t periodNs);

/* Frame rate Original makes its picture inside a step (rd_end_frame's gate,
   pace_policy.h pace_original_ask).  In a faster group's further steps:
   the due time to judge the frame by (the group's end, since those steps run
   in the time 1x sleeps), and whether the frame is left out because the
   group has shown one: one picture a period, the display's share at most.
   At 1x: dueNs unchanged, false. */
uint64_t speed_group_due(const SpeedGroup *g, uint64_t dueNs, uint64_t periodNs);
bool speed_group_leave(const SpeedGroup *g, bool keep);
void speed_group_shown(SpeedGroup *g);

/* The block's words, "" with 0 when no faster group ran: "2x: 1198 of 1200
   steps made, 2.00 times the disc's speed"; the counts start again. */
size_t speed_group_block(SpeedGroup *g, char *out, size_t cap);

#endif /* ICO_PLATFORM_SPEED_GROUP_H */
