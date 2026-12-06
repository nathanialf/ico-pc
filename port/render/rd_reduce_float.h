/* rd_reduce_float.h: the reduction's draw at one SCENE texel a DISPLAY texel
 * in float (docs/port/RENDER_PERF_2.md "The reduction's texel function in
 * float").
 *
 * On the Pixel 4 XL (Adreno 640) the reduction's sprite (SCENE into DISPLAY,
 * 4.38 M pixels) costs several times the present's plain copy over the same
 * pixels; the rc bench's reduction rows (rd_reduce_rows.h) put the cost in
 * the entry's uint arithmetic on the texel, and the row that draws the same
 * bytes with the texel by Load and g in float (reduce_row_float_ps) passed
 * the bench's picture check.  This unit draws the reduction so in play:
 * wherever rd_present_scene.c's nearest window is on (one SCENE texel a
 * DISPLAY texel at a whole offset), the reduction's DrawCB is the TEX or
 * the TEX_FADES case (rd_sprite_straight.h rd__sstr_case) on a dual-source
 * key of the reduction's form (rd_reduce_hw.h rd__reduce_hw_key_ok), its
 * bind (whichever entry took it: sprite_reduce_ps, sprite_comp_ps, a
 * straight-line entry) is turned to port/shaders/reduce_float.hlsl:
 *   reduce_float_tex_ps    the TEX case: MODULATE with TCC in float
 *   reduce_float_fades_ps  the TEX_FADES case: the fades fold's steps, then
 *                          MODULATE, in float
 *   reduce_float_copy_ps   the TEX case where the CPU sees the identity:
 *                          MODULATE with TCC and the tint 0x80 on every
 *                          channel of both of the sprite's vertices (then
 *                          (t 128) >> 7 = t and min(t, 255) = t: the texel
 *                          itself; the fades case has one step at least, so
 *                          never the identity)
 * The window's whole offset goes in the DrawCB's param.xy (no sprite entry
 * reads param).
 *
 * Held by a start-up self-test on the device (rd__reduce_float_selftest):
 * a ramp source (each channel every value 0..255 along every row) drawn by
 * sprite_ps, the general entry, at one texel a pixel by nearest (the
 * replay's sampler in the window), and by the float entries through the
 * note and the turn as the replay takes them; six bands of rows (the tint
 * 0x80 by the copy, two other tints, the fades fold's steps with and without
 * the rounding, bars-only steps and edge words), two cases (the Pixel 4
 * XL's 3040 x 1440 at a whole offset (1, 0), 2x at (1, 1)), every byte
 * compared.  A mismatch keeps today's entry and logs the first differing
 * texel.  Off on a device without dual-source blending (today's entry) and
 * for a start after the loss ladder's rung.
 *
 * Tests-only env ICO_RD_REDUCE_FLOAT=0|1|sabotage (no config key; unset
 * on): sabotage draws every taken draw by the copy (the self-test's arm and
 * the replay's draws alike: the self-test must refuse and the replay's
 * bytes must move where a tint or a step is in force). */
#ifndef PORT_RENDER_RD_REDUCE_FLOAT_H
#define PORT_RENDER_RD_REDUCE_FLOAT_H

#include <stdbool.h>
#include <stdint.h>

#include "../shaders/shader_consts.h" /* IcoDrawCB */
#include "rd.h"                       /* RdScreenVtx */
#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

/* why a reduction's draw kept today's entry (each logged once) */
enum {
    RD_RFL_WHY_NONE = 0,
    RD_RFL_WHY_OFF,    /* the switch, the bench's variant or the loss ladder */
    RD_RFL_WHY_NODUAL, /* a device or a key without dual-source blending */
    RD_RFL_WHY_MODULE, /* a module not made */
    RD_RFL_WHY_TEST,   /* its self-test has not passed */
    RD_RFL_WHY_LINEAR, /* read by linear: not one SCENE texel a pixel at a whole offset */
    RD_RFL_WHY_KEY,    /* not a key of the reduction's form */
    RD_RFL_WHY_CASE,   /* its DrawCB neither the TEX nor the TEX_FADES case */
    RD_RFL_WHY_PIPE,   /* its pipeline not made */
    RD_RFL_WHY_BIND,   /* noted, never bound with its key inside the reduction's window */
    RD_RFL_WHY_COUNT
};

/* the switch's words: -1 unset, 0, 1, 2 sabotage (env NULL: the process's) */
int rd__reduce_float_env(const char *env);
/* the body of a reduction's draw: RD_FS_RFL_TEX, _FADES or _COPY for the
   case c (RD_SSTR_TEX, RD_SSTR_TEX_FADES) and the sprite's two vertex
   colours; -1 for any other case.  Pure. */
int rd__reduce_float_body(int c, const uint8_t rgba0[4], const uint8_t rgba1[4]);
const char *rd__reduce_float_why_text(int why);

/* made at init (rd_lamps.c, after rd__reduce_hw_init), destroyed at shutdown */
void rd__reduce_float_init(void);
void rd__reduce_float_shutdown(void);
/* the self-test (rd_start_checks.c RD_CHECK_REDUCE_FLOAT) */
bool rd__reduce_float_selftest(void);
/* 0 not run, 1 passed, 2 failed or not run with a reason; words its text */
int rd__reduce_float_test_state(const char **words);
/* the form drawing (wanted, made, its self-test passed) */
bool rd__reduce_float_on(void);
/* the rc bench's variant: -1 none, 0 off, 1 on */
void rd__reduce_float_force(int v);
/* the draws turned and the draws the form would have taken but kept today's
   entry (the bench's off variant, counted for rowReplaced) */
void rd__reduce_float_counts(uint64_t *taken, uint64_t *keptOff);

/* rd_present_scene.c rd__reduce_nearest_begin: the reduction's sprite (its
   two vertices), its nearest read on or off, the whole offset */
void rd__reduce_float_window(const RdScreenVtx v[2], bool near, int32_t dx, int32_t dy);
void rd__reduce_float_window_end(void);
/* rd_pixel_plan.c: the DrawCB of a screen draw (noted, its offset written,
   inside the reduction's window alone) */
void rd__reduce_float_cb(const RdPipeKeyInt *key, IcoDrawCB *cb);
/* rd_pipeline.c rd__set_pipeline: the noted draw's bind turned */
RhiPipeline rd__reduce_float_turn(RhiPipeline p, const RdPipeKeyInt *k);
/* the start-up set: the float bodies' twins of the reduction's keys */
uint32_t rd__reduce_float_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0);
/* the module name of an RD_FS_RFL_* slot, NULL for another */
const char *rd__reduce_float_fs_name(int fs);

#ifdef __cplusplus
}
#endif

#endif
