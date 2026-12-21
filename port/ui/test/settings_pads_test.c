/* settings_pads_test.c: Options > Controls > Button pictures
 * (settings_pads.c) over the shared fixture (settings_fixture.h), moved out
 * of settings_test.c to keep that file under the repository's 256 KiB cap:
 * - Auto's set from the controller pressed last, the change counted once,
 *   a single Joy-Con without shoulder buttons;
 * - Auto's PlayStation 4 / 5 set for SDL's PS4 and PS5 types, its Stadia
 *   and Amazon Luna sets for those pads' ids;
 * - the sets chosen by hand whatever the last pad (Wii Classic Controller
 *   and Pro, Nintendo 64, Xbox One / Series, Dreamcast, Stadia, Amazon
 *   Luna, Amazon Fire, PlayStation 4 / 5, PlayStation) and their Select
 *   pictures;
 * - every value's text fitting the value column;
 * - the row from the title and the pause menu, its values around with the
 *   key written and saved on leaving the page;
 * - a set that is not complete skipped by the row and read as Auto; an
 *   unknown word read as Auto.
 * CPU only, the European disc's tables (the row is the same on every
 * disc).  Exit 0 on success, 1 on a failure. */
#include "settings_fixture.h"
#include "pad_glyphs.h" /* Controls > Button pictures */
#include "pad_kind.h"   /* ico_pad_kind_reset */
#include "settings_pads.h"

/* the value text of Button pictures is want */
static int padsText(const char *want)
{
    const char *v = ui_settings_value_text(UI_OPT_BUTTON_PICTURES);
    if (strcmp(v, want) != 0) {
        printf("  Button pictures reads \"%s\", want \"%s\"\n", v, want);
        return 0;
    }
    return 1;
}

/* Controls > Button pictures (settings_pads.c): Auto's set from the
   controller pressed last (ico_input_note_pad_kind, the device layer's
   report: GameCube and a single Joy-Con their sets too), the change
   counted once, the PlayStation 4 / 5, Stadia, Amazon Luna and NVIDIA
   SHIELD kinds their sets, Wii Classic Controller (and Pro), Nintendo 64, Xbox One / Series
   and Amazon Fire only by hand; the row on
   the title and from the pause menu, its twenty values around with
   the key written, the choice saved on leaving the page; a set that is not
   complete (pad_glyphs_test_source refuses a piece) skipped by the row and
   read as Auto from the file; an unknown word read as Auto */
static void testButtonPictures(void)
{
    enum { NV = ICO_BUTTON_PICTURES_COUNT + 1 }; /* the styles, then Auto */

    static const char *const kText[NV] = {"PlayStation",
                                          "Xbox",
                                          "Nintendo",
                                          "Wii Classic Controller",
                                          "GameCube",
                                          "Sideways Joy-Con",
                                          "Ouya",
                                          "Dreamcast",
                                          "First Xbox",
                                          "PSP/Vita",
                                          "Wii Remote + Nunchuk",
                                          "Wii Classic Controller Pro",
                                          "Nintendo 64",
                                          "Xbox One / Series",
                                          "Stadia",
                                          "Amazon Luna",
                                          "Amazon Fire",
                                          "PlayStation 4 / 5",
                                          "NVIDIA SHIELD",
                                          "Auto (PlayStation)"};
    static const char *const kKey[NV] = {"playstation", "xbox",     "nintendo",   "wii_classic",
                                         "gamecube",    "joycon",   "ouya",       "dreamcast",
                                         "first_xbox",  "psp_vita", "wii_remote", "wii_classic_pro",
                                         "n64",         "xbox_one", "stadia",     "luna",
                                         "fire",        "ps4",      "shield",     "auto"};
    static const int kStyle[NV] = {
        ICO_PAD_GLYPHS_PLAYSTATION, ICO_PAD_GLYPHS_XBOX,       ICO_PAD_GLYPHS_NINTENDO,
        ICO_PAD_GLYPHS_WII_CLASSIC, ICO_PAD_GLYPHS_GAMECUBE,   ICO_PAD_GLYPHS_JOYCON,
        ICO_PAD_GLYPHS_OUYA,        ICO_PAD_GLYPHS_DREAMCAST,  ICO_PAD_GLYPHS_FIRST_XBOX,
        ICO_PAD_GLYPHS_PSP_VITA,    ICO_PAD_GLYPHS_WII_REMOTE, ICO_PAD_GLYPHS_WII_CLASSIC_PRO,
        ICO_PAD_GLYPHS_N64,         ICO_PAD_GLYPHS_XBOX_ONE,   ICO_PAD_GLYPHS_STADIA,
        ICO_PAD_GLYPHS_LUNA,        ICO_PAD_GLYPHS_FIRE,       ICO_PAD_GLYPHS_PS4,
        ICO_PAD_GLYPHS_SHIELD,      ICO_PAD_GLYPHS_PLAYSTATION};

    /* Auto's sets in turn (each kind other than the one before: one change
       each) */
    enum { NA = 10 };

    static const struct {
        int kind, style;
        const char *text;
    } kAuto[NA] = {{ICO_PAD_KIND_XBOX, ICO_PAD_GLYPHS_XBOX, "Auto (Xbox)"},
                   {ICO_PAD_KIND_NINTENDO, ICO_PAD_GLYPHS_NINTENDO, "Auto (Nintendo)"},
                   {ICO_PAD_KIND_GAMECUBE, ICO_PAD_GLYPHS_GAMECUBE, "Auto (GameCube)"},
                   {ICO_PAD_KIND_JOYCON, ICO_PAD_GLYPHS_JOYCON, "Auto (Sideways Joy-Con)"},
                   {ICO_PAD_KIND_XBOX, ICO_PAD_GLYPHS_XBOX, "Auto (Xbox)"},
                   {ICO_PAD_KIND_PS45, ICO_PAD_GLYPHS_PS4, "Auto (PlayStation 4 / 5)"},
                   {ICO_PAD_KIND_STADIA, ICO_PAD_GLYPHS_STADIA, "Auto (Stadia)"},
                   {ICO_PAD_KIND_LUNA, ICO_PAD_GLYPHS_LUNA, "Auto (Amazon Luna)"},
                   {ICO_PAD_KIND_SHIELD, ICO_PAD_GLYPHS_SHIELD, "Auto (NVIDIA SHIELD)"},
                   {ICO_PAD_KIND_PLAYSTATION, ICO_PAD_GLYPHS_PLAYSTATION, "Auto (PlayStation)"}};

    char p[1100];

    useConfig("version = 1\n");
    ico_pad_kind_reset();
    ui__pads_reset();
    CHECK(ico_opt_button_pictures() == ICO_BUTTON_PICTURES_AUTO, "Auto without the key");
    for (int s = 0; s < ICO_PAD_GLYPHS_COUNT; s++) {
        CHECK(pad_glyphs_set_complete(s), "set %d is complete", s);
    }
    /* every value's text, and the longest Auto reads, fits the value
       column (STEP_W, 176, the width the device row's check above uses)
       at the smallest size the shrink to fit gives, 60 % (the longest
       name is "Wii Classic Controller Pro") */
    for (int i = 0; i < NV; i++) {
        CHECK(ui_measure_menu_text(UI_MENU_TEXT_SIZE * 0.6f, kText[i]) <= 176.0f,
              "the value \"%s\" fits the value column (%.1f)", kText[i],
              (double)ui_measure_menu_text(UI_MENU_TEXT_SIZE * 0.6f, kText[i]));
    }
    for (int i = 0; i < NA; i++) {
        CHECK(ui_measure_menu_text(UI_MENU_TEXT_SIZE * 0.6f, kAuto[i].text) <= 176.0f,
              "the value \"%s\" fits the value column", kAuto[i].text);
    }
    /* Auto in every language and community translation ("Автоматическое
       (PlayStation)" is 315 units, wider than the column at 60 %: the
       phone check of v0.12.6-rc1 saw its bracket under the right arrow),
       and the longest values the translations have on the 176-unit
       stepped rows, fit it at the smallest size a stepped value is set to
       (layout_ext.h LT_EXT_STEP_FIT_MIN) */
    for (int l = 0; l < UI_LANG_TABLES; l++) {
        for (int i = 0; i < NA; i++) {
            char t[160];
            snprintf(t, sizeof(t), "%s (%s)", ui_str_in((UiLang)l, UI_STR_VAL_AUTO),
                     pad_glyphs_style_name(kAuto[i].style));
            const float w = ui_measure_menu_text(UI_MENU_TEXT_SIZE * LT_EXT_STEP_FIT_MIN, t);
            CHECK(w <= 176.0f, "language %d: the value \"%s\" fits between the arrows (%.1f)", l, t,
                  (double)w);
        }
        static const int kLong[] = {UI_STR_VAL_ALWAYS_SCENES, UI_STR_VAL_VAR_NOT_TOUGHER,
                                    UI_STR_VAL_VAR_AGG_WARY_PATIENT, UI_STR_LANG_PT_BR};
        for (size_t i = 0; i < sizeof(kLong) / sizeof(kLong[0]); i++) {
            const char *t = ui_str_in((UiLang)l, (UiStrId)kLong[i]);
            const float w = ui_measure_menu_text(UI_MENU_TEXT_SIZE * LT_EXT_STEP_FIT_MIN, t);
            CHECK(w <= 176.0f, "language %d: the value \"%s\" fits between the arrows (%.1f)", l, t,
                  (double)w);
        }
    }
    /* the controller bindings in force are the defaults (Select: Back and
       the touchpad), as input_sdl.c fills them at the start */
    ico_bindings_defaults(ico_input_live_bindings());
    /* Auto: the last controller's kind, one change counted a change */
    CHECK(ui_settings_pads_frame() == ICO_PAD_GLYPHS_PLAYSTATION && ui__pads_changes() == 1 &&
              padsText("Auto (PlayStation)"),
          "Auto before any press: PlayStation, the first resolve counted (%u)", ui__pads_changes());
    for (int i = 0; i < NA; i++) {
        ico_input_note_pad_kind(kAuto[i].kind, "test");
        CHECK(ui_settings_pads_frame() == kAuto[i].style && pad_glyphs_style() == kAuto[i].style &&
                  ui__pads_changes() == (unsigned)(i + 2) && padsText(kAuto[i].text),
              "Auto, last pad kind %d: style %d (%d, %u changes)", kAuto[i].kind, kAuto[i].style,
              pad_glyphs_style(), ui__pads_changes());
        CHECK(ui_settings_pads_frame() == kAuto[i].style && ui__pads_changes() == (unsigned)(i + 2),
              "pad kind %d, the next frame: the same style, no change counted", kAuto[i].kind);
    }
    /* Auto with a single Joy-Con whose mapping has no shoulder buttons
       (Android's SDL: SL and SR on paddles): the Sideways Joy-Con set
       without its SL and SR pictures on L1 and R1 (no button presses
       those), its faces kept; one change counted, and one back */
    {
        ico_input_note_pad_kind(ICO_PAD_KIND_JOYCON, "test");
        ui_settings_pads_frame();
        const unsigned c0 = ui__pads_changes();
        CHECK(pad_glyphs_has(PAD_GLYPHS_L1) && pad_glyphs_has(PAD_GLYPHS_R1) &&
                  pad_glyphs_absent() == 0u,
              "a Joy-Con with shoulders: SL and SR shown on L1 and R1");
        ico_input_note_pad_kind(ICO_PAD_KIND_JOYCON_NO_SHOULDERS, "test");
        CHECK(ui_settings_pads_frame() == ICO_PAD_GLYPHS_JOYCON && ui__pads_changes() == c0 + 1 &&
                  padsText("Auto (Sideways Joy-Con)"),
              "a Joy-Con without shoulders: the Sideways Joy-Con set, a change (%u)",
              ui__pads_changes());
        CHECK(!pad_glyphs_has(PAD_GLYPHS_L1) && !pad_glyphs_has(PAD_GLYPHS_R1) &&
                  !pad_glyphs_draws(PAD_GLYPHS_L1) && pad_glyphs_has(0) && pad_glyphs_has(3) &&
                  pad_glyphs_has(PAD_GLYPHS_L3),
              "a Joy-Con without shoulders: no L1 or R1 picture, the faces and the stick kept");
        CHECK(ui_settings_pads_frame() == ICO_PAD_GLYPHS_JOYCON && ui__pads_changes() == c0 + 1,
              "the next frame: no change counted");
        ico_opt_set_button_pictures(ICO_BUTTON_PICTURES_JOYCON);
        CHECK(ui_settings_pads_frame() == ICO_PAD_GLYPHS_JOYCON && pad_glyphs_has(PAD_GLYPHS_L1) &&
                  pad_glyphs_has(PAD_GLYPHS_R1),
              "chosen in Options: every file of the set shown");
        ico_opt_set_button_pictures(ICO_BUTTON_PICTURES_AUTO);
        ico_input_note_pad_kind(ICO_PAD_KIND_JOYCON, "test");
        CHECK(ui_settings_pads_frame() == ICO_PAD_GLYPHS_JOYCON && pad_glyphs_has(PAD_GLYPHS_L1) &&
                  pad_glyphs_absent() == 0u,
              "a Joy-Con with shoulders again: SL and SR shown");
    }
    /* Auto on a PlayStation 4 / 5 pad follows Select's controller row: the
       touchpad picture only while the touchpad is one of its buttons.  A
       file that kept select = "back" (Share or Create alone) gets the
       PlayStation set, Select the disc's own picture, and no touchpad
       drawn for a press that does nothing; the touchpad given back to
       Select (the Remap page) brings the set back the next frame; another
       action holding the touchpad does not; chosen by hand the set stays */
    {
        IcoBindings *b = ico_input_live_bindings();
        const IcoBindings was = *b;

        ico_input_note_pad_kind(ICO_PAD_KIND_PS45, "test");
        CHECK(ui_settings_pads_frame() == ICO_PAD_GLYPHS_PS4 &&
                  pad_glyphs_draws(PAD_GLYPHS_SELECT) && padsText("Auto (PlayStation 4 / 5)"),
              "a PS4 / 5 pad, the default Select row: the touchpad on Select");
        const unsigned c0 = ui__pads_changes();
        memset(b->gp[ICO_T_SELECT], 0, sizeof(b->gp[ICO_T_SELECT]));
        b->gp[ICO_T_SELECT][0] = ICO_GP_BACK;
        CHECK(ui_settings_pads_frame() == ICO_PAD_GLYPHS_PLAYSTATION &&
                  pad_glyphs_style() == ICO_PAD_GLYPHS_PLAYSTATION &&
                  !pad_glyphs_draws(PAD_GLYPHS_SELECT) && !pad_glyphs_has(PAD_GLYPHS_SELECT) &&
                  ui__pads_changes() == c0 + 1 && padsText("Auto (PlayStation)"),
              "a PS4 / 5 pad, Select on Back alone: the PlayStation set, no touchpad (%d, %u)",
              pad_glyphs_style(), ui__pads_changes());
        CHECK(ui_settings_pads_frame() == ICO_PAD_GLYPHS_PLAYSTATION &&
                  ui__pads_changes() == c0 + 1,
              "the next frame: no change counted");
        b->gp[ICO_T_START][1] = ICO_GP_TOUCHPAD;
        CHECK(ui_settings_pads_frame() == ICO_PAD_GLYPHS_PLAYSTATION,
              "the touchpad on Start: still no touchpad picture on Select");
        b->gp[ICO_T_START][1] = was.gp[ICO_T_START][1];
        b->gp[ICO_T_SELECT][ICO_BIND_MAX - 1] = ICO_GP_TOUCHPAD;
        CHECK(ui_settings_pads_frame() == ICO_PAD_GLYPHS_PS4 &&
                  pad_glyphs_draws(PAD_GLYPHS_SELECT) && ui__pads_changes() == c0 + 2,
              "the touchpad given back to Select (its last place): the set again (%u)",
              ui__pads_changes());
        memset(b->gp[ICO_T_SELECT], 0, sizeof(b->gp[ICO_T_SELECT]));
        ico_opt_set_button_pictures(ICO_BUTTON_PICTURES_PS4);
        CHECK(ui_settings_pads_frame() == ICO_PAD_GLYPHS_PS4 && pad_glyphs_draws(PAD_GLYPHS_SELECT),
              "chosen in Options: the set whatever Select's row holds");
        ico_opt_set_button_pictures(ICO_BUTTON_PICTURES_AUTO);
        ico_input_note_pad_kind(ICO_PAD_KIND_XBOX, "test");
        CHECK(ui_settings_pads_frame() == ICO_PAD_GLYPHS_XBOX,
              "an Xbox pad with no touchpad on Select: its own set as before");
        *b = was;
    }
    /* by hand: Wii Classic Controller and PlayStation, whatever the last pad */
    ico_input_note_pad_kind(ICO_PAD_KIND_XBOX, "test");
    ico_opt_set_button_pictures(ICO_BUTTON_PICTURES_WII_CLASSIC);
    CHECK(ui_settings_pads_frame() == ICO_PAD_GLYPHS_WII_CLASSIC &&
              pad_glyphs_style() == ICO_PAD_GLYPHS_WII_CLASSIC &&
              padsText("Wii Classic Controller"),
          "chosen: Wii Classic Controller with an Xbox pad last (%d)", pad_glyphs_style());
    ico_opt_set_button_pictures(ICO_BUTTON_PICTURES_WII_CLASSIC_PRO);
    CHECK(ui_settings_pads_frame() == ICO_PAD_GLYPHS_WII_CLASSIC_PRO &&
              pad_glyphs_style() == ICO_PAD_GLYPHS_WII_CLASSIC_PRO &&
              padsText("Wii Classic Controller Pro") && pad_glyphs_has(PAD_GLYPHS_L1) &&
              !pad_glyphs_has(PAD_GLYPHS_L3) && pad_glyphs_has(PAD_GLYPHS_SELECT),
          "chosen: Wii Classic Controller Pro (Minus on Select) with an Xbox pad last (%d)",
          pad_glyphs_style());
    /* Nintendo 64: L on Select, no stick buttons; Xbox One / Series: View
       on Select, the Xbox set's LS and RS */
    ico_opt_set_button_pictures(ICO_BUTTON_PICTURES_N64);
    CHECK(ui_settings_pads_frame() == ICO_PAD_GLYPHS_N64 && padsText("Nintendo 64") &&
              pad_glyphs_has(PAD_GLYPHS_SELECT) && pad_glyphs_has(PAD_GLYPHS_L1) &&
              !pad_glyphs_has(PAD_GLYPHS_L3) && !pad_glyphs_has(PAD_GLYPHS_R3),
          "chosen: Nintendo 64 with an Xbox pad last (%d)", pad_glyphs_style());
    ico_opt_set_button_pictures(ICO_BUTTON_PICTURES_XBOX_ONE);
    CHECK(ui_settings_pads_frame() == ICO_PAD_GLYPHS_XBOX_ONE && padsText("Xbox One / Series") &&
              pad_glyphs_has(PAD_GLYPHS_SELECT) && pad_glyphs_has(PAD_GLYPHS_L3),
          "chosen: Xbox One / Series with an Xbox pad last (%d)", pad_glyphs_style());
    /* Dreamcast: D on Select */
    ico_opt_set_button_pictures(ICO_BUTTON_PICTURES_DREAMCAST);
    CHECK(ui_settings_pads_frame() == ICO_PAD_GLYPHS_DREAMCAST &&
              pad_glyphs_has(PAD_GLYPHS_SELECT) && pad_glyphs_draws(PAD_GLYPHS_SELECT) &&
              pad_glyphs_has(PAD_GLYPHS_L1) && !pad_glyphs_has(PAD_GLYPHS_L3),
          "chosen: Dreamcast, D on Select, C on L1, no stick buttons");
    /* Stadia: the white letters and Options, the shoulders and sticks the
       disc's; Amazon Luna: the Xbox set with its action button; Amazon
       Fire: the faces and Back, the shoulders and sticks the disc's;
       PlayStation 4 / 5: the touchpad on Select alone */
    ico_opt_set_button_pictures(ICO_BUTTON_PICTURES_STADIA);
    CHECK(ui_settings_pads_frame() == ICO_PAD_GLYPHS_STADIA && padsText("Stadia") &&
              pad_glyphs_has(0) && pad_glyphs_has(PAD_GLYPHS_SELECT) &&
              !pad_glyphs_has(PAD_GLYPHS_L1) && !pad_glyphs_has(PAD_GLYPHS_L3),
          "chosen: Stadia with an Xbox pad last (%d)", pad_glyphs_style());
    ico_opt_set_button_pictures(ICO_BUTTON_PICTURES_LUNA);
    CHECK(ui_settings_pads_frame() == ICO_PAD_GLYPHS_LUNA && padsText("Amazon Luna") &&
              pad_glyphs_has(PAD_GLYPHS_SELECT) && pad_glyphs_has(PAD_GLYPHS_L1) &&
              pad_glyphs_has(PAD_GLYPHS_R3),
          "chosen: Amazon Luna with an Xbox pad last (%d)", pad_glyphs_style());
    /* NVIDIA SHIELD: the Xbox set with its own Back; the first Xbox its
       own Back too */
    ico_opt_set_button_pictures(ICO_BUTTON_PICTURES_SHIELD);
    CHECK(ui_settings_pads_frame() == ICO_PAD_GLYPHS_SHIELD && padsText("NVIDIA SHIELD") &&
              pad_glyphs_has(PAD_GLYPHS_SELECT) && pad_glyphs_has(PAD_GLYPHS_L1) &&
              pad_glyphs_has(PAD_GLYPHS_R3),
          "chosen: NVIDIA SHIELD with an Xbox pad last (%d)", pad_glyphs_style());
    ico_opt_set_button_pictures(ICO_BUTTON_PICTURES_FIRST_XBOX);
    CHECK(ui_settings_pads_frame() == ICO_PAD_GLYPHS_FIRST_XBOX && padsText("First Xbox") &&
              pad_glyphs_has(PAD_GLYPHS_SELECT) && pad_glyphs_draws(PAD_GLYPHS_SELECT),
          "chosen: First Xbox, its Back on Select (%d)", pad_glyphs_style());
    ico_opt_set_button_pictures(ICO_BUTTON_PICTURES_FIRE);
    CHECK(ui_settings_pads_frame() == ICO_PAD_GLYPHS_FIRE && padsText("Amazon Fire") &&
              pad_glyphs_has(3) && pad_glyphs_has(PAD_GLYPHS_SELECT) &&
              !pad_glyphs_has(7 /* R2 */) && !pad_glyphs_has(PAD_GLYPHS_R3),
          "chosen: Amazon Fire with an Xbox pad last (%d)", pad_glyphs_style());
    ico_opt_set_button_pictures(ICO_BUTTON_PICTURES_PS4);
    CHECK(ui_settings_pads_frame() == ICO_PAD_GLYPHS_PS4 && padsText("PlayStation 4 / 5") &&
              pad_glyphs_active() && pad_glyphs_has(PAD_GLYPHS_SELECT) &&
              pad_glyphs_draws(PAD_GLYPHS_SELECT) && !pad_glyphs_has(0) &&
              !pad_glyphs_has(PAD_GLYPHS_L1) && !pad_glyphs_has(PAD_GLYPHS_L3),
          "chosen: PlayStation 4 / 5, the touchpad on Select, the rest the disc's (%d)",
          pad_glyphs_style());
    ico_opt_set_button_pictures(ICO_BUTTON_PICTURES_PLAYSTATION);
    CHECK(ui_settings_pads_frame() == ICO_PAD_GLYPHS_PLAYSTATION && padsText("PlayStation") &&
              !pad_glyphs_draws(PAD_GLYPHS_SELECT),
          "chosen: PlayStation with an Xbox pad last");
    ico_opt_set_button_pictures(ICO_BUTTON_PICTURES_AUTO);
    ico_pad_kind_reset();
    ui_settings_pads_frame();

    /* the row, from the title and from the pause menu */
    for (int title = 1; title >= 0; title--) {
        stage_no = title ? 1 : 11;
        useConfig("version = 1\n");
        const int mainL = enterMain(title);
        const int ctlL = openPage(mainL, 4, UI_PAGE_CONTROLS);
        const int row = ui_settings_row_of(UI_PAGE_CONTROLS, UI_OPT_BUTTON_PICTURES);
        CHECK(row >= 0 && ui_settings_row_shown(row) &&
                  strcmp(lt_ext_row_text(row), "Button pictures") == 0 &&
                  padsText("Auto (PlayStation)"),
              "title %d: the Button pictures row, Auto", title);
        CHECK(noteStarting(UI_PAGE_CONTROLS, "The buttons shown in menus") >= 0,
              "title %d: its note", title);
        lt_ext_layout(ctlL)->curItem = row;
        for (int i = 0; i < NV; i++) {
            press(LT_PAD_RIGHT);
            CHECK(padsText(kText[i]) &&
                      strcmp(ico_config_get_string("input.button_pictures", ""), kKey[i]) == 0 &&
                      pad_glyphs_style() == kStyle[i],
                  "title %d: Right %d: %s, [input] button_pictures = %s, style %d", title, i + 1,
                  kText[i], kKey[i], pad_glyphs_style());
        }
        press(LT_PAD_LEFT);
        CHECK(padsText("NVIDIA SHIELD"), "title %d: Left from Auto: NVIDIA SHIELD", title);
        for (int i = 0; i < 17; i++) {
            press(LT_PAD_LEFT);
        }
        CHECK(padsText("Xbox") && pad_glyphs_style() == ICO_PAD_GLYPHS_XBOX,
              "title %d: Left seventeen more: Xbox", title);
        press(LT_PAD_TRIANGLE);
        CHECK(settle(mainL, 60), "title %d: Controls: back", title);
        path(p, sizeof(p), "settings_test.toml");
        IcoToml *t = ico_toml_load(p);
        CHECK(t != NULL && ico_toml_get(t, "input.button_pictures") != NULL &&
                  strcmp(ico_toml_get(t, "input.button_pictures"), "xbox") == 0,
              "title %d: leaving Controls saved button_pictures = \"xbox\"", title);
        if (t) {
            ico_toml_free(t);
        }
    }

    /* Xbox not complete: the row skips it, the file's "xbox" reads as Auto
       (which then draws PlayStation's for an Xbox pad) */
    CHECK(pad_glyphs_test_source(ICO_PAD_GLYPHS_XBOX, 0, "<svg/>", 6) == 0 &&
              !pad_glyphs_set_complete(ICO_PAD_GLYPHS_XBOX),
          "a refused piece: Xbox is not complete");
    useConfig("version = 1\n[input]\nbutton_pictures = \"xbox\"\n");
    ico_input_note_pad_kind(ICO_PAD_KIND_XBOX, "test");
    CHECK(ico_opt_button_pictures() == ICO_BUTTON_PICTURES_XBOX &&
              ui__pads_choice() == ICO_BUTTON_PICTURES_AUTO &&
              ui_settings_pads_frame() == ICO_PAD_GLYPHS_PLAYSTATION &&
              padsText("Auto (PlayStation)"),
          "the key's Xbox, not complete: Auto, PlayStation's drawn for an Xbox pad");
    ui_settings_step(UI_OPT_BUTTON_PICTURES, 1);
    CHECK(padsText("PlayStation"), "Right from Auto: PlayStation");
    ui_settings_step(UI_OPT_BUTTON_PICTURES, 1);
    CHECK(padsText("Nintendo") &&
              strcmp(ico_config_get_string("input.button_pictures", ""), "nintendo") == 0,
          "Right again: Nintendo, Xbox skipped");
    ui_settings_step(UI_OPT_BUTTON_PICTURES, -1);
    CHECK(padsText("PlayStation"), "Left: PlayStation, Xbox skipped");
    CHECK(pad_glyphs_test_source(ICO_PAD_GLYPHS_XBOX, 0, NULL, 0) == 1 &&
              pad_glyphs_set_complete(ICO_PAD_GLYPHS_XBOX),
          "the file back: Xbox complete again");
    ui_settings_step(UI_OPT_BUTTON_PICTURES, 1);
    CHECK(padsText("Xbox"), "Right: Xbox again");

    /* a word that is none of them: Auto */
    useConfig("version = 1\n[input]\nbutton_pictures = \"sega\"\n");
    CHECK(ico_opt_button_pictures() == ICO_BUTTON_PICTURES_AUTO && padsText("Auto (Xbox)"),
          "an unknown word: Auto");
    ico_pad_kind_reset();
    useConfig("version = 1\n");
    pad_glyphs_set_style(ICO_PAD_GLYPHS_PLAYSTATION);
    ui__pads_reset();
}

int main(int argc, char **argv)
{
    snprintf(s_dir, sizeof(s_dir), "%s", argc > 1 ? argv[1] : ".");
    setEnv("LC_ALL", NULL);
    setEnv("LANG", "en_GB.UTF-8");
    testButtonPictures();
    if (failures) {
        printf("settings_pads_test: %d failure(s)\n", failures);
        return 1;
    }
    printf("settings_pads_test: ok\n");
    return 0;
}
