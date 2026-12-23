/*
 * port/ui/settings_kb2.c
 *
 * Remap controls' Player row and Yorda's keys (settings_kb2.h).
 */
#include "settings_kb2.h"

#include <stdio.h>
#include <string.h>

#include "layout_ext.h"     /* LT_PAD_* */
#include "layout_texture.h" /* lt_item_select_disable */
#include "strings.h"
#include "settings_remap.h" /* ui__pad_source_name */

extern void CUR_SE(void); /* layout_action.c: the menus' sounds */
extern void POSITIVE_SE(void);

static int s_yorda; /* the view: Yorda's rows */

int ui__kb2_yorda(void)
{
    return s_yorda;
}

void ui__kb2_set_yorda(int on)
{
    s_yorda = on != 0;
}

int ui__kb2_count(const IcoBindings *b, int icoItems)
{
    if (!b->keyboard_p2) {
        return icoItems;
    }
    return 1 + (s_yorda ? ICO_KB2_ROWS + 2 : icoItems);
}

/* a row's name, as the remap page names Ico's targets */
static void rowName(int row, char *buf, size_t size)
{
    static const int dirs[4] = {UI_STR_DIR_UP, UI_STR_DIR_DOWN, UI_STR_DIR_LEFT, UI_STR_DIR_RIGHT};
    int id = -1;

    switch (row) {
    case ICO_KB2_WALK:
        id = UI_STR_REMAP_WALK;
        break;
    case ICO_T_CROSS:
        id = UI_STR_BTN_CROSS;
        break;
    case ICO_T_CIRCLE:
        id = UI_STR_BTN_CIRCLE;
        break;
    case ICO_T_TRIANGLE:
        id = UI_STR_BTN_TRIANGLE;
        break;
    case ICO_T_SQUARE:
        id = UI_STR_BTN_SQUARE;
        break;
    case ICO_T_R1:
        snprintf(buf, size, "R1");
        return;
    default:
        if (row >= ICO_T_LSTICK_UP && row <= ICO_T_LSTICK_RIGHT) {
            snprintf(buf, size, "%s %s", ui_str(UI_STR_STICK_LEFT),
                     ui_str((UiStrId)dirs[row - ICO_T_LSTICK_UP]));
            return;
        }
        buf[0] = '\0';
        return;
    }
    snprintf(buf, size, "%s", ui_str((UiStrId)id));
}

/* Yorda's keys of a row, or the gamepad's sources of its target (her
   controller reads Ico's gamepad table); "-" for none */
static void rowText(const IcoBindings *b, int row, int gamepad, char *buf, size_t size)
{
    const unsigned char *src =
        gamepad ? (row < ICO_T_COUNT ? b->gp[row] : NULL) : ico_kb2_row((IcoBindings *)b, row);
    size_t n = 0;

    buf[0] = '\0';
    for (int i = 0; src != NULL && i < ICO_BIND_MAX; i++) {
        if (src[i] == 0) {
            continue;
        }
        const char *name = gamepad ? ui__pad_source_name(b, src[i]) : ico_key_name(src[i]);
        snprintf(buf + n, size - n, "%s%s", n ? ", " : "", name);
        n = strlen(buf);
    }
    if (n == 0) {
        snprintf(buf, size, "-");
    }
}

int ui__kb2_fill(const IcoBindings *b, int *d, UiListSlot *out, const UiRemapCapture *cap)
{
    static char lab[96], colA[96], colB[96];

    if (!b->keyboard_p2) {
        return 0;
    }
    if (*d == 0) {
        out->labelStr = UI_STR_REMAP_PLAYER;
        out->colAStr = s_yorda ? UI_STR_REMAP_P_YORDA : UI_STR_REMAP_P_ICO;
        return 1;
    }
    (*d)--;
    if (!s_yorda) {
        return 0;
    }
    if (*d < ICO_KB2_ROWS) {
        const int row = ico_kb2_rows[*d];

        rowName(row, lab, sizeof(lab));
        out->label = lab;
        if (cap->active && cap->target == UI__KB2_TARGET(row)) {
            out->colA = out->colB = "\xE2\x80\xA6"; /* ... */
            out->standIn = 1;
        } else {
            rowText(b, row, 0, colA, sizeof(colA));
            rowText(b, row, 1, colB, sizeof(colB));
            out->colA = colA;
            out->colB = colB;
        }
    } else {
        out->labelStr = *d == ICO_KB2_ROWS ? UI_STR_REMAP_RESET : UI_STR_BACK;
    }
    return 1;
}

int ui__kb2_input(IcoBindings *b, int *d, int flags, int ok, UiRemapCapture *cap, int *dirty)
{
    if (!b->keyboard_p2 || *d < 0) {
        return UI__KB2_PASS;
    }
    if (*d == 0) {
        /* the Player row: Ico's controls or Yorda's keys */
        if (flags & (ok | LT_PAD_LEFT | LT_PAD_RIGHT)) {
            s_yorda = !s_yorda;
            fprintf(stderr, "settings: remap controls: %s\n",
                    s_yorda ? "Yorda's keys" : "Ico's controls");
            CUR_SE();
            return -1;
        }
        return UI_LIST_PASS;
    }
    (*d)--;
    if (!s_yorda) {
        return UI__KB2_PASS;
    }
    if (*d < ICO_KB2_ROWS) {
        const int row = ico_kb2_rows[*d];

        if (flags & ok) {
            POSITIVE_SE();
            ui_remap_capture_start(cap, UI__KB2_TARGET(row));
            lt_item_select_disable = 1;
            return -1;
        }
        if (flags & LT_PAD_SQUARE) {
            CUR_SE();
            ico_kb2_clear(b, row);
            *dirty = 1;
            return -1;
        }
    } else if (*d == ICO_KB2_ROWS && (flags & ok)) {
        /* her keys only: Ico's table and the switch stay */
        ico_kb2_clear_all(b);
        *dirty = 1;
        POSITIVE_SE();
        return -1;
    } else if (*d == ICO_KB2_ROWS + 1 && (flags & ok)) {
        return UI__KB2_LEAVE;
    }
    return UI_LIST_PASS;
}

int ui__kb2_status(const IcoBindings *b, int d, const UiRemapCapture *cap)
{
    if (cap->active && (cap->target & 0x100) != 0) {
        return UI_STR_REMAP_PRESS_KEY;
    }
    if (b->keyboard_p2 && d == 0 && !cap->active) {
        return UI_STR_REMAP_PLAYER_NOTE;
    }
    return -1;
}

int ui__kb2_assign(IcoBindings *b, int target, int kind, int code)
{
    int r, n;

    if (target & 0x100) {
        return ico_kb2_assign(b, target & 0xFF, kind, code);
    }
    r = ico_bindings_assign(b, target, kind, code);
    if (r == 0 && kind == ICO_SRC_KEY && (n = ico_kb2_release(b, code)) > 0) {
        /* one key, one player: a key of Yorda's taken for Ico leaves her
           rows, whatever the switch says (taken with it Off and kept, it
           would be masked from him once the switch is On again, and his
           row would show a key that does nothing) */
        fprintf(stderr, "settings: remap controls: %s taken for Ico, off Yorda's keys (%d)\n",
                ico_key_name(code), n);
    }
    return r;
}
