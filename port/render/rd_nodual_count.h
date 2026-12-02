/* rd_nodual_count.h: the two-pass blend's counts (rd_nodual_count.c;
 * docs/port/RENDER_PERF_2.md "The scene without dual-source blending on the
 * bench").
 *
 * Why.  The rc bench's rows without dual-source blending (rd_nodual_bench.h)
 * priced the two-pass form on two phones, but their lines said only the
 * frame's draws and times: which pairs went to one pass, which stayed in two
 * and why, which alpha passes were not drawn and which pixel modules drew
 * how many draws were not in any line.  These counts say it, per replay, on
 * the next run.
 *
 * What is counted, while the two-pass blend is in force (g_rd.noDual):
 *   - every draw recorded through rd__replay_draw / rd__replay_draw_indexed,
 *     by the module its pipeline's key draws through (rd__set_pipeline, the
 *     one place a pipeline is bound: the key's entry, its *_nodual,
 *     discard-free and fast forms, the composites' and the reduction's own
 *     entries where the bind turned to them) and by its role: a colour pass
 *     of a pair (the LERP's or Cd*FIX + Cs's factor in c0.a, mask without A),
 *     an alpha pass (blending off, mask A alone), a one-pass carry
 *     (RD_NODUAL_ONEPASS), or a single pass (anything else); a draw whose key
 *     has no two-pass form (the effects' own modules) under its own name;
 *   - the pairs the one-pass blend saw, took and kept (rd_onepass.h: the VU
 *     draws' and the native draws'; rd_onepass_comp.h: the shadow
 *     composites'; rd_onepass_screen.h: the other screen draws' and the
 *     fog's), and the composites' alpha passes not drawn (rd_alpha_drop.h),
 *     from their run counts.
 * The draws' counts cost a thread-local store at each bind and an atomic add
 * at each draw, under g_rd.noDual alone (a device with dual-source blending
 * outside the bench's rows counts nothing).
 *
 * The lines:
 *   rd: bench rows without dual-source blending: <row>: R replays, a replay:
 *       D draws (two-pass entries: colour passes C, alpha passes A, one-pass
 *       carries O, single passes S; other modules X); pairs: VU P (in one
 *       pass Q, N of them native draws'; kept two-pass: ...), composites ...,
 *       screen draws ..., the fog ...; composites' alpha passes not drawn ...;
 *       modules: vu_np_ps_nodual colour c alpha a one o single s, ...
 *     (rd_nodual_bench.c, once a row and frame, again where its counts change)
 *   rd_replay_tool --stats "stats: two-pass blend: ..." (the run's).
 */
#ifndef PORT_RENDER_RD_NODUAL_COUNT_H
#define PORT_RENDER_RD_NODUAL_COUNT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_alpha_drop.h"     /* RD_ADROP_WHY_COUNT */
#include "rd_onepass_screen.h" /* RD_OPS_*, RD_OP_* */

struct RdPipeKeyInt;

/* a draw's role */
enum { RD_NDC_COLOUR = 0, RD_NDC_ALPHA, RD_NDC_ONE, RD_NDC_SINGLE, RD_NDC_ROLES };

/* a module's form: the *_nodual entry, its discard-free twin, the fast
   build, the fast build's discard-free form, no two-pass form */
enum { RD_NDC_PLAIN = 0, RD_NDC_ND, RD_NDC_FAST, RD_NDC_FAST_ND, RD_NDC_OWN, RD_NDC_FORMS };

/* the pure part: a key's role and form (turn 1 the composites' own entry,
   2 the reduction's or the softening's lean entry, 3 the untextured screen
   draw's (sprite_flat_ps), 4 the screen draw's above 1x (sprite_a1x_ps),
   0 the key's own) */
int rd_ndc_role(const struct RdPipeKeyInt *k);
int rd_ndc_form(const struct RdPipeKeyInt *k);

/* rd_pipeline.c rd__set_pipeline: the bound key (NULL: none known) */
void rd__ndc_bind(const struct RdPipeKeyInt *k, int turn);
/* rd_occlusion.c rd__replay_draw*: a draw recorded */
void rd__ndc_draw(void);

/* the run's counts at a moment */
typedef struct RdNdcSnap {
    uint64_t draws; /* every draw counted (g_rd.noDual) */
    uint64_t role[RD_NDC_ROLES];
    uint64_t own; /* of draws: through a module without a two-pass form */
    uint64_t opPairs, opOne, opNative, opRefused[RD_OP_REASONS];
    uint64_t opcPairs, opcOne, opcRefused[RD_OP_REASONS];
    uint64_t opsPairs[RD_OPS_KINDS], opsOne[RD_OPS_KINDS], opsRefused[RD_OPS_KINDS][RD_OPS_REASONS];
    uint64_t adPairs, adDropped, adWhy[RD_ADROP_WHY_COUNT];
    uint32_t replay; /* g_rd.replayCounter */
} RdNdcSnap;

void rd__ndc_snap(RdNdcSnap *out);
/* the counts from a to b a replay (b's replay less a's replays) into out;
   with modules the module list (from the run's per-module counts since
   rd__ndc_mark); the length */
int rd__ndc_text(char *out, size_t cap, const RdNdcSnap *a, const RdNdcSnap *b);
/* the per-module counts' mark (rd__ndc_text lists the draws since it) */
void rd__ndc_mark(void);
/* rd_replay_tool --stats: "two-pass blend: ..." (the run's, since the start) */
int rd__ndc_stats_text(char *out, size_t cap);

/* rd_pipeline.c: the pixel module a key draws through ("vu_np_ps_nodual",
   "sprite_comp_ps", ...) */
void rd__key_fs_name(const struct RdPipeKeyInt *k, char *out, size_t size);

#endif /* PORT_RENDER_RD_NODUAL_COUNT_H */
