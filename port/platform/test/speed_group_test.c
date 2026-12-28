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
 *            the disc's rate, over 2 steps each, never a period late; one
 *            whose single step does not fit has exactly 1x's schedule;
 *   switch   on and off in the middle of a run: from the next step;
 *   gate     Original's due time and one picture a group, a keep frame always;
 *   words    the block's line and its counts.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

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

    while (r.paces < paces) {
        r.hash = (r.hash ^ now) * 1099511628211ull;
        now += cost_of(r.steps, base, hitch);
        r.steps++;
        if (factor != 0 && speed_group_more(g, factor, now, due, period)) {
            continue;
        }
        due += period;
        now = now < due ? due : now;
        r.lateMax = now - due > r.lateMax ? now - due : r.lateMax;
        r.paces++;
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

    CHECK(per > 2.4 && per < 2.51, "4x with time for 2.5 steps: %.3f a pace", per);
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
    CHECK(!speed_group_more(&g, 1, 5, 1, 100), "1x");
    /* on: from the next step */
    CHECK(speed_group_more(&g, 3, 5, 1, 100) && speed_group_more(&g, 3, 6, 1, 100) &&
              !speed_group_more(&g, 3, 7, 1, 100) && g.last == 3,
          "3x: three steps");
    /* off in a group: it ends at the step it has, nothing owed */
    CHECK(speed_group_more(&g, 4, 5, 1, 100) && !speed_group_more(&g, 1, 6, 1, 100) && g.last == 2,
          "off after two of four (%d)", g.last);
    CHECK(!speed_group_more(&g, 1, 5, 1, 100) && g.last == 1, "and 1x again");
    CHECK(g.made == g.wanted, "a switch is no shortfall (%u of %u)", g.made, g.wanted);
    /* up in a group: the next group's */
    CHECK(speed_group_more(&g, 2, 5, 1, 100) && !speed_group_more(&g, 4, 6, 1, 100) && g.last == 2,
          "4x asked for in a group of two");
    /* the due time not known: one step */
    CHECK(!speed_group_more(&g, 4, 5, 0, 100) && g.last == 1, "no due time: one step");
}

static void test_gate(void)
{
    SpeedGroup g;

    memset(&g, 0, sizeof(g));
    /* 1x, and a group's first step: as they are */
    CHECK(speed_group_due(&g, 1000, 100) == 1000 && !speed_group_leave(&g, false), "1x");
    speed_group_shown(&g);
    CHECK(!speed_group_leave(&g, false), "one step never leaves a frame out");
    (void)speed_group_more(&g, 1, 5, 1, 100);
    /* a further step: judged by the group's end */
    CHECK(speed_group_more(&g, 4, 5, 1, 100), "the first of four");
    CHECK(speed_group_due(&g, 1000, 100) == 1100 && speed_group_due(&g, 0, 100) == 0,
          "the group's end");
    CHECK(!speed_group_leave(&g, false), "its first picture is shown");
    speed_group_shown(&g);
    CHECK(speed_group_more(&g, 4, 6, 1, 100) && speed_group_leave(&g, false) &&
              !speed_group_leave(&g, true),
          "the second left out, a keep frame never");
    (void)speed_group_more(&g, 4, 7, 1, 100);
    CHECK(!speed_group_more(&g, 4, 8, 1, 100) && !speed_group_leave(&g, false),
          "the next group shows again");
}

static void test_words(void)
{
    SpeedGroup g;
    char line[160];

    memset(&g, 0, sizeof(g));
    for (int i = 0; i < 3; i++) {
        (void)speed_group_more(&g, 2, 5, 1, 100);
        (void)speed_group_more(&g, 2, 6, 1, 100);
    }
    (void)speed_group_more(&g, 2, 200, 1, 100); /* no time for the second */
    CHECK(speed_group_block(&g, line, sizeof(line)) == strlen(line) &&
              strcmp(line, "2x: 7 of 8 steps made, 1.75 times the disc's speed; 1 of 4 periods had "
                           "no time for the rest") == 0,
          "(%s)", line);
    CHECK(speed_group_block(&g, line, sizeof(line)) == 0, "the counts start again (%s)", line);
}

int main(void)
{
    test_same();
    test_factor();
    test_slow();
    test_switch();
    test_gate();
    test_words();
    printf("speed_group_test: %s\n", failures ? "failed" : "ok");
    return failures ? 1 : 0;
}
