/* settings_free_move_test.c: Options > Developer > Free movement's note
 * (issue 277) over the shared fixture (settings_fixture.h): while the row is
 * on, L3 is its own, and the note says that Look at Yorda waits for it.
 * - the row's note is UI_STR_OPT_FREE_MOVEMENT_NOTE, with the row Off and On;
 * - in each of the eight tables it names L3 and the Look at Yorda row by the
 *   name that table gives the row; a community translation without words of
 *   its own shows the English note;
 * - the note row shows those words in every language (European run);
 * - it fits two lines whole in every language at this disc's lettering.
 * CPU only.  Exit 0 on success, 1 on a failure. */
#include "settings_fixture.h"
#include "ico_rows.h"

/* a text without its blanks and line breaks (a wrapped note's compare) */
static void noBlanks(const char *in, char *out, size_t n)
{
    size_t k = 0;
    for (; *in != '\0' && k + 1 < n; in++) {
        if (*in != ' ' && *in != '\n') {
            out[k++] = *in;
        }
    }
    out[k] = '\0';
}

static int hasWords(const char *text, const char *words)
{
    char a[512], b[512];
    noBlanks(text, a, sizeof(a));
    noBlanks(words, b, sizeof(b));
    return b[0] != '\0' && strstr(a, b) != NULL;
}

/* what the note must say in language lang, in text */
static void checkSays(int lang, const char *what, const char *text)
{
    /* the table the words come from: English where a translation has none */
    const char *note = ui_str_in((UiLang)lang, UI_STR_OPT_FREE_MOVEMENT_NOTE);
    const int english = strcmp(note, ui_str_in(UI_LANG_EN, UI_STR_OPT_FREE_MOVEMENT_NOTE)) == 0;
    CHECK(hasWords(text, "L3"), "%s, language %d: names L3 (%s)", what, lang, text);
    if (lang < UI_LANG_COMMUNITY_FIRST || english) {
        const char *look = ui_str_in(english ? UI_LANG_EN : (UiLang)lang, UI_STR_OPT_YORDA_LOOK);
        CHECK(hasWords(text, look), "%s, language %d: names the row \"%s\" (%s)", what, lang, look,
              text);
    }
}

static void testNote(int rows)
{
    stage_no = 11;
    for (int lang = UI_LANG_EN; lang < UI_LANG_TABLES; lang++) {
        const int mainL = enterMain(0);
        /* the pages take the menus' language from this option every frame
           (ui_settings_apply_language), and enterMain reads a fresh file */
        ico_opt_set_ui_language(lang);
        ico_opt_set_developer_mode(1);
        const int devL = openPage(mainL, -1, UI_PAGE_DEVELOPER);
        const int row = ui_settings_row_of(UI_PAGE_DEVELOPER, UI_OPT_FREE_MOVEMENT);
        const int note = ui_settings_note_row_of(UI_PAGE_DEVELOPER, UI_OPT_FREE_MOVEMENT);
        CHECK(row >= 0 && note >= 0, "language %d: the row and its note", lang);
        if (row < 0 || note < 0) {
            break;
        }
        lt_ext_layout(devL)->curItem = row;
        for (int on = 0; on < 2 && rows; on++) {
            ico_free_movement_set(on);
            for (int k = 0; k < 4; k++) {
                frame(0); /* the page refreshes */
            }
            CHECK(ui_get_language() == (UiLang)lang, "language %d in force", lang);
            CHECK(hasWords(lt_ext_row_text(note), ui_str(UI_STR_OPT_FREE_MOVEMENT_NOTE)),
                  "language %d, row %d: the whole note (%s)", lang, on, lt_ext_row_text(note));
            checkSays(lang, on ? "the row On" : "the row Off", lt_ext_row_text(note));
        }
        ico_free_movement_set(0);
        /* this disc's lettering, whatever language the page came up in */
        ui_set_language((UiLang)lang);
        char buf[256];
        const unsigned len = ui_settings_wrap_note(UI_STR_OPT_FREE_MOVEMENT_NOTE, buf, sizeof(buf));
        const char *nl = strchr(buf, '\n');
        CHECK(len < sizeof(buf) - 1, "language %d: %u bytes, under the buffer", lang, len);
        CHECK(nl == NULL || strchr(nl + 1, '\n') == NULL, "language %d: at most two lines (%s)",
              lang, buf);
        checkSays(lang, "the wrapped note", buf);
        press(LT_PAD_TRIANGLE);
        CHECK(settle(mainL, 60), "language %d: Developer: back", lang);
        ico_opt_set_developer_mode(0);
    }
    ico_opt_set_ui_language(-1);
    ui_set_language(UI_LANG_EN);
    stage_no = 0;
    ui_settings_reset();
    useConfig("version = 1\n");
}

int main(int argc, char **argv)
{
    snprintf(s_dir, sizeof(s_dir), "%s", argc > 1 ? argv[1] : ".");
    setEnv("LC_ALL", NULL);
    setEnv("LANG", "en_GB.UTF-8");
    if (argc > 2) {
        /* the other discs: the note at their lettering */
        CHECK(ico_region_select(argv[2]) == 0, "the %s region", argv[2]);
        testNote(0);
        CHECK(ico_region_select("pal") == 0, "the European region again");
        printf("settings_free_move_test %s: %s\n", argv[2], failures ? "failed" : "ok");
        return failures ? 1 : 0;
    }
    testNote(1);
    if (failures) {
        printf("settings_free_move_test: %d failure(s)\n", failures);
        return 1;
    }
    printf("settings_free_move_test: ok\n");
    return 0;
}
