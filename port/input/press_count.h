/*
 * port/input/press_count.h
 *
 * The presses that arrived against what the game's reads of the pad took
 * (docs/port/PLATFORM_DIAGNOSTICS.md, "Presses the game never saw"), one
 * line a 10 s block with a press in it:
 *
 *   input: 14 presses arrived (keyboard 4, controllers 10), 13 buttons went
 *     down in the game's 212 reads of the pad; let go before a read: 1 on a
 *     controller (the game did not see it), 0 keys (kept for the next read);
 *     longest from the press to the program 34 ms
 *
 * A controller's buttons are sampled once a pump, so one pressed and let go
 * with no read of the pad between never reaches the game; a key is kept down
 * for the next read (key_hold.h).  Pure C; the game's thread.
 */
#ifndef ICO_PORT_INPUT_PRESS_COUNT_H
#define ICO_PORT_INPUT_PRESS_COUNT_H

#include <stddef.h>
#include <stdint.h>

#define ICO_PRESS_OPEN 32 /* presses held at once; one past them is not judged */

typedef struct IcoPressCount {
    struct {
        uint32_t id; /* the device and its button or key, 0 free */
        unsigned long reads;
    } open[ICO_PRESS_OPEN];

    /* the block's; [0] the keyboard, [1] the controllers */
    unsigned arrived[2], missed[2];
    double waitMaxMs;
    unsigned long readsAt, takenAt; /* the counters as the block began */
} IcoPressCount;

/* A press (down 1) or a release of `code` on device `dev` (the keyboard: pad
   0); reads the game's reads of the pad so far; waitMs from the event's own
   time to now, under 0 not known */
void ico_press_count_event(IcoPressCount *c, int pad, unsigned dev, unsigned code, int down,
                           unsigned long reads, double waitMs);
/* The block's line without "input: " (0: no press came), and the next block
   begun; taken the buttons that went down in the game's reads so far */
int ico_press_count_block(IcoPressCount *c, unsigned long reads, unsigned long taken, char *buf,
                          size_t size);

#endif
