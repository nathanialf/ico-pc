/*
 * port/ui/settings_pads.h
 *
 * Options > Controls > Button pictures ([input] button_pictures,
 * port/game/options.h): the row's value text and stepping, and the
 * resolution of the set the menus, the prompts, photo mode and the touch
 * screen draw (port/ui/pad_glyphs.h), once a frame.  settings.c builds the
 * page and calls these from its case lines; they live in their own file so
 * settings.c stays under the repository's 256 KiB file cap.
 *
 * Every call on the thread that draws the menus (pad_glyphs.h's rule).
 */
#ifndef PORT_UI_SETTINGS_PADS_H
#define PORT_UI_SETTINGS_PADS_H

#ifdef __cplusplus
extern "C" {
#endif

/* The style in force, once a frame before the frame's first picture (the
   host's ui_host_vsync, port/ui/ui_host.c, and at ui_host_init): the
   option's set, or under Auto the kind of the controller pressed last
   (port/input/input.h ico_input_last_pad_kind: Xbox, Nintendo, else
   PlayStation; the keyboard, the mouse and the touch screen give
   PlayStation; Wii Classic Controller is never Auto's).  Calls
   pad_glyphs_set_style with it every time (cheap; it lets another set's
   pictures go) and logs a change of the style or of where it came from,
   the first 8 then every 100th:
   "controls: button pictures: Xbox (Auto, the last pad used), change 2".
   Then the full-pull pictures, piece by piece (pad_glyphs.h's ten:
   Cross, Circle, Square, Triangle, L1, R1, L2, R2, L3, R3): a piece shows
   the full-pull L (R) picture, pad_glyphs_set_source_override, when ALL
   hold: Trigger stages is On ([input] trigger_stages), the last press came
   from a controller (port/input/input.h ico_input_last_press_from_pad: a
   key, a mouse button or a touch ends it, a controller's press brings it
   back) and the first controller source of the PS2 button the piece
   stands for (input.h ico_bindings_pad_first_source) is lefttrigger_full
   (righttrigger_full); whatever the style in force (PlayStation too) and
   whatever the controller.  Otherwise its override is cleared.  The
   prompts (layout_ext.c) and photo mode (photo_ui.c) draw it; the touch
   buttons (touch_ui.c) and the Remap page do not.  One line a change, the
   first 16 then every 100th:
   "controls: button pictures: R1 shows the full-pull R picture
   (righttrigger_full is its first controller button, Trigger stages On),
   change 1", and when it ends, with why: "controls: button pictures: R1
   shows its own picture again, not the full-pull R picture (Trigger stages
   Off), change 2" (or "its first controller button is no full pull", or
   "the keyboard, the mouse or the touch screen was used last").
   Returns the style (IcoPadGlyphStyle). */
int ui_settings_pads_frame(void);
/* The row's choice in force, ICO_BUTTON_PICTURES_* (options.h): the
   option's, but a set that cannot be drawn whole (pad_glyphs_set_complete)
   reads as Auto, logged once a set:
   "controls: button pictures: Xbox is not a complete set: Auto". */
int ui__pads_choice(void);
/* UI_OPT_BUTTON_PICTURES's value text: "Auto (Xbox)" (the set Auto
   resolves to now), "PlayStation", "Xbox", "Nintendo",
   "Wii Classic Controller" (the names are not translated); buf holds the
   composed Auto text */
const char *ui__pads_text(char *buf, unsigned size);
/* Left/Right on the row: Auto, PlayStation, Xbox, Nintendo, Wii Classic
   Controller around, a set that is not complete skipped; writes [input]
   button_pictures in memory (the page's leaving saves) and resolves at
   once */
void ui__pads_step(int dir);
/* Tests: the changes ui_settings_pads_frame has logged, and a fresh start
   (no style resolved yet, the counts and the once-a-set lines forgotten) */
unsigned ui__pads_changes(void);
void ui__pads_reset(void);
/* Tests: the full-pull picture piece glyph shows (PAD_GLYPHS_SRC_*), the
   changes counted (logged or not) and the last change's line without its
   count ("" before the first); ui__pads_reset forgets them and clears the
   overrides */
int ui__pads_full_pull(int glyph);
unsigned ui__pads_full_changes(void);
const char *ui__pads_full_line(void);

#ifdef __cplusplus
}
#endif

#endif /* PORT_UI_SETTINGS_PADS_H */
