/*
 * port/input/key_hold.h
 *
 * A key pressed and let go before the game read the pad (every build).
 * The keyboard's keys are sampled once a pump (input_sdl.c
 * ico_input_sdl_update), after every event the pump took; the game reads
 * the pad once a Main tick inside the step that follows.  A key whose press
 * and release both arrive in one pump (a quick tap on a phone drawing 11 to
 * 15 pictures a second, where a pump is 70 to 90 ms; Android's injected
 * keys, whose down and up come within a few milliseconds) was never seen
 * down by any sample, so the game never saw it.  This keeps such a key down
 * until the game's next read of port 0 after its press (pad_host.c
 * ico_input_pad_reads), so it reaches exactly one read as a gamepad's press
 * held that long would; a key held past a read is the keyboard's own from
 * then on.  A key no read took in time (the game stopped reading the pad:
 * input.h ico_input_hold_over, by samples and by time) is let go, as the touch
 * screen's short presses are (input.h ico_input_tap_hold).  Pure C (no SDL), tested by
 * key_hold_test.
 */
#ifndef ICO_PORT_INPUT_KEY_HOLD_H
#define ICO_PORT_INPUT_KEY_HOLD_H

#define ICO_KEY_HOLD_KEYS 256

typedef struct IcoKeyHold {
    unsigned char down[ICO_KEY_HOLD_KEYS];       /* the key's last event was a press */
    unsigned char held[ICO_KEY_HOLD_KEYS];       /* let go before a read took it: kept down */
    unsigned long pressReads[ICO_KEY_HOLD_KEYS]; /* the reads counted at its press */
    unsigned short age[ICO_KEY_HOLD_KEYS];       /* samples it was kept so */
    unsigned long long at[ICO_KEY_HOLD_KEYS];    /* its press's time, ns */
    unsigned long kept;                          /* releases kept for a read */
    unsigned long dropped;                       /* kept ones let go with no read */
} IcoKeyHold;

void ico_key_hold_init(IcoKeyHold *h);
/* a key's event: down 1 a press, 0 a release; reads the pad reads counted
   now; at the event's time, ns.  Returns what the key's raw state is to be (1 down, kept down) */
int ico_key_hold_event(IcoKeyHold *h, int key, int down, unsigned long reads,
                       unsigned long long at);
/* the sample (before the bindings read keys[], n entries): a kept key whose
   read came is let go in keys[]; one kept too long is let go and counted
   (now: the time, ns);
   returns how many were let go by a read */
int ico_key_hold_sample(IcoKeyHold *h, unsigned char *keys, int n, unsigned long reads,
                        unsigned long long now);
/* every key kept for a read let go in keys[], what is down stays (a save state
   loaded, a progress screen over the game) */
void ico_key_hold_drop(IcoKeyHold *h, unsigned char *keys, int n);
/* everything let go (the window lost the focus) */
void ico_key_hold_clear(IcoKeyHold *h);

#endif
