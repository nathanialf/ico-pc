/*
 * port/input/test/trigger_stages_test.c
 *
 * ctest trigger_stages: two inputs per analog trigger ([input]
 * trigger_stages; trigger_stages.c, bindings.c), on the CPU, no SDL:
 * - the thresholds on a fine sweep up and down (half on at 0.20, off at
 *   0.10; full on at 0.90, off at 0.80), the half pull on through the full
 *   pull, the hysteresis around each threshold, a jump straight to the end,
 *   NaN released, the reset;
 * - the option off is today's behaviour bit for bit: a trigger swept
 *   0..1..0 in steps of 1/256 through ico_bindings_step, every frame's pad
 *   (buttons, the menus' word, the sticks) the same as with the option
 *   absent and no stage filled, with the full-pull names bound;
 * - the option on: the plain names at the half stage, the _full names at
 *   the full stage, the menus' word through the same stages on every frame
 *   of a sweep (the game's zoom on R2 reads it), a trigger
 *   that is a button on the pad on for both names at half, a snapshot
 *   nothing sampled at half as before;
 * - each pad's own state: one pad's half pull and another pad's noise never
 *   make a full pull in the merged snapshot, the second player's pad
 *   (ico_kb2_player2) reads its own stages;
 * - both players' paths as input_sdl.c runs them (ico_input_raw_merge_pad,
 *   ico_kb2_player1_raw, ico_kb2_player2) with two and three pads, the
 *   option on and off: another slot's light or full pull never reaches
 *   player 1, slot 1's reaches player 2 alone, slot 0's player 1 alone, a
 *   lone pad in slot 1 drives player 2 only;
 * - the extra buttons bound to nothing reach the remap capture only, not
 *   photo mode's prompts or the controller kind; bound, they show;
 * - the capture on release: the plain source after a half pull, the full
 *   one after a full pull, nothing while held, a button trigger's plain;
 * - the seam for a resistance step (ico_trigger_stages_full_bound), the
 *   log line, the config key (default, parse, write only when changed or
 *   in the file, read back) and the new source names (misc1..misc6,
 *   lefttrigger_full, righttrigger_full).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "host_config.h"
#include "input.h"
#include "trigger_stages.h"

static int s_fail;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            s_fail++;                                                                              \
            fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__);                                   \
            fprintf(stderr, __VA_ARGS__);                                                          \
            fputc('\n', stderr);                                                                   \
        }                                                                                          \
    } while (0)

static const int kAxis[2] = {1, 1};
static const int kButtons[2] = {0, 0};

/* one pad's snapshot with the left trigger at v, sampled */
static unsigned int sampleLeft(IcoTriggerStages *s, float v, const int axis[2])
{
    IcoInputRaw r;

    memset(&r, 0, sizeof(r));
    r.gamepads = 1;
    r.gp[ICO_GP_LTRIGGER] = v;
    ico_trigger_stages_sample(s, &r, axis);
    return r.stage[ICO_STAGE_LEFT];
}

static void testThresholds(void)
{
    IcoTriggerStages s;
    unsigned int st;
    int halfOnAt = -1, fullOnAt = -1, fullOffAt = -1, halfOffAt = -1, halfWithoutFull = 0;

    ico_trigger_stages_reset(&s);
    /* up in hundredths (exact decimals: i / 100.0f) */
    for (int i = 0; i <= 100; i++) {
        st = sampleLeft(&s, (float)i / 100.0f, kAxis);
        CHECK((st & (ICO_STAGE_SET | ICO_STAGE_AXIS)) == (ICO_STAGE_SET | ICO_STAGE_AXIS),
              "up %d: sampled as an axis (0x%x)", i, st);
        if ((st & ICO_STAGE_HALF) && halfOnAt < 0) {
            halfOnAt = i;
        }
        if ((st & ICO_STAGE_FULL) && fullOnAt < 0) {
            fullOnAt = i;
        }
        if ((st & ICO_STAGE_FULL) && !(st & ICO_STAGE_HALF)) {
            halfWithoutFull++;
        }
    }
    CHECK(halfOnAt == 20 && fullOnAt == 90, "on at 0.20 and 0.90 (%d, %d)", halfOnAt, fullOnAt);
    CHECK(halfWithoutFull == 0, "the full pull never without the half pull");
    /* down */
    for (int i = 100; i >= 0; i--) {
        st = sampleLeft(&s, (float)i / 100.0f, kAxis);
        if (!(st & ICO_STAGE_FULL) && fullOffAt < 0) {
            fullOffAt = i;
        }
        if (!(st & ICO_STAGE_HALF) && halfOffAt < 0) {
            halfOffAt = i;
        }
        if (i > 10) {
            CHECK((st & ICO_STAGE_HALF) != 0, "down %d: the half pull stays on", i);
        }
    }
    CHECK(fullOffAt == 80 && halfOffAt == 10, "off at 0.80 and 0.10 (%d, %d)", fullOffAt,
          halfOffAt);
    /* the named constants are the ones the sweep found */
    CHECK(ICO_TRIGGER_HALF_ON == 0.20f && ICO_TRIGGER_HALF_OFF == 0.10f &&
              ICO_TRIGGER_FULL_ON == 0.90f && ICO_TRIGGER_FULL_OFF == 0.80f,
          "the four constants");

    /* hysteresis: around 0.20 once on, around 0.90 once on */
    ico_trigger_stages_reset(&s);
    CHECK(!(sampleLeft(&s, 0.19f, kAxis) & ICO_STAGE_HALF), "0.19 from rest: off");
    CHECK(sampleLeft(&s, 0.20f, kAxis) & ICO_STAGE_HALF, "0.20: on");
    CHECK(sampleLeft(&s, 0.15f, kAxis) & ICO_STAGE_HALF, "0.15 after: still on");
    CHECK(sampleLeft(&s, 0.11f, kAxis) & ICO_STAGE_HALF, "0.11 after: still on");
    CHECK(!(sampleLeft(&s, 0.10f, kAxis) & ICO_STAGE_HALF), "0.10: off");
    CHECK(!(sampleLeft(&s, 0.15f, kAxis) & ICO_STAGE_HALF), "0.15 again from off: off");
    CHECK(!(sampleLeft(&s, 0.89f, kAxis) & ICO_STAGE_FULL), "0.89: no full pull");
    CHECK(sampleLeft(&s, 0.90f, kAxis) & ICO_STAGE_FULL, "0.90: full");
    CHECK(sampleLeft(&s, 0.81f, kAxis) & ICO_STAGE_FULL, "0.81 after: still full");
    st = sampleLeft(&s, 0.80f, kAxis);
    CHECK(!(st & ICO_STAGE_FULL) && (st & ICO_STAGE_HALF), "0.80: half only");
    CHECK(!(sampleLeft(&s, 0.85f, kAxis) & ICO_STAGE_FULL), "0.85 again from half: not full");
    /* straight to the end and back to rest in one snapshot each */
    ico_trigger_stages_reset(&s);
    st = sampleLeft(&s, 1.0f, kAxis);
    CHECK((st & (ICO_STAGE_HALF | ICO_STAGE_FULL)) == (ICO_STAGE_HALF | ICO_STAGE_FULL),
          "a jump to the end: both");
    st = sampleLeft(&s, 0.0f, kAxis);
    CHECK(!(st & (ICO_STAGE_HALF | ICO_STAGE_FULL)), "a jump to rest: neither");
    /* NaN is released; the reset forgets a held pull */
    sampleLeft(&s, 1.0f, kAxis);
    {
        volatile float zero = 0.0f;
        st = sampleLeft(&s, zero / zero, kAxis);
    }
    CHECK(!(st & (ICO_STAGE_HALF | ICO_STAGE_FULL)), "NaN: released");
    sampleLeft(&s, 0.5f, kAxis);
    ico_trigger_stages_reset(&s);
    CHECK(!(sampleLeft(&s, 0.15f, kAxis) & ICO_STAGE_HALF), "after the reset: 0.15 is off");
    /* a button on the pad: both names together at half, not staged */
    ico_trigger_stages_reset(&s);
    st = sampleLeft(&s, 0.3f, kButtons);
    CHECK(st == ICO_STAGE_SET, "a button trigger at 0.3: sampled, off (0x%x)", st);
    st = sampleLeft(&s, 1.0f, kButtons);
    CHECK(st == (ICO_STAGE_SET | ICO_STAGE_HALF | ICO_STAGE_FULL),
          "a button trigger pressed: both names (0x%x)", st);
}

/* a table with the full pulls bound (Circle the left one, R1 also the
   right one), as a player's remap would leave it */
static void boundTable(IcoBindings *b, int stages)
{
    ico_bindings_defaults(b);
    CHECK(ico_bindings_set(b, "pad.circle", "east, lefttrigger_full") == 0, "pad.circle");
    CHECK(ico_bindings_set(b, "pad.r1", "rightshoulder, righttrigger_full") == 0, "pad.r1");
    if (stages >= 0) {
        CHECK(ico_bindings_set(b, "trigger_stages", stages ? "true" : "false") == 0,
              "trigger_stages");
    }
}

static void stepAt(IcoBindings *b, IcoTriggerStages *s, float l, float r, int sampled,
                   IcoVirtualPad *out)
{
    IcoInputRaw raw;

    memset(&raw, 0, sizeof(raw));
    raw.gamepads = 1;
    raw.dt = 1.0f / 60.0f;
    raw.gp[ICO_GP_LTRIGGER] = l;
    raw.gp[ICO_GP_RTRIGGER] = r;
    if (sampled) {
        ico_trigger_stages_sample(s, &raw, kAxis);
    }
    ico_bindings_step(b, &raw, out);
}

/* the option off against the option absent, frame by frame */
static void testOffIdentical(void)
{
    IcoBindings absent, off;
    IcoTriggerStages s;
    IcoVirtualPad a, o;
    int frames = 0, same = 0, l2 = 0;

    boundTable(&absent, -1);
    boundTable(&off, 0);
    CHECK(absent.trigger_stages == 0 && off.trigger_stages == 0, "both off");
    ico_trigger_stages_reset(&s);
    for (int dir = 0; dir < 2; dir++) {
        for (int i = 0; i <= 256; i++) {
            const float v = (float)(dir == 0 ? i : 256 - i) / 256.0f;

            stepAt(&absent, NULL, v, 1.0f - v, 0, &a);
            stepAt(&off, &s, v, 1.0f - v, 1, &o);
            frames++;
            same += memcmp(&a, &o, sizeof(a)) == 0;
            /* the plain names and the full ones at half, as before */
            if (((a.buttons & ICO_PAD_L2) != 0) != (v >= 0.5f) ||
                ((a.buttons & ICO_PAD_CIRCLE) != 0) != (v >= 0.5f) ||
                ((a.buttons & ICO_PAD_R1) != 0) != (1.0f - v >= 0.5f)) {
                l2++;
            }
        }
    }
    CHECK(frames == 514 && same == frames, "off: %d of %d frames the same as absent", same, frames);
    CHECK(l2 == 0, "off: every trigger name at half (%d frames not)", l2);
}

static void testOn(void)
{
    IcoBindings on, off;
    IcoTriggerStages s, s2;
    IcoVirtualPad v, w;
    int menusSame = 0, frames = 0;

    boundTable(&on, 1);
    boundTable(&off, 0);
    CHECK(on.trigger_stages == 1, "on from the config");
    ico_trigger_stages_reset(&s);
    ico_trigger_stages_reset(&s2);
    stepAt(&on, &s, 0.25f, 0.0f, 1, &v);
    CHECK((v.buttons & ICO_PAD_L2) && !(v.buttons & ICO_PAD_CIRCLE),
          "0.25: L2 (the half pull), no Circle (0x%x)", v.buttons);
    CHECK(v.menu_buttons & ICO_PAD_L2, "0.25: the menus' word has L2 too (0x%x)", v.menu_buttons);
    stepAt(&on, &s, 0.6f, 0.0f, 1, &v);
    CHECK((v.buttons & ICO_PAD_L2) && !(v.buttons & ICO_PAD_CIRCLE) &&
              (v.menu_buttons & ICO_PAD_L2),
          "0.6: L2 in both words, no Circle");
    stepAt(&on, &s, 0.95f, 0.0f, 1, &v);
    CHECK((v.buttons & (ICO_PAD_L2 | ICO_PAD_CIRCLE)) == (ICO_PAD_L2 | ICO_PAD_CIRCLE),
          "0.95: L2 stays on, Circle (the full pull) on (0x%x)", v.buttons);
    stepAt(&on, &s, 0.85f, 0.0f, 1, &v);
    CHECK(v.buttons & ICO_PAD_CIRCLE, "0.85 after: still full");
    stepAt(&on, &s, 0.5f, 0.0f, 1, &v);
    CHECK((v.buttons & ICO_PAD_L2) && !(v.buttons & ICO_PAD_CIRCLE), "0.5 after: half only");
    stepAt(&on, &s, 0.12f, 0.0f, 1, &v);
    CHECK(v.buttons & ICO_PAD_L2, "0.12 after: still the half pull");
    stepAt(&on, &s, 0.05f, 0.0f, 1, &v);
    CHECK(!(v.buttons & ICO_PAD_L2), "0.05: released");
    /* the menus' word on every frame of a sweep (the menus, photo mode,
       the model viewer, the touch layout editor and the game's readers of
       the default table such as the zoom on R2 read it): L2 and R2 exactly
       while the play word has them, at the half stage; the full pull on
       Circle (a face button: the menus go by position) never in it; the
       option off at half as before */
    ico_trigger_stages_reset(&s);
    for (int i = 0; i <= 512; i++) {
        const float x = (float)(i <= 256 ? i : 512 - i) / 256.0f;
        const unsigned int trig = ICO_PAD_L2 | ICO_PAD_R2;

        stepAt(&on, &s, x, x, 1, &v);
        stepAt(&off, &s2, x, x, 1, &w);
        frames++;
        menusSame += (v.menu_buttons & trig) == (v.buttons & trig) &&
                     !(v.menu_buttons & ICO_PAD_CIRCLE) &&
                     ((w.menu_buttons & ICO_PAD_L2) != 0) == (x >= 0.5f);
    }
    CHECK(menusSame == frames, "the menus' word through the stages (%d of %d)", menusSame, frames);
    /* a snapshot nothing sampled (no stage bits): at half, both names */
    stepAt(&on, NULL, 0.3f, 0.0f, 0, &v);
    CHECK(!(v.buttons & (ICO_PAD_L2 | ICO_PAD_CIRCLE)), "unsampled 0.3: off");
    stepAt(&on, NULL, 0.6f, 0.0f, 0, &v);
    CHECK((v.buttons & (ICO_PAD_L2 | ICO_PAD_CIRCLE)) == (ICO_PAD_L2 | ICO_PAD_CIRCLE),
          "unsampled 0.6: both at half");
    /* a trigger that is a button on the pad: both names at half */
    {
        IcoInputRaw raw;

        ico_trigger_stages_reset(&s);
        memset(&raw, 0, sizeof(raw));
        raw.gamepads = 1;
        raw.gp[ICO_GP_LTRIGGER] = 1.0f;
        ico_trigger_stages_sample(&s, &raw, kButtons);
        ico_bindings_step(&on, &raw, &v);
        CHECK((v.buttons & (ICO_PAD_L2 | ICO_PAD_CIRCLE)) == (ICO_PAD_L2 | ICO_PAD_CIRCLE),
              "a button trigger: both names");
        raw.gp[ICO_GP_LTRIGGER] = 0.0f;
        ico_trigger_stages_sample(&s, &raw, kButtons);
        ico_bindings_step(&on, &raw, &v);
        CHECK(!(v.buttons & (ICO_PAD_L2 | ICO_PAD_CIRCLE)), "a button trigger let go");
    }
    /* the right trigger's full pull on R1 beside the shoulder */
    ico_trigger_stages_reset(&s);
    stepAt(&on, &s, 0.0f, 0.5f, 1, &v);
    CHECK((v.buttons & ICO_PAD_R2) && !(v.buttons & ICO_PAD_R1), "right half: R2 only");
    stepAt(&on, &s, 0.0f, 0.92f, 1, &v);
    CHECK((v.buttons & (ICO_PAD_R2 | ICO_PAD_R1)) == (ICO_PAD_R2 | ICO_PAD_R1),
          "right full: R2 and R1");
}

/* each pad's own state; the merged snapshot is the OR of the pads' bits */
static void testPerPad(void)
{
    IcoTriggerStages a, b;
    IcoInputRaw ra, rb, merged;
    IcoBindings on;
    IcoVirtualPad v;

    ico_trigger_stages_reset(&a);
    ico_trigger_stages_reset(&b);
    /* pad A half-pulled, pad B resting at 0.15 (noise under the half
       threshold); the merged value (max) is A's */
    memset(&ra, 0, sizeof(ra));
    memset(&rb, 0, sizeof(rb));
    memset(&merged, 0, sizeof(merged));
    ra.gp[ICO_GP_LTRIGGER] = 0.5f;
    rb.gp[ICO_GP_LTRIGGER] = 0.15f;
    ico_trigger_stages_sample(&a, &ra, kAxis);
    ico_trigger_stages_sample(&b, &rb, kAxis);
    ico_trigger_stages_merge(&merged, &ra);
    ico_trigger_stages_merge(&merged, &rb);
    CHECK((merged.stage[0] & ICO_STAGE_HALF) && !(merged.stage[0] & ICO_STAGE_FULL),
          "A half, B noise: half, never full (0x%x)", merged.stage[0]);
    CHECK(!(rb.stage[0] & ICO_STAGE_HALF), "B alone: off");
    /* B pulled past full and back to 0.85 keeps its full pull; A rising to
       0.85 has none: each its own */
    ra.gp[ICO_GP_LTRIGGER] = 0.85f;
    rb.gp[ICO_GP_LTRIGGER] = 0.95f;
    ico_trigger_stages_sample(&a, &ra, kAxis);
    ico_trigger_stages_sample(&b, &rb, kAxis);
    rb.gp[ICO_GP_LTRIGGER] = 0.85f;
    ico_trigger_stages_sample(&b, &rb, kAxis);
    CHECK(!(ra.stage[0] & ICO_STAGE_FULL) && (rb.stage[0] & ICO_STAGE_FULL),
          "same value 0.85: A not full, B full");
    /* the second player's pad reads its own stages (kb2.c copies them) */
    boundTable(&on, 1);
    ico_kb2_player2(&on, &ra, ra.key, &v);
    CHECK((v.buttons & ICO_PAD_L2) && !(v.buttons & ICO_PAD_CIRCLE), "player 2, A: half only");
    rb.dt = 1.0f / 60.0f;
    ico_kb2_player2(&on, &rb, rb.key, &v);
    CHECK((v.buttons & (ICO_PAD_L2 | ICO_PAD_CIRCLE)) == (ICO_PAD_L2 | ICO_PAD_CIRCLE),
          "player 2, B: the full pull");
}

/* The players' paths as input_sdl.c runs them each vsync, with n pads
   (slots 0..n-1, each sampled through its own stages and merged with
   ico_input_raw_merge_pad as sample_pads does): player 1 steps with
   ico_kb2_player1_raw's snapshot, player 2 with slot 1's (ico_kb2_player2).
   l[i] / r[i]: slot i's triggers; a slot past n is empty. */
typedef struct Players {
    IcoInputRaw pad[3], merged;
    IcoVirtualPad p1, p2;
} Players;

static void playersStep(IcoBindings *b, IcoTriggerStages *st, unsigned open, const float *l,
                        const float *r, Players *out)
{
    IcoInputRaw p1raw;

    memset(out, 0, sizeof(*out));
    for (int i = 0; i < 3; i++) {
        IcoInputRaw *raw = &out->pad[i];

        if (!(open & (1u << i))) {
            continue; /* no pad in the slot: its snapshot stays zero */
        }
        raw->gamepads = 1;
        raw->dt = 1.0f / 60.0f;
        raw->gp[ICO_GP_LTRIGGER] = l[i];
        raw->gp[ICO_GP_RTRIGGER] = r[i];
        ico_trigger_stages_sample(&st[i], raw, kAxis);
        ico_input_raw_merge_pad(&out->merged, raw);
    }
    out->merged.dt = 1.0f / 60.0f;
    ico_kb2_player1_raw(b, &out->merged, &out->pad[0], &p1raw);
    ico_bindings_step(b, &p1raw, &out->p1);
    out->pad[1].dt = out->merged.dt;
    ico_kb2_player2(b, &out->pad[1], out->merged.key, &out->p2);
}

static void resetStages(IcoTriggerStages *st)
{
    for (int i = 0; i < 3; i++) {
        ico_trigger_stages_reset(&st[i]);
    }
}

#define TRIGGER_BITS (ICO_PAD_L2 | ICO_PAD_R2 | ICO_PAD_CIRCLE | ICO_PAD_R1)

static void testPlayers(void)
{
    for (int stages = 0; stages <= 1; stages++) {
        IcoBindings b;
        IcoTriggerStages st[3];
        Players p;

        /* circle: east and the left full pull; r1: rightshoulder and the
           right full pull; the plain triggers on L2 / R2 (the defaults) */
        boundTable(&b, stages);
        for (int n = 2; n <= 3; n++) {
            const unsigned open = n == 2 ? 0x3u : 0x7u;
            /* slot 1 at a light pull of R2 (0.3: the half stage with the
               option on, under 0.5) then all the way (1.0: the full pull,
               R1 bound); slot 2 (three pads) all the way on L2 (the left
               full pull, Circle bound); slot 0 at rest */
            const float l[3] = {0.0f, 0.0f, 1.0f}, rLight[3] = {0.0f, 0.3f, 0.0f},
                        rFull[3] = {0.0f, 1.0f, 0.0f};

            resetStages(st);
            playersStep(&b, st, open, l, rLight, &p);
            CHECK(p.merged.gamepads == n && p.merged.gp[ICO_GP_RTRIGGER] == 0.3f &&
                      (!stages || (p.merged.stage[ICO_STAGE_RIGHT] & ICO_STAGE_HALF) != 0),
                  "stages %d, %d pads: the merged snapshot holds slot 1's pull", stages, n);
            CHECK((p.p1.buttons & TRIGGER_BITS) == 0 && (p.p1.menu_buttons & TRIGGER_BITS) == 0,
                  "stages %d, %d pads: player 1 takes no trigger of slot 1 or 2 (buttons 0x%x, "
                  "menus 0x%x)",
                  stages, n, p.p1.buttons, p.p1.menu_buttons);
            CHECK(((p.p2.buttons & ICO_PAD_R2) != 0) == stages,
                  "stages %d, %d pads: player 2's light pull of R2 (0x%x)", stages, n,
                  p.p2.buttons);
            CHECK((p.p2.buttons & (ICO_PAD_L2 | ICO_PAD_CIRCLE)) == 0,
                  "stages %d, %d pads: slot 2's full pull reaches neither player", stages, n);
            playersStep(&b, st, open, l, rFull, &p);
            CHECK((p.p1.buttons & TRIGGER_BITS) == 0 && (p.p1.menu_buttons & TRIGGER_BITS) == 0,
                  "stages %d, %d pads: player 1 takes no full pull of slot 1 (0x%x)", stages, n,
                  p.p1.buttons);
            CHECK((p.p2.buttons & (ICO_PAD_R2 | ICO_PAD_R1)) == (ICO_PAD_R2 | ICO_PAD_R1),
                  "stages %d, %d pads: player 2's full pull (0x%x)", stages, n, p.p2.buttons);
        }
        {
            /* slot 0's own pulls reach player 1 and not player 2 */
            const float l[3] = {1.0f, 0.0f, 0.0f}, r[3] = {0.3f, 0.0f, 0.0f};

            resetStages(st);
            playersStep(&b, st, 0x7u, l, r, &p);
            CHECK((p.p1.buttons & (ICO_PAD_L2 | ICO_PAD_CIRCLE)) == (ICO_PAD_L2 | ICO_PAD_CIRCLE) &&
                      ((p.p1.buttons & ICO_PAD_R2) != 0) == stages,
                  "stages %d: player 1's own triggers (0x%x)", stages, p.p1.buttons);
            CHECK((p.p2.buttons & TRIGGER_BITS) == 0, "stages %d: player 2 takes none of slot 0's",
                  stages);
        }
        {
            /* a lone pad in slot 1 (slot 0 freed by an unplug): its
               triggers reach player 2 alone */
            const float l[3] = {0.0f, 1.0f, 0.0f}, r[3] = {0.0f, 0.3f, 0.0f};

            resetStages(st);
            playersStep(&b, st, 0x2u, l, r, &p);
            CHECK((p.p1.buttons & TRIGGER_BITS) == 0 && (p.p1.menu_buttons & TRIGGER_BITS) == 0,
                  "stages %d: a lone pad in slot 1 drives no trigger of player 1 (0x%x)", stages,
                  p.p1.buttons);
            CHECK((p.p2.buttons & (ICO_PAD_L2 | ICO_PAD_CIRCLE)) == (ICO_PAD_L2 | ICO_PAD_CIRCLE),
                  "stages %d: it drives player 2's (0x%x)", stages, p.p2.buttons);
        }
    }
}

/* one pull of the left trigger through the capture: the source it gives
   and on which snapshot */
static int capturePull(const float *values, int n, const int axis[2], int *at)
{
    IcoTriggerStages s;
    IcoTriggerCapture c;
    int got = 0;

    ico_trigger_stages_reset(&s);
    memset(&c, 0, sizeof(c));
    *at = -1;
    for (int i = 0; i < n; i++) {
        IcoInputRaw r;
        int src;

        memset(&r, 0, sizeof(r));
        r.gp[ICO_GP_LTRIGGER] = values[i];
        ico_trigger_stages_sample(&s, &r, axis);
        src = ico_trigger_capture_step(&c, &r, ICO_STAGE_LEFT);
        if (src != 0) {
            CHECK(got == 0, "one capture per pull");
            got = src;
            *at = i;
        }
    }
    return got;
}

static void testCapture(void)
{
    static const float kHalf[] = {0.0f, 0.3f, 0.6f, 0.7f, 0.4f, 0.12f, 0.05f, 0.0f};
    static const float kFull[] = {0.0f, 0.5f, 0.95f, 1.0f, 0.6f, 0.2f, 0.0f};
    static const float kButton[] = {0.0f, 1.0f, 1.0f, 0.0f};
    IcoTriggerCapture c;
    IcoInputRaw r;
    int at;

    CHECK(capturePull(kHalf, 8, kAxis, &at) == ICO_GP_LTRIGGER && at == 6,
          "a half pull: the plain source when released (at %d)", at);
    CHECK(capturePull(kFull, 7, kAxis, &at) == ICO_GP_LTRIGGER_FULL && at == 6,
          "a full pull: the full source when released (at %d)", at);
    CHECK(capturePull(kButton, 4, kButtons, &at) == ICO_GP_LTRIGGER && at == 3,
          "a button trigger: the plain source (at %d)", at);
    /* a snapshot nothing sampled ends nothing */
    memset(&c, 0, sizeof(c));
    memset(&r, 0, sizeof(r));
    r.stage[0] = ICO_STAGE_SET | ICO_STAGE_AXIS | ICO_STAGE_HALF | ICO_STAGE_FULL;
    CHECK(ico_trigger_capture_step(&c, &r, 0) == 0, "held: nothing yet");
    r.stage[0] = 0;
    CHECK(ico_trigger_capture_step(&c, &r, 0) == 0, "unsampled: nothing");
    r.stage[0] = ICO_STAGE_SET | ICO_STAGE_AXIS;
    CHECK(ico_trigger_capture_step(&c, &r, 0) == ICO_GP_LTRIGGER_FULL, "released: full");
    r.stage[1] = ICO_STAGE_SET | ICO_STAGE_AXIS | ICO_STAGE_HALF;
    CHECK(ico_trigger_capture_step(&c, &r, 1) == 0, "right held");
    r.stage[1] = ICO_STAGE_SET | ICO_STAGE_AXIS;
    CHECK(ico_trigger_capture_step(&c, &r, 1) == ICO_GP_RTRIGGER, "right released: plain");
    CHECK(ico_trigger_capture_step(&c, &r, 2) == 0 && ico_trigger_capture_step(&c, &r, -1) == 0,
          "out of range");
}

static const char kFile[] = "trigger_stages_test.toml";

static char *readAll(const char *path)
{
    FILE *f = fopen(path, "rb");
    char *a = calloc(1, 65536);
    if (f != NULL && a != NULL) {
        size_t got = fread(a, 1, 65535, f);
        a[got] = 0; /* the bytes read, ended (a short or failed read leaves an empty text) */
    }
    if (f != NULL) {
        fclose(f);
    }
    return a;
}

static void testConfigAndNames(void)
{
    IcoBindings b, c;
    char text[256];
    char *a, *after;

    /* the default, the parse, a bad value */
    ico_bindings_defaults(&b);
    CHECK(b.trigger_stages == 0, "off by default");
    CHECK(strstr(ico_bindings_default_text(), "trigger_stages = false\n") != NULL,
          "the default text");
    CHECK(ico_bindings_set(&b, "trigger_stages", "on") == 0 && b.trigger_stages == 1, "on");
    CHECK(ico_bindings_set(&b, "trigger_stages", "maybe") == -1 && b.trigger_stages == 1,
          "a bad value is ignored");
    /* nothing is bound to a full pull or an extra button by default */
    ico_bindings_defaults(&b);
    for (int t = 0; t < ICO_T_COUNT; t++) {
        for (int i = 0; i < ICO_BIND_MAX; i++) {
            const int s = b.gp[t][i];
            CHECK(s != ICO_GP_LTRIGGER_FULL && s != ICO_GP_RTRIGGER_FULL &&
                      !(s >= ICO_GP_MISC1 && s <= ICO_GP_MISC6),
                  "target %d: no full pull or extra button by default", t);
        }
    }
    /* the names, both ways */
    {
        static const char *const kNames[] = {"misc1",
                                             "misc2",
                                             "misc3",
                                             "misc4",
                                             "misc5",
                                             "misc6",
                                             "lefttrigger_full",
                                             "righttrigger_full"};
        static const int kSrc[] = {ICO_GP_MISC1,         ICO_GP_MISC2,        ICO_GP_MISC3,
                                   ICO_GP_MISC4,         ICO_GP_MISC5,        ICO_GP_MISC6,
                                   ICO_GP_LTRIGGER_FULL, ICO_GP_RTRIGGER_FULL};
        for (int i = 0; i < 8; i++) {
            CHECK(ico_gp_from_name(kNames[i]) == kSrc[i] &&
                      strcmp(ico_gp_name(kSrc[i]), kNames[i]) == 0,
                  "%s", kNames[i]);
        }
        CHECK(ico_gp_from_name("lefttrigger") == ICO_GP_LTRIGGER &&
                  ico_gp_from_name("righty+") == ICO_GP_RY_POS,
              "the old names keep their sources");
        CHECK(ico_gp_from_name("LeftTrigger_Full") == ICO_GP_LTRIGGER_FULL, "case and _");
    }
    /* an extra button bound and pressed (a GameCube controller's right
       trigger click is misc4) */
    {
        IcoInputRaw r;
        IcoVirtualPad v;

        ico_bindings_defaults(&b);
        CHECK(ico_bindings_set(&b, "pad.r1", "rightshoulder, misc4") == 0, "misc4 on R1");
        memset(&r, 0, sizeof(r));
        r.gamepads = 1;
        r.gp[ICO_GP_MISC4] = 1.0f;
        ico_bindings_step(&b, &r, &v);
        CHECK(v.buttons == ICO_PAD_R1, "misc4: R1 (0x%x)", v.buttons);
        CHECK(ico_bindings_assign(&b, ICO_T_L1, ICO_SRC_PAD, ICO_GP_MISC3) == 0 &&
                  b.gp[ICO_T_L1][0] == ICO_GP_MISC3,
              "misc3 assigned");
        CHECK(ico_bindings_assign(&b, ICO_T_L1, ICO_SRC_PAD, ICO_GP_RTRIGGER_FULL) == 0 &&
                  b.gp[ICO_T_L1][0] == ICO_GP_RTRIGGER_FULL,
              "the right full pull assigned");
        CHECK(ico_bindings_gp_default_target(ICO_GP_MISC1) == 0 &&
                  ico_bindings_gp_default_target(ICO_GP_LTRIGGER_FULL) == 0,
              "no default target");
    }
    /* the seam: off, on without a binding, on with the left one bound */
    ico_bindings_defaults(&b);
    CHECK(ico_trigger_stages_full_bound(&b, 0) == 0 && ico_trigger_stages_full_bound(&b, 1) == 0,
          "default: none");
    b.trigger_stages = 1;
    CHECK(ico_trigger_stages_full_bound(&b, 0) == 0, "on, nothing bound: none");
    ico_bindings_set(&b, "pad.circle", "lefttrigger_full");
    CHECK(ico_trigger_stages_full_bound(&b, 0) == 1 && ico_trigger_stages_full_bound(&b, 1) == 0,
          "on, the left one bound");
    b.trigger_stages = 0;
    CHECK(ico_trigger_stages_full_bound(&b, 0) == 0, "off again: none");
    CHECK(ico_trigger_stages_full_bound(NULL, 0) == 0 && ico_trigger_stages_full_bound(&b, 2) == 0,
          "NULL and out of range");
    /* the log line */
    CHECK(ico_trigger_stages_text(text, sizeof(text)) > 0 &&
              strcmp(text, "trigger stages on: half pull on at 0.20, off at 0.10; full pull on at "
                           "0.90, off at 0.80 (analog triggers only)") == 0,
          "the log line (%s)", text);
    CHECK(ico_trigger_stages_text(NULL, 0) == (int)strlen(text), "the length");

    /* the writer: a file without the key gains no line; the row stepped
       writes it alone; read back; Off again keeps the line as false */
    {
        FILE *f = fopen(kFile, "wb");
        CHECK(f != NULL, "the file");
        if (f != NULL) {
            fputs("# mine\n[input]\nrumble = true\n", f);
            fclose(f);
        }
    }
    ico_config_reset(kFile, "");
    CHECK(ico_config_save() == 0, "save");
    a = readAll(kFile);
    ico_config_reset(kFile, "");
    ico_input_reload_bindings(&b);
    CHECK(b.trigger_stages == 0, "absent: off");
    CHECK(ico_input_write_bindings(&b) >= 0, "write");
    CHECK(ico_config_save() == 0, "save");
    after = readAll(kFile);
    CHECK(a != NULL && after != NULL && strcmp(a, after) == 0 &&
              strstr(after, "trigger_stages") == NULL,
          "no line without a change");
    free(after);
    b.trigger_stages = 1;
    CHECK(ico_input_write_bindings(&b) >= 1 && ico_config_get_bool("input.trigger_stages", 0) == 1,
          "on: written");
    CHECK(ico_config_save() == 0, "save");
    after = readAll(kFile);
    {
        /* only that line is new: the file without it is the old one */
        static const char kLine[] = "trigger_stages = true\n";
        char *p = after != NULL ? strstr(after, kLine) : NULL;
        CHECK(p != NULL, "the line");
        if (p != NULL) {
            const size_t len = sizeof(kLine) - 1;
            memmove(p, p + len, strlen(p + len) + 1);
            CHECK(strcmp(after, a) == 0, "the line alone is new:\n%s\n--\n%s", after, a);
        }
    }
    free(after);
    ico_config_reset(kFile, "");
    ico_input_reload_bindings(&c);
    CHECK(c.trigger_stages == 1, "read back on");
    c.trigger_stages = 0;
    CHECK(ico_input_write_bindings(&c) >= 1 && ico_config_get_bool("input.trigger_stages", 1) == 0,
          "off again: the line stays, false");
    free(a);
    ico_config_reset(NULL, NULL);
    remove(kFile);
}

/* The extra buttons at the shipped defaults change nothing a player sees:
   a press of one bound to nothing reaches the remap screen's capture
   (ico_input_last_press) and not photo mode's prompts or the controller
   kind (ico_input_last_seen_press_kind, ico_bindings_press_seen); bound to
   an action, it shows like any button.  The device layer's path,
   ico_input_note_pad_press, is the one tested. */
static void testMiscPresses(void)
{
    IcoBindings b;
    int kind = -1, code = -1;
    unsigned int seq;

    ico_bindings_defaults(&b);
    for (int src = ICO_GP_MISC1; src <= ICO_GP_MISC6; src++) {
        CHECK(!ico_bindings_pad_source_bound(&b, src) && !ico_bindings_press_seen(&b, src),
              "defaults: extra button %d bound to nothing, its press not seen", src);
    }
    for (int src = 1; src < ICO_GP_COUNT; src++) {
        if (src < ICO_GP_MISC1 || src > ICO_GP_MISC6) {
            CHECK(ico_bindings_press_seen(&b, src), "source %d's press is seen", src);
        }
    }
    /* the last press a key: photo mode shows the keys */
    ico_input_note_press(ICO_SRC_KEY, 5);
    CHECK(ico_input_last_seen_press_kind() == ICO_SRC_KEY, "a key pressed last");
    for (int src = ICO_GP_MISC1; src <= ICO_GP_MISC6; src++) {
        const unsigned int before = ico_input_last_press(NULL, NULL);

        ico_input_note_pad_press(&b, src);
        seq = ico_input_last_press(&kind, &code);
        CHECK(seq != before && kind == ICO_SRC_PAD && code == src,
              "extra button %d: the remap capture sees it", src);
        CHECK(ico_input_last_seen_press_kind() == ICO_SRC_KEY,
              "extra button %d bound to nothing: photo mode still shows the keys", src);
    }
    /* bound: it shows */
    CHECK(ico_bindings_set(&b, "pad.circle", "east, misc2") == 0, "misc2 on Circle");
    CHECK(ico_bindings_pad_source_bound(&b, ICO_GP_MISC2) &&
              ico_bindings_press_seen(&b, ICO_GP_MISC2) &&
              !ico_bindings_press_seen(&b, ICO_GP_MISC1),
          "misc2 bound: seen; misc1 not");
    ico_input_note_pad_press(&b, ICO_GP_MISC2);
    CHECK(ico_input_last_seen_press_kind() == ICO_SRC_PAD, "a bound extra button shows");
    /* any other gamepad source shows as before */
    ico_input_note_press(ICO_SRC_MOUSE, 1);
    ico_input_note_pad_press(&b, ICO_GP_SOUTH);
    CHECK(ico_input_last_seen_press_kind() == ICO_SRC_PAD, "Cross shows");
    ico_input_note_press(ICO_SRC_KEY, 5);
    ico_input_note_pad_press(&b, ICO_GP_RTRIGGER_FULL);
    CHECK(ico_input_last_seen_press_kind() == ICO_SRC_PAD, "a full pull shows");
}

int main(void)
{
    testThresholds();
    testOffIdentical();
    testOn();
    testPerPad();
    testPlayers();
    testMiscPresses();
    testCapture();
    testConfigAndNames();
    if (s_fail != 0) {
        fprintf(stderr, "trigger_stages_test: %d failure(s)\n", s_fail);
        return 1;
    }
    printf("trigger_stages_test: ok\n");
    return 0;
}
