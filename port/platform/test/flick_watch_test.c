/*
 * port/platform/test/flick_watch_test.c
 *
 * The flicker watch's rule (port/platform/flick_watch.h) over made-up
 * sequences of tile means at the PowerVR phone's 2364x1080 (35 x 16 tiles):
 * a jump and return in a few tiles fires, with its box, size, length and the
 * pending jump it resolves; steady motion of a part of the picture, an edge
 * moving across it, a cut, a flash cut, a fade, a lightning flash over the
 * whole picture or its sky, and a spark crossing the tiles do not; a bolt or
 * a muzzle flash of the game's own fires and is classified by where it falls
 * against the ticks; each threshold's edge (the jump's size, the motion, the
 * return, the locality, the median tile, the jump's length); the ring's wrap
 * over 1000 pictures; a picture not watched; the bytes read back a picture
 * for every grid; the lines' words.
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
    int events, jumps, whole, moved, expired;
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
    /* steady motion of the whole picture, one level a picture */
    r = runFault(BOX, 20, 2, 12, 1, 40);
    CHECK(r->events == 1 && r->ev[0].pictures == 2 && r->ev[0].jump == 11 && r->ev[0].motion == 1 &&
              r->ev[0].tiles == 20 && r->ev[0].jumpId == 1u,
          "fault in motion: %d events (%d pictures, jump %d, motion %d)", r->events,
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
    CHECK(r->jumps == r->expired, "a swing: %d jumps, %d expired", r->jumps, r->expired);
    period = 9.0;
    r = run(genSwing, &period, 60, 0, -1);
    CHECK(r->events == 0, "a swing over 9 pictures: %d events", r->events);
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
    /* the motion: every tile two levels a picture, so a jump needs T + 4 */
    r = runFault(BOX, 20, 2, 11, 2, 40);
    CHECK(r->events == 0, "11 over a motion of 2: %d events", r->events);
    r = runFault(BOX, 20, 2, 12, 2, 40);
    CHECK(r->events == 1 && r->ev[0].jump == 10 && r->ev[0].motion == 2,
          "12 over a motion of 2: %d events (jump %d, motion %d)", r->events, r->ev[0].jump,
          r->ev[0].motion);
    /* the return: back by half the jump is no return */
    int back = 6;
    r = run(genHalfBack, &back, 30, 0, -1);
    CHECK_RETURN(r->events == 0, "back by half: %d events", r->events);
    CHECK(r->expired == r->jumps && r->jumps >= 1, "back by half: %d jumps %d expired", r->jumps,
          r->expired);
    back = 3;
    r = run(genHalfBack, &back, 30, 0, -1);
    CHECK(r->events == 1 && r->ev[0].jump == 9, "back to within 3: %d events", r->events);
    r = run(genStairs, NULL, 30, 0, -1);
    CHECK_RETURN(r->events == 0, "two steps up: %d events", r->events);
    CHECK(r->expired == 2, "two steps up: %d expired, not 2", r->expired);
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
    d.cpuMs = 16.24;
    d.gx = 35;
    d.gy = 16;
    char line[512];
    ico_flick_ten_text(line, sizeof(line), &d, 10.0);
    const char *want =
        "flicker watch in 10.0 s: 812 pictures watched (35x16 tiles, 2240 bytes read back a "
        "picture, 0.020 ms of the render thread a picture), 3 not watched; 2 jumps (1 armed, 1 "
        "past the bounds), 1 events, 1 pictures kept in the jump, 0 let go, 1 jumps that did not "
        "return, 0 whole-picture changes, 0 things that moved across the tiles";
    CHECK(strcmp(line, want) == 0, "the 10 s words:\n  %s\nnot\n  %s", line, want);
}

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
    testTen();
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
