/* rd_try_rows.h: the rc bench's experiment rows (port/render/rd_try_rows.c;
 * docs/port/RENDER_PERF_3.md "Experiments priced by rows").
 *
 * Each row is a change the Pixel's bench prices against its frame's
 * baseline; most change the picture (each row's measured difference is in
 * RENDER_PERF_3), so none is on in play: a row is in force only while the
 * bench runs it (rd__tr_force), or under the tests' word ICO_RD_TRY_ROW=k
 * (the row's index, for rd_replay_tool's A/B of the picture; no config
 * key).  Every row's name begins "tryrev:", so ROWS=tryrev runs them
 * (offered first then, rd__tr_first); they are
 * the adreno family alone (run only where ROWS names them).  Each row
 * counts what it changed in g_rdPerf.rowReplaced, so a row that changed
 * nothing on a frame is flagged.
 *
 *   RD_TR_AURA_GS    the aura's work buffer AURA_WORK at the game's own size
 *                    (the GS frame's, 816 x 448 on the phone) instead of
 *                    the scene's, its depth taken down from SCENE's by the
 *                    lamps' depth_down_ps (rd_lamps.c lowresFill); counts
 *                    the draws moved onto it
 *   RD_TR_FADE_FOLD  list 11's fade folded into the reduction where the
 *                    fades fold refuses it for two steps between levels on
 *                    one row (rd_fades_fold.c roundingRefusal): the steps
 *                    applied after the reduction's sample (DIVERGENCES
 *                    VD-27 wider); counts the sprites folded
 *   RD_TR_RES_85,    the whole scene at 0.85 / 0.75 of its size each way
 *   RD_TR_RES_75     (every scene-class target remade at the scale, the
 *                    present's upscale to the window); counts the targets
 *                    remade.  A diagnostic: how the picture's time scales
 *                    with pixels on the device
 *   RD_TR_GLOW_LOWRES the glow's WORK2 one level smaller: the lamps' LOWRES
 *                    (rd_lamps.h; WORK2 at the game's size with its own
 *                    depth taken down from SCENE's) in force; counts WORK2
 *                    remade
 *   RD_TR_FOG_HALF,  the fog's colour and factor drawn at half (a quarter)
 *   RD_TR_FOG_QUARTER of SCENE's size each way into a small target of its
 *                    own where SCENE's pass is ended anyway (the begin of
 *                    the pass that holds the fog), applied in the fog's
 *                    place by try_fog_up_ps with a depth-aware upsample
 *                    (rd_try_fog_half.c); counts the fog draws turned */
#ifndef PORT_RENDER_RD_TRY_ROWS_H
#define PORT_RENDER_RD_TRY_ROWS_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct Replay;
struct DrawSetup;

enum {
    RD_TR_AURA_GS = 0,
    RD_TR_FADE_FOLD,
    RD_TR_RES_85,
    RD_TR_RES_75,
    RD_TR_GLOW_LOWRES,
    RD_TR_FOG_HALF,    /* rd_try_fog_half.c */
    RD_TR_FOG_QUARTER, /* rd_try_fog_half.c */
    RD_TR_ROWS
};

/* row k's name ("" past them) */
const char *rd__tr_name(int k);
/* the row in force (-1 none): the bench's switch; the scale rows remake
   the targets here (the render thread idles while the bench sets a row) */
void rd__tr_force(int k);
/* the row in force: the bench's, else ICO_RD_TRY_ROW's (-1 none) */
int rd__tr_forced(void);
/* whether row k can change frame f: AURA_GS a list 8 command and a scene
   above 1x, FADE_FOLD a list 11 command, the scale rows a scene above 1x */
bool rd__tr_offer(int k, const uint32_t listActions[RD_LIST_COUNT]);
/* the scene scale the scale rows ask (1 none): rd_present.c rd__apply_display */
float rd__tr_scene_factor(void);
/* AURA_GS in force: AURA_WORK not scene-class, with a depth of its own
   (rd_core.c namedTargetDesc, sceneClass) */
bool rd__tr_aura_gs(void);
/* rd_lamps.c rd__lamps_lowres_depth's first step: a draw into AURA_WORK at
   the game's size tests AURA_WORK's own depth, taken down from SCENE's once
   a replay; true when the draw was AURA_WORK's (the lamps' step not needed) */
bool rd__tr_aura_depth(struct Replay *r, struct DrawSetup *ds);
/* rd_fades_fold.c: FADE_FOLD in force (the rounding refusal not made); the
   sprites folded counted */
bool rd__tr_fade_take(uint32_t sprites);
/* rd_bench_run.c: ROWS chooses these rows (ROWS=tryrev), so the bench
   offers them first, before its cap of variants (rd_bench.c) */
void rd__tr_first(bool first);
/* ROWS names any of these rows (any one named offers them first) */
struct IcoBenchRows;
bool rd__tr_rows_named(const struct IcoBenchRows *rows);
bool rd__tr_first_get(void);
/* the --stats line */
int rd__tr_text(char *out, size_t cap);
/* a row in force by the bench (not the tests' word): rowReplaced counted */
bool rd__tr_bench_row(void);

/* rd_try_fog_half.c (RD_TR_FOG_HALF, RD_TR_FOG_QUARTER) */
struct IcoDrawCB;
/* rd_fog_ro.c rd__fog_early_take: the small pass, the fog's depth source ready */
void rd__tr_fog_half_pass(struct Replay *r);
/* rd_fog_straight.c rd__fog_straight_pipe: the fog's draw turned to
   try_fog_up_ps where the small pass ran this replay (pipeline 0: not) */
RhiPipeline rd__tr_fog_up(RdPipeKeyInt *k, struct IcoDrawCB *cb);
/* rd_replay.c doFog: the bind group the draw takes; the draw's words kept */
RhiBindGroup rd__tr_fog_group(struct Replay *r, RhiBindGroup g2, const RdPipeKeyInt *k,
                              const struct IcoDrawCB *cb, const void *v, uint32_t nv,
                              const RdFogSource *src, uint32_t zid);
int rd__tr_fog_text(char *out, size_t cap);
/* rd_replay.c: the fog's table texture (0 none made) */
RhiTexture rd__fog_lut_tex(void);

#ifdef __cplusplus
}
#endif

#endif
