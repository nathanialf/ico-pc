/*
 * port/platform/test/start_screen_test.c
 *
 * The start-up screen's state and layout (start_screen.h), on the CPU:
 *   maths     one start's segments (shaders, self-tests, pipelines) by
 *             their weights: the fraction never moves backwards at any
 *             step, is 1 only after the last segment ends; a segment whose
 *             total is not known moves the bar by its weight only, at its
 *             end; a lazy start's pipelines skipped (the bar re-based
 *             forward); OpenGL's shaders begun with no plan for them (the
 *             first segment: joins at 0); Android's data phases and the
 *             first start's weight (no step back at the re-base); a total
 *             that changes mid-segment and a count past its total (each
 *             step still a step forward, never the segment's end)
 *   moving    the bar never stops while a segment works (one pixel of a
 *             2432 px bar each fake second at least, short of the
 *             segment's end): rc3's OpenGL ES starts on the Pixel 4 XL, a
 *             pipeline set counted in its first 0.1 s with its segment
 *             open 12 s more, and a compile start (140 shaders of 134
 *             planned, 73 s) weighted by a cached one's 0.59 s; a segment
 *             with no count 20 s past its weight
 *   record    the weights from a stored record of the same graphics API,
 *             the defaults for another API or no record; a recorded time
 *             under START_WEIGHT_MIN_MS counted as it; the record written
 *             back (a first start's data time not kept, the previous one
 *             kept), formatted and parsed again; a broken line refused;
 *             an older file (no checks, no cold times) read; a cold
 *             cache's time kept apart from the cached one's and each
 *             start weighted by its own case
 *   drawn     either drawer's draw: the first draw's time kept once, the
 *             draw hook told at each (the window's pace counts both)
 *   layout    4:3 (640x480), 16:9 (1920x1080), 20:9 (2400x1080), a portrait
 *             20:9 surface (1080x2400) and 20:9 with a camera-cut inset and
 *             a bottom bar inset: the bar inside the surface and the safe
 *             area, at least 78 % of the surface width (80 % where the safe
 *             area allows), thin (2 px .. 1 % of the smaller side), in the
 *             lower part; the centre box centred in the safe area; the
 *             symbol box inside the safe area's top-right corner with its
 *             hit rectangle around it; the text block between the centre
 *             and the bar; the picture fitted with its aspect kept
 *   rects     the bar's rectangles at 0, a half and 1 (the track and the
 *             fill, no fill at 0, the whole bar at 1); the word's block
 *             letters inside the centre box, over a third of its width; block text of "Changing the
 *             graphics" drawn with no space-only letter missing
 *   picture   offered from another thread's point of view (exchange) and
 *             taken, a second offer replacing an untaken one (no leak under
 *             asan), the generation moving, dropped
 *   listener  shown once at the first draw, hidden once at the close
 *   game next START_EVENT_GAME_NEXT once a screen when every planned
 *             segment before the game's is over: desktop at the pipeline
 *             set's last step (not before), Android at "Starting the game"
 *             (not at the pipelines' or the data's progress), a lazy start
 *             at the self-tests' end after the pipelines' skip; a progress
 *             event at each progress and end; the redraw generation up by
 *             one a request
 *   symbol    the music's speaker (start_symbol_rects): at 4:3, 16:9, 20:9,
 *             portrait and with insets, the On and Off pictures each inside
 *             the symbol box, lit cells differing (On's arcs at the right,
 *             Off's slash at the top left and bottom right), each hit in
 *             the box's centre and corners and the hit rectangle's corners,
 *             missed just outside it and in the screen's middle; the
 *             source (none: not shown), the noted layout, the brightness;
 *             the level bar beside it (StartLayout.volume, .volumeHit,
 *             start_volume_rects: the game's Master volume): one slim bar
 *             left of the symbol's hit rectangle and inside the safe area,
 *             its middle on the symbol's, at least 4 pixels high; an
 *             outline of four rectangles on its edges and a fill inside it
 *             from the left, none at 0, the whole inside at 100 %, growing
 *             with the level, at least 1 pixel above 0; a point along it
 *             picks the nearest of the Master volume's eleven tenths, 0 at
 *             and left of its inner left end, 10 at and right of its inner
 *             right end; the hit rectangle touches the symbol's without
 *             sharing a point with it, a point outside is not in it
 *             (full at a toggle, START_SYMBOL_DIM after
 *             START_SYMBOL_BRIGHT_MS and with no toggle)
 *
 * No device, no files.  Run time well under a second.
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "start_screen.h"

static int failures;
#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                 \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

#define MS(x) ((uint64_t)(x) * 1000000ull)

static double s_last;
static int s_back;

/* the fraction, checked against the one before */
static double frac(StartScreen *s)
{
    const double f = start_screen_fraction(s);

    if (f < s_last - 1e-12) {
        s_back++;
    }
    s_last = f;
    return f;
}

static void fresh(void)
{
    s_last = 0.0;
    s_back = 0;
}

static const unsigned k_desktop = (1u << START_SEG_SELFTESTS) | (1u << START_SEG_PIPELINES);
static const unsigned k_android = (1u << START_SEG_SELFTESTS) | (1u << START_SEG_PIPELINES) |
                                  (1u << START_SEG_DATA) | (1u << START_SEG_GAME);

static void testMaths(void)
{
    StartScreen s;
    double f;
    uint32_t i;

    /* a desktop start on OpenGL: the shaders join at the first segment */
    fresh();
    start_screen_reset(&s, START_MODE_START, k_desktop, NULL, "opengl");
    CHECK(frac(&s) == 0.0);
    start_screen_begin(&s, START_SEG_SHADERS, 50, MS(0));
    CHECK(s.seg[START_SEG_SHADERS].planned);
    for (i = 0; i <= 50; i++) {
        start_screen_progress(&s, START_SEG_SHADERS, i, 50, MS(i * 10));
        (void)frac(&s);
    }
    /* the shaders' share: 4000 of 4000 + 1000 + 2000, the count's
       START_COUNT_SPAN of it while the segment is open */
    f = frac(&s);
    CHECK(fabs(f - START_COUNT_SPAN * 4000.0 / 7000.0) < 1e-9);
    start_screen_begin(&s, START_SEG_SELFTESTS, 2, MS(600));
    CHECK(s.seg[START_SEG_SHADERS].ended);
    CHECK(s.seg[START_SEG_SHADERS].endNs == MS(600));
    start_screen_progress(&s, START_SEG_SELFTESTS, 1, 2, MS(700));
    CHECK(fabs(frac(&s) - (4000.0 + START_COUNT_SPAN * 500.0) / 7000.0) < 1e-9);
    start_screen_progress(&s, START_SEG_SELFTESTS, 2, 2, MS(800));
    start_screen_end(&s, START_SEG_SELFTESTS, MS(800));
    for (i = 0; i <= 400; i += 7) {
        start_screen_progress(&s, START_SEG_PIPELINES, i, 400, MS(900 + i));
        f = frac(&s);
        CHECK(f < 1.0);
    }
    start_screen_progress(&s, START_SEG_PIPELINES, 400, 400, MS(1400));
    CHECK(frac(&s) < 1.0); /* not ended yet */
    start_screen_end(&s, START_SEG_PIPELINES, MS(1400));
    CHECK(frac(&s) == 1.0);
    CHECK(s_back == 0);

    /* a lazy start: the pipelines skipped moves the bar forward */
    fresh();
    start_screen_reset(&s, START_MODE_START, k_desktop, NULL, "vulkan");
    start_screen_begin(&s, START_SEG_SELFTESTS, 2, MS(0));
    start_screen_progress(&s, START_SEG_SELFTESTS, 1, 2, MS(10));
    f = frac(&s);
    CHECK(fabs(f - START_COUNT_SPAN * 500.0 / 3000.0) < 1e-9);
    start_screen_skip(&s, START_SEG_PIPELINES);
    CHECK(fabs(frac(&s) - f) < 1e-12); /* re-based on what is shown */
    start_screen_progress(&s, START_SEG_SELFTESTS, 2, 2, MS(20));
    CHECK(frac(&s) > f);
    start_screen_end(&s, START_SEG_SELFTESTS, MS(20));
    CHECK(frac(&s) == 1.0);
    CHECK(s_back == 0);

    /* Android: the data and game segments with no counts, then a first
       start's phases */
    fresh();
    start_screen_reset(&s, START_MODE_START, k_android, NULL, "vulkan");
    start_screen_begin(&s, START_SEG_SELFTESTS, 2, MS(0));
    start_screen_end(&s, START_SEG_SELFTESTS, MS(100));
    start_screen_begin(&s, START_SEG_PIPELINES, 10, MS(100));
    start_screen_progress(&s, START_SEG_PIPELINES, 10, 10, MS(200));
    start_screen_begin(&s, START_SEG_DATA, 0, MS(300));
    f = frac(&s);
    /* no count and no clock: no movement inside it */
    CHECK(fabs(frac(&s) - f) < 1e-12);
    start_screen_data_phase(&s, START_DATA_COPY, 0, MS(400));
    CHECK(s.seg[START_SEG_DATA].firstRun);
    CHECK(s.seg[START_SEG_DATA].weight == START_WEIGHT_FIRST_RUN_DATA_MS);
    CHECK(fabs(frac(&s) - f) < 1e-12); /* the re-base keeps what is shown */
    for (i = 0; i <= 100; i += 10) {
        start_screen_data_phase(&s, START_DATA_COPY, (int)i, MS(500 + i));
        (void)frac(&s);
    }
    start_screen_data_phase(&s, START_DATA_HASH, 50, MS(700));
    start_screen_data_phase(&s, START_DATA_EXTRACT, 100, MS(800));
    start_screen_data_phase(&s, START_DATA_FINISH, -1, MS(900));
    f = frac(&s);
    CHECK(f > 0.8 && f < 1.0);
    start_screen_begin(&s, START_SEG_GAME, 0, MS(1000));
    CHECK(s.seg[START_SEG_DATA].ended);
    CHECK(frac(&s) < 1.0);
    start_screen_finish(&s, MS(2000));
    CHECK(frac(&s) == 1.0);
    CHECK(s.seg[START_SEG_GAME].endNs == MS(2000));
    CHECK(s_back == 0);

    /* a total that grows mid-segment: re-based at the count before the
       step (what is shown stays, the rest shared out from there), so the
       step still moves the bar and it never waits for the count */
    fresh();
    start_screen_reset(&s, START_MODE_CHANGE, 1u << START_SEG_PIPELINES, NULL, "vulkan");
    start_screen_progress(&s, START_SEG_PIPELINES, 5, 10, MS(0));
    CHECK(fabs(frac(&s) - START_COUNT_SPAN * 0.5) < 1e-9);
    start_screen_progress(&s, START_SEG_PIPELINES, 6, 20, MS(10));
    f = START_COUNT_SPAN * 0.5 + (1.0 - START_COUNT_SPAN * 0.5) * START_COUNT_SPAN * (1.0 / 20.0) /
                                     (1.0 - START_COUNT_SPAN * 5.0 / 20.0);
    CHECK(fabs(frac(&s) - f) < 1e-9);
    start_screen_progress(&s, START_SEG_PIPELINES, 15, 20, MS(20));
    f = START_COUNT_SPAN * 0.5 + (1.0 - START_COUNT_SPAN * 0.5) * START_COUNT_SPAN * (10.0 / 20.0) /
                                     (1.0 - START_COUNT_SPAN * 5.0 / 20.0);
    CHECK(fabs(frac(&s) - f) < 1e-9);
    /* a count past its plan: the plan one more than the count, each step
       still a step forward, never the segment's end */
    start_screen_progress(&s, START_SEG_PIPELINES, 20, 20, MS(30));
    f = frac(&s);
    start_screen_progress(&s, START_SEG_PIPELINES, 21, 20, MS(40));
    CHECK(frac(&s) > f && frac(&s) < 1.0);
    f = frac(&s);
    start_screen_progress(&s, START_SEG_PIPELINES, 22, 20, MS(50));
    CHECK(frac(&s) > f && frac(&s) < 1.0);
    CHECK(s_back == 0);

    /* an unknown total counts by weight only, at the end */
    fresh();
    start_screen_reset(&s, START_MODE_START, k_desktop, NULL, "vulkan");
    start_screen_begin(&s, START_SEG_SELFTESTS, 0, MS(0));
    start_screen_progress(&s, START_SEG_SELFTESTS, 1, 0, MS(1));
    CHECK(frac(&s) == 0.0);
    start_screen_end(&s, START_SEG_SELFTESTS, MS(2));
    CHECK(fabs(frac(&s) - 1000.0 / 3000.0) < 1e-9);
}

static void testRecord(void)
{
    StartScreen s;
    StartRecord rec, back, next;
    char line[256];
    int i;

    memset(&rec, 0, sizeof(rec));
    rec.valid = 1;
    snprintf(rec.backend, sizeof(rec.backend), "opengl");
    for (i = 0; i < START_SEG_COUNT; i++) {
        rec.ms[i] = rec.coldMs[i] = -1.0;
    }
    rec.ms[START_SEG_SHADERS] = 2000.0;
    rec.ms[START_SEG_SELFTESTS] = 40.0; /* under the floor */
    rec.ms[START_SEG_PIPELINES] = 6000.0;
    rec.ms[START_SEG_DATA] = -1.0;
    rec.ms[START_SEG_GAME] = 900.0;

    start_screen_reset(&s, START_MODE_START, k_desktop, &rec, "opengl");
    CHECK(s.fromRecord);
    CHECK(s.seg[START_SEG_SHADERS].weight == 2000.0);
    CHECK(s.seg[START_SEG_SELFTESTS].weight == START_WEIGHT_MIN_MS);
    CHECK(s.seg[START_SEG_PIPELINES].weight == 6000.0);
    CHECK(s.seg[START_SEG_DATA].weight == START_WEIGHT_DATA_MS);
    CHECK(s.seg[START_SEG_GAME].weight == 900.0);
    /* another API: the defaults */
    start_screen_reset(&s, START_MODE_START, k_desktop, &rec, "vulkan");
    CHECK(!s.fromRecord);
    CHECK(s.seg[START_SEG_PIPELINES].weight == START_WEIGHT_PIPELINES_MS);
    start_screen_reset(&s, START_MODE_START, k_desktop, NULL, "opengl");
    CHECK(!s.fromRecord && s.seg[START_SEG_SHADERS].weight == START_WEIGHT_SHADERS_MS);

    /* formatted and parsed back */
    start_record_format(&rec, line, sizeof(line));
    CHECK(strncmp(line, "start-times 1 backend=opengl shaders=2000 selftests=40 ", 55) == 0);
    CHECK(start_record_parse(line, &back));
    CHECK(strcmp(back.backend, "opengl") == 0);
    CHECK(back.ms[START_SEG_SHADERS] == 2000.0 && back.ms[START_SEG_DATA] == -1.0 &&
          back.ms[START_SEG_GAME] == 900.0);
    CHECK(!start_record_parse("start-times 2 backend=opengl shaders=1", &back));
    CHECK(!start_record_parse("garbage", &back));
    CHECK(!start_record_parse("start-times 1 shaders=1", &back));

    /* this start's times written back: a first start's data time not kept */
    start_screen_reset(&s, START_MODE_START, k_android, &rec, "opengl");
    rec.ms[START_SEG_DATA] = 300.0;
    start_screen_begin(&s, START_SEG_SELFTESTS, 2, MS(0));
    start_screen_begin(&s, START_SEG_PIPELINES, 4, MS(250));
    start_screen_begin(&s, START_SEG_DATA, 0, MS(1250));
    start_screen_data_phase(&s, START_DATA_COPY, 10, MS(1300));
    start_screen_begin(&s, START_SEG_GAME, 0, MS(90000));
    start_screen_finish(&s, MS(91000));
    start_screen_record(&s, &rec, "opengl", &next);
    CHECK(next.valid);
    CHECK(next.ms[START_SEG_SHADERS] == 2000.0); /* not run: the previous */
    CHECK(fabs(next.ms[START_SEG_SELFTESTS] - 250.0) < 1e-6);
    CHECK(fabs(next.ms[START_SEG_PIPELINES] - 1000.0) < 1e-6);
    CHECK(next.ms[START_SEG_DATA] == 300.0); /* the first start's not kept */
    CHECK(fabs(next.ms[START_SEG_GAME] - 1000.0) < 1e-6);
    start_screen_times_text(&s, line, sizeof(line));
    CHECK(strstr(line, "selftests 0.25 s (weight") != NULL);
    CHECK(strstr(line, "first start") != NULL);
    CHECK(strstr(line, "shaders not run") != NULL);
    /* another API's previous record: nothing of it kept */
    start_screen_record(&s, &rec, "vulkan", &next);
    CHECK(next.ms[START_SEG_SHADERS] == -1.0 && next.ms[START_SEG_DATA] == -1.0);

    /* an older file (no checks, no cold times): read, the rest default */
    CHECK(start_record_parse("start-times 1 backend=opengles shaders=590 selftests=1140 "
                             "pipelines=5090 data=-1 game=1360",
                             &back));
    CHECK(back.ms[START_SEG_SHADERS] == 590.0 && back.ms[START_SEG_PIPELINES] == 5090.0);
    CHECK(back.ms[START_SEG_CHECKS] == -1.0 && back.ms[START_SEG_GAME] == 1360.0);
    CHECK(back.coldMs[START_SEG_SHADERS] == -1.0 && back.coldMs[START_SEG_PIPELINES] == -1.0);
    start_screen_reset(&s, START_MODE_START, k_desktop, &back, "opengles");
    CHECK(s.seg[START_SEG_SHADERS].weight == 590.0);
    CHECK(s.seg[START_SEG_CHECKS].weight == START_WEIGHT_CHECKS_MS);
    /* a compile start (the program cache empty) is weighted by the
       compiled shaders' time, never by the cached start's */
    start_screen_set_cold(&s, START_SEG_SHADERS, 1);
    CHECK(s.seg[START_SEG_SHADERS].weight == START_WEIGHT_SHADERS_COLD_MS);
    start_screen_begin(&s, START_SEG_SHADERS, 134, MS(0));
    start_screen_progress(&s, START_SEG_SHADERS, 134, 134, MS(73000));
    start_screen_end(&s, START_SEG_SHADERS, MS(73100));
    start_screen_begin(&s, START_SEG_SELFTESTS, 2, MS(73100));
    start_screen_finish(&s, MS(74000));
    start_screen_times_text(&s, line, sizeof(line));
    CHECK(strstr(line, "shaders 73.10 s (weight 30.00 s, cache empty)") != NULL);
    start_screen_record(&s, &back, "opengles", &next);
    CHECK(fabs(next.coldMs[START_SEG_SHADERS] - 73100.0) < 1e-6);
    CHECK(next.ms[START_SEG_SHADERS] == 590.0); /* the cached time kept apart */
    start_record_format(&next, line, sizeof(line));
    CHECK(strstr(line, " shaders=590 ") != NULL && strstr(line, " checks=") != NULL);
    CHECK(strstr(line, " shaders_cold=73100") != NULL);
    CHECK(start_record_parse(line, &back));
    CHECK(back.ms[START_SEG_SHADERS] == 590.0 && back.coldMs[START_SEG_SHADERS] == 73100.0);
    /* the next start: cached, then cold, each its own weight */
    start_screen_reset(&s, START_MODE_START, k_desktop, &back, "opengles");
    start_screen_set_cold(&s, START_SEG_SHADERS, 0);
    CHECK(s.seg[START_SEG_SHADERS].weight == 590.0);
    start_screen_set_cold(&s, START_SEG_SHADERS, 1);
    CHECK(s.seg[START_SEG_SHADERS].weight == 73100.0);
    /* a segment with no cold case keeps its weight */
    start_screen_set_cold(&s, START_SEG_SELFTESTS, 1);
    CHECK(s.seg[START_SEG_SELFTESTS].weight == 900.0 && !s.seg[START_SEG_SELFTESTS].cold);
}

static int inside(StartRectI a, StartRectI b) /* a inside b */
{
    return a.x >= b.x && a.y >= b.y && a.x + a.w <= b.x + b.w && a.y + a.h <= b.y + b.h;
}

static void checkLayout(int w, int h, const StartInsets *in)
{
    StartLayout L;
    StartRectI surf = {0, 0, w, h};
    const int small = w < h ? w : h;
    StartRect r[64];
    int n, i;

    start_screen_layout(w, h, in, &L);
    CHECK(inside(L.safe, surf));
    CHECK(inside(L.bar, L.safe));
    CHECK(L.bar.w >= (int)(0.78 * w) || L.bar.w == L.safe.w - 2 * START_BAR_SIDE_MIN_PX);
    CHECK(L.bar.w <= (int)(0.80 * w + 0.5));
    CHECK(L.bar.h >= START_BAR_MIN_PX && L.bar.h <= (small / 100 > 2 ? small / 100 : 2));
    CHECK(L.bar.y > L.safe.y + L.safe.h / 2); /* the lower part */
    /* centred in the safe area (to a pixel) */
    CHECK(abs((L.bar.x + L.bar.w / 2) - (L.safe.x + L.safe.w / 2)) <= 1);
    CHECK(abs((L.centre.x + L.centre.w / 2) - (L.safe.x + L.safe.w / 2)) <= 1);
    CHECK(abs((L.centre.y + L.centre.h / 2) - (L.safe.y + L.safe.h / 2)) <= 1);
    CHECK(inside(L.centre, L.safe));
    CHECK(inside(L.symbol, L.safe));
    CHECK(L.symbol.x + L.symbol.w > L.safe.x + L.safe.w * 3 / 4 &&
          L.symbol.y < L.safe.y + L.safe.h / 4);
    CHECK(inside(L.symbol, L.symbolHit) && inside(L.symbolHit, surf));
    CHECK(L.text.y >= L.centre.y + L.centre.h && L.text.y + L.text.h <= L.bar.y);
    CHECK(start_screen_line_box(&L, 0).h == L.linePx);
    CHECK(inside(L.title, L.safe));
    /* the bar at 0, a half, 1 */
    n = start_screen_rects(&L, 0.0, r, 4);
    CHECK(n == 1 && r[0].colour == START_COL_TRACK && r[0].r.w == L.bar.w);
    n = start_screen_rects(&L, 0.5, r, 4);
    CHECK(n == 2 && r[1].colour == START_COL_FILL && abs(r[1].r.w - L.bar.w / 2) <= 1 &&
          r[1].r.x == L.bar.x && r[1].r.y == L.bar.y && r[1].r.h == L.bar.h);
    n = start_screen_rects(&L, 1.0, r, 4);
    CHECK(n == 2 && r[1].r.w == L.bar.w);
    /* the word inside the centre box, wider than half of it */
    n = start_screen_word_rects(&L, r, 64);
    CHECK(n > 10);
    {
        int x0 = 1 << 30, x1 = -1;
        for (i = 0; i < n; i++) {
            CHECK(inside(r[i].r, L.centre));
            CHECK(r[i].colour == START_COL_WORD);
            x0 = r[i].r.x < x0 ? r[i].r.x : x0;
            x1 = r[i].r.x + r[i].r.w > x1 ? r[i].r.x + r[i].r.w : x1;
        }
        CHECK(x1 - x0 > L.centre.w / 3);
    }
    /* a wide picture and a tall one, aspect kept, centred */
    {
        const StartRectI p = start_screen_picture_rect(&L, 400, 100);
        const StartRectI q = start_screen_picture_rect(&L, 100, 400);
        CHECK(inside(p, L.centre) && inside(q, L.centre));
        CHECK(abs(p.w - 4 * p.h) <= 4 && abs(q.h - 4 * q.w) <= 4);
        CHECK(p.w == L.centre.w || p.h == L.centre.h);
    }
}

static void testLayout(void)
{
    const StartInsets cut = {120, 0, 0, 48}; /* a camera cut at the left, a bar below */
    const StartInsets top = {0, 90, 0, 60};

    checkLayout(640, 480, NULL);
    checkLayout(1920, 1080, NULL);
    checkLayout(2400, 1080, NULL);
    checkLayout(1080, 2400, &top);
    checkLayout(2400, 1080, &cut);
    {
        StartLayout L;
        start_screen_layout(2400, 1080, &cut, &L);
        CHECK(L.bar.y + L.bar.h <= 1080 - 48);
        CHECK(L.bar.x >= 120);
        start_screen_layout(1920, 1080, NULL, &L);
        CHECK(L.bar.w == 1536 && L.bar.h == 10 && L.bar.x == 192);
    }
}

static void testBlockText(void)
{
    StartRect r[600];
    const int n =
        start_screen_block_rects("Changing the graphics", 320, 100, 2, START_COL_TEXT, r, 600);
    int i, letters = 0, x = -1;

    CHECK(n > 40 && n < 600);
    /* every letter but the spaces lit: count the distinct letter columns */
    for (i = 0; i < n; i++) {
        const int col = (r[i].r.x - (320 - (21 * 12 - 2) / 2)) / 12;
        if (col != x) {
            x = col;
            letters++;
        }
    }
    CHECK(letters >= 15);
    CHECK(start_screen_block_px(12) == 1 && start_screen_block_px(48) == 4);
}

static void testPicture(void)
{
    uint32_t g0 = 0, g1 = 0, g2 = 0;
    StartPicture *a = malloc(sizeof(*a)), *b = malloc(sizeof(*b));
    const StartPicture *p;

    CHECK(start_screen_picture(&g0) == NULL);
    a->w = 2;
    a->h = 1;
    a->rgba = calloc(8, 1);
    b->w = 4;
    b->h = 2;
    b->rgba = calloc(32, 1);
    start_screen_offer_picture(a);
    start_screen_offer_picture(b); /* a freed untaken */
    p = start_screen_picture(&g1);
    CHECK(p != NULL && p->w == 4 && p->h == 2 && g1 != g0);
    CHECK(start_screen_picture(&g2) == p && g2 == g1);
    start_screen_drop_picture();
    CHECK(start_screen_picture(&g2) == NULL && g2 != g1);
}

static int s_events[5];

static void listener(int event, int mode, void *user)
{
    (void)mode;
    (void)user;
    if (event >= 1 && event <= 4) {
        s_events[event]++;
    }
}

static void testListener(void)
{
    StartScreen *s = start_screen_main();

    start_screen_reset(s, START_MODE_START, k_desktop, NULL, "vulkan");
    start_screen_set_listener(listener, NULL);
    start_screen_note_hidden(s); /* never drawn: no event */
    CHECK(s_events[START_EVENT_HIDDEN] == 0);
    start_screen_note_drawn(s);
    start_screen_note_drawn(s);
    CHECK(s_events[START_EVENT_SHOWN] == 1);
    start_screen_note_hidden(s);
    start_screen_note_hidden(s);
    CHECK(s_events[START_EVENT_HIDDEN] == 1);
    start_screen_set_listener(NULL, NULL);
    CHECK(start_screen_active() == s);
    start_screen_set_change_open(1);
    CHECK(start_screen_active() == start_screen_change());
    start_screen_set_change_open(0);
}

/* the cells of the symbol's 16 x 16 grid a picture lights (bit y * 16 + x) */
static void symbolCells(const StartRectI *box, int on, unsigned char cells[256])
{
    StartRect r[32];
    const int n = start_symbol_rects(box, on, r, 32);
    const double cell = box->w / 16.0;

    memset(cells, 0, 256);
    for (int i = 0; i < n; i++) {
        for (int y = 0; y < 16; y++) {
            for (int x = 0; x < 16; x++) {
                const double cx = box->x + (x + 0.5) * cell, cy = box->y + (y + 0.5) * cell;

                if (cx >= r[i].r.x && cx < r[i].r.x + r[i].r.w && cy >= r[i].r.y &&
                    cy < r[i].r.y + r[i].r.h) {
                    cells[y * 16 + x] = 1;
                }
            }
        }
    }
}

static int s_sourceCalls;

static void symbolSource(StartSymbol *out, void *user)
{
    (void)user;
    s_sourceCalls++;
    out->shown = 1;
    out->on = 1;
    out->level = 0.75f;
    out->hasVolume = 1;
    out->volume = 500;
}

static void testSymbol(void)
{
    static const struct {
        int w, h;
        StartInsets in;
    } k[] = {
        {640, 480, {0, 0, 0, 0}},   {1920, 1080, {0, 0, 0, 0}},   {2400, 1080, {0, 0, 0, 0}},
        {1080, 2400, {0, 0, 0, 0}}, {2400, 1080, {96, 0, 0, 48}}, {320, 240, {0, 0, 0, 0}},
    };

    StartSymbol sym;
    StartLayout L, got;

    for (size_t c = 0; c < sizeof(k) / sizeof(k[0]); c++) {
        unsigned char onCells[256], offCells[256];
        int differ = 0, n;
        StartRect r[32];

        start_screen_layout(k[c].w, k[c].h, &k[c].in, &L);
        const StartRectI *b = &L.symbol, *h = &L.symbolHit;
        CHECK(b->w == b->h && b->w >= START_SYMBOL_MIN_PX);
        for (int on = 0; on < 2; on++) {
            n = start_symbol_rects(b, on, r, 32);
            CHECK(n >= 4 && n < 32);
            for (int i = 0; i < n; i++) {
                CHECK(r[i].colour == START_COL_SYMBOL);
                CHECK(r[i].r.w > 0 && r[i].r.h > 0);
                CHECK(r[i].r.x >= b->x && r[i].r.y >= b->y && r[i].r.x + r[i].r.w <= b->x + b->w &&
                      r[i].r.y + r[i].r.h <= b->y + b->h);
            }
        }
        symbolCells(b, 1, onCells);
        symbolCells(b, 0, offCells);
        for (int i = 0; i < 256; i++) {
            differ += onCells[i] != offCells[i];
        }
        CHECK(differ >= 20);
        CHECK(onCells[8 * 16 + 13] && !offCells[8 * 16 + 13]);   /* the far arc */
        CHECK(!onCells[1 * 16 + 1] && offCells[1 * 16 + 1]);     /* the slash's top */
        CHECK(!onCells[14 * 16 + 14] && offCells[14 * 16 + 14]); /* and its bottom */
        CHECK(onCells[8 * 16 + 3] && offCells[8 * 16 + 3]);      /* the body in both */
        /* the hit rectangle: the box and around it, nothing in the middle */
        CHECK(start_screen_symbol_hit(&L, b->x + b->w / 2.0, b->y + b->h / 2.0));
        CHECK(start_screen_symbol_hit(&L, b->x, b->y));
        CHECK(start_screen_symbol_hit(&L, b->x + b->w - 0.5, b->y + b->h - 0.5));
        CHECK(start_screen_symbol_hit(&L, h->x, h->y));
        CHECK(start_screen_symbol_hit(&L, h->x + h->w - 0.5, h->y + h->h - 0.5));
        CHECK(!start_screen_symbol_hit(&L, h->x - 1.0, h->y + h->h / 2.0));
        CHECK(!start_screen_symbol_hit(&L, h->x + h->w / 2.0, h->y + h->h + 0.5));
        CHECK(!start_screen_symbol_hit(&L, k[c].w / 2.0, k[c].h / 2.0));
        CHECK(h->x >= 0 && h->y >= 0 && h->x + h->w <= k[c].w && h->y + h->h <= k[c].h);
    }

    /* the level bar */
    for (size_t c = 0; c < sizeof(k) / sizeof(k[0]); c++) {
        StartRect r[16];
        StartRectI surf = {0, 0, 0, 0};
        int last = -1;

        surf.w = k[c].w;
        surf.h = k[c].h;
        start_screen_layout(k[c].w, k[c].h, &k[c].in, &L);
        const StartRectI *b = &L.volume, *h = &L.volumeHit, *sh = &L.symbolHit;
        const int t = start_volume_line_px(b);
        const int innerW = b->w - 2 * t, innerH = b->h - 2 * t;

        /* slim, long, its middle on the symbol's */
        CHECK(b->h >= START_VOLUME_MIN_H_PX && b->h * 4 <= L.symbol.h && b->w >= 2 * b->h);
        CHECK(abs((2 * b->y + b->h) - (2 * L.symbol.y + L.symbol.h)) <= 1);
        CHECK(t >= 1 && innerW >= START_VOLUME_STEPS && innerH >= 1);
        CHECK(b->x + b->w <= sh->x && b->x >= L.safe.x);
        CHECK(inside(*b, *h) && inside(*h, surf));
        /* beside the symbol's: touching, no point in both */
        CHECK(h->x + h->w == sh->x && h->y == sh->y && h->h == sh->h);
        CHECK(start_screen_volume_hit(&L, h->x + h->w - 0.5, h->y + 1.0));
        CHECK(!start_screen_symbol_hit(&L, h->x + h->w - 0.5, h->y + 1.0));
        CHECK(!start_screen_volume_hit(&L, sh->x + 0.5, sh->y + 1.0));
        CHECK(!start_screen_volume_hit(&L, h->x - 1.0, h->y + 1.0));
        CHECK(!start_screen_volume_hit(&L, h->x + 1.0, h->y + h->h + 0.5));
        CHECK(!start_screen_volume_hit(&L, k[c].w / 2.0, k[c].h / 2.0));
        CHECK(start_screen_volume_hit(&L, h->x, h->y));
        for (int level = 0; level <= START_VOLUME_FULL; level += 25) {
            const int n = start_volume_rects(b, level, r, 16);

            CHECK(n == (level > 0 ? 5 : 4) && n <= START_VOLUME_RECTS_MAX);
            for (int i = 0; i < n; i++) {
                CHECK(r[i].colour == START_COL_SYMBOL && r[i].r.w > 0 && r[i].r.h > 0);
                CHECK(inside(r[i].r, *b));
            }
            /* the outline: the top and bottom edges whole, the sides between */
            CHECK(r[0].r.x == b->x && r[0].r.y == b->y && r[0].r.w == b->w && r[0].r.h == t);
            CHECK(r[1].r.x == b->x && r[1].r.y == b->y + b->h - t && r[1].r.w == b->w &&
                  r[1].r.h == t);
            CHECK(r[2].r.x == b->x && r[2].r.y == b->y + t && r[2].r.w == t && r[2].r.h == innerH);
            CHECK(r[3].r.x == b->x + b->w - t && r[3].r.y == b->y + t && r[3].r.w == t &&
                  r[3].r.h == innerH);
            if (n == 5) {
                /* the fill: inside the outline from its left, the level's share */
                CHECK(r[4].r.x == b->x + t && r[4].r.y == b->y + t && r[4].r.h == innerH);
                CHECK(r[4].r.w >= 1 && r[4].r.w <= innerW && r[4].r.w >= last);
                CHECK(abs(r[4].r.w * START_VOLUME_FULL - innerW * level) <= START_VOLUME_FULL);
                last = r[4].r.w;
            }
            if (level == START_VOLUME_FULL) {
                CHECK(r[4].r.w == innerW);
            }
        }
        /* each tenth its own length, growing */
        for (int i = 1; i <= START_VOLUME_STEPS; i++) {
            StartRect a[5], z[5];

            (void)start_volume_rects(b, i * 100, a, 5);
            if (i > 1) {
                (void)start_volume_rects(b, (i - 1) * 100, z, 5);
                CHECK(a[4].r.w > z[4].r.w);
            }
        }
        /* a level outside the range is the nearest end's, a short list cut */
        CHECK(start_volume_rects(b, -40, r, 16) == 4 && start_volume_rects(b, 5000, r, 16) == 5);
        CHECK(r[4].r.w == innerW);
        CHECK(start_volume_rects(b, 500, r, 3) == 3);
        /* a point picks the nearest tenth */
        for (int i = 0; i <= START_VOLUME_STEPS; i++) {
            const double x = b->x + t + (double)i * innerW / START_VOLUME_STEPS;
            const double halfStep = (double)innerW / START_VOLUME_STEPS / 2.0;

            CHECK(start_screen_volume_tenth_at(&L, x) == i);
            if (i > 0) {
                CHECK(start_screen_volume_tenth_at(&L, x - halfStep + 0.01) == i);
                CHECK(start_screen_volume_tenth_at(&L, x - halfStep - 0.01) == i - 1);
            }
        }
        CHECK(start_screen_volume_tenth_at(&L, -5000.0) == 0);
        CHECK(start_screen_volume_tenth_at(&L, h->x + 0.5) == 0);
        CHECK(start_screen_volume_tenth_at(&L, 50000.0) == START_VOLUME_STEPS);
    }
    /* the Master volume's tenths (Options > Audio > Volume) */
    CHECK(START_VOLUME_STEPS == 10 && START_VOLUME_FULL == 1000);

    /* the source and the noted layout */
    start_screen_set_symbol_source(NULL, NULL);
    sym.shown = 7;
    start_screen_symbol(&sym);
    CHECK(sym.shown == 0 && sym.on == 0 && sym.level == 0.0f && sym.hasVolume == 0 &&
          sym.volume == 0);
    start_screen_set_symbol_source(symbolSource, NULL);
    start_screen_symbol(&sym);
    CHECK(s_sourceCalls == 1 && sym.shown == 1 && sym.on == 1 && sym.level == 0.75f &&
          sym.hasVolume == 1 && sym.volume == 500);
    start_screen_set_symbol_source(NULL, NULL);
    start_screen_layout(1920, 1080, NULL, &L);
    start_screen_note_layout(&L);
    CHECK(start_screen_noted_layout(&got) == 1);
    CHECK(got.symbolHit.x == L.symbolHit.x && got.symbolHit.w == L.symbolHit.w &&
          got.surfaceW == 1920);

    /* the brightness after a toggle */
    CHECK(fabsf(start_screen_symbol_level(0.0) - 1.0f) < 1e-6f);
    CHECK(fabsf(start_screen_symbol_level(-1.0) - (float)START_SYMBOL_DIM) < 1e-6f);
    CHECK(fabsf(start_screen_symbol_level(START_SYMBOL_BRIGHT_MS) - (float)START_SYMBOL_DIM) <
          1e-6f);
    CHECK(start_screen_symbol_level(START_SYMBOL_BRIGHT_MS / 2) > (float)START_SYMBOL_DIM &&
          start_screen_symbol_level(START_SYMBOL_BRIGHT_MS / 2) < 1.0f);
}

/* the fade from the word to the picture (start_screen_fade): from the first
   draw with a new picture after the word, smoothstep over
   START_PICTURE_FADE_NS; at once for a picture there from the first draw,
   one replacing a picture shown whole, or a drawer without a clock */
static void testFade(void)
{
    const uint64_t t0 = MS(5000), T = START_PICTURE_FADE_NS;
    StartFade f;

    memset(&f, 0, sizeof(f));
    CHECK(start_screen_fade(&f, 0, 0, t0) == 0.0);          /* the word alone */
    CHECK(start_screen_fade(&f, 1, 1, t0 + MS(10)) == 0.0); /* the fade's first draw */
    CHECK(fabs(start_screen_fade(&f, 1, 1, t0 + MS(10) + T / 4) - 0.15625) < 1e-9);
    CHECK(fabs(start_screen_fade(&f, 1, 1, t0 + MS(10) + T / 2) - 0.5) < 1e-9);
    CHECK(fabs(start_screen_fade(&f, 1, 1, t0 + MS(10) + 3 * T / 4) - 0.84375) < 1e-9);
    CHECK(start_screen_fade(&f, 1, 1, t0 + MS(10) + T) == 1.0);
    CHECK(start_screen_fade(&f, 1, 1, t0 + MS(10) + T / 2) == 1.0); /* over: stays whole */
    /* a new picture replacing one shown whole: at once */
    CHECK(start_screen_fade(&f, 1, 2, t0 + MS(2000)) == 1.0);
    /* dropped (the word again), then another: a fade again */
    CHECK(start_screen_fade(&f, 0, 2, t0 + MS(3000)) == 0.0);
    CHECK(start_screen_fade(&f, 1, 3, t0 + MS(3010)) == 0.0);
    CHECK(fabs(start_screen_fade(&f, 1, 3, t0 + MS(3010) + T / 2) - 0.5) < 1e-9);
    /* there at the screen's first draw: at once */
    memset(&f, 0, sizeof(f));
    CHECK(start_screen_fade(&f, 1, 7, t0) == 1.0);
    /* no clock (0): at once */
    memset(&f, 0, sizeof(f));
    CHECK(start_screen_fade(&f, 0, 0, 0) == 0.0);
    CHECK(start_screen_fade(&f, 1, 1, 0) == 1.0);
    /* never backwards during a fade, whole at its end */
    {
        double last = 0.0;
        int back = 0;

        memset(&f, 0, sizeof(f));
        (void)start_screen_fade(&f, 0, 0, t0);
        for (uint64_t t = 0; t <= T + MS(16); t += MS(4)) {
            const double w = start_screen_fade(&f, 1, 9, t0 + MS(1) + t);

            back += w < last;
            last = w;
        }
        CHECK(back == 0);
        CHECK(last == 1.0);
    }
}

static void testGameNext(void)
{
    StartScreen *s = start_screen_main();
    int i;

    start_screen_set_listener(listener, NULL);
    /* desktop: the self-tests, then the pipeline set to its last step */
    s_events[START_EVENT_GAME_NEXT] = 0;
    start_screen_reset(s, START_MODE_START, k_desktop, NULL, "vulkan");
    start_screen_progress(s, START_SEG_SELFTESTS, 0, 2, MS(10));
    start_screen_end(s, START_SEG_SELFTESTS, MS(20));
    CHECK(s_events[START_EVENT_GAME_NEXT] == 0);
    for (i = 0; i < 10; i++) {
        start_screen_progress(s, START_SEG_PIPELINES, (uint32_t)i, 10, MS(30 + i));
    }
    CHECK(s_events[START_EVENT_GAME_NEXT] == 0); /* 9 of 10 */
    start_screen_progress(s, START_SEG_PIPELINES, 10, 10, MS(50));
    CHECK(s_events[START_EVENT_GAME_NEXT] == 1);
    start_screen_progress(s, START_SEG_PIPELINES, 10, 10, MS(60));
    start_screen_end(s, START_SEG_PIPELINES, MS(70));
    CHECK(s_events[START_EVENT_GAME_NEXT] == 1); /* once */

    /* Android: the pipelines, the data, then "Starting the game" */
    s_events[START_EVENT_GAME_NEXT] = 0;
    start_screen_reset(s, START_MODE_START, k_android, NULL, "vulkan");
    start_screen_progress(s, START_SEG_SELFTESTS, 2, 2, MS(10));
    start_screen_end(s, START_SEG_SELFTESTS, MS(20));
    start_screen_progress(s, START_SEG_PIPELINES, 10, 10, MS(30));
    CHECK(s_events[START_EVENT_GAME_NEXT] == 0);
    start_screen_progress(s, START_SEG_DATA, 0, 0, MS(40));
    start_screen_data_phase(s, 0, 50, MS(50));
    CHECK(s_events[START_EVENT_GAME_NEXT] == 0);
    start_screen_progress(s, START_SEG_GAME, 0, 0, MS(60));
    CHECK(s_events[START_EVENT_GAME_NEXT] == 1);

    /* progress events: one at each progress and end */
    s_events[START_EVENT_PROGRESS] = 0;
    start_screen_progress(s, START_SEG_GAME, 1, 0, MS(70));
    start_screen_end(s, START_SEG_GAME, MS(80));
    CHECK(s_events[START_EVENT_PROGRESS] == 2);
    /* the redraw generation: up by one a request, any thread */
    {
        const unsigned g = start_screen_redraw_generation();

        start_screen_request_redraw();
        CHECK(start_screen_redraw_generation() == g + 1u);
    }

    /* a lazy start: the pipelines skipped first, the self-tests after */
    s_events[START_EVENT_GAME_NEXT] = 0;
    start_screen_reset(s, START_MODE_START, k_desktop, NULL, "vulkan");
    start_screen_skip(s, START_SEG_PIPELINES);
    CHECK(s_events[START_EVENT_GAME_NEXT] == 0);
    start_screen_progress(s, START_SEG_SELFTESTS, 0, 2, MS(10));
    start_screen_progress(s, START_SEG_SELFTESTS, 2, 2, MS(20));
    CHECK(s_events[START_EVENT_GAME_NEXT] == 1);
    start_screen_set_listener(NULL, NULL);
}

/* the bar keeps moving while a segment works, whatever the weights say:
   each second of fake time it moves at least one pixel of a 2432 px bar
   (the Pixel 4 XL's) and stays short of the segment's end; returns the
   seconds that did not move */
#define BAR_PX 2432.0

static int still_seconds(StartScreen *s, uint64_t fromNs, double seconds, double *last)
{
    int still = 0, k;
    double prev = frac(s);

    for (k = 1; k <= (int)(seconds * 15.0); k++) {
        start_screen_tick(s, fromNs + MS(66.67 * k));
        if (k % 15 == 0) {
            const double f = frac(s);

            still += (f - prev) * BAR_PX < 1.0;
            prev = f;
        }
    }
    *last = prev;
    return still;
}

static void testStillMoving(void)
{
    StartScreen s;
    StartRecord rec;
    double last;
    int i;

    /* rc3-start4-es: the pipeline set's count complete within its first
       0.1 s, the segment going on 10.6 s (the checks and the rate card
       after it): the bar held at the segment's end for 12 s */
    fresh();
    start_screen_reset(&s, START_MODE_START, k_desktop, NULL, "opengles");
    start_screen_progress(&s, START_SEG_SELFTESTS, 0, 2, MS(0));
    start_screen_progress(&s, START_SEG_SELFTESTS, 2, 2, MS(1000));
    start_screen_end(&s, START_SEG_SELFTESTS, MS(1000));
    start_screen_progress(&s, START_SEG_PIPELINES, 0, 300, MS(1000));
    start_screen_progress(&s, START_SEG_PIPELINES, 300, 300, MS(1100));
    start_screen_tick(&s, MS(1100));
    CHECK(still_seconds(&s, MS(1100), 12.0, &last) == 0);
    CHECK(last < 1.0);
    CHECK(s_back == 0);

    /* rc3-start3-es: a compile start weighted by a cached one (shaders
       0.59 s): 140 shaders of 134 planned, one every 0.52 s, 73 s */
    fresh();
    memset(&rec, 0, sizeof(rec));
    snprintf(rec.backend, sizeof(rec.backend), "opengles");
    rec.valid = 1;
    for (i = 0; i < START_SEG_COUNT; i++) {
        rec.ms[i] = -1.0;
    }
    rec.ms[START_SEG_SHADERS] = 590.0;
    rec.ms[START_SEG_SELFTESTS] = 1140.0;
    rec.ms[START_SEG_PIPELINES] = 5090.0;
    start_screen_reset(&s, START_MODE_START, k_desktop, &rec, "opengles");
    {
        int still = 0;
        double prev = frac(&s);

        for (i = 0; i < 140; i++) {
            const uint64_t t = MS(520 * i);
            int k;

            start_screen_progress(&s, START_SEG_SHADERS, (uint32_t)i, 134, t);
            for (k = 0; k < 8; k++) {
                start_screen_tick(&s, t + MS(65 * k));
            }
            if (i % 2 == 1) { /* each 1.04 s */
                const double f = frac(&s);

                still += (f - prev) * BAR_PX < 1.0;
                prev = f;
            }
        }
        CHECK(still == 0);
        CHECK(prev < 1.0);
    }
    CHECK(s_back == 0);

    /* the same start with the checks segment after the set: 71 checks
       counted over 9 s, then 1.5 s of the rate card with no count */
    fresh();
    start_screen_reset(&s, START_MODE_START, k_desktop | (1u << START_SEG_CHECKS), NULL,
                       "opengles");
    start_screen_progress(&s, START_SEG_SELFTESTS, 2, 2, MS(1000));
    start_screen_end(&s, START_SEG_SELFTESTS, MS(1000));
    start_screen_progress(&s, START_SEG_PIPELINES, 300, 300, MS(1100));
    start_screen_progress(&s, START_SEG_CHECKS, 0, 71, MS(1200));
    CHECK(s.seg[START_SEG_PIPELINES].ended);
    {
        int still = 0;
        double prev = frac(&s);

        for (i = 1; i <= 160; i++) { /* a tick each 66 ms, 10.5 s */
            const uint64_t t = MS(1200 + 66 * i);

            if (i <= 136 && i % 2 == 0) {
                start_screen_progress(&s, START_SEG_CHECKS,
                                      (uint32_t)(i / 2) > 67 ? 67u : (uint32_t)(i / 2), 71, t);
            }
            start_screen_tick(&s, t);
            if (i % 15 == 0) {
                const double f = frac(&s);

                still += (f - prev) * BAR_PX < 1.0;
                prev = f;
            }
        }
        CHECK(still == 0);
        CHECK(prev < 1.0);
    }
    CHECK(s_back == 0);

    /* a segment without a count running 20 s past a 1 s weight */
    fresh();
    start_screen_reset(&s, START_MODE_START, k_desktop, NULL, "vulkan");
    start_screen_progress(&s, START_SEG_SELFTESTS, 0, 0, MS(0));
    CHECK(still_seconds(&s, 0, 20.0, &last) == 0);
    CHECK(last < 1.0);
    CHECK(s_back == 0);
}

/* the draws' pace on a fake clock: nothing before START_DRAW_AFTER_MS, then
   no gap over START_DRAW_EVERY_MS plus the caller's step while a fake
   segment waits, at once on a redraw asked */
static int s_hookDraws;
static uint64_t s_hookLast;

static void hook(const StartScreen *s, uint64_t nowNs)
{
    (void)s;
    s_hookDraws++;
    s_hookLast = nowNs;
}

static void testDrawn(void)
{
    StartScreen s;
    StartPace p;

    start_screen_reset(&s, START_MODE_START, k_desktop, NULL, "opengles");
    start_pace_reset(&p, MS(0));
    start_screen_set_draw_hook(hook);
    CHECK(s.firstDrawNs == 0);
    /* OpenGL's own screen at 0.31 s and 0.41 s, the renderer's at 73.13 s */
    start_screen_note_drawn_at(&s, MS(310));
    start_screen_note_drawn_at(&s, MS(410));
    start_screen_note_drawn_at(&s, MS(73130));
    CHECK(s.firstDrawNs == MS(310));
    CHECK(s.drawn == 3);
    CHECK(s_hookDraws == 3 && s_hookLast == MS(73130));
    start_screen_set_draw_hook(NULL);
    start_screen_note_drawn_at(&s, MS(73200));
    CHECK(s_hookDraws == 3 && s.drawn == 4);
}

static void testPace(void)
{
    StartPace p;
    uint64_t t;
    int draws = 0;

    start_pace_reset(&p, MS(1000));
    CHECK(!start_pace_due(&p, MS(1000), 0));
    CHECK(!start_pace_due(&p, MS(1249), 1)); /* a quick start draws nothing */
    CHECK(start_pace_due(&p, MS(1250), 0));
    start_pace_drawn(&p, MS(1250));
    CHECK(!start_pace_due(&p, MS(1300), 0));
    CHECK(start_pace_due(&p, MS(1300), 1)); /* the toggle: at once */
    CHECK(start_pace_due(&p, MS(1250 + 66), 0));

    /* a segment waiting on workers, asked every 50 ms (the pipeline set's
       wait) for 10 s: the gap is at most 66 ms rounded up to the next ask */
    start_pace_reset(&p, 0);
    start_pace_step(&p, "the pipeline set");
    for (t = 0; t <= MS(10000); t += MS(50)) {
        if (start_pace_due(&p, t, 0)) {
            start_pace_drawn(&p, t);
            draws++;
        }
    }
    CHECK(p.longestNs <= MS(100));
    CHECK(draws >= 95); /* about every 100 ms over 9.75 s */
    CHECK(strcmp(p.longestIn, "the pipeline set") == 0);
    /* asked every 10 ms: within 70 ms */
    start_pace_reset(&p, 0);
    for (t = 0; t <= MS(5000); t += MS(10)) {
        if (start_pace_due(&p, t, 0)) {
            start_pace_drawn(&p, t);
        }
    }
    CHECK(p.longestNs <= MS(70));
    /* a step of 2 s with no chance to draw: the longest gap names it */
    start_pace_step(&p, "a blocking call");
    start_pace_drawn(&p, MS(7000));
    CHECK(p.longestNs >= MS(1990));
    CHECK(strcmp(p.longestIn, "a blocking call") == 0);

    /* the redraw request (any thread): taken once */
    CHECK(start_screen_take_redraw() == 0);
    start_screen_request_redraw();
    CHECK(start_screen_redraw_asked() == 1);
    CHECK(start_screen_take_redraw() == 1);
    CHECK(start_screen_take_redraw() == 0);
    CHECK(start_screen_redraw_asked() == 0);
}

/* the drawn fraction never falls for one opening of one screen, whatever
   it is given (rc2's captures were read as 76 %, 62 %, 78 %), and starts
   afresh for a new opening or the other screen */
static void testBarFloor(void)
{
    StartBarFloor b;
    StartScreen a, c;

    memset(&b, 0, sizeof(b));
    start_screen_reset(&a, START_MODE_START, k_android, NULL, "vulkan");
    start_screen_reset(&c, START_MODE_CHANGE, 1u << START_SEG_PIPELINES, NULL, NULL);
    CHECK(start_bar_floor(&b, &a, 0.11) == 0.11);
    CHECK(start_bar_floor(&b, &a, 0.76) == 0.76);
    CHECK(start_bar_floor(&b, &a, 0.62) == 0.76); /* given less: drawn as before */
    CHECK(start_bar_floor(&b, &a, 0.78) == 0.78);
    /* a change's screen meanwhile has its own bar, the start's kept */
    CHECK(start_bar_floor(&b, &c, 0.10) == 0.10);
    CHECK(start_bar_floor(&b, &a, 0.50) == 0.78);
    /* a new opening of the start's screen: from its own */
    start_screen_reset(&a, START_MODE_START, k_android, NULL, "vulkan");
    CHECK(start_bar_floor(&b, &a, 0.05) == 0.05);
}

int main(void)
{
    testBarFloor();
    testStillMoving();
    testPace();
    testDrawn();
    testGameNext();
    testFade();
    testMaths();
    testRecord();
    testLayout();
    testBlockText();
    testPicture();
    testListener();
    testSymbol();
    if (failures) {
        printf("start_screen: %d failures\n", failures);
        return 1;
    }
    printf("start_screen: all passed\n");
    return 0;
}
