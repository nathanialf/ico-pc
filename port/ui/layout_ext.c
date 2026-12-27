/*
 * port/ui/layout_ext.c
 *
 * The extension of texLayout and texProperty (layout_ext.h).
 */
#include "layout_ext.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "font.h"
#include "../core/region.h" /* ico_region_cur: the running disc */
#include "menu_font.h"
#include "menu_text.h"
#include "pad_glyphs.h"
#include "strings.h"
#include "ui_internal.h"
#ifdef ICO_RD
#include "rd.h" /* rd_get_scene_scale */
#endif

/* a label's bytes with its NUL: as long as the wrapped notes settings.c
   builds (setNote's 256), which the longer translations need (the Spanish
   mirror-screen note is 103 bytes) */
#define TEXT_MAX 256

/* The capitals' middle of a label, above its box's centre.  The game's menu
   rows (a 20-texel sheet rectangle in a 20-field-line box) have it at texel
   9.0 of 20 (menu_text.c's anchors: Options, pause, vibration, Continue,
   New Game outside English), a texel (2 y units) above the centre of the
   box display_texture draws, so a port row placed on the game's grid lines
   up with the game's rows. */
#define ROW_CAPS_ABOVE_CENTRE 2.0f

enum { ROW_TEXT = 0, ROW_GLYPH, ROW_RECT, ROW_IMAGE };

typedef struct ExtRow {
    int kind;              /* ROW_TEXT, ROW_GLYPH, ROW_RECT, ROW_IMAGE */
    int glyph;             /* ROW_GLYPH: LtExtGlyph */
    unsigned char rgba[4]; /* ROW_RECT: the colour at a full row colour */
    float fill;            /* ROW_RECT: the left part drawn, 0..1 */
    uint32_t tex;          /* ROW_IMAGE: the page's RdTex id (0: nothing drawn) */
    int texW, texH;        /* ROW_IMAGE: the texel rectangle drawn, from (0, 0) */
    LtExtText text;
    char literal[TEXT_MAX];
    int hasLiteral;
    int base[4]; /* the last plain box (the glow maps from it) */
    int hasBase;
    int dim;        /* greyed (lt_ext_set_dim): the colour at half */
    int role;       /* LT_POINTER_* (lt_ext_set_pointer_role) */
    int titleSheet; /* on the title screen (lt_ext_set_title_sheet) */
} ExtRow;

static LtProp s_layouts[LT_EXT_MAX_LAYOUTS];
static LtProperty s_props[LT_EXT_MAX_PROPERTIES];
static ExtRow s_rows[LT_EXT_MAX_PROPERTIES];
static int s_layoutCount;
static int s_propCount;
static int s_circleBack = 1; /* [game] circle_back's default */

/* lt_ext_set_rim_of's table and the rim a row's label is drawn with (at
   the file's end) */
static void rimOfReset(void);
static int rowRim(const LtProperty *e);

void lt_ext_reset(void)
{
    memset(s_layouts, 0, sizeof(s_layouts));
    memset(s_props, 0, sizeof(s_props));
    memset(s_rows, 0, sizeof(s_rows));
    rimOfReset();
    s_layoutCount = 0;
    s_propCount = 0;
}

int lt_ext_add_layout(const LtProp *layout)
{
    if (!layout || s_layoutCount == LT_EXT_MAX_LAYOUTS) {
        static int logged;
        if (layout && !logged) {
            logged = 1;
            fprintf(stderr, "ui: layout extension full (%d layouts); a page is missing\n",
                    LT_EXT_MAX_LAYOUTS);
        }
        return -1;
    }
    s_layouts[s_layoutCount] = *layout;
    return LT_GAME_LAYOUT_COUNT + s_layoutCount++;
}

static ExtRow *rowOf(int index)
{
    int i = index - LT_GAME_PROPERTY_COUNT;
    return i >= 0 && i < s_propCount ? &s_rows[i] : NULL;
}

static void copyText(ExtRow *r, const char *utf8)
{
    size_t n = strlen(utf8);
    if (n >= TEXT_MAX) {
        n = TEXT_MAX - 1;
        /* do not cut a UTF-8 sequence */
        while (n > 0 && ((unsigned char)utf8[n] & 0xC0) == 0x80) {
            n--;
        }
    }
    memcpy(r->literal, utf8, n);
    r->literal[n] = '\0';
    r->hasLiteral = 1;
}

int lt_ext_add_property(const LtProperty *row, const LtExtText *text)
{
    if (!row || s_propCount == LT_EXT_MAX_PROPERTIES) {
        static int logged;
        if (row && !logged) {
            logged = 1;
            fprintf(stderr, "ui: layout extension full (%d properties); rows are missing\n",
                    LT_EXT_MAX_PROPERTIES);
        }
        return -1;
    }
    LtProperty *p = &s_props[s_propCount];
    ExtRow *r = &s_rows[s_propCount];
    *p = *row;
    p->texData = 0;
    if (p->dispW == 0 && p->texW == 0) {
        p->dispW = 400;
    }
    if (p->dispH == 0 && p->texH == 0) {
        p->dispH = 40;
    }
    memset(r, 0, sizeof(*r));
    if (text) {
        r->text = *text;
        r->text.text = NULL;
        if (text->text) {
            copyText(r, text->text);
        }
    }
    return LT_GAME_PROPERTY_COUNT + s_propCount++;
}

int lt_ext_set_text(int index, const char *utf8)
{
    ExtRow *r = rowOf(index);
    if (!r) {
        return -1;
    }
    if (utf8) {
        copyText(r, utf8);
    } else {
        r->hasLiteral = 0;
    }
    return 0;
}

int lt_ext_set_size(int index, float size)
{
    ExtRow *r = rowOf(index);
    if (!r) {
        return -1;
    }
    r->text.size = size;
    return 0;
}

int lt_ext_set_dim(int index, int dim)
{
    ExtRow *r = rowOf(index);
    if (!r) {
        return -1;
    }
    r->dim = dim != 0;
    return 0;
}

int lt_ext_row_dim(int index)
{
    ExtRow *r = rowOf(index);
    return r ? r->dim : 0;
}

int lt_ext_set_title_sheet(int index, int on)
{
    ExtRow *r = rowOf(index);
    if (!r) {
        return -1;
    }
    r->titleSheet = on != 0;
    return 0;
}

int lt_ext_set_pointer_role(int index, int role)
{
    ExtRow *r = rowOf(index);
    if (!r || role < LT_POINTER_AUTO || role > LT_POINTER_SQUARE) {
        return -1;
    }
    r->role = role;
    return 0;
}

int lt_ext_pointer_role(int index)
{
    ExtRow *r = rowOf(index);
    return r ? r->role : LT_POINTER_AUTO;
}

int lt_ext_set_str(int index, int strId)
{
    ExtRow *r = rowOf(index);
    if (!r) {
        return -1;
    }
    r->text.strId = strId;
    r->hasLiteral = 0;
    return 0;
}

const char *lt_ext_row_text(int index)
{
    ExtRow *r = rowOf(index);
    if (!r) {
        return "";
    }
    return r->hasLiteral ? r->literal : ui_str((UiStrId)r->text.strId);
}

int lt_ext_row_align(int index)
{
    ExtRow *r = rowOf(index);
    return r ? r->text.align : -1;
}

float lt_ext_row_size(int index)
{
    ExtRow *r = rowOf(index);
    if (!r) {
        return 0.0f;
    }
    return r->text.size > 0.0f ? r->text.size : UI_MENU_TEXT_SIZE;
}

/* The size a text row's label is set at in a box bw x units wide (the
   sheet geometry the caller's): a label wider than its box (a long option,
   another language) is set smaller to fit, down to 60 %; the widest line of
   a multi-line label counts.  A stepped value (LT_POINTER_STEP: between its
   arrows, which it would run under) down to LT_EXT_STEP_FIT_MIN */
static float rowFitSize(const ExtRow *r, const char *text, float bw)
{
    float size = r->text.size > 0.0f ? r->text.size : UI_MENU_TEXT_SIZE;
    if (bw > 0.0f) {
        const float w = ui_measure_menu_text(size, text);
        if (w > bw) {
            const float kMin = r->role == LT_POINTER_STEP ? LT_EXT_STEP_FIT_MIN : 0.6f;
            const float k = bw / w;
            size *= k < kMin ? kMin : k;
        }
    }
    return size;
}

float lt_ext_row_width_of(int index, const char *utf8)
{
    const ExtRow *r = rowOf(index);
    if (!r || r->kind != ROW_TEXT) {
        return 0.0f;
    }
    const int wasTitle = ui_menu_text_set_title(r->titleSheet);
    const float bw = (float)s_props[r - s_rows].dispW;
    const float w = ui_measure_menu_text(rowFitSize(r, utf8, bw), utf8);
    ui_menu_text_set_title(wasTitle);
    return w;
}

int lt_ext_row_text_lines(int index, float *capTop, float *bottom)
{
    ExtRow *r = rowOf(index);
    if (capTop) {
        *capTop = 0.0f;
    }
    if (bottom) {
        *bottom = 0.0f;
    }
    if (!r || r->kind != ROW_TEXT) {
        return 0;
    }
    const LtProperty *p = &s_props[r - s_rows];
    const char *text = r->hasLiteral ? r->literal : ui_str((UiStrId)r->text.strId);
    const int wasTitle = ui_menu_text_set_title(r->titleSheet);
    const float size = rowFitSize(r, text, (float)p->dispW);
    /* the anchor as the row's draw has it: the box display_texture draws
       starts a quarter field line into dispY and is dispH y units high, the
       strip is set on a whole field line */
    const float y = 2.0f * (float)p->dispY + 0.5f + (float)p->dispH * 0.5f - ROW_CAPS_ABOVE_CENTRE;
    const float ay = 2.0f * roundf(y * 0.5f);
    float top = 0.0f, bot = 0.0f;
    const int n = ui_menu_text_span(size, text, UI_VALIGN_MIDDLE, &top, &bot);
    ui_menu_text_set_title(wasTitle);
    if (capTop) {
        *capTop = (ay + top) * 0.5f;
    }
    if (bottom) {
        *bottom = (ay + bot) * 0.5f;
    }
    return n;
}

/* The glyphs' sources: the running disc's rows (port/core/region.h
   IcoRegionInfo.glyph, in LtExtGlyph order).  On the European disc rows 182
   and 184 are the save prompts' Cross and Triangle beside OK (181) and Back
   (183), 343 and 344 the key config screen's Square and Circle, 349, 346,
   348 and 347 its L1, R1, L2 and R2 labels, 301 and 302 the Options
   screen's value arrows; disp_h is the height each row has beside the
   game's 27-unit labels (its dispH, y units; the width is the rectangle's,
   a pixel a texel). */
_Static_assert((int)LT_GLYPH_COUNT == (int)ICO_GLYPH_COUNT &&
                   (int)LT_GLYPH_CROSS == ICO_GLYPH_CROSS && (int)LT_GLYPH_RIGHT == ICO_GLYPH_RIGHT,
               "layout_ext.h's glyphs are region.h's");

static const IcoGlyphRow *glyphOf(int g)
{
    return &ico_region_cur()->glyph[g];
}

int lt_ext_glyph_source(int glyph, int uvwh[4])
{
    if (glyph < 0 || glyph >= LT_GLYPH_COUNT) {
        return -1;
    }
    const IcoGlyphRow *g = glyphOf(glyph);
    if (uvwh) {
        uvwh[0] = g->u;
        uvwh[1] = g->v;
        uvwh[2] = g->w;
        uvwh[3] = g->h;
    }
    return g->row;
}

void lt_ext_glyph_box(int glyph, float size, int *w, int *h)
{
    float k = (size > 0.0f ? size : UI_MENU_TEXT_SIZE) / UI_MENU_TEXT_SIZE;
    if (glyph < 0 || glyph >= LT_GLYPH_COUNT) {
        glyph = 0;
    }
    if (w) {
        *w = (int)((float)glyphOf(glyph)->w * k + 0.5f);
    }
    if (h) {
        *h = (int)((float)glyphOf(glyph)->disp_h * k + 0.5f);
    }
}

int lt_ext_add_glyph(int glyph, int x, int y, float size)
{
    if (glyph < 0 || glyph >= LT_GLYPH_COUNT) {
        return -1;
    }
    LtProperty r;
    memset(&r, 0, sizeof(r));
    r.word0 = r.word4 = r.word8 = r.wordC = -1;
    r.ownerItem = -1;
    r.up = r.down = r.left = r.right = -1;
    r.rightItem = r.leftItem = r.downItem = r.upItem = -1;
    r.word40 = 1;
    r.dispX = x;
    r.dispY = y;
    lt_ext_glyph_box(glyph, size, &r.dispW, &r.dispH);
    r.texU = glyphOf(glyph)->u;
    r.texV = glyphOf(glyph)->v;
    r.texW = glyphOf(glyph)->w;
    r.texH = glyphOf(glyph)->h;
    /* never looked up (no stage range reaches a port row); a value of its
       own, so the fade-cancel check pairs no two glyph rows */
    r.texFileNo = 0x7000 + s_propCount;
    int i = lt_ext_add_property(&r, NULL);
    if (i >= 0) {
        ExtRow *e = &s_rows[i - LT_GAME_PROPERTY_COUNT];
        e->kind = ROW_GLYPH;
        e->glyph = glyph;
    }
    return i;
}

int lt_ext_is_glyph_row(const LtProperty *e)
{
    return lt_ext_is_port_prop(e) && s_rows[e - s_props].kind == ROW_GLYPH;
}

int lt_ext_glyph_tex_no(const LtProperty *e)
{
    if (!lt_ext_is_glyph_row(e)) {
        return -1;
    }
    return lt_ext_glyph_texture(s_rows[e - s_props].glyph);
}

int lt_ext_glyph_texture(int g)
{
    if (g < 0 || g >= LT_GLYPH_COUNT) {
        return -1;
    }
    const IcoGlyphRow *k = glyphOf(g);
    if (k->row < 0 || k->row >= LT_GAME_PROPERTY_COUNT) {
        return -1;
    }
    const LtProperty *src = &texProperty[k->row];
    if (src->texU != k->u || src->texV != k->v || src->texW != k->w || src->texH != k->h ||
        src->texNo < 0) {
        return -1;
    }
    return src->texNo;
}

/* a row's draw key: the row and the pass (1 the label or words, 2 the
   glow), so the presenter blends a row that moves or fades */
static uint64_t rowKey(const LtProperty *e, int glow)
{
    return ((uint64_t)(uintptr_t)e << 2) ^ (uint64_t)(glow ? 2u : 1u);
}

/* ------------------------------------------------ the button pictures

   The art of another controller (pad_glyphs.h) where the disc's button
   glyph would be.  A row shows a button when it is a port glyph row of a
   button, or a game row that draws one of the disc's button sources: the
   same texture file (texFileNo) and texel rectangle as the running disc's
   source row for that button (region.h IcoGlyphRow), so the save prompts,
   Button Configuration's columns and every copy of them are found on each
   disc from its own tables.  The tables are the disc's, loaded at run
   time (and the tests' fakes): the match is made from them at each call
   (eight comparisons) rather than kept in a map that a reload would leave
   stale.  The menu arrows never (no art for them). */
_Static_assert((int)PAD_GLYPHS_REQUIRED == (int)LT_GLYPH_LEFT,
               "pad_glyphs.h's required pieces are the button glyphs before the arrows (its "
               "stick presses, pieces 8 and 9, are no LtExtGlyph: the arrows keep the disc's)");

static int gameGlyphOf(const LtProperty *e)
{
    for (int g = 0; g < PAD_GLYPHS_REQUIRED; g++) {
        const IcoGlyphRow *k = glyphOf(g);
        if (k->row < 0 || k->row >= LT_GAME_PROPERTY_COUNT) {
            continue;
        }
        const LtProperty *src = &texProperty[k->row];
        /* the source row is not the disc's own (the tables are another
           disc's): nothing is that button */
        if (src->texU != k->u || src->texV != k->v || src->texW != k->w || src->texH != k->h) {
            continue;
        }
        if (e->texFileNo == src->texFileNo && e->texU == k->u && e->texV == k->v &&
            e->texW == k->w && e->texH == k->h) {
            return g;
        }
    }
    return -1;
}

/* the button a row shows (LtExtGlyph below LT_GLYPH_LEFT), -1 for none */
static int buttonOf(const LtProperty *e)
{
    if (lt_ext_is_port_prop(e)) {
        const ExtRow *r = &s_rows[e - s_props];
        return r->kind == ROW_GLYPH && r->glyph < PAD_GLYPHS_REQUIRED ? r->glyph : -1;
    }
    if (!e || e < texProperty || e >= texProperty + LT_GAME_PROPERTY_COUNT) {
        return -1;
    }
    return gameGlyphOf(e);
}

int lt_ext_glyph_of_row(int row)
{
    if (row < 0 || row >= LT_GAME_PROPERTY_COUNT + s_propCount) {
        return -1;
    }
    return buttonOf(lt_ext_prop(row));
}

int lt_ext_glyph_available(int glyph)
{
    if (glyph >= 0 && glyph < PAD_GLYPHS_REQUIRED && pad_glyphs_draws(glyph)) {
        return 1;
    }
    return lt_ext_glyph_texture(glyph) >= 0;
}

/* pixels of the picture being drawn per y unit: in the scene (the menus
   are drawn into the game's picture, at its resolution) the GS frame's
   lines per y unit (screenH / 448, font.c gsY) times the scene's scale (the
   menu text's strips use the same, menu_font.c mfScale); in overlay mode
   the output's */
static float pixelsPerY(void)
{
    float k = 1.0f;
#ifdef ICO_RD
    if (ui_overlay_active()) {
        float y0 = 0.0f, y1 = 0.0f;
        ui_overlay_map(0.0f, 0.0f, NULL, &y0);
        ui_overlay_map(0.0f, 1.0f, NULL, &y1);
        k = (y1 - y0) / 16.0f;
    } else {
        rd_get_scene_scale(NULL, &k);
        k *= (float)ui_get_gs_frame()->screenH / 448.0f;
    }
#endif
    return k > 0.0f ? k : 1.0f;
}

int lt_ext_art_fit(int glyph, const float in[4], float out[4], float *letter)
{
    if (glyph < 0 || glyph >= PAD_GLYPHS_REQUIRED || !pad_glyphs_draws(glyph)) {
        return 0;
    }
    const int style = pad_glyphs_style();
    const float a = pad_glyphs_aspect(style, glyph), hk = pad_glyphs_height(style, glyph);
    const float bw = in[2] - in[0], bh = in[3] - in[1];
    if (!(a > 0.0f) || !(hk > 0.0f) || !(bw > 0.0f) || !(bh > 0.0f)) {
        return 0;
    }
    /* the box in y units both ways (a y unit is UI_X_PER_Y x units on
       screen), the group's lettering in y units */
    const float L = pad_glyphs_fit_box(style, glyph, bw / UI_X_PER_Y, bh);
    if (!(L > 0.0f)) {
        return 0;
    }
    const float h = L * hk, w = h * UI_X_PER_Y * a;
    const float cx = (in[0] + in[2]) * 0.5f, cy = (in[1] + in[3]) * 0.5f;
    out[0] = cx - w * 0.5f;
    out[1] = cy - h * 0.5f;
    out[2] = cx + w * 0.5f;
    out[3] = cy + h * 0.5f;
    if (letter) {
        *letter = L;
    }
    return 1;
}

/* The art's texture for row e while a set is in force, or while its
   button shows a full-pull picture (pad_glyphs_draws): its button (*g),
   the texture and the ink's cell (texels); 0 when the row shows no button,
   no picture of this module is drawn for it or no atlas can be made (then
   the disc's own path draws the row).  The art is rasterised at the size it has in the
   row's own box (dispW pixels by dispH y units, the texture's size where
   they are 0; lt_ext_art_fit) at the picture's scale, for the label pass
   and the glow passes alike: a glow is the same picture stretched, as the
   disc's glow sprite is its texture stretched. */
static int artOf(const LtProperty *e, int *g, unsigned *tex, float uv[4])
{
    const int b = buttonOf(e);
    if (b < 0 || !pad_glyphs_draws(b)) {
        return 0;
    }
    const float w = (float)(e->dispW ? e->dispW : e->texW);
    const float h = (float)(e->dispH ? e->dispH : e->texH);
    const float in[4] = {0.0f, 0.0f, w, h};
    float out[4], letter = 0.0f;
    if (!lt_ext_art_fit(b, in, out, &letter)) {
        return 0;
    }
    const long px = lrintf(letter * pixelsPerY());
    if (!pad_glyphs_texture(b, px < 1 ? 1 : (int)px, tex, uv, NULL)) {
        return 0;
    }
    *g = b;
    return 1;
}

/* Row e's art in box (the sprite's rectangle display_texture or the glow
   gives the disc's glyph: x, y, w, h in 1/16 pixel / 1/16 field line from
   the centre): its ink fitted inside the box and centred on it
   (lt_ext_art_fit; the disc box is kept, nothing is laid out again), with
   the sprite's colour (the row's fade, dimming and reduction as the game
   computed them) and the packet's state: the label pass the game's sprite
   blend, the glow pass additive as the glow sprite.  1 when drawn. */
static int drawArt(const LtProperty *e, const int box[4], const unsigned char rgba[4], int glow)
{
#ifdef ICO_RD
    int g = -1;
    unsigned tex = 0;
    float uv[4];
    if (!artOf(e, &g, &tex, uv)) {
        return 0;
    }
    float in[4], fit[4];
    in[0] = (float)box[0] / 16.0f + UI_GRID_CX;
    in[1] = (float)box[1] / 8.0f + UI_GRID_CY;
    in[2] = in[0] + (float)box[2] / 16.0f;
    in[3] = in[1] + (float)box[3] / 8.0f;
    if (!lt_ext_art_fit(g, in, fit, NULL)) {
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
    const unsigned flags = UI_KEEP_STATE | (glow ? UI_ADDITIVE : 0u);
    ui__sync();
    const uint64_t owner = ui_set_draw_key(rowKey(e, glow));
    ui__draw_tex_quads(tex, &q, 1, rgba, flags, NULL,
                       ui__text_key("pad glyph", flags, pad_glyphs_draw_key(g)));
    ui_set_draw_key(owner);
    return 1;
#else
    (void)e;
    (void)box;
    (void)rgba;
    (void)glow;
    return 0;
#endif
}

int lt_ext_add_rect(int x, int y, int w, int h, const unsigned char rgba[4])
{
    LtProperty r;
    memset(&r, 0, sizeof(r));
    r.word0 = r.word4 = r.word8 = r.wordC = -1;
    r.ownerItem = -1;
    r.up = r.down = r.left = r.right = -1;
    r.rightItem = r.leftItem = r.downItem = r.upItem = -1;
    r.word40 = 1;
    r.dispX = x;
    r.dispY = y;
    r.dispW = w > 0 ? w : 1;
    r.dispH = h > 0 ? h : 1;
    r.texFileNo = 0x7000 + s_propCount; /* as a glyph row's */
    int i = lt_ext_add_property(&r, NULL);
    if (i >= 0) {
        ExtRow *e = &s_rows[i - LT_GAME_PROPERTY_COUNT];
        e->kind = ROW_RECT;
        memcpy(e->rgba, rgba, 4);
        e->fill = 1.0f;
    }
    return i;
}

int lt_ext_set_fill(int index, float fill)
{
    ExtRow *r = rowOf(index);
    if (!r || r->kind != ROW_RECT) {
        return -1;
    }
    r->fill = fill < 0.0f ? 0.0f : fill > 1.0f ? 1.0f : fill;
    return 0;
}

float lt_ext_row_fill(int index)
{
    ExtRow *r = rowOf(index);
    return r && r->kind == ROW_RECT ? r->fill : 0.0f;
}

/* a rect row: its box as dispX..dispY gave it (display_texture's half-texel
   inset taken back), the fill's part, the colour times the row's */
static void drawRect(const ExtRow *r, const int box[4], const unsigned char rgba[4])
{
    const float x0 = (float)(box[0] - 4) / 16.0f + UI_GRID_CX;
    const float y0 = (float)(box[1] - 4) / 8.0f + UI_GRID_CY;
    const float w = (float)(box[2] + 16) / 16.0f;
    const float h = (float)(box[3] + 16) / 8.0f;
    unsigned char c[4];
    for (int k = 0; k < 4; k++) {
        unsigned v = (unsigned)r->rgba[k] * rgba[k] / 0x80u;
        c[k] = (unsigned char)(v > 255 ? 255 : v);
    }
    if (r->fill <= 0.0f) {
        return;
    }
    ui_draw_rect(x0, y0, x0 + w * r->fill, y0 + h, c);
}

int lt_ext_add_image(int x, int y, int w, int h)
{
    LtProperty r;
    memset(&r, 0, sizeof(r));
    r.word0 = r.word4 = r.word8 = r.wordC = -1;
    r.ownerItem = -1;
    r.up = r.down = r.left = r.right = -1;
    r.rightItem = r.leftItem = r.downItem = r.upItem = -1;
    r.word40 = 1;
    r.dispX = x;
    r.dispY = y;
    r.dispW = w > 0 ? w : 1;
    r.dispH = h > 0 ? h : 1;
    r.texFileNo = 0x7000 + s_propCount; /* as a glyph row's */
    int i = lt_ext_add_property(&r, NULL);
    if (i >= 0) {
        s_rows[i - LT_GAME_PROPERTY_COUNT].kind = ROW_IMAGE;
    }
    return i;
}

int lt_ext_set_image(int index, uint32_t tex, int texW, int texH)
{
    ExtRow *r = rowOf(index);
    if (!r || r->kind != ROW_IMAGE) {
        return -1;
    }
    r->tex = tex;
    r->texW = texW > 0 ? texW : 0;
    r->texH = texH > 0 ? texH : 0;
    return 0;
}

uint32_t lt_ext_row_image(int index, int *texW, int *texH)
{
    ExtRow *r = rowOf(index);
    if (!r || r->kind != ROW_IMAGE) {
        return 0;
    }
    if (texW) {
        *texW = r->texW;
    }
    if (texH) {
        *texH = r->texH;
    }
    return r->tex;
}

/* the largest rectangle of aspect a (width over height on screen, square
   pixels) centred in box in; out = in for a <= 0 or an empty box */
static void aspectFit(const float in[4], float a, float out[4])
{
    const float w = in[2] - in[0], h = in[3] - in[1];
    memcpy(out, in, 4 * sizeof(float));
    if (!(a > 0.0f) || !(w > 0.0f) || !(h > 0.0f)) {
        return;
    }
    const float shown = h * UI_X_PER_Y; /* the height in x units */
    if (w > shown * a) {
        /* a box wider than the picture: as tall as the box, centred across */
        const float fw = shown * a;
        out[0] = in[0] + (w - fw) * 0.5f;
        out[2] = out[0] + fw;
    } else {
        /* narrower: as wide as the box, centred down */
        const float fh = w / a / UI_X_PER_Y;
        out[1] = in[1] + (h - fh) * 0.5f;
        out[3] = out[1] + fh;
    }
}

void lt_ext_image_fit(const float in[4], int texW, int texH, float out[4])
{
    if (texW <= 0 || texH <= 0) {
        memcpy(out, in, 4 * sizeof(float));
        return;
    }
    aspectFit(in, (float)texW / (float)texH, out);
}

/* an image row: the box (the rect row's conversion), the texture's
   texels (0, 0)..(texW, texH) at their own shape inside it
   (lt_ext_image_fit), the row's colour as the modulate; no texture, an
   empty slot or the headless build: nothing */
static void drawImage(const ExtRow *r, const int box[4], const unsigned char rgba[4])
{
#ifdef ICO_RD
    if (!r->tex || r->texW <= 0 || r->texH <= 0) {
        return;
    }
    UiTexQuad q;
    float in[4], fit[4];
    in[0] = (float)(box[0] - 4) / 16.0f + UI_GRID_CX;
    in[1] = (float)(box[1] - 4) / 8.0f + UI_GRID_CY;
    in[2] = in[0] + (float)(box[2] + 16) / 16.0f;
    in[3] = in[1] + (float)(box[3] + 16) / 8.0f;
    lt_ext_image_fit(in, r->texW, r->texH, fit);
    q.x0 = fit[0];
    q.y0 = fit[1];
    q.x1 = fit[2];
    q.y1 = fit[3];
    q.u0 = q.v0 = 0.0f;
    q.u1 = (float)r->texW;
    q.v1 = (float)r->texH;
    ui__draw_tex_quads(r->tex, &q, 1, rgba, 0, NULL, 0);
#else
    (void)r;
    (void)box;
    (void)rgba;
#endif
}

/* An index that names no row gets a scratch row instead of memory outside
   the tables: its readers see zeros, its writers write nowhere that
   matters (re-zeroed on every such lookup).  -1 is the tables' "none" (a
   layout with no current item: display_texture compares each row with
   &LT_PROP(curItem)), and a failed add's result, which logged already; any
   other index is logged once. */
static LtProp s_scratchLayout;
static LtProperty s_scratchProp;

LtProp *lt_ext_layout(int index)
{
    int i = index - LT_GAME_LAYOUT_COUNT;
    if (i >= 0 && i < s_layoutCount) {
        return &s_layouts[i];
    }
    if (index >= 0 && index < LT_GAME_LAYOUT_COUNT) {
        return &texLayout[index];
    }
    static int logged;
    if (index != -1 && !logged) {
        logged = 1;
        fprintf(stderr, "ui: layout index %d names no layout; a scratch row used\n", index);
    }
    memset(&s_scratchLayout, 0, sizeof(s_scratchLayout));
    return &s_scratchLayout;
}

LtProperty *lt_ext_prop(int index)
{
    int i = index - LT_GAME_PROPERTY_COUNT;
    if (i >= 0 && i < s_propCount) {
        return &s_props[i];
    }
    if (index >= 0 && index < LT_GAME_PROPERTY_COUNT) {
        return &texProperty[index];
    }
    static int logged;
    if (index != -1 && !logged) {
        logged = 1;
        fprintf(stderr, "ui: property index %d names no row; a scratch row used\n", index);
    }
    memset(&s_scratchProp, 0, sizeof(s_scratchProp));
    return &s_scratchProp;
}

int lt_ext_prop_index(const LtProperty *e)
{
    if (e >= s_props && e < s_props + s_propCount) {
        return LT_GAME_PROPERTY_COUNT + (int)(e - s_props);
    }
    if (e >= texProperty && e < texProperty + LT_GAME_PROPERTY_COUNT) {
        return (int)(e - texProperty);
    }
    return -1;
}

int lt_ext_is_port_prop(const LtProperty *e)
{
    return e >= s_props && e < s_props + s_propCount;
}

int lt_ext_layout_count(void)
{
    return s_layoutCount;
}

int lt_ext_prop_count(void)
{
    return s_propCount;
}

void lt_ext_draw_row(const LtProperty *e, const int box[4], const unsigned char rgba[4], int glow)
{
    if (!lt_ext_is_port_prop(e)) {
        return;
    }
    ui__sync();
    ExtRow *r = &s_rows[e - s_props];
    if (r->kind == ROW_GLYPH) {
        /* the button pictures' art while a set is in force, else a glyph
           without its texture (tables not PAL): nothing */
        drawArt(e, box, rgba, glow);
        return;
    }
    if (r->kind == ROW_IMAGE) {
        if (!glow) {
            const uint64_t owner = ui_set_draw_key(rowKey(e, 0));
            drawImage(r, box, rgba);
            ui_set_draw_key(owner);
        }
        return;
    }
    if (r->kind == ROW_RECT) {
        if (!glow) {
            const uint64_t owner = ui_set_draw_key(rowKey(e, 0));
            drawRect(r, box, rgba);
            ui_set_draw_key(owner);
        }
        return;
    }
    unsigned char grey[4];
    if (r->dim) {
        /* a locked row (Settings > Extras): the colour at half, the alpha kept */
        grey[0] = (unsigned char)(rgba[0] / 2);
        grey[1] = (unsigned char)(rgba[1] / 2);
        grey[2] = (unsigned char)(rgba[2] / 2);
        grey[3] = rgba[3];
        rgba = grey;
    }
    const char *text = r->hasLiteral ? r->literal : ui_str((UiStrId)r->text.strId);
    if (!glow || !r->hasBase) {
        memcpy(r->base, box, sizeof(r->base));
        r->hasBase = 1;
    }
    /* the base box in the grid: x 1/16 px from the centre, y 1/16 field
       line from the centre (two y units a field line) */
    const float bx = (float)r->base[0] / 16.0f + UI_GRID_CX;
    const float by = (float)r->base[1] / 8.0f + UI_GRID_CY;
    const float bw = (float)r->base[2] / 16.0f;
    const float bh = (float)r->base[3] / 8.0f;
    const float y = by + bh * 0.5f - ROW_CAPS_ABOVE_CENTRE;
    float x;
    unsigned flags = UI_KEEP_STATE | UI_VALIGN_MIDDLE;
    flags |= lt_ext_row_counter(lt_ext_prop_index(e)) > 0 ? UI_COUNTER : 0u;
    switch (r->text.align) {
    case UI_ALIGN_CENTER:
        x = bx + bw * 0.5f;
        flags |= UI_ALIGN_CENTER;
        break;
    case UI_ALIGN_RIGHT:
        x = bx + bw;
        flags |= UI_ALIGN_RIGHT;
        break;
    default:
        x = bx;
        break;
    }
    /* the title screen's rows in the title sheet's geometry (the Japanese
       disc's; menu_font.h ui_menu_text_set_title) */
    const int wasTitle = ui_menu_text_set_title(r->titleSheet);
    const float size = rowFitSize(r, text, bw);
    /* the row's draws are keyed by the row and the pass (the label,
       the glow), so a row that moves or fades blends between ticks */
    const uint64_t owner = ui_set_draw_key(rowKey(e, glow));
    /* the menus' text in the sheets' look, light ink
       (menu_font.h), into the scene list at 1x in every preset; the full
       rim, or the game row's the row is lettered as (lt_ext_set_rim_of) */
    const int rim = rowRim(e);
    if (!glow) {
        ui_draw_menu_text_rim(x, y, size, rgba, text, flags, UI_INK_LIGHT, NULL, rim);
        ui_menu_text_set_title(wasTitle);
        ui_set_draw_key(owner);
        return;
    }
    /* the glow sprite stretches the row's box: the same map for the text */
    UiXform xf;
    xf.originX = bx;
    xf.originY = by;
    xf.scaleX = bw > 0.0f ? ((float)box[2] / 16.0f) / bw : 1.0f;
    xf.scaleY = bh > 0.0f ? ((float)box[3] / 8.0f) / bh : 1.0f;
    xf.offsetX = ((float)box[0] / 16.0f + UI_GRID_CX) - bx;
    xf.offsetY = ((float)box[1] / 8.0f + UI_GRID_CY) - by;
    /* the glow sprite's blend (ALPHA 0x48), which the packet holds */
    ui_draw_menu_text_rim(x, y, size, rgba, text, flags | UI_ADDITIVE, UI_INK_LIGHT, &xf, rim);
    ui_menu_text_set_title(wasTitle);
    ui_set_draw_key(owner);
}

int lt_ext_is_text_row(const LtProperty *e)
{
    int g;
    unsigned tex;
    float uv[4];
    if (artOf(e, &g, &tex, uv)) {
        return 1; /* the button pictures' art (drawArt) */
    }
    if (lt_ext_is_glyph_row(e)) {
        return lt_ext_glyph_tex_no(e) < 0;
    }
    return lt_ext_is_port_prop(e) || ui_menu_text_item_of(e) != NULL;
}

static int s_hidden; /* lt_ext_set_hidden */

void lt_ext_set_hidden(int on)
{
    s_hidden = on;
}

int lt_ext_hides(const void *obj, int fullFrame)
{
    const LtProperty *e = (const LtProperty *)obj;

    return s_hidden && (fullFrame || lt_ext_is_port_prop(e) ||
                        (e >= lt_ext_prop(0) && e <= lt_ext_prop(LT_GAME_PROPERTY_COUNT - 1)));
}

void lt_ext_draw_text_row(const LtProperty *e, const int box[4], const int uv[4],
                          const unsigned char rgba[4], int glow)
{
    if (s_hidden) {
        return;
    }
    if (lt_ext_is_port_prop(e)) {
        lt_ext_draw_row(e, box, rgba, glow);
        return;
    }
    if (drawArt(e, box, rgba, glow)) {
        return; /* a game row of a button: the art in the disc glyph's box */
    }
    const UiMenuTextItem *it = ui_menu_text_item_of(e);
    if (!it) {
        return;
    }
    ui__sync();
    /* keyed by the row and the pass (the words, the glow), as the port's
       rows are, so the presenter blends a row that moves or fades */
    const uint64_t owner = ui_set_draw_key(rowKey(e, glow));
    /* in the sheet language's ink (the port's rows' over these sheets);
       another disc's item carries its table's lettering in every column */
    ui_menu_word_draw(it, (int)ui_sheet_language(), box, uv, rgba, glow);
    ui_set_draw_key(owner);
}

int lt_ext_game_layout_count(void)
{
    return ico_region_cur()->layout_count;
}

int lt_ext_game_property_count(void)
{
    return ico_region_cur()->property_count;
}

int lt_ext_confirm_button(void)
{
    return ico_region_cur()->pad_confirm;
}

int lt_ext_confirm_glyph(void)
{
    return ico_region_cur()->pad_confirm == LT_PAD_CIRCLE ? LT_GLYPH_CIRCLE : LT_GLYPH_CROSS;
}

int lt_ext_has_circle_back(void)
{
    return ico_region_cur()->pad_back == LT_PAD_TRIANGLE;
}

int lt_ext_port_back_buttons(void)
{
    /* Triangle, and the one of Cross and Circle that does not confirm */
    return LT_PAD_TRIANGLE | ((LT_PAD_CROSS | LT_PAD_CIRCLE) & ~ico_region_cur()->pad_confirm);
}

int lt_ext_back_buttons(void)
{
    if (!lt_ext_has_circle_back()) {
        return ico_region_cur()->pad_back; /* the disc's own cancel, alone */
    }
    return LT_PAD_TRIANGLE | (s_circleBack ? LT_PAD_CIRCLE : 0);
}

void lt_ext_set_circle_back(int on)
{
    s_circleBack = on != 0;
}

int lt_ext_circle_back(void)
{
    return s_circleBack;
}

int lt_ext_set_rect_color(int index, const unsigned char rgba[4])
{
    ExtRow *r = rowOf(index);
    if (!r || r->kind != ROW_RECT || !rgba) {
        return -1;
    }
    memcpy(r->rgba, rgba, 4);
    return 0;
}

int lt_ext_rect_color(int index, unsigned char rgba[4])
{
    ExtRow *r = rowOf(index);
    if (!r || r->kind != ROW_RECT || !rgba) {
        return -1;
    }
    memcpy(rgba, r->rgba, 4);
    return 0;
}

/* per port row: the game row (+ 1) whose words' rim its label takes, 0
   none (the full rim) */
static int s_rimOf[LT_EXT_MAX_PROPERTIES];
static int s_rimLogged = -1; /* the halo last logged for such a row */

/* lt_ext_set_rim's table (at the file's end) */
static void rimSetReset(void);
static void counterReset(void);
static int rimSetOf(int i);

static void rimOfReset(void)
{
    memset(s_rimOf, 0, sizeof(s_rimOf));
    rimSetReset();
    counterReset();
}

int lt_ext_set_rim_of(int index, int gameRow)
{
    const int i = index - LT_GAME_PROPERTY_COUNT;
    if (i < 0 || i >= s_propCount || gameRow >= LT_GAME_PROPERTY_COUNT) {
        return -1;
    }
    s_rimOf[i] = gameRow >= 0 ? gameRow + 1 : 0;
    return 0;
}

int lt_ext_rim_of(int index)
{
    const int i = index - LT_GAME_PROPERTY_COUNT;
    return i >= 0 && i < s_propCount ? s_rimOf[i] - 1 : -1;
}

/* the rim row e's label is drawn with: the one lt_ext_set_rim gave it,
   else the full one, or the rim the game row it is lettered as has on the
   running disc's sheet in the sheet language, as ui_menu_word_draw picks it
   (a row drawn from its texture: the full one, as before) */
static int rowRim(const LtProperty *e)
{
    const int i = (int)(e - s_props);
    if (i >= 0 && i < s_propCount && rimSetOf(i) >= 0) {
        return rimSetOf(i);
    }
    if (i < 0 || i >= s_propCount || s_rimOf[i] <= 0) {
        return UI_RIM_FULL;
    }
    const UiMenuTextItem *it = ui_menu_text_item_of(&texProperty[s_rimOf[i] - 1]);
    if (!it || it->ink != UI_INK_LIGHT) {
        return UI_RIM_FULL;
    }
    const int lang = ui_sheet_language();
    const int rim = it->rim[lang >= 0 && lang < UI_LANG_PAL_COUNT ? lang : UI_LANG_EN];
    if (rim != s_rimLogged) {
        /* an event: the first such row drawn, and a language that changes it */
        static const char *const kRim[] = {"none", "faint", "full"};
        s_rimLogged = rim;
        fprintf(stderr,
                "ui: port rows lettered as the game's: the %s halo (game row %d, sheet "
                "language %d)\n",
                rim >= 0 && rim <= UI_RIM_FULL ? kRim[rim] : "?", s_rimOf[i] - 1, lang);
    }
    return rim;
}

/* per port row: the rim lt_ext_set_rim gave its label (UI_RIM_* + 1), 0
   none (lt_ext_set_rim_of's, or the full rim) */
static int s_rimSet[LT_EXT_MAX_PROPERTIES];

static void rimSetReset(void)
{
    memset(s_rimSet, 0, sizeof(s_rimSet));
}

static int rimSetOf(int i)
{
    return s_rimSet[i] - 1;
}

int lt_ext_set_rim(int index, int rim)
{
    const int i = index - LT_GAME_PROPERTY_COUNT;
    if (i < 0 || i >= s_propCount || rim < -1 || rim > UI_RIM_FULL) {
        return -1;
    }
    s_rimSet[i] = rim + 1;
    return 0;
}

int lt_ext_row_rim(int index)
{
    const int i = index - LT_GAME_PROPERTY_COUNT;
    return i >= 0 && i < s_propCount ? rowRim(&s_props[i]) : -1;
}

/* per port row: its label counts (lt_ext_set_counter) */
static unsigned char s_counter[LT_EXT_MAX_PROPERTIES];

static void counterReset(void)
{
    memset(s_counter, 0, sizeof(s_counter));
}

int lt_ext_set_counter(int index, int on)
{
    const int i = index - LT_GAME_PROPERTY_COUNT;
    if (i < 0 || i >= s_propCount) {
        return -1;
    }
    s_counter[i] = on != 0;
    return 0;
}

int lt_ext_row_counter(int index)
{
    const int i = index - LT_GAME_PROPERTY_COUNT;
    return i >= 0 && i < s_propCount ? s_counter[i] : -1;
}
