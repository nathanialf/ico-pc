/* rd_f2b.h: list 0's opaque draws front to back where the order cannot
 * change a byte (port/render/rd_f2b.c; docs/port/RENDER_PERF_2.md, "List
 * 0's opaque draws front to back").
 *
 * Why.  List 0 shades more than one fragment per covered pixel at the
 * Pixel 4 XL's setting (lavapipe's counts of the phone's bench frames: the
 * lamps' world draws 4.2 to 5.0 per pixel, the hall of stage 43's 2.5),
 * and 23 to 68 % of the fragments that pass the depth test and write it
 * are written over by a nearer one later (docs/port/RENDER_PERF_2.md).
 * The game draws its world in its own order; a GPU whose depth test runs
 * before the pixel shader (the discard-free entries, rd_nodiscard.h)
 * shades a hidden fragment only when what hides it was drawn after it.
 *
 * What.  Before the replay (rd_replay.c replayFrame, after the culler),
 * list 0 is cut into runs of consecutive units, a unit being one RDC_MESH
 * and the state commands since the action before it.  A draw joins a run
 * when, in the state it is drawn with:
 *   - no blending (ABE 0), no DATE, no AA1, the colour mask whole and
 *     FBMSK 0;
 *   - the depth test on, GEQUAL or GREATER, with the Z write;
 *   - the alpha test passing every As the draw can give (off, ALWAYS, or
 *     the alpha plan's range wholly on the passing side: rd_alpha_plan.c),
 *     so no fragment is written without its depth;
 *   - its texture an image, not a target (no read of what the run draws);
 *   - its program a mesh's (normal_c, normal_l, mesh, reflect), clipped by
 *     region or scissor, with its stream's box (rd_vis.c) wholly in front
 *     of the eye (rd__vis_gs_proof): its GS X, Y and Z bounds;
 *   - the same colour and depth targets, GS size and offset as the run's
 *     first draw.
 * Then each pixel's last colour and depth are those of its nearest
 * fragment (GEQUAL: the last at the greatest Z; GREATER: the first),
 * whatever the order of the draws, but for fragments of two draws at the
 * same Z.  Two draws may change their order only when their Z bounds or
 * their X/Y bounds are apart (rd_f2b_apart): no pixel holds a fragment of
 * each at one Z.  Each draw's fragments stay in their own order.  The run
 * is drawn nearest first (the greatest Z bound first) among the draws
 * whose earlier neighbours that are not apart from them are drawn
 * (rd_f2b_order), and kept as it is unless every draw then sees the state
 * it had and the run ends in the state it ended in (the state commands
 * move with their draw: the game sets each draw's state again).
 * Exact: the same bytes, on every device.
 *
 * Not taken, counted by why: blended, alpha test not proven, depth test,
 * mask, path (DATE, AA1, a target as texture), unbounded (no box, a corner
 * behind the eye, clip mode none), state (the permutation's states differ),
 * a target command between draws.
 *
 * Defaults: off in play everywhere (its worth is not measured); the rc
 * bench prices it both ways (rd_bench.c, the scene family): nearest first,
 * and farthest first (any order the rule allows is exact; the farthest
 * first is the order's other end, what the game's order costs against the
 * worst).
 * ICO_RD_F2B=0|1|sabotage (the tests' word, no config key): 1 draws it;
 * sabotage leaves the last draw of every reordered run out (an RDC_NOP), so
 * the picture must differ (the A/B test's own check). */
#ifndef PORT_RENDER_RD_F2B_H
#define PORT_RENDER_RD_F2B_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

/* the most units in a run (a longer one is cut) */
#define RD_F2B_RUN_MAX 256u

/* why a list-0 draw is not in a run (rd_f2b_why) */
enum {
    RD_F2B_W_TAKEN = 0, /* in a run */
    RD_F2B_W_BLEND,     /* ABE */
    RD_F2B_W_ALPHA,     /* the alpha test not proven passing */
    RD_F2B_W_DEPTH,     /* the depth test off, ALWAYS, or no Z write */
    RD_F2B_W_MASK,      /* the colour mask not whole, FBMSK */
    RD_F2B_W_PATH,      /* DATE, AA1, a target as texture, no target */
    RD_F2B_W_BOUND,     /* not a mesh program, no box, clip none, a corner behind the eye */
    RD_F2B_W_STATE,     /* its run's permutation changed a draw's state (kept in order) */
    RD_F2B_W_COUNT
};

/* a unit: commands first .. last of list 0 (last its RDC_MESH), its GS
   bounds (X, Y in pixels, Z in GS units) */
typedef struct RdF2bUnit {
    uint32_t first, last;
    double lo[3], hi[3];
} RdF2bUnit;

/* ------------------------------------------------ the pure part (tests) */

/* whether a and b may change their order: Z bounds or X/Y bounds apart */
bool rd_f2b_apart(const RdF2bUnit *a, const RdF2bUnit *b);
/* order[0 .. n): the units' new order, nearest first (far: farthest first)
   among those ready (every earlier unit not apart from it placed); sabotage:
   no unit waits (whatever overlaps).  The count of units not in place */
uint32_t rd_f2b_order(const RdF2bUnit *u, uint32_t n, uint32_t *order, bool far, bool sabotage);
/* whether every As in lo..hi passes the alpha test atst against aref
   (RD_ATST_*); ate 0 passes */
bool rd_f2b_alpha_passes(bool ate, uint8_t atst, uint8_t aref, uint8_t lo, uint8_t hi);
/* the reason (RD_F2B_W_*) a draw in state s is refused, TAKEN when it is
   not (the state's part: not the alpha range, the bounds or the targets) */
int rd_f2b_state_why(const RdStateBlock *s);
/* a reason's words */
const char *rd_f2b_why_name(int why);

/* ------------------------------------------------ the renderer's part */

/* ICO_RD_F2B: -1 unset, 0, 1, 2 sabotage */
int rd__f2b_env(void);
/* drawn now: ICO_RD_F2B=1|sabotage, or the bench's variant */
bool rd__f2b_on(void);
/* the bench (rd_bench.c): 0 off, 1 nearest first, 2 farthest first (the
   same rule, the order's other end: exact too), -1 back */
void rd__f2b_force(int v);
/* rd_replay.c replayFrame, after rd__vis_frame: list 0's runs reordered in
   the culler's shadow (rd__vis_own_list) where the form is on; the frame to
   replay */
const RdFrame *rd__f2b_frame(const RdFrame *f, int keep);
/* rd_replay_tool --stats: the run's counts; the words' length */
int rd__f2b_stats_text(char *out, size_t cap);

#ifdef __cplusplus
}
#endif

#endif
