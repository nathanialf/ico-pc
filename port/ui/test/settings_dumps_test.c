/* settings_dumps_test.c: the bug-report dumps folder by its full path
 * (settings_dumps.c), over the shared fixture (settings_fixture.h) with a
 * fake handler and made-up paths:
 * - the row's note, the popup after its press and the notice after F12 name
 *   the folder the host gave, whole, in every language; a path of any other
 *   system reads the same way (a drive and backslashes, Android's); without
 *   a host's path the bare name;
 * - ChromeOS's sentence only when the host says the folder is hidden, in all
 *   three, after the path; it names the Files app's shortcut and no
 *   Terminal, shutdown or command;
 * - a path of 120 characters with one space: every line inside the note's
 *   width and the popup's box, the note above the screen's edge and under
 *   the page's rows, the popup's box on the screen; one longer than the
 *   note can hold shows its end after three dots;
 * - the notice after F12 is not queued twice while it is up, and is held
 *   UI_DUMPS_SAVED_SECONDS;
 * - a break of the text's own starts a new line for the wrap, and a value
 *   longer than 95 bytes goes whole into its text (settings.c fmtText);
 * - the other discs (argv[2]): all of it with their lettering.
 * CPU only.  Exit 0 on success, 1 on a failure. */
#include "settings_fixture.h"
#include "popup.h"
#include "settings_backup.h" /* ui__settings_fmt */
#include "settings_dumps.h"
#include "settings_newgame.h" /* UI__NOTE_SIZE */
#include "settings_wrap.h"

#define NOTE_W 580.0f
/* field lines between Back's descenders and the note's capitals: neither's
   outline reaches the other's letters (menu_font.h UI_MENU_RIM_Y, with its
   spare texel); outlines may meet, as they do between two rows */
#define NOTE_GAP ((float)UI_MENU_RIM_Y)

static const char kChromebook[] = "/home/a_player/.local/share/ico-pc/ico-pc/dumps";
static const char kWindows[] = "C:\\Users\\A Player\\AppData\\Roaming\\ico-pc\\ico-pc\\dumps";
static const char kAndroid[] = "/storage/emulated/0/Android/data/com.defnf.icopc/files/dumps";
/* 120 characters, one space */
static const char kLong[] = "/home/a_player_with_a_long_name/.local/share/Games and_saves/"
                            "a_rather_long_folder_name_for_the_game/ico-pc/folders/dumps";

static int s_armed;
/* the least gap and the smallest note seen */
static float s_gap = 1000.0f, s_size = 1000.0f;
/* the same gap between two rows of the page, for the printed line */
static float s_rows;

static void fakeArm(void)
{
    s_armed++;
}

/* s without its line breaks */
static const char *flat(const char *s)
{
    static char out[4096];
    size_t n = 0;
    for (; *s != '\0' && n + 1 < sizeof(out); s++) {
        if (*s != '\n') {
            out[n++] = *s;
        }
    }
    out[n] = '\0';
    return out;
}

/* p as it reads in a text without line breaks: a break at a space takes it */
static int names(const char *text, const char *p)
{
    char want[1024];
    size_t n = 0;
    if (strstr(flat(text), p) != NULL) {
        return 1;
    }
    for (; *p != '\0' && n + 1 < sizeof(want); p++) {
        if (*p != ' ') {
            want[n++] = *p;
        }
    }
    want[n] = '\0';
    return strstr(flat(text), want) != NULL;
}

/* the ChromeOS sentence's shortcut is in the text */
static int tellsHidden(const char *text)
{
    static const char kKeys[] = "+ .";
    char joined[1024];
    size_t n = 0;
    for (; *text != '\0' && n + 1 < sizeof(joined); text++) {
        joined[n++] = *text == '\n' ? ' ' : *text;
    }
    joined[n] = '\0';
    return strstr(joined, kKeys) != NULL;
}

static void linesFit(const char *what, int lang, const char *text, float size, float width)
{
    char line[1024];
    for (const char *s = text;;) {
        const size_t n = strcspn(s, "\n");
        snprintf(line, sizeof(line), "%.*s", (int)n, s);
        CHECK(ui_measure_menu_text(size, line) <= width + 0.01f,
              "%s, language %d: a line is %.1f wide of %.1f (%s)", what, lang,
              (double)ui_measure_menu_text(size, line), (double)width, line);
        if (s[n] == '\0') {
            break;
        }
        s += n + 1;
    }
}

/* the popup on show: its box on the screen, its lines in the box */
static void popupFits(const char *what, int lang)
{
    float r[4] = {0}, bottom = 0.0f, asc = 0.0f, desc = 0.0f;
    if (!ui_popup_active()) {
        CHECK(0, "%s, language %d: no popup", what, lang);
        return;
    }
    for (int i = 0; i < ui_popup_slide_vsyncs() + 2; i++) {
        ui_popup_vsync();
    }
    CHECK(ui_popup_panel(r) != 0, "%s, language %d: the box is up", what, lang);
    CHECK(r[0] >= 0.0f && r[2] <= 640.0f && r[1] >= 2.0f && r[3] <= 450.0f,
          "%s, language %d: the box %.1f %.1f %.1f %.1f", what, lang, (double)r[0], (double)r[1],
          (double)r[2], (double)r[3]);
    linesFit(what, lang, ui_popup_title_shown(), UI_POPUP_TITLE_SIZE, UI_POPUP_BODY_WIDTH);
    linesFit(what, lang, ui_popup_body(), UI_POPUP_BODY_SIZE, UI_POPUP_BODY_WIDTH);
    CHECK(strlen(ui_popup_body()) + 1 < UI_POPUP_TEXT, "%s, language %d: the body is whole", what,
          lang);
    ui_menu_font_metrics(UI_POPUP_TITLE_SIZE, &asc, &desc, NULL);
    (void)ui_menu_text_span(UI_POPUP_BODY_SIZE, ui_popup_body(), UI_VALIGN_TOP, NULL, &bottom);
    CHECK(r[1] + UI_POPUP_PAD_Y + asc + desc + UI_POPUP_GAP_Y + bottom <= r[3] + 0.01f,
          "%s, language %d: the last line is in the box", what, lang);
}

/* the three texts for one folder in every language */
static void checkFolder(const char *what, const char *folder, int hidden, int fullNote)
{
    const char *said = folder != NULL ? folder : "dumps";
    ui_settings_set_frame_dump_handler(fakeArm);
    ui_settings_set_dumps_folder(folder, hidden);
    useConfig("version = 1\n");
    const int mainL = enterMain(1);
    const int row = ui_settings_row_of(UI_PAGE_MAIN, UI_OPT_REPORT_PICTURE);
    const int back = ui_settings_row_of(UI_PAGE_MAIN, UI_OPT_BACK);
    const int note = ui_settings_note_row_of(UI_PAGE_MAIN, UI_OPT_REPORT_PICTURE);
    CHECK(row >= 0 && back >= 0 && note >= 0, "%s: the rows (%d, %d, %d)", what, row, back, note);
    if (row < 0 || back < 0 || note < 0) {
        return;
    }
    for (int lang = 0; lang < UI_LANG_TABLES; lang++) {
        float top = 0.0f, bottom = 0.0f;
        ui_popup_reset();
        ico_opt_set_ui_language(lang);
        lt_ext_layout(mainL)->curItem = row;
        frame(0);
        frame(0);
        const char *text = lt_ext_row_text(note);
        const int n = lt_ext_row_text_lines(note, &top, &bottom);
        CHECK(names(text, said), "%s, language %d: the note names the folder (%s)", what, lang,
              text);
        CHECK(strstr(text, "%s") == NULL, "%s, language %d: the note is filled in", what, lang);
        CHECK(tellsHidden(text) == (hidden && fullNote) || (hidden && !fullNote),
              "%s, language %d: ChromeOS's sentence in the note (%s)", what, lang, text);
        linesFit(what, lang, text, lt_ext_row_size(note), NOTE_W);
        CHECK(n >= 2 && bottom <= (float)LT_EXT_SCREEN_BOTTOM - 3.0f,
              "%s, language %d: the note's %d lines end on line %.1f", what, lang, n,
              (double)bottom);
        CHECK(lt_ext_prop(back)->dispY + lt_ext_prop(back)->dispH / 2 <= lt_ext_prop(note)->dispY,
              "%s, language %d: the note (from %d) is under Back (%d)", what, lang,
              lt_ext_prop(note)->dispY, lt_ext_prop(back)->dispY);

        {
            /* and the lettering itself: the note's first line under Back's */
            float backTop = 0.0f, backBottom = 0.0f;
            (void)lt_ext_row_text_lines(back, &backTop, &backBottom);
            s_rows = UI_SETTINGS_WIN_PITCH - (backBottom - backTop);
            CHECK(top - backBottom >= NOTE_GAP,
                  "%s, language %d: the note's letters from %.1f, Back's to %.1f", what, lang,
                  (double)top, (double)backBottom);
            s_gap = top - backBottom < s_gap ? top - backBottom : s_gap;
            s_size = lt_ext_row_size(note) < s_size ? lt_ext_row_size(note) : s_size;
        }

        /* the press */
        ui__dumps_armed();
        CHECK(strcmp(ui_popup_title(), ui_str(UI_STR_REPORT_PICTURE_ARMED)) == 0 &&
                  names(ui_popup_body(), said) && tellsHidden(ui_popup_body()) == hidden,
              "%s, language %d: the press's popup (%s)", what, lang, ui_popup_body());
        popupFits(what, lang);
        ui_popup_reset();

        /* F12 */
        ui_settings_dumps_saved();
        CHECK(strcmp(ui_popup_title(), ui_str(UI_STR_REPORT_PICTURE_SAVED)) == 0 &&
                  names(ui_popup_body(), said) && tellsHidden(ui_popup_body()) == hidden,
              "%s, language %d: the notice after F12 (%s)", what, lang, ui_popup_body());
        popupFits(what, lang);
        ui_popup_reset();
    }
    ico_opt_set_ui_language(-1);
    frame(0);
}

static void testRowPress(void)
{
    ui_settings_set_frame_dump_handler(fakeArm);
    ui_settings_set_dumps_folder(kChromebook, 1);
    useConfig("version = 1\n");
    const int mainL = enterMain(1);
    lt_ext_layout(mainL)->curItem = ui_settings_row_of(UI_PAGE_MAIN, UI_OPT_REPORT_PICTURE);
    frame(0);
    ui_popup_reset();
    s_armed = 0;
    press(lt_ext_confirm_button());
    CHECK(s_armed == 1 && names(ui_popup_body(), kChromebook),
          "the row's press arms once (%d) and its popup names the folder (%s)", s_armed,
          ui_popup_body());
    ui_popup_reset();
}

static void testNotice(void)
{
    ui_settings_set_dumps_folder(kWindows, 0);
    ui_popup_reset();
    ui_popup_set_clock(NULL);
    ui_popup_set_vsync_hz(50);
    ui_settings_dumps_saved();
    ui_settings_dumps_saved();
    int n = 0;
    while (ui_popup_active() && n < 5000) {
        ui_popup_vsync();
        n++;
    }
    CHECK(n == 2 * ui_popup_slide_vsyncs() + 50 * UI_DUMPS_SAVED_SECONDS,
          "one notice, held %d s (%d vsyncs)", UI_DUMPS_SAVED_SECONDS, n);
}

/* a folder too deep for the note: its end, after three dots */
static void testTooLong(void)
{
    char p[600] = "/first";
    while (strlen(p) < 500) {
        strcat(p, "/another_folder");
    }
    strcat(p, "/dumps");
    ui_settings_set_frame_dump_handler(fakeArm);
    ui_settings_set_dumps_folder(p, 1);
    useConfig("version = 1\n");
    const int mainL = enterMain(1);
    const int note = ui_settings_note_row_of(UI_PAGE_MAIN, UI_OPT_REPORT_PICTURE);
    float bottom = 0.0f;
    lt_ext_layout(mainL)->curItem = ui_settings_row_of(UI_PAGE_MAIN, UI_OPT_REPORT_PICTURE);
    frame(0);
    frame(0);
    (void)lt_ext_row_text_lines(note, NULL, &bottom);
    CHECK(names(lt_ext_row_text(note), "\xE2\x80\xA6/another_folder") &&
              names(lt_ext_row_text(note), "another_folder/dumps") &&
              strstr(lt_ext_row_text(note), "/first") == NULL &&
              bottom <= (float)LT_EXT_SCREEN_BOTTOM - 3.0f,
          "the note shows the path's end (%s)", lt_ext_row_text(note));
    ui_popup_reset();
    ui_settings_dumps_saved();
    CHECK(names(ui_popup_body(), "another_folder/dumps") &&
              names(ui_popup_body(), "\xE2\x80\xA6/another_folder"),
          "the notice shows the path's end (%s)", ui_popup_body());
    popupFits("too long", 0);
    ui_popup_reset();
}

/* the sentence asks for nothing but the shortcut */
static void testSentence(void)
{
    static const char *const kNever[] = {"Terminal", "terminal", "sudo", "Shut down", "Restart"};
    for (int lang = 0; lang < UI_LANG_TABLES; lang++) {
        const char *s = ui_str_in((UiLang)lang, UI_STR_REPORT_PICTURE_HIDDEN);
        CHECK(tellsHidden(s), "language %d: the shortcut is named (%s)", lang, s);
        for (unsigned i = 0; i < sizeof(kNever) / sizeof(kNever[0]); i++) {
            CHECK(strstr(s, kNever[i]) == NULL, "language %d: no \"%s\" (%s)", lang, kNever[i], s);
        }
    }
}

static void testHelpers(void)
{
    char out[512], text[512];
    /* a second line of its own is measured alone: the first line's last
       space is not where it breaks */
    ui__settings_wrap_text("one two\nthree", UI__NOTE_SIZE,
                           ui_measure_menu_text(UI__NOTE_SIZE, "one two") + 1.0f, out, sizeof(out));
    CHECK(strcmp(out, "one two\nthree") == 0, "the text's own break is kept (%s)", out);
    ui__settings_fmt(UI_STR_REPORT_PICTURE_SAVED_BODY, "s", NULL, kLong, text, sizeof(text));
    CHECK(strlen(kLong) == 120 && strstr(text, kLong) != NULL, "a long value is whole (%s)", text);
}

int main(int argc, char **argv)
{
    snprintf(s_dir, sizeof(s_dir), "%s", argc > 1 ? argv[1] : ".");
    setEnv("LC_ALL", NULL);
    setEnv("LANG", "en_GB.UTF-8");
    if (argc > 2) {
        CHECK(ico_region_select(argv[2]) == 0, "the %s region", argv[2]);
    }
    checkFolder("no path", NULL, 0, 1);
    checkFolder("Windows", kWindows, 0, 1);
    checkFolder("Android", kAndroid, 0, 1);
    checkFolder("a Chromebook", kChromebook, 1, 1);
    checkFolder("Linux", kChromebook, 0, 1);
    checkFolder("120 characters", kLong, 0, 1);
    checkFolder("120 characters, hidden", kLong, 1, 0);
    testRowPress();
    testNotice();
    testTooLong();
    testSentence();
    testHelpers();
    ui_settings_set_dumps_folder(NULL, 0);
    ui_settings_set_frame_dump_handler(NULL);
    if (argc > 2) {
        CHECK(ico_region_select("pal") == 0, "the European region again");
    }
    printf(
        "settings_dumps_test: Back to the note %.1f lines at least (row to row %.1f), the note set at %.0f or more\n",
        (double)s_gap, (double)s_rows, (double)s_size);
    printf("settings_dumps_test%s%s: %s\n", argc > 2 ? " " : "", argc > 2 ? argv[2] : "",
           failures ? "failed" : "ok");
    return failures ? 1 : 0;
}
