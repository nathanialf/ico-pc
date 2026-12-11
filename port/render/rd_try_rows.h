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
 *   RD_TR_V124_VOL_ZFAIL the shadow volumes counted on depth fail, every
 *                    strip whose prisms are all closed (rd_volume_zfail.h:
 *                    the same stencil, exact, so the bench holds it to the
 *                    baseline's picture; behind its self-test); counts the
 *                    strips drawn on depth fail
 *   RD_TR_V124_VOL_ZFAIL_AUTO the same for the strips whose last measured
 *                    failing samples are fewer than their passing ones
 *                    (Vulkan's precise occlusion queries; elsewhere none)
 *   RD_TR_V124_COMP_BOX the shadow composites drawn only over the last
 *                    measured shadow box plus a margin (rd_comp_box.h: the
 *                    count read back one picture or more late; not exact
 *                    where a shadow leaves that box); counts the composites
 *                    cut
 *   RD_TR_V124_ZW_LATE, list 0's pass with every GPU draw bound to a lean
 *   RD_TR_V124_ZW_EARLY entry with a discard that writes depth (the s and a
 *                    forms: the alpha-test split's first pass and the
 *                    one-pass alpha-tested draw) drawn again at once with
 *                    its colour and depth writes off (nothing written: exact,
 *                    the bench holds the picture to the baseline's), LATE by
 *                    the same entry (the depth test after the pixel, as a
 *                    discard keeps it on the Adreno: every fragment the
 *                    repeat rasterises is shaded), EARLY by the entry's early
 *                    twin (rd_vu_early.h: the depth test before the pixel,
 *                    so the repeat shades only the fragments at the depth
 *                    the draw left); LATE less EARLY is the price of shading
 *                    those passes' fragments that fail the depth test, with
 *                    nothing downstream changed (rd_vtx_price.h); counts the
 *                    draws repeated
 *   RD_TR_V124_ZW_NONE list 0's pass with those passes not drawn: the bound
 *                    of their whole cost (later depth-tested work grows:
 *                    their depth is not written); counts the draws left out
 *   RD_TR_V124_B_NONE list 0's pass with the alpha-test splits' second
 *                    passes (the b form: early tested, no depth written) not
 *                    drawn: nothing downstream changes; counts the draws
 *                    left out
 *   RD_TR_V124_VOL_EMPTY the shadow volume strips drawn without their prisms
 *                    that hold no scene point (rd_vol_empty.h: the depth
 *                    measured in an earlier replay of the same frame, a
 *                    prism left out where every face it may draw lies wholly
 *                    in front of that depth or wholly behind; the same
 *                    stencil, exact, so the bench holds it to the baseline's
 *                    picture; behind its self-test); counts the strips cut */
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
    RD_TR_V124_VOL_ZFAIL,      /* rd_volume_zfail.c */
    RD_TR_V124_VOL_ZFAIL_AUTO, /* rd_volume_zfail.c */
    RD_TR_V124_COMP_BOX,       /* rd_comp_box.c */
    RD_TR_V124_ZW_LATE,        /* rd_vtx_price.c */
    RD_TR_V124_ZW_EARLY,       /* rd_vtx_price.c */
    RD_TR_V124_ZW_NONE,        /* rd_vtx_price.c */
    RD_TR_V124_B_NONE,         /* rd_vtx_price.c */
    RD_TR_V124_VOL_EMPTY,      /* rd_vol_empty.c */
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
/* the rows the bench holds to the baseline's picture (exact): FZT_ON,
 * FZT_OFF, VOL_ZFAIL, VOL_ZFAIL_AUTO, ZW_LATE, ZW_EARLY, VOL_EMPTY */
bool rd__tr_exact(int k);

/* rd_vtx_price.c: list 0's passes the rows turn (rd_vtx_price.h
   rd__vtxp_drop_rule's drop): ZW_NONE 1, B_NONE 2, ZW_LATE 3, ZW_EARLY 4, 0
   none (the bench's row or the tests' word; none inside a start-up check) */
int rd__tr_l0_drop(void);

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
