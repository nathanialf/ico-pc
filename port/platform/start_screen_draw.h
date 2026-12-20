/* start_screen_draw.h: the start-up screen drawn by the renderer, on the
 * presentation overlay (port/render/rd.h rd_set_present_overlay), from the
 * layout and rectangles of start_screen.h (the shaderless OpenGL screen,
 * port/rhi/gl/gl_start_screen.c, draws the same ones with clears).
 *
 * The window's screens (window_start.h) fill a StartView and present a
 * blank frame with start_screen_overlay as the overlay:
 *   - the start: the title letters' picture when one was offered
 *     (start_screen.h start_screen_offer_picture), else the word "ICO",
 *     centred; the thin bar at the bottom; the lines, if any, under the
 *     centre (things the player must do or wait for knowingly);
 *   - a change: its title line in place of the letters, its bar, its lines.
 * Nothing is drawn in the symbol's box (StartLayout.symbol).
 *
 * Renderer and UI font only: no SDL, so a test draws it through
 * rd_present_blank (port/render/test/start_screen_present_test.c). */
#ifndef PORT_PLATFORM_START_SCREEN_DRAW_H
#define PORT_PLATFORM_START_SCREEN_DRAW_H

#include "start_screen.h"

#ifdef __cplusplus
extern "C" {
#endif

struct RdOverlayCtx;

typedef struct StartView {
    int mode;          /* StartMode */
    double fraction;   /* the bar, 0..1 */
    const char *title; /* a change's title line (NULL: none) */
    const char *lines[START_SCREEN_LINES_MAX];
    int nLines;
    StartInsets insets; /* the safe area's insets in output pixels */
    uint64_t nowNs;     /* the draw's time, for the fade to the picture (0: none) */
    /* the music's symbol for this draw (start_screen.h start_screen_symbol,
       asked on the main thread by window_start_view) */
    int symbolShown, symbolOn;
    float symbolLevel;
    int symbolHasVolume; /* the level bar is drawn */
    int symbolVolume;    /* its level, thousandths (the game's Master volume) */
} StartView;

/* Before the present, on the presenting thread, outside the overlay
   callback: the picture in force (start_screen_picture) uploaded into a
   texture of its own when it is new. */
void start_screen_draw_prepare(void);
/* the overlay: user is the StartView */
void start_screen_overlay(const struct RdOverlayCtx *ctx, void *user);
/* the picture's texture freed (the start over, or the renderer about to
   be shut down) */
void start_screen_draw_forget(void);

/* The lines' drawer (the onboarding's styled text, port/ui/start_lettering.h): each
   line i of the text block, inside ui_begin_overlay, with its box's middle
   at grid (gx, gyMid), the grid size gsize the layout gives a line's text
   (StartLayout.textPx, not fitted) and the box's width maxW in grid x
   units; the drawer fits its own lettering into it.  NULL: ui_draw_text in
   the screen's own colour, shrunk to the box's width. */
typedef void (*StartLineDrawFn)(const char *text, float gx, float gyMid, float gsize, float maxW,
                                int index, void *user);
void start_screen_set_line_drawer(StartLineDrawFn fn, void *user);

/* the rectangles the last overlay drew, in output pixels (tests) */
int start_screen_draw_last_rects(StartRect *out, int max);
/* whether the last overlay drew the picture (1) or the word alone (0) (tests) */
int start_screen_draw_last_picture(void);
/* the picture's weight in the last start overlay, 0 the word alone, 1 the
   picture alone (start_screen_fade; tests) */
double start_screen_draw_last_weight(void);

#ifdef __cplusplus
}
#endif

#endif /* PORT_PLATFORM_START_SCREEN_DRAW_H */
