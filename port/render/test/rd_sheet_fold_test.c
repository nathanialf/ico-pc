/* rd_sheet_fold_test.c: the folded sheets' arithmetic (rd_sheet_fold.h) against the layers drawn
 * one by one, over random stacks.
 *
 *   rd_sheet_fold_test            the exact form: every stack the same bytes (the clamp at 255
 *                                 reached early or late included), and the stacks that clamp
 *                                 counted, so the case ran
 *   rd_sheet_fold_test sabotage   the real products summed and floored once: it must differ
 *                                 somewhere, and never by more than rd_sfold_round_once_bound
 *                                 where no step clamps
 * Exit 0 when the form behaves as stated, 1 otherwise. */
#include <stdio.h>
#include <string.h>

#include "rd_sheet_fold.h"

static uint64_t s_rng = 0x9E3779B97F4A7C15ull;

static uint32_t rnd(uint32_t n)
{
    s_rng ^= s_rng << 13;
    s_rng ^= s_rng >> 7;
    s_rng ^= s_rng << 17;
    return (uint32_t)(s_rng % n);
}

int main(int argc, char **argv)
{
    const bool sabotage = argc > 1 && strcmp(argv[1], "sabotage") == 0;
    const RdSfoldForm form = sabotage ? RD_SFOLD_SABOTAGE : RD_SFOLD_EXACT;
    const int runs = 200000;
    uint64_t differ = 0, clamped = 0, mixedDepth = 0, overBound = 0;
    uint32_t largest = 0;
    int fails = 0;
    /* the term against the GS's integer product over every Cs and FIX */
    for (uint32_t cs = 0; cs < 256u; cs++) {
        for (uint32_t fix = 0; fix < 256u; fix++) {
            const uint32_t gs = (cs * fix) / 128u;
            if (rd_sfold_term(cs, fix) != (gs > 255u ? 255u : gs)) {
                fprintf(stderr, "term %u x %u: %u\n", cs, fix, rd_sfold_term(cs, fix));
                fails++;
            }
        }
    }
    for (int r = 0; r < runs; r++) {
        RdSfoldLayer l[RD_SFOLD_MAX_LAYERS];
        const int n = 1 + (int)rnd(RD_SFOLD_MAX_LAYERS);
        /* faint sheets mostly (the boat's: vertex colour 63, FIX 8 to 77), bright ones at times */
        const bool bright = rnd(4) == 0;
        for (int k = 0; k < n; k++) {
            for (int c = 0; c < 3; c++) {
                l[k].cs[c] = (uint8_t)rnd(bright ? 256u : 64u);
            }
            l[k].fix = (uint8_t)rnd(bright ? 256u : 80u);
            l[k].z = 1000u + rnd(100u);
        }
        const uint32_t zs = rnd(3) == 0 ? 0u : 1000u + rnd(100u);
        uint8_t a[3], b[3];
        for (int c = 0; c < 3; c++) {
            a[c] = b[c] = (uint8_t)rnd(256u);
        }
        int pass = 0;
        for (int k = 0; k < n; k++) {
            pass += l[k].z >= zs;
        }
        mixedDepth += pass > 0 && pass < n;
        rd_sfold_seq(a, zs, l, n);
        rd_sfold_px(b, zs, l, n, form);
        bool any = false;
        for (int c = 0; c < 3; c++) {
            const uint32_t d = a[c] > b[c] ? (uint32_t)(a[c] - b[c]) : (uint32_t)(b[c] - a[c]);
            clamped += a[c] == 255u;
            any |= d != 0u;
            largest = d > largest ? d : largest;
            if (a[c] < 255u && b[c] < 255u && d > rd_sfold_round_once_bound(pass)) {
                overBound++;
            }
        }
        differ += any;
    }
    printf(
        "rd_sheet_fold%s: %d stacks of 1 to %d layers, %llu with layers on both sides of the "
        "stored depth, %llu channels clamped at 255; %llu differ, the largest by %u levels, %llu "
        "past the single rounding's bound\n",
        sabotage ? " (sabotage: the products floored once)" : "", runs, RD_SFOLD_MAX_LAYERS,
        (unsigned long long)mixedDepth, (unsigned long long)clamped, (unsigned long long)differ,
        largest, (unsigned long long)overBound);
    if (!mixedDepth || !clamped) {
        fprintf(stderr, "rd_sheet_fold: a case did not run (mixed depth %llu, clamped %llu)\n",
                (unsigned long long)mixedDepth, (unsigned long long)clamped);
        return 1;
    }
    if (fails || overBound) {
        return 1;
    }
    if (sabotage) {
        return differ ? 0 : 1; /* the sabotage must be caught */
    }
    return differ ? 1 : 0;
}
