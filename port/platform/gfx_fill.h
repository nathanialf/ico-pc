/*
 * port/platform/gfx_fill.h
 *
 * A test picture by the clock ("the fill test"), for the start-up check of
 * a way to the graphics device (gfx_check.h, card_route.h): in a context of
 * its own on the window, into a texture of the game's SCENE size (512x448),
 * ICO_GFX_FILL_UPLOADS texture uploads of 64x64 texels, each into the
 * texture the draw before sampled and followed by a draw, then
 * ICO_GFX_FILL_LAYERS textured, blended layers, ended by reading one pixel
 * back; the whole round timed with the monotonic clock, the least of three
 * kept.  The layers' and the uploads' own shares (each alone, less an empty
 * round) are given beside it for the log.
 *
 * Why uploads: the game's pictures carry them (7 to 21 a picture at the
 * logo), and through a virtual device each is an exchange with the other
 * side.  In the project's replica, with the virtual device on a host
 * driver that took 12 ms for an upload of 16 texels, the layers alone took
 * 0.2 to 0.6 ms against the processor's 25 ms while the game drew 4.5
 * pictures a second there against 23.6 with the processor: a test of the
 * pixels alone accepted a way that was five times slower in the game.
 *
 * Why not the rate card's figures (port/render/rd_ratecard.h): they come
 * from the device's own timer, which Mesa's drivers do not agree on (in the
 * project's replica llvmpipe gave a textured pixel 1.45 ns under OpenGL ES
 * and 22.7 ns under OpenGL for the same draw; virgl's OpenGL gave no time
 * at all).
 *
 * OpenGL and OpenGL ES through SDL's entry points (no link-time library);
 * the caller's SDL GL attributes are left as it set them.
 */
#ifndef ICO_PLATFORM_GFX_FILL_H
#define ICO_PLATFORM_GFX_FILL_H

#include <stddef.h>

#define ICO_GFX_FILL_LAYERS 64
#define ICO_GFX_FILL_UPLOADS 16
#define ICO_GFX_FILL_UPLOAD_SIDE 64
#define ICO_GFX_FILL_W 512
#define ICO_GFX_FILL_H 448

struct SDL_Window;

typedef struct IcoGfxFill {
    double fillMs;      /* the whole test picture: uploads, layers and the read */
    double layersMs;    /* the layers alone, less an empty round; not under 0 */
    double uploadsMs;   /* the uploads (with their draws) alone, less an empty round */
    double withoutMs;   /* an empty round: the clear and the read */
    char renderer[160]; /* GL_RENDERER of the test's context */
} IcoGfxFill;

/* 0 with out filled; -1 with why (no context, a shader that does not
   compile, a target that is not complete).  es: an OpenGL ES 3.0 context,
   else OpenGL 3.3 core. */
int ico_gfx_fill(struct SDL_Window *window, int es, IcoGfxFill *out, char *why, size_t size);

#endif /* ICO_PLATFORM_GFX_FILL_H */
