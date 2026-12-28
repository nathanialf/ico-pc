/*
 * port/platform/test/speed_group_test.c
 *
 * The game steps of one pace (speed_group.h), over a host loop on a clock of
 * the test's own: a step costs what the case says, the pace sleeps to the
 * deadline and adds a period, as window_present_pace does.
 *   same     1x: the loop's steps begin at the same nanoseconds as the loop
 *            without the rule, at 50 and 59.94 Hz, on a quick and on a slow
 *            device with hitches; one step a pace, no block line;
 *   factor   2x, 3x, 4x on a quick device: that many steps every pace, the
 *            paces the disc's rate, so the ticks of a displayed picture grow
 *            and the pictures stay;
 *   slow     a device with time for 2.5 steps asked for 4x: the paces keep
 *            the disc's rate, 2 steps each, none late; one whose single step
 *            does not fit has exactly 1x's schedule;
 *   rate     the pictures a second at 2x to 4x against 1x's, through the
 *            window's own vsync lock (pace_lock_vsync) at 60 and 120
 *            pictures, for step costs of 2 to 12 ms, even and heavy and
 *            light in turn, and the steps made beside them at least what
 *            fits; the same on a paced loop without the lock;
 *   pictures the pictures wanted a period for a cap and a display;
 *   switch   on and off in the middle of a run: from the next step;
 *   gate     Original's due time and one picture a group, a keep frame always;
 *   words    the block's line and its counts.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "pace_policy.h"
#include "speed_group.h"

static int failures;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: %s: ", __FILE__, __LINE__, #cond);                                 \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

#define PAL_NS 20000000ull
#define NTSC_NS 16683333ull
#define MS 1000000ull
#define US 1000ull

static const SpeedPictures kNoPics; /* a step that makes its own picture */

typedef struct Run {
    unsigned steps, paces;
    uint64_t end, lateMax;
    uint64_t hash; /* of the steps' start times */
} Run;

/* the cost of step i: base, a hitch of `hitch` every 97th */
static uint64_t cost_of(unsigned i, uint64_t base, uint64_t hitch)
{
    return base + (i % 97u == 50u ? hitch : 0u);
}

/* factor 0: the loop without the rule */
static Run run(SpeedGroup *g, int factor, unsigned paces, uint64_t period, uint64_t base,
               uint64_t hitch)
{
    Run r = {0, 0, 0, 0, 1469598103934665603ull};
    uint64_t now = 1000 * MS, due = now;

    if (factor != 0) {
        speed_group_start(g, now);
    }
    while (r.paces < paces) {
        r.hash = (r.hash ^ now) * 1099511628211ull;
        now += cost_of(r.steps, base, hitch);
        r.steps++;
        if (factor != 0 && speed_group_more(g, factor, now, due, period, kNoPics)) {
            continue;
        }
        due += period;
        now = now < due ? due : now;
        r.lateMax = now - due > r.lateMax ? now - due : r.lateMax;
        r.paces++;
        if (factor != 0) {
            speed_group_start(g, now);
        }
    }
    r.end = now;
    return r;
}

static void test_same(void)
{
    static const uint64_t periods[2] = {PAL_NS, NTSC_NS};
    static const uint64_t costs[3][2] = {{2 * MS, 0}, {9 * MS, 70 * MS}, {25 * MS, 5 * MS}};

    for (int p = 0; p < 2; p++) {
        for (int c = 0; c < 3; c++) {
            SpeedGroup g;
            char line[160];

            memset(&g, 0, sizeof(g));
            const Run was = run(NULL, 0, 1000, periods[p], costs[c][0], costs[c][1]);
            const Run now = run(&g, 1, 1000, periods[p], costs[c][0], costs[c][1]);

            CHECK(was.hash == now.hash && was.steps == now.steps && was.end == now.end,
                  "period %d cost %d: 1x is another schedule (%u steps, %u)", p, c, now.steps,
                  was.steps);
            CHECK(now.steps == now.paces && g.last == 1, "one step a pace");
            CHECK(speed_group_block(&g, line, sizeof(line)) == 0 && line[0] == '\0',
                  "1x has no line (%s)", line);
        }
    }
}

static void test_factor(void)
{
    for (int f = 2; f <= 4; f++) {
        SpeedGroup g;

        memset(&g, 0, sizeof(g));
        const Run one = run(NULL, 0, 600, NTSC_NS, 2 * MS, 0);
        const Run r = run(&g, f, 600, NTSC_NS, 2 * MS, 0);

        CHECK(r.steps == 600u * (unsigned)f, "%dx: %u steps in 600 paces", f, r.steps);
        CHECK(r.end == one.end, "%dx: the paces keep real time", f);
        CHECK(g.made == g.wanted && g.held == 0 && g.last == f, "%dx: all made (%u of %u)", f,
              g.made, g.wanted);
    }
}

static void test_slow(void)
{
    SpeedGroup g;
    const uint64_t cost = NTSC_NS * 10 / 25;

    memset(&g, 0, sizeof(g));
    const Run r = run(&g, 4, 1000, NTSC_NS, cost, 0);
    const double per = (double)r.steps / (double)r.paces;

    CHECK(per >= 2.0 && per < 2.01, "4x with time for 2.5 steps: %.3f a pace", per);
    CHECK(r.lateMax <= cost, "at most one step late (%llu us)",
          (unsigned long long)(r.lateMax / 1000));
    CHECK(r.end - 1000 * MS <= 1000 * NTSC_NS + cost, "the disc's rate kept in real time");
    CHECK(g.made == r.steps && g.wanted == 4000 && g.held > 0, "counted: %u of %u, %u held", g.made,
          g.wanted, g.held);

    /* one step alone is over the period: the factor adds nothing */
    memset(&g, 0, sizeof(g));
    const Run was = run(NULL, 0, 500, NTSC_NS, 25 * MS, 0);
    const Run now = run(&g, 4, 500, NTSC_NS, 25 * MS, 0);
    CHECK(was.hash == now.hash && now.steps == 500, "a step over the period: 1x's schedule (%u)",
          now.steps);
}

static void test_switch(void)
{
    SpeedGroup g;

    memset(&g, 0, sizeof(g));
    CHECK(!speed_group_more(&g, 1, 5, 1, 100, kNoPics), "1x");
    /* on: from the next step */
    CHECK(speed_group_more(&g, 3, 5, 1, 100, kNoPics) &&
              speed_group_more(&g, 3, 6, 1, 100, kNoPics) &&
              !speed_group_more(&g, 3, 7, 1, 100, kNoPics) && g.last == 3,
          "3x: three steps");
    /* off in a group: it ends at the step it has, nothing owed */
    CHECK(speed_group_more(&g, 4, 5, 1, 100, kNoPics) &&
              !speed_group_more(&g, 1, 6, 1, 100, kNoPics) && g.last == 2,
          "off after two of four (%d)", g.last);
    CHECK(!speed_group_more(&g, 1, 5, 1, 100, kNoPics) && g.last == 1, "and 1x again");
    CHECK(g.made == g.wanted, "a switch is no shortfall (%u of %u)", g.made, g.wanted);
    /* up in a group: the next group's */
    CHECK(speed_group_more(&g, 2, 5, 1, 100, kNoPics) &&
              !speed_group_more(&g, 4, 6, 1, 100, kNoPics) && g.last == 2,
          "4x asked for in a group of two");
    /* the due time not known: one step */
    CHECK(!speed_group_more(&g, 4, 5, 0, 100, kNoPics) && g.last == 1, "no due time: one step");
}

static void test_gate(void)
{
    SpeedGroup g;

    memset(&g, 0, sizeof(g));
    /* 1x, and a group's first step: as they are */
    CHECK(speed_group_due(&g, 1000, 100) == 1000 && !speed_group_leave(&g, false), "1x");
    speed_group_shown(&g);
    CHECK(!speed_group_leave(&g, false), "one step never leaves a frame out");
    (void)speed_group_more(&g, 1, 5, 1, 100, kNoPics);
    /* a further step: judged by the group's end */
    CHECK(speed_group_more(&g, 4, 5, 1, 100, kNoPics), "the first of four");
    CHECK(speed_group_due(&g, 1000, 100) == 1100 && speed_group_due(&g, 0, 100) == 0,
          "the group's end");
    CHECK(!speed_group_leave(&g, false), "its first picture is shown");
    speed_group_shown(&g);
    CHECK(speed_group_more(&g, 4, 6, 1, 100, kNoPics) && speed_group_leave(&g, false) &&
              !speed_group_leave(&g, true),
          "the second left out, a keep frame never");
    (void)speed_group_more(&g, 4, 7, 1, 100, kNoPics);
    CHECK(!speed_group_more(&g, 4, 8, 1, 100, kNoPics) && !speed_group_leave(&g, false),
          "the next group shows again");
}

static void test_words(void)
{
    SpeedGroup g;
    char line[160];

    memset(&g, 0, sizeof(g));
    for (int i = 0; i < 3; i++) {
        (void)speed_group_more(&g, 2, 5, 1, 100, kNoPics);
        (void)speed_group_more(&g, 2, 6, 1, 100, kNoPics);
    }
    (void)speed_group_more(&g, 2, 200, 1, 100, kNoPics); /* no time for the second */
    CHECK(speed_group_block(&g, line, sizeof(line)) == strlen(line) &&
              strcmp(line, "2x: 7 of 8 steps made, 1.75 times the disc's speed; 1 of 4 periods had "
                           "no time for the rest") == 0,
          "(%s)", line);
    CHECK(speed_group_block(&g, line, sizeof(line)) == 0, "the counts start again (%s)", line);
}

/* --- the pictures' rate -------------------------------------------------------- */

typedef struct Window {
    uint64_t t;
    uint64_t handNs, pictureNs; /* a present's own time; the render thread's picture */
    uint64_t readyAt;           /* the picture before is done */
    uint64_t wait;              /* what the last present waited for it */
    unsigned pics;
} Window;

static uint64_t w_now(void *u)
{
    return ((Window *)u)->t;
}

static bool w_present(void *u, float a)
{
    Window *w = u;

    (void)a;
    w->wait = w->readyAt > w->t ? w->readyAt - w->t : 0;
    w->t += w->wait + w->handNs;
    w->readyAt = w->t + w->pictureNs;
    w->pics++;
    return true;
}

static void w_sleep(void *u, uint64_t ns)
{
    Window *w = u;

    w->t = w->t < ns ? ns : w->t;
}

static uint64_t w_waited(void *u, uint64_t costNs)
{
    (void)costNs;
    return ((Window *)u)->wait;
}

typedef struct Rate {
    double fps, steps, late; /* pictures a second; steps a pace; the part of the paces late */
} Rate;

/* 20 s of the window: steps heavy and light in turn, a pace by the vsync lock
   of n pictures (n 0: one picture, then a sleep to the deadline, the timer
   path at a cap of 60) */
static Rate rate_of(int factor, unsigned n, uint64_t heavy, uint64_t light, uint64_t handNs,
                    uint64_t pictureNs)
{
    const unsigned count = n > 1 ? n : 1, paces = 1200;
    const uint64_t begin = 1000 * MS;
    const SpeedPictures pics = {handNs, pictureNs > handNs ? pictureNs : handNs, count};
    Window w = {begin, handNs, pictureNs, 0, 0, 0};
    const PaceLockIo io = {&w,   w_now, w_present, w_sleep,  NULL,
                           NULL, NULL,  NULL,      w_waited, w_waited};
    PaceLock L;
    SpeedGroup g;
    unsigned steps = 0, late = 0;
    uint64_t due = begin;

    memset(&g, 0, sizeof(g));
    memset(&L, 0, sizeof(L));
    if (n != 0) {
        pace_lock_reset(&L, n, NTSC_NS / count, NTSC_NS, due, false, PACE_CLOCK_KIND_NONE);
    }
    speed_group_start(&g, w.t);
    for (unsigned p = 0; p < paces;) {
        w.t += steps++ % 2 == 0 ? heavy : light;
        if (speed_group_more(&g, factor, w.t, due, NTSC_NS, pics)) {
            continue;
        }
        if (n != 0) {
            L.stepNs = heavy;
            due = pace_lock_vsync(&L, &io, true);
        } else {
            due += NTSC_NS;
            if (w.t < due) { /* no picture for a step already late */
                (void)w_present(&w, 1.0f);
            }
            w_sleep(&w, due);
        }
        late += w.t > due + 100 * US ? 1u : 0u;
        speed_group_start(&g, w.t);
        p++;
    }
    return (Rate){(double)w.pics * 1e9 / (double)(w.t - begin), (double)steps / paces,
                  (double)late / paces};
}

static void test_rate(void)
{
    /* heavy and light, us */
    static const uint64_t costs[][2] = {{2000, 2000}, {4000, 4000}, {5000, 5000},
                                        {6500, 6500}, {9000, 9000}, {12000, 12000},
                                        {9000, 1000}, {12000, 500}, {5000, 1500}};
    const uint64_t hand = 300 * US, picture = 3 * MS;

    for (unsigned n = 0; n <= 2; n++) {
        for (size_t c = 0; c < sizeof(costs) / sizeof(costs[0]); c++) {
            const uint64_t heavy = costs[c][0] * US, light = costs[c][1] * US;
            const Rate one = rate_of(1, n, heavy, light, hand, picture);

            CHECK(one.fps > (n == 2 ? 119.0 : 59.0) * 0.99, "1x: %.1f pictures a second", one.fps);
            for (int f = 2; f <= 4; f++) {
                const Rate r = rate_of(f, n, heavy, light, hand, picture);
                /* whole pairs of steps that fit beside the pictures */
                const double room = (double)(NTSC_NS - hand - (n > 1 ? picture : 0));
                double fits = 2.0 * (double)(int)(room / (double)(heavy + light));

                fits = fits < 1.0 ? 1.0 : fits;
                fits = fits > (double)f ? (double)f : fits;
                CHECK(r.fps >= 0.98 * one.fps,
                      "%dx, %u pictures a step, steps of %.1f and %.1f ms: %.1f pictures a "
                      "second, 1x has %.1f",
                      f, n, (double)heavy / 1e6, (double)light / 1e6, r.fps, one.fps);
                CHECK(r.steps >= 0.98 * fits,
                      "%dx, %u pictures a step, steps of %.1f and %.1f ms: %.2f steps a pace, "
                      "%.0f fit",
                      f, n, (double)heavy / 1e6, (double)light / 1e6, r.steps, fits);
                CHECK(r.late < 0.01, "%dx, %u, %.1f ms: %.3f of the paces late", f, n,
                      (double)heavy / 1e6, r.late);
            }
        }
    }
    {
        /* a present of 6 ms on the game's own thread leaves less: 1x's pictures still */
        const Rate one = rate_of(1, 2, 4 * MS, 4 * MS, 6 * MS, 0);
        const Rate two = rate_of(2, 2, 4 * MS, 4 * MS, 6 * MS, 0);

        CHECK(two.fps >= 0.98 * one.fps && two.late < 0.01,
              "presents of 6 ms: %.1f, 1x has %.1f; %.3f of the paces late", two.fps, one.fps,
              two.late);
    }
    {
        /* a long step (a load) is no reason to hold the groups after it */
        SpeedGroup g;

        memset(&g, 0, sizeof(g));
        const Run r = run(&g, 2, 970, NTSC_NS, 2 * MS, 60 * MS);
        const double per = (double)r.steps / (double)r.paces;

        CHECK(per > 1.85, "hitches: %.3f steps a pace", per);
    }
}

static void test_pictures(void)
{
    CHECK(speed_group_pictures(60, 16666667, NTSC_NS) == 1, "60 on 60 Hz");
    CHECK(speed_group_pictures(60, 8333333, NTSC_NS) == 1, "60 on 120 Hz");
    CHECK(speed_group_pictures(120, 8333333, NTSC_NS) == 2, "120 on 120 Hz");
    CHECK(speed_group_pictures(120, 16666667, NTSC_NS) == 1, "120 on 60 Hz");
    CHECK(speed_group_pictures(0, 16666667, NTSC_NS) == 1, "uncapped on 60 Hz");
    CHECK(speed_group_pictures(0, 6944444, NTSC_NS) == 3, "uncapped on 144 Hz: 2.4");
    CHECK(speed_group_pictures(60, 16666667, PAL_NS) == 2, "60 on 50 ticks: 1.2");
    CHECK(speed_group_pictures(30, 16666667, NTSC_NS) == 1, "30");
    CHECK(speed_group_pictures(0, 0, NTSC_NS) == 1, "a display not known");
}

/* what the window measured, as window_present.c hands it on */
static void test_measured(void)
{
    /* no render thread: a 9 ms present, 6 of it waits, on 144 Hz uncapped */
    SpeedPictures p = speed_group_measured(9 * MS, 6 * MS, 0, 0, 0, 6944444, NTSC_NS);

    CHECK(p.firstNs == 3 * MS && p.eachNs == 3 * MS && p.count == 3, "%llu %llu %u",
          (unsigned long long)p.firstNs, (unsigned long long)p.eachNs, p.count);
    /* its picture takes longer than the hand-over: the next present waits */
    p = speed_group_measured(9 * MS, 6 * MS, 11 * MS, 2 * MS, 60, 16666667, PAL_NS);
    CHECK(p.firstNs == 3 * MS && p.eachNs == 9 * MS && p.count == 2, "%llu %llu %u",
          (unsigned long long)p.firstNs, (unsigned long long)p.eachNs, p.count);
    /* and one that does not */
    p = speed_group_measured(9 * MS, 6 * MS, 5 * MS, 2 * MS, 30, 16666667, NTSC_NS);
    CHECK(p.firstNs == 3 * MS && p.eachNs == 3 * MS && p.count == 1, "%llu %llu %u",
          (unsigned long long)p.firstNs, (unsigned long long)p.eachNs, p.count);
    /* a wait read as longer than the present: no time, never a wrapped one */
    p = speed_group_measured(2 * MS, 3 * MS, 0, 0, 60, 16666667, NTSC_NS);
    CHECK(p.firstNs == 0 && p.eachNs == 0 && p.count == 1, "%llu %llu %u",
          (unsigned long long)p.firstNs, (unsigned long long)p.eachNs, p.count);
}

int main(void)
{
    test_same();
    test_factor();
    test_slow();
    test_switch();
    test_gate();
    test_words();
    test_rate();
    test_pictures();
    test_measured();
    printf("speed_group_test: %s\n", failures ? "failed" : "ok");
    return failures ? 1 : 0;
}
