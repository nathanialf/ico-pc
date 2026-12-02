/* rd_fx_box.h: the glow's WORK2 into WORK0 above 1x by the area box over a
 * fixed window of taps, fx_box9x13_ps (port/render/rd_fx_box.c;
 * port/shaders/box_fixed.hlsli; docs/port/RENDER_PERF.md, "The glow's
 * reduction at fixed taps").
 *
 * The phone (rc38, the two opening lamp frames, baselines 90.6 and 69.9 ms):
 * "the glow: the reduction of WORK2 into WORK0 not drawn" -12.8 and -13.5 ms,
 * the largest piece of the glow's chain.  What a fragment does today
 * (fx_plain_ps, the plain row's flags 0x2179: TEXTURED, TCC, LINEAR, the
 * clamps, PABE, ABOVE1X, MODULATE at RGBAQ 128): WORK0 is 408 x 128 texels
 * at scale 1, WORK2 3040 x 1440 (the GS frame 816 x 448 at 3.75 x 3.214,
 * Full pixel's 2.67 columns a side cut), so a WORK0 texel's box is 7.5 x
 * 11.25 WORK2 texels (steps 240 x 360 in 32nds): 8 or 9 taps across by 12
 * or 13 down, about 106 Loads a texel, 5.5 M a picture; each tap through
 * two nested loops with a loop counter, fx_axis's clamp or repeat on each
 * coordinate (the crop added and taken off), TEXA's test, and a computed
 * address; per row one vector integer divide, one more at the end.
 *
 * fx_box9x13_ps (fx_sprite.hlsl ICO_FX_BOX) is fx_plain_ps with the texel
 * the same box over a window of 9 x 13 taps at immediate offsets from one
 * base texel, the rows written out (box_fixed.hlsli; the taps past a row's
 * or column's count weigh 0): no loop, no addressing and no TEXA between the
 * loads.  Its arithmetic is the loops' (integers, the same roundings), so
 * the bytes are the same wherever every tap of the window is read at its
 * own texel: where the addressing is the identity.  The CPU therefore draws
 * the sprite in two parts in the same pass (rd__fx_box_draw): the
 * destination's texels whose windows lie inside the source and its TEX0
 * size (rd__fx_box_inside, computed from the DrawCB with a margin for the
 * GPU's float steps) by fx_box9x13_ps under a scissor, the rest (the edge
 * columns and rows) by fx_plain_ps under theirs.  No run-time arm of another
 * form in the module.
 *
 * Exact.  A start-up self-test (rd__fx_box_selftest) draws three forms of
 * the sprite both ways (fx_plain_ps whole; the split) from a random source
 * at the glow's 3.75 x 3.214 with WORK0's 3.5 GS rows a texel, and at 2x,
 * and compares every byte; the interior must hold texels (the path ran).
 * Every backend whose shader table holds the module; off on the loss
 * ladder's rung.  ICO_RD_FX_BOX=0|1|sabotage (the tests' switch, no config
 * key): sabotage gives the split's first band another RGBAQ, so the test
 * must refuse. */
#ifndef PORT_RENDER_RD_FX_BOX_H
#define PORT_RENDER_RD_FX_BOX_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct IcoDrawCB;
struct Replay;

#ifndef RD_FX_BOX_DEFAULT
#define RD_FX_BOX_DEFAULT 1
#endif

#define RD_FX_BOX_NAME "fx_box9x13_ps"
/* box_fixed.hlsli GS_BOX_WINDOW_9X13: the window's taps across and down */
#define RD_FX_BOX_NX 9
#define RD_FX_BOX_NY 13

/* fx_sprite.hlsl FX_BOX_FREE: the flags the module reads from DrawCB.mode.x
 * (TEXTURED and ABOVE1X held set) */
#define RD_FX_BOX_FREE                                                                             \
    ((3u << RD_FXF_TFX_SHIFT) | (uint32_t)RD_FXF_TCC | (uint32_t)RD_FXF_LINEAR |                   \
     (uint32_t)RD_FXF_CLAMP_S | (uint32_t)RD_FXF_CLAMP_T | (uint32_t)RD_FXF_PABE |                 \
     (uint32_t)RD_FXF_FBA)
#define RD_FX_BOX_FIXED ((uint32_t)RD_FXF_TEXTURED | (uint32_t)RD_FXF_ABOVE1X)

/* why a sprite fx_plain_ps drew was not split (the 10 s line, --stats) */
enum {
    RD_FX_BOX_WHY_NONE = 0, /* its inside drawn by fx_box9x13_ps */
    RD_FX_BOX_WHY_OFF,      /* ICO_RD_FX_BOX=0, the build's default 0, the loss ladder, the bench */
    RD_FX_BOX_WHY_MODULE,   /* no module in the shader table */
    RD_FX_BOX_WHY_TEST,     /* its self-test failed or has not run */
    RD_FX_BOX_WHY_KEY,      /* not drawn by fx_plain_ps, or a multisampled pass */
    RD_FX_BOX_WHY_FLAGS,    /* not textured above 1x, or a flag the module holds clear */
    RD_FX_BOX_WHY_TEXA,     /* not an RGBA32 source */
    RD_FX_BOX_WHY_STEPS,    /* an axis not the box, or its taps past the window */
    RD_FX_BOX_WHY_TARGET,   /* the destination scaled or cropped, or its origin not known */
    RD_FX_BOX_WHY_INSIDE,   /* no destination texel whose window lies inside the source */
    RD_FX_BOX_WHY_PIPE,     /* its pipeline not made */
    RD_FX_BOX_WHY_COUNT
};

const char *rd__fx_box_why_text(int why);
/* ICO_RD_FX_BOX: -1 unset, 0, 1, 2 sabotage; env NULL reads the
 * environment, else parses env */
int rd__fx_box_env(const char *env);

/* the most taps an axis of the box has at step32 (common.hlsli gs_rs_count
 * at its worst phase) */
int rd__fx_box_taps(int step32);
/* the DrawCB and the key fx_plain_ps drew it with against the module's
 * constants and window, pure */
int rd__fx_box_why(const struct IcoDrawCB *cb, const RdPipeKeyInt *use);
/* The destination texels (a target at scale 1 without a crop, dw x dh,
 * XYOFFSET ox16, oy16 in 12.4) whose 9 x 13 windows lie where fx_texel's
 * addressing is the identity (inside the source's asz texels and its TEX0
 * size, the crop's whole texels added), each axis's su taken over the
 * GPU's float steps' reach (round, the crop's round) with a margin; the
 * sprite's own columns and rows only; false when there is none or the
 * columns or rows that qualify are not one run.  Pure. */
bool rd__fx_box_inside(const struct IcoDrawCB *cb, int32_t ox16, int32_t oy16, uint32_t dw,
                       uint32_t dh, RhiRect *in);
/* up to four rects of sc outside in (sc less in), each non-empty; their count */
uint32_t rd__fx_box_rest(RhiRect sc, RhiRect in, RhiRect out[4]);
/* the twin: fs RD_FS_FX_BOX, every other field the same */
RdPipeKeyInt rd__fx_box_twin(const RdPipeKeyInt *k);
/* the start-up set: the twin of every fx_plain_ps key in out[0, n0) */
uint32_t rd__fx_box_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0);

/* rd_replay.c doBlurSpriteDraw, in place of its draw: where fx_plain_ps
 * took the sprite (use) and the gate holds, its inside drawn by
 * fx_box9x13_ps and the rest by pipe under scissors inside the replay's own
 * (r->sc, set again after), true; else nothing drawn, false (the caller
 * draws as before).  draw: the sprite's DrawCB group, g2 its textures */
bool rd__fx_box_draw(struct Replay *r, RhiCommandList cl, const struct IcoDrawCB *cb,
                     const RdPipeKeyInt *use, RhiPipeline pipe, const RdTargetRec *tc,
                     RdUniform draw, RhiBindGroup g2);

bool rd__fx_box_on(void);
/* the bench's switch: 0 off, 1 on (behind the module and the self-test), -1
 * the environment's and the default again */
void rd__fx_box_force(int v);

void rd__fx_box_init(void);
void rd__fx_box_shutdown(void);
bool rd__fx_box_selftest(void);
int rd__fx_box_test_state(const char **words);

void rd__fx_box_line(void);
/* the run's sprites split, seen (drawn by fx_plain_ps), the destination
 * texels drawn by fx_box9x13_ps and by fx_plain_ps beside them, the last
 * reason one was not split */
void rd__fx_box_counts(uint64_t *taken, uint64_t *seen, uint64_t *inTexels, uint64_t *restTexels,
                       int *lastWhy);

#ifdef __cplusplus
}
#endif

#endif
