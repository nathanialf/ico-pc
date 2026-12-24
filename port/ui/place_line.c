/*
 * port/ui/place_line.c
 *
 * The place's name for the log (place_line.h).
 */
#include "place_line.h"

#include <stdio.h>
#include <string.h>

#include "../core/region.h"
#include "menu_text.h"

const char *ui_place_name(UiLang lang, int stage)
{
    /* as settings_journey.c ui__settings_area_name: the end stage shown as
       its couch's, the rows of stages 3 .. 38 */
    if (stage == ico_region_cur()->stage_end) {
        stage = ico_region_cur()->area_name_end_as;
    }
    if (stage < 3 || stage > 38) {
        return NULL;
    }
    for (int i = 0; i < ui_menu_text_row_count; i++) {
        if (ui_menu_text_rows[i].row == stage + ico_region_info_pal.area_name_row_base) {
            return ui_str_in(lang, (UiStrId)ui_menu_text_items[ui_menu_text_rows[i].item].str);
        }
    }
    return NULL;
}

int ui_place_line(UiPlaceLine *p, UiLang lang, int stage, const char *dev, double now, char *buf,
                  size_t size)
{
    const char *en = ui_place_name(UI_LANG_EN, stage);
    const char *own = ui_place_name(lang, stage);
    char name[160], after[48] = "";

    if (en != NULL) {
        const int same = own == NULL || strcmp(own, en) == 0;

        snprintf(name, sizeof name, "%s%s%s%s", en, same ? "" : " (\"", same ? "" : own,
                 same ? "" : "\")");
        p->named = stage;
    } else if (p->named != 0) {
        snprintf(name, sizeof name, "no name on the save screen (the last named: %s, stage %d)",
                 ui_place_name(UI_LANG_EN, p->named), p->named);
    } else {
        snprintf(name, sizeof name, "no name on the save screen");
    }
    if (p->at >= 0.0) {
        snprintf(after, sizeof after, ", %.0f s after the last change", now - p->at);
    }
    p->at = now;
    return snprintf(buf, size, "place: stage %d \"%s\": %s%s", stage, dev != NULL ? dev : "", name,
                    after);
}
