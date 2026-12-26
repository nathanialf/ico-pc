/*
 * port/ui/font.h
 *
 * The port's own text: Arimo Regular (SIL OFL 1.1, port/assets/fonts/),
 * embedded in the program, rasterised at run time by stb_truetype into
 * glyph atlases and drawn through rd as GS sprites in UI space.
 *
 * Coordinates: the layout grid.  layout_texture.c places its rows on a
 * 640-pixel-wide, 226-field-line-high screen centred on (320, 113)
 * ((dispX - 320) * 16, (dispY - 113) * 16), and gif_SpriteSensitiveOffset
 * maps 640 pixels to ScreenWidth and 224 field lines to ScreenHeight.  The
 * text API works on that grid with half field lines vertically, so both
 * axes count 4:3 "pixels" of a 640 x 448 frame:
 *   x  0 .. 640, left to right (dispX)
 *   y  0 .. 452, top to bottom (2 * dispY), centre (320, 226)
 * Sizes (the em, the font's pixel size) are in y units.  A y unit is
 * 15/14 of an x unit on screen (640 x 448 shown at 4:3), which the glyph
 * placement corrects, so glyphs keep the typeface's proportions.
 *
 * Atlases: one set per rasterised pixel size, built on demand.  The pixel
 * size is round(size * scale): scale 1 in the Original preset (one atlas
 * pixel per y unit), output height / 448 in Enhanced (ui_scale_for).  Each
 * page is 512 to 2048 texels wide (wider for big pixel sizes; font.c
 * PAGE_MIN, PAGE_MAX) and a few texels less high, kept as R8 coverage on the CPU and uploaded as an R8
 * texture (rd_create_texture_r8: the coverage in GS alpha units, 0x80 = 1.0,
 * a white texel) that font.hlsl's font_ps draws.
 *
 * Drawing: ui_draw_text records GS sprites with uvFixed texels into the
 * current rd list (the caller selects it), RD_SPACE_UI, MODULATE with TCC
 * RGBA, the standard sprite blend ALPHA 0x44 ((Cs - Cd) * As + Cd).  The
 * colour is a GS colour: 0x80 is 1.0 (the atlas is white), as for any
 * textured layout sprite.  Built without ICO_RD (the headless build) the
 * draw calls only measure.
 */
#ifndef PORT_UI_FONT_H
#define PORT_UI_FONT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* the layout grid (above) */
#define UI_GRID_W 640.0f
#define UI_GRID_H 452.0f
#define UI_GRID_CX 320.0f
#define UI_GRID_CY 226.0f
/* x units per y unit: 640 x 448 shown at 4:3 */
#define UI_X_PER_Y (15.0f / 14.0f)

/* The default size of a Settings row, in y units: the em that puts Arimo's
   capitals (1409 / 2048 = 0.688 em) at the height of the menu lettering of
   the Options and vibration screens (texFile 21, 20-texel rows shown 20
   field lines tall): about 18.7 y units, measured on the title frame of a
   run. 27 gives 18.6. */
#define UI_MENU_TEXT_SIZE 27.0f

/* the Z the layout draws its rows at (layout_texture.c) */
#define UI_LAYOUT_Z 0xFFFFFF9Bu

enum {
    UI_ALIGN_LEFT = 0,
    UI_ALIGN_CENTER = 1,
    UI_ALIGN_RIGHT = 2,
    UI_ALIGN_MASK = 3,
    UI_VALIGN_TOP = 0,      /* y is the top of the line (ascent above the baseline) */
    UI_VALIGN_MIDDLE = 4,   /* y is the middle of the capitals */
    UI_VALIGN_BASELINE = 8, /* y is the baseline */
    UI_VALIGN_MASK = 12,
    /* blend Cs * As + Cd (ALPHA 0x48), the layout's glow, instead of 0x44 */
    UI_ADDITIVE = 16,
    /* record only the texture, the sampler and the sprites: the blend, the
       tests and Z write stay as the caller left them (the layout hook, whose
       packet already holds the game's state) */
    UI_KEEP_STATE = 32,
    /* the menus' text only (menu_font.h ui_draw_menu_text): the string's
       numbers change while it shows (a frame number, a clock), so it is
       drawn from kept pieces, the same picture without a new strip for
       every number; no other text reads it */
    UI_COUNTER = 64
};

/* Where the GS window is: the game's ScreenWidth, ScreenHeight, center_X,
   center_Y (GsBase.c) and the Z of the sprites.  Defaults: 512, 512, 2048,
   2048, UI_LAYOUT_Z. */
typedef struct UiGsFrame {
    int screenW, screenH;
    float centerX, centerY;
    uint32_t z;
} UiGsFrame;

/* An affine map of the layout grid applied to the glyph quads after layout:
   p' = (p - origin) * scale + origin + offset.  The layout's glow stretches
   a row's box this way. */
typedef struct UiXform {
    float originX, originY;
    float scaleX, scaleY;
    float offsetX, offsetY;
} UiXform;

/* Parses the embedded font; false if it is unusable (logged).  Idempotent. */
bool ui_font_init(void);
/* Drops the atlases (their rd textures too, when rd is up) and the font. */
void ui_font_shutdown(void);
/* rd was shut down and started again without ui_font_shutdown (tests): the
   texture ids are stale, forget them; the CPU atlases are re-uploaded. */
void ui_font_forget_textures(void);

void ui_set_gs_frame(const UiGsFrame *f);
const UiGsFrame *ui_get_gs_frame(void);
/* atlas pixels per y unit; 1 by default (in overlay mode, the scale
   ui_end_overlay restores) */
void ui_set_scale(float scale);
float ui_get_scale(void);
/* the scale a preset wants: 1 for Original (preset 0), else outputHeight /
   448, at least 1 */
float ui_scale_for(int preset, uint32_t outputHeight);

/* line metrics of size, in y units: ascent above the baseline (positive),
   descent below it (positive), the capitals' height */
void ui_font_metrics(float size, float *ascent, float *descent, float *capHeight);
/* the advance width of utf8 at size, in x units, with kerning */
float ui_measure_text(float size, const char *utf8);
/* draws utf8 with its reference point at (x, y): the flags pick the
   horizontal and vertical alignment and the blend */
void ui_draw_text(float x, float y, float size, const uint8_t rgba[4], const char *utf8,
                  unsigned flags);
/* the same, the quads mapped through xf (NULL: identity) */
void ui_draw_text_xf(float x, float y, float size, const uint8_t rgba[4], const char *utf8,
                     unsigned flags, const UiXform *xf);
/* one untextured sprite (the popup panel), x0, y0, x1, y1 in the grid; the
   blend is 0x44 with the state set as ui_draw_text sets it */
void ui_draw_rect(float x0, float y0, float x1, float y1, const uint8_t rgba[4]);
/* The owner the next draws are keyed by, so the presenter blends them
   between two ticks.  A string's draw is keyed by a hash of the string, its alignment flags,
   its atlas page and the owner (0: the string alone); the n-th draw of one
   key matches the n-th of the frame before, and the glyphs within a draw
   match in order.  A rect is keyed only under an owner (owner and the rect
   ordinal; 0: unkeyed).  Returns the previous owner. */
uint64_t ui_set_draw_key(uint64_t owner);

/* The presentation overlay (port/render/rd.h rd_set_present_overlay).
   Between ui_begin_overlay(ctx) and ui_end_overlay(), inside an rd overlay
   callback, ui_draw_text, ui_draw_text_xf and ui_draw_rect draw on the output through
   rd_overlay_prims instead of recording into the current rd list:
   - the grid maps onto the 4:3 picture in ctx->box (the box itself in 4:3,
     its centred 4:3 part when the box is wider, where the game's UI is):
     x' = left + gx * W / 640 and y' = box.y + (gy - 2) * box.h / 448, W =
     min(box.w, box.h * 4 / 3), left = box.x + (box.w - W) / 2: the same
     place the GS path puts a grid point after the reduction and the box
     blit (226 is the frame's centre line, so its 448 lines are 2 .. 450);
   - text is rasterised at round(size * box.h / 448) pixels (the scale is
     ctx->boxScale until ui_end_overlay; ui_set_scale meanwhile sets the
     scale restored after), so one atlas texel is one output pixel, and
     each glyph quad's top-left corner is rounded to a whole output pixel
     with its size kept, so the glyphs are drawn texel for pixel (the
     menus' text, menu_font.h, instead draws its 1x sheet strip magnified,
     continuous);
   - rects have both corners rounded to whole pixels;
   - blend as ui_draw_text's (0x44, UI_ADDITIVE 0x48), no draw keys, the
     state flags (UI_KEEP_STATE) ignored; nothing is mirrored.
   ctx is an RdOverlayCtx (rd.h).  Measuring (ui_measure_text,
   ui_font_metrics) works in overlay mode with the overlay's scale.  Without
   ICO_RD both are no-ops. */
struct RdOverlayCtx;
void ui_begin_overlay(const struct RdOverlayCtx *ctx);
void ui_end_overlay(void);
/* whether ui_begin_overlay is in force, and where it puts the grid point
   (gx, gy): 12.4 output pixels, unrounded (tests) */
int ui_overlay_active(void);
void ui_overlay_map(float gx, float gy, float *x16, float *y16);

/* The next code point of a UTF-8 string, advancing *s; U+FFFD for a
   malformed or overlong sequence or a surrogate (one byte consumed), 0 at
   the terminator (not advanced). */
uint32_t ui_utf8_next(const char **s);

/* ------------------------------------------------------ introspection (tests) */
typedef struct UiGlyph {
    int page;         /* atlas page */
    int x, y, w, h;   /* the bitmap in the page, texels (0 x 0 for a blank glyph) */
    float xoff, yoff; /* bitmap origin from the pen, atlas pixels (y down) */
    float advance;    /* atlas pixels */
} UiGlyph;

/* the glyph of cp at the integer pixel size px, rasterised if new */
bool ui_font_glyph(uint32_t cp, int px, UiGlyph *out);
/* kerning between two code points at px, atlas pixels */
float ui_font_kern(uint32_t a, uint32_t b, int px);
/* the coverage of a page (R8, w x h), NULL when it does not exist */
const uint8_t *ui_font_page(int px, int page, int *w, int *h);
/* the rd texture id of a page, 0 when none was created */
uint32_t ui_font_page_tex(int px, int page);
/* whether the font maps cp to a glyph (not .notdef) */
bool ui_font_has_glyph(uint32_t cp);
/* the code points drawn as '?' so far, each once (logged once as well): the
   count, and the first cap of them in cps */
int ui_font_missing_seen(uint32_t *cps, int cap);

#ifdef __cplusplus
}
#endif

#endif /* PORT_UI_FONT_H */
