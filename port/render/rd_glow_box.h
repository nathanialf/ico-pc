/* rd_glow_box.h: the glow's WORK2 into WORK0 in two passes (rd_glow_box.c,
 * the passes in rd_aura_box.c; docs/port/WORK_BUFFERS.md, "The glow's
 * reduction in two passes").
 *
 * What the glow draws on the opening's lamp and dark pictures on the Pixel
 * 4 XL (the rc47 log, the rc47 frames, rd_lamps.c, rd_glow_*.c): WORK2's
 * clear, the mask of SCENE into WORK2 (fx_mask_straight_ps over its inside,
 * 3042 x 1440) or the lamps' meshes into WORK2 (vu_np_ps), the reduction of
 * WORK2 into WORK0 above 1x (408 x 128 texels, each the area box of 7.5 x
 * 11.25 WORK2 texels: fx_box9x13_ps, 117 loads at fixed offsets, 9,935
 * SPIR-V words, over 52,224 texels), the blur (fx_glowblur_ps, two small
 * passes), the paste of WORK3 onto SCENE (fx_paste_straight_ps, 4 loads,
 * one block, 3042 x 1438).  The rc47 bench: the whole glow -10.6 to -11.2 ms
 * on those pictures, the reduction alone -4.35 to -4.5, the paste -3.1 to
 * -4.0, everything else inside the noise.  The reduction is the one draw
 * left whose every texel runs a long body: 117 loads and their weights for
 * each of only 52,224 texels.
 *
 * What.  The aura's feedback read (rd_aura_box.c) is the same area box of
 * fx_sprite_texel above 1x, already drawn in two passes there: the box's
 * rounded rows into ROWBOX (RGBA16 UINT, the destination's width x the
 * source's height: 408 x 1440 here) by fx_aura_rows16_ps (16 loads at
 * immediate offsets, rd_aura_rows.c) or fx_aura_rows_ps, then the
 * destination's own draw summing them by fx_aura_sum_ps.  This unit lets that
 * path take the glow's WORK2 into WORK0 too: 587,520 texels of 16 loads and
 * 52,224 of about 12 row reads in place of 52,224 of 117.
 *
 * Exact: rd_aura_box.c's proof step by step (the same DrawCB in both
 * passes, the column's X exact at scale 1, the same truncated U, the same
 * rounded R' in 16 bits, the same integer sum): it holds for any
 * destination at its GS size at scale 1 (WORK0 is, checked as FEED128 is)
 * read through that box; nothing in it is the aura's.
 *
 * Defaults: on in a release and a release candidate behind its self-test;
 * off for a start after a lost one (ICO_LOSS_ROW).  ICO_RD_GLOW_BOX=0|1|
 * Defaults: on in a release candidate (ICO_RC_TOOLS), off in a release;
 * off for a start after a lost one (ICO_LOSS_ROW); asked, it is held until
 * its own start-up self-test (rd__glow_box_selftest) drew both forms on the
 * device byte for byte.  ICO_RD_GLOW_BOX=0|1|
 * sabotage (the tests' word, no config key); sabotage draws the rows pass
 * one GS texel of U on, so the pictures must change.  The rc bench's row
 * draws the reduction the other way (rd_bench.c RD_BENCH_S_GLOW_BOX). */
#ifndef PORT_RENDER_RD_GLOW_BOX_H
#define PORT_RENDER_RD_GLOW_BOX_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RD_GLOW_BOX_DEFAULT 1 /* on in a release too (behind its start-up self-test) */

/* why a reduction kept its one pass (the 10 s line, --stats) */
enum {
    RD_GB_WHY_OFF = 0, /* off, the bench, the loss ladder */
    RD_GB_WHY_FORM,    /* a destination read, DATE, a depth target, a part mask, its entry */
    RD_GB_WHY_SCALE,   /* WORK0 not at its GS size */
    RD_GB_WHY_PIPES,   /* the rows' or the sum's pipeline or module missing */
    RD_GB_WHY_MEMORY,  /* no memory for ROWBOX or its groups */
    RD_GB_WHY_COUNT
};

/* ICO_RD_GLOW_BOX: -1 unset, 0, 1, 2 sabotage, 3 checksabotage (the
   self-test's rows pass one GS texel of U on: it must fail) */
int rd__glow_box_env(void);
/* asked (the default, the word, the bench's variant) and not after a loss */
bool rd__glow_box_wanted(void);
/* the bench: 0 off, 1 on, -1 back */
void rd__glow_box_force(int v);
/* rd_aura_box.c: counted where the glow's reduction kept its one pass (false,
   for a return), or was drawn in two (ROWBOX w x h) */
bool rd__glow_box_kept(int why);
void rd__glow_box_taken(uint32_t w, uint32_t h);
/* the sabotage's shift of the rows pass's U (16ths), 0 unless sabotaged */
float rd__glow_box_sabotage_du(void);

/* its start-up self-test (rd_glow_box.c; rd_start_checks.h
   RD_CHECK_GLOW_BOX, run again at a new SCENE size): the one-pass reduction
   against the two passes on the device, byte for byte, at SCENE's own size
   and scale and at 2x; the unit is on only once it passed (the rc bench's
   variant aside).  false where it failed (off for the run) */
bool rd__glow_box_selftest(void);
/* -1 not run yet, 0 failed, 1 passed, 2 not run with a reason (held) */
int rd__glow_box_test(void);
void rd__glow_box_init(void);
void rd__glow_box_line(void);
/* --stats (rd_replay_tool.c) and the run's counts */
void rd__glow_box_text(char *out, size_t size);
void rd__glow_box_counts(uint64_t *taken, uint64_t *kept);

#ifdef __cplusplus
}
#endif

#endif
