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
 *   rate     the speed reached and the pictures a second through the window's own
 *            vsync lock (pace_lock_vsync, pace_lock_pass) at 60 and 120 pictures
 *            and on a paced loop without it, at 50 and 59.94 Hz, where a step
 *            that begins a game frame waits for the picture's reads: a phone's
 *            heavy room (12 ms a tick, 15 ms of reads) plays at 2x when 2x is
 *            asked; pictures of 25 ms beside steps of 6 ms, on the render thread
 *            or on the game's own; a quick device keeps its pictures; no device
 *            is slower than at 1x, the pictures never stop, the audio gets one
 *            vsync a period;
 *   pass     the lock's grid over periods with no picture: the due times of the
 *            same number of vsyncs;
 *   switch   on and off in the middle of a run: from the next step;
 *   gate     Original's due time and one picture a group, none waited for, a
 *            keep frame always;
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
        speed_group_start(g, now, 0);
    }
    while (r.paces < paces) {
        r.hash = (r.hash ^ now) * 1099511628211ull;
        now += cost_of(r.steps, base, hitch);
        r.steps++;
        if (factor != 0 && speed_group_more(g, factor, now, due, period, 0, 0)) {
            continue;
        }
        due += period * (factor != 0 ? g->periods : 1u);
        now = now < due ? due : now;
        r.lateMax = now - due > r.lateMax ? now - due : r.lateMax;
        r.paces++;
        if (factor != 0) {
            speed_group_start(g, now, 0);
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
        CHECK(g.made == g.wanted && g.cut == 0 && g.last == f, "%dx: all made (%u of %u)", f,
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
    CHECK(g.made == r.steps && g.wanted == 4000 && g.cut > 0, "counted: %u of %u, %u held", g.made,
          g.wanted, g.cut);

    /* one step alone is over the period: the factor adds nothing */
    memset(&g, 0, sizeof(g));
    const Run was = run(NULL, 0, 500, NTSC_NS, 26 * MS, 0);
    const Run now = run(&g, 4, 500, NTSC_NS, 26 * MS, 0);
    CHECK(was.hash == now.hash && now.steps == 500, "a step over the period: 1x's schedule (%u)",
          now.steps);
}

static void test_switch(void)
{
    SpeedGroup g;

    memset(&g, 0, sizeof(g));
    CHECK(!speed_group_more(&g, 1, 5, 1, 100, 0, 0), "1x");
    /* on: from the next step */
    CHECK(speed_group_more(&g, 3, 5, 1, 100, 0, 0) && speed_group_more(&g, 3, 6, 1, 100, 0, 0) &&
              !speed_group_more(&g, 3, 7, 1, 100, 0, 0) && g.last == 3,
          "3x: three steps");
    /* off in a group: it ends at the step it has, nothing owed */
    CHECK(speed_group_more(&g, 4, 5, 1, 100, 0, 0) && !speed_group_more(&g, 1, 6, 1, 100, 0, 0) &&
              g.last == 2,
          "off after two of four (%d)", g.last);
    CHECK(!speed_group_more(&g, 1, 5, 1, 100, 0, 0) && g.last == 1, "and 1x again");
    CHECK(g.made == g.wanted, "a switch is no shortfall (%u of %u)", g.made, g.wanted);
    /* up in a group: the next group's */
    CHECK(speed_group_more(&g, 2, 5, 1, 100, 0, 0) && !speed_group_more(&g, 4, 6, 1, 100, 0, 0) &&
              g.last == 2,
          "4x asked for in a group of two");
    /* down in a group, still above 1x: the group's from there */
    CHECK(speed_group_more(&g, 4, 5, 1, 100, 0, 0) && !speed_group_more(&g, 2, 6, 1, 100, 0, 0) &&
              g.last == 2,
          "4x to 2x in a group");
    /* the due time not known: one step */
    CHECK(!speed_group_more(&g, 4, 5, 0, 100, 0, 0) && g.last == 1, "no due time: one step");
}

static void test_gate(void)
{
    SpeedGroup g;

    memset(&g, 0, sizeof(g));
    /* 1x, and a group's first step: as they are */
    CHECK(speed_group_due(&g, 1000, 100) == 1000 && !speed_group_leave(&g, false, false), "1x");
    speed_group_shown(&g);
    CHECK(!speed_group_leave(&g, false, false), "one step never leaves a frame out");
    (void)speed_group_more(&g, 1, 5, 1, 100, 0, 0);
    /* a further step: judged by the group's end */
    CHECK(speed_group_more(&g, 4, 5, 1, 100, 0, 0), "the first of four");
    CHECK(speed_group_due(&g, 1000, 100) == 1600 && speed_group_due(&g, 0, 100) == 0,
          "the group's latest end");
    CHECK(!speed_group_leave(&g, false, false), "its first picture is shown");
    CHECK(speed_group_leave(&g, false, true) && !speed_group_leave(&g, true, true),
          "not while the one before is under way, a keep frame even then");
    speed_group_shown(&g);
    CHECK(speed_group_more(&g, 4, 6, 1, 100, 0, 0) && speed_group_leave(&g, false, false) &&
              !speed_group_leave(&g, true, false),
          "the second left out, a keep frame never");
    (void)speed_group_more(&g, 4, 7, 1, 100, 0, 0);
    CHECK(!speed_group_more(&g, 4, 8, 1, 100, 0, 0) && !speed_group_leave(&g, false, false),
          "the next group shows again");
}

static void test_words(void)
{
    SpeedGroup g;
    char line[224];

    memset(&g, 0, sizeof(g));
    for (int i = 0; i < 3; i++) {
        (void)speed_group_more(&g, 2, 5, 1, 100, 0, 0);
        (void)speed_group_more(&g, 2, 6, 1, 100, 0, 0);
    }
    speed_group_start(&g, 1, 0);
    (void)speed_group_more(&g, 2, 161, 1, 100, 0, 0); /* a step over the period: alone */
    CHECK(speed_group_block(&g, line, sizeof(line)) == strlen(line) &&
              strcmp(line, "2x: 7 of 8 steps made, 1.75 times the disc's speed; a picture after "
                           "each of 4 groups of steps, 4 periods in all and 1 at the longest; 1 "
                           "groups short of steps") == 0,
          "(%s)", line);
    CHECK(speed_group_block(&g, line, sizeof(line)) == 0, "the counts start again (%s)", line);
}

/* --- the pictures' rate -------------------------------------------------------- */

typedef struct Window {
    uint64_t t;
    uint64_t handNs, readsNs; /* a present's own time; the render thread's reads of its picture */
    uint64_t readyAt;         /* the reads of the picture before are done */
    uint64_t wait;            /* what the last present waited for them */
    uint64_t waited;          /* what the game's steps waited for them, in all */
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
    w->readyAt = w->t + w->readsNs;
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
    double fps, speed, late; /* pictures a second; times the disc's; the part of the paces late */
    double heard;            /* the audio's vsyncs a period */
} Rate;

typedef struct Device {
    uint64_t heavy, light; /* a step that begins a game frame and one between, us */
    uint64_t hand, reads;  /* a present on the game's thread, its picture's reads, us */
} Device;

/* 20 s of the window: steps heavy and light in turn, a heavy one after the
   reads of the picture before; a pace by the vsync lock of n pictures (n 0: one
   picture, then a sleep to the deadline, the timer path at a cap of 60) */
static Rate rate_of(int factor, unsigned n, uint64_t period, const Device *d)
{
    const unsigned count = n > 1 ? n : 1;
    const uint64_t begin = 1000 * MS;
    Window w = {begin, d->hand * US, d->reads * US, 0, 0, 0, 0};
    const PaceLockIo io = {&w,   w_now, w_present, w_sleep,  NULL,
                           NULL, NULL,  NULL,      w_waited, w_waited};
    PaceLock L;
    SpeedGroup g;
    unsigned steps = 0, late = 0, heard = 0, paces = 0;
    uint64_t due = begin;

    memset(&g, 0, sizeof(g));
    memset(&L, 0, sizeof(L));
    if (n != 0) {
        pace_lock_reset(&L, n, period / count, period, due, false, PACE_CLOCK_KIND_NONE);
    }
    speed_group_start(&g, w.t, w.waited);
    while (w.t - begin < 20000 * MS) {
        const bool heavy = steps++ % 2 == 0;

        heard += g.quiet ? 0u : 1u;
        if (heavy && w.t < w.readyAt) {
            w.waited += w.readyAt - w.t;
            w.t = w.readyAt;
        }
        w.t += (heavy ? d->heavy : d->light) * US;
        if (speed_group_more(&g, factor, w.t, due, period, w.handNs, w.waited)) {
            continue;
        }
        if (n != 0) {
            (void)pace_lock_pass(&L, g.periods - 1u);
            L.stepNs = speed_group_step_ns(&g);
            L.onePicture = g.periods > 1u;
            due = pace_lock_vsync(&L, &io, true);
        } else {
            due += g.periods * period;
            if (w.t < due) { /* no picture for a step already late */
                (void)w_present(&w, 1.0f);
            }
            w_sleep(&w, due);
        }
        late += w.t > due + 100 * US ? 1u : 0u;
        paces++;
        speed_group_start(&g, w.t, w.waited);
    }
    const double periods = (double)(w.t - begin) / (double)period;

    return (Rate){(double)w.pics * 1e9 / (double)(w.t - begin), (double)steps / periods,
                  (double)late / paces, (double)heard / periods};
}

static void test_rate(void)
{
    static const uint64_t periods[2] = {PAL_NS, NTSC_NS};

    /* what a device must reach at 2x and at 4x (0: the general bounds alone) */
    static const struct {
        Device d;
        double two[2], four[2]; /* at 50 and 59.94 Hz */
    } cases[] = {
        /* a phone in a heavy room (issue 274): steps of 6.2 ms in the mean */
        {{12000, 400, 300, 14600}, {1.9, 1.9}, {2.4, 1.95}},
        /* steps of 6 ms, pictures of 25: on the render thread, on the game's own */
        {{6000, 6000, 300, 25000}, {1.95, 1.85}, {2.4, 1.95}},
        {{6000, 6000, 25000, 0}, {1.95, 1.75}, {2.35, 1.95}},
        /* pictures as long that the steps wait for in no way */
        {{6000, 6000, 300, 0}, {1.98, 1.98}, {2.6, 2.4}},
        /* slow pictures beside quick steps */
        {{2000, 2000, 100000, 0}, {1.95, 1.95}, {3.8, 3.8}},
        {{2000, 2000, 300, 3000}, {1.98, 1.98}, {3.95, 3.95}},
        {{4000, 4000, 300, 3000}, {1.98, 1.98}, {3.9, 3.4}},
        {{4000, 4000, 6000, 0}, {1.98, 1.98}, {3.8, 3.4}},
        {{12000, 500, 300, 3000}, {1.98, 1.95}, {2.7, 2.35}},
        {{9000, 9000, 300, 3000}, {1.9, 1.45}, {0, 0}},
        {{12000, 12000, 300, 3000}, {1.4, 1.25}, {0, 0}},
        {{15500, 15500, 300, 3000}, {0, 0}, {0, 0}},
    };

    for (int p = 0; p < 2; p++) {
        for (unsigned n = 0; n <= 2; n++) {
            for (size_t c = 0; c < sizeof(cases) / sizeof(cases[0]); c++) {
                const Device *d = &cases[c].d;
                const Rate one = rate_of(1, n, periods[p], d);

                for (int f = 2; f <= 4; f++) {
                    const Rate r = rate_of(f, n, periods[p], d);
                    const double want = f == 2   ? cases[c].two[p]
                                        : f == 4 ? cases[c].four[p]
                                                 : cases[c].two[p] * 0.98;
                    /* the longest between two pictures: the group's, a step and
                       a picture over it */
                    const double gap = (double)(SPEED_GROUP_PERIODS(f) * periods[p]) +
                                       (double)((d->heavy + d->hand) * US);
                    const uint64_t all = (d->heavy + d->light) * US * (unsigned)f / 2u +
                                         (d->hand + d->reads) * US * (n > 1 ? n : 1);

#define CASE_WORDS "%.0f Hz, %u pictures a period, %dx, case %u: "
#define CASE_ARGS 1e9 / (double)periods[p], n, f, (unsigned)c
                    CHECK(r.speed >= want, CASE_WORDS "%.2f times the speed, %.2f wanted",
                          CASE_ARGS, r.speed, want);
                    CHECK(r.speed <= f * 1.01, CASE_WORDS "%.2f times the speed", CASE_ARGS,
                          r.speed);
                    CHECK(r.speed >= 0.98 * one.speed, CASE_WORDS "%.2f, slower than 1x (%.2f)",
                          CASE_ARGS, r.speed, one.speed);
                    CHECK(r.fps >= 0.95e9 / gap, CASE_WORDS "%.1f pictures a second", CASE_ARGS,
                          r.fps);
                    CHECK(r.heard > 0.97 && r.heard < 1.01,
                          CASE_WORDS "%.3f vsyncs a period for the audio", CASE_ARGS, r.heard);
                    if (all < periods[p] / 10u * 9u) {
                        /* all of it fits a period: a picture in each */
                        CHECK(r.fps >= 0.98e9 / (double)periods[p] && r.speed >= 0.98 * f &&
                                  r.late < 0.01,
                              CASE_WORDS "%.1f pictures a second, %.2f times the speed, %.3f late",
                              CASE_ARGS, r.fps, r.speed, r.late);
                    }
                }
            }
        }
    }
    {
        /* a long step (a load) is no reason to hold the groups after it */
        SpeedGroup g;

        memset(&g, 0, sizeof(g));
        const Run r = run(&g, 2, 970, NTSC_NS, 2 * MS, 60 * MS);
        const double per = (double)r.steps / (double)g.spans;

        CHECK(per > 1.85, "hitches: %.3f steps a period", per);
    }
}

static void test_pass(void)
{
    /* slots of 16.6667 ms and a third: the fractions kept */
    PaceLock a, b;
    Window w = {1000 * MS, 0, 0, 0, 0, 0, 0};
    const PaceLockIo io = {&w,   w_now, w_present, w_sleep,  NULL,
                           NULL, NULL,  NULL,      w_waited, w_waited};
    uint64_t due = 0;

    memset(&a, 0, sizeof(a));
    memset(&b, 0, sizeof(b));
    pace_lock_reset(&a, 2, 8333333, NTSC_NS, w.t, false, PACE_CLOCK_KIND_NONE);
    pace_lock_reset(&b, 2, 8333333, NTSC_NS, w.t, false, PACE_CLOCK_KIND_NONE);
    for (int i = 0; i < 7; i++) {
        due = pace_lock_vsync(&a, &io, true);
    }
    CHECK(pace_lock_pass(&b, 0) == 1000 * MS, "none passed");
    CHECK(pace_lock_pass(&b, 7) == due && b.due == a.due && b.steps == a.steps &&
              b.rateSteps == a.rateSteps && b.resyncs == 0,
          "seven periods: due %llu, %llu", (unsigned long long)b.due, (unsigned long long)due);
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
    test_pass();
    printf("speed_group_test: %s\n", failures ? "failed" : "ok");
    return failures ? 1 : 0;
}
