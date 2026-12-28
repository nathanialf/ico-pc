/*
 * port/ui/ui_fps.h
 *
 * The Frame rate counter (Options > Display, [video] show_fps): the
 * presented frames per second as small text in the top-left corner of the
 * screen (the whole output, not the 4:3 picture), on the presenter's top
 * layer (ui_host.c hostOverlayTop): at the output's resolution, never
 * through the CRT filter, never mirrored.  One text draw per present, no
 * background: the menus' lettering with its dark outline by default
 * (UI_FPS_OUTLINE_DEFAULT below), or the plain font's white letters.
 *
 * The number is made here from the window's calls (port/platform/fps_counter.h:
 * the presents over the last second or more, the 10 s log line's
 * "presents/s"): window_host.c's pace_log calls ui_fps_tick, its present
 * calls ui_fps_present.  Nothing is drawn until the first second has given a
 * number.  The counting runs whether or not the option is on.
 *
 * Where: the corner, a margin in (1.2 % of the output's height).  While the
 * touch controls' layout is there the corner is Left 2's, so the counter
 * stands on the top edge between the D-pad's Up key and Select, where the
 * default layout has no control (touch_ui.h ui_touch_top_gap), shrunk to
 * fit that stretch.  The text is 3.5 % of the output's height (at least 18
 * pixels).
 *
 * Log: "window: frame rate counter on (with the menu outline)" (or "(plain)")
 * or "off" when the option changes (and "on" at the start when it is on);
 * "window: frame rate counter: its
 * second started again after time the game was not presenting ..." with
 * the count so far, the first 8 times and then every 100th.
 */
#ifndef PORT_UI_UI_FPS_H
#define PORT_UI_UI_FPS_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct RdOverlayCtx;

/* every pace of the window (window_host.c pace_log), now_ns on SDL's
   monotonic clock */
void ui_fps_tick(uint64_t now_ns);
/* a present made (window_host.c, with interpolation on) */
void ui_fps_present(void);
/* the game was not presenting for a while (window_host.c: the app back in
   the foreground, a pause of the host such as a swapchain made again, a
   capture written): the next tick starts the counter's second again and
   keeps the number shown (fps_counter.h fps_gap); the renderer is told
   too (rd.h rd_perf_idle_note: a GPU counter restart across the gap is not
   a sign of a reset).  Any thread. */
void ui_fps_gap(void);

/* The counter on the output, or a faster game's mark (ui_host.c's top overlay
   callback, when the option is on or the game runs faster), in the form
   ui_fps_outlined says. */
void ui_fps_draw_overlay(const struct RdOverlayCtx *ctx);

/* The speed the game runs at (port/platform/window_speed.h): above 1 its mark
   ("2x") stands in the counter's place, after the number while the counter
   is on, alone while it is off. */
void ui_fps_set_speed(int speed);
int ui_fps_speed(void);
/* The words: "60 fps", "60 fps  2x", "2x", or "" (n 0: no number; speed 1:
   no mark). */
void ui_fps_words(char *buf, size_t size, int n, int speed);

/* The counter's form (ui_fps_text.c).  1: the menus' lettering, light
   letters in the menus' dark outline (menu_font.h ui_draw_menu_text, as the
   popups have it), so the number reads over a picture of the same light
   colour; 0: the plain font's white letters without an outline
   (font.h ui_draw_text).  The default of every build is this constant, the
   one place it is set; a release candidate's build reads the test word
   ICO_UI_FPS_OUTLINE=0|1 in its place (no config key), for the phone's
   measurement of the two forms (the bench's rows "the frame rate counter
   ...", docs/port/ANDROID_DIAGNOSTICS_BENCH.md). */
#define UI_FPS_OUTLINE_DEFAULT 1

/* the form in force: UI_FPS_OUTLINE_DEFAULT, or a release candidate's
   ICO_UI_FPS_OUTLINE (read once, logged once when set) */
int ui_fps_outlined(void);
/* the counter's text at (x, y) on the overlay's grid, em size (y units),
   its top-left corner the anchor, in the form outlined (1 the menus'
   lettering, 0 the plain font); and its width in x units.  Between
   ui_begin_overlay and ui_end_overlay. */
void ui_fps_text_draw(float x, float y, float size, const char *text, int outlined);
float ui_fps_text_measure(float size, const char *text, int outlined);
/* The counter showing the number n in the form outlined, where
   ui_fps_draw_overlay puts it (the rc bench's frame rate counter rows draw
   it over the bench's picture with this: port/platform/window_bench.c). */
void ui_fps_draw_counter(const struct RdOverlayCtx *ctx, int n, int outlined);

#ifdef __cplusplus
}
#endif

#endif /* PORT_UI_UI_FPS_H */
