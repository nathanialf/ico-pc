/* rd_float_shadow_test.c (rd_float_shadow, rd_float_shadow_sabotage): the
 * float body of port/shaders/sprite_float.hlsl mirrored in C, statement for
 * statement in 32-bit float (no contraction: the build's -ffp-contract=off),
 * against the integer forms it stands for, the shaders' own functions
 * included from the shader sources (gs_math.hlsli gs_tfx_mod, which
 * gs_tfx_modulate4 applies per channel), over the input ranges that matter
 * (docs/port/RENDER_PERF_3.md "The shadow composites and the fog in float"):
 *   the alpha with FBA's bit, every value;
 *   the composite: every texel and colour byte through MODULATE; the kept
 *     decision of the twin's order (the alpha test first, then the
 *     snapshot) against today's one OR, over every texel alpha, colour
 *     alpha, reference and snapshot bit;
 *   the switch's words.
 * --sabotage: MODULATE's floor made a rounding to nearest, which the
 * MODULATE check must catch (the program then exits 0 only if it did).
 * (The fog's twin, fog_float_ps, and its checks were retired: priced on
 * the phone as no gain.) */
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "rd_float_shadow.h"
/* the shaders' integer functions, compiled as C (ICO_GS_MATH_C) */
#include "test/hlsl_shim.h"
#include "gs_math.hlsli"

static bool s_sabotage;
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
            const float x = (float)t * (float)c * (1.0f / 128.0f);
            const float g = fminf(s_sabotage ? nearbyintf(x) : floorf(x), 255.0f);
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
    check(rd__float_shadow_entry_name(RD_FSH_COMP) &&
              strcmp(rd__float_shadow_replaced_name(RD_FSH_COMP), "sprite_straight_date_gt_ps") ==
                  0 &&
              rd__float_shadow_entry_name(RD_FSH_COUNT) == NULL,
          "entry names", 0, 0);
}

int main(int argc, char **argv)
{
    s_sabotage = argc > 1 && strcmp(argv[1], "--sabotage") == 0;
    if (s_sabotage) {
        outChecks();
        printf("rd_float_shadow_test --sabotage: MODULATE's rounding to nearest found %llu "
               "differing cases of %llu: %s\n",
               (unsigned long long)s_fail, (unsigned long long)s_cases,
               s_fail ? "caught" : "MISSED");
        return s_fail ? 0 : 1;
    }
    outChecks();
    envChecks();
    printf("rd_float_shadow_test: %llu cases, %llu failures: %s\n", (unsigned long long)s_cases,
           (unsigned long long)s_fail, s_fail ? "FAILED" : "ok");
    return s_fail ? 1 : 0;
}
