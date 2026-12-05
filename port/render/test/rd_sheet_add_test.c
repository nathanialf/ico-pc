/* rd_sheet_add_test.c: the additive sheets unit's pure part (rd_sheet_add.c,
 * rd_sheet_add.h), CPU only: the term's bound under each rounding kind
 * against the GS's term and a model of each kind, the largest Cs, the
 * probes' kinds, a box's cells, the choice (smallest bound first, the
 * budget at every cell, b = 0 whatever the budget, a box that is not known
 * on every cell, the sabotage's budget), the switch's words. */
#include <stdio.h>
#include <string.h>

#include "rd_sheet_add.h"

static int failures;

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "rd_sheet_add_test: %s:%d: %s\n", __FILE__, __LINE__, #cond);          \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

/* the bound against every Cs and FIX: at least the GS's term (Cs FIX) >> 7,
   at least the nearest rounding of the exact term under NEAR, at least its
   ceiling under CEIL, and 0 only where the term rounds to 0 */
static void checkBound(void)
{
    for (uint32_t cs = 0; cs <= 255u; cs++) {
        for (uint32_t fix = 0; fix <= 255u; fix++) {
            const uint32_t p = cs * fix;
            const uint32_t gs = (p >> 7) > 255u ? 255u : (p >> 7); /* min(.., 255) */
            const uint32_t near = (p + 64u) >> 7; /* half up: the larger of a tie */
            const uint32_t ceil = (p + 127u) >> 7;
            const uint32_t bn = rd_sadd_term_bound(cs, fix, RD_SADD_ROUND_NEAR);
            const uint32_t bc = rd_sadd_term_bound(cs, fix, RD_SADD_ROUND_CEIL);
            CHECK(bn >= gs && bn >= (near > 255u ? 255u : near));
            CHECK(bc >= gs && bc >= (ceil > 255u ? 255u : ceil));
            CHECK(bc >= bn);
            CHECK((bc == 0u) == (p == 0u));
            CHECK((bn == 0u) == (p < 64u));
            CHECK(rd_sadd_term_bound(cs, fix, RD_SADD_ROUND_NONE) == 255u);
        }
    }
    /* the boat's window fog at FIX 4: a texel of 15 rounds to 0 to nearest */
    CHECK(rd_sadd_term_bound(15, 4, RD_SADD_ROUND_NEAR) == 0u);
    CHECK(rd_sadd_term_bound(16, 4, RD_SADD_ROUND_NEAR) == 1u); /* 64/128: a tie counts up */
    CHECK(rd_sadd_term_bound(1, 4, RD_SADD_ROUND_CEIL) == 1u);
}

static void checkCs(void)
{
    CHECK(rd_sadd_cs_max(-1, 77, 0) == 77u);    /* untextured */
    CHECK(rd_sadd_cs_max(200, 0, 1) == 200u);   /* DECAL */
    CHECK(rd_sadd_cs_max(200, 128, 0) == 200u); /* MODULATE at 128 */
    CHECK(rd_sadd_cs_max(200, 64, 0) == 100u);  /* (200 64) >> 7 */
    CHECK(rd_sadd_cs_max(255, 255, 0) == 255u); /* clamped */
    CHECK(rd_sadd_cs_max(63, 129, 0) == (63u * 129u) >> 7);
}

static void checkKind(void)
{
    CHECK(rd_sadd_round_kind(0, 1, 2) == RD_SADD_ROUND_NEAR);
    CHECK(rd_sadd_round_kind(0, 1, 1) == RD_SADD_ROUND_NEAR);
    CHECK(rd_sadd_round_kind(1, 2, 2) == RD_SADD_ROUND_CEIL);
    CHECK(rd_sadd_round_kind(0, 2, 2) == RD_SADD_ROUND_CEIL);
    CHECK(rd_sadd_round_kind(2, 2, 2) == RD_SADD_ROUND_NONE);
    CHECK(rd_sadd_round_kind(0, 1, 3) == RD_SADD_ROUND_NONE);
    CHECK(rd_sadd_round_kind(0, 0, 0) == RD_SADD_ROUND_NONE); /* the bands not found */
    CHECK(rd_sadd_round_kind(0, 1, 0) == RD_SADD_ROUND_NONE);
}

static void checkCells(void)
{
    RdSaddPick p;
    memset(&p, 0, sizeof(p));
    const double lo[2] = {1700.0, 1860.0}, hi[2] = {2396.0, 1900.0};
    CHECK(rd_sadd_cells(lo, hi, &p));
    CHECK(p.c0 == 1700 / 64 && p.c1 == 2396 / 64 && p.r0 == 29 && p.r1 == 29 && !p.whole);
    const double nlo[2] = {-500.0, -10.0}, nhi[2] = {9000.0, 64.0};
    CHECK(rd_sadd_cells(nlo, nhi, &p));
    CHECK(p.c0 == 0 && p.r0 == 0 && p.c1 == RD_SADD_GRID - 1u && p.r1 == 1);
    const double bad[2] = {10.0, 10.0}, worse[2] = {5.0, 20.0};
    CHECK(!rd_sadd_cells(bad, worse, &p)); /* hi below lo on X */
}

static RdSaddPick pk(uint8_t bound, uint8_t c0, uint8_t r0, uint8_t c1, uint8_t r1)
{
    RdSaddPick p = {bound, 0, c0, r0, c1, r1};
    return p;
}

static void checkChoose(void)
{
    static uint8_t acc[RD_SADD_GRID * RD_SADD_GRID];
    uint8_t out[16];
    uint32_t largest = 0;
    /* six bound-1 sheets over one cell, one bound-0, one bound-2 elsewhere:
       the 0, two of the 1s (the first two in order), the 2 */
    RdSaddPick p[8] = {pk(1, 3, 3, 3, 3), pk(1, 3, 3, 3, 3), pk(1, 3, 3, 3, 3), pk(1, 3, 3, 3, 3),
                       pk(1, 3, 3, 3, 3), pk(1, 3, 3, 3, 3), pk(0, 3, 3, 3, 3), pk(2, 9, 9, 9, 9)};
    uint32_t n = rd_sadd_choose(p, 8, RD_SADD_BUDGET, acc, out, &largest);
    CHECK(n == 4u && out[0] && out[1] && !out[2] && !out[5] && out[6] && out[7]);
    CHECK(largest == 2u && acc[3 * RD_SADD_GRID + 3] == 2u && acc[9 * RD_SADD_GRID + 9] == 2u);
    /* smallest first: a 2 in order before two 1s over the same cell loses */
    RdSaddPick q[3] = {pk(2, 0, 0, 1, 1), pk(1, 1, 1, 2, 2), pk(1, 1, 1, 1, 1)};
    n = rd_sadd_choose(q, 3, RD_SADD_BUDGET, acc, out, &largest);
    CHECK(n == 2u && !out[0] && out[1] && out[2]);
    /* a whole-picture draw meets every cell */
    RdSaddPick w[3] = {pk(1, 5, 5, 5, 5), pk(2, 0, 0, 0, 0), pk(0, 0, 0, 0, 0)};
    w[1].whole = 1;
    n = rd_sadd_choose(w, 3, RD_SADD_BUDGET, acc, out, &largest);
    CHECK(n == 2u && out[0] && !out[1] && out[2]);
    /* every pixel's sum: no cell above the budget, for a sweep of boxes */
    RdSaddPick s[16];
    for (int k = 0; k < 16; k++) {
        s[k] = pk((uint8_t)(1 + k % 2), (uint8_t)k, (uint8_t)(k / 2), (uint8_t)(k + 3),
                  (uint8_t)(k / 2 + 2));
    }
    (void)rd_sadd_choose(s, 16, RD_SADD_BUDGET, acc, out, &largest);
    bool over = false;
    for (uint32_t i = 0; i < RD_SADD_GRID * RD_SADD_GRID; i++) {
        over |= acc[i] > RD_SADD_BUDGET;
    }
    CHECK(!over && largest <= RD_SADD_BUDGET);
    /* the sabotage's budget takes all six of the first case */
    n = rd_sadd_choose(p, 8, RD_SADD_SABOTAGE, acc, out, &largest);
    CHECK(n == 8u && largest == 6u);
}

static void checkEnv(void)
{
    CHECK(rd_sadd_env("0") == 0);
    CHECK(rd_sadd_env("1") == 1);
    CHECK(rd_sadd_env("sabotage") == 2);
    CHECK(rd_sadd_env("held") == 3);
    CHECK(rd_sadd_env("") == -1);
}

int main(void)
{
    checkBound();
    checkCs();
    checkKind();
    checkCells();
    checkChoose();
    checkEnv();
    printf("rd_sheet_add_test: %s\n", failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}
