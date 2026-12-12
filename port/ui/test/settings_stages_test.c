/* settings_stages_test.c: Options > Controls > Trigger stages ([input]
 * trigger_stages; port/input/trigger_stages.h, port/ui/settings_stages.c)
 * over the shared fixture (settings_fixture.h):
 * - the row: hidden without the query, with no pad and with a pad whose
 *   triggers are buttons; shown with a pad whose triggers are analog (the
 *   pad_caps.h record, filled by its test fake as text and from the
 *   ICO_PAD_FAKE environment variable), on the title and the pause menu,
 *   on a phone and a desktop, right after Button pictures and before Hold
 *   type, Off by default, with its note; Right turns it On in the live
 *   table, the save writes that key alone in [input], the config read back
 *   gives the same, Left turns it Off again;
 * - a hidden row keeps its saved value: a config with trigger_stages = true
 *   and no pad keeps On, and a save writes it as it was;
 * - the fullest Controls page (pause menu, desktop, a touch screen and a
 *   pad with analog triggers and a light: twenty-two rows) fits its window in all
 *   eleven languages, the three community translations too;
 * - Remap controls' names: L2 / R2 with the option off, "L2 (half)" /
 *   "R2 (half)" with it on, the full pulls and the extra buttons by their
 *   own names (every language: half and full differ and name L2), and the
 *   capture binding a full pull and an extra button;
 * - the full-pull pictures (settings_pads.h, testFullPull): with a pad whose
 *   triggers are analog (ICO_PAD_FAKE=ps5+axis) and Trigger stages turned
 *   On by its row, R1 on righttrigger_full first shows the full-pull R
 *   picture once a controller was pressed; not with the full pull second,
 *   not with Trigger stages Off, not after a key, a mouse button or a touch
 *   (back at the controller's next press); under any Button pictures style
 *   (Xbox chosen: still); L2 on lefttrigger_full the L picture; one log line
 *   per change, with why it ended.
 * CPU only.  Exit 0 on success, 1 on a failure. */
#include "settings_fixture.h"
#include "pad_caps.h"
#include "pad_glyphs.h" /* the full-pull pictures' overrides */
#include "pad_kind.h"   /* ico_pad_kind_reset */
#include "settings_pads.h"
#include "settings_remap.h"

/* the fixture's config file's [input] lines, the header not counted */
static int inputLines(const char *text, char *first, size_t n)
{
    int in = 0, count = 0;
    first[0] = '\0';
    for (const char *p = text; p != NULL && *p != '\0';) {
        const char *eol = strchr(p, '\n');
        const size_t len = eol != NULL ? (size_t)(eol - p) : strlen(p);
        if (len > 0 && p[0] == '[') {
            in = len == 7 && strncmp(p, "[input]", 7) == 0;
        } else if (in && len > 0 && p[0] != '#') {
            if (count++ == 0) {
                snprintf(first, n, "%.*s", (int)len, p);
            }
        }
        p = eol != NULL ? eol + 1 : NULL;
    }
    return count;
}

static char *readFile(const char *p)
{
    FILE *f = fopen(p, "rb");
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

static int rowShown(UiSettingsOpt opt)
{
    const int row = ui_settings_row_of(UI_PAGE_CONTROLS, opt);
    return row >= 0 && ui_settings_row_shown(row);
}

static void testRows(void)
{
    char p[1100], first[128];

    for (int android = 0; android < 2; android++) {
        ico_video_set_android(android);
        for (int title = 1; title >= 0; title--) {
            useConfig("version = 1\n");
            IcoBindings *b = ico_input_live_bindings();
            ico_input_reload_bindings(b);
            ico_pad_caps_reset();
            ico_pad_caps_apply_fake("");
            /* no query, then no pad, then a pad whose triggers are buttons */
            ui_settings_set_trigger_stages_query(NULL);
            int mainL = enterMain(title);
            openPage(mainL, 4, UI_PAGE_CONTROLS);
            CHECK(ui_settings_row_of(UI_PAGE_CONTROLS, UI_OPT_TRIGGER_STAGES) >= 0 &&
                      !rowShown(UI_OPT_TRIGGER_STAGES),
                  "android %d, title %d: hidden without the query", android, title);
            press(LT_PAD_TRIANGLE);
            CHECK(settle(mainL, 60), "back");
            ui_settings_set_trigger_stages_query(ico_pad_caps_any_axis_trigger);
            CHECK(ico_pad_caps_apply_fake("switch_pro+button") == 1, "a button-trigger pad");
            openPage(mainL, 4, UI_PAGE_CONTROLS);
            CHECK(!rowShown(UI_OPT_TRIGGER_STAGES),
                  "android %d, title %d: hidden with a pad whose triggers are buttons", android,
                  title);
            press(LT_PAD_TRIANGLE);
            CHECK(settle(mainL, 60), "back");
            CHECK(ico_pad_caps_apply_fake("ps5+axis") == 1, "an analog pad");
            const int ctlL = openPage(mainL, 4, UI_PAGE_CONTROLS);
            const int row = ui_settings_row_of(UI_PAGE_CONTROLS, UI_OPT_TRIGGER_STAGES);
            CHECK(rowShown(UI_OPT_TRIGGER_STAGES), "android %d, title %d: shown", android, title);
            CHECK(row >= 0 && strcmp(lt_ext_row_text(row), ui_str(UI_STR_OPT_TRIGGER_STAGES)) == 0,
                  "android %d, title %d: the label (%s)", android, title,
                  row >= 0 ? lt_ext_row_text(row) : "");
            CHECK(strcmp(ui_settings_value_text(UI_OPT_TRIGGER_STAGES), ui_str(UI_STR_OFF)) == 0,
                  "android %d, title %d: Off by default", android, title);
            CHECK(ui_settings_note_row_of(UI_PAGE_CONTROLS, UI_OPT_TRIGGER_STAGES) >= 0,
                  "android %d, title %d: its note", android, title);
            {
                int noted = 0;
                for (int i = 0; i < 40; i++) {
                    noted += ui_settings_page_note_str(UI_PAGE_CONTROLS, i) ==
                             UI_STR_TRIGGER_STAGES_NOTE;
                }
                CHECK(noted == 1, "android %d, title %d: the note once (%d)", android, title,
                      noted);
            }
            /* Button pictures, Trigger stages, Hold type */
            const int pic = ui_settings_row_of(UI_PAGE_CONTROLS, UI_OPT_BUTTON_PICTURES);
            const int hold = ui_settings_row_of(UI_PAGE_CONTROLS, UI_OPT_HOLD_TYPE);
            CHECK(pic >= 0 && row >= 0 && hold >= 0 && lt_ext_prop(pic)->downItem == row &&
                      lt_ext_prop(row)->downItem == hold && lt_ext_prop(hold)->upItem == row,
                  "android %d, title %d: after Button pictures, before Hold type", android, title);
            /* Right: On in the live table at once */
            lt_ext_layout(ctlL)->curItem = row;
            press(LT_PAD_RIGHT);
            CHECK(b->trigger_stages == 1 &&
                      strcmp(ui_settings_value_text(UI_OPT_TRIGGER_STAGES), ui_str(UI_STR_ON)) == 0,
                  "android %d, title %d: Right: On", android, title);
            press(LT_PAD_TRIANGLE);
            CHECK(settle(mainL, 60), "android %d, title %d: Controls: back", android, title);
            path(p, sizeof(p), "settings_test.toml");
            {
                char *text = readFile(p);
                const int n = inputLines(text, first, sizeof(first));
                CHECK(n == 1 && strcmp(first, "trigger_stages = true") == 0,
                      "android %d, title %d: the save writes trigger_stages alone (%d lines, "
                      "first \"%s\")",
                      android, title, n, first);
                free(text);
            }
            ico_input_reload_bindings(b);
            CHECK(b->trigger_stages == 1, "android %d, title %d: read back On", android, title);
            ui_settings_step(UI_OPT_TRIGGER_STAGES, -1);
            CHECK(b->trigger_stages == 0, "android %d, title %d: Off again", android, title);
            CHECK(ui_settings_save() == 0, "save");
        }
    }
    ico_video_set_android(0);

    /* a hidden row keeps its value: On in the file, no pad */
    useConfig("version = 1\n[input]\ntrigger_stages = true\n");
    IcoBindings *b = ico_input_live_bindings();
    ico_input_reload_bindings(b);
    ico_pad_caps_apply_fake("");
    const int mainL = enterMainKeep(0);
    openPage(mainL, 4, UI_PAGE_CONTROLS);
    CHECK(!rowShown(UI_OPT_TRIGGER_STAGES) && b->trigger_stages == 1 &&
              strcmp(ui_settings_value_text(UI_OPT_TRIGGER_STAGES), ui_str(UI_STR_ON)) == 0,
          "no pad: hidden, still On");
    press(LT_PAD_TRIANGLE);
    CHECK(settle(mainL, 60), "Controls: back");
    CHECK(ui_settings_save() == 0, "save");
    path(p, sizeof(p), "settings_test.toml");
    {
        IcoToml *t = ico_toml_load(p);
        CHECK(t != NULL && ico_toml_get_bool(t, "input.trigger_stages", 0) == 1,
              "the hidden row's value saved as it was");
        if (t) {
            ico_toml_free(t);
        }
    }

    /* the environment's fake (ICO_PAD_FAKE), read again after the reset */
    setEnv(ICO_PAD_CAPS_FAKE_ENV, "xboxone+axis");
    ico_pad_caps_reset();
    CHECK(ui_settings_opt_shown(UI_OPT_TRIGGER_STAGES), "ICO_PAD_FAKE=xboxone+axis: shown");
    setEnv(ICO_PAD_CAPS_FAKE_ENV, "switch_pro+button");
    ico_pad_caps_reset();
    CHECK(!ui_settings_opt_shown(UI_OPT_TRIGGER_STAGES), "ICO_PAD_FAKE=switch_pro+button: hidden");
    setEnv(ICO_PAD_CAPS_FAKE_ENV, NULL);
    ico_pad_caps_reset();
    ico_pad_caps_apply_fake("");
    ui_settings_set_trigger_stages_query(NULL);
    useConfig("version = 1\n");
    ico_input_reload_bindings(b);
}

static int fakeTouch(void)
{
    return 1;
}

/* the fullest Controls page (with the Light bar row too): twenty-two rows fit in
   every language, the three community translations included (UI_LANG_TABLES;
   their missing strings read in English) */
static void testPageFits(void)
{
    useConfig("version = 1\n");
    ico_video_set_android(0);
    ui_settings_set_touch_query(fakeTouch);
    ui_settings_set_trigger_stages_query(ico_pad_caps_any_axis_trigger);
    ui_settings_set_light_query(ico_pad_caps_any_rgb_light);
    ico_pad_caps_apply_fake("ps5+light+axis");
    stage_no = 11;
    int langs = 0;
    for (int lang = UI_LANG_EN; lang < UI_LANG_TABLES; lang++) {
        ui_set_language((UiLang)lang);
        CHECK(ui_get_language() == (UiLang)lang, "language %d taken", lang);
        langs++;
        const int mainL = enterMain(0);
        openPage(mainL, 4, UI_PAGE_CONTROLS);
        for (int k = 0; k < 4; k++) {
            frame(0);
        }
        int labels[24], opts[24], shown = 0;
        const int n = ui_settings_page_rows(UI_PAGE_CONTROLS, labels, opts, NULL, 24);
        for (int j = 0; j < n; j++) {
            shown += ui_settings_row_shown(labels[j]);
        }
        CHECK(n == 22 && shown == 22, "language %d: Controls shows twenty-two rows (%d of %d)",
              lang, shown, n);
        checkPageFits(UI_PAGE_CONTROLS, "Controls, twenty-two rows");
        press(LT_PAD_TRIANGLE);
        CHECK(settle(mainL, 60), "language %d: Controls: back", lang);
    }
    CHECK(langs == 11 && UI_LANG_TABLES == 11, "the page fit in all %d languages", langs);
    ui_set_language(UI_LANG_EN);
    ui_settings_set_touch_query(NULL);
    ui_settings_set_trigger_stages_query(NULL);
    ui_settings_set_light_query(NULL);
    ico_pad_caps_apply_fake("");
    stage_no = 0;
    ui_settings_reset();
    useConfig("version = 1\n");
}

static void testRemapNames(void)
{
    IcoBindings *b = ico_input_live_bindings();
    UiRemapCapture c;
    char buf[160], want[160];

    useConfig("version = 1\n");
    ico_input_reload_bindings(b);
    enterMain(0);
    /* off: L2 and R2 as before */
    ui__remap_sources_text(b, ICO_T_L2, 1, buf, sizeof(buf));
    CHECK(strcmp(buf, ui_str(UI_STR_PAD_L2)) == 0, "off: L2 (%s)", buf);
    /* on: the half pulls */
    b->trigger_stages = 1;
    ui__remap_sources_text(b, ICO_T_L2, 1, buf, sizeof(buf));
    CHECK(strcmp(buf, ui_str(UI_STR_PAD_L2_HALF)) == 0, "on: L2 (half) (%s)", buf);
    ui__remap_sources_text(b, ICO_T_R2, 1, buf, sizeof(buf));
    CHECK(strcmp(buf, ui_str(UI_STR_PAD_R2_HALF)) == 0, "on: R2 (half) (%s)", buf);
    /* the capture binds a full pull and an extra button */
    ui_remap_capture_start(&c, ICO_T_CIRCLE);
    ico_input_note_press(ICO_SRC_PAD, ICO_GP_RTRIGGER_FULL);
    CHECK(ui_remap_capture_step(&c, b) == UI_CAPTURE_BOUND &&
              b->gp[ICO_T_CIRCLE][0] == ICO_GP_RTRIGGER_FULL,
          "the right full pull on Circle");
    ui__remap_sources_text(b, ICO_T_CIRCLE, 1, buf, sizeof(buf));
    CHECK(strcmp(buf, ui_str(UI_STR_PAD_R2_FULL)) == 0, "Circle: R2 (full) (%s)", buf);
    for (int i = 0; i < 30; i++) {
        frame(0); /* the capture's cool-down */
    }
    ui_remap_capture_start(&c, ICO_T_L1);
    ico_input_note_press(ICO_SRC_PAD, ICO_GP_MISC3);
    CHECK(ui_remap_capture_step(&c, b) == UI_CAPTURE_BOUND && b->gp[ICO_T_L1][0] == ICO_GP_MISC3,
          "an extra button on L1");
    ui__remap_sources_text(b, ICO_T_L1, 1, buf, sizeof(buf));
    CHECK(strcmp(buf, ui_str(UI_STR_PAD_MISC3)) == 0, "L1: Extra 3 (%s)", buf);
    /* two sources on a row: the names joined as before */
    CHECK(ico_bindings_set(b, "pad.r1", "rightshoulder, lefttrigger_full") == 0, "pad.r1");
    ui__remap_sources_text(b, ICO_T_R1, 1, buf, sizeof(buf));
    snprintf(want, sizeof(want), "%s, %s", ui_str(UI_STR_PAD_R1), ui_str(UI_STR_PAD_L2_FULL));
    CHECK(strcmp(buf, want) == 0, "R1: %s (want %s)", buf, want);
    CHECK(strcmp(ui__pad_source_name(NULL, ICO_GP_LTRIGGER), ui_str(UI_STR_PAD_L2)) == 0 &&
              strcmp(ui__pad_source_name(b, 0), "?") == 0 &&
              strcmp(ui__pad_source_name(b, ICO_GP_COUNT), "?") == 0,
          "no table: as off; out of range");
    /* every language: half and full name L2 and differ */
    for (int lang = 0; lang < UI_LANG_TABLES; lang++) {
        ui_set_language((UiLang)lang);
        const char *h = ui_str(UI_STR_PAD_L2_HALF), *f = ui_str(UI_STR_PAD_L2_FULL);
        CHECK(h != NULL && f != NULL && strstr(h, "L2") != NULL && strstr(f, "L2") != NULL &&
                  strcmp(h, f) != 0 && strstr(ui_str(UI_STR_PAD_R2_HALF), "R2") != NULL &&
                  strstr(ui_str(UI_STR_PAD_R2_FULL), "R2") != NULL,
              "language %d: half and full (%s, %s)", lang, h ? h : "", f ? f : "");
        CHECK(strcmp(ui_str(UI_STR_PAD_MISC1), ui_str(UI_STR_PAD_MISC2)) != 0,
              "language %d: the extra buttons differ", lang);
    }
    ui_set_language(UI_LANG_EN);
    useConfig("version = 1\n");
    ico_input_reload_bindings(b);
}

/* the overrides of the eleven pieces as a string of digits (PAD_GLYPHS_SRC_*:
   0 none, 1 L, 2 R), in pad_glyphs.h's order: Cross, Circle, Square,
   Triangle, L1, R1, L2, R2, L3, R3, Select */
static const char *overrides(void)
{
    static char out[PAD_GLYPHS_PIECES + 1];
    for (int g = 0; g < PAD_GLYPHS_PIECES; g++) {
        out[g] = (char)('0' + pad_glyphs_source_override(g));
    }
    out[PAD_GLYPHS_PIECES] = '\0';
    return out;
}

static void testFullPull(void)
{
    char p[1100];
    static char logText[16384];
    static const char kOn[] = "controls: button pictures: R1 shows the full-pull R picture "
                              "(righttrigger_full is its first controller button, Trigger stages "
                              "On)";

    /* the pad, through the environment's fake: a PS5 pad with analog triggers */
    setEnv(ICO_PAD_CAPS_FAKE_ENV, "ps5+axis");
    ico_pad_caps_reset();
    ui_settings_set_trigger_stages_query(ico_pad_caps_any_axis_trigger);
    useConfig("version = 1\n");
    IcoBindings *b = ico_input_live_bindings();
    ico_input_reload_bindings(b);
    ico_pad_kind_reset();
    ui__pads_reset();
    path(p, sizeof(p), "settings_stages_full_pull.log");
    fflush(stderr);
    const int saved = dup(2);
    CHECK(freopen(p, "w", stderr) != NULL, "stderr to %s", p);

    /* R1 on the right trigger's full pull, a controller pressed; Trigger
       stages Off: nothing */
    CHECK(ico_bindings_set(b, "pad.r1", "righttrigger_full") == 0 &&
              ico_bindings_pad_first_source(b, ICO_T_R1) == ICO_GP_RTRIGGER_FULL,
          "R1 on righttrigger_full");
    ico_input_note_pad_kind(ICO_PAD_KIND_PLAYSTATION, "ps5");
    ui_settings_pads_frame();
    CHECK(b->trigger_stages == 0 && strcmp(overrides(), "00000000000") == 0 &&
              ui__pads_full_changes() == 0,
          "Trigger stages Off: no full-pull picture (%s)", overrides());

    /* Trigger stages On by its row (shown: the fake pad's triggers are analog) */
    const int mainL = enterMain(1);
    const int ctlL = openPage(mainL, 4, UI_PAGE_CONTROLS);
    const int row = ui_settings_row_of(UI_PAGE_CONTROLS, UI_OPT_TRIGGER_STAGES);
    CHECK(row >= 0 && ui_settings_row_shown(row), "ICO_PAD_FAKE=ps5+axis: the row shown");
    lt_ext_layout(ctlL)->curItem = row;
    press(LT_PAD_RIGHT);
    CHECK(b->trigger_stages == 1, "Right: Trigger stages On");
    press(LT_PAD_TRIANGLE);
    CHECK(settle(mainL, 60), "Controls: back");
    ui_settings_pads_frame();
    CHECK(strcmp(overrides(), "00000200000") == 0 &&
              ui__pads_full_pull(5) == PAD_GLYPHS_SRC_R_FULL && pad_glyphs_draws(5) &&
              ui__pads_full_changes() == 1 && strcmp(ui__pads_full_line(), kOn) == 0,
          "On, a controller last: R1 shows the full-pull R picture (%s, %u changes, \"%s\")",
          overrides(), ui__pads_full_changes(), ui__pads_full_line());
    ui_settings_pads_frame();
    CHECK(ui__pads_full_changes() == 1, "the next frame: no change");

    /* the full pull second: not R1's first controller button */
    ico_bindings_set(b, "pad.r1", "rightshoulder, righttrigger_full");
    ui_settings_pads_frame();
    CHECK(strcmp(overrides(), "00000000000") == 0 && ui__pads_full_changes() == 2 &&
              strstr(ui__pads_full_line(), "R1 shows its own picture again") != NULL &&
              strstr(ui__pads_full_line(), "(its first controller button is no full pull)") != NULL,
          "the full pull second: none (%s, \"%s\")", overrides(), ui__pads_full_line());
    ico_bindings_set(b, "pad.r1", "righttrigger_full");
    ui_settings_pads_frame();
    CHECK(strcmp(overrides(), "00000200000") == 0 && ui__pads_full_changes() == 3,
          "first again: the picture back");

    /* a key, a mouse button, a touch: cleared; the controller: back */
    static const char *const kOther[3] = {"keyboard", "mouse", "touch"};
    for (int i = 0; i < 3; i++) {
        ico_input_note_pad_kind(ICO_PAD_KIND_PLAYSTATION, kOther[i]);
        ui_settings_pads_frame();
        CHECK(strcmp(overrides(), "00000000000") == 0 &&
                  ui__pads_full_changes() == (unsigned)(4 + 2 * i) &&
                  strstr(ui__pads_full_line(),
                         "(the keyboard, the mouse or the touch screen was used last)") != NULL,
              "a %s press: cleared (%s, \"%s\")", kOther[i], overrides(), ui__pads_full_line());
        ico_input_note_pad_kind(ICO_PAD_KIND_XBOX, "xboxone");
        ui_settings_pads_frame();
        CHECK(strcmp(overrides(), "00000200000") == 0 &&
                  ui__pads_full_changes() == (unsigned)(5 + 2 * i) &&
                  strcmp(ui__pads_full_line(), kOn) == 0,
              "after the %s, a controller's press: back (%s)", kOther[i], overrides());
    }

    /* any style: Xbox chosen, then PlayStation; the override stays */
    static const int kStyle[2] = {ICO_BUTTON_PICTURES_XBOX, ICO_BUTTON_PICTURES_PLAYSTATION};
    for (int i = 0; i < 2; i++) {
        ico_opt_set_button_pictures(kStyle[i]);
        ui_settings_pads_frame();
        CHECK(pad_glyphs_style() == kStyle[i] && strcmp(overrides(), "00000200000") == 0 &&
                  pad_glyphs_draws(5) && ui__pads_full_changes() == 9,
              "style %s: still the full-pull R picture on R1 (%s)",
              pad_glyphs_style_name(kStyle[i]), overrides());
    }
    ico_opt_set_button_pictures(ICO_BUTTON_PICTURES_AUTO);

    /* L2 on the left trigger's full pull: the L picture */
    ico_bindings_set(b, "pad.l2", "lefttrigger_full");
    ui_settings_pads_frame();
    CHECK(strcmp(overrides(), "00000210000") == 0 && ui__pads_full_changes() == 10 &&
              strstr(ui__pads_full_line(), "L2 shows the full-pull L picture (lefttrigger_full") !=
                  NULL,
          "L2 on lefttrigger_full: the L picture (%s, \"%s\")", overrides(), ui__pads_full_line());

    /* Trigger stages Off: both end, with why */
    ui_settings_step(UI_OPT_TRIGGER_STAGES, -1);
    CHECK(b->trigger_stages == 0, "Trigger stages Off again");
    ui_settings_pads_frame();
    CHECK(strcmp(overrides(), "00000000000") == 0 && ui__pads_full_changes() == 12 &&
              strstr(ui__pads_full_line(), "(Trigger stages Off)") != NULL,
          "Trigger stages Off: none (%s, \"%s\")", overrides(), ui__pads_full_line());

    /* the log: one line a change */
    fflush(stderr);
    dup2(saved, 2);
    close(saved);
    clearerr(stderr);
    FILE *f = fopen(p, "rb");
    size_t got = 0;
    if (f != NULL) {
        got = fread(logText, 1, sizeof(logText) - 1, f);
        fclose(f);
    }
    logText[got] = '\0';
    int lines = 0, onLines = 0;
    for (const char *q = logText; (q = strstr(q, "controls: button pictures: ")) != NULL; q++) {
        const char *eol = strchr(q, '\n');
        char one[256];
        snprintf(one, sizeof(one), "%.*s", (int)(eol ? eol - q : (long)strlen(q)), q);
        if (strstr(one, "full-pull") != NULL) {
            lines++;
            onLines += strncmp(q, kOn, sizeof(kOn) - 1) == 0;
        }
    }
    CHECK(lines == 12 && onLines == 5 && strstr(logText, ", change 12\n") != NULL,
          "one log line a change: %d (12), %d of them R1's start (5)", lines, onLines);

    ico_bindings_set(b, "pad.r1", "rightshoulder");
    ico_bindings_set(b, "pad.l2", "lefttrigger");
    ui__pads_reset();
    ico_pad_kind_reset();
    setEnv(ICO_PAD_CAPS_FAKE_ENV, NULL);
    ico_pad_caps_reset();
    ico_pad_caps_apply_fake("");
    ui_settings_set_trigger_stages_query(NULL);
    useConfig("version = 1\n");
    ico_input_reload_bindings(b);
}

int main(int argc, char **argv)
{
    snprintf(s_dir, sizeof(s_dir), "%s", argc > 1 ? argv[1] : ".");
    setEnv("LC_ALL", NULL);
    setEnv("LANG", "en_GB.UTF-8");
    setEnv(ICO_PAD_CAPS_FAKE_ENV, NULL);
    if (argc > 2) {
        /* the other discs: the rows and the names on their numbers */
        CHECK(ico_region_select(argv[2]) == 0, "the %s region", argv[2]);
        testRows();
        testRemapNames();
        CHECK(ico_region_select("pal") == 0, "the European region again");
        printf("settings_stages_test %s: %s\n", argv[2], failures ? "failed" : "ok");
        return failures ? 1 : 0;
    }
    testRows();
    testPageFits();
    testRemapNames();
    testFullPull();
    if (failures) {
        printf("settings_stages_test: %d failure(s)\n", failures);
        return 1;
    }
    printf("settings_stages_test: ok\n");
    return 0;
}
