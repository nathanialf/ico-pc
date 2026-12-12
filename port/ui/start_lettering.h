/* start_lettering.h: the start-up screen's lines in the menus' lettering,
 * white letters with a white band (menu_font.h UI_RIM_WHITE), as the
 * screen's line drawer (port/platform/start_screen_draw.h
 * start_screen_set_line_drawer).  window_start.c installs it while the
 * start's screen is open; the change screens keep the plain text.
 *
 * The lines are the first start's: the picker's prompt, the copy and the
 * data phases, Android's "Press Back to stop" (docs/ANDROID.md, "First
 * start").  Each is drawn at the size whose capitals are those the layout
 * gives a line (start_screen.h StartLayout.textPx, the plain font's
 * capitals at the drawer's gsize), shrunk only when it is wider than its
 * box with the band; ctest start_lettering holds every language's lines to
 * at least UI_START_MIN_SCALE of that size at 16:9, 20:9 and 4:3.
 *
 * The menu text path needs the renderer's sheet shaders and a pipeline made
 * on first use: both exist whenever the renderer's drawer draws (the
 * shaders are made in the renderer's start with the rest, before any
 * screen of the renderer's; on OpenGL the shaderless screen draws until
 * then and has none of these lines).
 *
 * No game header (the platform's sources include it). */
#ifndef PORT_UI_START_LETTERING_H
#define PORT_UI_START_LETTERING_H

#ifdef __cplusplus
extern "C" {
#endif

/* the smallest share of a line's size the fit may shrink it to (below it a
   line would be hard to read on a phone held sideways) */
#define UI_START_MIN_SCALE 0.85f

/* the menu text size (y units) of a line whose capitals are capY y units,
   shrunk so the line and its band fit maxW x units; *scale (may be NULL)
   the shrink, 1 for none */
float ui_start_line_size(const char *text, float capY, float maxW, float *scale);

/* the line drawer (start_screen_draw.h StartLineDrawFn): line index's text
   in the white lettering, centred on (gx, gyMid) in its box maxW x units
   wide, its capitals the plain font's at gsize; logs the first line drawn
   and a line shrunk below UI_START_MIN_SCALE (once each a run) */
void ui_start_line_draw(const char *text, float gx, float gyMid, float gsize, float maxW, int index,
                        void *user);

/* the lines drawn since the start (tests) */
int ui_start_lines_drawn(void);

#ifdef __cplusplus
}
#endif

#endif /* PORT_UI_START_LETTERING_H */
