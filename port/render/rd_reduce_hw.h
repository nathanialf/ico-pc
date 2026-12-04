/* rd_reduce_hw.h: the reduction above 1x drawn by its own entry,
 * sprite_reduce_ps (port/render/rd_reduce_hw.c; docs/port/RENDER_PERF.md,
 * "The reduction above 1x by its own entry").
 *
 * On a scaled target gsb_Reduction's textured sprite (list 12, SCENE into
 * DISPLAY) is the hardware sprite (rd_blur.c rd__blur_screen_fallback,
 * rd_replay.c doBlurSpriteDraw): a screen sprite drawn by sprite_ps, the
 * screen family's one module, which holds DATE, the above-1x kernel's
 * loops and B-spline, and the GS's levels besides the reduction's path, all
 * chosen at run time by DrawCB words.  On the owner's PowerVR phone at
 * 2366 x 1080 that one draw is 0.6 to 1.4 ms a picture, where the present's
 * two window passes (twice the stores, five times the blit shading) take
 * 0.37 to 0.46 ms.
 *
 * sprite_reduce_ps is sprite.hlsl built with ICO_SPRITE_REDUCE: sprite_ps
 * with the code of three flags left out (DATE, the above-1x kernel, the
 * GS's levels: DF_DATE, DF_DATE_DST, DF_ABOVE1X, DF_GS_LOD and
 * DF_GS_BILINEAR_GRID taken as 0), every other word read at run time as
 * sprite_ps reads it (the sample, nearest or the sampler's, TEXA's
 * expansion, the fades fold, the texture function, the alpha test, the
 * outputs).  So for a DrawCB without those flags each value is the one
 * sprite_ps computes, in the same statements.  A driver could still lower
 * the two modules apart, so a start-up self-test (rd__reduce_hw_selftest)
 * draws the reduction's sprite both ways over random sources and compares
 * every byte: the Pixel's case (2366 x 1080 at 2.812 x 2.411, the sample a
 * whole texel to the right), 2x and 3x, each with five DrawCB forms (the
 * reduction, the fades fold's steps with bars, nearest with DECAL and FBA,
 * HIGHLIGHT with TEXA, HIGHLIGHT2 with four steps).  Any difference keeps
 * sprite_ps for the run.
 *
 * Where: every backend and class where the module is in the shader table
 * and its self-test passes (the same draw with a leaner shader: no new kind
 * of GPU work, no buffer, index, descriptor kind, sync or compute change),
 * the reduction alone (doBlurSpriteDraw opens the window around its
 * hardware sprite); a device without dual-source blending takes the
 * _nodual build; off for a start after a lost one (the loss ladder,
 * ICO_LOSS_ROW).  Its twins of the screen keys of the reduction's form are
 * in the start-up set (rd__reduce_hw_keys).
 *
 * ICO_RD_REDUCE_HW=0|1 (the tests' switch, no config key): 0 off, 1 on
 * whatever RD_REDUCE_HW_DEFAULT (still behind the module and the
 * self-test); =sabotage (the tests): the self-test's own draw of
 * sprite_reduce_ps given FBA in its first band, so it must refuse. */
#ifndef PORT_RENDER_RD_REDUCE_HW_H
#define PORT_RENDER_RD_REDUCE_HW_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct IcoDrawCB;

#ifndef RD_REDUCE_HW_DEFAULT
#define RD_REDUCE_HW_DEFAULT 1
#endif

#define RD_REDUCE_HW_NAME "sprite_reduce_ps"
#define RD_REDUCE_HW_NAME_NODUAL "sprite_reduce_ps_nodual"

/* the DrawCB.mode.x flags whose code sprite_reduce_ps leaves out (each must
 * be 0); every other flag is read at run time */
#define RD_REDUCE_HW_HELD                                                                          \
    ((uint32_t)ICO_DF_DATE | (uint32_t)ICO_DF_DATM | (uint32_t)ICO_DF_DATE_DST |                   \
     (uint32_t)ICO_DF_ABOVE1X | (uint32_t)ICO_DF_GS_LOD | (uint32_t)ICO_DF_GS_BILINEAR_GRID |      \
     (uint32_t)ICO_DF_PLANE | (uint32_t)ICO_DF_AA1_FULL | (uint32_t)ICO_DF_AA1_MSB_SET |           \
     (uint32_t)ICO_DF_AA1_MSB_CLEAR)

/* why a reduction above 1x kept sprite_ps (the 10 s line, --stats) */
enum {
    RD_REDUCE_HW_WHY_NONE = 0, /* drawn by sprite_reduce_ps */
    RD_REDUCE_HW_WHY_OFF,      /* ICO_RD_REDUCE_HW=0, the default 0, the loss ladder, the bench */
    RD_REDUCE_HW_WHY_MODULE,   /* no module in the shader table */
    RD_REDUCE_HW_WHY_TEST,     /* its self-test failed or has not run */
    RD_REDUCE_HW_WHY_KEY,      /* not a key of the reduction's form (a blend, a depth, a mask,
                                  another module or format, a multisampled pass) */
    RD_REDUCE_HW_WHY_FLAGS,    /* a flag whose code the module leaves out (DATE, above 1x,
                                  the GS's levels) */
    RD_REDUCE_HW_WHY_PIPE,     /* its pipeline not made */
    RD_REDUCE_HW_WHY_DRAW,     /* noted, but the run drew with another key */
    RD_REDUCE_HW_WHY_COUNT
};

const char *rd__reduce_hw_why_text(int why);

/* ICO_RD_REDUCE_HW: -1 unset, 0, 1, 2 sabotage; env NULL reads the
 * environment, else parses env */
int rd__reduce_hw_env(const char *env);

/* the gate, pure: whether key is of the reduction's form (sprite_ps's plain
 * build or its _nodual pass, blending off, the colour mask whole, no depth
 * or stencil, RGBA8, a screen program's triangles), and whether the flags
 * keep every left-out code path off */
bool rd__reduce_hw_key_ok(const RdPipeKeyInt *key);
int rd__reduce_hw_flags_why(uint32_t mode0);
/* the twin: fs RD_FS_SPRITE_REDUCE, every other field the same */
RdPipeKeyInt rd__reduce_hw_twin(const RdPipeKeyInt *general);

/* the start-up set (rd_pipeline.c enumerateAll): the twin of every key in
 * out[0, n0) of the reduction's form (and of the passes the two-pass blend
 * makes of each, as rd__comp_spec_keys) where the module is made */
uint32_t rd__reduce_hw_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0);

/* rd_replay.c doBlurSpriteDraw: the window around the reduction's hardware
 * sprite (begin before its doScreen, end after its run is drawn) */
void rd__reduce_hw_begin(void);
void rd__reduce_hw_end(void);
/* rd_pixel_plan.c rd__fill_draw_cb_extra: the draw's key and final DrawCB
 * inside the window, counted and noted when the gate takes it */
void rd__reduce_hw_note(const RdPipeKeyInt *key, const struct IcoDrawCB *cb);
/* rd_pipeline.c rd__set_pipeline: a noted key's bind turned to the twin */
RhiPipeline rd__reduce_hw_turn(RhiPipeline p, const RdPipeKeyInt *k);

bool rd__reduce_hw_on(void);
/* the note took key's draw for the twin, not bound yet (rd_crack_reduce.c) */
bool rd__reduce_hw_pending(const RdPipeKeyInt *key);
/* the bench's switch: 0 off, 1 on (behind the module and the self-test),
 * -1 the environment's and the default again */
void rd__reduce_hw_force(int v);

void rd__reduce_hw_init(void);
void rd__reduce_hw_shutdown(void);
bool rd__reduce_hw_selftest(void);
int rd__reduce_hw_test_state(const char **words);

void rd__reduce_hw_line(void);
void rd__reduce_hw_counts(uint64_t *taken, uint64_t *seen, int *lastWhy);
void rd__reduce_hw_replay(uint32_t *taken, uint32_t *seen);

#ifdef __cplusplus
}
#endif

#endif
