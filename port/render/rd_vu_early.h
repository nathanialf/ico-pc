/* rd_vu_early.h: the premultiplied VU passes that keep a discard drawn with
 * early fragment tests where they write no depth and no stencil
 * (docs/port/RENDER_PERF_2.md, "The premultiplied passes' depth test before
 * their pixels").
 *
 * Why.  Lists 4-6 (the "fog" step of the floor staircase) are still the
 * largest step on three frames of rc58 on the Pixel 4 XL: +14.4 ms on the
 * title's lamps, +17.1 on the boat's effects, +9.6 on the deja vu scene.
 * Their VU draws already take the premultiplied lean entries (rd_vu_pm.h),
 * so what is left is the texels they shade.  A model of the rc47 capture's
 * frames at the GS's resolution (build-host VOL7/py/cover.py: every list 4-6
 * MESH draw projected through its program's matrix, lists 0-2's MESH draws
 * with Z write rasterised with their alpha test for the depth) gives, in
 * targets of 816x448: lamps-429 10.9 covered, 3.3 passing the depth test
 * (GEQUAL, no Z write), 2.3 changing the destination's colour;
 * effects-4228 10.4, 6.5, 2.8; deja-11507 5.6, 3.6, 2.1.  The passes whose
 * texels mostly fail the test are the ones without an exact command: the
 * lamps' "fogs" mesh (code 36 across the screen, 4.0 targets, 0.9 passing),
 * the clouds with vertices behind the eye (2.9 targets on lamps, 0.03
 * passing; 3.0 and none on effects), the rain and clouds of deja (2.6, 0.6).
 * Those passes are the s form (rd_vu_pm.h: no alpha test, the side band's
 * discard kept), whose entries carry a discard, and Qualcomm's guide for
 * Adreno says early Z rejection is disabled where a shader uses discard
 * ("Adreno GPU on Mobile: Best Practices", Early Z rejection): every texel
 * of those draws is shaded before the depth test throws most of it away.
 * The nd form (no discard) declares early fragment tests already.
 *
 * What.  Eighteen entries, the premultiplied lean entries' s, a and b forms
 * built again with ICO_VU_EARLY (vu_prelit.hlsl VU_PS_ATTR:
 * [earlydepthstencil], the SPIR-V EarlyFragmentTests mode; nothing else in
 * the module changes, checked against the pinned DXC's output):
 *   vu_early_pm[fix][_lod]_<s|a|b>_ps          (vu_np_ps's, 12)
 *   vu_early_planes_pm[fix]_lod_<s|a|b>_ps    (vu_ps's, 6)
 * A pass that rd_vu_pm.c has turned to one of those entries takes its early
 * twin (rd_vez_eligible) when its key writes no depth (Z write off) and no
 * stencil (no stencil mode): the alpha plan's one draw without the test
 * (AFAIL FB_ONLY or RGB_ONLY with the Z write off: every list 4-6 pass of
 * the three frames) and the split's b pass.  Never a pass with the Z write
 * on: there the tests before the shader would write the depth of a
 * fragment the shader then discards.
 *
 * The lean entries too (list 0-2's world: rd_vu_lean.h).  On the title's
 * frames list 2's 46 to 47 blended alpha-test splits (LERP As, AFAIL
 * FB_ONLY, the Z write on: the rc47 capture's dumps) cover 5.41 targets of
 * which 2.24 pass the depth test (lamps; 3.53 of 1.38 on the dark title,
 * 2.24 of 1.49 on lamps-volume: WORLD7's rasterisation of lists 0-2), and
 * both passes draw through vu_np_lean_a_ps / vu_np_lean_b_ps (rc58's 10 s
 * line on the title: a 29.5, b 29.5 passes a picture), whose discard keeps
 * the depth test after the pixel.  Six more twins, vu_early_lean_<s|a|b>
 * [_fba]_ps (the lean entries' own defines with ICO_VU_EARLY), taken by the
 * same rule from rd_vu_lean.c rd__vl_pass: the split's second pass (FB_ONLY
 * and RGB_ONLY write no Z), a pass of a draw with the Z write off (RGB_ONLY's
 * both passes, AFAIL KEEP's one, the s form without the test); never the
 * split's first pass (it writes Z) nor ZB_ONLY's second (its colour masked,
 * its Z written).  The nd entries declare early tests already.  A two-pass
 * key keeps its _nodual entry (no early build of those).
 *
 * Exactness.  With no depth and no stencil written, the depth and stencil
 * tests read the same buffer whether they run before the shader or after
 * it, and decide the same; a fragment they fail writes nothing either way
 * (not shaded, or shaded and dropped), a fragment they pass is shaded by
 * the same statements on the same inputs, and its discard (the side band,
 * the alpha test's forms) drops it in both.  The same bytes, on every
 * device.  No query reads the passes' samples.
 *
 * Proven: by the rule above; on the device at the start (rd__vez_selftest,
 * its own start-up check RD_CHECK_VU_EARLY, the last: a frame of its forms
 * across an occluder and under a depth probe, replayed with the early twins
 * and without, byte for byte); on the committed fixtures (rd_vu_early_ab).
 * Its pipelines are made in the background between pictures (the twins'
 * queue): a pass whose twin is not made yet keeps the premultiplied entry.
 * Nothing of it exists on the device until its self-test, which makes its
 * modules.
 *
 * Default: on in a release and a release candidate alike behind its
 * self-test (RD_VU_EARLY_DEFAULT; the owner's ruling for lamps of
 * 2026-12-12, "ship what is proven"); off for a start after a lost one
 * (ICO_LOSS_ROW); off where the premultiplied entries are off; off for the
 * run where a pipeline of it cannot be made.  The rc bench's row: every
 * such pass by its premultiplied entry (the tests after the shader).
 * ICO_RD_VU_EARLY (tests only, no setting): 0 off, 1 on without the
 * self-test, held (the self-test decides, as the default), sabotage (held;
 * the rule does not look at the Z write, so the self-test's split takes the
 * early twin in its first pass, whose discarded fragments keep the depth
 * the test wrote before them: the depth probe after it differs and the
 * check refuses). */
#ifndef PORT_RENDER_RD_VU_EARLY_H
#define PORT_RENDER_RD_VU_EARLY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rhi.h" /* RhiPipeline */

#ifdef __cplusplus
extern "C" {
#endif

#define RD_VU_EARLY_DEFAULT 1 /* on in a release too, behind its start-up self-test */

#define RD_VEZ_ENTRIES 24 /* vu_np_ps's twelve, vu_ps's six, then the lean entries' six */
#define RD_VEZ_NP 12      /* the first planes entry (vu_early_planes_pm_lod_s_ps) */
#define RD_VEZ_LEAN 18    /* the first lean entry's twin (vu_early_lean_s_ps) */

/* a pass's verdict (rd_vez_eligible): an early twin, or why it keeps its
   premultiplied entry */
enum {
    RD_VEZ_ENTRY = 0, /* through the early twin *ez */
    RD_VEZ_ND,        /* the nd form: early fragment tests already, no discard */
    RD_VEZ_ZWRITE,    /* the pass writes depth (Z write on) */
    RD_VEZ_STENCIL,   /* the pass tests or writes the stencil */
    RD_VEZ_UNMADE,    /* its pipeline not made yet (asked for in the background) */
    RD_VEZ_UNTESTED,  /* its twin drew nothing in the start-up self-test */
    RD_VEZ_NODUAL,    /* a lean entry's two-pass key (its _nodual module: no early build) */
    RD_VEZ_OCCLUSION, /* the occlusion measurement armed (its counts take samples in) */
    RD_VEZ_REASONS
};

/* one pass as rd_vu_pm.c or rd_vu_lean.c turned it */
typedef struct RdVezPass {
    int pm;          /* its premultiplied entry (rd_vu_pm.h: 0 .. RD_VPM_ENTRIES - 1) */
    int lean;        /* its lean entry + 1 (rd_vu_lean.h: 2 form + fba, the two-pass roles past
                        RD_VL_ENTRIES); 0: a premultiplied pass (pm) */
    uint8_t nodual;  /* key.gs.nodual (a lean pass's) */
    uint8_t zwrite;  /* key.gs.zwrite (RdZWrite) */
    uint8_t stencil; /* key.gs.stencil (RdStencilMode) */
    bool skipZ;      /* the tests' sabotage: the Z write not looked at */
} RdVezPass;

/* -1: not one of the premultiplied or lean entries; else RD_VEZ_ENTRY with
   *ez (0 .. RD_VEZ_ENTRIES - 1: vu_np_ps's 6 fix + 3 lod + form - 1, vu_ps's
   RD_VEZ_NP + 3 fix + form - 1, the lean entries' RD_VEZ_LEAN + 2 (form - 1)
   + fba) or the first reason that applies: RD_VEZ_ND (an nd form), for a
   lean pass RD_VEZ_NODUAL (a role entry or a two-pass key), then
   RD_VEZ_ZWRITE, RD_VEZ_STENCIL */
int rd_vez_eligible(const RdVezPass *p, int *ez);
/* a reason's words and an entry's module name ("vu_early_pmfix_lod_s_ps") */
const char *rd_vez_reason_name(int why);
const char *rd_vez_entry_name(int ez);
/* the premultiplied entry an early twin stands for (rd_vu_pm.h's index;
   -1 for a lean entry's twin), and the lean entry (rd_vu_lean.h's index; -1
   for a premultiplied one's) */
int rd_vez_pm_of(int ez);
int rd_vez_lean_of(int ez);
/* ICO_RD_VU_EARLY's words: -1 unset, 0, 1, 2 sabotage, 3 held (env NULL
   reads the environment) */
int rd_vez_env(const char *env);

/* ------------------------------------------------ the renderer's part */

struct RdPipeKeyInt;
struct RdFrame;

/* rd__lamps_init after rd__vpm_init: the environment, the loss ladder;
   nothing made */
void rd__vez_init(void);
void rd__vez_shutdown(void);
/* rd_vu_pm.c rd__vpm_pass, a pass just turned to premultiplied entry pm
   (key, pipe its): its early twin's pipeline where the rule takes it and
   that pipeline is made (key and pipe changed), else nothing changes;
   pmSelf: rd_vu_pm.c's own start-up check is drawing (never turned there) */
void rd__vez_pass(struct RdPipeKeyInt *key, RhiPipeline *pipe, int pm, bool pmSelf);
/* rd_vu_pm.c rd__vpm_pass, a pass whose premultiplied entry's pipeline is
   not made yet or that a gathering replay draws (key: that entry's key):
   the early twin's key asked for in the background with it, where the rule
   would take it, so both are made in the same batch (a gathering replay
   never reaches rd__vez_pass); nothing counted, nothing turned */
void rd__vez_ask(const struct RdPipeKeyInt *key, int pm, bool pmSelf);
/* the same two for rd_vu_lean.c rd__vl_pass, a pass just turned to (or
   asking for) lean entry vl (rd_vu_lean.h's index); vlSelf: the lean
   entries' own start-up check is drawing (never turned there) */
void rd__vez_pass_lean(struct RdPipeKeyInt *key, RhiPipeline *pipe, int vl, bool vlSelf);
void rd__vez_ask_lean(const struct RdPipeKeyInt *key, int vl, bool vlSelf);
/* a replay's start (rd_vu_pm.c rd__vpm_replay_begin): under
   ICO_RD_VU_EARLY=1 the pipelines asked for before made now */
void rd__vez_replay_begin(void);
/* the key's fragment entry is one of these, and its module's name (NULL
   else: rd_pipeline.c keyFsName); entry ez's slot (RD_FS_VU_EARLY + ez) */
int rd_vez_slot(int ez);
bool rd__vez_key_is(uint8_t fs);
const char *rd__vez_fs_name(uint8_t fs);
/* rd_pipeline.c: a pipeline of these the background could not make (off
   for the run) */
void rd__vez_fault(const char *what);
/* the start-up self-test (RD_CHECK_VU_EARLY, from the table): false where
   it ran and did not pass */
bool rd__vez_selftest(void);
/* on for the run */
bool rd__vez_on(void);
/* its start-up check's replays are drawing (rd_vu_pm.c and rd_vu_lean.c
   turn their passes then, the native draw's hold aside, and leave them out
   of their counts) */
bool rd__vez_self(void);
/* the self-test's verdict: -1 not run, 0 failed or not run, 1 passed */
int rd__vez_test_state(void);
/* the rc bench's row: 0 the premultiplied entries for every such pass, -1
   back */
void rd__vez_force(int v);
/* f holds a textured VU draw on SCENE whose lean pass writes no depth: an
   alpha-test split under AFAIL FB_ONLY or RGB_ONLY (its second pass), or
   the Z write off (the bench's row is offered for such a frame) */
bool rd__vez_frame_has_lean(const struct RdFrame *f);
/* the 10 s line (window: vu early: ...) and --stats' words */
void rd__vez_line(void);
int rd__vez_stats_text(char *out, size_t cap);

#ifdef __cplusplus
}
#endif

#endif
