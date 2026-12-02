/* rd_onepass_screen_test.c: the pure part of the screen draws' and the fog's
 * pairs in one pass (port/render/rd_onepass_screen.c) and of the two-pass
 * blend's counts (port/render/rd_nodual_count.c), CPU only, no device.
 *   rd_ops_fs_ok: the sprite entries and the fog's write As; the text
 *     shaders, PRIM.AA1 and the VU entries do not
 *   rd_ops_why: a screen sprite's LERP As (UI and world space, with a depth
 *     target and without) as the planner and rd__expand_no_dual make it
 *     without dual-source blending is a pair taken at every As bound
 *     0..128; each refusal alone: As above 128, FBA, PABE, a FIX factor, Z
 *     GREATER with Z write, two samples, the blend not in use, a lean entry
 *     (after the proof's own reason), its pipeline not made, the judge's
 *     off arm, an entry whose alpha is not As
 *   rd_ops_fog_hi: an upper bound of every As fog_lut.hlsl can write, over
 *     gs_fog_channel (above 1x: two neighbouring entries, the fraction and
 *     the dither) and the texture function's (t mul) >> 7 (at 1x), with TCC
 *     and without, MODULATE and DECAL, enumerated over tables of a few
 *     largest alphas; exact at the table's 128 under the vertex alpha 128
 *     (the bound the proof takes)
 *   rd_ndc_role / rd_ndc_form: the colour pass, the alpha pass and the
 *     one-pass key of a pair, the single pass, and the forms
 *   the words, and without a device: the take leaves a pair as it is,
 *     counted as the blend not in use */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_fastps.h"
#include "rd_internal.h"
#include "rd_nodiscard.h"
#include "rd_nodual_count.h"
#include "rd_onepass.h"
#include "rd_onepass_comp.h"
#include "rd_onepass_screen.h"
#include "shader_consts.h"

static int failures;
#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                 \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

/* a screen sprite: ALPHA 0x44 (the LERP As), ABE, no test, Z write off */
static int pairOf(int space, RhiFormat depth, RdDrawPass ex[4])
{
    RdStateBlock s;
    rd__reset_state_block(&s);
    s.ds.test = rd_test_from_gs(0x30000u); /* ZTE, ZTST ALWAYS */
    s.ds.zwrite = RD_ZWRITE_OFF;
    s.ds.abe = 1;
    s.ds.blend = RD_BLEND_LERP_AS;
    s.ds.colorMask = 0xF;
    RdDrawPass dp[2];
    memset(dp, 0, sizeof(dp));
    const int np =
        rd__plan_screen_draw(&s, RD_PRIM_TRIANGLES, space, RHI_FMT_RGBA8_UNORM, depth, dp);
    CHECK(np == 1);
    return np == 1 ? rd__expand_no_dual(&dp[0], 1, ex) : 0;
}

static void testFs(void)
{
    const uint8_t yes[] = {RD_FS_SPRITE,        RD_FS_SPRITE_TEXA,        RD_FS_SPRITE_STQ,
                           RD_FS_SPRITE_PLANES, RD_FS_SPRITE_TEXA_PLANES, RD_FS_SPRITE_STQ_PLANES,
                           RD_FS_FOG,           RD_FS_FOG_BUFFER,         RD_FS_FOG_MS,
                           RD_FS_FOG_LOCAL,     RD_FS_FOG_CRACK};
    const uint8_t no[] = {RD_FS_FONT, RD_FS_FONT_SHEET, RD_FS_FONT_SHEET_BAKED, RD_FS_SPRITE_AA1,
                          RD_FS_VU,   RD_FS_VU_NP,      RD_FS_FX_SPRITE};
    for (size_t i = 0; i < sizeof(yes); i++) {
        CHECK(rd_ops_fs_ok(yes[i]));
    }
    for (size_t i = 0; i < sizeof(no); i++) {
        CHECK(!rd_ops_fs_ok(no[i]));
    }
}

static void testWhy(void)
{
    for (int c = 0; c < 4; c++) {
        const int space = (c & 1) ? RD_SPACE_WORLD : RD_SPACE_UI;
        const RhiFormat depth = (c & 2) ? RHI_FMT_D32F_S8 : RHI_FMT_UNKNOWN;
        RdDrawPass ex[4];
        const int m = pairOf(space, depth, ex);
        CHECK(m == 2 && rd__no_dual_second(ex, 1));
        if (m != 2) {
            continue;
        }
        for (uint32_t hi = 0; hi <= RD_OP_ALPHA_MAX; hi++) {
            CHECK(rd_ops_why(&ex[0], &ex[1], hi, true, false, true, false, 1) == RD_OP_ONE);
        }
        CHECK(rd_ops_why(&ex[0], &ex[1], 129u, true, false, true, false, 1) == RD_OP_ALPHA);
        CHECK(rd_ops_why(&ex[0], &ex[1], 4000u, true, false, true, false, 1) == RD_OP_ALPHA);
        /* each refusal alone */
        CHECK(rd_ops_why(&ex[0], &ex[1], 56u, false, false, true, false, 1) == RD_OP_CLASS);
        CHECK(rd_ops_why(&ex[0], &ex[1], 56u, true, true, true, false, 1) == RD_OPS_LEAN);
        CHECK(rd_ops_why(&ex[0], &ex[1], 56u, true, false, false, false, 1) == RD_OP_UNMADE);
        CHECK(rd_ops_why(&ex[0], &ex[1], 56u, true, false, true, true, 1) == RD_OP_TRIAL);
        CHECK(rd_ops_why(&ex[0], &ex[1], 56u, true, false, true, false, 2) == RD_OP_OTHER);
        RdDrawPass y[2];
        memcpy(y, ex, sizeof(y));
        y[0].flags |= (uint32_t)ICO_DF_FBA;
        CHECK(rd_ops_why(&y[0], &y[1], 56u, true, false, true, false, 1) == RD_OP_FBA);
        memcpy(y, ex, sizeof(y));
        y[0].flags |= (uint32_t)ICO_DF_PABE;
        CHECK(rd_ops_why(&y[0], &y[1], 56u, true, false, true, false, 1) == RD_OP_PABE);
        memcpy(y, ex, sizeof(y));
        y[0].flags |= (uint32_t)ICO_DF_FIX_FACTOR;
        CHECK(rd_ops_why(&y[0], &y[1], 56u, true, false, true, false, 1) == RD_OP_FIX);
        /* the proof's reason before a lean entry's (the softening's FIX) */
        CHECK(rd_ops_why(&y[0], &y[1], 56u, true, true, true, false, 1) == RD_OP_FIX);
        memcpy(y, ex, sizeof(y));
        y[0].key.gs.ztst = RD_ZTST_GREATER;
        y[0].key.gs.zwrite = RD_ZWRITE_ON;
        CHECK(rd_ops_why(&y[0], &y[1], 56u, true, false, true, false, 1) == RD_OP_OTHER);
        /* an entry whose alpha is coverage (the text shaders, AA1) */
        memcpy(y, ex, sizeof(y));
        y[0].key.fs = RD_FS_FONT;
        CHECK(rd_ops_why(&y[0], &y[1], 56u, true, false, true, false, 1) == RD_OPS_ENTRY);
        y[0].key.fs = RD_FS_SPRITE_AA1;
        CHECK(rd_ops_why(&y[0], &y[1], 56u, true, false, true, false, 1) == RD_OPS_ENTRY);
        /* the fog's entries take it as the sprite's */
        memcpy(y, ex, sizeof(y));
        y[0].key.fs = y[1].key.fs = RD_FS_FOG_LOCAL;
        CHECK(rd_ops_why(&y[0], &y[1], 128u, true, false, true, false, 1) == RD_OP_ONE);
        /* a pair already taken (the colour pass with A) is no pair of the proof */
        memcpy(y, ex, sizeof(y));
        y[0].key = rd_opc_key(&ex[0].key, false);
        CHECK(rd_ops_why(&y[0], &y[1], 56u, true, false, true, false, 1) == RD_OP_OTHER);
    }
}

/* common.hlsli gs_fog_channel */
static uint32_t fogChannel(uint32_t lo, uint32_t hi, uint32_t f, uint32_t mul, uint32_t b)
{
    const uint32_t x = (lo * (256u - f) + hi * f) * mul;
    const uint32_t r = (x + 256u * (2u * (b & 63u) + 1u)) >> 15;
    return r > 255u ? 255u : r;
}

static void testFogHi(void)
{
    uint8_t lut[1024];
    const uint8_t tops[] = {0, 1, 64, 100, 127, 128, 129, 200, 255};
    const uint8_t alphas[] = {0, 1, 32, 64, 100, 127, 128, 129, 255};
    for (size_t t = 0; t < sizeof(tops); t++) {
        for (size_t v = 0; v < sizeof(alphas); v++) {
            memset(lut, 0, sizeof(lut));
            for (int i = 0; i < 256; i++) {
                lut[i * 4 + 3] = (uint8_t)(i * tops[t] / 255); /* a ramp to the top */
            }
            const uint32_t bound = rd_ops_fog_hi(lut, alphas[v]);
            /* without TCC: the vertex alpha */
            CHECK(bound >= alphas[v]);
            /* with TCC: every pair of entries at most the top, every
               fraction and dither cell, MODULATE and DECAL */
            const uint32_t muls[2] = {alphas[v], 128u};
            uint32_t most = 0;
            for (int d = 0; d < 2; d++) {
                const uint32_t mul = muls[d];
                for (uint32_t lo = tops[t] > 2u ? tops[t] - 2u : 0u; lo <= tops[t]; lo++) {
                    for (uint32_t hi = lo; hi <= tops[t]; hi++) {
                        for (uint32_t f = 0; f < 256u; f += 5u) {
                            for (uint32_t b = 0; b < 64u; b += 7u) {
                                const uint32_t a = fogChannel(lo, hi, f, mul, b);
                                most = a > most ? a : most;
                            }
                        }
                        /* the texture function, clamped as common.hlsli
                           gs_tfx_modulate4 clamps it */
                        uint32_t at1x = (hi * mul) >> 7;
                        at1x = at1x > 255u ? 255u : at1x;
                        most = at1x > most ? at1x : most;
                    }
                }
            }
            CHECK(most <= bound);
        }
    }
    /* the case the proof takes: a table to 128 under the vertex alpha 128 */
    for (int i = 0; i < 256; i++) {
        lut[i * 4 + 3] = (uint8_t)(i / 2);
    }
    lut[255 * 4 + 3] = 128;
    CHECK(rd_ops_fog_hi(lut, 128) == 128u);
    lut[255 * 4 + 3] = 129;
    CHECK(rd_ops_fog_hi(lut, 128) == 129u);
}

static void testCountsPure(void)
{
    RdDrawPass ex[4];
    const int m = pairOf(RD_SPACE_UI, RHI_FMT_UNKNOWN, ex);
    CHECK(m == 2);
    if (m != 2) {
        return;
    }
    CHECK(rd_ndc_role(&ex[0].key) == RD_NDC_COLOUR);
    CHECK(rd_ndc_role(&ex[1].key) == RD_NDC_ALPHA);
    const RdPipeKeyInt one = rd_opc_key(&ex[0].key, false);
    CHECK(rd_ndc_role(&one) == RD_NDC_ONE);
    CHECK(rd_ndc_form(&ex[0].key) == RD_NDC_PLAIN && rd_ndc_form(&one) == RD_NDC_PLAIN);
    RdPipeKeyInt k = ex[0].key;
    k.gs.nodual = (uint8_t)(RD_NODUAL_ON | RD_NODUAL_FAST);
    CHECK(rd_ndc_form(&k) == RD_NDC_FAST);
    k.gs.nodual = (uint8_t)(RD_NODUAL_ON | RD_NODUAL_FAST | RD_NODUAL_NODISCARD);
    CHECK(rd_ndc_form(&k) == RD_NDC_FAST_ND);
    k.gs.nodual = (uint8_t)(RD_NODUAL_ON | RD_NODUAL_NODISCARD);
    CHECK(rd_ndc_form(&k) == RD_NDC_ND);
    k.gs.nodual = 0;
    CHECK(rd_ndc_form(&k) == RD_NDC_OWN);
    /* a premultiplied add: one pass of its own */
    k = ex[0].key;
    k.gs.blend = RD_BLEND_CS_AS_ADD_CD;
    k.gs.colorMask = 0xF;
    CHECK(rd_ndc_role(&k) == RD_NDC_SINGLE);
}

static void testWordsAndNoDevice(void)
{
    CHECK(strcmp(rd_ops_reason_name(RD_OPS_LEAN), "lean entry") == 0);
    CHECK(strcmp(rd_ops_reason_name(RD_OPS_ENTRY), "alpha not As") == 0);
    CHECK(strcmp(rd_ops_reason_name(RD_OPS_UNCHECKED), "its device check not passed") == 0);
    /* the device check's verdicts (rd_onepass_check.c): not run yet, then
       as set, per kind */
    CHECK(rd__ops_check_state(RD_OPS_SCREEN) == -1 && rd__ops_check_state(RD_OPS_FOG) == -1);
    rd__ops_check_set(RD_OPS_FOG, 1);
    CHECK(rd__ops_check_state(RD_OPS_SCREEN) == -1 && rd__ops_check_state(RD_OPS_FOG) == 1);
    rd__ops_check_set(RD_OPS_FOG, 0);
    CHECK(rd__ops_check_state(RD_OPS_FOG) == 0 && rd__ops_check_state(RD_OPS_KINDS) == -1);
    CHECK(strcmp(rd_ops_reason_name(RD_OP_CLASS), "the blend not in use") == 0);
    CHECK(strcmp(rd_ops_reason_name(RD_OP_ALPHA), rd_op_reason_name(RD_OP_ALPHA)) == 0);
    RdDrawPass ex[4];
    int ne = pairOf(RD_SPACE_UI, RHI_FMT_UNKNOWN, ex);
    CHECK(ne == 2);
    const RdPipeKeyInt k0 = ex[0].key;
    rd__ops_take(ex, &ne, 56u, RD_OPS_SCREEN);
    CHECK(ne == 2 && memcmp(&k0, &ex[0].key, sizeof(k0)) == 0);
    rd__ops_take(ex, &ne, 56u, RD_OPS_FOG);
    CHECK(ne == 2 && memcmp(&k0, &ex[0].key, sizeof(k0)) == 0);
    char buf[1024];
    (void)rd__ops_stats_text(buf, sizeof(buf));
    CHECK(strcmp(buf, "one-pass screen draws: 0 of 1 screen draws' pairs and 0 of 1 fog pairs in "
                      "one pass (kept two-pass: the blend not in use 1.0, fog the blend not in "
                      "use 1.0)") == 0);
    if (strstr(buf, "0 of 1 screen") == NULL) {
        printf("stats: %s\n", buf);
    }
}

int main(void)
{
    const bool was = g_rd.noDual;
    g_rd.noDual = true; /* the two-pass blend's passes (set by hand: no device) */
    testFs();
    testWhy();
    testFogHi();
    testCountsPure();
    testWordsAndNoDevice();
    g_rd.noDual = was;
    if (failures) {
        printf("rd_onepass_screen: %d failures\n", failures);
        return 1;
    }
    printf("rd_onepass_screen: ok\n");
    return 0;
}
