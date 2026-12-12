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
 *     drawn; another target's pass the same.
 * Exits 1 on the first failure, naming it. */
#include <stdio.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_vtx_price.h"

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
    if (s_fail) {
        return 1;
    }
    printf("rd_vtx_price_test: ok (%d rows)\n", RD_VTXP_ROWS);
    return 0;
}
