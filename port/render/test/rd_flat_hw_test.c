/* rd_flat_hw_test.c: the pure parts of an untextured screen draw by its own
 * entry (port/render/rd_flat_hw.c, CPU only).
 *   rd__flat_hw_key_ok, rd__flat_hw_key_form: rd_soft_hw.c's form taken
 *     as the first (the one-pass blend's colour key under mask RGBA too;
 *     any fixed-function blend or none, no depth or a depth with Z ALWAYS
 *     and no write, the two-pass blend's colour and alpha passes under the
 *     _nodual entry); the second form: Z ALWAYS with a Z write (the
 *     letterbox's bars, unblended), any colour mask (A alone: an As 0
 *     sprite under the dynamic blend state; none with a Z write); each field
 *     that picks another module or state refused (another depth test, the
 *     alpha test, a stencil, DATE, AA1, MSAA, the AFAIL split, another
 *     primitive, vertex stage, format, destination read or build)
 *   rd__flat_hw_flags_why: a textured DrawCB and each held flag refused,
 *     the run-time ones (FBA, PABE, the factor's and the two-pass blend's
 *     words, the alpha test's) free
 *   the twin: fs RD_FS_SPRITE_FLAT, every other byte the same
 *   the start-up set: no twin without the module; with a stand-in module the
 *     twin of each key of the form, the unblended one too (two for the
 *     blended key without dual-source blending: its pair's), none for
 *     another key
 *   the note: a textured draw not seen; an untextured one seen and kept
 *     with the reason (no module; off on the loss ladder's rung and by the
 *     switch's 0; the second form under the bench's variant, the first form
 *     not); the turn leaves an unnoted bind alone
 *   ICO_RD_FLAT_HW's words */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_flat_hw.h"
#include "rd_reduce_hw.h"
#include "shader_consts.h"

/* setenv for the tests: the mingw C runtime has _putenv_s instead (an
   empty value removes the variable there; NULL removes it on both). */
static void testSetEnv(const char *name, const char *value)
{
#ifdef _WIN32
    (void)_putenv_s(name, value ? value : "");
#else
    if (value) {
        (void)setenv(name, value, 1);
    } else {
        (void)unsetenv(name);
    }
#endif
}

static int failures;
#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                 \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

/* the pause menu's dim as the screen planner keys it: LERP As, list 11's
 * pass with SCENE's depth, Z ALWAYS without a write */
static RdPipeKeyInt formKey(void)
{
    RdPipeKeyInt k;
    memset(&k, 0, sizeof(k));
    k.fs = RD_FS_SPRITE;
    k.vs = RD_VS_SPRITE_UI;
    k.dst = RHI_DST_READ_NONE;
    k.colorFmt = RHI_FMT_RGBA8_UNORM;
    k.depthFmt = RHI_FMT_D32F_S8;
    k.gs.program = RD_PROG_SCREEN;
    k.gs.blend = RD_BLEND_LERP_AS;
    k.gs.atst = RD_ATST_ALWAYS;
    k.gs.date = RD_DATE_OFF;
    k.gs.ztst = RD_ZTST_ALWAYS;
    k.gs.zwrite = RD_ZWRITE_OFF;
    k.gs.colorMask = 0xF;
    k.gs.stencil = RD_STENCIL_OFF;
    k.gs.prim = RD_PRIM_TRIANGLES;
    return k;
}

static void testGate(void)
{
    RdPipeKeyInt k = formKey();
    CHECK(rd__flat_hw_key_ok(&k));
    CHECK(rd__flat_hw_key_form(&k) == RD_FLAT_HW_FORM_SOFT);
    CHECK(!rd__flat_hw_key_ok(NULL));
    CHECK(rd__flat_hw_key_form(NULL) == RD_FLAT_HW_FORM_NONE);
    k.depthFmt = RHI_FMT_UNKNOWN;
    CHECK(rd__flat_hw_key_ok(&k)); /* the join's pass without the depth */
    /* the second form: the letterbox's bars (LERP FIX 0x80: the alpha plan
       unblends them) with their Z write under Z ALWAYS */
    k = formKey();
    k.gs.zwrite = RD_ZWRITE_ON;
    k.gs.blend = RD_BLEND_COUNT;
    CHECK(rd__flat_hw_key_form(&k) == RD_FLAT_HW_FORM_EXT);
    k.gs.blend = RD_BLEND_LERP_FIX;
    CHECK(rd__flat_hw_key_form(&k) == RD_FLAT_HW_FORM_EXT);
    /* an As 0 LERP As sprite: Cd kept, As written (mask A, dual-source) */
    k = formKey();
    k.gs.blend = RD_BLEND_COUNT;
    k.gs.colorMask = 0x8;
    CHECK(rd__flat_hw_key_form(&k) == RD_FLAT_HW_FORM_EXT);
    k.gs.colorMask = 0x7;
    CHECK(rd__flat_hw_key_form(&k) == RD_FLAT_HW_FORM_EXT);
    k.gs.colorMask = 0x0; /* the Z write alone */
    k.gs.zwrite = RD_ZWRITE_ON;
    CHECK(rd__flat_hw_key_form(&k) == RD_FLAT_HW_FORM_EXT);
    /* every depth test but ALWAYS, with or without the write */
    static const uint8_t kZtst[] = {RD_ZTST_NEVER, RD_ZTST_GEQUAL, RD_ZTST_GREATER};
    for (size_t i = 0; i < sizeof(kZtst); i++) {
        k = formKey();
        k.gs.ztst = kZtst[i];
        CHECK(!rd__flat_hw_key_ok(&k));
        k.gs.zwrite = RD_ZWRITE_ON;
        CHECK(!rd__flat_hw_key_ok(&k));
    }
    /* the alpha test (its discard would stop the Z write) */
    k = formKey();
    k.gs.atst = RD_ATST_GREATER;
    CHECK(!rd__flat_hw_key_ok(&k));
    k.gs.zwrite = RD_ZWRITE_ON;
    CHECK(!rd__flat_hw_key_ok(&k));
    k = formKey();
    k.gs.blend = RD_BLEND_COUNT;
    CHECK(rd__flat_hw_key_ok(&k)); /* unblended */
    k = formKey();
    k.gs.nodual = 1;
    k.gs.colorMask = 0x7;
    CHECK(rd__flat_hw_key_ok(&k)); /* the two-pass blend's colour pass */
    k.gs.colorMask = 0x8;
    k.gs.blend = RD_BLEND_COUNT;
    CHECK(rd__flat_hw_key_ok(&k)); /* and its alpha pass */
    k.gs.nodual = 1u | 8u;         /* a one-pass key under a mask without RGB: none such */
    CHECK(!rd__flat_hw_key_ok(&k));
    k = formKey();
    k.gs.nodual = 1u | 8u; /* the one-pass blend's colour pass, mask RGBA: taken */
    CHECK(rd__flat_hw_key_ok(&k));
    k.gs.nodual = 1u | 2u; /* a discard-free twin's bit: another module */
    CHECK(!rd__flat_hw_key_ok(&k));
    k.gs.nodual = 8u; /* the one-pass bit without the two-pass blend's */
    CHECK(!rd__flat_hw_key_ok(&k));
#define REFUSED(field, value)                                                                      \
    do {                                                                                           \
        RdPipeKeyInt r = formKey();                                                                \
        r.field = value;                                                                           \
        CHECK(!rd__flat_hw_key_ok(&r));                                                            \
    } while (0)
    REFUSED(fs, RD_FS_SPRITE_TEXA);
    REFUSED(fs, RD_FS_SPRITE_REDUCE);
    REFUSED(fs, RD_FS_SPRITE_FLAT);
    REFUSED(fs, RD_FS_SPRITE_PLANES);
    REFUSED(dst, RHI_DST_READ_STORAGE);
    REFUSED(dst, RHI_DST_READ_ATTACHMENT);
    REFUSED(colorFmt, RHI_FMT_RGBA8_UINT);
    REFUSED(gs.colorMask, 0x10);
    REFUSED(gs.stencil, RD_STENCIL_DATE_TEST0);
    REFUSED(gs.date, RD_DATE_DEST_ALPHA_0);
    REFUSED(gs.aa1, 1);
    REFUSED(gs.msaa, 4);
    REFUSED(gs.afailSplit, 1);
    REFUSED(gs.prim, RD_PRIM_LINES);
    REFUSED(vs, RD_VS_SPRITE_STQ_UI);
    REFUSED(gs.program, RD_PROG_PARTICLE);
    /* the same refusals in the second form (with the Z write) */
#define REFUSED_Z(field, value)                                                                    \
    do {                                                                                           \
        RdPipeKeyInt r = formKey();                                                                \
        r.gs.zwrite = RD_ZWRITE_ON;                                                                \
        r.field = value;                                                                           \
        CHECK(!rd__flat_hw_key_ok(&r));                                                            \
    } while (0)
    REFUSED_Z(fs, RD_FS_SPRITE_TEXA);
    REFUSED_Z(dst, RHI_DST_READ_STORAGE);
    REFUSED_Z(colorFmt, RHI_FMT_RGBA8_UINT);
    REFUSED_Z(gs.stencil, RD_STENCIL_DATE_TEST0);
    REFUSED_Z(gs.date, RD_DATE_DEST_ALPHA_0);
    REFUSED_Z(gs.aa1, 1);
    REFUSED_Z(gs.msaa, 4);
    REFUSED_Z(gs.afailSplit, 1);
    REFUSED_Z(gs.prim, RD_PRIM_LINES);
    REFUSED_Z(vs, RD_VS_SPRITE_STQ_UI);
    REFUSED_Z(gs.nodual, 1u | 2u);
    REFUSED_Z(gs.nodual, 8u);
    REFUSED_Z(gs.program, RD_PROG_PARTICLE);
#undef REFUSED_Z
#undef REFUSED
    /* the DrawCB's first word */
    CHECK(rd__flat_hw_flags_why(0u) == RD_FLAT_HW_WHY_NONE);
    CHECK(rd__flat_hw_flags_why(ICO_DF_FBA | ICO_DF_PABE | ICO_DF_FIX_FACTOR | ICO_DF_PREMUL |
                                ICO_DF_NODUAL_FACTOR | ICO_DF_NODUAL_ALPHA_PASS) ==
          RD_FLAT_HW_WHY_NONE);
    CHECK(rd__flat_hw_flags_why(ICO_DF_TEXTURED) == RD_FLAT_HW_WHY_FLAGS);
    CHECK(rd__flat_hw_flags_why(ICO_DF_DATE) == RD_FLAT_HW_WHY_FLAGS);
    CHECK(rd__flat_hw_flags_why(ICO_DF_DATE | ICO_DF_DATM) == RD_FLAT_HW_WHY_FLAGS);
    CHECK(rd__flat_hw_flags_why(ICO_DF_PLANE) == RD_FLAT_HW_WHY_FLAGS);
    CHECK(rd__flat_hw_flags_why(ICO_DF_AA1_FULL) == RD_FLAT_HW_WHY_FLAGS);
    CHECK(rd__flat_hw_untextured(ICO_DF_FBA) && !rd__flat_hw_untextured(ICO_DF_TEXTURED));
    /* the twin */
    const RdPipeKeyInt g = formKey();
    const RdPipeKeyInt t = rd__flat_hw_twin(&g);
    RdPipeKeyInt back = t;
    back.fs = g.fs;
    CHECK(t.fs == RD_FS_SPRITE_FLAT && memcmp(&back, &g, sizeof(g)) == 0);
}

static void testKeys(void)
{
    rd__flat_hw_init(); /* no device: no module */
    RdPipeKeyInt set[12];
    memset(set, 0, sizeof(set));
    set[0] = formKey();
    set[1] = formKey();
    set[1].gs.blend = RD_BLEND_COUNT;
    set[2] = formKey();
    set[2].fs = RD_FS_SPRITE_TEXA;
    CHECK(rd__flat_hw_keys(set, 12, 3, 3) == 3);
    const bool nd = g_rd.noDual;
    g_rd.noDual = false;
    g_rd.fs[RD_FS_SPRITE_FLAT].id = 77;
    CHECK(rd__flat_hw_keys(set, 12, 3, 3) == 5);
    CHECK(set[3].fs == RD_FS_SPRITE_FLAT && set[3].gs.blend == RD_BLEND_LERP_AS);
    CHECK(set[4].fs == RD_FS_SPRITE_FLAT && set[4].gs.blend == RD_BLEND_COUNT);
    g_rd.fs[RD_FS_SPRITE_FLAT].id = 0;
    /* without dual-source blending: the blended key's pair (the colour pass
     * RGB, the alpha pass A), the unblended key's one pass, each by its
     * _nodual twin */
    g_rd.noDual = true;
    g_rd.fsNoDual[RD_FS_SPRITE_FLAT].id = 78;
    CHECK(rd__flat_hw_keys(set, 12, 3, 3) == 6);
    CHECK(set[3].fs == RD_FS_SPRITE_FLAT && set[3].gs.nodual == 1 && set[3].gs.colorMask == 0x7);
    CHECK(set[4].fs == RD_FS_SPRITE_FLAT && set[4].gs.nodual == 1 && set[4].gs.colorMask == 0x8);
    CHECK(set[5].fs == RD_FS_SPRITE_FLAT && set[5].gs.nodual == 1 && set[5].gs.colorMask == 0xF);
    g_rd.fsNoDual[RD_FS_SPRITE_FLAT].id = 0;
    g_rd.noDual = nd;
    printf("  the start-up set's twins checked\n");
}

static void testNote(void)
{
    IcoDrawCB cb;
    memset(&cb, 0, sizeof(cb));
    const RdPipeKeyInt k = formKey();
    const RhiPipeline p = {5};
    uint64_t taken = 9, seen = 9;
    int why = -1;
    /* no device: the module is not made, so an untextured draw is seen and
     * kept for that; a textured one is not this entry's */
    testSetEnv("ICO_LOSS_ROW", NULL);
    testSetEnv("ICO_RD_FLAT_HW", NULL);
    rd__flat_hw_init();
    cb.mode[0] = ICO_DF_TEXTURED | ICO_DF_TCC_RGBA;
    rd__flat_hw_note(&k, &cb);
    rd__flat_hw_counts(&taken, &seen, &why);
    CHECK(taken == 0 && seen == 0);
    cb.mode[0] = ICO_DF_FBA;
    rd__flat_hw_note(&k, &cb);
    rd__flat_hw_counts(&taken, &seen, &why);
    CHECK(taken == 0 && seen == 1 && why == RD_FLAT_HW_WHY_MODULE);
    CHECK(rd__flat_hw_turn(p, &k).id == 5);
    CHECK(!rd__flat_hw_on());
    /* the loss ladder's rung: off for the start */
    testSetEnv("ICO_LOSS_ROW", "1");
    rd__flat_hw_init();
    rd__flat_hw_note(&k, &cb);
    rd__flat_hw_counts(&taken, &seen, &why);
    CHECK(seen == 1 && why == RD_FLAT_HW_WHY_OFF);
    testSetEnv("ICO_LOSS_ROW", NULL);
    /* the tests' switch 0 */
    testSetEnv("ICO_RD_FLAT_HW", "0");
    rd__flat_hw_init();
    rd__flat_hw_note(&k, &cb);
    rd__flat_hw_counts(&taken, &seen, &why);
    CHECK(seen == 1 && why == RD_FLAT_HW_WHY_OFF);
    testSetEnv("ICO_RD_FLAT_HW", NULL);
    /* the bench's force off over the default */
    rd__flat_hw_init();
    rd__flat_hw_force(0);
    rd__flat_hw_note(&k, &cb);
    rd__flat_hw_counts(&taken, &seen, &why);
    CHECK(seen == 1 && why == RD_FLAT_HW_WHY_OFF);
    rd__flat_hw_force(-1);
    /* the bench's variant of the second form: a Z-writing key kept for it,
       the first form not (kept for the module, as before) */
    {
        RdPipeKeyInt z = formKey();
        z.gs.zwrite = RD_ZWRITE_ON;
        rd__flat_hw_init();
        CHECK(rd__flat_hw_ext_on());
        rd__flat_hw_ext_force(0);
        CHECK(!rd__flat_hw_ext_on());
        rd__flat_hw_note(&z, &cb);
        rd__flat_hw_counts(&taken, &seen, &why);
        CHECK(seen == 1 && why == RD_FLAT_HW_WHY_EXT);
        rd__flat_hw_note(&k, &cb);
        rd__flat_hw_counts(&taken, &seen, &why);
        CHECK(seen == 2 && why == RD_FLAT_HW_WHY_MODULE);
        rd__flat_hw_ext_force(-1);
        rd__flat_hw_note(&z, &cb);
        rd__flat_hw_counts(&taken, &seen, &why);
        CHECK(seen == 3 && why == RD_FLAT_HW_WHY_MODULE);
        /* a depth test: not a key of either form */
        z.gs.ztst = RD_ZTST_GEQUAL;
        rd__flat_hw_ext_force(0);
        rd__flat_hw_note(&z, &cb);
        rd__flat_hw_counts(&taken, &seen, &why);
        CHECK(seen == 4 && why == RD_FLAT_HW_WHY_MODULE);
        rd__flat_hw_ext_force(-1);
    }
    /* the rc bench's row over a refused self-test (rd_try_rows.h): the gate
       takes a self-test that ran and failed by its bytes alone */
    CHECK(rd__flat_hw_refused_gate(true, true, 2, "failed at texel 0 of case p4xl"));
    CHECK(rd__flat_hw_refused_gate(true, true, 2, "failed on 2026-12-12 17:53 under x"));
    CHECK(!rd__flat_hw_refused_gate(true, true, 1, "passed: 7850384 texels the same"));
    CHECK(!rd__flat_hw_refused_gate(true, true, 0, ""));
    CHECK(!rd__flat_hw_refused_gate(true, true, 2, "not run: its textures, case p4xl"));
    CHECK(!rd__flat_hw_refused_gate(true, true, 2, NULL));
    CHECK(!rd__flat_hw_refused_gate(false, true, 2, "failed at texel 0 of case p4xl"));
    CHECK(!rd__flat_hw_refused_gate(true, false, 2, "failed at texel 0 of case p4xl"));
    rd__flat_hw_init();
    CHECK(!rd__flat_hw_refused() && !rd__flat_hw_on()); /* no device: no self-test failed */
    /* the second-source guard's raise: never to level 2 (a list's first pass
       alone, which the raising checks do not judge), 3 from 1 or 2, 4 from 3 */
    CHECK(rd__flat_hw_guard_next(1) == 3 && rd__flat_hw_guard_next(2) == 3 &&
          rd__flat_hw_guard_next(3) == 4 && rd__flat_hw_guard_next(4) == 0 &&
          rd__flat_hw_guard_next(0) == 0 && rd__flat_hw_guard_level() == 0);
    /* a key of another module: not this entry's */
    RdPipeKeyInt other = formKey();
    other.fs = RD_FS_SPRITE_TEXA;
    rd__flat_hw_init();
    rd__flat_hw_note(&other, &cb);
    rd__flat_hw_counts(&taken, &seen, &why);
    CHECK(seen == 0);
    printf("  the note and the turn checked\n");
}

int main(void)
{
    printf("rd_flat_hw_test\n");
    testGate();
    testKeys();
    testNote();
    CHECK(rd__flat_hw_env("0") == 0 && rd__flat_hw_env("1") == 1 &&
          rd__flat_hw_env("sabotage") == 2 && rd__flat_hw_env("") == -1);
    CHECK(strcmp(rd__flat_hw_why_text(RD_FLAT_HW_WHY_NONE), "drawn by sprite_flat_ps") == 0);
    CHECK(strcmp(rd__flat_hw_why_text(99), "?") == 0);
    for (int w = 0; w < RD_FLAT_HW_WHY_COUNT; w++) {
        CHECK(strcmp(rd__flat_hw_why_text(w), "?") != 0);
    }
    if (failures) {
        printf("rd_flat_hw_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_flat_hw_test: ok\n");
    return 0;
}
