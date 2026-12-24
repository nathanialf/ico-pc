/* rd_pp_judge_test.c: the VU pre-pass timed in play (port/render/rd_pp_judge.h),
 * pure: made-up streams of pictures, their costs back two pictures later.
 *   - with it the quicker by 15 %: it stays on; the slower: off, in the stage
 *     and in every later one until its own answer; within 5 %: the form in
 *     force stays, on and off alike; pictures 15 % either way at random turn
 *     it off in at most 1 run of 100; a picture ten times as long now and then
 *     changes nothing; the render thread's cost decides where it is the larger;
 *   - the lines' text, whole;
 *   - no trial outside the scenery (a movie, the title, a menu), none right
 *     after a save state was loaded, one ended by either with no answer and
 *     taken again, none before RD_PP_START_MS;
 *   - no trial where the device is not a virtual one, nor with a pipeline
 *     missing, nor while another attempt is on trial, and the other way round
 *     (rd_ab_hold);
 *   - once a stage, a stage visited again its own answer, RD_PP_GAP_MS
 *     between, RD_PP_TRIALS a run;
 *   - a picture without the pre-pass only inside a trial while it is on, the
 *     trial's at most half of RD_PP_GIVE_UP;
 *   - the renderer made again forgets, a device loss ends every trial;
 *   - the 10 s line;
 *   - rd_held_make.h: none made in play nor in a hold's first half second,
 *     then at most a quarter of the hold spent making them. */
#include "rd_pp_judge.h"
#include "rd_ab.h"
#include "rd_held_make.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

static RdPpJudge s_j; /* large: not on the stack */
static char s_last[RD_PP_LINE];
static char s_rate[RD_PP_LINE]; /* the last line of the pictures a second */
static int s_nLines, s_nBegun;
static bool s_quiet;

static void lines(void)
{
    char l[RD_PP_LINE];
    while (rd_pp_take_line(&s_j, l, sizeof(l))) {
        if (!s_quiet) {
            printf("  %s\n", l);
        }
        if (strstr(l, ": a trial begins (")) {
            s_nBegun++;
            continue;
        }
        if (strstr(l, ": pictures a second: ")) {
            snprintf(s_rate, sizeof(s_rate), "%s", l);
            continue;
        }
        snprintf(s_last, sizeof(s_last), "%s", l);
        s_nLines++;
    }
}

typedef struct Stream {
    double on, off;       /* the GPU's ms with it and without it */
    double cpuOn, cpuOff; /* the render thread's */
    double noise;         /* +- share */
    int longEvery;        /* every such picture ten times as long */
    int32_t stage;
    bool notReady, uncounted;
} Stream;

static uint32_t s_rng = 4321u;
static uint32_t s_without; /* pictures drawn without it */

static double rnd(void)
{
    s_rng = s_rng * 1664525u + 1013904223u;
    return (double)(s_rng >> 8) / 16777216.0;
}

static double run(const Stream *s, double t, int pictures)
{
    RdPpIn q[2];
    int n = 0;
    for (int i = 0; i < pictures; i++) {
        if (n == 2) { /* two in flight */
            rd_pp_collect(&s_j, &q[0]);
            q[0] = q[1];
            n = 1;
        }
        const RdPpTag tag = rd_pp_begin(&s_j, s->stage, t, false, !s->notReady);
        s_without += tag.off;
        double k = 1.0 + s->noise * (2.0 * rnd() - 1.0);
        if (s->longEvery && i % s->longEvery == 0) {
            k *= 10.0;
        }
        q[n++] = (RdPpIn){tag, !s->uncounted, (tag.off ? s->off : s->on) * k,
                          (tag.off ? s->cpuOff : s->cpuOn) * k, 10000.0};
        t += 50.0;
        lines();
    }
    return t;
}

static void start(void)
{
    rd_pp_init(&s_j);
    rd_pp_scenery(&s_j, true, 0.0);
    s_last[0] = '\0';
    s_nLines = 0;
    s_without = 0;
}

static void testAnswers(void)
{
    const Stream cheaper = {85, 100, 20, 20, 0.02, 0, 10, false, false};
    const Stream dearer = {115, 100, 20, 20, 0.02, 0, 10, false, false};
    printf("quicker with it:\n");
    start();
    run(&cheaper, 0.0, 400);
    CHECK(!s_j.off && s_j.answered && strstr(s_last, "0 left out: it stays on"), "%s", s_last);
    CHECK(s_without > 0 && s_without <= 40, "%u pictures without it", (unsigned)s_without);
    printf("slower with it:\n");
    start();
    double t = run(&dearer, 0.0, 400);
    CHECK(s_j.off && strstr(s_last, ": off from here (it was on)"), "%s", s_last);
    const uint32_t before = s_without;
    Stream later = dearer;
    later.stage = 11;
    later.notReady = true;
    run(&later, t, 50);
    CHECK(s_without == before + 50u, "the next stage's pictures keep the answer: %u",
          (unsigned)(s_without - before));
    printf("exact text:\n");
    start();
    const Stream flat = {31.25, 25, 20, 19, 0, 0, 10, false, false};
    run(&flat, 0.0, 400);
    CHECK(strcmp(s_last,
                 "VU pre-pass timed in play, stage 10: 8 pairs (all one way: the early answer), a "
                 "picture with it 31.2 ms (GPU 31.2, render thread 20.0), without it 25.0 ms (GPU "
                 "25.0, render thread 19.0); the median pair 25.0 % dearer with it, 8 of 8 dearer, "
                 "0 left out: off from here (it was on)") == 0,
          "%s", s_last);
    CHECK(s_nLines == 1, "%d lines, not one an answer", s_nLines);
    printf("within the margin, on:\n");
    start();
    const Stream near = {103, 100, 20, 20, 0.02, 0, 10, false, false};
    run(&near, 0.0, 400);
    CHECK(!s_j.off && strstr(s_last, ": 16 pairs, ") &&
              strstr(s_last, "no clear difference (5 % and 13 of 16 one way are asked): it stays "
                             "on"),
          "%s", s_last);
    printf("within the margin, off:\n");
    start();
    s_j.off = true;
    const Stream near2 = {97, 100, 20, 20, 0.02, 0, 10, false, false};
    run(&near2, 0.0, 400);
    CHECK(s_j.off && strstr(s_last, "it stays off"), "%s", s_last);
    printf("off, then quicker with it:\n");
    start();
    s_j.off = true;
    run(&cheaper, 0.0, 400);
    CHECK(!s_j.off && strstr(s_last, ": on from here (it was off)"), "%s", s_last);
    printf("wide noise, no difference:\n");
    s_quiet = true;
    int turned = 0;
    for (int k = 0; k < 1000; k++) {
        const Stream wide = {100, 100, 20, 20, 0.15, 0, 10, false, false};
        start();
        run(&wide, 0.0, 400);
        turned += s_j.off;
    }
    s_quiet = false;
    printf("  turned off in %d of 1000 runs\n", turned);
    CHECK(turned <= 10, "pictures 15 %% either way alone turned it off %d times of 1000", turned);
    printf("a long picture now and then:\n");
    start();
    Stream longs = dearer;
    longs.longEvery = 9;
    run(&longs, 0.0, 400);
    CHECK(s_j.off, "the long pictures hid it: %s", s_last);
    printf("the render thread's the larger:\n");
    start();
    const Stream cpu = {20, 30, 120, 100, 0.01, 0, 10, false, false};
    run(&cpu, 0.0, 400);
    CHECK(s_j.off, "the render thread's cost: %s", s_last);
}

static void testWhere(void)
{
    CHECK(rd_pp_wanted(true, true, false), "a virtual device");
    CHECK(!rd_pp_wanted(true, false, false), "a phone's or a PC's own driver is never timed");
    CHECK(!rd_pp_wanted(false, true, false), "off already");
    CHECK(!rd_pp_wanted(true, true, true), "asked for by name");
    const Stream s = {115, 100, 20, 20, 0.01, 0, 10, false, false};
    printf("a movie, the title, a menu:\n");
    rd_pp_init(&s_j);
    s_without = 0;
    s_nLines = 0;
    double t = run(&s, 0.0, 200);
    CHECK(s_without == 0 && s_nLines == 0 && s_j.serial == 0, "timed outside the scenery");
    CHECK(!rd_pp_may_time(&s_j) && rd_pp_may_off(&s_j), "a later stage's trial may still come");
    printf("the start's wait:\n");
    start();
    run(&s, 0.0, 40); /* 2000 ms: the 41st picture's */
    CHECK(s_j.serial == 0, "timed before RD_PP_START_MS");
    printf("the scenery ends in it:\n");
    start();
    t = run(&s, 0.0, 60);
    CHECK(s_j.t.active, "no trial");
    rd_pp_scenery(&s_j, false, t);
    lines();
    CHECK(strcmp(s_last, "VU pre-pass timed in play, stage 10: no answer (the scenery ended, 2 "
                         "pairs, 0 left out): it stays on") == 0,
          "%s", s_last);
    const uint32_t w = s_without;
    t = run(&s, t, 100);
    CHECK(s_without == w && !s_j.off && s_j.trials == 0, "timed in a movie");
    rd_pp_scenery(&s_j, true, t);
    t = run(&s, t, 30);
    CHECK(s_without == w, "right after the movie");
    run(&s, t, 200);
    CHECK(s_j.off, "not timed again after the movie: %s", s_last);
    printf("a save state loaded in it:\n");
    start();
    t = run(&s, 0.0, 60);
    const uint32_t w2 = s_without;
    rd_pp_break(&s_j, "a save state was loaded", t);
    lines();
    CHECK(strstr(s_last, "no answer (a save state was loaded, "), "%s", s_last);
    t = run(&s, t, 39);
    CHECK(s_without == w2, "timed right after the load");
    run(&s, t, 200);
    CHECK(s_j.off, "not timed again after the load: %s", s_last);
    printf("a pipeline missing:\n");
    start();
    Stream nr = s;
    nr.notReady = true;
    run(&nr, 0.0, 300);
    CHECK(s_without == 0 && s_j.serial == 0, "a trial with a pipeline missing");
    printf("no picture to compare:\n");
    start();
    Stream un = s;
    un.uncounted = true;
    run(&un, 0.0, 1000);
    CHECK(!s_j.off && s_nLines == 1 && strstr(s_last, "too few pictures could be compared") &&
              s_without <= RD_PP_GIVE_UP / 2u,
          "%u without it: %s", (unsigned)s_without, s_last);
}

static void testStages(void)
{
    printf("stages:\n");
    start();
    Stream a = {115, 100, 20, 20, 0.01, 0, 10, false, false};
    Stream b = {85, 100, 20, 20, 0.01, 0, 11, false, false};
    double t = run(&a, 0.0, 300);
    CHECK(s_j.off && s_j.trials == 1, "stage 10");
    t = run(&b, t, 200); /* 10 s: under RD_PP_GAP_MS */
    CHECK(s_j.off && s_j.trials == 1, "a trial too soon after the last");
    t = run(&b, t, 1400);
    CHECK(!s_j.off && s_j.trials == 2, "stage 11: %s", s_last);
    const uint32_t w = s_without;
    t = run(&a, t, 100);
    CHECK(s_j.off && s_j.trials == 2 && s_without == w + 100u, "stage 10 again: its own answer");
    t = run(&b, t, 1500);
    CHECK(!s_j.off && s_j.trials == 2, "stage 11 again");
    for (int k = 0; k < 12; k++) {
        a.stage = 20 + k;
        t = run(&a, t, 1500);
    }
    CHECK(s_j.trials == RD_PP_TRIALS && s_j.off, "%u trials", (unsigned)s_j.trials);
    printf("a renderer made again, a loss:\n");
    rd_pp_forget(&s_j);
    CHECK(!s_j.off && s_j.nMem == 0 && s_j.trials == RD_PP_TRIALS, "forgotten");
    start();
    t = run(&a, 0.0, 60);
    CHECK(s_j.t.active, "no trial");
    rd_pp_stop(&s_j);
    lines();
    const uint32_t w2 = s_without;
    run(&a, t, 500);
    CHECK(s_without == w2 && !s_j.off && strstr(s_last, "the graphics device was lost"), "%s",
          s_last);
}

static RdAb s_ab;

/* rd_ab.h's judge begins no trial while held, and does when let go */
static void testHold(void)
{
    rd_ab_init(&s_ab, RD_AB_AUTO);
    (void)rd_ab_subject(&s_ab, "x");
    rd_ab_allow(&s_ab, 0, true);
    rd_ab_set_scenery(&s_ab, true);
    rd_ab_hold(&s_ab, true);
    double t = 0.0;
    int began = 0;
    for (int i = 0; i < 400; i++, t += 50.0) {
        if (i == 200) {
            CHECK(began == 0, "a trial of another attempt while held");
            rd_ab_hold(&s_ab, false);
        }
        const RdAbTag tag = rd_ab_begin(&s_ab, 5, t, false);
        began += s_ab.t.active;
        const RdAbIn in = {tag, 1u, false, true, 1000.0, 10.0};
        rd_ab_collect(&s_ab, &in);
    }
    CHECK(began > 0, "no trial once let go");
}

/* the log says by itself whether the rate rose, that a trial began and why
   none runs: a picture 200 ms with it, 160 without */
static void testLog(void)
{
    printf("the rate in the trial and after:\n");
    start();
    s_rate[0] = '\0';
    s_nBegun = 0;
    double t = 0.0;
    const char *none = rd_pp_why_none(&s_j, 0.0, true);
    CHECK(strcmp(none, "no play or cutscene now") == 0, "%s", none); /* no stage yet */
    for (int i = 0; i < 400; i++) {
        const RdPpTag tag = rd_pp_begin(&s_j, 10, t, false, t >= 12000.0);
        if (i == 5) {
            none = rd_pp_why_none(&s_j, t, false);
            CHECK(strcmp(none, "the scenery has just begun") == 0, "%s", none);
        } else if (i == 30) {
            none = rd_pp_why_none(&s_j, t, false);
            CHECK(strstr(none, "every pipeline made") != NULL, "%s", none);
        } else if (i == 65) {
            none = rd_pp_why_none(&s_j, t, true);
            CHECK(strcmp(none, "being timed") == 0, "%s", none);
        }
        const double ms = tag.off ? 160.0 : 200.0;
        const RdPpIn in = {tag, true, ms, 20.0, 10000.0};
        rd_pp_collect(&s_j, &in);
        t += ms;
        lines();
    }
    CHECK(s_nBegun == 1, "%d trials begun", s_nBegun);
    CHECK(strcmp(s_rate,
                 "VU pre-pass timed in play, stage 10: pictures a second: in the trial "
                 "5.0 with it, 6.2 without it; in the 30 s after the answer 6.2 (off)") == 0,
          "%s", s_rate);
    none = rd_pp_why_none(&s_j, t, true);
    CHECK(strcmp(none, "this stage was timed") == 0, "%s", none);
}

static void testBlock(void)
{
    RdPpBlock b = {0};
    char l[512];
    start();
    rd_pp_block_add(&b, false, 200, 30, 90, 2400, 10000, 32000);
    rd_pp_block_add(&b, false, 210, 32, 92, 2600, 10200, 32000);
    rd_pp_block_add(&b, true, 120, 28, 0, 0, 10100, 32000);
    (void)rd_pp_block_text(&b, &s_j, l, sizeof(l));
    CHECK(strcmp(l, "VU pre-pass in play: on (no answer yet); pictures with it: 2, GPU 205.0 ms, "
                    "of it the pre-pass 91.0 (2.5k vertices, 10.1k triangle slots), render thread "
                    "31.0 ms, 32.0k triangles; without it: 1, GPU 120.0 ms, render thread 28.0 ms, "
                    "32.0k triangles") == 0,
          "%s", l);
    memset(&b, 0, sizeof(b));
    s_j.off = true;
    s_j.from = 10;
    (void)rd_pp_block_text(&b, &s_j, l, sizeof(l));
    CHECK(strcmp(l, "VU pre-pass in play: off (stage 10's answer); pictures with it: none; "
                    "without it: none") == 0,
          "%s", l);
}

/* a stage given up without an answer is timed no more and has no form of its
   own: back in it the last answer stands, and the line says whose */
static void testGivenUp(void)
{
    start();
    double t = 0.0;
    for (int i = 0; i < 400; i++, t += 200.0) { /* no picture counted */
        const RdPpIn in = {rd_pp_begin(&s_j, 5, t, false, true), false, 200.0, 20.0, 10000.0};
        rd_pp_collect(&s_j, &in);
    }
    CHECK(strcmp(rd_pp_why_none(&s_j, t, true), "this stage was timed") == 0, "stage 5 not timed");
    CHECK(s_j.from == -1, "stage %ld's answer", (long)s_j.from);
    for (int i = 0; i < 400; i++, t += 200.0) {
        const RdPpTag tag = rd_pp_begin(&s_j, 6, t, false, true);
        const RdPpIn in = {tag, true, tag.off ? 160.0 : 200.0, 20.0, 10000.0};
        rd_pp_collect(&s_j, &in);
    }
    CHECK(s_j.off && s_j.from == 6, "off %d, stage %ld's answer", s_j.off, (long)s_j.from);
    (void)rd_pp_begin(&s_j, 5, t, false, true);
    CHECK(s_j.off && s_j.from == 6, "in stage 5: off %d, stage %ld's answer", s_j.off,
          (long)s_j.from);
}

/* rd_held_make.h: pipelines made while a load holds the picture */
static void testHeld(void)
{
    RdHeldMake h = {0}, e = {0};
    CHECK(!rd_held_picture(&h, false, 1000, &e) && !rd_held_may(&h, 1e6), "none in play");
    CHECK(!rd_held_picture(&h, true, 2000, &e) && !rd_held_may(&h, 2499), "none in the lead");
    CHECK(rd_held_may(&h, 2500), "one after it");
    rd_held_made(&h, 900); /* a slow one: 2500 to 3400 */
    CHECK(!rd_held_picture(&h, true, 3400, &e) && !rd_held_may(&h, 5500),
          "more than a quarter of the hold spent");
    CHECK(rd_held_may(&h, 5600), "a quarter of it");
    rd_held_made(&h, 100);
    CHECK(rd_held_picture(&h, false, 6000, &e) && e.made == 2 && e.spentMs == 1000 &&
              e.longestMs == 900 && e.sinceMs == 2000,
          "the hold's end: %u in %.0f, the longest %.0f, since %.0f", e.made, e.spentMs,
          e.longestMs, e.sinceMs);
    CHECK(!rd_held_may(&h, 1e6) && !rd_held_picture(&h, true, 7000, &e) && !rd_held_may(&h, 7499) &&
              rd_held_may(&h, 7500) && !rd_held_picture(&h, false, 8000, &e),
          "the next hold on its own, a hold with none made not told");
}

int main(void)
{
    testHeld();
    testAnswers();
    testWhere();
    testStages();
    testHold();
    testLog();
    testGivenUp();
    testBlock();
    if (failures) {
        printf("rd_pp_judge: %d failures\n", failures);
        return 1;
    }
    printf("rd_pp_judge: all passed\n");
    return 0;
}
