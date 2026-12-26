/*
 * port/ui/ui_internal.h
 *
 * font.c's and menu_font.c's internals (the record and sync hooks, the
 * sheet text, the overlay sink), shared with ui_host.c and the tests.
 */
#ifndef PORT_UI_INTERNAL_H
#define PORT_UI_INTERNAL_H

#include <stddef.h>
#include <stdint.h>

#ifdef ICO_RD
#include "rd.h"
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* Called before every rd recording font.c makes.  The game build sets it to
   GifPacket.c's gif_HostFlush (ui_host.c): the register decoder emits what
   it still holds into the current list and forgets the state it emitted,
   so its next primitive re-sends PRIM, TEX0 and the rest after the text's
   own rd_texture and rd_abe (the pattern DisplayFont.c's host path uses). */
void ui__set_record_hook(void (*fn)(void));
/* runs the record hook now (a caller about to switch rd lists flushes the
   decoder into the list it was recording first) */
void ui__run_record_hook(void);
/* while > 0, font.c does not run the record hook (the caller ran it) */
void ui__suppress_record_hook(int delta);
/* Called before text is laid out for the game: the game build syncs the GS
   frame (ScreenWidth, center_X...), the language and the scale from the game
   and rd (ui_host.c). */
void ui__set_sync_hook(void (*fn)(void));
void ui__sync(void);

/* Tests: the pixel sizes of the Arimo size sets alive now (up to cap
   written), returns their count; whether a draw has had to reuse the
   nearest size (every slot drawn within the last frames). */
int ui__font_size_sets(int *px, int cap);
int ui__font_reused_nearest(void);

/* Sheet text, font.c's half of menu_font.c.  The
   menus' words are rasterised on the sheets' own texel grid: a texel
   column is an x unit, a texel row a field line (two y units), so an em of
   size y units is size / 2 rows and stb's horizontal scale is the
   vertical one times 2 * UI_X_PER_Y (the typeface's own proportions on the
   4:3 screen) times UI_SHEET_WIDTH (the sheets' lettering, below) times
   the caller's wx.  Coverage 0..255, stb's bitmap as it is (rd.h
   rd_create_texture_sheet).
   ui__sheet_v_metrics   ascent, descent (positive), line step and capital
                       height of an em of emRows rows, in rows
   ui__sheet_line_width  the advance width of len bytes of utf8 (one line, no
                       '\n'), kerning included, in texel columns, the
                       horizontal scale times wx (1: the menus' width),
                       track texels more between letters
   ui__sheet_raster_line those bytes rasterised into cov (w x h, rows stride
                       bytes apart), the pen at (penX, baseY) in texels,
                       fractional: each glyph at its fractional pen
                       (stbtt_MakeGlyphBitmapSubpixel), overlaps keeping
                       the larger coverage, clipped to the strip; with
                       scale s > 1 cov has s x s texels a
                       sheet texel (w, h and stride in them) and the em,
                       the pen, the baseline and track stay in sheet
                       texels, so the letters are the same, s times finer
   ui__sheet_line_glyphs  ui__sheet_raster_line for glyphs from .. to - 1 of
                       the line alone (cov NULL: none), each where the
                       whole line has it, to the bit; the first max glyphs
                       into out (or NULL).  Returns the line's glyph count
   ui__text_key         font.c's draw key of a string (font.h ui_set_draw_key)
   ui__draw_tex_quads    n textured sprites (grid rectangles, texel UVs) of
                       texture tex, drawn as font.c draws text: into the
                       current rd list at the layout's Z with its state
                       (flags: blend, UI_KEEP_STATE), or in overlay mode on
                       the output, magnified and continuous
   ui__draw_tex_slices   one quad cut into columns that lie in several places
                       of texture tex: whole is the quad as
                       ui__draw_tex_quads takes it, slice i its columns
                       c0 .. c1 (texels from its left edge; 0 and the
                       quad's width the edges), column c0 at texel (u, v)
                       of tex.  The slices meet on a sixteenth of a pixel
                       and each pixel reads the texels the whole quad's
                       would
   ui__set_menu_font_hooks  what ui_font_shutdown and ui_font_forget_textures
                       also run for menu_font.c's pages (menu_font.c sets
                       them when it makes its first page; font.c is built
                       without it in several tests and tools) */
void ui__sheet_v_metrics(float emRows, float *ascent, float *descent, float *lineStep, float *cap);
float ui__sheet_line_width(float emRows, float wx, float track, const char *utf8, size_t len);
void ui__sheet_raster_line(uint8_t *cov, int w, int h, int stride, float emRows, float wx,
                           float track, float penX, float baseY, const char *utf8, size_t len,
                           int scale);

/* a glyph of a line: its code point, its first byte, its pen and advance
   and its ink's columns [x0, x1), strip texels (the pen as the raster
   has it, to the bit) */
typedef struct UiSheetGlyph {
    uint32_t cp;
    int at;
    float pen, adv;
    int x0, x1;
} UiSheetGlyph;

int ui__sheet_line_glyphs(uint8_t *cov, int w, int h, int stride, float emRows, float wx,
                          float track, float penX, float baseY, const char *utf8, size_t len,
                          int scale, int from, int to, UiSheetGlyph *out, int max);
/* The sheets' lettering is 0.8 as wide as the typeface's proportions on the
   screen.  The units are right: display_texture draws a menu row's box
   texW x units wide (dispW is 0 on the menu rows, or texW) and 2 * texH y
   units tall (dispH = 2 * texH), so a texel is an x unit by a field line
   on the 4:3 screen as the scales above have it.  But the sheets were
   lettered for a texel a pixel of the GS's 512-wide frame (1.25 x units):
   gif_SpriteSensitiveOffset maps the 640-unit grid onto 512 pixels and so
   shows them at 512 / 640 of their width.  ctest menu_look's fit
   (ICO_MENU_LOOK_GEOFIT) found the lettering's width at 0.79 .. 0.87 of
   Arimo's per sheet (menu_PAL_03 / 04 0.79, 02 and the title 0.83, 01
   and scei 0.87), the rest per item (UiMenuTextItem.wx). */
#define UI_SHEET_WIDTH 0.8f
/* Tests: the lettering's width factor (UI_SHEET_WIDTH) set; returns the
   previous one */
float ui__sheet_set_width(float k);
/* The Japanese and Korean glyphs (Noto Sans JP's and KR's) set
   proportionally, as the Japanese and Korean discs' lettering is: gap >= 0
   advances each glyph with an outline by the outline's width plus gap
   texels, its ink at the pen (a space keeps its advance); below 0 (the
   default) every glyph keeps its advance.  Returns the previous gap.
   menu_font.c sets it around the Japanese and Korean sheet languages' text
   (their geometry's gap). */
float ui__sheet_set_kana_gap(float gap);
uint64_t ui__text_key(const char *utf8, unsigned flags, int page);
/* Tests (menu_look): the coverage strip of a menu text item in language lang
   (UiLang), the one ui_menu_word_draw caches, into out (w x h bytes, the
   item's w and h; no ICO_RD needed).  0, or -1 for a size that is not the
   item's. */
struct UiMenuTextItem;
int ui__menu_strip_raster(const struct UiMenuTextItem *it, int lang, uint8_t *out, int w, int h);
/* Tests: the em (texels) the last item strip was lettered at, after the
   fitting (ui__menu_strip_raster, or a strip drawn). */
float ui__menu_strip_em(void);
/* Tests: the lines in which the last item strip's ink crossed the strip's
   edges (a stroke an edge cuts: the rows at the left or right plus the
   columns at the top or bottom), after the fitting; -1 when not measured
   (only a community translation's word that is not the sheet's own is) */
int ui__menu_strip_cut(void);
/* Tests: the last item strip's letters' width against the item's (1, or
   less where a word in another disc's room was set narrower:
   UI_MENU_FIT_NARROW) and the lines it was set in (a word broken in two
   there: one more than its string's). */
float ui__menu_strip_wx(void);
int ui__menu_strip_lines(void);
/* the coverage (0..255) a texel past a strip's edge needs to be a letter's
   stroke the edge cuts (menu_font.c rasterItem's refit); fainter is the
   smoothing's fringe or the weight's */
#define UI_MENU_EDGE_INK 128
/* Tests: a port text's coverage strip at 1x, as ui_draw_menu_text lays it
   out and caches it (em size y units, layout the font.h alignment flags;
   the lines, the rim's margin, the weight): *out malloc'd, *w x *h bytes,
   the caller frees it.  0, or -1 for no text.  No ICO_RD needed. */
int ui__menu_text_raster(const char *utf8, float size, unsigned layout, uint8_t **out, int *w,
                         int *h);
/* Tests: the menus' strips rasterised at scale strip texels a sheet
   texel (1 .. ICO_SHEET_SCALE_MAX) whatever the scene's or the output's
   scale; 0 goes back to those (menu_font.c mfScale) */
void ui__menu_force_scale(int scale);
/* the words of the 10 s line (ui_menu_font_log_tick) for the counts so far
   into out; 0 (and "") when no strip was written into a page */
int ui__menu_font_log_line(double seconds, char *out, size_t size);
/* the pieces of counters (UI_COUNTER) rasterised since the start, whether or
   not a page was written; 0 without rd */
int ui__menu_font_piece_rasters(void);
/* Tests: a counter's pieces found by the low bits of their hashes alone (0:
   every one the same hash; 64 back to all of them); the known ones forgotten */
void ui__menu_font_piece_hash_bits(int bits);
/* The letters' extra weight, texels across and down (menu_font.c embolden):
   the sheets' strokes are heavier than Arimo Regular's at the same size
   (the fill's amount 0.8 of the sheets' without it); ctest menu_look's fit
   over 0 .. 1.2 across and 0 .. 0.6 down put the smallest difference at
   0.3 / 0.3 (0.45 / 0.15 and 0.6 / 0 within 1 %). */
#define UI_MENU_BOLD_X 0.3f
#define UI_MENU_BOLD_Y 0.3f
/* Tests: the letters' extra weight across and down (UI_MENU_BOLD_X / Y) set */
void ui__menu_set_bold(float bx, float by);
/* Which ideograph a character is drawn as: on (the port's language is
   Chinese, settings.c ui_settings_apply_language) draws it from the Chinese
   font (Traditional forms) before the Japanese one, which draws it as
   the Japanese text wants it.  The glyph cache keeps both (font.c glyphIn),
   and ui__font_chinese_first says which is set (menu_font.c's strips). */
void ui__font_prefer_chinese(int on);
int ui__font_chinese_first(void);
/* Tests (menu_look_jpn, its Korean and Asian twins): a Japanese, Korean or Chinese sheet's
   geometry (UI_SHEET_JA, UI_SHEET_JA_TITLE, UI_SHEET_KO or UI_SHEET_ZH) for the port's text (menu_font.c sheetGeo: the em over the one asked for, the
   width over UI_SHEET_WIDTH, the Japanese and Korean glyphs' gap, the weight across
   and down) set and read */
void ui__menu_set_ja_geometry(int sheet, float em, float wx, float gap, float bx, float by);
void ui__menu_ja_geometry(int sheet, float *em, float *wx, float *gap, float *bx, float *by);
void ui__set_menu_font_hooks(void (*shutdown)(void), void (*forget)(void));
/* the same pair for pad_glyphs.c's atlases (the button pictures): run after
   menu_font.c's by ui_font_shutdown and ui_font_forget_textures */
void ui__set_pad_glyph_hooks(void (*shutdown)(void), void (*forget)(void));
/* stb_truetype's scanline rasteriser (font.c compiles it, static) over n
   closed polygons: xy holds counts[0] + .. + counts[n - 1] points (x, y
   pairs) in pixels of cov, y down, each polygon closed from its last point
   to its first.  cov (w x h, rows stride bytes apart) is cleared and gets
   each pixel's coverage 0..255: the absolute value of the polygons' summed
   signed area over the pixel, clamped at 255 (stbtt__rasterize_sorted_edges
   `k = scanline[i] + sum; fabs(k) * 255`), so same-oriented overlaps unite,
   opposite-oriented ones cancel (the non-zero rule for windings of one sign:
   a hole needs the opposite orientation).  The points should lie inside
   [0, w] x [0, h] (pad_glyphs.c clips them first).  0, or -1 for bad
   arguments or no memory. */
int ui__raster_polys(uint8_t *cov, int w, int h, int stride, const float *xy, const int *counts,
                     int n);

#ifdef ICO_RD
/* Tests: in overlay mode (font.h ui_begin_overlay) the prims go to fn
   instead of rd_overlay_prims, so a test can see them outside a present.
   NULL: rd_overlay_prims. */
typedef void (*UiOverlaySink)(RdPrim type, const RdScreenVtx *v, uint32_t n, RdTex tex,
                              RdBlend blend);
void ui__set_overlay_sink(UiOverlaySink fn);

typedef struct UiTexQuad {
    float x0, y0, x1, y1; /* the layout grid (font.h) */
    float u0, v0, u1, v1; /* texels */
} UiTexQuad;
struct UiXform;
void ui__draw_tex_quads(uint32_t tex, const UiTexQuad *q, int n, const uint8_t rgba[4],
                        unsigned flags, const struct UiXform *xf, uint64_t key);

typedef struct UiTexSlice {
    int c0, c1, u, v;
} UiTexSlice;

void ui__draw_tex_slices(uint32_t tex, const UiTexSlice *sl, int n, const UiTexQuad *whole,
                         const uint8_t rgba[4], unsigned flags, const struct UiXform *xf,
                         uint64_t key);
#endif

#ifdef __cplusplus
}
#endif

#endif /* PORT_UI_INTERNAL_H */
