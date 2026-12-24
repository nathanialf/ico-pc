/*
 * port/input/press_count.h
 *
 * What became of the presses that arrived (docs/port/PLATFORM_DIAGNOSTICS.md,
 * "Presses the game never saw"), one line a 10 s block with a press in it:
 *
 *   input: 14 presses arrived (keyboard 4, controllers 10); of 13 on player
 *     1's buttons the game took 12, 2 of them let go before its next read;
 *     lost between two reads: 1 on a controller, 0 keys; read past (a menu or a
 *     shortcut had them): 0; longest from the press to the program 34 ms; the
 *     controllers' hold: 0 left out behind others, 0 dropped
 *
 * Each press on a button of player 1's pad is followed to one of three ends:
 * taken, a read of the pad after it had one of its buttons down; lost, let go
 * before any read and in none of the reads after; read past, held over a read
 * that did not have it.  Several presses of one controller button between two
 * reads reach the game one after the other (pad_hold.h), so each is held against
 * the reads after the one before it ended.  So with nothing lost the game took them all, less the
 * ones read past.  A press still held or just let go is counted in the block it
 * ends in.  The game's thread.
 */
#ifndef ICO_PORT_INPUT_PRESS_COUNT_H
#define ICO_PORT_INPUT_PRESS_COUNT_H

#include <stddef.h>
#include <stdint.h>

#include "input.h"

#define ICO_PRESS_OPEN 32 /* presses followed at once; one past them is not */
/* the reads after a release that may still have the press (one kept for the
   next read comes in the first; the second for a read already under way) */
#define ICO_PRESS_LATE_READS 2u

typedef struct IcoPressEvent {
    int pad; /* 0 the keyboard, 1 a controller */
    unsigned dev, code;
    int down;
    unsigned buttons; /* player 1's buttons it is bound to (ICO_PAD_* bits), 0 none */
    double waitMs;    /* from the event's own time to now, under 0 not known */
} IcoPressEvent;

typedef struct IcoPressCount {
    struct {
        uint32_t id; /* the device and its button or key, 0 free */
        unsigned buttons;
        int pad, up;                  /* up: let go */
        int waits;                    /* an earlier press of the button is open */
        unsigned order;               /* the presses in the order they came */
        unsigned long reads, upReads; /* the reads as it came, as it was let go */
    } open[ICO_PRESS_OPEN];

    unsigned order;

    /* the block's; [0] the keyboard, [1] the controllers */
    unsigned arrived[2], lost[2];
    unsigned leftOut, dropped;  /* the controllers' hold's */
    unsigned taken, kept, past; /* kept: of the taken, let go before the read */
    double waitMaxMs;
} IcoPressCount;

/* Player 1's buttons a key (pad 0, ICO_KEY_*) or a controller's button (pad 1,
   ICO_GP_*) is bound to, ICO_PAD_* bits */
unsigned ico_press_count_buttons(const IcoBindings *b, int pad, int code);
/* A press or a release; reads and seen: ico_input_pad_reads(0),
   ico_input_pad_seen() now */
void ico_press_count_event(IcoPressCount *c, const IcoPressEvent *e, unsigned long reads,
                           const unsigned long seen[16]);
/* Once a pump, before the devices are sampled: the presses whose end is known */
void ico_press_count_sample(IcoPressCount *c, unsigned long reads, const unsigned long seen[16]);
/* What the controllers' hold kept from the game since the last call
   (pad_hold.h leftOut, dropped), every player's and the triggers' and sticks'
   too */
void ico_press_count_hold(IcoPressCount *c, unsigned leftOut, unsigned dropped);
/* The block's line without "input: " (0: nothing to say), and the next block
   begun */
int ico_press_count_block(IcoPressCount *c, unsigned long reads, const unsigned long seen[16],
                          char *buf, size_t size);

#endif
