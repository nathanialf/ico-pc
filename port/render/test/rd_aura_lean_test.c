/* rd_aura_lean_test.c: the aura's paste's inside in floats (rd_aura_lean.h;
 * port/shaders/post_lean.hlsl POST_LEAN=3), the CPU parts.
 *
 *   testArithmetic  every step fx_aura_lean_ps computes in floats against the
 *                   integers fx_straight_aura_ps computes, over every value
 *                   it can take: the GS bilinear's step a + (((b - a) f) >> 4)
 *                   (a, b 0..255, f 0..15), MODULATE with TCC
 *                   min((t c) >> 7, 255) (t, c 0..255), the blend
 *                   clamp(((s - d) a >> 7) + d, 0, 255) (s, d, a 0..255),
 *                   PABE's select and FBA's bit (a 0..255)
 *   testPure        the switch's words, the slot's name, the module in the
 *                   shader table
 * No device. */
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "rd_aura_lean.h"
#include "shaders_gen.h"

static int s_fail;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__);                                   \
            fprintf(stderr, __VA_ARGS__);                                                          \
            fprintf(stderr, "\n");                                                                 \
            s_fail++;                                                                              \
        }                                                                                          \
    } while (0)

/* the float statements, as the entry writes them (32-bit floats) */
static float lerpF(float a, float b, float f16)
{
    volatile float d = (b - a) * f16;
    return a + floorf(d);
}

static float modF(float t, float c)
{
    volatile float p = t * c * 0.0078125f;
    const float q = floorf(p);
    return q < 255.0f ? q : 255.0f;
}

static float blendF(float s, float d, float a)
{
    volatile float k = a * 0.0078125f;
    volatile float p = (s - d) * k;
    float v = d + floorf(p);
    v = v < 0.0f ? 0.0f : v;
    return v > 255.0f ? 255.0f : v;
}

static void testArithmetic(void)
{
    uint64_t n = 0, bad = 0;
    for (int a = 0; a < 256; a++) {
        for (int b = 0; b < 256; b++) {
            for (int f = 0; f < 16; f++) {
                const int want = a + (((b - a) * f) >> 4); /* common.hlsli gs_bilerp's step */
                const float got = lerpF((float)a, (float)b, (float)f * 0.0625f);
                bad += got != (float)want;
                n++;
            }
        }
    }
    CHECK(bad == 0, "the bilinear step: %llu of %llu apart", (unsigned long long)bad,
          (unsigned long long)n);
    /* the bilinear's second step reads the first's results: every pair of
       0..255 values again (the steps stay within 0..255) */
    bad = 0;
    for (int t = 0; t < 256; t++) {
        for (int c = 0; c < 256; c++) {
            int want = (t * c) >> 7; /* fx_sprite.hlsl fx_tfx, TFX 0 with TCC */
            want = want < 255 ? want : 255;
            bad += modF((float)t, (float)c) != (float)want;
        }
    }
    CHECK(bad == 0, "MODULATE: %llu of 65536 apart", (unsigned long long)bad);
    bad = 0;
    n = 0;
    for (int s = 0; s < 256; s++) {
        for (int d = 0; d < 256; d++) {
            for (int a = 0; a < 256; a++) {
                int want = (((s - d) * a) >> 7) + d; /* gs_math.hlsli gs_blend_ch, 0x44 */
                want = want < 0 ? 0 : (want > 255 ? 255 : want);
                bad += blendF((float)s, (float)d, (float)a) != (float)want;
                n++;
            }
        }
    }
    CHECK(bad == 0, "the As blend: %llu of %llu apart", (unsigned long long)bad,
          (unsigned long long)n);
    /* PABE (Cs where As's MSB is clear) and FBA (As | 0x80) as the entry's
       selects on a < 128 */
    bad = 0;
    for (int a = 0; a < 256; a++) {
        const unsigned k = (unsigned)(((a >> 7) ^ 1) & 1); /* fx_straight.hlsl fxs_out */
        const bool low = (float)a < 128.0f;
        const float fba = low ? (float)a + 128.0f : (float)a;
        bad += (k != 0u) != low;
        bad += fba != (float)(a | 0x80);
    }
    CHECK(bad == 0, "PABE and FBA: %llu apart", (unsigned long long)bad);
}

static void testPure(void)
{
    CHECK(rd__aura_lean_env("0") == 0 && rd__aura_lean_env("1") == 1 &&
              rd__aura_lean_env("sabotage") == 2 && rd__aura_lean_env("") == -1,
          "ICO_RD_AURA_LEAN's words");
    CHECK(rd__aura_lean_fs_name(RD_FS_AURA_LEAN) != NULL &&
              strcmp(rd__aura_lean_fs_name(RD_FS_AURA_LEAN), RD_AURA_LEAN_NAME) == 0,
          "the slot's name");
    CHECK(rd__aura_lean_fs_name(RD_FS_FX_STRAIGHT_AURA) == NULL, "another slot named");
    CHECK(RD_FS_AURA_LEAN < RD_FS_SLOTS, "the slot inside the arrays");
    CHECK(ico_find_shader(RD_AURA_LEAN_NAME) != NULL, "%s in the shader table", RD_AURA_LEAN_NAME);
    CHECK(strcmp(rd__aura_lean_why_text(RD_ALN_WHY_NONE), "?") != 0 &&
              strcmp(rd__aura_lean_why_text(RD_ALN_WHY_COUNT), "?") == 0,
          "the reasons' words");
}

int main(void)
{
    testArithmetic();
    testPure();
    if (s_fail) {
        fprintf(stderr, "rd_aura_lean_test: %d failure(s)\n", s_fail);
        return 1;
    }
    printf("rd_aura_lean_test: ok\n");
    return 0;
}
