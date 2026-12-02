/* rd_reduce_hw_test.c: the pure parts of the reduction above 1x by its own
 * entry (port/render/rd_reduce_hw.c, CPU only).
 *   rd__reduce_hw_key_ok: a key of the reduction's form taken, each field
 *     that picks another module or state refused
 *   rd__reduce_hw_flags_why: each held flag refused, the run-time ones free
 *   the twin: fs RD_FS_SPRITE_REDUCE, every other byte the same
 *   the start-up set: no twin without the module; with a stand-in module one
 *     twin a key of the form, none for another key
 *   the note and the turn: nothing outside the window; inside it a draw
 *     counted and kept with its reason where the module is missing, the
 *     bind untouched
 *   the loss ladder: ICO_LOSS_ROW 1 at init turns it off for the start
 *   ICO_RD_REDUCE_HW's words */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

static RdPipeKeyInt formKey(void)
{
    RdPipeKeyInt k;
    memset(&k, 0, sizeof(k));
    k.fs = RD_FS_SPRITE;
    k.vs = RD_VS_SPRITE_UI;
    k.dst = RHI_DST_READ_NONE;
    k.colorFmt = RHI_FMT_RGBA8_UNORM;
    k.depthFmt = RHI_FMT_UNKNOWN;
    k.gs.program = RD_PROG_SCREEN;
    k.gs.blend = RD_BLEND_COUNT;
    k.gs.atst = RD_ATST_ALWAYS;
    k.gs.date = RD_DATE_OFF;
    k.gs.colorMask = 0xF;
    k.gs.stencil = RD_STENCIL_OFF;
    k.gs.prim = RD_PRIM_TRIANGLES;
    return k;
}

static void testGate(void)
{
    RdPipeKeyInt k = formKey();
    CHECK(rd__reduce_hw_key_ok(&k));
    k.vs = RD_VS_SPRITE_WORLD;
    CHECK(rd__reduce_hw_key_ok(&k));
    k.gs.nodual = 1;
    CHECK(rd__reduce_hw_key_ok(&k)); /* the _nodual entry's plain pass */
    for (unsigned bit = 2; bit <= 8; bit <<= 1) {
        k.gs.nodual = (uint8_t)(1u | bit); /* the discard-free, fast and one-pass modules */
        CHECK(!rd__reduce_hw_key_ok(&k));
    }
#define REFUSED(field, value)                                                                      \
    do {                                                                                           \
        RdPipeKeyInt r = formKey();                                                                \
        r.field = value;                                                                           \
        CHECK(!rd__reduce_hw_key_ok(&r));                                                          \
    } while (0)
    REFUSED(fs, RD_FS_SPRITE_TEXA);
    REFUSED(fs, RD_FS_SPRITE_REDUCE);
    REFUSED(dst, RHI_DST_READ_STORAGE);
    REFUSED(colorFmt, RHI_FMT_RGBA8_UINT);
    REFUSED(depthFmt, RHI_FMT_D32F_S8);
    REFUSED(gs.blend, RD_BLEND_LERP_AS);
    REFUSED(gs.colorMask, 0x7);
    REFUSED(gs.stencil, RD_STENCIL_DATE_TEST0);
    REFUSED(gs.aa1, 1);
    REFUSED(gs.msaa, 4);
    REFUSED(gs.afailSplit, 1);
    REFUSED(gs.prim, RD_PRIM_LINES);
#undef REFUSED
    /* the held flags, one by one; the run-time ones free */
    const uint32_t held[] = {ICO_DF_DATE,         ICO_DF_DATM,     ICO_DF_DATE_DST,
                             ICO_DF_ABOVE1X,      ICO_DF_GS_LOD,   ICO_DF_GS_BILINEAR_GRID,
                             ICO_DF_PLANE,        ICO_DF_AA1_FULL, ICO_DF_AA1_MSB_SET,
                             ICO_DF_AA1_MSB_CLEAR};
    const uint32_t base = ICO_DF_TEXTURED | ICO_DF_TCC_RGBA;
    CHECK(rd__reduce_hw_flags_why(base) == RD_REDUCE_HW_WHY_NONE);
    for (size_t i = 0; i < sizeof(held) / sizeof(held[0]); i++) {
        CHECK(rd__reduce_hw_flags_why(base | held[i]) == RD_REDUCE_HW_WHY_FLAGS);
    }
    const uint32_t runTime[] = {ICO_DF_DECAL,        ICO_DF_FBA,           ICO_DF_PABE,
                                ICO_DF_FIX_FACTOR,   ICO_DF_PREMUL,        ICO_DF_NEAREST,
                                ICO_DF_FOLD,         ICO_DF_NODUAL_FACTOR, ICO_DF_NODUAL_ALPHA_PASS,
                                ICO_DF_TEXA_CLAMP_S, ICO_DF_TEXA_CLAMP_T,  ICO_DF_C1_DST};
    for (size_t i = 0; i < sizeof(runTime) / sizeof(runTime[0]); i++) {
        CHECK(rd__reduce_hw_flags_why(base | runTime[i]) == RD_REDUCE_HW_WHY_NONE);
    }
    CHECK(rd__reduce_hw_flags_why(0) == RD_REDUCE_HW_WHY_NONE); /* untextured: read at run time */
    /* the twin */
    const RdPipeKeyInt g = formKey();
    RdPipeKeyInt t = rd__reduce_hw_twin(&g);
    CHECK(t.fs == RD_FS_SPRITE_REDUCE);
    t.fs = g.fs;
    CHECK(memcmp(&t, &g, sizeof(t)) == 0);
}

static void testKeysAndNote(void)
{
    rd__reduce_hw_init(); /* no device: no module */
    RdPipeKeyInt set[8];
    set[0] = formKey();
    set[1] = formKey();
    set[1].gs.blend = RD_BLEND_LERP_AS;
    CHECK(rd__reduce_hw_keys(set, 8, 2, 2) == 2);
    /* a stand-in module: one twin, for the key of the form */
    g_rd.fs[RD_FS_SPRITE_REDUCE].id = 77;
    const bool nd = g_rd.noDual;
    g_rd.noDual = false;
    CHECK(rd__reduce_hw_keys(set, 8, 2, 2) == 3);
    CHECK(set[2].fs == RD_FS_SPRITE_REDUCE && set[2].gs.blend == RD_BLEND_COUNT);
    g_rd.fs[RD_FS_SPRITE_REDUCE].id = 0;
    g_rd.noDual = nd;
    /* the note and the turn */
    IcoDrawCB cb;
    memset(&cb, 0, sizeof(cb));
    cb.mode[0] = ICO_DF_TEXTURED | ICO_DF_TCC_RGBA;
    const RdPipeKeyInt k = formKey();
    const RhiPipeline p = {5};
    uint64_t taken = 9, seen = 9;
    int why = -1;
    rd__reduce_hw_note(&k, &cb); /* outside the window: nothing */
    rd__reduce_hw_counts(&taken, &seen, &why);
    CHECK(taken == 0 && seen == 0);
    CHECK(rd__reduce_hw_turn(p, &k).id == 5);
    rd__reduce_hw_begin();
    rd__reduce_hw_note(&k, &cb);
    CHECK(rd__reduce_hw_turn(p, &k).id == 5); /* no module: the bind untouched */
    rd__reduce_hw_end();
    rd__reduce_hw_counts(&taken, &seen, &why);
    CHECK(taken == 0 && seen == 1 && why == RD_REDUCE_HW_WHY_MODULE);
    CHECK(!rd__reduce_hw_on());
    /* the loss ladder: off for the start, counted as off */
    testSetEnv("ICO_LOSS_ROW", "1");
    rd__reduce_hw_init();
    rd__reduce_hw_begin();
    rd__reduce_hw_note(&k, &cb);
    rd__reduce_hw_end();
    rd__reduce_hw_counts(&taken, &seen, &why);
    CHECK(seen == 1 && taken == 0 && why == RD_REDUCE_HW_WHY_OFF);
    testSetEnv("ICO_LOSS_ROW", NULL);
    rd__reduce_hw_init();
    printf("  keys, note, turn and the loss rung checked\n");
}

int main(void)
{
    printf("rd_reduce_hw_test\n");
    testGate();
    testKeysAndNote();
    CHECK(rd__reduce_hw_env("0") == 0 && rd__reduce_hw_env("1") == 1 &&
          rd__reduce_hw_env("sabotage") == 2 && rd__reduce_hw_env("") == -1);
    CHECK(strcmp(rd__reduce_hw_why_text(RD_REDUCE_HW_WHY_NONE), "drawn by sprite_reduce_ps") == 0);
    CHECK(strcmp(rd__reduce_hw_why_text(99), "?") == 0);
    if (failures) {
        printf("rd_reduce_hw_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_reduce_hw_test: ok\n");
    return 0;
}
