/*
 * port/ui/settings_stages.c
 *
 * Trigger stages' row (settings_stages.h) and the query that shows it
 * (settings.h ui_settings_set_trigger_stages_query).
 */
#include "settings_stages.h"

#include <stddef.h>

#include "input.h"
#include "settings.h"

static int (*s_stagesQuery)(void); /* a pad with an analog trigger, when known */

void ui_settings_set_trigger_stages_query(int (*fn)(void))
{
    s_stagesQuery = fn;
}

int ui__stages_shown(void)
{
    return s_stagesQuery != NULL && s_stagesQuery() != 0;
}

void ui__stages_step(void)
{
    IcoBindings *b = ico_input_live_bindings();

    b->trigger_stages = !b->trigger_stages;
}
