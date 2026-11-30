/*
 * port/platform/test/cut_watch_test.c
 *
 * The cut watch's rule (port/platform/cut_watch.h) over made-up sequences
 * of tile means at the PowerVR phone's 2364x1080 (35 x 16 tiles): a cut
 * from one shot to another with the camera panning, and planted on it a
 * side of the picture wrong for a few pictures (bright for the cut's first
 * two, black for one picture later, held from the shot before for the
 * cut's own picture): each is an event with its columns, rows, pictures,
 * frames and level; the cut alone, a fade in after it, a thing that comes
 * into the side and stays, a small thing flashing, a fault lasting longer
 * than the rule's run, a flash over the whole picture and a cut that
 * changes half the picture are not; each bound's edge (the level, the
 * columns, the rows, the run's length, the settled pictures' motion); the
 * window's closes (full, the next cut, a picture not watched) and what it
 * holds; the counts by the bisect's switch, a window under two switches
 * counted apart; the lines' words.
 *
 * Built twice: cut_watch_test, which must pass every check, and
 * cut_watch_mutant_test with ICO_CUTW_MUTANT_NO_AFTER (the side's
 * difference taken from the picture before alone), which passes only when
 * the checks that need the difference from the settled picture fail.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cut_watch.h"

#define W 2364u
#define H 1080u

static int s_fail;  /* checks that do not depend on the settled picture */
static int s_failA; /* the checks the difference from the settled picture decides */

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            s_fail++;                                                                              \
            fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__);                                   \
            fprintf(stderr, __VA_ARGS__);                                                          \
            fputc('\n', stderr);                                                                   \
        }                                                                                          \
    } while (0)

#define CHECK_A(c, ...)                                                                            \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            s_failA++;                                                                             \
            fprintf(stderr, "FAIL (the settled picture) %s:%d: ", __FILE__, __LINE__);             \
            fprintf(stderr, __VA_ARGS__);                                                          \
            fputc('\n', stderr);                                                                   \
        }                                                                                          \
    } while (0)

static int s_gx, s_gy;
static uint8_t s_pic[ICO_FLICK_TILES_MAX * 4];

/* shot 0 or 1's tile value in channel k at picture i (each shot pans: its
   values drift by pan levels a picture) */
static uint8_t shot(int s, int x, int y, int k, int i, int pan)
{
    const int v = s == 0 ? 40 + x * 3 + y * 5 + k * 20 : 150 + ((x * 7 + y * 3 + k * 11) % 60);
    const int d = v + pan * i;
    return (uint8_t)(d < 0 ? 0 : d > 255 ? 255 : d);
}

/* a picture of shot s at i; cols [c0, c1) x rows [r0, r1) set to rgb (a
   value below 0 leaves it) */
static const uint8_t *make(int s, int i, int pan, int c0, int c1, int r0, int r1, int r, int g,
                           int b)
{
    for (int y = 0; y < s_gy; y++) {
        for (int x = 0; x < s_gx; x++) {
            uint8_t *q = s_pic + ((size_t)y * s_gx + x) * 4u;
            for (int k = 0; k < 3; k++) {
                q[k] = shot(s, x, y, k, i, pan);
            }
            q[3] = 255;
            if (x >= c0 && x < c1 && y >= r0 && y < r1 && r >= 0) {
                q[0] = (uint8_t)r;
                q[1] = (uint8_t)g;
                q[2] = (uint8_t)b;
            }
        }
    }
    return s_pic;
}

static IcoCutWatch s_w;
static IcoCutWindow s_last;
static int s_closed;
static uint32_t s_replay;

static void begin(void)
{
    ico_flick_grid(W, H, &s_gx, &s_gy);
    ico_cutw_reset(&s_w, s_gx, s_gy, W, H);
    s_replay = 100;
    s_closed = 0;
}

static int s_keepNext; /* the next pushes are keep frames' */

static void push(const uint8_t *rgba, int why, int sw)
{
    IcoCutPic p;
    memset(&p, 0, sizeof(p));
    p.keep = s_keepNext;
    p.replay = ++s_replay;
    p.frame = s_replay / 2u;
    p.stage = 43;
    p.scene = 1;
    p.sw = sw;
    p.rgba = rgba;
    IcoCutWindow w;
    if (ico_cutw_push(&s_w, &p, why, &w)) {
        s_last = w;
        s_closed++;
    }
}

/* a fault painted on the cut's pictures [f0, f1) (0 the cut's own) */
typedef struct Fault {
    int f0, f1, c0, c1, r0, r1, r, g, b;
    int stale; /* the shot before's values instead of a colour */
} Fault;

/* shot 0 for 4 pictures, the cut, shot 1 for ICO_CUTW_PICS pictures (the
   window closes full) with the fault on it; the window */
static IcoCutWindow cutWith(int pan, const Fault *f)
{
    begin();
    for (int i = 0; i < 4; i++) {
        push(make(0, i, pan, 0, 0, 0, 0, -1, 0, 0), ICO_CUTW_WHY_NONE, 0);
    }
    for (int j = 0; j < ICO_CUTW_PICS - 1; j++) {
        const bool on = f != NULL && j >= f->f0 && j < f->f1;
        if (on && f->stale) {
            /* shot 0 (as at the picture before the cut) on the fault's side */
            static uint8_t mix[ICO_FLICK_TILES_MAX * 4];
            memcpy(mix, make(1, j, pan, 0, 0, 0, 0, -1, 0, 0), sizeof(mix));
            const uint8_t *old = make(0, 3, pan, 0, 0, 0, 0, -1, 0, 0);
            for (int y = f->r0; y < f->r1; y++) {
                for (int x = f->c0; x < f->c1; x++) {
                    memcpy(mix + ((size_t)y * s_gx + x) * 4u, old + ((size_t)y * s_gx + x) * 4u, 4);
                }
            }
            push(mix, j == 0 ? ICO_CUTW_WHY_CUT : ICO_CUTW_WHY_NONE, 0);
            continue;
        }
        push(on ? make(1, j, pan, f->c0, f->c1, f->r0, f->r1, f->r, f->g, f->b)
                : make(1, j, pan, 0, 0, 0, 0, -1, 0, 0),
             j == 0 ? ICO_CUTW_WHY_CUT : ICO_CUTW_WHY_NONE, 0);
    }
    CHECK(s_closed == 1 && s_last.closed == ICO_CUTW_FULL && s_last.pictures == ICO_CUTW_PICS &&
              s_last.before == 1,
          "the window closes full with %d pictures and the one before (closed %d, close %d, %d "
          "pictures, before %d)",
          ICO_CUTW_PICS, s_closed, s_last.closed, s_last.pictures, s_last.before);
    return s_last;
}

static void testFires(void)
{
    /* the right side bright for the cut's first two pictures */
    const Fault bright = {0, 2, 26, 35, 0, 16, 255, 0, 255, 0};
    IcoCutWindow w = cutWith(1, &bright);
    CHECK(w.events == 1, "the bright side: %d events (1)", w.events);
    if (w.events == 1) {
        const IcoCutEvent *e = &w.ev[0];
        CHECK(e->kind == ICO_CUTW_SIDE && e->tx0 == 26 && e->tx1 == 35 && e->ty0 == 0 &&
                  e->ty1 == 16 && e->first == 0 && e->pictures == 2,
              "the bright side: kind %d, columns %d-%d, rows %d-%d, from %d, %d pictures", e->kind,
              e->tx0, e->tx1, e->ty0, e->ty1, e->first, e->pictures);
        CHECK(e->replay == w.replay && e->lastReplay == w.replay + 1u && e->level >= ICO_CUTW_T,
              "the bright side: replays %u to %u (the cut's %u), level %d", e->replay,
              e->lastReplay, w.replay, e->level);
    }
    CHECK(w.why == ICO_CUTW_WHY_CUT && w.stage == 43 && w.scene == 1 && w.sw == 0 && !w.mixed,
          "the window's cut: why %d, stage %d, scene %d, switch %d, mixed %d", w.why, w.stage,
          w.scene, w.sw, w.mixed);
    /* a side black for one picture, three after the cut, the left third */
    const Fault black = {3, 4, 0, 12, 0, 16, 0, 0, 0, 0};
    w = cutWith(1, &black);
    CHECK(w.events == 1 && w.ev[0].kind == ICO_CUTW_SIDE && w.ev[0].first == 3 &&
              w.ev[0].pictures == 1 && w.ev[0].tx0 == 0 && w.ev[0].tx1 == 12,
          "the black side: %d events, from %d, %d pictures, columns %d-%d", w.events,
          w.events ? w.ev[0].first : -1, w.events ? w.ev[0].pictures : -1,
          w.events ? w.ev[0].tx0 : -1, w.events ? w.ev[0].tx1 : -1);
    /* the right quarter held from the shot before for the cut's own picture */
    const Fault held = {0, 1, 26, 35, 0, 16, 0, 0, 0, 1};
    w = cutWith(0, &held);
    CHECK(w.events == 1 && w.ev[0].kind == ICO_CUTW_STALE && w.ev[0].first == 0 &&
              w.ev[0].pictures == 1 && w.ev[0].tx0 == 26 && w.ev[0].tx1 == 35,
          "the held side: %d events, kind %d, from %d, %d pictures, columns %d-%d", w.events,
          w.events ? w.ev[0].kind : -1, w.events ? w.ev[0].first : -1,
          w.events ? w.ev[0].pictures : -1, w.events ? w.ev[0].tx0 : -1,
          w.events ? w.ev[0].tx1 : -1);
    /* two faults in one window: both */
    begin();
    for (int i = 0; i < 4; i++) {
        push(make(0, i, 0, 0, 0, 0, 0, -1, 0, 0), ICO_CUTW_WHY_NONE, 0);
    }
    for (int j = 0; j < ICO_CUTW_PICS - 1; j++) {
        const bool a = j == 0, b = j == 5;
        push(a   ? make(1, j, 0, 30, 35, 0, 16, 255, 255, 255)
             : b ? make(1, j, 0, 0, 4, 0, 16, 0, 0, 0)
                 : make(1, j, 0, 0, 0, 0, 0, -1, 0, 0),
             j == 0 ? ICO_CUTW_WHY_FADE : ICO_CUTW_WHY_NONE, 2);
    }
    CHECK(s_closed == 1 && s_last.events == 2 && s_last.ev[0].first == 0 &&
              s_last.ev[0].tx0 == 30 && s_last.ev[1].first == 5 && s_last.ev[1].tx1 == 4 &&
              s_last.why == ICO_CUTW_WHY_FADE && s_last.sw == 2,
          "two faults: %d events (from %d and %d), why %d, switch %d", s_last.events,
          s_last.events > 0 ? s_last.ev[0].first : -1, s_last.events > 1 ? s_last.ev[1].first : -1,
          s_last.why, s_last.sw);
}

static void testSilent(void)
{
    /* the cut alone, panning and still */
    for (int pan = 0; pan <= 2; pan++) {
        const IcoCutWindow w = cutWith(pan, NULL);
        CHECK_A(w.events == 0 && w.whole == 0, "the cut alone (pan %d): %d events, %d whole", pan,
                w.events, w.whole);
    }
    /* a cut that changes the left half alone (the right half the same
       scenery in both shots) */
    begin();
    for (int i = 0; i < 4; i++) {
        push(make(0, i, 0, 0, 0, 0, 0, -1, 0, 0), ICO_CUTW_WHY_NONE, 0);
    }
    for (int j = 0; j < ICO_CUTW_PICS - 1; j++) {
        static uint8_t half[ICO_FLICK_TILES_MAX * 4];
        memcpy(half, make(0, 3, 0, 0, 0, 0, 0, -1, 0, 0), sizeof(half));
        const uint8_t *b = make(1, j, 0, 0, 0, 0, 0, -1, 0, 0);
        for (int y = 0; y < s_gy; y++) {
            memcpy(half + (size_t)y * s_gx * 4u, b + (size_t)y * s_gx * 4u, 17u * 4u);
        }
        push(half, j == 0 ? ICO_CUTW_WHY_CUT : ICO_CUTW_WHY_NONE, 0);
    }
    CHECK_A(s_last.events == 0, "the cut of half the picture: %d events", s_last.events);
    /* a fade in after the cut: the new shot from dark, every picture
       brighter */
    begin();
    for (int i = 0; i < 4; i++) {
        push(make(0, i, 0, 0, 0, 0, 0, -1, 0, 0), ICO_CUTW_WHY_NONE, 0);
    }
    for (int j = 0; j < ICO_CUTW_PICS - 1; j++) {
        static uint8_t fade[ICO_FLICK_TILES_MAX * 4];
        memcpy(fade, make(1, j, 0, 0, 0, 0, 0, -1, 0, 0), sizeof(fade));
        for (int t = 0; t < s_gx * s_gy; t++) {
            for (int k = 0; k < 3; k++) {
                fade[t * 4 + k] = (uint8_t)(fade[t * 4 + k] * (j + 1) / ICO_CUTW_PICS);
            }
        }
        push(fade, j == 0 ? ICO_CUTW_WHY_FADE : ICO_CUTW_WHY_NONE, 0);
    }
    CHECK(s_last.events == 0, "a fade in: %d events", s_last.events);
    /* a thing comes into the right side six pictures after the cut (past
       the run's reach from the cut's own picture) and stays */
    for (int from = 6; from >= 2; from -= 4) {
        begin();
        for (int i = 0; i < 4; i++) {
            push(make(0, i, 0, 0, 0, 0, 0, -1, 0, 0), ICO_CUTW_WHY_NONE, 0);
        }
        for (int j = 0; j < ICO_CUTW_PICS - 1; j++) {
            push(j >= from ? make(1, j, 0, 26, 35, 0, 16, 20, 20, 20)
                           : make(1, j, 0, 0, 0, 0, 0, -1, 0, 0),
                 j == 0 ? ICO_CUTW_WHY_CUT : ICO_CUTW_WHY_NONE, 0);
        }
        if (from == 6) {
            CHECK(s_last.events == 0, "a thing that stays from the cut's picture 6: %d events",
                  s_last.events);
        } else {
            /* what the rule takes wrongly (the doc says so): a thing filling
               a side from within the run's reach of the cut and staying
               makes the cut's first pictures differ from the shot before and
               the shot after; its verdict comes from its picture's check */
            CHECK(s_last.events == 1 && s_last.ev[0].first == 0 && s_last.ev[0].pictures == 2,
                  "a thing that stays from the cut's picture 2: %d events", s_last.events);
        }
    }
    /* a small thing (3 rows) flashing in the right columns for a picture */
    const Fault small = {2, 3, 26, 35, 6, 9, 255, 255, 255, 0};
    IcoCutWindow w = cutWith(0, &small);
    CHECK(w.events == 0, "a small thing: %d events", w.events);
    /* the bright side for 5 pictures: longer than the rule's run */
    const Fault longer = {1, 1 + ICO_CUTW_RUN + 1, 26, 35, 0, 16, 255, 0, 255, 0};
    w = cutWith(0, &longer);
    CHECK(w.events == 0, "a side wrong for %d pictures: %d events", ICO_CUTW_RUN + 1, w.events);
    /* a flash over the whole picture: counted whole, not an event */
    const Fault flash = {2, 3, 0, 35, 0, 16, 255, 255, 255, 0};
    w = cutWith(0, &flash);
    CHECK(w.events == 0 && w.whole == 1, "a flash over the whole picture: %d events, %d whole",
          w.events, w.whole);
}

static void testEdges(void)
{
    /* the level: shot 1's values plus d on the right quarter at one picture
       inside the shot (still: the allowance is ICO_CUTW_NOISE alone) */
    for (int d = ICO_CUTW_T + ICO_CUTW_NOISE - 1; d <= ICO_CUTW_T + ICO_CUTW_NOISE; d++) {
        begin();
        for (int i = 0; i < 4; i++) {
            push(make(0, i, 0, 0, 0, 0, 0, -1, 0, 0), ICO_CUTW_WHY_NONE, 0);
        }
        for (int j = 0; j < ICO_CUTW_PICS - 1; j++) {
            static uint8_t p[ICO_FLICK_TILES_MAX * 4];
            memcpy(p, make(1, j, 0, 0, 0, 0, 0, -1, 0, 0), sizeof(p));
            if (j == 3) {
                for (int y = 0; y < s_gy; y++) {
                    for (int x = 26; x < 35; x++) {
                        p[((size_t)y * s_gx + x) * 4u] =
                            (uint8_t)(p[((size_t)y * s_gx + x) * 4u] + d);
                    }
                }
            }
            push(p, j == 0 ? ICO_CUTW_WHY_CUT : ICO_CUTW_WHY_NONE, 0);
        }
        const int want = d >= ICO_CUTW_T + ICO_CUTW_NOISE ? 1 : 0;
        CHECK(s_last.events == want, "a side %d levels off: %d events (%d)", d, s_last.events,
              want);
    }
    /* the columns: one column is not a side, two are */
    for (int cols = ICO_CUTW_COLS - 1; cols <= ICO_CUTW_COLS; cols++) {
        const Fault f = {2, 3, 35 - cols, 35, 0, 16, 255, 0, 255, 0};
        const IcoCutWindow w = cutWith(0, &f);
        CHECK(w.events == (cols >= ICO_CUTW_COLS ? 1 : 0), "a side of %d columns: %d events", cols,
              w.events);
    }
    /* the rows: half the height is a side, one row less is not */
    for (int rows = s_gy / ICO_CUTW_ROWS - 1; rows <= s_gy / ICO_CUTW_ROWS; rows++) {
        const Fault f = {2, 3, 26, 35, 0, rows, 255, 0, 255, 0};
        const IcoCutWindow w = cutWith(0, &f);
        CHECK(w.events == (rows >= s_gy / ICO_CUTW_ROWS ? 1 : 0), "a side of %d rows: %d events",
              rows, w.events);
    }
    /* the run: ICO_CUTW_RUN pictures is a side, one more is not (above) */
    const Fault four = {1, 1 + ICO_CUTW_RUN, 26, 35, 0, 16, 255, 0, 255, 0};
    IcoCutWindow w = cutWith(0, &four);
    CHECK(w.events == 1 && w.ev[0].pictures == ICO_CUTW_RUN, "a side of %d pictures: %d events",
          ICO_CUTW_RUN, w.events);
    /* the run's last start: P(ICO_CUTW_AFTER) is judged, P(AFTER + 1) is not */
    const Fault last = {ICO_CUTW_AFTER, ICO_CUTW_AFTER + 1, 26, 35, 0, 16, 255, 0, 255, 0};
    w = cutWith(0, &last);
    CHECK(w.events == 1 && w.ev[0].first == ICO_CUTW_AFTER, "a side at the cut's picture %d: %d",
          ICO_CUTW_AFTER, w.events);
    const Fault past = {ICO_CUTW_AFTER + 1, ICO_CUTW_AFTER + 2, 26, 35, 0, 16, 255, 0, 255, 0};
    w = cutWith(0, &past);
    CHECK(w.events == 0, "a side at the cut's picture %d: %d events", ICO_CUTW_AFTER + 1, w.events);
    /* the settled pictures' motion: a pan of 6 levels a picture after the
       cut; the bright side still fires, its motion said */
    const Fault bright = {0, 2, 26, 35, 0, 16, 255, 0, 255, 0};
    w = cutWith(6, &bright);
    CHECK(w.events == 1 && w.ev[0].motion == 6,
          "the bright side over a pan of 6: %d events, "
          "motion %d",
          w.events, w.events ? w.ev[0].motion : -1);
}

static void testWindows(void)
{
    /* the next cut closes an open window; a picture not watched closes one
       and the next window has no picture before */
    begin();
    for (int i = 0; i < 3; i++) {
        push(make(0, i, 0, 0, 0, 0, 0, -1, 0, 0), ICO_CUTW_WHY_NONE, 0);
    }
    push(make(1, 0, 0, 0, 0, 0, 0, -1, 0, 0), ICO_CUTW_WHY_CUT, 0);
    push(make(1, 1, 0, 0, 0, 0, 0, -1, 0, 0), ICO_CUTW_WHY_NONE, 0);
    CHECK(s_closed == 0, "an open window is not closed early (%d)", s_closed);
    push(make(0, 0, 0, 0, 0, 0, 0, -1, 0, 0), ICO_CUTW_WHY_STAGE, 1);
    CHECK(s_closed == 1 && s_last.closed == ICO_CUTW_NEXT && s_last.pictures == 3 &&
              s_last.before == 1,
          "the next cut: closed %d, close %d, %d pictures (3), before %d", s_closed, s_last.closed,
          s_last.pictures, s_last.before);
    IcoCutWindow w;
    CHECK(ico_cutw_break(&s_w, &w) == 1 && w.closed == ICO_CUTW_GAP && w.pictures == 2 &&
              w.why == ICO_CUTW_WHY_STAGE && w.sw == 1,
          "a picture not watched: close %d, %d pictures, why %d, switch %d", w.closed, w.pictures,
          w.why, w.sw);
    CHECK(ico_cutw_break(&s_w, &w) == 0, "nothing open: no window");
    s_closed = 0;
    push(make(1, 0, 0, 0, 0, 0, 0, -1, 0, 0), ICO_CUTW_WHY_TEST, 3);
    for (int j = 1; j < ICO_CUTW_PICS; j++) {
        push(make(1, j, 0, 0, 0, 0, 0, -1, 0, 0), ICO_CUTW_WHY_NONE, j == 5 ? 4 : 3);
    }
    CHECK(s_closed == 1 && s_last.before == 0 && s_last.pictures == ICO_CUTW_PICS &&
              s_last.mixed == 1 && s_last.events == 0,
          "after a gap: before %d, %d pictures, mixed %d, %d events", s_last.before,
          s_last.pictures, s_last.mixed, s_last.events);
    /* the counts by switch: the mixed window apart */
    IcoCutCounts k;
    memset(&k, 0, sizeof(k));
    ico_cutw_count(&k, &s_last);
    CHECK(k.windows == 1 && k.mixed == 1 && k.swWindows[3] == 0 && k.cuts[ICO_CUTW_WHY_TEST] == 1 &&
              k.closed[ICO_CUTW_FULL] == 1,
          "the mixed window's counts");
    const Fault bright = {0, 2, 26, 35, 0, 16, 255, 0, 255, 0};
    const IcoCutWindow f = cutWith(0, &bright);
    ico_cutw_count(&k, &f);
    CHECK(k.windows == 2 && k.swWindows[0] == 1 && k.swEvents[0] == 1 && k.events == 1 &&
              k.side == 1 && k.stale == 0,
          "the fault's window counted under switch 0");
    static const char *const names[ICO_CUTW_SWITCHES] = {"none", "a", "b", "c", "d"};
    char text[1024];
    (void)ico_cutw_tally_text(text, sizeof(text), &k, names);
    CHECK(strcmp(text, "by the switch in force: none 1 cut 1 event, a 0 cuts 0 events, b 0 cuts "
                       "0 events, c 0 cuts 0 events, d 0 cuts 0 events; 1 cut with another "
                       "switch inside") == 0,
          "the tally's words: %s", text);
    /* the counts' difference and words */
    IcoCutCounts zero, d;
    memset(&zero, 0, sizeof(zero));
    ico_cutw_counts_diff(&k, &zero, &d);
    CHECK(memcmp(&d, &k, sizeof(d)) == 0, "the difference from nothing is the counts");
    ico_cutw_counts_diff(&k, &k, &d);
    CHECK(d.windows == 0 && d.swWindows[0] == 0 && d.mixed == 0, "the difference from itself");
    (void)ico_cutw_counts_text(text, sizeof(text), &k, names);
    CHECK(strstr(text, "2 cuts (1 by the frame's cut snap, 0 by its fade snap, 0 by a stage "
                       "change, 1 by the tests' cut; 2 watched to the window's end, 0 to the "
                       "next cut, 0 to a picture not watched), 1 event (1 side differing from "
                       "the pictures before and after it, 0 held from the picture before the "
                       "cut), 0 whole-picture runs; ") == text &&
              strstr(text, "; by the switch in force: none 1 cut 1 event,") != NULL,
          "the counts' words: %s", text);
}

static void testText(void)
{
    const Fault bright = {0, 2, 26, 35, 0, 16, 255, 0, 255, 0};
    const IcoCutWindow w = cutWith(1, &bright);
    char text[2048];
    const int n = ico_cutw_window_text(text, sizeof(text), 3, &w, "none", s_gx, s_gy, W, H);
    CHECK(n > 0 && (size_t)n < sizeof(text), "the window's words fit (%d)", n);
    CHECK(strstr(text, "cut 3: frame ") == text, "the window's words begin: %s", text);
    CHECK(strstr(text, "; the frame's cut snap), 12 pictures watched from the picture before it "
                       "(to the window's end), under none: a side differing from the pictures "
                       "before and after it: tile columns 26-34 of 35 (pixels 1756-2364 of "
                       "2364), rows 0-15 of 16, 2 pictures from the cut's own") != NULL,
          "the window's words: %s", text);
    IcoCutWindow none = w;
    none.events = 0;
    none.whole = 1;
    (void)ico_cutw_window_text(text, sizeof(text), 4, &none, "x", s_gx, s_gy, W, H);
    CHECK(strstr(text, " no side of the picture wrong; 1 run over the whole picture") != NULL,
          "the quiet window's words: %s", text);
    CHECK(strcmp(ico_cutw_why_words(ICO_CUTW_WHY_STAGE), "a stage change") == 0, "why's words");
}

/* a keep frame's run and the report's file */
static void testKeepAndFile(void)
{
    static IcoCutTiles tiles;
    memset(&tiles, 0, sizeof(tiles));
    begin();
    s_w.tilesOut = &tiles;
    for (int i = 0; i < 4; i++) {
        push(make(0, i, 0, 0, 0, 0, 0, -1, 0, 0), ICO_CUTW_WHY_NONE, 0);
    }
    for (int j = 0; j < ICO_CUTW_PICS - 1; j++) {
        s_keepNext = j < 2; /* the cut's first two pictures keep frames' */
        push(j < 2 ? make(1, j, 0, 0, 23, 0, 16, 0, 0, 0) : make(1, j, 0, 0, 0, 0, 0, -1, 0, 0),
             j == 0 ? ICO_CUTW_WHY_STAGE : ICO_CUTW_WHY_NONE, 0);
    }
    s_keepNext = 0;
    CHECK(s_closed == 1 && s_last.events == 1 && s_last.ev[0].keep == 2 &&
              s_last.ev[0].pictures == 2 && ico_cutw_event_on_keep(&s_last.ev[0]),
          "a side on two keep frames: %d events, keep %d", s_last.events,
          s_last.events ? s_last.ev[0].keep : -1);
    IcoCutCounts k;
    memset(&k, 0, sizeof(k));
    ico_cutw_count(&k, &s_last);
    CHECK(k.events == 1 && k.keepEvents == 1, "counted on keep frames: %llu",
          (unsigned long long)k.keepEvents);
    char text[2048];
    (void)ico_cutw_window_text(text, sizeof(text), 9, &s_last, "none", s_gx, s_gy, W, H);
    CHECK(strstr(text, ", on keep frames alone (lists 11 and 12 drawn over the held picture") !=
              NULL,
          "the keep event's words: %s", text);
    /* its tiles left for the file at the close; written and read back */
    CHECK(tiles.valid && tiles.pictures == ICO_CUTW_PICS && tiles.before == 1 &&
              tiles.keep[1] == 1 && tiles.keep[3] == 0 && tiles.v[1][0][0] == 0,
          "the window's tiles kept: valid %d, %d pictures", tiles.valid, tiles.pictures);
    FILE *fp = tmpfile();
    CHECK(fp != NULL, "a scratch file");
    if (fp != NULL) {
        CHECK(ico_cutw_tiles_write(fp, 9, &s_last, &tiles) == 0, "the file written");
        rewind(fp);
        static char line[ICO_FLICK_TILES_MAX * 6 + 256];
        int pics = 0, heads = 0, events = 0;
        size_t hexLen = 0;
        while (fgets(line, sizeof(line), fp) != NULL) {
            heads += strcmp(line, "ico cut watch tiles 1\n") == 0;
            static const char ev0[] = "event 0 kind 0 columns 0 23 rows 0 16 first 0 pictures 2 ";
            events += strncmp(line, ev0, sizeof(ev0) - 1u) == 0;
            if (strncmp(line, "pic ", 4) == 0) {
                pics++;
                const char *h = strrchr(line, ' ');
                hexLen = h != NULL ? strlen(h + 1) - 1 : 0; /* less the newline */
            }
        }
        fclose(fp);
        CHECK(heads == 1 && events == 1 && pics == ICO_CUTW_PICS &&
                  hexLen == (size_t)s_gx * (size_t)s_gy * 6u,
              "the file read back: %d heads, %d events, %d pictures, %zu hex digits", heads, events,
              pics, hexLen);
    }
}

int main(void)
{
    testFires();
    testSilent();
    testEdges();
    testWindows();
    testText();
    testKeepAndFile();
#ifdef ICO_CUTW_MUTANT_NO_AFTER
    /* the mutant: the checks the settled picture decides must fail */
    if (s_failA == 0) {
        fprintf(stderr, "cut_watch_mutant: the rule without the settled picture passed every "
                        "check of it: the tests do not catch it\n");
        return 1;
    }
    printf("cut_watch_mutant: the rule without the settled picture fails %d of its checks (%d "
           "others)\n",
           s_failA, s_fail);
    return 0;
#else
    if (s_fail || s_failA) {
        fprintf(stderr, "cut_watch_test: %d failed\n", s_fail + s_failA);
        return 1;
    }
    printf("cut_watch_test: every check passed\n");
    return 0;
#endif
}
