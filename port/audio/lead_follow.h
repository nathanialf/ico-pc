/*
 * port/audio/lead_follow.h
 *
 * How long the output device's period has to be so that a late audio thread
 * leaves no hole.  Where the device holds one callback's sound while it
 * waits for the next, a callback later than a period is a hole, whatever
 * the stream still holds: the same late thread carries the stream's queue
 * to the device.  A machine that keeps running the thread late (a virtual
 * machine whose processors are shared) needs a longer period; it costs
 * delay and a gap at the change, so it takes proof:
 *
 * Up: at the second bad window of 10 s whose end is no more than
 * ICO_LEAD_KEEP_NS after the first one's.  A bad window had at least
 * ICO_LEAD_DRY callbacks later than the period, some of them in either half
 * of it, and the device lost at least ICO_LEAD_LOST_FRAMES in it that no
 * quicker calls made up.  Late callbacks alone prove nothing: a device that
 * asks in bursts, or holds several periods, has them and plays on.  One bad
 * stretch of up to 10 s makes one bad window at most, wherever it falls; a
 * machine short of processors makes them singly, with punctual windows
 * between, as often as not.  Then to the shortest size that covers all but
 * one of the two windows' late callbacks, else to the longest, or to
 * ICO_LEAD_FILM while a film plays (its sound ring holds 123 ms, and one
 * callback takes a period of it).
 * A longer size once asked for stays asked for, whatever the windows after
 * it find (they only make it longer), a pause and a film included, until the
 * device has it (ico_lead_took) or no callback was later than the size in
 * use for ICO_LEAD_KEEP_NS.
 * Down: to the shortest size no callback was later than for ICO_LEAD_QUIET_NS
 * (doubled, up to eight times that, whenever it went up again after that).
 * A longest size that still loses three quarters of what the two windows
 * behind the last request did is no help: of the worse one's in the second
 * bad window in a row, of the lesser one's from the third on, as a freak
 * does not come three times.  Then back to the device's own, and the rule
 * begins again: the losses are not of the same load, and a heavy stretch can
 * look like it.  The second time for good (until another device).
 * A window in which the program itself did what keeps the thread from its
 * processor for a while (IcoLead.busy) is no bad window whatever it lost:
 * such a moment passes, and the longer period would stay.
 *
 * The decision only; out_sdl.c measures, picks the moment and opens the
 * device again.  Main thread.
 */
#ifndef ICO_PORT_AUDIO_LEAD_FOLLOW_H
#define ICO_PORT_AUDIO_LEAD_FOLLOW_H

#include <stdint.h>

#define ICO_LEAD_SIZES 6 /* 0: the device's own period */
#define ICO_LEAD_FILM 3  /* the longest while a film plays: 50 ms */
#define ICO_LEAD_WINDOW_NS 10000000000u
#define ICO_LEAD_DRY 4
#define ICO_LEAD_LOST_FRAMES (48000 * 60 / 1000)
#define ICO_LEAD_QUIET_NS 120000000000u
#define ICO_LEAD_KEEP_NS ICO_LEAD_QUIET_NS

/* the sizes in ms; [0] is 0, the device's own */
extern const int ico_lead_ms[ICO_LEAD_SIZES];

/* what a window's end found */
typedef enum IcoLeadWhy {
    ICO_LEAD_FEW,     /* too few late callbacks */
    ICO_LEAD_KEPT_UP, /* late, but the device lost too little */
    ICO_LEAD_STRETCH, /* late in one half of the window only */
    ICO_LEAD_BUSY,    /* it would be bad, but for what the program did in it */
    ICO_LEAD_FIRST,   /* bad, the first of the two it takes */
    ICO_LEAD_UP,      /* proof: longer */
    ICO_LEAD_LONGEST, /* proof, and no longer size is left */
    ICO_LEAD_NO_HELP, /* and the longest does not help */
    ICO_LEAD_WHYS
} IcoLeadWhy;

typedef struct IcoLead {
    int size;          /* in use */
    int off;           /* no longer asked (refused, or no help) */
    int up;            /* the longer size asked for, 0: none */
    int dropped;       /* one that was asked for and is no longer needed, for the log */
    int no_help;       /* the longest is no use: back to the device's own */
    int useless;       /* how often it went back for that; at 2 `off` */
    int halves;        /* of this window with a late callback: bits */
    unsigned busy;     /* what the program did in this window, any bits (the caller's) */
    int lowered;       /* since the last step up */
    uint64_t quiet_ns; /* before the next step down; 0: ICO_LEAD_QUIET_NS */
    uint64_t window;   /* its start, 0: none yet */
    int64_t lost_at;
    uint64_t bad;              /* the end of the last bad window, 0: none that counts still */
    int64_t lost_bad;          /* what it lost */
    int64_t up_most, up_least; /* what the two behind the last request lost */
    int row;                   /* bad windows in a row, that one the last */
    uint64_t at[ICO_LEAD_SIZES], late[ICO_LEAD_SIZES];    /* over[] at the window's start, and the
                                                             last bad window's callbacks */
    uint64_t seen[ICO_LEAD_SIZES], since[ICO_LEAD_SIZES]; /* over[] and when it last rose */
    /* the last whole window, for the log: how many there were, its late
       callbacks, frames lost, halves and finding */
    unsigned windows;
    uint64_t said_late;
    int64_t said_lost;
    int said_halves;
    unsigned said_busy;
    IcoLeadWhy said;
    unsigned found[ICO_LEAD_WHYS]; /* the windows at this size by finding */
} IcoLead;

/* Now `now` ns; over[i]: the callbacks so far that came more than size i
   after they were due; `lost`: the device's lost time so far, frames;
   `most`: the longest size allowed now.  The size to use from here, asked
   again at every look until ico_lead_took. */
int ico_lead_look(IcoLead *l, uint64_t now, const uint64_t over[ICO_LEAD_SIZES], int64_t lost,
                  int most);
/* The device is open with this size; the windows begin again. */
void ico_lead_took(IcoLead *l, int size);
/* The windows begin again (a resume); what the whole ones proved stands. */
void ico_lead_rest(IcoLead *l);

#endif
