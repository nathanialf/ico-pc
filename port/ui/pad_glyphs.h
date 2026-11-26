/*
 * port/ui/pad_glyphs.h
 *
 * The button pictures of other controllers (issue 187): the contributed
 * SVG files (port/assets/buttons/<set>/<button>.svg, CREDIT.txt) embedded
 * at build time (pad_glyphs.cmake), parsed once by a small reader of exactly
 * what those files use, rasterised at run time at the size they are drawn
 * with stb_truetype's rasteriser (font.c ui__raster_polys), and cached as
 * one RGBA atlas of a set's pictures per height (the eight buttons, and
 * L3 and R3 where the set has them).  docs/port/UI.md
 * "Button pictures".
 *
 * Threading: every call on the thread that draws the menus (the one that
 * records rd lists, as font.c's), except the CPU-only entries at the end,
 * which touch no texture.  The first call of any of them reads the 28 files
 * and writes the start-up line.
 */
#ifndef PORT_UI_PAD_GLYPHS_H
#define PORT_UI_PAD_GLYPHS_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The picture sets.  PlayStation is the disc's own pictures (nothing of
   this module draws it); the others are the contributed files. */
typedef enum IcoPadGlyphStyle {
    ICO_PAD_GLYPHS_PLAYSTATION = 0,
    ICO_PAD_GLYPHS_XBOX,
    ICO_PAD_GLYPHS_NINTENDO,
    ICO_PAD_GLYPHS_WII_CLASSIC,
    ICO_PAD_GLYPHS_COUNT
} IcoPadGlyphStyle;

/* The pictured buttons, by the PlayStation 2 button whose place each takes:
   0 .. 7 the same numbers as layout_ext.h's LtExtGlyph LT_GLYPH_CROSS ..
   LT_GLYPH_R2, which every set has (PAD_GLYPHS_REQUIRED: a set is complete
   with these); then the stick presses PAD_GLYPHS_L3 (8) and PAD_GLYPHS_R3
   (9), which a set may lack (the Wii Classic Controller has no stick
   buttons): a caller asks pad_glyphs_has and shows the button's word
   without one.  8 and 9 are not LtExtGlyph's numbers (LT_GLYPH_LEFT /
   RIGHT, the menu arrows, have no picture here): layout_ext.c maps only the
   required eight.  The art is mapped by position: nintendo/cross.svg is the
   B letter (the south button), xbox/cross.svg the A, xbox/l3.svg the LS. */
#define PAD_GLYPHS_REQUIRED 8
#define PAD_GLYPHS_L3 8
#define PAD_GLYPHS_R3 9
#define PAD_GLYPHS_PIECES 10

/* Reads and checks the 28 files once and logs which sets are complete and
   which have the stick presses (also done by the first call of anything
   below). */
void pad_glyphs_init(void);

/* 1 when the set's eight required pictures parsed (PlayStation: always 1,
   the disc's own); 0 otherwise and for a style out of range.  A set that is
   not complete can never be the style in force (pad_glyphs_set_style); the
   stick presses are not needed for it. */
int pad_glyphs_set_complete(int style);

/* 1 when the style in force is active (pad_glyphs_active) and has a valid
   picture for glyph (0 .. PAD_GLYPHS_PIECES - 1): the eight buttons always,
   L3 and R3 only in a set that ships them (Xbox, Nintendo); 0 otherwise
   (PlayStation, the Wii Classic Controller's stick presses): the caller
   then shows the disc's picture or the word as before. */
int pad_glyphs_has(int glyph);

/* The style in force.  The caller (the Button pictures setting) resolves
   Auto and sets the result; a style out of range or a set that is not
   complete sets PlayStation instead (one log line per refused style).
   pad_glyphs_style returns the style in force; pad_glyphs_active is 1 when
   it is not PlayStation and its set is complete (checked again at each
   call: a set a test made incomplete stops drawing at once). */
void pad_glyphs_set_style(int style);
int pad_glyphs_style(void);
int pad_glyphs_active(void);

/* "PlayStation", "Xbox", "Nintendo", "Wii Classic Controller" (log lines);
   "?" out of range */
const char *pad_glyphs_style_name(int style);

/* A piece is drawn by its INK, not its viewBox: the bounds of what it
   paints (the outline with the stroke's half width and its miter joins,
   clipped to the viewBox), which the contributed files place differently
   in boxes of different sizes.  Its size comes from the set's LETTERING
   height: a capital or ascender letter's ink is exactly one lettering
   height tall (each such piece measured by itself, so every capital of a
   set, and of every set, is the same height whatever its file's units); a
   short letter (its outline's top more than a quarter of its own height
   below its viewBox's top: the Wii Classic Controller's a, x and y) keeps
   the size it has against the capital drawn on the same viewBox (b).

   pad_glyphs_aspect: the ink's width over its height (square pixels);
   pad_glyphs_height: the ink's height in lettering heights (1 for a
   capital or ascender letter, about 0.76 for the a and x, 1.0015 for the
   y's ascender-to-descender).  Both 0 for PlayStation, an invalid or
   missing piece or a glyph out of 0 .. PAD_GLYPHS_PIECES - 1.  A caller centres the ink box (a texture cell is
   exactly that box) on its button. */
float pad_glyphs_aspect(int style, int glyph);
float pad_glyphs_height(int style, int glyph);

/* The fit of a picture to the button it stands on, as one scale for its
   group (the four face buttons, glyphs 0 .. 3, the four shoulders, 4 .. 7,
   or the two stick presses, 8 and 9), so on same-sized buttons a set's face letters come out one
   size, and its shoulder pieces another: the largest lettering height at
   which EVERY piece of the group's ink lies inside the button.
   pad_glyphs_fit_box: a w x h box (square units: the caller converts its
   own); pad_glyphs_fit_circle: a circle of diameter d, the ink box's
   corners inside it.  The picture of glyph is then pad_glyphs_height times
   that tall and pad_glyphs_aspect times as wide, centred on the button.
   Proportional: twice the button, twice the picture.  0 for PlayStation,
   a glyph out of range, a group with an invalid or missing piece or an
   empty button. */
float pad_glyphs_fit_box(int style, int glyph, float w, float h);
float pad_glyphs_fit_circle(int style, int glyph, float d);

/* The atlas height a request of pixelH output pixels is drawn from: the
   first of 16, 24, 32, 48, 64, 96, 128, 192, 256 at or above it (256 above
   that, 16 below 1). */
int pad_glyphs_bucket(int pixelH);

/* The picture of glyph (0 .. 7, LtExtGlyph; PAD_GLYPHS_L3 / _R3 where the
   set has them) in the style in force, for a
   draw whose lettering height is about pixelH output pixels: 1 with *tex
   the atlas's rd texture id (RdTex.id), uv the ink's texel rectangle (u0,
   v0, u1, v1: texels, the ink box's own edges, which are not whole texels
   at the right and bottom; not half a texel in: the cell holds the ink
   rasterised at the bucket's lettering height, rounded up to whole texels,
   with two transparent texels around it) and *aspect as pad_glyphs_aspect.
   The quad is pad_glyphs_height lettering heights tall.  0 (and *tex 0) when no
   style is active, for a glyph out of range or one the set lacks, without
   ICO_RD, or when no atlas can be made.

   The texels: RGBA8, straight (not premultiplied) colour, the alpha at the
   GS's scale (0x80 opaque), made with rd_create_texture(..., RD_TEXA_80_80)
   for ui__draw_tex_quads (ui_internal.h: RD_TEXFN_MODULATE, RD_TCC_RGBA,
   RD_BLEND_LERP_AS, so a vertex colour of 0x80 0x80 0x80 0x80 draws the art
   as it is); a transparent texel carries the stroke's colour so bilinear
   filtering at the edge brings in no other colour.

   The atlas is made inside this call the first time a (style, bucket) is
   asked for (the set's pictures rasterised: the faces on one row, the
   shoulders on the next, the stick presses on a third where the set has
   them; one texture upload; the menu font's
   pages are made at the same point of a draw), and lives until: the cache's
   six slots are full and it is the least recently drawn that no frame of
   the last four can still name; the style in force changes (then it goes
   at the first pad_glyphs_texture or pad_glyphs_set_style call once those
   frames have passed: calling pad_glyphs_set_style every frame with the
   same style is cheap and lets it go); ui_font_forget_textures (rd
   started again: the ids are stale) or ui_font_shutdown.  When every slot
   was drawn in the last four frames the nearest height of the same style
   stands in (its cell scaled).  A failed upload is logged once and not
   tried again for that (style, height) until the textures are forgotten. */
int pad_glyphs_texture(int glyph, int pixelH, unsigned *tex, float uv[4], float *aspect);

/* ---- CPU only: tests and tools (no texture, any thread that owns them) */

/* The size piece (style, glyph) rasterises to at a lettering height of
   pixelH (1 .. 256, the largest atlas) pixels: its ink box at that size, each side rounded up
   to whole texels (*h = pixelH for a capital), at least 1.  0, or -1 for
   PlayStation, an invalid piece or a bad argument. */
int pad_glyphs_raster_size(int style, int glyph, int pixelH, int *w, int *h);
/* Rasterises piece (style, glyph) at a lettering height of pixelH into
   rgba (w x h texels of pad_glyphs_raster_size, rows stride bytes apart,
   stride >= 4 * w): the ink box's top left corner at the first texel's,
   the atlas cell's texels exactly (straight colour, GS alpha 0 .. 0x80).
   0, or -1 as pad_glyphs_raster_size or when the outline is over the
   reader's bounds. */
int pad_glyphs_raster(int style, int glyph, int pixelH, uint8_t *rgba, int stride);

/* The atlas of style at lettering height h as the menus' texture holds it
   (pad_glyphs_texture uploads exactly this): the texture's size, its texels
   (calloc'd, the caller frees rgba; NULL when -1), each piece's cell and
   ink (a piece not in it: all 0, so the caller draws its word).  1, 0 when
   one of the eight did not rasterise (the set falls back to the disc's
   pictures), -1 when one of the eight has no size at h or memory ran out.
   A stick press that does not rasterise is left out alone. */
typedef struct PadGlyphsAtlasCpu {
    int texW, texH;
    uint8_t *rgba;
    int cellX[PAD_GLYPHS_PIECES], cellY[PAD_GLYPHS_PIECES];
    float inkW[PAD_GLYPHS_PIECES], inkH[PAD_GLYPHS_PIECES];
} PadGlyphsAtlasCpu;

int pad_glyphs_atlas_cpu(int style, int h, PadGlyphsAtlasCpu *out);
/* Tests only (no setting): pad_glyphs_atlas_cpu treats piece glyph's
   raster as failed (-1: none). */
void pad_glyphs__test_fail_raster(int glyph);
/* The ink box of piece (style, glyph) in its file's user units from the
   viewBox's top left corner: box = x0, y0, x1, y1.  1, or 0 as
   pad_glyphs_raster_size's -1. */
int pad_glyphs_ink_box(int style, int glyph, float box[4]);
/* 1 when piece (style, glyph) parsed; its refusal (a sentence for the log)
   or NULL */
int pad_glyphs_piece_valid(int style, int glyph);
const char *pad_glyphs_piece_error(int style, int glyph);
/* Tests: piece (style, glyph) read from svg (len bytes) instead of its
   embedded file, the set's completeness and the style in force updated
   (an incomplete set in force falls back to PlayStation), that style's
   atlases dropped; svg NULL reads the embedded file again.  Returns 1 when
   the piece parsed, 0 when it was refused, -1 for a bad style or glyph. */
int pad_glyphs_test_source(int style, int glyph, const char *svg, size_t len);
/* Tests: the atlases alive now (ICO_RD; 0 without) */
int pad_glyphs_atlas_count(void);

#ifdef __cplusplus
}
#endif

#endif /* PORT_UI_PAD_GLYPHS_H */
