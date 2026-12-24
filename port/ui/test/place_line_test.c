/*
 * port/ui/test/place_line_test.c
 *
 * ctest place_line: the log's place names (place_line.h): each stage from 3
 * to 38 the menu text table has a row for gives a name, no other does; the
 * end stage is the disc's own; the line with and without a name, the last
 * named place, the player's language beside the English word, the time since
 * the last change. CPU only, no game data.
 */
#include <stdio.h>
#include <string.h>

#include "../../core/region.h"
#include "place_line.h"

/* the game's layout table, which menu_text.c's drawing side names; nothing
   here draws */
char texProperty[64];

static int failures;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                    \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

static void is(const char *got, const char *want)
{
    if (strcmp(got, want) != 0) {
        printf("FAIL got:  %s\n     want: %s\n", got, want);
        failures++;
    }
}

int main(void)
{
    UiPlaceLine p = UI_PLACE_LINE_INIT;
    char t[320], want[320];
    const char *mill, *fr;
    int named = 0, plain = 0, first = 0;

    CHECK(ico_region_select("pal") == 0);
    for (int s = -5; s < 100; s++) {
        const char *n = ui_place_name(UI_LANG_EN, s);

        CHECK(n == NULL ||
              (n[0] != '\0' && (s == ico_region_cur()->stage_end || (s >= 3 && s <= 38))));
        named += n != NULL;
        first = n != NULL && first == 0 ? s : first;
        plain = n == NULL && s > first && first != 0 && plain == 0 ? s : plain;
    }
    CHECK(named > 10);
    CHECK(ui_place_name(UI_LANG_EN, ico_region_cur()->stage_end) ==
          ui_place_name(UI_LANG_EN, ico_region_cur()->area_name_end_as));
    /* before any named place */
    (void)ui_place_line(&p, UI_LANG_EN, 1, "title", 10.0, t, sizeof t);
    is(t, "place: stage 1 \"title\": no name on the save screen");
    mill = ui_place_name(UI_LANG_EN, first);
    fr = ui_place_name(UI_LANG_FR, first);
    CHECK(ui_place_line(&p, UI_LANG_EN, first, "a", 52.0, t, sizeof t) == (int)strlen(t));
    snprintf(want, sizeof want, "place: stage %d \"a\": %s, 42 s after the last change", first,
             mill);
    is(t, want);
    (void)ui_place_line(&p, UI_LANG_EN, plain, NULL, 53.0, t, sizeof t);
    snprintf(want, sizeof want,
             "place: stage %d \"\": no name on the save screen (the last named: %s, stage %d), 1 s "
             "after the last change",
             plain, mill, first);
    is(t, want);
    CHECK(strcmp(fr, mill) != 0);
    (void)ui_place_line(&p, UI_LANG_FR, first, "a", 54.0, t, sizeof t);
    snprintf(want, sizeof want, "place: stage %d \"a\": %s (\"%s\"), 1 s after the last change",
             first, mill, fr);
    is(t, want);
    /* another disc's end stage */
    CHECK(ico_region_select("jpn") == 0);
    CHECK(ui_place_name(UI_LANG_EN, ico_region_cur()->stage_end) ==
          ui_place_name(UI_LANG_EN, ico_region_cur()->area_name_end_as));
    printf("place_line_test: %s\n", failures ? "FAILED" : "ok");
    return failures != 0;
}
