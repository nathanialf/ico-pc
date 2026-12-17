/*
 * port/ui/touch_ui.c
 *
 * The touch overlay's drawing (touch_ui.h): shapes as untextured triangles
 * in output pixels, the game's button pictures as sprites in output pixels,
 * the words through the font's overlay mode; each control at its layout
 * edits' opacity (IcoTouchButton.alpha, stickAlpha, lookAlpha), and the
 * touch layout editor's marks while its page is open (IcoTouchEditView).
 */
#include "touch_ui.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "touch.h"
#include "touch_gap.h"
#include "touch_edit.h" /* the editor's keys (ICO_TOUCH_ED_*) */

#ifdef ICO_RD
#include <math.h>

#include <stdlib.h>

#include "font.h"
#include "charFileManager.h" /* texFile */
#include "../core/region.h"  /* ico_region_cur: the disc the copy is of */
#include "layout_ext.h"
#include "pad_glyphs.h"
#include "rd.h"
#include "strings.h"
#include "touch_disc_cache.h" /* the copy kept between starts */
#include "ui_prims.h"
#include "../platform/host_fs.h"    /* ico_fopen, ico_mkdir, ico_rename_replace */
#include "../platform/ico_thread.h" /* ico_thread_now_ms */

/* seki/src/Texture.c: the rd texture of a texture table entry (0: none) */
extern unsigned int tex_HostTextureId(int idx);
extern char *tex_GetTextureName(int idx);
extern int tex_GetTextureNum(void);
#endif

static int (*s_source)(struct IcoTouchOverlay *out);

void ui_touch_set_source(int (*fn)(struct IcoTouchOverlay *out))
{
    s_source = fn;
}

static int (*s_layoutSource)(struct IcoTouchLayout *out);

void ui_touch_set_layout_source(int (*fn)(struct IcoTouchLayout *out))
{
    s_layoutSource = fn;
}

#ifdef ICO_RD

/* the shapes are ui_prims.h's (shared with the start-up screen's symbol),
   on this file's batch and mapping */
#define SEGMENTS UI_PRIMS_SEGMENTS

static UiPrims s_d;

static void flush(void)
{
    ui_prims_flush(&s_d);
}

static int32_t fix16(float p, float max16)
{
    return ui_prims_fix16(p, max16);
}

static void quad(float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3,
                 const uint8_t c[4])
{
    ui_prims_quad(&s_d, x0, y0, x1, y1, x2, y2, x3, y3, c);
}

static void rect(float x0, float y0, float x1, float y1, const uint8_t c[4])
{
    ui_prims_rect(&s_d, x0, y0, x1, y1, c);
}

/* a rect's border, th thick, inside it */
static void frame(float x0, float y0, float x1, float y1, float th, const uint8_t c[4])
{
    ui_prims_frame(&s_d, x0, y0, x1, y1, th, c);
}

static void tables(void)
{
    ui_prims_tables(&s_d);
}

static void disc(float cx, float cy, float r, const uint8_t c[4])
{
    ui_prims_disc(&s_d, cx, cy, r, c);
}

/* a ring of radius r (its middle), th thick */
static void ring(float cx, float cy, float r, float th, const uint8_t c[4])
{
    ui_prims_ring(&s_d, cx, cy, r, th, c);
}

/* The game's own picture for a zone (layout_ext.h LtExtGlyph), -1 for
   the zones that have none: Up, Down, Start, Select, L3 and R3 are words. */
static int glyphOf(int zone)
{
    switch (zone) {
    case ICO_TOUCH_B_CROSS:
        return LT_GLYPH_CROSS;
    case ICO_TOUCH_B_CIRCLE:
        return LT_GLYPH_CIRCLE;
    case ICO_TOUCH_B_SQUARE:
        return LT_GLYPH_SQUARE;
    case ICO_TOUCH_B_TRIANGLE:
        return LT_GLYPH_TRIANGLE;
    case ICO_TOUCH_B_L1:
        return LT_GLYPH_L1;
    case ICO_TOUCH_B_R1:
        return LT_GLYPH_R1;
    case ICO_TOUCH_B_L2:
        return LT_GLYPH_L2;
    case ICO_TOUCH_B_R2:
        return LT_GLYPH_R2;
    default:
        return -1;
    }
}

/* The button pictures' piece for a zone (pad_glyphs.h): the disc's glyph
   number for the eight that have one, PAD_GLYPHS_L3 / _R3 for the stick
   presses and PAD_GLYPHS_SELECT for Select (no disc picture: the
   PlayStation set keeps their words), -1 for the rest.  Whether the set in
   force has it is pad_glyphs_has's. */
static int artPieceOf(int zone)
{
    switch (zone) {
    case ICO_TOUCH_B_L3:
        return PAD_GLYPHS_L3;
    case ICO_TOUCH_B_R3:
        return PAD_GLYPHS_R3;
    case ICO_TOUCH_B_SELECT:
        return PAD_GLYPHS_SELECT;
    default:
        return glyphOf(zone);
    }
}

/* the word on a zone that has no picture on screen (yet) */
static const char *labelOf(int zone)
{
    switch (zone) {
    case ICO_TOUCH_B_CROSS:
        return ui_str(UI_STR_BTN_CROSS);
    case ICO_TOUCH_B_CIRCLE:
        return ui_str(UI_STR_BTN_CIRCLE);
    case ICO_TOUCH_B_SQUARE:
        return ui_str(UI_STR_BTN_SQUARE);
    case ICO_TOUCH_B_TRIANGLE:
        return ui_str(UI_STR_BTN_TRIANGLE);
    case ICO_TOUCH_B_L1:
        return "L1";
    case ICO_TOUCH_B_R1:
        return "R1";
    case ICO_TOUCH_B_L2:
        return "L2";
    case ICO_TOUCH_B_R2:
        return "R2";
    case ICO_TOUCH_B_SELECT:
        return "SELECT";
    case ICO_TOUCH_B_START:
        return "START";
    case ICO_TOUCH_B_L3:
        return ui_str(UI_STR_PAD_L3);
    case ICO_TOUCH_B_R3:
        return ui_str(UI_STR_PAD_R3);
    default:
        return NULL;
    }
}

/* the colours: a resting fill and outline, a held one brighter */
static const uint8_t kFill[4] = {0x60, 0x60, 0x64, 0x28}, kFillHeld[4] = {0x80, 0x80, 0x80, 0x58},
                     kEdge[4] = {0x80, 0x80, 0x80, 0x60}, kEdgeHeld[4] = {0x80, 0x80, 0x80, 0x80},
                     kRun[4] = {0x80, 0x80, 0x80, 0x38}, kRunLit[4] = {0x80, 0x78, 0x50, 0x70},
                     kKnob[4] = {0x80, 0x80, 0x80, 0x50};
/* the editor's: the grid's dots, the hinge band, a key of the toolbar (lit:
   All or Snap on), the backing of its words, and the amber of an overlap */
static const uint8_t kDot[4] = {0x80, 0x80, 0x80, 0x30}, kBand[4] = {0x40, 0x40, 0x44, 0x30},
                     kKey[4] = {0x14, 0x14, 0x18, 0x60}, kKeyLit[4] = {0x50, 0x50, 0x58, 0x70},
                     kWarn[4] = {0x80, 0x60, 0x10, 0x80};

/* the faintest a shown control is drawn while the editor is open, so every
   one can be seen and picked however faint it is in play */
#define EDIT_ALPHA_FLOOR 0.35f
/* a key that does nothing now (Size and Opacity with nothing selected) */
#define KEY_DIM 0.4f
/* an Off control's dashed outline and word against a Hidden one's (which
   still takes touches) */
#define OFF_DIM 0.5f

/* The opacity a control is drawn at: its edits' alpha, at most 1, at least
   EDIT_ALPHA_FLOOR while editing; -1 for a Hidden or Off one (alpha 0:
   nothing in play, a dashed outline and the word Hidden or Off while
   editing, an Off one's dimmer). */
static float shownAlpha(const IcoTouchOverlay *o, float a)
{
    if (!(a > 0.0f)) {
        return -1.0f;
    }
    a = a > 1.0f ? 1.0f : a;
    return o->edit.active && a < EDIT_ALPHA_FLOOR ? EDIT_ALPHA_FLOOR : a;
}

/* a rect's border, th thick, in dashes three th long */
static void dashedFrame(float x0, float y0, float x1, float y1, float th, const uint8_t c[4])
{
    const float dash = 3.0f * th;

    if (!(dash > 0.0f) || !(x1 - x0 > 2.0f * th) || !(y1 - y0 > 2.0f * th)) {
        return;
    }
    for (float x = x0; x < x1; x += 2.0f * dash) {
        const float xe = x + dash < x1 ? x + dash : x1;
        rect(x, y0, xe, y0 + th, c);
        rect(x, y1 - th, xe, y1, c);
    }
    for (float y = y0 + th + dash; y < y1 - th; y += 2.0f * dash) {
        const float ye = y + dash < y1 - th ? y + dash : y1 - th;
        rect(x0, y, x0 + th, ye, c);
        rect(x1 - th, y, x1, ye, c);
    }
}

/* a ring in dashes: every other of its segments */
static void dashedRing(float cx, float cy, float r, float th, const uint8_t c[4])
{
    const float r0 = r - th * 0.5f > 0.0f ? r - th * 0.5f : 0.0f, r1 = r + th * 0.5f;

    for (int i = 0; i < SEGMENTS; i += 2) {
        quad(cx + r0 * s_d.cosT[i], cy + r0 * s_d.sinT[i], cx + r1 * s_d.cosT[i],
             cy + r1 * s_d.sinT[i], cx + r1 * s_d.cosT[i + 1], cy + r1 * s_d.sinT[i + 1],
             cx + r0 * s_d.cosT[i + 1], cy + r0 * s_d.sinT[i + 1], c);
    }
}

/* The D-pad as one plus-shaped cross: the four keys' rectangles joined
   through the square between them, filled and outlined in the other
   buttons' colours, the pressed arm brighter.  The pieces do not overlap,
   so the translucent fill and edge are even. */
static void drawDpad(const IcoTouchOverlay *o, float th)
{
    const IcoTouchButton *u = &o->layout.button[ICO_TOUCH_B_UP],
                         *d = &o->layout.button[ICO_TOUCH_B_DOWN],
                         *l = &o->layout.button[ICO_TOUCH_B_LEFT],
                         *r = &o->layout.button[ICO_TOUCH_B_RIGHT];
    const float x0 = l->rect.x, x1 = u->rect.x, x2 = u->rect.x + u->rect.w,
                x3 = r->rect.x + r->rect.w, y0 = u->rect.y, y1 = l->rect.y,
                y2 = l->rect.y + l->rect.h, y3 = d->rect.y + d->rect.h;
    const int hu = (o->info.pressed >> ICO_TOUCH_B_UP) & 1u,
              hd = (o->info.pressed >> ICO_TOUCH_B_DOWN) & 1u,
              hl = (o->info.pressed >> ICO_TOUCH_B_LEFT) & 1u,
              hr = (o->info.pressed >> ICO_TOUCH_B_RIGHT) & 1u;
    const uint8_t *eu = hu ? kEdgeHeld : kEdge, *ed = hd ? kEdgeHeld : kEdge,
                  *el = hl ? kEdgeHeld : kEdge, *er = hr ? kEdgeHeld : kEdge;

    const float a = shownAlpha(o, u->alpha);

    if (!(x1 < x2) || !(x0 < x1) || !(x2 < x3) || !(y0 < y1) || !(y1 < y2) || !(y2 < y3) ||
        2.0f * th >= x2 - x1 || 2.0f * th >= y2 - y1) {
        return;
    }
    if (a < 0.0f) {
        /* Hidden or Off: only the editor shows where it is, each key dashed */
        if (o->edit.active) {
            s_d.alpha = u->active ? 1.0f : OFF_DIM;
            dashedFrame(x1, y0, x2, y1, th, kEdge);
            dashedFrame(x1, y2, x2, y3, th, kEdge);
            dashedFrame(x0, y1, x1, y2, th, kEdge);
            dashedFrame(x2, y1, x3, y2, th, kEdge);
            s_d.alpha = 1.0f;
        }
        return;
    }
    s_d.alpha = a;
    rect(x1, y0, x2, y1, hu ? kFillHeld : kFill);
    rect(x1, y2, x2, y3, hd ? kFillHeld : kFill);
    rect(x0, y1, x1, y2, hl ? kFillHeld : kFill);
    rect(x2, y1, x3, y2, hr ? kFillHeld : kFill);
    rect(x1, y1, x2, y2, kFill);
    /* up arm */
    rect(x1, y0, x2, y0 + th, eu);
    rect(x1, y0 + th, x1 + th, y1, eu);
    rect(x2 - th, y0 + th, x2, y1, eu);
    /* left arm */
    rect(x0, y1, x1, y1 + th, el);
    rect(x0, y1 + th, x0 + th, y2 - th, el);
    rect(x0, y2 - th, x1, y2, el);
    /* right arm */
    rect(x2, y1, x3, y1 + th, er);
    rect(x3 - th, y1 + th, x3, y2 - th, er);
    rect(x2, y2 - th, x3, y2, er);
    /* down arm */
    rect(x1, y2, x1 + th, y3 - th, ed);
    rect(x2 - th, y2, x2, y3 - th, ed);
    rect(x1, y3 - th, x2, y3, ed);
    /* the four inner corners, where two arms meet */
    rect(x1, y1, x1 + th, y1 + th, hu || hl ? kEdgeHeld : kEdge);
    rect(x2 - th, y1, x2, y1 + th, hu || hr ? kEdgeHeld : kEdge);
    rect(x1, y2 - th, x1 + th, y2, hd || hl ? kEdgeHeld : kEdge);
    rect(x2 - th, y2 - th, x2, y2, hd || hr ? kEdgeHeld : kEdge);
    s_d.alpha = 1.0f;
}

static void drawButtons(const IcoTouchOverlay *o, float th)
{
    const IcoTouchLayout *l = &o->layout;

    for (int i = 0; i < ICO_TOUCH_BUTTONS; i++) {
        const int z = ico_touch_draw_zone(i); /* the zone a touch presses on top */
        const IcoTouchButton *b = &l->button[z];
        const int held = (o->info.pressed >> z) & 1u;
        const float x0 = b->rect.x, y0 = b->rect.y, x1 = x0 + b->rect.w, y1 = y0 + b->rect.h;
        const float cx = x0 + b->rect.w * 0.5f, cy = y0 + b->rect.h * 0.5f;

        const float a = shownAlpha(o, b->alpha);

        if (b->rect.w <= 0.0f || b->rect.h <= 0.0f || z <= ICO_TOUCH_B_RIGHT ||
            ico_touch_zone_absent(l, z)) {
            continue; /* L3 / R3 with their setting Off: not even in the editor */
        }
        if (a < 0.0f) {
            /* Hidden or Off: only the editor shows where it is (Off dimmer) */
            if (o->edit.active) {
                s_d.alpha = b->active ? 1.0f : OFF_DIM;
                if (b->round) {
                    dashedRing(cx, cy, b->rect.w * 0.5f - th * 0.5f, th, kEdge);
                } else {
                    dashedFrame(x0, y0, x1, y1, th, kEdge);
                }
                s_d.alpha = 1.0f;
            }
            continue;
        }
        s_d.alpha = a;
        if (b->round) {
            const float r = b->rect.w * 0.5f;
            disc(cx, cy, r, held ? kFillHeld : kFill);
            ring(cx, cy, r - th * 0.5f, th, held ? kEdgeHeld : kEdge);
        } else {
            rect(x0, y0, x1, y1, held ? kFillHeld : kFill);
            frame(x0, y0, x1, y1, th, held ? kEdgeHeld : kEdge);
        }
        s_d.alpha = 1.0f;
    }
}

static void drawSticks(const IcoTouchOverlay *o, float th)
{
    const IcoTouchDrawInfo *d = &o->info;
    const IcoTouchLayout *l = &o->layout;
    const float sa = shownAlpha(o, l->stickAlpha), la = shownAlpha(o, l->lookAlpha);

    if (o->edit.active) {
        /* the editor: the stick where it rests (the step's state is not
           kept while editing), the look pad's area outlined (it draws
           nothing else until a finger is on it) */
        const IcoTouchRect *a = &l->lookArea;
        if (l->stickR > 0.0f && sa >= 0.0f) {
            s_d.alpha = sa;
            disc(l->stickHomeX, l->stickHomeY, l->stickR, kFill);
            ring(l->stickHomeX, l->stickHomeY, l->stickR - th * 0.5f, th, kEdge);
            ring(l->stickHomeX, l->stickHomeY, l->runR, th * 0.6f, kRun);
            disc(l->stickHomeX, l->stickHomeY, l->stickR * 0.38f, kKnob);
        } else if (l->stickR > 0.0f) {
            /* Hidden or Off: its ring dashed (Off dimmer) */
            s_d.alpha = l->stickActive ? 1.0f : OFF_DIM;
            dashedRing(l->stickHomeX, l->stickHomeY, l->stickR - th * 0.5f, th, kEdge);
        }
        if (a->w > 2.0f * th && a->h > 2.0f * th) {
            s_d.alpha = la >= 0.0f ? la : l->lookActive ? 1.0f : OFF_DIM;
            if (la >= 0.0f) {
                frame(a->x, a->y, a->x + a->w, a->y + a->h, th * 0.6f, kRun);
            } else {
                dashedFrame(a->x, a->y, a->x + a->w, a->y + a->h, th, kEdge);
            }
        }
        s_d.alpha = 1.0f;
        return;
    }

    const float R = d->stickR;
    const int running = d->stickActive && R > 0.0f && d->stickMag * R >= d->runR - 0.5f;

    if (R > 0.0f && sa >= 0.0f) {
        s_d.alpha = sa;
        disc(d->stickCX, d->stickCY, R, d->stickActive ? kFillHeld : kFill);
        ring(d->stickCX, d->stickCY, R - th * 0.5f, th, d->stickActive ? kEdgeHeld : kEdge);
        ring(d->stickCX, d->stickCY, d->runR, th * 0.6f, running ? kRunLit : kRun);
        disc(d->knobX, d->knobY, R * 0.38f, d->stickActive ? kEdgeHeld : kKnob);
    }
    if (d->lookActive && la >= 0.0f) {
        const float r = l->lookR > 0.0f ? l->lookR * 0.35f : R * 0.35f;
        s_d.alpha = la;
        ring(d->lookCX, d->lookCY, r, th, kEdge);
        disc(d->lookFX, d->lookFY, r * 0.5f, kKnob);
    }
    s_d.alpha = 1.0f;
}

/* Whether table slot no holds the sheet the glyph is cut from.  A glyph
   names its sheet's texture by slot number (lt_ext_glyph_texture), and a
   slot is reloaded with another texture, or freed, when the game changes
   between a stage and the menus; until the sheet is back the slot holds
   something else, and drawing the glyph's rectangle from it would show
   that texture.  The slot's name is compared with the sheet's file name
   (the texFile row the glyph's texProperty row points at, without its
   directory and extension, as layout_texture.c names textures). */
static int sheetLoaded(int glyph, int no)
{
    const int row = lt_ext_glyph_source(glyph, NULL);
    const char *want, *have, *dot;
    size_t len;

    if (row < 0 || no < 0 || no >= tex_GetTextureNum()) {
        return 0;
    }
    want = texFile[texProperty[row].texFileNo].path;
    have = tex_GetTextureName(no);
    if (want == NULL || have == NULL) {
        return 0;
    }
    if ((dot = strrchr(want, '/')) != NULL) {
        want = dot + 1;
    }
    dot = strrchr(want, '.');
    len = dot != NULL ? (size_t)(dot - want) : strlen(want);
    return len > 0 && strncmp(have, want, len) == 0 && have[len] == '\0';
}

/* The box a zone's picture is drawn in, output pixels: the disc glyph's
   proportions (its box beside a 27-unit label, layout_ext.h
   lt_ext_glyph_box) fitted to the disc or key, w x h centred on (cx, cy);
   0 when the glyph has no box. */
static int glyphBox(const IcoTouchButton *b, int glyph, float *w, float *h, float *cx, float *cy)
{
    int gw = 0, gh = 0;

    lt_ext_glyph_box(glyph, 27.0f, &gw, &gh);
    if (gw <= 0 || gh <= 0) {
        return 0;
    }
    /* the grid's x unit is 14/15 of its y unit on screen */
    const float a = (float)gw * 14.0f / (15.0f * (float)gh);
    float bw, bh;
    if (b->round) {
        bw = bh = b->rect.w * 0.78f;
    } else {
        bw = b->rect.w * 0.8f;
        bh = b->rect.h * 0.7f;
    }
    /* bw and bh are in layout pixels; the fit is made in output
       pixels so the glyph keeps its proportions when kx != ky */
    bw *= s_d.kx;
    bh *= s_d.ky;
    *w = bw < bh * a ? bw : bh * a;
    *h = *w / a;
    *cx = (b->rect.x + b->rect.w * 0.5f) * s_d.kx;
    *cy = (b->rect.y + b->rect.h * 0.5f) * s_d.ky;
    return 1;
}

/* the zones drawn with the button pictures' art at the last draw, and
   each one's quad (output pixels: x0, y0, x1, y1) (tests) */
static uint32_t s_artZones;
static float s_artQuad[ICO_TOUCH_BUTTONS][4];

/* kept at the file's end (the full-pull pictures held off the buttons) */
static void artOverridesHold(unsigned char held[PAD_GLYPHS_PIECES]);
static void artOverridesBack(const unsigned char held[PAD_GLYPHS_PIECES]);

/* kept at the file's end: the disc's pictures copied out of the game's
   sheet while it is loaded (discCopyRefresh), and the texture each zone's
   disc picture was drawn from at the last draw (discNote, tests) */
static void discCopyRefresh(void);
static void discNote(int zone, unsigned tex);

unsigned ui__touch_art_zones(void)
{
    return (unsigned)s_artZones;
}

int ui__touch_art_quad(int zone, float q[4])
{
    if (zone < 0 || zone >= ICO_TOUCH_BUTTONS || !((s_artZones >> zone) & 1u)) {
        return 0;
    }
    memcpy(q, s_artQuad[zone], sizeof(s_artQuad[zone]));
    return 1;
}

/* The button pictures' art (pad_glyphs.h) on the zones that have a picture
   while a set is in force: its ink fitted inside the button it stands on
   and centred on it, at its group's fit (pad_glyphs_fit_circle /
   pad_glyphs_fit_box: one scale for the four face pictures, one for the
   four shoulders, one for the two stick presses L3 and R3 and one for
   Select where the set has them (pad_glyphs_has; else their words), the largest at which every one
   of them fits a button of this shape and size, so A is not bigger than B), so the picture scales
   with the button (the size setting, the editor's per-button scale, the
   output's resolution) and never leaves it.  The room (touch_ui.h): a
   round button's circle of UI_TOUCH_ART_ROUND of its radius, a key's box
   of UI_TOUCH_ART_KEY_W x UI_TOUCH_ART_KEY_H of its size, each held a
   pixel inside the ring or frame (th thick) where a tiny window's 2-pixel
   floor on th would reach it.  Rasterised at the size it is shown in
   output pixels, the cell's texels whole (the art's cell, not a disc
   sheet's, so no half-texel inset), the held and opacity alpha of the
   disc's pictures.  No sheet check: the art is the port's own texture.
   Returns the mask of the zones drawn. */
static uint32_t drawArtGlyphs(const IcoTouchOverlay *o, float th)
{
    uint32_t drawn = 0;
    const int style = pad_glyphs_style();
    const float kmin = s_d.kx < s_d.ky ? s_d.kx : s_d.ky;

    for (int i = 0; i < ICO_TOUCH_BUTTONS; i++) {
        const int z = ico_touch_draw_zone(i);
        const IcoTouchButton *b = &o->layout.button[z];
        const int g = artPieceOf(z);
        const int held = (o->info.pressed >> z) & 1u;
        const float ca = shownAlpha(o, b->alpha);
        float uv[4];
        unsigned tex = 0;

        /* a set without the piece (the Wii Classic Controller's L3 and R3):
           no art, the zone's word (drawLabels) */
        if (g < 0 || !pad_glyphs_has(g) || b->rect.w <= 0.0f || b->rect.h <= 0.0f || ca < 0.0f ||
            ico_touch_zone_absent(&o->layout, z)) {
            continue;
        }
        const float aa = pad_glyphs_aspect(style, g), hk = pad_glyphs_height(style, g);
        float letter;
        if (b->round) {
            const float r = b->rect.w * 0.5f;
            const float R = fminf(UI_TOUCH_ART_ROUND * r * kmin, (r - th) * kmin - 1.0f);
            letter = R > 0.0f ? pad_glyphs_fit_circle(style, g, 2.0f * R) : 0.0f;
        } else {
            const float bw = fminf(UI_TOUCH_ART_KEY_W * b->rect.w * s_d.kx,
                                   (b->rect.w - 2.0f * th) * s_d.kx - 2.0f);
            const float bh = fminf(UI_TOUCH_ART_KEY_H * b->rect.h * s_d.ky,
                                   (b->rect.h - 2.0f * th) * s_d.ky - 2.0f);
            letter = pad_glyphs_fit_box(style, g, bw, bh);
        }
        if (!(letter > 0.0f) || !(aa > 0.0f) || !(hk > 0.0f)) {
            continue;
        }
        const float h = letter * hk, w = h * aa;
        const float cx = (b->rect.x + b->rect.w * 0.5f) * s_d.kx;
        const float cy = (b->rect.y + b->rect.h * 0.5f) * s_d.ky;
        const long px = lrintf(letter);
        if (!pad_glyphs_texture(g, px < 1 ? 1 : (int)px, &tex, uv, NULL)) {
            continue;
        }
        RdScreenVtx v[2];
        float al = (float)(held ? 0x80 : 0x70) * s_d.opacity * ca;

        al = al > 128.0f ? 128.0f : al;
        s_artQuad[z][0] = cx - w * 0.5f;
        s_artQuad[z][1] = cy - h * 0.5f;
        s_artQuad[z][2] = cx + w * 0.5f;
        s_artQuad[z][3] = cy + h * 0.5f;
        memset(v, 0, sizeof(v));
        v[0].x = fix16(s_artQuad[z][0], s_d.maxX);
        v[0].y = fix16(s_artQuad[z][1], s_d.maxY);
        v[1].x = fix16(s_artQuad[z][2], s_d.maxX);
        v[1].y = fix16(s_artQuad[z][3], s_d.maxY);
        v[0].s = uv[0] * 16.0f;
        v[0].t = uv[1] * 16.0f;
        v[1].s = uv[2] * 16.0f;
        v[1].t = uv[3] * 16.0f;
        v[0].q = v[1].q = 1.0f;
        v[0].rgba[0] = v[0].rgba[1] = v[0].rgba[2] = v[1].rgba[0] = v[1].rgba[1] = v[1].rgba[2] =
            0x80;
        v[0].rgba[3] = v[1].rgba[3] = (uint8_t)(al + 0.5f);
        rd_overlay_prims(RD_PRIM_SPRITES, v, 2, (RdTex){tex}, RD_BLEND_LERP_AS);
        drawn |= 1u << z;
    }
    return drawn;
}

/* the game's button pictures on the discs and keys, each zone that has one
   (glyphOf): from the port's copy of them once its sheet was seen loaded
   (discCopyRefresh: through the loads, when the sheet is out of its slot;
   read from the file an earlier start kept at this start's first draw,
   before the game has loaded or even named the sheet's slot),
   else from the sheet while it is loaded; or the button pictures' art on them
   while a set is in force (drawArtGlyphs; th the rings' and frames'
   thickness), the disc's picture still on a zone whose piece the set has
   no file for (the PSP/Vita set's faces).  The sprites are in 12.4 output
   pixels as the menus' glyphs are (font.c ovEmit), the texel rectangle half
   a texel in on each side as display_texture samples it; zones on one
   texture go in one draw.  Returns the mask of the zones drawn. */
static uint32_t drawGlyphs(const IcoTouchOverlay *o, float th)
{
    unsigned tex[ICO_TOUCH_BUTTONS];
    int uvz[ICO_TOUCH_BUTTONS][4];
    uint32_t drawn = 0, done = 0;

    s_artZones = 0;
    const int art = pad_glyphs_active();
    if (art) {
        /* the set's own pieces: a full-pull picture is the prompts' and
           photo mode's, never a touch button's (artOverridesHold) */
        unsigned char held[PAD_GLYPHS_PIECES];
        artOverridesHold(held);
        s_artZones = drawArtGlyphs(o, th);
        artOverridesBack(held);
    }

    discCopyRefresh();
    for (int z = 0; z < ICO_TOUCH_BUTTONS; z++) {
        const int g = glyphOf(z);
        const int own = g >= 0 && !(art && pad_glyphs_has(g));
        const int no = own ? lt_ext_glyph_texture(g) : -1;

        tex[z] = 0u;
        /* the copy needs no slot (the game's table names the sheet's slot
           only once it has loaded it: before that the kept copy alone) */
        if (own && !pad_glyphs_disc_texture(g, &tex[z], uvz[z])) {
            tex[z] = no >= 0 && sheetLoaded(g, no) && lt_ext_glyph_source(g, uvz[z]) >= 0
                         ? tex_HostTextureId(no)
                         : 0u;
        }
        discNote(z, tex[z]);
    }
    for (int first = 0; first < ICO_TOUCH_BUTTONS; first++) {
        RdScreenVtx v[2 * ICO_TOUCH_BUTTONS];
        uint32_t n = 0;

        if (!tex[first] || ((done >> first) & 1u)) {
            continue;
        }
        for (int z = first; z < ICO_TOUCH_BUTTONS; z++) {
            const IcoTouchButton *b = &o->layout.button[z];
            const int held = (o->info.pressed >> z) & 1u;
            int uvwh[4];

            const float ca = shownAlpha(o, b->alpha);

            if (tex[z] != tex[first] || b->rect.w <= 0.0f || b->rect.h <= 0.0f) {
                continue;
            }
            done |= 1u << z;
            if (ca < 0.0f) {
                continue; /* Hidden or Off: no picture (the editor writes the word) */
            }
            memcpy(uvwh, uvz[z], sizeof(uvwh));
            float w, h, cx, cy;
            if (!glyphBox(b, glyphOf(z), &w, &h, &cx, &cy)) {
                continue;
            }
            float al = (float)(held ? 0x80 : 0x70) * s_d.opacity * ca;
            RdScreenVtx *p = &v[n++], *q = &v[n++];

            al = al > 128.0f ? 128.0f : al;
            memset(p, 0, sizeof(*p) * 2);
            p->x = fix16(cx - w * 0.5f, s_d.maxX);
            p->y = fix16(cy - h * 0.5f, s_d.maxY);
            q->x = fix16(cx + w * 0.5f, s_d.maxX);
            q->y = fix16(cy + h * 0.5f, s_d.maxY);
            p->s = ((float)uvwh[0] + 0.5f) * 16.0f;
            p->t = ((float)uvwh[1] + 0.5f) * 16.0f;
            q->s = ((float)(uvwh[0] + uvwh[2]) - 0.5f) * 16.0f;
            q->t = ((float)(uvwh[1] + uvwh[3]) - 0.5f) * 16.0f;
            p->q = q->q = 1.0f;
            p->rgba[0] = p->rgba[1] = p->rgba[2] = q->rgba[0] = q->rgba[1] = q->rgba[2] = 0x80;
            p->rgba[3] = q->rgba[3] = (uint8_t)(al + 0.5f);
            drawn |= 1u << z;
        }
        if (n > 0) {
            rd_overlay_prims(RD_PRIM_SPRITES, v, n, (RdTex){tex[first]}, RD_BLEND_LERP_AS);
        }
    }
    return drawn | s_artZones;
}

/* an output pixel to the font's overlay grid: the inverse of
   font.h's x' = left + gx W / 640, y' = box.y + (gy - 2) box.h / 448 */
static void pxToGrid(const RdOverlayCtx *ctx, float px, float py, float *gx, float *gy)
{
    const float bw = (float)ctx->box.w, bh = (float)ctx->box.h;
    const float W = bw < bh * (4.0f / 3.0f) ? bw : bh * (4.0f / 3.0f);
    const float left = (float)ctx->box.x + (bw - W) * 0.5f;

    *gx = (px - left) * 640.0f / W;
    *gy = (py - (float)ctx->box.y) * 448.0f / bh + 2.0f;
}

/* the words: on the zones without a picture (Up, Down, Start; Select, L3
   and R3 where the set in force has none; the others while their sheet is
   not loaded), centred on the zone, about 45 %
   of its short side tall and shrunk to fit 85 % of its width */
static void drawLabels(const RdOverlayCtx *ctx, const IcoTouchOverlay *o, uint32_t withGlyph)
{
    const float bw = (float)ctx->box.w, bh = (float)ctx->box.h;
    const float W = bw < bh * (4.0f / 3.0f) ? bw : bh * (4.0f / 3.0f);

    if (ctx->box.w == 0 || ctx->box.h == 0 || !ui_font_init()) {
        return;
    }
    ui_begin_overlay(ctx);
    for (int i = 0; i < ICO_TOUCH_BUTTONS; i++) {
        const int z = ico_touch_draw_zone(i);
        const IcoTouchButton *b = &o->layout.button[z];
        const float ca = shownAlpha(o, b->alpha);
        /* a Hidden or Off one's word is Hidden or Off while editing (none in
           play; the D-pad's is written once, below) */
        const char *name = ca < 0.0f ? (o->edit.active && z > ICO_TOUCH_B_RIGHT
                                            ? ui_str(b->active ? UI_STR_TED_HIDDEN : UI_STR_TED_OFF)
                                            : NULL)
                           : ((withGlyph >> z) & 1u) ? NULL
                                                     : labelOf(z);
        const int held = (o->info.pressed >> z) & 1u;
        float a = (held ? 128.0f : 104.0f) * s_d.opacity *
                  (ca >= 0.0f  ? ca
                   : b->active ? 1.0f
                               : OFF_DIM);
        uint8_t c[4] = {0x80, 0x80, 0x80, 0};

        if (name == NULL || b->rect.w <= 0.0f || b->rect.h <= 0.0f ||
            ico_touch_zone_absent(&o->layout, z)) {
            continue;
        }
        c[3] = (uint8_t)(a > 128.0f ? 128.0f : a + 0.5f);
        const float wPx = b->rect.w * s_d.kx, hBox = b->rect.h * s_d.ky;
        const float px = (b->rect.x + b->rect.w * 0.5f) * s_d.kx;
        const float py = (b->rect.y + b->rect.h * 0.5f) * s_d.ky;
        float size = 0.45f * (wPx < hBox ? wPx : hBox) * 448.0f / bh; /* grid y units */
        for (int i = 0;
             i < 24 && size > 4.0f && ui_measure_text(size, name) * W / 640.0f > 0.85f * wPx; i++) {
            size *= 0.92f;
        }
        float gx, gy;
        pxToGrid(ctx, px, py, &gx, &gy);
        ui_draw_text(gx, gy, size, c, name, UI_ALIGN_CENTER | UI_VALIGN_MIDDLE);
    }
    {
        /* the D-pad's word, Hidden or Off, across its middle row of keys
           while editing */
        const IcoTouchButton *u = &o->layout.button[ICO_TOUCH_B_UP],
                             *lk = &o->layout.button[ICO_TOUCH_B_LEFT],
                             *rk = &o->layout.button[ICO_TOUCH_B_RIGHT];
        const float wPx = (rk->rect.x + rk->rect.w - lk->rect.x) * s_d.kx,
                    hBox = lk->rect.h * s_d.ky;
        if (o->edit.active && !(u->alpha > 0.0f) && wPx > 0.0f && hBox > 0.0f) {
            const char *name = ui_str(u->active ? UI_STR_TED_HIDDEN : UI_STR_TED_OFF);
            const float a = 104.0f * s_d.opacity * (u->active ? 1.0f : OFF_DIM);
            uint8_t c[4] = {0x80, 0x80, 0x80, (uint8_t)(a > 128.0f ? 128.0f : a + 0.5f)};
            float size = 0.45f * hBox * 448.0f / bh, gx, gy;
            for (int i = 0;
                 i < 24 && size > 4.0f && ui_measure_text(size, name) * W / 640.0f > 0.85f * wPx;
                 i++) {
                size *= 0.92f;
            }
            pxToGrid(ctx, (lk->rect.x + (rk->rect.x + rk->rect.w - lk->rect.x) * 0.5f) * s_d.kx,
                     (lk->rect.y + lk->rect.h * 0.5f) * s_d.ky, &gx, &gy);
            ui_draw_text(gx, gy, size, c, name, UI_ALIGN_CENTER | UI_VALIGN_MIDDLE);
        }
    }
    ui_end_overlay();
}

/* --- the touch layout editor's marks (the Edit layout page) ---------------
 * Drawn only while o->edit.active, every place from the snapshot: the
 * layout's region, band and rects, the view's toolbar, confirm strip and
 * control boxes (port/input/touch_edit.c computes them; nothing here
 * places a key). */

/* the hinge band hatched: its area faint, stripes across it at 45 degrees */
static void drawBand(const IcoTouchLayout *l, float th)
{
    const IcoTouchRect *b = &l->band;
    const float x0 = b->x, y0 = b->y, x1 = b->x + b->w, y1 = b->y + b->h;

    if (!(b->w > 0.0f) || !(b->h > 0.0f)) {
        return;
    }
    rect(x0, y0, x1, y1, kBand);
    if (b->h >= b->w) {
        /* a vertical band: each stripe falls b->w from left to right */
        for (float y = y0 + b->w; y + th <= y1; y += 4.0f * th) {
            quad(x0, y, x1, y - b->w, x1, y - b->w + th, x0, y + th, kRun);
        }
    } else {
        for (float x = x0; x + b->h + th <= x1; x += 4.0f * th) {
            quad(x, y1, x + b->h, y0, x + b->h + th, y0, x + th, y1, kRun);
        }
    }
}

/* Snap on: a faint dot where a control's centre can land, every grid step
   counted from the edge it is anchored to (the nearer edge of the region on
   each axis, as the editor anchors a drop), so what is seen is what
   snaps; carried on outward to the bounds' edges (under the camera hole);
   none in the hinge band (carried along the hinge to the bounds) */
#define GRID_DOTS 256

/* the dots of one axis: the region's [lo, lo + len] with the bounds'
   [blo, blo + blen] around it */
static int gridLine(float lo, float len, float blo, float blen, float step, float *out)
{
    const float mid = lo + len * 0.5f;
    int n = 0;

    for (int i = (int)ceilf((blo - lo) / step - 0.001f);
         n < GRID_DOTS / 2 && lo + (float)i * step <= mid; i++) {
        if (lo + (float)i * step >= blo - 0.001f) {
            out[n++] = lo + (float)i * step;
        }
    }
    for (int i = (int)ceilf((lo + len - (blo + blen)) / step - 0.001f);
         n < GRID_DOTS && lo + len - (float)i * step > mid; i++) {
        if (lo + len - (float)i * step <= blo + blen + 0.001f) {
            out[n++] = lo + len - (float)i * step;
        }
    }
    return n;
}

static void drawGrid(const IcoTouchOverlay *o, float th)
{
    const IcoTouchLayout *l = &o->layout;
    const IcoTouchRect *r = &l->region, *B = &l->bounds;
    const IcoTouchRect bandRect = ico_touch_clamp_band(l);
    const IcoTouchRect *b = &bandRect;
    const float step = o->edit.grid * l->unit, d = th * 0.5f;
    float xs[GRID_DOTS], ys[GRID_DOTS];

    if (!o->edit.snap || !(step >= 2.0f * th) || !(r->w > 0.0f) || !(r->h > 0.0f)) {
        return;
    }
    const int nx = gridLine(r->x, r->w, B->x, B->w, step, xs),
              ny = gridLine(r->y, r->h, B->y, B->h, step, ys);
    for (int i = 0; i < nx; i++) {
        for (int j = 0; j < ny; j++) {
            if (b->w > 0.0f && b->h > 0.0f && xs[i] >= b->x && xs[i] <= b->x + b->w &&
                ys[j] >= b->y && ys[j] <= b->y + b->h) {
                continue;
            }
            rect(xs[i] - d, ys[j] - d, xs[i] + d, ys[j] + d, kDot);
        }
    }
}

/* the strip's two readouts: display only, no frame */
static int readout(int k)
{
    return k == ICO_TOUCH_ED_TB_SIZE_VAL || k == ICO_TOUCH_ED_TB_OP_VAL;
}

/* whether a toolbar cell acts (or, a readout, reads) now: the opacity keys
   and both readouts need a control selected, or All on; Undo a step to
   take back */
static int keyLive(const IcoTouchEditView *v, int k)
{
    if (k >= ICO_TOUCH_ED_TB_SIZE_VAL && k <= ICO_TOUCH_ED_TB_OP_UP) {
        return v->selected >= 0 || v->all;
    }
    if (k == ICO_TOUCH_ED_TB_UNDO) {
        return v->undos > 0;
    }
    return 1;
}

static int keyLit(const IcoTouchEditView *v, int k)
{
    return (k == ICO_TOUCH_ED_TB_ALL && v->all) || (k == ICO_TOUCH_ED_TB_SNAP && v->snap);
}

/* the confirm strip's key under the gamepad's cursor, lit */
static int confirmLit(const IcoTouchEditView *v, int k)
{
    return v->confirmSel == k;
}

/* Reset asks: its three choices lie over Done .. All, the rest of the
   strip shows dimmed */
static int confirming(const IcoTouchEditView *v)
{
    return v->state == ICO_TOUCH_ED_CONFIRM_RESET;
}

static int rectShown(const IcoTouchRect *r)
{
    return r->w > 0.0f && r->h > 0.0f;
}

/* the toolbar strip's cells' height: the unit the editor's words are sized
   by; and the strip's lowest edge (the selection's name keeps below it) */
static float keyHeight(const IcoTouchEditView *v, float *bottom)
{
    float h = 0.0f;

    *bottom = 0.0f;
    for (int i = 0; i < ICO_TOUCH_ED_TB_COUNT; i++) {
        if (rectShown(&v->tb[i])) {
            h = v->tb[i].h;
            if (v->tb[i].y + v->tb[i].h > *bottom) {
                *bottom = v->tb[i].y + v->tb[i].h;
            }
        }
    }
    return h;
}

/* the line at the bottom (IcoTouchEditView.hint): the refused or overlap
   note while it applies, else the hint (none while Reset asks) */
static const char *hintText(const IcoTouchEditView *v)
{
    if (v->refused > 0) {
        return ui_str(UI_STR_TED_COVERED);
    }
    if (v->overlap != 0) {
        return ui_str(UI_STR_TED_OVERLAP);
    }
    return confirming(v) ? NULL : ui_str(UI_STR_TED_HINT);
}

/* the font's overlay grid of the output's box (font.h: 640 units across
   the 4:3 width, 448 down), as drawLabels measures */
typedef struct TextGrid {
    const RdOverlayCtx *ctx;
    float W, bh;
} TextGrid;

static TextGrid textGrid(const RdOverlayCtx *ctx)
{
    TextGrid g;
    const float bw = (float)ctx->box.w;

    g.ctx = ctx;
    g.bh = (float)ctx->box.h;
    g.W = bw < g.bh * (4.0f / 3.0f) ? bw : g.bh * (4.0f / 3.0f);
    return g;
}

/* a line's size (grid y units) for capitals hOut output pixels tall,
   shrunk to fit wOut output pixels */
static float fitSize(const TextGrid *g, float hOut, float wOut, const char *t)
{
    float size = hOut * 448.0f / g->bh;

    for (int i = 0; i < 24 && size > 4.0f && ui_measure_text(size, t) * g->W / 640.0f > wOut; i++) {
        size *= 0.92f;
    }
    return size;
}

/* one line centred on layout pixel (px, py), hPx tall at most and wPx wide,
   at alpha a (0..1) */
static void textAt(const TextGrid *g, float px, float py, float hPx, float wPx, float a,
                   const char *t)
{
    uint8_t c[4] = {0x80, 0x80, 0x80, 0};
    const float al = 128.0f * a;
    float gx, gy;

    if (t == NULL || t[0] == '\0') {
        return;
    }
    c[3] = (uint8_t)(al > 128.0f ? 128.0f : al < 0.0f ? 0.0f : al + 0.5f);
    pxToGrid(g->ctx, px * s_d.kx, py * s_d.ky, &gx, &gy);
    ui_draw_text(gx, gy, fitSize(g, hPx * s_d.ky, wPx * s_d.kx, t), c, t,
                 UI_ALIGN_CENTER | UI_VALIGN_MIDDLE);
}

/* a table string with one %d (UI_STR_VAL_MM) and its number */
static const char *intText(UiStrId id, int v, char *buf, size_t size)
{
    const char *t = ui_str(id);
    const char *at = strstr(t, "%d");

    if (at != NULL) {
        snprintf(buf, size, "%.*s%d%s", (int)(at - t), t, v, at + 2);
    } else {
        snprintf(buf, size, "%d %s", v, t);
    }
    return buf;
}

/* a strip cell's words, one line: its name, with its value where it has
   one ("Snap: On", "Grid: 4 mm"); the readouts the selected control's
   size and opacity ("Size 120 %", "75 %", Hidden or Off at 0), "All" with All
   lit, "-" with nothing selected */
static void keyWords(const IcoTouchEditView *v, int k, char *out, size_t n)
{
    static const UiStrId kName[ICO_TOUCH_ED_TB_COUNT] = {
        UI_STR_TED_DONE,    UI_STR_TED_UNDO,   UI_STR_TED_RESET, UI_STR_TED_SNAP,
        UI_STR_TED_GRID,    UI_STR_TED_ALL,    UI_STR_TED_SIZE,  UI_STR_TED_OPACITY,
        UI_STR_TED_OPACITY, UI_STR_TED_OPACITY};
    const int sel = v->selected >= 0;
    char val[48];

    out[0] = '\0';
    switch (k) {
    case ICO_TOUCH_ED_TB_SNAP:
        snprintf(out, n, "%s: %s", ui_str(UI_STR_TED_SNAP),
                 ui_str(v->snap ? UI_STR_ON : UI_STR_OFF));
        return;
    case ICO_TOUCH_ED_TB_GRID:
        snprintf(out, n, "%s: %s", ui_str(UI_STR_TED_GRID),
                 intText(UI_STR_VAL_MM, (int)(v->grid + 0.5f), val, sizeof(val)));
        return;
    case ICO_TOUCH_ED_TB_SIZE_VAL:
        if (v->all) {
            snprintf(val, sizeof(val), "%s", ui_str(UI_STR_TED_ALL));
        } else if (sel) {
            snprintf(val, sizeof(val), "%d %%", (int)(v->selScale * 100.0f + 0.5f));
        } else {
            snprintf(val, sizeof(val), "-");
        }
        snprintf(out, n, "%s %s", ui_str(UI_STR_TED_SIZE), val);
        return;
    case ICO_TOUCH_ED_TB_OP_VAL:
        if (v->all) {
            snprintf(out, n, "%s", ui_str(UI_STR_TED_ALL));
        } else if (sel && !(v->selAlpha > 0.0f)) {
            snprintf(out, n, "%s", ui_str(v->selActive ? UI_STR_TED_HIDDEN : UI_STR_TED_OFF));
        } else if (sel) {
            snprintf(out, n, "%d %%", (int)(v->selAlpha * 100.0f + 0.5f));
        } else {
            snprintf(out, n, "-");
        }
        return;
    case ICO_TOUCH_ED_TB_OP_DN:
    case ICO_TOUCH_ED_TB_OP_UP:
        snprintf(out, n, "%s %s", ui_str(UI_STR_TED_OPACITY),
                 k == ICO_TOUCH_ED_TB_OP_DN ? "-" : "+");
        return;
    default:
        snprintf(out, n, "%s", k >= 0 && k < ICO_TOUCH_ED_TB_COUNT ? ui_str(kName[k]) : "");
        return;
    }
}

/* a control's name: the selection's caption, the look pad's word */
static const char *ctlName(int ctl)
{
    static const UiStrId kStr[ICO_TOUCH_CTL_COUNT] = {
        UI_STR_BTN_DPAD,     UI_STR_BTN_CROSS,  UI_STR_BTN_CIRCLE, UI_STR_BTN_SQUARE,
        UI_STR_BTN_TRIANGLE, UI_STR_NONE,       UI_STR_NONE,       UI_STR_NONE,
        UI_STR_NONE,         UI_STR_BTN_SELECT, UI_STR_BTN_START,  UI_STR_PAD_L3,
        UI_STR_PAD_R3,       UI_STR_TED_STICK,  UI_STR_TED_LOOK};
    static const char *const kShoulder[4] = {"R1", "L1", "L2", "R2"};

    if (ctl >= ICO_TOUCH_CTL_R1 && ctl <= ICO_TOUCH_CTL_R2) {
        return kShoulder[ctl - ICO_TOUCH_CTL_R1];
    }
    return ctl >= 0 && ctl < ICO_TOUCH_CTL_COUNT ? ui_str(kStr[ctl]) : "";
}

/* The marks over the controls: the overlapping controls' outlines in
   amber, the selection's in white, the toolbar strip along the top (its
   keys framed; the two readouts unframed on a fainter backing; Undo dims
   with nothing to undo, the opacity keys and the readouts with nothing to
   act on; while Reset asks its three choices over Done .. All, the cursor
   key lit, and the rest of the strip dimmed) and the hint's backing at the
   bottom as shapes, then their words, the selection's name and the look
   pad's. */
static void drawEditor(const RdOverlayCtx *ctx, const IcoTouchOverlay *o, float th)
{
    static const UiStrId kConfirm[ICO_TOUCH_ED_CF_COUNT] = {
        UI_STR_TED_THIS_SCREEN, UI_STR_TED_ALL_SCREENS, UI_STR_TED_CANCEL};
    const IcoTouchEditView *v = &o->edit;
    const int conf = confirming(v);
    float stripBottom;
    const float kh = keyHeight(v, &stripBottom);
    const float lineH = kh > 0.0f ? kh * 0.36f : o->layout.unit * 2.0f;
    const int fontOk = ctx->box.w != 0 && ctx->box.h != 0 && ui_font_init();
    const TextGrid g = textGrid(ctx);
    const int sel =
        v->selected >= 0 && v->selected < ICO_TOUCH_CTL_COUNT && rectShown(&v->ctl[v->selected]);
    const char *hint = hintText(v);
    const IcoTouchRect *hr = &v->hint;
    float hintW = 0.0f, hintSize = 0.0f;

    s_d.alpha = 1.0f;
    for (int c = 0; c < ICO_TOUCH_CTL_COUNT; c++) {
        const IcoTouchRect *b = &v->ctl[c];
        if (((v->overlap >> c) & 1u) && rectShown(b)) {
            frame(b->x - th, b->y - th, b->x + b->w + th, b->y + b->h + th, th, kWarn);
        }
    }
    if (sel) {
        const IcoTouchRect *b = &v->ctl[v->selected];
        frame(b->x - 2.0f * th, b->y - 2.0f * th, b->x + b->w + 2.0f * th, b->y + b->h + 2.0f * th,
              th, kEdgeHeld);
    }
    /* the strip: cells side by side, each drawn a frame's width in */
    for (int k = 0; k < ICO_TOUCH_ED_TB_COUNT; k++) {
        const IcoTouchRect *r = &v->tb[k];
        if (!rectShown(r) || (conf && k <= ICO_TOUCH_ED_TB_ALL)) {
            continue;
        }
        const float in = th * 0.5f;
        s_d.alpha = !conf && keyLive(v, k) ? 1.0f : KEY_DIM;
        if (readout(k)) {
            s_d.alpha *= 0.6f;
            rect(r->x + in, r->y + in, r->x + r->w - in, r->y + r->h - in, kKey);
            continue;
        }
        rect(r->x + in, r->y + in, r->x + r->w - in, r->y + r->h - in,
             !conf && keyLit(v, k) ? kKeyLit : kKey);
        frame(r->x + in, r->y + in, r->x + r->w - in, r->y + r->h - in, th * 0.6f, kEdge);
    }
    if (conf) {
        s_d.alpha = 1.0f;
        for (int k = 0; k < ICO_TOUCH_ED_CF_COUNT; k++) {
            const IcoTouchRect *r = &v->confirm[k];
            const float in = th * 0.5f;
            if (!rectShown(r)) {
                continue;
            }
            const int lit = confirmLit(v, k);
            rect(r->x + in, r->y + in, r->x + r->w - in, r->y + r->h - in, lit ? kKeyLit : kKey);
            frame(r->x + in, r->y + in, r->x + r->w - in, r->y + r->h - in, th * 0.6f,
                  lit ? kEdgeHeld : kEdge);
        }
    }
    s_d.alpha = 1.0f;
    if (fontOk && hint != NULL && rectShown(hr) && s_d.kx > 0.0f) {
        /* the hint in its box at the bottom, shrunk to its width, on a
           backing as wide as its words */
        hintSize = fitSize(&g, hr->h * 0.6f * s_d.ky, hr->w * s_d.kx, hint);
        hintW = ui_measure_text(hintSize, hint) * g.W / 640.0f / s_d.kx;
        if (hintW > hr->w) {
            hintW = hr->w;
        }
        const float cx = hr->x + hr->w * 0.5f;
        rect(cx - hintW * 0.5f - th, hr->y, cx + hintW * 0.5f + th, hr->y + hr->h, kKey);
    }
    flush();
    if (!fontOk) {
        return;
    }
    ui_begin_overlay(ctx);
    for (int k = 0; k < ICO_TOUCH_ED_TB_COUNT; k++) {
        const IcoTouchRect *r = &v->tb[k];
        char words[96];

        if (!rectShown(r) || (conf && k <= ICO_TOUCH_ED_TB_ALL)) {
            continue;
        }
        keyWords(v, k, words, sizeof(words));
        textAt(&g, r->x + r->w * 0.5f, r->y + r->h * 0.5f, r->h * 0.4f, r->w * 0.88f,
               !conf && keyLive(v, k) ? 1.0f : KEY_DIM, words);
    }
    for (int k = 0; conf && k < ICO_TOUCH_ED_CF_COUNT; k++) {
        const IcoTouchRect *r = &v->confirm[k];
        if (rectShown(r)) {
            textAt(&g, r->x + r->w * 0.5f, r->y + r->h * 0.5f, r->h * 0.4f, r->w * 0.88f, 1.0f,
                   ui_str(kConfirm[k]));
        }
    }
    if (hintW > 0.0f) {
        textAt(&g, hr->x + hr->w * 0.5f, hr->y + hr->h * 0.5f, hr->h * 0.6f, hr->w, 1.0f, hint);
    }
    if (sel) {
        /* the selection's name over it, or under it when the strip (or the
           region's top) leaves no room over it */
        const IcoTouchRect *b = &v->ctl[v->selected];
        const float top = stripBottom > o->layout.region.y ? stripBottom : o->layout.region.y;
        float y = b->y - 2.0f * th - lineH;
        if (y - lineH * 0.6f < top) {
            y = b->y + b->h + 2.0f * th + lineH;
        }
        textAt(&g, b->x + b->w * 0.5f, y, lineH, (float)o->layout.outW, 1.0f, ctlName(v->selected));
    }
    {
        /* the look pad's word, or Hidden or Off, in its area: nothing else
           shows it */
        const IcoTouchRect *a = &o->layout.lookArea;
        if (rectShown(a)) {
            const float la = shownAlpha(o, o->layout.lookAlpha);
            const int on = o->layout.lookActive;
            textAt(&g, a->x + a->w * 0.5f, a->y + a->h * 0.5f, lineH, a->w * 0.9f,
                   la >= 0.0f ? la
                   : on       ? 1.0f
                              : OFF_DIM,
                   la >= 0.0f ? ctlName(ICO_TOUCH_CTL_LOOK)
                              : ui_str(on ? UI_STR_TED_HIDDEN : UI_STR_TED_OFF));
        }
    }
    {
        /* the stick's word when it is Hidden or Off, in its dashed ring */
        const IcoTouchLayout *l = &o->layout;
        if (l->stickR > 0.0f && !(l->stickAlpha > 0.0f)) {
            textAt(&g, l->stickHomeX, l->stickHomeY, lineH, 1.6f * l->stickR,
                   l->stickActive ? 1.0f : OFF_DIM,
                   ui_str(l->stickActive ? UI_STR_TED_HIDDEN : UI_STR_TED_OFF));
        }
    }
    ui_end_overlay();
}

void ui_touch_draw_overlay(const struct RdOverlayCtx *ctx)
{
    IcoTouchOverlay o;

    if (!ctx || !s_source || !s_source(&o) || !(o.opacity > 0.0f || o.edit.active) ||
        o.layout.outW == 0 || o.layout.outH == 0 || ctx->outW == 0 || ctx->outH == 0) {
        return;
    }
    tables();
    s_d.n = 0;
    s_d.opacity = o.opacity > 1.0f ? 1.0f : o.opacity;
    s_d.alpha = 1.0f;
    if (o.edit.active) {
        /* the editor shows every control at full strength (the device
           layer's snapshot says 1 then: a gamepad in Auto would fade it) */
        s_d.opacity = 1.0f;
    }
    /* the zones were built for the window's pixels; the output is the
       same size but for a swapchain still catching up with a resize */
    s_d.kx = (float)ctx->outW / (float)o.layout.outW;
    s_d.ky = (float)ctx->outH / (float)o.layout.outH;
    s_d.maxX = (float)(ctx->outW < 4095u ? ctx->outW : 4095u) * 16.0f;
    s_d.maxY = (float)(ctx->outH < 4095u ? ctx->outH : 4095u) * 16.0f;
    float th = o.layout.unit * 0.4f;
    th = th < 2.0f ? 2.0f : th;
    if (o.edit.active) {
        drawBand(&o.layout, th);
        drawGrid(&o, th);
    }
    drawSticks(&o, th);
    drawButtons(&o, th);
    drawDpad(&o, th);
    flush();
    const uint32_t withGlyph = drawGlyphs(&o, th);
    drawLabels(ctx, &o, withGlyph);
    if (o.edit.active) {
        drawEditor(ctx, &o, th);
    }
}

int ui_touch_top_gap(const struct RdOverlayCtx *ctx, float margin, float bandH, float natW,
                     float minW, float *x0, float *x1, float *y0)
{
    IcoTouchOverlay o;

    if (!ctx || !s_source || !s_source(&o) || o.layout.outW == 0 || o.layout.outH == 0 ||
        ctx->outW == 0 || ctx->outH == 0 || !(o.layout.unit > 0.0f)) {
        return 0;
    }
    const float kx = (float)ctx->outW / (float)o.layout.outW;
    const float ky = (float)ctx->outH / (float)o.layout.outH;
    float lx0, lx1, ly0;

    /* the player's actual layout (edits applied): touch_gap.c */
    if (!ico_touch_fps_place(&o.layout, margin / kx, margin / ky, bandH / ky, natW / kx, minW / kx,
                             &lx0, &lx1, &ly0)) {
        return 0;
    }
    *x0 = lx0 * kx;
    *x1 = lx1 * kx;
    *y0 = ly0 * ky;
    return 1;
}

int ui_touch_safe_corner(const struct RdOverlayCtx *ctx, float margin, float *x, float *y)
{
    IcoTouchLayout l;

    if (!ctx || !s_layoutSource || !s_layoutSource(&l) || l.outW == 0 || l.outH == 0 ||
        ctx->outW == 0 || ctx->outH == 0) {
        return 0;
    }
    const float kx = (float)ctx->outW / (float)l.outW;
    const float ky = (float)ctx->outH / (float)l.outH;
    float lx, ly;

    ico_touch_fps_corner(&l, margin / kx, margin / ky, &lx, &ly);
    *x = lx * kx;
    *y = ly * ky;
    return 1;
}

#else

void ui_touch_draw_overlay(const struct RdOverlayCtx *ctx)
{
    (void)ctx;
}

int ui_touch_top_gap(const struct RdOverlayCtx *ctx, float margin, float bandH, float natW,
                     float minW, float *x0, float *x1, float *y0)
{
    (void)ctx;
    (void)margin;
    (void)bandH;
    (void)natW;
    (void)minW;
    (void)x0;
    (void)x1;
    (void)y0;
    return 0;
}

int ui_touch_safe_corner(const struct RdOverlayCtx *ctx, float margin, float *x, float *y)
{
    (void)ctx;
    (void)margin;
    (void)x;
    (void)y;
    return 0;
}

#endif

#ifdef ICO_RD
/* The touch buttons are the screen's own PS2 buttons: the full-pull
   pictures (pad_glyphs_set_source_override, set once a frame by
   settings_pads.c for the prompts and photo mode) are cleared for their
   draw and put back after it, so a button keeps its set's piece. */
static void artOverridesHold(unsigned char held[PAD_GLYPHS_PIECES])
{
    for (int g = 0; g < PAD_GLYPHS_PIECES; g++) {
        held[g] = (unsigned char)pad_glyphs_source_override(g);
        if (held[g] != PAD_GLYPHS_SRC_NONE) {
            pad_glyphs_set_source_override(g, PAD_GLYPHS_SRC_NONE);
        }
    }
}

static void artOverridesBack(const unsigned char held[PAD_GLYPHS_PIECES])
{
    for (int g = 0; g < PAD_GLYPHS_PIECES; g++) {
        if (held[g] != PAD_GLYPHS_SRC_NONE) {
            pad_glyphs_set_source_override(g, held[g]);
        }
    }
}

/* The disc's pictures for the touch buttons kept through loads.  The
   game's sheet holding them (lt_ext_glyph_texture's slot) is in its slot
   only between loads; when sheetLoaded finds it there and its rd texture
   is not the one last looked at (the first sight, a reload, a texture
   pack's picture arriving), each picture's texel rectangle is read from
   the texture's CPU copy (rd_texture_texels) and, when it differs from the
   copy held, the copy is replaced and handed to pad_glyphs_disc_store,
   whose atlas the buttons are drawn from from then on.  The copy is of one
   disc (dropped when the running disc changes) and of the game's own
   texels: a texture pack's picture of the sheet has no CPU copy, so its
   pictures are drawn from the slot while it is loaded and the words stand
   in during loads, as before (a copy of the game's picture would show
   another picture than the pack's); while the pack option is on such a
   sheet is not copied again at its reloads (until the pack's picture
   arrives the slot holds the game's).  Logged when a copy is made or
   dropped, never per draw.

   Between starts the copy is kept in a file (touch_disc_cache.h; the code
   at this file's end): read at the first draw of a start, or of another
   disc, so the buttons have their pictures before the game first loads the
   sheet, and written each time the copy held changes.  What the file gave
   is a copy like any other: the sheet's texels are compared with it when
   the sheet loads, and replace it when they differ. */
#define DISC_NAME UI_TOUCH_DISC_NAME
#define DISC_MAX_SIDE                                                                              \
    UI_TOUCH_DISC_MAX_SIDE /* a picture's rectangle larger than this is no button's */
_Static_assert(PAD_GLYPHS_DISC == UI_TOUCH_DISC_PICTURES,
               "the kept file holds the copy's pictures");

static int discCacheLoad(const IcoRegionInfo *ri, int pack);
static void discCacheWrite(const IcoRegionInfo *ri, int pack, int held);

static struct {
    const IcoRegionInfo *region;  /* the disc the copy is of */
    uint8_t *px[PAD_GLYPHS_DISC]; /* each picture's texels (NULL: none) */
    int uv[PAD_GLYPHS_DISC][4];   /* its rectangle on the sheet */
    char sheet[PAD_GLYPHS_DISC][DISC_NAME];
    char packSheet[PAD_GLYPHS_DISC][DISC_NAME]; /* seen as a pack's picture */
    unsigned fromTex[PAD_GLYPHS_DISC];          /* the rd texture last looked at */
    int src;                                    /* the held texels' rd.h RdTexSrc */
    unsigned zones;                             /* discNote */
    unsigned tex[ICO_TOUCH_BUTTONS];
} s_dc;

static void discForget(int g)
{
    free(s_dc.px[g]);
    s_dc.px[g] = NULL;
    memset(s_dc.uv[g], 0, sizeof(s_dc.uv[g]));
    s_dc.sheet[g][0] = '\0';
}

static void discNote(int zone, unsigned tex)
{
    if (zone == 0) {
        s_dc.zones = 0;
    }
    s_dc.tex[zone] = tex;
    s_dc.zones |= tex ? 1u << zone : 0u;
}

unsigned ui__touch_disc_zones(void)
{
    return s_dc.zones;
}

unsigned ui__touch_disc_tex(int zone)
{
    return zone >= 0 && zone < ICO_TOUCH_BUTTONS ? s_dc.tex[zone] : 0u;
}

/* the held pictures to pad_glyphs_disc_store; the count held */
static int discStore(void)
{
    const uint8_t *px[PAD_GLYPHS_DISC];
    int w[PAD_GLYPHS_DISC], h[PAD_GLYPHS_DISC];
    for (int g = 0; g < PAD_GLYPHS_DISC; g++) {
        px[g] = s_dc.px[g];
        w[g] = s_dc.px[g] ? s_dc.uv[g][2] : 0;
        h[g] = s_dc.px[g] ? s_dc.uv[g][3] : 0;
    }
    const int n = pad_glyphs_disc_store(px, w, h, s_dc.src);
    return n > 0 ? n : 0;
}

static void discCopyRefresh(void)
{
    const IcoRegionInfo *ri = ico_region_cur();
    const RdSettings *st = rd_get_settings();
    const int pack = st && st->texturePack;
    char names[96], packName[DISC_NAME];
    size_t at = 0;
    int copied = 0, dropped = 0, packed = 0, loaded = 0, other = 0;

    names[0] = '\0';
    if (ri != s_dc.region) {
        for (int g = 0; g < PAD_GLYPHS_DISC; g++) {
            other += s_dc.px[g] != NULL;
            discForget(g);
            s_dc.fromTex[g] = 0;
            s_dc.packSheet[g][0] = '\0';
        }
        s_dc.region = ri;
        /* this start's first draw (or another disc's): the copy an earlier
           start kept */
        loaded = discCacheLoad(ri, pack);
    }
    for (int g = 0; g < PAD_GLYPHS_DISC; g++) {
        int uv[4];
        const int no = lt_ext_glyph_texture(g);
        if (!pack) {
            s_dc.packSheet[g][0] = '\0'; /* the pack is off: its sheets are the game's again */
        }
        if (no < 0 || lt_ext_glyph_source(g, uv) < 0 || uv[0] < 0 || uv[1] < 0 || uv[2] <= 0 ||
            uv[3] <= 0 || uv[2] > DISC_MAX_SIDE || uv[3] > DISC_MAX_SIDE || !sheetLoaded(g, no)) {
            continue;
        }
        const unsigned id = tex_HostTextureId(no);
        const char *name = tex_GetTextureName(no);
        if (id == 0 || id == s_dc.fromTex[g] || !name ||
            (pack && strncmp(s_dc.packSheet[g], name, DISC_NAME - 1) == 0)) {
            continue;
        }
        const size_t n = (size_t)uv[2] * (size_t)uv[3] * 4;
        uint8_t *px = malloc(n);
        RdTexSrc src = RD_TEXSRC_RGBA32;
        const int r = px ? rd_texture_texels((RdTex){id}, (uint32_t)uv[0], (uint32_t)uv[1],
                                             (uint32_t)uv[2], (uint32_t)uv[3], px, &src)
                         : 0;
        if (r == 0) {
            free(px); /* its decode is still queued (or no memory): the next draw */
            continue;
        }
        s_dc.fromTex[g] = id;
        if (r < 0) {
            /* a texture pack's picture of the sheet: drawn from the slot */
            free(px);
            dropped += s_dc.px[g] != NULL;
            discForget(g);
            if (strncmp(s_dc.packSheet[g], name, DISC_NAME - 1) != 0) {
                snprintf(s_dc.packSheet[g], DISC_NAME, "%s", name);
                snprintf(packName, sizeof(packName), "%s", name);
                packed++;
            }
            continue;
        }
        if (s_dc.px[g] && (int)src == s_dc.src && memcmp(s_dc.uv[g], uv, sizeof(uv)) == 0 &&
            memcmp(s_dc.px[g], px, n) == 0) {
            free(px); /* the same pictures: the sheet loaded again */
            continue;
        }
        if ((int)src != s_dc.src) {
            /* one atlas samples as one source format: the pictures of
               another kept apart from it go */
            for (int k = 0; k < PAD_GLYPHS_DISC; k++) {
                dropped += k != g && s_dc.px[k] != NULL;
                discForget(k);
            }
            s_dc.src = (int)src;
        }
        discForget(g);
        s_dc.px[g] = px;
        memcpy(s_dc.uv[g], uv, sizeof(uv));
        snprintf(s_dc.sheet[g], DISC_NAME, "%s", name);
        copied++;
        if (!strstr(names, name) && at + strlen(name) + 3 < sizeof(names)) {
            at += (size_t)snprintf(names + at, sizeof(names) - at, "%s%s", at ? ", " : "", name);
        }
    }
    if (packed) {
        fprintf(stderr,
                "ui: touch controls: %d button pictures are a texture pack's picture (sheet "
                "\"%s\"): drawn while it is loaded, the buttons' words during loads (no copy is "
                "kept of a pack's picture)\n",
                packed, packName);
    }
    if (!copied && !dropped && !loaded && !other) {
        return;
    }
    const int held = discStore();
    /* the copy held changed (not: another disc's given up, or the file's
       own just read): kept for the next start, after this line */
    const int keep = copied || dropped;
    dropped += loaded ? 0 : other; /* another disc's given up, none kept of this one */
    if (copied) {
        fprintf(stderr,
                "ui: touch controls: %d button pictures copied from the game's sheet (%s), %d "
                "held: the buttons keep them through loads\n",
                copied, names, held);
    } else if (dropped) {
        fprintf(stderr, "ui: touch controls: %d button pictures dropped from the copy, %d held\n",
                dropped, held);
    }
    if (keep) {
        discCacheWrite(ri, pack, held);
    }
}

/* ---- the copy kept between starts (touch_disc_cache.h)

   s_dk.dir is the user folder (ui_touch_set_disc_cache_dir: the window
   host on the systems with touch controls; "" elsewhere and in the tests
   that name none: no file read or written).  Both run inside the overlay's
   draw: the read once a start (one small local file, 25 to 29 KB for the
   discs' eight pictures, its time in the line), the write when the copy
   changed (the first start, a sheet whose pictures changed), buffered and
   moved over the old file with no sync of its bytes or its folder: a file
   cut short by a power loss fails its hash at the next start and is
   written again. */
static struct {
    char dir[1024];
    unsigned reads, writes, refused; /* the tests */
} s_dk;

void ui_touch_set_disc_cache_dir(const char *dir)
{
    snprintf(s_dk.dir, sizeof(s_dk.dir), "%s", dir ? dir : "");
    /* the next draw is a start's first: what is held given up, the file read */
    s_dc.region = NULL;
}

void ui__touch_disc_cache_counts(unsigned *reads, unsigned *writes, unsigned *refused)
{
    if (reads) {
        *reads = s_dk.reads;
    }
    if (writes) {
        *writes = s_dk.writes;
    }
    if (refused) {
        *refused = s_dk.refused;
    }
}

/* the file of disc ri's copy into s_dc; the pictures it gave */
static int discCacheLoad(const IcoRegionInfo *ri, int pack)
{
    char path[sizeof(s_dk.dir) + 64], why[200];
    int rows[PAD_GLYPHS_DISC][4];
    UiTouchDiscCache c;
    int held = 0;

    if (!ri || !ri->disc_id ||
        ui_touch_disc_cache_path(path, sizeof(path), s_dk.dir, ri->disc_id) != 0) {
        return 0;
    }
    const double t0 = ico_thread_now_ms();
    FILE *f = ico_fopen(path, "rb");
    if (!f) {
        fprintf(stderr,
                "ui: touch controls: no button pictures kept from an earlier start (%s): the "
                "buttons' words until the game loads its sheet\n",
                path);
        return 0;
    }
    uint8_t *buf = malloc(UI_TOUCH_DISC_CACHE_MAX + 1u);
    const size_t n = buf ? fread(buf, 1, UI_TOUCH_DISC_CACHE_MAX + 1u, f) : 0;
    fclose(f);
    s_dk.reads++;
    memset(rows, 0, sizeof(rows));
    for (int g = 0; g < PAD_GLYPHS_DISC; g++) {
        if (lt_ext_glyph_source(g, rows[g]) < 0) {
            memset(rows[g], 0, sizeof(rows[g]));
        }
    }
    int ok = buf != NULL;
    snprintf(why, sizeof(why), "no memory");
    if (ok) {
        ok = ui_touch_disc_cache_decode(buf, n, ri->disc_id, pack, (const int (*)[4])rows, &c,
                                        &held, why, sizeof(why)) == 0;
    }
    for (int g = 0; ok && g < PAD_GLYPHS_DISC; g++) {
        if (!c.px[g]) {
            continue;
        }
        const size_t bytes = (size_t)c.uv[g][2] * (size_t)c.uv[g][3] * 4;
        s_dc.px[g] = malloc(bytes);
        if (!s_dc.px[g]) {
            ok = 0;
            snprintf(why, sizeof(why), "no memory");
            break;
        }
        memcpy(s_dc.px[g], c.px[g], bytes);
        memcpy(s_dc.uv[g], c.uv[g], sizeof(s_dc.uv[g]));
        snprintf(s_dc.sheet[g], DISC_NAME, "%s", c.sheet[g]);
    }
    free(buf);
    if (!ok) {
        for (int g = 0; g < PAD_GLYPHS_DISC; g++) {
            discForget(g);
        }
        s_dk.refused++;
        fprintf(stderr,
                "ui: touch controls: the button pictures kept from an earlier start were not "
                "used (%s: %s): the buttons' words until the game loads its sheet, the file "
                "written again then\n",
                path, why);
        return 0;
    }
    s_dc.src = c.src;
    fprintf(stderr,
            "ui: touch controls: %d button pictures from the file an earlier start kept (%s, "
            "%zu bytes, %.1f ms): the buttons show them from this first draw\n",
            held, path, n, ico_thread_now_ms() - t0);
    return held;
}

/* the copy held (held pictures) to disc ri's file */
static void discCacheWrite(const IcoRegionInfo *ri, int pack, int held)
{
    char path[sizeof(s_dk.dir) + 64], tmp[sizeof(s_dk.dir) + 72], dir[sizeof(s_dk.dir) + 8];
    UiTouchDiscCache c;
    size_t n = 0;

    if (!ri || !ri->disc_id ||
        ui_touch_disc_cache_path(path, sizeof(path), s_dk.dir, ri->disc_id) != 0) {
        return;
    }
    const double t0 = ico_thread_now_ms();
    memset(&c, 0, sizeof(c));
    c.pack = pack;
    c.src = s_dc.src;
    for (int g = 0; g < PAD_GLYPHS_DISC; g++) {
        if (s_dc.px[g]) {
            c.px[g] = s_dc.px[g];
            memcpy(c.uv[g], s_dc.uv[g], sizeof(c.uv[g]));
            snprintf(c.sheet[g], DISC_NAME, "%s", s_dc.sheet[g]);
        }
    }
    uint8_t *file = ui_touch_disc_cache_encode(&c, ri->disc_id, &n);
    int ok = file != NULL;
    if (ok) {
        /* the folder is the application icon's: there on every start but
           one whose icon could not be written */
        snprintf(dir, sizeof(dir), "%s/icon", s_dk.dir);
        (void)ico_mkdir(dir);
        snprintf(tmp, sizeof(tmp), "%s.tmp", path);
        FILE *f = ico_fopen(tmp, "wb");
        ok = f != NULL;
        if (f) {
            ok = fwrite(file, 1, n, f) == n;
            ok = fclose(f) == 0 && ok;
#ifdef _WIN32
            ok = ok && ico_rename_replace(tmp, path) == 0;
#else
            /* rename(2), not ico_rename_replace: that one syncs the folder */
            ok = ok && rename(tmp, path) == 0;
#endif
            if (!ok) {
                (void)ico_remove(tmp);
            }
        }
    }
    free(file);
    if (ok) {
        s_dk.writes++;
        fprintf(stderr,
                "ui: touch controls: %d button pictures kept for the next start (%s, %zu bytes, "
                "%.1f ms)\n",
                held, path, n, ico_thread_now_ms() - t0);
    } else {
        fprintf(stderr,
                "ui: touch controls: the button pictures could not be kept for the next start "
                "(%s): the buttons' words at its start until the game loads its sheet\n",
                path);
    }
}
#else
void ui_touch_set_disc_cache_dir(const char *dir)
{
    (void)dir;
}
#endif
