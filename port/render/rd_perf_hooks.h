/* rd_perf_hooks.h: the cost counters' increments (rd_perf_more.h; rd.h
 * RdPerfRecord noDual*, breakN, breakKB, listBox*, vuListTris,
 * vuListAgainTris, shadowListTris), one call at each site, nothing in a
 * site but the call (docs/port/ANDROID_DIAGNOSTICS.md, "The cost
 * counters").  Render thread only (the replay's), as g_rdPerf. */
#ifndef RD_PERF_HOOKS_H
#define RD_PERF_HOOKS_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_perf_more.h" /* RdPerfSceneDesc */

/* rd_perf.c: the replay's record begun and ended, and each piece of GPU
   work as it begins (rd__perf_pass's kind, its target's code, its effect):
   SCENE's pass ended and begun again counted by why, with the bytes */
void rd__perf_hooks_begin(void);
void rd__perf_hooks_pass(int kind, int target, int post);
void rd__perf_hooks_end(void);
/* the RHI's counters taken again between records (rd_replay_tool after its
   self-tests): the GPU work done since the last record closed (a start-up
   self-test's own draws after another's replays) goes into no record;
   nothing inside an open one */
void rd__perf_rebase(void);
/* rd_replay.c beginPass, just before its rd__perf_pass: the pass about to
   begin (read when it is on SCENE: what a break's pass begun again changed,
   rd.h RD_BREAK_SUB_*); a SCENE pass begun without one is a unit's own */
void rd__perf_hooks_scene(const RdPerfSceneDesc *d);
/* who ended SCENE's open pass (RD_BREAK_SUB_AREA, _LAYER, _BENCH, _ENDED),
   the name of an `again` break when the next piece is SCENE's pass with the
   same state; forgotten at the next piece */
void rd__perf_hooks_end_note(int sub);

/* rd_fx_plan.c rd__sprite_above1x's head (every drawn pass a draw's
   DrawCB is filled for, fillDrawCB): the two-pass blend's passes of the 2D
   draws (flags: RdDrawPass.flags; fs its key's: the VU passes are counted
   by vuDraw instead, which may fill a pass twice when the merge refuses
   it) */
void rd__perf_nodual_pass(uint32_t flags, int fs);
/* rd_replay_vu.c vuDraw: a VU draw's planned passes (pair: the colour pass
   and the alpha pass after it; colour: the colour pass alone), its
   triangles (also counted by list: vuListTris) and its passes (each after
   the first draws the triangles again: vuListAgainTris) */
void rd__perf_vu_draw(bool pair, bool colour, uint32_t tris, int passes);
/* rd_replay.c doShadowStripIn: a shadow volume half's triangles drawn, by
   list (shadowListTris) */
void rd__perf_shadow_tris(uint32_t tris);

/* rd_vis.c cmdVerdict: a list's VU draw command the culler kept, with its
   box under its matrix (m NULL: no box) and the target's rectangle (GS
   pixels) */
void rd__perf_box_note(int list, const float (*m)[4], const float *lo, const float *hi,
                       bool scissor, double x0, double y0, double x1, double y1);

/* rd_perf.c: the GPU stamps (ns) the pieces last returned by
 * rd_perf_passes_of and their record's GPU time were read from, for the
 * tests' arithmetic on one set of stamps: the record's gpuMs is
 * recordLastNs - recordBeginNs (RD_PERF_TS_BEGIN to the last list or effect
 * stamp), the pieces' gpuUs the steps from piecesBeginNs (the first piece's
 * stamp, written right after RD_PERF_TS_BEGIN) to piecesEndNs
 * (rd__perf_pass_end's, written right after the record's last), each piece
 * ending where the next begins.  False when a stamp is missing (an untimed
 * replay). */
typedef struct RdPerfPassStamps {
    uint32_t replay;
    uint64_t recordBeginNs, recordLastNs, piecesBeginNs, piecesEndNs;
} RdPerfPassStamps;

bool rd__perf_passes_stamps(RdPerfPassStamps *out);

#endif
