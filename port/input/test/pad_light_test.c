/*
 * port/input/test/pad_light_test.c
 *
 * ctest pad_light: the light bar (pad_light.c).  The colour: every row of
 * the owner's table (game over, taking a hit, idol doors, couch save, Yorda
 * carried off, held, present, away), the first match winning, the
 * cross-fade's two ends, the hit's flash returning to the state under it,
 * the pulse's bounds, the game over reaching exactly off and staying there
 * until a stage entry, the idol doors' flicker for the scene, nothing
 * changing while the game does not step, and the same input giving the same
 * colours.  The sender through a fake send function: only a changed colour,
 * at most one send per ICO_PAD_LIGHT_SEND_MIN_MS, a new pad getting the
 * colour at once, a failed send stopping that pad until it reconnects, Off
 * sending nothing (and On again sending the colour), the release leaving
 * the light as is, only the slots with a light, and the capability checks
 * after an open; the hit's flash reaching the pad in full red for a time a
 * person sees at every phase of the pump and the send cap; the summary
 * line.  CPU only.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pad_light.h"

static int s_fail;
static int s_checks;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        s_checks++;                                                                                \
        if (!(c)) {                                                                                \
            s_fail++;                                                                              \
            fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__);                                   \
            fprintf(stderr, __VA_ARGS__);                                                          \
            fputc('\n', stderr);                                                                   \
        }                                                                                          \
    } while (0)

#define HZ 60
#define TICK_MS ((1000 + HZ / 2) / HZ)
/* ticks that cover ms */
#define TICKS(ms) (((ms) + TICK_MS - 1) / TICK_MS)

static int eq(IcoPadLightRgb a, IcoPadLightRgb b)
{
    return a.r == b.r && a.g == b.g && a.b == b.b;
}

static IcoPadLightRgb rgb(unsigned int v)
{
    return ico_pad_light_scale(v, 100);
}

static IcoPadLightRgb pct(unsigned int v, int p)
{
    return ico_pad_light_scale(v, p);
}

static IcoPadLightIn play(void)
{
    IcoPadLightIn in;

    memset(&in, 0, sizeof(in));
    in.active = 1;
    in.tick_hz = HZ;
    return in;
}

static IcoPadLightRgb step(IcoPadLight *l, const IcoPadLightIn *in)
{
    IcoPadLightRgb c;

    memset(&c, 0x5A, sizeof(c));
    CHECK(ico_pad_light_step(l, in, &c) == 1, "a colour after an active tick");
    return c;
}

static IcoPadLightRgb run(IcoPadLight *l, const IcoPadLightIn *in, int ticks)
{
    IcoPadLightRgb c = {0, 0, 0};

    for (int i = 0; i < ticks; i++) {
        c = step(l, in);
    }
    return c;
}

/* --- the colour ------------------------------------------------------------- */

static void test_scale(void)
{
    const IcoPadLightRgb a = pct(ICO_PAD_LIGHT_AMBER, 30);

    CHECK(a.r == 77 && a.g == 46 && a.b == 18, "amber at 30 %%: %d %d %d", a.r, a.g, a.b);
    CHECK(eq(pct(ICO_PAD_LIGHT_WHITE, 100), rgb(0xFFF4E0)), "white");
    CHECK(rgb(ICO_PAD_LIGHT_RED).r == 0xFF && rgb(ICO_PAD_LIGHT_RED).g == 0x20 &&
              rgb(ICO_PAD_LIGHT_RED).b == 0x10,
          "red");
    CHECK(eq(pct(ICO_PAD_LIGHT_BLUE_WHITE, 0), rgb(0)), "0 %% is off");
    CHECK(eq(pct(ICO_PAD_LIGHT_BLUE_WHITE, 140), rgb(ICO_PAD_LIGHT_BLUE_WHITE)), "past 100 %%");
}

static void test_first_and_inactive(void)
{
    IcoPadLight l;
    IcoPadLightIn in = play();
    IcoPadLightRgb c;

    ico_pad_light_init(&l);
    in.active = 0;
    in.game_overs = 5; /* a session's counts: taken, no event */
    in.saves = 3;
    CHECK(ico_pad_light_step(&l, &in, &c) == 0, "no colour before the game is in play");
    in.active = 1;
    c = step(&l, &in);
    CHECK(eq(c, pct(ICO_PAD_LIGHT_AMBER, ICO_PAD_LIGHT_AWAY_PCT)),
          "the first colour: away at once, no fade, no event from the counts");
    /* not stepping: Yorda comes, a hit, a save; nothing changes, no time */
    in.active = 0;
    in.yorda_present = 1;
    in.hits = 1;
    for (int i = 0; i < 200; i++) {
        IcoPadLightRgb h;

        CHECK(ico_pad_light_step(&l, &in, &h) == 1 && eq(h, c), "the last colour stays");
    }
    /* stepping again: the hit taken while it did not step flashes now */
    in.active = 1;
    CHECK(eq(step(&l, &in), rgb(ICO_PAD_LIGHT_RED)), "the hit's flash once it steps");
}

static void test_steady_rows(void)
{
    static const struct {
        int present, held, captured;
        unsigned int colour;
        int level;
    } kRows[] = {
        {0, 0, 0, ICO_PAD_LIGHT_AMBER, ICO_PAD_LIGHT_AWAY_PCT},
        {1, 0, 0, ICO_PAD_LIGHT_WHITE, ICO_PAD_LIGHT_PRESENT_PCT},
        {1, 1, 0, ICO_PAD_LIGHT_WHITE, 100},
    };

    for (unsigned int i = 0; i < sizeof(kRows) / sizeof(kRows[0]); i++) {
        IcoPadLight l;
        IcoPadLightIn in = play();

        ico_pad_light_init(&l);
        in.yorda_present = kRows[i].present;
        in.yorda_held = kRows[i].held;
        in.yorda_captured = kRows[i].captured;
        const IcoPadLightRgb want = pct(kRows[i].colour, kRows[i].level);
        for (int t = 0; t < 300; t++) {
            const IcoPadLightRgb c = step(&l, &in);

            CHECK(eq(c, want), "row %u steady at tick %d: %d %d %d", i, t, c.r, c.g, c.b);
        }
    }
}

static void test_pulse(void)
{
    IcoPadLight l;
    IcoPadLightIn in = play();
    const IcoPadLightRgb lo = pct(ICO_PAD_LIGHT_RED, ICO_PAD_LIGHT_PULSE_MIN_PCT);
    const IcoPadLightRgb hi = rgb(ICO_PAD_LIGHT_RED);
    int min_r = 256, max_r = -1, ups = 0, last = -1, rising = 0;

    ico_pad_light_init(&l);
    in.yorda_present = 1;
    in.yorda_captured = 1; /* she can be counted present and carried */
    for (int t = 0; t < TICKS(ICO_PAD_LIGHT_PULSE_MS) * 3; t++) {
        const IcoPadLightRgb c = step(&l, &in);

        CHECK(c.r >= lo.r && c.r <= hi.r && c.g >= lo.g && c.g <= hi.g && c.b >= lo.b &&
                  c.b <= hi.b,
              "the pulse within its bounds at tick %d: %d %d %d", t, c.r, c.g, c.b);
        min_r = c.r < min_r ? c.r : min_r;
        max_r = c.r > max_r ? c.r : max_r;
        if (last >= 0 && c.r > last && !rising) {
            ups++;
            rising = 1;
        } else if (last >= 0 && c.r < last) {
            rising = 0;
        }
        last = c.r;
    }
    CHECK(min_r <= lo.r + 1 && max_r >= hi.r - 1, "the pulse reaches its ends (%d..%d)", min_r,
          max_r);
    CHECK(ups == 3, "one pulse a period over three (%d)", ups);
}

static void test_crossfade(void)
{
    IcoPadLight l;
    IcoPadLightIn in = play();
    const IcoPadLightRgb away = pct(ICO_PAD_LIGHT_AMBER, ICO_PAD_LIGHT_AWAY_PCT);
    const IcoPadLightRgb held = rgb(ICO_PAD_LIGHT_WHITE);
    IcoPadLightRgb c, prev;
    int t;

    ico_pad_light_init(&l);
    run(&l, &in, 10);
    in.yorda_present = 1;
    in.yorda_held = 1;
    c = step(&l, &in);
    CHECK(eq(c, away), "the change's first tick still shows the state before");
    prev = c;
    for (t = 1; t < TICKS(ICO_PAD_LIGHT_CROSSFADE_MS); t++) {
        c = step(&l, &in);
        CHECK(c.r >= prev.r && c.g >= prev.g && c.b >= prev.b, "towards white at tick %d", t);
        CHECK(!eq(c, held) || t >= TICKS(ICO_PAD_LIGHT_CROSSFADE_MS) - 2,
              "not there before the fade's end (tick %d)", t);
        prev = c;
    }
    c = step(&l, &in);
    CHECK(eq(c, held), "the cross-fade's end is the new state: %d %d %d", c.r, c.g, c.b);
    /* a change in the middle of a fade starts from where it is */
    in.yorda_held = 0;
    run(&l, &in, TICKS(ICO_PAD_LIGHT_CROSSFADE_MS) / 2);
    prev = step(&l, &in);
    in.yorda_held = 1;
    c = step(&l, &in);
    CHECK(abs(c.r - prev.r) <= 4 && abs(c.g - prev.g) <= 4 && abs(c.b - prev.b) <= 4,
          "a fade turned mid-way starts where the light was");
    c = run(&l, &in, TICKS(ICO_PAD_LIGHT_CROSSFADE_MS) + 1);
    CHECK(eq(c, held), "and ends on the state");
}

static void test_hit(void)
{
    IcoPadLight l;
    IcoPadLightIn in = play();
    const IcoPadLightRgb present = pct(ICO_PAD_LIGHT_WHITE, ICO_PAD_LIGHT_PRESENT_PCT);
    int t, red = 0;

    ico_pad_light_init(&l);
    in.yorda_present = 1;
    run(&l, &in, 5);
    in.hits = 1;
    for (t = 0; t < TICKS(ICO_PAD_LIGHT_HIT_MS) + 5; t++) {
        const IcoPadLightRgb c = step(&l, &in);

        if (eq(c, rgb(ICO_PAD_LIGHT_RED))) {
            CHECK(red == t, "the flash is one run of ticks from the hit");
            red++;
        } else {
            CHECK(eq(c, present), "after the flash, the state under it at once (tick %d)", t);
        }
    }
    CHECK(red == TICKS(ICO_PAD_LIGHT_HIT_MS), "the flash lasts %d ms (%d ticks)",
          ICO_PAD_LIGHT_HIT_MS, red);
    /* the state under it changed during the flash: back to the new one,
       which cross-fades from the old under it */
    in.hits = 2;
    in.yorda_present = 0;
    run(&l, &in, TICKS(ICO_PAD_LIGHT_HIT_MS));
    const IcoPadLightRgb c = run(&l, &in, TICKS(ICO_PAD_LIGHT_CROSSFADE_MS));
    CHECK(eq(c, pct(ICO_PAD_LIGHT_AMBER, ICO_PAD_LIGHT_AWAY_PCT)), "the new state under it");
}

static void test_save(void)
{
    IcoPadLight l;
    IcoPadLightIn in = play();
    const IcoPadLightRgb held = rgb(ICO_PAD_LIGHT_WHITE);
    const IcoPadLightRgb present = pct(ICO_PAD_LIGHT_WHITE, ICO_PAD_LIGHT_PRESENT_PCT);
    int peak = 0, peak_t = -1, t;

    ico_pad_light_init(&l);
    in.yorda_present = 1;
    run(&l, &in, 5);
    in.saves = 1;
    for (t = 0; t < TICKS(ICO_PAD_LIGHT_SAVE_MS) + 3; t++) {
        const IcoPadLightRgb c = step(&l, &in);

        if (c.r + c.g + c.b > peak) {
            peak = c.r + c.g + c.b;
            peak_t = t;
        }
        if (t == 0 || t >= TICKS(ICO_PAD_LIGHT_SAVE_MS)) {
            CHECK(eq(c, present), "the swell starts and ends on the state under it (tick %d)", t);
        }
    }
    CHECK(peak >= held.r + held.g + held.b - 3, "the swell reaches full white (%d)", peak);
    CHECK(abs(peak_t - TICKS(ICO_PAD_LIGHT_SAVE_MS) / 2) <= 5, "at its middle (tick %d)", peak_t);
}

static void test_idol(void)
{
    IcoPadLight l;
    IcoPadLightIn in = play();
    static const int kLevels[ICO_PAD_LIGHT_FLICKER_STEPS] = ICO_PAD_LIGHT_FLICKER_PCT;
    const IcoPadLightRgb held = rgb(ICO_PAD_LIGHT_WHITE);
    IcoPadLightRgb c;
    int t, levels = 0;

    /* without Yorda: not the doors */
    ico_pad_light_init(&l);
    run(&l, &in, 3);
    in.idol_doors = 1;
    c = step(&l, &in);
    CHECK(eq(c, pct(ICO_PAD_LIGHT_AMBER, ICO_PAD_LIGHT_AWAY_PCT)),
          "a scripted checkpoint without Yorda does not flicker");

    ico_pad_light_init(&l);
    in = play();
    in.yorda_present = 1;
    in.yorda_held = 1;
    run(&l, &in, 3);
    in.idol_doors = 1;
    /* the scene: the boy free for a moment, then held a long while */
    for (t = 0; t < 600; t++) {
        in.boy_held = t >= 5;
        c = step(&l, &in);
        int found = 0;
        for (int k = 0; k < ICO_PAD_LIGHT_FLICKER_STEPS; k++) {
            found |= eq(c, pct(ICO_PAD_LIGHT_BLUE_WHITE, kLevels[k]));
        }
        CHECK(found, "a flicker level at tick %d", t);
        const int k = (t * TICK_MS / ICO_PAD_LIGHT_FLICKER_STEP_MS) % ICO_PAD_LIGHT_FLICKER_STEPS;
        CHECK(eq(c, pct(ICO_PAD_LIGHT_BLUE_WHITE, kLevels[k])), "the pattern's step at tick %d", t);
        levels += t > 0 && !eq(c, pct(ICO_PAD_LIGHT_BLUE_WHITE, kLevels[0]));
    }
    CHECK(levels > 0, "it flickers");
    /* the scene lets the boy go: the state again, by a cross-fade */
    in.boy_held = 0;
    c = step(&l, &in);
    CHECK(!eq(c, held), "the end fades");
    c = run(&l, &in, TICKS(ICO_PAD_LIGHT_CROSSFADE_MS) + 1);
    CHECK(eq(c, held), "then the state");

    /* never let go: the longest flicker, then the state */
    ico_pad_light_init(&l);
    in = play();
    in.yorda_present = 1;
    run(&l, &in, 3);
    in.idol_doors = 1;
    in.boy_held = 1;
    run(&l, &in, TICKS(ICO_PAD_LIGHT_IDOL_MAX_MS) - 1);
    c = run(&l, &in, TICKS(ICO_PAD_LIGHT_CROSSFADE_MS) + 3);
    CHECK(eq(c, pct(ICO_PAD_LIGHT_WHITE, ICO_PAD_LIGHT_PRESENT_PCT)), "the longest flicker ends");

    /* a stage entry ends it */
    ico_pad_light_init(&l);
    in = play();
    in.yorda_present = 1;
    run(&l, &in, 3);
    in.idol_doors = 1;
    run(&l, &in, 10);
    in.stage_entered = 1;
    step(&l, &in);
    in.stage_entered = 0;
    c = run(&l, &in, TICKS(ICO_PAD_LIGHT_CROSSFADE_MS) + 1);
    CHECK(eq(c, pct(ICO_PAD_LIGHT_WHITE, ICO_PAD_LIGHT_PRESENT_PCT)), "a stage entry ends it");
}

static void test_game_over(void)
{
    IcoPadLight l;
    IcoPadLightIn in = play();
    const IcoPadLightRgb off = {0, 0, 0};
    IcoPadLightRgb c, prev;
    int t;

    ico_pad_light_init(&l);
    in.yorda_present = 1;
    in.yorda_captured = 1;
    run(&l, &in, 30);
    in.game_overs = 1;
    prev = step(&l, &in);
    CHECK(!eq(prev, off), "the fade starts from the light as it was");
    for (t = 1; t < TICKS(ICO_PAD_LIGHT_GAME_OVER_FADE_MS); t++) {
        c = step(&l, &in);
        CHECK(c.r <= prev.r && c.g <= prev.g && c.b <= prev.b, "darker at tick %d", t);
        prev = c;
    }
    c = step(&l, &in);
    CHECK(eq(c, off), "exactly off after %d ms: %d %d %d", ICO_PAD_LIGHT_GAME_OVER_FADE_MS, c.r,
          c.g, c.b);
    /* off it stays, whatever comes (a hit, a save, Yorda), until a stage entry */
    in.hits = 4;
    in.saves = 2;
    in.idol_doors = 1;
    in.yorda_captured = 0;
    in.yorda_held = 1;
    for (t = 0; t < 400; t++) {
        CHECK(eq(step(&l, &in), off), "off stays (tick %d)", t);
    }
    in.stage_entered = 1;
    c = step(&l, &in);
    in.stage_entered = 0;
    CHECK(eq(c, off), "the Continue's first tick fades up from off");
    c = run(&l, &in, TICKS(ICO_PAD_LIGHT_CROSSFADE_MS) + 1);
    CHECK(eq(c, rgb(ICO_PAD_LIGHT_WHITE)), "to the state");
}

/* The game over as the game runs it: ACT_LAYOUT_GAMEOVER raises the event
   in play, the outgoing layout fades out and the game-over layout fades in
   (no proc runs: still in play), then that layout's first call sets
   systemStatus[5] and the game counts as paused for the whole Continue /
   Quit screen.  The fade still reaches off, on time. */
static void test_game_over_paused(void)
{
    enum { IN_PLAY_AFTER = 12 }; /* 0.2 s at 60 ticks: the two layout fades */

    IcoPadLight l;
    IcoPadLightIn in = play();
    const IcoPadLightRgb off = {0, 0, 0};
    const IcoPadLightRgb present = pct(ICO_PAD_LIGHT_WHITE, ICO_PAD_LIGHT_PRESENT_PCT);
    IcoPadLightRgb c, prev;
    int t;

    ico_pad_light_init(&l);
    in.yorda_present = 1;
    c = run(&l, &in, 30);
    CHECK(eq(c, present), "Yorda present before the game over");
    in.game_overs = 1;
    prev = step(&l, &in);
    for (t = 1; t < TICKS(ICO_PAD_LIGHT_GAME_OVER_FADE_MS); t++) {
        in.active = t < IN_PLAY_AFTER; /* the game-over screen: paused */
        in.game_over_up = 1;
        c = step(&l, &in);
        CHECK(c.r <= prev.r && c.g <= prev.g && c.b <= prev.b, "darker at tick %d (paused %d)", t,
              !in.active);
        if (t == TICKS(ICO_PAD_LIGHT_GAME_OVER_FADE_MS) / 2) {
            CHECK(c.g < present.g * 2 / 3 && c.g > 0, "half way down at the fade's middle (%d)",
                  c.g);
        }
        prev = c;
    }
    c = step(&l, &in);
    CHECK(eq(c, off), "off after %d ms with the screen paused from tick %d: %d %d %d",
          ICO_PAD_LIGHT_GAME_OVER_FADE_MS, IN_PLAY_AFTER, c.r, c.g, c.b);
    for (t = 0; t < 600; t++) {
        IcoPadLightRgb h;

        CHECK(ico_pad_light_step(&l, &in, &h) == 1 && eq(h, off), "the screen stays off (%d)", t);
    }
    /* Continue: the load (not in play), the stage entered, play again */
    in.game_over_up = 0;
    in.stage_entered = 1;
    c = run(&l, &in, 1);
    in.stage_entered = 0;
    CHECK(eq(c, off), "the Continue's load keeps it off");
    run(&l, &in, 20); /* the load's ticks, not in play */
    in.active = 1;
    c = step(&l, &in);
    CHECK(eq(c, off), "the Continue's first tick in play fades up from off");
    c = run(&l, &in, TICKS(ICO_PAD_LIGHT_CROSSFADE_MS) + 1);
    CHECK(eq(c, present), "then the state");

    /* Quit: the title (not in play) holds off; New Game enters a stage and
       the state fades up */
    in.game_overs = 2;
    c = step(&l, &in);
    in.active = 0;
    in.game_over_up = 1;
    c = run(&l, &in, TICKS(ICO_PAD_LIGHT_GAME_OVER_FADE_MS) + 1);
    CHECK(eq(c, off), "the second game over reaches off on its screen");
    in.game_over_up = 0;
    in.stage_entered = 1; /* the title */
    run(&l, &in, 1);
    in.stage_entered = 0;
    c = run(&l, &in, 300);
    CHECK(eq(c, off), "the title holds off");
    in.stage_entered = 1; /* New Game's first stage */
    in.yorda_present = 0;
    run(&l, &in, 1);
    in.stage_entered = 0;
    in.active = 1;
    c = run(&l, &in, TICKS(ICO_PAD_LIGHT_CROSSFADE_MS) + 1);
    CHECK(eq(c, pct(ICO_PAD_LIGHT_AMBER, ICO_PAD_LIGHT_AWAY_PCT)), "New Game: the state again");
}

/* A real pause (the pause menu: the game's systemStatus[5] without a game
   over) holds every colour, the flash, the swell, the flicker and the
   pulse, with no time passing; play again carries on from there */
static void test_pause_holds(void)
{
    IcoPadLight l;
    IcoPadLightIn in = play();
    IcoPadLightRgb c, h;
    int t, red = 0;

    ico_pad_light_init(&l);
    in.yorda_present = 1;
    run(&l, &in, 5);
    in.hits = 1;
    c = run(&l, &in, 3);
    CHECK(eq(c, rgb(ICO_PAD_LIGHT_RED)), "the flash");
    in.active = 0;
    for (t = 0; t < 600; t++) {
        CHECK(ico_pad_light_step(&l, &in, &h) == 1 && eq(h, c), "paused: the flash holds (%d)", t);
    }
    in.active = 1;
    for (t = 0; t < TICKS(ICO_PAD_LIGHT_HIT_MS); t++) {
        red += eq(step(&l, &in), rgb(ICO_PAD_LIGHT_RED));
    }
    CHECK(red == TICKS(ICO_PAD_LIGHT_HIT_MS) - 3, "the flash's rest after the pause (%d ticks)",
          red);
    /* the swell, paused in its middle */
    in.saves = 1;
    c = run(&l, &in, TICKS(ICO_PAD_LIGHT_SAVE_MS) / 2);
    in.active = 0;
    for (t = 0; t < 300; t++) {
        CHECK(ico_pad_light_step(&l, &in, &h) == 1 && eq(h, c), "paused: the swell holds (%d)", t);
    }
    /* the pulse */
    in.active = 1;
    in.yorda_captured = 1;
    c = run(&l, &in, TICKS(ICO_PAD_LIGHT_SAVE_MS) + TICKS(ICO_PAD_LIGHT_CROSSFADE_MS) + 7);
    in.active = 0;
    for (t = 0; t < 300; t++) {
        CHECK(ico_pad_light_step(&l, &in, &h) == 1 && eq(h, c), "paused: the pulse holds (%d)", t);
    }
}

/* An exact state load (state_host.c: ico_gs_rebaseline, then
   ico_pad_light_rebase with the loaded game's tick) */
static void test_rebase(void)
{
    IcoPadLight l;
    IcoPadLightIn in = play();
    const IcoPadLightRgb off = {0, 0, 0};
    const IcoPadLightRgb held = rgb(ICO_PAD_LIGHT_WHITE);
    const IcoPadLightRgb present = pct(ICO_PAD_LIGHT_WHITE, ICO_PAD_LIGHT_PRESENT_PCT);
    IcoPadLightRgb c;
    int t;

    /* from the game-over screen (off, paused) into play */
    ico_pad_light_init(&l);
    in.yorda_present = in.yorda_held = 1;
    run(&l, &in, 10);
    in.game_overs = 1;
    step(&l, &in);
    in.active = 0;
    in.game_over_up = 1;
    c = run(&l, &in, TICKS(ICO_PAD_LIGHT_GAME_OVER_FADE_MS) + 2);
    CHECK(eq(c, off), "the game over is off");
    in = play(); /* the loaded state: in play, Yorda held, no game over */
    in.yorda_present = in.yorda_held = 1;
    in.game_overs = 1;
    ico_pad_light_rebase(&l, &in);
    c = step(&l, &in);
    CHECK(eq(c, off), "the load's first tick fades up from what was shown");
    c = run(&l, &in, TICKS(ICO_PAD_LIGHT_CROSSFADE_MS) + 1);
    CHECK(eq(c, held), "the loaded state's colour, not off");
    for (t = 0; t < 600; t++) {
        CHECK(eq(step(&l, &in), held), "no game over after the load (%d)", t);
    }

    /* a load in the middle of the game over's fade */
    in.game_overs = 2;
    run(&l, &in, 10);
    ico_pad_light_rebase(&l, &in);
    c = run(&l, &in, TICKS(ICO_PAD_LIGHT_CROSSFADE_MS) + 1);
    CHECK(eq(c, held), "a load mid-fade: the state");

    /* a load during the idol doors' flicker */
    ico_pad_light_init(&l);
    in = play();
    in.yorda_present = 1;
    run(&l, &in, 3);
    in.idol_doors = 1;
    in.boy_held = 1;
    c = run(&l, &in, 30);
    CHECK(!eq(c, present), "flickering");
    ico_pad_light_rebase(&l, &in); /* a state taken in play, the boy still held */
    c = run(&l, &in, TICKS(ICO_PAD_LIGHT_CROSSFADE_MS) + 1);
    CHECK(eq(c, present), "the load ends the flicker");
    for (t = 0; t < 300; t++) {
        CHECK(eq(step(&l, &in), present), "no flicker after the load (%d)", t);
    }

    /* counters that jumped with the load are no events: no flash, swell,
       flicker or game over */
    ico_pad_light_init(&l);
    in = play();
    in.yorda_present = 1;
    run(&l, &in, 30);
    in.hits = 5;
    in.saves = 3;
    in.idol_doors = 2;
    in.game_overs = 4;
    ico_pad_light_rebase(&l, &in);
    for (t = 0; t < TICKS(ICO_PAD_LIGHT_SAVE_MS) + 5; t++) {
        CHECK(eq(step(&l, &in), present), "the load's counters are no events (tick %d)", t);
    }
    in.hits = 6; /* a real hit after the load still flashes */
    CHECK(eq(step(&l, &in), rgb(ICO_PAD_LIGHT_RED)), "a hit after the load flashes");

    /* a state taken on the game-over screen: off at once, until a stage
       entry */
    ico_pad_light_init(&l);
    in = play();
    in.yorda_present = 1;
    run(&l, &in, 30);
    in.active = 0;
    in.game_over_up = 1;
    ico_pad_light_rebase(&l, &in);
    c = run(&l, &in, 1);
    CHECK(eq(c, off), "loaded onto the game-over screen: off");
    c = run(&l, &in, 200);
    CHECK(eq(c, off), "and it stays off");
    in.game_over_up = 0;
    in.stage_entered = 1;
    run(&l, &in, 1);
    in.stage_entered = 0;
    in.active = 1;
    c = run(&l, &in, TICKS(ICO_PAD_LIGHT_CROSSFADE_MS) + 2);
    CHECK(eq(c, present), "Continue from it: the state");

    /* before any colour: the first tick in play gives the state at once */
    ico_pad_light_init(&l);
    in = play();
    in.hits = 9;
    ico_pad_light_rebase(&l, &in);
    CHECK(eq(step(&l, &in), pct(ICO_PAD_LIGHT_AMBER, ICO_PAD_LIGHT_AWAY_PCT)),
          "a load before any colour: the state, no flash");

    /* the program's copy */
    ico_pad_light_host_reset();
    in = play();
    in.yorda_present = in.yorda_held = 1;
    for (t = 0; t < 5; t++) {
        ico_pad_light_host_step(&in);
    }
    in.hits = 3;
    ico_pad_light_host_rebase(&in);
    ico_pad_light_host_step(&in);
    CHECK(ico_pad_light_now(&c) == 1 && eq(c, held), "the program's copy: no flash after a load");
    ico_pad_light_host_reset();
}

static void test_priority(void)
{
    IcoPadLight l;
    IcoPadLightIn in = play();
    IcoPadLightRgb c;

    /* save under the idol doors, the doors under a hit, the hit under the
       game over */
    ico_pad_light_init(&l);
    in.yorda_present = 1;
    in.yorda_captured = 1;
    run(&l, &in, 3);
    in.saves = 1;
    c = run(&l, &in, TICKS(ICO_PAD_LIGHT_SAVE_MS) / 2);
    CHECK(c.g > 0xC0, "the save over Yorda carried off (green %d)", c.g);
    in.idol_doors = 1;
    c = step(&l, &in);
    CHECK(eq(c, pct(ICO_PAD_LIGHT_BLUE_WHITE, 100)), "the idol doors over the save");
    in.hits = 1;
    c = step(&l, &in);
    CHECK(eq(c, rgb(ICO_PAD_LIGHT_RED)), "the hit over the idol doors");
    in.game_overs = 1;
    c = run(&l, &in, 6); /* the flash would still run (HIT_MS) */
    CHECK(c.r < 0xFF, "the game over over the hit (red %d)", c.r);
    c = run(&l, &in, TICKS(ICO_PAD_LIGHT_GAME_OVER_FADE_MS) + 1);
    CHECK(c.r == 0 && c.g == 0 && c.b == 0, "the game over over everything");
    /* carried off over held over present */
    ico_pad_light_init(&l);
    in = play();
    in.yorda_present = in.yorda_held = in.yorda_captured = 1;
    c = step(&l, &in);
    CHECK(eq(c, pct(ICO_PAD_LIGHT_RED, ICO_PAD_LIGHT_PULSE_MIN_PCT)),
          "carried off over held (the pulse's low point first)");
}

/* a mixed script: states, events, pauses, stage entries, two loads */
static IcoPadLightIn script_at(int t)
{
    IcoPadLightIn in = play();

    in.yorda_present = (t / 97) % 3 != 0;
    in.yorda_held = (t / 53) % 2 && in.yorda_present;
    in.yorda_captured = (t / 400) % 4 == 2;
    in.hits = (unsigned int)(t / 211);
    in.saves = (unsigned int)(t / 700);
    in.idol_doors = (unsigned int)((t + 450) / 900);
    in.boy_held = (t % 900) > 20 && (t % 900) < 200;
    in.game_overs = (unsigned int)(t / 1300);
    in.stage_entered = t % 1300 == 600;
    in.active = (t / 150) % 7 != 3 && !((t % 1300) > 1220);
    in.game_over_up = (t % 1300) < 300 && t >= 1300;
    return in;
}

/* The colour is a function of the struct and the ticks fed to it alone: a
   machine run straight through, one copied from it mid-way, and one fed
   while a third machine and the program's copy are stepped with other
   input between its steps all give the same colour every tick.  A hidden
   static, a clock or a read past the struct would part them. */
static void test_determinism(void)
{
    enum { N = 3000, COPY_AT = 1717 };

    static IcoPadLightRgb straight[N];
    static int straightHas[N];
    IcoPadLight a, b, c, other;
    int distinct = 0, sawOff = 0, sawRed = 0, sawFlicker = 0;
    IcoPadLightRgb last = {1, 2, 3};

    ico_pad_light_init(&a);
    for (int t = 0; t < N; t++) {
        const IcoPadLightIn in = script_at(t);

        if (t == 1000 || t == 2333) {
            ico_pad_light_rebase(&a, &in); /* an exact load */
        }
        straight[t].r = 7;
        straightHas[t] = ico_pad_light_step(&a, &in, &straight[t]);
        if (straightHas[t]) {
            distinct += !eq(straight[t], last);
            last = straight[t];
            sawOff |= straight[t].r == 0 && straight[t].g == 0 && straight[t].b == 0;
            sawRed |= eq(straight[t], rgb(ICO_PAD_LIGHT_RED));
            sawFlicker |= eq(straight[t], pct(ICO_PAD_LIGHT_BLUE_WHITE, 35));
        }
    }
    CHECK(distinct > 100 && sawOff && sawRed && sawFlicker,
          "the script reaches the table's rows (%d changes, off %d, red %d, flicker %d)", distinct,
          sawOff, sawRed, sawFlicker);

    /* fed again, with other machines stepped between its ticks */
    ico_pad_light_init(&b);
    ico_pad_light_init(&other);
    ico_pad_light_host_reset();
    for (int t = 0; t < N; t++) {
        IcoPadLightIn in = script_at(t);
        IcoPadLightIn noise = script_at(N - 1 - t);
        IcoPadLightRgb x = {9, 9, 9};

        noise.tick_hz = 25;
        ico_pad_light_step(&other, &noise, NULL);
        ico_pad_light_host_step(&noise);
        if (t == 1000 || t == 2333) {
            ico_pad_light_rebase(&b, &in);
            ico_pad_light_host_rebase(&noise);
        }
        const int has = ico_pad_light_step(&b, &in, &x);
        CHECK(has == straightHas[t] && (!has || eq(x, straight[t])),
              "the same colour at tick %d with other machines stepped between", t);
        if (t == COPY_AT) {
            c = b; /* a copy carries on alone */
            for (int u = t + 1; u < N; u++) {
                IcoPadLightIn cin = script_at(u);
                IcoPadLightRgb y = {5, 5, 5};

                if (u == 2333) {
                    ico_pad_light_rebase(&c, &cin);
                }
                const int hasC = ico_pad_light_step(&c, &cin, &y);
                CHECK(hasC == straightHas[u] && (!hasC || eq(y, straight[u])),
                      "a copy made at tick %d: the same colour at tick %d", COPY_AT, u);
            }
        }
    }
    ico_pad_light_host_reset();
}

static void test_host_copy(void)
{
    IcoPadLightIn in = play();
    IcoPadLightRgb c;

    ico_pad_light_host_reset();
    CHECK(ico_pad_light_now(&c) == 0, "no colour before a step");
    in.active = 0;
    ico_pad_light_host_step(&in);
    CHECK(ico_pad_light_now(&c) == 0, "none before an active tick");
    in.active = 1;
    in.yorda_present = 1;
    in.yorda_held = 1;
    ico_pad_light_host_step(&in);
    CHECK(ico_pad_light_now(&c) == 1 && eq(c, rgb(ICO_PAD_LIGHT_WHITE)), "the program's colour");
    ico_pad_light_host_reset();
    CHECK(ico_pad_light_now(NULL) == 0, "reset");
}

/* --- the sender ------------------------------------------------------------- */

typedef struct Fake {
    int sends[ICO_PAD_CAPS_SLOTS];
    int firsts[ICO_PAD_CAPS_SLOTS];
    IcoPadLightRgb last[ICO_PAD_CAPS_SLOTS];
    int fail_slot; /* -1 none */
    int total;
} Fake;

static int fake_send(void *ctx, int slot, IcoPadLightRgb c, int first, char *why, size_t n)
{
    Fake *f = (Fake *)ctx;

    f->total++;
    if (slot == f->fail_slot) {
        snprintf(why, n, "the fake refuses slot %d", slot);
        return 0;
    }
    f->sends[slot]++;
    f->firsts[slot] += first != 0;
    f->last[slot] = c;
    return 1;
}

static void test_sender(void)
{
    IcoPadLightSender s;
    Fake f;
    const IcoPadLightRgb a = rgb(ICO_PAD_LIGHT_WHITE);
    const IcoPadLightRgb b = rgb(ICO_PAD_LIGHT_RED);
    unsigned long long now = 1000;
    int n;

    memset(&f, 0, sizeof(f));
    f.fail_slot = -1;
    ico_pad_light_sender_init(&s);
    ico_pad_light_sender_open(&s, 0, now);
    ico_pad_light_sender_open(&s, 1, now); /* no light: never sent to */
    ico_pad_light_sender_open(&s, 2, now);

    /* nothing to send before the game gives a colour */
    CHECK(ico_pad_light_send(&s, now, 1, 0, a, 0x5u, fake_send, &f) == 0 && f.total == 0,
          "no colour, no send");
    /* the first colour: each pad with a light at once, marked first */
    n = ico_pad_light_send(&s, now, 1, 1, a, 0x5u, fake_send, &f);
    CHECK(n == 2 && f.sends[0] == 1 && f.sends[2] == 1 && f.sends[1] == 0, "the lights get it");
    CHECK(f.firsts[0] == 1 && f.firsts[2] == 1, "the first send is marked");
    /* the same colour: nothing, pump after pump */
    for (int i = 0; i < 100; i++) {
        now += 16;
        CHECK(ico_pad_light_send(&s, now, 1, 1, a, 0x5u, fake_send, &f) == 0, "unchanged: no send");
    }
    CHECK(f.total == 2, "two sends in all (%d)", f.total);
    /* a colour changing every pump: at most one send per pad each
       ICO_PAD_LIGHT_SEND_MIN_MS */
    {
        const int before = f.sends[0];
        const unsigned long long t0 = now;

        for (int i = 0; i < 125; i++) { /* 2 s at 16 ms */
            IcoPadLightRgb c = a;

            now += 16;
            c.b = (unsigned char)i;
            ico_pad_light_send(&s, now, 1, 1, c, 0x5u, fake_send, &f);
        }
        const int made = f.sends[0] - before;
        /* a pump every 16 ms: a send every 7th pump (112 ms) */
        const int most = (int)((now - t0) / ICO_PAD_LIGHT_SEND_MIN_MS) + 1;
        const int least = (int)((now - t0) / (ICO_PAD_LIGHT_SEND_MIN_MS + 16)) - 1;
        CHECK(made <= most && made >= least, "the cap: %d sends in %llu ms (%d to %d)", made,
              now - t0, least, most);
        CHECK(f.firsts[0] == 1, "first only once");
    }
    /* the last change lands once the cap allows: the pad ends on it */
    now += ICO_PAD_LIGHT_SEND_MIN_MS;
    ico_pad_light_send(&s, now, 1, 1, b, 0x5u, fake_send, &f);
    CHECK(eq(f.last[0], b) && eq(f.last[2], b), "the newest colour arrives");

    /* a new pad: the current colour at once, whatever the others had */
    ico_pad_light_sender_open(&s, 3, now);
    n = ico_pad_light_send(&s, now + 1, 1, 1, b, 0xDu, fake_send, &f);
    CHECK(n == 1 && f.sends[3] == 1 && f.firsts[3] == 1 && eq(f.last[3], b),
          "a pad opened gets the colour at once");

    /* a failed send: logged, that pad stops, the others go on */
    f.fail_slot = 2;
    now += 1000;
    ico_pad_light_send(&s, now, 1, 1, a, 0xDu, fake_send, &f);
    CHECK(s.slot[2].failed == 1 && s.fails == 1, "the failure is kept");
    {
        const int tries = f.total;

        for (int i = 0; i < 20; i++) {
            IcoPadLightRgb c = a;

            now += 200;
            c.r = (unsigned char)(i * 7);
            ico_pad_light_send(&s, now, 1, 1, c, 0xDu, fake_send, &f);
        }
        CHECK(f.total - tries == 40, "no more tries for the failed pad (%d calls)",
              f.total - tries);
    }
    /* it reconnects: sent to again */
    f.fail_slot = -1;
    ico_pad_light_sender_close(&s, 2);
    ico_pad_light_sender_open(&s, 2, now);
    ico_pad_light_send(&s, now, 1, 1, a, 0xDu, fake_send, &f);
    CHECK(f.firsts[2] == 2 && eq(f.last[2], a), "a reconnected pad is driven again");

    /* Off: nothing, whatever changes; the release leaves the light as is */
    {
        const int before = f.total;

        for (int i = 0; i < 50; i++) {
            IcoPadLightRgb c = b;

            now += 300;
            c.g = (unsigned char)i;
            CHECK(ico_pad_light_send(&s, now, 0, 1, c, 0xDu, fake_send, &f) == 0, "Off");
        }
        CHECK(f.total == before, "Off sends nothing (%d)", f.total - before);
        CHECK(ICO_PAD_LIGHT_RELEASE == ICO_PAD_LIGHT_LEAVE_AS_IS &&
                  ico_pad_light_release(&s, 0xDu, fake_send, &f) == 0 && f.total == before,
              "leave as is: the release sends nothing");
        /* On again: the colour now, at once */
        now += 300;
        n = ico_pad_light_send(&s, now, 1, 1, a, 0xDu, fake_send, &f);
        CHECK(n == 3, "On again sends the colour to each light (%d)", n);
    }
    /* a slot whose light went away (its record) is not sent to */
    now += 300;
    n = ico_pad_light_send(&s, now, 1, 1, b, 0x1u, fake_send, &f);
    CHECK(n == 1, "only the slots with a light (%d)", n);
}

static void test_caps_checks(void)
{
    IcoPadLightSender s;
    unsigned long long now = 5000;
    int checks = 0, gave_up = 0;

    ico_pad_light_sender_init(&s);
    ico_pad_light_sender_open(&s, 4, now);
    CHECK(ico_pad_light_caps_check(&s, 4, now, 0, 1) == 0, "not at the open itself");
    for (int i = 0; i < 2000; i++) { /* 32 s at 16 ms */
        const int r = ico_pad_light_caps_check(&s, 4, now, 0, 1);

        checks += r == 1;
        gave_up += r == -1;
        now += 16;
    }
    CHECK(checks == ICO_PAD_LIGHT_CAPS_CHECKS && gave_up == 1, "%d checks, then given up (%d)",
          checks, gave_up);
    /* a light reported: no checks */
    ico_pad_light_sender_open(&s, 5, now);
    for (int i = 0; i < 2000; i++) {
        now += 16;
        CHECK(ico_pad_light_caps_check(&s, 5, now, 1, 1) == 0, "a light: no checks");
    }
    /* the light appears after two checks: they stop */
    ico_pad_light_sender_open(&s, 6, now);
    checks = 0;
    for (int i = 0; i < 2000; i++) {
        const int has = checks >= 2;
        const int r = ico_pad_light_caps_check(&s, 6, now, has, 1);

        CHECK(r != -1, "no give-up once it is there");
        checks += r == 1;
        now += 16;
    }
    CHECK(checks == 2, "two checks (%d)", checks);
    CHECK(ico_pad_light_caps_check(&s, 7, now, 0, 1) == 0 &&
              ico_pad_light_caps_check(&s, -1, now, 0, 1) == 0 &&
              ico_pad_light_caps_check(&s, ICO_PAD_CAPS_SLOTS, now, 0, 1) == 0,
          "an empty or out-of-range slot");

    /* Light bar Off: a pad without a light is never read again and never
       logged, however long it stays */
    ico_pad_light_sender_open(&s, 3, now);
    checks = gave_up = 0;
    for (int i = 0; i < 4000; i++) { /* 64 s */
        const int r = ico_pad_light_caps_check(&s, 3, now, 0, 0);

        checks += r == 1;
        gave_up += r == -1;
        now += 16;
    }
    CHECK(checks == 0 && gave_up == 0, "Off: no re-read, no line (%d, %d)", checks, gave_up);
    /* turned On: the bounded re-reads, the first a full interval later, one
       line at their end */
    {
        const unsigned long long on_at = now;
        unsigned long long first = 0;

        for (int i = 0; i < 2000; i++) {
            const int r = ico_pad_light_caps_check(&s, 3, now, 0, 1);

            if (r == 1 && first == 0) {
                first = now;
            }
            checks += r == 1;
            gave_up += r == -1;
            now += 16;
        }
        /* (a full interval after the last pump with it Off, 16 ms before) */
        CHECK(first + 16 >= on_at + ICO_PAD_LIGHT_CAPS_EVERY_MS &&
                  first < on_at + ICO_PAD_LIGHT_CAPS_EVERY_MS + 32,
              "the first re-read a full interval after On (%llu ms)", first - on_at);
    }
    CHECK(checks == ICO_PAD_LIGHT_CAPS_CHECKS && gave_up == 1, "On: %d re-reads, %d line", checks,
          gave_up);
    /* Off in the middle of the re-reads: they stop and the count waits */
    ico_pad_light_sender_open(&s, 2, now);
    checks = gave_up = 0;
    for (int i = 0; i < 6000; i++) {
        const int on = i < 200 || i >= 3000; /* 3.2 s On, 44.8 s Off, then On */
        const int r = ico_pad_light_caps_check(&s, 2, now, 0, on);

        CHECK(on || r == 0, "nothing while Off (%d)", i);
        checks += r == 1;
        gave_up += r == -1;
        now += 16;
    }
    CHECK(checks == ICO_PAD_LIGHT_CAPS_CHECKS && gave_up == 1,
          "Off part-way: still %d re-reads in all, %d line", checks, gave_up);
}

/* The hit's flash on the pad, as the program runs both halves: the Main
   tick steps the colour (30 a second here, the game's rate), the window's
   pump sends (every 7 ms, faster than any refresh) through the sender's
   cap, and the light changes every tick around the hit (a cross-fade from
   away to present runs across it), so the cap is always running.  At
   every phase of the pump against the tick, full red reaches the pad no
   later than ICO_PAD_LIGHT_SEND_MIN_MS and a pump after the hit's tick and
   stays there at least ICO_PAD_LIGHT_HIT_MS less that: it cannot be lost.
   (Not the carried-off pulse: its peak is the same full red.) */
static void test_hit_on_pad(void)
{
    const int hz = 30, tick_ms = (1000 + hz / 2) / hz, pump_ms = 7;
    const IcoPadLightRgb red = rgb(ICO_PAD_LIGHT_RED);
    int phase, worst_late = 0, worst_shown = 1 << 30;

    for (phase = 0; phase < 3 * ICO_PAD_LIGHT_SEND_MIN_MS; phase++) {
        IcoPadLight l;
        IcoPadLightSender s;
        IcoPadLightIn in = play();
        Fake f;
        unsigned long long t, next_tick = 0, hit_at = 0;
        unsigned long long red_on = 0, red_off = 0;
        int ticks = 0;
        const int hit_tick = 40;

        in.tick_hz = hz;
        ico_pad_light_init(&l);
        ico_pad_light_sender_init(&s);
        memset(&f, 0, sizeof(f));
        f.fail_slot = -1;
        ico_pad_light_sender_open(&s, 0, 0);
        /* the pump's clock starts phase ms off the tick's */
        for (t = (unsigned long long)phase; t < 4000; t += (unsigned long long)pump_ms) {
            IcoPadLightRgb c;

            while (next_tick <= t) {
                if (ticks == hit_tick - 10) {
                    in.yorda_present = 1; /* the cross-fade runs across the hit */
                }
                if (ticks == hit_tick) {
                    in.hits = 1;
                    hit_at = next_tick;
                }
                (void)ico_pad_light_step(&l, &in, &c);
                ticks++;
                next_tick += (unsigned long long)tick_ms;
            }
            (void)ico_pad_light_send(&s, t, 1, l.has, l.out, 0x1u, fake_send, &f);
            if (f.sends[0] > 0 && eq(f.last[0], red) && red_on == 0) {
                red_on = t;
            } else if (red_on != 0 && red_off == 0 && !eq(f.last[0], red)) {
                red_off = t;
            }
        }
        CHECK(hit_at != 0 && red_on >= hit_at && red_off > red_on,
              "phase %d: red reached the pad (hit %llu, on %llu, off %llu)", phase, hit_at, red_on,
              red_off);
        if (red_on >= hit_at && red_off > red_on) {
            if ((int)(red_on - hit_at) > worst_late) {
                worst_late = (int)(red_on - hit_at);
            }
            if ((int)(red_off - red_on) < worst_shown) {
                worst_shown = (int)(red_off - red_on);
            }
        }
    }
    CHECK(worst_late <= ICO_PAD_LIGHT_SEND_MIN_MS + pump_ms,
          "red on the pad at most %d ms late (%d)", ICO_PAD_LIGHT_SEND_MIN_MS + pump_ms,
          worst_late);
    CHECK(worst_shown >= ICO_PAD_LIGHT_HIT_MS - ICO_PAD_LIGHT_SEND_MIN_MS - pump_ms,
          "red shown at least %d ms (%d)",
          ICO_PAD_LIGHT_HIT_MS - ICO_PAD_LIGHT_SEND_MIN_MS - pump_ms, worst_shown);
}

/* The summary line: none in the first minute, none in a minute without a
   send, one a minute while colours go out, with the sends, the longest
   call, the refusals and the events begun in it, the counts then again
   from 0 */
static void test_summary(void)
{
    IcoPadLightSender s;
    Fake f;
    char line[512];
    unsigned long long now = 5000;
    int i;

    memset(&f, 0, sizeof(f));
    f.fail_slot = -1;
    ico_pad_light_sender_init(&s);
    ico_pad_light_sender_open(&s, 0, now);
    CHECK(ico_pad_light_summary(&s, now, 3, 0, 1, line, sizeof(line)) == 0 && line[0] == '\0',
          "the first call starts the minute");
    for (i = 0; i < 34; i++) {
        now += 1000;
        (void)ico_pad_light_send(&s, now, 1, 1, pct(ICO_PAD_LIGHT_RED, 30 + i), 0x1u, fake_send,
                                 &f);
        ico_pad_light_sender_note_call(&s, 0, i == 7 ? 41000ull : 9000ull);
        CHECK(ico_pad_light_summary(&s, now, 3, 0, 1, line, sizeof(line)) == 0,
              "nothing before the minute (%d)", i);
    }
    now = 5000 + ICO_PAD_LIGHT_SUMMARY_MS;
    CHECK(ico_pad_light_summary(&s, now, 5, 1, 1, line, sizeof(line)) == 1, "the minute's line");
    CHECK(strcmp(line, "input: light bar: in the last 60 s gamepad slot 0 took 34 colours (the "
                       "longest call 0.04 ms, 0 refused); events begun: 2 hit flashes, 1 "
                       "idol-door flickers, 0 couch swells") == 0,
          "the text: %s", line);
    CHECK(ico_pad_light_summary(&s, now + 1000, 5, 1, 1, line, sizeof(line)) == 0,
          "at most one a minute");
    now += ICO_PAD_LIGHT_SUMMARY_MS;
    CHECK(ico_pad_light_summary(&s, now, 5, 1, 1, line, sizeof(line)) == 0,
          "none for a minute without a send");
    /* a refusal is a send's news too: two pads, the second refusing */
    ico_pad_light_sender_open(&s, 2, now);
    f.fail_slot = 2;
    now += 500;
    (void)ico_pad_light_send(&s, now, 1, 1, rgb(ICO_PAD_LIGHT_WHITE), 0x5u, fake_send, &f);
    now += ICO_PAD_LIGHT_SUMMARY_MS;
    CHECK(ico_pad_light_summary(&s, now, 6, 1, 1, line, sizeof(line)) == 1 &&
              strstr(line, "in the last 61 s gamepad slot 0 took 1 colours (the longest call "
                           "0.00 ms, 0 refused); gamepad slot 2 took 0 colours (the longest "
                           "call 0.00 ms, 1 refused); events begun: 1 hit flashes") != NULL,
          "two pads: %s", line);
    /* a short buffer: cut, never past it */
    memset(line, 'x', sizeof(line));
    now += 500;
    (void)ico_pad_light_send(&s, now, 1, 1, rgb(ICO_PAD_LIGHT_AMBER), 0x1u, fake_send, &f);
    now += ICO_PAD_LIGHT_SUMMARY_MS;
    CHECK(ico_pad_light_summary(&s, now, 6, 1, 1, line, 24) == 1 && strlen(line) == 23 &&
              line[24] == 'x',
          "a short buffer");
}

int main(void)
{
    test_scale();
    test_first_and_inactive();
    test_steady_rows();
    test_pulse();
    test_crossfade();
    test_hit();
    test_save();
    test_idol();
    test_game_over();
    test_game_over_paused();
    test_pause_holds();
    test_rebase();
    test_priority();
    test_determinism();
    test_host_copy();
    test_sender();
    test_caps_checks();
    test_hit_on_pad();
    test_summary();
    if (s_fail != 0) {
        fprintf(stderr, "pad_light_test: %d of %d checks failed\n", s_fail, s_checks);
        return 1;
    }
    printf("pad_light_test: ok (%d checks)\n", s_checks);
    return 0;
}
