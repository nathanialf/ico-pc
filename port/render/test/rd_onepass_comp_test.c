/* rd_onepass_comp_test.c: the pure part of the shadow composites in one pass
 * (port/render/rd_onepass_comp.c, CPU only, no device).
 *   rd_opc_why: shadow.c's composite (the LERP As, ATST GREATER 0, AFAIL
 *     KEEP, Z ALWAYS without write; with SCENE's depth and without, DATE on
 *     and off) as the planner and rd__expand_no_dual make it without
 *     dual-source blending is a pair taken at every As bound 0..128; each
 *     refusal alone: As above 128, FBA, PABE, a FIX factor, Z GREATER with
 *     Z write, two samples, the blend not in use, its pipelines not made, the
 *     judge's off arm; one pass, or the passes the other way round, is no
 *     pair (not counted)
 *   rd_opc_key: the colour pass's key with A and RD_NODUAL_ONEPASS, of the
 *     composites' own entry's form (rd_comp_spec_key_form), its twin keeping
 *     the bits; the sabotage's key (A without the bit) of no form
 *   the words: the reason of the blend not in use, the others the one-pass
 *     blend's
 *   without a device: the take leaves a pair as it is (no composite named),
 *     the clause says nothing, the stats line counts nothing */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_comp_spec.h"
#include "rd_internal.h"
#include "rd_onepass.h"
#include "rd_onepass_comp.h"
#include "shader_consts.h"

static int failures;
#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                 \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

/* shadow.c's composite: ALPHA 0x44 (the LERP As), ABE, TEST ATE ATST
 * GREATER AREF 0 AFAIL KEEP, ZTE ZTST ALWAYS, Z write off (dateOn: DATE,
 * DATM 0) */
static RdStateBlock compositeState(bool dateOn)
{
    RdStateBlock s;
    rd__reset_state_block(&s);
    s.ds.test = rd_test_from_gs(dateOn ? 0x3400Du : 0x3000Du);
    s.ds.zwrite = RD_ZWRITE_OFF;
    s.ds.abe = 1;
    s.ds.blend = RD_BLEND_LERP_AS;
    s.ds.colorMask = 0xF;
    return s;
}

/* the composite's pair (2 on success) */
static int pairOf(bool dateOn, RhiFormat depth, RdDrawPass ex[4])
{
    const RdStateBlock s = compositeState(dateOn);
    RdDrawPass dp[2];
    memset(dp, 0, sizeof(dp));
    const int np =
        rd__plan_screen_draw(&s, RD_PRIM_TRIANGLES, RD_SPACE_WORLD, RHI_FMT_RGBA8_UNORM, depth, dp);
    CHECK(np == 1);
    return np == 1 ? rd__expand_no_dual(&dp[0], 1, ex) : 0;
}

static void testWhy(void)
{
    for (int c = 0; c < 4; c++) {
        const bool dateOn = (c & 1) != 0;
        const RhiFormat depth = (c & 2) ? RHI_FMT_D32F_S8 : RHI_FMT_UNKNOWN;
        RdDrawPass ex[4];
        const int m = pairOf(dateOn, depth, ex);
        CHECK(m == 2);
        if (m != 2) {
            continue;
        }
        for (uint32_t hi = 0; hi <= RD_OP_ALPHA_MAX; hi++) {
            CHECK(rd_opc_why(ex, 2, hi, true, true, false, 1) == RD_OP_ONE);
        }
        CHECK(rd_opc_why(ex, 2, RD_OP_ALPHA_MAX + 1u, true, true, false, 1) == RD_OP_ALPHA);
        CHECK(rd_opc_why(ex, 2, 255u, true, true, false, 1) == RD_OP_ALPHA);
        CHECK(rd_opc_why(ex, 2, 4000u, true, true, false, 1) == RD_OP_ALPHA);
        /* each refusal alone */
        CHECK(rd_opc_why(ex, 2, 56u, false, true, false, 1) == RD_OP_CLASS);
        CHECK(rd_opc_why(ex, 2, 56u, true, false, false, 1) == RD_OP_UNMADE);
        CHECK(rd_opc_why(ex, 2, 56u, true, true, true, 1) == RD_OP_TRIAL);
        CHECK(rd_opc_why(ex, 2, 56u, true, true, false, 2) == RD_OP_OTHER);
        RdDrawPass y[2];
        memcpy(y, ex, sizeof(y));
        y[0].flags |= (uint32_t)ICO_DF_FBA;
        CHECK(rd_opc_why(y, 2, 56u, true, true, false, 1) == RD_OP_FBA);
        memcpy(y, ex, sizeof(y));
        y[0].flags |= (uint32_t)ICO_DF_PABE;
        CHECK(rd_opc_why(y, 2, 56u, true, true, false, 1) == RD_OP_PABE);
        memcpy(y, ex, sizeof(y));
        y[0].flags |= (uint32_t)ICO_DF_FIX_FACTOR;
        CHECK(rd_opc_why(y, 2, 56u, true, true, false, 1) == RD_OP_FIX);
        memcpy(y, ex, sizeof(y));
        y[0].key.gs.ztst = RD_ZTST_GREATER;
        y[0].key.gs.zwrite = RD_ZWRITE_ON;
        CHECK(rd_opc_why(y, 2, 56u, true, true, false, 1) == RD_OP_OTHER);
        /* not a pair: not counted */
        CHECK(rd_opc_why(ex, 1, 56u, true, true, false, 1) == -1);
        CHECK(rd_opc_why(NULL, 2, 56u, true, true, false, 1) == -1);
        y[0] = ex[1];
        y[1] = ex[0];
        CHECK(rd_opc_why(y, 2, 56u, true, true, false, 1) == -1);
        /* a pair already taken (the colour pass with A) is no pair of the proof */
        memcpy(y, ex, sizeof(y));
        y[0].key = rd_opc_key(&ex[0].key, false);
        CHECK(rd_opc_why(y, 2, 56u, true, true, false, 1) == RD_OP_OTHER);
    }
}

static void testKey(void)
{
    RdDrawPass ex[4];
    const int m = pairOf(true, RHI_FMT_D32F_S8, ex);
    CHECK(m == 2);
    if (m != 2) {
        return;
    }
    CHECK(ex[0].key.gs.nodual == 1 && ex[0].key.gs.colorMask == 0x7);
    const RdPipeKeyInt t = rd_opc_key(&ex[0].key, false);
    CHECK(t.gs.colorMask == 0xF && t.gs.nodual == (1u | RD_NODUAL_ONEPASS));
    CHECK(t.gs.blend == ex[0].key.gs.blend && t.fs == ex[0].key.fs);
    /* the composites' own entry takes it, its twin keeping the bits */
    CHECK(rd_comp_spec_key_form(&t) == RD_COMP_SPEC_FORM_COMPOSITE);
    const RdPipeKeyInt tw = rd__comp_spec_twin(&t);
    CHECK(tw.fs == RD_FS_SPRITE_COMP && tw.gs.nodual == t.gs.nodual &&
          tw.gs.colorMask == t.gs.colorMask);
    /* the one-pass bit under another mask, or on the alpha pass: no form */
    RdPipeKeyInt k = t;
    k.gs.colorMask = 0x7;
    CHECK(rd_comp_spec_key_form(&k) == RD_COMP_SPEC_FORM_NONE);
    k = ex[1].key;
    k.gs.nodual = (uint8_t)(k.gs.nodual | RD_NODUAL_ONEPASS);
    CHECK(rd_comp_spec_key_form(&k) == RD_COMP_SPEC_FORM_NONE);
    /* the two-pass forms as before */
    CHECK(rd_comp_spec_key_form(&ex[0].key) == RD_COMP_SPEC_FORM_COMPOSITE);
    CHECK(rd_comp_spec_key_form(&ex[1].key) == RD_COMP_SPEC_FORM_ALPHA);
    /* the sabotage: A without the bit, no form (sprite_ps_nodual draws it, its
     * alpha by the LERP's factors) */
    const RdPipeKeyInt s = rd_opc_key(&ex[0].key, true);
    CHECK(s.gs.colorMask == 0xF && s.gs.nodual == 1);
    CHECK(rd_comp_spec_key_form(&s) == RD_COMP_SPEC_FORM_NONE);
}

static void testWords(void)
{
    CHECK(strcmp(rd_opc_reason_name(RD_OP_CLASS), "the blend not in use") == 0);
    CHECK(strcmp(rd_opc_reason_name(RD_OP_ALPHA), rd_op_reason_name(RD_OP_ALPHA)) == 0);
    CHECK(strcmp(rd_opc_reason_name(RD_OP_UNMADE), "not made yet") == 0);
}

static void testNoDevice(void)
{
    RdDrawPass ex[4];
    int ne = pairOf(false, RHI_FMT_UNKNOWN, ex);
    CHECK(ne == 2);
    const RdPipeKeyInt k0 = ex[0].key;
    rd__opc_take(ex, &ne);
    CHECK(ne == 2 && memcmp(&k0, &ex[0].key, sizeof(k0)) == 0);
    char buf[512];
    CHECK(rd__opc_text(buf, sizeof(buf), 1) == 0u && buf[0] == '\0');
    (void)rd__opc_stats_text(buf, sizeof(buf));
    CHECK(strcmp(buf, "one-pass composites: 0 of 0 shadow composites' pairs in one pass "
                      "(kept two-pass: none)") == 0);
}

int main(void)
{
    const bool was = g_rd.noDual;
    g_rd.noDual = true; /* the two-pass blend's passes (set by hand: no device) */
    testWhy();
    testKey();
    testWords();
    testNoDevice();
    g_rd.noDual = was;
    if (failures) {
        printf("rd_onepass_comp: %d failures\n", failures);
        return 1;
    }
    printf("rd_onepass_comp: ok\n");
    return 0;
}
