/*
 * port/platform/cut_watch.h
 *
 * The cut watch's rule (docs/port/ANDROID_DIAGNOSTICS.md, "The cut watch"):
 * a side of the picture wrong for a few pictures at a cut.  Pure C beside
 * the flicker watch's rule (flick_watch.h), fed the same tile means (the
 * renderer's side, port/render/rd_live_flick.c, reads every presented
 * picture in play into ICO_FLICK_GY rows of square tiles and hands each
 * picture's bytes to both); tested by cut_watch_test.  Compiled where
 * flick_watch.c is: the program with ICO_RC_TOOLS on Android, rd_replay_tool
 * and the tests.
 *
 * Why the flicker watch cannot see it.  Its rule needs the rest of the
 * picture to stay within ICO_FLICK_Q levels, so every cut and fade is left
 * out (flick_watch.h): a side of the picture wrong for the cut's first
 * pictures changes with the whole picture.
 *
 * The window.  At a cut (ICO_CUTW_WHY_*: the frame's cut or fade snap
 * against the frame before, or a stage change) the watch keeps the tile
 * means of the picture before it (P-1), the cut's own picture (P0) and the
 * pictures after it up to P(ICO_CUTW_AFTER + 2): ICO_CUTW_PICS pictures,
 * each gx x gy texels of RGBA8 (2240 bytes at 2364x1080).  The window
 * closes when it is full, at the next cut, at a picture not watched or at a
 * change of size; it is judged over the pictures it holds.
 *
 * The rule, over a run of L = 1 .. ICO_CUTW_RUN pictures [a, a + L) from P0
 * to P(ICO_CUTW_AFTER), with before = P(a - 1) and after = P(a + L) (the
 * picture once it settled) and the settled pictures' own step m (after
 * against the picture after it, per tile, its largest channel):
 *   - a side that differs from both: per tile, the smaller of its largest
 *     channel's difference from before and from after, the smallest over
 *     the run's pictures (every one of them wrong), less L m +
 *     ICO_CUTW_NOISE (the motion of L pictures and the reduce's roundings);
 *   - a side held from before the cut (only a run that holds P0): per tile
 *     its difference from after less L m + ICO_CUTW_NOISE where every one
 *     of the run's pictures is within ICO_CUTW_NEAR levels of P-1, and the
 *     cut is real (the median tile of P0 moved ICO_CUTW_T or more from
 *     P-1);
 *   - a column's score is its (gy / ICO_CUTW_ROWS)-th largest tile (half
 *     the rows at least: a side spans the picture's height, a thing in it
 *     does not); a run of ICO_CUTW_COLS or more neighbouring columns
 *     scoring ICO_CUTW_T or more is the side, the widest run taken; over
 *     gx ICO_CUTW_WHOLE_NUM / ICO_CUTW_WHOLE_DEN columns or more it is the
 *     whole picture (counted apart: a fade, a flash, a cut drawn wrong
 *     whole), not an event.
 * The shortest run of the first a that passes is the event; the search goes
 * on after it, at most ICO_CUTW_EVENTS events a window.
 *
 * Where the bounds come from.  ICO_CUTW_T, 12 levels at a column's median
 * tile: twice the flicker watch's single tile threshold (ICO_FLICK_T, the
 * native draw's planted fault at 17 levels in its largest tile), against
 * the opening's per-picture steps (PCSX2's pictures of it: the median tile
 * 0.3 levels a picture and the 90th percentile 1.3 at the phone's 2.2 to
 * 2.6 pictures a tick, flick_watch.h), which the L m allowance takes off
 * besides; a black, white or stale side over the game's pictures differs by
 * tens of levels.  ICO_CUTW_RUN, "a few pictures": 4 is about two ticks at
 * the phone's rates.  ICO_CUTW_AFTER, the brief's 8 pictures after the cut.
 */
#ifndef ICO_PLATFORM_CUT_WATCH_H
#define ICO_PLATFORM_CUT_WATCH_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "flick_watch.h"

/* the pictures after the cut's own a run may start in (P0 .. P8), and the
   window: P-1, P0 .. P(AFTER + 2) (a run ending at P8 settles at P9, whose
   own step is to P10) */
#define ICO_CUTW_AFTER 8
#define ICO_CUTW_PICS (ICO_CUTW_AFTER + 4)
#define ICO_CUTW_RUN 4
#define ICO_CUTW_T 12
#define ICO_CUTW_NOISE 3
#define ICO_CUTW_NEAR 6
#define ICO_CUTW_ROWS 2
#define ICO_CUTW_COLS 2
#define ICO_CUTW_WHOLE_NUM 3
#define ICO_CUTW_WHOLE_DEN 4
#define ICO_CUTW_EVENTS 2

/* the cut's live check picture (the renderer arms it at the cut's own
   picture): at least ICO_CUTW_ARM_EVERY_MS apart, at most
   ICO_CUTW_PER_STAGE a stage visit (the flicker watch's held places
   ICO_FLICK_HELD are shared) */
#define ICO_CUTW_ARM_EVERY_MS 2000.0
#define ICO_CUTW_PER_STAGE 4

/* why a picture opens a window */
enum {
    ICO_CUTW_WHY_NONE = 0,
    ICO_CUTW_WHY_CUT,   /* the frame's cut snap (a camera cut, the camera past a cut's
                           threshold, the eye's path through the stage) */
    ICO_CUTW_WHY_FADE,  /* the frame's fade snap (either frame fully faded) */
    ICO_CUTW_WHY_STAGE, /* a stage change */
    ICO_CUTW_WHY_TEST,  /* the tests' cut (rd_live_flick.h rd_live_cut_mark) */
    ICO_CUTW_WHY_COUNT
};

/* an event's kind */
enum {
    ICO_CUTW_SIDE = 0, /* a side differing from the pictures before and after it */
    ICO_CUTW_STALE     /* a side held from the picture before the cut */
};

/* why a window closed */
enum {
    ICO_CUTW_FULL = 0, /* its ICO_CUTW_PICS pictures */
    ICO_CUTW_NEXT,     /* the next cut */
    ICO_CUTW_GAP,      /* a picture not watched, or a change of size */
};

/* the switches of the one-switch-a-window bisect (rd_live_flick.c applies
   them): 0 none, then one change put back to its earlier behaviour each */
#define ICO_CUTW_SWITCHES 5

typedef struct IcoCutPic {
    uint32_t replay, frame;
    int stage, scene;
    int sw;              /* the bisect's switch in force at its record */
    int keep;            /* a keep frame's (lists 11 and 12 drawn over the held picture) */
    const uint8_t *rgba; /* gx * gy texels, RGBA8, rows of gx */
} IcoCutPic;

typedef struct IcoCutEvent {
    int kind;               /* ICO_CUTW_SIDE, _STALE */
    int tx0, tx1, ty0, ty1; /* the tile columns [tx0, tx1), the rows [ty0, ty1) they reach */
    int first, pictures;    /* the run: from P(first), first 0 the cut's own picture */
    uint32_t replay, lastReplay, frame, lastFrame;
    int level, top; /* the run's columns' smallest and largest score (levels) */
    int motion;     /* the settled pictures' largest own step in the side's tiles */
    int keep;       /* the run's pictures that are keep frames' (pictures: all of them) */
} IcoCutEvent;

typedef struct IcoCutWindow {
    int why; /* ICO_CUTW_WHY_* */
    uint32_t replay, frame;
    int stage, scene;
    int sw;               /* the switch in force at the cut's picture */
    int mixed;            /* a picture of the window recorded under another switch */
    int pictures, before; /* pictures held; before: P-1 among them */
    int closed;           /* ICO_CUTW_FULL, _NEXT, _GAP */
    int whole;            /* runs over the whole picture */
    int events;
    IcoCutEvent ev[ICO_CUTW_EVENTS];
} IcoCutWindow;

typedef struct IcoCutWatch {
    int gx, gy, n;
    uint32_t w, h;
    int open, count;
    IcoCutWindow cur;
    uint8_t v[ICO_CUTW_PICS][ICO_FLICK_TILES_MAX][3];
    uint32_t replay[ICO_CUTW_PICS], frame[ICO_CUTW_PICS];
    int sw[ICO_CUTW_PICS];
    /* the picture before (P-1 of the next window) */
    int havePrev;
    uint8_t prev[ICO_FLICK_TILES_MAX][3];
    uint32_t prevReplay, prevFrame;
    int prevSw, prevKeep;
    int keep[ICO_CUTW_PICS];
    /* where a window with an event leaves its pictures' tile means at its
       close (NULL: nowhere; the renderer's, for the report's file) */
    struct IcoCutTiles *tilesOut;
} IcoCutWatch;

/* a closed window's pictures' tile means (ico_cutw_tiles_write's input):
   pictures held, before as the window's; valid once written */
typedef struct IcoCutTiles {
    int valid, gx, gy, pictures, before;
    uint32_t replay[ICO_CUTW_PICS], frame[ICO_CUTW_PICS];
    int sw[ICO_CUTW_PICS], keep[ICO_CUTW_PICS];
    uint8_t v[ICO_CUTW_PICS][ICO_FLICK_TILES_MAX][3];
} IcoCutTiles;

/* the counts (the renderer's, read by the window): windows by their cut's
   why and their close, events by kind, whole-picture runs, and by the
   bisect's switch in force: windows whole and unmixed, and their events */
typedef struct IcoCutCounts {
    uint64_t windows, cuts[ICO_CUTW_WHY_COUNT], closed[3];
    uint64_t events, side, stale, whole, mixed;
    uint64_t armed, overBound, kept, letGo;
    uint64_t swWindows[ICO_CUTW_SWITCHES], swEvents[ICO_CUTW_SWITCHES];
    uint64_t bytes; /* the tile means kept (the windows' pictures, summed) */
    /* events whose run is keep frames alone (counted in events too) */
    uint64_t keepEvents;
} IcoCutCounts;

/* a watch for a gx x gy grid of a w x h picture, nothing open */
void ico_cutw_reset(IcoCutWatch *c, int gx, int gy, uint32_t w, uint32_t h);
/* the next picture watched; why a ICO_CUTW_WHY_* other than NONE opens a
   window at it (closing an open one: ICO_CUTW_NEXT).  1 and *closed when a
   window closed (full, or by this cut), else 0 */
int ico_cutw_push(IcoCutWatch *c, const IcoCutPic *p, int why, IcoCutWindow *closed);
/* a picture not watched (or another size): an open window closes
   (ICO_CUTW_GAP: 1 and *closed), the picture before is forgotten */
int ico_cutw_break(IcoCutWatch *c, IcoCutWindow *closed);
/* the window's judgement over its pictures (ico_cutw_push and _break call
   it at the close; the tests too) */
void ico_cutw_judge(const IcoCutWatch *c, IcoCutWindow *w);
/* the counts of a closed window added */
void ico_cutw_count(IcoCutCounts *k, const IcoCutWindow *w);

/* An event whose run is keep frames alone (IcoCutEvent.keep ==
   pictures): only lists 11 and 12 drew over the picture held from the ticks
   before (port/render/rd_interp.c rd_present's keep branch), the game's own
   2D at a stage change's fade and load; said and counted apart, and it does
   not start the bisect (rd_live_flick.h) */
int ico_cutw_event_on_keep(const IcoCutEvent *e);
/* the window's report file (docs/port/ANDROID_DIAGNOSTICS_CUTS.md "The
   report's file"; tools/cut_watch_read.py reads it), text: a head line
   "ico cut watch tiles 1", the window's line, each event's line, and each
   picture's "pic" line with its RGB tile means in hex, row by row; 0
   written, -1 a write failed */
int ico_cutw_tiles_write(FILE *fp, uint32_t no, const IcoCutWindow *w, const IcoCutTiles *t);

/* "the frame's cut snap" ... */
const char *ico_cutw_why_words(int why);
/* "cut 3: frame 4567 (replay 8910, stage 43, a cutscene; the frame's cut
   snap), 12 pictures watched from the picture before it (to the window's
   end), under <switch>: a side differing from the pictures before and
   after it: tile columns 26-34 of 35 (pixels 1756-2364 of 2364), rows 0-15
   of 16, 2 pictures from the cut's own (frames 4567 to 4568, replays 8910
   to 8911), by 87 to 140 levels at the columns' median tile (the settled
   pictures' own step at most 2 levels a picture)" (each event, or "no side
   of the picture wrong"; a whole-picture run said); swName the switch's
   words; the length written, as snprintf */
int ico_cutw_window_text(char *out, size_t size, uint32_t no, const IcoCutWindow *w,
                         const char *swName, int gx, int gy, uint32_t pw, uint32_t ph);
/* "by the switch in force: none 4 cuts 0 events, <name> 3 cuts 2 events,
   ..." (whole unmixed windows; names[i] each switch's words); as snprintf */
int ico_cutw_tally_text(char *out, size_t size, const IcoCutCounts *d,
                        const char *const names[ICO_CUTW_SWITCHES]);
/* *d = now less then, field by field */
void ico_cutw_counts_diff(const IcoCutCounts *now, const IcoCutCounts *then, IcoCutCounts *d);
/* "5 cuts (3 by the frame's cut snap, 1 by its fade snap, 1 by a stage
   change, 0 by the tests' cut; 4 watched to the window's end, 1 to the
   next cut, 0 to a picture not watched), 1 event (1 side differing from
   the pictures before and after it, 0 held from the picture before the
   cut), 0 whole-picture runs; pictures: 2 armed, 1 kept, 1 let go, 3 not
   armed; 26 KB of tile means kept; by the switch in force: ..."; as
   snprintf */
int ico_cutw_counts_text(char *out, size_t size, const IcoCutCounts *d,
                         const char *const names[ICO_CUTW_SWITCHES]);

#endif /* ICO_PLATFORM_CUT_WATCH_H */
