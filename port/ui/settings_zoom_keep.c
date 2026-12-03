/*
 * port/ui/settings_zoom_keep.c
 *
 * Keep zoom between shots' row (settings_zoom_keep.h).
 */
#include "settings_zoom_keep.h"

#include <stdio.h>

#include "config.h"
#include "options.h"
#include "../core/region.h" /* ico_region_cur, ICO_NTSCAUG6JUN26 */

int ui__zoom_keep_shown(void)
{
    static const IcoRegionInfo *logged;

    if (!ICO_NTSCAUG6JUN26) {
        return 1;
    }
    if (logged != ico_region_cur()) {
        logged = ico_region_cur();
        fprintf(stderr,
                "settings: no Keep zoom between shots row on %s (its cutscenes have no "
                "look-around)\n",
                ico_region_cur()->disc_id);
    }
    return 0;
}

void ui__zoom_keep_step(void)
{
    ico_opt_set_zoom_keep_on_cut(!ico_opt_zoom_keep_on_cut());
    ico_config_set_bool("gameplay.zoom_keep_on_cut", ico_opt_zoom_keep_on_cut());
}
