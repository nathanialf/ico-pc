/*
 * port/platform/window_shortcuts.c
 *
 * What each shortcut press does (window_shortcuts.h).
 */
#include "window_shortcuts.h"

#include <stdio.h>

#include "game_speed.h"          /* Fast forward */
#include "settings.h"            /* ui_settings_states_key, _achievements_key, _shortcut_blocked */
#include "settings_states_key.h" /* the Quick save shortcut in play */
#include "shortcuts.h"
#include "state.h"

void window_shortcuts_play(IcoCaptureState *c)
{
    if (ui_state_key_busy()) {
        c->layout = ICO_CAPTURE_LAYOUT_PLAY;
        c->paused = 0;
    }
}

void window_shortcuts_tick(void)
{
    ui_state_key_tick();
}

int window_shortcuts_act(unsigned bits, unsigned positional, int inPlay)
{
    static unsigned long s_ignored;
    const char *blocked = ui_settings_shortcut_blocked();
    int tap = 0;

    for (int n = 0; n < ICO_T_SHORTCUTS; n++) {
        const char *why = blocked;

        if (!(bits & (1u << n))) {
            continue;
        }
        if (why == NULL && (ui_state_key_busy() || ico_state_request_waiting())) {
            why = "a state is being saved or loaded";
        }
        if (why == NULL) {
            why = ico_shortcut_menu_reason(n, inPlay, (positional & (1u << n)) != 0);
        }
        if (why == NULL && !inPlay && ICO_T_SHORTCUT_FIRST + n == ICO_T_FAST_FORWARD) {
            /* a switch nobody would see until play goes on */
            why = "the game runs faster in play only";
        }
        if (why != NULL) {
            if (ico_shortcuts_line_due(++s_ignored)) {
                fprintf(stderr, "shortcut: %s ignored: %s\n", ico_shortcut_title(n), why);
            }
            continue;
        }
        switch (ICO_T_SHORTCUT_FIRST + n) {
        case ICO_T_STATE_SAVE:
            /* the pause menu's: in play its refusal says so, and names Quick save */
            ico_state_request_save(ICO_STATE_SHORTCUT_SLOT);
            break;
        case ICO_T_QUICK_SAVE:
            tap |= ui_state_key_press(inPlay);
            break;
        case ICO_T_STATE_LOAD:
            ico_state_request_load_key(ICO_STATE_SHORTCUT_SLOT, (positional & (1u << n)) == 0);
            break;
        case ICO_T_STATES_PAGE:
            tap |= ui_settings_states_key(inPlay);
            break;
        case ICO_T_FAST_FORWARD:
            (void)ico_game_speed_toggle();
            break;
        default:
            tap |= ui_settings_achievements_key(inPlay);
            break;
        }
    }
    return tap;
}
