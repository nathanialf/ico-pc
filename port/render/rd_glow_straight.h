/* rd_glow_straight.h: the glow's paste, the glow's mask and the constant
 * fold by straight-line entries over their inside (port/render/rd_glow_straight.c;
 * port/shaders/glow_straight.hlsl; docs/port/RENDER_PERF_2.md, "The glow's
 * paste, its mask and the constant fold").
 *
 * Why.  On the Pixel 4 XL (Adreno 640, Enhanced, SCENE 3042 x 1440) the
 * forms that won were larger but lost their loops and branches.  Three
 * full-target sprites of the fx plan (rd_fx_plan.c fxDraw) still run a
 * specialised build with branches at every texel, counted from the pinned
 * DXC's SPIR-V:
 *   fx_paste_ps  the glow's paste, WORK3 over SCENE (1 x SCENE; on the lamp
 *                frames the paste measured 5.3 to 5.9 ms): 72 blocks, 26
 *                branches (U 22, P 4)
 *   fx_mask_ps   the glow's mask, SCENE's alpha into WORK2 (SCENE's size):
 *                276 blocks, 99 branches (U 94, P 4, D 1), 11 switches
 *   fx_const_ps  the constant fold (cleanUpFB's two sprites over SCENE, the
 *                aura's paste over rows proven alpha 0; 2 to 3 x SCENE): 13
 *                blocks, 6 branches (U 2, P 4)
 * The cases that occur, read from the 82 committed fixtures' commands (the
 * state before each staticBlur sprite, build-host's fxcases.py): the paste
 * 47 of 47 MODULATE with TCC, LINEAR, CLAMP on both axes, ALPHA 0x68 FIX
 * 128, FBA 0; the mask 47 of 47 MODULATE with TCC, LINEAR, CLAMP on both,
 * PABE 1, FBA 0, ATE with ATST LESS and AFAIL KEEP.
 *
 * What.  Three entries (glow_straight.hlsl), each the replaced entry's
 * statements for that case with every per-draw choice left to the gate:
 *   fx_paste_straight_ps  1 block, no branch, 4 loads at constant offsets
 *   fx_mask_straight_ps   3 blocks, 1 branch (the alpha test's discard,
 *                         data), 4 loads at constant offsets
 *   fx_const_straight_ps  1 block, no branch, no load
 *   the blur's steps     the paste's own module over fx_plain_ps's sprites (a
 *       work buffer copied into another, no blend): with FIX 128 the paste's
 *       colour is MODULATE's, and HIGHLIGHT with an A of 0 (the glow's
 *       steps) is MODULATE with an A of 128 (rd__glow_straight_blur_cb).
 *       No module of its own, one pipeline (the no-blend key)
 * The gate (rd__glow_straight_why): the replaced entry's own key (the spec
 * unit took the draw, so its constants hold) and, for the paste, MODULATE
 * with TCC, LINEAR, ALPHA 0x68; for the mask TCC, LINEAR, an RGBA32 source,
 * ATE with ATST LESS and AFAIL KEEP, a source scale set.  CLAMP_S, CLAMP_T,
 * FBA, PABE, FIX and AREF may be either way (the identity inside, or
 * arithmetic in the entry).  The entry draws the destination texels the CPU
 * proved covered by the sprite and, textured, with both taps of the GS
 * bilinear on each axis inside the source and its TEX0 size
 * (rd_fx_straight.c rd__fx_straight_inside; the constant fold's coverage by
 * rd__glow_straight_cover), under a scissor; the replaced entry draws the
 * rest under scissors in the same pass.
 *
 * Exact.  A start-up self-test (rd__glow_straight_selftest, its own check
 * after the straight-line entries' of rd_fx_straight.c in the lamps' list)
 * makes the modules, then per entry draws the sprite three times into one
 * random destination (the replaced entry whole, the split, whole again) at
 * the Pixel 4 XL's 3.75 x 3.214 and at 2x, three DrawCB forms each, and
 * compares every byte; the inside must hold texels.  Then the same at 1x
 * (Original), a verdict of its own for the pictures at 1x alone.  Default on (exact)
 * where the modules are in the table and the replaced entry is in force;
 * off for a start after a lost one (ICO_LOSS_ROW).
 * ICO_RD_GLOW_STRAIGHT=0|1|sabotage (the tests' switch, no config key):
 * sabotage gives the split's first band another RGBAQ, so it must refuse. */
#ifndef PORT_RENDER_RD_GLOW_STRAIGHT_H
#define PORT_RENDER_RD_GLOW_STRAIGHT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct IcoDrawCB;
struct Replay;
struct RdFxsView;

#ifndef RD_GLOW_STRAIGHT_DEFAULT
#define RD_GLOW_STRAIGHT_DEFAULT 1
#endif

enum { RD_GLS_PASTE = 0, RD_GLS_MASK, RD_GLS_CONST, RD_GLS_BLUR, RD_GLS_COUNT };

#define RD_GLS_PASTE_NAME "fx_paste_straight_ps"
#define RD_GLS_MASK_NAME "fx_mask_straight_ps"
#define RD_GLS_CONST_NAME "fx_const_straight_ps"

#define RD_GLS_PASTE_REG 0x68u /* ALPHA Cs FIX + Cd (RD_BLEND_CS_FIX_ADD_CD) */

/* why a sprite of a replaced entry was not split (the 10 s line, --stats) */
enum {
    RD_GLS_WHY_NONE = 0, /* its inside drawn by the straight-line entry */
    RD_GLS_WHY_OFF,    /* ICO_RD_GLOW_STRAIGHT=0, the default 0, the bench's variant, the ladder */
    RD_GLS_WHY_TEST,   /* its self-test has not passed (or its module is not in the table) */
    RD_GLS_WHY_KEY,    /* a multisampled pass, or the open pass's local read */
    RD_GLS_WHY_TFX,    /* not MODULATE with TCC and LINEAR */
    RD_GLS_WHY_TEXFMT, /* the mask's source not RGBA32 */
    RD_GLS_WHY_BLEND,  /* the paste's ALPHA register not 0x68 */
    RD_GLS_WHY_ATEST,  /* the mask's alpha test not ATST LESS with AFAIL KEEP */
    RD_GLS_WHY_SCALE,  /* a source scale unset, or the target below 1x on an axis */
    RD_GLS_WHY_TEST1,  /* a target at 1x: its self-test at 1x has not passed */
    RD_GLS_WHY_FRAME,  /* the bound frame constants not among the last 16 made */
    RD_GLS_WHY_INSIDE, /* no destination texel inside in one run */
    RD_GLS_WHY_SMALL,  /* a blur's step whose inside is no larger than the rest of it */
    RD_GLS_WHY_PIPE,   /* its pipeline not made */
    RD_GLS_WHY_COUNT
};

const char *rd__glow_straight_why_text(int why);
const char *rd__glow_straight_entry_name(int e);
/* the slot of entry e, and the entry a slot of this file names (NULL none) */
int rd__glow_straight_fs(int e);
const char *rd__glow_straight_fs_name(int fs);

/* ICO_RD_GLOW_STRAIGHT: -1 unset, 0, 1, 2 sabotage; env NULL reads the
 * environment, else parses env */
int rd__glow_straight_env(const char *env);

/* the entry that would replace a draw of slot fs (RD_FS_FX_PASTE,
 * RD_FS_FX_MASK, RD_FS_FX_CONST, RD_FS_FX_PLAIN), -1 none; pure */
int rd__glow_straight_entry_of(int fs);
/* the DrawCB against entry e's case, pure */
int rd__glow_straight_why(int e, const struct IcoDrawCB *cb);

/* the DrawCB the paste's module draws a blur's step by, from the one
 * fx_plain_ps takes (rd__glow_straight_why passed): the same integers.
 * Pure. */
void rd__glow_straight_blur_cb(const struct IcoDrawCB *cb, struct IcoDrawCB *out);
/* rd_replay.c doBlurSpriteDraw, beside rd__fx_straight_draw: a blur's step
 * (key k on fx_plain_ps, else false at once) as rd__glow_straight_draw */
bool rd__glow_straight_blur_draw(struct Replay *r, RhiCommandList cl, const struct IcoDrawCB *cb,
                                 const RdPipeKeyInt *k, RhiPipeline pipe, const RdTargetRec *tc,
                                 RdUniform draw, RhiBindGroup g2);

/* the constant fold's covered texels of a dw x dh target: the coverage test
 * of fx_sprite_ps for certain (each float step over its reach), one run an
 * axis; false when none.  Pure. */
bool rd__glow_straight_cover(const struct IcoDrawCB *cb, const struct RdFxsView *v, uint32_t dw,
                             uint32_t dh, RhiRect *in);

/* rd_fx_plan.c fxDraw, in place of its draw (not on the local read): the
 * pipeline of key k set and the frame, draw and g2 bound over the target
 * tc, the scissor sc in force.  Where entry e takes the sprite, the rest
 * drawn by the bound pipeline under scissors, the inside by the entry, sc
 * set again, true; else nothing drawn, false (the caller draws as before).
 * Only the replaced entries' sprites are counted. */
bool rd__glow_straight_draw(struct Replay *r, RhiCommandList cl, const struct IcoDrawCB *cb,
                            const RdPipeKeyInt *k, const RdTargetRec *tc, RhiRect sc,
                            RdUniform draw, RhiBindGroup g2);

/* the twins of the replaced entries' keys in out[0, n0), where on */
uint32_t rd__glow_straight_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0);

bool rd__glow_straight_on(int e);
/* the bench's switch for entry e: 0 off, 1 on (behind the self-test), -1
 * back to the environment's and the default */
void rd__glow_straight_force(int e, int v);

void rd__glow_straight_init(void);
bool rd__glow_straight_selftest(void);
void rd__glow_straight_line(void);
void rd__glow_straight_shutdown(void);
/* 0 not run, 1 passed, 2 failed or not run with a reason; the words */
int rd__glow_straight_test_state(int e, const char **words);

/* the tool's --stats line of entry e: "glow straight paste|mask|const|blur on|off
 * (self-test WORDS): T of S split, I texels by NAME, R beside it[; last
 * kept whole: WHY]" */
void rd__glow_straight_text(int e, char *out, size_t size);

#ifdef __cplusplus
}
#endif

#endif
