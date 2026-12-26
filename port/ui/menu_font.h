/*
 * port/ui/menu_font.h
 *
 * The menus' text in the look of the game's menu sheets.  Every word a
 * menu shows, the game's own (the rows of the menu text table, menu_text.h)
 * and the port's (its layout rows, popups and the photo panel), is Arimo
 * rasterised on the sheets' own texel grid and drawn with rd's sheet
 * shader (rd.h rd_create_texture_sheet: a solid dark-grey outline round
 * the letters that fades out quickly, picked in v0.11.1 to match the
 * lettering at the foot of the title screen; the antialiasing quantised to
 * a few levels against a fixed Bayer threshold, only the outline's faint
 * fringe dithered), so it reads like the game's lettering in every preset
 * and scale.
 *
 * The recipe.  A sheet texel is one x unit wide and one field line (two y
 * units) tall (font.h's grid); the menu rows' em is 13.5 texels, 27 y units
 * (UI_MENU_TEXT_SIZE).  A text of em `size` y units is rasterised with
 * stb's vertical scale for an em of size / 2 texel rows and a horizontal
 * scale 2 * UI_X_PER_Y * UI_SHEET_WIDTH times that (font.c
 * ui__sheet_raster_line; the sheets' lettering is 0.8 as wide as the
 * typeface, ui_internal.h), made a little heavier (UI_MENU_BOLD_X / Y).
 * The strip is rasterised at s strip texels a sheet texel, s the scene's
 * scale (or the output's on the presentation overlay), 1 to
 * ICO_SHEET_SCALE_MAX, so the letters are as crisp as the picture; the
 * layout is in sheet texels at every scale (menu_font.c mfScale).
 *
 * Strips.  A drawn text is one coverage strip in a cache of pages of one
 * scale each (1024 x 1024 at 1x, larger above it: menu_font.c MF_PAGE;
 * four per style, four styles), shelf
 * packed with each strip's corner on a multiple of 4 texels (the dither
 * cell) and 7 texels across, 5 down, between strips (the rim's reach and
 * the bilinear texel, so no strip's rim reaches its neighbour), 8 from the
 * page's top left: a page holds 36 rows of 20-texel menu items, a
 * page set per style (the light ink's rim, a faint rim, the plain inks,
 * the start-up screen's white lettering); a
 * set whose pages are full drops its page drawn least recently once no
 * frame of the last EVICT_FRAMES can still name it.  A game row's strip is
 * its item's rectangle (it->w x it->h texels) with the item's words where
 * the sheet has its lettering (the language's em, width and anchor with
 * it->align, the first line's capital middle it->y[lang], the line pitch);
 * drawn with the sprite's own box and texel rectangle relative to the item's, it lands
 * where the sheet's texels would have, insets and half-texel offsets
 * included.  A port text's strip is its measured lines plus a margin for
 * the rim, its anchor snapped to whole texels.
 *
 * Inks (menu_text.h UiMenuTextInk).  UI_INK_LIGHT: the rim on, its level
 * and the fill's per language (ui_menu_sheet_ink, the table kSheetInk in
 * menu_font.c); a language change restyles the pages, nothing is
 * rasterised again.  UI_INK_DARK, PLAIN and GREY: no rim, a white fill,
 * the colour from the vertex colour (DARK black and never in the glow,
 * GREY 151 / 255 of the row colour).
 */
#ifndef PORT_UI_MENU_FONT_H
#define PORT_UI_MENU_FONT_H

#include <stdint.h>

#include "font.h"
#include "menu_text.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The margin round a port text's ink, texels: the rim's tables' reach
   (rd's ICO_SHEET_RX and ICO_SHEET_RY) plus one (once the scaled rim's
   bilinear read; kept, the strips' layout derives from it). */
#define UI_MENU_RIM_X 7
#define UI_MENU_RIM_Y 5
/* A faint rim's weight, 64ths of the full one (rd.h RdSheetStyle
   rimWeight): the 31 faint words' halo is 0.44 of their fill on the sheets
   (mostly English, menu_PAL_03), the strips' at 16 / 64 too (ctest
   menu_look, ICO_MENU_LOOK_RIM=1, measured on the v0.10 halo; kept with
   the v0.11.1 outline). */
#define UI_MENU_FAINT_WEIGHT 16

/* A sheet style, rd.h RdSheetStyle's fields (rd.h is not included here:
   the headless build has no rd). */
typedef struct UiSheetInk {
    uint8_t rimOn, rimLevel, fillLevel, dither, rimWeight;
} UiSheetInk;

/* The light ink's style for sheet language lang (strings.h: a European
   language's UiLang, UI_SHEET_JA, UI_SHEET_KO or UI_SHEET_ZH; out of range: English): kSheetInk,
   menu_font.c, the one place the levels live. */
const UiSheetInk *ui_menu_sheet_ink(int lang);

/* The rim a game row's words have on its sheet (UiMenuTextItem.rim, per
   language): none, a faint rim (UI_MENU_FAINT_WEIGHT 64ths of the full
   one) or the full rim.  The port's own text has the full one, except on
   the start-up screen: UI_RIM_WHITE (with UI_INK_LIGHT) letters it in white
   with a white band (the menus' band geometry and dither, its level and the
   letters' both UI_MENU_WHITE_LEVEL, its strength UI_MENU_WHITE_WEIGHT),
   pages of its own, the same in every language (no game row has it). */
enum { UI_RIM_NONE = 0, UI_RIM_FAINT = 1, UI_RIM_FULL = 2, UI_RIM_WHITE = 3 };

/* the white lettering's band and letters, grey 0..255 */
#define UI_MENU_WHITE_LEVEL 255
/* the white band's strength, 64ths (rd.h RdSheetStyle rimWeight): the faint
   halo's; at full strength (0) a white band fills the letters' counters and
   the line reads as a bar (menu_font.c kWhiteInk) */
#define UI_MENU_WHITE_WEIGHT UI_MENU_FAINT_WEIGHT

/* The style an item's words are drawn in: ink (UiMenuTextInk), rim
   (UI_RIM_*), lang (UiLang): the light ink's with its full or faint rim,
   or without one (the plain style: no rim, a white fill; the dark, plain
   and grey inks, and light words the sheet sets without a halo). */
const UiSheetInk *ui_menu_item_ink(int ink, int rim, int lang);

/* the widest line of utf8 at em size (y units), in x units; and the line
   metrics in y units (ascent and descent positive, the capitals' height),
   as the strips lay text out */
float ui_measure_menu_text(float size, const char *utf8);
void ui_menu_font_metrics(float size, float *ascent, float *descent, float *capHeight);
/* Where the lettering of utf8 (lines parted by '\n') stands when it is drawn
   at em size with flags' vertical alignment (font.h UI_VALIGN_*): the top
   of the first line's capitals and the bottom of the last line's
   descenders, y units under the anchor (above it: negative), as the strips
   lay the lines out (the rim reaches UI_MENU_RIM_Y field lines further).
   Returns the line count, 0 for no text. */
int ui_menu_text_span(float size, const char *utf8, unsigned flags, float *capTop, float *bottom);

/* utf8 at (x, y) on the grid, em size (y units), in ink (UiMenuTextInk),
   colour rgba (GS, 0x80 = 1.0), the flags font.h's (alignment, vertical
   alignment, UI_ADDITIVE, UI_KEEP_STATE), the quad mapped through xf (NULL:
   identity).  Into the current rd list (the scene), keyed as font.c keys
   text (ui_set_draw_key), or, between ui_begin_overlay and ui_end_overlay, on
   the output.  The strip is rasterised at the scene's scale (the output's
   between ui_begin_overlay and ui_end_overlay; menu_font.c mfScale), so the
   letters are crisp at every resolution while the quad and the look stay
   the 1x strip's.  Without ICO_RD nothing is drawn.
   A text whose numbers change while it shows (a frame number, a clock, a
   progress count) is given UI_COUNTER: the same picture, put together from
   kept pieces, so that once its digits have been seen no draw makes a strip
   or writes to a page (menu_font.c counterPieces); without a digit, or in
   more than one line, it is drawn as any other text. */
void ui_draw_menu_text(float x, float y, float size, const uint8_t rgba[4], const char *utf8,
                       unsigned flags, int ink, const UiXform *xf);
/* ui_draw_menu_text with the light ink's rim rim (UI_RIM_*) instead of the
   full one: a port row lettered as a game row beside it is (layout_ext.h
   lt_ext_set_rim_of), the same pages and levels as that row's words */
void ui_draw_menu_text_rim(float x, float y, float size, const uint8_t rgba[4], const char *utf8,
                           unsigned flags, int ink, const UiXform *xf, int rim);

/* The port's rows on the title screen (layout_ext.c lt_ext_set_title_sheet):
   on != 0 measures and draws the text after it in the Japanese title
   sheet's geometry (UI_SHEET_JA_TITLE: the title's words are spaced apart
   more than the other sheets'), 0 in the other screens' (UI_SHEET_JA);
   the European, Korean and Asian sheets have one.  Returns the previous setting. */
int ui_menu_text_set_title(int on);

/* A game row's words where its sprite would be: it the row's item, lang
   its sheet language (ui_sheet_language): the ink's (kSheetInk[lang], as
   the port's rows over that sheet) and the item's geometry column (one of
   the European disc's UiLangs; any other value, UI_SHEET_JA, UI_SHEET_KO,
   UI_SHEET_ZH, takes the English column, which another disc's item holds
   in all five: menu_text.h ui_menu_text_item_of), box and uv the sprite's rectangle (x, y, w, h:
   1/16 pixel and 1/16 field line from the screen centre) and texel
   rectangle (1/16 texel) as the caller hands them to
   gif_SpriteSensitiveOffset, rgba the sprite colour.  glow != 0: the glow
   sprite (lt_glow_sprite: the stretched box, the packet's additive blend).
   The state is the packet's (UI_KEEP_STATE); the caller sets the draw key. */
void ui_menu_word_draw(const UiMenuTextItem *it, int lang, const int box[4], const int uv[4],
                       const unsigned char rgba[4], int glow);

/* ------------------------------------------------------ introspection (tests) */
typedef struct UiMenuStrip {
    int cls;                /* 0 the light ink's pages, 1 its faint-rim pages, 2 the plain ones,
                               3 the white lettering's (UI_RIM_WHITE) */
    int page, x, y, w, h;   /* where the strip is, the page's texels */
    int scale;              /* the page's texels a sheet texel (the scene's or the
                               output's scale; w / scale the sheet texels across) */
    uint32_t tex;           /* the page's rd texture (0 until drawn) */
    float anchorX, anchorY; /* a port text's anchor as drawn (snapped to whole
                               texels), a game row's sprite box corner; grid */
} UiMenuStrip;

/* the strip the last draw used; 0 when nothing was drawn yet */
int ui_menu_font_last_strip(UiMenuStrip *out);
/* whether tex is one of the pages' textures */
int ui_menu_font_is_page(uint32_t tex);
/* the page set tex is a page of (UiMenuStrip.cls: 0 light, 1 faint rim,
   2 plain, 3 white), -1 when it is none */
int ui_menu_font_page_class(uint32_t tex);
/* a page's coverage (w x h bytes), NULL when it does not exist */
const uint8_t *ui_menu_font_page(int cls, int page, int *w, int *h);
/* the strips cached now */
int ui_menu_font_strip_count(void);
/* the words drawn with the plain font because no page had room, and the
   shelves emptied for new words (a band of a page whose strips no frame
   still draws), since the start; 0 without rd */
int ui_menu_font_fallbacks(void);
int ui_menu_font_shelf_reclaims(void);
/* the strips written into a page that had its texture (each an upload of
   the page's changed rectangle), since the start; 0 without rd */
int ui_menu_font_uploads(void);
/* called often with a monotonic clock (ui_fps_tick); every 10 s in which
   such a write was made one line: "ui: menu text: N new strips in 10.0 s, U
   written to the text pages (K KB); the most by "Frame # / #": n".  Only
   the words of a counter (font.h UI_COUNTER) are printed, never another
   text's */
void ui_menu_font_log_tick(uint64_t nowNs);
/* the white lettering's pages in use now (UI_RIM_WHITE: the start-up
   screen's); they are freed by the first draw of another style once no
   frame can still name them; 0 without rd */
int ui_menu_font_white_pages(void);

#ifdef __cplusplus
}
#endif

#endif /* PORT_UI_MENU_FONT_H */
