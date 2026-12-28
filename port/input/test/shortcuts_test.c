/*
 * port/input/test/shortcuts_test.c
 *
 * The shortcuts' press latch (shortcuts.h): a press is latched once and
 * taken once, a held source gives nothing more, the take clears, a
 * release and a new press latch again, two presses before a take are one,
 * each bit apart, the positional bits ride with their presses; the
 * counts, the line limiter (first 8, then every 100th), the names, and the
 * sources' text with its `input: shortcuts:` line written once per change.
 */
#include <stdio.h>
#include <string.h>

#include "input.h"
#include "shortcuts.h"

static int failures;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                           \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

static void test_latch(void)
{
    unsigned pos = 99;

    ico_shortcuts_reset();
    CHECK(ico_shortcuts_take(&pos) == 0 && pos == 0);
    /* a press: one edge, latched once */
    CHECK(ico_shortcuts_note(1u, 0) == 1u);
    CHECK(ico_shortcuts_presses(0) == 1);
    /* held: nothing more, the latch still holds the one press */
    CHECK(ico_shortcuts_note(1u, 0) == 0);
    CHECK(ico_shortcuts_note(1u, 0) == 0);
    CHECK(ico_shortcuts_presses(0) == 1);
    CHECK(ico_shortcuts_take(&pos) == 1u && pos == 0);
    /* taken: cleared */
    CHECK(ico_shortcuts_take(&pos) == 0);
    /* still held after the take: nothing */
    CHECK(ico_shortcuts_note(1u, 0) == 0 && ico_shortcuts_take(NULL) == 0);
    /* let go, pressed again: a new press */
    CHECK(ico_shortcuts_note(0, 0) == 0);
    CHECK(ico_shortcuts_note(1u, 0) == 1u && ico_shortcuts_presses(0) == 2);
    /* two presses before a take: one */
    CHECK(ico_shortcuts_note(0, 0) == 0);
    CHECK(ico_shortcuts_note(1u, 0) == 1u);
    CHECK(ico_shortcuts_take(NULL) == 1u && ico_shortcuts_take(NULL) == 0);
    CHECK(ico_shortcuts_presses(0) == 3);
    /* each bit apart; the positional bit with its press, a later press of
       the same bit replacing it */
    CHECK(ico_shortcuts_note(0, 0) == 0);
    CHECK(ico_shortcuts_note(2u | 8u, 8u) == (2u | 8u));
    CHECK(ico_shortcuts_note(2u | 8u | 4u, 0) == 4u);
    CHECK(ico_shortcuts_take(&pos) == (2u | 4u | 8u) && pos == 8u);
    CHECK(ico_shortcuts_note(2u, 0) == 0); /* 8 and 4 let go, 2 held */
    CHECK(ico_shortcuts_note(2u | 8u, 0) == 8u);
    CHECK(ico_shortcuts_take(&pos) == 8u && pos == 0);
    CHECK(ico_shortcuts_presses(1) == 1 && ico_shortcuts_presses(2) == 1 &&
          ico_shortcuts_presses(3) == 2 && ico_shortcuts_presses(4) == 0);
    /* bits past the six are not shortcuts */
    CHECK(ico_shortcuts_note(0, 0) == 0);
    CHECK(ico_shortcuts_note(64u | 128u, 64u) == 0 && ico_shortcuts_take(&pos) == 0 && pos == 0);
    /* reset: back to the start */
    ico_shortcuts_reset();
    CHECK(ico_shortcuts_presses(0) == 0 && ico_shortcuts_take(NULL) == 0);
    CHECK(ico_shortcuts_note(1u, 0) == 1u);
}

static void test_lines(void)
{
    int due = 0;

    for (unsigned long n = 1; n <= 1000; n++) {
        due += ico_shortcuts_line_due(n);
    }
    /* 1..8, then 100, 200, ..., 1000 */
    CHECK(due == 8 + 10);
    CHECK(ico_shortcuts_line_due(8) && !ico_shortcuts_line_due(9) && ico_shortcuts_line_due(100) &&
          !ico_shortcuts_line_due(101));
    CHECK(strcmp(ico_shortcut_log_name(0), "save state") == 0 &&
          strcmp(ico_shortcut_log_name(1), "quick save") == 0 &&
          strcmp(ico_shortcut_log_name(4), "achievements page") == 0 &&
          strcmp(ico_shortcut_log_name(5), "fast forward") == 0 &&
          strcmp(ico_shortcut_title(5), "Fast forward") == 0 &&
          strcmp(ico_shortcut_log_name(6), "?") == 0);
    CHECK(strcmp(ico_shortcut_title(1), "Quick save") == 0 &&
          strcmp(ico_shortcut_title(2), "Load state") == 0 &&
          strcmp(ico_shortcut_title(3), "Save states page") == 0 &&
          strcmp(ico_shortcut_title(-1), "?") == 0);
}

static void test_text(void)
{
    IcoBindings b;
    char buf[256];

    ico_bindings_defaults(&b);
    ico_shortcuts_text(&b, buf, sizeof(buf));
    CHECK(strcmp(buf, "save state F5, quick save F7, load state F9, save states page F6, "
                      "achievements page none, fast forward F8") == 0);
    b.gp[ICO_T_ACH_PAGE][0] = ICO_GP_BACK;
    b.mouse[ICO_T_STATE_SAVE][0] = 4;
    b.kb[ICO_T_STATE_SAVE][1] = ICO_KEY_F10;
    ico_shortcuts_text(&b, buf, sizeof(buf));
    CHECK(strcmp(buf, "save state F5 / F10 / mouse x1, quick save F7, load state F9, "
                      "save states page F6, achievements page pad back, fast forward F8") == 0);
    /* too small: cut, still terminated */
    ico_shortcuts_text(&b, buf, 12);
    CHECK(strlen(buf) == 11 && strncmp(buf, "save state ", 11) == 0);
    /* the line: written at the first call and when the text changes */
    ico_shortcuts_reset();
    ico_bindings_defaults(&b);
    CHECK(ico_shortcuts_log(&b) == 1);
    CHECK(ico_shortcuts_log(&b) == 0);
    b.kb[ICO_T_ACH_PAGE][0] = ICO_KEY_F10;
    CHECK(ico_shortcuts_log(&b) == 1 && ico_shortcuts_log(&b) == 0);
}

/* the dropped press's reason (window_host.c shortcut_dispatch) */
static void test_menu_reason(void)
{
    const int save = ICO_T_STATE_SAVE - ICO_T_SHORTCUT_FIRST;
    const int load = ICO_T_STATE_LOAD - ICO_T_SHORTCUT_FIRST;
    CHECK(ico_shortcut_menu_reason(save, 1, 1) == NULL); /* in play: the save's own rule */
    CHECK(ico_shortcut_menu_reason(save, 0, 0) == NULL); /* a key or another button */
    CHECK(ico_shortcut_menu_reason(load, 1, 1) == NULL);
    const char *s = ico_shortcut_menu_reason(save, 0, 1);
    CHECK(s != NULL && strstr(s, "Save state saves only from the pause menu") != NULL);
    const char *l = ico_shortcut_menu_reason(load, 0, 1);
    CHECK(l != NULL && strstr(l, "keeps its menu meaning outside play") != NULL &&
          strstr(l, "Save state") == NULL);
}

int main(void)
{
    test_latch();
    test_lines();
    test_text();
    test_menu_reason();
    if (failures) {
        fprintf(stderr, "shortcuts_test: %d failure(s)\n", failures);
        return 1;
    }
    printf("shortcuts_test: ok\n");
    return 0;
}
