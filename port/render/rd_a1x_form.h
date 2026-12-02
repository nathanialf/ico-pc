/* rd_a1x_form.h: the softening's SCENE into AA0 by one entry a form of the
 * area box (port/render/rd_a1x_form.c; port/shaders/sprite.hlsl
 * ICO_A1X_FORM; docs/port/RENDER_PERF_2.md, "One entry a form").
 *
 * Why.  sprite_a1x_ps (rd_a1x_hw.h) held the loads, the pairs, the quads and
 * the fixed taps as run-time arms of one module: 7132 SPIR-V words with the
 * loads and pairs alone, 10972 with the quads, 21844 with the fixed taps,
 * the same module in every draw whether an arm ran or not.  On the Pixel 4
 * XL the 10972-word module drew the step slower than the general sprite_ps
 * (rc bench rows), where the 7132-word one drew it faster: a draw's cost
 * there follows the module it is drawn through, not only the path taken.
 *
 * What.  Each form its own entry, the others' code absent: sprite_a1x_loads_ps,
 * sprite_a1x_pairs_ps, sprite_a1x_quads_ps (the rc bench's), and the fixed
 * taps at each of the phone's logged steps, sprite_a1x_fixed_240x206_ps
 * (play), _239x180_ps and _380x161_ps (the title), each with the steps,
 * the window and the divisors as constants; each with its _nodual twin.
 * sprite_a1x_ps itself is back to the loads and pairs form it had.  The
 * pipeline key picks the entry: rd__a1x_form_note (rd_pixel_plan.c, the
 * DrawCB final) picks the form of a draw sprite_a1x_ps takes into AA0 with
 * TEXFMT RGBA32, both TEXA clamps and the box on both axes (steps above 64
 * 32nds each), and rd_a1x_hw.c's turn binds that entry's twin.  The order:
 * the fixed taps where rd_aa0_fixed.c has them on and the steps are an
 * entry's; the quads where rd_aa0_quads.c has them on; else, where the forms
 * are on, the pairs entry for a DrawCB with DF_A1X_PAIRS, the loads entry
 * otherwise; else sprite_a1x_ps.
 *
 * Exact: every entry's statements are sprite_a1x_ps's on that path (the
 * quads' are their own, held to one level by rd_aa0_quads.c).  The start-up
 * self-test (rd__a1x_form_selftest) draws a random source at the three steps
 * through sprite_a1x_ps with the loads, sprite_a1x_ps with the pairs, the
 * loads entry, the pairs entry and the case's fixed-taps entry: the loads
 * entry and the fixed taps the first's bytes, the pairs entry the second's.
 * An entry that differs is not bound for the run.
 *
 * Defaults: the loads and pairs entries on in a release and a release
 * candidate where the self-test passed (the device table's A1X_FORMS also
 * asks for them, no row sets it); off for a start after a lost one.
 * ICO_RD_A1X_FORM=0|1|sabotage the tests' word (sabotage draws the loads
 * entry's arm at another step, so it must refuse).  The fixed taps and the
 * quads keep their own switches.  The rc bench draws each form on the same
 * frame (rd_bench.c). */
#ifndef PORT_RENDER_RD_A1X_FORM_H
#define PORT_RENDER_RD_A1X_FORM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct IcoDrawCB;

#define RD_A1X_FORM_RC_DEFAULT 1 /* on in a release too (behind its start-up self-test) */

enum {
    RD_A1XF_GENERAL = 0, /* sprite_a1x_ps */
    RD_A1XF_LOADS,
    RD_A1XF_PAIRS,
    RD_A1XF_QUADS,
    RD_A1XF_FIX240, /* steps 240 x 206 */
    RD_A1XF_FIX239, /* 239 x 180 */
    RD_A1XF_FIX380, /* 380 x 161 */
    /* the box's column over its rows drawn first (rd_aa0_rows.h): the
       column's entries, their modules and self-test that unit's own */
    RD_A1XF_COL8,  /* aa0_col8_ps */
    RD_A1XF_COL13, /* aa0_col13_ps */
    RD_A1XF_COUNT
};

/* the forms this file makes and tests */
#define RD_A1XF_OWN_LAST RD_A1XF_FIX380

/* ICO_RD_A1X_FORM: -1 unset, 0, 1, 2 sabotage */
int rd__a1x_form_env(void);
/* the loads and pairs entries asked (the env, the device table, a release
   candidate's default; not on a start after a lost one) */
bool rd__a1x_form_asked(void);
/* asked and the self-test passed for both */
bool rd__a1x_form_on(void);

/* rd_a1x_hw.c's init and shutdown: the entries' modules */
void rd__a1x_form_init(void);
void rd__a1x_form_shutdown(void);

/* the entry's slot and name (rd_pipeline.c keyFsName); NULL, RD_FS_SLOTS for
   none */
const char *rd__a1x_form_name(uint32_t fs);
RdFsId rd__a1x_form_fs(int form);
/* the fixed-taps form for steps (step32x << 12 | step32y), 0 none */
int rd__a1x_form_fixed_of(uint32_t steps);
/* the form's module made and, but for the quads, its self-test passed */
bool rd__a1x_form_usable(int form);

/* rd_pixel_plan.c rd__fill_draw_cb_extra, before rd__a1x_hw_note: the
   draw's form (RD_A1XF_*), kept for that note */
int rd__a1x_form_note(const RdTargetRec *tc, uint32_t tfmt, const struct IcoDrawCB *cb);
int rd__a1x_form_current(void);

/* the bench (rd_bench.c): a form for every draw it can take (RD_A1XF_*; the
   fixed taps: the draw's own steps' entry), -1 back */
void rd__a1x_form_force(int form);
/* the bench's form in force, -1 none (rd_aa0_rows.c draws no rows then) */
int rd__a1x_form_forced(void);
/* the rc bench's rows without dual-source blending (rd_nodual_bench.c
   makeModules) on a device that has the feature: the _nodual build of every
   entry of the table whose dual-source build was made (sprite_a1x_ps, the
   forms, the fixed taps, the quads and rd_aa0_rows.c's columns), as a device
   without the feature makes them at its start; each drawn under the verdict
   its dual-source build's self-test gave.  Returns the count made; made:
   their names */
int rd__a1x_form_bench_nodual(char *made, size_t size);

/* rd_lamps.c after sprite_a1x_ps's self-test, and rd_aa0_fixed.c: run once
   a renderer where the forms, the fixed taps or the quads are wanted */
bool rd__a1x_form_selftest(void);
/* -1 not run, 0 failed or not run with a reason, 1 passed; the form's */
int rd__a1x_form_test_state(int form, const char **words);

/* the run's draws by each form (the 10 s line) */
void rd__a1x_form_line(void);

#ifdef __cplusplus
}
#endif

#endif
