/* rd_flat_hw.h: an untextured screen draw (the pause menu's dim over the
 * whole picture) drawn by its own entry, sprite_flat_ps
 * (port/render/rd_flat_hw.c; docs/port/RENDER_PERF.md, "Untextured screen
 * draws by their own entry").
 *
 * The pause menu is list 11 (the game's 2D after the effects): a sprite
 * over the whole frame, untextured, black at As 76 through LERP As (the
 * dim), the menu's words as small textured sprites, and the brightness
 * step at the list's end (the fades fold takes the step into the
 * reduction, rd_fades_fold.c; the dim and the words come before the last
 * word, so they are not the list's last run and are drawn).  The committed
 * paused frames show it (fx-mobile-164, fx-mali-frame, fx-datecut-6100 and
 * fx-gate-102: the dim the one draw over a quarter of the target).  In play
 * the dim is at As 0 and the list is the fades fold's alone.  On the
 * Pixel 4 XL's rc30 bench (a paused picture, 73.6 ms) list 11 not drawn
 * took 29.5 ms off: its draws (the dim over 3040 x 1440 among them), its
 * pass on SCENE with SCENE's depth, and the softening's composites, which
 * the softening's fold into the reduction (rd_soft_fold.c) cannot take
 * while list 11 draws on SCENE after them.  On the same bench one
 * full-target draw through sprite_ps cost 11.9 (the reduction) and 14.0 ms
 * (the softening's composite) more than through sprite_reduce_ps.
 * The fog's offset (ZFog.c fog_DrawFog, where the stage's fogOffsetA is
 * above 0) is another such draw in every picture of a fogged room: list 4,
 * after the fog, one sprite over the whole frame in the stage's fog colour
 * at As fogOffsetA through LERP As, Z ALWAYS without a write (the committed
 * play frames fx-phone-4657, fx-opening-sun, fx-cards-189, fx-gate).
 *
 * sprite_ps (9,942 SPIR-V words on the integration build) holds DATE, the
 * texture's paths, the above-1x kernel's loops, the GS's levels and the
 * fades fold besides the untextured path; sprite_flat_ps (sprite.hlsl
 * ICO_SPRITE_FLAT) is that path alone: the vertex colour rounded, the
 * alpha test and the outputs (gs_dual_out), each on the same run-time words
 * (g_mode, g_blend).  So for a DrawCB without DF_TEXTURED and without the
 * flags whose code it leaves out (rd_reduce_hw.h RD_REDUCE_HW_HELD: DATE,
 * DATM, the destination's DATE, the above-1x kernel, the GS's levels, the
 * planes, AA1) each value it computes is sprite_ps's, in the same
 * statements.  The blend stays the screen planner's (dual-source, the
 * two-pass blend's pair, the one-pass forms refused by the key), the twin
 * changing only the fragment module of each pass.
 *
 * Exact: the gate (rd__flat_hw_key_ok, rd__flat_hw_flags_why: pure) takes
 * sprite_ps's keys of rd_soft_hw.h's form (the plain build or its _nodual
 * pass, any fixed-function blend, no depth or one with Z ALWAYS and no
 * write, the colour mask whole or the two-pass blend's pair, RGBA8,
 * single-sampled, triangles, no DATE or stencil, no AFAIL split) and
 * DrawCBs without DF_TEXTURED or the held flags.  A note waits for its bind
 * keyed by the command that drew it and its key, as rd_soft_hw.c's (a
 * screen run binds after later commands were noted).  A start-up self-test
 * (rd__flat_hw_selftest) draws five untextured forms both ways over random
 * destinations at the Pixel 4 XL's 3040 x 1440, the owner's Pixel's
 * 2366 x 1080 and 2x, through the screen planner's passes for each form on
 * this device, and compares every byte; any difference keeps sprite_ps.
 *
 * Where: every backend and class where the module is in the shader table
 * and the self-test passes, every list (the pause menu's dim is the draw it
 * is for); a device without dual-source blending takes the _nodual build;
 * off for a start after a lost one (the loss ladder, ICO_LOSS_ROW).  Its
 * twins of the screen keys of the form are in the start-up set
 * (rd__flat_hw_keys).
 *
 * The depth-writing and part-mask forms (the gate's second form, its own
 * bench row): list 11's letterbox bars (rd_fades_fold.c: black, ALPHA 0x64
 * at FIX = the bars' level, Z write on; a FIX of 0x80 turns the blend off,
 * rd_alpha_plan.c, so the key is unblended with ZTST ALWAYS and a Z write)
 * and a full-picture LERP As sprite at As 0 (rd_alpha_plan.c blendRule:
 * Cd kept, As written, the colour mask A alone under the dynamic blend
 * state) were refused as "not a key of the form" (the soft composite's
 * form: no Z write, the whole mask).  Neither module writes depth (no
 * SV_Depth, no early-depth attribute in this build) and neither discards
 * under ATST ALWAYS, so the depth test and write (ZTST ALWAYS) and the
 * colour mask, fixed-function state the twin keeps, store the same for
 * both: the gate takes them, the self-test draws both (an As 0 band, and
 * the bars' form over a depth attachment whose depth is compared too).
 *
 * ICO_RD_FLAT_HW=0|1 (the tests' switch, no config key): 0 off, 1 on
 * whatever RD_FLAT_HW_DEFAULT (still behind the module and the self-test);
 * =sabotage: the self-test's sprite_flat_ps arm given FBA in its first band
 * (every stored alpha's MSB set), so it must refuse. */
#ifndef PORT_RENDER_RD_FLAT_HW_H
#define PORT_RENDER_RD_FLAT_HW_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct IcoDrawCB;
struct Replay;

#ifndef RD_FLAT_HW_DEFAULT
#define RD_FLAT_HW_DEFAULT 1
#endif

#define RD_FLAT_HW_NAME "sprite_flat_ps"
#define RD_FLAT_HW_NAME_NODUAL "sprite_flat_ps_nodual"

/* why an untextured screen draw kept sprite_ps (the 10 s line, --stats) */
enum {
    RD_FLAT_HW_WHY_NONE = 0, /* drawn by sprite_flat_ps */
    RD_FLAT_HW_WHY_OFF,      /* ICO_RD_FLAT_HW=0, the default 0, the loss ladder, the bench */
    RD_FLAT_HW_WHY_MODULE,   /* no sprite_flat_ps module in the shader table */
    RD_FLAT_HW_WHY_TEST,     /* its self-test failed or has not run */
    RD_FLAT_HW_WHY_KEY,      /* not a key of either form (a depth test other than ALWAYS, a
                                stencil, an alpha test or its split, another build, a
                                multisampled pass) */
    RD_FLAT_HW_WHY_FLAGS,    /* a flag whose code the module leaves out (DATE, the planes, AA1) */
    RD_FLAT_HW_WHY_PIPE,     /* its pipeline not made */
    RD_FLAT_HW_WHY_DRAW,     /* noted, but its bind never came (another path drew it) */
    RD_FLAT_HW_WHY_EXT,      /* a depth-writing or part-mask key, the bench's variant: off */
    RD_FLAT_HW_WHY_COUNT
};

const char *rd__flat_hw_why_text(int why);

/* ICO_RD_FLAT_HW: -1 unset, 0, 1, 2 sabotage; env NULL reads the
 * environment, else parses env */
int rd__flat_hw_env(const char *env);

/* the gate, pure: the key's form (RD_FLAT_HW_FORM_SOFT rd_soft_hw.h
 * rd__soft_hw_key_ok's; RD_FLAT_HW_FORM_EXT the same with a Z write under
 * ZTST ALWAYS or any colour mask; NONE), whether key is of either, and
 * whether the DrawCB's first word leaves every left-out code path off (no
 * DF_TEXTURED, none of RD_REDUCE_HW_HELD) */
enum { RD_FLAT_HW_FORM_NONE = 0, RD_FLAT_HW_FORM_SOFT, RD_FLAT_HW_FORM_EXT };

int rd__flat_hw_key_form(const RdPipeKeyInt *key);
bool rd__flat_hw_key_ok(const RdPipeKeyInt *key);
int rd__flat_hw_flags_why(uint32_t mode0);
/* whether the DrawCB's first word is an untextured draw's (the draws the
 * entry counts as seen) */
bool rd__flat_hw_untextured(uint32_t mode0);
/* the twin: fs RD_FS_SPRITE_FLAT, every other field the same */
RdPipeKeyInt rd__flat_hw_twin(const RdPipeKeyInt *general);

/* the start-up set: the twin of every key in out[0, n0) of the form and of
 * the passes the two-pass blend makes of each, where the module is made */
uint32_t rd__flat_hw_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0);

/* rd_pixel_plan.c rd__fill_draw_cb_extra: an untextured draw by sprite_ps
 * counted, and noted where the gate takes it */
void rd__flat_hw_note(const RdPipeKeyInt *key, const struct IcoDrawCB *cb);
/* rd_pipeline.c rd__set_pipeline: the noted key's bind turned to the twin */
RhiPipeline rd__flat_hw_turn(RhiPipeline p, const RdPipeKeyInt *k);

bool rd__flat_hw_on(void);
/* the bench's switch of the depth-writing and part-mask forms alone: 0
 * kept on sprite_ps, -1 taken again (behind the entry's own state) */
void rd__flat_hw_ext_force(int v);
bool rd__flat_hw_ext_on(void);
/* the bench's switch: 0 off, 1 on (behind the module and the self-test),
 * -1 the environment's and the default again */
void rd__flat_hw_force(int v);
/* the rc bench's row "untextured sprites by sprite_flat_ps where its
 * self-test refused it" (rd_try_rows.h RD_TR_V125_FLAT_REFUSED): the gate,
 * pure: whether the row may take the draws (the module made, the unit
 * wanted, the self-test run and failed by its bytes, now or in the kept
 * record: its words begin "failed"; the tests' sabotage is such a failure
 * with a sound entry, which is how the row's test runs it) */
bool rd__flat_hw_refused_gate(bool module, bool wanted, int test, const char *words);
/* the state as the gate reads it now (the row's offer) */
bool rd__flat_hw_refused(void);

/* The back end's second-source guard (rhi.h rhi_guard_dual_no_depth), asked
 * for by the self-test where its probe finds the Adreno 640's OpenGL ES
 * fault: the remedies are tried from level 1 and the first under which the
 * three cases drawn once are the same bytes stays on (kept with the verdict
 * and asked for again on later starts).
 * rd__flat_hw_guard_level: the level in force by the self-test, 0 none.
 * rd__flat_hw_guard_raise: for a start-up check that fails under the level
 * in force (who: its name for the log): the next level under which the
 * flat cases still hold is taken and kept, and true says to run the check
 * again; false where there is no guard or no higher level.
 * rd__flat_hw_guard_row: the rc bench's rows (rd_try_rows.h): the level a
 * row asks (0 off), -1 back to the self-test's. */
#define RD_FLAT_HW_GUARD_LEVELS 4
int rd__flat_hw_guard_level(void);
bool rd__flat_hw_guard_raise(const char *who);
/* the level a raise goes to from level (pure): 3 from 1 or 2, 4 from 3, 0
 * (none) otherwise.  Levels 1 and 2 change a list's first pass alone, and
 * the checks that raise (list 11's, the fold's) judge under a guard a pass
 * that is not its list's first, as play's is, so level 2 is never a raise's */
int rd__flat_hw_guard_next(int level);
void rd__flat_hw_guard_row(int level);

void rd__flat_hw_init(void);
void rd__flat_hw_shutdown(void);
bool rd__flat_hw_selftest(void);
int rd__flat_hw_test_state(const char **words);

void rd__flat_hw_line(void);
void rd__flat_hw_counts(uint64_t *taken, uint64_t *seen, int *lastWhy);
void rd__flat_hw_replay(uint32_t *taken, uint32_t *seen);
/* this replay's draws by sprite_flat_ps of the second form (a Z write or a
 * part mask: the --stats line's) */
uint32_t rd__flat_hw_replay_ext(void);

#ifdef __cplusplus
}
#endif

#endif
