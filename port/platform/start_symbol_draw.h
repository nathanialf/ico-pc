/* start_symbol_draw.h: the start-up screen's speaker symbol drawn by the
 * renderer (start_screen.h, the symbol), with the flat shapes of
 * port/ui/ui_prims.h on the presentation overlay.
 *
 * In box (output pixels), a square of side s from its top left, in
 * fractions of s: the body a rectangle (0.10..0.30 x 0.36..0.64), the cone a
 * quad widening from it to x 0.52 (0.14..0.86); On: two sound arcs about
 * the cone's mouth (0.52, 0.50), radius 0.17 and 0.32, 0.07 thick, each
 * through about 90 degrees; Off: no arcs, a slash 0.08 thick from (0.12,
 * 0.12) to (0.88, 0.88) over a black band 0.20 thick that cuts it out of
 * the speaker.  Grey at level (0..1 of white), opaque. */
#ifndef PORT_PLATFORM_START_SYMBOL_DRAW_H
#define PORT_PLATFORM_START_SYMBOL_DRAW_H

#include "start_screen.h"

#ifdef __cplusplus
extern "C" {
#endif

/* inside the overlay callback (before the font's overlay): the symbol in
   box on an outW x outH output */
void start_symbol_draw(const StartRectI *box, int on, float level, uint32_t outW, uint32_t outH);
/* the same for the volume bars in box (StartLayout.volume): the bars of
   start_volume_bar as flat rectangles, the first `step` at their heights
   when on, the rest (all when off) stubs; the symbol's grey at level */
void start_volume_draw(const StartRectI *box, int step, int on, float level, uint32_t outW,
                       uint32_t outH);

#ifdef __cplusplus
}
#endif

#endif /* PORT_PLATFORM_START_SYMBOL_DRAW_H */
