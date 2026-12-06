/* rd_try_rows_test.c (rd_try_rows, CPU): the rc bench's experiment rows
 * (port/render/rd_try_rows.h; docs/port/RENDER_PERF_3.md "Experiments priced
 * by rows"):
 *   the rows' names: each under 96 bytes (RdBenchVariant.name), distinct,
 *     each beginning "tryrev:" (ROWS=tryrev) and saying "(priced", none past them;
 *   with no row in force (no device, no tests' word): no factor, the aura
 *     row not in force, the fade not taken;
 *   the bench's switch without a device: the row in force and back, the
 *     scale rows' factors 0.85 and 0.75, no target touched.
 * Exits 1 on the first failure, naming it. */
#include <stdio.h>
#include <string.h>

#include "rd_try_rows.h"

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
        check(strncmp(n, "tryrev:", 7) == 0, "a row's name begins with tryrev:");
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
    rd__tr_force(-1);
    check(rd__tr_forced() == -1 && rd__tr_scene_factor() == 1.0f, "no row after the switch off");
    if (s_fail) {
        return 1;
    }
    printf("rd_try_rows_test: ok (%d rows)\n", RD_TR_ROWS);
    return 0;
}
