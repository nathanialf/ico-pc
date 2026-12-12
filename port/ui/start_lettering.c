/* start_lettering.c: the start-up screen's lines in the white menu lettering
 * (start_lettering.h). */
#include "start_lettering.h"

#include <stdint.h>
#include <stdio.h>

#include "font.h"      /* the plain font's capitals (the layout's size) */
#include "menu_font.h" /* the menus' lettering */

/* the letters' colour: white at the GS scale (0x80 full); the style's
   levels make the band and the letters white (menu_font.h
   UI_MENU_WHITE_LEVEL) */
#define START_GS_WHITE 0x80

float ui_start_line_size(const char *text, float capY, float maxW, float *scale)
{
    float cap = 0.0f, size, w, k = 1.0f;

    ui_menu_font_metrics(100.0f, NULL, NULL, &cap);
    if (!(cap > 0.0f)) {
        cap = 70.0f;
    }
    size = capY > 0.0f ? capY / cap * 100.0f : 0.0f;
    /* the band reaches UI_MENU_RIM_X texels (x units) past the letters on
       each side at most */
    w = text != NULL && size > 0.0f ? ui_measure_menu_text(size, text) : 0.0f;
    if (w > 0.0f && w + 2.0f * UI_MENU_RIM_X > maxW) {
        k = (maxW - 2.0f * UI_MENU_RIM_X) / w;
        k = k > 0.0f ? k : 0.0f;
    }
    if (scale != NULL) {
        *scale = k;
    }
    return size * k;
}

/* file statics at the end of the file's data */
static int s_drawn, s_saidSmall;

void ui_start_line_draw(const char *text, float gx, float gyMid, float gsize, float maxW, int index,
                        void *user)
{
    static const uint8_t white[4] = {START_GS_WHITE, START_GS_WHITE, START_GS_WHITE,
                                     START_GS_WHITE};
    float asc = 0.0f, desc = 0.0f, cap = 0.0f, size, k = 1.0f;

    (void)user;
    /* the capitals the layout gives the plain font at gsize */
    ui_font_metrics(gsize, &asc, &desc, &cap);
    size = ui_start_line_size(text, cap, maxW, &k);
    if (!(size > 0.0f)) {
        return;
    }
    ui_draw_menu_text_rim(gx, gyMid, size, white, text, UI_ALIGN_CENTER | UI_VALIGN_MIDDLE,
                          UI_INK_LIGHT, NULL, UI_RIM_WHITE);
    if (s_drawn++ == 0) {
        fprintf(stderr,
                "window: start-up screen: lines in the white menu lettering (line %d \"%s\" at "
                "size %.1f, capitals %.1f y units, %.0f %% of its size)\n",
                index, text, size, cap, k * 100.0f);
    }
    if (k < UI_START_MIN_SCALE && !s_saidSmall) {
        s_saidSmall = 1;
        fprintf(stderr,
                "window: start-up screen: line \"%s\" shrunk to %.0f %% of its size to fit "
                "%.0f x units (below %.0f %%)\n",
                text, k * 100.0f, maxW, UI_START_MIN_SCALE * 100.0f);
    }
}

int ui_start_lines_drawn(void)
{
    return s_drawn;
}
