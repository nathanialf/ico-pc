/* rd_pp_judge_test.c: the VU pre-pass timed in play (port/render/rd_pp_judge.h),
 * pure: made-up streams of pictures, their costs back two pictures later.
 *   - it starts without the pre-pass: with it the slower by 15 %: it stays off;
 *     the quicker: on, in the stage and in every later one until its own answer;
 *     within 5 %: the form in force stays, on and off alike; pictures 15 %
 *     either way at random turn it on in at most 1 run of 100; a picture ten times as long now and then
 *     changes nothing; the render thread's cost decides where it is the larger;
 *   - far apart (five times, as an Intel chip behind virgl has it): answered
 *     after 24 pictures with it at most, and no other stage timed on that renderer;
 *   - the lines' text, whole;
 *   - the title's scene is scenery, the menus over it are not;
 *   - no trial outside the scenery (a movie, a menu), none right
 *     after a save state was loaded, one ended by either with no answer and
 *     taken again, none before RD_PP_START_MS;
 *   - no trial where the device is not a virtual one, nor with a pipeline
 *     missing, nor while another attempt is on trial, and the other way round
 *     (rd_ab_hold);
 *   - trials cut short: at most RD_PP_CUTS a stage, however often it is come
 *     back to, none after them there, a new stage its own, and one that lasts
 *     gives the answer; RD_PP_TRIALS stages given up: nothing timed any more,
 *     and the pause menu's line says so, as after a stop; the first
 *     RD_PP_TRIALS cut short are not among a renderer's, those after them are,
 *     and the log says so once: a run of new stages, each left early under a
 *     moving camera, ends the timing;
 *   - a clock's step of 3.94 s in any one picture of a trial changes no answer;
 *   - once a stage, a stage visited again its own answer, RD_PP_GAP_MS
 *     between, RD_PP_TRIALS a renderer;
 *   - a picture with the pre-pass only inside a trial while it is off, the
 *     trial's at most half of RD_PP_GIVE_UP;
 *   - the renderer made again forgets and is timed anew, also after the GPU's own
 *     sign of a hang; a device loss ends every trial of the run;
 *   - what the player is told (rd_pp_way);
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
static int s_nCutCap; /* the lines that a trial cut short counts from now on */
static bool s_quiet;

static void lines(void)
{
    char l[RD_PP_LINE];
    while (rd_pp_take_line(&s_j, l, sizeof(l))) {
        if (!s_quiet) {
            printf("  %s\n", l);
        }
        s_nCutCap += strstr(l, ": 8 trials cut short: ") != NULL;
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
    int stepAt;           /* that picture 3.94 s longer (0 none) */
    int32_t stage;
    bool notReady, uncounted;
} Stream;

static uint32_t s_rng = 4321u;
static uint32_t s_with; /* pictures drawn with it */
static bool s_moving;   /* the triangles change with every span: no pair is kept */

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
        s_with += !tag.off;
        double k = 1.0 + s->noise * (2.0 * rnd() - 1.0);
        if (s->longEvery && i % s->longEvery == 0) {
            k *= 10.0;
        }
        const double step = s->stepAt != 0 && i == s->stepAt ? 3937.0 : 0.0;
        q[n++] = (RdPpIn){tag, !s->uncounted, (tag.off ? s->off : s->on) * k + step,
                          (tag.off ? s->cpuOff : s->cpuOn) * k,
                          s_moving ? 10000.0 * (1.0 + (i / 4) % 7) : 10000.0};
        t += 50.0;
        lines();
    }
    return t;
}

static void start(void)
{
    rd_pp_init(&s_j, true);
    rd_pp_scenery(&s_j, true, 0.0);
    s_last[0] = '\0';
    s_nLines = 0;
    s_with = 0;
}

static void testAnswers(void)
{
    const Stream cheaper = {85, 100, 20, 20, 0.02, 0, 0, 10, false, false};
    const Stream dearer = {115, 100, 20, 20, 0.02, 0, 0, 10, false, false};
    printf("slower with it:\n");
    start();
    CHECK(s_j.off && rd_pp_way(&s_j) == RD_PP_WAY_OFF_UNTIMED, "the start draws with it");
    run(&dearer, 0.0, 400);
    CHECK(s_j.off && s_j.answered && strstr(s_last, "0 left out: it stays off"), "%s", s_last);
    CHECK(s_with > 0 && s_with <= 40, "%u pictures with it", (unsigned)s_with);
    CHECK(rd_pp_way(&s_j) == RD_PP_WAY_OFF_MEASURED, "way %d", (int)rd_pp_way(&s_j));
    printf("quicker with it:\n");
    start();
    double t = run(&cheaper, 0.0, 400);
    CHECK(!s_j.off && strstr(s_last, ": on from here (it was off)"), "%s", s_last);
    CHECK(rd_pp_way(&s_j) == RD_PP_WAY_ON_MEASURED, "way %d", (int)rd_pp_way(&s_j));
    const uint32_t before = s_with;
    Stream later = cheaper;
    later.stage = 11;
    later.notReady = true;
    run(&later, t, 50);
    CHECK(s_with == before + 50u, "the next stage's pictures keep the answer: %u",
          (unsigned)(s_with - before));
    printf("exact text:\n");
    start();
    const Stream flat = {31.25, 25, 20, 19, 0, 0, 0, 10, false, false};
    run(&flat, 0.0, 400);
    CHECK(strcmp(s_last,
                 "VU pre-pass timed in play, stage 10: 8 pairs (all one way: the early answer), a "
                 "picture with it 31.2 ms (GPU 31.2, render thread 20.0), without it 25.0 ms (GPU "
                 "25.0, render thread 19.0); the median pair 25.0 % dearer with it, 8 of 8 dearer, "
                 "0 left out: it stays off") == 0,
          "%s", s_last);
    CHECK(s_nLines == 1, "%d lines, not one an answer", s_nLines);
    printf("within the margin, off:\n");
    start();
    const Stream near = {97, 100, 20, 20, 0.02, 0, 0, 10, false, false};
    run(&near, 0.0, 400);
    CHECK(s_j.off && strstr(s_last, ": 16 pairs, ") &&
              strstr(s_last, "no clear difference (5 % and 13 of 16 one way are asked): it stays "
                             "off"),
          "%s", s_last);
    CHECK(rd_pp_way(&s_j) == RD_PP_WAY_OFF_SAME, "way %d", (int)rd_pp_way(&s_j));
    printf("within the margin, on:\n");
    start();
    s_j.off = false;
    const Stream near2 = {103, 100, 20, 20, 0.02, 0, 0, 10, false, false};
    run(&near2, 0.0, 400);
    CHECK(!s_j.off && strstr(s_last, "it stays on"), "%s", s_last);
    printf("on, then slower with it:\n");
    start();
    s_j.off = false;
    run(&dearer, 0.0, 400);
    CHECK(s_j.off && strstr(s_last, ": off from here (it was on)"), "%s", s_last);
    printf("wide noise, no difference:\n");
    s_quiet = true;
    int turned = 0;
    for (int k = 0; k < 1000; k++) {
        const Stream wide = {100, 100, 20, 20, 0.15, 0, 0, 10, false, false};
        start();
        run(&wide, 0.0, 400);
        turned += !s_j.off;
    }
    s_quiet = false;
    printf("  turned on in %d of 1000 runs\n", turned);
    CHECK(turned <= 10, "pictures 15 %% either way alone turned it on %d times of 1000", turned);
    printf("a long picture now and then:\n");
    start();
    Stream longs = cheaper;
    longs.longEvery = 9;
    run(&longs, 0.0, 400);
    CHECK(!s_j.off, "the long pictures hid it: %s", s_last);
    printf("the render thread's the larger:\n");
    start();
    const Stream cpu = {30, 20, 100, 120, 0.01, 0, 0, 10, false, false};
    run(&cpu, 0.0, 400);
    CHECK(!s_j.off, "the render thread's cost: %s", s_last);
}

/* what a trial costs the player where the forms are far apart: the 99.8 of a
   picture's 118.0 ms that the pre-pass took behind virgl */
static void testClear(void)
{
    printf("far apart, slower with it:\n");
    start();
    Stream s = {118, 21, 20, 20, 0.05, 0, 0, 10, false, false};
    double t = run(&s, 0.0, 400);
    CHECK(s_j.off && s_j.settled && s_with <= 24u, "%u pictures with it", (unsigned)s_with);
    CHECK(strstr(s_last, ": 4 pairs (each at least 1.5 times apart: the clear answer), ") &&
              strstr(s_last, "it stays off; no other stage is timed"),
          "%s", s_last);
    CHECK(rd_pp_way(&s_j) == RD_PP_WAY_OFF_MEASURED && !rd_pp_may_on(&s_j) && !rd_pp_may_time(&s_j),
          "its pipelines still asked for");
    const uint32_t w = s_with;
    for (int k = 0; k < 6; k++) {
        s.stage = 20 + k;
        t = run(&s, t, 1500);
    }
    CHECK(s_with == w && s_j.trials == 1u, "%u trials, %u more pictures with it",
          (unsigned)s_j.trials, (unsigned)(s_with - w));
    const char *none = rd_pp_why_none(&s_j, t, true);
    CHECK(strcmp(none, "answered clearly: no other stage is timed") == 0, "%s", none);
    printf("far apart, quicker with it:\n");
    start();
    const Stream q = {21, 118, 20, 20, 0.05, 0, 0, 10, false, false};
    run(&q, 0.0, 400);
    CHECK(!s_j.off && s_j.settled && rd_pp_may_on(&s_j), "%s", s_last);
}

static void testWhere(void)
{
    CHECK(rd_pp_wanted(true, true, false), "a virtual device");
    CHECK(!rd_pp_wanted(true, false, false), "a phone's or a PC's own driver is never timed");
    CHECK(!rd_pp_wanted(false, true, false), "off already");
    CHECK(!rd_pp_wanted(true, true, true), "asked for by name");
    CHECK(rd_pp_title_scene(false, 0, 0), "the title's scene");
    CHECK(!rd_pp_title_scene(true, 0, 0) && !rd_pp_title_scene(false, 4, 0) &&
              !rd_pp_title_scene(false, -1, 0) && !rd_pp_title_scene(false, -1, -1),
          "a menu over it, another stage, none yet");
    const Stream s = {85, 100, 20, 20, 0.01, 0, 0, 10, false, false};
    printf("a movie, a menu:\n");
    rd_pp_init(&s_j, true);
    s_with = 0;
    s_nLines = 0;
    double t = run(&s, 0.0, 200);
    CHECK(s_with == 0 && s_nLines == 0 && s_j.serial == 0, "timed outside the scenery");
    CHECK(!rd_pp_may_time(&s_j) && rd_pp_may_on(&s_j), "a later stage's trial may still come");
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
                         "pairs, 0 left out): it stays off") == 0,
          "%s", s_last);
    const uint32_t w = s_with;
    t = run(&s, t, 100);
    CHECK(s_with == w && s_j.off && s_j.trials == 0 && s_j.cut[10] == 1, "timed in a movie");
    rd_pp_scenery(&s_j, true, t);
    t = run(&s, t, 30);
    CHECK(s_with == w, "right after the movie");
    run(&s, t, 200);
    CHECK(!s_j.off && s_j.trials == 1, "not timed again after the movie: %s", s_last);
    printf("a save state loaded in it:\n");
    start();
    t = run(&s, 0.0, 60);
    const uint32_t w2 = s_with;
    rd_pp_break(&s_j, "a save state was loaded", t);
    lines();
    CHECK(strstr(s_last, "no answer (a save state was loaded, "), "%s", s_last);
    t = run(&s, t, 39);
    CHECK(s_with == w2, "timed right after the load");
    run(&s, t, 200);
    CHECK(!s_j.off, "not timed again after the load: %s", s_last);
    printf("a pipeline missing:\n");
    start();
    Stream nr = s;
    nr.notReady = true;
    run(&nr, 0.0, 300);
    CHECK(s_with == 0 && s_j.serial == 0, "a trial with a pipeline missing");
    printf("no picture to compare:\n");
    start();
    Stream un = s;
    un.uncounted = true;
    run(&un, 0.0, 1000);
    CHECK(s_j.off && s_nLines == 1 && strstr(s_last, "too few pictures could be compared") &&
              s_with <= RD_PP_GIVE_UP / 2u,
          "%u with it: %s", (unsigned)s_with, s_last);
}

/* scenes too short for an answer, the pre-pass the dearer: every trial is cut
   short, by the scenery's end, a loaded state and the stage's end in turn */
static void testCutShort(void)
{
    printf("every scene cuts its trial short:\n");
    start();
    Stream s = {118, 21, 20, 20, 0.05, 0, 0, 10, false, false};
    double t = 0.0;
    uint32_t w = 0;
    s_quiet = true;
    for (int k = 0; k < 60; k++) { /* stages 10 to 13 in turn, five visits each */
        s.stage = 10 + k / 3 % 4;
        t = run(&s, t, 60); /* 2 s of start, then 20 pictures: two pairs */
        if (k % 3 == 0) {
            rd_pp_scenery(&s_j, false, t);
            rd_pp_scenery(&s_j, true, t);
        } else if (k % 3 == 1) {
            rd_pp_break(&s_j, "a save state was loaded", t);
        }
        if (k == 11) {
            w = s_with; /* each of the four visited once */
        }
    }
    s_quiet = false;
    CHECK(s_j.serial == 4u * RD_PP_CUTS && s_j.trials == 0 && s_j.off && !s_j.answered,
          "%u trials in four stages", (unsigned)s_j.serial);
    CHECK(s_with == w && w <= 4u * RD_PP_CUTS * 12u, "%u pictures with it, %u after one visit each",
          (unsigned)s_with, (unsigned)w);
    CHECK(!rd_pp_may_time(&s_j) && rd_pp_may_on(&s_j) && rd_pp_way(&s_j) == RD_PP_WAY_OFF_UNTIMED,
          "a later stage's trial may still come");
    const char *none = rd_pp_why_none(&s_j, t, true);
    CHECK(strcmp(none, "this stage's trials were cut short: the next stage's turn") == 0, "%s",
          none);
    s.stage = 30;
    run(&s, t, 200);
    CHECK(s_j.settled && s_j.off && s_j.trials == 1, "a stage that lasts: %s", s_last);

    printf("eight stages given up:\n");
    start();
    s.uncounted = true;
    t = 0.0;
    s_quiet = true;
    for (int k = 0; k < 9; k++) {
        CHECK(rd_pp_way(&s_j) == (k < 8 ? RD_PP_WAY_OFF_UNTIMED : RD_PP_WAY_OFF_NEVER),
              "after %d stages: way %d", k, (int)rd_pp_way(&s_j));
        s.stage = 10 + k;
        t = run(&s, t, 400);
    }
    s_quiet = false;
    CHECK(s_j.serial == RD_PP_TRIALS && !rd_pp_may_on(&s_j), "%u trials", (unsigned)s_j.serial);
    rd_pp_forget(&s_j, true);
    CHECK(rd_pp_way(&s_j) == RD_PP_WAY_OFF_UNTIMED && s_j.cut[10] == 0, "a renderer made again");
    rd_pp_stop(&s_j, "the GPU's own sign of a hang", false);
    CHECK(rd_pp_way(&s_j) == RD_PP_WAY_OFF_NEVER, "after a stop: way %d", (int)rd_pp_way(&s_j));
}

/* the clock's step ahead in one picture, wherever in the trial: medians */
static void testStep(void)
{
    s_quiet = true;
    int wrong = 0;
    for (int at = 1; at < 200; at++) {
        for (int dearer = 0; dearer < 2; dearer++) {
            Stream s = {dearer ? 115 : 85, 100, 20, 20, 0.02, 0, 0, 10, false, false};
            s.stepAt = at;
            start();
            run(&s, 0.0, 400);
            wrong += !s_j.answered || s_j.off != (dearer != 0);
        }
    }
    s_quiet = false;
    CHECK(wrong == 0, "a step of 3.94 s in one picture changed %d of 398 answers", wrong);
}

/* new stage after new stage, each left before a trial gives up, the camera
   moving all the time so that no pair is kept */
static void testCutCap(void)
{
    printf("forty stages, each left early under a moving camera:\n");
    start();
    Stream s = {118, 21, 20, 20, 0.05, 0, 0, 10, false, false};
    double t = 0.0;
    s_quiet = true;
    s_nCutCap = 0;
    s_moving = true;
    const uint32_t serial = s_j.serial;
    for (int k = 0; k < 40; k++) {
        s.stage = 10 + k;
        t = run(&s, t, 300);
    }
    s_quiet = s_moving = false;
    const unsigned n = (unsigned)(s_j.serial - serial);
    printf("  %u trials, %u pictures with it\n", n, (unsigned)s_with);
    CHECK(!s_j.answered && s_j.off, "an answer: %s", s_last);
    CHECK(n == 2u * RD_PP_TRIALS, "%u trials begun, %u wanted", n, 2u * RD_PP_TRIALS);
    CHECK(s_nCutCap == 1, "%d lines that cuts count now, 1 wanted", s_nCutCap);
    CHECK(!rd_pp_may_on(&s_j) && rd_pp_way(&s_j) == RD_PP_WAY_OFF_NEVER, "way %d",
          (int)rd_pp_way(&s_j));
    rd_pp_forget(&s_j, true);
    CHECK(rd_pp_may_on(&s_j), "a renderer made again is not timed");
}

static void testStages(void)
{
    printf("stages:\n");
    start();
    Stream a = {85, 100, 20, 20, 0.01, 0, 0, 10, false, false};
    Stream b = {115, 100, 20, 20, 0.01, 0, 0, 11, false, false};
    double t = run(&a, 0.0, 300);
    CHECK(!s_j.off && s_j.trials == 1, "stage 10");
    t = run(&b, t, 200); /* 10 s: under RD_PP_GAP_MS */
    CHECK(!s_j.off && s_j.trials == 1, "a trial too soon after the last");
    t = run(&b, t, 1400);
    CHECK(s_j.off && s_j.trials == 2, "stage 11: %s", s_last);
    const uint32_t w = s_with;
    t = run(&a, t, 100);
    CHECK(!s_j.off && s_j.trials == 2 && s_with == w + 100u, "stage 10 again: its own answer");
    t = run(&b, t, 1500);
    CHECK(s_j.off && s_j.trials == 2, "stage 11 again");
    for (int k = 0; k < 12; k++) {
        a.stage = 20 + k;
        t = run(&a, t, 1500);
    }
    CHECK(s_j.trials == RD_PP_TRIALS && !s_j.off, "%u trials", (unsigned)s_j.trials);
    printf("a renderer made again:\n");
    rd_pp_forget(&s_j, true);
    CHECK(s_j.off && s_j.nMem == 0 && s_j.trials == 0, "forgotten");
    rd_pp_scenery(&s_j, true, t);
    t = run(&a, t, 400);
    CHECK(!s_j.off && s_j.answered, "not timed on the new renderer: %s", s_last);
    printf("the GPU's own sign of a hang, then a renderer made again:\n");
    start();
    t = run(&a, 0.0, 60);
    CHECK(s_j.t.active, "no trial");
    rd_pp_stop(&s_j, "the GPU's own sign of a hang", false);
    lines();
    uint32_t w2 = s_with;
    t = run(&a, t, 500);
    CHECK(s_with == w2 && s_j.off && strstr(s_last, "no answer (the GPU's own sign of a hang, "),
          "%s", s_last);
    const char *none = rd_pp_why_none(&s_j, t, true);
    CHECK(strcmp(none, "no more on this renderer: the GPU's own sign of a hang") == 0, "%s", none);
    rd_pp_forget(&s_j, true);
    rd_pp_scenery(&s_j, true, t);
    t = run(&a, t, 400);
    CHECK(!s_j.off && s_j.answered, "the stop outlived its renderer: %s", s_last);
    printf("a device loss, then a renderer made again:\n");
    start();
    t = run(&a, 0.0, 60);
    CHECK(s_j.t.active, "no trial");
    rd_pp_stop(&s_j, "the graphics device was lost", true);
    lines();
    w2 = s_with;
    t = run(&a, t, 500);
    CHECK(s_with == w2 && s_j.off && strstr(s_last, "the graphics device was lost"), "%s", s_last);
    rd_pp_forget(&s_j, true);
    rd_pp_scenery(&s_j, true, t);
    t = run(&a, t, 500);
    CHECK(s_with == w2 && s_j.off, "timed after a device loss");
    none = rd_pp_why_none(&s_j, t, true);
    CHECK(strcmp(none, "no more on this start: the graphics device was lost") == 0, "%s", none);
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
    CHECK(strcmp(none, "no play, cutscene or title scene now") == 0, "%s", none); /* no stage yet */
    for (int i = 0; i < 400; i++) {
        const RdPpTag tag = rd_pp_begin(&s_j, 10, t, false, t >= 12000.0);
        if (i == 5) {
            none = rd_pp_why_none(&s_j, t, false);
            CHECK(strcmp(none, "the scenery has just begun") == 0, "%s", none);
        } else if (i == 30) {
            none = rd_pp_why_none(&s_j, t, false);
            CHECK(strstr(none, "every pipeline made") != NULL, "%s", none);
        } else if (i == 80) {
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
    CHECK(strcmp(l, "VU pre-pass in play: off (no answer yet); pictures with it: 2, GPU 205.0 ms, "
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
    testClear();
    testWhere();
    testCutShort();
    testStep();
    testCutCap();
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
