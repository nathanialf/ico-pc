/* rd_vu_lean.h: list 0's no-planes passes by lean pixel entries
 * (docs/port/RENDER_PERF_2.md, "The scene's own fragments by lean entries").
 *
 * Why.  On the Pixel 4 XL (dual-source blending, no local read) the native
 * draw takes every world draw of list 0 and draws its passes through
 * vu_np_ps (rd_native.c rd__native_fs); at Enhanced's fractional scale the
 * reference's passes take it too (rd_pixel_plan.c).  vu_np_ps is one
 * program for every DrawCB a VU draw gives it (5,695 SPIR-V words, 201
 * blocks, 75 conditional branches, 4 OpKill, the GS levels', the nearest
 * filter's and TEXA's paths with their 5 samples and 3 fetches), and its
 * discards keep every pass's depth test late, the one-pass draws' too
 * (the discard-free twins and the fast build exist only for vu_ps_nodual,
 * on a device without dual-source blending: rd_nodiscard.h, rd_fastps.h).
 * The committed fixtures' list 0 world draws (8,549 mesh, skinned and grid
 * draws over 82 frames) are all textured, MODULATE with TCC, an RGBA32
 * texel, both filters linear, no GS levels, no TEXA per texel, no DATE;
 * they differ only by the alpha test (on, the AFAIL split, in 99.2 %:
 * the fixtures' alpha_ramp texture; the alpha plan takes most of the
 * game's to one pass without it), the blend (LERP As in 14.2 %) and FBA.
 *
 * What.  Eight lean entries of vu_np_ps (common.hlsli ICO_VU_LEAN), one
 * module a state combination, each compiled alone with the other forms'
 * code absent (a form never a run-time arm of another's module: the
 * softening's lean entry read 6 to 7 ms slower on the phone once a second
 * form rode in it as an arm, the arm off), each with its *_nodual twin for a
 * device without dual-source blending.  Every entry holds the set's words
 * as constants (textured, MODULATE with TCC, an RGBA32 texel, no GS levels,
 * nearest, DATE, clip plane or Full pixel crop, no PABE, FIX factor or
 * premultiplied form) and FBA off or on (the _fba entries); by the alpha
 * test's form:
 *   vu_np_lean_nd_ps  no alpha test, no discard at all, early fragment tests
 *                     declared: a pass none of whose discards can fire;
 *   vu_np_lean_s_ps   no alpha test, the side band's discard kept;
 *   vu_np_lean_a_ps   ATST GREATER, the fragments that pass kept (the AFAIL
 *                     split's first pass, or AFAIL KEEP);
 *   vu_np_lean_b_ps   ATST GREATER, the failing ones kept (its second).
 * AREF, the fused kick's mark (an interpolated input) and the two-pass
 * blend's words (the _nodual twins) stay run-time reads.  SPIR-V (DXC with
 * the build's flags; words, instructions, blocks, conditional branches,
 * OpKill): vu_np_ps 5695, 1145, 201, 75, 4; the nd entry 732, 59, 5, 1, 0;
 * s 1508, 163, 17, 6, 1; a and b 1534, 171, 19, 7, 2 (the _fba ones 57 to
 * 61 words more, the _nodual twins 52 to 74 more).
 * A pass takes one (rd_vl_eligible) only when its DrawCB holds exactly the
 * entry's constants: every value the entry reads is then the DrawCB's own,
 * so it writes what vu_np_ps writes, pixel for pixel (vu_np_ps's
 * statements on the same values, the branches it never takes absent;
 * AFAIL KEEP's split word 0 discards as the split's 1, gs_alpha_discard).
 * The nd entry in addition needs the side band's flag 0 at every pixel: a
 * native draw of an exact command (rd_replay_vu.c vuDraw's vu_rec.w bit 2:
 * every corner at its GS position, w 1, so a clipper adds no corner whose
 * flag is not a number), whose vertex shaders output the flag 0 at every
 * corner (vu_native.hlsl, vu_native_lit.hlsl, vu_native_skin.hlsl,
 * vu_native_grid.hlsl); every other pass without the alpha test takes the
 * s entry.  With no discard and no depth output the tests' place changes
 * no byte; the declaration lets the GPU test (and write) the depth before
 * shading.
 *
 * Proven three ways: by construction (above); on the device at the start
 * (rd__vl_selftest: a frame of list 0's forms replayed with the entries
 * and without, byte for byte); on the committed fixtures by the A/B test
 * (rd_vu_lean_ab).  Its pipelines are made in the background between
 * pictures (the twins' queue, rd_pipeline.c rd__pipeline_twin): a pass whose
 * lean pipeline is not made yet draws through vu_np_ps, never waits.
 *
 * Isolation from the other start-up checks (the rule: no other path draws
 * in a path's start-up check).  Held, nothing of it exists on the device:
 * its modules are made in its own self-test, which runs after the native
 * draw's check and the depth-first split's (rd_vuprepass_selftest.c), with
 * the native draw's verdict given; and rd__vl_pass turns no pass while any
 * other start-up check draws (an attempt's self-test, the VU pre-pass's,
 * the native draw's own word), whatever this unit's state.  Its self-test
 * draws its frame three times per arm, without the entries, with them,
 * without again: a frame that does not give its own bytes twice is no
 * verdict on the entries ("not tested").  rd_vu_lean_order holds the
 * native draw's verdict unchanged with this unit asked and counts the
 * passes it turned during the other checks (0; the mutant =leak more).
 *
 * The ways back (each logged; none written to the settings):
 *   - the start-up self-test (after the native draw's own check): off for
 *     the run where it fails; an entry whose pair drew nothing is not used
 *     in play ("module not tested");
 *   - the loss ladder (ICO_LOSS_ROW): off for this start;
 *   - a lean pipeline the background could not make: off for the run;
 *   - the rc bench's rows: vu_np_ps for every pass, or the nd entries' passes
 *     by the s entries (late depth).
 *
 * The two-pass roles (a device without dual-source blending, and the rc
 * bench's rows without it on a device that has it).  There vu_np_ps_nodual
 * draws every pass of list 0 by the role words of its DrawCB, read at run
 * time (DF_NODUAL_FACTOR: the colour pass, also the one-pass blend's carry;
 * DF_NODUAL_ALPHA_PASS: the alpha pass; neither: a single pass).  The lean
 * entries' two-pass builds hold the role as a constant, one module a role
 * (common.hlsli ICO_VU_LEAN_ROLE, vu_common.hlsli vu_lean_role_out,
 * straight-line: the fused kick's 1.0 a select):
 *   vu_np_lean_<form>[_fba]_ps_nodual      the single pass (the base slots'
 *                                          two-pass modules);
 *   vu_np_lean_<form>_col_ps_nodual        the colour pass and the one-pass
 *                                          carry (the factor As/128 in c0.a;
 *                                          FBA is never read there, so one
 *                                          module a form: the carry's
 *                                          arithmetic is the colour pass's,
 *                                          only the pipeline's alpha factor
 *                                          differs, rd_onepass.h);
 *   vu_np_lean_<form>[_fba]_alp_ps_nodual  the alpha pass, taken only where
 *                                          the key's mask has no R, G or B
 *                                          (its RGB is not computed).
 * A pass takes the role entry its DrawCB's role words name (rd_vl_eligible;
 * a key whose role words do not fit its mask, or C1_DST, keeps
 * vu_np_ps_nodual), and only where that module is made and tested: on a
 * device without the feature all twenty are made, not the eight
 * (makeModules), and tested by the self-test's own replays, which draw two
 * passes there (or the one-pass blend's carry, where it is on: the colour
 * role's module in one pass); the unit's start asks there for vu_np_ps in
 * either build (rd__vu_np_made: the device makes vu_np_ps_nodual alone,
 * and the start before this release asked for the dual-source build, so the
 * unit was off on every such device); on a device with it none is made in play, and in a release
 * candidate (or under the tests' ICO_RD_VU_LEAN_NODUAL=1) the self-test
 * draws its frame once more under the two-pass blend (g_rd.noDual set as the rows set it), the
 * twenty against vu_np_ps_nodual byte for byte, for the bench's rows alone
 * (rd_nodual_bench.h): a two-pass pass whose module is not made or not
 * tested keeps vu_np_ps_nodual ("its two-pass entry not made").  So nothing
 * changes for a pass drawn with dual-source blending.
 *
 * The tests' switch (docs/port/TESTING.md; no setting): ICO_RD_VU_LEAN=0
 * off, =1 on without the self-test (the replay tool runs none), its
 * pipelines made at the next replay's start; =held the build's default
 * (held until the self-test, which the replay tool runs under
 * --game-selftests); =leak the tests' mutant (held, but its entries taken
 * during the other start-up checks, which the order test must catch);
 * =sabotage held, and the CPU's rule does
 * not look at DECAL (the self-test's DECAL case then draws through the
 * lean entry, which reads MODULATE, and must refuse). */
#ifndef PORT_RENDER_RD_VU_LEAN_H
#define PORT_RENDER_RD_VU_LEAN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rhi.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifndef RD_VU_LEAN_DEFAULT
#define RD_VU_LEAN_DEFAULT 1
#endif

/* the entries: RD_FS_VU_LEAN_ND + RD_VL_E_* (2 form + fba) */
enum { RD_VL_FORM_ND = 0, RD_VL_FORM_S, RD_VL_FORM_A, RD_VL_FORM_B, RD_VL_FORMS };

#define RD_VL_ENTRIES 8
/* the two-pass role entries past the eight (RD_FS_VU_LEAN_ND + entry): the
   colour pass's, one a form (RD_VL_COL + form), the alpha pass's, one a form
   and FBA (RD_VL_ALP + 2 form + fba); RD_VL_ALL every entry */
#define RD_VL_COL 8
#define RD_VL_ALP 12
#define RD_VL_ALL 20

/* a pass's verdict (rd_vl_eligible): an entry, or why it keeps vu_np_ps */
enum {
    RD_VL_ENTRY = 0, /* through the entry *entry */
    RD_VL_TEXTURE,   /* untextured, DECAL or TCC off */
    RD_VL_TEXEL,     /* not an RGBA32 texel (TEXA) */
    RD_VL_LEVELS,    /* GS levels, the GS levels' grid or the nearest filter */
    RD_VL_DATE,      /* DATE */
    RD_VL_PLANE,     /* a clip plane */
    RD_VL_CROP,      /* a Full pixel crop */
    RD_VL_BLEND,     /* PABE, the FIX factor or a premultiplied form */
    RD_VL_TEST,      /* an alpha test other than GREATER */
    RD_VL_UNMADE,    /* its pipeline not made yet (asked for in the background) */
    RD_VL_UNTESTED,  /* its entry drew nothing in the start-up self-test */
    RD_VL_OFF_ND,    /* the nd entry off (the rc bench's row): the s entry */
    RD_VL_ROLE,      /* two-pass role words its entries do not hold (the alpha pass under
                        a mask with RGB, both roles, C1_DST) */
    RD_VL_NODUAL,    /* its two-pass entry not made or not tested here (a device with
                        dual-source blending outside its self-test's arm) */
    RD_VL_OFF_ROLE,  /* the two-pass role entries off (the rc bench's row) */
    RD_VL_REASONS
};

/* ------------------------------------------------ the pure part (tests) */

/* a pass at its draw: its key's words and its DrawCB */
typedef struct RdVlPass {
    uint8_t fs;     /* the key's fragment entry (RdFsId) */
    uint8_t nodual; /* key.gs.nodual */
    uint8_t dst;    /* key.dst (RhiDstRead) */
    uint8_t mask;   /* key.gs.colorMask (the alpha pass's entry: A alone) */
    uint32_t mode[4];
    float scaleZ;   /* DrawCB scale[2] */
    bool exact;     /* a native draw of an exact command (vu_rec.w bit 2) */
    bool skipDecal; /* the tests' sabotage: the texture function not looked at */
} RdVlPass;

/* -1: not a pass the entries exist for (not vu_np_ps's plain or _nodual
   build: another entry, a destination read, a discard-free twin's or the
   fast build's key); else RD_VL_ENTRY with *entry (0 .. RD_VL_ENTRIES - 1,
   2 form + fba; a two-pass pass with a role word: RD_VL_COL + form or
   RD_VL_ALP + 2 form + fba) or the first reason that applies, in the enum's
   order (RD_VL_ROLE after the test's) */
int rd_vl_eligible(const RdVlPass *p, int *entry);
/* a reason's words ("texture", "texel", ...) and an entry's name
   ("vu_np_lean_a_fba_ps", "vu_np_lean_nd_col_ps": the module's, _nodual
   added for a two-pass key) */
const char *rd_vl_reason_name(int why);
const char *rd_vl_entry_name(int entry);
/* ICO_RD_VU_LEAN's words: -1 unset, 0, 1, 2 sabotage, 3 held, 4 leak (env
   NULL reads the environment) */
int rd_vl_env(const char *env);

/* ------------------------------------------------ the renderer's part */

struct RdPipeKeyInt;
struct RdTargetRec;
struct IcoDrawCB;

/* rd__lamps_init after rd__gpu_init: the environment, the loss ladder, the
   modules made where asked */
void rd__vl_init(void);
void rd__vl_shutdown(void);
/* on for the run, or its self-test drawing (the twins' queue runs) */
bool rd__vl_on(void);
/* rd_replay_vu.c vuDraw, a pass at its draw (its DrawCB filled; exact: a
   native draw of an exact command; tris the draw's triangles): the pass
   takes its lean entry's pipeline where it may and that pipeline is made
   (key and pipe changed), else nothing changes; under the rc bench's list 0
   price rows the pass then takes its price entry and cb its word
   (rd_l0_price.h) */
void rd__vl_pass(struct RdPipeKeyInt *key, RhiPipeline *pipe, struct IcoDrawCB *cb, bool exact,
                 uint32_t tris);
/* a replay's start: under ICO_RD_VU_LEAN=1 the pipelines asked for in the
   replays before made now */
void rd__vl_replay_begin(void);
/* rd_pipeline.c: a lean pipeline the background could not make (off for
   the run) */
void rd__vl_fault(const char *what);
/* the same for a pipeline of a key with gs.nodual (nodual true) or not: on
   a device with dual-source blending a two-pass one turns the two-pass
   entries off for the run alone (the bench's rows), never the dual-source
   ones */
void rd__vl_fault_of(bool nodual, const char *what);
/* the rc bench's rows without dual-source blending in force (their two-pass
   pipelines made at each replay's start, waited for) */
void rd__vl_bench_nodual(bool on);
/* the key's fragment entry is a lean one */
bool rd__vl_key_is_lean(uint8_t fs);
/* the start-up self-test (after the native draw's own check) on SCENE t,
   and its skip */
void rd__vl_selftest(struct RdTargetRec *t);
void rd__vl_selftest_skip(const char *why);
/* before the native draw's own start-up check: that check drawn twice without
   its verdict, without and with this unit's modules made, one line naming
   both (a release candidate, or the tests' ICO_RD_VU_LEAN_TWOWAY=1) */
void rd__vl_twoway(struct RdTargetRec *t);
/* the rc bench's rows: 0 vu_np_ps for every pass, 2 the nd entries' passes
   by the s entries, -1 back to the run's state */
void rd__vl_force(int v);
/* the rc bench's rows without dual-source blending: true keeps every
   two-pass pass on vu_np_ps_nodual (the role entries' row), false back */
void rd__vl_force_nodual_off(bool off);
/* whether two-pass passes may take the entries now (their modules made and
   tested here): the row without them is offered only then */
bool rd__vl_nodual_can(void);
/* whether the rows may be offered: on for the run, an a entry tested (nd:
   an nd and an s entry too) */
bool rd__vl_bench_can(bool nd);
/* the 10 s line ("window: vu lean: ..."), the block's counts back to 0 */
void rd__vl_line(void);
/* rd_replay_tool --stats ("vu lean: ..."): the run's counts */
int rd__vl_stats_text(char *out, size_t cap);
/* the run's counts: passes through each entry, kept by reason */
void rd__vl_counts(uint64_t entries[RD_VL_ALL], uint64_t kept[RD_VL_REASONS]);

#ifdef __cplusplus
}
#endif

#endif
