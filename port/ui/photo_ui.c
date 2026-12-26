/*
 * port/ui/photo_ui.c
 *
 * Photo mode's screen (photo_ui.h): a port layout of one masked row whose
 * proc feeds port/game/photo_mode.h, and the HUD on the overlay.
 */
#include "photo_ui.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "font.h"
#include "input.h" /* the mouse's sensitivity */
#include "layout_ext.h"
#include "menu_font.h"
#include "mouse_look.h"
#include "pad_glyphs.h"
#include "options.h" /* ico_opt_mirror */
#include "photo_mode.h"
#include "popup.h"
#include "settings.h"
#include "strings.h"
#include "ui_list.h" /* ui_settings_add_row */

#ifdef ICO_RD
#include "rd.h"
#include "ui_internal.h" /* ui__draw_tex_quads */

/* seki/src/Texture.c: the rd texture of a texture table entry (0: none) */
extern unsigned int tex_HostTextureId(int idx);
#endif

/* the photo camera's degrees per mouse count at sensitivity 1 */
#define PHOTO_MOUSE_DEG 0.08f

/* the game's side */
extern PadState pad[16];
extern int stage_no;         /* common/src/main.c: 1 is the boot and title */
extern int systemStatus[12]; /* [0]: 1 PAL 50 Hz, 0 60 Hz; [1]: the frame step */
extern void NEGATIVE_SE(void);
extern void la_host_leave(void);
/* the object the game camera follows (omori/src/camera-root.c) and its root
   position (sugipon/src/geometryManager.c): photo mode's pivot, read once */
extern void *default_cameratarget_gobj;
extern void GetRootPosition(void *pos, void *obj);

static int s_layout = -1, s_row = -1;

static int photoProc(int first, int item);

const char *ui__photo_film_word(int mode, char *buf, size_t size)
{
    if (mode == ICO_PHOTO_FILM_DEJA) {
        return ui_str(UI_STR_PHOTO_FILM_DEJA);
    }
    if (mode <= 0 || mode >= ICO_PHOTO_FILM_MODES) {
        return ui_str(UI_STR_OFF);
    }
    snprintf(buf, size, "%d", mode);
    return buf;
}

int ui_photo_build(void)
{
    /* one row, masked: nothing drawn, no cursor (the layout's curItem -1),
       and a texel rectangle of its own as every port row has */
    s_row = ui_settings_add_row(120, 200, 400, 40, 0, -1, UI_STR_PHOTO_MODE, NULL, 0.0f,
                                UI_ALIGN_CENTER);
    if (s_row < 0) {
        return -1;
    }
    lt_ext_prop(s_row)->defaultMask = 1;
    LtProp l;
    memset(&l, 0, sizeof(l));
    l.first = s_row;
    l.last = s_row + 1;
    l.fadeInTime = 0.3f;
    l.fadeOutTime = 0.1f;
    l.colA = 0.0f; /* no dimming: the scene as it is */
    l.proc = photoProc;
    l.procFirst = 1;
    l.defaultItem = -1;
    l.curItem = -1;
    l.link = -1;
    s_layout = lt_ext_add_layout(&l);
    return s_layout;
}

int ui_photo_layout(void)
{
    return s_layout;
}

void ui_photo_reset(void)
{
    s_layout = s_row = -1;
    ico_photo_exit();
}

int ui_photo_available(void)
{
    return stage_no > 1;
}

static int photoProc(int first, int item)
{
    (void)item;
    if (first) {
        /* 25 or 30 Main ticks a second: the frame step over the field rate */
        const int step = systemStatus[1] > 0 ? systemStatus[1] : 2;
        ico_photo_set_tick_hz((systemStatus[0] ? 50 : 60) / step);
        if (default_cameratarget_gobj != NULL) {
            float pos[4];
            GetRootPosition(pos, default_cameratarget_gobj);
            ico_photo_set_subject(pos);
        } else {
            ico_photo_set_subject(NULL);
        }
        ico_photo_enter();
    }
    /* the mouse's motion since the last tick (the window captures it
       while photo mode is open), taken every tick and dropped while the
       screen fades */
    float mdx, mdy;
    const int moved = ico_mouse_look_take(&mdx, &mdy);
    if (lt_fade_status() != 2) {
        return -1;
    }
    IcoPhotoPad p;
    p.held = (unsigned int)pad[0].now;
    p.pressed = (unsigned int)pad[0].flags;
    memcpy(p.ana, pad[0].ana, sizeof(p.ana));
    /* the right stick as pushed: Invert camera X / Y are the game camera's,
       and photo mode's [photo] invert_y is its own (input.h
       ico_input_stick_as_pushed); Mirror mode's turn stays, as the
       mouse's below */
    ico_input_stick_as_pushed(p.ana);
    if (!ico_photo_active()) {
        ico_photo_enter(); /* came back without a first call (a reset) */
    }
    if (moved) {
        /* right turns right and up looks up, as the stick; the picture
           mirrored, so is the turn (the stick's x is negated the same way,
           ico_input_mirror); photo mode's [photo] invert_y as the stick's,
           not Invert camera up/down (the game camera's) */
        const IcoBindings *b = ico_input_live_bindings();
        const float k = PHOTO_MOUSE_DEG * (b->mouse_sens > 0.0f ? b->mouse_sens : 1.0f);
        ico_photo_mouse_look((ico_opt_mirror() ? -mdx : mdx) * k,
                             (ico_photo_invert_y() ? mdy : -mdy) * k);
    }
    const int film = ico_photo_film();
    const int leave = ico_photo_update(&p);
    if (!leave && ico_photo_film() != film) {
        /* Right cycled the Film effect: say which */
        char val[16];
        ui_settings_apply_language();
        ui_popup_push(ui_str(UI_STR_OPT_FILM_EFFECT),
                      ui__photo_film_word(ico_photo_film(), val, sizeof(val)));
    }
    if (leave) {
        ico_photo_exit();
        NEGATIVE_SE();
        la_host_leave();
        /* the pause menu, the cursor on the row (settings.c) */
        return ui_settings_photo_back();
    }
    return -1;
}

void ui_photo_capture_done(int ok, const char *name)
{
    ui_settings_apply_language();
    ui_popup_push(ui_str(ok ? UI_STR_PHOTO_SAVED : UI_STR_PHOTO_FAILED), name ? name : "");
    fprintf(stderr, "photo: %s %s\n", ok ? "saved" : "not saved", name ? name : "");
}

/* ------------------------------------------------------------ the HUD */

#define HUD_SIZE 17.0f
#define HUD_X UI_PHOTO_HUD_X
#define HUD_BOTTOM 438.0f
#define HUD_PITCH 21.0f
/* the widest line's room: the 640-wide grid less the margins either side */
#define HUD_ROOM UI_PHOTO_HUD_ROOM

#ifdef ICO_RD
/* t with its first "%s" or "%d" replaced by arg (the translations are data,
   not formats), into buf */
static void fill(char *buf, size_t size, const char *t, const char *mark, const char *arg)
{
    const char *at = strstr(t, mark);
    if (at) {
        snprintf(buf, size, "%.*s%s%s", (int)(at - t), t, arg, at + strlen(mark));
    } else {
        snprintf(buf, size, "%s %s", t, arg);
    }
}

/* line 0: "Photo mode: Free camera, speed Normal" (the speed only for the
   free camera, the one it changes) */
static void hudTitle(char *buf, size_t size, const IcoPhotoState *st)
{
    const int freeCam = st->mode == ICO_PHOTO_CAM_FREE;
    /* French sets its colon apart */
    const char *colon = ui_get_language() == UI_LANG_FR ? " : " : ": ";
    const char *cam = ui_str(freeCam ? UI_STR_PHOTO_CAM_FREE : UI_STR_PHOTO_CAM_ORBIT);
    if (!freeCam) {
        snprintf(buf, size, "%s%s%s", ui_str(UI_STR_PHOTO_MODE), colon, cam);
        return;
    }
    static const UiStrId words[3] = {UI_STR_PHOTO_SPEED_SLOW, UI_STR_PHOTO_SPEED_NORMAL,
                                     UI_STR_PHOTO_SPEED_FAST};
    const int sp = st->speed >= 0 && st->speed < 3 ? st->speed : ICO_PHOTO_SPEED_NORMAL;
    char speed[64];
    fill(speed, sizeof(speed), ui_str(UI_STR_PHOTO_SPEED), "%s", ui_str(words[sp]));
    snprintf(buf, size, "%s%s%s, %s", ui_str(UI_STR_PHOTO_MODE), colon, cam, speed);
}

/* ---------------------------------------- the panel's items */

/* the buttons the panel names */
typedef enum HudBtn {
    BTN_LSTICK,
    BTN_RSTICK,
    BTN_UP,
    BTN_DOWN,
    BTN_RIGHT,
    BTN_L1,
    BTN_R1,
    BTN_L2,
    BTN_R2,
    BTN_L3,
    BTN_R3,
    BTN_SELECT,
    BTN_CROSS,
    BTN_CIRCLE,
    BTN_SQUARE,
    BTN_TRIANGLE,
    BTN_NONE
} HudBtn;

/* each button's picture on the game's sheets (-1: none), its name (a
   string, else a literal: the sheets' L1 .. R2 say the same) for when it
   has no picture or the loaded tables are not the PAL ones, and the
   binding target it stands for (a stick: its up; the four follow) */
static const struct {
    int glyph;
    int str;
    const char *literal;
    int target;
} kBtn[BTN_NONE] = {
    {-1, UI_STR_STICK_LEFT, NULL, ICO_T_LSTICK_UP},
    {-1, UI_STR_STICK_RIGHT, NULL, ICO_T_RSTICK_UP},
    {-1, UI_STR_PHOTO_UP, NULL, ICO_T_UP},
    {-1, UI_STR_PHOTO_DOWN, NULL, ICO_T_DOWN},
    {-1, UI_STR_PHOTO_RIGHT, NULL, ICO_T_RIGHT},
    {LT_GLYPH_L1, -1, "L1", ICO_T_L1},
    {LT_GLYPH_R1, -1, "R1", ICO_T_R1},
    {LT_GLYPH_L2, -1, "L2", ICO_T_L2},
    {LT_GLYPH_R2, -1, "R2", ICO_T_R2},
    {-1, -1, "L3", ICO_T_L3},
    {-1, -1, "R3", ICO_T_R3},
    {-1, UI_STR_BTN_SELECT, NULL, ICO_T_SELECT},
    {LT_GLYPH_CROSS, UI_STR_BTN_CROSS, NULL, ICO_T_CROSS},
    {LT_GLYPH_CIRCLE, UI_STR_BTN_CIRCLE, NULL, ICO_T_CIRCLE},
    {LT_GLYPH_SQUARE, UI_STR_BTN_SQUARE, NULL, ICO_T_SQUARE},
    {LT_GLYPH_TRIANGLE, UI_STR_BTN_TRIANGLE, NULL, ICO_T_TRIANGLE},
};

/* the name of the first key (or else the first mouse button) bound to
   target, into out; 0 when neither device has one */
static int keyName(int target, char *out, size_t size)
{
    static const int kinds[2] = {ICO_SRC_KEY, ICO_SRC_MOUSE};
    char row[64];

    for (int k = 0; k < 2; k++) {
        const char *t = ico_bindings_row_text(ico_input_live_bindings(), kinds[k], target, row,
                                              (unsigned)sizeof(row));
        if (!t || t[0] == '\0' || strcmp(t, "none") == 0) {
            continue;
        }
        const char *comma = strchr(t, ',');
        const int len = (int)(comma ? (size_t)(comma - t) : strlen(t));
        if (k == 1) {
            snprintf(out, size, "%s %.*s", ui_str(UI_STR_PHOTO_MOUSE_PREFIX), len, t);
        } else {
            snprintf(out, size, "%.*s", len, t);
        }
        return 1;
    }
    return 0;
}

/* your key for button b in square brackets, stored in the set ("[W A S D]"
   for a stick: up, left, down, right); NULL when one is missing */
static const char *keysFor(UiHudSet *set, HudBtn b)
{
    if (set->nkeys >= UI_HUD_KEYS) {
        return NULL;
    }
    char *dst = set->keys[set->nkeys];
    const size_t size = sizeof(set->keys[0]);
    char name[4][24];
    if (b == BTN_LSTICK || b == BTN_RSTICK) {
        /* the targets run up, down, left, right */
        static const int order[4] = {0, 2, 1, 3};
        for (int i = 0; i < 4; i++) {
            if (!keyName(kBtn[b].target + order[i], name[i], sizeof(name[i]))) {
                return NULL;
            }
        }
        snprintf(dst, size, "[%s %s %s %s]", name[0], name[1], name[2], name[3]);
    } else {
        if (!keyName(kBtn[b].target, name[0], sizeof(name[0]))) {
            return NULL;
        }
        snprintf(dst, size, "[%s]", name[0]);
    }
    set->nkeys++;
    return dst;
}

static void addIcon(UiHudSet *set, UiHudItem *it, HudBtn b, int keyboard)
{
    if (it->nicon >= UI_HUD_ICONS) {
        return;
    }
    UiHudIcon *ic = &it->icon[it->nicon++];
    ic->glyph = -1;
    ic->piece = -1;
    ic->word = keyboard ? keysFor(set, b) : NULL;
    if (ic->word) {
        return;
    }
    /* L3, R3 and Select have no picture on the disc's sheets: the set in
       force's where it has one (Xbox, Nintendo: LS, RS; Select: the
       Dreamcast's D, the Xbox Back, the Minus ...), or a full-pull picture
       (settings_pads.h), drawn in the word's place, else the word */
    const int piece = b == BTN_L3       ? PAD_GLYPHS_L3
                      : b == BTN_R3     ? PAD_GLYPHS_R3
                      : b == BTN_SELECT ? PAD_GLYPHS_SELECT
                                        : -1;
    if (piece >= 0 && pad_glyphs_draws(piece)) {
        ic->piece = piece;
    }
    /* the disc's picture where its sheet has one, or the button pictures'
       art while a set is in force or the button shows a full-pull picture
       (layout_ext.h lt_ext_glyph_available) */
    if (kBtn[b].glyph >= 0 && lt_ext_glyph_available(kBtn[b].glyph)) {
        ic->glyph = kBtn[b].glyph;
        return;
    }
    ic->word = kBtn[b].str >= 0 ? ui_str((UiStrId)kBtn[b].str) : kBtn[b].literal;
}

static void addItem(UiHudSet *set, int line, UiStrId word, HudBtn a, HudBtn b, int keyboard)
{
    if (set->n >= UI_HUD_ITEMS) {
        return;
    }
    UiHudItem *it = &set->item[set->n++];
    memset(it, 0, sizeof(*it));
    it->line = line;
    it->text = ui_str(word);
    addIcon(set, it, a, keyboard);
    if (b != BTN_NONE) {
        addIcon(set, it, b, keyboard);
    }
}

void ui__photo_hud_build(UiHudSet *set, int freeCam, int keyboard, const char *title,
                         const char *fov)
{
    memset(set, 0, sizeof(*set));
    set->item[set->n].line = 0;
    set->item[set->n++].text = title;
    if (freeCam) {
        addItem(set, 1, UI_STR_PHOTO_ACT_MOVE, BTN_LSTICK, BTN_NONE, keyboard);
        addItem(set, 1, UI_STR_PHOTO_ACT_LOOK, BTN_RSTICK, BTN_NONE, keyboard);
        addItem(set, 1, UI_STR_PHOTO_ACT_RISE, BTN_UP, BTN_DOWN, keyboard);
    } else {
        addItem(set, 1, UI_STR_PHOTO_ACT_CIRCLE, BTN_LSTICK, BTN_NONE, keyboard);
        addItem(set, 1, UI_STR_PHOTO_ACT_NEARFAR, BTN_RSTICK, BTN_NONE, keyboard);
        addItem(set, 1, UI_STR_PHOTO_ACT_ZOOM, BTN_UP, BTN_DOWN, keyboard);
    }
    addItem(set, 2, UI_STR_PHOTO_ACT_ROLL, BTN_L1, BTN_R1, keyboard);
    addItem(set, 2, UI_STR_PHOTO_ACT_ZOOM, BTN_L2, BTN_R2, keyboard);
    addItem(set, 2, UI_STR_PHOTO_ACT_SWITCH, BTN_L3, BTN_NONE, keyboard);
    addItem(set, 2, UI_STR_PHOTO_ACT_SPEED, BTN_R3, BTN_NONE, keyboard);
    addItem(set, 2, UI_STR_PHOTO_ACT_RESET, BTN_SELECT, BTN_NONE, keyboard);
    /* the save is the disc's confirm (photo_mode.h ico_photo_save_button) */
    addItem(set, 3, UI_STR_PHOTO_ACT_SAVE,
            ico_photo_save_button() == ICO_PHOTO_CIRCLE ? BTN_CIRCLE : BTN_CROSS, BTN_NONE,
            keyboard);
    addItem(set, 3, UI_STR_PHOTO_ACT_HIDE, BTN_SQUARE, BTN_NONE, keyboard);
    addItem(set, 3, UI_STR_PHOTO_ACT_BACK, BTN_TRIANGLE, BTN_NONE, keyboard);
    addItem(set, 3, UI_STR_PHOTO_ACT_FILM, BTN_RIGHT, BTN_NONE, keyboard);
    set->item[set->n].line = 4;
    set->item[set->n++].text = fov;
}

/* an icon's width at size: a picture's box beside a label of that em (the
   game's own pairing, layout_ext.h lt_ext_glyph_box), else its word's */
static float iconWidth(const UiHudIcon *ic, float size)
{
    if (ic->glyph >= 0) {
        int w = 0;
        lt_ext_glyph_box(ic->glyph, size, &w, NULL);
        return (float)w;
    }
    return ic->word && ic->word[0] ? ui_measure_menu_text(size, ic->word) : 0.0f;
}

/* the gaps, in sizes: between an item's pictures, picture to word, item to
   item (squeezed to this fraction at the most when a line is too wide) */
#define GAP_ICON 0.16f
#define GAP_WORD 0.34f
#define GAP_ITEM 1.1f
#define GAP_MIN 0.4f

float ui__photo_hud_layout(const UiHudItem *items, int n, float size, float room, UiHudPlaced *out)
{
    float widest = 0.0f;

    memset(out, 0, sizeof(out[0]) * (size_t)n);
    for (int line = 0; line < UI_HUD_LINES; line++) {
        float natural = 0.0f, gaps = 0.0f;
        int count = 0;
        /* each item's own width, then the line's */
        float w[UI_HUD_ITEMS] = {0};
        for (int i = 0; i < n; i++) {
            if (items[i].line != line) {
                continue;
            }
            float iw = 0.0f;
            for (int k = 0; k < items[i].nicon; k++) {
                const float cw = iconWidth(&items[i].icon[k], size);
                out[i].iconW[k] = cw;
                iw += cw + (k > 0 ? GAP_ICON * size : 0.0f);
            }
            const float tw = items[i].text && items[i].text[0]
                                 ? ui_measure_menu_text(size, items[i].text)
                                 : 0.0f;
            out[i].textW = tw;
            iw += tw + (items[i].nicon > 0 && tw > 0.0f ? GAP_WORD * size : 0.0f);
            w[i] = iw;
            natural += iw;
            gaps += count > 0 ? GAP_ITEM * size : 0.0f;
            count++;
        }
        float gapScale = 1.0f;
        if (natural + gaps > room && gaps > 0.0f) {
            gapScale = 1.0f - (natural + gaps - room) / gaps;
            gapScale = gapScale < GAP_MIN ? GAP_MIN : gapScale;
        }
        float x = 0.0f;
        int first = 1;
        for (int i = 0; i < n; i++) {
            if (items[i].line != line) {
                continue;
            }
            x += first ? 0.0f : GAP_ITEM * size * gapScale;
            first = 0;
            out[i].x0 = x;
            float ix = x;
            for (int k = 0; k < items[i].nicon; k++) {
                out[i].iconX[k] = ix;
                ix += out[i].iconW[k] + GAP_ICON * size;
            }
            if (items[i].nicon > 0) {
                ix += GAP_WORD * size - GAP_ICON * size;
            }
            out[i].textX = ix;
            x += w[i];
            out[i].x1 = x;
        }
        widest = x > widest ? x : widest;
    }
    return widest;
}

float ui__photo_hud_fit(const UiHudItem *items, int n, float *size, float room, UiHudPlaced *out)
{
    float w = ui__photo_hud_layout(items, n, *size, room, out);
    for (int i = 0; i < 8 && w > room; i++) {
        /* after the first step a little under the ratio, so it converges */
        *size *= room / w * (i > 0 ? 0.99f : 1.0f);
        w = ui__photo_hud_layout(items, n, *size, room, out);
    }
    return w;
}

/* The button pictures' art (pad_glyphs.h) while a set is in force or the
   button shows a full-pull picture (pad_glyphs_draws), in the disc glyph's
   box at the same place (its left edge x, its middle on mid):
   its ink fitted inside the box and centred on it (lt_ext_art_fit), so the
   panel's gaps between pictures and words stay, rasterised at the size it
   is shown on the output (the overlay's pixels per y unit); 1 when drawn,
   0 to draw the disc's picture instead. */
static int hudArt(int glyph, float x, float mid, float size)
{
    if (!pad_glyphs_draws(glyph)) {
        return 0;
    }
    int w = 0, h = 0;
    lt_ext_glyph_box(glyph, size, &w, &h);
    if (w <= 0 || h <= 0) {
        return 0;
    }
    float in[4], fit[4], uv[4], letter = 0.0f;
    in[0] = x;
    in[1] = mid - (float)h * 0.5f;
    in[2] = x + (float)w;
    in[3] = in[1] + (float)h;
    if (!lt_ext_art_fit(glyph, in, fit, &letter)) {
        return 0;
    }
    float y0 = 0.0f, y1 = 0.0f;
    ui_overlay_map(0.0f, 0.0f, NULL, &y0);
    ui_overlay_map(0.0f, letter, NULL, &y1);
    const long px = lrintf((y1 - y0) / 16.0f);
    unsigned tex = 0;
    if (!pad_glyphs_texture(glyph, px < 1 ? 1 : (int)px, &tex, uv, NULL)) {
        return 0;
    }
    UiTexQuad q;
    q.x0 = fit[0];
    q.y0 = fit[1];
    q.x1 = fit[2];
    q.y1 = fit[3];
    q.u0 = uv[0];
    q.v0 = uv[1];
    q.u1 = uv[2];
    q.v1 = uv[3];
    static const uint8_t grey[4] = {0x80, 0x80, 0x80, 0x80};
    ui__draw_tex_quads(tex, &q, 1, grey, 0, NULL, 0);
    return 1;
}

/* A stick press's or Select's picture of the set in force (piece
   PAD_GLYPHS_L3 / _R3 / _SELECT: no disc picture to stand in for) in its word's place: a box as wide as
   the word (w, grid units, from x) and as tall as the L1 picture's, centred
   on mid; its ink at its group's fit (pad_glyphs_fit_box over L3 and R3, or Select alone, as
   lt_ext_art_fit fits the eight in the disc's boxes), centred, at the size
   it is shown on the output.  1 when drawn, 0 to draw the word. */
static int hudPiece(int piece, float x, float mid, float size, float w)
{
    int bw = 0, h = 0;
    lt_ext_glyph_box(LT_GLYPH_L1, size, &bw, &h);
    const int style = pad_glyphs_style();
    const float a = pad_glyphs_aspect(style, piece), hk = pad_glyphs_height(style, piece);
    const float L =
        w > 0.0f && h > 0 ? pad_glyphs_fit_box(style, piece, w / UI_X_PER_Y, (float)h) : 0.0f;
    if (!(a > 0.0f) || !(hk > 0.0f) || !(L > 0.0f)) {
        return 0;
    }
    const float ph = L * hk, pw = ph * UI_X_PER_Y * a, cx = x + w * 0.5f;
    float y0 = 0.0f, y1 = 0.0f, uv[4];
    ui_overlay_map(0.0f, 0.0f, NULL, &y0);
    ui_overlay_map(0.0f, L, NULL, &y1);
    const long px = lrintf((y1 - y0) / 16.0f);
    unsigned tex = 0;
    if (!pad_glyphs_texture(piece, px < 1 ? 1 : (int)px, &tex, uv, NULL)) {
        return 0;
    }
    UiTexQuad q;
    q.x0 = cx - pw * 0.5f;
    q.x1 = cx + pw * 0.5f;
    q.y0 = mid - ph * 0.5f;
    q.y1 = mid + ph * 0.5f;
    q.u0 = uv[0];
    q.v0 = uv[1];
    q.u1 = uv[2];
    q.v1 = uv[3];
    static const uint8_t grey[4] = {0x80, 0x80, 0x80, 0x80};
    ui__draw_tex_quads(tex, &q, 1, grey, 0, NULL, 0);
    return 1;
}

/* one picture of the game's button sheets, its box's left edge at x and its
   middle on mid (grid units): the texture the menus draw it from (the
   table's texNo, layout_ext.h lt_ext_glyph_texture) magnified onto the
   output with bilinear filtering as the menus' text is, the texel
   rectangle half a texel in on each side as display_texture samples it */
static void hudGlyph(int glyph, float x, float mid, float size)
{
    if (hudArt(glyph, x, mid, size)) {
        return;
    }
    const int no = lt_ext_glyph_texture(glyph);
    const unsigned tex = no >= 0 ? tex_HostTextureId(no) : 0u;
    if (!tex) {
        return;
    }
    int uvwh[4], w = 0, h = 0;
    lt_ext_glyph_source(glyph, uvwh);
    lt_ext_glyph_box(glyph, size, &w, &h);
    UiTexQuad q;
    q.x0 = x;
    q.x1 = x + (float)w;
    q.y0 = mid - (float)h * 0.5f;
    q.y1 = q.y0 + (float)h;
    q.u0 = (float)uvwh[0] + 0.5f;
    q.v0 = (float)uvwh[1] + 0.5f;
    q.u1 = (float)(uvwh[0] + uvwh[2]) - 0.5f;
    q.v1 = (float)(uvwh[1] + uvwh[3]) - 0.5f;
    static const uint8_t grey[4] = {0x80, 0x80, 0x80, 0x80};
    ui__draw_tex_quads(tex, &q, 1, grey, 0, NULL, 0);
}
#endif

void ui_photo_draw_overlay(const struct RdOverlayCtx *ctx)
{
#ifdef ICO_RD
    if (!ctx || !ico_photo_hud() || !ui_font_init()) {
        return;
    }
    ui_settings_apply_language();
    IcoPhotoState st;
    ico_photo_get(&st);
    char fov[96] = "";
    const float fovNow = ico_photo_fov_now();
    if (fovNow > 0.0f) {
        char deg[16];
        snprintf(deg, sizeof(deg), "%d", (int)(fovNow + 0.5f));
        fill(fov, sizeof(fov), ui_str(UI_STR_PHOTO_FOV), "%d", deg);
    }
    char title[160];
    hudTitle(title, sizeof(title), &st);
    /* your keys once a key or the mouse was the last thing pressed, the
       pad's buttons before that */
    const int kind = ico_input_last_seen_press_kind();
    static UiHudSet set;
    static UiHudPlaced at[UI_HUD_ITEMS];
    ui__photo_hud_build(&set, st.mode == ICO_PHOTO_CAM_FREE,
                        kind == ICO_SRC_KEY || kind == ICO_SRC_MOUSE, title, fov);
    ui_begin_overlay(ctx);
    /* the text smaller when the widest line (a long translation) would
       leave the screen */
    float size = HUD_SIZE;
    float w = ui__photo_hud_fit(set.item, set.n, &size, HUD_ROOM, at);
    w = w > HUD_ROOM ? HUD_ROOM : w;
    const float top = HUD_BOTTOM - (float)UI_HUD_LINES * HUD_PITCH;
    static const uint8_t panel[4] = {6, 6, 9, 0x50};
    ui_draw_rect(HUD_X - 8.0f, top - 6.0f, HUD_X + w + 8.0f, HUD_BOTTOM + 4.0f, panel);
    static const uint8_t titleCol[4] = {0x80, 0x7C, 0x70, 0x80}, body[4] = {0x6A, 0x68, 0x62, 0x80},
                         pic[4] = {0x7A, 0x78, 0x70, 0x80};
    float asc, desc, cap;
    ui_menu_font_metrics(size, &asc, &desc, &cap);
    for (int i = 0; i < set.n; i++) {
        const UiHudItem *it = &set.item[i];
        const float mid = top + (float)it->line * HUD_PITCH + asc - cap * 0.5f;
        for (int k = 0; k < it->nicon; k++) {
            const UiHudIcon *ic = &it->icon[k];
            if (ic->glyph >= 0) {
                hudGlyph(ic->glyph, HUD_X + at[i].iconX[k], mid, size);
            } else if (ic->piece >= 0 && ic->word &&
                       hudPiece(ic->piece, HUD_X + at[i].iconX[k], mid, size,
                                ui_measure_menu_text(size, ic->word))) {
                /* the picture in the word's place */
            } else if (ic->word && ic->word[0]) {
                ui_draw_menu_text(HUD_X + at[i].iconX[k], mid, size, pic, ic->word,
                                  UI_VALIGN_MIDDLE, UI_INK_LIGHT, NULL);
            }
        }
        if (it->text && it->text[0]) {
            /* the menus' look, the 1x strip magnified */
            ui_draw_menu_text(HUD_X + at[i].textX, mid, size, it->line == 0 ? titleCol : body,
                              it->text, UI_VALIGN_MIDDLE | UI_COUNTER, UI_INK_LIGHT, NULL);
        }
    }
    ui_end_overlay();
#else
    (void)ctx;
#endif
}
