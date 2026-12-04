/* rd_aura_lerp.h: the aura's moved paste by a module of its own
 * (port/render/rd_aura_lerp.c, rd_aura_lerp_why.c; port/shaders/
 * aura_lerp.hlsl; docs/port/RENDER_PERF.md, "The aura's moved paste by its
 * own entry").
 *
 * What the phone measured.  On the Pixel 4 XL (Adreno 640, Enhanced
 * 3040x1440, no local read) the rc bench's rows that draw the aura's paste
 * moved to SCENE's open pass (rd_aura_move.c) priced +34 to +40 ms a
 * picture on stage 42's frames; the same draw reading a 1 x 1 texture in
 * FEED128's place priced about the same (+33 to +38), reading no texture
 * +8 to +11.  That draw is one full-target sprite through fx_frame_ps (the
 * frame's general pixel module: every staticBlur form, five loops) with
 * FXF_AS_FACTOR; the probe draws of the rc bench's adreno rows (one
 * full-target draw over SCENE in a pass of its own, one bilinear tap, a
 * module of one block) priced 0 to 2 ms on the same device.  So the price
 * goes with fx_frame_ps's textured path, not with the texture, the blend,
 * the pass or a depth (the paste has none there).
 *
 * What.  fx_aura_lerp_ps: the same sprite, key (but the fragment entry),
 * DrawCB, FrameCB and pass as fx_frame_ps's; the four taps of the GS's
 * bilinear at fx_axis's CLAMP addresses, MODULATE with TCC, the As factor
 * output; no loop, no branch but the coverage's discard.  rd_fx_plan.c's
 * moved paste (FX_ALERP) asks rd__aura_lerp_pipe; where it refuses,
 * fx_frame_ps draws it as before.  It adds no draw, no pass, no vertex, no
 * instance: one module and its pipelines.
 *
 * Exact (aura_lerp.hlsl's header; the unit test rd_aura_lerp writes both
 * paths out in C).  Under the gate fx_frame_ps runs: the coverage test,
 * U and V (gs_div_trunc_rcp), fx_sprite_texel's LINEAR branch (four
 * fx_texel_at loads at fx_axis_x and fx_axis_y of the corner and the next
 * texel, TEXA the identity on RGBA32, gs_bilerp), fx_tfx's TFX 0 branch
 * with TCC, and fx_sprite_out's FXF_AS_FACTOR return (no alpha test,
 * destination read or DATE before it).  fx_axis under CLAMP with no crop
 * is clamp(clamp(c, 0, lsz - 1), 0, asz - 1), which is clamp(c, 0,
 * min(lsz, asz) - 1) for lsz, asz >= 1.  The entry computes the sample
 * point by the reference's own statements (fx_pixel_gs, fx_sprite_su,
 * fx_sprite_sv) and the rest by the same integer operations.
 *
 * Defaults: asked in a release and a release candidate (no device-table
 * column), off for a start after a lost one (ICO_LOSS_ROW); its self-test
 * runs where the move's passed (rd_aura_move.c: a release candidate, or
 * where the move is asked), since nothing else draws through it.
 * ICO_RD_AURA_LERP=0|1|sabotage (the tests' word, no config key); sabotage
 * draws the self-test's entry one GS texel of U on, so it must refuse.  The
 * rc bench draws the move's rows with it off but for its own row
 * (rd_bench.c RD_BENCH_S_AC_LEAN), so their prices stay fx_frame_ps's. */
#ifndef PORT_RENDER_RD_AURA_LERP_H
#define PORT_RENDER_RD_AURA_LERP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct IcoDrawCB;

#define RD_AURA_LERP_DEFAULT 1 /* asked in a release too (behind its start-up self-test) */

#define RD_AURA_LERP_NAME "fx_aura_lerp_ps"
#define RD_AURA_NOLOAD_NAME "fx_frame_noload_ps" /* the rc bench's probe (rd_aura_cost.h) */

/* the flags the entry's sprite has, exactly (fx_sprite.hlsl FXF_*; TFX 0,
   MODULATE): pasteFeedBackAreaToFB's as the move draws it */
#define RD_AURA_LERP_FLAGS                                                                         \
    ((uint32_t)RD_FXF_TEXTURED | (uint32_t)RD_FXF_TCC | (uint32_t)RD_FXF_LINEAR |                  \
     (uint32_t)RD_FXF_CLAMP_S | (uint32_t)RD_FXF_CLAMP_T | (uint32_t)RD_FXF_AS_FACTOR)

/* why a moved paste kept fx_frame_ps (the 10 s line, --stats) */
enum {
    RD_ALP_WHY_NONE = 0, /* by fx_aura_lerp_ps */
    RD_ALP_WHY_OFF,      /* off, the bench, the self-test failed or not run */
    RD_ALP_WHY_KEY,      /* not fx_frame_ps's key, a multisampled pass */
    RD_ALP_WHY_FLAGS,    /* not the flags above (another texture function, the nearest
                            texel, REPEAT, a kernel above 1x, a blend in the shader, ...) */
    RD_ALP_WHY_TEXA,     /* not an RGBA32 source, or an alpha test */
    RD_ALP_WHY_FORM,     /* a Full pixel crop on the source, or a size under one texel */
    RD_ALP_WHY_PIPE,     /* its pipeline missing */
    RD_ALP_WHY_COUNT
};

const char *rd__aura_lerp_why_text(int why);

/* pure: the gate over the sprite's DrawCB words and its key (fs
   RD_FS_FX_FRAME); RD_ALP_WHY_NONE or the reason (rd_aura_lerp_why.c) */
int rd__aura_lerp_why(const struct IcoDrawCB *cb, const RdPipeKeyInt *key);
/* pure: a moved paste (FXF_AS_FACTOR: what the unit counts as seen) */
bool rd__aura_lerp_seen(const struct IcoDrawCB *cb);

/* ICO_RD_AURA_LERP: -1 unset, 0, 1, 2 sabotage */
int rd__aura_lerp_env(void);
bool rd__aura_lerp_asked(void);
/* asked (or the bench's force) and the self-test passed */
bool rd__aura_lerp_on(void);
/* the bench: 0 off, 1 on (behind the self-test), -1 back */
void rd__aura_lerp_force(int v);
int rd__aura_lerp_test_state(const char **words);

/* the entries' names for their slots (rd_pipeline.c keyFsName), else NULL */
const char *rd__aura_lerp_fs_name(uint32_t fs);

/* rd_fx_plan.c fxDraw's moved paste (FX_ALERP): where the gate takes cb
   under key and the entry's pipeline is made, *pipe that pipeline, *spec
   the key with the entry, *use spec, true; else nothing changed, false
   (counted where cb is a moved paste) */
bool rd__aura_lerp_pipe(const struct IcoDrawCB *cb, const RdPipeKeyInt *key, RhiPipeline *pipe,
                        RdPipeKeyInt *spec, const RdPipeKeyInt **use);
/* the same draw's rc bench row RD_AC_NOLOAD (rd_aura_cost.h): in force, the
   key on fx_frame_noload_ps (its module made at the row's first draw),
   true; else false (nothing changed) */
bool rd__aura_noload_pipe(const RdPipeKeyInt *key, RhiPipeline *pipe, RdPipeKeyInt *spec,
                          const RdPipeKeyInt **use);

void rd__aura_lerp_init(void);
void rd__aura_lerp_shutdown(void);
/* rd_start_checks.c RD_CHECK_AURA_LERP: its module made and drawn there */
bool rd__aura_lerp_selftest(void);

void rd__aura_lerp_line(void);
/* --stats (rd_replay_tool.c) */
void rd__aura_lerp_text(char *out, size_t size);
void rd__aura_lerp_counts(uint64_t *taken, uint64_t *seen);

#ifdef __cplusplus
}
#endif

#endif
