/*
 * port/input/test/pad_invert_test.c
 *
 * Invert camera X / Y ([input] camera_invert_x, camera_invert_y; input.h
 * IcoBindings), the one inversion per axis for every camera input, on the
 * CPU, no SDL:
 * - the keys: off by default, read, written only when changed or already in
 *   the file, read back; the superseded mouse_invert_y read as
 *   camera_invert_y when the file has no camera_invert_y, never written, and
 *   a change of the row from it kept (camera_invert_y written, which wins);
 * - one place: the sources' steps (ico_bindings_step, ico_touch_update,
 *   ico_kb2_player2) never turn a stick; the pad host turns port 0's merged
 *   right stick as the game reads it, whichever source it came from;
 * - Mirror mode: for each source (the controller's stick, touch's look pad,
 *   the mouse camera, the keyboard's camera keys) the four Mirror x Invert X
 *   combinations, the frame's right stick and the turn on screen (the
 *   picture mirrored turns the game's direction back): Invert X turns the
 *   camera the same way on screen with Mirror on or off; Invert Y the same
 *   with Mirror on or off, for each source;
 * - the readers of the pad (scePadRead's bytes): the game's camera gets the
 *   turned stick (bytes 4, 5, pad[0].ana[0], [1]; the model viewer reads the
 *   same bytes); the menus' bytes are the same with the options on or off
 *   (the buttons, the menu word, the left stick lt_analog2Pad reads through
 *   ico_pad_menu_stick_x); the idle check and L2 free movement read the
 *   stick's length only, which the turn keeps; photo mode's read through
 *   ico_input_stick_as_pushed gets the stick as pushed (Mirror kept, the
 *   stick fix kept), a script's frame and bytes of another read are left
 *   alone; Developer > Free movement, which moves Ico up and down by the
 *   stick's y, takes y as pushed while on; port 1 (player 2) is never
 *   turned; touch's buttons, its drawing and the layout editor (which
 *   merges nothing) are the same with the options on or off; the remap
 *   capture reads the raw axes, which the step never writes (and a scan of
 *   input_sdl.c's capture, the SDL layer not built here);
 * - the pad recording and its replay with each key on: the recording holds
 *   the turned frame, and the replay (a pad script, as the attract and the
 *   replay capsule feed the pad) hands it back untouched, not turned again.
 */
#include <libpad.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "config.h"
#include "host_config.h"
#include "ico_rows.h"
#include "input.h"
#include "input_record.h"
#include "options.h"
#include "touch.h"

#ifndef ICO_SOURCE_DIR
#define ICO_SOURCE_DIR "."
#endif

static int failures;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                           \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

static const char kFile[] = "pad_invert_test.toml";

static void blank(IcoInputRaw *r)
{
    memset(r, 0, sizeof(*r));
    r->gamepads = 1;
    r->dt = 1.0f / 60.0f;
}

static int stickByteDist(unsigned char b)
{
    return b >= 128 ? b - 128 : 127 - b; /* 0 and 255 both 127 from the centre */
}

static char *readFile(const char *path)
{
    FILE *f = fopen(path, "rb");
    char *t;
    long n;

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
    return t;
}

static void writeFile(const char *text)
{
    FILE *f = fopen(kFile, "wb");

    CHECK(f != NULL);
    if (f != NULL) {
        fputs(text, f);
        fclose(f);
    }
}

static void test_keys(void)
{
    IcoBindings b, back;
    char *text;

    ico_bindings_defaults(&b);
    CHECK(b.camera_invert_x == 0 && b.camera_invert_y == 0);
    CHECK(strstr(ico_bindings_default_text(), "camera_invert_x = false\n") != NULL &&
          strstr(ico_bindings_default_text(), "camera_invert_y = false\n") != NULL);
    CHECK(strstr(ico_bindings_default_text(), "mouse_invert_y") == NULL &&
          strstr(ico_bindings_default_text(), "gamepad_invert") == NULL);
    CHECK(ico_bindings_set(&b, "camera_invert_x", "true") == 0 && b.camera_invert_x == 1);
    CHECK(ico_bindings_set(&b, "camera_invert_y", "true") == 0 && b.camera_invert_y == 1);
    CHECK(ico_bindings_set(&b, "camera_invert_x", "maybe") == -1 && b.camera_invert_x == 1);
    CHECK(ico_bindings_set(&b, "camera_invert_y", "false") == 0 && b.camera_invert_y == 0);
    /* the superseded key sets up/down */
    CHECK(ico_bindings_set(&b, "mouse_invert_y", "true") == 0 && b.camera_invert_y == 1);

    /* a config without the keys: nothing written for them at the defaults */
    writeFile("# mine\n[input]\nmouse_sensitivity = 1.5\n");
    ico_config_reset(kFile, "");
    ico_input_reload_bindings(&b);
    CHECK(b.camera_invert_x == 0 && b.camera_invert_y == 0);
    CHECK(ico_input_write_bindings(&b) == 1); /* mouse_sensitivity, the line the file has */
    CHECK(ico_config_get_string("input.camera_invert_x", NULL) == NULL &&
          ico_config_get_string("input.camera_invert_y", NULL) == NULL);
    /* Invert camera left/right on: its line alone; read back */
    b.camera_invert_x = 1;
    CHECK(ico_input_write_bindings(&b) == 2);
    CHECK(ico_config_get_bool("input.camera_invert_x", 0) == 1 &&
          ico_config_get_string("input.camera_invert_y", NULL) == NULL);
    CHECK(ico_config_save() == 0);
    text = readFile(kFile);
    CHECK(text != NULL && strstr(text, "camera_invert_x = true") != NULL &&
          strstr(text, "camera_invert_y") == NULL && strstr(text, "# mine") != NULL);
    free(text);
    ico_config_reset(kFile, "");
    ico_input_reload_bindings(&back);
    CHECK(back.camera_invert_x == 1 && back.camera_invert_y == 0);
    /* both, then off again: the lines the file names stay, as false */
    back.camera_invert_y = 1;
    CHECK(ico_input_write_bindings(&back) == 3);
    CHECK(ico_config_save() == 0);
    ico_config_reset(kFile, "");
    ico_input_reload_bindings(&b);
    CHECK(b.camera_invert_x == 1 && b.camera_invert_y == 1);
    b.camera_invert_x = b.camera_invert_y = 0;
    CHECK(ico_input_write_bindings(&b) == 3);
    CHECK(ico_config_get_bool("input.camera_invert_x", 1) == 0 &&
          ico_config_get_bool("input.camera_invert_y", 1) == 0);

    /* a v0.12.0 config with Invert mouse up/down on: read as Invert camera
       up/down; a write adds nothing and leaves mouse_invert_y as it is */
    writeFile("# old\n[input]\nmouse_invert_y = true\n");
    ico_config_reset(kFile, "");
    ico_input_reload_bindings(&b);
    CHECK(b.camera_invert_y == 1 && b.camera_invert_x == 0);
    CHECK(ico_input_write_bindings(&b) == 0);
    CHECK(ico_config_get_string("input.camera_invert_y", NULL) == NULL &&
          ico_config_get_bool("input.mouse_invert_y", 0) == 1);
    /* the player turns the row Off: camera_invert_y = false is written, the
       old line stays, and the new key wins on the next read */
    b.camera_invert_y = 0;
    CHECK(ico_input_write_bindings(&b) == 1);
    CHECK(ico_config_save() == 0);
    text = readFile(kFile);
    CHECK(text != NULL && strstr(text, "camera_invert_y = false") != NULL &&
          strstr(text, "mouse_invert_y = true") != NULL && strstr(text, "# old") != NULL);
    free(text);
    ico_config_reset(kFile, "");
    ico_input_reload_bindings(&b);
    CHECK(b.camera_invert_y == 0);
    /* and On again: camera_invert_y = true (the line is in the file now) */
    b.camera_invert_y = 1;
    CHECK(ico_input_write_bindings(&b) == 1);
    CHECK(ico_config_get_bool("input.camera_invert_y", 0) == 1 &&
          ico_config_get_bool("input.mouse_invert_y", 0) == 1);
    /* an old mouse_invert_y = false with the row turned On: written */
    writeFile("[input]\nmouse_invert_y = false\n");
    ico_config_reset(kFile, "");
    ico_input_reload_bindings(&b);
    CHECK(b.camera_invert_y == 0);
    CHECK(ico_input_write_bindings(&b) == 0);
    b.camera_invert_y = 1;
    CHECK(ico_input_write_bindings(&b) == 1 &&
          ico_config_get_bool("input.camera_invert_y", 0) == 1);
    /* both keys in the file: the new one wins whatever the order */
    writeFile("[input]\ncamera_invert_y = false\nmouse_invert_y = true\n");
    ico_config_reset(kFile, "");
    ico_input_reload_bindings(&b);
    CHECK(b.camera_invert_y == 0);
    ico_config_reset(NULL, NULL);
    remove(kFile);
}

/* a touch layout and a point of its look pad that starts the look pad (no
   button under it) with room on the output for a drag of lookR right or
   down (the finger may leave the area: it stays the look pad's) */
static IcoTouchLayout g_layout;
static float g_lookX, g_lookY;

static int touch_setup(void)
{
    const IcoTouchInsets in = {0.0f, 0.0f, 0.0f, 0.0f};
    const IcoTouchLayout *l;
    float px, py;

    g_layout = ico_touch_layout(1920, 1080, in, ICO_TOUCH_MEDIUM);
    l = &g_layout;
    for (py = l->lookArea.y + l->unit; py < l->lookArea.y + l->lookArea.h - l->unit; py += 4.0f) {
        for (px = l->lookArea.x + l->unit; px < l->lookArea.x + l->lookArea.w - l->unit;
             px += 4.0f) {
            int z;

            for (z = 0; z < ICO_TOUCH_BUTTONS; z++) {
                const IcoTouchRect *r = &l->button[z].rect;

                if (px > r->x - l->unit && px < r->x + r->w + l->unit && py > r->y - l->unit &&
                    py < r->y + r->h + l->unit) {
                    break;
                }
            }
            if (z == ICO_TOUCH_BUTTONS && ico_touch_takes(l, px, py) &&
                px + 1.5f * l->lookR < (float)l->outW && py + 1.5f * l->lookR < (float)l->outH) {
                g_lookX = px;
                g_lookY = py;
                return 1;
            }
        }
    }
    return 0;
}

/* touch's pad for a look drag of (dx, dy) lookR, merged into v (mode
   Always) */
static void touch_drag(float dx, float dy, IcoVirtualPad *v, IcoTouchDrawInfo *draw)
{
    IcoTouchState t;
    const IcoTouchLayout *l = &g_layout;

    memset(&t, 0, sizeof(t));
    ico_touch_reset(&t, 1);
    ico_touch_event(&t, 7, g_lookX / (float)l->outW, g_lookY / (float)l->outH, ICO_TOUCH_DOWN, 2);
    ico_touch_event(&t, 7, (g_lookX + dx * l->lookR) / (float)l->outW,
                    (g_lookY + dy * l->lookR) / (float)l->outH, ICO_TOUCH_MOVE, 3);
    CHECK(ico_touch_update(&t, l, ICO_TOUCH_MODE_ALWAYS, 0, v, 4) == 1);
    if (draw != NULL) {
        *draw = ico_touch_draw_info(&t, l);
    }
}

enum { SRC_PAD, SRC_TOUCH, SRC_MOUSE, SRC_KEYS, SRC_COUNT };

static const char *const kSrcName[SRC_COUNT] = {"controller", "touch", "mouse", "keys"};

/* the merged pad of one source pushed right (x) or down (y), as the device
   layer builds it (input_sdl.c: the bindings' step, then touch merged) */
static void source_pad(int src, int axisY, IcoVirtualPad *v)
{
    IcoBindings b;
    IcoInputRaw r;

    ico_bindings_defaults(&b);
    b.camera_invert_x = ico_input_live_bindings()->camera_invert_x; /* never read by the step */
    b.camera_invert_y = ico_input_live_bindings()->camera_invert_y;
    blank(&r);
    b.mouse_camera = src == SRC_MOUSE;
    ico_bindings_mouse_reset(&b);
    if (src == SRC_PAD) {
        r.axis[axisY ? 3 : 2] = 1.0f;
    } else if (src == SRC_MOUSE) {
        if (axisY) {
            r.mouse_dy = 100.0f;
        } else {
            r.mouse_dx = 100.0f;
        }
    } else if (src == SRC_KEYS) {
        r.key[axisY ? ICO_KEY_K : ICO_KEY_L] = 1; /* the camera's down and right keys */
    }
    ico_bindings_step(&b, &r, v);
    if (src == SRC_TOUCH) {
        touch_drag(axisY ? 0.0f : 1.0f, axisY ? 1.0f : 0.0f, v, NULL);
    }
}

/* port 0's frame through the game's read */
static void readFrame(const IcoVirtualPad *v, unsigned char d[32])
{
    ico_input_set_vpad(v);
    memset(d, 0xEE, 32);
    CHECK(scePadRead(0, 0, d) == 32);
}

static void pad_open(void)
{
    static unsigned char dma[256];

    ico_pad_script_clear();
    ico_input_set_live(1);
    ico_input_set_stick_fix(0);
    ico_input_set_mirror(0);
    CHECK(scePadInit(0) == 1 && scePadPortOpen(0, 0, dma) == 1);
    CHECK(scePadSetMainMode(0, 0, 1, 3) == 1);
    CHECK(scePadInfoMode(0, 0, 1, 0) == 7); /* analog: the sticks' bytes are sent */
}

/* no source's step turns its stick: the same pad with the options on or off */
static void test_steps_never_turn(void)
{
    IcoBindings *live = ico_input_live_bindings();
    IcoVirtualPad off, on;
    int src, axisY;

    for (src = 0; src < SRC_COUNT; src++) {
        for (axisY = 0; axisY < 2; axisY++) {
            live->camera_invert_x = live->camera_invert_y = 0;
            source_pad(src, axisY, &off);
            live->camera_invert_x = live->camera_invert_y = 1;
            source_pad(src, axisY, &on);
            CHECK(memcmp(&off, &on, sizeof(on)) == 0);
            CHECK(axisY ? off.ry > 0.3f : off.rx > 0.3f);
        }
    }
    /* the second controller (player 2) as pushed */
    {
        IcoBindings b;
        IcoInputRaw r;
        IcoVirtualPad v1, v2;

        ico_bindings_defaults(&b);
        blank(&r);
        r.axis[2] = r.axis[3] = 1.0f;
        b.camera_invert_x = b.camera_invert_y = 0;
        ico_kb2_player2(&b, &r, NULL, &v1);
        b.camera_invert_x = b.camera_invert_y = 1;
        ico_kb2_player2(&b, &r, NULL, &v2);
        CHECK(memcmp(&v1, &v2, sizeof(v2)) == 0 && v2.rx > 0.0f && v2.ry > 0.0f);
    }
    live->camera_invert_x = live->camera_invert_y = 0;
}

/* Mirror x Invert X for every source: the frame's right stick x (what the
   game's camera turns by) and the turn on screen (Mirror shows the game's
   picture mirrored, so the game's left is the screen's right). Each source
   is pushed right; the screen's turn is +1 right, -1 left. */
static void test_mirror(void)
{
    static const struct {
        int mirror, invert;
        int gameDir; /* the frame's x: +1 right of centre, -1 left */
        int screen;  /* the camera's turn on screen */
    } kTable[4] = {
        {0, 0, +1, +1}, /* as the game: right turns right */
        {0, 1, -1, -1}, /* Invert X: right turns left */
        {1, 0, -1, +1}, /* Mirror: the game turns left, shown mirrored: right */
        {1, 1, +1, -1}, /* both: the game turns right, shown mirrored: left */
    };

    IcoBindings *live = ico_input_live_bindings();
    unsigned char d[32];
    IcoVirtualPad v;
    int src, i, fix;

    pad_open();
    for (src = 0; src < SRC_COUNT; src++) {
        for (i = 0; i < 4; i++) {
            for (fix = 0; fix < 2; fix++) {
                live->camera_invert_x = kTable[i].invert;
                live->camera_invert_y = 0;
                ico_input_set_mirror(kTable[i].mirror);
                ico_input_set_stick_fix(fix);
                source_pad(src, 0, &v);
                readFrame(&v, d);
                {
                    const int gameDir = d[4] > 128 ? +1 : d[4] < 127 ? -1 : 0;
                    const int screen = kTable[i].mirror ? -gameDir : gameDir;

                    if (gameDir != kTable[i].gameDir || screen != kTable[i].screen) {
                        fprintf(stderr, "  %s: mirror %d invert %d fix %d: frame rx %u\n",
                                kSrcName[src], kTable[i].mirror, kTable[i].invert, fix, d[4]);
                    }
                    CHECK(gameDir == kTable[i].gameDir);
                    CHECK(screen == kTable[i].screen);
                    /* the owner's rule: Invert X means the same on screen with
                       Mirror on and off */
                    CHECK(screen == (kTable[i].invert ? -1 : +1));
                    CHECK(d[5] == 128);
                    /* full deflection where the source gives it */
                    if (src != SRC_MOUSE) {
                        CHECK(d[4] == (gameDir > 0 ? 255 : 0));
                    }
                }
            }
        }
        /* Invert Y: pushed down, read up with Mirror on or off; Invert X does
           not touch y, Invert Y not x */
        for (int mirror = 0; mirror < 2; mirror++) {
            for (int invy = 0; invy < 2; invy++) {
                live->camera_invert_y = invy;
                live->camera_invert_x = !invy;
                ico_input_set_mirror(mirror);
                ico_input_set_stick_fix(0);
                source_pad(src, 1, &v);
                readFrame(&v, d);
                CHECK(invy ? d[5] < 127 : d[5] > 128);
                CHECK(d[4] == 128);
            }
        }
    }
    live->camera_invert_x = live->camera_invert_y = 0;
    ico_input_set_mirror(0);
    ico_input_set_stick_fix(0);
}

/* the pad as the game reads it, with the options off and on */
static void readPad(int invert, const IcoInputRaw *r, unsigned char d[32])
{
    IcoBindings t;
    IcoVirtualPad v;

    ico_bindings_defaults(&t);
    t.mouse_camera = 0;
    ico_input_live_bindings()->camera_invert_x = invert;
    ico_input_live_bindings()->camera_invert_y = invert;
    ico_bindings_step(&t, r, &v);
    readFrame(&v, d);
}

static void test_readers(void)
{
    unsigned char off[32], on[32], ana[2];
    IcoInputRaw r;
    unsigned long undone;

    pad_open();
    blank(&r);
    r.axis[0] = 1.0f; /* the left stick right: a menu's Right */
    r.axis[2] = 0.8f;
    r.axis[3] = -0.6f;
    r.gp[ICO_GP_SOUTH] = 1.0f;
    r.gp[ICO_GP_DPDOWN] = 1.0f;

    for (int mirror = 0; mirror < 2; mirror++) {
        for (int fix = 0; fix < 2; fix++) {
            ico_input_set_mirror(mirror);
            ico_input_set_stick_fix(fix);
            readPad(0, &r, off);
            /* invert off: nothing to undo, the bytes left alone */
            ana[0] = off[4];
            ana[1] = off[5];
            undone = ico_input_stick_as_pushed_count();
            CHECK(ico_input_stick_as_pushed(ana) == 0 && ana[0] == off[4] && ana[1] == off[5]);
            CHECK(ico_input_stick_as_pushed_count() == undone);
            readPad(1, &r, on);
            /* the menus' bytes: buttons, the left stick, the menu word */
            CHECK(memcmp(on, off, 4) == 0);
            CHECK(on[6] == off[6] && on[7] == off[7]);
            CHECK(on[20] == off[20] && on[21] == off[21]);
            CHECK(ico_pad_menu_stick_x(on[6]) == ico_pad_menu_stick_x(off[6]));
            CHECK(ico_pad_menu_stick_x(on[6]) >= 236); /* Right in lt_analog2Pad */
            CHECK(memcmp(on + 8, off + 8, 24) == 0);
            /* the camera's bytes turned (the model viewer reads the same) */
            CHECK(on[4] != off[4] && on[5] != off[5]);
            CHECK((on[4] < 128) == (off[4] > 128) && (on[5] > 128) == (off[5] < 128));
            /* the idle check and L2 free movement read the length only */
            CHECK(stickByteDist(on[4]) == stickByteDist(off[4]) &&
                  stickByteDist(on[5]) == stickByteDist(off[5]));
            /* photo mode: the stick as pushed, Mirror and the fix as the
               frame had them */
            ana[0] = on[4];
            ana[1] = on[5];
            undone = ico_input_stick_as_pushed_count();
            CHECK(ico_input_stick_as_pushed(ana) == 1);
            CHECK(ana[0] == off[4] && ana[1] == off[5]);
            CHECK(ico_input_stick_as_pushed_count() == undone + 1);
            /* bytes that are not the last frame's: left alone */
            ana[0] = (unsigned char)(on[4] ^ 1);
            ana[1] = on[5];
            CHECK(ico_input_stick_as_pushed(ana) == 0 && ana[0] == (unsigned char)(on[4] ^ 1));
        }
    }
    ico_input_set_mirror(0);
    ico_input_set_stick_fix(0);

    /* photo mode gets every source as pushed: the keys' stick turned in the
       frame, given back */
    {
        IcoInputRaw k;

        blank(&k);
        k.key[ICO_KEY_L] = 1;
        readPad(0, &k, off);
        readPad(1, &k, on);
        CHECK(off[4] == 255 && on[4] == 0);
        ana[0] = on[4];
        ana[1] = on[5];
        CHECK(ico_input_stick_as_pushed(ana) == 1 && ana[0] == 255);
    }

    /* Developer > Free movement: the right stick's y moves Ico (act.c
       ACTDebugMove), so y is as pushed while it is on; x still turned */
    {
        const unsigned long was = ico_input_free_move_unturned();

        readPad(0, &r, off);
        ico_opt_set_developer_mode(1);
        ico_free_movement_set(1);
        CHECK(ico_free_movement() == 1);
        readPad(1, &r, on);
        CHECK(on[5] == off[5] && on[4] != off[4]);
        CHECK(ico_input_free_move_unturned() == was + 1);
        ana[0] = on[4];
        ana[1] = on[5];
        CHECK(ico_input_stick_as_pushed(ana) == 1 && ana[0] == off[4] && ana[1] == off[5]);
        ico_free_movement_set(0);
        readPad(1, &r, on);
        CHECK(on[5] != off[5] && ico_input_free_move_unturned() == was + 1);
        ico_opt_set_developer_mode(0);
    }

    /* port 1 (the second controller) is read without the turn, and its read
       does not change port 0's record */
    {
        unsigned char d1[32];
        IcoBindings b;
        IcoVirtualPad v;

        readPad(0, &r, off);
        readPad(1, &r, on);
        ico_bindings_defaults(&b);
        ico_kb2_player2(&b, &r, NULL, &v);
        ico_input_set_vpad_for_port(1, &v);
        ico_input_set_gamepad_present(1, 1);
        CHECK(scePadSetMainMode(1, 0, 1, 3) == 1);
        CHECK(scePadRead(1, 0, d1) == 32 && d1[4] == off[4] && d1[5] == off[5]);
        ana[0] = on[4];
        ana[1] = on[5];
        CHECK(ico_input_stick_as_pushed(ana) == 1 && ana[0] == off[4]);
        ico_input_set_gamepad_present(1, 0);
    }
    ico_input_set_live(0);
    /* not live (a centred frame): nothing marked */
    {
        unsigned char d[32];

        CHECK(scePadRead(0, 0, d) == 0 && d[4] == 0x80 && d[5] == 0x80);
        ana[0] = on[4];
        ana[1] = on[5];
        CHECK(ico_input_stick_as_pushed(ana) == 0 && ana[0] == on[4]);
    }
    ico_input_live_bindings()->camera_invert_x = 0;
    ico_input_live_bindings()->camera_invert_y = 0;
}

/* touch's own UI: its buttons, its drawing and the layout editor are the
   same with the options on or off */
static void test_touch_ui(void)
{
    IcoBindings *live = ico_input_live_bindings();
    const IcoTouchLayout *l = &g_layout;
    IcoTouchDrawInfo dOff, dOn;
    IcoVirtualPad vOff, vOn;
    unsigned char fOff[32], fOn[32];

    pad_open();
    /* a look drag right: the overlay draws the finger where it is (rx > 0)
       either way; only the game's frame turns */
    memset(&vOff, 0, sizeof(vOff));
    memset(&vOn, 0, sizeof(vOn));
    live->camera_invert_x = live->camera_invert_y = 0;
    touch_drag(1.0f, 0.0f, &vOff, &dOff);
    readFrame(&vOff, fOff);
    live->camera_invert_x = live->camera_invert_y = 1;
    touch_drag(1.0f, 0.0f, &vOn, &dOn);
    readFrame(&vOn, fOn);
    CHECK(memcmp(&dOff, &dOn, sizeof(dOn)) == 0 && dOn.rx > 0.9f && dOn.lookActive);
    CHECK(fOff[4] == 255 && fOn[4] == 0);
    /* a tap on Cross: the same buttons and menu word with the options on */
    {
        const IcoTouchRect *c = &l->button[ICO_TOUCH_B_CROSS].rect;
        IcoTouchState t;
        IcoVirtualPad v;
        int inv;

        for (inv = 0; inv < 2; inv++) {
            unsigned char *f = inv ? fOn : fOff;

            live->camera_invert_x = live->camera_invert_y = inv;
            memset(&t, 0, sizeof(t));
            memset(&v, 0, sizeof(v));
            ico_touch_reset(&t, 1);
            ico_touch_event(&t, 3, (c->x + 0.5f * c->w) / (float)l->outW,
                            (c->y + 0.5f * c->h) / (float)l->outH, ICO_TOUCH_DOWN, 2);
            CHECK(ico_touch_update(&t, l, ICO_TOUCH_MODE_ALWAYS, 0, &v, 3) == 1);
            CHECK((v.buttons & ICO_PAD_CROSS) != 0 && v.rx == 0.0f && v.ry == 0.0f);
            CHECK(ico_touch_pressed_pad(&t, l) == ICO_PAD_CROSS);
            readFrame(&v, f);
        }
        CHECK(memcmp(fOff, fOn, 32) == 0);
    }
    /* the layout editor: the device layer steps touch with mode Off while
       editing (input_sdl.c), so a drag merges nothing with the options on */
    {
        IcoTouchState t;
        IcoVirtualPad v;

        memset(&t, 0, sizeof(t));
        memset(&v, 0, sizeof(v));
        ico_touch_reset(&t, 1);
        ico_touch_event(&t, 7, g_lookX / (float)l->outW, g_lookY / (float)l->outH, ICO_TOUCH_DOWN,
                        2);
        ico_touch_event(&t, 7, (g_lookX + l->lookR) / (float)l->outW, g_lookY / (float)l->outH,
                        ICO_TOUCH_MOVE, 3);
        CHECK(ico_touch_update(&t, l, ICO_TOUCH_MODE_OFF, 0, &v, 4) == 0);
        CHECK(v.rx == 0.0f && v.ry == 0.0f && v.buttons == 0);
    }
    live->camera_invert_x = live->camera_invert_y = 0;
    ico_input_set_live(0);
}

/* the pad recording and its replay (input_record.h, pad_script.h), with each
   invert key on: the recording holds port 0's frame after the turn (the read
   the game took), and the replay hands those bytes back untouched (a
   script's frame is never turned again, nor undone for photo mode), with
   the keys still on */
static void test_record_replay(void)
{
    static const char kRec[] = "pad_invert_record.txt";
    static const float kStick[][2] = {
        {0.9f, -0.6f}, {0.9f, -0.6f}, {-0.4f, 0.8f}, {0.0f, -1.0f}, {1.0f, 0.0f},
        {-1.0f, 1.0f}, {0.3f, 0.3f},  {0.3f, 0.3f},  {0.0f, 0.0f},  {-0.7f, -0.2f},
    };

    enum { TICKS = (int)(sizeof(kStick) / sizeof(kStick[0])) };

    IcoBindings *live = ico_input_live_bindings();
    int keys;

    for (keys = 1; keys <= 3; keys++) { /* X only, Y only, both */
        IcoPadFrame pushed[TICKS], turned[TICKS], got;
        unsigned char d[32], ana[2];
        int t, differs = 0;

        pad_open();
        live->camera_invert_x = (keys & 1) != 0;
        live->camera_invert_y = (keys & 2) != 0;
        CHECK(ico_input_record_open(kRec, "# pad_invert_test\n") == 0);
        for (t = 0; t < TICKS; t++) {
            IcoVirtualPad v, n;

            memset(&v, 0, sizeof(v));
            v.lx = 0.5f;
            v.rx = kStick[t][0];
            v.ry = kStick[t][1];
            v.buttons = (t & 1) ? ICO_PAD_R2 : 0u;
            n = v;
            if (keys & 1) {
                n.rx = -n.rx;
            }
            if (keys & 2) {
                n.ry = -n.ry;
            }
            ico_input_vpad_to_frame(&v, 0, 0, &pushed[t]);
            ico_input_vpad_to_frame(&n, 0, 0, &turned[t]);
            differs += pushed[t].rx != turned[t].rx || pushed[t].ry != turned[t].ry;
            ico_pad_script_set_tick((unsigned int)t);
            ico_input_set_vpad(&v);
            CHECK(scePadRead(0, 0, d) == 32);
            /* the live read is turned */
            CHECK(d[4] == turned[t].rx && d[5] == turned[t].ry && d[6] == turned[t].lx);
            ico_pad_script_set_tick((unsigned int)t + 1); /* Main's tick is done */
            ico_input_record_poll((unsigned int)t + 1);
        }
        ico_input_record_close();
        CHECK(differs >= 6); /* the session turns something on most ticks */

        /* the recorded frames are the turned ones */
        CHECK(ico_pad_script_load(kRec) == 0 && ico_pad_script_active());
        for (t = 0; t < TICKS; t++) {
            ico_pad_script_frame_at((unsigned int)t, &got);
            CHECK(got.rx == turned[t].rx && got.ry == turned[t].ry && got.lx == turned[t].lx &&
                  got.buttons == turned[t].buttons);
        }

        /* the replay, the keys still on and the pad host live: the bytes are
           the recording's, not turned a second time (which would give the
           pushed stick back), and photo mode is handed them as they are */
        CHECK(live->camera_invert_x == ((keys & 1) != 0) &&
              live->camera_invert_y == ((keys & 2) != 0));
        for (t = 0; t < TICKS; t++) {
            IcoVirtualPad other;

            /* a live stick that is not the recording's: never read */
            memset(&other, 0, sizeof(other));
            other.rx = other.ry = 1.0f;
            ico_input_set_vpad(&other);
            ico_pad_script_set_tick((unsigned int)t);
            CHECK(scePadRead(0, 0, d) == 32);
            CHECK(d[4] == turned[t].rx && d[5] == turned[t].ry && d[6] == turned[t].lx);
            if (pushed[t].rx != turned[t].rx || pushed[t].ry != turned[t].ry) {
                CHECK(d[4] != pushed[t].rx || d[5] != pushed[t].ry);
            }
            ana[0] = d[4];
            ana[1] = d[5];
            CHECK(ico_input_stick_as_pushed(ana) == 0 && ana[0] == d[4] && ana[1] == d[5]);
        }
        ico_pad_script_clear();
        remove(kRec);
    }
    live->camera_invert_x = live->camera_invert_y = 0;
    ico_pad_script_set_tick(0);
    ico_input_set_live(0);
}

/* the SDL layer is not built here: its remap capture reads the raw axes
   (the step's input, never written by it: test_steps_never_turn), not the
   pad; its touch step merges with mode Off while the editor is open; the
   photo screen reads the stick as pushed and its mouse by its own invert */
static void test_scans(void)
{
    char *t = readFile(ICO_SOURCE_DIR "/port/input/input_sdl.c");
    const char *f = t != NULL ? strstr(t, "static void note_pad_presses(void)") : NULL;
    const char *end = f != NULL ? strstr(f, "\n}\n") : NULL;

    CHECK(f != NULL && end != NULL);
    if (f != NULL && end != NULL) {
        const char *axis = strstr(f, "source_value(&s_raw, j)");
        const char *value = strstr(t, "static float source_value(");

        CHECK(axis != NULL && axis < end);
        CHECK(value != NULL && strstr(value, "-raw->axis[d / 2] : raw->axis[d / 2]") != NULL);
        const char *note = strstr(f, "ico_input_note_pad_press(&s_bind, j);");

        CHECK(note != NULL && note < end);
    }
    CHECK(t != NULL && strstr(t, "editing ? ICO_TOUCH_MODE_OFF : mode") != NULL);
    free(t);
    t = readFile(ICO_SOURCE_DIR "/port/ui/photo_ui.c");
    CHECK(t != NULL && strstr(t, "memcpy(p.ana, pad[0].ana, sizeof(p.ana));") != NULL &&
          strstr(t, "ico_input_stick_as_pushed(p.ana);") >
              strstr(t, "memcpy(p.ana, pad[0].ana, sizeof(p.ana));"));
    CHECK(t != NULL && strstr(t, "(ico_photo_invert_y() ? mdy : -mdy)") != NULL &&
          strstr(t, "camera_invert") == NULL);
    free(t);
}

int main(void)
{
    test_keys();
    CHECK(touch_setup());
    test_steps_never_turn();
    test_mirror();
    test_readers();
    test_touch_ui();
    test_record_replay();
    test_scans();
    if (failures != 0) {
        fprintf(stderr, "pad_invert_test: %d failure(s)\n", failures);
        return 1;
    }
    printf("pad_invert_test: ok\n");
    return 0;
}
