/*
 * port/ui/ui_prims.h
 *
 * Flat shapes on the presentation overlay: untextured triangles in
 * output pixels through rd_overlay_prims (port/render/rd.h), batched.
 * The touch overlay draws its controls with these (touch_ui.c) and the
 * start-up screen its speaker symbol (port/platform/start_symbol_draw.c).
 *
 * A UiPrims is the caller's batch and its mapping: a point (x, y) of the
 * caller's units lands at output pixel (x * kx, y * ky), clamped to
 * (maxX, maxY) in 12.4 fixed point; a colour is GS units (0x80 full), its
 * alpha scaled by opacity * alpha.  Blend: RD_BLEND_LERP_AS.
 */
#ifndef PORT_UI_UI_PRIMS_H
#define PORT_UI_UI_PRIMS_H

#include <stdint.h>

#include "rd.h"

#ifdef __cplusplus
extern "C" {
#endif

#define UI_PRIMS_SEGMENTS 32
#define UI_PRIMS_BATCH 960 /* vertices, a multiple of 3 */

typedef struct UiPrims {
    RdScreenVtx v[UI_PRIMS_BATCH];
    uint32_t n;
    float kx, ky;     /* the caller's units to output pixels */
    float maxX, maxY; /* the output, 12.4 */
    float opacity;
    float alpha; /* the shape being drawn: its own opacity */
    float cosT[UI_PRIMS_SEGMENTS + 1], sinT[UI_PRIMS_SEGMENTS + 1];
    int tables;
} UiPrims;

/* p ready for a draw: nothing batched, the mapping, opacity and alpha 1,
   the circle tables made */
void ui_prims_begin(UiPrims *p, float kx, float ky, float maxX16, float maxY16);
/* the circle tables (once) */
void ui_prims_tables(UiPrims *p);
/* the batch drawn */
void ui_prims_flush(UiPrims *p);
/* an output pixel in 12.4, clamped to 0..max16 */
int32_t ui_prims_fix16(float px, float max16);

void ui_prims_tri(UiPrims *p, float x0, float y0, float x1, float y1, float x2, float y2,
                  const uint8_t c[4]);
void ui_prims_quad(UiPrims *p, float x0, float y0, float x1, float y1, float x2, float y2, float x3,
                   float y3, const uint8_t c[4]);
void ui_prims_rect(UiPrims *p, float x0, float y0, float x1, float y1, const uint8_t c[4]);
/* a rect's border, th thick, inside it */
void ui_prims_frame(UiPrims *p, float x0, float y0, float x1, float y1, float th,
                    const uint8_t c[4]);
void ui_prims_disc(UiPrims *p, float cx, float cy, float r, const uint8_t c[4]);
/* a ring of radius r (its middle), th thick */
void ui_prims_ring(UiPrims *p, float cx, float cy, float r, float th, const uint8_t c[4]);
/* the part of that ring from angle a0 to a1 (radians, a0 < a1; 0 is +x, y
   down), in steps of at most the tables' */
void ui_prims_arc(UiPrims *p, float cx, float cy, float r, float th, float a0, float a1,
                  const uint8_t c[4]);
/* a line from (x0, y0) to (x1, y1), th thick */
void ui_prims_line(UiPrims *p, float x0, float y0, float x1, float y1, float th,
                   const uint8_t c[4]);

#ifdef __cplusplus
}
#endif

#endif /* PORT_UI_UI_PRIMS_H */
