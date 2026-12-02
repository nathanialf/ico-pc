/* rd_mask_spec.h: the glow's mask drawn by its own entry, fx_mask_ps
 * (port/render/rd_mask_spec.c; docs/port/RENDER_PERF.md, "The glow's mask
 * by its own entry").
 *
 * makeMaskPatternToWork2 (the glow's first step, list 7) draws SCENE's alpha
 * into WORK2, MODULATE with RGBAQ's RGB 0 and no blend; WORK2 has SCENE's
 * size, scale and crop, so above 1x it is a full-size target (3040 x 1440 on
 * the Pixel 4 XL).  Where the glow fold is off (the tile-based class: the
 * Pixel 4 XL's log, "glow fold off") the fx plan draws it in the open pass
 * as the alpha alone (rd_fx_plan.c, RD_FXF_ALPHA_ONLY) through fx_frame_ps,
 * the largest module of the fx family (18,110 SPIR-V words on the
 * integration build): it holds the above-1x box and B-spline kernels, the
 * glow fold's fx_glow_texel, the texture function, the destination read,
 * DATE and the blend besides the alpha's few loads.
 *
 * fx_mask_ps is fx_sprite.hlsl built with ICO_FX_FRAME and ICO_FX_MASK:
 * fx_frame_ps with TEXTURED and ALPHA_ONLY held set and ABOVE1X, ABE, DATE,
 * DATM, DST, OUT_PREMUL, FOLD, GLOW_MASK, GLOW_KEPT and AS_FACTOR held clear
 * (FX_MASK_FIXED), every other word read at run time as fx_frame_ps reads
 * it, so the branches the mask never takes and their loads are not in the
 * module.  For a DrawCB whose first word is exactly FX_MASK_FIXED plus bits
 * of FX_MASK_FREE every value it computes is fx_frame_ps's, in the same
 * statements: the coverage test against the rect, U and V, fx_alpha_only,
 * fx_sprite_out's alpha test and FBA.
 *
 * Exact: the gate (rd__mask_spec_why, pure) takes fx_frame_ps's keys
 * (RGBA8, no destination read, single-sampled) and DrawCBs of that form.  A
 * start-up self-test (rd__mask_spec_selftest) draws the mask both ways from
 * a random source over a random destination at SCENE's own size and scale,
 * 1x, 2x and the Pixel's 2.812 x 2.411, five DrawCB forms each, and
 * compares every byte; any difference keeps fx_frame_ps.
 *
 * Where: every backend where fx_frame_ps and the module are made and the
 * self-test passes (the fx plan, the tile-based class); off for a start
 * after a lost one (ICO_LOSS_ROW).  ICO_RD_MASK_SPEC=0|1|sabotage (the
 * tests' switch, no config key): sabotage gives the self-test's twin arm
 * another alpha in its first band, so it must refuse. */
#ifndef PORT_RENDER_RD_MASK_SPEC_H
#define PORT_RENDER_RD_MASK_SPEC_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct IcoDrawCB;

#ifndef RD_MASK_SPEC_DEFAULT
#define RD_MASK_SPEC_DEFAULT 1
#endif

#define RD_MASK_SPEC_NAME "fx_mask_ps"

/* fx_sprite.hlsl FX_MASK_FIXED and FX_MASK_FREE: the flags the module holds
 * set, and those it reads from DrawCB.mode.x; every other flag held clear */
#define RD_MASK_SPEC_FIXED ((uint32_t)RD_FXF_TEXTURED | (uint32_t)RD_FXF_ALPHA_ONLY)
#define RD_MASK_SPEC_FREE                                                                          \
    ((3u << RD_FXF_TFX_SHIFT) | (uint32_t)RD_FXF_TCC | (uint32_t)RD_FXF_LINEAR |                   \
     (uint32_t)RD_FXF_CLAMP_S | (uint32_t)RD_FXF_CLAMP_T | (uint32_t)RD_FXF_PABE |                 \
     (uint32_t)RD_FXF_FBA)

/* why a mask kept fx_frame_ps (the 10 s line, --stats) */
enum {
    RD_MASK_SPEC_WHY_NONE = 0, /* drawn by fx_mask_ps */
    RD_MASK_SPEC_WHY_OFF,      /* ICO_RD_MASK_SPEC=0, the build's default 0, the loss ladder,
                                  the bench */
    RD_MASK_SPEC_WHY_MODULE,   /* no module in the shader table */
    RD_MASK_SPEC_WHY_TEST,     /* its self-test failed or has not run */
    RD_MASK_SPEC_WHY_KEY,      /* not fx_frame_ps's key (another entry, a format, a destination
                                  read, a multisampled pass) */
    RD_MASK_SPEC_WHY_FLAGS,    /* a flag fx_mask_ps holds (above 1x, a blend, DATE, ...) */
    RD_MASK_SPEC_WHY_PIPE,     /* its pipeline not made */
    RD_MASK_SPEC_WHY_COUNT
};

const char *rd__mask_spec_why_text(int why);
/* ICO_RD_MASK_SPEC: -1 unset, 0, 1, 2 sabotage; env NULL reads the
 * environment, else parses env */
int rd__mask_spec_env(const char *env);

/* the DrawCB and key against fx_mask_ps's constants, pure */
int rd__mask_spec_why(const struct IcoDrawCB *cb, const RdPipeKeyInt *key);
/* the twin: fs RD_FS_FX_MASK, every other field the same */
RdPipeKeyInt rd__mask_spec_twin(const RdPipeKeyInt *k);
/* the start-up set: the twin of every alpha-alone fx_frame_ps key
 * (no blend) in out[0, n0), where the module is made */
uint32_t rd__mask_spec_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0);

/* rd_fx_plan.c fxDraw, for the alpha alone's draw: the pipeline and key to
 * draw with (fx_mask_ps's where taken, else general and key), counted */
RhiPipeline rd__mask_spec_pipe(const struct IcoDrawCB *cb, const RdPipeKeyInt *key,
                               RhiPipeline general, RdPipeKeyInt *spec, const RdPipeKeyInt **use);

bool rd__mask_spec_on(void);
/* the bench's switch: 0 off, 1 on (behind the module and the self-test), -1
 * the environment's and the default again */
void rd__mask_spec_force(int v);

void rd__mask_spec_init(void);
void rd__mask_spec_shutdown(void);
bool rd__mask_spec_selftest(void);
int rd__mask_spec_test_state(const char **words);

void rd__mask_spec_line(void);
void rd__mask_spec_counts(uint64_t *taken, uint64_t *seen, int *lastWhy);
void rd__mask_spec_replay(uint32_t *taken, uint32_t *seen);

#ifdef __cplusplus
}
#endif

#endif
