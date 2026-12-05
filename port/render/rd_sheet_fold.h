/* rd_sheet_fold.h: the arithmetic of lists 4-6's stacked additive sheets folded into one draw
 * (docs/port/RENDER_PERF_3.md, "The boat's stacked sheets, accounted for a fold").
 *
 * A sheet of the kind (a list 4-6 mesh on SCENE drawn as Cs FIX + Cd: ABE, no PABE, no DATE, no
 * PRIM.AA1, COLCLAMP 1, no depth or stencil write) goes through the premultiplied entries
 * (vu_common.hlsli vu_dual_out_f, DF_PREMUL): the fragment computes, per channel, the integer
 *
 *     p = min(floor(Cs * FIX / 128), 255)
 *
 * and the blend ONE, ONE adds p / 255 to the 8-bit target: an exact integer add, clamped at 255
 * by the UNORM store.  So a pixel under N layers in draw order ends at
 *
 *     sequential:  d_k = min(d_(k-1) + p_k, 255) for each layer whose depth test passes;
 *     folded:      d_N = min(d_0 + sum of the passing layers' p_k, 255).
 *
 * The two agree for every d_0 and every set of terms, because every p_k is >= 0: once a step
 * clamps, every later step stays at 255, and the sum clamps at the same 255 (min(min(a + b, 255)
 * + c, 255) = min(a + b + c, 255) for b, c >= 0).  The clamp needs no model of the destination,
 * and no intermediate clamp has to be refused.  The per-layer rounding is kept because the fold
 * sums the layers' integer terms (each floor taken per layer, as today's entry takes it), not
 * the real products: summing the real products and rounding once differs from today's by up to
 * N - 1 levels with truncation (each layer's lost fraction is below 1, so the N fractions lose
 * at most N - 1 whole levels) and by up to ceil(N / 2) levels with rounding to nearest; that is
 * the sabotage below.
 *
 * The depth: each layer keeps its own test.  The boat's fog sheets are each at one GS Z (their
 * corners' Z are equal: planes facing the camera), so a layer passes GEQUAL at a pixel exactly
 * when its Z is at least the stored depth there; the fold tests each layer against the stored
 * depth itself (rd_sfold_px's pass[] here).
 *
 * The model is pure (no device): the unit test (test/rd_sheet_fold_test.c) runs random stacks
 * through both forms. */
#ifndef PORT_RENDER_RD_SHEET_FOLD_H
#define PORT_RENDER_RD_SHEET_FOLD_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RD_SFOLD_MAX_LAYERS 32

/* one layer at one pixel: its Cs (the texture function's result, 0..255 a channel), its FIX,
   its GS Z (the layer's plane) */
typedef struct RdSfoldLayer {
    uint8_t cs[3];
    uint8_t fix;
    uint32_t z;
} RdSfoldLayer;

/* the folded form's arithmetic */
typedef enum RdSfoldForm {
    RD_SFOLD_EXACT = 0,    /* the layers' integer terms summed, one clamp */
    RD_SFOLD_SABOTAGE = 1, /* the real products summed and floored once (must differ) */
} RdSfoldForm;

/* the premultiplied entry's term of one channel: min(floor(cs * fix / 128), 255) */
uint32_t rd_sfold_term(uint32_t cs, uint32_t fix);

/* a pixel's colour (rgb, 0..255 each) after the n layers drawn one by one, each tested GEQUAL
   against the stored depth zs (no layer writes it) */
void rd_sfold_seq(uint8_t rgb[3], uint32_t zs, const RdSfoldLayer *l, int n);

/* the same pixel after one folded draw of the n layers */
void rd_sfold_px(uint8_t rgb[3], uint32_t zs, const RdSfoldLayer *l, int n, RdSfoldForm form);

/* the most levels the sabotage's single rounding can differ by for n layers (truncation) */
uint32_t rd_sfold_round_once_bound(int n);

#ifdef __cplusplus
}
#endif

#endif
