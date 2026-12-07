/*
 * port/ui/settings_remap.c
 *
 * Remap controls' capture and its rows' texts (settings_remap.h), moved out
 * of settings.c unchanged.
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
