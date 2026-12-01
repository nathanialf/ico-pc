/* rd_onepass_comp.h: the shadow composites in one pass (rd_onepass_comp.c;
 * docs/port/PIPELINES.md "The one-pass blend").
 *
 * Without dual-source blending (the Mali-G52 of issue 179) each of shadow.c's
 * three composites, a sprite over SCENE under the LERP (Cs - Cd) As + Cd, is
 * two passes (rd_pipeline.c rd__expand_no_dual): a colour pass (mask RGB,
 * c0.a the factor As/128) and an alpha pass (mask A, blending off, c0.a
 * As/255), each shading every texel of the composite's box: at 1x on the
 * reporter's phone six whole-picture draws a picture.  The one-pass blend
 * (rd_onepass.h) gives the colour pass A as well, its alpha blended as c0.a
 * times the constant's 128/255 and nothing of Ad, which stores As for every
 * As 0..128 under round-to-nearest (rd_op_alpha_model; the device's own
 * check, rd_onepass_selftest.c arm A, decides it on the device: the blender
 * sees only c0.a and the constant, and sprite_ps's and sprite_comp_ps's
 * gs_dual_out give the VU programs' vu_dual_out_f's values, f/128 and a/255
 * of the same integer).  Its pairs were the VU draws' alone; this takes a
 * shadow composite's pair too, where:
 *   - the one-pass blend is in use (rd__op_triable: its check passed, not
 *     the loss ladder's start, not off for the run), and not the in-play
 *     judge's off arm (RD_AB_ONEPASS: two passes, as the VU pairs);
 *   - the draw is a composite the shadow box's scan named (rd_shadow_box.c
 *     rd__shadow_box_comp_alpha), whose largest As is bounded by its level's
 *     and its vertices' (rd_date_one.h rd_date_one_alpha), the bound under
 *     129 (rd_op_why: the LERP with the As factor, no PABE, no FBA, no FIX,
 *     not Z GREATER with Z write, RGBA8, no destination read, one sample);
 *   - its pipelines are made (the one-pass key's and, where the composites
 *     go to their own entry, rd_comp_spec.c, that key's twin: asked in the
 *     background, never compiled in the draw);
 *   - not inside the composites' own self-test (its counts are of pairs).
 * Then the colour pass takes the one-pass key (mask RGBA, gs.nodual with
 * RD_NODUAL_ONEPASS; the blend constant at bind, rd__op_bind) and the alpha
 * pass is not drawn.  The RGB channels are the colour pass's as before (the
 * same factors, the same module); the alpha the same byte; DATE and the
 * alpha test discard the same fragments in both forms (DATE reads its
 * snapshot or the stencil bit, not the alpha being written).  Passes, loads
 * and stores are the same: one draw fewer a composite, its pixels shaded
 * once fewer.
 *
 * The lines:
 *   rd: one-pass blend: a shadow composite drawn in one pass, frame F
 *       (command C, its As at most A; reported once)
 *   window: ... the one-pass blend's clause (rd_op_text) "; shadow
 *       composites in one pass: T a picture of S (kept two-pass: ...)"
 *   rd_replay_tool --stats "stats: one-pass composites: T of S shadow
 *       composites' pairs in one pass (kept two-pass: ...)"
 * Tests: rd_onepass_comp (the pure part below), rd_onepass_comp_ab and
 * rd_onepass_comp_sabotage (ICO_RD_ONEPASS_SABOTAGE=comp: the taken pair's
 * key without RD_NODUAL_ONEPASS, its alpha blended by the LERP's factors:
 * the bytes must differ). */
#ifndef PORT_RENDER_RD_ONEPASS_COMP_H
#define PORT_RENDER_RD_ONEPASS_COMP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct RdDrawPass;
struct RdPipeKeyInt;

/* the pure part.  A pair ex[0..1] of the two-pass blend (ne 2): the
 * one-pass blend's reason (rd_onepass.h RD_OP_*) for a composite whose
 * largest As is hi: RD_OP_CLASS where the blend is not in use (on false),
 * rd_op_why's, then RD_OP_UNMADE where its pipelines are not made, then
 * RD_OP_TRIAL at the judge's off arm; -1 not such a pair (not counted) */
int rd_opc_why(const struct RdDrawPass *ex, int ne, uint32_t hi, bool on, bool made, bool judgeOff,
               uint32_t samples);
/* the colour pass's one-pass key (mask with A, RD_NODUAL_ONEPASS); with
 * sabotage the mask alone (the tests' mutation: the alpha then blends by
 * the LERP's factors) */
struct RdPipeKeyInt rd_opc_key(const struct RdPipeKeyInt *k, bool sabotage);
/* the reason's words in the clause (RD_OP_CLASS: "the blend not in use") */
const char *rd_opc_reason_name(int why);

/* the renderer.  rd_replay.c doScreen, a screen run's passes as drawn
 * (expandPasses): a composite's pair taken in one pass (*ne 2 to 1), counted */
void rd__opc_take(struct RdDrawPass *ex, int *ne);
/* the window's 10 s clause (appended by rd_op_text while the blend is on;
 * the block's counts taken), n pictures; 0 bytes when no composite's pair
 * was seen */
size_t rd__opc_text(char *out, size_t cap, unsigned n);
/* the replay tool's --stats line (the run's counts) */
int rd__opc_stats_text(char *out, size_t cap);
/* the run's counts (rd_nodual_count.c): pairs seen, in one pass, refused by
   reason (RD_OP_REASONS entries) */
void rd__opc_run_counts(uint64_t *pairs, uint64_t *one, uint64_t *refused);

#endif /* PORT_RENDER_RD_ONEPASS_COMP_H */
