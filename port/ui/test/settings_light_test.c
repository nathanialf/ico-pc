/* settings_light_test.c: Options > Controls > Light bar ([input] light_bar;
 * port/input/pad_light.h), over the shared fixture (settings_fixture.h):
 * - shown only while a pad with an RGB light is connected: the query
 *   installed as the window build installs it (ico_input_sdl_light_present
 *   reads pad_caps.c's records), the pads given by the ICO_PAD_FAKE test
 *   fake (a DualSense with its light: shown; a pad without one, a Steam
 *   virtual pad reporting PS5 without a light, no pad, no query: hidden);
 *   from the title and the pause menu, on a phone and a computer;
 * - its place: right after Vibration (Button pictures after it; on the
 *   title, where Vibration is the game's and hidden, after Remap controls);
 * - On by default, its note; Right steps it Off on the live table, the
 *   save writes [input] light_bar = false and no other key, the config read
 *   back gives Off; stepped On again;
 * - the fullest Controls page (pause menu, a touch screen, and from the
 *   environment's fake ICO_PAD_FAKE=ps5+light+axis both the Light bar and
 *   the Trigger stages rows): twenty-two rows, the page fits its window.
 * CPU only.  Exit 0 on success, 1 on a failure. */
#include "settings_fixture.h"
#include "pad_caps.h"

static int s_touch;

static int fakeTouch(void)
{
    return s_touch;
}

/* the pads the fake names (ICO_PAD_FAKE, read again at the next query) */
static void fakePads(const char *spec)
{
    setEnv(ICO_PAD_CAPS_FAKE_ENV, spec);
    ico_pad_caps_reset();
}

static int lightRow(void)
{
    return ui_settings_row_of(UI_PAGE_CONTROLS, UI_OPT_LIGHT_BAR);
}

static int lightShown(void)
{
    const int row = lightRow();
    return row >= 0 && ui_settings_row_shown(row);
}

static void testShown(void)
{
    static const struct {
        const char *pads;
        int shown;
    } kPads[] = {
        {"ps5+light+axis+wireless", 1},
        {"ps4+light+wired", 1},
        {"xboxone+axis,ps5+light", 1}, /* any pad with a light */
        {"xboxone+axis", 0},
        {"ps5+real_xbox360+axis", 0}, /* Steam's virtual pad: PS5 by type, no light */
        {"", 0},
    };

    for (int android = 0; android < 2; android++) {
        ico_video_set_android(android);
        for (int title = 1; title >= 0; title--) {
            /* no query (the headless build, the tests before): hidden */
            fakePads("ps5+light");
            ui_settings_set_light_query(NULL);
            useConfig("version = 1\n");
            int mainL = enterMain(title);
            openPage(mainL, 4, UI_PAGE_CONTROLS);
            CHECK(lightRow() >= 0 && !lightShown(), "android %d, title %d: no query, no row",
                  android, title);
            press(LT_PAD_TRIANGLE);
            CHECK(settle(mainL, 60), "Controls: back");

            ui_settings_set_light_query(ico_pad_caps_any_rgb_light);
            for (unsigned int k = 0; k < sizeof(kPads) / sizeof(kPads[0]); k++) {
                fakePads(kPads[k].pads);
                mainL = enterMain(title);
                openPage(mainL, 4, UI_PAGE_CONTROLS);
                CHECK(lightShown() == kPads[k].shown, "android %d, title %d, pads \"%s\": %s",
                      android, title, kPads[k].pads, kPads[k].shown ? "shown" : "hidden");
                press(LT_PAD_TRIANGLE);
                CHECK(settle(mainL, 60), "Controls: back");
            }
        }
    }
    ico_video_set_android(0);
    ui_settings_set_light_query(NULL);
    fakePads(NULL);
}

static void testRow(void)
{
    char p[1100];

    ui_settings_set_light_query(ico_pad_caps_any_rgb_light);
    fakePads("ps5+light+axis+wireless");
    for (int android = 0; android < 2; android++) {
        ico_video_set_android(android);
        for (int title = 1; title >= 0; title--) {
            useConfig("version = 1\n");
            IcoBindings *b = ico_input_live_bindings();
            ico_input_reload_bindings(b);
            const int mainL = enterMain(title);
            const int ctlL = openPage(mainL, 4, UI_PAGE_CONTROLS);
            const int row = lightRow();
            CHECK(row >= 0 && ui_settings_row_shown(row), "android %d, title %d: shown", android,
                  title);
            CHECK(row >= 0 && strcmp(lt_ext_row_text(row), ui_str(UI_STR_OPT_LIGHT_BAR)) == 0,
                  "android %d, title %d: the label (%s)", android, title,
                  row >= 0 ? lt_ext_row_text(row) : "");
            CHECK(b->light_bar == 1 &&
                      strcmp(ui_settings_value_text(UI_OPT_LIGHT_BAR), ui_str(UI_STR_ON)) == 0,
                  "android %d, title %d: On by default", android, title);
            CHECK(ui_settings_note_row_of(UI_PAGE_CONTROLS, UI_OPT_LIGHT_BAR) >= 0,
                  "android %d, title %d: its note", android, title);
            int noted = 0;
            for (int i = 0; i < 40; i++) {
                noted += ui_settings_page_note_str(UI_PAGE_CONTROLS, i) == UI_STR_LIGHT_BAR_NOTE;
            }
            CHECK(noted == 1, "android %d, title %d: the note once (%d)", android, title, noted);
            /* right after Vibration; Button pictures after it */
            const int vib = ui_settings_row_of(UI_PAGE_CONTROLS, UI_OPT_VIBRATION);
            const int pics = ui_settings_row_of(UI_PAGE_CONTROLS, UI_OPT_BUTTON_PICTURES);
            CHECK(row >= 0 && pics >= 0 && lt_ext_prop(row)->downItem == pics &&
                      lt_ext_prop(pics)->upItem == row,
                  "android %d, title %d: Button pictures after it", android, title);
            if (!title) {
                CHECK(vib >= 0 && ui_settings_row_shown(vib) && lt_ext_prop(vib)->downItem == row &&
                          lt_ext_prop(row)->upItem == vib,
                      "android %d: right after Vibration", android);
            } else {
                CHECK(vib >= 0 && !ui_settings_row_shown(vib) &&
                          lt_ext_prop(row)->upItem ==
                              ui_settings_row_of(UI_PAGE_CONTROLS, UI_OPT_LINK),
                      "android %d: on the title after Remap controls (Vibration is the pause "
                      "menu's)",
                      android);
            }

            /* Right: Off on the live table, the value too */
            lt_ext_layout(ctlL)->curItem = row;
            press(LT_PAD_RIGHT);
            CHECK(b->light_bar == 0 &&
                      strcmp(ui_settings_value_text(UI_OPT_LIGHT_BAR), ui_str(UI_STR_OFF)) == 0,
                  "android %d, title %d: Right: Off", android, title);
            press(LT_PAD_TRIANGLE);
            CHECK(settle(mainL, 60), "android %d, title %d: Controls: back", android, title);
            path(p, sizeof(p), "settings_test.toml");
            IcoToml *t = ico_toml_load(p);
            CHECK(t != NULL && ico_toml_get_bool(t, "input.light_bar", 1) == 0 &&
                      ico_toml_get(t, "input.camera_invert_x") == NULL &&
                      ico_toml_get(t, "input.rumble") == NULL &&
                      ico_toml_get(t, "input.keyboard_p2") == NULL,
                  "android %d, title %d: saved light_bar = false alone", android, title);
            if (t) {
                ico_toml_free(t);
            }
            ico_input_reload_bindings(b);
            CHECK(b->light_bar == 0, "android %d, title %d: read back Off", android, title);
            ui_settings_step(UI_OPT_LIGHT_BAR, -1);
            CHECK(b->light_bar == 1, "android %d, title %d: Left: On again", android, title);
            CHECK(ui_settings_save() == 0, "save");
        }
    }
    ico_video_set_android(0);
    ui_settings_set_light_query(NULL);
    fakePads(NULL);
}

/* the fullest Controls page: the pause menu, mouse rows, a touch screen, and
   a DualSense with its light and analog triggers from the environment's fake
   (ICO_PAD_FAKE=ps5+light+axis): the Light bar and Trigger stages rows both
   shown, twenty-two rows, scrolled in its window */
static void testFits(void)
{
    useConfig("version = 1\n");
    ico_video_set_android(0);
    s_touch = 1;
    ui_settings_set_touch_query(fakeTouch);
    ui_settings_set_light_query(ico_pad_caps_any_rgb_light);
    ui_settings_set_trigger_stages_query(ico_pad_caps_any_axis_trigger);
    fakePads("ps5+light+axis");
    const int mainL = enterMain(0);
    openPage(mainL, 4, UI_PAGE_CONTROLS);
    for (int k = 0; k < 4; k++) {
        frame(0);
    }
    CHECK(lightShown(), "ICO_PAD_FAKE=ps5+light+axis: Light bar shown");
    const int stages = ui_settings_row_of(UI_PAGE_CONTROLS, UI_OPT_TRIGGER_STAGES);
    CHECK(stages >= 0 && ui_settings_row_shown(stages),
          "ICO_PAD_FAKE=ps5+light+axis: Trigger stages shown");
    /* Vibration, Light bar, Button pictures, Trigger stages */
    const int pics = ui_settings_row_of(UI_PAGE_CONTROLS, UI_OPT_BUTTON_PICTURES);
    CHECK(lt_ext_prop(ui_settings_row_of(UI_PAGE_CONTROLS, UI_OPT_VIBRATION))->downItem ==
                  lightRow() &&
              lt_ext_prop(lightRow())->downItem == pics && lt_ext_prop(pics)->downItem == stages,
          "Vibration, Light bar, Button pictures, Trigger stages");
    int labels[32], opts[32], shown = 0;
    const int n = ui_settings_page_rows(UI_PAGE_CONTROLS, labels, opts, NULL, 32);
    for (int j = 0; j < n; j++) {
        shown += ui_settings_row_shown(labels[j]);
    }
    CHECK(n == 22 && shown == 22, "Controls shows twenty-two rows (%d of %d)", shown, n);
    checkPageFits(UI_PAGE_CONTROLS,
                  "Controls, twenty-two rows (touch screen, light bar, trigger stages)");
    press(LT_PAD_TRIANGLE);
    CHECK(settle(mainL, 60), "Controls: back");
    ui_settings_set_touch_query(NULL);
    ui_settings_set_light_query(NULL);
    ui_settings_set_trigger_stages_query(NULL);
    fakePads(NULL);
}

int main(int argc, char **argv)
{
    snprintf(s_dir, sizeof(s_dir), "%s", argc > 1 ? argv[1] : ".");
    setEnv("LC_ALL", NULL);
    setEnv("LANG", "en_GB.UTF-8");
    if (argc > 2) {
        /* the other discs: the row on their numbers */
        CHECK(ico_region_select(argv[2]) == 0, "the %s region", argv[2]);
        testShown();
        testRow();
        CHECK(ico_region_select("pal") == 0, "the European region again");
        printf("settings_light_test %s: %s\n", argv[2], failures ? "failed" : "ok");
        return failures ? 1 : 0;
    }
    testShown();
    testRow();
    testFits();
    if (failures) {
        printf("settings_light_test: %d failure(s)\n", failures);
        return 1;
    }
    printf("settings_light_test: ok\n");
    return 0;
}
