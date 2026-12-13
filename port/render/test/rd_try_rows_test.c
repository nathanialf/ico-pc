/* rd_try_rows_test.c (rd_try_rows, CPU): the rc bench's experiment rows
 * (port/render/rd_try_rows.h; docs/port/RENDER_PERF_3.md "Experiments priced
 * by rows"):
 *   the rows' names: each under 96 bytes (RdBenchVariant.name), distinct,
 *     each beginning "tryrev:" (ROWS=tryrev) or, this release's, "v124:"
 *     (ROWS=v124), or the next release's "v125:", and saying "(priced" (the
 *     v125 bounds "(a bound, priced") or, the exact rows alone (the fog by
 *     the depth test on and off, the flat entry over a refused self-test),
 *     "(exact)", none past them;
 *   the fog's flat tint (TINT): list 4 under the fog's effect, untextured,
 *     sprites over the full frame; another list, effect, texturing,
 *     primitive or space not the tint; not skipped without its row;
 *   the one-draw passes (L0_ONE, L3_ONE: rd_vtx_price.h rd__vtxp_one_rule):
 *     the pass's first draw under the one-pixel scissor, the rest left out,
 *     another pass or none as it is;
 *   this release's rows: the half scissor's rectangle (half each way, centred,
 *     odd sizes rounded down) and the row's switch reaching only the bench's
 *     row in force; the paste row pinning the glow's light plan alone;
 *   with no row in force (no device, no tests' word): no factor, the aura
 *     row not in force, the fade not taken;
 *   the bench's switch without a device: the row in force and back, the
 *     scale rows' factors 0.85 and 0.75, no target touched;
 *   the next release's rows ("v125:") on frames built here: lists 1 and 2's
 *     knock-out offered where either list has an action; list 2's walk
 *     (rd__tr_plan) offering the blended second passes' row where a VU
 *     command of list 2 has the alpha test and blending on, and choosing
 *     the largest blended draw (no box measured: the most vertices, list
 *     1's larger mesh and list 2's skinned command not taken; none without
 *     blending); the passes' rule (split 2 with its blend on taken out, the
 *     rest in order) and the gate (no replay in list 2: nothing taken, no
 *     command skipped); the frame rate counter's rows offered only with a
 *     drawer, the form in force by row, counted only under its row; the
 *     flat entry's row over a refused self-test not offered where none
 *     failed, exact, in force by the switch, its draws counted under it.
 * Exits 1 on the first failure, naming it. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_replay.h" /* RD_PERF_POST_* */
#include "rd_flat_hw.h"
#include "rd_try_rows.h"
#include "rd_vtx_price.h"
#include "shader_consts.h"

static int s_fail;

static void check(bool ok, const char *what)
{
    if (!ok) {
        fprintf(stderr, "rd_try_rows_test: FAILED: %s\n", what);
        s_fail++;
    }
}

/* ------------------------------------------------ the v125 rows */

/* a mesh record of v vertices in slot k of the test's own mesh table (no
   device: no stream, so no box is measured); its id */
static uint32_t fakeMesh(int k, uint32_t v)
{
    RdMeshRec *m = &g_rd.meshes[k];
    memset(m, 0, sizeof(*m));
    m->live = 1;
    m->gen = 0;
    m->vertexCount = v;
    return (uint32_t)k + 1u; /* gen 0 << 16 | slot + 1 (rd_mesh.c rd__mesh_rec) */
}

static void meshCmd(RdCmd *c, uint8_t type, uint32_t mesh, uint32_t off)
{
    memset(c, 0, sizeof(*c));
    c->type = type;
    c->u[0] = mesh;
    c->u[1] = off;
}

static void v125Rows(void)
{
    uint32_t acts[RD_LIST_COUNT];
    memset(acts, 0, sizeof(acts));
    check(!rd__tr_offer(RD_TR_V125_LISTS12, acts), "lists 1 and 2: not offered without actions");
    acts[1] = 3;
    check(rd__tr_offer(RD_TR_V125_LISTS12, acts), "lists 1 and 2: offered with list 1's");
    acts[1] = 0;
    acts[2] = 5;
    check(rd__tr_offer(RD_TR_V125_LISTS12, acts), "lists 1 and 2: offered with list 2's");
    rd__tr_plan(NULL, NULL);
    check(!rd__tr_offer(RD_TR_V125_L2_SECOND, acts) && !rd__tr_offer(RD_TR_V125_L2_LARGEST, acts) &&
              rd__tr_l2_pick(NULL, NULL) == -1,
          "list 2's rows: not offered before a frame's walk");

    /* the frame: list 1 a mesh of 900 vertices, list 2 meshes of 100 and
       300 vertices and a skinned command, blending and the alpha test on
       from the start */
    RdMeshRec *had = g_rd.meshes;
    g_rd.meshes = calloc(RD_MAX_MESHES, sizeof(RdMeshRec));
    if (!g_rd.meshes) {
        check(false, "the mesh table");
        g_rd.meshes = had;
        return;
    }
    const uint32_t m1 = fakeMesh(0, 100), m2 = fakeMesh(1, 300), m3 = fakeMesh(2, 900);
    RdCmd l1[1], l2[3];
    meshCmd(&l1[0], RDC_MESH, m3, 16);
    meshCmd(&l2[0], RDC_MESH, m1, 64);
    meshCmd(&l2[1], RDC_MESH, m2, 128);
    meshCmd(&l2[2], RDC_SKINNED, m3, 256);
    static RdFrame f;
    memset(&f, 0, sizeof(f));
    f.lists[1].cmds = l1;
    f.lists[1].count = 1;
    f.lists[2].cmds = l2;
    f.lists[2].count = 3;
    f.startState.ds.abe = 1;
    f.startState.ds.test.ate = 1;
    rd__tr_plan(&f, NULL);
    double area = 0.0;
    uint32_t verts = 0;
    const int pick = rd__tr_l2_pick(&area, &verts);
    check(pick == 1 && verts == 300u && area < 0.0,
          "list 2's largest blended draw: the mesh of the most vertices (no box measured)");
    check(rd__tr_offer(RD_TR_V125_L2_SECOND, acts) && rd__tr_offer(RD_TR_V125_L2_LARGEST, acts),
          "list 2's rows offered on a frame with a blended alpha-tested VU draw");
    acts[2] = 0;
    check(!rd__tr_offer(RD_TR_V125_L2_SECOND, acts) && !rd__tr_offer(RD_TR_V125_L2_LARGEST, acts),
          "list 2's rows: not offered without list 2's actions");
    acts[2] = 5;
    /* under the rows with no replay (the walk in no list): nothing taken */
    rd__tr_force(RD_TR_V125_L2_LARGEST);
    check(!rd__tr_l2_skip(&l2[1]), "no command skipped outside a replay's list 2");
    f.startState.ds.test.ate = 0;
    rd__tr_plan(&f, NULL);
    check(!rd__tr_offer(RD_TR_V125_L2_SECOND, acts) && rd__tr_offer(RD_TR_V125_L2_LARGEST, acts),
          "without the alpha test: no second passes' row, the largest draw's still");
    f.startState.ds.abe = 0;
    f.startState.ds.test.ate = 1;
    rd__tr_plan(&f, NULL);
    check(!rd__tr_offer(RD_TR_V125_L2_SECOND, acts) && !rd__tr_offer(RD_TR_V125_L2_LARGEST, acts) &&
              rd__tr_l2_pick(NULL, NULL) == -1,
          "without blending: neither list 2 row");
    free(g_rd.meshes);
    g_rd.meshes = had;

    /* the passes' rule */
    RdDrawPass dp[4];
    memset(dp, 0, sizeof(dp));
    dp[0].key.gs.blend = RD_BLEND_COUNT; /* the split's first pass, no blend */
    dp[0].modeZ = 1u << 16;
    dp[0].aref = 10;
    dp[1].key.gs.blend = 0; /* the second, blended: taken out */
    dp[1].modeZ = 2u << 16;
    dp[2].key.gs.blend = RD_BLEND_COUNT; /* a second pass without its blend: kept */
    dp[2].modeZ = 2u << 16;
    dp[2].aref = 20;
    dp[3].key.gs.blend = 0; /* blended, no split: kept */
    dp[3].aref = 30;
    check(!rd__tr_l2_second(&dp[0]) && rd__tr_l2_second(&dp[1]) && !rd__tr_l2_second(&dp[2]) &&
              !rd__tr_l2_second(&dp[3]),
          "the blended second pass: split 2 with its blend on");
    RdDrawPass kept[4];
    memcpy(kept, dp, sizeof(kept));
    rd__tr_force(RD_TR_V125_L2_SECOND);
    check(rd__tr_l2_passes(kept, 4) == 4 && kept[1].modeZ == (2u << 16),
          "no pass taken outside a replay's list 2");
    rd__tr_l2_count();
    check(rd__tr_l2_drop(kept, 4) == 3 && kept[0].aref == 10 && kept[1].aref == 20 &&
              kept[2].aref == 30,
          "the blended second pass taken out, the rest in order");

    /* the frame rate counter's rows */
    rd__tr_force(-1);
    check(!rd__tr_offer(RD_TR_V125_FPS_PLAIN, acts) && !rd__tr_offer(RD_TR_V125_FPS_OUTLINE, acts),
          "the counter's rows: not offered without a drawer");
    rd__tr_fps_drawer(true);
    check(rd__tr_offer(RD_TR_V125_FPS_PLAIN, acts) && rd__tr_offer(RD_TR_V125_FPS_OUTLINE, acts),
          "the counter's rows offered with a drawer");
    check(rd__tr_fps_row() == -1, "no counter's row in force");
    g_rdPerf.rowReplaced = 0;
    rd__tr_fps_note();
    check(g_rdPerf.rowReplaced == 0, "a counter drawn without its row: not counted");
    rd__tr_force(RD_TR_V125_FPS_OUTLINE);
    check(rd__tr_fps_row() == 1, "the outlined counter's row");
    rd__tr_fps_note();
    rd__tr_force(RD_TR_V125_FPS_PLAIN);
    check(rd__tr_fps_row() == 0, "the plain counter's row");
    rd__tr_fps_note();
    check(g_rdPerf.rowReplaced == 2u, "each counter drawn under its row counted");

    /* the flat entry over a refused self-test: no device here, so no
       self-test ran and failed: not offered; the row in force by the
       bench's switch alone, its draws counted only under it */
    rd__tr_force(-1);
    check(!rd__flat_hw_refused() && !rd__tr_offer(RD_TR_V125_FLAT_REFUSED, acts),
          "the flat entry's row: not offered where its self-test did not fail");
    check(rd__tr_exact(RD_TR_V125_FLAT_REFUSED), "the flat entry's row held to the picture");
    check(!rd__tr_flat_refused(), "the flat entry's row not in force");
    g_rdPerf.rowReplaced = 0;
    rd__tr_flat_note(3);
    check(g_rdPerf.rowReplaced == 0, "a draw by the entry without its row: not counted");
    rd__tr_force(RD_TR_V125_FLAT_REFUSED);
    check(rd__tr_flat_refused(), "the flat entry's row in force");
    check(!rd__flat_hw_on(), "the row in force without a refused self-test: the entry stays off");
    rd__tr_flat_note(3);
    rd__tr_flat_note(0);
    check(g_rdPerf.rowReplaced == 3u, "the entry's draws under its row counted");
    rd__tr_fps_drawer(false);
    check(!rd__tr_offer(RD_TR_V125_FPS_PLAIN, acts), "the drawer gone: not offered");
    rd__tr_force(-1);
    g_rdPerf.rowReplaced = 0;
}

int main(void)
{
    for (int k = 0; k < RD_TR_ROWS; k++) {
        const char *n = rd__tr_name(k);
        check(strlen(n) > 0 && strlen(n) < 96, "a row's name under 96 bytes");
        check(strncmp(n, "tryrev:", 7) == 0 || strncmp(n, "v124:", 5) == 0 ||
                  strncmp(n, "v125:", 5) == 0,
              "a row's name begins with tryrev:, v124: or v125:");
        check(rd__tr_exact(k)
                  ? strstr(n, "(exact)") != NULL
                  : strstr(n, "(priced") != NULL || strstr(n, "(a bound, priced") != NULL,
              "a row's name says priced, or exact for the exact rows");
        for (int j = 0; j < k; j++) {
            check(strcmp(n, rd__tr_name(j)) != 0, "two rows' names distinct");
        }
    }
    check(rd__tr_name(RD_TR_ROWS)[0] == '\0' && rd__tr_name(-1)[0] == '\0', "no name past them");
    check(rd__tr_forced() == -1, "no row in force without the word");
    check(rd__tr_scene_factor() == 1.0f, "no factor without a row");
    check(!rd__tr_aura_gs() && !rd__tr_fade_take(3), "the aura and fade rows not in force");
    rd__tr_force(RD_TR_FADE_FOLD);
    check(rd__tr_forced() == RD_TR_FADE_FOLD && rd__tr_fade_take(3), "the fade row in force");
    rd__tr_force(RD_TR_AURA_GS);
    check(rd__tr_aura_gs(), "the aura row in force");
    rd__tr_force(RD_TR_RES_85);
    check(rd__tr_forced() == RD_TR_RES_85, "the 0.85 row in force");
    /* the fog rows: in force by the bench's switch; without a fog draw kept
       (no device, no replay) the bind group is the fog's own and no draw is
       turned */
    rd__tr_force(RD_TR_FOG_HALF);
    check(rd__tr_forced() == RD_TR_FOG_HALF && rd__tr_bench_row(), "the half fog row in force");
    {
        const RhiBindGroup g2 = {7};
        RdPipeKeyInt k;
        memset(&k, 0, sizeof(k));
        k.fs = RD_FS_FOG;
        IcoDrawCB cb;
        memset(&cb, 0, sizeof(cb));
        cb.col[1] = RD_ZTST_GEQUAL;
        check(rd__tr_fog_up(&k, &cb).id == 0 && k.fs == RD_FS_FOG,
              "no fog draw turned before its small pass ran");
        check(rd__tr_fog_group(NULL, g2, &k, &cb, NULL, 0, NULL, 0).id == 7,
              "the fog's own bind group without its words");
    }
    rd__tr_force(RD_TR_FOG_QUARTER);
    check(rd__tr_forced() == RD_TR_FOG_QUARTER, "the quarter fog row in force");
    /* this release's rows (v124): the half scissor's rectangle, and the
       switch's reach */
    {
        const RhiRect h = rd__tr_half_rect((RhiRect){10, 20, 3041, 1440});
        check(h.w == 1520u && h.h == 720u && h.x == 10 + 760 && h.y == 20 + 360,
              "the half scissor: half each way, centred");
        const RhiRect one = rd__tr_half_rect((RhiRect){0, 0, 1, 1});
        check(one.w == 0u && one.h == 0u, "a one-pixel scissor halves to nothing");
        RhiRect sc = {0, 0, 100, 60};
        check(!rd__tr_volumes_half(&sc) && sc.w == 100u, "no half scissor without its row");
        check(!rd__tr_glow_pin(), "no glow pin without the paste row");
        rd__tr_force(RD_TR_V124_VOL_HALF);
        check(rd__tr_volumes_half(&sc) && sc.w == 50u && sc.h == 30u && sc.x == 25 && sc.y == 15,
              "the half scissor under its row");
        check(!rd__tr_glow_pin(), "the half scissor row pins no glow plan");
        rd__tr_force(RD_TR_V124_PASTE_CRACK);
        check(rd__tr_glow_pin() && rd__tr_bench_row(), "the paste row pins the glow's plan");
        RhiRect sc2 = {0, 0, 100, 60};
        check(!rd__tr_volumes_half(&sc2) && sc2.w == 100u, "the paste row halves no scissor");
    }
    /* the fog's flat tint, the one-draw passes, the exact pair */
    {
        RdCmd c;
        memset(&c, 0, sizeof(c));
        c.type = RDC_SCREEN;
        c.b[0] = RD_PRIM_SPRITES;
        c.b[1] = RD_SPACE_FULLFRAME;
        check(rd__tr_is_tint(4, RD_PERF_POST_FOG, false, &c), "the tint");
        check(!rd__tr_is_tint(5, RD_PERF_POST_FOG, false, &c), "list 5 not the tint");
        check(!rd__tr_is_tint(4, -1, false, &c), "no effect not the tint");
        check(!rd__tr_is_tint(4, RD_PERF_POST_FOG, true, &c), "textured not the tint");
        c.b[1] = RD_SPACE_WORLD;
        check(!rd__tr_is_tint(4, RD_PERF_POST_FOG, false, &c), "not the full frame");
        c.b[1] = RD_SPACE_FULLFRAME;
        c.b[0] = RD_PRIM_TRIANGLES;
        check(!rd__tr_is_tint(4, RD_PERF_POST_FOG, false, &c), "triangles not the tint");
        check(!rd__tr_tint_skip(NULL, &c), "no tint skipped without its row");
        check(rd__vtxp_one_rule(1, 1, 0) == 1 && rd__vtxp_one_rule(1, 1, 1) == 2 &&
                  rd__vtxp_one_rule(1, 1, 300) == 2,
              "list 0's pass: the first draw at one pixel, the rest left out");
        check(rd__vtxp_one_rule(2, 2, 0) == 1 && rd__vtxp_one_rule(2, 2, 5) == 2,
              "list 3's pass: the first draw at one pixel, the rest left out");
        check(rd__vtxp_one_rule(1, 2, 0) == 0 && rd__vtxp_one_rule(2, 1, 3) == 0 &&
                  rd__vtxp_one_rule(0, 1, 0) == 0 && rd__vtxp_one_rule(1, 0, 0) == 0,
              "another pass, or no row, drawn as it is");
        int exact = 0;
        for (int k = 0; k < RD_TR_ROWS; k++) {
            exact += rd__tr_exact(k);
        }
        check(exact == 7 && rd__tr_exact(RD_TR_V124_FZT_ON) && rd__tr_exact(RD_TR_V124_FZT_OFF) &&
                  rd__tr_exact(RD_TR_V125_FLAT_REFUSED) && !rd__tr_exact(RD_TR_V125_GUARD_OFF) &&
                  rd__tr_exact(RD_TR_V125_GUARD_1) && rd__tr_exact(RD_TR_V125_GUARD_4),
              "the fog by the depth test on and off, the flat entry's row and the guard's four "
              "levels the exact rows alone; no guard a bound");
        for (int k = RD_TR_V125_GUARD_OFF; k <= RD_TR_V125_GUARD_4; k++) {
            const uint32_t acts[RD_LIST_COUNT] = {1u, 1u, 1u, 1u, 1u};
            check(rd__flat_hw_guard_level() == 0 && !rd__tr_offer(k, acts),
                  "no guard row offered where the flat self-test asked for no guard");
        }
        rd__tr_force(RD_TR_V124_TINT);
        check(rd__tr_forced() == RD_TR_V124_TINT && rd__tr_bench_row(), "the tint row in force");
        check(!rd__tr_tint_skip(NULL, &c), "no replay, nothing skipped");
        rd__tr_force(RD_TR_V124_FZT_OFF);
        check(rd__tr_forced() == RD_TR_V124_FZT_OFF, "the depth test's off row in force");
    }
    rd__tr_force(-1);
    check(rd__tr_forced() == -1 && rd__tr_scene_factor() == 1.0f, "no row after the switch off");
    check(!rd__tr_glow_pin(), "no glow pin after the switch off");
    v125Rows();
    if (s_fail) {
        return 1;
    }
    printf("rd_try_rows_test: ok (%d rows)\n", RD_TR_ROWS);
    return 0;
}
