/* gl_es_pixels.c: OpenGL ES read-back plans and the CPU narrowing
 * (gl_es_pixels.h).  No GL call. */
#include "gl_es_pixels.h"
#include <string.h>

/* the GL enums the plans name (no GL header: the CPU test builds on every
   host); their values are the OpenGL registry's */
enum {
    GL_ES_PIX_RED = 0x1903,
    GL_ES_PIX_RED_INTEGER = 0x8D94,
    GL_ES_PIX_RGBA = 0x1908,
    GL_ES_PIX_RGBA_INTEGER = 0x8D99,
    GL_ES_PIX_BGRA = 0x80E1,
    GL_ES_PIX_UNSIGNED_BYTE = 0x1401,
    GL_ES_PIX_UNSIGNED_INT = 0x1405,
    GL_ES_PIX_FLOAT = 0x1406,
    GL_ES_PIX_HALF_FLOAT = 0x140B
};

GlEsPixPlan gl_es_pix_plan(unsigned format, unsigned type, uint32_t texelBytes, bool integer,
                           unsigned implFormat, unsigned implType)
{
    GlEsPixPlan p;
    memset(&p, 0, sizeof(p));
    p.texel = texelBytes;
    p.channels = (format == GL_ES_PIX_RED || format == GL_ES_PIX_RED_INTEGER) ? 1u : 4u;
    /* the pair OpenGL ES guarantees for this kind of colour buffer */
    unsigned gf = GL_ES_PIX_RGBA, gt = GL_ES_PIX_UNSIGNED_BYTE;
    GlEsPixWide wide = GL_ES_PIX_BYTES;
    uint32_t wideTexel = 4u;
    if (integer) {
        gf = GL_ES_PIX_RGBA_INTEGER;
        gt = GL_ES_PIX_UNSIGNED_INT;
        wide = GL_ES_PIX_WORDS;
        wideTexel = 16u;
    } else if (type == GL_ES_PIX_HALF_FLOAT || type == GL_ES_PIX_FLOAT) {
        gf = GL_ES_PIX_RGBA;
        gt = GL_ES_PIX_FLOAT;
        wide = GL_ES_PIX_FLOATS;
        wideTexel = 16u;
    }
    const bool own = (format == gf && type == gt) ||
                     (implFormat != 0u && format == implFormat && type == implType);
    if (own) {
        p.wide = GL_ES_PIX_TIGHT;
        p.format = format;
        p.type = type;
        p.readTexel = texelBytes;
        return p;
    }
    p.wide = wide;
    p.format = gf;
    p.type = gt;
    p.readTexel = wideTexel;
    p.swapRB = format == GL_ES_PIX_BGRA;
    return p;
}

uint16_t gl_es_half_from_float(float f)
{
    uint32_t x;
    memcpy(&x, &f, sizeof x);
    const uint32_t sign = (x >> 16) & 0x8000u;
    const uint32_t exp = (x >> 23) & 0xFFu;
    uint32_t man = x & 0x7FFFFFu;
    if (exp == 0xFFu) { /* infinity, NaN (kept quiet) */
        return (uint16_t)(sign | 0x7C00u | (man ? 0x200u | (man >> 13) : 0u));
    }
    const int e = (int)exp - 127 + 15;
    if (e >= 0x1F) {
        return (uint16_t)(sign | 0x7C00u); /* too large: infinity */
    }
    if (e <= 0) {
        if (e < -10) {
            return (uint16_t)sign; /* below the smallest subnormal */
        }
        man |= 0x800000u;
        const uint32_t shift = (uint32_t)(14 - e);
        uint32_t h = man >> shift;
        const uint32_t rem = man & ((1u << shift) - 1u), half = 1u << (shift - 1u);
        if (rem > half || (rem == half && (h & 1u))) {
            h++;
        }
        return (uint16_t)(sign | h);
    }
    uint32_t h = ((uint32_t)e << 10) | (man >> 13);
    const uint32_t rem = man & 0x1FFFu;
    if (rem > 0x1000u || (rem == 0x1000u && (h & 1u))) {
        h++; /* may carry into the exponent: still right (up to infinity) */
    }
    return (uint16_t)(sign | h);
}

void gl_es_pix_narrow(const GlEsPixPlan *p, const uint8_t *wide, size_t widePitch, uint32_t w,
                      uint32_t h, uint8_t *dst, size_t dstPitch)
{
    for (uint32_t y = 0; y < h; y++) {
        const uint8_t *s = wide + (size_t)y * widePitch;
        uint8_t *d = dst + (size_t)y * dstPitch;
        if (p->wide == GL_ES_PIX_TIGHT) {
            memcpy(d, s, (size_t)w * p->texel);
            continue;
        }
        const uint32_t comp = p->channels ? p->texel / p->channels : 0u;
        for (uint32_t x = 0; x < w; x++, s += p->readTexel, d += p->texel) {
            switch (p->wide) {
            case GL_ES_PIX_BYTES:
                if (p->swapRB) {
                    d[0] = s[2];
                    d[1] = s[1];
                    d[2] = s[0];
                    d[3] = s[3];
                } else {
                    memcpy(d, s, p->channels);
                }
                break;
            case GL_ES_PIX_FLOATS:
                for (uint32_t c = 0; c < p->channels; c++) {
                    float f;
                    memcpy(&f, s + 4u * c, 4);
                    const uint16_t half = gl_es_half_from_float(f);
                    memcpy(d + 2u * c, &half, 2);
                }
                break;
            case GL_ES_PIX_WORDS:
                for (uint32_t c = 0; c < p->channels; c++) {
                    uint32_t v;
                    memcpy(&v, s + 4u * c, 4);
                    if (comp == 1u) {
                        d[c] = (uint8_t)v;
                    } else if (comp == 2u) {
                        const uint16_t v16 = (uint16_t)v;
                        memcpy(d + 2u * c, &v16, 2);
                    } else {
                        memcpy(d + 4u * c, &v, 4);
                    }
                }
                break;
            case GL_ES_PIX_TIGHT:
            default:
                break;
            }
        }
    }
}

void gl_es_pix_swap_rb(const uint8_t *src, size_t srcPitch, uint32_t w, uint32_t h, uint8_t *dst,
                       size_t dstPitch)
{
    for (uint32_t y = 0; y < h; y++) {
        const uint8_t *s = src + (size_t)y * srcPitch;
        uint8_t *d = dst + (size_t)y * dstPitch;
        for (uint32_t x = 0; x < w; x++, s += 4, d += 4) {
            const uint8_t b = s[0], r = s[2];
            d[0] = r;
            d[1] = s[1];
            d[2] = b;
            d[3] = s[3];
        }
    }
}
