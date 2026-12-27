/* rd_start_checks.h: the start-up checks' one order, each check's time and
 * SCENE size, and the rule that no unit makes or draws anything outside its
 * turn (rd_start_checks.c; docs/port/RENDER_PERF_2.md "The start-up checks'
 * order").
 *
 * Every start-up check of the renderer is an entry of RdCheckId, in the
 * order they run: the blend's (the window's first), the VU checks
 * (rd_vuprepass_selftest.c), then rd_fog_selftest's (rd_fog_path.c) with the
 * crack fill's, the lamps' list and the rest.  The lists of plain checks
 * (bool f(void)) are run from the table here (rd__checks_run); the checks
 * that take a target or hold state of their file are bracketed where they
 * are called (rd__check_begin, rd__check_end).  A check begun before an
 * earlier entry of the same round is out of order: logged.
 *
 * Each check's own time (the checks it runs inside it apart) and the SCENE
 * size it began at are kept; at the round's end (rd__checks_round_end: the
 * fog's first self-test's end, a new SCENE size's re-runs) two lines say
 * them:
 *   rd: start-up checks: 51 in the fixed order, at SCENE 3040x1440 texels
 *       (every one) | 0 out of order | ...
 *   rd: start-up checks: their times (ms ...): blend 13.9, ... | 4908.0 ms
 *
 * The rule (a release candidate's build, a debug build, or the tests'
 * ICO_RD_CHECKS_WATCH=1), until the first round ends: a shader module made,
 * a pipeline made or asked for, or a draw through a pipeline whose module
 * belongs to a unit (the units' own entries: vu_np_lean_*, vu_native_*,
 * sprite_a1x_*, fx_box9x13_ps, ...) is the unit's own only while one of its
 * checks runs or after its last check ended.  Anything else is a
 * violation: during another unit's check a line at once, naming both
 * ("rd: start-up checks: vu lean drew through a pipeline of
 * vu_np_lean_nd_ps during the native draw's check, before its turn"),
 * outside any check (the renderer's start, the pipeline set) one line at
 * the round's end listing the units and what they made. */
#ifndef RD_START_CHECKS_H
#define RD_START_CHECKS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum RdCheckId {
    /* the window's first (rd_blend_selftest.c) */
    RD_CHECK_BLEND,
    /* rd_vuprepass_selftest.c */
    RD_CHECK_VU_SKIN,
    RD_CHECK_VU_PREPASS,
    RD_CHECK_VU_ZERO,
    RD_CHECK_NODISCARD,
    RD_CHECK_FASTPS,
    RD_CHECK_ONEPASS,
    RD_CHECK_VL_TWOWAY, /* the lean entries' two-way line (a release candidate's) */
    RD_CHECK_NATIVE,
    RD_CHECK_ZFIRST,
    RD_CHECK_VU_LEAN,
    RD_CHECK_VU_PM, /* the premultiplied passes' lean entries (rd_vu_pm.c): vu lean's after */
    /* rd_fog_path.c rd_fog_selftest's first run */
    RD_CHECK_DATE,
    RD_CHECK_FX_LOCAL,
    RD_CHECK_SHADOW,
    RD_CHECK_VOLUME_FS,
    RD_CHECK_COMP_SPEC,
    RD_CHECK_CRACK_SWAP,
    RD_CHECK_CRACK_STRAIGHT, /* inside the crack swap's: the fill's straight-line entries */
    RD_CHECK_FILL11,         /* inside the crack swap's (rd_crack_fill.c) */
    RD_CHECK_LAMPS_AREA,     /* inside it too; the lamps' list inside this one */
    RD_CHECK_BLUR_FOLD4,
    RD_CHECK_PASTE,
    RD_CHECK_REDUCE,
    RD_CHECK_REDUCE_HW,
    RD_CHECK_SOFT_HW,
    RD_CHECK_FLAT_HW,
    RD_CHECK_MBLUR_SPEC,
    RD_CHECK_SOFT_FOLD,
    RD_CHECK_CONST,
    RD_CHECK_MASK,
    RD_CHECK_A1X_HW,
    RD_CHECK_A1X_FORM,
    RD_CHECK_AA0_FIXED,
    RD_CHECK_FX_PLAIN,
    RD_CHECK_FX_BLEND,
    RD_CHECK_FX_BOX,
    RD_CHECK_MBLUR_FORMS,
    RD_CHECK_MBG,
    /* the straight-line entries (rd_fx_straight.c): after the motion blur's
       (fx_mblur_ps) and the blended sprites' (fx_blend_ps, the aura's paste)
       checks, the references they are held to */
    RD_CHECK_FX_STRAIGHT,
    /* the screen sprites', the fold's and the present's straight-line
       entries (rd_sprite_straight.c): after the lean sprite entries' and the
       fold's checks */
    RD_CHECK_SPRITE_STRAIGHT,
    RD_CHECK_REDUCE_FLOAT, /* the reduction's draw in float (rd_reduce_float.c): sprite_ps's after */
    RD_CHECK_GLOW_STRAIGHT, /* the glow's paste, mask and the constant fold (rd_glow_straight.c) */
    RD_CHECK_AA0_ROWS, /* the softening's AA0 in two steps (rd_aa0_rows.c): sprite_a1x_ps's after */
    RD_CHECK_AURA_ROWS, /* the aura's rows at fixed taps (rd_aura_rows.c): fx_aura_rows_ps's after */
    RD_CHECK_MENU_LEAN, /* the pause menu's textured draws (rd_menu_lean.c): sprite_ps's after */
    /* the glow's paste and the motion blur by lean entries (rd_post_lean.c):
       after the straight-line entries they stand in for */
    RD_CHECK_POST_LEAN,
    RD_CHECK_TURN_FOLD,
    RD_CHECK_TURN_ALL,
    RD_CHECK_FOG,         /* the fog's depth path (rd_fog_path.c runSelftest) */
    RD_CHECK_LOCAL_PROBE, /* the local read's timing, the depth path again */
    RD_CHECK_MSAA_SHADOW,
    RD_CHECK_STENCIL_CUT,
    RD_CHECK_SHADOW_TILE,
    RD_CHECK_FOG_EARLY,
    RD_CHECK_MBLUR_PASS,
    RD_CHECK_AURA_MOVE,
    RD_CHECK_MBLUR_LOCAL,
    RD_CHECK_AA0_PAIRS,
    RD_CHECK_AA0_QUADS,
    RD_CHECK_FOG_FILL,
    RD_CHECK_FOG_STRAIGHT,   /* the fog's one case by its own entry (rd_fog_straight.c) */
    RD_CHECK_COUNT_STRAIGHT, /* the shadow count by a fixed window (rd_count_straight.c): the
                                shadow count's and the fog's after */
    RD_CHECK_DEPTH_ALONE,    /* the depth copied without its stencil (rd_depth_alone.c): its own
                                textures, nothing drawn */
    RD_CHECK_MBLUR_AXIS,     /* the motion blur's inside by its table (rd_mblur_axis.c): after
                                fx_mblur_ps's and the straight-line entries' checks */
    RD_CHECK_TAIL_DEPTH,     /* the last step without SCENE's dead depth (rd_tail_depth.c):
                                sprite_ps's screen keys, its own targets */
    RD_CHECK_VU_EARLY,       /* the premultiplied passes' early twins (rd_vu_early.c): their
                                entries' after (rd_vu_pm.c), on SCENE */
    RD_CHECK_GLOW_BAND,      /* the glow's rows over the lamps' rows alone (rd_glow_band.c):
                                the rows pass's entries' after (rd_aura_rows.c), its own
                                textures */
    RD_CHECK_SNAP_TILE,      /* the shadow composites over the live tiles on DATE's snapshot
                                path (rd_snap_tile.c): the shadow tiles' masks, the
                                straight-line entries' after, on SCENE */
    RD_CHECK_AURA_ALPHA,     /* the aura's AURA_WORK into WORK0 at fixed taps (rd_aura_alpha.c):
                                fx_frame_ps's premultiplied add's after (the paste's check), its
                                own textures */
    RD_CHECK_ZERO_CUT,       /* lists 4-6's zero work not drawn (rd_zero_cut.c): on SCENE, the
                                VU entries' checks before it */
    RD_CHECK_SHADOW_RECTS,   /* the shadow count and composites over the volumes' rectangles
                                (rd_shadow_rects.c): the count's and the composites' entries'
                                after, on SCENE; makes nothing of its own */
    RD_CHECK_ONEPASS_SCREEN, /* the one-pass blend's screen draws' and fog's pairs on the device
                                (rd_onepass_check.c): the VU check's verdict, the fog's depth
                                path and every screen entry's check before it, on SCENE */
    RD_CHECK_GLOW_BOX,       /* the glow's WORK2 into WORK0 in two passes (rd_glow_box.c): the
                                rows pass's entries' after (rd_aura_rows.c), its own textures,
                                at SCENE's own size and scale (run again at a new one) */
    RD_CHECK_DATE_AREA,      /* the DATE snapshot's pass over its area (rd_date_area.c): its
                                own textures, date_snap_ps's pipeline */
    RD_CHECK_SHEET_HALF,     /* lists 4-6's sheets at reduced size (rd_sheet_half.c): the
                                composite on its own textures */
    RD_CHECK_AURA_LERP,      /* the aura's moved paste by its own entry (rd_aura_lerp.c): the
                                move's check's after (it runs where that passed), its own
                                textures */
    RD_CHECK_CLEAR_DUE,      /* the clear skip's lazy clear pended at the first touch
                                (rd_clear_due.c): AURA_WORK and WORK0, where asked */
    RD_CHECK_VOLUME_BOUNDS,  /* the shadow volumes' closed groups under the depth bounds
                                (rd_volume_bounds.c): the count on SCENE, its own frame */
    RD_CHECK_VOLUME_PAIRS,   /* the shadow volumes' shared side quads left out
                                (rd_volume_pairs.c): the count on SCENE, its own frame */
    RD_CHECK_GLOW_CLEANUP,   /* the glow's clean-up skipped in a lamps picture
                                (rd_glow_cleanup.c): the paste's inside entries' checks before
                                it, its own textures */
    RD_CHECK_SHEET_ADD,      /* lists 4-6's additive sheets within 2 levels left out
                                (rd_sheet_add_check.c): on SCENE, its own frame */
    RD_CHECK_FOG_ZTEST,      /* the fog's Z test by the depth test (rd_fog_ztest.c): on SCENE,
                                its own frame, after the fog's own entry and the fog inside
                                SCENE's pass */
    RD_CHECK_AURA_BAND,      /* the aura's paste by its band alone where there is no local read
                                (rd_aura_band.c): on SCENE, its own frame; makes nothing of its
                                own */
    RD_CHECK_AURA_LOCAL,     /* the aura's paste on the local read by its own entry
                                (rd_aura_local.c): on SCENE at its own scale, its own frame */
    RD_CHECK_COUNT
} RdCheckId;

/* the check's name in the lines ("native draw") */
const char *rd__check_name(RdCheckId id);

/* the window's name for the check (rd_set_selftest_fn's hook: "the shadow
 * count"), or NULL: none, or a nested check (its outer check's name stands
 * for it).  Every non-NULL one is named in the table's order by the fog's
 * first self-test (rd_fog_path.c rd_fog_selftest), so the tests take the
 * names from here (rd_fog_selftest_test.c) */
const char *rd__check_hook(RdCheckId id);

/* a new renderer (rd_init, before its device and shaders): every round,
 * time and violation forgotten; the rule's watch armed again where the
 * build or ICO_RD_CHECKS_WATCH asks for it */
void rd__checks_init(void);

/* a check's bracket: its time and SCENE size from here; the innermost one
 * open is the one running (nested checks' time is their own) */
void rd__check_begin(RdCheckId id);
void rd__check_end(RdCheckId id);

/* A probe: inside the running check, check id's own run drawn on that
 * check's behalf (the lean entries' two-way line draws the native draw's
 * check twice, its verdict not given).  Until rd__check_probe_end, id's unit
 * is in its turn, and anything another unit makes or draws is counted as
 * during id's check; the running check keeps its time, and id is neither
 * begun nor ended (its own run later stays in the order).  One at a time. */
void rd__check_probe_begin(RdCheckId id);
void rd__check_probe_end(void);

/* the entries first..last of the table that have a function, in order, each
 * bracketed; named first through name (the window's hook, rd_fog_path.c
 * selftestName) where the entry has a hook name and name is not NULL; under
 * the tests' ICO_RD_CHECKS_ONLY=<name>,<name> only the entries it names
 * (the rest skipped and said: rd_start_checks.c checkNamed) */
void rd__checks_run(RdCheckId first, RdCheckId last, void (*name)(const char *));
/* what the running check is judged under: the verdicts in force of the table's checks before it
 * (each one's id and result, in the table's order), and the states beside them (the second-source
 * guard's level, the destination read's form, the scene's samples, the fog's depth path), folded
 * by FNV-1a 64.  A part of the self-tests' record's key (rd_check_record.h) and of the verdicts
 * kept within a run (rd_check_kept.h): a kept verdict is taken only under the same ones.  It
 * depends on what is in force and not on how often a check ran, so a size left and chosen again
 * has the digest it had */
uint64_t rd__checks_digest(void);
/* the same for a verdict that holds at every level of the second-source guard: that a guard is in
 * force is in it, its level is not */
uint64_t rd__checks_digest_any(void);
/* the same two for check i, whichever runs */
uint64_t rd__checks_digest_of(int i, bool any);
/* whether a verdict of check i holds under the second-source guard's level now: one reached at
 * level, any: the guard cannot change it (it still knows a guard from none) */
bool rd__check_holds(int i, bool any, int level);
/* check i's verdict in force: 0 none (one the digest does not hold too: the blend's, the fog's),
 * 1 failed, 2 passed */
int rd__check_verdict(int i);
/* the innermost check open, -1 none */
int rd__check_running(void);
/* whether the running check has drawn nothing the guard's level can change so far: no pass without a
 * depth that blends by the second source (rhi.h RhiStats.dualNoDepthPasses).  Its verdict is the same
 * at every level then: run again it would draw the same passes */
bool rd__check_guard_free(void);
/* the checks up to the one that asks for the guard: never judged by its level */
bool rd__check_guard_free_id(int i);
/* the running check's verdict was kept, or was taken from a kept one (any: one that holds at every
 * level of the guard) */
void rd__check_stored(void);
void rd__check_took(bool any);

/* Whether a target the frame draws into is above 1x on either axis (true
 * where nothing says: no renderer yet).  At 1x the units that draw only
 * above it keep their pipelines out of the start-up set (their *_keys) and
 * their checks wait: rd_start_checks.c kAbove1x */
bool rd__above1x_now(void);

/* a display change's checks (rd_core.c displayPipelines, after the new
 * state's pipelines are made and before a replay draws at it): the ones that
 * waited for a target above 1x and the ones SCENE's new size or sample count, or DISPLAY's size,
 * asks for again (rd_fog_path.c rd__scene_check_due), in the table's order.
 * _due counts them; _run runs them with one count on the display change's
 * progress screen: base the steps it already shows (the pipelines,
 * rd__display_pipelines), then one a check, each named to
 * rd_set_late_check_fn's function before it runs.  The last step is not
 * counted as done: the caller ends the screen (rd__display_progress), after
 * the pipelines the new verdicts ask for.  When the window stops it (the
 * game is closing) the ones that waited stay undecided and the ones of a
 * new size still run: none draws under a verdict of another size.
 * pipelines and pipelinesMs for the line that gives the time by part where
 * some had waited: "start-up checks: the first picture above 1x prepared in
 * ... ms: 35 pipelines ... ms, 30 checks ... ms, 8 of them waited ..." */
typedef struct RdDisplayChecks {
    uint32_t run, kept; /* drawn; or their verdict taken from a kept one.  Neither: a check
                           with nothing to run here (not asked for, not at this size) */
    double ms, longestMs;
    const char *longest; /* the check that took longest (NULL: none) */
} RdDisplayChecks;

uint32_t rd__checks_display_due(void);
/* the check begun runs (no kept result was taken): a display change's is
 * named to the window's crash record now, with why for the change's line
 * (NULL: nothing to say).  Called where a kept result is asked for and there
 * is none (rd_check_kept.c, rd_check_record.c) */
void rd__check_will_run(const char *why);
/* a check bracketed outside the table (the blend's, the fog's, the count's
 * under MSAA) took a kept verdict, or not */
void rd__checks_kept_note(bool kept);
/* whether a display change has check i due (it runs, or takes a kept result) */
bool rd__check_display_due(int i);
/* how long the checks a change has due take if the ones of runs (by RdCheckId)
 * run, in ms: each one's last run here, scaled up by SCENE's texels; 0 with
 * nothing measured */
double rd__checks_expect_ms(const bool *runs);
void rd__checks_display_run(uint32_t base, uint32_t pipelines, double pipelinesMs,
                            RdDisplayChecks *out);
/* how many wait and can run now (0 at 1x) */
uint32_t rd__checks_above1x_waiting(void);
/* whether this check waits: a new SCENE size's run (rd_fog_path.c) leaves it
 * to rd__checks_display_run */
bool rd__check_waits(RdCheckId id);

/* the round's lines (above), once; the first round's end also ends the
 * rule's watch.  Nothing when no check ran since the last */
void rd__checks_round_end(const char *why);

/* Whether a check of another unit than own's is running (the innermost one
 * open): its replays draw through own's picks, which then count nothing and
 * spend none of their "reported once" lines (the third render review's L1:
 * the mblur pass check's replay wrote "mblur axis: ... its self-test has not
 * passed (... reported once ...)" on a start whose axis check then passed,
 * and the 10 s line counted it as a refusal in play).  False in play (no
 * round open: one atomic load) and during own unit's own checks */
bool rd__checks_quiet(RdCheckId own);

/* no check open (between two checks, or outside every round) */
bool rd__checks_idle(void);

/* The window's chance to draw its start-up screen between two self-tests
 * (rd.h rd_set_start_pulse_fn): fn(next) when one is set and no check is
 * open (rd__checks_idle); next the step about to run (NULL: unnamed).
 * Called only from the start's self-test sequences: rd_fog_selftest's
 * names (rd_fog_path.c selftestName) and rd_vuprepass_selftest's steps,
 * never from a replay or a SCENE-size rerun. */
void rd__start_pulse(const char *next);
/* The same inside one of the start's checks whose function ends by running
 * a range of nested checks (the crack fill's swap: the fill's entries and
 * the lamps' area; the lamps' area: the post entries' list): fn(name)
 * before each nested check of rd__checks_run_pulsed, where the outer
 * check's own work is done and none of the range is open.  Never during a
 * SCENE-size rerun (rd_fog_path.c rd__scene_checks_note) nor when no
 * function is set (play). */
void rd__start_pulse_nested(const char *next);
void rd__checks_run_pulsed(RdCheckId first, RdCheckId last);
/* A picture begun while one of the start-up checks is open (rd_replay.c
 * rd__wait_frame, every picture's start): rd.h rd_set_check_progress_fn's
 * fn(RD_CHECK_PROGRESS_PICTURE, the innermost open check's name) when one
 * is set and a check is open; nothing in play (no round open). */
void rd__checks_picture(void);

/* the counters' hooks (rd_gpu_init.c rd__make_shader, rd_pipeline.c
 * keepPipeline and the cache's hit, rd_made_outside.c's RHI hook) */
extern int g_rdChecksOn; /* a round open or the watch armed (an atomic word) */
void rd__checks_note_module_slow(const char *name);
void rd__checks_note_pipeline_slow(uint8_t vs, uint8_t fs, bool made);
void rd__checks_note_rhi_slow(int kind);

static inline void rd__checks_note_module(const char *name)
{
    if (__atomic_load_n(&g_rdChecksOn, __ATOMIC_RELAXED)) {
        rd__checks_note_module_slow(name);
    }
}

/* made: a pipeline made or asked for (keepPipeline); false: a draw through
 * one the cache held */
static inline void rd__checks_note_pipeline(uint8_t vs, uint8_t fs, bool made)
{
    if (__atomic_load_n(&g_rdChecksOn, __ATOMIC_RELAXED)) {
        rd__checks_note_pipeline_slow(vs, fs, made);
    }
}

static inline void rd__checks_note_rhi(int kind)
{
    if (__atomic_load_n(&g_rdChecksOn, __ATOMIC_RELAXED)) {
        rd__checks_note_rhi_slow(kind);
    }
}

/* The tests (rd_start_checks_test.c): the violations counted this run
 * (during another unit's check, outside every check), the checks begun out
 * of order, and the unit a module's name or a pipeline's modules belong to
 * (-1 none: the table's own modules and the general ones) */
void rd__checks_counts(uint32_t *during, uint32_t *outside, uint32_t *outOfOrder);
/* the checks begun since the renderer was made, every round's (the start's,
 * a new SCENE size's): unchanged across a step that ran none again
 * (rd_start_frame_test.c: the game's first frame at the start's size) */
uint32_t rd__checks_begun(void);
int rd__checks_unit_of_module(const char *name);
int rd__checks_unit_of_key(uint8_t vs, uint8_t fs);
/* a unit's name (its first check's) */
const char *rd__checks_unit_name(int unit);

#endif
