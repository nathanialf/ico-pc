/*
 * port/platform/test/flick_watch_test.c
 *
 * The flicker watch's rule (port/platform/flick_watch.h) over made-up
 * sequences of tile means at the PowerVR phone's 2364x1080 (35 x 16 tiles):
 * a jump and return in a few tiles fires, with its box, size, length and the
 * pending jump it resolves, also while the whole picture drifts; steady
 * motion of a part of the picture, an edge moving across it, a cut, a flash
 * cut, a fade, a lightning flash over the whole picture or its sky, and a
 * spark crossing the tiles do not; a bolt or a muzzle flash of the game's
 * own fires and is classified by where it falls against the ticks; each
 * threshold's edge (the jump's size, the stillness of the tile and of its
 * neighbours, the exact return, the plateau, the locality, the median
 * tile, the jump's length); the ring's wrap over 1000 pictures; a picture
 * not watched; the taps (flick_tiles_ps's places, ico_flick_tap): inside
 * their tiles and the picture for every grid, the texels and bytes a
 * picture, the smallest patch every placement shows (ICO_FLICK_SIDE pixels
 * at 96 levels: the threshold at every offset, and one pixel less not), and
 * a fault drawn into pictures and read through the taps fires; the lines'
 * words.
 *
 * Built twice: flick_watch_test, which must pass every check, and
 * flick_watch_mutant_test with ICO_FLICK_MUTANT_NO_RETURN (the rule with
 * its return left out), which passes only when the checks that need the
 * return fail: a detector that ignores the return is caught.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "flick_watch.h"

#define W 2364u
#define H 1080u

static int s_fail;       /* checks that do not depend on the return */
static int s_failReturn; /* the checks the return decides */

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            s_fail++;                                                                              \
            fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__);                                   \
            fprintf(stderr, __VA_ARGS__);                                                          \
            fputc('\n', stderr);                                                                   \
        }                                                                                          \
    } while (0)

#define CHECK_RETURN(c, ...)                                                                       \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            s_failReturn++;                                                                        \
            fprintf(stderr, "FAIL (the return) %s:%d: ", __FILE__, __LINE__);                      \
            fprintf(stderr, __VA_ARGS__);                                                          \
            fputc('\n', stderr);                                                                   \
        }                                                                                          \
    } while (0)

static int s_gx, s_gy, s_n;

static int base(int j, int c)
{
    return 40 + ((j * 37 + c * 71) % 150);
}

static int inBox(int j, int x0, int y0, int x1, int y1)
{
    const int x = j % s_gx, y = j / s_gx;
    return x >= x0 && x < x1 && y >= y0 && y < y1;
}

typedef int (*Gen)(int i, int j, int c, const void *u);

typedef struct Fault {
    int x0, y0, x1, y1;
    int first, count, delta, drift;
} Fault;

static int genFault(int i, int j, int c, const void *u)
{
    const Fault *f = u;
    int v = base(j, c) + f->drift * i;
    if (c == 0 && i >= f->first && i < f->first + f->count &&
        inBox(j, f->x0, f->y0, f->x1, f->y1)) {
        v += f->delta;
    }
    return v;
}

/* the in-between pictures: three a tick, at alpha 1/3, 2/3 and 1 */
static void ticks(int i, uint32_t *frame, float *alpha, int *between)
{
    *frame = 100u + (uint32_t)(i / 3);
    *alpha = (float)((i % 3) + 1) / 3.0f;
    *between = 1;
}

typedef struct Run {
    int events, jumps, whole, moved, expired, moving, inexact;
    IcoFlickEvent ev[32];
    int evAt[32];
    IcoFlickJump jp[32];
    int jpAt[32];
    IcoFlick f;
} Run;

static Run s_run;

/* n pictures of gen; between: the tick structure above, else each a tick's
   own (frame i); brk: a picture not watched before it (-1 none) */
static const Run *run(Gen gen, const void *u, int n, int between, int brk)
{
    static uint8_t px[ICO_FLICK_TILES_MAX * 4];
    Run *r = &s_run;
    memset(r, 0, sizeof(*r));
    ico_flick_reset(&r->f, W, H);
    for (int i = 0; i < n; i++) {
        if (i == brk) {
            ico_flick_break(&r->f);
        }
        for (int j = 0; j < s_n; j++) {
            for (int c = 0; c < 3; c++) {
                int v = gen(i, j, c, u);
                v = v < 0 ? 0 : v > 255 ? 255 : v;
                px[j * 4 + c] = (uint8_t)v;
            }
            px[j * 4 + 3] = 255;
        }
        IcoFlickPic p;
        memset(&p, 0, sizeof(p));
        p.replay = 1000u + (uint32_t)i;
        if (between) {
            ticks(i, &p.frame, &p.alpha, &p.between);
        } else {
            p.frame = (uint32_t)i;
            p.alpha = -1.0f;
        }
        p.stage = 43;
        p.scene = 1;
        p.rgba = px;
        IcoFlickOut out;
        const int bits = ico_flick_push(&r->f, &p, &out);
        if ((bits & ICO_FLICK_OUT_EVENT) && r->events < 32) {
            r->evAt[r->events] = i;
            r->ev[r->events++] = out.event;
        }
        if ((bits & ICO_FLICK_OUT_JUMP) && r->jumps < 32) {
            r->jpAt[r->jumps] = i;
            r->jp[r->jumps++] = out.jump;
        }
        r->whole += (bits & ICO_FLICK_OUT_WHOLE) != 0;
        r->moved += (bits & ICO_FLICK_OUT_MOVED) != 0;
        r->moving += (bits & ICO_FLICK_OUT_MOVING) != 0;
        r->inexact += (bits & ICO_FLICK_OUT_INEXACT) != 0;
        r->expired += out.nexpired;
    }
    return r;
}

static const Run *runFault(int x0, int y0, int x1, int y1, int first, int count, int delta,
                           int drift, int n)
{
    const Fault f = {x0, y0, x1, y1, first, count, delta, drift};
    return run(genFault, &f, n, 0, -1);
}

/* the fault's box: 4 x 5 tiles about the picture's middle */
#define BOX 16, 6, 20, 11

static int genStatic(int i, int j, int c, const void *u)
{
    (void)i;
    (void)u;
    return base(j, c);
}

/* a part of the picture (10 x 3 tiles) swinging: 40 levels each way, a
   period of *u pictures */
static int genSwing(int i, int j, int c, const void *u)
{
    const double period = *(const double *)u;
    int v = base(j, c);
    if (inBox(j, 5, 2, 15, 5)) {
        v += (int)floor(40.0 * sin(2.0 * 3.141592653589793 * ((double)i / period + c / 3.0)) + 0.5);
    }
    return v;
}

/* a dark-to-bright edge moving right 9 pixels a picture: each tile's mean
   is its bright share */
static int genEdge(int i, int j, int c, const void *u)
{
    (void)c;
    (void)u;
    const int x = j % s_gx;
    const double ex = 9.0 * i, lo = (double)x * W / s_gx, hi = (double)(x + 1) * W / s_gx;
    double bright = (ex - lo) / (hi - lo);
    bright = bright < 0.0 ? 0.0 : bright > 1.0 ? 1.0 : bright;
    return (int)(40.0 + 160.0 * bright + 0.5);
}

static int genCut(int i, int j, int c, const void *u)
{
    (void)u;
    return i < 20 ? base(j, c) : base((j * 7 + 3) % s_n, c);
}

static int genFlashCut(int i, int j, int c, const void *u)
{
    (void)u;
    return i >= 20 && i < 23 ? base((j * 7 + 3) % s_n, c) : base(j, c);
}

static int genFade(int i, int j, int c, const void *u)
{
    (void)u;
    const int k = i - 10;
    if (k >= 0 && k < 16) {
        return base(j, c) - 4 * (k < 8 ? k : 16 - k);
    }
    return base(j, c);
}

static int genLightning(int i, int j, int c, const void *u)
{
    const int sky = *(const int *)u; /* rows lit, from the top */
    return base(j, c) + (i >= 20 && i < 22 && j / s_gx < sky ? 60 : 0);
}

static int genBolt(int i, int j, int c, const void *u)
{
    (void)u;
    return base(j, c) + (i >= 30 && i < 33 && j % s_gx == 20 ? 40 : 0);
}

static int genInPair(int i, int j, int c, const void *u)
{
    (void)u;
    return base(j, c) + (i == 32 && inBox(j, BOX) ? 30 : 0);
}

static int genSpark(int i, int j, int c, const void *u)
{
    (void)u;
    const int x = j % s_gx, y = j / s_gx;
    return base(j, c) + (i >= 10 && i <= 30 && y == 8 && x == 5 + (i - 10) ? 60 : 0);
}

static int genMuzzle(int i, int j, int c, const void *u)
{
    (void)u;
    return base(j, c) + (i == 30 && inBox(j, 10, 4, 13, 7) ? 50 : 0);
}

/* +12 for two pictures, then *u above where it was for good */
static int genHalfBack(int i, int j, int c, const void *u)
{
    int v = base(j, c);
    if (c == 0 && inBox(j, BOX)) {
        v += i >= 10 && i < 12 ? 12 : i >= 12 ? *(const int *)u : 0;
    }
    return v;
}

/* two steps up, three pictures apart */
static int genStairs(int i, int j, int c, const void *u)
{
    (void)u;
    int v = base(j, c);
    if (c == 0 && inBox(j, BOX)) {
        v += (i >= 10 ? 10 : 0) + (i >= 13 ? 10 : 0);
    }
    return v;
}

/* the first *u tiles +20 for two pictures */
static int genTiles(int i, int j, int c, const void *u)
{
    return base(j, c) + (i >= 10 && i < 12 && c == 0 && j < *(const int *)u ? 20 : 0);
}

/* the box's tiles (or the ring of tiles about it) +amp in channel 0 on odd
   pictures (their own motion amp levels a picture), and the fault +delta
   in the box at pictures 20 and 21 */
typedef struct Jitter {
    int amp, delta, ring;
} Jitter;

static int genJitter(int i, int j, int c, const void *u)
{
    const Jitter *q = u;
    int v = base(j, c);
    const int in = inBox(j, BOX);
    const int ring = !in && inBox(j, 15, 5, 21, 12);
    if (c == 0 && (q->ring ? ring : in) && i % 2 == 1) {
        v += q->amp;
    }
    if (c == 0 && in && i >= 20 && i < 22) {
        v += q->delta;
    }
    return v;
}

/* +17 for three pictures, the middle one *u more (a step inside the jump) */
static int genPlateau(int i, int j, int c, const void *u)
{
    int v = base(j, c);
    if (c == 0 && inBox(j, BOX) && i >= 10 && i < 13) {
        v += 17 + (i == 11 ? *(const int *)u : 0);
    }
    return v;
}

/* the fault every 50 pictures from 25, three pictures long */
static int genEvery50(int i, int j, int c, const void *u)
{
    (void)u;
    int v = base(j, c);
    if (c == 0 && inBox(j, BOX) && i >= 25 && (i - 25) % 50 < 3) {
        v += 17;
    }
    return v;
}

static int sameBox(const IcoFlickEvent *e, int x0, int y0, int x1, int y1)
{
    return e->tx0 == x0 && e->ty0 == y0 && e->tx1 == x1 && e->ty1 == y1;
}

static void testFires(void)
{
    const Run *r = runFault(BOX, 10, 3, 17, 0, 30);
    CHECK(r->events == 1, "fault: %d events, not 1", r->events);
    CHECK(r->jumps == 1 && r->jpAt[0] == 10 && r->jp[0].tiles == 20 && r->jp[0].jump == 17,
          "fault: the jump at its first picture (%d jumps, at %d)", r->jumps, r->jpAt[0]);
    CHECK(r->expired == 0, "fault: %d expired", r->expired);
    if (r->events == 1) {
        const IcoFlickEvent *e = &r->ev[0];
        CHECK(r->evAt[0] == 13, "fault: found at picture %d, not at its return 13", r->evAt[0]);
        CHECK(e->replay == 1010u && e->frame == 10u && e->backReplay == 1013u &&
                  e->lastReplay == 1012u && e->pictures == 3,
              "fault: replay %u frame %u back %u last %u, %d pictures", e->replay, e->frame,
              e->backReplay, e->lastReplay, e->pictures);
        CHECK(sameBox(e, BOX) && e->tiles == 20 && e->jump == 17 && e->motion == 0,
              "fault: box %d,%d-%d,%d, %d tiles, jump %d, motion %d", e->tx0, e->ty0, e->tx1,
              e->ty1, e->tiles, e->jump, e->motion);
        CHECK(e->jumpId == r->jp[0].id && e->jumpId != 0, "fault: it names jump %u, not %u",
              e->jumpId, r->jp[0].id);
        CHECK(e->stage == 43 && e->scene == 1 && e->at == ICO_FLICK_AT_TICK &&
                  e->backAt == ICO_FLICK_AT_TICK,
              "fault: stage %d scene %d at %d back at %d", e->stage, e->scene, e->at, e->backAt);
        char line[512];
        ico_flick_event_text(line, sizeof(line), 1u, e, r->f.gx, r->f.gy, r->f.w, r->f.h);
        const char *want =
            "event 1: frame 10 (replay 1010, stage 43, a cutscene), tiles 16,6-20,11 of 35x16 "
            "(pixels 1080,405-1350,742 of 2364x1080), 20 tiles, a jump of 17 levels (their own "
            "motion at most 0 levels a picture), back after 3 pictures (replay 1013); its jump "
            "at a tick's first picture, its return at a tick's first picture";
        CHECK(strcmp(line, want) == 0, "the event's words:\n  %s\nnot\n  %s", line, want);
    }
    /* the whole picture drifting one level a picture: the steps are taken
       beside the median tile's, so the jump is 12 and the tiles still */
    r = runFault(BOX, 20, 2, 12, 1, 40);
    CHECK(r->events == 1 && r->ev[0].pictures == 2 && r->ev[0].jump == 12 && r->ev[0].motion == 0 &&
              r->ev[0].tiles == 20 && r->ev[0].jumpId == 1u,
          "fault in a drift: %d events (%d pictures, jump %d, motion %d)", r->events,
          r->ev[0].pictures, r->ev[0].jump, r->ev[0].motion);
}

static void testSilent(void)
{
    const Run *r = run(genStatic, NULL, 40, 0, -1);
    CHECK(r->events == 0 && r->jumps == 0 && r->whole == 0, "static: %d events %d jumps", r->events,
          r->jumps);
    double period = 20.0;
    r = run(genSwing, &period, 60, 0, -1);
    CHECK_RETURN(r->events == 0, "a swing over 20 pictures: %d events", r->events);
    CHECK(r->jumps == r->expired && r->jumps <= 1 && r->moving > 0,
          "a swing: %d jumps (its first step alone), %d expired, %d on a moving tile", r->jumps,
          r->expired, r->moving);
    period = 9.0;
    r = run(genSwing, &period, 60, 0, -1);
    CHECK_RETURN(r->events == 0, "a swing over 9 pictures: %d events", r->events);
    r = run(genEdge, NULL, 60, 0, -1);
    CHECK_RETURN(r->events == 0, "a moving edge: %d events", r->events);
    CHECK(r->jumps <= 1, "a moving edge: %d jumps (its first step alone)", r->jumps);
    r = run(genCut, NULL, 40, 0, -1);
    CHECK(r->events == 0 && r->jumps == 0, "a cut: %d events %d jumps", r->events, r->jumps);
    r = run(genFlashCut, NULL, 40, 0, -1);
    CHECK(r->events == 0 && r->whole == 1, "a flash cut: %d events, whole %d", r->events, r->whole);
    r = run(genFade, NULL, 40, 0, -1);
    CHECK(r->events == 0 && r->jumps == 0, "a fade out and in: %d events %d jumps", r->events,
          r->jumps);
    int rows = ICO_FLICK_GY;
    r = run(genLightning, &rows, 40, 0, -1);
    CHECK(r->events == 0 && r->jumps == 0 && r->whole == 1, "lightning: %d events %d jumps",
          r->events, r->jumps);
    rows = 5;
    r = run(genLightning, &rows, 40, 0, -1);
    CHECK(r->events == 0 && r->jumps == 0 && r->whole == 1, "lightning in the sky: %d events",
          r->events);
    r = run(genSpark, NULL, 40, 0, -1);
    CHECK(r->events == 0 && r->moved > 0, "a spark crossing the tiles: %d events, moved %d",
          r->events, r->moved);
}

static void testClassified(void)
{
    /* the game's own: a bolt over three pictures of one tick, a muzzle
       flash at a tick's first picture: they fire, at the ticks */
    const Run *r = run(genBolt, NULL, 50, 1, -1);
    CHECK(r->events == 1 && r->ev[0].pictures == 3 && r->ev[0].tiles == 16 &&
              r->ev[0].at == ICO_FLICK_AT_TICK && r->ev[0].backAt == ICO_FLICK_AT_TICK,
          "a bolt of one tick: %d events (%d pictures, at %d, back at %d)", r->events,
          r->ev[0].pictures, r->ev[0].at, r->ev[0].backAt);
    r = run(genMuzzle, NULL, 50, 1, -1);
    CHECK(r->events == 1 && r->ev[0].pictures == 1 && r->ev[0].at == ICO_FLICK_AT_TICK &&
              r->ev[0].backAt == ICO_FLICK_AT_HALF,
          "a muzzle flash: %d events (at %d, back at %d)", r->events, r->ev[0].at, r->ev[0].backAt);
    /* one picture inside a tick pair: no change of the game's begins there */
    r = run(genInPair, NULL, 50, 1, -1);
    CHECK(r->events == 1 && r->ev[0].pictures == 1 && r->ev[0].at == ICO_FLICK_AT_PAIR &&
              r->ev[0].backAt == ICO_FLICK_AT_TICK && r->ev[0].frame == 110u,
          "inside a tick pair: %d events (at %d, back at %d, frame %u)", r->events, r->ev[0].at,
          r->ev[0].backAt, r->ev[0].frame);
    CHECK(strcmp(ico_flick_at_words(ICO_FLICK_AT_PAIR),
                 "inside one tick pair (no change of the game's begins there)") == 0,
          "the pair's words");
}

static void testEdges(void)
{
    const Run *r = runFault(BOX, 10, 3, ICO_FLICK_T - 1, 0, 30);
    CHECK(r->events == 0 && r->jumps == 0, "a jump of T - 1: %d events", r->events);
    r = runFault(BOX, 10, 3, ICO_FLICK_T, 0, 30);
    CHECK(r->events == 1 && r->ev[0].jump == ICO_FLICK_T, "a jump of T: %d events", r->events);
    /* the stillness: the box's own motion one level a picture, so a jump
       needs T + 2 (its steps 1 less than the fault's: 8 of a fault of 9);
       two levels a picture: no jump at all */
    Jitter q = {1, 8, 0};
    r = run(genJitter, &q, 40, 0, -1);
    CHECK(r->events == 0, "7 over a motion of 1: %d events", r->events);
    q.delta = 9;
    r = run(genJitter, &q, 40, 0, -1);
    CHECK(r->events == 1 && r->ev[0].jump == ICO_FLICK_T + 2 && r->ev[0].motion == 1,
          "8 over a motion of 1: %d events (jump %d, motion %d)", r->events, r->ev[0].jump,
          r->ev[0].motion);
    q = (Jitter){2, 20, 0};
    r = run(genJitter, &q, 40, 0, -1);
    CHECK(r->events == 0 && r->jumps == 0 && r->moving > 0,
          "20 over a motion of 2: %d events %d jumps, %d on a moving tile", r->events, r->jumps,
          r->moving);
    /* the neighbours: the ring about the box moving two levels a picture
       leaves the box's inner 2 x 3 tiles alone, whose neighbours are still */
    q = (Jitter){2, 20, 1};
    r = run(genJitter, &q, 40, 0, -1);
    CHECK(r->events == 1 && r->ev[0].tiles == 6 && sameBox(&r->ev[0], 17, 7, 19, 10),
          "the ring moving: %d events (%d tiles, box %d,%d-%d,%d)", r->events, r->ev[0].tiles,
          r->ev[0].tx0, r->ev[0].ty0, r->ev[0].tx1, r->ev[0].ty1);
    /* the return: back by half the jump, or to within 3, is no return */
    int back = 6;
    r = run(genHalfBack, &back, 30, 0, -1);
    CHECK_RETURN(r->events == 0, "back by half: %d events", r->events);
    CHECK(r->expired == r->jumps && r->jumps >= 1, "back by half: %d jumps %d expired", r->jumps,
          r->expired);
    back = 3;
    r = run(genHalfBack, &back, 30, 0, -1);
    CHECK_RETURN(r->events == 0, "back to within 3: %d events", r->events);
    CHECK_RETURN(r->inexact == 1, "back to within 3: %d returns not exact", r->inexact);
    back = ICO_FLICK_EXACT;
    r = run(genHalfBack, &back, 30, 0, -1);
    CHECK(r->events == 1 && r->ev[0].jump == 10, "back to within 2: %d events", r->events);
    r = run(genStairs, NULL, 30, 0, -1);
    CHECK_RETURN(r->events == 0, "two steps up: %d events", r->events);
    CHECK(r->expired == 2, "two steps up: %d expired, not 2", r->expired);
    /* the plateau: a step of 2 inside the jump, and of 3 */
    int inner = ICO_FLICK_EXACT;
    r = run(genPlateau, &inner, 30, 0, -1);
    CHECK(r->events == 1 && r->ev[0].jump == 17, "a step of 2 inside: %d events", r->events);
    inner = ICO_FLICK_EXACT + 1;
    r = run(genPlateau, &inner, 30, 0, -1);
    CHECK(r->events == 0 && r->expired == 2, "a step of 3 inside: %d events, %d expired", r->events,
          r->expired);
    /* the locality: an eighth of the tiles, and one more */
    int nt = s_n / ICO_FLICK_LOCAL;
    r = run(genTiles, &nt, 30, 0, -1);
    CHECK(r->events == 1 && r->ev[0].tiles == nt, "%d tiles: %d events", nt, r->events);
    nt++;
    r = run(genTiles, &nt, 30, 0, -1);
    CHECK(r->events == 0 && r->whole == 1 && r->jumps == 0, "%d tiles: %d events, whole %d", nt,
          r->events, r->whole);
    /* the median tile: the rest of the picture moving 3 levels a picture */
    r = runFault(BOX, 20, 2, 20, 3, 40);
    CHECK(r->events == 0 && r->jumps == 0, "the rest moving 3: %d events", r->events);
    r = runFault(BOX, 20, 2, 20, 2, 40);
    CHECK(r->events == 1, "the rest moving 2: %d events", r->events);
    /* the jump's length */
    r = runFault(BOX, 10, ICO_FLICK_K, 20, 0, 30);
    CHECK(r->events == 1 && r->ev[0].pictures == ICO_FLICK_K, "a jump of K: %d events", r->events);
    r = runFault(BOX, 10, ICO_FLICK_K + 1, 20, 0, 30);
    CHECK(r->events == 0 && r->expired == 2, "a jump of K + 1: %d events, %d expired", r->events,
          r->expired);
}

static void testRing(void)
{
    const Run *r = run(genEvery50, NULL, 1000, 0, -1);
    CHECK(r->events == 20 && r->jumps == 20 && r->expired == 0,
          "1000 pictures: %d events %d jumps %d expired", r->events, r->jumps, r->expired);
    for (int k = 0; k < r->events; k++) {
        const IcoFlickEvent *e = &r->ev[k];
        CHECK(e->pictures == 3 && sameBox(e, BOX) && e->tiles == 20 && e->jump == 17 &&
                  e->replay == 1025u + 50u * (uint32_t)k && e->jumpId == (uint32_t)k + 1u &&
                  r->evAt[k] == 28 + 50 * k,
              "the wrap's event %d: %d pictures, replay %u, jump %u, at %d", k, e->pictures,
              e->replay, e->jumpId, r->evAt[k]);
    }
    /* a picture not watched inside the jump: no event */
    const Fault f = {BOX, 10, 3, 17, 0};
    r = run(genFault, &f, 30, 0, 11);
    CHECK(r->events == 0, "a picture not watched inside the jump: %d events", r->events);
}

static void testBytes(void)
{
    static const uint32_t sizes[][2] = {{640, 448},   {848, 448},   {1280, 720},  {1920, 1080},
                                        {2364, 1080}, {2400, 1080}, {3840, 1600}, {3840, 1080},
                                        {400, 1080},  {7680, 1080}, {1080, 2364}};
    for (size_t k = 0; k < sizeof(sizes) / sizeof(sizes[0]); k++) {
        int gx = 0, gy = 0;
        ico_flick_grid(sizes[k][0], sizes[k][1], &gx, &gy);
        CHECK(gx >= ICO_FLICK_GX_MIN && gx <= ICO_FLICK_GX_MAX && gy == ICO_FLICK_GY,
              "%ux%u: grid %dx%d", sizes[k][0], sizes[k][1], gx, gy);
        CHECK(ico_flick_bytes(gx, gy) <= ICO_FLICK_BYTES_MAX && ICO_FLICK_BYTES_MAX == 2560,
              "%ux%u: %zu bytes a picture", sizes[k][0], sizes[k][1], ico_flick_bytes(gx, gy));
    }
    int gx = 0, gy = 0;
    ico_flick_grid(W, H, &gx, &gy);
    CHECK(gx == 35 && gy == 16 && ico_flick_bytes(gx, gy) == 2240u, "the phone: %dx%d", gx, gy);
    ico_flick_grid(640, 448, &gx, &gy);
    CHECK(gx == 23, "640x448: %d columns", gx);
    ico_flick_grid(3840, 1080, &gx, &gy);
    CHECK(gx == ICO_FLICK_GX_MAX, "3840x1080: %d columns", gx);
    ico_flick_grid(400, 1080, &gx, &gy);
    CHECK(gx == ICO_FLICK_GX_MIN, "400x1080: %d columns", gx);
}

/* the taps (flick_tiles_ps's places, ico_flick_tap): each tap's four texels
   inside its tile's span and the picture, for every grid, without and with
   the Full pixel guard's left-out column; the texels and bytes a picture */
static void testTaps(void)
{
    static const uint32_t sizes[][2] = {{640, 448},   {848, 448},   {1280, 720},  {1920, 1080},
                                        {2364, 1080}, {2400, 1080}, {3840, 1600}, {3840, 1080},
                                        {400, 1080},  {7680, 1080}, {1080, 2364}};
    for (size_t k = 0; k < sizeof(sizes) / sizeof(sizes[0]); k++) {
        const uint32_t w = sizes[k][0], h = sizes[k][1];
        int gx = 0, gy = 0;
        ico_flick_grid(w, h, &gx, &gy);
        CHECK(ico_flick_texels(gx, gy) <= ICO_FLICK_TEXELS_MAX &&
                  ico_flick_texels(gx, gy) ==
                      (size_t)gx * gy * ICO_FLICK_TAPS * ICO_FLICK_TAPS * 4u,
              "%ux%u: %zu texels a picture", w, h, ico_flick_texels(gx, gy));
        int bad = 0;
        for (uint32_t crop = 0; crop <= 1u; crop++) {
            for (int ty = 0; ty < gy; ty++) {
                for (int tx = 0; tx < gx; tx++) {
                    uint32_t py = 0;
                    const uint32_t lx = crop + (uint32_t)((uint64_t)tx * w / (uint32_t)gx),
                                   hx = crop +
                                        (uint32_t)(((uint64_t)(tx + 1) * w + (uint32_t)gx - 1u) /
                                                   (uint32_t)gx),
                                   ly = (uint32_t)((uint64_t)ty * h / (uint32_t)gy),
                                   hy = (uint32_t)(((uint64_t)(ty + 1) * h + (uint32_t)gy - 1u) /
                                                   (uint32_t)gy);
                    for (int j = 0; j < ICO_FLICK_TAPS; j++) {
                        uint32_t px = 0;
                        for (int i = 0; i < ICO_FLICK_TAPS; i++) {
                            uint32_t x = 0, y = 0;
                            ico_flick_tap(w, h, crop, gx, gy, tx, ty, i, j, &x, &y);
                            bad += x < lx || x + 1u >= hx || y < ly || y + 1u >= hy ||
                                   x + 1u >= crop + w || y + 1u >= h || (i > 0 && x <= px + 1u) ||
                                   (j > 0 && y <= py + 1u && i == 0);
                            px = x;
                            if (i == 0) {
                                py = y;
                            }
                        }
                    }
                }
            }
        }
        CHECK(bad == 0, "%ux%u: %d taps outside their tile, the picture or apart", w, h, bad);
    }
    int gx = 0, gy = 0;
    ico_flick_grid(W, H, &gx, &gy);
    CHECK(ico_flick_texels(gx, gy) == 35840u && ico_flick_bytes(gx, gy) == 2240u,
          "the phone: %zu texels, %zu bytes a picture", ico_flick_texels(gx, gy),
          ico_flick_bytes(gx, gy));
}

/* the least change of any tile, through the taps, that a side x side patch
   of contrast levels in one channel makes over every offset in a region of
   two tiles each way about the picture's middle (flick_watch.h
   ICO_FLICK_SIDE; tools' sweep: build-host analysis, the same arithmetic) */
static int leastChange(int side, int contrast)
{
    int lo = 1 << 30;
    const int bx = 16 * (int)W / s_gx, by = 7 * (int)H / s_gy;
    for (int oy = by; oy < by + 140; oy++) {
        for (int ox = bx; ox < bx + 140; ox++) {
            int best = 0;
            const int tx0 = ox * s_gx / (int)W - 1, tx1 = (ox + side) * s_gx / (int)W + 2;
            const int ty0 = oy * s_gy / (int)H - 1, ty1 = (oy + side) * s_gy / (int)H + 2;
            for (int ty = ty0 < 0 ? 0 : ty0; ty < (ty1 > s_gy ? s_gy : ty1); ty++) {
                for (int tx = tx0 < 0 ? 0 : tx0; tx < (tx1 > s_gx ? s_gx : tx1); tx++) {
                    double tot = 0.0;
                    for (int j = 0; j < ICO_FLICK_TAPS; j++) {
                        for (int i = 0; i < ICO_FLICK_TAPS; i++) {
                            uint32_t x = 0, y = 0;
                            ico_flick_tap(W, H, 0u, s_gx, s_gy, tx, ty, i, j, &x, &y);
                            const int cx = ((int)x >= ox && (int)x < ox + side) +
                                           ((int)x + 1 >= ox && (int)x + 1 < ox + side);
                            const int cy = ((int)y >= oy && (int)y < oy + side) +
                                           ((int)y + 1 >= oy && (int)y + 1 < oy + side);
                            tot += contrast * cx * cy / 4.0;
                        }
                    }
                    const int v = (int)floor(tot / (ICO_FLICK_TAPS * ICO_FLICK_TAPS) + 0.5);
                    best = v > best ? v : best;
                }
            }
            lo = best < lo ? best : lo;
        }
    }
    return lo;
}

static void testSmallest(void)
{
    int m = leastChange(ICO_FLICK_SIDE, 96);
    CHECK(m >= ICO_FLICK_T, "a %d-pixel patch at 96 levels: a tile moves %d at the least, not %d",
          ICO_FLICK_SIDE, m, ICO_FLICK_T);
    m = leastChange(ICO_FLICK_SIDE - 1, 255);
    CHECK(m < ICO_FLICK_T,
          "a %d-pixel patch at full contrast moves a tile %d at the least: ICO_FLICK_SIDE is "
          "not the smallest every placement shows",
          ICO_FLICK_SIDE - 1, m);
}

/* a picture's pixel: a still texture (at most 149, so a patch of 96 is not
   clipped) and the patch in channel 0 at pictures f0 .. f1 - 1 */
typedef struct Patch {
    int x, y, side, delta, f0, f1;
} Patch;

static int pixel(int x, int y, int c, int i, const Patch *q)
{
    int v = 40 + ((x / 8) * 7 + (y / 8) * 13 + c * 31) % 110;
    if (c == 0 && i >= q->f0 && i < q->f1 && x >= q->x && x < q->x + q->side && y >= q->y &&
        y < q->y + q->side) {
        v += q->delta;
    }
    return v > 255 ? 255 : v;
}

/* pictures drawn with the patch, read through the taps as flick_tiles_ps
   reads them (the mean of each tap's four texels, the tile the mean of its
   taps rounded), given to the rule */
static int throughTaps(const Patch *q, IcoFlickEvent *ev)
{
    static uint8_t px[ICO_FLICK_TILES_MAX * 4];
    static IcoFlick f;
    ico_flick_reset(&f, W, H);
    int events = 0;
    for (int i = 0; i < 20; i++) {
        for (int ty = 0; ty < s_gy; ty++) {
            for (int tx = 0; tx < s_gx; tx++) {
                const int t = ty * s_gx + tx;
                for (int c = 0; c < 3; c++) {
                    double tot = 0.0;
                    for (int j = 0; j < ICO_FLICK_TAPS; j++) {
                        for (int k = 0; k < ICO_FLICK_TAPS; k++) {
                            uint32_t x = 0, y = 0;
                            ico_flick_tap(W, H, 0u, s_gx, s_gy, tx, ty, k, j, &x, &y);
                            tot += (pixel((int)x, (int)y, c, i, q) +
                                    pixel((int)x + 1, (int)y, c, i, q) +
                                    pixel((int)x, (int)y + 1, c, i, q) +
                                    pixel((int)x + 1, (int)y + 1, c, i, q)) /
                                   4.0;
                        }
                    }
                    px[t * 4 + c] = (uint8_t)floor(tot / (ICO_FLICK_TAPS * ICO_FLICK_TAPS) + 0.5);
                }
                px[t * 4 + 3] = 255;
            }
        }
        IcoFlickPic p;
        memset(&p, 0, sizeof(p));
        p.replay = 1000u + (uint32_t)i;
        p.frame = (uint32_t)i;
        p.alpha = -1.0f;
        p.stage = 43;
        p.rgba = px;
        IcoFlickOut out;
        if (ico_flick_push(&f, &p, &out) & ICO_FLICK_OUT_EVENT) {
            *ev = out.event;
            events++;
        }
    }
    return events;
}

static void testThroughTaps(void)
{
    IcoFlickEvent e;
    memset(&e, 0, sizeof(e));
    Patch q = {1100, 480, 60, 64, 10, 13};
    int n = throughTaps(&q, &e);
    CHECK(n == 1 && e.pictures == 3 && e.tiles == 2 && e.jump == 48 && sameBox(&e, 16, 7, 18, 8),
          "a 60-pixel patch through the taps: %d events (%d tiles, jump %d)", n, e.tiles, e.jump);
    /* the smallest: ICO_FLICK_SIDE pixels at 96 levels where it moves its
       tile by the threshold alone */
    q = (Patch){1109, 489, ICO_FLICK_SIDE, 96, 10, 13};
    memset(&e, 0, sizeof(e));
    n = throughTaps(&q, &e);
    CHECK(n == 1 && e.tiles == 1 && e.jump == ICO_FLICK_T && sameBox(&e, 16, 7, 17, 8),
          "the smallest patch through the taps: %d events (%d tiles, jump %d)", n, e.tiles, e.jump);
}

static void testTen(void)
{
    IcoFlickCounts d;
    memset(&d, 0, sizeof(d));
    d.pictures = 812;
    d.gaps = 3;
    d.jumps = 2;
    d.armed = 1;
    d.overBound = 1;
    d.events = 1;
    d.kept = 1;
    d.expired = 1;
    d.moving = 4;
    d.inexact = 1;
    d.cpuMs = 16.24;
    d.passes = 812;
    d.draws = 812;
    d.passStore = 812u * 2240u;
    d.texels = 812u * 35840u;
    d.fromDisplay = 800;
    d.fromScene = 12;
    d.gx = 35;
    d.gy = 16;
    char line[1024];
    ico_flick_ten_text(line, sizeof(line), &d, 10.0);
    const char *head =
        "flicker watch in 10.0 s: 812 pictures watched (35x16 tiles, 2240 bytes read back a "
        "picture, 0.020 ms of the render thread a picture), 3 not watched; 2 jumps (1 armed, 1 "
        "past the bounds), 1 events, 1 pictures kept in the jump, 0 let go, 1 jumps that did not "
        "return, 0 whole-picture changes, 0 things that moved across the tiles; left out: 4 "
        "pictures with a jump on a moving tile, 1 returns not exact; 0 events shorter than 3 "
        "pictures; its pass a picture: 1.0 render passes, 1.0 draws, 2240 bytes stored, 0 "
        "loaded, 35840 texels read (of DISPLAY 800 pictures, of SCENE through the reduction's "
        "steps 12); on the GPU ";
    char want[1024];
    snprintf(want, sizeof(want),
             "%snot measured (no timed picture: the device's per-pass timing "
             "off or none in this block)",
             head);
    CHECK(strcmp(line, want) == 0, "the 10 s words:\n  %s\nnot\n  %s", line, want);
    d.gpuN = 40;
    d.gpuMs = 1.24;
    d.beforeMs = 48.4;
    snprintf(d.before, sizeof(d.before), "reduction 2366x1080");
    ico_flick_ten_text(line, sizeof(line), &d, 10.0);
    snprintf(want, sizeof(want),
             "%s0.031 ms measured (the device's per-pass timing over 40 timed pictures; the "
             "piece before it, reduction 2366x1080, 1.210 ms)",
             head);
    CHECK(strcmp(line, want) == 0, "the 10 s words, measured:\n  %s\nnot\n  %s", line, want);
}

static void testLone(void);

int main(void)
{
    ico_flick_grid(W, H, &s_gx, &s_gy);
    s_n = s_gx * s_gy;
    testFires();
    testSilent();
    testClassified();
    testEdges();
    testRing();
    testBytes();
    testTaps();
    testSmallest();
    testThroughTaps();
    testTen();
    testLone();
#ifdef ICO_FLICK_MUTANT_NO_RETURN
    /* the mutant: the checks the return decides must fail */
    if (s_failReturn == 0) {
        fprintf(stderr, "flick_watch_mutant: the rule without its return passed every check of "
                        "the return: the tests do not catch it\n");
        return 1;
    }
    printf("flick_watch_mutant: the rule without its return fails %d of the return's checks "
           "(%d others)\n",
           s_failReturn, s_fail);
    return 0;
#else
    if (s_fail || s_failReturn) {
        fprintf(stderr, "flick_watch_test: %d failed\n", s_fail + s_failReturn);
        return 1;
    }
    printf("flick_watch_test: every check passed\n");
    return 0;
#endif
}

/* ------------------------------------------------ the lone picture's rule
 * ico_flick_lone over seven pictures pushed (the judged one fifth, two
 * before and two after it, two more before them): a picture that differs
 * from both its neighbours over many tiles while they agree, the pictures
 * around them steady, fires as shown once, also over a slow brightening
 * (each picture two levels brighter); its shape: along the top-left to
 * bottom-right diagonal, along the other, one triangle of the screen on
 * either side of either diagonal, elsewhere.  A fade (each step the same
 * way), a lasting change (the after pictures keep it), a few tiles, a step
 * under the threshold and neighbours that disagree (a lone step on a
 * moving part) do not.  testLonePan: a textured scene panned steadily at
 * half a tile to nine tiles a picture never fires (the three-picture rule
 * did, from about a tile a picture); two pictures shown in turn fire as
 * such, still and over a pan of a tile a picture. */
enum { LONE_DIAG1 = 1, LONE_DIAG2, LONE_TRI1_UP, LONE_TRI1_LOW, LONE_TRI2_UP, LONE_BLOB };

static int loneHit(int kind, int x, int y)
{
    /* tile centres in the unit square (the tiles are square: gx / gy is the
       picture's aspect) */
    const double u = ((double)x + 0.5) / (double)s_gx, v = ((double)y + 0.5) / (double)s_gy;
    const double band = 0.8 / (double)s_gy;
    switch (kind) {
    case LONE_DIAG1:
        return fabs(v - u) <= band;
    case LONE_DIAG2:
        return fabs(v - (1.0 - u)) <= band;
    case LONE_TRI1_UP:
        return v < u - band; /* above the top-left to bottom-right diagonal */
    case LONE_TRI1_LOW:
        return v > u + band;
    case LONE_TRI2_UP:
        return v < (1.0 - u) - band; /* above the top-right to bottom-left diagonal */
    case LONE_BLOB:
        return x >= 4 && x < 8 && y >= 3 && y < 6;
    default:
        return 0;
    }
}

/* seven pictures: base + d0 * (k - 2) for k < 3, then base + d0, base + d1
   (+ the step in the kind's tiles, the judged picture), base + d2,
   base + 2 d2 - d1; the lone rule's answer at the seventh push */
static int loneRun(int kind, int step, int d0, int d1, int d2, int keepAfter, IcoFlickLone *out)
{
    static IcoFlick f;
    static uint8_t px[ICO_FLICK_TILES_MAX * 4];
    IcoFlickOut o;
    ico_flick_reset(&f, W, H);
    for (int k = 0; k < 7; k++) {
        const int d = k < 3 ? d0 * (k - 2) : k == 3 ? d0 : k == 4 ? d1 : k == 5 ? d2 : 2 * d2 - d1;
        for (int j = 0; j < s_n; j++) {
            const int x = j % s_gx, y = j / s_gx;
            int val = 80 + (x * 3 + y * 5) % 40 + d;
            if ((k == 4 || (k >= 5 && keepAfter)) && loneHit(kind, x, y)) {
                val += step;
            }
            px[j * 4] = px[j * 4 + 1] = px[j * 4 + 2] = (uint8_t)val;
            px[j * 4 + 3] = 255;
        }
        IcoFlickPic p;
        memset(&p, 0, sizeof(p));
        p.replay = 500u + (uint32_t)k;
        p.frame = 50u + (uint32_t)k;
        p.alpha = -1.0f;
        p.stage = 3;
        p.rgba = px;
        (void)ico_flick_push(&f, &p, &o);
    }
    memset(out, 0, sizeof(*out));
    return ico_flick_lone(&f, out);
}

static void testLonePan(void);

static void testLone(void)
{
    IcoFlickLone l;
    CHECK(loneRun(LONE_DIAG1, 30, 0, 0, 0, 0, &l) == 1 && l.shape == ICO_FLICK_SHAPE_DIAG_TLBR &&
              l.frame == 54u && l.replay == 504u && l.jump >= 30 && l.kind == ICO_FLICK_LONE_ONCE &&
              !l.moving,
          "the top-left to bottom-right band: %d (shape %d, frame %u, jump %d, kind %d, moving %d)",
          loneRun(LONE_DIAG1, 30, 0, 0, 0, 0, &l), l.shape, l.frame, l.jump, l.kind, l.moving);
    CHECK(loneRun(LONE_DIAG2, -30, 0, 0, 0, 0, &l) == 1 && l.shape == ICO_FLICK_SHAPE_DIAG_TRBL,
          "the top-right to bottom-left band: shape %d", l.shape);
    CHECK(loneRun(LONE_TRI1_UP, 25, 0, 0, 0, 0, &l) == 1 && l.shape == ICO_FLICK_SHAPE_TRI_TLBR &&
              l.side == 0,
          "the upper triangle of the top-left to bottom-right diagonal: shape %d side %d", l.shape,
          l.side);
    CHECK(loneRun(LONE_TRI1_LOW, 25, 0, 0, 0, 0, &l) == 1 && l.shape == ICO_FLICK_SHAPE_TRI_TLBR &&
              l.side == 1,
          "the lower triangle of the top-left to bottom-right diagonal: shape %d side %d", l.shape,
          l.side);
    CHECK(loneRun(LONE_TRI2_UP, 25, 0, 0, 0, 0, &l) == 1 && l.shape == ICO_FLICK_SHAPE_TRI_TRBL &&
              l.side == 0,
          "the upper triangle of the top-right to bottom-left diagonal: shape %d side %d", l.shape,
          l.side);
    CHECK(loneRun(LONE_BLOB, 30, 0, 0, 0, 0, &l) == 1 && l.shape == ICO_FLICK_SHAPE_OTHER &&
              l.tiles == 12 && l.tx0 == 4 && l.ty0 == 3 && l.tx1 == 8 && l.ty1 == 6,
          "a 4 x 3 patch: shape %d, %d tiles, box %d,%d-%d,%d", l.shape, l.tiles, l.tx0, l.ty0,
          l.tx1, l.ty1);
    /* over a slow brightening: every tile two levels a picture brighter */
    CHECK(loneRun(LONE_DIAG1, 30, 2, 4, 6, 0, &l) == 1 && l.shape == ICO_FLICK_SHAPE_DIAG_TLBR,
          "the band over a slow brightening: shape %d", l.shape);
    /* not lone */
    CHECK(loneRun(LONE_DIAG1, 30, 0, 0, 0, 1, &l) == 0, "a lasting change fired");
    CHECK(loneRun(LONE_DIAG1, 30, 0, 15, 30, 0, &l) == 0, "a fade (each step the same way) fired");
    /* the threshold is on the three channels' sum: a grey step of k levels
       is 3 k */
    CHECK(loneRun(LONE_DIAG1, (ICO_FLICK_LONE_T - 1) / 3, 0, 0, 0, 0, &l) == 0,
          "a grey step of %d levels (under the threshold summed) fired",
          (ICO_FLICK_LONE_T - 1) / 3);
    CHECK(loneRun(LONE_DIAG1, (ICO_FLICK_LONE_T + 2) / 3, 0, 0, 0, 0, &l) == 1,
          "a grey step of %d levels (at the threshold summed) did not fire",
          (ICO_FLICK_LONE_T + 2) / 3);
    CHECK(loneRun(LONE_DIAG1, 30, 0, 0, 20, 0, &l) == 0,
          "neighbours that disagree by 20 levels fired");
    /* a few tiles: under ICO_FLICK_LONE_TILES */
    {
        static IcoFlick f;
        static uint8_t px[ICO_FLICK_TILES_MAX * 4];
        IcoFlickOut o;
        ico_flick_reset(&f, W, H);
        for (int k = 0; k < 7; k++) {
            memset(px, 100, sizeof(px));
            if (k == 4) {
                for (int j = 0; j < ICO_FLICK_LONE_TILES - 1; j++) {
                    px[j * 4] = 160;
                }
            }
            IcoFlickPic p;
            memset(&p, 0, sizeof(p));
            p.alpha = -1.0f;
            p.rgba = px;
            (void)ico_flick_push(&f, &p, &o);
        }
        CHECK(ico_flick_lone(&f, &l) == 0 && l.judged, "%d tiles fired", ICO_FLICK_LONE_TILES - 1);
    }
    /* fewer than five pictures: not judged */
    {
        static IcoFlick f;
        static uint8_t px[ICO_FLICK_TILES_MAX * 4];
        IcoFlickOut o;
        ico_flick_reset(&f, W, H);
        for (int k = 0; k < 4; k++) {
            memset(px, k == 2 ? 200 : 100, sizeof(px));
            IcoFlickPic p;
            memset(&p, 0, sizeof(p));
            p.alpha = -1.0f;
            p.rgba = px;
            (void)ico_flick_push(&f, &p, &o);
        }
        CHECK(ico_flick_lone(&f, &l) == 0 && !l.judged, "four pictures judged (%d)", l.judged);
    }
    /* the words */
    (void)loneRun(LONE_DIAG1, 30, 0, 0, 0, 0, &l);
    char line[640];
    ico_flick_lone_text(line, sizeof(line), 1u, &l, s_gx, s_gy);
    CHECK(strstr(line, "lone picture 1: frame 54 (replay 504, stage 3)") == line &&
              strstr(line, "along the top-left to bottom-right diagonal, shown once") != NULL,
          "the lone picture's words: %s", line);
    IcoFlickLoneCounts c;
    memset(&c, 0, sizeof(c));
    c.looked = 600;
    c.lone = 3;
    c.shape[ICO_FLICK_SHAPE_DIAG_TLBR] = 2;
    c.shape[ICO_FLICK_SHAPE_OTHER] = 1;
    c.largest = 40;
    c.turns = 1;
    c.moving = 250;
    ico_flick_lone_ten_text(line, sizeof(line), &c, 10.0);
    const char *want = "flicker watch: lone pictures in 10.0 s: 3 of 600 pictures looked at (2 "
                       "along the top-left to bottom-right diagonal, 0 along the top-right to "
                       "bottom-left diagonal, 0 filling one triangle of the top-left to "
                       "bottom-right diagonal, 0 filling one triangle of the top-right to "
                       "bottom-left diagonal, 1 elsewhere; the largest 40 tiles); 1 of them two "
                       "pictures shown in turn, 2 shown once; 250 of the pictures looked at in "
                       "motion (a picture shown once not judged there)";
    CHECK(strcmp(line, want) == 0, "the lone 10 s words:\n  %s\nnot\n  %s", line, want);
    testLonePan();
}

/* a textured scene 8 sub-pixels a tile, wide enough for a pan: random
   rectangles of random greys and colours over noise (an LCG), each tile
   the mean of its 8 x 8 sub-pixels at a pan's offset */
#define PAN_SUB 8
#define PAN_W 2000
static uint8_t s_scene[ICO_FLICK_GY * PAN_SUB][PAN_W][3];

static uint32_t panRand(uint32_t *st)
{
    *st = *st * 1664525u + 1013904223u;
    return *st >> 8;
}

static void panScene(void)
{
    uint32_t st = 12345u;
    const int hh = s_gy * PAN_SUB;
    for (int y = 0; y < hh; y++) {
        for (int x = 0; x < PAN_W; x++) {
            for (int c = 0; c < 3; c++) {
                s_scene[y][x][c] = (uint8_t)(60 + panRand(&st) % 24);
            }
        }
    }
    for (int r = 0; r < 900; r++) {
        const int w = 1 + (int)(panRand(&st) % 24), h = 1 + (int)(panRand(&st) % 40);
        const int x0 = (int)(panRand(&st) % (PAN_W - w)), y0 = (int)(panRand(&st) % (hh - h + 1));
        uint8_t col[3];
        for (int c = 0; c < 3; c++) {
            col[c] = (uint8_t)(panRand(&st) % 256);
        }
        for (int y = y0; y < y0 + h; y++) {
            for (int x = x0; x < x0 + w; x++) {
                memcpy(s_scene[y][x], col, 3);
            }
        }
    }
}

/* the tiles at a pan's offset (sub-pixels), every tile darker by dark % in
   the pictures asked */
static void panTiles(uint8_t *px, int off, int dark)
{
    for (int j = 0; j < s_n; j++) {
        const int tx = j % s_gx, ty = j / s_gx;
        for (int c = 0; c < 3; c++) {
            int sum = 0;
            for (int y = 0; y < PAN_SUB; y++) {
                for (int x = 0; x < PAN_SUB; x++) {
                    sum += s_scene[ty * PAN_SUB + y][off + tx * PAN_SUB + x][c];
                }
            }
            const int mean = (sum + PAN_SUB * PAN_SUB / 2) / (PAN_SUB * PAN_SUB);
            px[j * 4 + c] = (uint8_t)(mean * (100 - dark) / 100);
        }
        px[j * 4 + 3] = 255;
    }
}

/* n pictures panned step sub-pixels each (every other one dark % darker):
   the lone pictures, those two shown in turn, those in motion */
static void panRun(int step, int dark, int n, int *lone, int *turns, int *moving)
{
    static IcoFlick f;
    static uint8_t px[ICO_FLICK_TILES_MAX * 4];
    IcoFlickOut o;
    IcoFlickLone l;
    ico_flick_reset(&f, W, H);
    *lone = *turns = *moving = 0;
    for (int k = 0; k < n; k++) {
        panTiles(px, k * step, k % 2 ? dark : 0);
        IcoFlickPic p;
        memset(&p, 0, sizeof(p));
        p.replay = 900u + (uint32_t)k;
        p.frame = 1800u + 2u * (uint32_t)k;
        p.alpha = -1.0f;
        p.rgba = px;
        (void)ico_flick_push(&f, &p, &o);
        const int r = ico_flick_lone(&f, &l);
        *lone += r;
        *turns += r && l.kind == ICO_FLICK_LONE_TURN;
        *moving += l.moving;
    }
}

static void testLonePan(void)
{
    panScene();
    const int maxStep = (PAN_W - s_gx * PAN_SUB) / 20;
    /* a steady pan: half a tile to nine tiles a picture, 20 pictures */
    const int steps[] = {PAN_SUB / 2, PAN_SUB, 2 * PAN_SUB, 4 * PAN_SUB, 9 * PAN_SUB};
    for (size_t i = 0; i < sizeof(steps) / sizeof(steps[0]); i++) {
        const int st = steps[i] < maxStep ? steps[i] : maxStep;
        int lone, turns, moving;
        panRun(st, 0, 20, &lone, &turns, &moving);
        CHECK(lone == 0,
              "a pan of %.1f tiles a picture: %d lone pictures of 16 judged (%d two "
              "in turn, %d in motion)",
              (double)st / PAN_SUB, lone, turns, moving);
        if (st >= PAN_SUB) {
            CHECK(moving >= 14, "a pan of %.1f tiles a picture: %d of 16 judged in motion",
                  (double)st / PAN_SUB, moving);
        }
    }
    /* two pictures shown in turn: still, a whole picture 30 % darker every
       other picture; over a pan of a tile a picture */
    int lone, turns, moving;
    panRun(0, 30, 20, &lone, &turns, &moving);
    CHECK(lone == 16 && turns == 16,
          "still, every other picture 30 %% darker: %d lone of 16 "
          "judged, %d two in turn",
          lone, turns);
    panRun(PAN_SUB, 30, 20, &lone, &turns, &moving);
    CHECK(lone == 16 && turns == 16,
          "a pan of a tile a picture, every other picture 30 %% "
          "darker: %d lone of 16 judged, %d two in turn",
          lone, turns);
}
