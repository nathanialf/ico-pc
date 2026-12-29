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
 *            or on the game's own; a tick of 26 ms still gains; a quick device
 *            keeps its pictures; no device is slower than at 1x, the pictures
 *            never stop, the audio gets one vsync a period.  The speed each has to
 *            reach is worked out from the rule (wanted);
 *   fifo     a 50 Hz disc under FIFO on a 60 Hz display, through the timer path's
 *            own pace_timer_next: its hold of a picture that would run past the
 *            deadline is not taken by group after group;
 *   pause    a swapchain made again in a group: the same groups as without it;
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
    /* 260 after a step of 1: the two fill two periods: alone */
    (void)speed_group_more(&g, 2, 261, 1, 100, 0, 0);
    CHECK(speed_group_block(&g, line, sizeof(line)) == strlen(line) &&
              strcmp(line, "2x: 7 of 8 steps made, 1.75 times the disc's speed; 4 groups of steps, "
                           "4 periods in all and 1 at the longest; 0 groups short of steps, 1 of "
                           "one step (too long for any speed to gain)") == 0,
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
    const PaceLockIo io = {&w,   w_now, w_present, w_sleep,  NULL, NULL,
                           NULL, NULL,  w_waited,  w_waited, NULL, NULL};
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
            if (w.t < due + period) { /* none for a step a period late (pace_late_skip) */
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

/* The speed the rule owes a device, from its arithmetic alone.  The longest
   group has L = SPEED_GROUP_PERIODS periods: the picture's reads are waited for
   once, then steps run while they end within it.  Those steps over the whole
   periods they and the next picture reach into are that group's speed.  A group
   may end before it with three quarters of its time in steps: that share of a
   period over the mean step.  The lower of the two, N at most, 1x at least.
   Example, the phone's room at 2x and 59.94 Hz: 14.6 ms of reads and four ticks
   of 12.4 are 64.2 of 66.7 ms, 8 steps in 4 periods: 2; three quarters of
   16.68 / 6.2 are 2.02. */
static double wanted(int factor, uint64_t period, const Device *d)
{
    const uint64_t most = SPEED_GROUP_PERIODS(factor) * period;
    const double share = 0.75 * 2.0 * (double)period / (double)((d->heavy + d->light) * US);
    uint64_t t = d->reads * US;
    unsigned steps = 0;

    for (;;) {
        const uint64_t cost = (steps % 2 == 0 ? d->heavy : d->light) * US;

        if (t + cost > most || steps >= SPEED_GROUP_PERIODS(factor) * (unsigned)factor) {
            break;
        }
        t += cost;
        steps++;
    }
    const uint64_t spans = (t + d->hand * US + period - 1) / period;
    double w = (double)steps / (double)(spans != 0 ? spans : 1);

    w = w > share ? share : w;
    w = w > factor ? factor : w;
    return w < 1.0 ? 1.0 : w;
}

static void test_rate(void)
{
    static const uint64_t periods[2] = {PAL_NS, NTSC_NS};

    /* least: the speed at 50 and 59.94 Hz that a case must reach beside wanted */
    static const struct {
        Device d;
        double least[2];
    } cases[] = {
        /* a phone in a heavy room (issue 274): steps of 6.2 ms in the mean */
        {{12000, 400, 300, 14600}, {1.95, 1.95}},
        /* steps of 6 ms, pictures of 25: on the render thread, on the game's own */
        {{6000, 6000, 300, 25000}, {1.95, 1.5}},
        {{6000, 6000, 25000, 0}, {1.95, 1.5}},
        /* pictures as long that the steps wait for in no way */
        {{6000, 6000, 300, 0}, {1.95, 1.95}},
        /* slow pictures beside quick steps */
        {{2000, 2000, 100000, 0}, {0, 0}},
        {{2000, 2000, 300, 3000}, {1.95, 1.95}},
        {{4000, 4000, 300, 3000}, {1.95, 1.95}},
        {{4000, 4000, 6000, 0}, {1.95, 1.95}},
        {{12000, 500, 300, 3000}, {1.95, 1.95}},
        {{9000, 9000, 300, 3000}, {0, 0}},
        {{12000, 12000, 300, 3000}, {0, 0}},
        {{14000, 14000, 300, 3000}, {0, 0}},
        /* A device that only just keeps up at 1x, room for 1.52 and 1.26 times
           with no picture.  Two ticks and the picture take 53.1 ms: at 59.94 Hz
           3 ms past three periods, so 4 steps in 3 periods until the late starts
           add up to five twelfths of a period, then 4 in 4: 12 in 10.  At 50 Hz
           a tick takes 26.4 of 20 ms, late by 6.7: 2 in 1 now and then, and 2 in
           2: more than 5 in 4 */
        {{26000, 400, 300, 3000}, {1.25, 1.12}},
        {{24000, 400, 300, 3000}, {1.35, 1.15}},
        /* room for 1.29 and 1.08 times: at 59.94 Hz no group gains */
        {{15500, 15500, 300, 3000}, {1.1, 0}},
    };

    for (int p = 0; p < 2; p++) {
        for (unsigned n = 0; n <= 2; n++) {
            for (size_t c = 0; c < sizeof(cases) / sizeof(cases[0]); c++) {
                const Device *d = &cases[c].d;
                const Rate one = rate_of(1, n, periods[p], d);

                for (int f = 2; f <= 4; f++) {
                    const Rate r = rate_of(f, n, periods[p], d);
                    const double owes = wanted(f, periods[p], d) * 0.97;
                    const double want = owes > cases[c].least[p] ? owes : cases[c].least[p];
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
    const PaceLockIo io = {&w,   w_now, w_present, w_sleep,  NULL, NULL,
                           NULL, NULL,  w_waited,  w_waited, NULL, NULL};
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

static bool f_idle(void *u, uint64_t *sinceNs)
{
    (void)u;
    *sinceNs = 0;
    return false;
}

/* the window's own: no frame twice after a group of several periods */
static PaceRtHold f_further(void *u, uint64_t nowNs)
{
    (void)nowNs;
    return *(const bool *)u ? PACE_RT_MISS : PACE_RT_GO;
}

/* 10 s of the timer path under FIFO: a present returns on the next vblank.
   Returns the longest time without a picture, ns; *fps the pictures a second */
static uint64_t fifo_gap(int factor, uint64_t heavy, uint64_t light, uint64_t phase, double *fps)
{
    const uint64_t begin = 1000 * MS, refresh = 16666667;
    bool several = false;
    const PaceTimerIo io = {&several, f_idle, f_further, NULL, NULL};
    uint64_t t = begin, due = begin, lastReturn = 0, lastPicture = begin, gap = 0;
    unsigned frame = 0, held = 0, shown = 0, steps = 0, pics = 0;
    SpeedGroup g;

    memset(&g, 0, sizeof(g));
    speed_group_start(&g, t, 0);
    while (t - begin < 10000 * MS) {
        const bool first = steps++ % 2 == 0;

        t += first ? heavy : light;
        frame += first ? 1u : 0u;
        if (speed_group_more(&g, factor, t, due, PAL_NS, 300 * US, 0)) {
            continue;
        }
        due += g.periods * PAL_NS;
        several = g.periods > 1u;
        for (;;) {
            const bool grouped = g.last > 1 || g.periods > 1u; /* window_speed_grouped */
            const PaceTimerIn in = {.nowNs = t,
                                    .deadlineNs = due,
                                    .periodNs = PAL_NS,
                                    .refreshNs = refresh,
                                    .newFrame = shown != frame,
                                    .skippedLast = grouped,
                                    .fifoLock = true,
                                    .lastReturnNs = lastReturn,
                                    .heldNext = grouped || held == frame + 1u};
            const PaceTimerStep st = pace_timer_next(&in, &io);

            if (st.what != PACE_TIMER_PRESENT) {
                held = st.why == PACE_TIMER_FIFO_HOLD && in.newFrame ? frame + 1u : held;
                break;
            }
            t += 300 * US;
            t = begin + phase + (t - begin - phase + refresh - 1) / refresh * refresh;
            lastReturn = t;
            gap = t - lastPicture > gap ? t - lastPicture : gap;
            lastPicture = t;
            shown = frame;
            pics++;
        }
        t = t < due ? due : t;
        speed_group_start(&g, t, 0);
    }
    *fps = (double)pics * 1e9 / (double)(t - begin);
    return gap;
}

static void test_fifo(void)
{
    static const uint64_t costs[][2] = {{3000, 3000}, {6000, 6000},  {8000, 8000}, {9500, 9500},
                                        {12000, 400}, {13000, 400},  {14000, 400}, {16000, 400},
                                        {18000, 400}, {10000, 10000}};

    for (int f = 2; f <= 4; f++) {
        for (size_t c = 0; c < sizeof(costs) / sizeof(costs[0]); c++) {
            const uint64_t heavy = costs[c][0] * US, light = costs[c][1] * US;
            /* a group, a step over it, and a refresh on either side */
            const uint64_t most = SPEED_GROUP_PERIODS(f) * PAL_NS + heavy + 2 * 16666667ull;

            for (uint64_t phase = 0; phase < 16 * MS; phase += 500 * US) {
                double fps;
                const uint64_t gap = fifo_gap(f, heavy, light, phase, &fps);

                CHECK(gap <= most, "%dx, steps of %.1f and %.1f ms: %.0f ms without a picture", f,
                      (double)heavy / 1e6, (double)light / 1e6, (double)gap / 1e6);
                if ((heavy + light) * (unsigned)f / 2u <= PAL_NS * 6u / 10u) {
                    /* Room for a period's steps and its picture.  12 ms of steps and a
                       present that returns on the vblank after, 16.7 ms at the most, end
                       up to 9 ms past the deadline; the 12 ms after that then pass the
                       next one, and those two periods share a picture.  The vblanks
                       come round every 5 periods, 6 of them: one picture in five is
                       lost at the worst, 40 a second, as at 1x with steps of 6 ms */
                    CHECK(fps > 39.0, "%dx, steps of %.1f and %.1f ms: %.1f pictures a second", f,
                          (double)heavy / 1e6, (double)light / 1e6, fps);
                }
            }
        }
    }
}

/* the pump makes a swapchain again after step `at`: the window moves the due time
   and hands the pause to the group (window_speed_pause) */
static void paused_run(uint64_t pause, unsigned at, unsigned *steps, unsigned *spans, SpeedGroup *g)
{
    uint64_t t = 1000 * MS, due = t;

    memset(g, 0, sizeof(*g));
    *steps = *spans = 0;
    speed_group_start(g, t, 0);
    for (unsigned paces = 0; paces < 6;) {
        ++*steps;
        t += 7 * MS;
        if (*steps == at) {
            t += pause;
            due += pause;
            speed_group_pause(g, pause);
        }
        if (speed_group_more(g, 4, t, due, PAL_NS, 0, 0)) {
            continue;
        }
        due += g->periods * PAL_NS;
        *spans += g->periods;
        t = t < due ? due : t;
        paces++;
        speed_group_start(g, t, 0);
    }
}

static void test_pause(void)
{
    unsigned steps, spans;
    SpeedGroup g;

    paused_run(0, 0, &steps, &spans, &g);
    for (unsigned at = 1; at <= 6; at++) {
        unsigned s2, p2;
        SpeedGroup h;

        paused_run(180 * MS, at, &s2, &p2, &h);
        CHECK(s2 == steps && p2 == spans && h.costs[0] == g.costs[0] && h.costs[1] == g.costs[1] &&
                  h.made == g.made && h.cut == g.cut && h.owed == g.owed,
              "180 ms in step %u: %u steps in %u periods, %u in %u without", at, s2, p2, steps,
              spans);
    }
    /* a pause from before the step (window_host.c starts it that much earlier) */
    memset(&g, 0, sizeof(g));
    speed_group_start(&g, 1000 * MS - 50 * MS, 0);
    speed_group_pause(&g, 50 * MS);
    (void)speed_group_more(&g, 2, 1007 * MS, 1000 * MS, PAL_NS, 0, 0);
    CHECK(speed_group_step_ns(&g) == 7 * MS, "the step alone");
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
    test_fifo();
    test_pause();
    printf("speed_group_test: %s\n", failures ? "failed" : "ok");
    return failures ? 1 : 0;
}
