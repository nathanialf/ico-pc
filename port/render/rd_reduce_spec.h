/* rd_reduce_spec.h: the reduction drawn by its own entry at scale 1
 * (port/render/rd_reduce_spec.c; docs/port/RENDER_POST.md, "The reduction
 * by its own entry").
 *
 * gsb_Reduction (list 12: rd_post.c postReduction) draws SCENE into DISPLAY
 * with one textured sprite.  At scale 1 (the Original preset at 1x: the
 * reporter's Mali-G52 MC2 at half height, 688 x 512 rows into 688 x 256)
 * it is the GS sprite model, fx_sprite_ps (rd_replay.c doBlurSpriteDraw):
 * one module for every staticBlur sprite, with the above-1x kernel's two
 * loops, the destination read, DATE, the integer blend and the alpha test
 * in it, all chosen at run time by DrawCB words.  On the phone that one
 * draw is 2.27 ms a picture for 0.18 Mpx (v0.11.15's first room).
 *
 * fx_reduce_ps is the same source built with ICO_FX_REDUCE
 * (port/shaders/fx_sprite.hlsl): the words the reduction can never change
 * are constants (TEXTURED set; ABOVE1X, ABE, PABE, DATE, DATM, DST clear;
 * TEXFMT RGBA32; no alpha test; the source at scale 1 without a crop), the
 * reduction's own words (TFX, TCC, LINEAR, CLAMP_S, CLAMP_T, FBA, FOLD with
 * the fades fold's steps, the colour, the rect, the UVs, the frame's scale
 * and origin) stay run-time values.  So the module holds the reduction's
 * path and no other: no loops, no destination load, the GS bilinear's four
 * taps (and the fold on them) the only texel loads.
 *
 * Exact: the draw goes through fx_reduce_ps only when its DrawCB holds the
 * constants' values and its key is the start-up set's (rd__reduce_spec_why:
 * every condition, pure), so each value the module computes is the one
 * fx_sprite_ps computes from the same words, in the same functions in the
 * same order.  A driver could still lower the two modules' arithmetic
 * apart, so a start-up self-test (rd__reduce_spec_selftest) draws
 * reductions both ways from random sources over random destinations and
 * compares every byte: at 1x full height, 1x half height (two source rows
 * a row, the reporter's), the half-line offset, a 2x target and DISPLAY's
 * own size, each with five DrawCB forms (the reduction itself, the fades
 * fold's steps, nearest with DECAL, FBA and REPEAT, HIGHLIGHT, HIGHLIGHT2
 * with four steps).  Any difference keeps fx_sprite_ps for the run.
 *
 * Where: every class under Vulkan where the self-test passes (the same draw
 * with a leaner shader: no new kind of GPU work, no buffer, index,
 * descriptor kind, sync or compute change); the module is made on Vulkan
 * alone (OpenGL and Direct3D keep fx_sprite_ps, said once); off for a
 * start after a lost one (the loss ladder, ICO_LOSS_ROW).  One pipeline
 * key, in the start-up set wherever the module is made
 * (rd__reduce_spec_keys).
 *
 * ICO_RD_REDUCE_SPEC=0|1 (the tests' switch, no config key): 0 off, 1 on
 * whatever RD_REDUCE_SPEC_DEFAULT (still behind the module and the
 * self-test); =sabotage (the tests): the self-test's own draw of
 * fx_reduce_ps given another tint, so it must refuse. */
#ifndef PORT_RENDER_RD_REDUCE_SPEC_H
#define PORT_RENDER_RD_REDUCE_SPEC_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct IcoDrawCB;

/* the build's default: on (behind the module, the self-test and the loss
 * ladder); 0 keeps fx_sprite_ps unless ICO_RD_REDUCE_SPEC=1 */
#ifndef RD_REDUCE_SPEC_DEFAULT
#define RD_REDUCE_SPEC_DEFAULT 1
#endif

#define RD_REDUCE_SPEC_NAME "fx_reduce_ps"

/* fx_sprite.hlsl FX_REDUCE_FREE and the one fixed bit: the flags the
 * module reads from DrawCB.mode.x, and TEXTURED it holds set */
#define RD_REDUCE_SPEC_FIXED ((uint32_t)RD_FXF_TEXTURED)
#define RD_REDUCE_SPEC_FREE                                                                        \
    ((3u << RD_FXF_TFX_SHIFT) | (uint32_t)RD_FXF_TCC | (uint32_t)RD_FXF_LINEAR |                   \
     (uint32_t)RD_FXF_CLAMP_S | (uint32_t)RD_FXF_CLAMP_T | (uint32_t)RD_FXF_FBA |                  \
     (uint32_t)RD_FXF_FOLD)

/* why a reduction kept fx_sprite_ps (the 10 s line, --stats) */
enum {
    RD_REDUCE_SPEC_WHY_NONE = 0, /* drawn by fx_reduce_ps */
    RD_REDUCE_SPEC_WHY_OFF,      /* ICO_RD_REDUCE_SPEC=0, the build's default 0, the loss ladder */
    RD_REDUCE_SPEC_WHY_MODULE,   /* no module: not Vulkan, or the table has none */
    RD_REDUCE_SPEC_WHY_TEST,     /* its self-test failed or has not run */
    RD_REDUCE_SPEC_WHY_KEY,      /* not the start-up set's key (a depth, a mask, a format,
                                    the UINT twin, a multisampled pass) */
    RD_REDUCE_SPEC_WHY_FLAGS,    /* a flag fx_reduce_ps holds otherwise (above 1x, a blend,
                                    DATE, the destination read) */
    RD_REDUCE_SPEC_WHY_TEXFMT,   /* the source not RGBA32 */
    RD_REDUCE_SPEC_WHY_ATEST,    /* an alpha test */
    RD_REDUCE_SPEC_WHY_SOURCE,   /* the source scaled or cropped (above 1x, Full pixel) */
    RD_REDUCE_SPEC_WHY_PIPE,     /* its pipeline not made */
    RD_REDUCE_SPEC_WHY_COUNT
};

const char *rd__reduce_spec_why_text(int why);

/* ICO_RD_REDUCE_SPEC: -1 unset, 0, 1, 2 sabotage, 3 rowsabotage: refused
 * where DISPLAY has full rows alone (the tests); env NULL
 * reads the environment, else parses env */
int rd__reduce_spec_env(const char *env);

/* The reduction's DrawCB and key against fx_reduce_ps's constants, pure:
 * RD_REDUCE_SPEC_WHY_NONE when fx_reduce_ps computes from them exactly what
 * fx_sprite_ps computes (key: the draw's, fs RD_FS_FX_SPRITE; start: the
 * start-up set's key, rd__reduce_spec_general_key) */
int rd__reduce_spec_why(const struct IcoDrawCB *cb, const RdPipeKeyInt *key,
                        const RdPipeKeyInt *start);

/* the start-up set's fx_sprite_ps key of the reduction (Z ALWAYS, no Z
 * write, no depth, RGBA8, the colour mask whole) and its fx_reduce_ps twin */
RdPipeKeyInt rd__reduce_spec_general_key(void);
RdPipeKeyInt rd__reduce_spec_key(void);

/* the start-up set (rd_pipeline.c enumerateAll): fx_reduce_ps's key where
 * the module is made and the switch does not say 0 */
uint32_t rd__reduce_spec_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n);

/* rd_replay.c doBlurSpriteDraw, after the fades fold's words: for the
 * reduction's textured sprite (post RD_POST_REDUCTION, TEXTURED: its black
 * sprite, where drawn, is neither taken nor counted) the pipeline and key
 * to draw with
 * (fx_reduce_ps's where taken, else general and key), counted; any other
 * sprite: general and key, uncounted */
RhiPipeline rd__reduce_spec_pipe(const struct IcoDrawCB *cb, uint8_t post, const RdPipeKeyInt *key,
                                 RhiPipeline general, RdPipeKeyInt *spec, const RdPipeKeyInt **use);

/* in force: the module, the switch, the self-test passed */
bool rd__reduce_spec_on(void);

/* the bench's switch (rd_bench.c): 0 off, 1 on (still behind the module and
 * the self-test), -1 the environment's and the default again */
void rd__reduce_spec_force(int v);

/* rd_lamps.c rd__lamps_init / rd__lamps_shutdown: the module made (Vulkan)
 * and the run's state; the module destroyed */
void rd__reduce_spec_init(void);
void rd__reduce_spec_shutdown(void);

/* rd_lamps.c rd__lamps_selftest: true when passed or not asked here */
bool rd__reduce_spec_selftest(void);
/* 0 not run, 1 passed, 2 failed or not run with a reason; words its line's */
int rd__reduce_spec_test_state(const char **words);

/* the 10 s line (rd_lamps.c rd_lamps_line) */
void rd__reduce_spec_line(void);
/* the run's counts since rd_init (the tool's --stats): reductions drawn by
 * fx_reduce_ps, reductions seen, and the last reason one kept fx_sprite_ps */
void rd__reduce_spec_counts(uint64_t *taken, uint64_t *seen, int *lastWhy);
/* the last replay's (the A/B): reductions drawn by fx_reduce_ps, seen */
void rd__reduce_spec_replay(uint32_t *taken, uint32_t *seen);

#ifdef __cplusplus
}
#endif

#endif
