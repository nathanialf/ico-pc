/*
 * port/ui/settings_remap.c
 *
 * Remap controls' capture, its rows' texts and its items' order
 * (settings_remap.h), out of settings.c.
 */
#include "settings_remap.h"

#include <stdio.h>
#include <string.h>

#include "settings_kb2.h" /* ui__kb2_assign */
#include "strings.h"

/* ------------------------------------------------------------ capture */

void ui_remap_capture_start(UiRemapCapture *c, int target)
{
    memset(c, 0, sizeof(*c));
    c->active = 1;
    c->target = target;
    c->seq0 = ico_input_last_press(NULL, NULL);
}

int ui_remap_capture_step(UiRemapCapture *c, void *bindings)
{
    int kind, code;
    if (!c->active) {
        return UI_CAPTURE_IDLE;
    }
    unsigned int seq = ico_input_last_press(&kind, &code);
    if (seq != c->seq0 && ui__kb2_assign((IcoBindings *)bindings, c->target, kind, code) == 0) {
        c->active = 0;
        c->cooldown = UI_REMAP_COOLDOWN_TICKS;
        return UI_CAPTURE_BOUND;
    }
    c->seq0 = seq; /* a press that cannot be bound is skipped */
    if (++c->ticks >= UI_REMAP_TIMEOUT_TICKS) {
        c->active = 0;
        c->cooldown = UI_REMAP_COOLDOWN_TICKS;
        return UI_CAPTURE_TIMEOUT;
    }
    return UI_CAPTURE_WAITING;
}

void ui__remap_target_name(int t, char *buf, unsigned size)
{
    static const char *const shoulder[] = {"L2", "R2", "L1", "R1"};
    int dir;
    switch (t) {
    case ICO_T_L2:
    case ICO_T_R2:
    case ICO_T_L1:
    case ICO_T_R1:
        snprintf(buf, size, "%s", shoulder[t]);
        return;
    case ICO_T_L3:
        snprintf(buf, size, "L3");
        return;
    case ICO_T_R3:
        snprintf(buf, size, "R3");
        return;
    case ICO_T_TRIANGLE:
        snprintf(buf, size, "%s", ui_str(UI_STR_BTN_TRIANGLE));
        return;
    case ICO_T_CIRCLE:
        snprintf(buf, size, "%s", ui_str(UI_STR_BTN_CIRCLE));
        return;
    case ICO_T_CROSS:
        snprintf(buf, size, "%s", ui_str(UI_STR_BTN_CROSS));
        return;
    case ICO_T_SQUARE:
        snprintf(buf, size, "%s", ui_str(UI_STR_BTN_SQUARE));
        return;
    case ICO_T_START:
        snprintf(buf, size, "%s", ui_str(UI_STR_BTN_START));
        return;
    case ICO_T_SELECT:
        snprintf(buf, size, "%s", ui_str(UI_STR_BTN_SELECT));
        return;
    case ICO_T_HINT:
        snprintf(buf, size, "%s", ui_str(UI_STR_REMAP_ASK_HINT));
        return;
    case ICO_T_STATE_SAVE:
    case ICO_T_QUICK_SAVE:
    case ICO_T_STATE_LOAD:
    case ICO_T_STATES_PAGE:
    case ICO_T_ACH_PAGE:
    case ICO_T_FAST_FORWARD:
        snprintf(buf, size, "%s",
                 ui_str((UiStrId)(UI_STR_REMAP_STATE_SAVE + t - ICO_T_SHORTCUT_FIRST)));
        return;
    default:
        break;
    }
    static const int dirs[4] = {UI_STR_DIR_UP, UI_STR_DIR_DOWN, UI_STR_DIR_LEFT, UI_STR_DIR_RIGHT};
    int what;
    if (t >= ICO_T_UP && t <= ICO_T_LEFT) {
        /* UP RIGHT DOWN LEFT */
        static const int d[4] = {0, 3, 1, 2};
        dir = d[t - ICO_T_UP];
        what = UI_STR_BTN_DPAD;
    } else if (t >= ICO_T_LSTICK_UP && t <= ICO_T_LSTICK_RIGHT) {
        dir = t - ICO_T_LSTICK_UP;
        what = UI_STR_STICK_LEFT;
    } else {
        dir = t - ICO_T_RSTICK_UP;
        what = UI_STR_STICK_RIGHT;
    }
    snprintf(buf, size, "%s %s", ui_str((UiStrId)what), ui_str((UiStrId)dirs[dir & 3]));
}

/* gamepad sources by position (ICO_GP_*); the names are UI_STR_PAD_*, in
   order: the extra buttons after R2, the full pulls after the right stick */
_Static_assert(UI_STR_PAD_R2_FULL - UI_STR_PAD_SOUTH == ICO_GP_RTRIGGER_FULL - ICO_GP_SOUTH &&
                   UI_STR_PAD_MISC6 - UI_STR_PAD_SOUTH == ICO_GP_MISC6 - ICO_GP_SOUTH &&
                   UI_STR_PAD_TOUCHPAD - UI_STR_PAD_SOUTH == ICO_GP_TOUCHPAD - ICO_GP_SOUTH &&
                   UI_STR_PAD_RSTICK_DOWN - UI_STR_PAD_SOUTH == ICO_GP_RY_POS - ICO_GP_SOUTH,
               "the UI_STR_PAD_* names follow the ICO_GP_* sources");

const char *ui__pad_source_name(const IcoBindings *b, int src)
{
    if (src < ICO_GP_SOUTH || src >= ICO_GP_COUNT) {
        return "?";
    }
    if (b != NULL && b->trigger_stages && (src == ICO_GP_LTRIGGER || src == ICO_GP_RTRIGGER)) {
        return ui_str(src == ICO_GP_LTRIGGER ? UI_STR_PAD_L2_HALF : UI_STR_PAD_R2_HALF);
    }
    return ui_str((UiStrId)(UI_STR_PAD_SOUTH + src - ICO_GP_SOUTH));
}

/* the mouse buttons, after the language's word for the mouse (the one
   photo mode's help panel uses) */
static const char *const kMouseButtons[ICO_MOUSE_BUTTONS] = {"", "L", "R", "M", "X1", "X2"};

/* One column of the remap screen: the keyboard's keys and mouse buttons,
   or the gamepad's sources, of target t. */
void ui__remap_sources_text(const IcoBindings *b, int t, int gamepad, char *buf, size_t size)
{
    size_t n = 0;
    char mouse[32];
    buf[0] = '\0';
    for (int i = 0; i < ICO_BIND_MAX * 2; i++) {
        const char *name = NULL;
        if (gamepad) {
            if (i < ICO_BIND_MAX && b->gp[t][i]) {
                name = ui__pad_source_name(b, b->gp[t][i]);
            }
        } else if (i < ICO_BIND_MAX) {
            if (b->kb[t][i]) {
                name = ico_key_name(b->kb[t][i]);
            }
        } else if (b->mouse[t][i - ICO_BIND_MAX]) {
            snprintf(mouse, sizeof(mouse), "%s %s", ui_str(UI_STR_PHOTO_MOUSE_PREFIX),
                     kMouseButtons[b->mouse[t][i - ICO_BIND_MAX]]);
            name = mouse;
        }
        if (name) {
            snprintf(buf + n, size - n, "%s%s", n ? ", " : "", name);
            n = strlen(buf);
        }
    }
    if (n == 0) {
        snprintf(buf, size, "-");
    }
}

/* ------------------------------------------------------------ the items */

/* the pad rows: the face buttons first, as a pad is read */
static const int kRemapPadOrder[UI__REMAP_PAD_ROWS] = {
    ICO_T_CROSS,     ICO_T_CIRCLE,      ICO_T_SQUARE,      ICO_T_TRIANGLE,    ICO_T_L1,
    ICO_T_R1,        ICO_T_L2,          ICO_T_R2,          ICO_T_L3,          ICO_T_R3,
    ICO_T_START,     ICO_T_SELECT,      ICO_T_UP,          ICO_T_DOWN,        ICO_T_LEFT,
    ICO_T_RIGHT,     ICO_T_LSTICK_UP,   ICO_T_LSTICK_DOWN, ICO_T_LSTICK_LEFT, ICO_T_LSTICK_RIGHT,
    ICO_T_RSTICK_UP, ICO_T_RSTICK_DOWN, ICO_T_RSTICK_LEFT, ICO_T_RSTICK_RIGHT};

_Static_assert(UI_STR_REMAP_FAST_FORWARD - UI_STR_REMAP_STATE_SAVE == ICO_T_SHORTCUTS - 1 &&
                   ICO_T_FAST_FORWARD - ICO_T_SHORTCUT_FIRST == ICO_T_SHORTCUTS - 1,
               "the shortcut rows' names follow the targets");

int ui__remap_items(int hints)
{
    /* the pad rows, the heading, the shortcuts, the hint, Reset, Back */
    return UI__REMAP_PAD_ROWS + 1 + ICO_T_SHORTCUTS + (hints != 0) + 2;
}

int ui__remap_item(int d, int hints)
{
    const int n = ui__remap_items(hints);

    if (d < 0 || d >= n) {
        return UI__REMAP_NONE;
    }
    if (d < UI__REMAP_PAD_ROWS) {
        return kRemapPadOrder[d];
    }
    d -= UI__REMAP_PAD_ROWS;
    if (d == 0) {
        return UI__REMAP_HEADING;
    }
    if (d <= ICO_T_SHORTCUTS) {
        return ICO_T_SHORTCUT_FIRST + d - 1;
    }
    if (hints && d == ICO_T_SHORTCUTS + 1) {
        return ICO_T_HINT;
    }
    return d == n - UI__REMAP_PAD_ROWS - 2 ? UI__REMAP_RESET : UI__REMAP_BACK;
}

int ui__remap_heading(const IcoBindings *b, int d, int hints)
{
    if (b->keyboard_p2) {
        /* the Player row first; Yorda's view has no heading */
        if (d == 0 || ui__kb2_yorda()) {
            return 0;
        }
        d--;
    }
    return ui__remap_item(d, hints) == UI__REMAP_HEADING;
}
