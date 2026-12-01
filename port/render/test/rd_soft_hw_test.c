/* rd_soft_hw_test.c: the pure parts of the softening's composite by the
 * lean sprite entry (port/render/rd_soft_hw.c, CPU only).
 *   rd__soft_hw_key_ok: the composite's form taken (a LERP blend, no depth
 *     or a depth with Z ALWAYS and no write, the two-pass blend's colour and
 *     alpha passes under the _nodual entry), each field that picks another
 *     module or state refused
 *   rd__soft_hw_flags_why: each held flag refused, the run-time ones free
 *   rd__soft_hw_run_holds: which command's note a bind takes
 *   the start-up set: no twin without the module; with a stand-in module one
 *     twin for the blended key (two without dual-source blending: its
 *     pair's), none for the reduction's own form (that is rd_reduce_hw.c's)
 *     or another key
 *   the note: nothing for a draw outside the softening's pass; the turn
 *     leaves an unnoted bind alone
 *   ICO_RD_SOFT_HW's words */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_reduce_hw.h"
#include "rd_soft_hw.h"
#include "shader_consts.h"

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
    k.gs.blend = RD_BLEND_LERP_AS; /* the LERP path's key (canonicalBlend) */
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
    CHECK(rd__soft_hw_key_ok(&k));
    k.depthFmt = RHI_FMT_D32F_S8;
    k.gs.ztst = RD_ZTST_ALWAYS;
    k.gs.zwrite = RD_ZWRITE_OFF;
    CHECK(rd__soft_hw_key_ok(&k)); /* a depth neither tested nor written */
    k.gs.zwrite = RD_ZWRITE_ON;
    CHECK(!rd__soft_hw_key_ok(&k));
    k.gs.zwrite = RD_ZWRITE_OFF;
    k.gs.ztst = RD_ZTST_GEQUAL;
    CHECK(!rd__soft_hw_key_ok(&k));
    k = formKey();
    k.gs.nodual = 1;
    CHECK(rd__soft_hw_key_ok(&k)); /* the _nodual entry's pass */
    k.gs.nodual = 1u | 8u; /* the one-pass blend's colour pass, mask RGBA: the same module */
    CHECK(rd__soft_hw_key_ok(&k));
    k.gs.nodual = 1u | 2u; /* a discard-free twin's bit: another module */
    CHECK(!rd__soft_hw_key_ok(&k));
    /* the two-pass blend's pair (rd__expand_no_dual) under the _nodual entry */
    k = formKey();
    k.gs.nodual = 1;
    k.gs.colorMask = 0x7;
    CHECK(rd__soft_hw_key_ok(&k)); /* the colour pass */
    k.gs.colorMask = 0x8;
    k.gs.blend = RD_BLEND_COUNT;
    CHECK(rd__soft_hw_key_ok(&k)); /* the alpha pass */
    k.gs.colorMask = 0x3;
    CHECK(!rd__soft_hw_key_ok(&k));
    k = formKey();
    k.gs.colorMask = 0x8; /* A alone with dual-source blending: not the pair */
    CHECK(!rd__soft_hw_key_ok(&k));
    k.gs.nodual = 1u | 8u;
    CHECK(!rd__soft_hw_key_ok(&k));
    /* a note's bind: inside a run (owner = the opener's ordinal + 1) the
     * opener's command up to the one being replayed, which noted the next
     * run's draw before the flush; outside a run the command itself */
    CHECK(rd__soft_hw_run_holds(29, 30, 36));
    CHECK(rd__soft_hw_run_holds(31, 30, 36));
    CHECK(!rd__soft_hw_run_holds(36, 30, 36));
    CHECK(!rd__soft_hw_run_holds(28, 30, 36));
    CHECK(rd__soft_hw_run_holds(35, 0, 35));
    CHECK(!rd__soft_hw_run_holds(34, 0, 35));
#define REFUSED(field, value)                                                                      \
    do {                                                                                           \
        RdPipeKeyInt r = formKey();                                                                \
        r.field = value;                                                                           \
        CHECK(!rd__soft_hw_key_ok(&r));                                                            \
    } while (0)
    REFUSED(fs, RD_FS_SPRITE_TEXA);
    REFUSED(fs, RD_FS_SPRITE_REDUCE);
    REFUSED(dst, RHI_DST_READ_STORAGE);
    REFUSED(colorFmt, RHI_FMT_RGBA8_UINT);
    REFUSED(gs.colorMask, 0x7);
    REFUSED(gs.stencil, RD_STENCIL_DATE_TEST0);
    REFUSED(gs.aa1, 1);
    REFUSED(gs.msaa, 4);
    REFUSED(gs.afailSplit, 1);
    REFUSED(gs.prim, RD_PRIM_LINES);
#undef REFUSED
    const uint32_t base = ICO_DF_TEXTURED | ICO_DF_TCC_RGBA;
    CHECK(rd__soft_hw_flags_why(base) == RD_SOFT_HW_WHY_NONE);
    CHECK(rd__soft_hw_flags_why(base | ICO_DF_DATE) == RD_SOFT_HW_WHY_FLAGS);
    CHECK(rd__soft_hw_flags_why(base | ICO_DF_ABOVE1X) == RD_SOFT_HW_WHY_FLAGS);
    CHECK(rd__soft_hw_flags_why(base | ICO_DF_GS_LOD) == RD_SOFT_HW_WHY_FLAGS);
    CHECK(rd__soft_hw_flags_why(base | ICO_DF_FIX_FACTOR | ICO_DF_NODUAL_FACTOR) ==
          RD_SOFT_HW_WHY_NONE);
}

static void testKeysAndNote(void)
{
    rd__reduce_hw_init();
    rd__soft_hw_init(); /* no device: no module */
    RdPipeKeyInt set[8];
    set[0] = formKey();
    set[1] = formKey();
    set[1].gs.blend = RD_BLEND_COUNT; /* the reduction's own form: rd_reduce_hw.c's twin */
    set[2] = formKey();
    set[2].fs = RD_FS_SPRITE_TEXA;
    CHECK(rd__soft_hw_keys(set, 8, 3, 3) == 3);
    g_rd.fs[RD_FS_SPRITE_REDUCE].id = 77;
    const bool nd = g_rd.noDual;
    g_rd.noDual = false;
    CHECK(rd__soft_hw_keys(set, 8, 3, 3) == 4);
    CHECK(set[3].fs == RD_FS_SPRITE_REDUCE && set[3].gs.blend == RD_BLEND_LERP_AS);
    g_rd.fs[RD_FS_SPRITE_REDUCE].id = 0;
    /* without dual-source blending: the twin of each pass of the blended
     * key's pair (the colour pass RGB, the alpha pass A), none for the
     * reduction's own form or another key */
    g_rd.noDual = true;
    g_rd.fsNoDual[RD_FS_SPRITE_REDUCE].id = 78;
    CHECK(rd__soft_hw_keys(set, 8, 3, 3) == 5);
    CHECK(set[3].fs == RD_FS_SPRITE_REDUCE && set[3].gs.nodual == 1 && set[3].gs.colorMask == 0x7);
    CHECK(set[4].fs == RD_FS_SPRITE_REDUCE && set[4].gs.nodual == 1 && set[4].gs.colorMask == 0x8);
    g_rd.fsNoDual[RD_FS_SPRITE_REDUCE].id = 0;
    g_rd.noDual = nd;
    IcoDrawCB cb;
    memset(&cb, 0, sizeof(cb));
    cb.mode[0] = ICO_DF_TEXTURED | ICO_DF_TCC_RGBA;
    const RdPipeKeyInt k = formKey();
    const RhiPipeline p = {5};
    uint64_t taken = 9, seen = 9;
    int why = -1;
    rd__soft_hw_note(NULL, &k, &cb); /* no replay: not the composite */
    rd__soft_hw_counts(&taken, &seen, &why);
    CHECK(taken == 0 && seen == 0);
    CHECK(rd__soft_hw_turn(p, &k).id == 5);
    CHECK(!rd__soft_hw_on());
    printf("  keys, note and turn checked\n");
}

int main(void)
{
    printf("rd_soft_hw_test\n");
    testGate();
    testKeysAndNote();
    CHECK(rd__soft_hw_env("0") == 0 && rd__soft_hw_env("1") == 1 &&
          rd__soft_hw_env("sabotage") == 2 && rd__soft_hw_env("") == -1);
    CHECK(strcmp(rd__soft_hw_why_text(RD_SOFT_HW_WHY_NONE), "drawn by sprite_reduce_ps") == 0);
    CHECK(strcmp(rd__soft_hw_why_text(99), "?") == 0);
    if (failures) {
        printf("rd_soft_hw_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_soft_hw_test: ok\n");
    return 0;
}
