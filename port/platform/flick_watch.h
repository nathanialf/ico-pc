/*
 * port/platform/flick_watch.h
 *
 * The flicker watch's rule (docs/port/ANDROID_DIAGNOSTICS.md, "The flicker
 * watch"): over a release candidate's every presented picture, a few
 * triangles that vanish for a few pictures and come back.  Pure C: the
 * renderer's side (port/render/rd_live_flick.h) reduces each picture on the
 * GPU to tile means and feeds them here; tested by flick_watch_test.
 * Compiled into the program only with ICO_RC_TOOLS on Android (the root
 * CMakeLists.txt's rc block), into rd_replay_tool and the tests.
 *
 * The picture.  DISPLAY (the picture the present scales; Full pixel's guard
 * columns left out) box-averaged twice with the present's own reduce
 * (aa_reduce_ps): to ICO_FLICK_L1 x ICO_FLICK_L1 texels a tile, then to one
 * texel a tile, each rounded to 8 bits.  The grid is ICO_FLICK_GY rows and
 * as many columns as keep the tiles square (ico_flick_grid: 35 x 16 at
 * 2364x1080, tiles of 67.5 x 67.5 pixels), at most ICO_FLICK_GX_MAX.
 *
 * The rule, per tile and channel, over the last pictures (a ring of
 * ICO_FLICK_RING, the steps between consecutive pictures watched; a picture
 * not watched clears it):
 *   - the return: the newest step d_a and the step into an earlier picture
 *     s, d_s (s = a - k, k = 1 .. ICO_FLICK_K), have opposite signs, the
 *     smaller of the two J and |d_s + d_a| <= J / 2 (it came back to within
 *     half the jump of where it was);
 *   - a plateau: every step between them at most J / 2 (not a ramp, which a
 *     fade or a draw faded in by the in-between pictures makes);
 *   - sharp against the tile's own motion: J >= ICO_FLICK_T + 2 m, m the
 *     median size of the tile's steps before the jump (up to
 *     ICO_FLICK_MOTION) and inside it (steady motion makes steady steps);
 *   - local: the tiles that pass are 1 to n / ICO_FLICK_LOCAL of the n, and
 *     the median tile's step at s and at a is at most ICO_FLICK_Q levels
 *     (the rest of the picture stayed put: a cut, a fade, a lightning flash
 *     over the whole picture move the median; they are never events, and
 *     one that moved the median tile at s and at a and brought it back to
 *     within ICO_FLICK_Q, or a jump and return over more than the local
 *     share of the tiles, counts as a whole-picture change.  At a picture
 *     whose median tile moved no tile is looked at, so the rule's time a
 *     picture stays small through pans and fades);
 *   - in place: no tile beside the jump's (within one tile of their box)
 *     jumps sharply (the jump's own test, below) at s or at a and not at
 *     both: a spark or a particle crossing a tile a picture makes its
 *     neighbour jump as it enters it; vanished triangles come back where
 *     they were.
 * The shortest k that passes is the event; no later event begins before its
 * return.  The jump alone (before the return is known): the newest step's
 * tiles with |d_a| >= ICO_FLICK_T + 2 m, m the largest of the tile's and
 * its eight neighbours' motions before it (the edge of a moving thing
 * entering a still tile has a moving tile behind it), local as above, not
 * the return of an event found at the same picture; it is
 * kept pending until an event begins at its picture (the event names it)
 * or ICO_FLICK_K pictures pass (it expired: a lasting change, an object
 * appearing, a step of the game's own).
 *
 * Where the thresholds come from (the hand-back and the doc have the
 * numbers): ICO_FLICK_T, the native draw's fault on fx-drops-4657 at the
 * phone's setting (the rd_native_live_ab run: 37475 pixels, the largest tile
 * jump 17 levels, 9 tiles at 6 or more, 4 at 8 or more) against the
 * per-picture steps of the game's opening (PCSX2's pictures of it, 0.2 s
 * apart: the median tile's step 4 levels, the 90th percentile tile's 19, so
 * about 0.3 and 1.3 a picture at the phone's 2.2 to 2.6 pictures a tick);
 * ICO_FLICK_Q the same median with a margin of six; ICO_FLICK_K a jump of up
 * to about three ticks at the phone's rates ("a few frames").
 */
#ifndef ICO_PLATFORM_FLICK_WATCH_H
#define ICO_PLATFORM_FLICK_WATCH_H

#include <stddef.h>
#include <stdint.h>

#define ICO_FLICK_GY 16
#define ICO_FLICK_GX_MIN 8
#define ICO_FLICK_GX_MAX 40
#define ICO_FLICK_TILES_MAX (ICO_FLICK_GX_MAX * ICO_FLICK_GY)
#define ICO_FLICK_L1 8 /* the first level's texels a tile, each axis */
#define ICO_FLICK_RING 16
#define ICO_FLICK_K 8
#define ICO_FLICK_MOTION 8
#define ICO_FLICK_T 6
#define ICO_FLICK_Q 2
#define ICO_FLICK_LOCAL 8
#define ICO_FLICK_PENDING 4
/* the bytes read back a picture at most: one RGBA8 texel a tile */
#define ICO_FLICK_BYTES_MAX (ICO_FLICK_TILES_MAX * 4)

/* the keeps (port/render/rd_live_flick.h arms the live check's picture on a
   jump): at most ICO_FLICK_HELD of the live check's held pictures are a
   flicker event's, at most ICO_FLICK_PER_STAGE armed a stage visit, at
   least ICO_FLICK_ARM_EVERY_MS apart; a picture taken more than
   ICO_FLICK_CLAIM pictures after its arm is not the jump's */
#define ICO_FLICK_HELD 4
#define ICO_FLICK_PER_STAGE 2
#define ICO_FLICK_ARM_EVERY_MS 5000.0
#define ICO_FLICK_CLAIM (ICO_FLICK_K + 4)

/* where a step falls against the ticks (the in-between pictures blend two
   ticks' frames: a picture is a continuous function of its alpha inside a
   tick pair, but a 2D draw of one tick switches half way) */
enum {
    ICO_FLICK_AT_TICK = 0, /* at a tick's first picture (or a tick's own pictures) */
    ICO_FLICK_AT_PAIR,     /* inside one tick pair: no change of the game's begins there */
    ICO_FLICK_AT_HALF      /* inside one tick pair, across its half way */
};

typedef struct IcoFlickPic {
    uint32_t replay, frame;
    float alpha; /* the in-between picture's alpha, < 0 a tick's own */
    int between; /* drawn between ticks */
    int stage, scene;
    const uint8_t *rgba; /* gx * gy texels, RGBA8, rows of gx */
} IcoFlickPic;

typedef struct IcoFlickMeta {
    uint32_t replay, frame;
    float alpha;
    int between, stage, scene;
    int gmed; /* the median tile's step from the picture before (its largest channel) */
} IcoFlickMeta;

typedef struct IcoFlickEvent {
    uint32_t jumpId;                 /* the pending jump it resolves, 0 none */
    uint32_t replay, frame;          /* the jump's first picture */
    uint32_t backReplay, lastReplay; /* the return's picture, the jump's last */
    int pictures;                    /* the jump's length */
    int stage, scene;
    int tx0, ty0, tx1, ty1; /* the tiles' box, tx1 and ty1 past it */
    int tiles, jump, motion;
    int at, backAt; /* ICO_FLICK_AT_* of the jump's step and the return's */
} IcoFlickEvent;

typedef struct IcoFlickJump {
    uint32_t id, replay, frame;
    int tiles, jump;
    int tx0, ty0, tx1, ty1;
    int at;
    uint64_t seq; /* the watch's picture count at it */
} IcoFlickJump;

typedef struct IcoFlick {
    int gx, gy, n;
    uint32_t w, h;     /* the picture's size (the pixel box) */
    uint64_t seq;      /* pictures pushed */
    int count;         /* consecutive pictures in the ring */
    uint64_t lastBack; /* the last event's return (seq), 0 none */
    uint8_t v[ICO_FLICK_RING][ICO_FLICK_TILES_MAX][3];
    IcoFlickMeta meta[ICO_FLICK_RING];
    IcoFlickJump pending[ICO_FLICK_PENDING];
    int npending;
    uint32_t nextId;
    int16_t mot[ICO_FLICK_TILES_MAX][3]; /* the newest push's motions, -1 not yet */
} IcoFlick;

enum {
    ICO_FLICK_OUT_JUMP = 1,  /* out->jump: a new pending jump */
    ICO_FLICK_OUT_EVENT = 2, /* out->event */
    ICO_FLICK_OUT_WHOLE = 4, /* a jump and return over the whole picture (not an event) */
    ICO_FLICK_OUT_MOVED = 8  /* a jump and return whose neighbour jumped at its edges: a
                                small thing that moved across the tiles (not an event) */
};

typedef struct IcoFlickOut {
    IcoFlickJump jump;
    IcoFlickEvent event;
    uint32_t expired[ICO_FLICK_PENDING]; /* pending jumps with no return in time */
    int nexpired;
} IcoFlickOut;

/* the grid for a w x h picture */
void ico_flick_grid(uint32_t w, uint32_t h, int *gx, int *gy);
/* the bytes read back a picture for the grid */
size_t ico_flick_bytes(int gx, int gy);
/* a watch for the grid of a w x h picture (nothing pending) */
void ico_flick_reset(IcoFlick *f, uint32_t w, uint32_t h);
/* a picture not watched: the steps start again (pending jumps stay, and
   expire by count) */
void ico_flick_break(IcoFlick *f);
/* the next picture; returns ICO_FLICK_OUT_* bits, out filled */
int ico_flick_push(IcoFlick *f, const IcoFlickPic *p, IcoFlickOut *out);
/* "at a tick's first picture" ... */
const char *ico_flick_at_words(int at);
/* "event 2: frame 4567 (replay 8910, stage 43, a cutscene), tiles 16,6-19,10
   of 35x16 (pixels 1080,405-1350,675 of 2364x1080), 9 tiles, a jump of 17
   levels (their own motion at most 0 levels a picture), back after 3
   pictures (replay 8913); its jump at a tick's first picture, its return at
   a tick's first picture"; the length written, as snprintf */
int ico_flick_event_text(char *out, size_t size, uint32_t id, const IcoFlickEvent *e, int gx,
                         int gy, uint32_t w, uint32_t h);

/* the window's counts (port/render/rd_live_flick.h): its 10 s line */
typedef struct IcoFlickCounts {
    uint64_t pictures, gaps;       /* watched, not watched */
    uint64_t jumps, events, whole; /* jumps, events, whole-picture changes */
    uint64_t moved;                /* jumps and returns of a thing that moved */
    uint64_t expired;              /* jumps with no return */
    uint64_t armed, overBound;     /* jumps armed, jumps not armed (a bound) */
    uint64_t kept, letGo;          /* pictures kept in the jump; taken after its return or
                                      for a jump that did not return (let go) */
    double cpuMs;                  /* the render thread's time in the rule and the copy */
    int gx, gy;
} IcoFlickCounts;

/* "flicker watch in 10.0 s: 812 pictures watched (35x16 tiles, 2240 bytes
   read back a picture, 0.020 ms of the render thread a picture), 3 not
   watched; 2 jumps (1 armed, 1 past the bounds), 1 events, 1 pictures kept
   in the jump, 0 let go, 1 jumps that did not return, 0 whole-picture
   changes, 0 things that moved across the tiles" (every count in the
   plural, for the log readers) from the difference d of two counts; the
   length written, as snprintf */
int ico_flick_ten_text(char *out, size_t size, const IcoFlickCounts *d, double seconds);

#endif /* ICO_PLATFORM_FLICK_WATCH_H */
