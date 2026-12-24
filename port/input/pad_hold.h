/*
 * port/input/pad_hold.h
 *
 * A controller's press that came and went between two reads of the pad
 * (every build): what key_hold.h does for the keyboard.  The controllers'
 * state is sampled once a pump (input_sdl.c sample_pads) and the game reads
 * the pad once a Main tick inside the step that follows, so with slow
 * pictures (a pump every 30 to 250 ms) a button pressed and let go within
 * one was in no sample.  One IcoPadHold per controller slot takes SDL's
 * events as they arrive and gives each sample the state the game is to see:
 *
 *   - a state is given until one read of the slot's port has seen it, then
 *     the next one that arrived: press, release, press between two reads is
 *     a press, a release and a press over the next three;
 *   - with nothing waiting it is the polled state, as without this;
 *   - per source, so one button never delays another: every button, each
 *     trigger (at half, and its two stages, trigger_stages.h, as one state)
 *     and each stick direction as a button.  A trigger's way up through its
 *     stages is one state, and so is its way down.
 *
 * The sticks' and triggers' own values stay the latest.  At most
 * ICO_PAD_HOLD_QUEUE states of a source wait (a release and a double tap); a faster
 * press gives way, so that mashing never goes on after the buttons are let
 * go.  With no read in ICO_INPUT_TAP_MAX_CALLS samples the waiting ones are
 * dropped.  No SDL here (pad_hold_test).
 */
#ifndef ICO_PORT_INPUT_PAD_HOLD_H
#define ICO_PORT_INPUT_PAD_HOLD_H

#include "input.h"
#include "trigger_stages.h"

#define ICO_PAD_HOLD_QUEUE 5

typedef struct IcoPadHoldSource {
    unsigned char shown;                    /* the state the samples give */
    unsigned char before;                   /* the one before it */
    unsigned char unread;                   /* no read has seen shown yet */
    unsigned char counted;                  /* shown is in kept */
    unsigned char n;                        /* states waiting, */
    unsigned char next[ICO_PAD_HOLD_QUEUE]; /* oldest first; the last is the device's */
    unsigned char age;                      /* samples they waited with no read */
    unsigned long reads;                    /* the reads as shown was first given */
} IcoPadHoldSource;

typedef struct IcoPadHold {
    IcoPadHoldSource src[ICO_GP_AXIS_END]; /* by ICO_GP_* */
    IcoTriggerStages stages;               /* the triggers' hysteresis */
    unsigned long kept;                    /* presses let go before a read, given to one */
    unsigned long folded;                  /* presses past the queue: not given */
    unsigned long dropped;                 /* sources whose waiting states no read took */
} IcoPadHold;

/* a controller opened or closed in the slot */
void ico_pad_hold_reset(IcoPadHold *h);
/* nothing waits any more (the window lost the focus); what is down stays */
void ico_pad_hold_clear(IcoPadHold *h);

/* The events: a button (ICO_GP_*, not a trigger); trigger k (0 left, 1
   right) at v 0..1, axis: it is an axis on the pad (pad_caps.h); stick axis a
   (0..3 lx ly rx ry) at v -1..1 */
void ico_pad_hold_button(IcoPadHold *h, int src, int down);
void ico_pad_hold_trigger(IcoPadHold *h, int k, float v, int axis);
void ico_pad_hold_stick(IcoPadHold *h, int a, float v);

/* The sample: raw holds the polled gp[] and axis[]; its buttons, the
   triggers past or under half, stage[] and dir are made what the game is to
   see.  axis: as ico_trigger_stages_sample's.  reads: the slot's port's reads
   so far (ico_input_pad_reads). */
void ico_pad_hold_sample(IcoPadHold *h, IcoInputRaw *raw, const int axis[2], unsigned long reads);

#endif
