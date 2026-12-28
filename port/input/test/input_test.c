/*
 * port/input/test/input_test.c
 *
 * The input layers on the CPU (no SDL): binding resolution from config
 * text, the dead zone and quantisation, the stick fix, merging, the libpad
 * read buffer against a hand-written DualShock 2 frame, rumble,
 * Escape's button, whether Start opens the pause menu (the page shortcuts'
 * tap), the keyboard's second player (kb2.c: Yorda's keys on port 1,
 * masked for Ico, the presence rule, the config lines), and the shortcut
 * rows (names, F5 to F10, defaults, their held bits from a key, a mouse
 * button and a pad source with the keyboard switch off too, the
 * positional bit, the menu word, no swap into them, the config lines);
 * the touchpad's click (its name, Select's second default source beside
 * Back, a config's own Select row kept, its press Select in play and in
 * the menus, a remap of Back leaving Select the touchpad).
 */
#include <libpad.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "config.h"
#include "host_config.h"
#include "input.h"
#include "mouse_look.h"
#include "pointer.h"
#include "touch_edit.h"

static int failures;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                           \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

static float absf(float v)
{
    return v < 0 ? -v : v;
}

static int near_(float a, float b, float tol)
{
    return absf(a - b) <= tol;
}

static int has_key(const unsigned char *row, int key)
{
    int i;

    for (i = 0; i < ICO_BIND_MAX; i++) {
        if (row[i] == key) {
            return 1;
        }
    }
    return 0;
}

static void test_toml(void)
{
    IcoToml *t = ico_toml_parse("top = 1\n"
                                "# comment\n"
                                "[input]\n"
                                "deadzone = 0.2   # trailing\n"
                                "kb.cross = \"Space # not a comment\"\n"
                                "  mouse = false\n"
                                "[input.kb]\n"
                                "circle = [\"E\", 'Enter']\n"
                                "[gameplay]\r\n"
                                "stick_fix = true\r\n"
                                "deadzone = 1\n"
                                "[input]\n"
                                "deadzone = 0.3\n");

    CHECK(t != NULL);
    CHECK(strcmp(ico_toml_get(t, "top"), "1") == 0);
    CHECK(near_((float)ico_toml_get_float(t, "input.deadzone", 0), 0.3f, 1e-6f));
    CHECK(strcmp(ico_toml_get(t, "input.kb.cross"), "Space # not a comment") == 0);
    CHECK(strcmp(ico_toml_get(t, "input.kb.circle"), "[\"E\", 'Enter']") == 0);
    CHECK(ico_toml_get_bool(t, "input.mouse", 1) == 0);
    CHECK(ico_toml_get_bool(t, "gameplay.stick_fix", 0) == 1);
    CHECK(ico_toml_get(t, "input.nothing") == NULL);
    CHECK(ico_toml_get_bool(t, "input.nothing", 1) == 1);
    ico_toml_free(t);
}

static void test_bindings_defaults(void)
{
    IcoBindings b;

    ico_bindings_defaults(&b);
    CHECK(has_key(b.kb[ICO_T_CROSS], ICO_KEY_SPACE));
    CHECK(has_key(b.kb[ICO_T_START], ICO_KEY_RETURN));
    CHECK(has_key(b.kb[ICO_T_SELECT], ICO_KEY_BACKSPACE));
    CHECK(has_key(b.kb[ICO_T_L1], ICO_KEY_TAB) && has_key(b.kb[ICO_T_L1], ICO_KEY_GRAVE));
    CHECK(has_key(b.kb[ICO_T_LSTICK_UP], ICO_KEY_W) && has_key(b.kb[ICO_T_LSTICK_LEFT], ICO_KEY_A));
    CHECK(has_key(b.kb[ICO_T_RSTICK_RIGHT], ICO_KEY_L));
    CHECK(has_key(b.kb[ICO_T_LEFT], ICO_KEY_LEFT));
    CHECK(has_key(b.walk, ICO_KEY_LSHIFT));
    CHECK(has_key(b.mouse[ICO_T_CROSS], 1) && has_key(b.mouse[ICO_T_CIRCLE], 2));
    CHECK(has_key(b.gp[ICO_T_CROSS], ICO_GP_SOUTH) && has_key(b.gp[ICO_T_CIRCLE], ICO_GP_EAST));
    CHECK(has_key(b.gp[ICO_T_SQUARE], ICO_GP_WEST) && has_key(b.gp[ICO_T_TRIANGLE], ICO_GP_NORTH));
    CHECK(has_key(b.gp[ICO_T_L2], ICO_GP_LTRIGGER) && has_key(b.gp[ICO_T_R3], ICO_GP_RSTICK));
    CHECK(has_key(b.gp[ICO_T_START], ICO_GP_START) && has_key(b.gp[ICO_T_SELECT], ICO_GP_BACK));
    CHECK(near_(b.deadzone, 0.12f, 1e-6f) && near_(b.walk_scale, 0.5f, 1e-6f));
    /* Escape and Android's Back are not bindable (keys.def): they press
       Start or Triangle outside the bindings (test_escape), so Start's
       keyboard row is Enter alone, on Android too */
    CHECK(b.kb[ICO_T_START][0] == ICO_KEY_RETURN && b.kb[ICO_T_START][1] == ICO_KEY_NONE);
    CHECK(ico_key_from_name("back") == ICO_KEY_NONE);
    CHECK(ico_key_from_name("escape") == ICO_KEY_NONE);
    /* names round trip */
    CHECK(ico_key_from_name("left shift") == ICO_KEY_LSHIFT);
    CHECK(ico_key_from_name("LSHIFT") == ICO_KEY_LSHIFT);
    CHECK(ico_key_from_name("return") == ICO_KEY_RETURN);
    CHECK(ico_key_from_name("nonsense") == ICO_KEY_NONE);
    CHECK(strcmp(ico_key_name(ico_key_from_name("PageDown")), "PageDown") == 0);
    CHECK(ico_target_from_name("Cross") == ICO_T_CROSS);
    CHECK(ico_target_from_name("rstick_down") == ICO_T_RSTICK_DOWN);
    CHECK(ico_gp_from_name("leftx-") == ICO_GP_LX_NEG);
    CHECK(ICO_T_CROSS == 6 && (1u << ICO_T_CROSS) == ICO_PAD_CROSS);
    CHECK((1u << ICO_T_START) == ICO_PAD_START && (1u << ICO_T_LEFT) == ICO_PAD_LEFT);
}

static void test_bindings_config(void)
{
    IcoBindings b;
    IcoToml *t = ico_toml_parse("[input]\n"
                                "deadzone = 0.25\n"
                                "gamepad = false\n"
                                "kb.cross = \"Enter, X\"\n"
                                "kb.walk = [\"LeftCtrl\"]\n"
                                "mouse_decay = 0.5\n"
                                "[input.pad]\n"
                                "l1 = \"none\"\n"
                                "cross = \"east\"\n"
                                "[input.mouse]\n"
                                "cross = \"\"\n"
                                "[gameplay]\n"
                                "stick_fix = true\n");

    ico_input_set_stick_fix(0);
    ico_bindings_defaults(&b);
    CHECK(ico_input_apply_toml(&b, t) == 0);
    CHECK(near_(b.deadzone, 0.25f, 1e-6f) && b.gamepad == 0 && near_(b.mouse_decay, 0.5f, 1e-6f));
    CHECK(has_key(b.kb[ICO_T_CROSS], ICO_KEY_RETURN) && has_key(b.kb[ICO_T_CROSS], ICO_KEY_X));
    CHECK(!has_key(b.kb[ICO_T_CROSS], ICO_KEY_SPACE)); /* replaced, not added */
    CHECK(has_key(b.walk, ICO_KEY_LCTRL) && !has_key(b.walk, ICO_KEY_LSHIFT));
    CHECK(b.gp[ICO_T_L1][0] == 0);
    CHECK(has_key(b.gp[ICO_T_CROSS], ICO_GP_EAST) && !has_key(b.gp[ICO_T_CROSS], ICO_GP_SOUTH));
    CHECK(b.mouse[ICO_T_CROSS][0] == 0 && has_key(b.mouse[ICO_T_CIRCLE], 2)); /* others kept */
    CHECK(has_key(b.kb[ICO_T_CIRCLE], ICO_KEY_E));                            /* untouched */
    CHECK(ico_input_stick_fix_enabled() == 1);
    ico_toml_free(t);
    ico_input_set_stick_fix(0);

    /* mistakes: reported, the rest applied */
    ico_bindings_defaults(&b);
    CHECK(ico_bindings_set(&b, "kb.cross", "Space, Bogus") == -1);
    CHECK(has_key(b.kb[ICO_T_CROSS], ICO_KEY_SPACE));
    CHECK(ico_bindings_set(&b, "kb.nope", "A") == -1);
    CHECK(ico_bindings_set(&b, "deadzone", "7") == -1 && near_(b.deadzone, 0.12f, 1e-6f));
    CHECK(ico_bindings_set(&b, "bogus", "1") == -1);
    CHECK(ico_bindings_set(&b, "kb.cross", "A,B,C,D,E") == 0 && b.kb[ICO_T_CROSS][3] != 0);

    /* the mouse camera's keys; a hold outside 0..10 is refused */
    ico_bindings_defaults(&b);
    CHECK(b.mouse_camera == 1 && near_(b.mouse_hold, 0.75f, 1e-6f));
    CHECK(strstr(ico_bindings_default_text(), "mouse_camera = true\n") != NULL &&
          strstr(ico_bindings_default_text(), "mouse_hold = 0.75\n") != NULL);
    CHECK(ico_bindings_set(&b, "mouse_camera", "false") == 0 && b.mouse_camera == 0);
    CHECK(ico_bindings_set(&b, "mouse_hold", "2") == 0 && near_(b.mouse_hold, 2.0f, 1e-6f));
    CHECK(ico_bindings_set(&b, "mouse_hold", "0") == 0 && b.mouse_hold == 0.0f);
    CHECK(ico_bindings_set(&b, "mouse_hold", "11") == -1 && b.mouse_hold == 0.0f);
    CHECK(ico_bindings_set(&b, "mouse_hold", "-1") == -1 && b.mouse_hold == 0.0f);
    /* the superseded mouse_invert_y reads as Invert camera up/down
       (camera_invert_y) when the file has no camera_invert_y */
    t = ico_toml_parse("[input]\nmouse_camera = false\nmouse_hold = 1.5\nmouse_invert_y = true\n");
    ico_bindings_defaults(&b);
    CHECK(ico_input_apply_toml(&b, t) == 0);
    CHECK(b.mouse_camera == 0 && near_(b.mouse_hold, 1.5f, 1e-6f) && b.camera_invert_y == 1);
    ico_toml_free(t);

    /* the speed, range and swing back keys: the defaults, the speed's range
       0.5..10 */
    ico_bindings_defaults(&b);
    CHECK(b.mouse_camera_speed == 1.0f && b.mouse_full_range == 0 && b.mouse_return == 1);
    CHECK(strstr(ico_bindings_default_text(), "mouse_camera_speed = 1.0\n") != NULL &&
          strstr(ico_bindings_default_text(), "mouse_full_range = false\n") != NULL &&
          strstr(ico_bindings_default_text(), "mouse_return = true\n") != NULL);
    CHECK(ico_bindings_set(&b, "mouse_camera_speed", "0.5") == 0 && b.mouse_camera_speed == 0.5f);
    CHECK(ico_bindings_set(&b, "mouse_camera_speed", "10") == 0 && b.mouse_camera_speed == 10.0f);
    CHECK(ico_bindings_set(&b, "mouse_camera_speed", "0.4") == -1 && b.mouse_camera_speed == 10.0f);
    CHECK(ico_bindings_set(&b, "mouse_camera_speed", "11") == -1 && b.mouse_camera_speed == 10.0f);
    CHECK(ico_bindings_set(&b, "mouse_full_range", "true") == 0 && b.mouse_full_range == 1);
    CHECK(ico_bindings_set(&b, "mouse_full_range", "maybe") == -1 && b.mouse_full_range == 1);
    CHECK(ico_bindings_set(&b, "mouse_return", "false") == 0 && b.mouse_return == 0);
    t = ico_toml_parse("[input]\nmouse_camera_speed = 3\nmouse_full_range = true\n"
                       "mouse_return = false\n");
    ico_bindings_defaults(&b);
    CHECK(ico_input_apply_toml(&b, t) == 0);
    CHECK(b.mouse_camera_speed == 3.0f && b.mouse_full_range == 1 && b.mouse_return == 0);
    ico_toml_free(t);
}

/* The capture rule (mouse_look.c) and photo mode's accumulator */
static void test_mouse_capture(void)
{
    IcoCaptureState play, c;
    float dx, dy;

    memset(&play, 0, sizeof(play));
    play.focus = play.look = play.boy = 1;
    play.stage = 11;
    play.layout = 54;
    CHECK(ico_mouse_capture_rule(&play) == ICO_CAPTURE_STICK);
    c = play;
    c.layout = 55; /* a scene */
    CHECK(ico_mouse_capture_rule(&c) == ICO_CAPTURE_STICK);
    c = play;
    c.paused = 1;
    CHECK(ico_mouse_capture_rule(&c) == ICO_CAPTURE_OFF);
    c = play;
    c.stage = 1; /* the title */
    c.layout = 13;
    CHECK(ico_mouse_capture_rule(&c) == ICO_CAPTURE_OFF);
    c = play;
    c.layout = 13;
    CHECK(ico_mouse_capture_rule(&c) == ICO_CAPTURE_OFF);
    c = play;
    c.stage = 1;
    CHECK(ico_mouse_capture_rule(&c) == ICO_CAPTURE_OFF);
    c = play;
    c.loading = 1;
    CHECK(ico_mouse_capture_rule(&c) == ICO_CAPTURE_OFF);
    c = play;
    c.movie = 1;
    CHECK(ico_mouse_capture_rule(&c) == ICO_CAPTURE_OFF);
    c = play;
    c.viewer = 1;
    CHECK(ico_mouse_capture_rule(&c) == ICO_CAPTURE_OFF);
    c = play;
    c.credits = 1;
    CHECK(ico_mouse_capture_rule(&c) == ICO_CAPTURE_OFF);
    c = play;
    c.boy = 0;
    CHECK(ico_mouse_capture_rule(&c) == ICO_CAPTURE_OFF);
    c = play;
    c.focus = 0;
    CHECK(ico_mouse_capture_rule(&c) == ICO_CAPTURE_OFF);
    c = play;
    c.look = 0;
    CHECK(ico_mouse_capture_rule(&c) == ICO_CAPTURE_OFF);
    /* photo mode: the game paused under it, the motion as degrees */
    c = play;
    c.paused = 1;
    c.photo = 1;
    CHECK(ico_mouse_capture_rule(&c) == ICO_CAPTURE_DELTA);
    c.look = 0;
    CHECK(ico_mouse_capture_rule(&c) == ICO_CAPTURE_OFF);
    c.look = 1;
    c.focus = 0;
    CHECK(ico_mouse_capture_rule(&c) == ICO_CAPTURE_OFF);
    CHECK(ico_mouse_capture_rule(NULL) == ICO_CAPTURE_OFF);

    /* the accumulator: sums until taken, then empty; reset drops it */
    ico_mouse_look_reset();
    CHECK(ico_mouse_look_take(&dx, &dy) == 0 && dx == 0.0f && dy == 0.0f);
    ico_mouse_look_add(3.0f, -2.0f);
    ico_mouse_look_add(1.5f, 4.0f);
    CHECK(ico_mouse_look_take(&dx, &dy) == 1 && dx == 4.5f && dy == 2.0f);
    CHECK(ico_mouse_look_take(&dx, &dy) == 0 && dx == 0.0f && dy == 0.0f);
    ico_mouse_look_add(7.0f, 7.0f);
    ico_mouse_look_reset();
    CHECK(ico_mouse_look_take(&dx, &dy) == 0);
}

/* Escape's button (mouse_look.c): Start in play, so the pause menu opens,
   Triangle (back) anywhere else, chosen at the press and kept while held */
static void test_escape(void)
{
    IcoCaptureState play, c;
    IcoEscapeLatch l;
    const unsigned start = 1u << ICO_T_START, triangle = 1u << ICO_T_TRIANGLE;

    memset(&play, 0, sizeof(play));
    play.boy = 1;
    play.stage = 11;
    play.layout = ICO_CAPTURE_LAYOUT_PLAY;
    CHECK(ico_escape_target(&play) == ICO_T_START);
    c = play;
    c.layout = ICO_CAPTURE_LAYOUT_SCENE;
    CHECK(ico_escape_target(&c) == ICO_T_START);
    /* neither the focus nor the mouse camera matters */
    c = play;
    c.focus = 1;
    c.look = 1;
    CHECK(ico_escape_target(&c) == ICO_T_START);
    /* the pause menu and its pages: back */
    c = play;
    c.paused = 1;
    CHECK(ico_escape_target(&c) == ICO_T_TRIANGLE);
    /* the title and its pages (New Game confirms on Start) */
    c = play;
    c.stage = 1;
    c.layout = 13;
    CHECK(ico_escape_target(&c) == ICO_T_TRIANGLE);
    c = play;
    c.layout = 57; /* another layout */
    CHECK(ico_escape_target(&c) == ICO_T_TRIANGLE);
    c = play;
    c.photo = 1;
    CHECK(ico_escape_target(&c) == ICO_T_TRIANGLE);
    c.paused = 1;
    CHECK(ico_escape_target(&c) == ICO_T_TRIANGLE);
    c = play;
    c.boy = 0;
    CHECK(ico_escape_target(&c) == ICO_T_TRIANGLE);
    c = play;
    c.loading = 1;
    CHECK(ico_escape_target(&c) == ICO_T_TRIANGLE);
    c = play;
    c.movie = 1;
    CHECK(ico_escape_target(&c) == ICO_T_TRIANGLE);
    c = play;
    c.viewer = 1;
    CHECK(ico_escape_target(&c) == ICO_T_TRIANGLE);
    c = play;
    /* the Extras credits: Start, which leaves them, in a scene and while
       the next one loads */
    c.credits = 1;
    c.layout = ICO_CAPTURE_LAYOUT_SCENE;
    CHECK(ico_escape_target(&c) == ICO_T_START);
    c.loading = 1;
    CHECK(ico_escape_target(&c) == ICO_T_START);
    CHECK(ico_escape_target(NULL) == ICO_T_TRIANGLE);
    /* Start opens the pause menu (F6's tap) on the play layout only: not
       in a scene (Start skips it), paused, in photo mode or on the title */
    CHECK(ico_start_opens_pause(&play));
    c = play;
    c.focus = 1;
    c.look = 1;
    CHECK(ico_start_opens_pause(&c));
    c = play;
    c.layout = ICO_CAPTURE_LAYOUT_SCENE;
    CHECK(!ico_start_opens_pause(&c));
    c = play;
    c.paused = 1;
    CHECK(!ico_start_opens_pause(&c));
    c = play;
    c.photo = 1;
    CHECK(!ico_start_opens_pause(&c));
    c = play;
    c.stage = 1;
    CHECK(!ico_start_opens_pause(&c));
    c = play;
    c.movie = 1;
    CHECK(!ico_start_opens_pause(&c));
    CHECK(!ico_start_opens_pause(NULL));
    /* the game's Button configuration screen: no button, in or out of the
       pause menu (Triangle would be assigned to the highlighted action) */
    c = play;
    c.layout = ICO_CAPTURE_LAYOUT_KEY_CONFIG;
    CHECK(ico_escape_target(&c) == ICO_ESCAPE_NONE);
    c.paused = 1;
    CHECK(ico_escape_target(&c) == ICO_ESCAPE_NONE);
    c.stage = 1;
    CHECK(ico_escape_target(&c) == ICO_ESCAPE_NONE);

    /* held in play: Start each step, still Start once the pause menu is
       open (a held Escape does not close what it opened) */
    memset(&l, 0, sizeof(l));
    CHECK(ico_escape_take(&l) == 0);
    ico_escape_latch(&l, 1, &play);
    CHECK(ico_escape_take(&l) == start);
    c = play;
    c.paused = 1;
    ico_escape_latch(&l, 1, &c); /* a second down while held: no change */
    CHECK(ico_escape_take(&l) == start);
    CHECK(ico_escape_take(&l) == start); /* held past the tap's steps */
    ico_escape_latch(&l, 0, NULL);
    CHECK(ico_escape_take(&l) == 0);
    /* the next press, paused: Triangle, kept after the menu closes */
    ico_escape_latch(&l, 1, &c);
    CHECK(ico_escape_take(&l) == triangle);
    ico_escape_latch(&l, 1, &play);
    CHECK(ico_escape_take(&l) == triangle);
    ico_escape_latch(&l, 0, NULL);
    CHECK(ico_escape_take(&l) == 0);
    /* a press and release between two steps reaches exactly two steps,
       one Main tick (the game reads the pad every second vsync) */
    ico_escape_latch(&l, 1, &play);
    ico_escape_latch(&l, 0, NULL);
    CHECK(ico_escape_take(&l) == start);
    CHECK(ico_escape_take(&l) == start);
    CHECK(ico_escape_take(&l) == 0);
    CHECK(ico_escape_take(&l) == 0);
    /* a new press inside a tap's steps is not dropped: it keeps the tap's
       button (the pause menu opened by now does not make it Triangle) and
       lasts its own two steps, then as long as it is held */
    ico_escape_latch(&l, 1, &play);
    ico_escape_latch(&l, 0, NULL);
    CHECK(ico_escape_take(&l) == start);
    ico_escape_latch(&l, 1, &c);
    CHECK(ico_escape_take(&l) == start);
    CHECK(ico_escape_take(&l) == start);
    CHECK(ico_escape_take(&l) == start);
    ico_escape_latch(&l, 0, NULL);
    CHECK(ico_escape_take(&l) == 0);
    /* the same with a tap: two steps from the second press */
    ico_escape_latch(&l, 1, &play);
    ico_escape_latch(&l, 0, NULL);
    CHECK(ico_escape_take(&l) == start);
    ico_escape_latch(&l, 1, &c);
    ico_escape_latch(&l, 0, NULL);
    CHECK(ico_escape_take(&l) == start);
    CHECK(ico_escape_take(&l) == start);
    CHECK(ico_escape_take(&l) == 0);
    /* once the steps are over, the next press chooses again */
    ico_escape_latch(&l, 1, &c);
    CHECK(ico_escape_take(&l) == triangle);
    ico_escape_latch(&l, 0, NULL);
    CHECK(ico_escape_take(&l) == triangle);
    CHECK(ico_escape_take(&l) == 0);
    /* on the Button configuration screen a press, held or tapped, puts
       nothing on the pad, and a press after it chooses again */
    c = play;
    c.layout = ICO_CAPTURE_LAYOUT_KEY_CONFIG;
    ico_escape_latch(&l, 1, &c);
    CHECK(ico_escape_take(&l) == 0);
    CHECK(ico_escape_take(&l) == 0);
    CHECK(ico_escape_take(&l) == 0);
    ico_escape_latch(&l, 0, NULL);
    ico_escape_latch(&l, 1, &c);
    ico_escape_latch(&l, 0, NULL);
    CHECK(ico_escape_take(&l) == 0);
    CHECK(ico_escape_take(&l) == 0);
    c.layout = 57;
    ico_escape_latch(&l, 1, &c);
    CHECK(ico_escape_take(&l) == triangle);
    ico_escape_latch(&l, 0, NULL);
}

static void test_quantise(void)
{
    float x, y;

    CHECK(ico_input_quantise(0.0f) == 128);
    CHECK(ico_input_quantise(-1.0f) == 0);
    CHECK(ico_input_quantise(1.0f) == 255);
    CHECK(ico_input_quantise(-5.0f) == 0 && ico_input_quantise(5.0f) == 255);
    CHECK(ico_input_quantise(0.5f) == 191); /* floor(1.5 * 127.5 + .5) = 191 */
    CHECK(ico_input_quantise(-0.5f) == 64);
    {
        int v, last = -1, ok = 1;

        for (v = -1000; v <= 1000; v++) {
            int q = ico_input_quantise((float)v / 1000.0f);

            ok &= q >= last;
            last = q;
        }
        CHECK(ok);
    }
    /* dead zone: inside the zone is an exact centre; the edge is continuous */
    x = 0.08f;
    y = -0.05f;
    ico_input_deadzone(&x, &y, 0.12f);
    CHECK(x == 0.0f && y == 0.0f);
    CHECK(ico_input_quantise(x) == 128 && ico_input_quantise(y) == 128);
    x = 0.56f;
    y = 0.0f;
    ico_input_deadzone(&x, &y, 0.12f);
    CHECK(near_(x, 0.5f, 1e-4f) && y == 0.0f);
    x = 1.0f;
    y = 0.0f;
    ico_input_deadzone(&x, &y, 0.12f);
    CHECK(near_(x, 1.0f, 1e-5f));
    x = 0.6f;
    y = 0.8f;
    ico_input_deadzone(&x, &y, 0.2f); /* length 1 stays 1, direction kept */
    CHECK(near_(x, 0.6f, 1e-4f) && near_(y, 0.8f, 1e-4f));
}

static void test_stick_fix(void)
{
    static const struct {
        float ratio; /* tan of the angle to the nearest axis */
        float deg;
    } t[] = {{0.0f, 0.0f},      {0.17633f, 10.0f}, {0.41421f, 22.5f},
             {0.57735f, 30.0f}, {0.83910f, 40.0f}, {1.0f, 45.0f}};

    unsigned i;
    float x, y;

    /* the stick fix table: scale = 1 + 0.2 * d / 45 */
    for (i = 0; i < sizeof(t) / sizeof(t[0]); i++) {
        float s = ico_input_stick_fix_scale(1.0f, t[i].ratio);

        CHECK(near_(s, 1.0f + 0.2f * t[i].deg / 45.0f, 0.002f));
        s = ico_input_stick_fix_scale(-t[i].ratio, -1.0f); /* the other octants */
        CHECK(near_(s, 1.0f + 0.2f * t[i].deg / 45.0f, 0.002f));
    }
    /* axis aligned: unchanged */
    x = 0.7f;
    y = 0.0f;
    ico_input_stick_fix(&x, &y);
    CHECK(x == 0.7f && y == 0.0f);
    x = 0.0f;
    y = -1.0f;
    ico_input_stick_fix(&x, &y);
    CHECK(x == 0.0f && y == -1.0f);
    /* 45 degrees: magnitude x1.2 */
    x = 0.4f;
    y = 0.4f;
    ico_input_stick_fix(&x, &y);
    CHECK(near_(x, 0.48f, 0.002f) && near_(y, 0.48f, 0.002f));
    x = -0.4f;
    y = 0.4f;
    ico_input_stick_fix(&x, &y);
    CHECK(near_(x, -0.48f, 0.002f) && near_(y, 0.48f, 0.002f));
    /* capped to the square, direction kept, never shrunk */
    x = 0.9f;
    y = 0.9f;
    ico_input_stick_fix(&x, &y);
    CHECK(near_(x, 1.0f, 1e-5f) && near_(y, 1.0f, 1e-5f));
    x = 1.0f;
    y = 0.5f;
    ico_input_stick_fix(&x, &y);
    CHECK(x == 1.0f && y == 0.5f); /* component already at the edge: scale 1 */
    x = 0.8f;
    y = 0.4f;
    {
        float before = x * x + y * y;

        ico_input_stick_fix(&x, &y);
        CHECK(x * x + y * y >= before);
        CHECK(near_(y / x, 0.5f, 1e-4f));
        CHECK(x <= 1.0f);
    }
    /* what the game does with it: iosPadNormalizeStick divides the length by
       1 + 0.2 * d / 45 with d the whole degrees folded to 0..45; the fix
       leaves the length within 0.5 percent of the input, never below it */
    for (i = 0; i < sizeof(t) / sizeof(t[0]); i++) {
        float s = ico_input_stick_fix_scale(1.0f, t[i].ratio);
        int whole = (int)t[i].deg; /* the game truncates (an int degree) */
        float game = 1.0f + (float)whole * 0.2f / 45.0f;
        float net = s / game;

        CHECK(net >= 0.998f && net <= 1.0f + 0.2f / 45.0f + 0.002f);
    }
}

static void test_merge(void)
{
    IcoVirtualPad a, b;

    memset(&a, 0, sizeof(a));
    memset(&b, 0, sizeof(b));
    a.buttons = ICO_PAD_CROSS;
    b.buttons = ICO_PAD_START | ICO_PAD_CROSS;
    a.lx = 0.3f;
    a.ly = 0.3f;
    b.lx = -0.9f;
    b.ly = 0.0f;
    a.rx = 0.5f;
    b.rx = 0.2f;
    b.ry = 0.2f;
    a.menu_buttons = ICO_PAD_TRIANGLE;
    b.menu_buttons = ICO_PAD_START | ICO_PAD_L1;
    ico_vpad_merge(&a, &b);
    CHECK(a.buttons == (ICO_PAD_CROSS | ICO_PAD_START));
    CHECK(a.menu_buttons == (ICO_PAD_TRIANGLE | ICO_PAD_START | ICO_PAD_L1));
    CHECK(a.lx == -0.9f && a.ly == 0.0f); /* the larger magnitude */
    CHECK(a.rx == 0.5f && a.ry == 0.0f);
    /* a tie keeps dst */
    a.lx = 0.5f;
    a.ly = 0.0f;
    b.lx = 0.0f;
    b.ly = 0.5f;
    ico_vpad_merge(&a, &b);
    CHECK(a.lx == 0.5f && a.ly == 0.0f);
}

static void blank(IcoInputRaw *r)
{
    memset(r, 0, sizeof(*r));
}

static void test_step(void)
{
    IcoBindings b;
    IcoInputRaw r;
    IcoVirtualPad v;
    int i;

    ico_bindings_defaults(&b);
    blank(&r);
    ico_bindings_step(&b, &r, &v);
    CHECK(v.buttons == 0 && v.lx == 0 && v.ly == 0 && v.rx == 0 && v.ry == 0);
    CHECK(ico_input_quantise(v.lx) == 128);

    /* keyboard: W is stick up at full deflection, Shift walks at 0.5 */
    r.key[ICO_KEY_W] = 1;
    ico_bindings_step(&b, &r, &v);
    CHECK(v.lx == 0.0f && v.ly == -1.0f);
    r.key[ICO_KEY_LSHIFT] = 1;
    ico_bindings_step(&b, &r, &v);
    CHECK(v.ly == -0.5f);
    CHECK(ico_input_quantise(v.ly) == 64);
    r.key[ICO_KEY_D] = 1; /* diagonal: a unit vector, not the square's corner */
    r.key[ICO_KEY_LSHIFT] = 0;
    ico_bindings_step(&b, &r, &v);
    CHECK(near_(v.lx, 0.7071f, 1e-3f) && near_(v.ly, -0.7071f, 1e-3f));
    r.key[ICO_KEY_S] = 1; /* opposite keys cancel */
    ico_bindings_step(&b, &r, &v);
    CHECK(v.ly == 0.0f && v.lx == 1.0f);
    blank(&r);
    /* buttons and the right stick, d-pad */
    r.key[ICO_KEY_SPACE] = 1;
    r.key[ICO_KEY_RETURN] = 1;
    r.key[ICO_KEY_LEFT] = 1;
    r.key[ICO_KEY_J] = 1;
    ico_bindings_step(&b, &r, &v);
    CHECK(v.buttons == (ICO_PAD_CROSS | ICO_PAD_START | ICO_PAD_LEFT));
    CHECK(v.rx == -1.0f && v.ry == 0.0f);
    blank(&r);
    r.key[ICO_KEY_TAB] = 1;
    ico_bindings_step(&b, &r, &v);
    CHECK(v.buttons == ICO_PAD_L1);
    blank(&r);
    r.key[ICO_KEY_BACKSPACE] = 1;
    ico_bindings_step(&b, &r, &v);
    CHECK(v.buttons == ICO_PAD_SELECT);

    /* mouse buttons */
    blank(&r);
    r.mouse[1] = 1;
    r.mouse[2] = 1;
    ico_bindings_step(&b, &r, &v);
    CHECK(v.buttons == (ICO_PAD_CROSS | ICO_PAD_CIRCLE));

    /* the mouse camera. Motion moves a held look offset (1/400 a
       count at sensitivity 1); the stick is its direction at 48.5/127.5
       (just past the game's dead zone of 48) plus 71.5/127.5 of its
       length; still for mouse_hold (0.75 s), it relaxes to centre */
    CHECK(b.mouse_camera == 1 && near_(b.mouse_hold, 0.75f, 1e-6f) && b.camera_invert_y == 0);
    blank(&r);
    r.mouse_dx = 100.0f; /* a quarter of the offset */
    ico_bindings_step(&b, &r, &v);
    CHECK(near_(v.rx, (48.5f + 71.5f * 0.25f) / 127.5f, 1e-4f) && v.ry == 0.0f);
    r.mouse_dx = 0.0f;
    for (i = 0; i < 30; i++) { /* half a second still: held */
        ico_bindings_step(&b, &r, &v);
    }
    CHECK(near_(v.rx, (48.5f + 71.5f * 0.25f) / 127.5f, 1e-4f));
    r.dt = 0.05f;
    for (i = 0; i < 10; i++) { /* to 1 s: a quarter second of relaxing */
        ico_bindings_step(&b, &r, &v);
    }
    CHECK(near_(b.look_x, 0.25f * 0.36788f, 2e-3f) && v.rx > 48.5f / 127.5f &&
          v.rx < (48.5f + 71.5f * 0.25f) / 127.5f);
    for (i = 0; i < 25; i++) { /* to 2.25 s: centre */
        ico_bindings_step(&b, &r, &v);
    }
    CHECK(v.rx == 0.0f && v.ry == 0.0f && b.look_x == 0.0f);
    r.dt = 0.0f;
    /* one count already passes the dead zone, either way */
    r.mouse_dx = 1.0f;
    ico_bindings_step(&b, &r, &v);
    CHECK(ico_input_quantise(v.rx) >= 176); /* 176 - 127.5 > 48 */
    ico_bindings_mouse_reset(&b);
    r.mouse_dx = -1.0f;
    ico_bindings_step(&b, &r, &v);
    CHECK(ico_input_quantise(v.rx) <= 79);
    /* a flick: the offset clamps to the unit circle, the stick to 120/127.5;
       the same distance back is centre */
    ico_bindings_mouse_reset(&b);
    r.mouse_dx = 5000.0f;
    ico_bindings_step(&b, &r, &v);
    CHECK(near_(v.rx, 120.0f / 127.5f, 1e-4f) && v.ry == 0.0f);
    r.mouse_dx = -400.0f;
    ico_bindings_step(&b, &r, &v);
    CHECK(v.rx == 0.0f && v.ry == 0.0f);
    r.mouse_dx = 5000.0f; /* diagonal: the unit circle */
    r.mouse_dy = 5000.0f;
    ico_bindings_step(&b, &r, &v);
    CHECK(near_(v.rx * v.rx + v.ry * v.ry, (120.0f / 127.5f) * (120.0f / 127.5f), 1e-3f) &&
          v.rx > 0 && v.ry > 0);
    /* sensitivity 2 doubles the offset */
    ico_bindings_mouse_reset(&b);
    b.mouse_sens = 2.0f;
    r.mouse_dx = 100.0f;
    r.mouse_dy = 0.0f;
    ico_bindings_step(&b, &r, &v);
    CHECK(near_(v.rx, (48.5f + 71.5f * 0.5f) / 127.5f, 1e-4f));
    b.mouse_sens = 1.0f;
    /* Invert camera up/down is the pad host's, on the merged stick
       (pad_invert_test): the step gives the mouse's stick as moved */
    ico_bindings_mouse_reset(&b);
    b.camera_invert_y = 1;
    r.mouse_dx = 0.0f;
    r.mouse_dy = 100.0f;
    ico_bindings_step(&b, &r, &v);
    CHECK(near_(v.ry, (48.5f + 71.5f * 0.25f) / 127.5f, 1e-4f) && v.rx == 0.0f);
    b.camera_invert_y = 0;
    r.mouse_dy = -100.0f;
    ico_bindings_step(&b, &r, &v);
    CHECK(v.ry == 0.0f); /* the same 100 counts back up */
    /* the reset: centre at once */
    r.mouse_dy = 100.0f;
    ico_bindings_step(&b, &r, &v);
    CHECK(v.ry > 0.0f);
    ico_bindings_mouse_reset(&b);
    r.mouse_dy = 0.0f;
    ico_bindings_step(&b, &r, &v);
    CHECK(v.rx == 0.0f && v.ry == 0.0f && b.look_idle > 0.0f);
    /* the keyboard's J (full left) beats a small move */
    r.key[ICO_KEY_J] = 1;
    r.mouse_dx = 10.0f;
    ico_bindings_step(&b, &r, &v);
    CHECK(v.rx == -1.0f);
    r.key[ICO_KEY_J] = 0;
    /* mouse camera off: no stick, the buttons still work */
    ico_bindings_mouse_reset(&b);
    b.mouse_camera = 0;
    r.mouse[1] = 1;
    r.mouse_dx = 100.0f;
    ico_bindings_step(&b, &r, &v);
    CHECK(v.rx == 0.0f && v.buttons == ICO_PAD_CROSS);
    b.mouse_camera = 1;
    /* swings back off: the offset stays past the hold, until the next motion */
    ico_bindings_mouse_reset(&b);
    b.mouse_return = 0;
    r.mouse[1] = 0;
    r.mouse_dx = 100.0f;
    r.dt = 0.05f;
    ico_bindings_step(&b, &r, &v);
    r.mouse_dx = 0.0f;
    for (i = 0; i < 100; i++) { /* five seconds still */
        ico_bindings_step(&b, &r, &v);
    }
    CHECK(near_(b.look_x, 0.25f, 1e-6f) && near_(v.rx, (48.5f + 71.5f * 0.25f) / 127.5f, 1e-4f));
    r.mouse_dx = 100.0f;
    ico_bindings_step(&b, &r, &v);
    CHECK(near_(b.look_x, 0.5f, 1e-6f));
    b.mouse_return = 1;
    r.mouse_dx = 0.0f;
    for (i = 0; i < 100; i++) { /* swinging back on again: it relaxes to centre */
        ico_bindings_step(&b, &r, &v);
    }
    CHECK(b.look_x == 0.0f && v.rx == 0.0f);
    r.dt = 0.0f;
    /* the mouse drives the camera only while its stick beats the keys' and the
       gamepad's (a tie goes to them) */
    ico_bindings_mouse_reset(&b);
    r.mouse_dx = 100.0f;
    ico_bindings_step(&b, &r, &v);
    CHECK(b.mouse_drives == 1);
    r.mouse_dx = 0.0f;
    r.gamepads = 1;
    r.axis[2] = 1.0f; /* the pad's right stick fully over */
    ico_bindings_step(&b, &r, &v);
    CHECK(b.mouse_drives == 0 && near_(v.rx, 1.0f, 1e-4f));
    r.axis[2] = 0.0f;
    r.gamepads = 0;
    ico_bindings_step(&b, &r, &v);
    CHECK(b.mouse_drives == 1);
    /* the touch look pad, merged after the step as ico_touch_update does:
       a centred pad leaves the mouse in charge, a longer stick takes the
       camera from it */
    {
        IcoVirtualPad touch;

        memset(&touch, 0, sizeof(touch));
        ico_vpad_merge(&v, &touch);
        ico_bindings_mouse_merged(&b, &v);
        CHECK(b.mouse_drives == 1);
        touch.rx = 1.0f;
        ico_vpad_merge(&v, &touch);
        ico_bindings_mouse_merged(&b, &v);
        CHECK(b.mouse_drives == 0 && v.rx == 1.0f);
    }
    ico_bindings_step(&b, &r, &v);
    CHECK(b.mouse_drives == 1);
    ico_bindings_mouse_reset(&b);
    ico_bindings_step(&b, &r, &v);
    CHECK(b.mouse_drives == 0);
    b.mouse_camera = 0;
    r.mouse_dx = 100.0f;
    ico_bindings_step(&b, &r, &v);
    CHECK(b.mouse_drives == 0);
    b.mouse_camera = 1;
    ico_bindings_mouse_reset(&b);
    r.mouse[1] = 1;
    r.mouse_dx = 100.0f;
    /* mouse off: neither */
    b.mouse_on = 0;
    ico_bindings_step(&b, &r, &v);
    CHECK(v.rx == 0.0f && v.buttons == 0);
    b.mouse_on = 1;

    /* gamepad: dead zone, deflection, buttons, triggers */
    blank(&r);
    r.gamepads = 1;
    r.axis[0] = 0.08f; /* inside 0.12 */
    r.axis[1] = -0.05f;
    ico_bindings_step(&b, &r, &v);
    CHECK(v.lx == 0.0f && v.ly == 0.0f);
    CHECK(ico_input_quantise(v.lx) == 128 && ico_input_quantise(v.ly) == 128);
    r.axis[0] = 1.0f;
    r.axis[1] = 0.0f;
    r.axis[3] = -1.0f;
    r.gp[ICO_GP_SOUTH] = 1.0f;
    r.gp[ICO_GP_LTRIGGER] = 0.7f;
    r.gp[ICO_GP_RTRIGGER] = 0.3f; /* under the threshold */
    r.gp[ICO_GP_DPUP] = 1.0f;
    ico_bindings_step(&b, &r, &v);
    CHECK(near_(v.lx, 1.0f, 1e-4f) && near_(v.ry, -1.0f, 1e-4f));
    CHECK(v.buttons == (ICO_PAD_CROSS | ICO_PAD_L2 | ICO_PAD_UP));
    /* a stick direction as a source for a button (config can do it) */
    ico_bindings_set(&b, "pad.square", "leftx+");
    ico_bindings_step(&b, &r, &v);
    CHECK((v.buttons & ICO_PAD_SQUARE) != 0);

    /* merged: pad and keyboard together; buttons OR, the larger stick wins */
    blank(&r);
    r.gamepads = 1;
    r.axis[0] = 0.45f; /* after the dead zone: 0.375; under the 50 % button threshold */
    r.gp[ICO_GP_EAST] = 1.0f;
    r.key[ICO_KEY_SPACE] = 1;
    r.key[ICO_KEY_A] = 1; /* left, full: bigger than the pad's */
    ico_bindings_step(&b, &r, &v);
    CHECK(v.buttons == (ICO_PAD_CIRCLE | ICO_PAD_CROSS));
    CHECK(v.lx == -1.0f);
    r.key[ICO_KEY_A] = 0;
    ico_bindings_step(&b, &r, &v);
    CHECK(near_(v.lx, 0.375f, 1e-3f));

    /* disabled devices */
    b.keyboard = 0;
    r.key[ICO_KEY_A] = 1;
    ico_bindings_step(&b, &r, &v);
    CHECK(v.buttons == ICO_PAD_CIRCLE && v.lx > 0);
    b.gamepad = 0;
    ico_bindings_step(&b, &r, &v);
    CHECK(v.buttons == 0 && v.lx == 0.0f);
}

static void test_separate_gamepad_bindings(void)
{
    IcoBindings bindings1, bindings2;
    IcoInputRaw raw1, raw2;
    IcoVirtualPad v1, v2;

    ico_bindings_defaults(&bindings1);
    ico_bindings_defaults(&bindings2);
    blank(&raw1);
    blank(&raw2);
    raw1.gamepads = raw2.gamepads = 1;
    raw1.gp[ICO_GP_SOUTH] = 1.0f;
    raw1.axis[0] = -1.0f;
    raw2.gp[ICO_GP_EAST] = 1.0f;
    raw2.axis[0] = 1.0f;
    ico_bindings_step(&bindings1, &raw1, &v1);
    ico_bindings_step(&bindings2, &raw2, &v2);

    CHECK(v1.buttons == ICO_PAD_CROSS && v1.menu_buttons == ICO_PAD_CROSS && v1.lx < -0.99f);
    CHECK(v2.buttons == ICO_PAD_CIRCLE && v2.menu_buttons == ICO_PAD_CIRCLE && v2.lx > 0.99f);
}

/* one gamepad source held on its own: the (play, menu) words it gives */
static void gp_press(IcoBindings *b, int src, unsigned int *play, unsigned int *menu)
{
    IcoInputRaw r;
    IcoVirtualPad v;

    blank(&r);
    r.gp[src] = 1.0f;
    ico_bindings_step(b, &r, &v);
    *play = v.buttons;
    *menu = v.menu_buttons;
}

static void test_menu_word(void)
{
    IcoBindings b, def;
    IcoInputRaw r;
    IcoVirtualPad v;
    unsigned int play, menu;
    int s, t;

    /* the default-target table is the shipped gamepad rows */
    ico_bindings_defaults(&def);
    for (s = 1; s < ICO_GP_COUNT; s++) {
        unsigned int want = 0;

        for (t = 0; t < ICO_T_BUTTONS; t++) {
            if (has_key(def.gp[t], s)) {
                want |= 1u << t;
            }
        }
        CHECK(ico_bindings_gp_default_target(s) == want);
    }
    CHECK(ico_bindings_gp_default_target(ICO_GP_LX_NEG) == 0);

    /* defaults: both words are the same for every source */
    ico_bindings_defaults(&b);
    for (s = 1; s < ICO_GP_BUTTONS; s++) {
        gp_press(&b, s, &play, &menu);
        CHECK(play == menu);
    }

    /* Cross and Triangle swapped: south plays Triangle, the menus keep Cross */
    ico_bindings_assign(&b, ICO_T_TRIANGLE, ICO_SRC_PAD, ICO_GP_SOUTH);
    gp_press(&b, ICO_GP_SOUTH, &play, &menu);
    CHECK(play == ICO_PAD_TRIANGLE && menu == ICO_PAD_CROSS);
    gp_press(&b, ICO_GP_NORTH, &play, &menu);
    CHECK(play == ICO_PAD_CROSS && menu == ICO_PAD_TRIANGLE);

    /* south on R1, the right shoulder on Cross: no two bits from one press */
    ico_bindings_defaults(&b);
    memset(b.gp[ICO_T_R1], 0, ICO_BIND_MAX);
    memset(b.gp[ICO_T_CROSS], 0, ICO_BIND_MAX);
    b.gp[ICO_T_R1][0] = ICO_GP_SOUTH;
    b.gp[ICO_T_CROSS][0] = ICO_GP_RSHOULDER;
    gp_press(&b, ICO_GP_SOUTH, &play, &menu);
    CHECK(play == ICO_PAD_R1 && menu == ICO_PAD_CROSS);
    gp_press(&b, ICO_GP_RSHOULDER, &play, &menu);
    CHECK(play == ICO_PAD_CROSS && menu == ICO_PAD_R1);

    /* a d-pad source moved off its direction still navigates the menus */
    ico_bindings_defaults(&b);
    ico_bindings_assign(&b, ICO_T_L1, ICO_SRC_PAD, ICO_GP_DPUP); /* Up takes the shoulder */
    gp_press(&b, ICO_GP_DPUP, &play, &menu);
    CHECK(play == ICO_PAD_L1 && menu == ICO_PAD_UP);

    /* a stick half-axis on a face button has no default: nothing in the menus */
    ico_bindings_defaults(&b);
    memset(b.gp[ICO_T_SQUARE], 0, ICO_BIND_MAX);
    b.gp[ICO_T_SQUARE][0] = ICO_GP_LX_POS;
    blank(&r);
    r.axis[0] = 1.0f;
    ico_bindings_step(&b, &r, &v);
    CHECK((v.buttons & ICO_PAD_SQUARE) != 0 && v.menu_buttons == 0);

    /* Start and the triggers follow the remap in both words */
    ico_bindings_defaults(&b);
    ico_bindings_assign(&b, ICO_T_START, ICO_SRC_PAD, ICO_GP_BACK);
    gp_press(&b, ICO_GP_BACK, &play, &menu);
    CHECK(play == ICO_PAD_START && menu == ICO_PAD_START);

    /* gamepad off: nothing from it in either word */
    ico_bindings_defaults(&b);
    b.gamepad = 0;
    gp_press(&b, ICO_GP_SOUTH, &play, &menu);
    CHECK(play == 0 && menu == 0);

    /* keyboard: Space moved to R1 is R1 in both words */
    ico_bindings_defaults(&b);
    memset(b.kb[ICO_T_CROSS], 0, ICO_BIND_MAX);
    memset(b.kb[ICO_T_R1], 0, ICO_BIND_MAX);
    b.kb[ICO_T_R1][0] = ICO_KEY_SPACE;
    blank(&r);
    r.key[ICO_KEY_SPACE] = 1;
    ico_bindings_step(&b, &r, &v);
    CHECK(v.buttons == ICO_PAD_R1 && v.menu_buttons == ICO_PAD_R1);
    /* and with a swapped pad pressed too, the words OR */
    ico_bindings_assign(&b, ICO_T_TRIANGLE, ICO_SRC_PAD, ICO_GP_SOUTH);
    r.gp[ICO_GP_SOUTH] = 1.0f;
    ico_bindings_step(&b, &r, &v);
    CHECK(v.buttons == (ICO_PAD_R1 | ICO_PAD_TRIANGLE));
    CHECK(v.menu_buttons == (ICO_PAD_R1 | ICO_PAD_CROSS));
}

static void test_assign_swap(void)
{
    IcoBindings b, def;
    int i;

    ico_bindings_defaults(&def);

    /* south to Triangle: Cross receives Triangle's old source */
    b = def;
    CHECK(ico_bindings_assign(&b, ICO_T_TRIANGLE, ICO_SRC_PAD, ICO_GP_SOUTH) == 0);
    CHECK(b.gp[ICO_T_TRIANGLE][0] == ICO_GP_SOUTH && b.gp[ICO_T_TRIANGLE][1] == 0);
    CHECK(b.gp[ICO_T_CROSS][0] == ICO_GP_NORTH && b.gp[ICO_T_CROSS][1] == 0);
    CHECK(memcmp(b.kb, def.kb, sizeof(b.kb)) == 0); /* keyboard rows untouched */
    CHECK(memcmp(b.mouse, def.mouse, sizeof(b.mouse)) == 0);

    /* a source nobody holds: no loser */
    b = def;
    CHECK(ico_bindings_assign(&b, ICO_T_CROSS, ICO_SRC_PAD, ICO_GP_LY_NEG) == 0);
    CHECK(b.gp[ICO_T_CROSS][0] == ICO_GP_LY_NEG && b.gp[ICO_T_CROSS][1] == 0);
    CHECK(b.gp[ICO_T_TRIANGLE][0] == ICO_GP_NORTH);

    /* the target's previous row is empty: the loser ends up empty */
    b = def;
    memset(b.gp[ICO_T_L2], 0, ICO_BIND_MAX);
    CHECK(ico_bindings_assign(&b, ICO_T_L2, ICO_SRC_PAD, ICO_GP_RTRIGGER) == 0);
    CHECK(b.gp[ICO_T_L2][0] == ICO_GP_RTRIGGER && b.gp[ICO_T_R2][0] == 0);

    /* several sources on the target: all go to the loser, capped */
    b = def;
    for (i = 0; i < ICO_BIND_MAX; i++) {
        b.gp[ICO_T_L1][i] = (unsigned char)(ICO_GP_DPUP + i);
    }
    b.gp[ICO_T_R1][1] = ICO_GP_LX_POS; /* the loser keeps this one besides */
    CHECK(ico_bindings_assign(&b, ICO_T_L1, ICO_SRC_PAD, ICO_GP_RSHOULDER) == 0);
    CHECK(b.gp[ICO_T_L1][0] == ICO_GP_RSHOULDER && b.gp[ICO_T_L1][1] == 0);
    CHECK(b.gp[ICO_T_R1][0] == ICO_GP_LX_POS && b.gp[ICO_T_R1][1] == ICO_GP_DPUP &&
          b.gp[ICO_T_R1][2] == ICO_GP_DPDOWN && b.gp[ICO_T_R1][3] == ICO_GP_DPLEFT);

    /* the mouse swaps the same way */
    b = def;
    CHECK(ico_bindings_assign(&b, ICO_T_CIRCLE, ICO_SRC_MOUSE, 1) == 0);
    CHECK(b.mouse[ICO_T_CIRCLE][0] == 1 && b.mouse[ICO_T_CROSS][0] == 2);
    CHECK(memcmp(b.gp, def.gp, sizeof(b.gp)) == 0);

    /* the same source on the same target: no other row moves */
    b = def;
    CHECK(ico_bindings_assign(&b, ICO_T_CROSS, ICO_SRC_PAD, ICO_GP_SOUTH) == 0);
    CHECK(memcmp(b.gp, def.gp, sizeof(b.gp)) == 0);

    /* a keyboard assign leaves the pad rows alone and swaps the keys */
    b = def;
    CHECK(ico_bindings_assign(&b, ICO_T_CIRCLE, ICO_SRC_KEY, ICO_KEY_SPACE) == 0);
    CHECK(b.kb[ICO_T_CIRCLE][0] == ICO_KEY_SPACE && b.kb[ICO_T_CROSS][0] == ICO_KEY_E);
    CHECK(memcmp(b.gp, def.gp, sizeof(b.gp)) == 0);
}

/* The menus' pointer (pointer.c): its place, the clicks and the wheel
   between two takes, and leaving the window */
static void test_pointer(void)
{
    IcoPointerTick t;

    ico_pointer_reset();
    CHECK(ico_pointer_take(&t) == 0 && !t.valid && !t.moved && t.clicks == 0 && t.wheel == 0);
    /* a move: the place, clamped to the window */
    ico_pointer_move(0.25f, 1.5f);
    CHECK(ico_pointer_take(&t) == 1 && t.valid && t.moved && t.x == 0.25f && t.y == 1.0f);
    /* the take cleared the edges, the place stays */
    CHECK(ico_pointer_take(&t) == 0 && t.valid && !t.moved && t.clicks == 0 && t.x == 0.25f);
    /* two clicks between takes count two; a release alone is no click */
    ico_pointer_button(1);
    ico_pointer_button(0);
    ico_pointer_button(1);
    ico_pointer_button(0);
    CHECK(ico_pointer_take(&t) == 1 && t.clicks == 2 && !t.moved);
    ico_pointer_button(0);
    CHECK(ico_pointer_take(&t) == 1 && t.clicks == 0);
    CHECK(ico_pointer_take(&t) == 0 && t.clicks == 0);
    /* the other buttons are use of the mouse, no click */
    ico_pointer_other_button();
    CHECK(ico_pointer_take(&t) == 1 && t.clicks == 0);
    /* a fractional wheel (a touchpad) adds up to whole notches; the rest
       waits, both ways */
    ico_pointer_wheel(0.5f);
    CHECK(ico_pointer_take(&t) == 1 && t.wheel == 0);
    ico_pointer_wheel(0.75f);
    CHECK(ico_pointer_take(&t) == 1 && t.wheel == 1);
    ico_pointer_wheel(0.75f); /* 0.25 + 0.75 */
    CHECK(ico_pointer_take(&t) == 1 && t.wheel == 1);
    ico_pointer_wheel(-2.5f);
    CHECK(ico_pointer_take(&t) == 1 && t.wheel == -2);
    ico_pointer_wheel(-0.5f); /* -0.5 - 0.5 */
    CHECK(ico_pointer_take(&t) == 1 && t.wheel == -1);
    CHECK(ico_pointer_take(&t) == 0 && t.wheel == 0);
    /* leaving: no place and no move until the next move */
    ico_pointer_move(0.5f, 0.5f);
    ico_pointer_leave();
    CHECK(ico_pointer_take(&t) == 1 && !t.valid && !t.moved);
    ico_pointer_button(1);
    CHECK(ico_pointer_take(&t) == 1 && !t.valid && t.clicks == 1);
    ico_pointer_move(0.75f, 0.0f);
    CHECK(ico_pointer_take(&t) == 1 && t.valid && t.moved && t.x == 0.75f && t.y == 0.0f);
    /* the menu flag, and the reset */
    ico_pointer_set_menu(1);
    CHECK(ico_pointer_menu() == 1);
    ico_pointer_set_menu(0);
    CHECK(ico_pointer_menu() == 0);
    ico_pointer_set_menu(1);
    ico_pointer_wheel(0.5f);
    ico_pointer_reset();
    CHECK(ico_pointer_menu() == 0);
    ico_pointer_wheel(0.5f);
    CHECK(ico_pointer_take(&t) == 1 && t.wheel == 0 && !t.valid);
    ico_pointer_reset();
}

static void test_frame(void)
{
    IcoVirtualPad v;
    IcoPadFrame f;

    memset(&v, 0, sizeof(v));
    v.lx = -1.0f;
    v.ly = 0.4f;
    v.rx = 0.4f;
    v.ry = 0.4f;
    ico_input_vpad_to_frame(&v, 0, 0, &f);
    CHECK(f.lx == 0 && f.ly == 179 && f.rx == 179 && f.ry == 179);
    ico_input_vpad_to_frame(&v, 1, 0, &f); /* the fix: 0.4 -> 0.48 at 45 degrees */
    CHECK(f.rx == 189 && f.ry == 189);
    CHECK(f.lx == 0);                      /* an x of -1 and y 0.4 is capped: already at the edge */
    ico_input_vpad_to_frame(&v, 0, 1, &f); /* mirror: X negated, both sticks */
    CHECK(f.lx == 255 && f.ly == 179 && f.rx == 77 && f.ry == 179);
    memset(&v, 0, sizeof(v));
    ico_input_vpad_to_frame(&v, 1, 1, &f); /* idle stays 128 under both */
    CHECK(f.lx == 128 && f.ly == 128 && f.rx == 128 && f.ry == 128);
}

static void expect_frame(const unsigned char *got, const unsigned char *want, int line)
{
    if (memcmp(got, want, 32) != 0) {
        int i;

        fprintf(stderr, "FAIL line %d: pad buffer differs:\n", line);
        for (i = 0; i < 32; i++) {
            if (got[i] != want[i]) {
                fprintf(stderr, "  byte %d: got %02x want %02x\n", i, got[i], want[i]);
            }
        }
        failures++;
    }
}

static void test_libpad(void)
{
    unsigned char dma[256], d[32];
    IcoVirtualPad v, v2;
    unsigned short hi, lo;
    unsigned char align[6] = {0, 1, 0xFF, 0xFF, 0xFF, 0xFF};
    unsigned char act[6];

    ico_pad_script_clear();
    ico_input_set_live(0);
    ico_input_set_stick_fix(0);
    ico_input_set_mirror(0);
    CHECK(scePadInit(0) == 1);
    CHECK(scePadPortOpen(0, 0, dma) == 1);
    /* nothing feeding it: no controller */
    CHECK(scePadGetState(0, 0) == 0 && scePadRead(0, 0, d) == 0);
    CHECK(scePadInfoMode(0, 0, 1, 0) == 0 && scePadSetMainMode(0, 0, 1, 3) == 0);
    /* the menus' word of a missing pad: nothing held (0xFF, active low) */
    memset(d, 0, sizeof(d));
    CHECK(scePadRead(0, 0, d) == 0 && d[20] == 0xFF && d[21] == 0xFF);
    CHECK(ico_pad_menu_word(d) == 0);

    ico_input_set_live(1);
    CHECK(scePadGetState(0, 0) == 6 && scePadGetState(1, 0) == 0);
    CHECK(scePadRead(1, 0, d) == 0);
    ico_input_set_gamepad_present(1, 1);
    CHECK(scePadGetState(1, 0) == 6);
    /* the DualShock 2 power-up and pad.c's walk to analog */
    CHECK(scePadInfoMode(0, 0, 1, 0) == 4);
    CHECK(scePadInfoMode(0, 0, 2, 0) == 0);
    CHECK(scePadInfoMode(0, 0, 4, -1) == 2);
    CHECK(scePadSetMainMode(0, 0, 1, 3) == 1 && scePadGetReqState(0, 0) == 0);
    CHECK(scePadInfoMode(0, 0, 1, 0) == 7);
    CHECK(scePadInfoPressMode(0, 0) == 0);
    CHECK(scePadInfoAct(0, 0, -1, 0) == 2);
    CHECK(scePadSetActAlign(0, 0, (char *)align) == 1);

    memset(&v, 0, sizeof(v));
    v.buttons = ICO_PAD_CROSS | ICO_PAD_START | ICO_PAD_LEFT;
    /* Cross and Triangle swapped under Remap controls: the menu word differs */
    v.menu_buttons = ICO_PAD_TRIANGLE | ICO_PAD_START | ICO_PAD_LEFT;
    v.lx = 1.0f;
    v.ly = -1.0f;
    v.rx = 0.0f;
    v.ry = 1.0f;
    ico_input_set_vpad(&v);
    memset(d, 0xEE, sizeof(d));
    CHECK(scePadRead(0, 0, d) == 32);
    {
        /* analog DualShock 2, hand written: ok, id 0x73, buttons ~0x8840 as
           byte 2 = ~0x88 = 0x77 and byte 3 = ~0x40 = 0xBF (active low), then
           right x, right y, left x, left y */
        unsigned char want[32] = {0x00, 0x73, 0x77, 0xBF, 128, 255, 255, 0};

        /* bytes 20,21: the menu word ~(TRIANGLE | START | LEFT) = 0x77 0xEF */
        want[20] = 0x77;
        want[21] = 0xEF;
        /* hand-written: START 0x0800, LEFT 0x8000 in byte 2 high: 0x88 */
        expect_frame(d, want, __LINE__);
    }
    /* pad.c's own decode of that: ((hi << 8) | lo) ^ 0xFFFF is the logical word */
    CHECK((unsigned)(((d[2] << 8) | d[3]) ^ 0xFFFF) ==
          (ICO_PAD_CROSS | ICO_PAD_START | ICO_PAD_LEFT));
    CHECK(ico_pad_menu_word(d) == (ICO_PAD_TRIANGLE | ICO_PAD_START | ICO_PAD_LEFT));

    memset(&v2, 0, sizeof(v2));
    v2.buttons = ICO_PAD_CIRCLE;
    v2.menu_buttons = ICO_PAD_SQUARE;
    v2.lx = -1.0f;
    v2.ly = 0.25f;
    v2.rx = 0.5f;
    ico_input_set_vpad_for_port(1, &v2);
    CHECK(scePadSetMainMode(1, 0, 1, 3) == 1);
    CHECK(scePadRead(1, 0, d) == 32 && d[1] == 0x73);
    CHECK(((((unsigned int)d[2] << 8) | d[3]) ^ 0xFFFFu) == ICO_PAD_CIRCLE);
    CHECK(ico_pad_menu_word(d) == ICO_PAD_SQUARE);
    CHECK(d[4] == 191 && d[5] == 128 && d[6] == 0 && d[7] == 159);
    CHECK(scePadRead(0, 0, d) == 32 && d[1] == 0x73);
    CHECK(((((unsigned int)d[2] << 8) | d[3]) ^ 0xFFFFu) ==
          (ICO_PAD_CROSS | ICO_PAD_START | ICO_PAD_LEFT));
    CHECK(d[4] == 128 && d[5] == 255 && d[6] == 255 && d[7] == 0);
    ico_input_set_gamepad_present(1, 0);
    CHECK(scePadGetState(1, 0) == 0 && scePadRead(1, 0, d) == 0);
    ico_input_set_gamepad_present(1, 1);

    /* digital mode: id 0x41, sticks centred */
    CHECK(scePadSetMainMode(0, 0, 0, 2) == 1);
    CHECK(scePadRead(0, 0, d) == 32);
    {
        unsigned char want[32] = {0x00, 0x41, 0x77, 0xBF, 128, 128, 128, 128};

        want[20] = 0x77;
        want[21] = 0xEF;
        expect_frame(d, want, __LINE__);
    }
    CHECK(scePadInfoMode(0, 0, 1, 0) == 4);

    /* analog with pressure (id 0x79): bytes 8-19 are right left up down
       triangle circle cross square L1 R1 L2 R2 */
    CHECK(scePadSetMainMode(0, 0, 1, 3) == 1);
    CHECK(scePadEnterPressMode(0, 0) == 1);
    v.buttons = ICO_PAD_CROSS | ICO_PAD_LEFT | ICO_PAD_R2;
    v.menu_buttons = v.buttons;
    ico_input_set_vpad(&v);
    CHECK(scePadRead(0, 0, d) == 32);
    {
        unsigned char want[32] = {0x00, 0x79, 0x7F, 0xBF, 128, 255, 255, 0};

        want[2] = (unsigned char)(~(ICO_PAD_LEFT >> 8));
        want[3] = (unsigned char)~(ICO_PAD_CROSS | ICO_PAD_R2);
        want[9] = 0xFF;  /* left */
        want[14] = 0xFF; /* cross */
        want[19] = 0xFF; /* R2 */
        want[20] = want[2];
        want[21] = want[3];
        expect_frame(d, want, __LINE__);
    }
    CHECK(scePadInit(0) == 1); /* power cycle: back to digital, no pressure */
    CHECK(scePadRead(0, 0, d) == 32 && d[1] == 0x41);
    CHECK(scePadSetMainMode(0, 0, 1, 3) == 1);

    /* a script wins over live sources, and is not mirrored or fixed */
    ico_input_set_mirror(1);
    CHECK(ico_pad_script_parse("0 0001 10 20 30 40\n", "t") == 0);
    scePadRead(0, 0, d);
    CHECK(d[1] == 0x73 && d[3] == 0xFE && d[4] == 30 && d[5] == 40 && d[6] == 10 && d[7] == 20);
    /* a script has one word: the menus see what the play word is */
    CHECK(d[20] == d[2] && d[21] == d[3] && ico_pad_menu_word(d) == 0x0001);
    ico_pad_script_clear();
    scePadRead(0, 0, d);
    CHECK(d[6] == 0 && d[7] == 0); /* live again, mirrored: lx 1 -> 0, ly -1 -> 0 */
    CHECK(d[4] == 128);            /* rx 0 stays at centre mirrored */
    ico_input_set_mirror(0);

    /* rumble: SetActAlign decides which data byte drives which motor */
    CHECK(scePadSetActAlign(0, 0, (char *)align) == 1);
    memset(act, 0, sizeof(act));
    act[0] = 1;
    act[1] = 128;
    CHECK(scePadSetActDirect(0, 0, act) == 1);
    ico_input_rumble_get(&hi, &lo);
    CHECK(hi == 0xFFFF && lo == 128 * 257);
    act[0] = 0;
    act[1] = 255;
    scePadSetActDirect(0, 0, act);
    ico_input_rumble_get(&hi, &lo);
    CHECK(hi == 0 && lo == 0xFFFF);
    act[1] = 0;
    scePadSetActDirect(0, 0, act);
    ico_input_rumble_get(&hi, &lo);
    CHECK(hi == 0 && lo == 0);
    CHECK(scePadSetActDirect(1, 0, act) == 1);
    CHECK(scePadSetActAlign(1, 0, (char *)align) == 1);
    act[0] = 1;
    act[1] = 128;
    CHECK(scePadSetActDirect(1, 0, act) == 1);
    ico_input_rumble_get_for_port(1, &hi, &lo);
    CHECK(hi == 0xFFFF && lo == 128 * 257);
    ico_input_rumble_get(&hi, &lo);
    CHECK(hi == 0 && lo == 0);
    act[0] = act[1] = 0;
    scePadSetActDirect(1, 0, act);
    {
        unsigned char swapped[6] = {1, 0, 0xFF, 0xFF, 0xFF, 0xFF};
        unsigned char both[6] = {200, 1, 0, 0, 0, 0};

        ico_pad_rumble_map(swapped, both, &hi, &lo);
        CHECK(hi == 0xFFFF && lo == 200 * 257);
        ico_pad_rumble_map(align, both, &hi, &lo);
        CHECK(hi == 0xFFFF && lo == 257);
        memset(both, 0, sizeof(both));
        ico_pad_rumble_map(align, both, &hi, &lo);
        CHECK(hi == 0 && lo == 0);
        memset(swapped, 0xFF, sizeof(swapped)); /* no alignment: no rumble */
        both[0] = both[1] = 255;
        ico_pad_rumble_map(swapped, both, &hi, &lo);
        CHECK(hi == 0 && lo == 0);
    }
    /* with the pad unplugged the motors go quiet */
    act[0] = 1;
    scePadSetActDirect(0, 0, act);
    ico_input_set_live(0);
    ico_input_rumble_get(&hi, &lo);
    CHECK(hi == 0 && lo == 0);
    CHECK(scePadSetActDirect(0, 0, act) == 0);
}

/* --- the [touch] tables (input_config.c; the text grammar is touch_edit.h's) --- */

static const char kTouchFile[] = "input_touch_test.toml";

static void touch_file_write(const char *text)
{
    FILE *f = fopen(kTouchFile, "wb");

    if (f == NULL) {
        fprintf(stderr, "cannot write %s\n", kTouchFile);
        failures++;
        return;
    }
    fputs(text, f);
    fclose(f);
}

/* the file's text, malloc'd ("" when unreadable) */
static char *touch_file_read(void)
{
    FILE *f = fopen(kTouchFile, "rb");
    char *text;
    long n;

    if (f == NULL) {
        return calloc(1, 1);
    }
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    text = malloc((size_t)n + 1);
    n = (long)fread(text, 1, (size_t)n, f);
    text[n] = '\0';
    fclose(f);
    return text;
}

static void touch_use(const char *text)
{
    touch_file_write(text);
    ico_config_reset(kTouchFile, "");
}

static int touch_equal(const IcoTouchEdits *a, const IcoTouchEdits *b)
{
    return memcmp(a->ctl, b->ctl, sizeof(a->ctl)) == 0 && a->snap == b->snap && a->grid == b->grid;
}

static void test_touch_config(void)
{
    IcoTouchEdits e, f, def;
    IcoToml *t;
    const IcoTouchCtlEdit *c;
    char *text;
    int n;

    ico_touch_edits_defaults(&def);
    CHECK(ico_input_live_touch_edits() == ico_input_live_touch_edits());
    CHECK(touch_equal(ico_input_live_touch_edits(), &def));

    /* [touch] and [touch.split] lines onto the struct; a bad line is ignored,
       the rest applied; without format = 2 (a v0.8.5 file) "hidden" is Off,
       on any control (v0.8.5 refused it on the D-pad) */
    t = ico_toml_parse("[touch]\n"
                       "snap = false\n"
                       "grid = 8\n"
                       "[touch.full]\n"
                       "cross = \"r20 b10.5 s1.30 o80\"\n"
                       "l2 = \"hidden\"\n"
                       "dpad = \"hidden\"\n"
                       "circle = \"nonsense\"\n"
                       "[touch.split]\n"
                       "look = \"l50 t0 w60 h30 o100\"\n"
                       "select = \"default\"\n"
                       "stick = \"l12 b30\"\n");
    ico_touch_edits_defaults(&e);
    n = ico_input_apply_touch_toml(&e, t);
    ico_toml_free(t);
    CHECK(n == 7); /* snap, grid, cross, l2, dpad, look, stick */
    CHECK(e.snap == 0 && e.grid == 8.0f && e.gen == 1);
    c = &e.ctl[ICO_TOUCH_RULE_FULL][ICO_TOUCH_CTL_CROSS];
    CHECK(c->set && c->ax == ICO_TOUCH_ANCHOR_R && c->ay == ICO_TOUCH_ANCHOR_B);
    CHECK(near_(c->dx, 20.0f, 1e-4f) && near_(c->dy, 10.5f, 1e-4f));
    CHECK(near_(c->scale, 1.3f, 1e-4f) && near_(c->alpha, 0.8f, 1e-4f));
    c = &e.ctl[ICO_TOUCH_RULE_FULL][ICO_TOUCH_CTL_L2];
    CHECK(c->set && c->alpha == 0.0f && c->active == 0); /* format 1's hidden: Off */
    c = &e.ctl[ICO_TOUCH_RULE_FULL][ICO_TOUCH_CTL_DPAD];
    CHECK(c->set && c->alpha == 0.0f && c->active == 0);          /* so is the D-pad's */
    CHECK(!e.ctl[ICO_TOUCH_RULE_FULL][ICO_TOUCH_CTL_CIRCLE].set); /* not a layout */
    c = &e.ctl[ICO_TOUCH_RULE_SPLIT][ICO_TOUCH_CTL_LOOK];
    CHECK(c->set && c->ax == ICO_TOUCH_ANCHOR_L && c->ay == ICO_TOUCH_ANCHOR_T);
    CHECK(near_(c->dx, 50.0f, 1e-4f) && near_(c->dy, 0.0f, 1e-4f));
    CHECK(near_(c->w, 60.0f, 1e-4f) && near_(c->h, 30.0f, 1e-4f));
    CHECK(!e.ctl[ICO_TOUCH_RULE_SPLIT][ICO_TOUCH_CTL_SELECT].set);
    c = &e.ctl[ICO_TOUCH_RULE_SPLIT][ICO_TOUCH_CTL_STICK];
    CHECK(c->set && near_(c->scale, 1.0f, 1e-4f) && near_(c->alpha, 1.0f, 1e-4f)); /* optional */
    CHECK(!ico_touch_edits_any(&e, ICO_TOUCH_RULE_TABLETOP));

    /* a grid that is not one of the three keeps the default; snap and grid
       are applied on their own; no [touch] at all applies nothing */
    t = ico_toml_parse("[touch]\ngrid = 5\n");
    ico_touch_edits_defaults(&e);
    CHECK(ico_input_apply_touch_toml(&e, t) == 0 && e.grid == 4.0f && e.gen == 0);
    ico_toml_free(t);
    t = ico_toml_parse("[touch]\ngrid = 2\nsnap = true\n");
    CHECK(ico_input_apply_touch_toml(&e, t) == 2 && e.grid == 2.0f && e.snap == 1);
    ico_toml_free(t);
    t = ico_toml_parse("[input]\ndeadzone = 0.2\n");
    ico_touch_edits_defaults(&e);
    CHECK(ico_input_apply_touch_toml(&e, t) == 0 && touch_equal(&e, &def) && e.gen == 0);
    ico_toml_free(t);
    CHECK(ico_input_apply_touch_toml(&e, NULL) == 0);

    /* a config without [touch]: writing the defaults adds nothing */
    touch_use("# mine\nversion = 1\n[video]\npreset = \"enhanced\"\n");
    ico_touch_edits_defaults(&e);
    CHECK(ico_input_write_touch_edits(&e) == 0);
    CHECK(ico_config_save() == 0);
    text = touch_file_read();
    CHECK(strstr(text, "touch") == NULL && strstr(text, "# mine\n") != NULL);
    free(text);

    /* write over a file with comments and unknown keys: read back equal, the
       comments and the unknown keys kept */
    touch_use("# my settings\nversion = 1\n[touch]\n# the grid\nsnap = true # mine\nunknown = 7\n"
              "[audio]\nvolume = 0.5\n");
    ico_touch_edits_defaults(&e);
    e.snap = 0;
    e.grid = 8.0f;
    {
        IcoTouchCtlEdit *k = &e.ctl[ICO_TOUCH_RULE_FULL][ICO_TOUCH_CTL_CROSS];
        k->set = 1;
        k->ax = ICO_TOUCH_ANCHOR_R;
        k->ay = ICO_TOUCH_ANCHOR_B;
        k->dx = 20.0f;
        k->dy = 10.5f;
        k->scale = 1.25f;
        k->alpha = 0.5f;
        k->active = 1;
        k = &e.ctl[ICO_TOUCH_RULE_FULL][ICO_TOUCH_CTL_L2];
        k->set = 1;
        k->ax = ICO_TOUCH_ANCHOR_L;
        k->ay = ICO_TOUCH_ANCHOR_T;
        k->dx = 4.0f;
        k->dy = 6.0f;
        k->scale = 1.0f;
        k->alpha = 0.0f;
        k = &e.ctl[ICO_TOUCH_RULE_TABLETOP][ICO_TOUCH_CTL_LOOK];
        k->set = 1;
        k->ax = ICO_TOUCH_ANCHOR_L;
        k->ay = ICO_TOUCH_ANCHOR_T;
        k->dx = 50.0f;
        k->dy = 0.0f;
        k->scale = 1.0f;
        k->alpha = 1.0f;
        k->active = 1;
        k->w = 60.0f;
        k->h = 30.0f;
    }
    n = ico_input_write_touch_edits(&e);
    CHECK(n == 6); /* the format, snap, grid, three controls */
    CHECK(ico_config_save() == 0);
    text = touch_file_read();
    CHECK(strstr(text, "format = 2\n") != NULL);
    CHECK(strstr(text, "# my settings\n") != NULL && strstr(text, "# the grid\n") != NULL);
    CHECK(strstr(text, "unknown = 7\n") != NULL && strstr(text, "volume = 0.5\n") != NULL);
    CHECK(strstr(text, "snap = false") != NULL && strstr(text, "grid = 8") != NULL);
    CHECK(strstr(text, "[touch.full]\n") != NULL && strstr(text, "[touch.tabletop]\n") != NULL);
    CHECK(strstr(text, "[touch.split]") == NULL); /* a table only when a key is first set */
    free(text);
    ico_config_reset(kTouchFile, "");
    ico_touch_edits_defaults(&f);
    ico_input_reload_touch_edits(&f);
    CHECK(touch_equal(&f, &e));
    CHECK(f.gen == 1); /* differed from the defaults: the layout is rebuilt */
    ico_input_reload_touch_edits(&f);
    CHECK(touch_equal(&f, &e) && f.gen == 1); /* the same again: not rebuilt */

    /* an edited-then-reset control is rewritten as "default", the line stays */
    memset(&e.ctl[ICO_TOUCH_RULE_FULL][ICO_TOUCH_CTL_CROSS], 0, sizeof(IcoTouchCtlEdit));
    CHECK(ico_input_write_touch_edits(&e) == 6); /* format, snap, grid, cross default, l2, look */
    CHECK(ico_config_save() == 0);
    text = touch_file_read();
    CHECK(strstr(text, "cross = \"default\"") != NULL);
    CHECK(strstr(text, "l2 = \"l4 t6 s1.00 off\"") != NULL); /* Off where it was put */
    CHECK(strstr(text, " o0") == NULL);
    free(text);
    ico_config_reset(kTouchFile, "");
    ico_touch_edits_defaults(&f);
    ico_input_reload_touch_edits(&f);
    CHECK(touch_equal(&f, &e) && !f.ctl[ICO_TOUCH_RULE_FULL][ICO_TOUCH_CTL_CROSS].set);
    /* a second write of the same state changes nothing in the file */
    {
        char *again;
        text = touch_file_read();
        CHECK(ico_input_write_touch_edits(&e) == 5); /* cross already says default */
        CHECK(ico_config_save() == 0);
        again = touch_file_read();
        CHECK(strcmp(text, again) == 0);
        free(text);
        free(again);
    }

    /* snap and grid round trip, including back to the defaults (the keys are
       in the file now, so they are written) */
    ico_touch_edits_defaults(&e);
    CHECK(ico_input_write_touch_edits(&e) == 5); /* format, snap, grid (in the file), l2 and
                                                    look reset */
    CHECK(ico_config_save() == 0);
    ico_config_reset(kTouchFile, "");
    ico_touch_edits_defaults(&f);
    f.snap = 0;
    f.grid = 8.0f;
    ico_input_reload_touch_edits(&f);
    CHECK(f.snap == 1 && f.grid == 4.0f && !ico_touch_edits_any(&f, -1));

    /* a bad grid or snap in the file is read as the default */
    touch_use("version = 1\n[touch]\ngrid = 5\nsnap = maybe\n");
    ico_touch_edits_defaults(&f);
    ico_input_reload_touch_edits(&f);
    CHECK(f.grid == 4.0f && f.snap == 1);

    /* the migration: a v0.8.5 file (no format) reads "hidden" and "o0" as
       Off, and the next write gives it format = 2 and the word off, the
       place kept; read again it is the same */
    touch_use("version = 1\n[touch.full]\nselect = \"hidden\"\nl1 = \"l9 t17 s1.00 o0\"\n"
              "cross = \"r20 b10.5 s1.30 o80\"\nl2 = \"off\"\n");
    ico_touch_edits_defaults(&f);
    ico_input_reload_touch_edits(&f);
    c = &f.ctl[ICO_TOUCH_RULE_FULL][ICO_TOUCH_CTL_SELECT];
    CHECK(c->set && c->alpha == 0.0f && c->active == 0 && c->ax == ICO_TOUCH_ANCHOR_DEFAULT);
    c = &f.ctl[ICO_TOUCH_RULE_FULL][ICO_TOUCH_CTL_L1];
    CHECK(c->set && c->alpha == 0.0f && c->active == 0 && c->ax == ICO_TOUCH_ANCHOR_L &&
          near_(c->dy, 17.0f, 1e-4f));
    c = &f.ctl[ICO_TOUCH_RULE_FULL][ICO_TOUCH_CTL_CROSS];
    CHECK(c->set && near_(c->alpha, 0.8f, 1e-4f) && c->active == 1);
    /* an "off" (not migrated, Off in both formats) */
    c = &f.ctl[ICO_TOUCH_RULE_FULL][ICO_TOUCH_CTL_L2];
    CHECK(c->set && c->alpha == 0.0f && c->active == 0);
    text = touch_file_read();
    CHECK(strstr(text, "format") == NULL); /* read only: nothing rewritten on load */
    free(text);
    CHECK(ico_input_write_touch_edits(&f) == 5); /* select, l1, cross, l2, then the format */
    CHECK(ico_config_save() == 0);
    text = touch_file_read();
    CHECK(strstr(text, "[touch]\nformat = 2\n") != NULL);
    CHECK(strstr(text, "select = \"off\"") != NULL);
    CHECK(strstr(text, "l1 = \"l9 t17 s1.00 off\"") != NULL &&
          strstr(text, "l2 = \"off\"") != NULL);
    CHECK(strstr(text, "cross = \"r20 b10.5 s1.30 o80\"") != NULL);
    CHECK(strstr(text, "\"hidden\"") == NULL && strstr(text, " o0") == NULL);
    free(text);
    ico_config_reset(kTouchFile, "");
    ico_touch_edits_defaults(&e);
    ico_input_reload_touch_edits(&e);
    CHECK(touch_equal(&e, &f));

    /* format = 2: "hidden" and "o0" are Hidden (still working), "off" Off */
    touch_use("version = 1\n[touch]\nformat = 2\n[touch.full]\nselect = \"hidden\"\n"
              "l1 = \"l9 t17 o0\"\nstart = \"off\"\ndpad = \"l8.4 b8.4 s3.00 hidden\"\n");
    ico_touch_edits_defaults(&f);
    ico_input_reload_touch_edits(&f);
    CHECK(f.ctl[0][ICO_TOUCH_CTL_SELECT].alpha == 0.0f && f.ctl[0][ICO_TOUCH_CTL_SELECT].active);
    CHECK(f.ctl[0][ICO_TOUCH_CTL_L1].alpha == 0.0f && f.ctl[0][ICO_TOUCH_CTL_L1].active);
    CHECK(f.ctl[0][ICO_TOUCH_CTL_START].set && !f.ctl[0][ICO_TOUCH_CTL_START].active);
    CHECK(f.ctl[0][ICO_TOUCH_CTL_DPAD].active && f.ctl[0][ICO_TOUCH_CTL_DPAD].scale == 3.0f);
    /* a format that is not a number: logged, read as the older one */
    touch_use("version = 1\n[touch]\nformat = \"two\"\n[touch.full]\nselect = \"hidden\"\n");
    ico_touch_edits_defaults(&f);
    ico_input_reload_touch_edits(&f);
    CHECK(f.ctl[0][ICO_TOUCH_CTL_SELECT].set && !f.ctl[0][ICO_TOUCH_CTL_SELECT].active);
    remove(kTouchFile);
    ico_config_reset(NULL, NULL);
}

/* A settings file from before the touch screen's L3 and R3 (v0.11.16's
   writer: every key ico_config_save adds, the [touch] tables with edits in
   three postures, Look at Yorda and Camera reset on) reads back and writes
   back byte for byte: no l3 or r3 line is added, nothing is moved. An L3
   edit then adds its one line; reset, the line stays as "default" (the
   writer never deletes a line). */
static const char kTouchV01116[] = "version = 1\n"
                                   "\n"
                                   "[paths]\n"
                                   "iso = \"\"\n"
                                   "\n"
                                   "[video]\n"
                                   "preset = \"original\"\n"
                                   "vsync = true\n"
                                   "window_mode = \"windowed\"\n"
                                   "fullscreen = false\n"
                                   "\n"
                                   "[audio]\n"
                                   "enabled = true\n"
                                   "volume = 1.0\n"
                                   "music = 1.0\n"
                                   "effects = 1.0\n"
                                   "output = \"auto\"\n"
                                   "device = \"\"\n"
                                   "\n"
                                   "[game]\n"
                                   "language = \"auto\"\n"
                                   "\n"
                                   "[gameplay]\n"
                                   "yorda_look = \"hold\"\n"
                                   "camera_reset = \"on\"\n"
                                   "\n"
                                   "[touch]\n"
                                   "format = 2\n"
                                   "snap = false\n"
                                   "grid = 8\n"
                                   "\n"
                                   "[touch.full]\n"
                                   "cross = \"r20 b10.5 s1.25 o50\"\n"
                                   "l2 = \"l4 t6 s1.00 off\"\n"
                                   "stick = \"hidden\"\n"
                                   "\n"
                                   "[touch.split]\n"
                                   "look = \"l50 t0 w60 h30 o100\"\n"
                                   "\n"
                                   "[touch.tabletop]\n"
                                   "start = \"off\"\n";

static void test_touch_file_without_l3_r3(void)
{
    IcoTouchEdits e;
    IcoTouchCtlEdit *k;
    char *text;

    touch_use(kTouchV01116);
    ico_touch_edits_defaults(&e);
    ico_input_reload_touch_edits(&e);
    CHECK(e.ctl[ICO_TOUCH_RULE_FULL][ICO_TOUCH_CTL_CROSS].set &&
          e.ctl[ICO_TOUCH_RULE_FULL][ICO_TOUCH_CTL_L2].set &&
          e.ctl[ICO_TOUCH_RULE_FULL][ICO_TOUCH_CTL_STICK].set &&
          e.ctl[ICO_TOUCH_RULE_SPLIT][ICO_TOUCH_CTL_LOOK].set &&
          e.ctl[ICO_TOUCH_RULE_TABLETOP][ICO_TOUCH_CTL_START].set);
    CHECK(!e.ctl[ICO_TOUCH_RULE_FULL][ICO_TOUCH_CTL_L3].set &&
          !e.ctl[ICO_TOUCH_RULE_FULL][ICO_TOUCH_CTL_R3].set);
    /* the format, snap, grid and the five lines, each the text it had */
    CHECK(ico_input_write_touch_edits(&e) == 8);
    CHECK(ico_config_save() == 0);
    text = touch_file_read();
    if (strcmp(text, kTouchV01116) != 0) {
        fprintf(stderr, "  the v0.11.16 file came back as:\n%s", text);
        CHECK(0);
    }
    CHECK(strstr(text, "l3") == NULL && strstr(text, "r3") == NULL);
    free(text);

    /* an L3 edit: its line, under [touch.full], and the rest as it was */
    k = &e.ctl[ICO_TOUCH_RULE_FULL][ICO_TOUCH_CTL_L3];
    CHECK(ico_touch_edit_parse(k, ICO_TOUCH_CTL_L3, "l20 b30 s1.20") == 0);
    CHECK(ico_input_write_touch_edits(&e) == 9);
    CHECK(ico_config_save() == 0);
    text = touch_file_read();
    CHECK(strstr(text, "stick = \"hidden\"\nl3 = \"l20 b30 s1.20 o100\"\n") != NULL);
    CHECK(strstr(text, "r3") == NULL);
    CHECK(strncmp(text, kTouchV01116,
                  (size_t)(strstr(kTouchV01116, "[touch.split]") - kTouchV01116) - 2) == 0);
    free(text);
    /* reset: the line stays, as default */
    memset(k, 0, sizeof(*k));
    CHECK(ico_input_write_touch_edits(&e) == 9);
    CHECK(ico_config_save() == 0);
    text = touch_file_read();
    CHECK(strstr(text, "l3 = \"default\"\n") != NULL);
    free(text);
    remove(kTouchFile);
    ico_config_reset(NULL, NULL);
}

/* Ask Yorda for a hint (ICO_T_HINT): an action target after the stick
   directions, unbound by default, with no pad bit and no stick direction */
static void test_hint_binding(void)
{
    IcoBindings b;
    IcoInputRaw r;
    IcoVirtualPad v, quiet;
    IcoToml *t;
    int d;

    /* the hint after the stick directions, the six shortcuts after it */
    CHECK(ICO_T_HINT == ICO_T_RSTICK_RIGHT + 1 && ICO_T_COUNT == ICO_T_HINT + 1 + ICO_T_SHORTCUTS);
    CHECK(ico_target_from_name("hint") == ICO_T_HINT);
    CHECK(strcmp(ico_target_name(ICO_T_HINT), "hint") == 0);
    ico_bindings_defaults(&b);
    for (d = 0; d < ICO_BIND_MAX; d++) {
        CHECK(b.kb[ICO_T_HINT][d] == 0 && b.mouse[ICO_T_HINT][d] == 0 && b.gp[ICO_T_HINT][d] == 0);
    }
    CHECK(b.hint_down == 0);
    /* unbound: nothing held means nothing */
    blank(&r);
    r.key[ICO_KEY_H] = 1;
    r.gp[ICO_GP_NORTH] = 0.0f;
    ico_bindings_step(&b, &r, &quiet);
    CHECK(b.hint_down == 0);
    /* the config text binds it on each device */
    t = ico_toml_parse("[input.kb]\nhint = \"H\"\n[input.pad]\nhint = \"rightshoulder\"\n"
                       "[input.mouse]\nhint = \"x1\"\n");
    CHECK(t != NULL && ico_input_apply_toml(&b, t) == 0);
    ico_toml_free(t);
    CHECK(has_key(b.kb[ICO_T_HINT], ICO_KEY_H) && has_key(b.gp[ICO_T_HINT], ICO_GP_RSHOULDER) &&
          has_key(b.mouse[ICO_T_HINT], 4));
    /* the key: held, and the pad frame is the same as with nothing held
       (no button, no stick) */
    blank(&r);
    ico_bindings_step(&b, &r, &quiet);
    CHECK(b.hint_down == 0);
    r.key[ICO_KEY_H] = 1;
    ico_bindings_step(&b, &r, &v);
    CHECK(b.hint_down == 1 && v.buttons == quiet.buttons && v.lx == quiet.lx && v.ly == quiet.ly &&
          v.rx == quiet.rx && v.ry == quiet.ry);
    /* released: down again 0; the gamepad's source and the mouse's button */
    blank(&r);
    ico_bindings_step(&b, &r, &v);
    CHECK(b.hint_down == 0);
    r.gp[ICO_GP_RSHOULDER] = 1.0f;
    ico_bindings_step(&b, &r, &v);
    CHECK(b.hint_down == 1);
    blank(&r);
    r.mouse[4] = 1;
    ico_bindings_step(&b, &r, &v);
    CHECK(b.hint_down == 1);
    /* a device switched off does not count: the gamepad off, the pad source idle */
    blank(&r);
    r.gp[ICO_GP_RSHOULDER] = 1.0f;
    b.gamepad = 0;
    ico_bindings_step(&b, &r, &v);
    CHECK(b.hint_down == 0);
    b.gamepad = 1;
    /* one source, one action: a key taken from Cross for the hint leaves Cross
       with the hint's previous row (none) and the hint with the key alone */
    ico_bindings_defaults(&b);
    CHECK(ico_bindings_assign(&b, ICO_T_HINT, ICO_SRC_KEY, ICO_KEY_SPACE) == 0);
    CHECK(b.kb[ICO_T_HINT][0] == ICO_KEY_SPACE && b.kb[ICO_T_HINT][1] == 0 &&
          b.kb[ICO_T_CROSS][0] == 0);
    CHECK(ico_bindings_assign(&b, ICO_T_HINT, ICO_SRC_KEY, ICO_KEY_P) == 0);
    CHECK(b.kb[ICO_T_HINT][0] == ICO_KEY_P && b.kb[ICO_T_CROSS][0] == ICO_KEY_NONE);
    /* clear, and the row text */
    {
        char buf[64];

        CHECK(strcmp(ico_bindings_row_text(&b, ICO_SRC_KEY, ICO_T_HINT, buf, sizeof buf), "P") ==
              0);
        ico_bindings_clear(&b, ICO_T_HINT);
        CHECK(strcmp(ico_bindings_row_text(&b, ICO_SRC_KEY, ICO_T_HINT, buf, sizeof buf), "none") ==
              0);
    }
}

/* --- the keyboard's second player (kb2.c) ---------------------------------- */

/* player 2's pad as the device layer built it before the switch existed:
   the second controller through a copy of the bindings with the keyboard
   and the mouse off */
static void kb2_old_player2(const IcoBindings *b, const IcoInputRaw *pad, IcoVirtualPad *out)
{
    IcoBindings p2 = *b;
    IcoInputRaw raw;

    memset(&raw, 0, sizeof(raw));
    memcpy(raw.gp, pad->gp, sizeof(raw.gp));
    memcpy(raw.axis, pad->axis, sizeof(raw.axis));
    raw.gamepads = pad->gamepads;
    raw.dt = pad->dt;
    p2.keyboard = 0;
    p2.mouse_on = 0;
    ico_bindings_step(&p2, &raw, out);
}

static const char kKb2File[] = "input_kb2_test.toml";

/* the logical buttons and the menu word of a port's read; -1 when it is
   not connected */
static int pad2_read(int port, unsigned int *buttons, unsigned int *menu, unsigned char *sticks)
{
    unsigned char d[32];

    if (scePadRead(port, 0, d) == 0) {
        return -1;
    }
    *buttons = ((((unsigned int)d[2] << 8) | d[3]) ^ 0xFFFFu);
    *menu = ico_pad_menu_word(d);
    memcpy(sticks, d + 4, 4);
    return 0;
}

/* Free Camera's and the Camera Editor's second controller
   (ico_input_debug_pad2_claim): with no second controller, a claim this
   tick or the one before routes the first player's pad to port 1 (buttons,
   menu word, sticks) and leaves port 0 only Select; a claim two ticks old
   does not; a second controller in port 1 keeps its own pad there and
   port 0 the first player's; at the hand-back a button still held stays
   up on port 0 until let go; a pad script (the Android remote's press,
   stick and idle verbs) is routed as the live pad is: port 1 reads the
   script's frame (buttons, menu word, sticks), port 0 only Select, and a
   script loaded or cleared while the claim holds keeps port 1 connected;
   a replay capsule's second port is never replaced. */
static void test_debug_pad2(void)
{
    unsigned char dma[256], st[4];
    unsigned int b, m;
    IcoVirtualPad v, v2;

    ico_pad_script_clear();
    ico_input_set_stick_fix(0);
    ico_input_set_mirror(0);
    ico_input_set_live(1);
    ico_input_set_gamepad_present(1, 0);
    CHECK(scePadInit(0) == 1);
    CHECK(scePadPortOpen(0, 0, dma) == 1 && scePadPortOpen(1, 0, dma) == 1);
    CHECK(scePadSetMainMode(0, 0, 1, 3) == 1);
    memset(&v, 0, sizeof(v));
    v.buttons = ICO_PAD_TRIANGLE | ICO_PAD_SELECT | ICO_PAD_UP;
    v.menu_buttons = ICO_PAD_TRIANGLE | ICO_PAD_SELECT | ICO_PAD_UP;
    v.lx = 1.0f;
    v.ry = -1.0f;
    ico_input_set_vpad(&v);
    ico_pad_script_set_tick(100);

    /* no claim: port 1 empty, port 0 the first player's */
    CHECK(!ico_input_debug_pad2_routed() && scePadGetState(1, 0) == 0);
    CHECK(pad2_read(1, &b, &m, st) == -1);
    CHECK(pad2_read(0, &b, &m, st) == 0 && b == v.buttons && st[2] == 255);

    /* claimed: port 1 is the first player's pad, port 0 only Select */
    ico_input_debug_pad2_claim();
    CHECK(ico_input_debug_pad2_routed() && scePadGetState(1, 0) == 6);
    CHECK(scePadSetMainMode(1, 0, 1, 3) == 1);
    CHECK(pad2_read(0, &b, &m, st) == 0 && b == ICO_PAD_SELECT && m == ICO_PAD_SELECT);
    CHECK(st[0] == 128 && st[1] == 128 && st[2] == 128 && st[3] == 128);
    CHECK(pad2_read(1, &b, &m, st) == 0 && b == v.buttons && m == v.menu_buttons);
    CHECK(st[2] == 255 && st[1] == 0);
    /* the next tick still; two ticks on, not */
    ico_pad_script_set_tick(101);
    CHECK(ico_input_debug_pad2_routed());
    ico_pad_script_set_tick(102);
    CHECK(!ico_input_debug_pad2_routed() && scePadGetState(1, 0) == 0);
    /* the hand-back: Triangle and Up still held stay up on port 0, Select
       and a new press pass; let go, they pass again */
    CHECK(pad2_read(0, &b, &m, st) == 0 && b == ICO_PAD_SELECT && m == ICO_PAD_SELECT);
    CHECK(st[2] == 255);
    v.buttons |= ICO_PAD_CROSS;
    ico_input_set_vpad(&v);
    CHECK(pad2_read(0, &b, &m, st) == 0 && b == (ICO_PAD_SELECT | ICO_PAD_CROSS));
    CHECK(m == ICO_PAD_SELECT);
    v.buttons = v.menu_buttons = 0;
    ico_input_set_vpad(&v);
    CHECK(pad2_read(0, &b, &m, st) == 0 && b == 0 && m == 0);
    v.buttons = v.menu_buttons = ICO_PAD_TRIANGLE;
    ico_input_set_vpad(&v);
    CHECK(pad2_read(0, &b, &m, st) == 0 && b == ICO_PAD_TRIANGLE && m == ICO_PAD_TRIANGLE);

    /* a second controller: its own pad in port 1, the first player's in 0 */
    ico_input_set_gamepad_present(1, 1);
    memset(&v2, 0, sizeof(v2));
    v2.buttons = v2.menu_buttons = ICO_PAD_CIRCLE;
    ico_input_set_vpad_for_port(1, &v2);
    ico_input_debug_pad2_claim();
    CHECK(!ico_input_debug_pad2_routed());
    CHECK(pad2_read(1, &b, &m, st) == 0 && b == ICO_PAD_CIRCLE && m == ICO_PAD_CIRCLE);
    CHECK(pad2_read(0, &b, &m, st) == 0 && b == ICO_PAD_TRIANGLE);
    ico_input_set_gamepad_present(1, 0);

    /* a pad script: routed, port 1 the script's frame, port 0 only Select */
    ico_pad_script_set_tick(200);
    CHECK(ico_pad_script_parse("0 0050 128 0 255 128\n", "pad2") == 0);
    ico_input_debug_pad2_claim();
    CHECK(ico_input_debug_pad2_routed() && scePadGetState(1, 0) == 6);
    /* port 1 read as disconnected since the second controller left: it
       connects again digital, as an unplugged DualShock (pad.c's walk up
       switches only a digital pad to analog), and the walk makes it analog */
    CHECK(scePadInfoMode(1, 0, 1, 0) == 4);
    CHECK(scePadSetMainMode(1, 0, 1, 3) == 1 && scePadInfoMode(1, 0, 1, 0) == 7);
    CHECK(pad2_read(1, &b, &m, st) == 0 && b == 0x0050 && m == 0x0050);
    CHECK(st[0] == 255 && st[1] == 128 && st[2] == 128 && st[3] == 0);
    CHECK(pad2_read(0, &b, &m, st) == 0 && b == 0 && m == 0);
    CHECK(st[0] == 128 && st[1] == 128 && st[2] == 128 && st[3] == 128);
    /* the script ends (the remote's verb done), the claim still holds: port
       1 stays connected with the live pad's frame */
    ico_pad_script_clear();
    ico_pad_script_set_tick(201);
    v.buttons = v.menu_buttons = ICO_PAD_CIRCLE;
    ico_input_set_vpad(&v);
    CHECK(ico_input_debug_pad2_routed() && scePadGetState(1, 0) == 6);
    CHECK(pad2_read(1, &b, &m, st) == 0 && b == ICO_PAD_CIRCLE && m == ICO_PAD_CIRCLE);
    /* not live, a script loaded: still routed (a scripted run) */
    ico_input_set_live(0);
    CHECK(ico_pad_script_parse("0 0010\n", "pad2") == 0);
    ico_input_debug_pad2_claim();
    CHECK(ico_input_debug_pad2_routed());
    CHECK(pad2_read(1, &b, &m, st) == 0 && b == ICO_PAD_TRIANGLE && m == ICO_PAD_TRIANGLE);
    CHECK(pad2_read(0, &b, &m, st) == 0 && b == 0 && m == 0);
    /* a replay capsule's second port: its own, never routed */
    CHECK(ico_pad_script_parse("0 0010\np1 0 0020\n", "pad2") == 0);
    ico_input_debug_pad2_claim();
    CHECK(!ico_input_debug_pad2_routed());
    ico_pad_script_clear();
    ico_input_set_vpad(&(IcoVirtualPad){0});
    ico_input_set_live(0);
}

static void test_kb2(void)
{
    IcoBindings b, ico;
    IcoInputRaw r, pad, masked;
    IcoVirtualPad v1, v2, want, was1;
    unsigned char dma[256], d[32];
    unsigned int changes;
    IcoToml *t;
    char *a, *text;
    int i;

    /* the defaults: off, no keys for Yorda, port 1 left alone */
    ico_bindings_defaults(&b);
    CHECK(b.keyboard_p2 == 0 && ico_kb2_count(&b) == 0);
    CHECK(strstr(ico_bindings_default_text(), "keyboard_p2 = false\n") != NULL);
    CHECK(ico_kb2_row(&b, ICO_KB2_WALK) == b.walk2 &&
          ico_kb2_row(&b, ICO_T_CROSS) == b.kb2[ICO_T_CROSS]);
    CHECK(ico_kb2_row(&b, ICO_KB2_WALK + 1) == NULL && ico_kb2_row(&b, -1) == NULL);
    /* Yorda's rows on the remap page: the inputs her pad is read for */
    CHECK(ico_kb2_rows[0] == ICO_T_LSTICK_UP && ico_kb2_rows[4] == ICO_KB2_WALK &&
          ico_kb2_rows[ICO_KB2_ROWS - 1] == ICO_T_R1);

    /* Yorda on W A S D (Ico's stick keys too), C her walk key, G her Cross
       and F her R1 (also Ico's R1) */
    CHECK(ico_kb2_assign(&b, ICO_T_LSTICK_UP, ICO_SRC_KEY, ICO_KEY_W) == 0);
    CHECK(ico_kb2_assign(&b, ICO_T_LSTICK_DOWN, ICO_SRC_KEY, ICO_KEY_S) == 0);
    CHECK(ico_kb2_assign(&b, ICO_T_LSTICK_LEFT, ICO_SRC_KEY, ICO_KEY_A) == 0);
    CHECK(ico_kb2_assign(&b, ICO_T_LSTICK_RIGHT, ICO_SRC_KEY, ICO_KEY_D) == 0);
    CHECK(ico_kb2_assign(&b, ICO_KB2_WALK, ICO_SRC_KEY, ICO_KEY_C) == 0);
    CHECK(ico_kb2_assign(&b, ICO_T_CROSS, ICO_SRC_KEY, ICO_KEY_G) == 0);
    CHECK(ico_kb2_assign(&b, ICO_T_R1, ICO_SRC_KEY, ICO_KEY_F) == 0);
    CHECK(ico_kb2_count(&b) == 7);
    /* only keys; a bad row or key; one key, one row (G moves to Circle) */
    CHECK(ico_kb2_assign(&b, ICO_T_CROSS, ICO_SRC_PAD, ICO_GP_SOUTH) == -1);
    CHECK(ico_kb2_assign(&b, ICO_T_CROSS, ICO_SRC_MOUSE, 1) == -1);
    CHECK(ico_kb2_assign(&b, ICO_KB2_WALK + 1, ICO_SRC_KEY, ICO_KEY_G) == -1);
    CHECK(ico_kb2_assign(&b, ICO_T_CROSS, ICO_SRC_KEY, ICO_KEY_COUNT) == -1);
    CHECK(ico_kb2_assign(&b, ICO_T_CIRCLE, ICO_SRC_KEY, ICO_KEY_G) == 0);
    CHECK(b.kb2[ICO_T_CROSS][0] == 0 && b.kb2[ICO_T_CIRCLE][0] == ICO_KEY_G);
    CHECK(ico_kb2_assign(&b, ICO_T_CROSS, ICO_SRC_KEY, ICO_KEY_G) == 0);
    CHECK(b.kb2[ICO_T_CIRCLE][0] == 0 && b.kb2[ICO_T_CROSS][0] == ICO_KEY_G);
    /* Ico's table is not touched by Yorda's keys */
    ico_bindings_defaults(&ico);
    CHECK(memcmp(b.kb, ico.kb, sizeof(b.kb)) == 0 && memcmp(b.walk, ico.walk, sizeof(b.walk)) == 0);

    /* W, G and F held, a second controller holding east */
    blank(&r);
    r.key[ICO_KEY_W] = r.key[ICO_KEY_G] = r.key[ICO_KEY_F] = 1;
    blank(&pad);
    pad.gamepads = 1;
    pad.gp[ICO_GP_EAST] = 1.0f;
    pad.dt = 1.0f / 60.0f;

    /* switch off: player 1's keys untouched, player 2 as before, port 1
       only with the second controller */
    masked = r;
    ico_kb2_mask(&b, masked.key);
    CHECK(memcmp(&masked, &r, sizeof(r)) == 0);
    ico = b;
    ico_bindings_step(&ico, &r, &was1);
    ico = b;
    ico_bindings_step(&ico, &masked, &v1);
    CHECK(memcmp(&v1, &was1, sizeof(v1)) == 0);
    CHECK(v1.ly == -1.0f && (v1.buttons & ICO_PAD_R1) != 0);
    kb2_old_player2(&b, &pad, &want);
    ico_kb2_player2(&b, &pad, r.key, &v2);
    CHECK(memcmp(&v2, &want, sizeof(v2)) == 0);
    CHECK(v2.buttons == ICO_PAD_CIRCLE && v2.ly == 0.0f);
    changes = ico_kb2_changes();
    CHECK(ico_kb2_port1_present(&b, 0) == 0);
    CHECK(ico_kb2_changes() == changes); /* off, no controller: nothing to log */
    CHECK(ico_kb2_port1_present(&b, 1) == 1 && ico_kb2_changes() == changes + 1);

    /* switch on: Yorda's keys leave Ico and feed port 1 */
    b.keyboard_p2 = 1;
    masked = r;
    ico_kb2_mask(&b, masked.key);
    CHECK(masked.key[ICO_KEY_W] == 0 && masked.key[ICO_KEY_G] == 0 && masked.key[ICO_KEY_F] == 0);
    ico = b;
    ico_bindings_step(&ico, &masked, &v1);
    CHECK(v1.ly == 0.0f && v1.buttons == 0);
    ico_kb2_player2(&b, &pad, r.key, &v2);
    CHECK(v2.buttons == (ICO_PAD_CIRCLE | ICO_PAD_CROSS | ICO_PAD_R1) && v2.ly == -1.0f &&
          v2.lx == 0.0f);
    CHECK(v2.menu_buttons == (ICO_PAD_CIRCLE | ICO_PAD_CROSS | ICO_PAD_R1));
    /* her walk key: the stick at walk_scale */
    r.key[ICO_KEY_C] = 1;
    ico_kb2_player2(&b, &pad, r.key, &v2);
    CHECK(v2.ly == -b.walk_scale && near_(v2.ly, -0.5f, 1e-6f));
    r.key[ICO_KEY_C] = 0;
    /* a key Yorda does not hold stays Ico's (Space, his Cross) */
    r.key[ICO_KEY_SPACE] = 1;
    masked = r;
    ico_kb2_mask(&b, masked.key);
    ico = b;
    ico_bindings_step(&ico, &masked, &v1);
    CHECK(v1.buttons == ICO_PAD_CROSS);
    ico_kb2_player2(&b, &pad, r.key, &v2);
    CHECK(v2.buttons == (ICO_PAD_CIRCLE | ICO_PAD_CROSS | ICO_PAD_R1));
    r.key[ICO_KEY_SPACE] = 0;

    /* port 1: on with keys, or a second controller; on with none is not */
    changes = ico_kb2_changes();
    CHECK(ico_kb2_port1_present(&b, 0) == 1 && ico_kb2_changes() == changes + 1);
    CHECK(ico_kb2_port1_present(&b, 0) == 1 && ico_kb2_changes() == changes + 1);
    ico = b;
    ico_kb2_clear_all(&ico);
    CHECK(ico_kb2_count(&ico) == 0 && ico.keyboard_p2 == 1);
    CHECK(ico_kb2_port1_present(&ico, 0) == 0);
    CHECK(ico_kb2_port1_present(&ico, 1) == 1);
    ico_kb2_clear(&b, ICO_KB2_WALK);
    CHECK(b.walk2[0] == 0 && ico_kb2_count(&b) == 6);

    /* through libpad: port 1 carries Yorda's pad, port 0 Ico's */
    ico_pad_script_clear();
    ico_input_set_stick_fix(0);
    ico_input_set_mirror(0);
    ico_input_set_live(1);
    CHECK(scePadInit(0) == 1 && scePadPortOpen(0, 0, dma) == 1);
    ico_input_set_gamepad_present(1, ico_kb2_port1_present(&b, 0));
    CHECK(scePadGetState(1, 0) == 6);
    masked = r;
    ico_kb2_mask(&b, masked.key);
    ico = b;
    ico_bindings_step(&ico, &masked, &v1);
    blank(&pad);
    ico_kb2_player2(&b, &pad, r.key, &v2);
    ico_input_set_vpad(&v1);
    ico_input_set_vpad_for_port(1, &v2);
    CHECK(scePadSetMainMode(1, 0, 1, 3) == 1 && scePadSetMainMode(0, 0, 1, 3) == 1);
    CHECK(scePadRead(1, 0, d) == 32 && d[1] == 0x73);
    CHECK(((((unsigned int)d[2] << 8) | d[3]) ^ 0xFFFFu) == (ICO_PAD_CROSS | ICO_PAD_R1));
    CHECK(d[6] == 128 && d[7] == 0); /* left stick up */
    CHECK(scePadRead(0, 0, d) == 32);
    CHECK(((((unsigned int)d[2] << 8) | d[3]) ^ 0xFFFFu) == 0 && d[6] == 128 && d[7] == 128);
    /* on with nothing bound: port 1 stays empty (ico above became b's copy
       for Ico's step: clear it again) */
    ico = b;
    ico_kb2_clear_all(&ico);
    CHECK(ico.keyboard_p2 == 1 && ico_kb2_count(&ico) == 0);
    ico_input_set_gamepad_present(1, ico_kb2_port1_present(&ico, 0));
    CHECK(scePadGetState(1, 0) == 0 && scePadRead(1, 0, d) == 0);
    ico_input_set_gamepad_present(1, 0);
    ico_input_set_live(0);

    /* the config text: [input] keyboard_p2 and [input.kb2] */
    t = ico_toml_parse("[input]\n"
                       "keyboard_p2 = true\n"
                       "[input.kb2]\n"
                       "walk = \"C\"\n"
                       "cross = \"G\"\n"
                       "lstick_up = [\"Up\", \"W\"]\n"
                       "nonsense = \"H\"\n");
    ico_bindings_defaults(&b);
    CHECK(ico_input_apply_toml(&b, t) == 0); /* nonsense is no key it reads */
    ico_toml_free(t);
    CHECK(b.keyboard_p2 == 1 && b.walk2[0] == ICO_KEY_C && b.kb2[ICO_T_CROSS][0] == ICO_KEY_G);
    CHECK(b.kb2[ICO_T_LSTICK_UP][0] == ICO_KEY_UP && b.kb2[ICO_T_LSTICK_UP][1] == ICO_KEY_W);
    CHECK(ico_kb2_count(&b) == 4);
    CHECK(ico_bindings_set(&b, "kb2.nonsense", "H") == -1);
    /* rows her pad does not read: ignored, so no key is taken from Ico;
       the d-pad is read (the European disc reads her d-pad) */
    CHECK(ico_bindings_set(&b, "kb2.start", "Enter") == -1 && b.kb2[ICO_T_START][0] == 0);
    CHECK(ico_bindings_set(&b, "kb2.l2", "Enter") == -1 && b.kb2[ICO_T_L2][0] == 0);
    CHECK(ico_bindings_set(&b, "kb2.hint", "Enter") == -1 && b.kb2[ICO_T_HINT][0] == 0);
    CHECK(ico_bindings_set(&b, "kb2.rstick_up", "Enter") == -1 && b.kb2[ICO_T_RSTICK_UP][0] == 0);
    CHECK(ico_bindings_set(&b, "kb2.up", "Y") == 0 && b.kb2[ICO_T_UP][0] == ICO_KEY_Y);
    CHECK(ico_kb2_row_read(ICO_T_LEFT) && ico_kb2_row_read(ICO_T_R1) &&
          !ico_kb2_row_read(ICO_T_SELECT) && !ico_kb2_row_read(ICO_T_L1));
    /* Ico's key taken off every row of hers: the count of hers removed */
    CHECK(ico_kb2_release(&b, ICO_KEY_Y) == 1 && b.kb2[ICO_T_UP][0] == 0);
    CHECK(ico_kb2_release(&b, ICO_KEY_Y) == 0 && ico_kb2_release(&b, 0) == 0);
    CHECK(ico_bindings_set(&b, "kb2.r1", "F") == 0 && b.kb2[ICO_T_R1][0] == ICO_KEY_F);
    CHECK(ico_bindings_set(&b, "keyboard_p2", "off") == 0 && b.keyboard_p2 == 0);

    /* the writer: a config that has none of the new keys comes back
       byte-identical (its own [input.kb] line kept), and gains no line
       until a key is given to Yorda */
    {
        FILE *f = fopen(kKb2File, "wb");

        CHECK(f != NULL);
        if (f != NULL) {
            fputs("# mine\n[input.kb]\ncross = \"G\"\n", f);
            fclose(f);
        }
    }
    ico_config_reset(kKb2File, "");
    CHECK(ico_config_save() == 0); /* the file as a save leaves it */
    ico_config_reset(kKb2File, "");
    {
        FILE *f = fopen(kKb2File, "rb");
        long n = 0;

        a = calloc(1, 65536);
        if (f != NULL && a != NULL) {
            n = (long)fread(a, 1, 65535, f);
            fclose(f);
        }
        CHECK(n > 0 && strstr(a, "# mine\n") != NULL && strstr(a, "kb2") == NULL);
    }
    ico_input_reload_bindings(&b);
    CHECK(b.kb[ICO_T_CROSS][0] == ICO_KEY_G && ico_kb2_count(&b) == 0 && b.keyboard_p2 == 0);
    CHECK(ico_input_write_bindings(&b) == 1); /* kb.cross, the line the file has */
    CHECK(ico_config_save() == 0);
    {
        FILE *f = fopen(kKb2File, "rb");
        long n = 0;

        text = calloc(1, 65536);
        if (f != NULL && text != NULL) {
            n = (long)fread(text, 1, 65535, f);
            fclose(f);
        }
        CHECK(n > 0 && a != NULL && strcmp(text, a) == 0);
        CHECK(strstr(text, "kb2") == NULL && strstr(text, "keyboard_p2") == NULL);
        free(text);
    }
    /* a key for Yorda: its row alone; the switch on: its line */
    CHECK(ico_kb2_assign(&b, ICO_T_CROSS, ICO_SRC_KEY, ICO_KEY_H) == 0);
    CHECK(ico_input_write_bindings(&b) == 2);
    CHECK(ico_config_get_string("input.kb2.cross", NULL) != NULL &&
          strcmp(ico_config_get_string("input.kb2.cross", NULL), "H") == 0);
    CHECK(ico_config_get_string("input.kb2.walk", NULL) == NULL &&
          ico_config_get_string("input.keyboard_p2", NULL) == NULL);
    b.keyboard_p2 = 1;
    CHECK(ico_input_write_bindings(&b) == 3);
    CHECK(ico_config_get_bool("input.keyboard_p2", 0) == 1);
    CHECK(ico_config_save() == 0);
    ico_config_reset(kKb2File, "");
    ico_input_reload_bindings(&ico);
    CHECK(ico.keyboard_p2 == 1 && ico.kb2[ICO_T_CROSS][0] == ICO_KEY_H && ico_kb2_count(&ico) == 1);
    /* cleared again: the lines the file names stay, as "none" and false */
    ico_kb2_clear_all(&b);
    b.keyboard_p2 = 0;
    CHECK(ico_input_write_bindings(&b) == 3);
    CHECK(strcmp(ico_config_get_string("input.kb2.cross", NULL), "none") == 0 &&
          ico_config_get_bool("input.keyboard_p2", 1) == 0);
    for (i = 0; i < ICO_T_COUNT; i++) {
        CHECK(b.kb2[i][0] == 0);
    }
    free(a);
    ico_config_reset(NULL, NULL);
    remove(kKb2File);
}

/* Light bar ([input] light_bar, Settings > Controls): On by default, read
   from the file, and written only once it differs or the file names it */
static const char kLightFile[] = "input_light_test.toml";

static void test_light_bar(void)
{
    IcoBindings b;
    IcoToml *t;

    ico_bindings_defaults(&b);
    CHECK(b.light_bar == 1);
    CHECK(strstr(ico_bindings_default_text(), "light_bar = true\n") != NULL);
    CHECK(ico_bindings_set(&b, "light_bar", "false") == 0 && b.light_bar == 0);
    CHECK(ico_bindings_set(&b, "light_bar", "true") == 0 && b.light_bar == 1);
    t = ico_toml_parse("[input]\nlight_bar = false\n");
    CHECK(t != NULL);
    if (t != NULL) {
        ico_bindings_defaults(&b);
        CHECK(ico_input_apply_toml(&b, t) == 0 && b.light_bar == 0);
        ico_toml_free(t);
    }
    /* a file without the key: On, and a write adds no line */
    remove(kLightFile);
    ico_config_reset(kLightFile, "");
    ico_input_reload_bindings(&b);
    CHECK(b.light_bar == 1);
    CHECK(ico_input_write_bindings(&b) == 0);
    /* the row stepped Off: the one line */
    b.light_bar = 0;
    CHECK(ico_input_write_bindings(&b) == 1);
    CHECK(ico_config_save() == 0);
    t = ico_toml_load(kLightFile);
    CHECK(t != NULL && ico_toml_get_bool(t, "input.light_bar", 1) == 0);
    if (t != NULL) {
        ico_toml_free(t);
    }
    ico_config_reset(kLightFile, "");
    ico_input_reload_bindings(&b);
    CHECK(b.light_bar == 0);
    remove(kLightFile);
}

/* --- the shortcuts (input.h ICO_T_SHORTCUT_FIRST, shortcuts.h) ------------- */

static const char kShortcutFile[] = "input_shortcut_test.toml";

static void test_shortcuts(void)
{
    IcoBindings b, def;
    IcoInputRaw r;
    IcoVirtualPad v, quiet;
    IcoToml *t;
    int i;

    /* the six after the hint, in order, with their names */
    CHECK(ICO_T_STATE_SAVE == ICO_T_HINT + 1 && ICO_T_FAST_FORWARD == ICO_T_COUNT - 1);
    CHECK(ICO_T_SHORTCUT_FIRST == ICO_T_STATE_SAVE && ICO_T_SHORTCUTS == 6);
    CHECK(strcmp(ico_target_name(ICO_T_STATE_SAVE), "state_save") == 0 &&
          strcmp(ico_target_name(ICO_T_QUICK_SAVE), "quick_save") == 0 &&
          strcmp(ico_target_name(ICO_T_STATE_LOAD), "state_load") == 0 &&
          strcmp(ico_target_name(ICO_T_STATES_PAGE), "states_page") == 0 &&
          strcmp(ico_target_name(ICO_T_ACH_PAGE), "achievements_page") == 0 &&
          strcmp(ico_target_name(ICO_T_FAST_FORWARD), "fast_forward") == 0);
    CHECK(ico_target_from_name("achievements_page") == ICO_T_ACH_PAGE &&
          ico_target_from_name("states page") == ICO_T_STATES_PAGE);
    /* F5 to F10 are keys now, after the keys that were there (their numbers
       kept); F11 and F12 stay the window's */
    CHECK(ico_key_from_name("F4") == ICO_KEY_F4 && ICO_KEY_F5 == ICO_KEY_F4 + 1 &&
          ICO_KEY_F10 == ICO_KEY_COUNT - 1);
    CHECK(ico_key_from_name("F5") == ICO_KEY_F5 && ico_key_from_name("f9") == ICO_KEY_F9 &&
          ico_key_from_name("F10") == ICO_KEY_F10 && ico_key_from_name("F1") == ICO_KEY_F1);
    CHECK(ico_key_from_name("F11") == ICO_KEY_NONE && ico_key_from_name("F12") == ICO_KEY_NONE);
    CHECK(strcmp(ico_key_name(ICO_KEY_F6), "F6") == 0);

    /* defaults: F5, F7, F9, F6 and F8 on the keyboard; the Achievements page none;
       nothing on the mouse or the pad */
    ico_bindings_defaults(&def);
    CHECK(def.kb[ICO_T_STATE_SAVE][0] == ICO_KEY_F5 && def.kb[ICO_T_STATE_SAVE][1] == 0);
    CHECK(def.kb[ICO_T_QUICK_SAVE][0] == ICO_KEY_F7 && def.kb[ICO_T_QUICK_SAVE][1] == 0);
    CHECK(def.kb[ICO_T_STATE_LOAD][0] == ICO_KEY_F9 && def.kb[ICO_T_STATE_LOAD][1] == 0);
    CHECK(def.kb[ICO_T_STATES_PAGE][0] == ICO_KEY_F6 && def.kb[ICO_T_STATES_PAGE][1] == 0);
    CHECK(def.kb[ICO_T_ACH_PAGE][0] == 0);
    CHECK(def.kb[ICO_T_FAST_FORWARD][0] == ICO_KEY_F8 && def.kb[ICO_T_FAST_FORWARD][1] == 0);
    for (i = ICO_T_SHORTCUT_FIRST; i < ICO_T_COUNT; i++) {
        CHECK(def.gp[i][0] == 0 && def.mouse[i][0] == 0 && def.kb2[i][0] == 0);
    }
    CHECK(strstr(ico_bindings_default_text(), "state_save = \"F5\"\n") != NULL &&
          strstr(ico_bindings_default_text(), "achievements_page") == NULL);

    /* Yorda's keys have no shortcut rows: a hand-written line is refused */
    b = def;
    CHECK(ico_bindings_set(&b, "kb2.state_save", "F7") == -1 && b.kb2[ICO_T_STATE_SAVE][0] == 0);
    CHECK(ico_bindings_set(&b, "kb2.achievements_page", "F7") == -1);
    CHECK(!ico_kb2_row_read(ICO_T_STATE_SAVE) && !ico_kb2_row_read(ICO_T_ACH_PAGE) &&
          !ico_kb2_row_read(ICO_T_FAST_FORWARD));

    /* the step: a key sets its bit and nothing of the pad frame; let go,
       nothing */
    b = def;
    blank(&r);
    ico_bindings_step(&b, &r, &quiet);
    CHECK(b.shortcut_down == 0 && b.shortcut_pad_positional == 0);
    r.key[ICO_KEY_F5] = 1;
    ico_bindings_step(&b, &r, &v);
    CHECK(b.shortcut_down == 1u && b.shortcut_pad_positional == 0);
    CHECK(v.buttons == quiet.buttons && v.menu_buttons == quiet.menu_buttons && v.lx == quiet.lx &&
          v.rx == quiet.rx && b.hint_down == 0);
    r.key[ICO_KEY_F9] = r.key[ICO_KEY_F6] = 1;
    ico_bindings_step(&b, &r, &v);
    CHECK(b.shortcut_down == 13u);
    blank(&r);
    r.key[ICO_KEY_F8] = 1;
    ico_bindings_step(&b, &r, &v);
    CHECK(b.shortcut_down == 32u && v.buttons == quiet.buttons);
    blank(&r);
    ico_bindings_step(&b, &r, &v);
    CHECK(b.shortcut_down == 0);
    /* the keyboard switch off: the shortcut keys still count (F5, F9 and F6
       did before they were rows), the game's keys do not */
    b.keyboard = 0;
    r.key[ICO_KEY_F6] = 1;
    r.key[ICO_KEY_SPACE] = 1;
    ico_bindings_step(&b, &r, &v);
    CHECK(b.shortcut_down == 8u && (v.buttons & ICO_PAD_CROSS) == 0);
    CHECK(ico_bindings_held_source(&b, &r, ICO_T_STATES_PAGE, &i) == ICO_KEY_F6 &&
          i == ICO_SRC_KEY);
    b.keyboard = 1;

    /* a mouse button (mouse on only) */
    b = def;
    b.mouse[ICO_T_ACH_PAGE][0] = 4; /* x1 */
    blank(&r);
    r.mouse[4] = 1;
    ico_bindings_step(&b, &r, &v);
    CHECK(b.shortcut_down == 16u && b.shortcut_pad_positional == 0);
    CHECK(ico_bindings_held_source(&b, &r, ICO_T_ACH_PAGE, &i) == 4 && i == ICO_SRC_MOUSE);
    b.mouse_on = 0;
    ico_bindings_step(&b, &r, &v);
    CHECK(b.shortcut_down == 0);

    /* a pad source: Back (Select's by default, with the touchpad) on the
       Achievements page is not positional and gives no menu bit; Select
       keeps the touchpad; the gamepad off, nothing */
    b = def;
    CHECK(ico_bindings_assign(&b, ICO_T_ACH_PAGE, ICO_SRC_PAD, ICO_GP_BACK) == 0);
    CHECK(b.gp[ICO_T_ACH_PAGE][0] == ICO_GP_BACK && b.gp[ICO_T_SELECT][0] == ICO_GP_TOUCHPAD &&
          b.gp[ICO_T_SELECT][1] == 0);
    blank(&r);
    r.gp[ICO_GP_BACK] = 1.0f;
    ico_bindings_step(&b, &r, &v);
    CHECK(b.shortcut_down == 16u && b.shortcut_pad_positional == 0);
    CHECK(v.buttons == 0 && v.menu_buttons == 0);
    CHECK(ico_bindings_held_source(&b, &r, ICO_T_ACH_PAGE, &i) == ICO_GP_BACK && i == ICO_SRC_PAD);
    b.gamepad = 0;
    ico_bindings_step(&b, &r, &v);
    CHECK(b.shortcut_down == 0);
    /* d-pad down on Save state: positional; play has no Down from it, the
       menus keep it by position (the menu word as before) */
    b = def;
    CHECK(ico_bindings_assign(&b, ICO_T_STATE_SAVE, ICO_SRC_PAD, ICO_GP_DPDOWN) == 0);
    blank(&r);
    r.gp[ICO_GP_DPDOWN] = 1.0f;
    ico_bindings_step(&b, &r, &v);
    CHECK(b.shortcut_down == 1u && b.shortcut_pad_positional == 1u);
    CHECK((v.buttons & ICO_PAD_DOWN) == 0 && v.menu_buttons == ICO_PAD_DOWN);
    /* the same with its key held too: not positional (the key is no menu
       button) */
    r.key[ICO_KEY_F5] = 1;
    ico_bindings_step(&b, &r, &v);
    CHECK(b.shortcut_down == 1u && b.shortcut_pad_positional == 0);
    /* a positional and a non-positional source of one row held: not
       positional */
    b.gp[ICO_T_STATE_SAVE][1] = ICO_GP_RSHOULDER;
    r.key[ICO_KEY_F5] = 0;
    r.gp[ICO_GP_RSHOULDER] = 1.0f;
    ico_bindings_step(&b, &r, &v);
    CHECK(b.shortcut_down == 1u && b.shortcut_pad_positional == 0);
    /* every source on a shortcut alone: the menu word gives nothing but
       the eight positional ones */
    for (int s = 1; s < ICO_GP_BUTTONS; s++) {
        unsigned play, menu;

        b = def;
        memset(b.gp, 0, sizeof(b.gp));
        b.gp[ICO_T_STATES_PAGE][0] = (unsigned char)s;
        gp_press(&b, s, &play, &menu);
        CHECK(play == 0);
        CHECK(menu == (ico_bindings_gp_default_target(s) &
                       (ICO_PAD_CROSS | ICO_PAD_CIRCLE | ICO_PAD_SQUARE | ICO_PAD_TRIANGLE |
                        ICO_PAD_UP | ICO_PAD_DOWN | ICO_PAD_LEFT | ICO_PAD_RIGHT)));
    }

    /* no swap into a shortcut row: F9 bound to Cross leaves Load state
       empty (not Space); Space bound to Save state gives Cross the row's
       old key, as the hint row does */
    b = def;
    CHECK(ico_bindings_assign(&b, ICO_T_CROSS, ICO_SRC_KEY, ICO_KEY_F9) == 0);
    CHECK(b.kb[ICO_T_CROSS][0] == ICO_KEY_F9 && b.kb[ICO_T_CROSS][1] == 0);
    CHECK(b.kb[ICO_T_STATE_LOAD][0] == 0);
    b = def;
    CHECK(ico_bindings_assign(&b, ICO_T_STATE_SAVE, ICO_SRC_KEY, ICO_KEY_F9) == 0);
    CHECK(b.kb[ICO_T_STATE_SAVE][0] == ICO_KEY_F9 && b.kb[ICO_T_STATE_LOAD][0] == 0);
    b = def;
    CHECK(ico_bindings_assign(&b, ICO_T_STATE_SAVE, ICO_SRC_PAD, ICO_GP_SOUTH) == 0);
    CHECK(b.gp[ICO_T_STATE_SAVE][0] == ICO_GP_SOUTH && b.gp[ICO_T_CROSS][0] == 0);
    /* the hint keeps today's swap: its previous row goes to the loser */
    b = def;
    b.kb[ICO_T_HINT][0] = ICO_KEY_H;
    CHECK(ico_bindings_assign(&b, ICO_T_HINT, ICO_SRC_KEY, ICO_KEY_SPACE) == 0);
    CHECK(b.kb[ICO_T_CROSS][0] == ICO_KEY_H);

    /* config: "F5" parses on any row; a row cleared reads "none" */
    b = def;
    t = ico_toml_parse("[input.kb]\ncross = \"F5\"\nstate_load = \"none\"\n"
                       "achievements_page = \"F8\"\n[input.pad]\nachievements_page = \"back\"\n"
                       "[input.mouse]\nstate_save = \"x2\"\n");
    CHECK(t != NULL && ico_input_apply_toml(&b, t) == 0);
    ico_toml_free(t);
    CHECK(b.kb[ICO_T_CROSS][0] == ICO_KEY_F5 && b.kb[ICO_T_STATE_LOAD][0] == 0 &&
          b.kb[ICO_T_ACH_PAGE][0] == ICO_KEY_F8 && b.gp[ICO_T_ACH_PAGE][0] == ICO_GP_BACK &&
          b.mouse[ICO_T_STATE_SAVE][0] == 5);

    /* a file from before the Quick save row: the row has its F7, unless the
       file gives F7 to something else (a button, a shortcut, walk, Yorda's
       keys), which keeps it alone; the file's own quick_save line stands */
    CHECK(b.kb[ICO_T_QUICK_SAVE][0] == ICO_KEY_F7);
    CHECK(b.kb[ICO_T_FAST_FORWARD][0] == 0); /* the same for Fast forward's F8: given above */
    {
        static const struct {
            const char *text;
            int key;
        } old[] = {{"[input.kb]\nstate_save = \"F5\"\ncross = \"Space\"\n", ICO_KEY_F7},
                   {"[input.kb]\ncross = \"Space, F7\"\n", 0},
                   {"[input.kb]\nstate_save = \"F7\"\n", 0},
                   {"[input.kb]\nwalk = \"F7\"\n", 0},
                   {"[input.kb2]\ncross = \"F7\"\n", 0},
                   {"[input.kb]\ncross = \"F7\"\nquick_save = \"F8\"\n", ICO_KEY_F8},
                   {"[input.kb]\nquick_save = \"none\"\n", 0}};

        for (i = 0; i < (int)(sizeof old / sizeof old[0]); i++) {
            b = def;
            t = ico_toml_parse(old[i].text);
            CHECK(t != NULL && ico_input_apply_toml(&b, t) == 0);
            ico_toml_free(t);
            CHECK(b.kb[ICO_T_QUICK_SAVE][0] == old[i].key && b.kb[ICO_T_QUICK_SAVE][1] == 0);
            CHECK(b.kb[ICO_T_FAST_FORWARD][0] == (old[i].key == ICO_KEY_F8 ? 0 : ICO_KEY_F8));
        }
    }
    b = def;

    /* the writer: a file that changed nothing gains no line (the defaults
       F5 / F7 / F9 / F6 / F8 are not written); a changed row writes its line, a
       cleared one "none" */
    remove(kShortcutFile);
    ico_config_reset(kShortcutFile, "");
    ico_input_reload_bindings(&b);
    CHECK(b.kb[ICO_T_STATE_SAVE][0] == ICO_KEY_F5);
    CHECK(ico_input_write_bindings(&b) == 0);
    CHECK(ico_config_get_string("input.kb.state_save", NULL) == NULL);
    ico_bindings_clear(&b, ICO_T_STATE_SAVE);
    CHECK(ico_input_write_bindings(&b) == 1);
    CHECK(strcmp(ico_config_get_string("input.kb.state_save", ""), "none") == 0);
    CHECK(ico_bindings_assign(&b, ICO_T_ACH_PAGE, ICO_SRC_PAD, ICO_GP_BACK) == 0);
    CHECK(ico_input_write_bindings(&b) == 3); /* state_save, pad achievements_page, pad select */
    CHECK(strcmp(ico_config_get_string("input.pad.achievements_page", ""), "back") == 0 &&
          strcmp(ico_config_get_string("input.pad.select", ""), "touchpad") == 0);
    CHECK(ico_config_save() == 0);
    ico_config_reset(kShortcutFile, "");
    ico_input_reload_bindings(&b);
    CHECK(b.kb[ICO_T_STATE_SAVE][0] == 0 && b.gp[ICO_T_ACH_PAGE][0] == ICO_GP_BACK &&
          b.kb[ICO_T_STATE_LOAD][0] == ICO_KEY_F9);
    ico_config_reset(NULL, NULL);
    remove(kShortcutFile);
}

/* ico_bindings_pad_first_source: a target's first controller source (the
   Remap page's first, the full-pull pictures' rule), the first one set
   when a hand-edited row starts with an empty place; NONE for an empty
   row, a target out of range and no table */
/* The touchpad's click (input.h ICO_GP_TOUCHPAD, SDL_GAMEPAD_BUTTON_TOUCHPAD
   on PlayStation 4 and 5 pads): a value source named "touchpad", Select's
   second default source beside Back (the default text's row), its press
   Select in play and in the menus.  A config without an [input.pad] select
   line gets both; one that names Select's row keeps its own sources (an
   older file's "back" alone: the touchpad does nothing); the shipped row
   is not written to a file that does not name it. */
static void test_touchpad(void)
{
    IcoBindings b;
    unsigned int play, menu;

    CHECK(ICO_GP_TOUCHPAD == ICO_GP_MISC6 + 1 && ICO_GP_TOUCHPAD < ICO_GP_BUTTONS);
    CHECK(ico_gp_from_name("touchpad") == ICO_GP_TOUCHPAD &&
          strcmp(ico_gp_name(ICO_GP_TOUCHPAD), "touchpad") == 0);
    CHECK(ico_gp_from_name("leftx-") == ICO_GP_LX_NEG && ICO_GP_LX_NEG == ICO_GP_TOUCHPAD + 1);
    ico_bindings_defaults(&b);
    CHECK(b.gp[ICO_T_SELECT][0] == ICO_GP_BACK && b.gp[ICO_T_SELECT][1] == ICO_GP_TOUCHPAD &&
          b.gp[ICO_T_SELECT][2] == 0);
    CHECK(strstr(ico_bindings_default_text(), "select = [\"back\", \"touchpad\"]\n") != NULL);
    CHECK(ico_bindings_gp_default_target(ICO_GP_TOUCHPAD) == ICO_PAD_SELECT);
    CHECK(ico_bindings_press_seen(&b, ICO_GP_TOUCHPAD));
    gp_press(&b, ICO_GP_TOUCHPAD, &play, &menu);
    CHECK(play == ICO_PAD_SELECT && menu == ICO_PAD_SELECT);
    gp_press(&b, ICO_GP_BACK, &play, &menu);
    CHECK(play == ICO_PAD_SELECT && menu == ICO_PAD_SELECT);
    /* a file with no Select line: both */
    {
        IcoToml *t = ico_toml_parse("[input.pad]\ncross = \"south\"\n");

        ico_bindings_defaults(&b);
        CHECK(ico_input_apply_toml(&b, t) == 0);
        CHECK(has_key(b.gp[ICO_T_SELECT], ICO_GP_BACK) &&
              has_key(b.gp[ICO_T_SELECT], ICO_GP_TOUCHPAD));
        ico_toml_free(t);
    }
    /* a file that names Select's row: its sources alone */
    {
        IcoToml *t = ico_toml_parse("[input.pad]\nselect = \"back\"\n");

        ico_bindings_defaults(&b);
        CHECK(ico_input_apply_toml(&b, t) == 0);
        CHECK(b.gp[ICO_T_SELECT][0] == ICO_GP_BACK && b.gp[ICO_T_SELECT][1] == 0);
        CHECK(!ico_bindings_pad_source_bound(&b, ICO_GP_TOUCHPAD));
        gp_press(&b, ICO_GP_TOUCHPAD, &play, &menu);
        CHECK(play == 0 && menu == 0); /* unbound: nothing (no face or d-pad source) */
        ico_toml_free(t);
    }
    /* bound by hand elsewhere: Start */
    ico_bindings_defaults(&b);
    CHECK(ico_bindings_set(&b, "pad.start", "start, touchpad") == 0);
    CHECK(has_key(b.gp[ICO_T_START], ICO_GP_TOUCHPAD));
}

static void test_pad_first_source(void)
{
    IcoBindings b;

    ico_bindings_defaults(&b);
    CHECK(ico_bindings_pad_first_source(&b, ICO_T_CROSS) == ICO_GP_SOUTH);
    CHECK(ico_bindings_pad_first_source(&b, ICO_T_R2) == ICO_GP_RTRIGGER);
    CHECK(ico_bindings_pad_first_source(&b, ICO_T_HINT) == ICO_GP_NONE);
    CHECK(ico_bindings_set(&b, "pad.r1", "righttrigger_full, rightshoulder") == 0);
    CHECK(ico_bindings_pad_first_source(&b, ICO_T_R1) == ICO_GP_RTRIGGER_FULL);
    CHECK(ico_bindings_set(&b, "pad.r1", "rightshoulder, righttrigger_full") == 0);
    CHECK(ico_bindings_pad_first_source(&b, ICO_T_R1) == ICO_GP_RSHOULDER);
    b.gp[ICO_T_L1][0] = ICO_GP_NONE;
    b.gp[ICO_T_L1][1] = ICO_GP_LTRIGGER_FULL;
    CHECK(ico_bindings_pad_first_source(&b, ICO_T_L1) == ICO_GP_LTRIGGER_FULL);
    memset(b.gp[ICO_T_L1], 0, sizeof(b.gp[ICO_T_L1]));
    CHECK(ico_bindings_pad_first_source(&b, ICO_T_L1) == ICO_GP_NONE);
    CHECK(ico_bindings_pad_first_source(&b, -1) == ICO_GP_NONE &&
          ico_bindings_pad_first_source(&b, ICO_T_COUNT) == ICO_GP_NONE &&
          ico_bindings_pad_first_source(NULL, ICO_T_CROSS) == ICO_GP_NONE);
}

int main(void)
{
    test_toml();
    test_bindings_defaults();
    test_bindings_config();
    test_quantise();
    test_stick_fix();
    test_merge();
    test_step();
    test_menu_word();
    test_assign_swap();
    test_mouse_capture();
    test_escape();
    test_pointer();
    test_separate_gamepad_bindings();
    test_frame();
    test_libpad();
    test_touch_config();
    test_touch_file_without_l3_r3();
    test_hint_binding();
    test_kb2();
    test_debug_pad2();
    test_light_bar();
    test_shortcuts();
    test_pad_first_source();
    test_touchpad();
    if (failures != 0) {
        fprintf(stderr, "input_test: %d failure(s)\n", failures);
        return 1;
    }
    printf("input_test: ok\n");
    return 0;
}
