/* rd_vtx_price_test.c (rd_vtx_price, CPU): the rc bench's vertex price rows
 * (port/render/rd_vtx_price.h; docs/port/RENDER_PERF_3.md "The vertex and
 * binning side of the big passes, priced"):
 *   the rows' names: each under 96 bytes (RdBenchVariant.name), distinct,
 *     beginning "list 0's" or "list 3's" (never "list 0: " or "list 3: ",
 *     the cost split rows' prefixes) and ending "(vertex price)";
 *   exact: TWICE and SPLIT alone; the pass each row changes;
 *   the half count: whole triangles, at least one, a count under three as
 *     it is; the split point: whole triangles, none under 6 triangles, both
 *     halves together the draw;
 *   the mesh vertex shaders: vu_main_vs, the native draw's six, the plain
 *     path's and the program entries but the particles'; not the sprites',
 *     the particles' or the record stages';
 *   the account's lines empty before it is armed;
 *   the passes' count (L3_EMPTY in force, no device): SCENE's second pass's
 *     draws left out, then a pass begun on no target (the crack fill's own,
 *     rd_crack_fill.c: rd__vtxp_pass(0, ...)) ends it, so its draws are
 *     drawn; another target's pass the same;
 *   the try rows' turned passes of list 0's pass (rd_try_rows.h ZW_LATE,
 *     ZW_EARLY, ZW_NONE, B_NONE): the lean forms of the lean entries and of
 *     their early twins, no form for another entry; the early twin's slot of
 *     each lean entry with a discard, none for nd or another entry; ZW_NONE
 *     leaves out the s and a forms with the depth write in list 0's pass
 *     alone, B_NONE the b form without it, ZW_LATE and ZW_EARLY repeat the
 *     ZW passes (by the entry, by the twin) and nothing else; then the path,
 *     no device: a draw bound to the split's first pass (a, depth written)
 *     left out of list 0's pass under ZW_NONE and counted, the second pass
 *     (b) drawn, the same first pass in list 3's pass drawn; under B_NONE the
 *     b draw left out and the a draw drawn; under ZW_LATE and ZW_EARLY with
 *     no pipeline to make (no device) the a draw drawn as it is, not counted.
 * Exits 1 on the first failure, naming it. */
#include <stdio.h>
#include <string.h>

#include "rd_drawjoin.h" /* rd__dj_pipe_note: the bound pipeline the hook reads */
#include "rd_internal.h"
#include "rd_try_rows.h"
#include "rd_vtx_price.h"
#include "rd_vu_early.h"
#include "rd_vu_lean.h"

static int s_fail;

static void check(bool ok, const char *what)
{
    if (!ok) {
        fprintf(stderr, "rd_vtx_price_test: FAILED: %s\n", what);
        s_fail++;
    }
}

int main(void)
{
    const char *tail = "(vertex price)";
    for (int k = 0; k < RD_VTXP_ROWS; k++) {
        const char *n = rd__vtxp_name(k);
        const size_t len = strlen(n);
        check(len > strlen(tail) && len < 96, "a name's length");
        check(strcmp(n + len - strlen(tail), tail) == 0, "a name ends (vertex price)");
        check(strncmp(n, "list 0's ", 9) == 0 || strncmp(n, "list 3's ", 9) == 0, "a name's list");
        check(strncmp(n, "list 0: ", 8) != 0 && strncmp(n, "list 3: ", 8) != 0,
              "no cost split prefix");
        check(rd__vtxp_pass_of(k) == (strncmp(n, "list 3", 6) == 0 ? 2 : 1), "the pass");
        for (int j = 0; j < k; j++) {
            check(strcmp(n, rd__vtxp_name(j)) != 0, "names distinct");
        }
        check(rd__vtxp_exact(k) == (k == RD_VTXP_TWICE || k == RD_VTXP_SPLIT), "exact rows");
    }
    check(rd__vtxp_name(RD_VTXP_ROWS)[0] == '\0' && rd__vtxp_name(-1)[0] == '\0', "past");
    check(rd__vtxp_pass_of(RD_VTXP_ROWS) == 0, "no pass past the rows");
    check(rd__vtxp_half_count(0) == 0 && rd__vtxp_half_count(2) == 2, "half under 3");
    check(rd__vtxp_half_count(3) == 3 && rd__vtxp_half_count(6) == 3, "half of 1 and 2");
    check(rd__vtxp_half_count(9) == 3 && rd__vtxp_half_count(300) == 150, "half of 3, 100");
    check(rd__vtxp_half_count(301) == 150, "half of 100 and a rest");
    check(rd__vtxp_split_at(15) == 0 && rd__vtxp_split_at(17) == 0, "no split under 6");
    check(rd__vtxp_split_at(18) == 9 && rd__vtxp_split_at(21) == 9, "split of 6 and 7");
    for (uint32_t c = 18; c < 400; c++) {
        const uint32_t a = rd__vtxp_split_at(c);
        check(a % 3u == 0u && a > 0u && a < c && (c - a) >= 9u, "the split's halves");
    }
    check(rd__vtxp_vs_is_mesh(RD_VS_VU_MAIN) && rd__vtxp_vs_is_mesh(RD_VS_VU_NATIVE) &&
              rd__vtxp_vs_is_mesh(RD_VS_VU_NATIVE_MARKS) &&
              rd__vtxp_vs_is_mesh(RD_VS_VU_NATIVE_LIT) &&
              rd__vtxp_vs_is_mesh(RD_VS_VU_NATIVE_LIT_MARKS) &&
              rd__vtxp_vs_is_mesh(RD_VS_VU_NATIVE_SKIN) &&
              rd__vtxp_vs_is_mesh(RD_VS_VU_NATIVE_GRID) && rd__vtxp_vs_is_mesh(RD_VS_VU_PLAIN) &&
              rd__vtxp_vs_is_mesh(RD_VS_VU_PRELIT) && rd__vtxp_vs_is_mesh(RD_VS_VU_GRID_SPEC),
          "the mesh vertex shaders");
    check(!rd__vtxp_vs_is_mesh(RD_VS_SPRITE_UI) && !rd__vtxp_vs_is_mesh(RD_VS_VU_PARTICLE) &&
              !rd__vtxp_vs_is_mesh(RD_VS_VU_PARTICLE_MAIN) &&
              !rd__vtxp_vs_is_mesh(RD_VS_VU_TRI_RULE_PRE) &&
              !rd__vtxp_vs_is_mesh(RD_VS_VU_PRE_PRELIT) && !rd__vtxp_vs_is_mesh(255u),
          "not a mesh vertex shader");
    char buf[512];
    check(rd__vtxp_text(0, buf, sizeof(buf)) == 0 && buf[0] == '\0', "no account unarmed");
    check(rd__vtxp_forced() == -1, "no row in force");
    rd__vtxp_force(RD_VTXP_ROWS);
    check(rd__vtxp_forced() == -1, "a row past them refused");
    {
        const uint32_t scene = rd_target(RD_TARGET_SCENE).id;
        const RhiCommandList cl = {0};
        rd__vtxp_force(RD_VTXP_L3_EMPTY);
        rd__vtxp_pass(scene, RHI_LOAD_CLEAR); /* list 0's */
        check(!rd__vtxp_draw(cl, false, 3, 0, 0, 1), "list 0's draw kept under L3_EMPTY");
        rd__vtxp_pass(scene, RHI_LOAD_LOAD); /* list 3's */
        check(rd__vtxp_draw(cl, false, 3, 0, 0, 1), "list 3's draw left out under L3_EMPTY");
        rd__vtxp_pass(0u, RHI_LOAD_LOAD); /* the crack fill's own pass */
        check(!rd__vtxp_draw(cl, false, 3, 0, 0, 1), "the crack fill's draw left out");
        rd__vtxp_pass(scene + 1u, RHI_LOAD_LOAD); /* another target's */
        check(!rd__vtxp_draw(cl, true, 6, 0, 0, 1), "another target's draw left out");
        rd__vtxp_force(-1);
    }
    /* the try rows' left-out passes: the forms and the rule */
    check(rd__vtxp_lean_form(RD_FS_VU_LEAN_ND) == RD_VL_FORM_ND &&
              rd__vtxp_lean_form(RD_FS_VU_LEAN_ND + 3) == RD_VL_FORM_S &&
              rd__vtxp_lean_form(RD_FS_VU_LEAN_ND + 4) == RD_VL_FORM_A &&
              rd__vtxp_lean_form(RD_FS_VU_LEAN_ND + 7) == RD_VL_FORM_B &&
              rd__vtxp_lean_form(RD_FS_VU_LEAN_ND + RD_VL_ENTRIES) == -1,
          "the lean entries' forms");
    check(rd__vtxp_lean_form(RD_FS_VU_EARLY + RD_VEZ_LEAN) == RD_VL_FORM_S &&
              rd__vtxp_lean_form(RD_FS_VU_EARLY + RD_VEZ_LEAN + 3) == RD_VL_FORM_A &&
              rd__vtxp_lean_form(RD_FS_VU_EARLY + RD_VEZ_LEAN + 4) == RD_VL_FORM_B &&
              rd__vtxp_lean_form(RD_FS_VU_EARLY + RD_VEZ_ENTRIES - 1) == RD_VL_FORM_B,
          "the lean early twins' forms");
    check(rd__vtxp_lean_form(RD_FS_VU_EARLY) == -1 && rd__vtxp_lean_form(RD_FS_FOG) == -1 &&
              rd__vtxp_lean_form(-1) == -1,
          "no form for another entry");
    check(rd__vtxp_drop_rule(1, 1, RD_VL_FORM_A, true) == 1 &&
              rd__vtxp_drop_rule(1, 1, RD_VL_FORM_S, true) == 1,
          "ZW_NONE: the s and a forms with the depth write left out");
    check(rd__vtxp_drop_rule(1, 1, RD_VL_FORM_A, false) == 0 &&
              rd__vtxp_drop_rule(1, 1, RD_VL_FORM_S, false) == 0 &&
              rd__vtxp_drop_rule(1, 1, RD_VL_FORM_B, false) == 0 &&
              rd__vtxp_drop_rule(1, 1, RD_VL_FORM_ND, true) == 0 &&
              rd__vtxp_drop_rule(1, 1, -1, true) == 0 &&
              rd__vtxp_drop_rule(1, 2, RD_VL_FORM_A, true) == 0,
          "ZW_NONE: no depth write, the b and nd forms, another entry, list 3's pass drawn");
    check(rd__vtxp_drop_rule(3, 1, RD_VL_FORM_A, true) == 2 &&
              rd__vtxp_drop_rule(3, 1, RD_VL_FORM_S, true) == 2 &&
              rd__vtxp_drop_rule(4, 1, RD_VL_FORM_A, true) == 3 &&
              rd__vtxp_drop_rule(4, 1, RD_VL_FORM_S, true) == 3,
          "ZW_LATE, ZW_EARLY: the ZW passes repeated");
    check(rd__vtxp_drop_rule(3, 1, RD_VL_FORM_B, false) == 0 &&
              rd__vtxp_drop_rule(4, 1, RD_VL_FORM_A, false) == 0 &&
              rd__vtxp_drop_rule(3, 1, RD_VL_FORM_ND, true) == 0 &&
              rd__vtxp_drop_rule(4, 2, RD_VL_FORM_A, true) == 0 &&
              rd__vtxp_drop_rule(5, 1, RD_VL_FORM_A, true) == 0,
          "ZW_LATE, ZW_EARLY: nothing else repeated; no row past them");
    check(rd__vtxp_early_slot(RD_FS_VU_LEAN_ND + 2) == RD_FS_VU_EARLY + RD_VEZ_LEAN &&
              rd__vtxp_early_slot(RD_FS_VU_LEAN_ND + 4) == RD_FS_VU_EARLY + RD_VEZ_LEAN + 2 &&
              rd__vtxp_early_slot(RD_FS_VU_LEAN_ND + 7) == RD_FS_VU_EARLY + RD_VEZ_ENTRIES - 1 &&
              rd__vtxp_early_slot(RD_FS_VU_EARLY + RD_VEZ_LEAN + 3) ==
                  RD_FS_VU_EARLY + RD_VEZ_LEAN + 3,
          "the early twins' slots");
    check(rd__vtxp_early_slot(RD_FS_VU_LEAN_ND) == -1 &&
              rd__vtxp_early_slot(RD_FS_VU_LEAN_ND + 1) == -1 &&
              rd__vtxp_early_slot(RD_FS_VU_LEAN_ND + RD_VL_ENTRIES) == -1 &&
              rd__vtxp_early_slot(RD_FS_FOG) == -1,
          "no early twin for nd or another entry");
    for (int fs = RD_FS_VU_LEAN_ND + 2; fs < RD_FS_VU_LEAN_ND + RD_VL_ENTRIES; fs++) {
        check(rd__vtxp_lean_form(rd__vtxp_early_slot(fs)) == rd__vtxp_lean_form(fs),
              "an early twin of the entry's own form");
    }
    check(rd__vtxp_drop_rule(2, 1, RD_VL_FORM_B, false) == 1 &&
              rd__vtxp_drop_rule(2, 1, RD_VL_FORM_B, true) == 0 &&
              rd__vtxp_drop_rule(2, 1, RD_VL_FORM_A, true) == 0 &&
              rd__vtxp_drop_rule(2, 2, RD_VL_FORM_B, false) == 0 &&
              rd__vtxp_drop_rule(0, 1, RD_VL_FORM_A, true) == 0,
          "B_NONE: the b form alone, in list 0's pass; no row nothing");
    {
        /* the path (no device): the bound pipeline as the draw merge notes it */
        const uint32_t scene = rd_target(RD_TARGET_SCENE).id;
        const RhiCommandList cl = {0};
        RdPipeKeyInt a, b;
        memset(&a, 0, sizeof(a));
        a.vs = RD_VS_VU_NATIVE;
        a.fs = (uint8_t)(RD_FS_VU_LEAN_ND + 2 * RD_VL_FORM_A);
        a.gs.zwrite = RD_ZWRITE_ON;
        b = a;
        b.fs = (uint8_t)(RD_FS_VU_EARLY + RD_VEZ_LEAN + 4); /* vu_early_lean_b_ps */
        b.gs.zwrite = RD_ZWRITE_OFF;
        check(rd__tr_l0_drop() == 0, "no left-out pass without its row");
        g_rd.replayCounter++; /* a replay of its own: its passes counted from the first */
        rd__tr_force(RD_TR_V124_ZW_NONE);
        check(rd__tr_l0_drop() == 1, "ZW_NONE in force");
        rd__vtxp_pass(scene, RHI_LOAD_CLEAR); /* list 0's */
        const uint64_t was = g_rdPerf.rowReplaced;
        rd__dj_pipe_note((RhiPipeline){11u}, &a);
        check(rd__vtxp_draw(cl, true, 6, 0, 0, 1), "ZW_NONE: the a pass left out");
        check(g_rdPerf.rowReplaced == was + 1u, "ZW_NONE: the a pass counted");
        rd__dj_pipe_note((RhiPipeline){12u}, &b);
        check(!rd__vtxp_draw(cl, true, 6, 0, 0, 1), "ZW_NONE: the b pass drawn");
        rd__vtxp_pass(scene, RHI_LOAD_LOAD); /* list 3's */
        rd__dj_pipe_note((RhiPipeline){11u}, &a);
        check(!rd__vtxp_draw(cl, true, 6, 0, 0, 1), "ZW_NONE: list 3's pass drawn");
        rd__tr_force(RD_TR_V124_B_NONE);
        check(rd__tr_l0_drop() == 2, "B_NONE in force");
        rd__vtxp_pass(scene, RHI_LOAD_CLEAR); /* the replay's third SCENE pass: none of the two */
        check(!rd__vtxp_draw(cl, true, 6, 0, 0, 1), "a third SCENE pass drawn");
        g_rd.replayCounter++;
        rd__vtxp_pass(scene, RHI_LOAD_CLEAR); /* the next replay's list 0's */
        check(!rd__vtxp_draw(cl, true, 6, 0, 0, 1), "B_NONE: the a pass drawn");
        rd__dj_pipe_note((RhiPipeline){12u}, &b);
        check(rd__vtxp_draw(cl, true, 6, 0, 0, 1), "B_NONE: the b pass left out");
        rd__dj_pipe_note((RhiPipeline){11u}, &a);
        rd__tr_force(RD_TR_V124_ZW_LATE);
        check(rd__tr_l0_drop() == 3, "ZW_LATE in force");
        const uint64_t was2 = g_rdPerf.rowReplaced;
        check(!rd__vtxp_draw(cl, true, 6, 0, 0, 1) && g_rdPerf.rowReplaced == was2,
              "ZW_LATE, no pipeline to make: drawn as it is, not counted");
        rd__tr_force(RD_TR_V124_ZW_EARLY);
        check(!rd__vtxp_draw(cl, true, 6, 0, 0, 1) && g_rdPerf.rowReplaced == was2,
              "ZW_EARLY, no twin's module: drawn as it is, not counted");
        rd__tr_force(-1);
        check(rd__tr_l0_drop() == 0, "no row after the switch off");
    }
    if (s_fail) {
        return 1;
    }
    printf("rd_vtx_price_test: ok (%d rows)\n", RD_VTXP_ROWS);
    return 0;
}
