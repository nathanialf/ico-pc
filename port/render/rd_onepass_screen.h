/* rd_onepass_screen.h: the screen draws' and the fog's pairs in one pass
 * (rd_onepass_screen.c; docs/port/PIPELINES.md "The one-pass blend").
 *
 * Why.  Without dual-source blending (the Mali-G52 of issue 179) every LERP
 * (Cs - Cd) As + Cd whose mask has R, G or B and A is two passes
 * (rd_pipeline.c rd__expand_no_dual): a colour pass (mask RGB, c0.a the
 * factor As/128) and an alpha pass (mask A, blending off, c0.a As/255).  The
 * one-pass blend (rd_onepass.h) took the VU draws' pairs and the shadow
 * composites' (rd_onepass_comp.h); every other screen draw (doScreen: the
 * menus, the pause screen's dim, the sprites of every list) and the fog
 * (doFog: a sprite over the whole picture, fog_lut_ps and its local-read,
 * buffer and MSAA forms) kept both passes, so the alpha pass of a sprite
 * over the whole picture shaded every texel once more.
 *
 * What.  The same one pass on these pairs: the colour pass also writes A
 * (key.gs.nodual's RD_NODUAL_ONEPASS, the mask with A), its alpha blended
 * as c0.a times the blend constant's alpha 128/255 and nothing of Ad
 * (rd_pipeline.c blendState; rd__op_bind sets the constant at bind), which
 * stores As/255 for every As 0..128 under round-to-nearest at any blender
 * precision of 8 bits or more (rd_op_alpha_model).  The blender sees only
 * c0.a and the constant, the arithmetic the device check's arm A measured
 * (rd_onepass_selftest.c), and sprite_ps's and fog_lut_ps's gs_dual_out
 * give the VU programs' vu_dual_out_f's values, f/128 and a/255 of the
 * same integer (common.hlsli).  A pair is taken where:
 *   - the one-pass blend is in use (rd__op_triable: its check passed, not
 *     the loss ladder's start, not off for the run; or the rc bench's rows
 *     without dual-source blending, rd__op_bench_forced), not the in-play
 *     judge's off arm (RD_AB_ONEPASS), not ICO_RD_ONEPASS_SCREEN=0, not the
 *     bench's row that withholds it (rd__ops_bench_off);
 *   - its entry's alpha is As (rd_ops_fs_ok: the sprite entries, their STQ,
 *     TEXA and planes forms, the fog's; never the text shaders or PRIM.AA1,
 *     whose alpha is coverage);
 *   - not a draw a lean entry of its own takes at bind (a shadow
 *     composite or level, rd_comp_spec.c: rd_onepass_comp.c's; the
 *     softening's composite, rd_soft_hw.c; the reduction, rd_reduce_hw.c):
 *     the one-pass key is not their key, so it would lose that entry;
 *   - the proof (rd_op_why): the LERP with the As factor (not FIX), no
 *     PABE, no FBA, As at most 128 over the draw (doScreen: the alpha plan's
 *     range, rd__alpha_range_of_draw; the fog: rd_ops_fog_hi over its 256
 *     table entries and the sprite's alpha), not Z GREATER with Z write, an
 *     RGBA8 UNORM target, no destination read, one sample;
 *   - its pipeline made (asked for in the background where not, never
 *     compiled in the draw; the tests' and the bench's forced state make it
 *     in the draw).
 * Then the colour pass takes the one-pass key and the alpha pass is not
 * drawn.  The RGB channels are the colour pass's as before (the same module,
 * factors and fragments); the alpha the same byte; DATE (its snapshot or
 * the stencil bit) and the alpha test discard the same fragments in both
 * forms.  Passes, loads and stores are the same: one draw fewer, its pixels
 * shaded once fewer.
 *
 * Ways back: the one-pass blend's own (its check, the loss ladder, a
 * background fault: off for the run; the in-play judge); the tests'
 * ICO_RD_ONEPASS_SCREEN=0.  The rc bench prices it: the row "the scene
 * without dual-source blending, the one-pass blend on without the screen
 * draws' and the fog's pairs" against the one-pass row (rd_nodual_bench.h).
 *
 * The lines:
 *   rd: one-pass blend: a screen draw drawn in one pass, frame F (command C,
 *       its As at most A; reported once)   (and "the fog drawn in one pass")
 *   window: ... the one-pass blend's clause (rd_op_text) "; screen draws in
 *       one pass: S a picture of P, the fog's: F of Q (kept two-pass: ...)"
 *   rd_replay_tool --stats "stats: one-pass screen draws: S of P screen
 *       draws' pairs and F of Q fog pairs in one pass (kept two-pass: ...)"
 * Tests: rd_onepass_screen (the pure part), rd_onepass_screen_ab and
 * rd_onepass_screen_sabotage (ICO_RD_ONEPASS_SABOTAGE=screen: the taken
 * pair's key without RD_NODUAL_ONEPASS, its alpha blended by the LERP's
 * factors: the bytes must differ). */
#ifndef PORT_RENDER_RD_ONEPASS_SCREEN_H
#define PORT_RENDER_RD_ONEPASS_SCREEN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_onepass.h" /* RD_OP_* */

struct RdDrawPass;

/* the kinds of pair */
enum { RD_OPS_SCREEN = 0, RD_OPS_FOG, RD_OPS_KINDS };

/* the reasons past rd_onepass.h's: a draw a lean entry of its own takes,
   an entry whose alpha is not As */
#define RD_OPS_LEAN RD_OP_REASONS
#define RD_OPS_ENTRY (RD_OP_REASONS + 1)
/* its kind's device check (rd_onepass_check.c) has not passed on this
   device: held, or off for the run after it failed or could not run */
#define RD_OPS_UNCHECKED (RD_OP_REASONS + 2)
#define RD_OPS_REASONS (RD_OP_REASONS + 3)

/* ------------------------------------------------ the pure part (tests) */

/* whether entry fs writes As as its alpha (the sprite entries and the fog's) */
bool rd_ops_fs_ok(uint8_t fs);
/* A pair c, a of the two-pass blend (rd__no_dual_second): RD_OPS_ENTRY where
 * its entry's alpha is not As, RD_OP_CLASS where the blend is not in use (on
 * false), rd_op_why's (hi the largest As, clamped to 255), then RD_OPS_LEAN
 * where a lean entry takes the draw, then RD_OP_UNMADE where its pipeline is
 * not made, then RD_OP_TRIAL at the judge's off arm */
int rd_ops_why(const struct RdDrawPass *c, const struct RdDrawPass *a, uint32_t hi, bool on,
               bool lean, bool made, bool judgeOff, uint32_t samples);
/* the fog's largest As (fog_lut.hlsl): lut the 256 RGBA entries in index
   order, alpha the sprite's vertex alpha; with TCC each pixel's As is
   gs_fog_channel's or the texture function's of two neighbouring entries'
   alpha and the multiplier (the vertex alpha, 128 under DECAL), at most
   ceil(max * mul / 128); without it the vertex alpha.  The larger of both
   forms (the flags are the state's): an upper bound either way */
uint32_t rd_ops_fog_hi(const uint8_t lut[1024], uint8_t alpha);
/* the reason's words in the clause ("lean entry", "alpha not As", then
   rd_onepass_comp.h's) */
const char *rd_ops_reason_name(int why);

/* ------------------------------------------------ the renderer's part */

/* rd_replay.c doScreen (after the composites' take, rd__opc_take) and doFog:
   the passes ex[0 .. *ne) as drawn; each pair of the two-pass blend taken in
   one pass where it may (its alpha pass dropped, *ne lowered), counted for
   kind (RD_OPS_*); hi the largest As of the draw */
void rd__ops_take(struct RdDrawPass *ex, int *ne, uint32_t hi, int kind);
/* the rc bench's row without the screen draws' and the fog's pairs (1), or
   as the run has them (0) */
void rd__ops_bench_off(int off);
/* the screen draws' lean entries (rd_soft_hw.c rd__soft_hw_key_ok, which
   the untextured and above-1x entries share, and the composites' own,
   rd_comp_spec.c) take the one-pass blend's colour key: the entries read
   the pass's role from the DrawCB, so the carry's output is the colour
   pass's.  A pair such an entry would take is then drawn in one pass and
   no longer kept two-pass as "lean entry"; the reduction's entry alone
   still refuses it (its draws are never blended).  The rc bench's row
   (1) keeps such pairs two-pass as before (the comp, softening and
   reduction forms' keys), 0 back */
void rd__ops_bench_lean_old(int on);
/* a lean screen entry's twin pipeline at its bind (rd_flat_hw.c,
   rd_a1x_hw.c, rd_soft_hw.c turns): a one-pass key's from the background
   queue (made between pictures; 0 while not made: the general entry draws
   it), unless the one-pass blend is forced (the tests' and the bench rows':
   made in the draw) or pipelines are being gathered; any other key's
   rd__get_pipeline's */
struct RdPipeKeyInt;
RhiPipeline rd__ops_lean_pipe(const struct RdPipeKeyInt *t);
/* the window's 10 s clause (appended by rd_op_text while the blend is on;
   the block's counts taken), n pictures; 0 bytes when no pair was seen */
size_t rd__ops_text(char *out, size_t cap, unsigned n);
/* the replay tool's --stats line (the run's counts) */
int rd__ops_stats_text(char *out, size_t cap);
/* the run's counts of kind: pairs seen, in one pass, refused by reason
   (RD_OPS_REASONS entries) */
void rd__ops_run_counts(int kind, uint64_t *pairs, uint64_t *one, uint64_t *refused);

/* ------------------------------------------------ the device check's part
 * (rd_onepass_check.c, its own start-up check RD_CHECK_ONEPASS_SCREEN).
 * In play a kind's pairs go to one pass only once its arm of the check
 * passed on this device (RD_OPS_UNCHECKED before, and for the run after
 * an arm that failed or could not run); the tests' forced one-pass blend
 * (ICO_RD_ONEPASS=plain|full) and the rc bench's rows take them without
 * it, as before. */
/* the check's arm for the replays that follow: -1 none (play), 0 every
   pair two-pass, 1 the pairs taken as play's would be, 2 the control (the
   alpha's constant 127/255, rd_opc_key's sabotage); its counts apart from
   play's and the judge's */
void rd__ops_check_arm(int arm);
/* the counts of kind since the last call (one: pairs in one pass; unmade:
   pairs kept for want of a pipeline), then zeroed */
void rd__ops_check_take(int kind, uint64_t *one, uint64_t *unmade);
/* the verdict of kind: 1 passed (in use), 0 not in use (failed, not run) */
void rd__ops_check_set(int kind, int verdict);
/* -1 not run yet, 0 not in use, 1 in use */
int rd__ops_check_state(int kind);

#endif /* PORT_RENDER_RD_ONEPASS_SCREEN_H */
