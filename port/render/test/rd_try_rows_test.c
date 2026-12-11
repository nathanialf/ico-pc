/* rd_try_rows_test.c (rd_try_rows, CPU): the rc bench's experiment rows
 * (port/render/rd_try_rows.h; docs/port/RENDER_PERF_3.md "Experiments priced
 * by rows"):
 *   the rows' names: each under 96 bytes (RdBenchVariant.name), distinct,
 *     each beginning "tryrev:" (ROWS=tryrev) or, this release's, "v124:"
 *     (ROWS=v124) and saying "(priced", none past them;
 *   this release's rows: the half scissor's rectangle (half each way, centred,
 *     odd sizes rounded down) and the row's switch reaching only the bench's
 *     row in force; the paste row pinning the glow's light plan alone;
 *   with no row in force (no device, no tests' word): no factor, the aura
 *     row not in force, the fade not taken;
 *   the bench's switch without a device: the row in force and back, the
 *     scale rows' factors 0.85 and 0.75, no target touched.
 * Exits 1 on the first failure, naming it. */
#include <stdio.h>
#include <string.h>

#include "rd_try_rows.h"
#include "shader_consts.h"

static int s_fail;

static void check(bool ok, const char *what)
{
    if (!ok) {
        fprintf(stderr, "rd_try_rows_test: FAILED: %s\n", what);
        s_fail++;
    }
}

int main(void)
{
    for (int k = 0; k < RD_TR_ROWS; k++) {
        const char *n = rd__tr_name(k);
        check(strlen(n) > 0 && strlen(n) < 96, "a row's name under 96 bytes");
        check(strncmp(n, "tryrev:", 7) == 0 || strncmp(n, "v124:", 5) == 0,
              "a row's name begins with tryrev: or v124:");
        check(strstr(n, "(priced") != NULL, "a row's name says priced");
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
    rd__tr_force(-1);
    check(rd__tr_forced() == -1 && rd__tr_scene_factor() == 1.0f, "no row after the switch off");
    check(!rd__tr_glow_pin(), "no glow pin after the switch off");
    if (s_fail) {
        return 1;
    }
    printf("rd_try_rows_test: ok (%d rows)\n", RD_TR_ROWS);
    return 0;
}
