/* rd_a1x_hw_test.c: the pure parts of a textured screen draw above 1x by
 * its own entry (port/render/rd_a1x_hw.c, CPU only).
 *   rd__a1x_hw_key_ok: rd_soft_hw.c's form taken (any fixed-function blend
 *     or none, no depth or a depth with Z ALWAYS and no write, the two-pass
 *     blend's colour and alpha passes under the _nodual entry), each field
 *     that picks another module or state refused
 *   rd__a1x_hw_flags_why: TEXTURED and ABOVE1X wanted, each held flag (DATE,
 *     the GS's levels, the fades fold, the planes) refused, the run-time
 *     ones (the pairs, the clamps, FBA, PABE, NEAREST, DECAL) free
 *   the twin: fs RD_FS_SPRITE_A1X, every other byte the same
 *   the start-up set: no twin without the module; with a stand-in module the
 *     twin of each key of the form, the unblended one too (two for the
 *     blended key without dual-source blending: its pair's), none for
 *     another key
 *   the note: a draw not above 1x not seen; one above 1x seen and kept
 *     with the reason (no module; off on the loss ladder's rung and by the
 *     switch's 0); the turn leaves an unnoted bind alone
 *   ICO_RD_A1X_HW's words */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_a1x_hw.h"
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
    CHECK(rd__a1x_hw_key_ok(&k));
    CHECK(!rd__a1x_hw_key_ok(NULL));
    k.depthFmt = RHI_FMT_UNKNOWN;
    CHECK(rd__a1x_hw_key_ok(&k)); /* the join's pass without the depth */
    k = formKey();
    k.gs.zwrite = RD_ZWRITE_ON;
    CHECK(!rd__a1x_hw_key_ok(&k));
    k = formKey();
    k.gs.ztst = RD_ZTST_GEQUAL;
    CHECK(!rd__a1x_hw_key_ok(&k));
    k = formKey();
    k.gs.blend = RD_BLEND_COUNT;
    CHECK(rd__a1x_hw_key_ok(&k)); /* unblended */
    k = formKey();
    k.gs.nodual = 1;
    k.gs.colorMask = 0x7;
    CHECK(rd__a1x_hw_key_ok(&k)); /* the two-pass blend's colour pass */
    k.gs.colorMask = 0x8;
    k.gs.blend = RD_BLEND_COUNT;
    CHECK(rd__a1x_hw_key_ok(&k)); /* and its alpha pass */
    k.gs.nodual = 1u | 8u;        /* the one-pass module */
    CHECK(!rd__a1x_hw_key_ok(&k));
#define REFUSED(field, value)                                                                      \
    do {                                                                                           \
        RdPipeKeyInt r = formKey();                                                                \
        r.field = value;                                                                           \
        CHECK(!rd__a1x_hw_key_ok(&r));                                                             \
    } while (0)
    REFUSED(fs, RD_FS_SPRITE_TEXA);
    REFUSED(fs, RD_FS_SPRITE_REDUCE);
    REFUSED(fs, RD_FS_SPRITE_A1X);
    REFUSED(fs, RD_FS_SPRITE_PLANES);
    REFUSED(dst, RHI_DST_READ_STORAGE);
    REFUSED(dst, RHI_DST_READ_ATTACHMENT);
    REFUSED(colorFmt, RHI_FMT_RGBA8_UINT);
    REFUSED(gs.colorMask, 0x7);
    REFUSED(gs.stencil, RD_STENCIL_DATE_TEST0);
    REFUSED(gs.date, RD_DATE_DEST_ALPHA_0);
    REFUSED(gs.aa1, 1);
    REFUSED(gs.msaa, 4);
    REFUSED(gs.afailSplit, 1);
    REFUSED(gs.prim, RD_PRIM_LINES);
    REFUSED(vs, RD_VS_SPRITE_STQ_UI);
#undef REFUSED
    /* the DrawCB's first word: a textured draw above 1x, the loads form and
     * the pairs form alike */
    const uint32_t base = ICO_DF_TEXTURED | ICO_DF_ABOVE1X | ICO_DF_TCC_RGBA | ICO_DF_PABE;
    CHECK(rd__a1x_hw_flags_why(base) == RD_A1X_HW_WHY_NONE);
    CHECK(rd__a1x_hw_flags_why(base | ICO_DF_A1X_PAIRS | ICO_DF_TEXA_CLAMP_S | ICO_DF_FBA |
                               ICO_DF_NEAREST | ICO_DF_DECAL) == RD_A1X_HW_WHY_NONE);
    CHECK(rd__a1x_hw_flags_why(ICO_DF_TEXTURED) == RD_A1X_HW_WHY_FLAGS);
    CHECK(rd__a1x_hw_flags_why(ICO_DF_ABOVE1X) == RD_A1X_HW_WHY_FLAGS);
    CHECK(rd__a1x_hw_flags_why(base | ICO_DF_DATE) == RD_A1X_HW_WHY_FLAGS);
    CHECK(rd__a1x_hw_flags_why(base | ICO_DF_GS_LOD) == RD_A1X_HW_WHY_FLAGS);
    CHECK(rd__a1x_hw_flags_why(base | ICO_DF_GS_BILINEAR_GRID) == RD_A1X_HW_WHY_FLAGS);
    CHECK(rd__a1x_hw_flags_why(base | ICO_DF_FOLD) == RD_A1X_HW_WHY_FLAGS);
    CHECK(rd__a1x_hw_flags_why(base | ICO_DF_PLANE) == RD_A1X_HW_WHY_FLAGS);
    CHECK(rd__a1x_hw_wanted_draw(base) && !rd__a1x_hw_wanted_draw(ICO_DF_TEXTURED));
    /* the twin */
    const RdPipeKeyInt g = formKey();
    const RdPipeKeyInt t = rd__a1x_hw_twin(&g);
    RdPipeKeyInt back = t;
    back.fs = g.fs;
    CHECK(t.fs == RD_FS_SPRITE_A1X && memcmp(&back, &g, sizeof(g)) == 0);
}

static void testKeys(void)
{
    rd__a1x_hw_init(); /* no device: no module */
    RdPipeKeyInt set[12];
    memset(set, 0, sizeof(set));
    set[0] = formKey();
    set[1] = formKey();
    set[1].gs.blend = RD_BLEND_COUNT;
    set[2] = formKey();
    set[2].fs = RD_FS_SPRITE_TEXA;
    CHECK(rd__a1x_hw_keys(set, 12, 3, 3) == 3);
    const bool nd = g_rd.noDual;
    g_rd.noDual = false;
    g_rd.fs[RD_FS_SPRITE_A1X].id = 77;
    CHECK(rd__a1x_hw_keys(set, 12, 3, 3) == 5);
    CHECK(set[3].fs == RD_FS_SPRITE_A1X && set[3].gs.blend == RD_BLEND_LERP_AS);
    CHECK(set[4].fs == RD_FS_SPRITE_A1X && set[4].gs.blend == RD_BLEND_COUNT);
    g_rd.fs[RD_FS_SPRITE_A1X].id = 0;
    /* without dual-source blending: the blended key's pair (the colour pass
     * RGB, the alpha pass A), the unblended key's one pass, each by its
     * _nodual twin */
    g_rd.noDual = true;
    g_rd.fsNoDual[RD_FS_SPRITE_A1X].id = 78;
    CHECK(rd__a1x_hw_keys(set, 12, 3, 3) == 6);
    CHECK(set[3].fs == RD_FS_SPRITE_A1X && set[3].gs.nodual == 1 && set[3].gs.colorMask == 0x7);
    CHECK(set[4].fs == RD_FS_SPRITE_A1X && set[4].gs.nodual == 1 && set[4].gs.colorMask == 0x8);
    CHECK(set[5].fs == RD_FS_SPRITE_A1X && set[5].gs.nodual == 1 && set[5].gs.colorMask == 0xF);
    g_rd.fsNoDual[RD_FS_SPRITE_A1X].id = 0;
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
    /* no device: the module is not made, so a draw above 1x is seen and kept
     * for that; one not above 1x is not this entry's */
    testSetEnv("ICO_LOSS_ROW", NULL);
    testSetEnv("ICO_RD_A1X_HW", NULL);
    rd__a1x_hw_init();
    cb.mode[0] = ICO_DF_TEXTURED | ICO_DF_TCC_RGBA; /* not above 1x */
    rd__a1x_hw_note(&k, &cb);
    rd__a1x_hw_counts(&taken, &seen, &why);
    CHECK(taken == 0 && seen == 0);
    cb.mode[0] = ICO_DF_TEXTURED | ICO_DF_ABOVE1X | ICO_DF_A1X_PAIRS;
    rd__a1x_hw_note(&k, &cb);
    rd__a1x_hw_counts(&taken, &seen, &why);
    CHECK(taken == 0 && seen == 1 && why == RD_A1X_HW_WHY_MODULE);
    CHECK(rd__a1x_hw_turn(p, &k).id == 5);
    CHECK(!rd__a1x_hw_on());
    /* the loss ladder's rung: off for the start */
    testSetEnv("ICO_LOSS_ROW", "1");
    rd__a1x_hw_init();
    rd__a1x_hw_note(&k, &cb);
    rd__a1x_hw_counts(&taken, &seen, &why);
    CHECK(seen == 1 && why == RD_A1X_HW_WHY_OFF);
    testSetEnv("ICO_LOSS_ROW", NULL);
    /* the tests' switch 0 */
    testSetEnv("ICO_RD_A1X_HW", "0");
    rd__a1x_hw_init();
    rd__a1x_hw_note(&k, &cb);
    rd__a1x_hw_counts(&taken, &seen, &why);
    CHECK(seen == 1 && why == RD_A1X_HW_WHY_OFF);
    testSetEnv("ICO_RD_A1X_HW", NULL);
    /* the bench's force off over the default */
    rd__a1x_hw_init();
    rd__a1x_hw_force(0);
    rd__a1x_hw_note(&k, &cb);
    rd__a1x_hw_counts(&taken, &seen, &why);
    CHECK(seen == 1 && why == RD_A1X_HW_WHY_OFF);
    rd__a1x_hw_force(-1);
    /* a key of another module: not this entry's */
    RdPipeKeyInt other = formKey();
    other.fs = RD_FS_SPRITE_TEXA;
    rd__a1x_hw_init();
    rd__a1x_hw_note(&other, &cb);
    rd__a1x_hw_counts(&taken, &seen, &why);
    CHECK(seen == 0);
    printf("  the note and the turn checked\n");
}

int main(void)
{
    printf("rd_a1x_hw_test\n");
    testGate();
    testKeys();
    testNote();
    CHECK(rd__a1x_hw_env("0") == 0 && rd__a1x_hw_env("1") == 1 && rd__a1x_hw_env("sabotage") == 2 &&
          rd__a1x_hw_env("") == -1);
    CHECK(strcmp(rd__a1x_hw_why_text(RD_A1X_HW_WHY_NONE), "drawn by sprite_a1x_ps") == 0);
    CHECK(strcmp(rd__a1x_hw_why_text(99), "?") == 0);
    if (failures) {
        printf("rd_a1x_hw_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_a1x_hw_test: ok\n");
    return 0;
}
