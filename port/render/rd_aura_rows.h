/* rd_aura_rows.h: the aura's SCENE into ROWBOX by a fixed window of loads
 * (port/render/rd_aura_rows.c; port/shaders/aura_rows.hlsl;
 * docs/port/RENDER_PERF_2.md, "The aura's rows at fixed taps").
 *
 * What the aura draws on the Pixel 4 XL's first room in play (the rc47
 * log's 10 s lines at stage 3 play, the code of staticBlur.c
 * auraInspireAfter mode 2 and rd_aura_box.c, rd_aura_paste.c):
 *   - AURA_WORK into WORK0 (rows 0-111) drawn untextured in its clear's
 *     colour (rd_const_read.c: AURA_WORK holds only its clear), WORK0 into
 *     FEED128 (204 x 128): small targets;
 *   - the paste over SCENE split by rows (rd_aura_paste.c): rows 0-1428 as
 *     the alpha alone by fx_const_straight_ps (3042 x 1428 texels, the colour
 *     mask A), the other 11 rows as the paste through a copy of them in the
 *     snapshot (130.7 KB): "aura paste: 257 drawn as the alpha alone (11.0
 *     band rows each)";
 *   - copyCurrentFBToFeedBackArea: SCENE into FEED128 by the area box above
 *     1x in two passes (rd_aura_box.c), ROWBOX 204 x 1440 by fx_aura_rows_ps
 *     (each texel the box's row of 15 or 16 SCENE texels at the step 480
 *     32nds: 293 760 texels, a loop of taps each, 85 blocks, 30 branches),
 *     then FEED128's sum of 13 or 14 rows by fx_aura_sum_ps (26 112 texels);
 *   - FEED128 into WORK0 (pasteFeedBackAreaToWork0).
 * The rc47 floor rows put lists 8-9 at +5.6 ms on play3 (A with lists 3-7
 * -14.24, with lists 3-9 -8.65, 6 of 6 frames).  The one draw that reads all
 * of SCENE through a loop is the rows' pass; lesson (7) of the bench (a
 * straight-line form with constant offsets against a loop) is what this
 * unit tries there.
 *
 * What.  fx_aura_rows16_ps and fx_aura_rows24_ps: the same pass, DrawCB,
 * FrameCB and target as fx_aura_rows_ps; the row from 16 (or 24) loads at
 * immediate offsets, each texel weighted by its clamped overlap with the
 * box, no loop.  rd_aura_box.c's rows pass asks rd__aura_rows_pick for the
 * key; the sum pass is not changed.
 *
 * Exact (aura_rows.hlsl's header; the unit test rd_aura_rows writes both
 * paths out in C): the column's sample point and box are the reference's
 * statements; the reference sums each tap i of the box at fx_axis_x(first
 * + i), which under CLAMP on x with the TEX0 size lsz >= W + the crop's
 * texels is clamp(first + i, 0, W - 1), so its sum is, per texel t of the
 * texture, t's bytes times the overlaps of every cell that clamps onto t:
 * the clamped weight.  The window holds every such t (a box of S 32nds
 * touches at most floor((S + 30) / 32) + 1 texels, clamped into the window
 * placed at clamp(lo >> 5, 0, W - WX)).  The integers are the same; R' the
 * same; ROWBOX the same at every column the sum pass reads.
 *
 * Defaults: on in a release candidate (ICO_RC_TOOLS) behind its self-test,
 * off in a release (no device-table column); off for a start after a lost
 * one (ICO_LOSS_ROW).  ICO_RD_AURA_ROWS=0|1|sabotage (the tests' word, no
 * config key); sabotage draws the self-test's fixed arm one GS texel of U
 * off, so it must refuse.  The rc bench's row draws the rows the other way
 * (rd_bench.c RD_BENCH_S_AURA_ROWS). */
#ifndef PORT_RENDER_RD_AURA_ROWS_H
#define PORT_RENDER_RD_AURA_ROWS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct IcoDrawCB;

#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
#define RD_AURA_ROWS_DEFAULT 1
#else
#define RD_AURA_ROWS_DEFAULT 0
#endif

/* why a rows pass kept fx_aura_rows_ps (the 10 s line, --stats) */
enum {
    RD_AFR_WHY_NONE = 0, /* by the fixed taps */
    RD_AFR_WHY_OFF,      /* off, the bench, the self-test failed or not run */
    RD_AFR_WHY_STEPS,    /* not the box, or a step no window holds */
    RD_AFR_WHY_CLAMP,    /* REPEAT on x, a TEX0 size short of the texture and its crop */
    RD_AFR_WHY_TEXA,     /* not an RGBA32 source */
    RD_AFR_WHY_WIDTH,    /* the source narrower than the window */
    RD_AFR_WHY_PIPE,     /* the entry's pipeline missing */
    RD_AFR_WHY_COUNT
};

const char *rd__aura_rows_why_text(int why);

/* pure: the window (16 or 24 taps) that holds the box of sx 32nds, 0 none
   (the box needs sx above 64; W taps hold sx <= 32 W - 31) */
int rd__aura_rows_window(uint32_t sx);
/* pure: the gate over the rows pass's DrawCB words (the aura box's own:
   rd_replay.c doBlurSpriteDraw, blurAux1); RD_AFR_WHY_NONE with *wx the
   window, else the reason */
int rd__aura_rows_why(const struct IcoDrawCB *cb, int *wx);

/* ICO_RD_AURA_ROWS: -1 unset, 0, 1, 2 sabotage */
int rd__aura_rows_env(void);
bool rd__aura_rows_asked(void);
/* asked (or the bench's variant) and the self-test passed */
bool rd__aura_rows_on(void);
/* the bench: 0 off, 1 on (behind the self-test), -1 back */
void rd__aura_rows_force(int v);
int rd__aura_rows_test_state(const char **words);

/* the entries' slots and names (rd_pipeline.c keyFsName) */
const char *rd__aura_rows_fs_name(uint32_t fs);

/* rd_aura_box.c, the rows pass: *key (fx_aura_rows_ps's) turned to the
   fixed taps' entry where the gate takes cb and its pipeline is made;
   counted either way */
void rd__aura_rows_pick(const struct IcoDrawCB *cb, RdPipeKeyInt *key);

void rd__aura_rows_init(void);
void rd__aura_rows_shutdown(void);
/* rd_start_checks.c RD_CHECK_AURA_ROWS: its modules made and drawn there */
bool rd__aura_rows_selftest(void);

void rd__aura_rows_line(void);
/* --stats (rd_replay_tool.c) */
void rd__aura_rows_text(char *out, size_t size);
void rd__aura_rows_counts(uint64_t *fixed, uint64_t *kept);

#ifdef __cplusplus
}
#endif

#endif
