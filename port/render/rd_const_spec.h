/* rd_const_spec.h: the constant fold's alpha alone drawn by its own entry,
 * fx_const_ps (port/render/rd_const_spec.c; docs/port/RENDER_PERF.md, "The
 * constant fold by its own entry").
 *
 * rd_fx_plan.c draws an untextured staticBlur sprite whose blend leaves
 * every colour channel either the destination or one value (the constant
 * fold, fxConstantDraw) without its blend and destination read, the colour
 * mask A alone: the aura's paste over the rows of SCENE proven to read only
 * alpha 0 (fxAuraSplit, fxAuraSplitSnap: on the Mali-G52 of issue 179 that
 * is every row of SCENE, every picture, 0.35 Mpx at 1x half height) and
 * cleanUpFB's two sprites after the fog.  It draws through fx_sprite_ps:
 * one module for every staticBlur sprite, the texture's paths (the above-1x
 * kernel's loops, the GS bilinear, TEXA, the fades fold), the destination
 * read, DATE, the integer blend and the alpha test in it, chosen at run
 * time by DrawCB words, none of which such a sprite takes: of its code it
 * runs the coverage test and RGBAQ with FBA's bit.
 *
 * fx_const_ps is the same source built with ICO_FX_CONST
 * (port/shaders/fx_sprite.hlsl): TEXTURED, ABE, DST and DATE held clear and
 * no alpha test, FBA, the colour, the rect and the frame's scale and origin
 * run-time values.  So the module is the coverage test and the colour.
 *
 * Exact: the draw goes through fx_const_ps only when its DrawCB holds the
 * constants' values and its key is fx_sprite_ps's of the colour mask A alone
 * (rd__const_spec_why, pure), so each value the module computes is the
 * one fx_sprite_ps computes from the same words, in the same functions in
 * the same order (every other flag is read only inside the paths the four
 * held clear: the texture's, the blend's, the destination's).  A driver
 * could still lower the two modules apart, so a start-up self-test
 * (rd__const_spec_selftest) draws the alpha alone both ways over random
 * destinations and compares every byte: at SCENE's own size and GS frame,
 * a 1x frame, the half-line offset, a 2x target and the Pixel's
 * 2.812 x 2.411 scale, each with five DrawCB forms (the aura's alpha 0,
 * FBA, every ignored flag and word set, a rect that leaves texels out on
 * every side, ATE with ATST ALWAYS).  Any difference keeps fx_sprite_ps for
 * the run.
 *
 * Where: every class and backend whose shader table holds the module and
 * whose self-test passes (the same draw with a leaner shader: no new kind
 * of GPU work, no buffer, index, descriptor kind, sync or compute change);
 * off for a start after a lost one (the loss ladder, ICO_LOSS_ROW).  The
 * start-up set holds the twins of its alpha-alone keys (rd__const_spec_keys:
 * rd__fx_enumerate's seven); a draw by another key of the form has its twin
 * made at its first use, as its fx_sprite_ps pipeline is.
 *
 * ICO_RD_CONST_SPEC=0|1 (the tests' switch, no config key): 0 off, 1 on
 * whatever RD_CONST_SPEC_DEFAULT (still behind the module and the
 * self-test); =sabotage (the tests): the self-test's own draw of
 * fx_const_ps given another alpha in its first band, a byte its readback
 * holds (the colour mask A writes it), so it must refuse. */
#ifndef PORT_RENDER_RD_CONST_SPEC_H
#define PORT_RENDER_RD_CONST_SPEC_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct IcoDrawCB;

/* the build's default: on (behind the module, the self-test and the loss
 * ladder); 0 keeps fx_sprite_ps unless ICO_RD_CONST_SPEC=1 */
#ifndef RD_CONST_SPEC_DEFAULT
#define RD_CONST_SPEC_DEFAULT 1
#endif

#define RD_CONST_SPEC_NAME "fx_const_ps"

/* the flags fx_const_ps holds clear (fx_sprite.hlsl ICO_FX_CONST): a sprite
 * with any of them keeps fx_sprite_ps; FBA is read, every other flag is
 * read by fx_sprite_ps only inside these paths */
#define RD_CONST_SPEC_HELD                                                                         \
    ((uint32_t)RD_FXF_TEXTURED | (uint32_t)RD_FXF_ABE | (uint32_t)RD_FXF_DST |                     \
     (uint32_t)RD_FXF_DATE)

/* room for rd__fx_enumerate's alpha-alone keys (rd_const_spec.c keysMade) */
#define RD_CONST_SPEC_KEYS 16

/* why a constant fold's alpha alone kept fx_sprite_ps (the 10 s line,
 * --stats) */
enum {
    RD_CONST_SPEC_WHY_NONE = 0, /* drawn by fx_const_ps */
    RD_CONST_SPEC_WHY_OFF,      /* ICO_RD_CONST_SPEC=0, the build's default 0, the loss ladder */
    RD_CONST_SPEC_WHY_MODULE,   /* no module in the shader table */
    RD_CONST_SPEC_WHY_TEST,     /* its self-test failed or has not run */
    RD_CONST_SPEC_WHY_KEY,      /* not fx_sprite_ps's alpha-alone key (another entry, a mask,
                                   a format, a destination read, a multisampled pass) */
    RD_CONST_SPEC_WHY_FLAGS,    /* a flag fx_const_ps holds clear (textured, a blend, the
                                   destination read, DATE) */
    RD_CONST_SPEC_WHY_ATEST,    /* an alpha test other than ALWAYS */
    RD_CONST_SPEC_WHY_PIPE,     /* its pipeline not made */
    RD_CONST_SPEC_WHY_COUNT
};

const char *rd__const_spec_why_text(int why);

/* ICO_RD_CONST_SPEC: -1 unset, 0, 1, 2 sabotage (the tests); env NULL reads
 * the environment, else parses env */
int rd__const_spec_env(const char *env);

/* The sprite's DrawCB and key against fx_const_ps's constants, pure:
 * RD_CONST_SPEC_WHY_NONE when fx_const_ps computes from them exactly what
 * fx_sprite_ps computes (key: the draw's) */
int rd__const_spec_why(const struct IcoDrawCB *cb, const RdPipeKeyInt *key);

/* the start-up set's fx_sprite_ps alpha-alone key at Z ALWAYS without a
 * depth (rd_fx_plan.c rd__fx_enumerate's constant fold) and its twin */
RdPipeKeyInt rd__const_spec_general_key(void);
RdPipeKeyInt rd__const_spec_twin(const RdPipeKeyInt *k);

/* the start-up set (rd_pipeline.c enumerateAll): the fx_const_ps twin of
 * every key out[0..n0) of the form (fs RD_FS_FX_SPRITE, the colour mask A
 * alone, RGBA8, no destination read), each recorded for the gate, where the
 * module is made and the switch does not say 0 */
uint32_t rd__const_spec_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0);

/* rd_fx_plan.c fxDraw, for a constant fold's draw: the pipeline and key to
 * draw with (fx_const_ps's where taken, else general and key); a sprite of
 * the colour mask A alone counted, any other uncounted */
RhiPipeline rd__const_spec_pipe(const struct IcoDrawCB *cb, const RdPipeKeyInt *key,
                                RhiPipeline general, RdPipeKeyInt *spec, const RdPipeKeyInt **use);

/* in force: the module, the switch, the self-test passed */
bool rd__const_spec_on(void);

/* the bench's switch (rd_bench.c): 0 off, 1 on (still behind the module and
 * the self-test), -1 the environment's and the default again */
void rd__const_spec_force(int v);

/* rd_lamps.c rd__lamps_init / rd__lamps_shutdown: the module made and the
 * run's state; the module destroyed */
void rd__const_spec_init(void);
void rd__const_spec_shutdown(void);

/* rd_lamps.c rd__lamps_selftest: true when passed or not asked here */
bool rd__const_spec_selftest(void);
/* 0 not run, 1 passed, 2 failed or not run with a reason; words its line's */
int rd__const_spec_test_state(const char **words);

/* the 10 s line (rd_lamps.c rd_lamps_line) */
void rd__const_spec_line(void);
/* the run's counts since rd_init (the tool's --stats): alpha-alone draws by
 * fx_const_ps, those seen, and the last reason one kept fx_sprite_ps */
void rd__const_spec_counts(uint64_t *taken, uint64_t *seen, int *lastWhy);
/* the last replay's (the A/B): drawn by fx_const_ps, seen */
void rd__const_spec_replay(uint32_t *taken, uint32_t *seen);

#ifdef __cplusplus
}
#endif

#endif
