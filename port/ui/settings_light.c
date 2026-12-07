/*
 * port/ui/settings_light.c
 *
 * The Light bar row's query (settings_light.h, settings.h).
 */
#include "settings_light.h"

#include <stddef.h>

#include "settings.h"

static int (*s_lightQuery)(void); /* a pad with an RGB light is connected, when known */

void ui_settings_set_light_query(int (*fn)(void))
{
    s_lightQuery = fn;
}

int ui__light_shown(void)
{
    return s_lightQuery != NULL && s_lightQuery() != 0;
}
