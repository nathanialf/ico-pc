/* rd_sheet_price_test.c (rd_sheet_price, CPU): the rc bench's sheet fold
 * rows' run finder (port/render/rd_sheet_price.h; docs/port/RENDER_PERF_3.md
 * "The boat's stacked sheets, priced") on synthetic command streams:
 *   the boat's shape: a list 5 run of 21 members with state commands
 *     between them (the blend's FIX per sheet), a shorter run before it of
 *     another texture, an action after it: the 21 found at their indices;
 *   a run broken by an action that is not a member, by a texture change, by
 *     a list change: each piece counted apart, the longest taken;
 *   a member's rule: list 4 to 6, MESH, SCENE, Cs FIX + Cd with ABE, no
 *     PABE, no DATE, no PRIM.AA1, COLCLAMP, textured; each condition broken
 *     alone refuses it;
 *   fewer than RD_SP_MIN members: no run;
 *   the rows' names (each under 96 bytes, distinct, all with "sheet fold"),
 *     taps and depth words.
 * Exits 1 on the first failure, naming it. */
#include <stdio.h>
#include <string.h>

#include "rd_sheet_price.h"

#define SCENE 7u

static int s_fail;

static void check(bool ok, const char *what)
{
    if (!ok) {
        fprintf(stderr, "rd_sheet_price_test: FAILED: %s\n", what);
        s_fail++;
    }
}

static RdStateBlock memberState(uint32_t tex)
{
    RdStateBlock st;
    memset(&st, 0, sizeof(st));
    st.color = SCENE;
    st.tex = tex;
    st.ds.abe = 1;
    st.ds.blend = RD_BLEND_CS_FIX_ADD_CD;
    st.ds.test.date = RD_DATE_OFF;
    st.ds.colclamp = 1;
    st.ds.texEnabled = 1;
    return st;
}

static RdCmd cmdOf(uint8_t type)
{
    RdCmd c;
    memset(&c, 0, sizeof(c));
    c.type = type;
    return c;
}

/* the boat's shape in list 5: 3 members of texture 2 (indices 0-2), an
   action, then from index 10 21 members of texture 3 with a state command
   between each pair, then an action */
static void boatShape(void)
{
    RdSpScan s;
    rd_sp_scan_reset(&s, SCENE);
    const RdCmd mesh = cmdOf(RDC_MESH), blend = cmdOf(RDC_BLEND), screen = cmdOf(RDC_SCREEN);
    RdStateBlock a = memberState(2), b = memberState(3);
    uint32_t i = 0;
    for (; i < 3; i++) {
        rd_sp_scan_cmd(&s, 5, i, &mesh, &a);
    }
    rd_sp_scan_cmd(&s, 5, i++, &screen, &a);
    i = 10;
    for (int k = 0; k < 21; k++) {
        if (k) {
            b.ds.blendFix = (uint8_t)(8 + 3 * k);
            rd_sp_scan_cmd(&s, 5, i++, &blend, &b);
        }
        rd_sp_scan_cmd(&s, 5, i++, &mesh, &b);
    }
    rd_sp_scan_cmd(&s, 5, i, &screen, &b);
    check(rd_sp_scan_end(&s), "the boat's run found");
    check(s.bestList == 5 && s.bestFirst == 10 && s.bestLast == 50 && s.bestN == 21 &&
              s.bestTex == 3,
          "the boat's run: list 5, commands 10..50, 21 members, texture 3");
}

static void breaks(void)
{
    const RdCmd mesh = cmdOf(RDC_MESH), screen = cmdOf(RDC_SCREEN);
    const RdStateBlock a = memberState(4), b = memberState(5);
    RdSpScan s;
    /* 4 members, an action, 6 members: the 6 */
    rd_sp_scan_reset(&s, SCENE);
    uint32_t i = 0;
    for (int k = 0; k < 4; k++) {
        rd_sp_scan_cmd(&s, 4, i++, &mesh, &a);
    }
    rd_sp_scan_cmd(&s, 4, i++, &screen, &a);
    for (int k = 0; k < 6; k++) {
        rd_sp_scan_cmd(&s, 4, i++, &mesh, &a);
    }
    check(rd_sp_scan_end(&s) && s.bestN == 6 && s.bestFirst == 5, "an action splits a run");
    /* 5 of texture 4 then 5 of texture 5: the first (equal length) */
    rd_sp_scan_reset(&s, SCENE);
    i = 0;
    for (int k = 0; k < 5; k++) {
        rd_sp_scan_cmd(&s, 6, i++, &mesh, &a);
    }
    for (int k = 0; k < 5; k++) {
        rd_sp_scan_cmd(&s, 6, i++, &mesh, &b);
    }
    check(rd_sp_scan_end(&s) && s.bestN == 5 && s.bestFirst == 0 && s.bestTex == 4,
          "a texture change splits a run; the first of equal length taken");
    /* 3 in list 4, 3 in list 5 (same texture): no run of RD_SP_MIN */
    rd_sp_scan_reset(&s, SCENE);
    for (uint32_t k = 0; k < 3; k++) {
        rd_sp_scan_cmd(&s, 4, k, &mesh, &a);
    }
    for (uint32_t k = 0; k < 3; k++) {
        rd_sp_scan_cmd(&s, 5, k, &mesh, &a);
    }
    check(!rd_sp_scan_end(&s), "a list change splits a run; 3 members are no run");
}

static void rule(void)
{
    const RdCmd mesh = cmdOf(RDC_MESH), grid = cmdOf(RDC_GRID);
    const RdStateBlock ok = memberState(1);
    check(rd_sp_member(5, &mesh, &ok, SCENE), "a member");
    check(!rd_sp_member(3, &mesh, &ok, SCENE) && !rd_sp_member(7, &mesh, &ok, SCENE),
          "lists 4 to 6 alone");
    check(!rd_sp_member(5, &grid, &ok, SCENE), "MESH alone");
    check(!rd_sp_member(5, &mesh, &ok, SCENE + 1u), "SCENE alone");
    RdStateBlock st = ok;
    st.ds.abe = 0;
    check(!rd_sp_member(5, &mesh, &st, SCENE), "ABE on");
    st = ok;
    st.ds.blend = RD_BLEND_LERP_FIX;
    check(!rd_sp_member(5, &mesh, &st, SCENE), "Cs FIX + Cd alone");
    st = ok;
    st.ds.pabe = 1;
    check(!rd_sp_member(5, &mesh, &st, SCENE), "no PABE");
    st = ok;
    st.ds.test.date = (uint8_t)(RD_DATE_OFF + 1);
    check(!rd_sp_member(5, &mesh, &st, SCENE), "no DATE");
    st = ok;
    st.aa1 = 1;
    check(!rd_sp_member(5, &mesh, &st, SCENE), "no PRIM.AA1");
    st = ok;
    st.ds.colclamp = 0;
    check(!rd_sp_member(5, &mesh, &st, SCENE), "COLCLAMP on");
    st = ok;
    st.ds.texEnabled = 0;
    check(!rd_sp_member(5, &mesh, &st, SCENE), "textured");
}

static void names(void)
{
    for (int k = 0; k < RD_SP_ROWS; k++) {
        const char *n = rd__sprice_name(k);
        check(n && strlen(n) < 96 && strstr(n, "sheet fold") != NULL, "a row's name");
        for (int j = 0; j < k; j++) {
            check(strcmp(n, rd__sprice_name(j)) != 0, "the rows' names distinct");
        }
    }
    check(rd__sprice_name(RD_SP_ROWS)[0] == '\0', "no name past the rows");
    check(rd__sprice_taps(RD_SP_KNOCK) == 0 && rd__sprice_taps(RD_SP_N1) == 1 &&
              rd__sprice_taps(RD_SP_N6) == 6 && rd__sprice_taps(RD_SP_N12) == 12 &&
              rd__sprice_taps(RD_SP_N21) == 21 && rd__sprice_taps(RD_SP_Z6) == 6 &&
              rd__sprice_taps(RD_SP_Z21) == 21 && rd__sprice_taps(RD_SP_TEX1) == 0 &&
              rd__sprice_taps(RD_SP_NOBLEND) == 0,
          "the rows' taps");
    check(!rd__sprice_depth(RD_SP_N21) && rd__sprice_depth(RD_SP_Z6) && rd__sprice_depth(RD_SP_Z21),
          "the rows' depth words");
}

int main(void)
{
    boatShape();
    breaks();
    rule();
    names();
    printf("rd_sheet_price_test: %s\n", s_fail ? "FAILED" : "ok");
    return s_fail ? 1 : 0;
}
