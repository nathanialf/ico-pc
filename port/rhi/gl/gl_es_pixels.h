/* gl_es_pixels.h: OpenGL ES's read-back formats and the CPU side of the
 * reads and uploads it does not take as they are.
 *
 * OpenGL ES's glReadPixels guarantees one format and type per kind of colour
 * buffer (RGBA / UNSIGNED_BYTE for normalized, RGBA_INTEGER / UNSIGNED_INT
 * for unsigned integer, RGBA / FLOAT for floating point) and the
 * implementation's own pair (GL_IMPLEMENTATION_COLOR_READ_FORMAT / _TYPE,
 * per framebuffer); desktop OpenGL takes the texture's own.  A read is tight
 * (the texture's format and type, as on desktop) where one of those is the
 * texture's own pair, else wide (the guaranteed pair) and narrowed here to
 * the texture's own bytes: R8 from RGBA bytes, RGBA16F from floats (exact:
 * every value came from a half), the integer formats from 32-bit words,
 * BGRA8 from RGBA bytes swapped.  OpenGL ES uploads BGRA only into a BGRA
 * texture, so a BGRA8 upload (stored as RGBA8) is swapped here first.
 *
 * Pure: no GL call (the enums from SDL's header); the CPU test
 * rhi_gl_es_needs checks every format of the backend's table. */
#ifndef PORT_RHI_GL_GL_ES_PIXELS_H
#define PORT_RHI_GL_GL_ES_PIXELS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum GlEsPixWide {
    GL_ES_PIX_TIGHT = 0, /* read as the texture's own format and type */
    GL_ES_PIX_BYTES,     /* RGBA / UNSIGNED_BYTE, narrowed */
    GL_ES_PIX_FLOATS,    /* RGBA / FLOAT, narrowed to halves */
    GL_ES_PIX_WORDS      /* RGBA_INTEGER / UNSIGNED_INT, narrowed */
} GlEsPixWide;

typedef struct GlEsPixPlan {
    GlEsPixWide wide;
    unsigned format, type; /* the pair glReadPixels is given */
    uint32_t readTexel;    /* bytes per texel of that read */
    uint32_t texel;        /* bytes per texel the caller wants (the texture's) */
    uint32_t channels;     /* the texture's: 1 (R) or 4 */
    bool swapRB;           /* BGRA8 from RGBA bytes */
} GlEsPixPlan;

/* The read of a colour texture of transfer format/type (GlFormat.format,
 * .type), texelBytes and integer, given the framebuffer's implementation
 * pair (0, 0 when unknown). */
GlEsPixPlan gl_es_pix_plan(unsigned format, unsigned type, uint32_t texelBytes, bool integer,
                           unsigned implFormat, unsigned implType);

/* w x h texels of a wide read (rows widePitch bytes apart) into the
 * texture's own bytes (rows dstPitch apart).  A tight plan copies rows. */
void gl_es_pix_narrow(const GlEsPixPlan *p, const uint8_t *wide, size_t widePitch, uint32_t w,
                      uint32_t h, uint8_t *dst, size_t dstPitch);

/* An IEEE half of a float, round to nearest even (infinities, NaN, the
 * subnormals); exact for any float that came from a half. */
uint16_t gl_es_half_from_float(float f);

/* B and R swapped in w x h BGRA8 texels (rows srcPitch apart) into RGBA8
 * texels (rows dstPitch apart): an upload's bytes. */
void gl_es_pix_swap_rb(const uint8_t *src, size_t srcPitch, uint32_t w, uint32_t h, uint8_t *dst,
                       size_t dstPitch);

#endif /* PORT_RHI_GL_GL_ES_PIXELS_H */
