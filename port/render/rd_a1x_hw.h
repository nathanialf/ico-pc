/* rd_a1x_hw.h: a textured screen draw above 1x (the softening's SCENE into
 * AA0) drawn by its own entry, sprite_a1x_ps (port/render/rd_a1x_hw.c;
 * docs/port/RENDER_PERF.md, "Screen draws above 1x by their own entry").
 *
 * gsb_antiAlias's first sprite (rd_post.c postAaDownsample, list 10) reads
 * SCENE into AA0, a work buffer at the PS2's size, by sprite_ps's above-1x
 * kernel (sprite.hlsl sprite_above1x: the area box, its x axis by bilinear
 * pairs under DF_A1X_PAIRS, rd_aa0_pairs.c).  On the Pixel 4 XL's release
 * candidate bench that draw not drawn took 7.9 ms off a 73.6 ms picture.
 * sprite_a1x_ps (sprite.hlsl ICO_SPRITE_A1X, and _nodual) is sprite_ps
 * with DATE, the GS's levels (gs_sample's DF_GS_LOD branches) and the fades
 * fold left out, the kernels, the pairs, TEXA, the texture function, the
 * alpha test and the outputs kept, each on the same run-time words: so for
 * a DrawCB with DF_TEXTURED and DF_ABOVE1X and none of RD_A1X_HW_HELD each
 * value is sprite_ps's, in the same statements, the loads form and the
 * pairs form alike.
 *
 * Exact: the gate takes sprite_ps's keys of rd_soft_hw.h's form and such
 * DrawCBs; a note waits for its bind as rd_soft_hw.c's.  A start-up
 * self-test (rd__a1x_hw_selftest) draws five forms both ways from a random
 * source at the Pixel 4 XL's SCENE size into an AA0-sized target and at 2x,
 * through the screen planner's passes, and compares every byte: the box by
 * loads, the box with pairs, nearest DECAL with FBA, the B-spline, an alpha
 * test with a TEXA word over a LERP As blend.  Any difference keeps
 * sprite_ps.  Every backend where the module is made; the _nodual build
 * without dual-source blending; off on the loss ladder's rung.
 * ICO_RD_A1X_HW=0|1|sabotage (the tests' switch, no config key): sabotage
 * gives the twin's first band FBA, so it must refuse. */
#ifndef PORT_RENDER_RD_A1X_HW_H
#define PORT_RENDER_RD_A1X_HW_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct IcoDrawCB;
struct Replay;

#ifndef RD_A1X_HW_DEFAULT
#define RD_A1X_HW_DEFAULT 1
#endif

#define RD_A1X_HW_NAME "sprite_a1x_ps"
#define RD_A1X_HW_NAME_NODUAL "sprite_a1x_ps_nodual"

/* the DrawCB.mode.x flags whose code sprite_a1x_ps leaves out (each must
 * be 0): DATE, the GS's levels, the fades fold, the planes, AA1; ABOVE1X,
 * A1X_PAIRS and the TEXA clamps are read at run time */
#define RD_A1X_HW_HELD                                                                             \
    ((uint32_t)ICO_DF_DATE | (uint32_t)ICO_DF_DATM | (uint32_t)ICO_DF_DATE_DST |                   \
     (uint32_t)ICO_DF_GS_LOD | (uint32_t)ICO_DF_GS_BILINEAR_GRID | (uint32_t)ICO_DF_FOLD |         \
     (uint32_t)ICO_DF_PLANE | (uint32_t)ICO_DF_AA1_FULL | (uint32_t)ICO_DF_AA1_MSB_SET |           \
     (uint32_t)ICO_DF_AA1_MSB_CLEAR)

/* why a screen draw above 1x kept sprite_ps (the 10 s line, --stats) */
enum {
    RD_A1X_HW_WHY_NONE = 0, /* drawn by sprite_a1x_ps */
    RD_A1X_HW_WHY_OFF,      /* ICO_RD_A1X_HW=0, the default 0, the loss ladder, the bench */
    RD_A1X_HW_WHY_MODULE,   /* no sprite_a1x_ps module in the shader table */
    RD_A1X_HW_WHY_TEST,     /* its self-test failed or has not run */
    RD_A1X_HW_WHY_KEY,      /* not a key of the form (a depth test or write, a mask, a
                                stencil, an AFAIL split, another build, a multisampled pass) */
    RD_A1X_HW_WHY_FLAGS,    /* a flag whose code the module leaves out (DATE, the GS's levels,
                                the fades fold, the planes, AA1) */
    RD_A1X_HW_WHY_PIPE,     /* its pipeline not made */
    RD_A1X_HW_WHY_DRAW,     /* noted, but its bind never came (another path drew it) */
    RD_A1X_HW_WHY_COUNT
};

const char *rd__a1x_hw_why_text(int why);

/* ICO_RD_A1X_HW: -1 unset, 0, 1, 2 sabotage; env NULL reads the
 * environment, else parses env */
int rd__a1x_hw_env(const char *env);

/* the gate, pure: whether key is of the form (rd_soft_hw.h
 * rd__soft_hw_key_ok's), and whether the DrawCB's first word leaves every
 * left-out code path off (DF_TEXTURED and DF_ABOVE1X set, none of
 * RD_A1X_HW_HELD) */
bool rd__a1x_hw_key_ok(const RdPipeKeyInt *key);
int rd__a1x_hw_flags_why(uint32_t mode0);
/* whether the DrawCB's first word is a textured draw's above 1x (the draws
 * the entry counts as seen) */
bool rd__a1x_hw_wanted_draw(uint32_t mode0);
/* the twin with another of its entries (rd_a1x_form.c: one a form), every
   other field the same */
RdPipeKeyInt rd__a1x_hw_twin_fs(const RdPipeKeyInt *general, RdFsId fs);
/* the twin: fs RD_FS_SPRITE_A1X, every other field the same */
RdPipeKeyInt rd__a1x_hw_twin(const RdPipeKeyInt *general);

/* the start-up set: the twin of every key in out[0, n0) of the form and of
 * the passes the two-pass blend makes of each, where the module is made */
uint32_t rd__a1x_hw_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0);

/* rd_pixel_plan.c rd__fill_draw_cb_extra: a textured draw above 1x by
 * sprite_ps
 * counted, and noted where the gate takes it */
void rd__a1x_hw_note(const RdPipeKeyInt *key, const struct IcoDrawCB *cb);
/* rd_pipeline.c rd__set_pipeline: the noted key's bind turned to the twin */
RhiPipeline rd__a1x_hw_turn(RhiPipeline p, const RdPipeKeyInt *k);

bool rd__a1x_hw_on(void);
/* the bench's switch: 0 off, 1 on (behind the module and the self-test),
 * -1 the environment's and the default again */
void rd__a1x_hw_force(int v);

void rd__a1x_hw_init(void);
void rd__a1x_hw_shutdown(void);
bool rd__a1x_hw_selftest(void);
int rd__a1x_hw_test_state(const char **words);

void rd__a1x_hw_line(void);
void rd__a1x_hw_counts(uint64_t *taken, uint64_t *seen, int *lastWhy);
void rd__a1x_hw_replay(uint32_t *taken, uint32_t *seen);

#ifdef __cplusplus
}
#endif

#endif
