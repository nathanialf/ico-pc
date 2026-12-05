/* rd_sprite_straight.h: the screen sprites the lean sprite entries draw over
 * the whole picture, the softening in the reduction and the present, each
 * by a straight-line entry for the one per-draw case it is drawn with
 * (port/render/rd_sprite_straight.c; port/shaders/sprite_straight.hlsl,
 * blit_straight.hlsl; docs/port/RENDER_PERF_2.md, "Straight-line entries").
 *
 * Why.  On the Pixel 4 XL (Adreno 640, Enhanced, SCENE 3042 x 1440) the
 * forms that won were larger but lost their loops and branches (lesson 7:
 * the glow's reduction at fixed taps, the softening's per-scale entries).
 * The lean sprite entries still choose every arm by a DrawCB word at every
 * texel: sprite_reduce_ps (the reduction above 1x and the softening's
 * composites, 1 to 3 x SCENE a picture: 128 blocks, one loop, 49 conditional
 * branches, 35 of them on a DrawCB word), sprite_comp_ps and
 * sprite_comp_date_ps (the shadow levels and composites, 3 x SCENE: 11 and
 * 13 branches), sprite_flat_ps (the fog's offset, the pause dim: 15),
 * soft_fold_ps (the reduction with the softening folded, 1 x DISPLAY: one
 * loop, 27 branches), blit_ps and blit_tone_ps (the present, 1 x the window:
 * 8 branches and a switch), counted from the pinned DXC's SPIR-V.
 *
 * The cases.  The DrawCB words those draws carry on the committed real-frame
 * fixtures (every fixture's lists walked with the state in force at each
 * draw: tools/fixture_draw_states.py --summary) are one combination a draw
 * kind: the reduction MODULATE with TCC, bilinear, no alpha test, no blend,
 * FBA 0 (81 draws); the softening's composites the same under LERP FIX (the
 * level a per-draw value, read as data); the shadow levels as the reduction;
 * the shadow composites MODULATE with TCC, DATE (DATM 0), ATST GREATER 0,
 * LERP As (234 draws); the untextured full-frame sprites LERP As, LERP FIX
 * or no blend without an alpha test; the present the identity tint.  So one
 * entry a case, the case chosen by the pipeline key (the CPU's gate the
 * DrawCB's words against the case's constants: rd__sstr_case), the general
 * lean entry kept for every other case.  No case but TEX_FADES has a
 * position branch (DF_NEAREST's texel rounding is never in the cases; the
 * fades fold's bars' row split is TEX_FADES's one branch, on the texel's
 * row), so no draw is split; the one data branch kept elsewhere is the
 * shadow composites' discard (DATE and the alpha test as one test: it skips
 * the fragment's write, which no arithmetic can).
 *
 *   RD_SSTR_TEX          sprite_straight_tex_ps (_nodual): the reduction,
 *                        the shadow levels, a composite's alpha pass
 *   RD_SSTR_TEX_FIX      sprite_straight_tex_fix_ps (_nodual): the
 *                        softening's composites (c1 FIX / 128; _nodual the
 *                        colour pass)
 *   RD_SSTR_DATE_GT      sprite_straight_date_gt_ps (_nodual: the alpha pass)
 *   RD_SSTR_DATE_GT_ASF  sprite_straight_date_gt_asf_ps_nodual: the shadow
 *                        composites' colour pass without dual-source blending
 *   RD_SSTR_FLAT         sprite_straight_flat_ps (_nodual): untextured, As
 *   RD_SSTR_FLAT_FIX     sprite_straight_flat_fix_ps (_nodual): LERP FIX
 *   RD_SSTR_FLAT_ASF     sprite_straight_flat_asf_ps_nodual: LERP As's colour
 *                        pass without dual-source blending
 *   RD_SSTR_FOLD_ONE     soft_fold_one_ps: the softening in the reduction,
 *   RD_SSTR_FOLD_TWO     soft_fold_two_ps  one or two composites, MODULATE
 *                        with TCC, the fixed-function rounding, no fades fold
 *   RD_SSTR_BLIT         blit_copy_ps: the present's box blit
 *   RD_SSTR_BLIT_TONE    blit_copy_tone_ps: the same with the colour adjustment
 *   RD_SSTR_TEX_FADES    sprite_straight_tex_fades_ps (_nodual): the reduction
 *                        above 1x with the fades fold (DF_FOLD, one to four
 *                        steps: aux1.x & 7), sprite_reduce_ps's fold
 *                        (sprite.hlsl sprite_fold) with its loop written out,
 *                        each step by a select, and the bars' row split kept
 *                        as there: one branch on the texel's row (the rows
 *                        whose bilinear taps lie on either side of a bar's
 *                        edge, under a bars-only step), the steps once for
 *                        each of its two rows; its own group (a bench row:
 *                        on the Pixel 4 XL's sixteen frames of rc64 the
 *                        reduction carried the fold in fourteen, 2.15 M
 *                        texels each through sprite_reduce_ps, 3,639 SPIR-V
 *                        words and one loop; this entry 2,738 and none)
 *   RD_SSTR_FOLD_ONE_FADES  soft_fold_one_fades_ps, soft_fold_two_fades_ps:
 *   RD_SSTR_FOLD_TWO_FADES  the fold's two cases with the fades fold on
 *                        (DF_FOLD, one to four steps: aux1.x & 7), its steps
 *                        written out, each by a select; on in a release
 *                        and a release candidate (RD_SSTR_FADES_DEFAULT:
 *                        the softening in the reduction is on in both, the
 *                        owner's ruling of 2026-12-02; without them the
 *                        Pixel 4 XL's play kept the fold on soft_fold_ps:
 *                        "fold: 0 of 257, 257 kept (257 its DrawCB not one
 *                        of the built cases)" with "fades fold 2.0" a
 *                        replay, the rc47 log)
 *
 * Where.  The sprite cases: rd_pixel_plan.c rd__fill_draw_cb_extra notes a
 * draw's case (rd__sstr_note, the DrawCB final there); rd_pipeline.c
 * rd__set_pipeline turns a bind the lean entries turned (rd_comp_spec.c,
 * rd_reduce_hw.c, rd_soft_hw.c, rd_flat_hw.c) to the case's entry where every
 * note of the run's commands names the same case (rd__sstr_turn).  The fold:
 * rd_soft_fold.c rd__soft_fold_draw asks rd__sstr_fold_pipe.  The present:
 * rd_present.c blit asks rd__sstr_blit_pipe.  Each the general key with the
 * fragment entry alone changed.
 *
 * Exact.  A start-up self-test makes the modules (nothing of them is on the
 * device before it: lesson 8) and draws, per group, the reference (sprite_ps,
 * soft_fold_ps, blit_ps or blit_tone_ps), the straight-line entries, the
 * reference again over one random destination, at the Pixel 4 XL's
 * 3040 x 1440 and at 2x, and compares every byte (a reference that does not
 * give its own bytes twice is no verdict).  Default on (exact) on every
 * backend whose shader table holds the modules; off for a start after a lost
 * one (ICO_LOSS_ROW).  ICO_RD_SPRITE_STRAIGHT=0|1|sabotage (the tests'
 * switch, no config key): sabotage draws the straight arm's first band with
 * another vertex colour, UV or FIX, so the self-test must refuse. */
#ifndef PORT_RENDER_RD_SPRITE_STRAIGHT_H
#define PORT_RENDER_RD_SPRITE_STRAIGHT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct IcoDrawCB;

#ifndef RD_SPRITE_STRAIGHT_DEFAULT
#define RD_SPRITE_STRAIGHT_DEFAULT 1
#endif
/* the fold's fades cases: on in every build, as the softening in the
   reduction they serve (rd_soft_fold.h); ICO_RD_SPRITE_STRAIGHT=1 asks for
   them too */
#define RD_SSTR_FADES_DEFAULT 1

enum {
    RD_SSTR_TEX = 0,
    RD_SSTR_TEX_FIX,
    RD_SSTR_DATE_GT,
    RD_SSTR_DATE_GT_ASF,
    RD_SSTR_FLAT,
    RD_SSTR_FLAT_FIX,
    RD_SSTR_FLAT_ASF,
    RD_SSTR_FOLD_ONE,
    RD_SSTR_FOLD_TWO,
    RD_SSTR_BLIT,
    RD_SSTR_BLIT_TONE,
    RD_SSTR_FOLD_ONE_FADES, /* after the present's: their slots past the table's block */
    RD_SSTR_FOLD_TWO_FADES,
    RD_SSTR_TEX_FADES, /* a sprite case past the fold's: its slot after the fades block's */
    RD_SSTR_COUNT
};

/* the groups a bench row switches and a --stats line reports, each its own
 * entries: the reduction and the levels (TEX), the softening's composites
 * (TEX_FIX), the shadow composites (DATE_GT, DATE_GT_ASF), the untextured
 * sprites (FLAT, FLAT_FIX, FLAT_ASF), the softening in the reduction
 * (FOLD_ONE, FOLD_TWO), the present (BLIT, BLIT_TONE), the reduction with the
 * fades fold (TEX_FADES) */
enum {
    RD_SSTR_G_TEX = 0,
    RD_SSTR_G_TEX_FIX,
    RD_SSTR_G_SHADOW,
    RD_SSTR_G_FLAT,
    RD_SSTR_G_FOLD,
    RD_SSTR_G_BLIT,
    RD_SSTR_G_TEX_FADES,
    RD_SSTR_G_COUNT
};

/* the self-tests: the sprite cases (TEX .. FLAT_ASF), the fold, the present,
 * the reduction with the fades fold (TEX_FADES: its own, so a refusal of it
 * leaves the other sprite cases on) */
enum { RD_SSTR_T_SPRITE = 0, RD_SSTR_T_FOLD, RD_SSTR_T_BLIT, RD_SSTR_T_FADES, RD_SSTR_T_COUNT };

/* why a draw an entry could take kept the lean entry (the 10 s line, --stats) */
enum {
    RD_SSTR_WHY_NONE = 0, /* drawn by its straight-line entry */
    RD_SSTR_WHY_OFF,  /* ICO_RD_SPRITE_STRAIGHT=0, the default 0, the bench's variant, the ladder */
    RD_SSTR_WHY_TEST, /* its self-test has not passed (or its module is not in the table) */
    RD_SSTR_WHY_CASE, /* the DrawCB not one of the built cases */
    RD_SSTR_WHY_MIXED, /* the run's joined commands of different cases, or no note */
    RD_SSTR_WHY_PIPE,  /* its pipeline not made */
    RD_SSTR_WHY_COUNT
};

const char *rd__sstr_why_text(int why);
/* the entry's module name ("sprite_straight_tex_ps"; the _nodual twin's
 * name adds "_nodual") */
const char *rd__sstr_name(int c);
int rd__sstr_group(int c);
const char *rd__sstr_group_tag(int g);
int rd__sstr_fs(int c);
/* the entry name of a slot of this file, else NULL (rd_pipeline.c keyFsName) */
const char *rd__sstr_fs_name(int fs);
/* a slot of this file whose layout is soft_fold_ps's (t1 .. t3) */
bool rd__sstr_fs_tex3(int fs);

/* ICO_RD_SPRITE_STRAIGHT: -1 unset, 0, 1, 2 sabotage; env NULL reads the
 * environment, else parses env */
int rd__sstr_env(const char *env);

/* The sprite case of a draw, pure: the DrawCB's words (mode[0] the flags,
 * mode[1] TEXA and the texel format, mode[2] the alpha test) and the key's
 * two-pass bits (gs.nodual: 0, 1, or 1 with RD_NODUAL_ONEPASS); -1 none */
int rd__sstr_case(uint32_t nodual, const struct IcoDrawCB *cb);
/* whether case c's module exists for a key of that build (dual-source: the
 * _nodual-only cases none), pure */
bool rd__sstr_built(int c, bool nodual);
/* the fold's case of soft_fold_ps's DrawCB (rd_soft_fold.c compWords and
 * the reduction's g), -1 none, pure */
int rd__sstr_fold_case(const struct IcoDrawCB *cb);
/* the present's case of blit_ps's DrawCB with tone (blit_tone_ps), -1 none */
int rd__sstr_blit_case(const struct IcoDrawCB *cb, bool tone);

/* rd_pixel_plan.c rd__fill_draw_cb_extra: a screen draw's case noted */
void rd__sstr_note(const RdPipeKeyInt *key, const struct IcoDrawCB *cb);
/* rd_pipeline.c rd__set_pipeline: a bind the lean entries turned (turn 1
 * the composites' or levels', 2 the reduction's or the softening's, 3 the
 * untextured), turned again to its case's entry where it holds */
RhiPipeline rd__sstr_turn(RhiPipeline p, const RdPipeKeyInt *k, int turn);
/* rd_soft_fold.c, rd_present.c: the straight-line entry's pipeline and key
 * (*outKey) for the DrawCB about to be drawn by key k, pipe; else pipe and
 * k itself */
RhiPipeline rd__sstr_fold_pipe(const struct IcoDrawCB *cb, const RdPipeKeyInt *k, RhiPipeline pipe,
                               RdPipeKeyInt *outKey);
RhiPipeline rd__sstr_blit_pipe(const struct IcoDrawCB *cb, bool tone, const RdPipeKeyInt *k,
                               RhiPipeline pipe, RdPipeKeyInt *outKey);

/* The reduction's own run.  rd_replay.c doBlurSpriteDraw records the
 * reduction's sprite and flushes its run in the same command, so at its bind
 * the run's opener is the command being replayed (owner == cur + 1).
 * rd__soft_hw_run_holds keeps `ord < cur` because a run flushed by the NEXT
 * command's doScreen is bound after that command's DrawCB was noted (its
 * note's ord is cur and belongs to the next run); for the run opened by the
 * command being replayed no later run's note exists yet, so its own note
 * (ord == cur) is the bind's.  Taken only inside the reduction's window
 * (rd_reduce_hw.c rd__reduce_hw_begin/_end: the reduction's sprite alone in
 * its run), pure: */
bool rd__sstr_own_holds(uint32_t ord, uint32_t owner, uint32_t cur, bool window);
/* ICO_RD_SSTR_OWN_RUN (the tests only): -1 unset (on), 0 off, 1 on, 2
 * sabotage (the own run's draw by sprite_straight_flat_ps: the test must see
 * other bytes); env NULL reads the environment */
int rd__sstr_own_env(const char *env);
/* in force: the bench's force, else the environment's, else on */
bool rd__sstr_own_on(void);
/* the bench's row: 0 off, 1 on, -1 the environment's again; while it is
 * set, each draw it changes adds g_rdPerf.rowReplaced */
void rd__sstr_own_force(int v);
/* the reduction's draws by a straight-line entry through its own run, and
 * those the bench's off row kept on their lean entry */
void rd__sstr_own_counts(uint64_t *taken, uint64_t *keptByRow);

/* the twins of the start-up set's lean, fold and present keys, where on */
uint32_t rd__sstr_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n);

/* case c in force: asked, its module made, its self-test passed */
bool rd__sstr_on(int c);
/* group g in force (any of its entries on) */
bool rd__sstr_group_on(int g);
/* the bench's switch for group g: 0 off, 1 on (behind the self-test), -1 the
 * environment's and the default again */
void rd__sstr_force(int g, int v);

/* rd_lamps.c: init (nothing on the device), the self-tests (the modules made
 * there), the 10 s line, shutdown */
void rd__sstr_init(void);
bool rd__sstr_selftest(void);
void rd__sstr_line(void);
void rd__sstr_shutdown(void);
/* self-test t: 0 not run, 1 passed, 2 failed or not run with a reason */
int rd__sstr_test_state(int t, const char **words);
/* the self-test that holds group g */
int rd__sstr_group_test(int g);

/* group g's run: binds turned, draws seen (a case noted, or the fold's and
 * the present's draws asked), the last reason one kept its lean entry */
void rd__sstr_counts(int g, uint64_t *taken, uint64_t *seen, int *lastWhy);
/* the tool's --stats line of group g: "sprite straight TAG on|off (self-test
 * WORDS): T of S turned[; last kept: WHY]" */
void rd__sstr_text(int g, char *out, size_t size);

#ifdef __cplusplus
}
#endif

#endif
