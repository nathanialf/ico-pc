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
 * columns left out) read in one pass straight into one texel a tile
 * (port/shaders/blit.hlsl flick_tiles_ps): each tile the mean of
 * ICO_FLICK_TAPS x ICO_FLICK_TAPS bilinear taps on a fixed grid, each tap
 * the mean of the 2 x 2 texels from an even texel (ico_flick_tap places
 * them: a tap every 16.9 texels at 2364x1080), rounded to 8 bits.  So a
 * picture costs ico_flick_texels texels read (35840 at 35 x 16, of 2.55
 * million) and the tile target's bytes stored, whatever its size.  The grid
 * is ICO_FLICK_GY rows and as many columns as keep the tiles square
 * (ico_flick_grid: 35 x 16 at 2364x1080, tiles of 67.5 x 67.5 pixels), at
 * most ICO_FLICK_GX_MAX.  The smallest fault every placement shows: a patch
 * that covers one tap's four texels whole wherever it lies, ICO_FLICK_SIDE
 * pixels square at 2364x1080 (the taps' largest gap and the footprint),
 * moves its tile by its contrast over ICO_FLICK_TAPS^2, so 96 levels in one
 * channel give the 6 of ICO_FLICK_T (flick_watch_test sweeps it over every
 * offset); a larger or brighter one more, a smaller one only where it
 * covers a tap.
 *
 * The rule, per tile and channel, over the last pictures (a ring of
 * ICO_FLICK_RING, the steps between consecutive pictures watched; a picture
 * not watched clears it).  Every step is taken beside the picture's own:
 * less the median tile's step in that channel (a fade or a slow drift of
 * the whole picture moves every tile alike):
 *   - the jump, at its first picture s: |d_s| >= ICO_FLICK_T + 2 m, m the
 *     largest motion (the median size of the steps before s, up to
 *     ICO_FLICK_MOTION of them) of the tile and its eight neighbours, and m
 *     at most ICO_FLICK_STILL: the tile and its surroundings were still (a
 *     moving thing, an edge entering a tile, a swaying part of the picture
 *     never jumps); 1 to n / ICO_FLICK_LOCAL tiles, and the median tile's
 *     step at most ICO_FLICK_Q levels (the rest of the picture stayed put:
 *     a cut, a fade, a lightning flash over the whole picture move the
 *     median; one that moved the median tile at s and at a and brought it
 *     back to within ICO_FLICK_Q, or a jump and return over more than the
 *     local share of the tiles, counts as a whole-picture change; at a
 *     picture whose median tile moved no tile is looked at, so the rule's
 *     time a picture stays small through pans and fades).  Each jump is
 *     kept pending until its return or ICO_FLICK_K pictures (it expired: a
 *     lasting change, an object appearing).
 *   - the event, at a = s + k (k = 1 .. ICO_FLICK_K): a pending jump at s
 *     (an event's first picture is always a jump, so its picture was asked
 *     for there), and its tiles' newest step d_a the other way, the smaller
 *     of the two J, J >= ICO_FLICK_T + 2 m, back to within ICO_FLICK_EXACT
 *     levels of the value before s (exactly what it was, but for the two
 *     roundings) and every step between them at most ICO_FLICK_EXACT (the
 *     patch stayed as it was while missing: not a ramp, which a fade or a
 *     draw faded in by the in-between pictures makes);
 *   - in place: no tile beside the jump's (within one tile of their box)
 *     steps by ICO_FLICK_T or more at s or at a and not at both: a spark or
 *     a particle crossing a tile a picture makes its neighbour jump as it
 *     enters it; vanished triangles come back where they were.
 * The shortest k that passes is the event; no later event begins before its
 * return.  What the rule leaves out is counted (the 10 s line): jumps on a
 * moving tile (the stillness), returns not exact (the jump came back the
 * other way but not to where it was, or moved in between).
 *
 * Where the thresholds come from (the hand-back and the doc have the
 * numbers): ICO_FLICK_T, the native draw's fault on fx-drops-4657 at the
 * phone's setting (the rd_native_live_ab run: 37475 pixels, the largest tile
 * jump 17 levels, 9 tiles at 6 or more, 4 at 8 or more; through the taps 22
 * levels, 10 tiles at 6 or more) against the per-picture steps of the
 * game's opening (PCSX2's pictures of it, 0.2 s apart: the median tile's
 * step 4 levels, the 90th percentile tile's 19, so about 0.3 and 1.3 a
 * picture at the phone's 2.2 to 2.6 pictures a tick); ICO_FLICK_Q the same
 * median with a margin of six; ICO_FLICK_K a jump of up to about three
 * ticks at the phone's rates ("a few frames"); ICO_FLICK_STILL and
 * ICO_FLICK_EXACT the release candidate's 94 events in the phone's opening
 * (tiles whose own motion was 1 to 4 levels a picture, things that came
 * back near but not to where they were), against a dropped triangle, which
 * comes back to exactly what it was while its surroundings do not move.
 */
#ifndef ICO_PLATFORM_FLICK_WATCH_H
#define ICO_PLATFORM_FLICK_WATCH_H

#include <stddef.h>
#include <stdint.h>

#define ICO_FLICK_GY 16
#define ICO_FLICK_GX_MIN 8
#define ICO_FLICK_GX_MAX 40
#define ICO_FLICK_TILES_MAX (ICO_FLICK_GX_MAX * ICO_FLICK_GY)
/* the taps a tile on each axis (flick_tiles_ps reads at most
   ICO_FLICK_TAPS_MAX, its loop's bound), each four texels */
#define ICO_FLICK_TAPS 4
#define ICO_FLICK_TAPS_MAX 8
/* the texels the pass reads a picture at most (ico_flick_texels) */
#define ICO_FLICK_TEXELS_MAX (ICO_FLICK_TILES_MAX * ICO_FLICK_TAPS * ICO_FLICK_TAPS * 4)
/* the smallest square patch that covers a tap whole wherever it lies at
   2364x1080: the taps' largest gap (18 texels) and the footprint, less one */
#define ICO_FLICK_SIDE 19
#define ICO_FLICK_RING 16
#define ICO_FLICK_K 8
#define ICO_FLICK_MOTION 8
#define ICO_FLICK_T 6
#define ICO_FLICK_Q 2
#define ICO_FLICK_LOCAL 8
#define ICO_FLICK_PENDING 4
#define ICO_FLICK_STILL 1
#define ICO_FLICK_EXACT 2
/* a jump's picture is asked for when its first picture is read, two
   pictures later (the readback at its frame slot's recycle): a jump shorter
   than ICO_FLICK_REACH pictures is over before its picture is drawn */
#define ICO_FLICK_REACH 3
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
    int gmed;     /* the median tile's step from the picture before (its largest channel) */
    int gstep[3]; /* the median tile's signed step in each channel */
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
    ICO_FLICK_OUT_JUMP = 1,    /* out->jump: a new pending jump */
    ICO_FLICK_OUT_EVENT = 2,   /* out->event */
    ICO_FLICK_OUT_WHOLE = 4,   /* a jump and return over the whole picture (not an event) */
    ICO_FLICK_OUT_MOVED = 8,   /* a jump and return whose neighbour jumped at its edges: a
                                small thing that moved across the tiles (not an event) */
    ICO_FLICK_OUT_MOVING = 16, /* a tile stepped by ICO_FLICK_T or more where it or a
                                  neighbour was moving: no jump (the stillness) */
    ICO_FLICK_OUT_INEXACT = 32 /* a pending jump's tiles came back the other way but not to
                                  within ICO_FLICK_EXACT, or moved in between: no event */
};

typedef struct IcoFlickOut {
    IcoFlickJump jump;
    IcoFlickEvent event;
    uint32_t expired[ICO_FLICK_PENDING]; /* pending jumps with no return in time */
    int nexpired;
} IcoFlickOut;

/* the grid for a w x h picture */
void ico_flick_grid(uint32_t w, uint32_t h, int *gx, int *gy);
/* the bytes read back a picture for the grid (the tile target's, stored
   once a picture) */
size_t ico_flick_bytes(int gx, int gy);
/* the texels flick_tiles_ps reads a picture for the grid: ICO_FLICK_TAPS^2
   taps a tile, four texels each */
size_t ico_flick_texels(int gx, int gy);
/* the taps' spacing in texels for a w x h picture (flick_tiles_ps's
   DrawCB.param.xy) */
void ico_flick_spacing(uint32_t w, uint32_t h, int gx, int gy, float *sx, float *sy);
/* tile (tx, ty)'s tap (i, j) of a w x h picture whose first crop columns
   are left out: the top-left texel (*x, *y) of the 2 x 2 it averages, as
   flick_tiles_ps places it (the same float arithmetic) */
void ico_flick_tap(uint32_t w, uint32_t h, uint32_t crop, int gx, int gy, int tx, int ty, int i,
                   int j, uint32_t *x, uint32_t *y);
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
    uint64_t moving, inexact;      /* pictures with ICO_FLICK_OUT_MOVING, _INEXACT */
    uint64_t shortEv;              /* events shorter than ICO_FLICK_REACH pictures */
    double cpuMs;                  /* the render thread's time in the rule and the copy */
    /* the watch's pass by the device's own per-pass timing (the timed
       replays' pieces, rd.h RdPerfPass): its GPU time summed over gpuN
       timed pictures, and the piece's before it (a tile-based GPU may book
       work of one to the other: the two read together) */
    double gpuMs, beforeMs;
    uint64_t gpuN;
    /* the pass's counters (the RHI's traffic counters, rhi_traffic.h),
       summed: bytes stored, loaded and cleared, render passes and draws */
    uint64_t passStore, passLoad, passClear, passes, draws, texels;
    /* the pictures watched by their source: DISPLAY, or SCENE through the
       reduction's steps where the reduction was not drawn and the present
       samples SCENE (port/render/rd_present_scene.c) */
    uint64_t fromDisplay, fromScene;
    char before[40]; /* the piece before's label, the newest */
    int gx, gy;
} IcoFlickCounts;

/* "flicker watch in 10.0 s: 812 pictures watched (35x16 tiles, 2240 bytes
   read back a picture, 0.020 ms of the render thread a picture), 3 not
   watched; 2 jumps (1 armed, 1 past the bounds), 1 events, 1 pictures kept
   in the jump, 0 let go, 1 jumps that did not return, 0 whole-picture
   changes, 0 things that moved across the tiles; left out: 4 pictures
   with a jump on a moving tile, 1 returns not exact; 0 events shorter than
   3 pictures; its pass a picture: 1.0 render passes, 1.0 draws, 2240
   bytes stored, 0 loaded, 35840 texels read (of DISPLAY 800 pictures, of
   SCENE through the reduction's steps 12); on the GPU 0.031 ms measured
   (the device's per-pass timing over 40 timed pictures; the piece before
   it, reduction 2366x1080, 1.210 ms)" (every count in the plural, for the
   log readers; "not measured" without a timed picture) from the
   difference d of two counts; the length written, as snprintf */
int ico_flick_ten_text(char *out, size_t size, const IcoFlickCounts *d, double seconds);

/* ------------------------------------------------- the lone picture's rule
 * The jump's rule above looks only at still tiles; in play the camera and
 * the player move, so a picture drawn wrong once while everything moves
 * (the hunt for a shard or a picture that flashes, tools/phone_shots.py
 * flicker) is looked at apart, over five consecutive pictures watched, the
 * judged one s = the newest less 2.  Per tile, with each difference of
 * two pictures' colours |p - q| the sum of its three channels' sizes,
 * a = |v[s] - v[s - 1]|, b = |v[s + 1] - v[s]| and lo the smaller: the
 * tile's picture differs from both neighbours where lo >= ICO_FLICK_LONE_T
 * and 4 |v[s + 1] - v[s - 1]| <= lo (the neighbours agree, so the two
 * steps go opposite ways).  Three pictures alone are not
 * enough: a camera turning more than about a tile a picture brings every
 * tile a new part of the scene each picture, and in a few dozen of 544
 * tiles a picture's mean then falls between two neighbours that agree by
 * chance (a pan of a release candidate's picture, flick_watch_test
 * testLonePan: 5 to 48 such tiles a picture from 1.2 to 9 tiles a picture).
 * So a tile counts in one of two ways, each needing a fourth and fifth
 * picture to agree too, which chance under motion does not give:
 *   shown once     4 |v[s - 1] - v[s - 2]| <= lo and 4 |v[s + 2] - v[s + 1]|
 *                  <= lo (the neighbours steady on both sides), and the
 *                  picture quiet: at least ICO_FLICK_LONE_QUIET_PCT % of the
 *                  tiles move at most ICO_FLICK_LONE_T / 2 levels in every
 *                  channel from s - 2 to s - 1, s - 1 to s + 1 and s + 1 to
 *                  s + 2 (a thin thing crossing a tile in one picture of a
 *                  pan is lone in that tile; a picture in motion is counted
 *                  apart, its single pictures not judged);
 *   two in turn    4 |v[s + 2] - v[s]| <= lo (A B A B: s and s + 2 agree as
 *                  s - 1 and s + 1 do), in a still or a moving picture.
 * Picture s is lone where at least ICO_FLICK_LONE_TILES tiles count one way
 * (two in turn first when both do).  A whole picture shown once is lone
 * too (a picture of another frame, a candidate's of a bench).  Its shape,
 * by the lone tiles' centres in the unit square (u = x / gx, v = y / gy;
 * the tiles are square):
 *   one triangle  of a diagonal (top-left to bottom-right, v = u, or
 *                 top-right to bottom-left, v = 1 - u): the tiles more than
 *                 a tile from it on one side covered at least
 *                 ICO_FLICK_LONE_FILL_PCT %, on the other at most
 *                 ICO_FLICK_LONE_EMPTY_PCT % (a draw's two triangles, one
 *                 drawn wrong);
 *   along a diagonal  at least ICO_FLICK_LONE_ALONG_PCT % of the lone tiles
 *                 within one and a half tiles of it, spanning at least half
 *                 the width (a shard along the seam);
 *   elsewhere     neither. */
#define ICO_FLICK_LONE_T 8
#define ICO_FLICK_LONE_TILES 6
#define ICO_FLICK_LONE_FILL_PCT 60
#define ICO_FLICK_LONE_EMPTY_PCT 10
#define ICO_FLICK_LONE_ALONG_PCT 80
#define ICO_FLICK_LONE_QUIET_PCT 80
#define ICO_FLICK_LONE_ONCE 0 /* IcoFlickLone.kind: a picture shown once */
#define ICO_FLICK_LONE_TURN 1 /* two pictures shown in turn */

enum {
    ICO_FLICK_SHAPE_OTHER = 0,
    ICO_FLICK_SHAPE_DIAG_TLBR, /* along the top-left to bottom-right diagonal */
    ICO_FLICK_SHAPE_DIAG_TRBL, /* along the top-right to bottom-left diagonal */
    ICO_FLICK_SHAPE_TRI_TLBR,  /* one triangle of the top-left to bottom-right diagonal */
    ICO_FLICK_SHAPE_TRI_TRBL,  /* one triangle of the top-right to bottom-left diagonal */
    ICO_FLICK_SHAPE_COUNT
};

typedef struct IcoFlickLone {
    uint32_t replay, frame; /* the lone picture's */
    int stage, scene;
    int tiles;              /* lone tiles */
    int jump;               /* the largest of their smaller steps */
    int tx0, ty0, tx1, ty1; /* their box, tx1 and ty1 past it */
    int shape;              /* ICO_FLICK_SHAPE_* */
    int side;               /* a triangle's: 0 above its diagonal, 1 below */
    int kind;               /* ICO_FLICK_LONE_ONCE or _TURN */
    int moving;             /* 1: the picture not quiet (no single picture judged) */
    int judged;             /* 1: five consecutive pictures there to judge */
} IcoFlickLone;

/* the picture two before the newest pushed, by the rule above: 1 lone (out
   filled), 0 not or fewer than five consecutive pictures (out->judged,
   out->moving set either way) */
int ico_flick_lone(const IcoFlick *f, IcoFlickLone *out);
/* the shape of the tiles hit (gx * gy, rows of gx), *side a triangle's */
int ico_flick_shape(const uint8_t *hit, int gx, int gy, int *side);
/* "along the top-left to bottom-right diagonal" ... */
const char *ico_flick_shape_words(int shape, int side);
/* "lone picture 3: frame 4567 (replay 8910, stage 43), 40 tiles 0,0-35,16
   of 35x16, steps of 30 levels each way, along the top-left to
   bottom-right diagonal, shown once" (or ", two pictures shown in turn");
   the length written, as snprintf */
int ico_flick_lone_text(char *out, size_t size, uint32_t no, const IcoFlickLone *l, int gx, int gy);

typedef struct IcoFlickLoneCounts {
    uint64_t looked, lone;                 /* pictures looked at, lone */
    uint64_t shape[ICO_FLICK_SHAPE_COUNT]; /* lone pictures by shape */
    int largest;                           /* the most lone tiles of one */
    uint64_t turns;                        /* lone pictures two shown in turn */
    uint64_t moving;                       /* pictures looked at in motion */
} IcoFlickLoneCounts;

/* "flicker watch: lone pictures in 10.0 s: 3 of 600 pictures looked at (2
   along the top-left to bottom-right diagonal, 0 along the top-right to
   bottom-left diagonal, 0 filling one triangle of the top-left to
   bottom-right diagonal, 0 filling one triangle of the top-right to
   bottom-left diagonal, 1 elsewhere; the largest 40 tiles); 1 of them two
   pictures shown in turn, 2 shown once; 250 of the pictures looked at in
   motion (a picture shown once not judged there)" */
int ico_flick_lone_ten_text(char *out, size_t size, const IcoFlickLoneCounts *d, double seconds);

#endif /* ICO_PLATFORM_FLICK_WATCH_H */
