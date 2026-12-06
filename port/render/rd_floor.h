/* rd_floor.h: the rc bench's floor rows, a top-down account of a picture
 * (port/render/rd_floor.c; docs/port/ANDROID_DIAGNOSTICS_BENCH.md, "The
 * floor").
 *
 * Why.  The bench's rows price the frame's pieces one at a time; on the
 * Pixel 4 XL (Adreno 640, SCENE 3040 x 1440, Enhanced) they add up to about
 * 20 ms of a 48 ms play picture, and what the rest is was never measured.
 * These rows take the picture apart from the top: each is the kept frame
 * with layers of it left out, every one built on the one below, so the
 * difference of two neighbours is what the upper one adds, and the bench's
 * end prints them as one table a frame (port/platform/bench_plan.h
 * ico_bench_floor_line).  The rows (each where the frame has what it acts
 * on; all timed, the two extra passes also held to the baseline's picture):
 *
 *   the picture, the bottom up (each a pinned row: its actions passed over
 *   at the walk, rd_bench_skip.h, every scan's plan the baseline's)
 *     A    lists 0 to 2 into SCENE, the reduction and the present: every
 *          action of lists 3 to 12 but the reduction's sprites passed
 *          over, the crack fill off and the softening not folded into the
 *          reduction (both effects of the lists left out)
 *     B0   A with list 0's draws left out at the RHI, its passes kept
 *     B    A with the draws of lists 0 to 2 left out, their passes kept
 *     C    B with the reduction's draws left out too: DISPLAY's pass begun
 *          and stored with nothing drawn, and the present
 *     A3, A6, A6c, A7, A9, A10   A with list 3; with lists 3 to 6; with the
 *          crack fill too; with list 7; with lists 8 and 9; with list 10 and
 *          the softening's fold as the frame has it (the baseline less lists
 *          11 and 12)
 *   the passes
 *     D    the baseline with every draw of the lists left out at the RHI
 *          (a clear command's own draws kept), every pass begun, loaded,
 *          cleared and stored as it is
 *     E    every action of every list passed over: no pass of the lists is
 *          begun (the uploads, the vertex pre-pass and the present remain)
 *   list 0's work, on A and on the baseline
 *     untextured  list 0's state at the walk with no texture, alpha test or
 *                 blending: its pixels the vertex colour alone (the same
 *                 vertices, raster and depth test; every covered pixel
 *                 written, where the alpha test discarded some)
 *     depth-only  list 0's colour writes masked (FRAME.FBMSK all ones: the
 *                 pipelines' write mask 0; the pixel shader still runs where
 *                 it can discard)
 *     scissor     (on A) list 0's scissor one GS pixel at its first corner:
 *                 every draw recorded, bound and drawn as before (its
 *                 vertices shaded, its triangles binned, its state set),
 *                 its pixels those of one GS pixel: against A less list
 *                 0's draws it prices the draws and vertices, against A
 *                 the raster, depth and pixels
 *   lists 1 and 2's work, on A, each against A (the lists drawn after list
 *   0 in its pass: the blended characters' parts and scenery cards, the sky)
 *     A less list 1's draws, A less list 2's (left out at the RHI)
 *     list 1, list 2 under the scissor form; list 1, list 2 untextured
 *     lists 1-2 with neither depth test nor Z write (every fragment shaded)
 *     lists 1-2 without their Z write (the test kept; the picture changes)
 *     A form row's lists (FlRow formLo .. formHi, list 0 by default) take
 *     the form from the first one's start; their own state is put back at
 *     the first list past them
 *   the loads and stores, on the baseline
 *     SCENE's depth not copied for the fog (rd_core.c rd__depth_copy_take:
 *     the copy an earlier replay of the same frame took read again; the
 *     bench replays one frame, so its depth is the same; priced): the
 *     copy's own cost, which the floor D row keeps (a copy is no draw)
 *     one pass more on SCENE at the walk's end loading and storing its
 *     colour, nothing drawn; one loading and storing its colour, depth and
 *     stencil (exact: the picture must be the baseline's)
 *     SCENE's passes begun over their draws' boxes where the pass area
 *     (rd_pass_area.c) keeps them whole for a 3D mesh or a flat draw under
 *     DATE: a mesh's box the culler's bound under its VU matrix
 *     (rd_vis.h rd__vis_hiz_screen_box), a DATE draw's its own vertices'
 *     (only where the pass area is on)
 *
 * What a pinned row keeps: the plans' own work for what it passes over
 * (the store plan's stores, a fog depth copy planned early, the vertex
 * pre-pass of the meshes left out), as every pinned row of the bench.
 *
 * Sites (one call each): rd_bench.c (switchSet, rd_bench_apply,
 * rd_bench_candidates, the marks), rd_replay.c replayFrame (each list's
 * start: rd__floor_list; the walk's end: rd__floor_walk_end) and replayCmd
 * (a state command of a form list: rd__floor_state), rd_pass_area.c (the area
 * row's boxes), the RHI's draw gate (rhi_native.h rhi_bench_draw_gate).
 * The rows run only where the host's ROWS names them (bench-run floor;
 * port/platform/bench_rows.h ico_bench_rows_offer), never in a default run.
 * Nothing runs in play: every hook is one test of the row in force, -1
 * outside the bench's variants.  No row is offered on a start after a lost
 * one (ICO_LOSS_ROW), and each logs once a frame when it took effect:
 * `rd: floor: <row>: <what> (the rc bench's row; replay R; reported once a
 * frame)`. */
#ifndef PORT_RENDER_RD_FLOOR_H
#define PORT_RENDER_RD_FLOOR_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct RdBenchFrame;
struct Replay;

#define RD_FL_ROWS 32 /* rows a frame at most (rd_bench.h RD_BENCH_S_FL0 ..) */

/* The rows for frame b (classified), planned anew: their count (0 on a
   start after a lost one or without a device) */
int rd__floor_plan(const struct RdBenchFrame *b);
/* row k of the last plan: its name ("" past it), its place in the account
   (port/platform/bench_plan.h ICO_BENCH_FLOOR_*), whether its picture must
   be the baseline's, whether it leaves work out, whether it is pinned with
   every plan the baseline's (no switch of its own) */
const char *rd__floor_name(int k);
int rd__floor_place(int k);
bool rd__floor_exact(int k);
bool rd__floor_removes(int k);
bool rd__floor_pinned(int k);
/* the row in force for the next replays (the bench: its variant, the
   threads idle), -1 none: its switches set (the crack fill, the fold) or
   put back */
void rd__floor_force(int k);
/* rd_bench_apply, after the mask: the row in force's actions to pass over
   (b->skip, rd_bench_skip.h) and draws to leave out; false with no row in
   force (nothing done), else true with *n the commands it acts on */
bool rd__floor_apply(struct RdBenchFrame *b, uint32_t *n);

/* rd_replay.c replayFrame at list l's start, the walk's state st */
void rd__floor_list(int l, RdStateBlock *st);
/* rd_replay.c replayCmd after a state command c of list l was applied to st */
void rd__floor_state(int l, const RdCmd *c, RdStateBlock *st);
/* rd_replay.c replayFrame after the walk's last pass ended (before the
   present): the extra pass of a loads row, the walk's end */
void rd__floor_walk_end(struct Replay *r);

/* rd_pass_area.c: the area row in force (a flat draw under DATE then takes
   its own box), and a mesh command's box on its target (st.color, a target
   with its own depth) in texels, false where it has none */
bool rd__floor_area_wide(void);
bool rd__floor_mesh_box(const RdFrame *f, const RdCmd *c, const RdStateBlock *st, RhiRect *box);

/* the rows' quiet switches (each file's own; no line at each variant, as the
   bench's crack fill and fold rows give): rd_crack_fill.c, the crack fill
   left out (rd__crack_fill and rd__crack_fill_may as with it off);
   rd_soft_fold.c, the softening not folded into the reduction */
void rd__crack_fill_floor_off(bool off);
void rd__soft_fold_floor_off(bool off);

/* rd_core.c rd__depth_copy_take, before a depth copy: true where the copy
   row is in force during the walk and can (a copy of the right size taken
   by an earlier replay, in its sampled state): the copy is left out and the
   earlier one read again; counted for the row's line */
bool rd__depth_copy_floor_skip(bool can);

#ifdef __cplusplus
}
#endif

#endif
