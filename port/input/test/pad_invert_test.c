/*
 * port/input/test/pad_invert_test.c
 *
 * Invert camera X / Y ([input] gamepad_invert_x, gamepad_invert_y; input.h
 * IcoBindings) on the CPU, no SDL:
 * - the keys: off by default, read, written only when changed or already in
 *   the file, read back;
 * - which stick turns: the controller's right stick (analog, and the
 *   gamepad's digital right-stick binds) of player 1; not the left stick, the
 *   buttons, the menus' button word, the keys' or the mouse's camera stick,
 *   touch's look pad (a stick that wins the merge carries its own rinv), or
 *   the second controller (ico_kb2_player2);
 * - Mirror mode: the frame's right stick for the four Mirror x Invert X
 *   combinations, and what the camera does on screen (the picture mirrored
 *   turns the game's direction back): Invert X turns it the same way with
 *   Mirror on or off; Invert Y is untouched by Mirror;
 * - the readers of the pad (scePadRead's bytes): the game's camera gets the
 *   turned stick (bytes 4, 5, pad[0].ana[0], [1]; the model viewer reads the
 *   same bytes); the menus' bytes are the same with the options on or off
 *   (the buttons, the menu word, the left stick lt_analog2Pad reads through
 *   ico_pad_menu_stick_x); the idle check and L2 free movement read the
 *   stick's length only, which the turn keeps; photo mode's read through
 *   ico_input_stick_as_pushed gets the stick as pushed (Mirror kept, the
 *   stick fix kept), a script's frame and bytes of another read are left
 *   alone; Developer > Free movement, which moves Ico up and down by the
 *   stick's y, takes y as pushed while on; the remap capture reads the raw axes, which the step never
 *   writes (and a scan of input_sdl.c's capture, the SDL layer not built
 *   here).
 */
#include <libpad.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "config.h"
#include "host_config.h"
#include "ico_rows.h"
#include "input.h"
#include "options.h"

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

static void test_keys(void)
{
    IcoBindings b, back;
    char *text;

    ico_bindings_defaults(&b);
    CHECK(b.gamepad_invert_x == 0 && b.gamepad_invert_y == 0);
    CHECK(strstr(ico_bindings_default_text(), "gamepad_invert_x = false\n") != NULL &&
          strstr(ico_bindings_default_text(), "gamepad_invert_y = false\n") != NULL);
    CHECK(ico_bindings_set(&b, "gamepad_invert_x", "true") == 0 && b.gamepad_invert_x == 1);
    CHECK(ico_bindings_set(&b, "gamepad_invert_y", "true") == 0 && b.gamepad_invert_y == 1);
    CHECK(ico_bindings_set(&b, "gamepad_invert_x", "maybe") == -1 && b.gamepad_invert_x == 1);
    CHECK(ico_bindings_set(&b, "gamepad_invert_y", "false") == 0 && b.gamepad_invert_y == 0);

    /* a config without the keys: nothing written for them at the defaults */
    {
        FILE *f = fopen(kFile, "wb");

        CHECK(f != NULL);
        if (f != NULL) {
            fputs("# mine\n[input]\nmouse_invert_y = true\n", f);
            fclose(f);
        }
    }
    ico_config_reset(kFile, "");
    ico_input_reload_bindings(&b);
    CHECK(b.mouse_invert_y == 1 && b.gamepad_invert_x == 0 && b.gamepad_invert_y == 0);
    CHECK(ico_input_write_bindings(&b) == 1); /* mouse_invert_y, the line the file has */
    CHECK(ico_config_get_string("input.gamepad_invert_x", NULL) == NULL &&
          ico_config_get_string("input.gamepad_invert_y", NULL) == NULL);
    /* Invert camera X on: its line alone; read back */
    b.gamepad_invert_x = 1;
    CHECK(ico_input_write_bindings(&b) == 2);
    CHECK(ico_config_get_bool("input.gamepad_invert_x", 0) == 1 &&
          ico_config_get_string("input.gamepad_invert_y", NULL) == NULL);
    CHECK(ico_config_save() == 0);
    text = readFile(kFile);
    CHECK(text != NULL && strstr(text, "gamepad_invert_x = true") != NULL &&
          strstr(text, "gamepad_invert_y") == NULL && strstr(text, "# mine") != NULL);
    free(text);
    ico_config_reset(kFile, "");
    ico_input_reload_bindings(&back);
    CHECK(back.gamepad_invert_x == 1 && back.gamepad_invert_y == 0 && back.mouse_invert_y == 1);
    /* both, then off again: the lines the file names stay, as false */
    back.gamepad_invert_y = 1;
    CHECK(ico_input_write_bindings(&back) == 3);
    CHECK(ico_config_save() == 0);
    ico_config_reset(kFile, "");
    ico_input_reload_bindings(&b);
    CHECK(b.gamepad_invert_x == 1 && b.gamepad_invert_y == 1);
    b.gamepad_invert_x = b.gamepad_invert_y = 0;
    CHECK(ico_input_write_bindings(&b) == 3);
    CHECK(ico_config_get_bool("input.gamepad_invert_x", 1) == 0 &&
          ico_config_get_bool("input.gamepad_invert_y", 1) == 0);
    ico_config_reset(NULL, NULL);
    remove(kFile);
}

/* the controller's right stick turns, nothing else does */
static void test_sources(void)
{
    IcoBindings b, on;
    IcoInputRaw r, before;
    IcoVirtualPad off, v, v2, tv;

    ico_bindings_defaults(&b);
    b.mouse_camera = 0;
    on = b;
    on.gamepad_invert_x = on.gamepad_invert_y = 1;

    /* the analog stick: right and up; the left stick, Cross, L1 held */
    blank(&r);
    r.axis[0] = -1.0f;
    r.axis[1] = 0.5f;
    r.axis[2] = 1.0f;
    r.axis[3] = -1.0f;
    r.gp[ICO_GP_SOUTH] = 1.0f;
    r.gp[ICO_GP_LSHOULDER] = 1.0f;
    before = r;
    ico_bindings_step(&b, &r, &off);
    ico_bindings_step(&on, &r, &v);
    CHECK(memcmp(&r, &before, sizeof(r)) == 0); /* the raw axes the remap capture reads */
    CHECK(off.rx > 0.7f && off.ry < -0.7f && off.rinv == 0);
    CHECK(v.rx == -off.rx && v.ry == -off.ry);
    CHECK(v.rinv == (ICO_VPAD_RINV_X | ICO_VPAD_RINV_Y));
    CHECK(v.lx == off.lx && v.ly == off.ly && v.buttons == off.buttons &&
          v.menu_buttons == off.menu_buttons);
    CHECK(off.buttons == (ICO_PAD_CROSS | ICO_PAD_L1));
    /* X alone, Y alone */
    on.gamepad_invert_y = 0;
    ico_bindings_step(&on, &r, &v);
    CHECK(v.rx == -off.rx && v.ry == off.ry && v.rinv == ICO_VPAD_RINV_X);
    on.gamepad_invert_x = 0;
    on.gamepad_invert_y = 1;
    ico_bindings_step(&on, &r, &v);
    CHECK(v.rx == off.rx && v.ry == -off.ry && v.rinv == ICO_VPAD_RINV_Y);
    on.gamepad_invert_x = 1;

    /* the gamepad's digital right-stick binds (a d-pad direction given to
       the right stick under Remap controls) turn as the analog stick */
    blank(&r);
    on.gp[ICO_T_RSTICK_RIGHT][0] = ICO_GP_DPRIGHT;
    on.gp[ICO_T_RIGHT][0] = 0;
    r.gp[ICO_GP_DPRIGHT] = 1.0f;
    ico_bindings_step(&on, &r, &v);
    CHECK(v.rx == -1.0f && v.ry == 0.0f && v.rinv == (ICO_VPAD_RINV_X | ICO_VPAD_RINV_Y));
    on.gp[ICO_T_RSTICK_RIGHT][0] = 0;
    on.gp[ICO_T_RIGHT][0] = ICO_GP_DPRIGHT;

    /* the keys' camera stick (L: right) is not the controller's */
    blank(&r);
    r.key[ICO_KEY_L] = 1;
    ico_bindings_step(&on, &r, &v);
    CHECK(v.rx == 1.0f && v.ry == 0.0f && v.rinv == 0);
    /* the keys' stick longer than the controller's: the keys' wins, as pushed */
    r.axis[2] = 0.5f;
    ico_bindings_step(&on, &r, &v);
    CHECK(v.rx == 1.0f && v.rinv == 0);
    /* the controller's at full deflection ties and wins (ico_vpad_merge):
       turned, and marked */
    r.axis[2] = 1.0f;
    ico_bindings_step(&on, &r, &v);
    CHECK(v.rx == -1.0f && v.rinv != 0);

    /* the mouse's camera stick is not the controller's */
    {
        IcoBindings m = on;

        m.mouse_camera = 1;
        blank(&r);
        r.mouse_dx = 200.0f;
        ico_bindings_step(&m, &r, &v);
        CHECK(v.rx > 0.0f && v.ry == 0.0f && v.rinv == 0 && m.mouse_drives == 1);
    }

    /* touch's look pad merges after the step (touch.c ico_touch_update): a
       longer touch stick wins with no turn; a shorter one leaves the
       controller's turned stick and its mark */
    blank(&r);
    r.axis[2] = 0.6f;
    ico_bindings_step(&on, &r, &v);
    CHECK(v.rx < 0.0f && v.rinv != 0);
    memset(&tv, 0, sizeof(tv));
    tv.rx = 1.0f;
    v2 = v;
    ico_vpad_merge(&v2, &tv);
    CHECK(v2.rx == 1.0f && v2.rinv == 0);
    tv.rx = 0.1f;
    v2 = v;
    ico_vpad_merge(&v2, &tv);
    CHECK(v2.rx == v.rx && v2.rinv == v.rinv);

    /* the second controller (player 2, Yorda in two-player mode) as pushed */
    blank(&r);
    r.axis[2] = 1.0f;
    r.axis[3] = 1.0f;
    ico_kb2_player2(&on, &r, NULL, &v2);
    ico_kb2_player2(&b, &r, NULL, &off);
    CHECK(memcmp(&v2, &off, sizeof(v2)) == 0 && v2.rx > 0.0f && v2.ry > 0.0f && v2.rinv == 0);
    /* and its options were not changed by the step (player 1's table) */
    CHECK(on.gamepad_invert_x == 1 && on.gamepad_invert_y == 1);
}

/* Mirror x Invert X: the frame's right stick x (what the game's camera
   turns by) and the turn on screen (Mirror shows the game's picture
   mirrored, so the game's left is the screen's right). The stick is pushed
   right; the screen's turn is +1 right, -1 left. */
static void test_mirror(void)
{
    static const struct {
        int mirror, invert;
        unsigned char frameRx; /* the byte the game's camera reads */
        int screen;            /* the camera's turn on screen */
    } kTable[4] = {
        {0, 0, 255, +1}, /* as the game: right turns right */
        {0, 1, 0, -1},   /* Invert X: right turns left */
        {1, 0, 0, +1},   /* Mirror: the game turns left, shown mirrored: right */
        {1, 1, 255, -1}, /* both: the game turns right, shown mirrored: left */
    };

    IcoBindings b;
    IcoInputRaw r;
    IcoVirtualPad v;
    IcoPadFrame f;
    int i;

    for (i = 0; i < 4; i++) {
        ico_bindings_defaults(&b);
        b.gamepad_invert_x = kTable[i].invert;
        blank(&r);
        r.axis[2] = 1.0f;
        ico_bindings_step(&b, &r, &v);
        for (int fix = 0; fix < 2; fix++) {
            ico_input_vpad_to_frame(&v, fix, kTable[i].mirror, &f);
            const int gameDir = f.rx > 128 ? +1 : f.rx < 127 ? -1 : 0;
            const int screen = kTable[i].mirror ? -gameDir : gameDir;
            CHECK(f.rx == kTable[i].frameRx);
            CHECK(screen == kTable[i].screen);
            /* the owner's rule: Invert X means the same on screen with Mirror
               on and off */
            CHECK(screen == (kTable[i].invert ? -1 : +1));
            CHECK(f.ry == 128);
        }
    }
    /* Invert Y: pushed down, read up with Mirror on or off; Invert X does
       not touch y, Invert Y not x */
    for (int mirror = 0; mirror < 2; mirror++) {
        for (int invy = 0; invy < 2; invy++) {
            ico_bindings_defaults(&b);
            b.gamepad_invert_y = invy;
            b.gamepad_invert_x = !invy;
            blank(&r);
            r.axis[3] = 1.0f;
            ico_bindings_step(&b, &r, &v);
            ico_input_vpad_to_frame(&v, 0, mirror, &f);
            CHECK(f.ry == (invy ? 0 : 255));
            CHECK(f.rx == 128);
        }
    }
}

/* the pad as the game reads it, with the options off and on */
static void readPad(const IcoBindings *b, const IcoInputRaw *r, unsigned char d[32])
{
    IcoBindings t = *b;
    IcoVirtualPad v;

    ico_bindings_step(&t, r, &v);
    ico_input_set_vpad(&v);
    memset(d, 0xEE, 32);
    CHECK(scePadRead(0, 0, d) == 32);
}

static void test_readers(void)
{
    unsigned char dma[256], off[32], on[32], ana[2];
    IcoBindings b, inv;
    IcoInputRaw r;
    unsigned long undone;

    ico_pad_script_clear();
    ico_input_set_live(1);
    ico_input_set_stick_fix(0);
    ico_input_set_mirror(0);
    CHECK(scePadInit(0) == 1 && scePadPortOpen(0, 0, dma) == 1);
    CHECK(scePadSetMainMode(0, 0, 1, 3) == 1);
    CHECK(scePadInfoMode(0, 0, 1, 0) == 7); /* analog: the sticks' bytes are sent */

    ico_bindings_defaults(&b);
    b.mouse_camera = 0;
    inv = b;
    inv.gamepad_invert_x = inv.gamepad_invert_y = 1;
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
            readPad(&b, &r, off);
            /* invert off: nothing to undo, the bytes left alone */
            ana[0] = off[4];
            ana[1] = off[5];
            undone = ico_input_stick_as_pushed_count();
            CHECK(ico_input_stick_as_pushed(ana) == 0 && ana[0] == off[4] && ana[1] == off[5]);
            CHECK(ico_input_stick_as_pushed_count() == undone);
            readPad(&inv, &r, on);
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

    /* Developer > Free movement: the right stick's y moves Ico (act.c
       ACTDebugMove), so y is as pushed while it is on; x still turned */
    {
        const unsigned long was = ico_input_free_move_unturned();

        readPad(&b, &r, off);
        ico_opt_set_developer_mode(1);
        ico_free_movement_set(1);
        CHECK(ico_free_movement() == 1);
        readPad(&inv, &r, on);
        CHECK(on[5] == off[5] && on[4] != off[4]);
        CHECK(ico_input_free_move_unturned() == was + 1);
        ana[0] = on[4];
        ana[1] = on[5];
        CHECK(ico_input_stick_as_pushed(ana) == 1 && ana[0] == off[4] && ana[1] == off[5]);
        ico_free_movement_set(0);
        readPad(&inv, &r, on);
        CHECK(on[5] != off[5] && ico_input_free_move_unturned() == was + 1);
        ico_opt_set_developer_mode(0);
    }

    /* the keys' stick won: no mark, nothing undone */
    {
        IcoInputRaw k = r;

        k.axis[2] = k.axis[3] = 0.0f;
        k.key[ICO_KEY_L] = 1;
        readPad(&inv, &k, on);
        CHECK(on[4] == 255);
        ana[0] = on[4];
        ana[1] = on[5];
        CHECK(ico_input_stick_as_pushed(ana) == 0 && ana[0] == 255);
    }
    /* port 1 (the second controller) is read without the turn, and its read
       does not change port 0's record */
    {
        unsigned char d1[32];
        IcoVirtualPad v;
        IcoInputRaw p = r;

        readPad(&b, &r, off);
        readPad(&inv, &r, on);
        ico_kb2_player2(&inv, &p, NULL, &v);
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
}

/* the SDL layer is not built here: its remap capture reads the raw axes
   (the step's input, never written by it: test_sources), not the pad */
static void test_capture_scan(void)
{
    char *t = readFile(ICO_SOURCE_DIR "/port/input/input_sdl.c");
    const char *f = t != NULL ? strstr(t, "static void note_pad_presses(void)") : NULL;
    const char *end = f != NULL ? strstr(f, "\n}\n") : NULL;

    CHECK(f != NULL && end != NULL);
    if (f != NULL && end != NULL) {
        const char *axis = strstr(f, "s_raw.axis[a]");

        CHECK(axis != NULL && axis < end);
        CHECK(strstr(f, "ico_input_note_press(ICO_SRC_PAD") < end);
    }
    free(t);
    t = readFile(ICO_SOURCE_DIR "/port/ui/photo_ui.c");
    CHECK(t != NULL && strstr(t, "memcpy(p.ana, pad[0].ana, sizeof(p.ana));") != NULL &&
          strstr(t, "ico_input_stick_as_pushed(p.ana);") >
              strstr(t, "memcpy(p.ana, pad[0].ana, sizeof(p.ana));"));
    free(t);
}

int main(void)
{
    test_keys();
    test_sources();
    test_mirror();
    test_readers();
    test_capture_scan();
    if (failures != 0) {
        fprintf(stderr, "pad_invert_test: %d failure(s)\n", failures);
        return 1;
    }
    printf("pad_invert_test: ok\n");
    return 0;
}
