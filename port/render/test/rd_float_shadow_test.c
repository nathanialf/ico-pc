/* rd_float_shadow_test.c (rd_float_shadow, rd_float_shadow_sabotage): the
 * float bodies of port/shaders/fog_float.hlsl and sprite_straight.hlsl
 * SS_FLOAT mirrored in C, statement for statement in 32-bit float (no
 * contraction: the build's -ffp-contract=off), against the integer forms
 * they stand for, the shaders' own functions included from the shader
 * sources (common.hlsli gs_bayer8, gs_fog_channel; gs_math.hlsli
 * gs_tfx_mod, which gs_tfx_modulate4 applies per channel) and
 * fog_straight_ps's Z statements, over the input ranges that matter
 * (docs/port/RENDER_PERF_3.md "The shadow composites and the fog in float"):
 *   the fog's GS Z from the depth: every float x = d / scale from 0 to
 *     4294967040 (the clamp's top), the linear branch's index and fraction;
 *     every float d of the top band (1 - 1/256 .. 1.0, its wrap at 1.0);
 *   min(Z, Zs) on the pairs: Zs at its edges and drawn values, Z beside it;
 *   the channel: every f, mul and dither b with lo, hi at their edges and
 *     4 million drawn (lo, hi, f, mul, b);
 *   the Bayer cell: every pixel in -64 .. 63 on both axes (either sign);
 *   the composite: every texel and colour byte through MODULATE; the kept
 *     decision of the twin's order (the alpha test first, then the
 *     snapshot) against today's one OR, over every texel alpha, colour
 *     alpha, reference and snapshot bit;
 *   the switches' words.
 * --all: the linear Z over every float pattern (by hand; the ctest
 * samples it).
 * --sabotage: the channel's floor made a rounding to nearest, which the
 * channel's check must catch (the program then exits 0 only if it did). */
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "rd_float_shadow.h"
/* the shaders' integer functions, compiled as C (ICO_GS_MATH_C) */
#include "test/hlsl_shim.h"
#include "gs_math.hlsli"
#include "common.hlsli"

static bool s_sabotage, s_all;
static uint64_t s_fail, s_cases;

static void check(bool ok, const char *what, double a, double b)
{
    s_cases++;
    if (!ok) {
        if (s_fail < 8) {
            fprintf(stderr, "rd_float_shadow_test: %s: %.9g (float) against %.9g (integer)\n", what,
                    a, b);
        }
        s_fail++;
    }
}

/* ---- the fog's Z: (h, l) from the float form, Z from the integer form */

static void zLinFloat(float d, float scale, float *h, float *l)
{
    float x = d / scale;
    x = floorf(fminf(fmaxf(x, 0.0f), 4294967040.0f));
    *h = floorf(x * (1.0f / 65536.0f));
    *l = x - 65536.0f * *h;
}

static uint32_t zLinInt(float d, float scale)
{
    float x = d / scale;
    x = fminf(fmaxf(x, 0.0f), 4294967040.0f);
    return (uint32_t)x;
}

static void zTopFloat(float d, float *h, float *l)
{
    const float band = 1.0f - 1.0f / 256.0f;
    const float v = floorf(fmaxf(d - band, 0.0f) * 16777216.0f);
    const float vh = floorf(v * (1.0f / 65536.0f));
    *h = vh != 0.0f ? 0.0f : 65535.0f;
    *l = v - 65536.0f * vh;
}

static uint32_t zTopInt(float d)
{
    const float band = 1.0f - 1.0f / 256.0f;
    return 0xFFFF0000u + (uint32_t)(fmaxf(d - band, 0.0f) * 16777216.0f);
}

static void pairCheck(float h, float l, uint32_t z, const char *what)
{
    check(h == (float)(z >> 16) && l == (float)(z & 0xFFFFu), what, h * 65536.0 + l, z);
}

static void zChecks(void)
{
    /* every float x from 0 to the clamp's top, as d = x at scale 1.0 (the
       division the same expression in both forms) */
    uint32_t top;
    const float t = 4294967040.0f;
    memcpy(&top, &t, 4);
    /* --all: every pattern (1.33e9, about 17 s at -O2: run by hand, its
       result in RENDER_PERF_3.md); the ctest: every 61st pattern and every
       pattern within 512 of each power of two (each exponent's edges) */
    for (uint32_t b = 0; b <= top;
         b += (s_all || (b & 0x7FFFFFu) < 512u || (b & 0x7FFFFFu) >= 0x7FFFFFu - 512u) ? 1u : 61u) {
        float x;
        memcpy(&x, &b, 4);
        float h, l;
        zLinFloat(x, 1.0f, &h, &l);
        const uint32_t z = zLinInt(x, 1.0f);
        if (h != (float)(z >> 16) || l != (float)(z & 0xFFFFu)) {
            pairCheck(h, l, z, "linear Z");
        } else {
            s_cases++;
        }
    }
    /* the clamp's both sides and other scales */
    static const float kScale[] = {1.0f / 16777216.0f, 2.3283064e-10f, 1.4e-10f, 3.0e-7f};
    static const float kD[] = {-1.0f, 0.0f, 1e-30f, 0.25f, 0.5f, 0.99f, 0.996f, 1.0f, 2.0f};
    for (unsigned s = 0; s < sizeof(kScale) / sizeof(kScale[0]); s++) {
        for (unsigned k = 0; k < sizeof(kD) / sizeof(kD[0]); k++) {
            float h, l;
            zLinFloat(kD[k], kScale[s], &h, &l);
            pairCheck(h, l, zLinInt(kD[k], kScale[s]), "linear Z, a scale");
        }
    }
    /* every float d of the top band, and 1.0 (Z wraps to 0) */
    const float band = 1.0f - 1.0f / 256.0f;
    for (float d = band; d <= 1.0f; d = nextafterf(d, 2.0f)) {
        float h, l;
        zTopFloat(d, &h, &l);
        pairCheck(h, l, zTopInt(d), "top band Z");
    }
}

/* ---- min(Z, Zs) on the pairs */

static uint32_t s_rng = 0x12345678u;

static uint32_t rnd(void)
{
    s_rng ^= s_rng << 13;
    s_rng ^= s_rng >> 17;
    s_rng ^= s_rng << 5;
    return s_rng;
}

static void minOne(uint32_t z, uint32_t zs)
{
    float h = (float)(z >> 16), l = (float)(z & 0xFFFFu);
    const float hs = (float)(zs >> 16), ls = (float)(zs & 0xFFFFu);
    const bool below = h < hs ? true : (h == hs && l < ls);
    h = below ? h : hs;
    l = below ? l : ls;
    const uint32_t m = z < zs ? z : zs;
    /* the index and the fraction the entry reads */
    const float idx = h - 256.0f * floorf(h * (1.0f / 256.0f));
    const float f = floorf(l * (1.0f / 256.0f));
    check(idx == (float)((m >> 16) & 0xFFu) && f == (float)((m >> 8) & 0xFFu), "min(Z, Zs)",
          idx * 256.0 + f, (m >> 8) & 0xFFFFu);
}

static void minChecks(void)
{
    static const uint32_t kEdge[] = {0u,          1u,          0xFFu,       0x100u,
                                     0xFFFFu,     0x10000u,    0x10001u,    0xFFFFFFu,
                                     0x1000000u,  0x7FFFFFFFu, 0x80000000u, 0xFFFEFFFFu,
                                     0xFFFF0000u, 0xFFFF0001u, 0xFFFFFFFEu, 0xFFFFFFFFu};
    const unsigned ne = sizeof(kEdge) / sizeof(kEdge[0]);
    for (unsigned a = 0; a < ne; a++) {
        for (unsigned b = 0; b < ne; b++) {
            for (int dz = -2; dz <= 2; dz++) {
                minOne(kEdge[a] + (uint32_t)dz, kEdge[b]);
            }
        }
    }
    for (int i = 0; i < 4000000; i++) {
        const uint32_t zs = rnd();
        const uint32_t z = (i & 1) ? rnd() : zs + (rnd() & 0x1FFFFu) - 0x10000u;
        minOne(z, zs);
    }
}

/* ---- the channel and the Bayer cell */

static uint32_t chInt(uint32_t lo, uint32_t hi, uint32_t f, uint32_t mul, uint32_t b)
{
    return gs_fog_channel(lo, hi, f, mul, b); /* common.hlsli */
}

static float chFloat(float lo, float hi, float f, float mul, float b)
{
    const float x = (lo * (256.0f - f) + hi * f) * mul;
    const float q = (x + 256.0f * (2.0f * b + 1.0f)) * (1.0f / 32768.0f);
    return fminf(s_sabotage ? floorf(q + 0.5f) : floorf(q), 255.0f);
}

static uint64_t chChecks(void)
{
    static const uint32_t kLoHi[] = {0u, 1u, 128u, 254u, 255u};
    const unsigned n = sizeof(kLoHi) / sizeof(kLoHi[0]);
    uint64_t bad = 0;
    for (unsigned i = 0; i < n; i++) {
        for (unsigned j = 0; j < n; j++) {
            for (uint32_t f = 0; f < 256u; f++) {
                for (uint32_t mul = 0; mul < 256u; mul++) {
                    for (uint32_t b = 0; b < 64u; b++) {
                        const uint32_t w = chInt(kLoHi[i], kLoHi[j], f, mul, b);
                        const float g = chFloat((float)kLoHi[i], (float)kLoHi[j], (float)f,
                                                (float)mul, (float)b);
                        s_cases++;
                        if (g != (float)w) {
                            bad++;
                        }
                    }
                }
            }
        }
    }
    /* drawn (lo, hi, f, mul, b): every byte value of lo and hi reached */
    for (int i = 0; i < 4000000; i++) {
        const uint32_t r = rnd(), q = rnd();
        const uint32_t lo = r & 255u, hi = (r >> 8) & 255u, f = (r >> 16) & 255u,
                       mul = (r >> 24) & 255u, b = q & 63u;
        const float g = chFloat((float)lo, (float)hi, (float)f, (float)mul, (float)b);
        s_cases++;
        if (g != (float)chInt(lo, hi, f, mul, b)) {
            bad++;
        }
    }
    return bad;
}

static uint32_t bayerInt(uint32_t x, uint32_t y)
{
    return gs_bayer8(x, y); /* common.hlsli */
}

static float bayerFloat(float px, float py)
{
    const float vx = px - 8.0f * floorf(px * 0.125f), vy = py - 8.0f * floorf(py * 0.125f);
    const float h1x = floorf(vx * 0.5f), h1y = floorf(vy * 0.5f);
    const float h2x = floorf(vx * 0.25f), h2y = floorf(vy * 0.25f);
    const float b0x = vx - 2.0f * h1x, b0y = vy - 2.0f * h1y;
    const float b1x = h1x - 2.0f * h2x, b1y = h1y - 2.0f * h2y;
    const float a0 = fabsf(b0x - b0y), a1 = fabsf(b1x - b1y), a2 = fabsf(h2x - h2y);
    return 32.0f * a0 + 16.0f * b0y + 8.0f * a1 + 4.0f * b1y + 2.0f * a2 + h2y;
}

static void bayerChecks(void)
{
    for (int y = -64; y < 64; y++) {
        for (int x = -64; x < 64; x++) {
            const float g = bayerFloat((float)x, (float)y);
            const uint32_t w = bayerInt((uint32_t)x, (uint32_t)y);
            check(g == (float)w, "Bayer cell", g, w);
        }
    }
}

/* ---- the alpha with FBA's bit, the composites' MODULATE and test */

static void outChecks(void)
{
    for (uint32_t a = 0; a < 256u; a++) {
        for (uint32_t fba = 0; fba < 2u; fba++) {
            const float g = (float)a + (float)fba * 128.0f * (1.0f - ((float)a >= 128.0f));
            check(g == (float)(a | (fba << 7)), "FBA's bit", g, a | (fba << 7));
        }
    }
    /* MODULATE: every texel and colour byte (rf_modulate against
       gs_tfx_mod, which gs_tfx_modulate4 applies on each channel) */
    for (uint32_t t = 0; t < 256u; t++) {
        for (uint32_t c = 0; c < 256u; c++) {
            const uint32_t w = gs_tfx_mod(t, c);
            const float g = fminf(floorf((float)t * (float)c * (1.0f / 128.0f)), 255.0f);
            check(g == (float)w, "MODULATE", g, w);
        }
    }
    /* the kept decision: sprite_straight_ps SS_IN 2 discards where
       (snap >= 0.5) | (As <= aref), As = gs_tfx_mod(t.a, c.a); the twin
       tests As <= aref first, then the snapshot; every texel alpha, colour
       alpha, reference and snapshot bit */
    uint64_t keptInt = 0, keptFloat = 0;
    for (uint32_t ta = 0; ta < 256u; ta++) {
        for (uint32_t ca = 0; ca < 256u; ca++) {
            const uint32_t asInt = gs_tfx_mod(ta, ca);
            const float as = fminf(floorf((float)ta * (float)ca * (1.0f / 128.0f)), 255.0f);
            for (uint32_t aref = 0; aref < 256u; aref++) {
                for (uint32_t snapBit = 0; snapBit < 2u; snapBit++) {
                    const float snap = snapBit ? 1.0f : 0.0f;
                    const bool killInt =
                        ((uint32_t)(snap >= 0.5f) | (uint32_t)(asInt <= aref)) != 0u;
                    bool killFloat = false;
                    if (as <= (float)aref) {
                        killFloat = true; /* the empty-texel test */
                    } else if (snap >= 0.5f) {
                        killFloat = true; /* DATE, past it */
                    }
                    keptInt += !killInt;
                    keptFloat += !killFloat;
                    check(killInt == killFloat, "the composite's discards", killFloat, killInt);
                }
            }
        }
    }
    printf("rd_float_shadow_test: the composite: %llu of %llu (alpha, colour alpha, reference, "
           "snapshot) cases kept by both orders\n",
           (unsigned long long)keptFloat, 256ull * 256ull * 256ull * 2ull);
    check(keptInt == keptFloat, "the composite's kept count", (double)keptFloat, (double)keptInt);
    /* a UNORM byte back to its byte: every value */
    for (uint32_t v = 0; v < 256u; v++) {
        const float s = (float)v / 255.0f;
        const float g = floorf(s * 255.0f + 0.5f);
        check(g == (float)v && (uint32_t)floorf(s * 255.0f + 0.5f) == v, "a byte's read", g, v);
    }
}

static void envChecks(void)
{
    for (int e = 0; e < RD_FSH_COUNT; e++) {
        check(rd__float_shadow_env(e, "0") == 0, "env 0", e, 0);
        check(rd__float_shadow_env(e, "1") == 1, "env 1", e, 0);
        check(rd__float_shadow_env(e, "sabotage") == 2, "env sabotage", e, 0);
        check(rd__float_shadow_env(e, "") == -1, "env empty", e, 0);
    }
    check(rd__float_shadow_env(RD_FSH_COUNT, "1") == -1, "env of no entry", 0, 0);
    check(rd__float_shadow_entry_name(RD_FSH_COMP) && rd__float_shadow_entry_name(RD_FSH_FOG) &&
              strcmp(rd__float_shadow_replaced_name(RD_FSH_COMP), "sprite_straight_date_gt_ps") ==
                  0 &&
              strcmp(rd__float_shadow_replaced_name(RD_FSH_FOG), "fog_straight_ps") == 0,
          "entry names", 0, 0);
}

int main(int argc, char **argv)
{
    s_sabotage = argc > 1 && strcmp(argv[1], "--sabotage") == 0;
    s_all = argc > 1 && strcmp(argv[1], "--all") == 0;
    if (s_sabotage) {
        const uint64_t bad = chChecks();
        printf("rd_float_shadow_test --sabotage: the channel's rounding to nearest found %llu "
               "differing cases of %llu: %s\n",
               (unsigned long long)bad, (unsigned long long)s_cases, bad ? "caught" : "MISSED");
        return bad ? 0 : 1;
    }
    zChecks();
    minChecks();
    const uint64_t chBad = chChecks();
    if (chBad) {
        check(false, "the channel", (double)chBad, 0);
    }
    bayerChecks();
    outChecks();
    envChecks();
    printf("rd_float_shadow_test: %llu cases, %llu failures: %s\n", (unsigned long long)s_cases,
           (unsigned long long)s_fail, s_fail ? "FAILED" : "ok");
    return s_fail ? 1 : 0;
}
