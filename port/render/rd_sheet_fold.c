/* rd_sheet_fold.c: the folded sheets' arithmetic, a CPU model (rd_sheet_fold.h) */
#include "rd_sheet_fold.h"

uint32_t rd_sfold_term(uint32_t cs, uint32_t fix)
{
    const uint32_t p = (cs * fix) >> 7;
    return p > 255u ? 255u : p;
}

void rd_sfold_seq(uint8_t rgb[3], uint32_t zs, const RdSfoldLayer *l, int n)
{
    for (int k = 0; k < n; k++) {
        if (l[k].z < zs) { /* GEQUAL fails */
            continue;
        }
        for (int c = 0; c < 3; c++) {
            const uint32_t v = rgb[c] + rd_sfold_term(l[k].cs[c], l[k].fix);
            rgb[c] = (uint8_t)(v > 255u ? 255u : v);
        }
    }
}

void rd_sfold_px(uint8_t rgb[3], uint32_t zs, const RdSfoldLayer *l, int n, RdSfoldForm form)
{
    for (int c = 0; c < 3; c++) {
        uint32_t sum = 0;
        for (int k = 0; k < n; k++) {
            if (l[k].z < zs) {
                continue;
            }
            sum += form == RD_SFOLD_SABOTAGE ? (uint32_t)l[k].cs[c] * l[k].fix
                                             : rd_sfold_term(l[k].cs[c], l[k].fix);
        }
        if (form == RD_SFOLD_SABOTAGE) {
            sum >>= 7;
        }
        const uint32_t v = rgb[c] + sum;
        rgb[c] = (uint8_t)(v > 255u ? 255u : v);
    }
}

uint32_t rd_sfold_round_once_bound(int n)
{
    return n > 1 ? (uint32_t)(n - 1) : 0u;
}
