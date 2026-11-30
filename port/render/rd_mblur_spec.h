/* rd_mblur_spec.h: the motion blur drawn by its own entry, fx_mblur_ps
 * (port/render/rd_mblur_spec.c; docs/port/RENDER_POST.md, "The motion blur
 * by its own entry").
 *
 * staticBlur.c MotionBlur (list 7) draws DISPLAY (PSMCT24, TEXA's alpha)
 * over SCENE with one sprite, ALPHA LERP FIX (motionBlurAlpha), the GS
 * bilinear: every pixel of SCENE, every picture the effect is on (Options >
 * Effects > Motion blur, on in every preset; "original").  Where the pass
 * cannot read its own colour (no local read: every Adreno, the Mali class,
 * llvmpipe) it is drawn from SCENE's snapshot through fx_sprite_ps
 * (rd_replay.c doBlurSpriteDraw): one module for every staticBlur sprite,
 * with the above-1x kernel's two loops, the fades fold, DATE and the alpha
 * test in it, chosen at run time by DrawCB words.  On the Pixel 4 XL
 * (Adreno 640) that one draw is 22 to 30 ms a picture at 3042 x 1440 (4.38
 * Mpx: 5 to 7 ns a fragment) and 1.1 ms at 512 x 448 (0.23 Mpx: 4.8 ns).
 *
 * fx_mblur_ps is the same source built with ICO_FX_MBLUR
 * (port/shaders/fx_sprite.hlsl): the words the motion blur can never change
 * are constants (TEXTURED, ABE and DST set; ABOVE1X, DATE, DATM, FOLD
 * clear; no alpha test), every other word stays a run-time value (TFX, TCC,
 * LINEAR, CLAMP_S, CLAMP_T, PABE, FBA, the TEXA word, the blend's register,
 * FIX and COLCLAMP, the source's scale and crop, the rect and UVs).  The
 * blend stays the shader's integer arithmetic on the snapshot: no hardware
 * blending, so one module and one draw on every device, dual-source or
 * not.
 *
 * Exact: the draw goes through fx_mblur_ps only when its DrawCB holds the
 * constants' values and its key is fx_sprite_ps's plain one
 * (rd__mblur_spec_why: every condition, pure), so each value the module
 * computes is the one fx_sprite_ps computes from the same words, in the
 * same functions in the same order.  A driver could still lower the two
 * modules apart, so a start-up self-test (rd__mblur_spec_selftest) draws
 * motion blurs both ways from random sources over random destinations
 * (the destination read from a copy, as the snapshot) and compares every
 * byte: SCENE's own size and scale with DISPLAY's, 1x with DISPLAY at half
 * height, the Pixel 4 XL's 3042 x 1440 at 3.728 x 3.214 with DISPLAY's rows
 * at full height, and 2x, each with five DrawCB forms.  Any difference
 * keeps fx_sprite_ps for the run.
 *
 * Where: every backend and class where the module is in the shader table
 * and its self-test passes (the same draw with a leaner shader: no new kind
 * of GPU work, no buffer, index, descriptor kind, sync or compute change);
 * off for a start after a lost one (the loss ladder, ICO_LOSS_ROW).  One
 * pipeline key, in the start-up set wherever the module is made
 * (rd__mblur_spec_keys).
 *
 * ICO_RD_MBLUR_SPEC=0|1 (the tests' switch, no config key): 0 off, 1 on
 * whatever RD_MBLUR_SPEC_DEFAULT (still behind the module and the
 * self-test); =sabotage (the tests): the self-test's own draw of
 * fx_mblur_ps given another FIX in its first band (a byte of SCENE the
 * readback compares), so it must refuse and play keep fx_sprite_ps. */
#ifndef PORT_RENDER_RD_MBLUR_SPEC_H
#define PORT_RENDER_RD_MBLUR_SPEC_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct IcoDrawCB;

/* the build's default: on (behind the module, the self-test and the loss
 * ladder); 0 keeps fx_sprite_ps unless ICO_RD_MBLUR_SPEC=1 */
#ifndef RD_MBLUR_SPEC_DEFAULT
#define RD_MBLUR_SPEC_DEFAULT 1
#endif

#define RD_MBLUR_SPEC_NAME "fx_mblur_ps"

/* fx_sprite.hlsl FX_MBLUR_FIXED and FX_MBLUR_FREE: the flags the module
 * holds set, and those it reads from DrawCB.mode.x */
#define RD_MBLUR_SPEC_FIXED                                                                        \
    ((uint32_t)RD_FXF_TEXTURED | (uint32_t)RD_FXF_ABE | (uint32_t)RD_FXF_DST)
#define RD_MBLUR_SPEC_FREE                                                                         \
    ((3u << RD_FXF_TFX_SHIFT) | (uint32_t)RD_FXF_TCC | (uint32_t)RD_FXF_LINEAR |                   \
     (uint32_t)RD_FXF_CLAMP_S | (uint32_t)RD_FXF_CLAMP_T | (uint32_t)RD_FXF_PABE |                 \
     (uint32_t)RD_FXF_FBA)

/* why a motion blur kept fx_sprite_ps (the 10 s line, --stats) */
enum {
    RD_MBLUR_SPEC_WHY_NONE = 0, /* drawn by fx_mblur_ps */
    RD_MBLUR_SPEC_WHY_OFF,      /* ICO_RD_MBLUR_SPEC=0, the build's default 0, the loss ladder,
                                   the bench */
    RD_MBLUR_SPEC_WHY_MODULE,   /* no module in the shader table */
    RD_MBLUR_SPEC_WHY_TEST,     /* its self-test failed or has not run */
    RD_MBLUR_SPEC_WHY_KEY, /* not fx_sprite_ps's plain key (the UINT twin with the entry off, a depth, a
                                   mask, another format, a multisampled pass) */
    RD_MBLUR_SPEC_WHY_FLAGS, /* a flag fx_mblur_ps holds otherwise (above 1x, the fades
                                   fold, DATE, no blend or no destination read, untextured) */
    RD_MBLUR_SPEC_WHY_ATEST, /* an alpha test */
    RD_MBLUR_SPEC_WHY_PIPE,  /* its pipeline not made */
    RD_MBLUR_SPEC_WHY_COUNT
};

const char *rd__mblur_spec_why_text(int why);

/* ICO_RD_MBLUR_SPEC: -1 unset, 0, 1, 2 sabotage (the tests); env NULL
 * reads the environment, else parses env */
int rd__mblur_spec_env(const char *env);

/* The motion blur's DrawCB and key against fx_mblur_ps's constants, pure:
 * RD_MBLUR_SPEC_WHY_NONE when fx_mblur_ps computes from them exactly what
 * fx_sprite_ps computes (key: the draw's; fx_sprite_ps's plain build
 * RD_FS_FX_SPRITE, no depth, the colour mask whole, RGBA8, single-sampled) */
int rd__mblur_spec_why(const struct IcoDrawCB *cb, const RdPipeKeyInt *key);

/* the start-up set's fx_sprite_ps key of the motion blur (Z ALWAYS, no Z
 * write, no depth, RGBA8, the colour mask whole) and its fx_mblur_ps twin */
RdPipeKeyInt rd__mblur_spec_general_key(void);
RdPipeKeyInt rd__mblur_spec_key(void);

/* the start-up set (rd_pipeline.c enumerateAll): fx_mblur_ps's key where the
 * module is made and the switch does not say 0 */
uint32_t rd__mblur_spec_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n);

/* rd_replay.c doBlurSpriteDraw, after rd__reduce_spec_pipe: for the motion
 * blur's sprite (post RD_POST_MOTION_BLUR) the pipeline and key to draw
 * with (fx_mblur_ps's where taken, else general and key), counted; any
 * other sprite: general and key, uncounted */
RhiPipeline rd__mblur_spec_pipe(struct IcoDrawCB *cb, uint8_t post, const RdPipeKeyInt *key,
                                RhiPipeline general, RdPipeKeyInt *spec, const RdPipeKeyInt **use);

/* in force: the module, the switch, the self-test passed */
bool rd__mblur_spec_on(void);

/* the bench's switch (rd_bench.c): 0 off, 1 on (still behind the module and
 * the self-test), -1 the environment's and the default again */
void rd__mblur_spec_force(int v);

/* rd_lamps.c rd__lamps_init / rd__lamps_shutdown: the module made and the
 * run's state; the module destroyed */
void rd__mblur_spec_init(void);
void rd__mblur_spec_shutdown(void);

/* rd_lamps.c rd__lamps_selftest: true when passed or not asked here */
bool rd__mblur_spec_selftest(void);
/* 0 not run, 1 passed, 2 failed or not run with a reason; words its line's */
int rd__mblur_spec_test_state(const char **words);

/* the 10 s line (rd_lamps.c rd_lamps_line) */
void rd__mblur_spec_line(void);
/* rd_replay.c: the passes begun after a staticBlur sprite's swap
 * (blurSwapTarget: the motion blur's, the sprite storing every texel)
 * whose colour was not loaded, since rd_init (the tool's --stats);
 * ICO_RD_SWAP_LOAD=1 (the tests' A/B) loads it as before */
uint64_t rd__swap_loads_cut(void);

/* the run's counts since rd_init (the tool's --stats) and the last replay's */
void rd__mblur_spec_counts(uint64_t *taken, uint64_t *seen, int *lastWhy);
void rd__mblur_spec_replay(uint32_t *taken, uint32_t *seen);

#ifdef __cplusplus
}
#endif

#endif
