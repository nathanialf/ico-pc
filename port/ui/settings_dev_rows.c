/*
 * port/ui/settings_dev_rows.c
 *
 * Developer's Free movement and Keep stage settings rows (settings_dev_rows.h).
 */
#include "settings_dev_rows.h"

#include "config.h"
#include "ico_rows.h"
#include "options.h"
#include "settings.h"

int ui__dev_row_on(int opt)
{
    return opt == UI_OPT_STAGE_KEEP ? ico_opt_stage_tool_keep() : ico_free_movement_row();
}

void ui__dev_row_step(int opt)
{
    const int on = !ui__dev_row_on(opt);

    if (opt == UI_OPT_STAGE_KEEP) {
        ico_opt_set_stage_tool_keep(on);
        ico_config_set_bool("developer.keep_stage_settings", on);
    } else {
        ico_free_movement_set(on);
        ico_config_set_bool("developer.free_movement", on);
    }
}
