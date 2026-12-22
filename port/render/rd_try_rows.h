/* rd_try_rows.h: the rc bench's experiment rows (port/render/rd_try_rows.c;
 * docs/port/RENDER_PERF_3.md "Experiments priced by rows").
 *
 * Each row is a change the Pixel's bench prices against its frame's
 * baseline; most change the picture (each row's measured difference is in
 * RENDER_PERF_3), so none is on in play: a row is in force only while the
 * bench runs it (rd__tr_force), or under the tests' word ICO_RD_TRY_ROW=k
 * (the row's index, for rd_replay_tool's A/B of the picture; no config
 * key).  Every row's name begins "tryrev:" (this release's "v124:", below),
 * so ROWS=tryrev (ROWS=v124) runs them (offered first then, rd__tr_first);
 * they are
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
 *                    (rd_try_fog_half.c); counts the fog draws turned
 *
 * This release's pricing rows (family name "v124": every name begins
 * "v124:", so ROWS=v124 runs them, offered first then; the adreno family's
 * rule, run only where ROWS names them; docs/port/ANDROID_DIAGNOSTICS_BENCH.md
 * "This release's pricing rows"):
 *   RD_TR_V124_VOL_HALF the shadow volumes' stencil draws under a scissor
 *                    of half the draw's own scissor each way, centred in
 *                    it (a quarter of its area): every vertex and draw
 *                    kept, three quarters of the fill left out; beside the
 *                    cost split's one-pixel row, how the volumes' cost
 *                    scales with the area they fill (information only: a
 *                    smaller shadow stencil is a resolution change); counts
 *                    the volume draws scissored
 *   RD_TR_V124_PASTE_CRACK the glow's paste (the bench's class PASTE: SCENE
 *                    reading WORK3 or WORK3_HELD) and the crack fill not
 *                    drawn together: the bench knocks the paste's commands
 *                    out and the row turns the crack fill off as the
 *                    crack fill's own row does (rd__crack_fill_set_enabled);
 *                    the glow's light plan pinned to the baseline's, as the
 *                    cost split's glow rows (rd__tr_glow_pin); counts each
 *                    replay drawn under it
 *   RD_TR_V124_TINT  the fog's flat tint not drawn: ZFog.c's fogOffsetA
 *                    sprite, the untextured full-frame sprite of list 4
 *                    after the fog's table sprite (rd_replay.c doScreen,
 *                    rd__tr_tint_skip); counts the sprites left out
 *   RD_TR_V124_L0_ONE, list 0's (list 3's) pass, SCENE's first (second) pass
 *   RD_TR_V124_L3_ONE of the replay as the vertex price rows count them
 *                    (rd_vtx_price.h), with its first GPU draw kept under
 *                    a one-pixel scissor and the rest not drawn: the pass's
 *                    clear or load and its store where the driver cannot
 *                    skip a pass with a draw (rd__vtxp_one); counts the
 *                    draws turned
 *   RD_TR_V124_FZT_ON, the fog's Z test by the depth test on (off): its
 *   RD_TR_V124_FZT_OFF unit's switch (rd_fog_ztest.h rd__fog_zt_force),
 *                    offered where its self-test passed; exact both ways,
 *                    so the bench holds each to the baseline's picture;
 *                    counts the fogs drawn by it (on) or kept from it (off)
 *
 * The next release's pricing rows (family name "v125": every name begins
 * "v125:", so ROWS=v125 runs them, offered first then; the adreno family's
 * rule, run only where ROWS names them; docs/port/ANDROID_DIAGNOSTICS_BENCH.md
 * "This release's pricing rows").  Bounds: none changes a default.
 *   RD_TR_V125_LISTS12 lists 1 and 2 not drawn: the bench's list knock-out
 *                    (RdBenchVariant.lists, pinned: the commands passed over
 *                    at the walk, every plan the baseline's); offered where
 *                    list 1 or 2 has an action; counts nothing of its own
 *                    (the bench's removed count says what it left out)
 *   RD_TR_V125_L2_SECOND list 2's blended second passes not drawn: every
 *                    VU draw of list 2 planned without its alpha-test
 *                    split's second pass where that pass blends (split 2,
 *                    the failing pixels' pass, its key's blend on:
 *                    rd_replay_vu.c vuPlan); offered where list 2 has a VU
 *                    command under the alpha test with blending on (the
 *                    bench's frame walk, rd__tr_plan); counts the passes
 *                    left out
 *   RD_TR_V125_L2_LARGEST list 2's largest blended draw not drawn: the one
 *                    mesh command of list 2 with blending on whose screen
 *                    box is the largest share of its target (the bench's
 *                    list 0 large-draw measure, rd_bench.c benchAreaOf: the
 *                    mesh's bounding box through the command's matrix, no
 *                    readback), the most vertices where no such command's
 *                    box can be measured (a clip mode without the region
 *                    or scissor test); chosen per picture by rd__tr_plan,
 *                    left out at rd_replay_vu.c doVuDraw (the vertex
 *                    pre-pass still records it); offered where list 2 has
 *                    one; counts the commands left out
 *   RD_TR_V125_FPS_PLAIN, the Frame rate counter drawn over the bench's
 *   RD_TR_V125_FPS_OUTLINE picture plain, or with the menus' outline
 *                    (port/ui/ui_fps.h): the bench's top layer draws it
 *                    while one is in force (port/platform/window_bench.c);
 *                    offered where a drawer registered (the phone's bench,
 *                    not rd_replay_tool's); the two beside the baseline,
 *                    and their difference, price the outline; counts the
 *                    counters drawn
 *   RD_TR_V125_FLAT_REFUSED the untextured screen draws (the fog's offset
 *                    sprite, the pause menu's dim, the fades) by their own
 *                    entry sprite_flat_ps where its start-up self-test
 *                    refused it by its bytes (rd_flat_hw.h: on the Adreno
 *                    640's OpenGL ES the test's reference draw by sprite_ps
 *                    blends apart, the entry's own draw is the GS's
 *                    arithmetic); offered where list 4 or 11 has an action
 *                    and that self-test ran and failed (never where it
 *                    passed, did not run, or the unit is off); an exact
 *                    row, so the bench's picture check holds the game's
 *                    own draws by the entry against the baseline's by
 *                    sprite_ps, and its time is the entry's price there;
 *                    counts the draws taken by the entry.  It changes no
 *                    default: the unit stays refused outside the row */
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
    RD_TR_V124_VOL_HALF,
    RD_TR_V124_PASTE_CRACK,
    RD_TR_V124_TINT,
    RD_TR_V124_L0_ONE,
    RD_TR_V124_L3_ONE,
    RD_TR_V124_FZT_ON,
    RD_TR_V124_FZT_OFF,
    RD_TR_V125_LISTS12,
    RD_TR_V125_L2_SECOND,
    RD_TR_V125_L2_LARGEST,
    RD_TR_V125_FPS_PLAIN,
    RD_TR_V125_FPS_OUTLINE,
    RD_TR_V125_FLAT_REFUSED,
    /* the back end's second-source guard's levels (rd_flat_hw.h, rhi.h
       rhi_guard_dual_no_depth), each against the level the flat self-test
       left in force: offered where that level is not 0 (a device with the
       fault) and is not the row's.  GUARD_OFF is a bound, priced: the
       picture differs on a device with the fault.  GUARD_1 to GUARD_4 are
       exact: a remedy that does not hold in play is flagged by the bench's
       picture check */
    RD_TR_V125_GUARD_OFF,
    RD_TR_V125_GUARD_1,
    RD_TR_V125_GUARD_2,
    RD_TR_V125_GUARD_3,
    RD_TR_V125_GUARD_4,
    RD_TR_ROWS
};

/* row k's name ("" past them) */
const char *rd__tr_name(int k);
/* the second-source guard's rows: a replay's count (RdPerfRecord
 * rowReplaced) of the passes without a depth drawn by the second source
 * since the replay before under the row (RhiStats.dualNoDepthPasses), the
 * passes the row's level decides; called once a replay (rd__submit_frame) */
void rd__tr_guard_note(void);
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
bool rd__tr_first_get(void);
/* the --stats line */
int rd__tr_text(char *out, size_t cap);
/* a row in force by the bench (not the tests' word): rowReplaced counted */
bool rd__tr_bench_row(void);

/* rd_replay.c doShadowStripIn after the draw's own scissor sc is set:
   true when VOL_HALF is in force, sc made the half-size rectangle centred in
   it (the caller sets it); the draw counted */
bool rd__tr_volumes_half(RhiRect *sc);
/* rd_cost_split.c rd__cost_split_glow_pin: PASTE_CRACK in force (the glow's
   light plan kept from the baseline's replay) */
bool rd__tr_glow_pin(void);
/* the half-size rectangle centred in sc (pure: the tests) */
RhiRect rd__tr_half_rect(RhiRect sc);
/* rd_replay.c doScreen: TINT in force and c the fog's flat tint (list 4,
   the fog's effect, an untextured full-frame sprite): true, the sprite
   counted and not drawn */
bool rd__tr_tint_skip(struct Replay *r, const RdCmd *c);
/* the tint's test (pure: the tests): list l, the effect post (RD_PERF_POST_*),
   texturing on, c's primitive and space */
bool rd__tr_is_tint(int l, int post, bool textured, const RdCmd *c);
/* the rows the bench holds to the baseline's picture (exact): FZT_ON, FZT_OFF,
   FLAT_REFUSED */
bool rd__tr_exact(int k);

/* The next release's rows (v125) */
/* the bench's measure of a mesh command's screen box over its target's GS
   area under st (rd_bench.c, the list 0 large draws'), -1 where it cannot
   be measured: handed in by the bench, since no source a release links may
   call rd_bench.c (tools/check_rc_text.py) */
typedef double (*RdTrAreaFn)(const RdFrame *f, const RdCmd *c, const RdStateBlock *st);
/* rd_bench.c rd_bench_candidates, before the offers: frame f's list 2 walked
   for L2_SECOND's offer and L2_LARGEST's command (kept until the next);
   areaFn NULL: no box measured (the most vertices chosen) */
void rd__tr_plan(const RdFrame *f, RdTrAreaFn areaFn);
/* L2_LARGEST's choice on the last frame planned: its index in list 2, -1
   none; *area its box's share of the target (-1 not measured), *verts the
   mesh's vertices (the tests) */
int rd__tr_l2_pick(double *area, uint32_t *verts);
/* rd_replay_vu.c vuPlan: L2_SECOND in force and the walk in list 2: the
   blended second passes of dp's n taken out; the count left (dp compacted) */
int rd__tr_l2_passes(RdDrawPass *dp, int n);
/* rd_replay_vu.c vuDraw, after its plan: the passes the last rd__tr_l2_passes
   took out counted as the row's */
void rd__tr_l2_count(void);
/* rd_replay_vu.c doVuDraw: L2_LARGEST in force and c the chosen command of
   list 2: true, counted and not drawn */
bool rd__tr_l2_skip(const RdCmd *c);
/* the passes rd__tr_l2_passes takes out (pure: the tests): split 2 with its
   key's blend on; and dp's n with those taken out, the rest in their order
   (the count left) */
bool rd__tr_l2_second(const RdDrawPass *p);
int rd__tr_l2_drop(RdDrawPass *dp, int n);
/* the frame rate counter's row in force by the bench: 1 FPS_OUTLINE, 0
   FPS_PLAIN, -1 neither */
int rd__tr_fps_row(void);
/* port/platform/window_bench.c: a drawer of the counter registered for the
   run (on) and gone (off); the rows are offered only with one */
void rd__tr_fps_drawer(bool on);
/* the drawer: a counter drawn under its row (counted as the row's) */
void rd__tr_fps_note(void);

/* rd_flat_hw.c: FLAT_REFUSED in force (the bench's row, or the tests' word) */
bool rd__tr_flat_refused(void);
/* rd_flat_hw.c rd__flat_hw_turn: n draws taken by sprite_flat_ps under the
   row (counted as the row's, said once) */
void rd__tr_flat_note(uint32_t n);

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
