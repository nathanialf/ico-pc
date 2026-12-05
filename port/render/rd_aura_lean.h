/* rd_aura_lean.h: the aura's paste drawn whole by fx_straight_aura_ps's
 * statements with the texel's arithmetic in exact floats
 * (port/render/rd_aura_lean.c; port/shaders/post_lean.hlsl POST_LEAN=3;
 * docs/port/RENDER_PERF_3.md, "The aura's paste in floats").
 *
 * Why.  On stage 40's deja vu picture (worst-40-11867, an aura object
 * drawn) the aura's paste covers the whole of SCENE (3042 x 1440 on the
 * Pixel 4 XL, 4.37 M texels) through fx_straight_aura_ps: per texel U and
 * V, four loads of FEED128, the GS bilinear in 32-bit integers (twelve
 * integer multiplies), MODULATE by RGBAQ 64 64 64 128, the destination's
 * load and the blend by As, all in integers.  The Adreno 640 measured the
 * reduction's same kind of integer texel arithmetic about 3 ms dearer than
 * its float form over the same picture (rd_reduce_float.h).  The glow's
 * paste and the motion blur have lean float entries (rd_post_lean.h) but
 * only for RGBAQ 128, where MODULATE is the identity; the aura's paste is
 * not that case.
 *
 * What.  fx_aura_lean_ps: the same statements for the texel's position
 * (GS coordinate, U and V by gs_div_trunc_rcp, the source's scale and
 * crop), then the GS bilinear, MODULATE with TCC by any RGBAQ, the blend
 * ((Cs - Cd) As >> 7) + Cd with COLCLAMP, PABE and FBA in floats, each
 * exact (post_lean.hlsl's header; rd_aura_lean_test writes both forms in C
 * over every value).  rd_fx_straight.c draws the split as before (the
 * inside under a scissor, fx_blend_ps beside it); this unit only swaps the
 * inside's pipeline (rd__aura_lean_pick), so the texels drawn, the passes
 * and the draws are the same.
 *
 * Exact.  Its start-up self-test is fx_straight_aura_ps's own (the sprite
 * drawn three times into one random destination: fx_blend_ps whole, the
 * split, fx_blend_ps whole again, at 3.75 x 3.214 and 2x, three DrawCB
 * forms: MODULATE by 64 64 64 128 with both clamps, PABE over REPEAT with
 * As 200, FBA with As 77) with this entry inside, every byte compared
 * (rd_fx_straight.c rd__fx_straight_check_inside), run in the fx straight
 * check after fx_straight_aura_ps's.  On by default where it passed; off
 * for a start after a lost one (ICO_LOSS_ROW).  ICO_RD_AURA_LEAN=0|1|
 * sabotage (the tests' word, no config key); sabotage runs the self-test
 * with the split's first band in another RGBAQ, so it must refuse.  The rc
 * bench's row pair (rd_bench.c RD_BENCH_S_AURA_LEAN_ON, _OFF) draws the
 * inside by this entry, then by fx_straight_aura_ps, each counting the
 * insides it drew (RdPerfRecord rowReplaced). */
#ifndef PORT_RENDER_RD_AURA_LEAN_H
#define PORT_RENDER_RD_AURA_LEAN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct IcoDrawCB;

#ifndef RD_AURA_LEAN_DEFAULT
#define RD_AURA_LEAN_DEFAULT 1 /* on in a release too (behind its start-up self-test) */
#endif

#define RD_AURA_LEAN_NAME "fx_aura_lean_ps"

/* why an inside fx_straight_aura_ps took kept it (the 10 s line, --stats) */
enum {
    RD_ALN_WHY_NONE = 0, /* the inside drawn by fx_aura_lean_ps */
    RD_ALN_WHY_OFF,      /* ICO_RD_AURA_LEAN=0, the bench's variant, the loss ladder */
    RD_ALN_WHY_TEST,     /* its self-test has not passed (or its module is not in the table) */
    RD_ALN_WHY_PIPE,     /* its pipeline not made */
    RD_ALN_WHY_COUNT
};

const char *rd__aura_lean_why_text(int why);
/* the entry a slot of this file names (NULL none): rd_pipeline.c keyFsName */
const char *rd__aura_lean_fs_name(int fs);

/* ICO_RD_AURA_LEAN: -1 unset, 0, 1, 2 sabotage; env NULL reads the
 * environment, else parses env */
int rd__aura_lean_env(const char *env);

/* rd_fx_straight.c, where fx_straight_aura_ps takes the inside
 * (insideTexels of it): kb, pb that entry's key and pipeline.  Where the
 * entry is on, kb and pb become fx_aura_lean_ps's and true; else they are
 * left and false.  Every call counted (seen). */
bool rd__aura_lean_pick(uint64_t insideTexels, RdPipeKeyInt *kb, RhiPipeline *pb);

/* the twins of fx_straight_aura_ps's keys in out[0, n0), where on */
uint32_t rd__aura_lean_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0);

bool rd__aura_lean_on(void);
/* the bench's switch: 0 off, 1 on (behind the self-test), -1 back to the
   environment's and the default; with row set, every inside drawn by the
   forced form is counted in g_rdPerf.rowReplaced (the row pair) */
void rd__aura_lean_force(int v, bool row);

void rd__aura_lean_init(void);
/* rd_fx_straight.c rd__fx_straight_selftest, after fx_straight_aura_ps's:
   the module made, the check run; false when it refused */
bool rd__aura_lean_selftest(void);
void rd__aura_lean_line(void);
void rd__aura_lean_shutdown(void);
/* 0 not run, 1 passed, 2 failed or not run with a reason; the words */
int rd__aura_lean_test_state(const char **words);

/* the tool's --stats line: "aura lean on|off (self-test WORDS): T of S
 * lean, I texels by fx_aura_lean_ps[; last kept: WHY]" */
void rd__aura_lean_text(char *out, size_t size);

#ifdef __cplusplus
}
#endif

#endif
