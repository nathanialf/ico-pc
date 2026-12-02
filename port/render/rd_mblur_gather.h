/* rd_mblur_gather.h: the motion blur's DISPLAY read by three gathers, an
 * entry of its own (port/render/rd_mblur_gather.c; port/shaders/
 * fx_mblur_gather.hlsl fx_mblur_gather_ps; docs/port/RENDER_PERF_2.md, "The
 * motion blur's three gathers").
 *
 * Why.  On the Pixel 4 XL (Adreno 640, Enhanced, SCENE 3040x1440 at Frame
 * rate 60, motion blur on) the rc bench priced the motion blur's one
 * full-target draw at 6.7 to 7.5 ms a picture, DISPLAY's four loads a
 * fragment at 3.5 to 4.2 of it, the snapshot's one load 1.7 to 4.6, and
 * the eight integer modulos the direct taps took out at nothing: the
 * fetches are the draw's cost.  The GS bilinear reads DISPLAY one texel a
 * SCENE texel (no magnification: rows y and y + 1 at every row, the column
 * x - 3 .. x) at fractions the GS's 1/16 quantisation gives.
 *
 * What.  fx_mblur_gather_ps is fx_mblur_ps's statements with the four taps
 * of every fragment inside the texture and the TEX0 size fetched by three
 * gathers (red, green, blue: each the 2 x 2 texels of its channel) at the
 * corner the four share, half a texel from any other footprint: the same
 * texels, converted back to k as the loads are, then TEXA and gs_bilerp,
 * so the same bytes by construction.  Three fetches of DISPLAY for four,
 * none filtered (the rc37 lesson was about filtered samples at a computed
 * coordinate).  Only for an RGB24 texel (rd__mblur_gather_gate: its alpha
 * is TEXA's, read from the RGB alone, so no fourth gather), LINEAR,
 * textured: the motion blur's TEXA word 0x100.  Taken where fx_mblur_ps
 * took the motion blur, or fx_mblur_forms_ps with its direct taps alone
 * (rd_mblur_forms.c: its hardware-filter forms and its bench words keep
 * the draw).  An entry of its own, compiled alone, never an arm of another
 * module (the owner's measured rule: an arm cost sprite_a1x_ps 6 to 7 ms
 * with it off).
 *
 * Defaults.  On in a release candidate (ICO_RC_TOOLS) behind its start-up
 * self-test; a release reads the device table's MBLUR_GATHER, which no row
 * sets.  Off for a start after a lost one (ICO_LOSS_ROW).
 * ICO_RD_MBLUR_GATHER=0|1|sabotage (the tests' words, no config key);
 * sabotage gives the self-test's gathers draw another RGBAQ in its first
 * band, so it must refuse.
 *
 * The self-test (rd__mbg_selftest, after fx_mblur_ps's): the
 * motion blur drawn by fx_mblur_ps and by fx_mblur_gather_ps from the same
 * random DISPLAY over the same random destination, five bands (the motion
 * blur's own DrawCB: MODULATE 128, TCC, LINEAR, REPEAT, RGB24 under TEXA 0,
 * LERP FIX 36; RGB24 with both clamps and FIX 100; DECAL with FBA; nearest;
 * RGB24 under AEM), at SCENE's own size, the Pixel 4 XL's 3042 x 1440, a 2x
 * target and 1x, compared byte for byte. */
#ifndef PORT_RENDER_RD_MBLUR_GATHER_H
#define PORT_RENDER_RD_MBLUR_GATHER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct IcoDrawCB;

#define RD_MBLUR_GATHER_NAME "fx_mblur_gather_ps"

#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
#define RD_MBLUR_GATHER_RC_DEFAULT 1
#else
#define RD_MBLUR_GATHER_RC_DEFAULT 0
#endif

/* the DrawCB the gathers may take, pure: textured, LINEAR, TEXFMT RGB24
   (any TEXA: AEM reads the RGB the gathers return) */
bool rd__mblur_gather_gate(const struct IcoDrawCB *cb);

/* ICO_RD_MBLUR_GATHER's word: -1 unset, 0, 1, 2 sabotage (pure) */
int rd__mblur_gather_word_env(const char *v);

/* the start-up set (rd_pipeline.c enumerateAll): fx_mblur_spec's key's twin
   where the module is made */
uint32_t rd__mbg_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n);
RdPipeKeyInt rd__mblur_gather_key(void);

/* rd_replay.c doBlurSpriteDraw after rd__mblur_forms_pipe: where fx_mblur_ps
   or the direct taps alone (fx_mblur_direct_ps, or fx_mblur_forms_ps where
   that entry is not made) took the motion blur and
   the gathers are on and the gate holds, *use the entry (fs
   RD_FS_FX_MBLUR_GATHER, in *own) and its pipeline returned; else p */
RhiPipeline rd__mblur_gather_pipe(struct IcoDrawCB *cb, uint8_t post, RhiPipeline p,
                                  RdPipeKeyInt *own, const RdPipeKeyInt **use);

/* in force: the module made, asked, its self-test passed */
bool rd__mblur_gather_on(void);
/* 0 not run, 1 passed, 2 failed or not run with a reason; words the line's */
int rd__mblur_gather_test_state(const char **words);

/* the bench (rd_bench.c): 1 the gathers the other way, -1 back */
void rd__mblur_gather_bench(int mode);

/* rd_lamps.c: the module made; its self-test; the 10 s line; the module
   destroyed */
void rd__mbg_init(void);
bool rd__mbg_selftest(void);
void rd__mbg_line(void);
void rd__mbg_shutdown(void);

/* the run's counts since rd_init and the last replay's: motion blurs seen
   (fx_mblur_ps or the forms' direct taps took them), drawn by the gathers */
void rd__mblur_gather_counts(uint64_t *drawn, uint64_t *seen, uint32_t *rDrawn, uint32_t *rSeen);
/* the tool's --stats clause: "mblur gather on|off (self-test WORDS): R of S
   in the last replay, D of T in the run" */
void rd__mblur_gather_text(char *out, size_t size);

#ifdef __cplusplus
}
#endif

#endif
