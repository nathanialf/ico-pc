/* settings_invert_test.c: Options > Controls > Invert camera left/right and
 * Invert camera up/down ([input] camera_invert_x, camera_invert_y;
 * port/input/pad_host.c), the one camera inversion per axis, over the
 * shared fixture (settings_fixture.h):
 * - the rows: on Controls from the title and the pause menu, on a phone
 *   too (touch's look pad follows them, with or without a controller),
 *   right after Stick fix, Off by default, each with its note; no Invert
 *   mouse up/down row (Mouse camera, then Mouse sensitivity); a step flips
 *   the live table, the save writes the key stepped and only it, the config
 *   read back gives the same; a v0.12.0 config's mouse_invert_y = true
 *   shows Invert camera up/down On;
 * - the menus: with both On and the controller's right stick held, the
 *   Settings menu's cursor moves only by the presses (the stick turned is
 *   the camera's, not a menu's);
 * - photo mode (European run): the controller's right stick held right and
 *   up, read the way the game reads the pad (scePadRead's bytes 4 and 5 in
 *   pad[0].ana[0], [1]), turns the free camera right and up with Invert
 *   camera On as with it Off; photo mode's own Invert up/down ([photo]
 *   invert_y) alone turns it down (the two never stack).
 * CPU only.  Exit 0 on success, 1 on a failure. */
#include "settings_fixture.h"
#include <libpad.h>

static const UiSettingsOpt kRows[2] = {UI_OPT_CAMERA_INVERT_X, UI_OPT_CAMERA_INVERT_Y};
static const UiStrId kLabels[2] = {UI_STR_OPT_CAMERA_INVERT_X, UI_STR_OPT_CAMERA_INVERT_Y};

/* the value box of opt's row on Controls, -1 without one */
static int valueRowOf(UiSettingsPage page, UiSettingsOpt opt)
{
    int opts[32], values[32];
    const int n = ui_settings_page_rows(page, NULL, opts, values, 32);
    for (int i = 0; i < n; i++) {
        if (opts[i] == (int)opt) {
            return values[i];
        }
    }
    return -1;
}

static void testRows(void)
{
    char p[1100];

    for (int android = 0; android < 2; android++) {
        ico_video_set_android(android);
        for (int title = 1; title >= 0; title--) {
            useConfig("version = 1\n");
            IcoBindings *b = ico_input_live_bindings();
            ico_input_reload_bindings(b);
            const int mainL = enterMain(title);
            const int ctlL = openPage(mainL, 4, UI_PAGE_CONTROLS);
            for (int k = 0; k < 2; k++) {
                const int row = ui_settings_row_of(UI_PAGE_CONTROLS, kRows[k]);
                CHECK(row >= 0 && ui_settings_row_shown(row), "android %d, title %d: row %d shown",
                      android, title, k);
                CHECK(row >= 0 && strcmp(lt_ext_row_text(row), ui_str(kLabels[k])) == 0,
                      "android %d, title %d: row %d's label (%s)", android, title, k,
                      row >= 0 ? lt_ext_row_text(row) : "");
                CHECK(strcmp(ui_settings_value_text(kRows[k]), ui_str(UI_STR_OFF)) == 0,
                      "android %d, title %d: row %d Off by default", android, title, k);
                CHECK(ui_settings_note_row_of(UI_PAGE_CONTROLS, kRows[k]) >= 0,
                      "android %d, title %d: row %d has its note", android, title, k);
            }
            /* the note by string id (the other discs' runs show their own
               language): one under each row */
            int noted = 0;
            for (int i = 0; i < 40; i++) {
                noted +=
                    ui_settings_page_note_str(UI_PAGE_CONTROLS, i) == UI_STR_CAMERA_INVERT_NOTE;
            }
            CHECK(noted == 2, "android %d, title %d: the note twice (%d)", android, title, noted);
            /* Stick fix, Invert camera left/right, Invert camera up/down */
            const int sf = ui_settings_row_of(UI_PAGE_CONTROLS, UI_OPT_STICK_FIX);
            const int x = ui_settings_row_of(UI_PAGE_CONTROLS, UI_OPT_CAMERA_INVERT_X);
            const int y = ui_settings_row_of(UI_PAGE_CONTROLS, UI_OPT_CAMERA_INVERT_Y);
            CHECK(sf >= 0 && x >= 0 && y >= 0 && lt_ext_prop(sf)->downItem == x &&
                      lt_ext_prop(x)->downItem == y && lt_ext_prop(y)->upItem == x,
                  "android %d, title %d: after Stick fix", android, title);
            /* no mouse inversion row: the mouse rows (not on a phone) are
               Mouse camera, Mouse sensitivity, then the speed */
            if (!android) {
                const int mc = ui_settings_row_of(UI_PAGE_CONTROLS, UI_OPT_MOUSE_CAMERA);
                const int ms = ui_settings_row_of(UI_PAGE_CONTROLS, UI_OPT_MOUSE_SENS);
                CHECK(mc >= 0 && lt_ext_prop(y)->downItem == mc &&
                          lt_ext_prop(mc)->downItem == ms &&
                          lt_ext_prop(ms)->downItem ==
                              ui_settings_row_of(UI_PAGE_CONTROLS, UI_OPT_MOUSE_SPEED),
                      "title %d: Mouse camera, Mouse sensitivity, Mouse camera speed", title);
            }

            /* Right on Invert camera left/right: On at once, the other Off */
            lt_ext_layout(ctlL)->curItem = x;
            press(LT_PAD_RIGHT);
            CHECK(b->camera_invert_x == 1 && b->camera_invert_y == 0 &&
                      strcmp(ui_settings_value_text(UI_OPT_CAMERA_INVERT_X), ui_str(UI_STR_ON)) ==
                          0,
                  "android %d, title %d: Right: left/right On", android, title);
            /* the value boxes are there (the row steps), and Keyboard for
               player 2's, the row before them added after the steppable
               range, steps too */
            CHECK(valueRowOf(UI_PAGE_CONTROLS, UI_OPT_CAMERA_INVERT_X) >= 0 &&
                      valueRowOf(UI_PAGE_CONTROLS, UI_OPT_CAMERA_INVERT_Y) >= 0 &&
                      valueRowOf(UI_PAGE_CONTROLS, UI_OPT_KEYBOARD_P2) >= 0,
                  "android %d, title %d: the value boxes", android, title);
            lt_ext_layout(ctlL)->curItem = ui_settings_row_of(UI_PAGE_CONTROLS, UI_OPT_KEYBOARD_P2);
            press(LT_PAD_RIGHT);
            CHECK(b->keyboard_p2 == 1, "android %d, title %d: Right: Keyboard for player 2 On",
                  android, title);
            press(LT_PAD_LEFT);
            CHECK(b->keyboard_p2 == 0, "android %d, title %d: Left: Off again", android, title);
            press(LT_PAD_TRIANGLE);
            CHECK(settle(mainL, 60), "android %d, title %d: Controls: back", android, title);
            path(p, sizeof(p), "settings_test.toml");
            IcoToml *t = ico_toml_load(p);
            CHECK(t != NULL && ico_toml_get_bool(t, "input.camera_invert_x", 0) == 1 &&
                      ico_toml_get(t, "input.camera_invert_y") == NULL,
                  "android %d, title %d: saved camera_invert_x = true alone", android, title);
            if (t) {
                ico_toml_free(t);
            }
            ico_input_reload_bindings(b);
            CHECK(b->camera_invert_x == 1 && b->camera_invert_y == 0,
                  "android %d, title %d: read back", android, title);
            /* up/down by the step; both back Off */
            ui_settings_step(UI_OPT_CAMERA_INVERT_Y, -1);
            CHECK(b->camera_invert_y == 1, "android %d, title %d: up/down On", android, title);
            ui_settings_step(UI_OPT_CAMERA_INVERT_Y, 1);
            ui_settings_step(UI_OPT_CAMERA_INVERT_X, 1);
            CHECK(b->camera_invert_x == 0 && b->camera_invert_y == 0,
                  "android %d, title %d: both Off again", android, title);
            CHECK(ui_settings_save() == 0, "save");
        }
    }
    /* a v0.12.0 config with Invert mouse up/down on: the row shows On, and
       a save without a change writes nothing for it */
    for (int android = 0; android < 2; android++) {
        ico_video_set_android(android);
        useConfig("version = 1\n[input]\nmouse_invert_y = true\n");
        IcoBindings *b = ico_input_live_bindings();
        ico_input_reload_bindings(b);
        CHECK(b->camera_invert_y == 1 && b->camera_invert_x == 0 &&
                  strcmp(ui_settings_value_text(UI_OPT_CAMERA_INVERT_Y), ui_str(UI_STR_ON)) == 0,
              "android %d: mouse_invert_y = true shows Invert camera up/down On", android);
        CHECK(ui_settings_save() == 0, "save");
        path(p, sizeof(p), "settings_test.toml");
        IcoToml *t = ico_toml_load(p);
        CHECK(t != NULL && ico_toml_get(t, "input.camera_invert_y") == NULL &&
                  ico_toml_get_bool(t, "input.mouse_invert_y", 0) == 1,
              "android %d: the old line kept, no new one", android);
        if (t) {
            ico_toml_free(t);
        }
    }
    ico_video_set_android(0);
}

/* the live pad: player 1's controller with its right stick at (rx, ry), as
   input_sdl.c steps it, handed to pad_host.c; scePadRead's right stick
   bytes in pad[0].ana[0], [1] as the game's keyInput.c copies them */
static void padRead(float rx, float ry)
{
    IcoInputRaw r;
    IcoVirtualPad v;
    unsigned char d[32];

    memset(&r, 0, sizeof(r));
    r.gamepads = 1;
    r.axis[2] = rx;
    r.axis[3] = ry;
    r.dt = 1.0f / 60.0f;
    ico_bindings_step(ico_input_live_bindings(), &r, &v);
    ico_input_set_vpad(&v);
    memset(d, 0, sizeof(d));
    CHECK(scePadRead(0, 0, d) == 32, "the pad read");
    pad[0].ana[0] = d[4];
    pad[0].ana[1] = d[5];
}

static void openPadForGame(void)
{
    static unsigned char dma[256];

    ico_pad_script_clear();
    ico_input_set_live(1);
    ico_input_set_mirror(0);
    ico_input_set_stick_fix(0);
    CHECK(scePadInit(0) == 1 && scePadPortOpen(0, 0, dma) == 1, "the pad");
    CHECK(scePadSetMainMode(0, 0, 1, 3) == 1 && scePadInfoMode(0, 0, 1, 0) == 7, "analog");
}

/* with both On and the right stick held, the menus move by the presses */
static void testMenus(void)
{
    useConfig("version = 1\n[input]\ncamera_invert_x = true\ncamera_invert_y = true\n");
    IcoBindings *b = ico_input_live_bindings();
    ico_input_reload_bindings(b);
    CHECK(b->camera_invert_x == 1 && b->camera_invert_y == 1, "both On from the config");
    openPadForGame();
    const int mainL = enterMain(0);
    const int ctlL = openPage(mainL, 4, UI_PAGE_CONTROLS);
    const int sf = ui_settings_row_of(UI_PAGE_CONTROLS, UI_OPT_STICK_FIX);
    lt_ext_layout(ctlL)->curItem = sf;
    padRead(1.0f, -1.0f);
    CHECK(pad[0].ana[0] < 64 && pad[0].ana[1] > 192, "the camera's bytes turned (%d, %d)",
          pad[0].ana[0], pad[0].ana[1]);
    for (int i = 0; i < 10; i++) {
        frame(0);
    }
    CHECK(lt_ext_layout(ctlL)->curItem == sf && current_layout_id == ctlL,
          "the right stick moves no menu (%d)", lt_ext_layout(ctlL)->curItem);
    press(LT_PAD_DOWN);
    CHECK(lt_ext_layout(ctlL)->curItem ==
              ui_settings_row_of(UI_PAGE_CONTROLS, UI_OPT_CAMERA_INVERT_X),
          "Down: the next row");
    padRead(0.0f, 0.0f);
    pad[0].ana[0] = pad[0].ana[1] = 128;
    press(LT_PAD_TRIANGLE);
    CHECK(settle(mainL, 60), "Controls: back");
    ico_input_set_live(0);
}

/* photo mode's free camera after `ticks` with the right stick at (rx, ry):
   its yaw and pitch */
static void photoLook(const char *config, float rx, float ry, float *fyaw, float *fpitch)
{
    useConfig(config);
    ico_input_reload_bindings(ico_input_live_bindings());
    fakeTables();
    lt_ext_reset();
    ui_settings_reset();
    ico_photo_reset();
    memset(pad, 0, sizeof(pad));
    pad[0].ana[0] = pad[0].ana[1] = pad[0].ana[2] = pad[0].ana[3] = 128;
    gFlagGameClear = 0;
    stage_no = 11; /* a stage runs: the pause menu's Photo mode row */
    init_layout_texture(2);
    settle(54, 4);
    lt_switch_layout(57);
    CHECK(settle(57, 40), "the pause menu");
    frame(0);
    const int ph = ui_settings_photo_row(), pl = ui_photo_layout();
    texLayout[57].curItem = ph;
    press(0x40);
    CHECK(settle(pl, 60) && ico_photo_active() && ico_photo_mode() == ICO_PHOTO_CAM_FREE,
          "photo mode, the free camera (%d)", current_layout_id);
    openPadForGame();
    padRead(rx, ry);
    for (int i = 0; i < 25; i++) {
        frame(0);
    }
    IcoPhotoState st;
    ico_photo_get(&st);
    *fyaw = st.fyaw;
    *fpitch = st.fpitch;
    padRead(0.0f, 0.0f);
    pad[0].ana[0] = pad[0].ana[1] = 128;
    press(0x10);
    CHECK(settle(57, 60) && !ico_photo_active(), "Triangle: the pause menu again");
    ico_input_set_live(0);
    stage_no = 0;
}

static void testPhoto(void)
{
    float yaw0, pitch0, yaw1, pitch1, yaw2, pitch2;
    const unsigned long undone = ico_input_stick_as_pushed_count();

    photoLook("version = 1\n", 1.0f, -1.0f, &yaw0, &pitch0);
    CHECK(yaw0 > 0.5f && pitch0 > 0.05f, "off: right and up look right and up (%.3f, %.3f)",
          (double)yaw0, (double)pitch0);
    CHECK(ico_input_stick_as_pushed_count() == undone, "off: nothing undone");
    photoLook("version = 1\n[input]\ncamera_invert_x = true\ncamera_invert_y = true\n", 1.0f, -1.0f,
              &yaw1, &pitch1);
    CHECK(yaw1 == yaw0 && pitch1 == pitch0,
          "Invert camera On: photo mode as pushed (%.3f, %.3f; off %.3f, %.3f)", (double)yaw1,
          (double)pitch1, (double)yaw0, (double)pitch0);
    CHECK(ico_input_stick_as_pushed_count() > undone, "the reads undone");
    /* photo mode's own [photo] invert_y alone: down, not up again */
    photoLook("version = 1\n[photo]\ninvert_y = true\n[input]\ncamera_invert_x = true\n"
              "camera_invert_y = true\n",
              1.0f, -1.0f, &yaw2, &pitch2);
    CHECK(yaw2 == yaw0 && pitch2 < -0.05f,
          "photo's own Invert up/down alone: right, down (%.3f, %.3f)", (double)yaw2,
          (double)pitch2);
}

int main(int argc, char **argv)
{
    snprintf(s_dir, sizeof(s_dir), "%s", argc > 1 ? argv[1] : ".");
    setEnv("LC_ALL", NULL);
    setEnv("LANG", "en_GB.UTF-8");
    if (argc > 2) {
        /* the other discs: the rows and the menus on their numbers */
        CHECK(ico_region_select(argv[2]) == 0, "the %s region", argv[2]);
        testRows();
        testMenus();
        CHECK(ico_region_select("pal") == 0, "the European region again");
        printf("settings_invert_test %s: %s\n", argv[2], failures ? "failed" : "ok");
        return failures ? 1 : 0;
    }
    testRows();
    testMenus();
    testPhoto();
    if (failures) {
        printf("settings_invert_test: %d failure(s)\n", failures);
        return 1;
    }
    printf("settings_invert_test: ok\n");
    return 0;
}
