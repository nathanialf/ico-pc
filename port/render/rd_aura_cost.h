/* rd_aura_cost.h: the rc bench's rows that split what the aura's move costs
 * on a device without the local read, and what the pause menu's list 11
 * costs (port/render/rd_aura_cost.c; docs/port/RENDER_PERF.md, "The aura's
 * move and list 11 on the Adreno 640").
 *
 * Why.  On the Pixel 4 XL (Adreno 640, no local read) the rc29 bench's row
 * "the aura with its break" took the paused picture from 115.8 to 76.1 ms
 * a picture: the aura's move (rd_aura_move.h) was the slower form, though
 * it was meant to save one end and begin of SCENE.  The code shows what
 * differs (RENDER_PERF.md): both forms give that frame 20 passes and 241
 * draws (the bench's own counts); the move draws the paste over every row
 * of SCENE through fx_frame_ps, FEED128 sampled by the above-1x kernel and
 * blended, where its break draws the rows whose source is proven alpha 0
 * (1429 of 1440 there) as the alpha alone, untextured, and only the band's
 * 11 rows as the paste (rd_fx_plan.c fxAuraSplitSnap).  Which of the
 * textured rows, the kernel and the blend the time is spent on is not
 * known; each mode here changes one of them on a kept frame, the move
 * forced on (rd__aura_move_force), so the bench's rows measure it:
 *   RD_AC_SPLIT      the moved paste split by rows as its break's is: the
 *                    alpha alone (the constant fold, its key in the
 *                    start-up set) over the rows rd_aura_paste.c proved
 *                    alpha 0, the move's blend over the band's rows; the
 *                    same bytes as the move (a' 0 there: Cd kept, alpha 0)
 *   RD_AC_GS_TAPS    the moved paste reading FEED128 by the GS's own taps
 *                    (its bilinear: four loads), not the above-1x kernel
 *                    (priced: the picture changes)
 *   RD_AC_UNBLENDED  the moved paste with the blend off: its premultiplied
 *                    term and factor written over SCENE (priced)
 *   RD_AC_NO_SMALL   the move's small passes not drawn at the shadow break
 *                    (their commands passed over there; the paste alone,
 *                    reading FEED128 as the last picture left it: priced)
 *   RD_AC_NO_PASTE   the moved paste not drawn (the small passes alone at
 *                    the shadow break, and no pass ended for the paste:
 *                    priced)
 *   RD_AC_OPEN       FEED128 made readable right after the small passes at
 *                    the shadow break (their last pass ended there), so the
 *                    moved paste need not end SCENE's open pass to read it:
 *                    the same bytes as the move, the barrier moved
 *   RD_AC_NO_LOAD    SCENE's pass begun again after the small passes with
 *                    its colour and depth not loaded (DONT_CARE: priced,
 *                    the picture changes): what loading SCENE around them
 *                    costs
 *   RD_AC_L11_JOIN   list 11's draws that use no depth joining the open
 *                    pass on SCENE without its depth (rd_late_pass.c
 *                    rd__late_pass_join, VD-31), here where the fx plan
 *                    does not read by the local read (priced: VD-31's
 *                    looks-the-same bound was measured on the local read's
 *                    profile)
 * and, after the rc3 bench on the Pixel 4 XL priced every row that draws the
 * moved paste 34 to 39 ms slower (GPU 59 to 69 ms against 23 to 30, one
 * pass more, the CPU's own time unchanged: picture less wait 11 ms both
 * ways) and the small passes alone 0.6 to 2.4 ms faster, the moved paste's
 * draw taken apart (the same pass, pipeline state and module unless named):
 *   RD_AC_SNAP_PASTE the small passes at the shadow break and the paste by
 *                    today's form (the snapshot, rd_fx_plan.c
 *                    fxAuraSplitSnap): the same bytes as the aura in place
 *                    (nothing names FEED128 between: rd__aura_move_scan)
 *   RD_AC_UNTEXTURED the moved paste through fx_frame_ps reading no texture
 *                    (the RGBAQ colour alone; priced)
 *   RD_AC_DUMMY_TEX  the moved paste reading a 1 x 1 texture in FEED128's
 *                    place (priced)
 *   RD_AC_NO_DEPTH   the moved paste's key without a depth format, Z
 *                    ALWAYS, no Z write: its pass SCENE's colour alone
 *                    (priced where the key had a depth)
 * and, after the rc5 bench on the Pixel 4 XL priced the moved paste +34 to
 * +40 ms reading FEED128, +33 to +38 reading a 1 x 1 texture and +8 to +11
 * reading none (stage 42's three frames; the depthless and the GS taps' rows
 * not taken: the paste had no depth and no above-1x kernel there), what
 * fx_frame_ps's textured path costs taken apart (rd_aura_lerp.h):
 *   RD_AC_NEAREST    the moved paste through fx_frame_ps at the nearest
 *                    texel (FXF_LINEAR off: one load in place of four, no
 *                    filter; priced)
 *   RD_AC_NOLOAD     the moved paste through fx_frame_noload_ps: fx_frame_
 *                    ps's build with every texel 0 and no texture read, the
 *                    addresses computed as fx_frame_ps computes them
 *                    (priced)
 *   RD_AC_LEAN       the moved paste by its own entry, fx_aura_lerp_ps
 *                    (rd_aura_lerp.c: the same bytes as the move's;
 *                    offered where its self-test passed)
 * and one row with no mode: list 11's draws not drawn (a knock-out of the
 * list's actions, rd_bench.c), the pause menu's whole cost.
 *
 * Safety: every mode draws through pipelines and pass kinds today's paths
 * use (the alpha alone's and the move's keys are in the start-up set where
 * the move's self-test ran; GS_TAPS and UNBLENDED change the DrawCB's
 * flags or the blend state of the move's key, made at first use outside
 * the set like any key the set missed); the move's rows are offered only
 * where its self-test passed, which a start after a lost one does not run
 * (ICO_LOSS_ROW), and the join's only where no loss step is set.
 *
 * Set by the bench alone (rd__aura_cost_force, restored to RD_AC_NONE after
 * each variant): no config key, no player setting.  The first draw a mode
 * changes is logged once a mode ("aura cost: ..."), the tests' proof that
 * the row did what it says. */
#ifndef PORT_RENDER_RD_AURA_COST_H
#define PORT_RENDER_RD_AURA_COST_H

#include <stdbool.h>
#include <stdint.h>

#include "rhi.h" /* RhiRenderPassDesc */

#ifdef __cplusplus
extern "C" {
#endif

enum {
    RD_AC_NONE = 0,
    RD_AC_SPLIT,
    RD_AC_GS_TAPS,
    RD_AC_UNBLENDED,
    RD_AC_NO_SMALL,
    RD_AC_NO_PASTE,
    RD_AC_OPEN,
    RD_AC_NO_LOAD,
    RD_AC_L11_JOIN,
    RD_AC_SNAP_PASTE, /* the small passes moved, the paste by today's snapshot form (exact) */
    RD_AC_UNTEXTURED, /* the moved paste reading no texture (its RGBAQ alone: priced) */
    RD_AC_DUMMY_TEX,  /* the moved paste reading a 1 x 1 texture for FEED128 (priced) */
    RD_AC_NO_DEPTH,   /* the moved paste with no depth attached or tested (priced) */
    RD_AC_NEAREST,    /* the moved paste at the nearest texel, one load (priced) */
    RD_AC_NOLOAD,     /* the moved paste through fx_frame_noload_ps (priced) */
    RD_AC_LEAN,       /* the moved paste by fx_aura_lerp_ps (exact against the move) */
    RD_AC_COUNT
};

/* the bench (rd_bench.c): a mode, RD_AC_NONE back */
void rd__aura_cost_force(int mode);
int rd__aura_cost_mode(void);
/* what the mode does, for its line */
const char *rd__aura_cost_text(int mode);
/* mode in force (noted as taken: its line once) */
bool rd__aura_cost_take(int mode);
/* mode in force but its moved paste not changed, why (its line once: "aura
   cost: TEXT: not taken on this frame: WHY (the rc bench's row; replay N;
   reported once)"), so a row that priced nothing says so */
void rd__aura_cost_kept(int mode, const char *why);
/* whether a start after a lost one set the loss ladder (ICO_LOSS_ROW): the
   join's row is not offered then */
bool rd__aura_cost_lost(void);
/* rd_replay.c auraMoveRun: the range's command passed over (RD_AC_NO_SMALL) */
bool rd__aura_cost_skip_small(void);
/* rd_aura_move.c rd__aura_move_ran: SCENE's next pass begun without its
   loads (RD_AC_NO_LOAD in force); rd_pass_area.c rd__pass_area_begin: a
   pass about to begin on cid, its load ops DONT_CARE when armed and cid is
   SCENE (the arm then spent) */
void rd__aura_cost_arm_load(void);
void rd__aura_cost_pass(RhiRenderPassDesc *p, uint32_t cid);

#ifdef __cplusplus
}
#endif

#endif
