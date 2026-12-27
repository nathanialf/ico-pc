/*
 * port/ui/states_notice.c
 *
 * The save states' notices (states_notice.h).
 */
#include "states_notice.h"

#include <stdio.h>

#include "popup.h"
#include "strings.h"

static int s_offers;                /* the loaded notice pushed last says how to go back */
static int s_due;                   /* it does not yet: s_offer takes its place when it is true */
static int s_seconds;               /* how long s_offer is held (popup.h) */
static char s_offer[UI_POPUP_TEXT]; /* the notice with the way back */

void ui_states_notice(const char *body)
{
    (void)ui_popup_push(ui_str(UI_STR_STATES), body);
}

static void state_offer_push(void)
{
    s_due = 0;
    s_offers = 1;
    (void)ui_popup_push_tagged(ui_str(UI_STR_STATES), s_offer, UI_POPUP_TAG_STATE_LOADED,
                               s_seconds);
}

void ui_states_notice_loaded(int slot, const char *checkpoint, IcoStateWay way)
{
    char plain[UI_POPUP_TEXT];

    if (checkpoint != NULL) {
        snprintf(plain, sizeof plain, "%s", checkpoint);
        snprintf(s_offer, sizeof s_offer, "%s\n%s", checkpoint, ui_str(UI_STR_STATES_BACK_HOW));
    } else {
        snprintf(plain, sizeof plain, ui_str(UI_STR_STATES_LOADED), slot);
        snprintf(s_offer, sizeof s_offer, ui_str(UI_STR_STATES_LOADED_BACK), slot);
    }
    s_seconds = checkpoint != NULL ? UI_STATES_BACK_SECONDS : 0;
    if (way == ICO_STATE_WAY_OPEN) {
        state_offer_push();
        return;
    }
    s_offers = 0;
    s_due = way == ICO_STATE_WAY_COMING;
    (void)ui_popup_push_tagged(ui_str(UI_STR_STATES), plain, UI_POPUP_TAG_STATE_LOADED, 0);
}

void ui_states_notice_tick(IcoStateWay way)
{
    if (way == ICO_STATE_WAY_OPEN) {
        if (s_due) {
            state_offer_push();
        }
        return;
    }
    if (s_offers) {
        s_offers = 0;
        /* one that was still up comes back if the press works again */
        s_due = ui_popup_withdraw(UI_POPUP_TAG_STATE_LOADED) > 0;
    }
    if (way == ICO_STATE_WAY_NONE) {
        s_due = 0;
    }
}
