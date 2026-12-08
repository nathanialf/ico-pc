/* settings_kb2_test.c: Options > Controls > Keyboard for player 2 ([input]
 * keyboard_p2, port/input/kb2.c) and Remap controls' Player row with
 * Yorda's keys (settings_kb2.c), over the shared fixture
 * (settings_fixture.h), through the menu's own presses:
 * - the row: on Controls from the pause menu and the title, Off by default,
 *   with its note; Remap controls with the switch Off is Ico's page as
 *   before (no Player row, Cross first);
 * - the switch On: the Player row first (Ico), Ico's rows after it; Right
 *   on it shows Yorda's rows (the left stick's four directions, Walk,
 *   Cross, Circle, Triangle, Square, R1, Reset, Back), each "-" until bound;
 * - a capture on her Cross: the prompt asks for a key, a gamepad press and
 *   a mouse button are skipped, a key binds in her table alone (Ico's rows
 *   untouched); one key, one row of hers; Square clears a row; Reset clears
 *   her keys only; Back writes [input.kb2] and keyboard_p2, nothing else;
 * - the config read back gives the same table;
 * - the page left on Yorda's view opens again on Ico's (Right shows her);
 * - one key, one player: a key of hers captured for Ico leaves her rows
 *   with the switch On or Off (not masked from him once it is On);
 * - the shortcut rows with the Player row first: the heading one item
 *   lower in Ico's view and passed by the cursor, none in Yorda's view, a
 *   capture on Save state Ico's.
 * CPU only.  Exit 0 on success, 1 on a failure. */
#include "settings_fixture.h"
#include "input.h"
#include "settings_kb2.h"
#include "settings_remap.h" /* the remap items */

/* the remap page's slots: label and value rows */
static int s_labels[16], s_values[16];

static void remapRows(void)
{
    ui_settings_page_rows(UI_PAGE_REMAP, s_labels, NULL, s_values, 16);
}

static const char *labelAt(int slot)
{
    return lt_ext_row_text(s_labels[slot]);
}

static const char *valueAt(int slot)
{
    return lt_ext_row_text(s_values[slot]);
}

/* Controls' Remap controls row, then the remap page in front */
static int openRemap(int ctlL)
{
    lt_ext_layout(ctlL)->curItem = ui_settings_row_of(UI_PAGE_CONTROLS, UI_OPT_LINK);
    press(lt_ext_confirm_button());
    const int l = ui_settings_page_layout(UI_PAGE_REMAP);
    CHECK(settle(l, 60), "the remap page opens (%d)", current_layout_id);
    frame(0);
    remapRows();
    return l;
}

static void testRow(void)
{
    char want[96];

    for (int title = 1; title >= 0; title--) {
        const int mainL = enterMain(title);
        IcoBindings *b = ico_input_live_bindings();
        ico_input_reload_bindings(b);
        const int ctlL = openPage(mainL, 4, UI_PAGE_CONTROLS);
        const int row = ui_settings_row_of(UI_PAGE_CONTROLS, UI_OPT_KEYBOARD_P2);
        CHECK(row >= 0 && ui_settings_row_shown(row), "title %d: the row is on Controls", title);
        CHECK(strcmp(lt_ext_row_text(row), ui_str(UI_STR_OPT_KEYBOARD_P2)) == 0,
              "title %d: its label (%s)", title, lt_ext_row_text(row));
        CHECK(b->keyboard_p2 == 0 &&
                  strcmp(ui_settings_value_text(UI_OPT_KEYBOARD_P2), ui_str(UI_STR_OFF)) == 0,
              "title %d: Off by default", title);
        /* its note, by string id: the other discs' runs show the menus in
           their own language */
        int noted = 0;
        for (int i = 0; i < 40; i++) {
            noted += ui_settings_page_note_str(UI_PAGE_CONTROLS, i) == UI_STR_KEYBOARD_P2_NOTE;
        }
        CHECK(noted == 1 && ui_settings_note_row_of(UI_PAGE_CONTROLS, UI_OPT_KEYBOARD_P2) >= 0,
              "title %d: its note (%d)", title, noted);
        /* the last row before the Touch screen link and Back */
        const int circle = ui_settings_row_of(UI_PAGE_CONTROLS, UI_OPT_CIRCLE_BACK);
        CHECK(circle >= 0 &&
                  (!ui_settings_row_shown(circle) || lt_ext_prop(circle)->downItem == row),
              "title %d: after Circle back", title);

        /* switch Off: Ico's page as before */
        const int remapL = openRemap(ctlL);
        CHECK(strcmp(labelAt(0), ui_str(UI_STR_BTN_CROSS)) == 0 && strstr(valueAt(0), "Space"),
              "title %d: off: Cross first (%s, %s)", title, labelAt(0), valueAt(0));
        CHECK(rowWithText(UI_PAGE_REMAP, ui_str(UI_STR_REMAP_PLAYER)) < 0,
              "title %d: off: no Player row", title);
        (void)remapL;
        press(0x10);
        CHECK(settle(ctlL, 60), "title %d: back to Controls", title);
        CHECK(ico_config_get_string("input.keyboard_p2", NULL) == NULL &&
                  ico_config_get_string("input.kb2.cross", NULL) == NULL,
              "title %d: nothing written", title);

        /* switch On: the Player row first */
        ui_settings_step(UI_OPT_KEYBOARD_P2, 1);
        CHECK(b->keyboard_p2 == 1 &&
                  strcmp(ui_settings_value_text(UI_OPT_KEYBOARD_P2), ui_str(UI_STR_ON)) == 0,
              "title %d: On", title);
        ui__kb2_set_yorda(0);
        openRemap(ctlL);
        CHECK(strcmp(labelAt(0), ui_str(UI_STR_REMAP_PLAYER)) == 0 &&
                  strcmp(valueAt(0), ui_str(UI_STR_REMAP_P_ICO)) == 0,
              "title %d: on: Player Ico first (%s, %s)", title, labelAt(0), valueAt(0));
        CHECK(strcmp(labelAt(1), ui_str(UI_STR_BTN_CROSS)) == 0,
              "title %d: on: Ico's Cross next (%s)", title, labelAt(1));
        CHECK(rowWithText(UI_PAGE_REMAP, ui_str(UI_STR_REMAP_PLAYER_NOTE)) >= 0,
              "title %d: the Player row's status line", title);
        press(LT_PAD_RIGHT);
        frame(0);
        remapRows();
        CHECK(ui__kb2_yorda() == 1 && strcmp(valueAt(0), ui_str(UI_STR_REMAP_P_YORDA)) == 0,
              "title %d: Right: Yorda's keys (%s)", title, valueAt(0));
        snprintf(want, sizeof(want), "%s %s", ui_str(UI_STR_STICK_LEFT), ui_str(UI_STR_DIR_UP));
        CHECK(strcmp(labelAt(1), want) == 0 && strcmp(valueAt(1), "-") == 0,
              "title %d: her first row (%s, %s)", title, labelAt(1), valueAt(1));
        CHECK(strcmp(labelAt(5), ui_str(UI_STR_REMAP_WALK)) == 0 &&
                  strcmp(labelAt(6), ui_str(UI_STR_BTN_CROSS)) == 0 &&
                  strcmp(labelAt(7), ui_str(UI_STR_BTN_CIRCLE)) == 0,
              "title %d: Walk, Cross, Circle (%s, %s, %s)", title, labelAt(5), labelAt(6),
              labelAt(7));
        press(LT_PAD_LEFT);
        frame(0);
        CHECK(ui__kb2_yorda() == 0, "title %d: Left: Ico's again", title);
        press(LT_PAD_RIGHT);
        frame(0);
        press(0x10);
        CHECK(settle(ctlL, 60), "title %d: back", title);
        ui_settings_step(UI_OPT_KEYBOARD_P2, 1);
        CHECK(b->keyboard_p2 == 0, "title %d: Off again", title);
        /* the page left on Yorda's view, the switch Off and On again: the
           page opens on Ico's view, so Right shows Yorda (CONTROLS.md) */
        CHECK(ui__kb2_yorda() == 1, "title %d: left on Yorda's view", title);
        ui_settings_step(UI_OPT_KEYBOARD_P2, 1);
        openRemap(ctlL);
        CHECK(ui__kb2_yorda() == 0 && strcmp(valueAt(0), ui_str(UI_STR_REMAP_P_ICO)) == 0,
              "title %d: opened again on Ico's view (%s)", title, valueAt(0));
        press(0x10);
        CHECK(settle(ctlL, 60), "title %d: back once more", title);
        ui_settings_step(UI_OPT_KEYBOARD_P2, 1);
        CHECK(b->keyboard_p2 == 0, "title %d: Off at the end", title);
    }
}

/* One key, one player: a key of Yorda's captured for one of Ico's rows
   (the capture's own path) leaves her rows, with the switch On and with it
   Off, so it is not masked from him then or once the switch is On again. */
static void testOneKey(void)
{
    static IcoBindings t;
    UiRemapCapture c;
    unsigned char key[ICO_KEY_COUNT];

    for (int on = 1; on >= 0; on--) {
        ico_bindings_defaults(&t);
        t.keyboard_p2 = on;
        CHECK(ico_kb2_assign(&t, ICO_T_CROSS, ICO_SRC_KEY, ICO_KEY_G) == 0 &&
                  ico_kb2_assign(&t, ICO_T_LSTICK_UP, ICO_SRC_KEY, ICO_KEY_I) == 0,
              "on %d: G and I are Yorda's", on);
        ui_remap_capture_start(&c, ICO_T_CROSS);
        ico_input_note_press(ICO_SRC_KEY, ICO_KEY_G);
        CHECK(ui_remap_capture_step(&c, &t) == UI_CAPTURE_BOUND &&
                  t.kb[ICO_T_CROSS][0] == ICO_KEY_G,
              "on %d: G captured for Ico's Cross", on);
        CHECK(t.kb2[ICO_T_CROSS][0] == 0 && t.kb2[ICO_T_LSTICK_UP][0] == ICO_KEY_I,
              "on %d: G off Yorda's Cross, I still hers", on);
        /* the switch On (again): G reaches Ico, I does not */
        t.keyboard_p2 = 1;
        memset(key, 0, sizeof(key));
        key[ICO_KEY_G] = key[ICO_KEY_I] = 1;
        ico_kb2_mask(&t, key);
        CHECK(key[ICO_KEY_G] == 1 && key[ICO_KEY_I] == 0, "on %d, then On: G reaches Ico, I masked",
              on);
    }
}

static void testKeys(void)
{
    const int mainL = enterMain(0);
    IcoBindings *b = ico_input_live_bindings();
    ico_input_reload_bindings(b);
    IcoBindings ico = *b;
    const int ctlL = openPage(mainL, 4, UI_PAGE_CONTROLS);
    ui_settings_step(UI_OPT_KEYBOARD_P2, 1);
    openRemap(ctlL);
    press(LT_PAD_RIGHT); /* the Player row: Yorda's view */
    frame(0);
    remapRows();
    CHECK(strcmp(valueAt(0), ui_str(UI_STR_REMAP_P_YORDA)) == 0, "Yorda's view (%s)", valueAt(0));

    /* her Cross: the sixth of her rows */
    for (int i = 0; i < 6; i++) {
        press(0x4000);
    }
    press(lt_ext_confirm_button());
    frame(0);
    CHECK(ui_settings_capturing(), "the capture waits");
    CHECK(rowWithText(UI_PAGE_REMAP, ui_str(UI_STR_REMAP_PRESS_KEY)) >= 0, "it asks for a key");
    ico_input_note_press(ICO_SRC_PAD, ICO_GP_SOUTH);
    frame(0);
    ico_input_note_press(ICO_SRC_MOUSE, 1);
    frame(0);
    CHECK(ui_settings_capturing() && ico_kb2_count(b) == 0,
          "a gamepad press and a mouse button are skipped");
    ico_input_note_press(ICO_SRC_KEY, ICO_KEY_G);
    frame(0);
    CHECK(b->kb2[ICO_T_CROSS][0] == ICO_KEY_G && ico_kb2_count(b) == 1, "G is her Cross");
    CHECK(memcmp(b->kb, ico.kb, sizeof(b->kb)) == 0 && memcmp(b->gp, ico.gp, sizeof(b->gp)) == 0,
          "Ico's rows untouched");
    frame(0);
    frame(0);
    frame(0);
    remapRows();
    CHECK(strcmp(valueAt(6), "G") == 0, "the row shows G (%s)", valueAt(6));
    CHECK(strcmp(valueAt(7), "-") == 0, "Circle still none (%s)", valueAt(7));
    /* the same key on Circle: it leaves Cross */
    press(0x4000);
    press(lt_ext_confirm_button());
    frame(0);
    ico_input_note_press(ICO_SRC_KEY, ICO_KEY_G);
    frame(0);
    CHECK(b->kb2[ICO_T_CIRCLE][0] == ICO_KEY_G && b->kb2[ICO_T_CROSS][0] == 0, "G moved to Circle");
    frame(0);
    frame(0);
    frame(0);
    /* Square clears it */
    press(LT_PAD_SQUARE);
    CHECK(ico_kb2_count(b) == 0, "Square clears her Circle");
    /* Up to her Cross: H */
    press(0x1000);
    press(lt_ext_confirm_button());
    frame(0);
    ico_input_note_press(ICO_SRC_KEY, ICO_KEY_H);
    frame(0);
    frame(0);
    frame(0);
    frame(0);
    CHECK(b->kb2[ICO_T_CROSS][0] == ICO_KEY_H, "H on her Cross");
    press(0x10);
    CHECK(settle(ctlL, 60), "back to Controls");
    CHECK(strcmp(ico_config_get_string("input.kb2.cross", ""), "H") == 0,
          "input.kb2.cross = H written");
    CHECK(ico_config_get_bool("input.keyboard_p2", 0) == 1, "input.keyboard_p2 = true written");
    CHECK(ico_config_get_string("input.kb2.walk", NULL) == NULL &&
              ico_config_get_string("input.kb.cross", NULL) == NULL,
          "her other rows and Ico's are not written");
    IcoBindings back;
    memset(&back, 0, sizeof(back));
    ico_input_reload_bindings(&back);
    CHECK(back.keyboard_p2 == 1 && back.kb2[ICO_T_CROSS][0] == ICO_KEY_H &&
              ico_kb2_count(&back) == 1,
          "the config reads back");

    /* Reset in her view: her keys only */
    openRemap(ctlL);
    press(LT_PAD_RIGHT);
    frame(0);
    for (int i = 0; i < 1 + ICO_KB2_ROWS; i++) {
        press(0x4000);
    }
    press(lt_ext_confirm_button());
    frame(0);
    CHECK(ico_kb2_count(b) == 0 && b->keyboard_p2 == 1 && memcmp(b->kb, ico.kb, sizeof(b->kb)) == 0,
          "Reset: her keys cleared, the switch and Ico's rows kept");
    press(0x10);
    CHECK(settle(ctlL, 60), "back again");
    CHECK(strcmp(ico_config_get_string("input.kb2.cross", ""), "none") == 0,
          "the line the file had stays, as none");
    ui_settings_step(UI_OPT_KEYBOARD_P2, 1);
    ui__kb2_set_yorda(0);
    press(0x10);
    CHECK(settle(mainL, 60), "Controls: back");
    ico_input_reload_bindings(b);
}

/* The shortcut rows with the Player row first: Ico's view has the
   "Shortcuts" heading one item lower (the cursor passes it), Yorda's view
   none and no shortcut row (her keys have none: a shortcut is player 1's);
   a capture on Ico's Save state binds his table. */
static void testShortcutRows(void)
{
    const int hints = !ICO_NTSCAUG6JUN26;
    const int mainL = enterMain(0);
    IcoBindings *b = ico_input_live_bindings();
    ico_input_reload_bindings(b);
    const int ctlL = openPage(mainL, 4, UI_PAGE_CONTROLS);
    ui_settings_step(UI_OPT_KEYBOARD_P2, 1);
    ui__kb2_set_yorda(0);
    CHECK(ui__remap_heading(b, 0, hints) == 0 && ui__remap_heading(b, 24, hints) == 0 &&
              ui__remap_heading(b, 25, hints) == 1 && ui__remap_heading(b, 26, hints) == 0,
          "Ico's view: the heading after the Player row and the 24 pad rows");
    ui__kb2_set_yorda(1);
    for (int d = 0; d < 1 + ICO_KB2_ROWS + 2; d++) {
        CHECK(ui__remap_heading(b, d, hints) == 0, "Yorda's view: no heading (%d)", d);
    }
    for (int i = 0; i < ICO_KB2_ROWS; i++) {
        CHECK(ico_kb2_rows[i] == ICO_KB2_WALK || ico_kb2_rows[i] < ICO_T_SHORTCUT_FIRST,
              "her row %d is no shortcut", i);
    }
    ui__kb2_set_yorda(0);
    const int remapL = openRemap(ctlL);
    for (int i = 0; i < 25; i++) {
        press(0x4000); /* past the Player row and the 24 pad rows */
    }
    const char *cur = lt_ext_row_text(lt_ext_layout(remapL)->curItem);
    CHECK(strcmp(cur, ui_str(UI_STR_REMAP_STATE_SAVE)) == 0,
          "Ico's view: Save state after the heading (%s)", cur);
    press(lt_ext_confirm_button());
    frame(0);
    ico_input_note_press(ICO_SRC_KEY, ICO_KEY_F8);
    frame(0);
    CHECK(b->kb[ICO_T_STATE_SAVE][0] == ICO_KEY_F8 && b->kb2[ICO_T_STATE_SAVE][0] == 0,
          "F8 is Ico's Save state");
    for (int i = 0; i < UI_REMAP_COOLDOWN_TICKS + 2; i++) {
        frame(0);
    }
    press(0x10);
    CHECK(settle(ctlL, 60), "back to Controls");
    CHECK(strcmp(ico_config_get_string("input.kb.state_save", ""), "F8") == 0,
          "input.kb.state_save = F8 written");
    ui_settings_step(UI_OPT_KEYBOARD_P2, 1);
    press(0x10);
    CHECK(settle(mainL, 60), "Controls: back");
    useConfig("version = 1\n");
    ico_input_reload_bindings(b);
}

int main(int argc, char **argv)
{
    snprintf(s_dir, sizeof(s_dir), "%s", argc > 1 ? argv[1] : ".");
    setEnv("LC_ALL", NULL);
    setEnv("LANG", "en_GB.UTF-8");
    if (argc > 2) {
        /* the other discs: the row and the page on their numbers */
        CHECK(ico_region_select(argv[2]) == 0, "the %s region", argv[2]);
        testRow();
        testKeys();
        testOneKey();
        testShortcutRows();
        CHECK(ico_region_select("pal") == 0, "the European region again");
        printf("settings_kb2_test %s: %s\n", argv[2], failures ? "failed" : "ok");
        return failures ? 1 : 0;
    }
    testRow();
    testKeys();
    testOneKey();
    testShortcutRows();
    if (failures) {
        printf("settings_kb2_test: %d failure(s)\n", failures);
        return 1;
    }
    printf("settings_kb2_test: ok\n");
    return 0;
}
