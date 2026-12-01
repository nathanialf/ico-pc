/* rd_mblur_forms.h: the motion blur's cheaper forms, drawn by fx_mblur_forms_ps
 * (port/render/rd_mblur_forms.c; port/shaders/fx_sprite.hlsl ICO_FX_MB_FORMS;
 * docs/port/RENDER_PERF_2.md, "The motion blur's forms").
 *
 * Why.  On the Pixel 4 XL (Adreno 640, Enhanced, SCENE 3040x1440) the rc31
 * bench priced the motion blur's one full-target draw at 11.0 ms a picture
 * (its draw not drawn, the swap kept), DISPLAY read nearest (one load, not
 * four) at -3.65, and the general entry against fx_mblur_ps at +15.5 to
 * +19.6.  A fragment of fx_mblur_ps does, at that setting: the coverage
 * test (two float divides by the scale); U and V by the GS's divide
 * (gs_div_trunc_rcp, twice); the GS bilinear's four taps of DISPLAY, each
 * column and row addressed by fx_axis, which under the motion blur's REPEAT
 * with a TEX0 size that is no power of two at the scale (1024 x 3.725 =
 * 3815 texels) is two integer modulos an axis call, eight a fragment; four
 * Loads of DISPLAY, four TEXA expansions, gs_bilerp; the texture function;
 * one Load of the snapshot (the swap's old colour) at the fragment's texel;
 * the GS blend in integers; the write.  Five fetches a fragment.
 *
 * What.  fx_mblur_forms_ps is fx_mblur_ps with the forms below, chosen per
 * draw by DrawCB.aux0[0] (RD_MBF_*), which fx_mblur_ps reads for nothing;
 * fx_mblur_ps itself is unchanged.  The forms apply to a fragment whose
 * four taps are inside the texture and the TEX0 size (every texel of the
 * motion blur but its last column and row at the Pixel 4 XL's setting);
 * the others take fx_mblur_ps's own path.
 *   RD_MBF_DIRECT  the taps addressed directly (fx_axis is the identity
 *                  there): the eight modulos and the clamps left out, the
 *                  same four Loads.  Exact by construction.
 *   RD_MBF_TWO     with DIRECT, each of the two rows by one hardware
 *                  bilinear tap at the row's centre: the exact lerp
 *                  a + (b - a) fu / 16 has a fraction that is a whole
 *                  number of sixteenths, so its floor after 1/32 of a level
 *                  is the GS's across step wherever the device's filter is
 *                  within 1/32 of a level of it; the down step in integers
 *                  as the GS's.  Two fetches of DISPLAY (one where fv is 0)
 *                  for four: the same bytes where the filter's precision
 *                  holds, which the start-up self-test checks byte for byte
 *                  (so its gate is 0 levels: RD_MBF_TWO_GATE_LEVELS).
 *   RD_MBF_ONE     with DIRECT, the four taps by one hardware bilinear tap:
 *                  the GS truncates each of its three steps, so its value
 *                  lies in (r - 2, r] of the exact bilinear r; floor(r -
 *                  0.375) is within a level of it (where a fraction is 0
 *                  the floor after 1/32 of a level, the GS's own).  One
 *                  fetch of DISPLAY for four.  Within RD_MBF_ONE_GATE_LEVELS
 *                  (1) of fx_mblur_ps's bytes on every channel where the
 *                  texture function and the blend change by at most a level
 *                  for a level of the texel (rd__mblur_forms_gate: RGBAQ at
 *                  most 128, the LERP FIX blend at FIX 128 or less, no PABE
 *                  over a texel alpha).  Not on by default anywhere: the rc
 *                  bench's priced row, ICO_RD_MBLUR_ONE=1.
 *   RD_MBF_NO_DST, RD_MBF_NO_TEX  the rc bench's priced rows (rd_post_cost.h
 *                  RD_PC_MB_NO_SCENE, RD_PC_MB_NO_DISPLAY) in this entry:
 *                  the snapshot's Load left out (Cd 0), DISPLAY's left out
 *                  (RGBAQ for Cs), everything else as drawn
 * TWO and ONE need a texel alpha that filters: TEXFMT RGBA32, or RGB24
 * under a TEXA without AEM (the alpha TA0 on every tap); LINEAR set.
 *
 * Defaults.  DIRECT on wherever the module is made and its self-test
 * passed (exact).  TWO on in a release candidate (ICO_RC_TOOLS) behind its
 * self-test; a release reads the device table's MBLUR_TWO_TAPS, which no
 * row sets.  ONE off (the bench prices it).  All off for a start after a
 * lost one (ICO_LOSS_ROW), and where fx_mblur_ps does not take the draw.
 * ICO_RD_MBLUR_DIRECT, ICO_RD_MBLUR_TWO, ICO_RD_MBLUR_ONE =0|1|sabotage
 * (the tests' words, no config key); sabotage gives that form's self-test
 * draw another RGBAQ in its first band, so its self-test must refuse.
 *
 * What the self-test draws (rd__mblur_forms_selftest, after fx_mblur_ps's):
 * fx_mblur_ps and fx_mblur_forms_ps under DIRECT, DIRECT with TWO and
 * DIRECT with ONE, each through the start-up set's key from a random
 * DISPLAY over a random destination (the snapshot a copy of it), five
 * bands each: the motion blur's own DrawCB (MODULATE 128, TCC, LINEAR,
 * REPEAT, RGB24 under TEXA 0, LERP FIX 36, TEX0 1024 x 512); RGBA32 with
 * both clamps and LERP FIX 100; DECAL with FBA; nearest; RGB24 under AEM
 * (TWO and ONE refused by the gate there), at SCENE's own size and the
 * Pixel 4 XL's 3042 x 1440 from DISPLAY at full height, a 2x target and 1x;
 * DIRECT and TWO must give fx_mblur_ps's bytes, ONE every channel within a
 * level. */
#ifndef PORT_RENDER_RD_MBLUR_FORMS_H
#define PORT_RENDER_RD_MBLUR_FORMS_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct IcoDrawCB;

#define RD_MBLUR_FORMS_NAME "fx_mblur_forms_ps"

/* fx_sprite.hlsl MB_FORM_*: DrawCB.aux0[0] */
#define RD_MBF_DIRECT 1u
#define RD_MBF_TWO 2u
#define RD_MBF_ONE 4u
#define RD_MBF_NO_DST 8u
#define RD_MBF_NO_TEX 16u

#define RD_MBF_TWO_GATE_LEVELS 0u /* TWO: the same bytes */
#define RD_MBF_ONE_GATE_LEVELS 1u /* ONE: every channel within a level */

#ifndef RD_MBLUR_DIRECT_DEFAULT
#define RD_MBLUR_DIRECT_DEFAULT 1
#endif
#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
#define RD_MBLUR_TWO_RC_DEFAULT 1
#else
#define RD_MBLUR_TWO_RC_DEFAULT 0
#endif

/* the forms (RD_MBF_TWO, RD_MBF_ONE) the DrawCB lets the one or two
 * hardware taps take, pure: LINEAR set; TEXFMT RGBA32 or RGB24 without AEM;
 * ONE also RGBAQ at most 128 on every channel (or DECAL), the blend LERP
 * FIX at FIX 128 or less (or none), no PABE over an RGBA32 texel's alpha
 * with TCC */
uint32_t rd__mblur_forms_gate(const struct IcoDrawCB *cb);

/* ICO_RD_MBLUR_DIRECT, _TWO, _ONE's word: -1 unset, 0, 1, 2 sabotage (pure) */
int rd__mblur_forms_word_env(const char *v);

/* the start-up set (rd_pipeline.c enumerateAll): fx_mblur_spec's key's twin
 * where the module is made */
uint32_t rd__mblur_forms_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n);
RdPipeKeyInt rd__mblur_forms_key(void);
/* the entry of a form word (RD_MBF_*): RD_MBF_DIRECT alone, with RD_MBF_TWO
   or with RD_MBF_ONE their own entries (fx_mblur_direct_ps, fx_mblur_two_ps,
   fx_mblur_one_ps: the word a constant, the others' code absent) where made,
   any other word (the rc bench's NO_DST and NO_TEX) fx_mblur_forms_ps */
RdFsId rd__mblur_forms_fs_of(uint32_t word);
/* the own entries' names (rd_pipeline.c keyFsName), NULL for another slot */
const char *rd__mblur_forms_fs_name(uint32_t fs);

/* rd_replay.c doBlurSpriteDraw after rd__mblur_spec_pipe: where fx_mblur_ps
 * took the motion blur (*use's fs RD_FS_FX_MBLUR) and a form is in force,
 * DrawCB.aux0[0] set, *use the twin (fs RD_FS_FX_MBLUR_FORMS, in *forms)
 * and its pipeline returned; else p, untouched */
RhiPipeline rd__mblur_forms_pipe(struct IcoDrawCB *cb, uint8_t post, RhiPipeline p,
                                 RdPipeKeyInt *forms, const RdPipeKeyInt **use);

/* the module made and the direct form's self-test passed: the rc bench's
 * NO_DST and NO_TEX rows can be drawn in it */
bool rd__mblur_forms_ready(void);
/* in force: DIRECT, TWO, ONE (each behind its self-test) */
bool rd__mblur_forms_on(uint32_t form);
/* 0 not run, 1 passed, 2 failed or not run with a reason; words the line's */
int rd__mblur_forms_test_state(uint32_t form, const char **words);

/* the bench (rd_bench.c): RD_MBF_BENCH_* or -1 back */
enum {
    RD_MBF_BENCH_ALL_OFF = 0, /* every form off: fx_mblur_ps draws it */
    RD_MBF_BENCH_TWO_FLIP,    /* TWO the other way */
    RD_MBF_BENCH_ONE_ON       /* ONE on (behind its self-test) */
};

void rd__mblur_forms_bench(int mode);

/* rd_lamps.c: the module made; its self-test; the 10 s line; the module
 * destroyed */
void rd__mblur_forms_init(void);
bool rd__mblur_forms_selftest(void);
void rd__mblur_forms_line(void);
void rd__mblur_forms_shutdown(void);

/* the run's counts since rd_init (the tool's --stats) and the last
 * replay's: motion blurs seen (fx_mblur_ps took them), drawn by the twin,
 * of those with TWO and with ONE */
void rd__mblur_forms_counts(uint64_t *drawn, uint64_t *seen, uint64_t *two, uint64_t *one);
void rd__mblur_forms_replay(uint32_t *drawn, uint32_t *seen);

#ifdef __cplusplus
}
#endif

#endif
