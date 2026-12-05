/* rd_reduce_rows.h: the rc bench's reduction rows (docs/port/ANDROID_DIAGNOSTICS_BENCH.md
 * "The reduction's per-pixel work").
 *
 * On the Pixel 4 XL the reduction's sprite (SCENE into DISPLAY at one texel a
 * pixel, 4.38 M pixels) costs several times the present's plain copy over the
 * same pixels, and the cost followed the per-pixel work when the passes were
 * folded away.  Each row replaces only the reduction's draw (the sprite inside
 * rd_present_scene.c's nearest window, drawn by a straight-line entry:
 * rd_sprite_straight.c's TEX or TEX_FADES case on a dual-source key) by
 * another body (port/shaders/reduce_rows.hlsl), so the rows' differences split
 * the cost by suspect:
 *   RD_RDR_COPY       the present's plain copy: one Sample at the interpolated
 *                     uv, no tint, no fold, one output, no blend, every channel
 *                     written (priced: the floor)
 *   RD_RDR_COPY_STATE the plain copy in the reduction's pipeline state: its
 *                     blend, dual source and write mask (priced: the state)
 *   RD_RDR_LOAD       RD_RDR_COPY_STATE with the texel read by Load at the
 *                     pixel plus the whole offset (priced: the dependent read)
 *   RD_RDR_FLOAT      RD_RDR_LOAD with the tint and the fades fold in float
 *                     (reduce_float.hlsli): the candidate, exact by its
 *                     arithmetic (the bench's picture check holds it)
 *   RD_RDR_NO_LOOP    today's entry with the fold's steps compiled out: the
 *                     fades draw by sprite_straight_tex_ps, the tint alone in
 *                     uint (priced: the loop; a draw without the fold is
 *                     today's)
 * The offset goes in the reduction's DrawCB param.xy (no sprite entry reads
 * param) while RD_RDR_LOAD or RD_RDR_FLOAT is in force.  The modules are made
 * at their first use.  Each row's line, once a row: "reduction rows: <row>:
 * the reduction's draw by <module> (replay N; reported once a row)", or why it
 * kept today's entry. */
#ifndef PORT_RENDER_RD_REDUCE_ROWS_H
#define PORT_RENDER_RD_REDUCE_ROWS_H

#include <stdbool.h>
#include <stdint.h>

#include "../shaders/shader_consts.h" /* IcoDrawCB */
#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

/* RD_RDR_SCISSOR, RD_RDR_CONST_UV and RD_RDR_CONST split the draw's cost
 * further (each against RD_RDR_COPY_STATE or today's entry):
 *   RD_RDR_SCISSOR    today's entry under a one-pixel scissor (set at the
 *                     bind, rd__reduce_rows_bound): its pass begun and ended,
 *                     SCENE bound and made readable as today
 *   RD_RDR_CONST_UV   RD_RDR_COPY_STATE with every pixel sampling one
 *                     constant SCENE texel: no spread of the reads
 *   RD_RDR_CONST      RD_RDR_COPY_STATE's outputs with no texture read: a
 *                     constant colour, the fill and DISPLAY's store alone
 * Every row turns the present fold off for its replays (rd_bench.c): with
 * the fold on the reduction's draw is not made. */
enum {
    RD_RDR_COPY = 0,
    RD_RDR_COPY_STATE,
    RD_RDR_LOAD,
    RD_RDR_FLOAT,
    RD_RDR_NO_LOOP,
    RD_RDR_SCISSOR,
    RD_RDR_CONST_UV,
    RD_RDR_CONST,
    RD_RDR_ROWS
};

/* row k's bench name, and whether its picture must be the baseline's */
const char *rd__reduce_rows_name(int k);
bool rd__reduce_rows_exact(int k);
/* the rows offered: a device with dual-source blending and the reduction's
   straight-line entries' self-test passed */
bool rd__reduce_rows_offer(void);
/* row k in force (the bench, its threads idle), -1 none */
void rd__reduce_rows_force(int k);
int rd__reduce_rows_forced(void);

/* rd_pixel_plan.c rd__fill_draw_cb_extra, before rd__sstr_note: inside the
   nearest window a lean sprite key's DrawCB is the reduction's: noted for
   the bind, its offset written where the row reads it */
void rd__reduce_rows_cb(const RdPipeKeyInt *key, IcoDrawCB *cb);
/* rd_sprite_straight.c rd__sstr_turn: the straight-line entry's pipeline tp
   (key t, case c) of the lean key k: the row's pipeline where the bind is
   the noted reduction's, else tp */
RhiPipeline rd__reduce_rows_turn(RhiPipeline tp, const RdPipeKeyInt *k, const RdPipeKeyInt *t,
                                 int c);

/* rd_pipeline.c rd__set_pipeline, after the bind: where RD_RDR_SCISSOR took
   this bind, the one-pixel scissor (the run's draw follows; the next run or
   draw sets its own) */
void rd__reduce_rows_bound(RhiCommandList cl);

/* the slot's module name, NULL for another slot (rd_pipeline.c keyFsName) */
const char *rd__reduce_rows_fs_name(int fs);
/* the modules destroyed (rd_lamps.c's shutdown) */
void rd__reduce_rows_shutdown(void);

#ifdef __cplusplus
}
#endif

#endif
