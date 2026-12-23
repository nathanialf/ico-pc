/*
 * port/ui/pad_glyphs.h
 *
 * The button pictures of other controllers (issue 187): the contributed
 * SVG files (port/assets/buttons/<set>/<button>.svg, CREDIT.txt) embedded
 * at build time (pad_glyphs.cmake), parsed once by a small reader of exactly
 * what those files use, rasterised at run time at the size they are drawn
 * with stb_truetype's rasteriser (font.c ui__raster_polys), and cached as
 * one RGBA atlas of a set's pictures per height (the eight buttons, and
 * L3, R3 and Select where the set has them).  docs/port/BUTTON_PICTURES.md
 * "Button pictures".
 *
 * Threading: every call on the thread that draws the menus (the one that
 * records rd lists, as font.c's), except the CPU-only entries at the end,
 * which touch no texture.  The first call of any of them reads the files
 * (the sets' and the two full-pull pictures) and writes the start-up
 * lines.
 *
 * The full-pull pictures (port/assets/buttons/stages/, PAD_GLYPHS_SRC_*)
 * are the pictures of a controller SOURCE, not of a set: a trigger pulled
 * all the way (its full-pull stage), on any controller.  They are not an
 * IcoPadGlyphStyle and never a Button pictures choice; a caller puts one in
 * a piece's place with pad_glyphs_set_source_override, whatever the style
 * in force (PlayStation too).
 */
#ifndef PORT_UI_PAD_GLYPHS_H
#define PORT_UI_PAD_GLYPHS_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The picture sets.  PlayStation is the disc's own pictures (nothing of
   this module draws it); the others are the contributed files.  The
   numbers are the Button pictures row's (options.h ICO_BUTTON_PICTURES_*):
   a new set is appended, none is renumbered. */
typedef enum IcoPadGlyphStyle {
    ICO_PAD_GLYPHS_PLAYSTATION = 0,
    ICO_PAD_GLYPHS_XBOX,
    ICO_PAD_GLYPHS_NINTENDO,
    ICO_PAD_GLYPHS_WII_CLASSIC,
    ICO_PAD_GLYPHS_GAMECUBE,
    ICO_PAD_GLYPHS_JOYCON, /* a single Joy-Con held sideways */
    ICO_PAD_GLYPHS_OUYA,
    ICO_PAD_GLYPHS_DREAMCAST,
    ICO_PAD_GLYPHS_FIRST_XBOX, /* the first Xbox's controller (Black, White, Back) */
    ICO_PAD_GLYPHS_PSP_VITA,   /* the shoulders only: the faces are the disc's */
    ICO_PAD_GLYPHS_WII_REMOTE, /* the Wii Remote with the Nunchuk */
    /* the Wii Classic Controller Pro: its shoulder buttons are all digital
       (the Wii Classic Controller set's L1 and R1 are the pressed L and R
       of that controller's analog-digital triggers) */
    ICO_PAD_GLYPHS_WII_CLASSIC_PRO,
    /* the Nintendo 64 controller: chosen by hand only (SDL has no Nintendo
       64 gamepad type for Auto) */
    ICO_PAD_GLYPHS_N64,
    /* the Xbox One and Series controllers: the Xbox set's files with the
       View button on Select; chosen by hand only (Auto shows the Xbox set
       for every Xbox pad) */
    ICO_PAD_GLYPHS_XBOX_ONE,
    /* the Stadia controller: the Nintendo set's white A, B, X and Y files at
       the Xbox places and its Options button on Select; its shoulders and
       sticks are PlayStation's, so the set leaves them to the disc's
       pictures.  Auto picks it by the pad's USB ids (input/pad_kind.c) */
    ICO_PAD_GLYPHS_STADIA,
    /* the Amazon Luna controller: the Xbox set's files with its action
       button on Select.  Auto picks it by the pad's USB and Bluetooth ids */
    ICO_PAD_GLYPHS_LUNA,
    /* the Amazon Fire game controller: the second model's coloured B, X
       and Y, a white A (the Nintendo set's), Back on Select; shoulders and
       sticks left to the disc's.  Chosen by hand only (no ids known) */
    ICO_PAD_GLYPHS_FIRE,
    /* PlayStation 4 and 5 pads: the disc's pictures with the touchpad on
       Select (the touchpad click is a default Select there).  Auto picks it
       for SDL's PS4 and PS5 types */
    ICO_PAD_GLYPHS_PS4,
    /* the NVIDIA SHIELD controller: the Xbox set's files with its Back
       button on Select.  Auto picks it by the pad's USB ids */
    ICO_PAD_GLYPHS_SHIELD,
    ICO_PAD_GLYPHS_COUNT
} IcoPadGlyphStyle;

/* The pictured buttons, by the PlayStation 2 button whose place each takes:
   0 .. 7 the same numbers as layout_ext.h's LtExtGlyph LT_GLYPH_CROSS ..
   LT_GLYPH_R2 (PAD_GLYPHS_REQUIRED: every file a set ships for these must
   be read for the set to be complete); then the stick presses PAD_GLYPHS_L3
   (8) and PAD_GLYPHS_R3 (9) and Select, PAD_GLYPHS_SELECT (10), which may
   fail alone (their words then).  A set ships a file for each button its
   controller has a picture for (pad_glyphs.cmake _ui_pad_glyph_set_<set>):
   the Xbox and Nintendo sets the first ten, the others fewer (the Wii
   Classic Controller has no stick buttons, the GameCube controller no left
   shoulder button, the PSP/Vita set only its L and R); Select the sets
   whose controller has a button for it (the Dreamcast's D, the Nintendo
   64's L, the Minus of the Nintendo and Wii sets, the Xbox Back, the first
   Xbox's Back, the NVIDIA SHIELD Back, the Xbox
   One View, the Stadia Options, the Luna action button, the Fire Back,
   the PlayStation 4 / 5 touchpad; that last set ships Select alone).  A
   button the set has no file for is
   missing, not refused: pad_glyphs_has is 0 for it and the caller draws
   the disc's picture (the eight) or the button's word (the stick presses,
   Select).  8, 9 and 10 are not LtExtGlyph's numbers (LT_GLYPH_LEFT /
   RIGHT, the menu arrows, have no picture here): layout_ext.c maps only
   the eight.  The art is mapped by position: nintendo/cross.svg is the B
   letter (the south button), xbox/cross.svg the A, xbox/l3.svg the LS,
   dreamcast/select.svg the D, n64/circle.svg the C-Down. */
#define PAD_GLYPHS_REQUIRED 8
#define PAD_GLYPHS_L1 4
#define PAD_GLYPHS_R1 5
#define PAD_GLYPHS_L3 8
#define PAD_GLYPHS_R3 9
#define PAD_GLYPHS_SELECT 10
#define PAD_GLYPHS_PIECES 11

/* Reads and checks the files once and logs which sets are complete and
   which buttons each lacks, and whether the full-pull pictures were read
   (also done by the first call of anything below). */
void pad_glyphs_init(void);

/* 1 when every file the set ships for the eight (0 .. 7) parsed
   (PlayStation: always 1, the disc's own); 0 otherwise and for a style out
   of range.  A set that is not complete can never be the style in force
   (pad_glyphs_set_style); the stick presses and Select are not needed for
   it. */
int pad_glyphs_set_complete(int style);

/* 1 when the style in force is active (pad_glyphs_active) and has a valid
   picture for glyph (0 .. PAD_GLYPHS_PIECES - 1): a button its set ships a
   file for; 0 otherwise (PlayStation, a button the set lacks, such as the
   Wii Classic Controller's stick presses or the PSP/Vita set's faces): the
   caller then shows the disc's picture or the word as before. */
int pad_glyphs_has(int glyph);

/* The buttons (bit glyph, 0 .. PAD_GLYPHS_PIECES - 1) the controller in use
   has no button for, whatever files the set in force ships:
   pad_glyphs_has is 0 for them, so the caller shows the disc's picture or
   the word as for a button the set lacks.  Set at each frame by the Button
   pictures setting (port/ui/settings_pads.c: Auto's single Joy-Con whose
   SDL mapping gives SL and SR no shoulder buttons, input/pad_kind.h
   ico_pad_kind_of_sdl, leaves out L1 and R1); 0 shows every file. */
void pad_glyphs_set_absent(unsigned mask);
unsigned pad_glyphs_absent(void);

/* The style in force.  The caller (the Button pictures setting) resolves
   Auto and sets the result; a style out of range or a set that is not
   complete sets PlayStation instead (one log line per refused style).
   pad_glyphs_style returns the style in force; pad_glyphs_active is 1 when
   it is not PlayStation and its set is complete (checked again at each
   call: a set a test made incomplete stops drawing at once). */
void pad_glyphs_set_style(int style);
int pad_glyphs_style(void);
int pad_glyphs_active(void);

/* "PlayStation", "Xbox", "Nintendo", "Wii Classic Controller", "GameCube",
   "Sideways Joy-Con", "Ouya", "Dreamcast", "First Xbox", "PSP/Vita",
   "Wii Remote + Nunchuk", "Wii Classic Controller Pro", "Nintendo 64",
   "Xbox One / Series", "Stadia", "Amazon Luna", "Amazon Fire",
   "PlayStation 4 / 5", "NVIDIA SHIELD" (the Button pictures row and log
   lines, not translated); "?" out of range */
const char *pad_glyphs_style_name(int style);

/* The source pictures: a trigger's full-pull stage (the controller sources
   lefttrigger_full and righttrigger_full of the bindings), the files
   stages/l_full.svg and stages/r_full.svg (pad_glyphs.cmake
   _ui_pad_glyph_source_pictures).  NONE: no override. */
enum {
    PAD_GLYPHS_SRC_NONE = 0,
    PAD_GLYPHS_SRC_L_FULL,
    PAD_GLYPHS_SRC_R_FULL,
    PAD_GLYPHS_SRC_COUNT
};

/* Piece glyph (0 .. PAD_GLYPHS_PIECES - 1) is drawn as source picture src
   from now on (PAD_GLYPHS_SRC_NONE: its set's picture again), whatever the
   style in force: pad_glyphs_texture, _aspect, _height, _fit_box and
   _fit_circle then answer from that picture for glyph, with any style
   argument (PlayStation included), and the fit is that picture's alone
   (not its group's).  A src out of range is NONE; a glyph out of range is
   ignored.  A source picture that was refused at start is never drawn: the
   piece keeps its set's picture (logged once).  pad_glyphs_has is
   unchanged (the set's own); every caller that draws through
   pad_glyphs_texture (the prompts, photo mode, the touch buttons) draws the
   override, so a caller that must not sets it only around its own draws.
   Cheap: calling it every frame with the same value changes nothing. */
void pad_glyphs_set_source_override(int glyph, int src);
/* the override of glyph (PAD_GLYPHS_SRC_*: NONE when none, or out of
   range) as set, whether or not its picture can be drawn */
int pad_glyphs_source_override(int glyph);
/* 1 when glyph is drawn by this module now: its override's picture is
   valid, or a style is active and its set has a valid piece for glyph
   (pad_glyphs_has); the caller draws the disc's picture or the word
   otherwise.  A caller that returned early on !pad_glyphs_active() asks
   this instead, so an override shows under PlayStation too. */
int pad_glyphs_draws(int glyph);
/* A small number that names the picture glyph is drawn with now, for a
   draw key: pad_glyphs_style() * 16 + glyph without an override (the key
   the prompts used before), (ICO_PAD_GLYPHS_COUNT + src) * 16 + glyph
   with one, so the two never share a key. */
int pad_glyphs_draw_key(int glyph);
/* "stages/l_full", "stages/r_full" (log lines); "?" for NONE or out of
   range */
const char *pad_glyphs_source_name(int src);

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
   exactly that box) on its button.  A glyph with a source override
   (pad_glyphs_set_source_override) answers with its source picture's, for
   any style (its height 1: the picture is its own lettering). */
float pad_glyphs_aspect(int style, int glyph);
float pad_glyphs_height(int style, int glyph);

/* The fit of a picture to the button it stands on, as one scale for its
   group (the four face buttons, glyphs 0 .. 3, the four shoulders, 4 .. 7,
   the two stick presses, 8 and 9, or Select alone, 10: the Xbox Back and
   View pictures are about four times as wide as tall, which would shrink
   the LS and RS beside them), so on same-sized buttons a set's face letters come out one
   size, and its shoulder pieces another: the largest lettering height at
   which EVERY piece of the group's ink lies inside the button (the pieces
   the set ships: a button it lacks is left out of its group).
   pad_glyphs_fit_box: a w x h box (square units: the caller converts its
   own); pad_glyphs_fit_circle: a circle of diameter d, the ink box's
   corners inside it.  The picture of glyph is then pad_glyphs_height times
   that tall and pad_glyphs_aspect times as wide, centred on the button.
   Proportional: twice the button, twice the picture.  0 for PlayStation,
   a glyph out of range or missing, a group with an invalid piece or an
   empty button.  A glyph with a source override: that picture's fit alone,
   for any style; the group's other pieces keep the set's own group fit. */
float pad_glyphs_fit_box(int style, int glyph, float w, float h);
float pad_glyphs_fit_circle(int style, int glyph, float d);

/* The atlas height a request of pixelH output pixels is drawn from: the
   first of 16, 24, 32, 48, 64, 96, 128, 192, 256 at or above it (256 above
   that, 16 below 1). */
int pad_glyphs_bucket(int pixelH);

/* The picture of glyph (0 .. 7, LtExtGlyph; PAD_GLYPHS_L3 / _R3 / _SELECT; each where
   the set has it) in the style in force, for a
   draw whose lettering height is about pixelH output pixels: 1 with *tex
   the atlas's rd texture id (RdTex.id), uv the ink's texel rectangle (u0,
   v0, u1, v1: texels, the ink box's own edges, which are not whole texels
   at the right and bottom; not half a texel in: the cell holds the ink
   rasterised at the bucket's lettering height, rounded up to whole texels,
   with two transparent texels around it) and *aspect as pad_glyphs_aspect.
   The quad is pad_glyphs_height lettering heights tall.  0 (and *tex 0) when no
   style is active, for a glyph out of range or one the set lacks, without
   ICO_RD, or when no atlas can be made.  A glyph with a source override is
   that picture, from the source pictures' own atlas (both pictures, one
   row: pad_glyphs_source_atlas_cpu), whatever the style in force.

   The texels: RGBA8, straight (not premultiplied) colour, the alpha at the
   GS's scale (0x80 opaque), made with rd_create_texture(..., RD_TEXA_80_80)
   for ui__draw_tex_quads (ui_internal.h: RD_TEXFN_MODULATE, RD_TCC_RGBA,
   RD_BLEND_LERP_AS, so a vertex colour of 0x80 0x80 0x80 0x80 draws the art
   as it is); a transparent texel carries the stroke's colour so bilinear
   filtering at the edge brings in no other colour.

   The atlas is made inside this call the first time a (style, bucket) is
   asked for (the set's pictures rasterised: the faces on one row, the
   shoulders on the next, the stick presses and Select on a third where the set has
   them; one texture upload; the menu font's
   pages are made at the same point of a draw), and lives until: the cache's
   seven slots (six for the sets and the source pictures, one for the
   disc's copy below) are full and it is the least recently drawn that no frame of
   the last four can still name; the source pictures' atlas once no piece
   is overridden (as below); the style in force changes (then it goes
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
   ink (a piece not in it, such as a button the set lacks: all 0, so the
   caller draws the disc's picture or the word).  1, 0 when one of the
   set's files for the eight did not rasterise (the set falls back to the
   disc's pictures), -1 when one of them has no size at h or memory ran
   out.  A stick press that does not rasterise is left out alone. */
typedef struct PadGlyphsAtlasCpu {
    int texW, texH;
    uint8_t *rgba;
    int cellX[PAD_GLYPHS_PIECES], cellY[PAD_GLYPHS_PIECES];
    float inkW[PAD_GLYPHS_PIECES], inkH[PAD_GLYPHS_PIECES];
} PadGlyphsAtlasCpu;

int pad_glyphs_atlas_cpu(int style, int h, PadGlyphsAtlasCpu *out);
/* The source pictures' atlas at lettering height h (pad_glyphs_texture
   uploads exactly this for an override): one row, cell src for picture src
   (cell 0 unused, all 0), a picture that did not parse or rasterise left
   out (all 0).  1 when both are in it, 0 when one is not, -1 when neither
   has a size at h or memory ran out. */
int pad_glyphs_source_atlas_cpu(int h, PadGlyphsAtlasCpu *out);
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
/* The source pictures as the set pieces' entries above: 1 when src parsed,
   its refusal or NULL; its ink box (user units of its file); its raster
   size and texels at a lettering height of pixelH (its ink is one lettering
   height tall: pad_glyphs_height 1).  0 / -1 as those entries for a src
   that is NONE, out of range or refused. */
int pad_glyphs_source_valid(int src);
const char *pad_glyphs_source_error(int src);
int pad_glyphs_source_ink_box(int src, float box[4]);
int pad_glyphs_source_raster_size(int src, int pixelH, int *w, int *h);
int pad_glyphs_source_raster(int src, int pixelH, uint8_t *rgba, int stride);
/* Tests: source picture src read from svg (len bytes) instead of its
   embedded file (NULL: the embedded file again), its atlases dropped.  1
   when it parsed, 0 when refused, -1 for a bad src. */
int pad_glyphs_test_source_picture(int src, const char *svg, size_t len);
/* Tests: the atlases of the sets and the source pictures alive now (the
   disc's copy below not counted; ICO_RD; 0 without) */
int pad_glyphs_atlas_count(void);

/* ---- the disc's button pictures held by the port (touch_ui.c)

   The touch buttons draw the game's own pictures of the eight buttons
   (disc glyphs 0 .. PAD_GLYPHS_DISC - 1: layout_ext.h LT_GLYPH_CROSS ..
   LT_GLYPH_R2) from the game's sheet, which is in its texture slot only
   between loads.  pad_glyphs_disc_store keeps a copy of their texels: n
   pictures, picture g w[g] x h[g] texels (0 x 0: none) at texels[g]
   (tightly packed RGBA8, the alpha byte as the sheet's texture holds it,
   src the texture's rd.h RdTexSrc), packed into one atlas of this file's
   cache (pad_glyphs_texture's: the same slots, eviction, failed-upload rule
   and ui_font_forget_textures / ui_font_shutdown lifetime; the CPU copy
   stays, so after the device is made again the atlas is made again from
   it at the next draw), each cell PG_GUTTER transparent texels apart and
   the height kept off a power of two as the sets' are.  A store replaces
   the copy before it; pad_glyphs_disc_drop forgets it.
   pad_glyphs_disc_texture: the atlas and picture glyph's cell in texels
   (uvwh = x, y, w, h), 1, or 0 when no copy of it is held or the atlas
   could not be made (the caller draws from the sheet when it is loaded, or
   the word).  pad_glyphs_disc_held: the pictures held (tests, logs). */
#define PAD_GLYPHS_DISC 8
int pad_glyphs_disc_store(const uint8_t *const texels[PAD_GLYPHS_DISC],
                          const int w[PAD_GLYPHS_DISC], const int h[PAD_GLYPHS_DISC], int src);
void pad_glyphs_disc_drop(void);
int pad_glyphs_disc_held(void);
int pad_glyphs_disc_texture(int glyph, unsigned *tex, int uvwh[4]);

#ifdef __cplusplus
}
#endif

#endif /* PORT_UI_PAD_GLYPHS_H */
