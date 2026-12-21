/*
 * port/platform/gfx_fill.h
 *
 * A fill test by the clock, for the start-up check of a way to the graphics
 * device (gfx_check.h, card_route.h): ICO_GFX_FILL_LAYERS textured, blended
 * layers of the game's SCENE size (512x448) drawn into a texture in a
 * context of its own on the window, ended by reading one pixel back, timed
 * with the monotonic clock; the same without the layers is taken off, so
 * what is left is the layers' own cost and not the way's fixed cost of one
 * exchange with the device.  The least of three is kept.
 *
 * Why not the rate card's figures (port/render/rd_ratecard.h): they come
 * from the device's own timer, which Mesa's drivers do not agree on (in the
 * project's replica llvmpipe gave a textured pixel 1.45 ns under OpenGL ES
 * and 22.7 ns under OpenGL for the same draw; virgl's OpenGL gave no time
 * at all), and the card's time by the clock is mostly its exchanges with
 * the device (a replay with nothing drawn took 7 ms through the virtual
 * device), which a play picture has few of.  What tells a graphics chip
 * from a processor is the pixels filled, and this measures only that.
 *
 * OpenGL and OpenGL ES through SDL's entry points (no link-time library);
 * the caller's SDL GL attributes are left as it set them.
 */
#ifndef ICO_PLATFORM_GFX_FILL_H
#define ICO_PLATFORM_GFX_FILL_H

#include <stddef.h>

#define ICO_GFX_FILL_LAYERS 64
#define ICO_GFX_FILL_W 512
#define ICO_GFX_FILL_H 448

struct SDL_Window;

typedef struct IcoGfxFill {
    double fillMs;      /* the layers' own time: withMs - withoutMs, not under 0 */
    double withMs;      /* the least of three with the layers */
    double withoutMs;   /* the least of three without */
    char renderer[160]; /* GL_RENDERER of the test's context */
} IcoGfxFill;

/* 0 with out filled; -1 with why (no context, a shader that does not
   compile, a target that is not complete).  es: an OpenGL ES 3.0 context,
   else OpenGL 3.3 core. */
int ico_gfx_fill(struct SDL_Window *window, int es, IcoGfxFill *out, char *why, size_t size);

#endif /* ICO_PLATFORM_GFX_FILL_H */
