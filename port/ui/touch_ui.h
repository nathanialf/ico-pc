/*
 * port/ui/touch_ui.h
 *
 * The touch overlay's drawing: the buttons, the stick and
 * the look pad of port/input/touch.h on the output, from the copy the
 * device layer takes once per vsync (input_sdl.h ico_input_sdl_touch_overlay,
 * which the window host installs as the source).  Drawn by ui_host.c's
 * presentation overlay under the photo HUD and the popups, at the output's
 * resolution, only while the copy's opacity is above 0 (the fades, Touch
 * controls and Touch opacity).
 *
 * What it draws:
 *   - every button as a plain translucent disc (the face buttons and R1) or
 *     key (the rest), the D-pad as one plus-shaped cross of its four keys;
 *     untextured triangles through rd_overlay_prims (rd.h);
 *   - on them the game's own button pictures (layout_ext.h LtExtGlyph: the
 *     four face buttons and L1 R1 L2 R2), from the port's copy of them
 *     (kept through loads, and between starts in a file:
 *     touch_disc_cache.h) or from the sheet while it is in its slot, as
 *     sprites in output pixels, fitted to the
 *     disc or key with the picture's proportions; the port draws no symbol
 *     of its own, except while a set of button pictures is in force
 *     (pad_glyphs.h, the player's choice: touch input itself counts as
 *     PlayStation under Auto): then that set's art, in the same box with the
 *     art's proportions, rasterised at the size it is shown;
 *   - the words, with ui_draw_text placed in output pixels, on Select and
 *     Start, and on any zone with no picture yet (the first start, until
 *     the game loads its button sheet; a texture pack's picture of the
 *     sheet while it is not loaded);
 *   - the left stick: its ring where it rests (or where the finger went
 *     down), the run ring inside it at ICO_TOUCH_RUN_RING of the radius
 *     (lit while the push is past it), and the knob under the finger;
 *   - the look pad while a finger is on it: a ring where it went down and
 *     a dot under the finger;
 *   - a held button or key brighter;
 *   - each control at its layout edits' opacity (IcoTouchButton.alpha,
 *     stickAlpha, lookAlpha); a Hidden or Off one (alpha 0) not at all;
 *   - while the Edit layout page is open (IcoTouchOverlay.edit.active), at
 *     full strength whatever the fades say, every control at least
 *     35 % opaque, the Hidden ones as a dashed outline with the word Hidden
 *     and the Off ones (active 0) the same, dimmer, with the word Off,
 *     the stick where it rests and the look pad's area outlined with its
 *     name; under them the hinge band hatched and, with Snap on, a dot at
 *     each grid step from the edges the editor anchors to; over them the
 *     overlapping controls outlined in amber, the selection in white with
 *     its name, the toolbar's keys with their values (the confirm strip
 *     while Reset asks), and the hint line under the keys (the overlap or
 *     refused note while one applies).  Every place is the snapshot's
 *     (port/input/touch_edit.h computes the keys and boxes).
 */
#ifndef PORT_UI_TOUCH_UI_H
#define PORT_UI_TOUCH_UI_H

#ifdef __cplusplus
extern "C" {
#endif

struct RdOverlayCtx;
struct IcoTouchOverlay;
struct IcoTouchLayout;

/* Where the drawing reads the overlay from: fn fills *out and returns 1
   when there is something to draw.  NULL (the default): nothing drawn. */
void ui_touch_set_source(int (*fn)(struct IcoTouchOverlay *out));

/* The overlay on the output (ui_host.c's overlay callback). */
void ui_touch_draw_overlay(const struct RdOverlayCtx *ctx);
/* The user folder the buttons' copy of the disc's pictures is kept in
   between starts (touch_disc_cache.h: <dir>/icon/touch-<disc id>.bin, read
   at the next draw, the copy held until then given up; written when the
   copy changes).  NULL or "" (the default): no file read or written, the
   buttons' words until the game first loads its sheet.  The window host
   names it on the systems with touch controls, before the first draw. */
void ui_touch_set_disc_cache_dir(const char *dir);
/* Tests: the kept file's reads, writes and refusals (a file read and not
   used) so far */
void ui__touch_disc_cache_counts(unsigned *reads, unsigned *writes, unsigned *refused);
/* Tests: the mask of the zones (1 << IcoTouchZone) the last draw gave the
   button pictures' art (0 with no set in force) */
unsigned ui__touch_art_zones(void);
/* The room another controller's button picture has on a touch button
   (touch_ui.c drawArtGlyphs), as shares of the button, so the picture
   scales with it.  A round button: a circle of UI_TOUCH_ART_ROUND of its
   radius.  The ring is th = 0.4 of the unit thick (touch.c: a face's radius
   5.5 units, R1's 6.5, times the editor's scale 0.7 .. 3.0), 7.3 % of a
   default face's radius, 10.4 % of the smallest face's (scale 0.7), 2.4 %
   of the largest's; so 0.8 keeps the stroke 9.6 % of the radius off the
   ring at the smallest and 17.6 % at the largest.  A key (L1, L2, R2): a
   box of UI_TOUCH_ART_KEY_W x UI_TOUCH_ART_KEY_H of its size (the disc's
   own picture box on a key); the frame is 7.1 % of the smallest key's
   height and 4.8 % of its width, so the gaps are 7.9 % and 5.2 %.  The
   2-pixel floor on th (a unit under 5 pixels) is met by holding the room a
   pixel inside the ring or frame. */
#define UI_TOUCH_ART_ROUND 0.8f
#define UI_TOUCH_ART_KEY_W 0.8f
#define UI_TOUCH_ART_KEY_H 0.7f
/* Tests: zone's art quad at the last draw (output pixels: x0, y0, x1, y1),
   1; 0 when that draw gave it none */
int ui__touch_art_quad(int zone, float q[4]);
/* Tests: the mask of the zones the last draw gave the disc's picture, and
   the rd texture each one's was drawn from (pad_glyphs_disc_texture's copy
   once the game's sheet was seen loaded, else the sheet's own; 0: its
   word) */
unsigned ui__touch_disc_zones(void);
unsigned ui__touch_disc_tex(int zone);

/* Where the Frame rate counter goes while the touch controls show, from the
   player's actual layout (touch_gap.h ico_touch_fps_place): margin, the
   corner it has with no touch controls; bandH its text's height; natW its
   width at full size, minW at the least it is drawn; all in output pixels.  Fills the counter's
   left end, the right limit it is shrunk to fit before (0: none) and its
   top, in output pixels.  Returns 0 (the outputs untouched) when there is
   no touch layout. */
int ui_touch_top_gap(const struct RdOverlayCtx *ctx, float margin, float bandH, float natW,
                     float minW, float *x0, float *x1, float *y0);

/* Where the layout's safe area comes from whatever the controls show: fn
   fills *out with the touch layout and returns 1 (input_sdl.h
   ico_input_sdl_touch_safe_layout).  NULL (the default): none. */
void ui_touch_set_layout_source(int (*fn)(struct IcoTouchLayout *out));

/* The Frame rate counter's corner with no touch control in the way, in
   every touch mode (Hidden and Off, a gamepad's fade to nothing, opacity
   0 included): margin inside the layout's safe area (touch_gap.h
   ico_touch_fps_corner), output pixels.  Returns 0 (the outputs untouched)
   when there is no touch layout. */
int ui_touch_safe_corner(const struct RdOverlayCtx *ctx, float margin, float *x, float *y);

#ifdef __cplusplus
}
#endif

#endif /* PORT_UI_TOUCH_UI_H */
