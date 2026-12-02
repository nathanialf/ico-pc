/* rd_aura_alpha.h: the aura's AURA_WORK into WORK0 by a fixed window of
 * loads (port/render/rd_aura_alpha.c; port/shaders/aura_alpha.hlsl;
 * docs/port/RENDER_PERF_2.md, "The aura's alpha into WORK0 at fixed taps").
 *
 * What the aura does on the play-through's slowest picture (worst-40-11867,
 * stage 40's deja vu scene, 59.3 ms on the Pixel 4 XL with motion blur and
 * softening off; lists 8-9 +15.1 ms of it on the floor staircase, +3.8 on
 * stage 45's worst; the rc64off-worst-floor log and dumps): an aura object
 * is drawn into AURA_WORK (twelve skinned meshes and three grids at the
 * picture's size, SCENE's depth bound), so AURA_WORK no longer holds only
 * its clear and staticBlur.c reduceCopyAlphaChannelOfWork1ToWork0 (AURA_WORK
 * into WORK0's rows 0-111, 408 columns, MODULATE with TCC by RGBAQ (0, 0, 0,
 * 128), Cs As + Cd) reads it for real: the fx plan draws it as the
 * premultiplied add above 1x (flags 0xA079: TEXTURED, TCC, LINEAR, both
 * clamps, ABOVE1X, OUT_PREMUL), which fx_paste_ps refuses ("a flag
 * fx_paste_ps holds otherwise (above 1x, ...)"), so fx_frame_ps draws it:
 * the general module (18 110 words, 814 blocks, five loops), the area box of
 * 240 x 411 32nds (7.5 x 12.9 AURA_WORK texels) through two nested loops at
 * each of WORK0's 45 696 texels ("window: paste: 562 pastes by fx_paste_ps
 * of 1124, 562 kept on fx_frame_ps").  Elsewhere in play the constant read
 * draws that sprite untextured (AURA_WORK held only its clear), and the
 * glow's same-shaped reduction (WORK2 into WORK0) left its loops for fixed
 * taps long ago (fx_box9x13_ps, then the glow box).  What the other parts of
 * the stage 40 step cost apart is not measured (the paste drawn whole by
 * fx_straight_aura_ps because the source is not proven alpha 0, AURA_WORK's
 * own pass with SCENE's depth and its clear's pass): see the hand-back.
 *
 * What.  fx_aura_alpha_ps: the same sprite, key (but the fragment entry),
 * DrawCB, FrameCB and pass as fx_frame_ps's; its output (0, 0, 0, a) from
 * the box's alpha over a window of 9 x 14 loads at immediate offsets, each
 * texel weighted on each axis by its clamped overlap with the box, no loop.
 * rd_fx_plan.c's premultiplied add asks rd__aura_alpha_pipe first; where it
 * refuses, the paste's own entry is asked as before.  It adds no draw, no
 * pass, no vertex, no instance: one module and one pipeline.
 *
 * Exact (aura_alpha.hlsl's header; the unit test rd_aura_alpha writes both
 * paths out in C).  RGBAQ's RGB 0 makes MODULATE's RGB (t * 0) >> 7 = 0 and
 * fx_premul's term 0 (its A and B are Cs or 0), so fx_frame_ps writes (0, 0,
 * 0, a) and the pipeline's add leaves Cd's RGB; a = min((t.a A) >> 7, 255)
 * with FBA's bit, t.a the box's: per tap row j its R' = (16 R + Dx / 2) /
 * Dx at fx_axis_y(first + j) times wy(j), summed, (sum + 8 Dy) / (16 Dy).
 * Under CLAMP on both axes with the TEX0 sizes at least the texture and its
 * crop, fx_axis is clamp(c, 0, n - 1), so a texel t takes every tap the
 * clamp moves onto it: on x the row's R is the sum of t's alpha times its
 * clamped overlap, on y the column's sum is each row's R' times its clamped
 * overlap; the window at clamp(lo >> 5, 0, n - N) holds every texel with a
 * weight (a box of S 32nds touches at most floor((S + 30) / 32) + 1:
 * 9 for S <= 257, 14 for S <= 417).  The same integers, the same byte.
 *
 * Defaults: on in a release candidate (ICO_RC_TOOLS) behind its self-test,
 * off in a release (no device-table column); off for a start after a lost
 * one (ICO_LOSS_ROW).  ICO_RD_AURA_ALPHA=0|1|sabotage (the tests' word, no
 * config key); sabotage draws the self-test's fixed arm one GS texel of U
 * on, so it must refuse.  The rc bench's row draws it the other way
 * (rd_bench.c RD_BENCH_S_AURA_ALPHA). */
#ifndef PORT_RENDER_RD_AURA_ALPHA_H
#define PORT_RENDER_RD_AURA_ALPHA_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct IcoDrawCB;

#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
#define RD_AURA_ALPHA_DEFAULT 1
#else
#define RD_AURA_ALPHA_DEFAULT 0
#endif

#define RD_AURA_ALPHA_NAME "fx_aura_alpha_ps"
/* aura_alpha.hlsl AAL_NX, AAL_NY: the window's taps across and down */
#define RD_AURA_ALPHA_NX 9
#define RD_AURA_ALPHA_NY 14

/* the flags the entry's sprite must have set (fx_sprite.hlsl FXF_*), and
   those it may have; every other flag clear */
#define RD_AURA_ALPHA_FIXED                                                                        \
    ((uint32_t)RD_FXF_TEXTURED | (uint32_t)RD_FXF_TCC | (uint32_t)RD_FXF_CLAMP_S |                 \
     (uint32_t)RD_FXF_CLAMP_T | (uint32_t)RD_FXF_ABOVE1X | (uint32_t)RD_FXF_OUT_PREMUL)
#define RD_AURA_ALPHA_FREE ((uint32_t)RD_FXF_LINEAR | (uint32_t)RD_FXF_FBA)

/* why a premultiplied add above 1x kept fx_frame_ps (the 10 s line, --stats) */
enum {
    RD_AAL_WHY_NONE = 0, /* by fx_aura_alpha_ps */
    RD_AAL_WHY_OFF,      /* off, the bench, the self-test failed or not run */
    RD_AAL_WHY_KEY,      /* not the start-up key of fx_frame_ps's premultiplied add, MSAA */
    RD_AAL_WHY_FLAGS,    /* a flag the entry holds otherwise, or REPEAT */
    RD_AAL_WHY_COLOUR,   /* RGBAQ's RGB not 0 (the colour would be drawn) */
    RD_AAL_WHY_TEXA,     /* not an RGBA32 source, or an alpha test */
    RD_AAL_WHY_STEPS,    /* an axis not the box, or its taps past the 9 x 14 window */
    RD_AAL_WHY_SIZE,     /* a TEX0 size short of the texture and its crop, or a texture
                            smaller than the window */
    RD_AAL_WHY_PIPE,     /* its pipeline missing */
    RD_AAL_WHY_COUNT
};

const char *rd__aura_alpha_why_text(int why);

/* pure: the most taps an axis of the box has at step32 (gs_rs_count at its
   worst phase), 0 when the axis is not the box (step32 <= 64) */
int rd__aura_alpha_taps(uint32_t step32);
/* pure: the gate over the sprite's DrawCB words and its key (RD_FS_FX_FRAME
   with start the start-up key it must equal but the fragment entry);
   RD_AAL_WHY_NONE or the reason */
int rd__aura_alpha_why(const struct IcoDrawCB *cb, const RdPipeKeyInt *key,
                       const RdPipeKeyInt *start);
/* pure: a premultiplied add above 1x (what the unit counts as seen) */
bool rd__aura_alpha_seen(const struct IcoDrawCB *cb);

/* ICO_RD_AURA_ALPHA: -1 unset, 0, 1, 2 sabotage */
int rd__aura_alpha_env(void);
bool rd__aura_alpha_asked(void);
/* asked (or the bench's variant) and the self-test passed */
bool rd__aura_alpha_on(void);
/* the bench: 0 off, 1 on (behind the self-test), -1 back */
void rd__aura_alpha_force(int v);
int rd__aura_alpha_test_state(const char **words);

/* the entry's name for its slot (rd_pipeline.c keyFsName), else NULL */
const char *rd__aura_alpha_fs_name(uint32_t fs);

/* rd_fx_plan.c fxDraw's premultiplied add, before the paste's own entry:
   where the gate takes cb under key and the entry's pipeline is made,
   *pipe that pipeline, *spec the key with the entry, *use spec, true;
   else nothing changed, false (counted where it is a premultiplied add
   above 1x) */
bool rd__aura_alpha_pipe(const struct IcoDrawCB *cb, const RdPipeKeyInt *key, RhiPipeline *pipe,
                         RdPipeKeyInt *spec, const RdPipeKeyInt **use);

void rd__aura_alpha_init(void);
void rd__aura_alpha_shutdown(void);
/* rd_start_checks.c RD_CHECK_AURA_ALPHA: its module made and drawn there */
bool rd__aura_alpha_selftest(void);

void rd__aura_alpha_line(void);
/* --stats (rd_replay_tool.c) */
void rd__aura_alpha_text(char *out, size_t size);
void rd__aura_alpha_counts(uint64_t *taken, uint64_t *seen);

#ifdef __cplusplus
}
#endif

#endif
