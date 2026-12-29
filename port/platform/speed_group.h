/*
 * port/platform/speed_group.h
 *
 * The rule of a faster game (Game speed, issue 274): how many game steps the
 * host runs for one pace.
 *
 * One pace of the window (window_present_pace) at 1x belongs to one step of the
 * game and one period of the disc's rate (20 ms at 50 Hz, 16.683 ms at 59.94).
 * At a factor N a pace belongs to a group of steps and to as many whole periods
 * as the group takes, one where N steps and a picture fit in it.  The window
 * passes over the periods in between without a picture and paces the last as at
 * 1x, so there is one scheduler.
 *
 * The rule, a rate requirement: the steps come first, N a period; the pictures
 * are those there is time for beside them.  A picture costs the game's thread
 * its hand-over, and with ICO_RD_DECOUPLE=0 the render thread's reads of it too
 * (the next game frame waits for them, 10 ms and more on a phone).  Steps that
 * do not all fit one period share the next ones' time: a device too slow for N
 * steps and a picture in every period plays at the asked speed with fewer
 * groups, and one too slow for N steps alone at the speed its steps allow.  How
 * many pictures the render thread and the GPU make beside them is not this
 * rule's: with fewer than there are groups, the groups cost none.  A group ends:
 *   - when it has N steps for each of its periods and the picture still ends in
 *     the last of them;
 *   - where that cannot be reached in time (judged by the steps so far): when
 *     it has more steps than periods, the steps had three quarters of its time
 *     and no other step fits;
 *   - after SPEED_GROUP_PERIODS(N) periods at the latest: 15, 12 and 10 pictures
 *     a second at 2x, 3x and 4x on a 59.94 Hz disc, 12.5, 10 and 8.3 at 50 Hz;
 *   - at its first step where two steps fill two periods, or where steps like the
 *     last two would not come to more steps than periods by that latest end:
 *     there is no speed to gain, the schedule is 1x's, and the 10 s line counts
 *     these groups apart.
 * A group that ends short of its steps up to five twelfths of a period past a
 * whole number of periods stands for that number, and the next begins late.
 * All of it from times measured as the game runs: a step's own (that of the step
 * two before it, the game's tick runs every second step), the waits for the
 * pictures' reads, a present's.  Steps not made are not made up later.  At 1x the
 * group is one step in one period and the answer is always false: the schedule
 * without this file.
 *
 * Pure: port/platform/test/speed_group_test.c.
 */
#ifndef ICO_PLATFORM_SPEED_GROUP_H
#define ICO_PLATFORM_SPEED_GROUP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The longest a group steps before its picture, in periods */
#define SPEED_GROUP_PERIODS(factor) ((unsigned)(factor) + 2u)
/* The periods one group stands for at most (a long picture or a stall in it);
   what is over stays with the pace's own rules for a late step */
#define SPEED_GROUP_SPAN_MAX 12u

typedef struct SpeedGroup {
    int factor;        /* the group's, taken at its first step; 0 between groups */
    int steps;         /* the steps the group has so far */
    int last;          /* the steps of the group that ended last (1 at 1x) */
    int shown;         /* the group's pictures (speed_group_leave) */
    unsigned periods;  /* the periods of the group that ended last (1 at 1x) */
    unsigned heard;    /* the group's steps with a vsync for real time (quiet false) */
    int owed;          /* the periods before that had none; below 0: vsyncs ahead */
    bool quiet;        /* the step under way is one more in its period */
    uint64_t beginNs;  /* the group's first step began */
    uint64_t startNs;  /* the step under way began (speed_group_start), 0 not known */
    uint64_t waitedNs; /* the waits for pictures' reads in all, as it began */
    uint64_t costs[2]; /* what the last two steps took themselves, the last one second */
    uint64_t ownNs;    /* the same summed over the group */
    uint64_t waitNs;   /* its waits for pictures' reads (the last group's between two) */
    /* the 10 s block's, faster groups only */
    unsigned made, wanted, spans, groups, cut, longest; /* spans: periods; cut: short of steps */
    unsigned alone;                                     /* of one step, no speed to gain */
    int blockFactor;                                    /* the highest factor in it */
} SpeedGroup;

/* A step begins at nowNs: at the end of each pace (a group's further steps
   begin where speed_group_more says true).  waitedNs: the game thread's waits
   for pictures' reads since the start (rd_thread_read_wait_ns). */
void speed_group_start(SpeedGroup *g, uint64_t nowNs, uint64_t waitedNs);

/* After each step: true when another step of the group runs now, before any
   pace; false when the group is over (g->periods) and the window paces.
   factor: the speed in force (below 2: one step); one that goes down in the
   group is the group's from there, and below 2 ends it at the step it has.
   dueNs: when the group's first step was due, 0 not known (one step).
   pictureNs: a present's own time on this thread, its waits left out. */
bool speed_group_more(SpeedGroup *g, int factor, uint64_t nowNs, uint64_t dueNs, uint64_t periodNs,
                      uint64_t pictureNs, uint64_t waitedNs);

/* The host stood still for ns since the step under way began (a swapchain made
   again in the pump): no step's time and none of the group's.  The caller moves
   the due time by the same. */
void speed_group_pause(SpeedGroup *g, uint64_t ns);

/* What a step took lately, the longer of the last two (the game's tick is in
   every second one). */
uint64_t speed_group_step_ns(const SpeedGroup *g);

/* Frame rate Original makes its picture inside a step (rd_end_frame's gate,
   pace_policy.h pace_original_ask).  In a faster group's further steps:
   the due time to judge the frame by (the latest end of the group, since those
   steps run in the time 1x sleeps).  And whether the frame is left out: the
   group has shown one, or (busy, a faster game only) the renderer still has the
   picture before, and the next frame is close, so no step waits for it.  At 1x:
   dueNs unchanged, false. */
uint64_t speed_group_due(const SpeedGroup *g, uint64_t dueNs, uint64_t periodNs);
bool speed_group_leave(const SpeedGroup *g, bool keep, bool busy);
void speed_group_shown(SpeedGroup *g);

/* The block's words, "" with 0 when no faster group ran: "2x: 1198 of 1200
   steps made, 2.00 times the disc's speed; ..."; the counts start again. */
size_t speed_group_block(SpeedGroup *g, char *out, size_t cap);

#endif /* ICO_PLATFORM_SPEED_GROUP_H */
