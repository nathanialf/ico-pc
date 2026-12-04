/*
 * port/game/test/zoom_toggle_test.c
 *
 * Zoom type's latch (port/game/zoom_toggle.h) on the CPU: Hold returns the
 * game's own R2 test tick for tick over pseudo-random ticks; Toggle's press
 * and release, the second press, a long hold, every clear (a script's zoom,
 * the source unable to deliver the bit, a new source, a new camera mode, a
 * stage start), R2 still held when control returns (a press), both switches
 * of the type, a copy of the camera arm's step choice (the game's steps under
 * Hold), the June 2001 look-around's test, and the save-state block (one FRESH block whose bytes copied back resume
 * the latch).  Keep zoom between shots (ico_zoom_cut): the game's own reset
 * with the option off, on every type; with it on, the zoom kept only while
 * the look-around wanted it the tick before; and a copy of the European
 * arm's shot change and zoom step run through a cutscene of three shots
 * with R2 held (Hold) or pressed once (Toggle), with camera-root.c's lines
 * the copy stands for found in its European body in the copy's order.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "options.h"
#include "state_registry.h"
#include "zoom_toggle.h"

static int failures;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                           \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

#define BOY ICO_ZOOM_SRC_BOY
#define PAD ICO_ZOOM_SRC_PAD
#define LOOK ICO_ZOOM_SRC_LOOK
#define PLAY 3 /* the game camera's mode (cameraMode 3) */
#define PATH 4 /* a cutscene's path camera */

/* one tick of the boy's pad in play: R2's bit as the pad gives it (now & 2) */
static int tick(int r2)
{
    return ico_zoom_held(r2 ? 2 : 0, 0, 1, BOY, PLAY);
}

static void fresh(int type)
{
    ico_zoom_reset();
    ico_opt_set_zoom_type(type);
    (void)tick(0); /* the first tick after a reset only records */
}

/* a small LCG, the same sequence every run */
static unsigned s_rng = 12345u;

static unsigned rnd(void)
{
    s_rng = s_rng * 1103515245u + 12345u;
    return (s_rng >> 16) & 0x7fffu;
}

static void test_hold_is_the_game(void)
{
    int i, same = 0;

    ico_zoom_reset();
    ico_opt_set_zoom_type(ICO_ZOOM_HOLD);
    for (i = 0; i < 2000; i++) {
        const int held = (rnd() & 1) ? 2 : 0;
        const int override = (rnd() % 7) == 0;
        const int live = (rnd() % 5) != 0;
        const int source = (int)(rnd() % 3);
        const int mode = (rnd() % 4) == 0 ? PATH : PLAY;
        const int r = ico_zoom_held(held, override, live, source, mode);

        same += r == held;
        CHECK(ico_zoom_wanted(held) == held);
    }
    CHECK(same == 2000);
}

static void test_toggle_press(void)
{
    int i;

    fresh(ICO_ZOOM_TOGGLE);
    CHECK(tick(0) == 0);
    /* press, release: in, and stays in */
    CHECK(tick(1) == 1);
    CHECK(tick(0) == 1);
    for (i = 0; i < 30; i++) {
        CHECK(tick(0) == 1);
    }
    /* the second press: out */
    CHECK(tick(1) == 0);
    CHECK(tick(0) == 0);
    CHECK(tick(0) == 0);
    /* a level held 50 ticks toggles once */
    for (i = 0; i < 50; i++) {
        CHECK(tick(1) == 1);
    }
    CHECK(tick(0) == 1);
    for (i = 0; i < 50; i++) {
        CHECK(tick(1) == 0);
    }
    CHECK(tick(0) == 0);
}

static void test_toggle_clears(void)
{
    /* a script's zoom takes over: out, and a press during it does nothing
       after it ends */
    fresh(ICO_ZOOM_TOGGLE);
    CHECK(tick(1) == 1 && tick(0) == 1);
    CHECK(ico_zoom_held(0, 1, 1, BOY, PLAY) == 0);
    CHECK(ico_zoom_held(2, 1, 1, BOY, PLAY) == 0);
    CHECK(ico_zoom_held(2, 1, 1, BOY, PLAY) == 0);
    CHECK(tick(1) == 0); /* still held from the override: no press */
    CHECK(tick(0) == 0);
    CHECK(tick(1) == 1); /* a new press */

    /* the source cannot deliver the bit (no boy control, the pad off) */
    fresh(ICO_ZOOM_TOGGLE);
    CHECK(tick(1) == 1 && tick(0) == 1);
    CHECK(ico_zoom_held(0, 0, 0, BOY, PLAY) == 0);
    CHECK(tick(0) == 0);

    /* while control is off the game zeroes the boy's pad (boyact.c, the four
       boy loops; the 2001 discs' iosPadRead with the pad off), so R2 still
       held when control returns is a press: the camera zooms in */
    fresh(ICO_ZOOM_TOGGLE);
    CHECK(ico_zoom_held(0, 0, 0, BOY, PLAY) == 0);
    CHECK(ico_zoom_held(0, 0, 0, BOY, PLAY) == 0);
    CHECK(tick(1) == 1);
    CHECK(tick(1) == 1 && tick(0) == 1);

    /* a new source: the boy leaves (the camera's own pad) */
    fresh(ICO_ZOOM_TOGGLE);
    CHECK(tick(1) == 1 && tick(0) == 1);
    CHECK(ico_zoom_held(0, 0, 1, PAD, PLAY) == 0);
    CHECK(ico_zoom_held(0, 0, 1, PAD, PLAY) == 0);
    CHECK(ico_zoom_held(2, 0, 1, PAD, PLAY) == 1); /* a press on the new source */

    /* a new camera mode: a cutscene's path camera starts; the look-around
       toggles inside it, and ending it zooms out */
    fresh(ICO_ZOOM_TOGGLE);
    CHECK(tick(1) == 1 && tick(0) == 1);
    CHECK(ico_zoom_held(0, 0, 1, LOOK, PATH) == 0);
    CHECK(ico_zoom_held(2, 0, 1, LOOK, PATH) == 1);
    CHECK(ico_zoom_held(0, 0, 1, LOOK, PATH) == 1);
    CHECK(tick(0) == 0);
    /* the mode alone, the source the same */
    fresh(ICO_ZOOM_TOGGLE);
    CHECK(tick(1) == 1 && tick(0) == 1);
    CHECK(ico_zoom_held(0, 0, 1, BOY, PATH) == 0);
    CHECK(ico_zoom_held(0, 0, 1, BOY, PATH) == 0);

    /* a stage start */
    fresh(ICO_ZOOM_TOGGLE);
    CHECK(tick(1) == 1 && tick(0) == 1);
    ico_zoom_reset();
    CHECK(ico_zoom_wanted(0) == 0);
    CHECK(tick(0) == 0);
    /* R2 held into the new stage: the first tick records, no press */
    fresh(ICO_ZOOM_TOGGLE);
    CHECK(tick(1) == 1 && tick(0) == 1);
    ico_zoom_reset();
    CHECK(tick(1) == 0 && tick(1) == 0 && tick(0) == 0);
}

static void test_switches(void)
{
    /* Toggle to Hold while zoomed in: the latch clears; back to Toggle it
       stays out */
    fresh(ICO_ZOOM_TOGGLE);
    CHECK(tick(1) == 1 && tick(0) == 1);
    ico_opt_set_zoom_type(ICO_ZOOM_HOLD);
    CHECK(ico_zoom_held(0, 0, 1, BOY, PLAY) == 0);
    CHECK(ico_zoom_held(2, 0, 1, BOY, PLAY) == 2);
    CHECK(ico_zoom_held(0, 0, 1, BOY, PLAY) == 0);
    ico_opt_set_zoom_type(ICO_ZOOM_TOGGLE);
    CHECK(tick(0) == 0 && ico_zoom_wanted(0) == 0);

    /* Hold to Toggle while R2 is held: no press */
    fresh(ICO_ZOOM_HOLD);
    CHECK(ico_zoom_held(2, 0, 1, BOY, PLAY) == 2);
    ico_opt_set_zoom_type(ICO_ZOOM_TOGGLE);
    CHECK(tick(1) == 0);
    CHECK(tick(0) == 0);
    CHECK(tick(1) == 1);
}

/* A copy of the zoom block's step choice in camera-root.c's ntsc, aug6 and
   jun26 arms (the European body differs only in clearing zoomRequest after
   the chain).  The arms themselves need the whole game (GObj, the pads,
   Camctrl, gsb) and are not built into a CPU test; options_test finds the
   two lines below in camera-root.c four times each, so the copy is the
   arm's test as written:
       held = ico_zoom_held(p->now & 2, zoomRequest != 0,
       } else if (held) { */
static int arm_step(int now, int *zoomRequest, int boyControl, int ply)
{
    int step;
    const int held = ico_zoom_held(now & 2, *zoomRequest != 0, ply != 0 ? boyControl : 1,
                                   ply != 0 ? BOY : PAD, PLAY);

    if (*zoomRequest != 0) {
        step = 2;
        *zoomRequest = 0;
    } else if (held) {
        step = 1;
    } else {
        step = 0;
    }
    return step;
}

/* the game's own choice, before the port's hook */
static int game_step(int now, int *zoomRequest)
{
    int step;

    if (*zoomRequest != 0) {
        step = 2;
        *zoomRequest = 0;
    } else if (now & 2) {
        step = 1;
    } else {
        step = 0;
    }
    return step;
}

static void test_arm(void)
{
    int i, same = 0, zr;

    /* Hold: the arm's steps are the game's over random pads, script zooms,
       boy control and boy presence */
    ico_zoom_reset();
    ico_opt_set_zoom_type(ICO_ZOOM_HOLD);
    for (i = 0; i < 2000; i++) {
        const int now = (int)(rnd() & 0xffff);
        const int req = (rnd() % 9) == 0;
        const int ctl = (rnd() % 5) != 0;
        const int ply = (rnd() % 4) != 0;
        int z1 = req, z2 = req;
        const int a = arm_step(now, &z1, ctl, ply);
        const int g = game_step(now, &z2);

        same += a == g && z1 == z2;
    }
    CHECK(same == 2000);

    /* Toggle: a press and release zoom in (step 1) and stay in; a script's
       zoom is step 2 and zooms out after; the next press zooms in again */
    ico_zoom_reset();
    ico_opt_set_zoom_type(ICO_ZOOM_TOGGLE);
    zr = 0;
    CHECK(arm_step(0, &zr, 1, 1) == 0);
    CHECK(arm_step(2, &zr, 1, 1) == 1);
    CHECK(arm_step(0, &zr, 1, 1) == 1);
    CHECK(arm_step(0, &zr, 1, 1) == 1);
    zr = 1;
    CHECK(arm_step(0, &zr, 1, 1) == 2 && zr == 0);
    CHECK(arm_step(0, &zr, 1, 1) == 0);
    CHECK(arm_step(2, &zr, 1, 1) == 1);
    /* the second press: out */
    CHECK(arm_step(0, &zr, 1, 1) == 1);
    CHECK(arm_step(2, &zr, 1, 1) == 0);
    CHECK(arm_step(0, &zr, 1, 1) == 0);
}

static void test_wanted(void)
{
    /* the June 2001 look-around: Hold reads R2, Toggle the latch */
    fresh(ICO_ZOOM_HOLD);
    CHECK(ico_zoom_wanted(2) == 2 && ico_zoom_wanted(0) == 0);
    fresh(ICO_ZOOM_TOGGLE);
    CHECK(ico_zoom_wanted(2) == 0);
    CHECK(tick(1) == 1);
    CHECK(ico_zoom_wanted(0) == 1 && ico_zoom_wanted(2) == 1);
    CHECK(tick(0) == 1 && tick(1) == 0);
    CHECK(ico_zoom_wanted(2) == 0);
}

static void test_block(void)
{
    const IcoStateEntry *e = NULL;
    unsigned char saved[64];
    int i, n;

    ico_state_registry_reset();
    CHECK(ico_zoom_state_register() == 0);
    n = ico_state_registry_count();
    CHECK(n == 1);
    for (i = 0; i < n; i++) {
        if (strcmp(ico_state_registry_entry(i)->name, "zoom_toggle.state") == 0) {
            e = ico_state_registry_entry(i);
        }
    }
    CHECK(e != NULL);
    if (e == NULL) {
        return;
    }
    CHECK(e->flags == ICO_STATE_FRESH);
    CHECK(e->n == 4 * sizeof(int) && e->n <= sizeof saved);
    /* a second registration of the name is refused */
    CHECK(ico_zoom_state_register() != 0);

    /* zoomed in, saved; out again; the bytes copied back: in, and the next
       press zooms out */
    fresh(ICO_ZOOM_TOGGLE);
    CHECK(tick(1) == 1 && tick(0) == 1);
    memcpy(saved, e->p, e->n);
    CHECK(tick(1) == 0 && tick(0) == 0);
    memcpy(e->p, saved, e->n);
    CHECK(ico_zoom_wanted(0) == 1);
    CHECK(tick(0) == 1);
    CHECK(tick(1) == 0);
    ico_state_registry_reset();
}

/* one look-around tick of the European body's path camera (cameraMode 4):
   the R2 test only (the arm's copy with its step is look_tick below) */
static int look(int r2)
{
    return ico_zoom_held(r2 ? 2 : 0, 0, 1, LOOK, PATH);
}

static void test_cut_rule(void)
{
    int type;

    for (type = ICO_ZOOM_HOLD; type <= ICO_ZOOM_TOGGLE; type++) {
        /* off: the game's own reset whatever the last tick wanted */
        ico_opt_set_zoom_keep_on_cut(0);
        fresh(type);
        (void)look(0);
        CHECK(look(1) != 0); /* held (Hold) or toggled on (Toggle) */
        CHECK(ico_zoom_cut(300, 100) == 100);
        /* on: kept while the look-around wanted the zoom */
        ico_opt_set_zoom_keep_on_cut(1);
        CHECK(ico_zoom_cut(300, 100) == 300);
        CHECK(ico_zoom_cut(140, 100) == 140);
    }

    /* on, Hold: R2 let go the tick before: the game's reset */
    ico_opt_set_zoom_keep_on_cut(1);
    fresh(ICO_ZOOM_HOLD);
    CHECK(look(1) == 2 && look(0) == 0);
    CHECK(ico_zoom_cut(250, 100) == 100);
    /* on, Toggle: toggled on and R2 let go: kept; toggled off: reset */
    fresh(ICO_ZOOM_TOGGLE);
    (void)look(0);
    CHECK(look(1) == 1 && look(0) == 1);
    CHECK(ico_zoom_cut(250, 100) == 250);
    CHECK(look(1) == 0 && look(0) == 0);
    CHECK(ico_zoom_cut(250, 100) == 100);
    /* on: R2 held on the boy's pad or the camera's own pad (not the
       look-around): the game's reset */
    fresh(ICO_ZOOM_HOLD);
    CHECK(ico_zoom_held(2, 0, 1, BOY, PLAY) == 2);
    CHECK(ico_zoom_cut(250, 100) == 100);
    CHECK(ico_zoom_held(2, 0, 1, PAD, PLAY) == 2);
    CHECK(ico_zoom_cut(250, 100) == 100);
    /* on, after a stage start (nothing recorded): the game's reset */
    ico_zoom_reset();
    CHECK(ico_zoom_cut(250, 100) == 100);
    ico_opt_set_zoom_keep_on_cut(0);
}

/* A copy of the European body's look-around zoom (camera-root.c
   SetCameraMatrix): case 4's shot change, then the zoom block's R2 test and
   step with no script zoom (zoomBlend < 0, zoomRequest 0), zoomMax the
   stages' zoomMaxInDemo (200) and the steps of zp[0] and zp[1] (10).
   test_arm_source pins camera-root.c's lines this copy stands for, in
   their order. */
static int look_tick(int zoom, int base, int r2, int cut)
{
    int held, target;

    if (cut != 0) {
        zoom = ico_zoom_cut(zoom, base);
    }
    held = ico_zoom_held(r2 ? 2 : 0, 0, 1, LOOK, PATH);
    target = held ? base + 200 : base;
    if ((zoom < target ? target - zoom : zoom - target) < 10 * 5) {
        zoom = (int)(((float)zoom * 4.0f + (float)target) / 5.0f);
    } else if (target < zoom) {
        zoom -= 10;
    } else if (zoom < target) {
        zoom += 10;
    }
    return zoom;
}

/* a cutscene of three shots of 60 ticks, R2 pressed at its start (Hold:
   held throughout; Toggle: one press); the zoom after each cut's tick and
   the least over the second and third shots */
static void run_cutscene(int type, int keep, int *atCut, int *least)
{
    int zoom = 100, t;

    ico_opt_set_zoom_keep_on_cut(keep);
    fresh(type);
    zoom = look_tick(zoom, 100, 0, 0); /* the cutscene's first tick: no R2 yet */
    *least = 1000;
    for (t = 0; t < 180; t++) {
        const int r2 = type == ICO_ZOOM_HOLD ? 1 : t == 0;
        const int cut = t == 60 || t == 120;

        zoom = look_tick(zoom, 100, r2, cut);
        if (cut) {
            atCut[t / 60 - 1] = zoom;
        }
        if (t >= 60 && zoom < *least) {
            *least = zoom;
        }
    }
    ico_opt_set_zoom_keep_on_cut(0);
}

static void test_cutscene(void)
{
    int type;

    for (type = ICO_ZOOM_HOLD; type <= ICO_ZOOM_TOGGLE; type++) {
        int atCut[2] = {0, 0}, least = 0;

        /* off (the game): each new shot starts again from none */
        run_cutscene(type, 0, atCut, &least);
        CHECK(atCut[0] <= 110 && atCut[1] <= 110);
        CHECK(least <= 110);
        /* on: the zoom stays all the way in through both cuts */
        run_cutscene(type, 1, atCut, &least);
        CHECK(atCut[0] >= 295 && atCut[1] >= 295);
        CHECK(least >= 295);
    }
}

/* the file's text with each run of white space made one space */
static char *read_squashed(const char *path)
{
    FILE *f = fopen(path, "rb");
    char *t, *o;
    long n, i;

    if (f == NULL) {
        return NULL;
    }
    t = calloc(1, 1 << 20);
    n = t != NULL ? (long)fread(t, 1, (1 << 20) - 1, f) : 0;
    fclose(f);
    if (n <= 0) {
        free(t);
        return NULL;
    }
    for (i = 0, o = t; i < n; i++) {
        const int sp = t[i] == ' ' || t[i] == '\t' || t[i] == '\n' || t[i] == '\r';

        if (!sp) {
            *o++ = t[i];
        } else if (o == t || o[-1] != ' ') {
            *o++ = ' ';
        }
    }
    *o = '\0';
    return t;
}

static int count_in(const char *from, const char *to, const char *needle)
{
    const size_t len = strlen(needle);
    int n = 0;

    for (const char *p = strstr(from, needle); p != NULL && p + len <= to;
         p = strstr(p + 1, needle)) {
        n++;
    }
    return n;
}

/* camera-root.c's European body (SetCameraMatrix), which run_cutscene's
   look_tick copies: the game file cannot be linked into a CPU test (its
   function reads the GObj world, the VU0 matrices and the renderer), so
   each line the copy stands for is found once in the body, in the copy's
   order, white space aside: the shot change inside case 4's look-around
   before the zoom block's R2 test, the steps (10) and zoomMax, the target,
   the three step arms, and the GlobalTimer clear after them; and the body
   writes debug_zoom_per in those five places only. A move of the shot
   change after the R2 test, a changed step or zoomMax, or a new write of
   the zoom fails here. zoomMaxInDemo's value (200) is a stage's
   (GlobalStageSetting), not in the source. */
static void test_arm_source(void)
{
    static const char *const kOrder[] = {
        "case 4: {",
        "useDemo = debug_hand_camera != 0; if (debug_hand_camera != 0) {",
        ("if (GlobalTimer != 0) { ClearHandCameraCorrect(); debug_zoom_per = "
         "ico_zoom_cut(debug_zoom_per, zoomBase); } HandCameraCorrect("),
        "CamZoomStep zp[3] = { {10, 200}, {10, 200},",
        "if (useDemo != 0) { zoomMax = zoomMaxInDemo; } else { zoomMax = zp[0].max; }",
        "held = ico_zoom_held(p->now & 2, zoomRequest != 0,",
        "useDemo != 0 ? ICO_ZOOM_SRC_LOOK",
        "if (zoomRequest != 0) { step = 2; } else if (held) { step = 1; } else { step = 0; }",
        "zoomRangeMin = zoomBase; zoomRangeMax = zoomBase + zoomMax;",
        "target = step != 0 ? zoomRangeMax : zoomBase;",
        ("if (zoomBlend < 0.0f) { if (CAM_ABS(debug_zoom_per - target) < zp[step].step * 5) { "
         "debug_zoom_per = ((float)debug_zoom_per * 4.0f + (float)target) / 5.0f; } else if "
         "(target < debug_zoom_per) { debug_zoom_per = debug_zoom_per - zp[step].step; } else if "
         "(debug_zoom_per < target) { debug_zoom_per = debug_zoom_per + zp[step].step; } }"),
        "GlobalTimer = 0;",
    };
    char *src = read_squashed(ICO_CAMERA_ROOT_SRC);
    const char *body = src != NULL ? strstr(src, " void SetCameraMatrix(GObj *self) {") : NULL;
    const char *end = body != NULL ? strstr(body, " } void ") : NULL;
    const char *at;
    size_t i;

    CHECK(src != NULL && body != NULL && end != NULL);
    if (body == NULL || end == NULL) {
        free(src);
        return;
    }
    at = body;
    for (i = 0; i < sizeof(kOrder) / sizeof(kOrder[0]); i++) {
        const char *p = strstr(body, kOrder[i]);
        const int once = count_in(body, end, kOrder[i]) == 1;

        if (!once || p == NULL || p < at || p >= end) {
            fprintf(stderr, "  camera-root.c SetCameraMatrix: \"%s\" not once in order\n",
                    kOrder[i]);
        }
        CHECK(once && p != NULL && p >= at && p < end);
        if (p != NULL) {
            at = p + strlen(kOrder[i]);
        }
    }
    CHECK(count_in(body, end, "debug_zoom_per = ") == 5);
    CHECK(count_in(body, end, "ico_zoom_cut(") == 1);
    free(src);
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    ico_config_reset("/nonexistent/zoom_toggle_test.toml", "/nonexistent/zoom_toggle_test.ini");
    ico_opt_reload();
    CHECK(ico_opt_zoom_type() == ICO_ZOOM_HOLD); /* the default */
    CHECK(ico_opt_zoom_keep_on_cut() == 0);      /* the default: the game's own */
    test_hold_is_the_game();
    test_toggle_press();
    test_toggle_clears();
    test_switches();
    test_arm();
    test_wanted();
    test_block();
    test_cut_rule();
    test_cutscene();
    test_arm_source();
    if (failures != 0) {
        fprintf(stderr, "zoom_toggle_test: %d failure(s)\n", failures);
        return 1;
    }
    printf("zoom_toggle_test: ok\n");
    return 0;
}
