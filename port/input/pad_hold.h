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
 * The sticks' and triggers' own values stay the latest.
 *
 * A kept press must not act long after the player made it, so it has three
 * bounds (ICO_INPUT_HOLD_NS, 0.5 s: the 30 vsyncs of ICO_INPUT_TAP_MAX_CALLS
 * at full speed, in time because a pump may take 250 ms or block for seconds):
 *   - no read: a press older than that is dropped once two samples after its
 *     own had no read (one tap still reaches reads that are 0.5 s apart), or
 *     after 30 samples whatever their time;
 *   - a press that came behind others is left out once it is that old, so
 *     mashing faster than the reads runs on for 0.5 s and a read at most;
 *   - ICO_PAD_HOLD_QUEUE states of a source wait at most (a release and a
 *     double tap); a faster press is left out.
 * What is down on the device is never dropped.  Nothing made while a progress
 * screen covered the game reaches it (ico_pad_hold_cover).  No SDL here
 * (pad_hold_test).
 */
#ifndef ICO_PORT_INPUT_PAD_HOLD_H
#define ICO_PORT_INPUT_PAD_HOLD_H

#include "input.h"
#include "trigger_stages.h"

#define ICO_PAD_HOLD_QUEUE 5

typedef struct IcoPadHoldNext {
    unsigned char state;
    unsigned char behind;  /* others waited as it came */
    unsigned long long at; /* its time, ns */
} IcoPadHoldNext;

typedef struct IcoPadHoldSource {
    unsigned char shown;                     /* the state the samples give */
    unsigned char before;                    /* the one before it */
    unsigned char unread;                    /* no read has seen shown yet */
    unsigned char counted;                   /* shown is in kept */
    unsigned char covered;                   /* down since a screen: not given until let go */
    unsigned char n;                         /* states waiting, */
    IcoPadHoldNext next[ICO_PAD_HOLD_QUEUE]; /* oldest first; the last is the device's */
    unsigned age;                            /* samples since shown's own, no read among them */
    unsigned long reads;                     /* the reads as shown was first given */
    unsigned long long at;                   /* shown's time */
} IcoPadHoldSource;

typedef struct IcoPadHold {
    IcoPadHoldSource src[ICO_GP_AXIS_END]; /* by ICO_GP_* */
    IcoTriggerStages stages;               /* the triggers' hysteresis */
    int cover;                             /* the next sample is the first after a screen */
    unsigned long long now;                /* the last sample's time */
    unsigned long kept;                    /* presses let go before a read, given to one */
    unsigned long leftOut;                 /* presses behind others: past the queue or too old */
    unsigned long dropped;                 /* presses no read came for, or cleared as they waited */
} IcoPadHold;

/* a controller opened or closed in the slot */
void ico_pad_hold_reset(IcoPadHold *h);
/* nothing waits any more (the window lost the focus, a save state was loaded);
   what is down stays */
void ico_pad_hold_clear(IcoPadHold *h);
/* the same as a progress screen that covered the game ends, before the next
   sample: and what was pressed under it and is still down stays up until it is
   let go */
void ico_pad_hold_cover(IcoPadHold *h);
/* a press from before the screen's end whose event came after it */
void ico_pad_hold_cover_press(IcoPadHold *h, int src);

/* The events: a button (ICO_GP_*, not a trigger); trigger k (0 left, 1
   right) at v 0..1, axis: it is an axis on the pad (pad_caps.h); stick axis a
   (0..3 lx ly rx ry) at v -1..1; at: the event's time, ns */
void ico_pad_hold_button(IcoPadHold *h, int src, int down, unsigned long long at);
void ico_pad_hold_trigger(IcoPadHold *h, int k, float v, int axis, unsigned long long at);
void ico_pad_hold_stick(IcoPadHold *h, int a, float v, unsigned long long at);

/* The sample: raw holds the polled gp[] and axis[]; its buttons, the
   triggers past or under half, stage[] and dir are made what the game is to
   see.  axis: as ico_trigger_stages_sample's.  reads: the slot's port's reads
   so far (ico_input_pad_reads); now: the time, ns. */
void ico_pad_hold_sample(IcoPadHold *h, IcoInputRaw *raw, const int axis[2], unsigned long reads,
                         unsigned long long now);

#endif
