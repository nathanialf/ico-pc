/*
 * port/ui/ui_fps_text.c
 *
 * The Frame rate counter's text in its two forms and the form in force
 * (ui_fps.h ui_fps_outlined, ui_fps_text_draw, ui_fps_text_measure).  In
 * every UI library (ui_fps.c, the counter's place and number, is the window
 * build's alone), so ui_test draws both forms on a device.
 */
#include "ui_fps.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "font.h" /* the plain form */
#include "strings.h"
#include "menu_font.h" /* the outlined form: the menus' lettering */

static int s_fpsSpeedMark = 1;

void ui_fps_set_speed(int speed)
{
    __atomic_store_n(&s_fpsSpeedMark, speed, __ATOMIC_RELAXED);
}

int ui_fps_speed(void)
{
    return __atomic_load_n(&s_fpsSpeedMark, __ATOMIC_RELAXED);
}

void ui_fps_words(char *buf, size_t size, int n, int speed)
{
    char mark[16] = "";

    if (speed > 1) {
        snprintf(mark, sizeof(mark), "%dx", speed);
    }
    if (n > 0) {
        snprintf(buf, size, "%d %s%s%s", n, ui_str(UI_STR_FPS_UNIT), mark[0] ? "  " : "", mark);
    } else {
        snprintf(buf, size, "%s", mark);
    }
}

int ui_fps_outlined(void)
{
#if ICO_RC_TOOLS
    /* a release candidate's test word (no config key): read once */
    static int s_word = -2;
    if (s_word == -2) {
        const char *e = getenv("ICO_UI_FPS_OUTLINE");
        s_word = e && (e[0] == '0' || e[0] == '1') && e[1] == '\0' ? e[0] - '0' : -1;
        if (s_word >= 0) {
            fprintf(stderr,
                    "window: frame rate counter: %s by ICO_UI_FPS_OUTLINE=%d (a test build's "
                    "word; the build's default %s)\n",
                    s_word ? "with the menu outline" : "plain", s_word,
                    UI_FPS_OUTLINE_DEFAULT ? "with the menu outline" : "plain");
        }
    }
    return s_word >= 0 ? s_word : UI_FPS_OUTLINE_DEFAULT;
#else
    return UI_FPS_OUTLINE_DEFAULT;
#endif
}

float ui_fps_text_measure(float size, const char *text, int outlined)
{
    return outlined ? ui_measure_menu_text(size, text) : ui_measure_text(size, text);
}

void ui_fps_text_draw(float x, float y, float size, const char *text, int outlined)
{
    /* GS colours (0x80 is 1.0).  The plain form: the overlay's own light
       text, as it always was.  The outlined form: the menus' light ink at
       full strength, so its fill is white and its outline the menus' dark
       grey (a colour above 0x80 would lighten the outline with the fill) */
    static const uint8_t kPlain[4] = {255, 255, 255, 235};
    static const uint8_t kMenu[4] = {0x80, 0x80, 0x80, 0x80};

    if (outlined) {
        ui_draw_menu_text(x, y, size, kMenu, text, UI_ALIGN_LEFT | UI_VALIGN_TOP | UI_COUNTER,
                          UI_INK_LIGHT, NULL);
    } else {
        ui_draw_text(x, y, size, kPlain, text, UI_ALIGN_LEFT | UI_VALIGN_TOP);
    }
}
