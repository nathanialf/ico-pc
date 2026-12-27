/*
 * port/platform/further_held.h
 *
 * Which rule kept play under the rate its measured times allow, and for how
 * long: the timer path's steps of a 10 s block that ended with no picture
 * though time was left in them, by the rule that held the picture between
 * frames, and the time the present allowance held (pace_policy.h
 * PaceBudget).  Pure: no SDL, no renderer (test/further_held_test.c).
 */
#ifndef ICO_PLATFORM_FURTHER_HELD_H
#define ICO_PLATFORM_FURTHER_HELD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "pace_policy.h"

typedef enum FurtherRule {
    FURTHER_ALLOWANCE, /* the present allowance after late steps, or the GPU's budget */
    FURTHER_STEP,      /* the step rule: the picture would make a game step miss its period */
    FURTHER_NOT_IDLE,  /* the picture before still being made at the step's end */
    FURTHER_GUARD,     /* slow presents, the window off the screen, a hand-over longer than the
                          time left */
    FURTHER_RULES
} FurtherRule;

/* Zero-initialise; zeroed again by the caller after each block's line */
typedef struct FurtherHeld {
    unsigned steps;             /* the block's steps */
    uint64_t ns;                /* their periods */
    uint64_t droppedNs;         /* of it, ended with the allowance dropped */
    unsigned drops[PACE_DROPS]; /* the allowance's drops, by what decided them */

    struct {
        unsigned steps;  /* ended with no picture by this rule */
        uint64_t leftNs; /* the time left in them as it held */
    } by[FURTHER_RULES];
} FurtherHeld;

/* A step that ended with no picture: the rule, and the time left to its due
   time as the rule held */
void further_held_note(FurtherHeld *f, FurtherRule rule, uint64_t leftNs);
/* Every step's end: its period, and whether the allowance was dropped */
void further_held_step(FurtherHeld *f, uint64_t periodNs, bool dropped);
/* The allowance dropped in this step, and what decided it */
void further_held_drop(FurtherHeld *f, PaceDrop why);

/* The 10 s line (after "window: "), for a block shown under 0.9 of
   expectFps (what the pictures' times and the rate in force allow, 0: not
   known) or with the allowance dropped in it:
     "held under the times: 30.0 a second shown where the times allow 48.5
      (18.5 under) over 10.0 s; the present allowance was dropped for 10.0 s
      of it (100 %); steps with no picture: 300 by the present allowance (4.10 s
      left in them), 2 by the step rule (0.01 s), 0 with the picture before
      not done by the step's end (0.00 s), 0 by the slow present's guard
      (0.00 s); most by the present allowance[; 3 drops: 2 by a quarter of
      the steps late, 1 by game time lost][; the last drop, 4.0 s before,
      by ...]"
   lastDrop: the allowance's last drop in words, before the line (NULL: none
   yet), sinceNs ago; said when the allowance was dropped in the block.
   The length written; 0 and "" for any other block or a short buffer */
size_t further_held_text(const FurtherHeld *f, double shownFps, double expectFps,
                         const char *lastDrop, uint64_t sinceNs, char *out, size_t cap);

#endif /* ICO_PLATFORM_FURTHER_HELD_H */
