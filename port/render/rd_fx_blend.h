/* rd_fx_blend.h: a staticBlur sprite that blends over its destination read
 * from the snapshot drawn by its own entry, fx_blend_ps
 * (port/render/rd_fx_blend.c; docs/port/RENDER_PERF.md, "Blended sprites by
 * their own entry").
 *
 * Where an aura object is on screen (a Shadow drawn into AURA_WORK in list
 * 8: stage 40's worst blocks on the Pixel 4 XL, 15 to 41 ms of "aura" a
 * picture against about 4 elsewhere), the aura's paste into SCENE
 * (pasteFeedBackAreaToFB: FEED128 by the B-spline above 1x, (Cs - Cd) As +
 * Cd) cannot be proven alpha 0 anywhere (rd_aura_paste.c), so it is drawn
 * whole through SCENE's swapped snapshot by fx_sprite_ps over the whole
 * picture (the block's "aura SCENE 3042x1440 1 draws 23.03 ms"), and the
 * aura's AURA_WORK into WORK0 reads the whole of AURA_WORK by the area box
 * (Cs As + Cd over WORK0).  fx_sprite_ps (7,582 SPIR-V words by the pinned
 * DXC) holds the unblended paths, DATE and the fades fold besides the
 * blend.  fx_blend_ps (fx_sprite.hlsl ICO_FX_BLEND; 6,477 words) is
 * fx_sprite_ps with ABE and DST held set and DATE, DATM and FOLD held clear,
 * every other word read at run time as fx_sprite_ps reads it (the kernels,
 * the GS bilinear or nearest, TEXA, the texture function, the alpha test,
 * the blend's register, FIX and COLCLAMP, PABE, FBA), so for a DrawCB of
 * that form every value is fx_sprite_ps's, in the same statements.
 *
 * Exact: the gate (rd__fx_blend_why, pure) takes fx_sprite_ps's UNORM keys
 * (RGBA8, the destination from the snapshot: no local read, single-sampled;
 * the UINT twin is not taken) and such DrawCBs.  A start-up self-test
 * (rd__fx_blend_selftest) draws five blended forms both ways over a random
 * destination and its snapshot, from a random source, into targets at the
 * Pixel 4 XL's 3.75 x 3.214, at 2x and at 1x, and compares every byte.
 * Every backend where the module is made; off on the loss ladder's rung.
 * ICO_RD_FX_BLEND=0|1|sabotage (the tests' switch, no config key):
 * sabotage gives the twin's first band another RGBAQ, so it must refuse. */
#ifndef PORT_RENDER_RD_FX_BLEND_H
#define PORT_RENDER_RD_FX_BLEND_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct IcoDrawCB;

#ifndef RD_FX_BLEND_DEFAULT
#define RD_FX_BLEND_DEFAULT 1
#endif

#define RD_FX_BLEND_NAME "fx_blend_ps"

/* fx_sprite.hlsl FX_BLEND_FIXED and FX_BLEND_FREE: the flags the module
 * holds set (ABE, DST) and those it reads from DrawCB.mode.x; every other
 * flag (DATE, DATM, FOLD and the frame-size forms') held clear */
#define RD_FX_BLEND_FIXED ((uint32_t)RD_FXF_ABE | (uint32_t)RD_FXF_DST)
#define RD_FX_BLEND_FREE                                                                           \
    ((uint32_t)RD_FXF_TEXTURED | (3u << RD_FXF_TFX_SHIFT) | (uint32_t)RD_FXF_TCC |                 \
     (uint32_t)RD_FXF_LINEAR | (uint32_t)RD_FXF_CLAMP_S | (uint32_t)RD_FXF_CLAMP_T |               \
     (uint32_t)RD_FXF_PABE | (uint32_t)RD_FXF_FBA | (uint32_t)RD_FXF_ABOVE1X)

/* why a blended sprite kept fx_sprite_ps (the 10 s line, --stats) */
enum {
    RD_FX_BLEND_WHY_NONE = 0, /* drawn by fx_blend_ps */
    RD_FX_BLEND_WHY_OFF,      /* ICO_RD_FX_BLEND=0, the build's default 0, the loss ladder,
                                  the bench */
    RD_FX_BLEND_WHY_MODULE,   /* no module in the shader table */
    RD_FX_BLEND_WHY_TEST,     /* its self-test failed or has not run */
    RD_FX_BLEND_WHY_KEY,      /* not fx_sprite_ps's key (another entry, a format, the local
                                  read, a multisampled pass) */
    RD_FX_BLEND_WHY_FLAGS,    /* not blended with the destination read, or DATE or the fades
                                  fold */
    RD_FX_BLEND_WHY_PIPE,     /* its pipeline not made */
    RD_FX_BLEND_WHY_COUNT
};

const char *rd__fx_blend_why_text(int why);
/* ICO_RD_FX_BLEND: -1 unset, 0, 1, 2 sabotage; env NULL reads the
 * environment, else parses env */
int rd__fx_blend_env(const char *env);

/* the DrawCB and key against fx_blend_ps's constants, pure */
int rd__fx_blend_why(const struct IcoDrawCB *cb, const RdPipeKeyInt *key);
/* the twin: fs RD_FS_FX_BLEND, every other field the same */
RdPipeKeyInt rd__fx_blend_twin(const RdPipeKeyInt *k);
/* the start-up set: the twin of every fx_sprite_ps key without a hardware
 * blend and without the local read in out[0, n0), where the module is made */
uint32_t rd__fx_blend_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0);

/* rd_replay.c doBlurSpriteDraw, after rd_reduce_spec.c's, rd_mblur_spec.c's,
 * rd_mblur_forms.c's and rd_fx_plain.c's: the pipeline and key to draw with (fx_blend_ps's where
 * taken, else general and *use as they were); a sprite another entry took
 * is not counted */
RhiPipeline rd__fx_blend_pipe(const struct IcoDrawCB *cb, const RdPipeKeyInt *key,
                              RhiPipeline general, RdPipeKeyInt *spec, const RdPipeKeyInt **use);

bool rd__fx_blend_on(void);
/* the bench's switch: 0 off, 1 on (behind the module and the self-test), -1
 * the environment's and the default again */
void rd__fx_blend_force(int v);

void rd__fx_blend_init(void);
void rd__fx_blend_shutdown(void);
bool rd__fx_blend_selftest(void);
int rd__fx_blend_test_state(const char **words);

void rd__fx_blend_line(void);
void rd__fx_blend_counts(uint64_t *taken, uint64_t *seen, int *lastWhy);
void rd__fx_blend_replay(uint32_t *taken, uint32_t *seen);

#ifdef __cplusplus
}
#endif

#endif
