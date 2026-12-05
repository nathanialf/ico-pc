/* rd_fold_float.h: the present fold's g in float (docs/port/RENDER_PERF_2.md
 * "The present fold in float").
 *
 * The present fold (rd_present_fold.h: the reduction's pass on DISPLAY not
 * begun, the present drawing DISPLAY's texels from SCENE) priced on the
 * Pixel 4 XL as a net loss while its read of SCENE carried the reduction's
 * integer arithmetic (blit_straight.hlsl blit_fold_ps: blit_scene_g's uint
 * steps and texture function); the reduction's own draw in float
 * (rd_reduce_float.h) gained on every scene.  This unit draws the fold's
 * read with the same float arithmetic (blit_fold_float_ps: reduce_float.hlsli
 * rf_fold and rf_modulate on rf_bytes of the same texel, exact on 8-bit
 * values) wherever the fold's g is MODULATE with TCC (ICO_DF_TEXTURED and
 * ICO_DF_TCC_RGBA without ICO_DF_DECAL; DECAL or TCC RGB keep blit_fold_ps).
 * Everything else is the same statements: the texel under the pixel, the
 * strips at their U, the crack fill at the end, the colour adjustment.
 *
 * Held by a start-up self-test on the device, run with the reduction's float
 * self-test (rd_reduce_float.c RD_CHECK_REDUCE_FLOAT): a ramp SCENE (every
 * value 0..255 on every channel along every row) presented one DISPLAY
 * texel a pixel by blit_fold_ps and by blit_fold_float_ps with the same
 * DrawCB, six bands of rows (the tint 0x80, two other tints, three fades
 * fold forms with the letterbox bars inside the band), the open border's
 * strips on both sides at a U between two texels, the colour adjustment on
 * one band, two cases (3040 x 1440 at the offset (1, 0), 2x at (1, 1)),
 * every byte compared.  A mismatch keeps blit_fold_ps and logs the first
 * differing texel.
 *
 * Tests-only env ICO_RD_FOLD_FLOAT=0|1|sabotage (no config key; unset: on
 * behind the self-test): sabotage moves the float arm's tint by one level on
 * the red channel in the self-test, which must then refuse (blit_fold_ps
 * stays).  The fold itself stays off by default (rd_present_fold.c); the rc
 * bench's rows and ICO_RD_PRESENT_FOLD turn it on. */
#ifndef PORT_RENDER_RD_FOLD_FLOAT_H
#define PORT_RENDER_RD_FOLD_FLOAT_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* the switch's words: -1 unset, 0, 1, 2 sabotage (env NULL: the process's) */
int rd__fold_float_env(const char *env);
/* the fold's DrawCB flags (mode[0]) the float body draws: MODULATE with TCC.
   Pure. */
bool rd__fold_float_form(uint32_t mode0);

/* made at init (rd_reduce_float.c rd__reduce_float_init), destroyed at
   shutdown */
void rd__fold_float_init(void);
void rd__fold_float_shutdown(void);
/* the self-test (run by rd__reduce_float_selftest) */
bool rd__fold_float_selftest(void);
/* 0 not run, 1 passed, 2 failed or not run with a reason; words its text */
int rd__fold_float_test_state(const char **words);
/* the float body drawing (wanted, made, its self-test passed) */
bool rd__fold_float_on(void);
/* the rc bench's variant: -1 none, 0 blit_fold_ps, 1 the float body */
void rd__fold_float_force(int v);
/* the fold's entry for a DrawCB's flags: RD_FS_BLIT_FOLD_FLOAT where on and
   the form holds, else RD_FS_BLIT_FOLD */
int rd__fold_float_fs(uint32_t mode0);
/* a present that took the fold with entry fs: counted, the body logged once,
   the bench's fold rows' g_rdPerf.rowReplaced */
void rd__fold_float_present(int fs);
/* the rc bench's fold rows (rd_bench.c): 1 the row wants the float body, 0
   blit_fold_ps, 2 the fold off (the reductions the fold would have taken
   are counted by rd_present_scene.c), -1 no row */
void rd__fold_float_row(int row);
int rd__fold_float_row_now(void);
/* the presents that took the fold by each body since start (--stats) */
void rd__fold_float_counts(uint64_t *byFloat, uint64_t *byUint);
/* the module name of RD_FS_BLIT_FOLD_FLOAT, NULL for another slot */
const char *rd__fold_float_fs_name(int fs);

#ifdef __cplusplus
}
#endif

#endif
