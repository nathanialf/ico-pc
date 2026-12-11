/*
 * port/platform/test/blind_ab_test.c
 *
 * The blind test's decisions (port/platform/blind_ab.h), on made-up times:
 *   - the rows: glowhold found with its arms' words, an unknown name not;
 *   - the generator: splitmix64's published first output for seed 0, the
 *     gaps inside 4 to 8 s and reaching both ends, a run's first arm and
 *     flips the same for the same seed;
 *   - a run followed: the flips at their drawn moments, an input before the
 *     first flip a false alarm, the first within 1.5 s of a flip a hit, a
 *     second there a repeat (not counted), one after 1.5 s a false alarm, the
 *     exact edge 1.5 s a hit; the chance (flips x 1.5 s / length, the last
 *     window cut at the end); the run's own end; the summary's words.
 * No file, no clock: every time is given.
 */
#include <stdio.h>
#include <string.h>

#include "blind_ab.h"

static int fails;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            fails++;                                                                               \
        }                                                                                          \
    } while (0)

static void rows(void)
{
    const int g = ico_blind_row_find("glowhold");
    CHECK(ico_blind_rows() >= 1, "at least one row");
    CHECK(g >= 0 && strcmp(ico_blind_row_name(g), "glowhold") == 0, "glowhold is a row");
    CHECK(strstr(ico_blind_arm_words(g, 0), "redrawn") != NULL &&
              strstr(ico_blind_arm_words(g, 1), "held") != NULL,
          "glowhold's arms: A redrawn, B held (%s / %s)", ico_blind_arm_words(g, 0),
          ico_blind_arm_words(g, 1));
    CHECK(ico_blind_row_find("fog") < 0 && ico_blind_row_find("") < 0 &&
              ico_blind_row_find(NULL) < 0,
          "no row fog");
    CHECK(strcmp(ico_blind_row_name(-1), "?") == 0 && strcmp(ico_blind_arm_words(g, 2), "?") == 0,
          "out of range: ?");
}

static void generator(void)
{
    uint64_t s = 0;
    double lo = 1e9, hi = 0.0;
    IcoBlind a, b;

    /* splitmix64's first output for the state 0 (Vigna's reference) */
    CHECK(ico_blind_next(&s) == 0xE220A8397B1DCDAFull, "splitmix64(0)");
    s = 42;
    for (int i = 0; i < 20000; i++) {
        const double g = ico_blind_gap_ms(&s);
        lo = g < lo ? g : lo;
        hi = g > hi ? g : hi;
    }
    CHECK(lo >= ICO_BLIND_GAP_MIN_MS && hi <= ICO_BLIND_GAP_MAX_MS, "gaps %.0f .. %.0f", lo, hi);
    CHECK(lo < ICO_BLIND_GAP_MIN_MS + 50.0 && hi > ICO_BLIND_GAP_MAX_MS - 50.0,
          "the gaps reach both ends (%.0f .. %.0f)", lo, hi);
    ico_blind_begin(&a, 0, 777, 1000.0, 60);
    ico_blind_begin(&b, 0, 777, 1000.0, 60);
    CHECK(a.arm == b.arm && a.nextMs == b.nextMs, "the same seed, the same start");
    for (int i = 0; i < 5; i++) {
        const double t = a.nextMs;
        CHECK(ico_blind_flip(&a, t) == ico_blind_flip(&b, t) && a.nextMs == b.nextMs,
              "the same seed, the same flip %d", i + 1);
    }
}

static void run(void)
{
    IcoBlind b;
    double since, t;
    char buf[320];
    int arm0;

    ico_blind_begin(&b, ico_blind_row_find("glowhold"), 123456789ull, 0.0, 240);
    arm0 = b.arm;
    CHECK(b.active && b.flips == 0 && b.nextMs >= ICO_BLIND_GAP_MIN_MS &&
              b.nextMs <= ICO_BLIND_GAP_MAX_MS,
          "begun: the first flip at %.0f ms", b.nextMs);
    CHECK(!ico_blind_flip_due(&b, b.nextMs - 1.0) && ico_blind_flip_due(&b, b.nextMs),
          "the flip due at its moment");
    CHECK(ico_blind_seen(&b, 1000.0, &since) == ICO_BLIND_FALSE_ALARM && since < 0.0,
          "an input before any flip: a false alarm");
    t = b.nextMs;
    CHECK(ico_blind_flip(&b, t) == (arm0 ^ 1) && b.flips == 1, "flip 1 changes the arm");
    CHECK(ico_blind_seen(&b, t + 500.0, &since) == ICO_BLIND_HIT && since == 500.0,
          "0.5 s after a flip: a hit");
    CHECK(ico_blind_seen(&b, t + 1000.0, NULL) == ICO_BLIND_REPEAT, "1.0 s: a repeat");
    CHECK(ico_blind_seen(&b, t + 2000.0, NULL) == ICO_BLIND_FALSE_ALARM, "2.0 s: a false alarm");
    t = b.nextMs;
    CHECK(b.nextMs - b.lastFlipMs >= ICO_BLIND_GAP_MIN_MS, "the next flip 4 s on at least");
    ico_blind_flip(&b, t);
    CHECK(ico_blind_seen(&b, t + ICO_BLIND_HIT_MS, NULL) == ICO_BLIND_HIT, "1.5 s exactly: a hit");
    CHECK(b.taps == 4 && b.hits == 2 && b.falseAlarms == 2 && b.repeats == 1,
          "counted: 4 taps, 2 hits, 2 false alarms, 1 repeat (%u %u %u %u)", b.taps, b.hits,
          b.falseAlarms, b.repeats);
    /* the chance: two windows of 1.5 s, the second cut 0.5 s after its flip */
    CHECK(ico_blind_chance(&b, t + 500.0) == (1500.0 + 500.0) / (t + 500.0),
          "the chance with the last window cut: %.6f", ico_blind_chance(&b, t + 500.0));
    CHECK(ico_blind_chance(&b, 20000.0 > t + 1500.0 ? 20000.0 : t + 1500.0) ==
              3000.0 / (20000.0 > t + 1500.0 ? 20000.0 : t + 1500.0),
          "the chance: flips x 1.5 s / the length");
    /* the rest of the run: flips at their moments to the end */
    while (!ico_blind_over(&b, b.nextMs)) {
        ico_blind_flip(&b, b.nextMs);
    }
    CHECK(b.flips >= 240000.0 / ICO_BLIND_GAP_MAX_MS && b.flips <= 240000.0 / ICO_BLIND_GAP_MIN_MS,
          "240 s: %u flips (30 to 60)", b.flips);
    CHECK(ico_blind_over(&b, 240000.0) && !ico_blind_over(&b, 239999.0), "the run's own end");
    ico_blind_summary(&b, 240000.0, buf, sizeof(buf));
    {
        char want[320];
        snprintf(want, sizeof(want),
                 "row glowhold, 240.0 s, %u flips, 4 taps, 2 hits, 2 false alarms, 1 repeats; "
                 "hit rate 0.500, chance %.3f; seed 123456789",
                 b.flips, ico_blind_chance(&b, 240000.0));
        CHECK(strcmp(buf, want) == 0, "the summary: %s", buf);
    }
    printf("blind_ab_test: a run of 240 s: %u flips, chance %.3f\n", b.flips,
           ico_blind_chance(&b, 240000.0));
}

int main(void)
{
    rows();
    generator();
    run();
    printf("blind_ab_test: %s\n", fails ? "FAILED" : "ok");
    return fails ? 1 : 0;
}
