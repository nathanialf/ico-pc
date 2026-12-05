/* rd_adreno_rows.h: the rc bench's adreno rows, each the test of one
 * mechanism of a tile-based GPU (port/render/rd_adreno_rows.c;
 * docs/port/ANDROID_DIAGNOSTICS_BENCH.md, "The adreno rows").
 *
 * Why.  On the Pixel 4 XL (Adreno 640, Qualcomm's own Vulkan driver, SCENE
 * 3040 x 1440) the rows that put one blended full-target draw where SCENE's
 * pass is open (the motion blur by the constant blend, the aura's paste in
 * the open pass) priced +31 to +48 ms a picture, where the same effects in
 * their own passes cost a few; the floor rows priced each effect stage at 2
 * to 7 ms for a handful of draws, and an extra pass loading and storing
 * SCENE with nothing drawn at nothing.  Read from the code, the open-pass
 * rows change three things at once: the pass the draw lands in, the
 * fixed-function blend, and the pixel module (both forms draw through
 * fx_frame_ps, the largest pixel module of the frame: 18,110 SPIR-V words,
 * 5 loops, 285 conditional branches, 20 switches, where the swap's motion
 * blur draws through a straight-line entry).  Each row here changes one
 * thing:
 *
 *   FRAME_MB   the motion blur's swap draw (its own pass, the destination
 *              read from the snapshot in the shader) by fx_frame_ps in
 *              place of its own entries: the module alone, the pass and
 *              the blend the baseline's.  fx_frame_ps is fx_sprite_ps with
 *              the frame-size forms (FXF_ALPHA_ONLY, FXF_OUT_PREMUL) and
 *              without FXF_FOLD; the motion blur's DrawCB sets none of
 *              them, so the bytes are fx_sprite_ps's, which the motion
 *              blur's own entries write (exact: the picture check)
 *   CLERP_NOBLEND  the motion blur by the constant form's draw (fx_frame_ps,
 *              in place of its swap, rd_mblur_pass.c) with the
 *              fixed-function blend off: against the constant blend's row,
 *              the blend's worth; against FRAME_MB, the colour load and the
 *              pass it lands in (priced: the picture changes)
 *   the probe draws (adreno_probe.hlsl; one full-target draw over SCENE, one
 *   block a module, no loop, branch or discard; "blend on" is the constant
 *   blend ONE / ONE_MINUS_CONSTANT with the constant 0 and the shader's
 *   output 0, the alpha masked: the destination read and written back
 *   unchanged, so exact; "blend off" writes what the shader read)
 *     PR_*_OWN   in a pass of its own on SCENE's colour (loaded and stored)
 *                after the walk's last pass: a constant colour, one point
 *                load of DISPLAY at the fragment's texel, one bilinear tap of
 *                DISPLAY; the point load with the blend off, and with SCENE's
 *                depth attached (test ALWAYS, no write)
 *     PR_*_OPEN  the same in SCENE's pass open with its depth at the first of
 *                lists 4 to 7's starts that has one (lists 4 to 6 draw
 *                there on the Pixel's play frame): constant, point, bilinear
 *                with the blend on, the point load with it off (priced)
 *   so PR_x_OPEN less PR_x_OWN is what the open pass adds to a draw of
 *   the same work, PR_POINT_OWN less PR_CONST_OWN a texture read a pixel,
 *   PR_BIL_OWN less PR_POINT_OWN the filter, PR_POINT_OWN_NB the blend's
 *   destination read, PR_POINT_OWN_Z the depth attachment
 *   the scene's own mechanisms (Mesa's turnip, src/freedreno/vulkan/tu_lrz.cc;
 *   Qualcomm's Adreno best practices, "LRZ, Early-Z and Fast-Z"):
 *     LRZ_L0     an empty draw (no fragment written: a 1 x 1 scissor and the
 *                sprite's rect empty) with the depth test ALWAYS and Z write
 *                on, just before list 0's first draw on SCENE with its depth:
 *                by both descriptions a depth write under ALWAYS leaves LRZ
 *                off until the depth is cleared again (exact)
 *     LRZ_L3     the same empty draw at list 3's start (list 2's end), in
 *                SCENE's pass open there: the empty draw's own cost, so
 *                LRZ_L0 less LRZ_L3 is what LRZ was worth to lists 0 to 2
 *                (exact)
 *     BLEND_NOZ  lists 0 to 2's blended draws without their Z write: by both
 *                descriptions a blended draw that writes Z stops LRZ's
 *                writes for the rest of the pass (Qualcomm: until the depth
 *                is cleared); the committed fixtures of the Pixel's play
 *                frame have their first such draw at list 0's ninth draw
 *                (fx-adreno, fx-163-blended; the twelfth in fx-123-blended)
 *                and every draw of lists 1 and 2 is one (priced: the depth,
 *                and so what later draws test against, changes)
 *   what LRZ holds where the rejection rows draw (each RD_REJ_LAYERS
 *   full-target layers at depth 0.0 under GREATER, Z and colour writes off:
 *   every fragment fails, nothing can be written; docs/port/RENDER_PERF_3.md
 *   "LRZ in list 0's pass"):
 *     REJ_END    the layers at list 2's end in SCENE's open pass (LRZ as
 *                lists 0 to 2 left it; exact)
 *     REJ_OFF    the LRZ-ending empty draw, then the layers there: the
 *                layers' rejection by the depth test alone (exact)
 *     REJ_BZ     the layers just before lists 0-2's first draw whose state
 *                is blended with Z write (the draw after which, by turnip's
 *                and Qualcomm's rules, LRZ is no longer written; exact)
 *     REJ_NOZ    BLEND_NOZ, then the layers at list 2's end (priced)
 *   so REJ_OFF less LRZ_L3 is the layers' price without LRZ, REJ_END less
 *   the baseline with LRZ as the pass left it, and REJ_BZ against REJ_END
 *   whether LRZ grew after the first blended draw with Z write
 *   the motion blur's own pass (MB_*; all priced: the picture changes).  On
 *   the Pixel the motion blur's draw costs 3.5 to 4.5 ms (its "draw not
 *   drawn, its swap kept" row: one pass less, colour DONT_CARE and a store
 *   of 16.7 MB, 5 draws, 4.38 Mpx; the swap itself free) where a probe
 *   draw with one load in a pass of its own cost 0 to 1.4 and the
 *   motion blur's entry with less arithmetic changed nothing.  These rows
 *   draw in the motion blur's pass, after its swap, in place of its draws
 *   (the inside and the four edge rects), one full-target draw each
 *   through adreno_probe.hlsl, t1 the motion blur's source (DISPLAY) and
 *   t2 its snapshot (the target before the sprite, written by the pass
 *   just before):
 *     MB_CONST   a constant colour: the pass and a draw, no read
 *     MB_D1      one load of DISPLAY
 *     MB_D4      four loads of DISPLAY at constant offsets
 *     MB_S1      one load of the snapshot
 *     MB_D1S1    one of each
 *     MB_FULL    the motion blur's arithmetic at constant offsets and
 *                weights: four loads of DISPLAY, the GS bilinear, one load
 *                of the snapshot, the lerp by FIX (no position, no table)
 *     MB_NOLERP  MB_FULL without the lerp: the snapshot not read
 *     MB_FULL_DD MB_FULL with DISPLAY bound as the snapshot too: no second
 *                full-size image
 *   and on the motion blur's own entries:
 *     MB_NO_EDGE its inside alone (the straight-line entry's, by its lean
 *                or table entry), the four edge rects fx_mblur_gather_ps
 *                draws beside it left out (their texels not written)
 *   so MB_CONST against the "not drawn" row is the pass with a minimal
 *   draw, MB_D1 less MB_CONST a read of DISPLAY, MB_D4 less MB_D1 three
 *   more, MB_S1 against MB_D1 the snapshot's read against DISPLAY's (the
 *   image the pass before wrote against last picture's), MB_FULL against
 *   the baseline the entry's position and table reads, MB_FULL less
 *   MB_NOLERP the snapshot and the lerp, MB_FULL less MB_FULL_DD the second
 *   image, the baseline against MB_NO_EDGE the edge draws
 *
 * Sites (one call each): rd_bench.c (switchSet, the restore, the
 * candidates, the marks), rd_replay.c doBlurSpriteDraw
 * (rd__adreno_frame_pipe; rd__adreno_mb_draw before its draws),
 * rd_fx_straight.c (rd__adreno_mb_rest: the edge rects), replayFrame (each
 * list's start: rd__adreno_list, rd__adreno_probe_due and rd__adreno_draw;
 * the walk's end the same) and
 * replayCmd (a state command: rd__adreno_state; before an action:
 * rd__adreno_probe_due and rd__adreno_draw), rd_fx_plan.c's constant form
 * (rd__adreno_clerp_key), rd_pipeline.c (the probe modules' names).  Every
 * hook is one test of the row in force (-1 outside the bench's variants):
 * nothing runs in play, and the probe modules are made at a probe row's
 * first draw.  The rows run only where the host's ROWS names them
 * (bench-run adreno; port/platform/bench_rows.h ico_bench_rows_offer), never
 * on a start after a lost one (ICO_LOSS_ROW), and each logs once a frame
 * when it took effect: `rd: adreno: <row>: <what> (the rc bench's row;
 * replay R; reported once a frame)`. */
#ifndef PORT_RENDER_RD_ADRENO_ROWS_H
#define PORT_RENDER_RD_ADRENO_ROWS_H

#include <stdbool.h>
#include <stdint.h>

#include "../shaders/shader_consts.h" /* IcoDrawCB */
#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct Replay;

enum {
    RD_ADR_FRAME_MB = 0,
    RD_ADR_CLERP_NOBLEND,
    RD_ADR_LRZ_L0,
    RD_ADR_LRZ_L3,
    RD_ADR_BLEND_NOZ,
    RD_ADR_PR_CONST_OWN,
    RD_ADR_PR_POINT_OWN,
    RD_ADR_PR_BIL_OWN,
    RD_ADR_PR_POINT_OWN_NB,
    RD_ADR_PR_POINT_OWN_Z,
    RD_ADR_PR_CONST_OPEN,
    RD_ADR_PR_POINT_OPEN,
    RD_ADR_PR_BIL_OPEN,
    RD_ADR_PR_POINT_OPEN_NB,
    RD_ADR_MB_CONST,
    RD_ADR_MB_D1,
    RD_ADR_MB_D4,
    RD_ADR_MB_S1,
    RD_ADR_MB_D1S1,
    RD_ADR_MB_FULL,
    RD_ADR_MB_NOLERP,
    RD_ADR_MB_FULL_DD,
    RD_ADR_MB_NO_EDGE,
    RD_ADR_REJ_END,
    RD_ADR_REJ_OFF,
    RD_ADR_REJ_BZ,
    RD_ADR_REJ_NOZ,
    RD_ADR_ROWS
};

/* row k's name ("" past them; under 96 bytes: RdBenchVariant.name), whether
   its picture must be the baseline's */
const char *rd__adreno_name(int k);
bool rd__adreno_exact(int k);
/* whether row k is offered on a frame with (or without) the motion blur,
   list 0's actions and list 3's actions; never on a start after a lost one */
bool rd__adreno_offer(int k, bool motionBlur, bool list0, bool list3);
/* a frame's rows planned: each row's line said anew */
void rd__adreno_plan(void);
/* the row in force for the next replays (the bench: its variant, the
   threads idle), -1 none: its switches set or put back */
void rd__adreno_force(int k);
int rd__adreno_forced(void);
/* the probe modules' names by fragment slot (rd_pipeline.c), NULL for
   another slot; their modules destroyed (rd_lamps.c's shutdown) */
const char *rd__adreno_fs_name(int fs);
void rd__adreno_shutdown(void);

/* doBlurSpriteDraw, after the reduction's entry (rd__reduce_spec_pipe set
   *use to key): FRAME_MB in force and the motion blur's sprite on
   fx_sprite_ps's plain key without FXF_FOLD: *own = key on fx_frame_ps,
   *use = own and that pipeline returned (every later entry then passes the
   sprite by); else p */
RhiPipeline rd__adreno_frame_pipe(const IcoDrawCB *cb, uint8_t post, const RdPipeKeyInt *key,
                                  RhiPipeline p, RdPipeKeyInt *own, const RdPipeKeyInt **use);
/* rd_fx_plan.c, the constant form's key k (rd__mblur_pass_key_of) on a
   target w x h: CLERP_NOBLEND in force, its blend off */
void rd__adreno_clerp_key(RdPipeKeyInt *k, uint32_t w, uint32_t h);

/* doBlurSpriteDraw, the motion blur's pass begun for its sprite (cb its
   DrawCB, post the sprite's kind, tc its target, src its source target, NULL
   for an image): an MB_* probe row in force and the sprite the motion blur:
   the probe drawn over tc whole in that pass in place of the sprite's draws,
   true; else false (nothing done) */
bool rd__adreno_mb_draw(struct Replay *r, const IcoDrawCB *cb, uint8_t post, const RdTargetRec *tc,
                        const RdTargetRec *src);
/* rd_fx_straight.c, the rects beside a straight-line entry's inside (n of
   them; mblur: the motion blur's): 0 under MB_NO_EDGE for the motion blur,
   else n */
uint32_t rd__adreno_mb_rest(bool mblur, uint32_t n);

/* where the row in force draws (once a replay): replayCmd before action c
   of list l (LRZ_L0: list 0's first draw), replayFrame at list l's start
   with c NULL (LRZ_L3 at list 3; the open-pass probes at lists 4 to 7, the
   first with SCENE's pass open with its depth), and at the walk's end with
   l -1 and c NULL (the own-pass probes) */
bool rd__adreno_probe_due(int l, const RdCmd *c);
/* the row's draw there (rd_replay.c calls it where rd__adreno_probe_due
   said so) */
void rd__adreno_draw(struct Replay *r, int l);

/* BLEND_NOZ: replayFrame at list l's start with the walk's state st, and
   replayCmd after state command c of list l was applied to st */
void rd__adreno_list(int l, RdStateBlock *st);
void rd__adreno_state(int l, const RdCmd *c, RdStateBlock *st);

/* pure, for the tests: whether a command type is a draw the empty draw
   precedes (a screen draw or a VU draw), and BLEND_NOZ's Z write for a
   state whose blend is abe and whose own Z write is own (RD_ZWRITE_*) */
bool rd__adreno_is_draw(uint8_t type);
uint8_t rd__adreno_noz(uint8_t abe, uint8_t own);

#ifdef __cplusplus
}
#endif

#endif
