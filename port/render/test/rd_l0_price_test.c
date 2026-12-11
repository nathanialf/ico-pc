/* rd_l0_price_test.c (rd_l0_price, CPU): the rc bench's list 0 price rows
 * (port/render/rd_l0_price.h; docs/port/RENDER_PERF_3.md "List 0's fragment
 * work, priced"):
 *   the rows' names: each under 96 bytes (RdBenchVariant.name), distinct,
 *     each beginning "list 0" (the scene family) and saying "(priced)";
 *   the rows' words: 0 to 3 in RD_L0P_* order (vu_common.hlsli
 *     vu_pixel_price reads 1 constant colour, 2 constant texel, 3 no side
 *     band and no rounding, 0 as the lean entry), and 0 past them;
 *   the price entry of every fragment slot: the lean nd entries the
 *     discard-free one, the s, a and b entries the discarding one, the lean
 *     entries' early twins (RD_FS_VU_EARLY + 18 .. 23) the early one, every
 *     other slot none (the premultiplied entries' early twins included);
 *   the entries' slot names and none for another slot.
 * Exits 1 on the first failure, naming it. */
#include <stdio.h>
#include <string.h>

#include "rd_l0_price.h"

static int s_fail;

static void check(bool ok, const char *what)
{
    if (!ok) {
        fprintf(stderr, "rd_l0_price_test: FAILED: %s\n", what);
        s_fail++;
    }
}

int main(void)
{
    for (int k = 0; k < RD_L0P_ROWS; k++) {
        const char *n = rd__l0p_name(k);
        check(strlen(n) > 0 && strlen(n) < 96, "a row's name under 96 bytes");
        check(strncmp(n, "list 0", 6) == 0, "a row's name begins with list 0");
        check(strstr(n, "(priced)") != NULL, "a row's name says priced");
        check(rd__l0p_word((int)k) == (uint32_t)k, "a row's word");
        for (int j = 0; j < k; j++) {
            check(strcmp(n, rd__l0p_name(j)) != 0, "two rows' names distinct");
        }
    }
    check(rd__l0p_name(RD_L0P_ROWS)[0] == '\0' && rd__l0p_name(-1)[0] == '\0', "no name past");
    check(rd__l0p_word(RD_L0P_ROWS) == 0u, "no word past the rows");
    check(rd__l0p_word(RD_L0P_CONST) == 1u && rd__l0p_word(RD_L0P_TEXEL) == 2u &&
              rd__l0p_word(RD_L0P_TERMS) == 3u,
          "the shader's words");
    int nd = 0, d = 0, early = 0;
    for (int fs = 0; fs < RD_FS_SLOTS; fs++) {
        const int e = rd__l0p_kind_of(fs);
        nd += e == RD_L0P_E_ND;
        d += e == RD_L0P_E_D;
        early += e == RD_L0P_E_EARLY;
    }
    check(nd == 2 && d == 6 && early == 6, "the counts of slots by price entry");
    check(rd__l0p_kind_of(RD_FS_VU_LEAN_ND) == RD_L0P_E_ND &&
              rd__l0p_kind_of(RD_FS_VU_LEAN_ND_FBA) == RD_L0P_E_ND,
          "the nd entries");
    check(rd__l0p_kind_of(RD_FS_VU_LEAN_S) == RD_L0P_E_D &&
              rd__l0p_kind_of(RD_FS_VU_LEAN_B_FBA) == RD_L0P_E_D,
          "the s to b entries");
    check(rd__l0p_kind_of(RD_FS_VU_EARLY + 17) == -1, "the premultiplied early twins none");
    check(rd__l0p_kind_of(RD_FS_VU_EARLY + 18) == RD_L0P_E_EARLY &&
              rd__l0p_kind_of(RD_FS_VU_EARLY + 23) == RD_L0P_E_EARLY,
          "the lean entries' early twins");
    check(rd__l0p_kind_of(RD_FS_VU_LEAN_COL_ND) == -1, "the two-pass role entries none");
    check(rd__l0p_kind_of(RD_FS_L0P_D) == -1, "a price entry is not priced again");
    check(strcmp(rd__l0p_fs_name(RD_FS_L0P_ND), "vu_np_price_nd_ps") == 0 &&
              strcmp(rd__l0p_fs_name(RD_FS_L0P_D), "vu_np_price_ps") == 0 &&
              strcmp(rd__l0p_fs_name(RD_FS_L0P_EARLY), "vu_np_price_early_ps") == 0,
          "the entries' names");
    check(rd__l0p_fs_name(RD_FS_VU_LEAN_ND) == NULL, "no name for another slot");
    check(RD_FS_SLOTS <= 232, "the fragment slots within 232 (rd_list_draws.h RD_LIST_DRAWS_FS)");
    if (s_fail) {
        return 1;
    }
    printf("rd_l0_price_test: ok (%d rows, %d slots)\n", RD_L0P_ROWS, (int)RD_FS_SLOTS);
    return 0;
}
