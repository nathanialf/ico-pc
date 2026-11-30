/* rd_fx_plain.h: a staticBlur sprite that neither blends nor reads its
 * destination drawn by its own entry, fx_plain_ps (port/render/rd_fx_plain.c;
 * docs/port/RENDER_PERF.md, "Sprites without a blend by their own entry").
 *
 * The glow's second step reads WORK2 (SCENE's size and scale where the glow
 * fold is off: the tile-based class) into WORK0 at the PS2's size by
 * fx_sprite_ps's above-1x area box, about 7 x 13 WORK2 texels a WORK0 texel
 * on the Pixel 4 XL, in every glow picture of the opening; the eye blur's
 * first sprite and the aura's FEED128 copy are the same kind of draw.
 * fx_sprite_ps (9,696 SPIR-V words on the integration build) holds the
 * destination read, the GS blend's arithmetic, DATE and the fades fold
 * besides the texel's path.  fx_plain_ps (fx_sprite.hlsl ICO_FX_PLAIN) is
 * fx_sprite_ps with ABE, DST, DATE, DATM and FOLD held clear, every other
 * word read at run time as fx_sprite_ps reads it (the kernels, the GS
 * bilinear or nearest, TEXA, the texture function, the alpha test, FBA), so
 * for a DrawCB of that form every value is fx_sprite_ps's, in the same
 * statements.
 *
 * Exact: the gate (rd__fx_plain_why, pure) takes fx_sprite_ps's UNORM keys
 * (RGBA8, no destination read, single-sampled; the UINT twin is not taken)
 * and such DrawCBs.  A start-up self-test (rd__fx_plain_selftest) draws five
 * forms both ways from a random source at 3.75 x 3.214 (the Pixel 4 XL's
 * WORK2) and at 2x into targets at scale 1, and compares every byte.
 * Every backend where the module is made; off on the loss ladder's rung.
 * ICO_RD_FX_PLAIN=0|1|sabotage (the tests' switch, no config key):
 * sabotage gives the twin's first band another RGBAQ, so it must refuse. */
#ifndef PORT_RENDER_RD_FX_PLAIN_H
#define PORT_RENDER_RD_FX_PLAIN_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct IcoDrawCB;

#ifndef RD_FX_PLAIN_DEFAULT
#define RD_FX_PLAIN_DEFAULT 1
#endif

#define RD_FX_PLAIN_NAME "fx_plain_ps"

/* fx_sprite.hlsl FX_PLAIN_FREE: the flags the module reads from
 * DrawCB.mode.x; every other flag (ABE, DST, DATE, DATM, FOLD and the
 * frame-size forms') held clear */
#define RD_FX_PLAIN_FREE                                                                           \
    ((uint32_t)RD_FXF_TEXTURED | (3u << RD_FXF_TFX_SHIFT) | (uint32_t)RD_FXF_TCC |                 \
     (uint32_t)RD_FXF_LINEAR | (uint32_t)RD_FXF_CLAMP_S | (uint32_t)RD_FXF_CLAMP_T |               \
     (uint32_t)RD_FXF_PABE | (uint32_t)RD_FXF_FBA | (uint32_t)RD_FXF_ABOVE1X)

/* why a sprite without a blend kept fx_sprite_ps (the 10 s line, --stats) */
enum {
    RD_FX_PLAIN_WHY_NONE = 0, /* drawn by fx_plain_ps */
    RD_FX_PLAIN_WHY_OFF,      /* ICO_RD_FX_PLAIN=0, the build's default 0, the loss ladder,
                                  the bench */
    RD_FX_PLAIN_WHY_MODULE,   /* no module in the shader table */
    RD_FX_PLAIN_WHY_TEST,     /* its self-test failed or has not run */
    RD_FX_PLAIN_WHY_KEY,      /* not fx_sprite_ps's key (another entry, a format, a destination
                                  read, a multisampled pass) */
    RD_FX_PLAIN_WHY_FLAGS,    /* a flag fx_plain_ps holds clear (a blend, the destination read,
                                  DATE, the fades fold) */
    RD_FX_PLAIN_WHY_PIPE,     /* its pipeline not made */
    RD_FX_PLAIN_WHY_COUNT
};

const char *rd__fx_plain_why_text(int why);
/* ICO_RD_FX_PLAIN: -1 unset, 0, 1, 2 sabotage; env NULL reads the
 * environment, else parses env */
int rd__fx_plain_env(const char *env);

/* the DrawCB and key against fx_plain_ps's constants, pure */
int rd__fx_plain_why(const struct IcoDrawCB *cb, const RdPipeKeyInt *key);
/* the twin: fs RD_FS_FX_PLAIN, every other field the same */
RdPipeKeyInt rd__fx_plain_twin(const RdPipeKeyInt *k);
/* the start-up set: the twin of every fx_sprite_ps key without a blend in
 * out[0, n0), where the module is made */
uint32_t rd__fx_plain_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0);

/* rd_replay.c doBlurSpriteDraw, after rd_reduce_spec.c's and
 * rd_mblur_spec.c's: the pipeline and key to draw with (fx_plain_ps's where
 * taken, else general and *use as they were); a sprite another entry took
 * is not counted */
RhiPipeline rd__fx_plain_pipe(const struct IcoDrawCB *cb, const RdPipeKeyInt *key,
                              RhiPipeline general, RdPipeKeyInt *spec, const RdPipeKeyInt **use);

bool rd__fx_plain_on(void);
/* the bench's switch: 0 off, 1 on (behind the module and the self-test), -1
 * the environment's and the default again */
void rd__fx_plain_force(int v);

void rd__fx_plain_init(void);
void rd__fx_plain_shutdown(void);
bool rd__fx_plain_selftest(void);
int rd__fx_plain_test_state(const char **words);

void rd__fx_plain_line(void);
void rd__fx_plain_counts(uint64_t *taken, uint64_t *seen, int *lastWhy);
void rd__fx_plain_replay(uint32_t *taken, uint32_t *seen);

#ifdef __cplusplus
}
#endif

#endif
