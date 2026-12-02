/* rd_zfirst.h: an alpha-test split drawn by depth first (port/render/rd_zfirst.c;
 * docs/port/RENDER_PERF_2.md, "The alpha-test split by depth first").
 *
 * Why.  Every VU draw of list 0 is drawn under TEST GREATER 0x60 AFAIL
 * FB_ONLY with the Z write (the game's state for its world).  Where the
 * alpha plan (rd_alpha_plan.c) cannot prove the draw's As range on one side
 * of the reference, rd_pipeline.c rd__plan_screen_draw_ex draws it as two
 * passes, each with the discard:
 *   P1  the passing pixels: the depth test, the Z write, the colour
 *   P2  the failing pixels: the depth test, the colour, no Z write
 * P1 discards and writes Z, so a GPU tests its depth late and shades every
 * fragment the triangle covers, hidden or not.
 *
 * What.  The same draw as three passes:
 *   A   P1 with its colour masked: the passing pixels' depth alone (the
 *       same entry, the same discard and Z write)
 *   B   P1 without the alpha test and without the Z write: every pixel's
 *       colour where the depth test passes against the depth A left, no
 *       discard (so the depth can be tested before the pixel is shaded)
 *   C   P2 as it is: the failing pixels
 * Exact (the same bytes as P1 then P2), for a draw with no blending and
 * ZTST GEQUAL or ALWAYS, colour masks the same in P1 and P2 (FB_ONLY):
 *   - A writes the same depth as P1 at every pixel (the same fragments,
 *     tests and writes in the same order), Zf, and nothing else.
 *   - GEQUAL: a passing fragment of P1 is the last to write a pixel exactly
 *     when it is the last passing fragment at Zf (every passing fragment is
 *     at Zf or behind; one at Zf passes against every running Z, and after
 *     the last one at Zf no fragment passes).  B tests against Zf: of the
 *     passing fragments only those at Zf pass, in the same order, so the
 *     last one writes.  B also writes the failing fragments at Zf or nearer;
 *     C, after B as P2 after P1, writes them again with the same test
 *     against the same Zf, in the same order, so where one passes C's last
 *     write is the pixel's in both, and where none does B wrote none.
 *   - ALWAYS: P1's last writer is the draw's last passing fragment, P2's
 *     the last failing one; B writes every fragment, C the failing ones
 *     again: the same.
 *   - B's key is P2's (P1's with the Z write off); A's is P1's with the
 *     colour mask 0 (a pipeline of its own).
 * Not taken (counted by why): a blended split (B would blend the failing
 * fragments twice), masks that differ (RGB_ONLY, ZB_ONLY), another depth
 * test (GREATER: a tie at Zf keeps P1's first writer; never set by the
 * game, rd_state.h), a destination read, the exact blend's modes, the GS
 * state as shader data, DATE.  A and B need their depths the same at every
 * pixel (the same vertex entry and inputs, rasterised twice): the start-up
 * self-test draws it on the device and compares the bytes.
 *
 * The count (every device, the form on or off): each VU draw's plan says
 * whether it is an alpha-test split and why it is one (the draw's As range
 * not known, 0..255; or known and on both sides of the reference), and
 * whether the form takes it.  10 s: `window: alpha splits: ...`;
 * rd_replay_tool --stats: `stats: alpha splits ...`.
 *
 * Defaults: off in play everywhere (its worth is not measured); in a
 * release candidate (ICO_RC_TOOLS) its self-test runs at start-up and the
 * rc bench prices it by an exact row with the picture check (rd_bench.c);
 * off and not tested for a start after a lost one (ICO_LOSS_ROW).
 * ICO_RD_ZFIRST=0|1|sabotage (the tests' word, no config key): 1 tests it
 * and draws it in play where its self-test passed; sabotage leaves C out
 * (the failing pixels not drawn) in the self-test's arm and in play, so the
 * self-test must refuse it.
 *
 * Without dual-source blending: the form takes only splits without
 * blending, which are one pass each there too (rd__expand_no_dual splits a
 * blended pass alone), so the same three passes; B has no alpha test, so
 * the discard-free twins (rd_nodiscard.h) may take it where their other
 * conditions hold.
 *
 * The alpha plan's own row: the rc bench also prices the alpha plan off
 * (rd__zf_bench_alpha_plan: g_rd.profile.alphaPlan false for the variant),
 * so the phone measures what its proofs save and, by the row's draw count,
 * how many draws they take.  Priced: the plan's own passes are the bytes
 * the full split writes, but the native draw's forms read the same As range
 * and some of them are held to a gate, not to the bytes. */
#ifndef PORT_RENDER_RD_ZFIRST_H
#define PORT_RENDER_RD_ZFIRST_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

/* a plan's verdict (rd_zf_verdict): not a split, a split the form takes,
   or why not */
enum {
    RD_ZF_V_NONE = 0, /* not an alpha-test split of two passes */
    RD_ZF_V_TAKES,    /* a split the form draws in three */
    RD_ZF_V_BLEND,    /* blended (or a destination's blend wanted) */
    RD_ZF_V_AFAIL,    /* the failing pass's colour mask not the passing one's (RGB_ONLY,
                         ZB_ONLY) */
    RD_ZF_V_ZTEST,    /* not ZTST GEQUAL or ALWAYS with the Z write on the passing pass */
    RD_ZF_V_PATH,     /* a destination read, the exact blend's modes, the GS state as shader
                         data, DATE, AA1, or keys that differ beyond the Z write */
    RD_ZF_V_COUNT
};

/* the As class of a split (why the alpha plan left it two passes) */
enum {
    RD_ZF_AS_UNKNOWN = 0, /* the range not known: 0..255 */
    RD_ZF_AS_BOTH,        /* known, and on both sides of the reference */
    RD_ZF_AS_COUNT
};

/* ------------------------------------------------ the pure part (tests) */

/* The verdict on a plan of n passes (after the alpha plan, before the VU
   keys and the expansions); pathOk: the renderer draws it by the ordinary
   pipelines (no exact blend mode, no GS state as shader data, no DATE
   through the stencil bit for this draw) */
int rd_zf_verdict(const RdDrawPass *pl, int n, bool pathOk);
/* The split pl[0..1] (verdict RD_ZF_V_TAKES) as A, B, C into pl[0..2]; the
   count (3; 2 under sabotage: C left out) */
int rd_zf_expand(RdDrawPass *pl, bool sabotage);
/* the As class of a range (lo..hi of the alpha plan) */
int rd_zf_as_class(uint8_t lo, uint8_t hi);
/* a verdict's words ("takes", "blended", "RGB or Z only on failing", ...) */
const char *rd_zf_verdict_name(int v);

/* ------------------------------------------------ the renderer's part */

/* ICO_RD_ZFIRST: -1 unset, 0, 1, 2 sabotage */
int rd__zf_env(void);
/* tested at start-up (ICO_RD_ZFIRST=1|sabotage, a release candidate), not
   after a lost start; logged once */
bool rd__zf_asked(void);
/* drawn now: the self-test's on arm, the bench's variant, or
   ICO_RD_ZFIRST=1|sabotage with the self-test passed */
bool rd__zf_on(void);
/* the bench (rd_bench.c): 0 off, 1 on (behind the self-test), -1 back */
void rd__zf_force(int v);
/* -1 not run, 0 failed (or not run here), 1 passed; words its line's */
int rd__zf_test_state(const char **words);

/* rd_cmd_skip.c rd__cmdskip_plan_compute, after the alpha plan: the
   verdict noted (rd__zf_last) and, where the form is on and takes it, the
   split as three passes; the new count.  pl holds 3 */
int rd__zf_plan(const RdStateBlock *s, RdAlphaRange as, bool dateStencil, RdDrawPass *pl, int n);
/* the last plan's note (verdict | As class << 4 | taken << 7), and set
   (a kept plan's, rd_cmd_skip.c) */
uint8_t rd__zf_last(void);
void rd__zf_set_last(uint8_t note);
/* the cmd skip key's bit: the form on */
bool rd__zf_key_on(void);
/* rd_replay_vu.c vuDraw, after its plan: the draw counted by the last
   plan's note */
void rd__zf_note_draw(void);

/* rd_vuprepass_selftest.c, after the native draw's check: the self-test on
   SCENE t (its line, then the state line); skip: not run (its words) */
void rd__zf_selftest(RdTargetRec *t);
void rd__zf_selftest_skip(const char *why);

/* the 10 s line (rd_lamps.c rd_lamps_line): `window: alpha splits: ...`,
   nothing when no split was drawn in the block */
void rd__zf_line(void);
/* rd_replay_tool --stats: the run's counts; the words' length */
int rd__zf_stats_text(char *out, size_t cap);

/* the rc bench's alpha plan row: 1 the plan off for the variant, -1 back */
void rd__zf_bench_alpha_plan(int v);

#ifdef __cplusplus
}
#endif

#endif
