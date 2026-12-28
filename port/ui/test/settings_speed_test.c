/* settings_speed_test.c: Game speed and the Fast forward shortcut in the
 * Options menu (issue 274), over the shared fixture (settings_fixture.h):
 * - Gameplay > Game speed ([gameplay] game_speed): the row, its values, its
 *   note, the save, from the title and the pause menu;
 * - what Fast forward turns on: the speed above 1x the row was left at, never
 *   one it only passed on the way (2x to 1x with Right goes by 3x and 4x);
 * - Remap controls' Shortcuts rows with Fast forward the sixth
 *   (testRemapShortcuts), on every disc: the _<slug> runs are it alone.
 * CPU only.  Exit 0 on success, 1 on a failure. */
#include "settings_fixture.h"
#include "game_speed.h"
#include "settings_remap.h" /* the remap items */

/* Gameplay > Game speed ([gameplay] game_speed, port/game/game_speed.h):
   shown on every disc from the title and the pause menu, 1x by default;
   Right: 2x, the key set, its note on the cursor, the saved file has it;
   Left twice: 1x, then around to 4x */
static void testGameSpeedRow(void)
{
    for (int title = 1; title >= 0; title--) {
        stage_no = title ? 1 : 11;
        useConfig("version = 1\n[ui]\nlanguage = \"en\"\n");
        ico_opt_reload();
        const int mainL = enterMainKeep(title);
        const int gameL = openPage(mainL, -1, UI_PAGE_GAMEPLAY);
        const int row = ui_settings_row_of(UI_PAGE_GAMEPLAY, UI_OPT_GAME_SPEED);

        CHECK(row >= 0 && ui_settings_row_shown(row), "title %d: the Game speed row", title);
        CHECK(strcmp(ui_settings_value_text(UI_OPT_GAME_SPEED), "1x") == 0, "title %d: 1x", title);
        checkPageFits(UI_PAGE_GAMEPLAY, "Gameplay (with Game speed)");
        lt_ext_layout(gameL)->curItem = row;
        press(LT_PAD_RIGHT);
        CHECK(ico_game_speed() == 2 &&
                  strcmp(ui_settings_value_text(UI_OPT_GAME_SPEED), "2x") == 0 &&
                  ico_config_get_int("gameplay.game_speed", 0) == 2,
              "title %d: Right: 2x and the key set", title);
        const int note = noteStarting(UI_PAGE_GAMEPLAY, "How fast the game runs");
        CHECK(note >= 0 && !lt_ext_prop(note)->masked, "title %d: its note on the cursor", title);
        CHECK(ui_settings_save() == 0, "title %d: save", title);
        ico_opt_reload();
        CHECK(ico_game_speed() == 2, "title %d: kept", title);
        press(LT_PAD_LEFT);
        CHECK(ico_game_speed() == 1, "title %d: Left: 1x", title);
        press(LT_PAD_LEFT);
        CHECK(strcmp(ui_settings_value_text(UI_OPT_GAME_SPEED), "4x") == 0, "title %d: around: 4x",
              title);
        press(0x10);
        CHECK(settle(mainL, 60), "title %d: Gameplay: back", title);
    }
    useConfig("version = 1\n");
    ico_opt_reload();
}

/* the Gameplay page open with the cursor on Game speed */
static int speedPage(int title, const char *config, int *mainL)
{
    stage_no = title ? 1 : 11;
    useConfig(config);
    ico_opt_reload();
    *mainL = enterMainKeep(title);
    const int gameL = openPage(*mainL, -1, UI_PAGE_GAMEPLAY);
    lt_ext_layout(gameL)->curItem = ui_settings_row_of(UI_PAGE_GAMEPLAY, UI_OPT_GAME_SPEED);
    frame(0);
    return gameL;
}

/* what Fast forward turns on: the speed the row was left at, by another row,
   by Back or by a quit with the page open, and not one it passed */
static void testSpeedSettled(void)
{
    static const char kAtTwo[] = "version = 1\n[gameplay]\ngame_speed = 2\n";

    for (int title = 1; title >= 0; title--) {
        int mainL;

        /* 2x to 1x with Right, by 3x and 4x: Fast forward is still 2x */
        int gameL = speedPage(title, kAtTwo, &mainL);
        CHECK(ico_game_speed() == 2 && ico_game_speed_fast() == 2, "title %d: from 2x", title);
        for (int i = 0; i < 3; i++) {
            press(LT_PAD_RIGHT);
        }
        CHECK(ico_game_speed() == 1, "title %d: around to 1x (%d)", title, ico_game_speed());
        press(0x10);
        CHECK(settle(mainL, 60), "title %d: Gameplay: back", title);
        CHECK(ico_game_speed_fast() == 2, "title %d: 3x and 4x only passed (%dx)", title,
              ico_game_speed_fast());
        ico_opt_reload();
        CHECK(ico_game_speed() == 1 && ico_game_speed_fast() == 2, "title %d: saved so", title);

        /* left at 3x with Back: Fast forward is 3x, and stays it at 1x */
        gameL = speedPage(title, kAtTwo, &mainL);
        press(LT_PAD_RIGHT);
        CHECK(ico_game_speed() == 3 && ico_game_speed_fast() == 2, "title %d: 3x, not left yet",
              title);
        press(0x10);
        CHECK(settle(mainL, 60), "title %d: Gameplay: back from 3x", title);
        CHECK(ico_game_speed_fast() == 3 &&
                  ico_config_get_int("gameplay.fast_forward_speed", 0) == 3,
              "title %d: left at 3x (%dx)", title, ico_game_speed_fast());

        /* left at 4x for another row, back on it and to 1x: still 4x */
        gameL = speedPage(title, kAtTwo, &mainL);
        const int row = lt_ext_layout(gameL)->curItem;
        press(LT_PAD_RIGHT);
        press(LT_PAD_RIGHT);
        lt_ext_layout(gameL)->curItem = ui_settings_row_of(UI_PAGE_GAMEPLAY, UI_OPT_SECOND_CARD);
        frame(0);
        CHECK(ico_game_speed_fast() == 4, "title %d: another row: 4x (%dx)", title,
              ico_game_speed_fast());
        lt_ext_layout(gameL)->curItem = row;
        frame(0);
        press(LT_PAD_RIGHT);
        CHECK(ico_game_speed() == 1, "title %d: 4x to 1x", title);
        press(0x10);
        CHECK(settle(mainL, 60) && ico_game_speed_fast() == 4, "title %d: 4x kept (%dx)", title,
              ico_game_speed_fast());

        /* the program ended on the page */
        (void)speedPage(title, kAtTwo, &mainL);
        press(LT_PAD_RIGHT);
        CHECK(ui_settings_save_on_quit() == 0, "title %d: a quit on the page", title);
        ico_opt_reload();
        CHECK(ico_game_speed() == 3 && ico_game_speed_fast() == 3, "title %d: 3x written", title);
    }
    useConfig("version = 1\n");
    ico_opt_reload();
}

/* Remap controls' shortcut rows (settings_remap.c ui__remap_item): the
   order with the "Shortcuts" heading (never a stop for the cursor or the
   pointer) before the four rows and Ask Yorda for a hint last on the discs
   with hints; a shortcut row captured like any row and written to the
   config, Square clears one ("none"), Reset gives F5 / F7 / F9 / F6 back; a
   default config writes no shortcut line; the six labels fit the label
   column (180 at 60 % of 24 at most) in every language. Every disc's run. */
static void testRemapShortcuts(void)
{
    const int hints = !ICO_NTSCAUG6JUN26;
    /* the order */
    CHECK(ui__remap_items(1) == 24 + 1 + 6 + 1 + 2 && ui__remap_items(0) == 24 + 1 + 6 + 2,
          "the items (%d, %d)", ui__remap_items(1), ui__remap_items(0));
    CHECK(ui__remap_item(0, hints) == ICO_T_CROSS &&
              ui__remap_item(23, hints) == ICO_T_RSTICK_RIGHT &&
              ui__remap_item(24, hints) == UI__REMAP_HEADING &&
              ui__remap_item(25, hints) == ICO_T_STATE_SAVE &&
              ui__remap_item(26, hints) == ICO_T_QUICK_SAVE &&
              ui__remap_item(27, hints) == ICO_T_STATE_LOAD &&
              ui__remap_item(29, hints) == ICO_T_ACH_PAGE &&
              ui__remap_item(30, hints) == ICO_T_FAST_FORWARD,
          "pad rows, heading, the six shortcuts");
    CHECK(ui__remap_item(31, 1) == ICO_T_HINT && ui__remap_item(32, 1) == UI__REMAP_RESET &&
              ui__remap_item(33, 1) == UI__REMAP_BACK && ui__remap_item(34, 1) == UI__REMAP_NONE,
          "with hints: the hint last, Reset, Back");
    CHECK(ui__remap_item(31, 0) == UI__REMAP_RESET && ui__remap_item(32, 0) == UI__REMAP_BACK &&
              ui__remap_item(-1, 0) == UI__REMAP_NONE,
          "without hints: Reset after the shortcuts");
    {
        /* every target once, the hint only with hints */
        int seen[ICO_T_COUNT] = {0};
        for (int d = 0; d < ui__remap_items(hints); d++) {
            const int t = ui__remap_item(d, hints);
            if (t >= 0) {
                seen[t]++;
            }
        }
        for (int t = 0; t < ICO_T_COUNT; t++) {
            CHECK(seen[t] == (t == ICO_T_HINT && !hints ? 0 : 1), "target %d listed once (%d)", t,
                  seen[t]);
        }
    }
    /* the labels fit, in every language */
    for (int g = 0; g < UI_LANG_COUNT; g++) {
        for (int id = UI_STR_REMAP_SHORTCUTS; id <= UI_STR_REMAP_FAST_FORWARD; id++) {
            const char *t = ui_str_in((UiLang)g, (UiStrId)id);
            CHECK(t != NULL && t[0] != '\0' && ui_measure_menu_text(24.0f * 0.6f, t) <= 180.0f,
                  "language %d: string %d fits the remap label (%.1f)", g, id,
                  (double)ui_measure_menu_text(24.0f * 0.6f, t));
        }
    }

    /* the page: nothing written by a visit; the heading is skipped */
    useConfig("version = 1\n");
    const int mainL = enterMainKeep(1);
    IcoBindings *b = ico_input_live_bindings();
    ico_input_reload_bindings(b);
    CHECK(b->kb[ICO_T_STATE_SAVE][0] == ICO_KEY_F5 && b->kb[ICO_T_ACH_PAGE][0] == 0,
          "the defaults: F5, none");
    const int ctlL = openPage(mainL, -1, UI_PAGE_CONTROLS);
    const int remapL = openLink(ctlL, UI_PAGE_CONTROLS, UI_PAGE_REMAP);
    for (int i = 0; i < 24; i++) {
        press(LT_PAD_DOWN);
    }
    const char *cur = lt_ext_row_text(lt_ext_layout(remapL)->curItem);
    CHECK(strcmp(cur, ui_str(UI_STR_REMAP_STATE_SAVE)) == 0,
          "24 Downs from Cross: Save state, the heading passed (%s)", cur);
    CHECK(rowWithText(UI_PAGE_REMAP, ui_str(UI_STR_REMAP_SHORTCUTS)) >= 0, "the heading shows");
    for (int i = 0; i < 4; i++) {
        press(LT_PAD_DOWN);
    }
    cur = lt_ext_row_text(lt_ext_layout(remapL)->curItem);
    CHECK(strcmp(cur, ui_str(UI_STR_REMAP_ACH_PAGE)) == 0, "then the Achievements page (%s)", cur);
    /* a capture on it: F8 */
    press(lt_ext_confirm_button());
    frame(0);
    ico_input_note_press(ICO_SRC_KEY, ICO_KEY_F8);
    frame(0);
    CHECK(b->kb[ICO_T_ACH_PAGE][0] == ICO_KEY_F8 && b->kb[ICO_T_ACH_PAGE][1] == 0 &&
              b->kb[ICO_T_FAST_FORWARD][0] == 0,
          "Achievements page: F8, Fast forward none (%d)", b->kb[ICO_T_ACH_PAGE][0]);
    for (int i = 0; i < UI_REMAP_COOLDOWN_TICKS + 2; i++) {
        frame(0);
    }
    /* Square on Save state: cleared */
    for (int i = 0; i < 4; i++) {
        press(LT_PAD_UP);
    }
    cur = lt_ext_row_text(lt_ext_layout(remapL)->curItem);
    CHECK(strcmp(cur, ui_str(UI_STR_REMAP_STATE_SAVE)) == 0, "back on Save state (%s)", cur);
    press(LT_PAD_SQUARE);
    CHECK(b->kb[ICO_T_STATE_SAVE][0] == 0, "Square: Save state cleared");
    /* Up from Save state: the right stick's Right, not the heading */
    char rs[96];
    ui__remap_target_name(ICO_T_RSTICK_RIGHT, rs, sizeof(rs));
    press(LT_PAD_UP);
    cur = lt_ext_row_text(lt_ext_layout(remapL)->curItem);
    CHECK(strcmp(cur, rs) == 0, "Up from Save state: %s, the heading passed (%s)", rs, cur);
    press(0x10); /* Triangle */
    CHECK(settle(ctlL, 60), "Remap: back to Controls");
    CHECK(strcmp(ico_config_get_string("input.kb.achievements_page", ""), "F8") == 0 &&
              strcmp(ico_config_get_string("input.kb.state_save", ""), "none") == 0 &&
              ico_config_get_string("input.kb.state_load", NULL) == NULL &&
              ico_config_get_string("input.kb.states_page", NULL) == NULL,
          "the changed rows written, the others not");
    /* Reset: F5 back, F8 gone */
    const int remap2 = openLink(ctlL, UI_PAGE_CONTROLS, UI_PAGE_REMAP);
    const int resetItem = ui__remap_items(hints) - 2;
    for (int i = 0; i < resetItem - 1; i++) {
        press(LT_PAD_DOWN);
    }
    cur = lt_ext_row_text(lt_ext_layout(remap2)->curItem);
    CHECK(strcmp(cur, ui_str(UI_STR_REMAP_RESET)) == 0, "on Reset (%s)", cur);
    press(lt_ext_confirm_button());
    CHECK(
        b->kb[ICO_T_STATE_SAVE][0] == ICO_KEY_F5 && b->kb[ICO_T_ACH_PAGE][0] == 0 &&
            b->kb[ICO_T_STATE_LOAD][0] == ICO_KEY_F9 && b->kb[ICO_T_STATES_PAGE][0] == ICO_KEY_F6 &&
            b->kb[ICO_T_QUICK_SAVE][0] == ICO_KEY_F7 && b->kb[ICO_T_FAST_FORWARD][0] == ICO_KEY_F8,
        "Reset: F5, F7, F9, F6, none, F8");
    press(0x10);
    CHECK(settle(ctlL, 60), "Remap: back again");
    useConfig("version = 1\n");
    ico_input_reload_bindings(b);
}

int main(int argc, char **argv)
{
    snprintf(s_dir, sizeof(s_dir), "%s", argc > 1 ? argv[1] : ".");
    setEnv("LC_ALL", NULL);
    setEnv("LANG", "en_GB.UTF-8");
    if (argc > 2) {
        /* another disc's run (ctests settings_speed_jpn, _kor, _cn, _ntsc,
           _aug6, _jun26) */
        CHECK(ico_region_select(argv[2]) == 0, "the %s region", argv[2]);
        testRemapShortcuts();
        printf("settings_speed_test %s: %s\n", argv[2], failures ? "failed" : "ok");
        return failures ? 1 : 0;
    }
    testGameSpeedRow();
    testSpeedSettled();
    testRemapShortcuts();
    if (failures) {
        printf("settings_speed_test: %d failure(s)\n", failures);
        return 1;
    }
    printf("settings_speed_test: ok\n");
    return 0;
}
