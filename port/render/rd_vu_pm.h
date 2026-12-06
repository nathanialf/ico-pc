/* rd_vu_pm.h: vu_np_ps's premultiplied passes by lean pixel entries
 * (docs/port/RENDER_PERF_2.md, "The premultiplied VU draws by lean entries").
 *
 * Why.  On the Pixel 4 XL the floor staircase's "fog" step (lists 4-6) is
 * small in the rooms and large on three frames of the rc47 capture: the
 * title's lamps (+28.2 ms in rc47-frames1's floor rows), the boat's effects
 * (stage 42, +25.4) and the deja vu scene (stage 40, +14.5).  Their lists 4-6
 * hold the fog, its offset sprite (both by straight-line entries already)
 * and 28, 36 and 39 VU draws on SCENE (FOG5's dumpscan.py over the dumps):
 * the lamps' light volumes and the effects' sheets, textured, MODULATE TCC,
 * blended by the GS's additive or subtractive modes (Cs FIX + Cd, Cd - Cs
 * FIX, Cs As + Cd), ATE GREATER AFAIL FB_ONLY with the Z write off (the
 * alpha plan's one draw without the test), 25 of the lamps' 28 on a texture
 * with the GS's own levels (TEX1 MMIN 5, MXL 2).  The lean entries of list 0
 * (rd_vu_lean.h) refuse every one of them ("blend": DF_PREMUL, DF_FIX_FACTOR;
 * "levels": DF_GS_LOD), so each pass draws through vu_np_ps (5,695 SPIR-V
 * words, 201 blocks, 75 conditional branches; rc47's 10 s line "kept on
 * vu_np_ps ... levels 12061, blend 9691" over the title's replays).  The
 * coordinator's rc48 rows: a full-target draw through a minimal entry costs
 * 0 to 1.4 ms, through fx_frame_ps +51: the module is the cost.
 *
 * What.  Sixteen entries, the lean entries' build (common.hlsli ICO_VU_LEAN)
 * with the premultiplied words held too: ICO_VU_LEAN_PM 1 (DF_PREMUL, the
 * factor As: modes 5 and 6) or 2 (DF_PREMUL and DF_FIX_FACTOR, the factor
 * FIX: modes 0 and 1), ICO_VU_LEAN_LOD 0 or 1 (DF_GS_LOD: the level from
 * TEX1's fields, nearest and the GS's grid held clear), by the alpha test's
 * form as the lean entries have it (nd: no test, no discard, early fragment
 * tests, a native draw of an exact command; s: no test; a and b: GREATER's
 * split), FBA off:
 *   vu_np_pm_<form>_ps, vu_np_pm_lod_<form>_ps, vu_np_pmfix_<form>_ps,
 *   vu_np_pmfix_lod_<form>_ps
 * (entry 8 fix + 4 lod + form).  FIX (DrawCB blend.y) and TEX1's fields
 * (blend.w) stay run-time reads, as vu_np_ps reads them.  SPIR-V (the pinned
 * DXC, the build's flags; FOG5/spv): pmfix_s 1,583 words, 17 blocks, 6
 * conditional branches; pmfix_nd 807, 5, 1; pmfix_lod_s 1,948, 34, 12 (the
 * level's MMIN and LCM arms on DrawCB words); against vu_np_ps 5,695, 201, 75.
 * A pass takes one (rd_vpm_eligible) only when its DrawCB holds exactly the
 * entry's constants, so every value the entry reads is the DrawCB's own and
 * it writes what vu_np_ps writes (vu_np_ps's statements on the same values,
 * the branches it never takes absent).
 *
 * Where.  The passes rd_vu_lean.c leaves on vu_np_ps with dual-source
 * blending (rd_replay_vu.c vuDraw calls rd__vpm_pass after rd__vl_pass).
 *
 * Without dual-source blending (the issue 179 reporter's Mali-G52).  An
 * additive or subtractive pass is one pass there already (rd_pipeline.c
 * rd__expand_no_dual splits only the LERP and Cd*FIX + Cs paths): its key
 * has gs.nodual and its DrawCB no pass bit, drawn by vu_np_ps_nodual (or
 * vu_ps_nodual) under the same fixed-function blend (ONE + ONE, or the
 * reverse subtract) as the dual-source device.  Each entry has a _nodual
 * build (ICO_NO_DUAL, vu_common.hlsli: vu_dual_out_f's premultiplied c0,
 * the dual-source build's c0 without its unread c1), made into
 * g_rd.fsNoDual[slot] on such a device alone (rd_pipeline.c pipelineDesc
 * takes it for a key with gs.nodual): the same one pass, the same blend
 * state, no destination read.  The self-test then runs on the device's own
 * passes (the _nodual builds against vu_np_ps_nodual).  On a device with
 * dual-source blending a two-pass key (the forced two-pass blend, the rc
 * bench's rows) keeps vu_np_ps_nodual ("two-pass": the _nodual builds are
 * not made there), and a key with a pass bit is refused everywhere (none
 * of these forms is split).
 *
 * The planes kept.  A pass of the reference's (not the native draw's) on a
 * texture with GS levels keeps the attribute planes at a fractional scale
 * too (rd_pixel_plan.c: the level by Q), so it draws through vu_ps, the
 * planes' general module (6,223 SPIR-V words, 209 blocks, 77 conditional
 * branches): on the title's lamps two of the lamps' code 32 meshes whose
 * region proof fails (about 0.4 targets of GS pixels), one on
 * lamps-volume.  Six more entries are vu_ps's lean build with the same
 * words held (no ICO_VU_NO_PLANES): vu_pm[fix]_lod_<s|a|b>_ps (entry 16 +
 * 3 fix + form - 1; no nd form: the reference's passes are never a native
 * draw's), vu_pmfix_lod_s_ps 2,353 words, 38 blocks, 13 conditional
 * branches.  A vu_ps pass without GS levels (a whole scale's, where every
 * reference pass keeps its planes) has no entry ("planes without GS
 * levels").  The self-test's reference arm draws all six (cells 4 to 7 and
 * the bands, on vu_ps there).
 *
 * Proven: by construction (above); on the device at the start
 * (rd__vpm_selftest, its own start-up check RD_CHECK_VU_PM after the lean
 * entries': a frame of its forms replayed with the entries and without,
 * byte for byte, by the native draw and by the reference's passes); on the
 * committed fixtures (rd_vu_pm_ab).  Its pipelines are made in the
 * background between pictures (the twins' queue): a pass whose pipeline is
 * not made yet draws through vu_np_ps.  Held, nothing of it exists on the
 * device until its self-test, which makes its modules.
 *
 * FBA.  The boat scene's sea (stage 42, list 2: five prelit meshes over
 * most of the picture, about 0.5 targets of pixels in two split pairs on
 * the Pixel 4 XL) is Cs As + Cd with FBA on (the stored alpha's MSB set),
 * no GS levels, ATE GREATER AFAIL FB_ONLY with the Z write on (the split's
 * two passes).  The entries above hold FBA clear, so every such pass was
 * kept on vu_np_ps ("blend or FBA": the phone's stage 42 blocks, 3.5 to 5.3
 * passes a picture; the lean entries' "levels" there were all the lod
 * entries' passes, not these).  Four more entries are the As factor's build
 * with ICO_VU_LEAN_FBA 1, by the alpha test's form:
 *   vu_np_pm_fba_<nd|s|a|b>_ps  (entry RD_VPM_FBA + form)
 * SPIR-V (the pinned DXC, the build's flags): nd 828 words, s 1,604, a and
 * b 1,626, no loop; vu_np_ps 5,695.  vu_dual_out_f's FBA statement (the
 * alpha's MSB set on the integer) is the only change from the pm entries,
 * the premultiplied c0's arithmetic as it is.  FBA with the FIX factor, the
 * GS levels or the planes kept is not drawn by the committed frames and
 * keeps vu_np_ps ("blend or FBA").  The early twins (rd_vu_early.h) have
 * none of these.  The self-test draws them in cells and a band of their own
 * (below); the rc bench's row "the additive and subtractive VU passes with
 * FBA (the boat scene's sea) by vu_np_ps (not their lean entries
 * vu_np_pm_fba_*_ps)" keeps them on vu_np_ps, apart from the other row.
 *
 * Default: on in a release and a release candidate (RD_VU_PM_DEFAULT) behind
 * its self-test; off for a start after a lost one (ICO_LOSS_ROW); off for the run where a
 * pipeline of it cannot be made.  The rc bench's row: every such pass by
 * vu_np_ps.  ICO_RD_VU_PM (tests only, no setting): 0 off, 1 on without the
 * self-test (its pipelines made at the next replay's start), held (the
 * self-test decides, as a release candidate), sabotage (held; the rule does
 * not look at DECAL, so the self-test's DECAL cell draws through an entry
 * that reads MODULATE and the pictures differ). */
#ifndef PORT_RENDER_RD_VU_PM_H
#define PORT_RENDER_RD_VU_PM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_vu_lean.h" /* RdVlPass */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef RD_VU_PM_DEFAULT
#define RD_VU_PM_DEFAULT 1 /* on in a release too (behind its start-up self-test) */
#endif

#define RD_VPM_ENTRIES 26 /* the sixteen vu_np_ps entries, vu_ps's six, the four with FBA */
#define RD_VPM_NP 16      /* the first planes entry (vu_pm_lod_s_ps) */
#define RD_VPM_FBA 22     /* the first entry with FBA (vu_np_pm_fba_nd_ps) */

/* a pass's verdict (rd_vpm_eligible): an entry, or why it keeps vu_np_ps */
enum {
    RD_VPM_ENTRY = 0, /* through the entry *entry */
    RD_VPM_PLAIN,     /* not a premultiplied form (the lean entries' or none) */
    RD_VPM_NODUAL,    /* a two-pass key whose _nodual builds are not made, or a pass bit */
    RD_VPM_TEXTURE,   /* untextured, DECAL or TCC off */
    RD_VPM_TEXEL,     /* not an RGBA32 texel (TEXA) */
    RD_VPM_LEVELS,    /* the nearest filter or the GS levels' grid */
    RD_VPM_DATE,      /* DATE */
    RD_VPM_PLANE,     /* a clip plane */
    RD_VPM_CROP,      /* a Full pixel crop */
    RD_VPM_BLEND,     /* PABE, or FBA with the FIX factor, the GS levels or the planes */
    RD_VPM_TEST,      /* an alpha test other than GREATER */
    RD_VPM_UNMADE,    /* its pipeline not made yet (asked for in the background) */
    RD_VPM_UNTESTED,  /* its entry drew nothing in the start-up self-test */
    RD_VPM_FLAT,      /* vu_ps (the planes kept) without GS levels: no entry */
    RD_VPM_REASONS
};

/* -1: not a pass the entries exist for (not vu_np_ps's or vu_ps's plain
   build, a destination read, a discard-free twin's or the fast build's
   key); else RD_VPM_ENTRY with *entry (0 .. RD_VPM_NP - 1: 8 fix + 4 lod +
   form, form RD_VL_FORM_*; vu_ps's: RD_VPM_NP + 3 fix + form - 1; the As
   factor with FBA: RD_VPM_FBA + form) or the
   first reason that applies, in the enum's order.
   p->skipDecal: the tests' sabotage, DECAL not looked at */
int rd_vpm_eligible(const RdVlPass *p, int *entry);
/* a reason's words and an entry's module name ("vu_np_pmfix_lod_s_ps") */
const char *rd_vpm_reason_name(int why);
const char *rd_vpm_entry_name(int entry);
/* ICO_RD_VU_PM's words: -1 unset, 0, 1, 2 sabotage, 3 held (env NULL reads
   the environment) */
int rd_vpm_env(const char *env);

/* ------------------------------------------------ the renderer's part */

struct RdPipeKeyInt;
struct RdTargetRec;
struct IcoDrawCB;
struct RdFrame;

/* rd__lamps_init after rd__vl_init: the environment, the loss ladder;
   nothing made */
void rd__vpm_init(void);
void rd__vpm_shutdown(void);
/* rd_replay_vu.c vuDraw after rd__vl_pass: a vu_np_ps pass whose DrawCB is
   one of the entries' takes its pipeline where it may and that pipeline is
   made (key and pipe changed), else nothing changes */
void rd__vpm_pass(struct RdPipeKeyInt *key, RhiPipeline *pipe, const struct IcoDrawCB *cb,
                  bool exact);
/* a replay's start: under ICO_RD_VU_PM=1 the pipelines asked for before
   made now */
void rd__vpm_replay_begin(void);
/* the key's fragment entry is one of these, and its module's name (NULL
   else: rd_pipeline.c keyFsName); entry e's slot (RD_FS_VU_PM + e, vu_ps's
   from RD_FS_VU_PM_PLANES, the FBA ones from RD_FS_VU_PM_FBA) */
int rd_vpm_slot(int entry);
bool rd__vpm_key_is_pm(uint8_t fs);
const char *rd__vpm_fs_name(uint8_t fs);
/* rd_pipeline.c: a pipeline of these the background could not make (off
   for the run) */
void rd__vpm_fault(const char *what);
/* the start-up self-test on SCENE t (RD_CHECK_VU_PM, after the lean
   entries'), and its skip */
void rd__vpm_selftest(struct RdTargetRec *t);
void rd__vpm_selftest_skip(const char *why);
/* on for the run */
bool rd__vpm_on(void);
/* the self-test's verdict: -1 not run, 0 failed or not run, 1 passed */
int rd__vpm_test_state(void);
/* the rc bench's row: 0 vu_np_ps for every such pass but the FBA entries',
   -1 back */
void rd__vpm_force(int v);
/* the rc bench's other row: 0 vu_np_ps for every FBA entry's pass, -1
   back */
void rd__vpm_force_fba(int v);
/* an FBA entry passed the self-test (that row is offered only then) */
bool rd__vpm_fba_can(void);
/* f holds a VU draw on SCENE with FBA and Cs As + Cd or Cd - Cs As */
bool rd__vpm_frame_has_fba(const struct RdFrame *f);
/* f holds a VU draw on SCENE with an additive or subtractive blend (the
   bench's row is offered only for such a frame) */
bool rd__vpm_frame_has(const struct RdFrame *f);
/* the 10 s line (window: vu pm: ...) and --stats' words */
void rd__vpm_line(void);
int rd__vpm_stats_text(char *out, size_t cap);

#ifdef __cplusplus
}
#endif

#endif
