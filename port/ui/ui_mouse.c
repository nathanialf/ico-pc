/*
 * port/ui/ui_mouse.c
 *
 * The mouse pointer in the menus (ui_mouse.h): the game's
 * layouts read through the layout extension's lookups, the pointer's tick
 * (port/input/pointer.h), the hit test (ui_mouse_geom.h).
 */
#include "ui_mouse.h"

#include <string.h>

#include "../core/region.h" /* ico_region_cur */
#include "layout_ext.h"
#include "photo_mode.h" /* ico_photo_active */
#include "pointer.h"
#include "settings.h"
#include "ui_mouse_geom.h"

_Static_assert((int)UI_MOUSE_ROLE_AUTO == (int)LT_POINTER_AUTO &&
                   (int)UI_MOUSE_ROLE_NONE == (int)LT_POINTER_NONE &&
                   (int)UI_MOUSE_ROLE_LEFT == (int)LT_POINTER_LEFT &&
                   (int)UI_MOUSE_ROLE_RIGHT == (int)LT_POINTER_RIGHT &&
                   (int)UI_MOUSE_ROLE_STEP == (int)LT_POINTER_STEP &&
                   (int)UI_MOUSE_ROLE_UP == (int)LT_POINTER_UP &&
                   (int)UI_MOUSE_ROLE_DOWN == (int)LT_POINTER_DOWN &&
                   (int)UI_MOUSE_ROLE_SQUARE == (int)LT_POINTER_SQUARE,
               "ui_mouse_geom.h's roles are layout_ext.h's");

/* the game's side (common/; layout_texture.h declares the lt_* calls) */
extern PadState pad[16];
/* layout_action.c: whether the memory card screen takes the pointer on file
   slot 0..9 although its item row is masked (an empty slot on the Save screen) */
extern int la_host_mc_slot_pickable(int slot);

/* play and its scenes (layout_texture.c init_layout_texture; mouse_look.h),
   the running disc's (port/core/region.h: 54 and 55 on the European disc) */
#define LAYOUT_PLAY (ico_region_cur()->layout_play)
#define LAYOUT_SCENE (ico_region_cur()->layout_scene)
/* the memory card file select (layout_action.c, 14): file i's picture is
   row 52 + i, its item row 62 + i (23 + i and 33 + i on the Japanese disc) */
#define LAYOUT_MC_FILES (ico_region_cur()->layout_mc_files)
#define ROW_MC_PICTURE (ico_region_cur()->row_mc_picture)
#define ROW_MC_ITEM (ico_region_cur()->row_mc_item)

#define CHAIN_MAX 16
#define ROWS_MAX (LT_EXT_MAX_PROPERTIES + LT_GAME_PROPERTY_COUNT_MAX)
#define WHEEL_QUEUE 3

static struct {
    int haveView;
    float outW, outH;
    UiMouseView view;
    int active; /* a menu is up (ico_pointer_menu) */
    int hidden; /* a key or pad press since the mouse was last used */
    int quiet;  /* ticks without the mouse, up to 2 */
    int wheel;  /* notches waiting, up positive, at most WHEEL_QUEUE */
    int wheelWait;
} s_m;

static UiMouseRow s_rows[ROWS_MAX];
/* the rows an item link of a candidate names (gatherRows) */
static unsigned char s_named[ROWS_MAX];

void ui_mouse_set_view(int outW, int outH, int boxX, int boxY, int boxW, int boxH)
{
    if (outW <= 0 || outH <= 0 || boxW <= 0 || boxH <= 0) {
        s_m.haveView = 0;
        return;
    }
    s_m.haveView = 1;
    s_m.outW = (float)outW;
    s_m.outH = (float)outH;
    s_m.view.x = (float)boxX;
    s_m.view.y = (float)boxY;
    s_m.view.w = (float)boxW;
    s_m.view.h = (float)boxH;
}

void ui_mouse_reset(void)
{
    memset(&s_m, 0, sizeof(s_m));
    ico_pointer_reset();
}

int ui_mouse_grid_box_unit(const float grid[4], float unit[4])
{
    const UiMouseView *v = &s_m.view;
    if (!s_m.haveView) {
        return 0;
    }
    unit[0] = (v->x + grid[0] * v->w / 640.0f) / s_m.outW;
    unit[1] = (v->y + (grid[1] - 2.0f) * v->h / 448.0f) / s_m.outH;
    unit[2] = grid[2] * v->w / 640.0f / s_m.outW;
    unit[3] = grid[3] * v->h / 448.0f / s_m.outH;
    return 1;
}

int ui_mouse_menu_active(void)
{
    return s_m.active && !s_m.hidden;
}

/* the current layout and its link chain, as exec_layout_texture walks it */
static int chainOf(int *list)
{
    int n = 0;
    for (int l = current_layout_id; l >= 0 && n < CHAIN_MAX; l = lt_ext_layout(l)->link) {
        list[n++] = l;
    }
    return n;
}

/* a menu: not play or a scene, and a cursor somewhere in the chain */
static int menuUp(void)
{
    int list[CHAIN_MAX];
    if (current_layout_id == LAYOUT_PLAY || current_layout_id == LAYOUT_SCENE) {
        return 0;
    }
    const int n = chainOf(list);
    for (int i = 0; i < n; i++) {
        if (lt_ext_layout(list[i])->curItem >= 0) {
            return 1;
        }
    }
    return 0;
}

/* the rows of the chain, with the layout whose cursor each one moves: a
   port row in a chained layout with no cursor of its own goes with the
   current layout's (display_texture's rule, layout_texture.c), any other
   row with its own layout's; a row whose cursor layout has no cursor is
   left out */
static int gatherRows(void)
{
    int list[CHAIN_MAX];
    int n = 0;
    const int chain = chainOf(list);
    const int curHas = lt_ext_layout(current_layout_id)->curItem >= 0;
    for (int c = 0; c < chain; c++) {
        const LtProp *lay = lt_ext_layout(list[c]);
        for (int j = lay->first; j < lay->last && n < ROWS_MAX; j++) {
            const LtProperty *e = lt_ext_prop(j);
            int owner = list[c];
            if (lay->curItem < 0) {
                /* a button prompt moves no cursor: taken whatever the
                   current layout has (the Continue screen's has none) */
                const int prompt = lt_ext_pointer_role(j) == LT_POINTER_SQUARE;
                if (!lt_ext_is_port_prop(e) || (!curHas && !prompt)) {
                    continue;
                }
                owner = prompt ? list[c] : current_layout_id;
            }
            UiMouseRow *r = &s_rows[n++];
            r->index = j;
            r->layout = owner;
            r->dispX = e->dispX;
            r->dispY = e->dispY;
            r->dispW = e->dispW;
            r->dispH = e->dispH;
            r->texW = e->texW;
            r->texH = e->texH;
            r->centerX = e->centerX;
            r->masked = e->masked;
            r->visible = lt_host_property_visible(j);
            r->role = lt_ext_pointer_role(j);
            r->itemLinks =
                e->upItem >= 0 || e->downItem >= 0 || e->leftItem >= 0 || e->rightItem >= 0;
            r->ownerItem = e->ownerItem;
            /* on the Save screen an empty slot's item row is masked but its picture
               is shown, and the pad saves there: the picture is that item */
            if (owner == LAYOUT_MC_FILES && j >= ROW_MC_PICTURE && j < ROW_MC_PICTURE + 10 &&
                r->ownerItem < 0 && !r->masked && la_host_mc_slot_pickable(j - ROW_MC_PICTURE)) {
                r->ownerItem = j - ROW_MC_PICTURE + ROW_MC_ITEM;
            }
        }
    }
    /* reachable: the pad can put the cursor there (a row with layout links
       only, such as a panel that takes Triangle back, is no item unless
       it is) */
    memset(s_named, 0, sizeof(s_named));
    for (int i = 0; i < n; i++) {
        const LtProperty *e = lt_ext_prop(s_rows[i].index);
        const int names[4] = {e->upItem, e->downItem, e->leftItem, e->rightItem};
        for (int k = 0; k < 4; k++) {
            if (names[k] >= 0 && names[k] < ROWS_MAX) {
                s_named[names[k]] = 1;
            }
        }
    }
    for (int i = 0; i < n; i++) {
        UiMouseRow *r = &s_rows[i];
        const LtProp *cl = lt_ext_layout(r->layout);
        r->reachable = (r->index < ROWS_MAX && s_named[r->index]) || r->index == cl->curItem ||
                       r->index == cl->defaultItem;
    }
    return n;
}

static int hitAt(float x, float y, UiMouseHit *hit)
{
    float gx, gy;
    if (!s_m.haveView || !ui_mouse_to_grid(&s_m.view, x * s_m.outW, y * s_m.outH, &gx, &gy)) {
        return 0;
    }
    return ui_mouse_hit_test(s_rows, gatherRows(), gx, gy, hit);
}

/* the touch layer's question (pointer.h): which row is under the finger */
static int rowProbe(float nx, float ny, int *layout, int *row)
{
    UiMouseHit h;

    if (!hitAt(nx, ny, &h)) {
        return 0;
    }
    *layout = h.layout;
    *row = h.row;
    return 1;
}

void ui_mouse_tick(void)
{
    ico_pointer_set_row_probe(rowProbe);
    IcoPointerTick t;
    const int used = ico_pointer_take(&t);

    s_m.active = menuUp();
    ico_pointer_set_menu(s_m.active);
    /* the Japanese and Korean discs: the mouse's Cross and Circle trade places in
       their menus and photo mode, where Circle confirms (pointer.h) */
    ico_pointer_set_swap_face(lt_ext_confirm_button() == LT_PAD_CIRCLE &&
                              (s_m.active || ico_photo_active()));
    /* a key or a pad button (not one of the mouse's own, which arrive as
       pad buttons in the same or the next tick) hides the pointer until the
       mouse is used again */
    if (used) {
        s_m.hidden = 0;
        s_m.quiet = 0;
    } else {
        if (s_m.quiet < 2) {
            s_m.quiet++;
        }
        if (s_m.quiet >= 2 && pad[0].flags != 0) {
            s_m.hidden = 1;
        }
    }
    s_m.wheel += t.wheel;
    s_m.wheel = s_m.wheel > WHEEL_QUEUE    ? WHEEL_QUEUE
                : s_m.wheel < -WHEEL_QUEUE ? -WHEEL_QUEUE
                                           : s_m.wheel;
    if (s_m.wheelWait > 0) {
        s_m.wheelWait--;
    }
    if (!s_m.active || lt_fade_status() != 2 || lt_host_select_disabled() ||
        ui_settings_capturing()) {
        s_m.wheel = 0; /* nothing waits through a fade or into the next screen */
        return;
    }
    if (t.valid && (t.moved || t.clicks > 0)) {
        UiMouseHit hit;
        /* the New Game screen: only a click moves the cursor (a touch tap
           is a click, a drag over an item picks nothing) */
        const int ng = ui_new_game_screen_layout();
        const int clickOnly = ng >= 0 && current_layout_id == ng;
        if (hitAt(t.x, t.y, &hit) && (t.clicks > 0 || !clickOnly)) {
            lt_host_point_item(hit.layout, hit.item);
            if (t.clicks > 0) {
                /* a click on an item is the disc's confirm (Cross, Circle
                   on the Japanese disc) */
                pad[0].flags |= hit.action == UI_MOUSE_ACT_LEFT     ? LT_PAD_LEFT
                                : hit.action == UI_MOUSE_ACT_RIGHT  ? LT_PAD_RIGHT
                                : hit.action == UI_MOUSE_ACT_UP     ? LT_PAD_UP
                                : hit.action == UI_MOUSE_ACT_DOWN   ? LT_PAD_DOWN
                                : hit.action == UI_MOUSE_ACT_SQUARE ? LT_PAD_SQUARE
                                                                    : lt_ext_confirm_button();
            }
        }
    }
    /* a notch a move; the move's next tick has its pad cleared
       (exec_layout_texture), so the next notch waits a tick */
    if (s_m.wheel != 0 && s_m.wheelWait == 0) {
        pad[0].flags |= s_m.wheel > 0 ? LT_PAD_UP : LT_PAD_DOWN;
        s_m.wheel += s_m.wheel > 0 ? -1 : 1;
        s_m.wheelWait = 2; /* counted down at the start of the next two ticks */
    }
}

#if ICO_DIAG179 || (defined(ICO_RC_TOOLS) && ICO_RC_TOOLS && defined(__ANDROID__))
int ui_mouse_d179_menu(int *item)
{
    /* read only: the cursor's item of the layout in play, and whether a
       press is taken now (as this file's own tick checks it) */
    *item = current_layout_id >= 0 && current_layout_id < lt_ext_layout_count()
                ? lt_ext_layout(current_layout_id)->curItem
                : -1;
    return lt_fade_status() == 2 && !lt_host_select_disabled();
}
#endif
