/*
 * port/ui/states_notice.c
 *
 * The save states' notices (states_notice.h).
 */
#include "states_notice.h"

#include <stdio.h>

#include "popup.h"
#include "strings.h"

static int s_offers; /* the loaded notice pushed last says how to go back */

void ui_states_notice(const char *body)
{
    (void)ui_popup_push(ui_str(UI_STR_STATES), body);
}

void ui_states_notice_loaded(int slot, const char *checkpoint, int offersBack)
{
    char body[UI_POPUP_TEXT];

    if (checkpoint != NULL) {
        snprintf(body, sizeof body, "%s%s%s", checkpoint, offersBack ? "\n" : "",
                 offersBack ? ui_str(UI_STR_STATES_BACK_HOW) : "");
    } else {
        snprintf(body, sizeof body,
                 ui_str(offersBack ? UI_STR_STATES_LOADED_BACK : UI_STR_STATES_LOADED), slot);
    }
    s_offers = offersBack;
    (void)ui_popup_push_tagged(ui_str(UI_STR_STATES), body, UI_POPUP_TAG_STATE_LOADED);
}

void ui_states_notice_tick(int backOpen)
{
    if (s_offers && !backOpen) {
        s_offers = 0;
        (void)ui_popup_withdraw(UI_POPUP_TAG_STATE_LOADED);
    }
}
