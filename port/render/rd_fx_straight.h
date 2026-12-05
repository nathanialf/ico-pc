/* rd_fx_straight.h: the aura's paste drawn whole and the motion blur by
 * straight-line entries of their own over the texels whose taps lie inside
 * the source (port/render/rd_fx_straight.c; port/shaders/fx_straight.hlsl;
 * docs/port/RENDER_PERF_2.md, "Straight-line entries").
 *
 * Why.  On the Pixel 4 XL (Adreno 640, Enhanced, SCENE 3042 x 1440) the
 * forms that won were larger but lost their loops and branches: the glow's
 * WORK2 into WORK0 at fixed taps (fx_box9x13_ps: no loop, 117 constant-
 * offset loads) and the softening's SCENE into AA0 by per-scale unrolled
 * entries.  Both full-target blended sprites here still run the general
 * module's control flow at every texel of SCENE: fx_blend_ps (the aura's
 * paste drawn whole: 125 conditional branches, two loops for the above-1x
 * kernels it never takes there, 352 blocks) and the motion blur's entries
 * (fx_mblur_gather_ps 87 branches, 241 blocks; fx_mblur_ps 66, 185),
 * counted from the pinned DXC's SPIR-V.
 *
 * What.  Two entries (fx_straight.hlsl), each compiled alone and each one
 * basic block: no loop, no branch, no discard, every texel load at a
 * constant offset from one base texel:
 *   fx_straight_aura_ps   for the DrawCB fx_blend_ps draws the aura's paste
 *       whole with (FEED128 over SCENE: flags 0x1099 on the phone, a work
 *       buffer's source, so the GS's own bilinear): TEXTURED, MODULATE, TCC,
 *       LINEAR, ABE, DST, an RGBA32 texel, no alpha test, ALPHA 0x44
 *       (rc40: "flags 0x1099, alpha 128, ALPHA register 0x44"), COLCLAMP on.
 *   fx_straight_mblur_ps  for the motion blur's DrawCB: the same flags, TEXA
 *       word 0x100 (RGB24, mode 0), ALPHA 0x64, COLCLAMP on (rc40: "flags
 *       0x1099, TEXA word 0x100, FIX 36").
 * Each the GS bilinear's four taps by four loads at offsets (0, 0) to (1, 1).
 * CLAMP_S, CLAMP_T, PABE and FBA may be either (inside, the addressing is
 * the identity under both; PABE and FBA are arithmetic in the entry).  The
 * entry draws only the destination texels rd__fx_straight_inside proves
 * covered by the sprite with every tap inside the source and its TEX0 size
 * (computed from the DrawCB and the bound FrameCB with a margin for the
 * GPU's float steps), under a scissor; the rest of the sprite is drawn by
 * the entry that took it (fx_blend_ps; fx_mblur_gather_ps, fx_mblur_direct_ps
 * or fx_mblur_ps) under scissors in the same pass, as rd_fx_box.c splits
 * the glow's reduction.  The entries compute those entries' integers in
 * their order, so the bytes are the same.
 *
 * Exact.  A start-up self-test (rd__fx_straight_selftest) makes the modules
 * (nothing of them exists on the device before it), then per entry draws
 * the sprite three times into the same random destination (the replaced
 * entry whole, the split, the replaced entry whole again: a reference that
 * does not give its own bytes twice is no verdict) at the Pixel 4 XL's
 * 3.75 x 3.214 and at 2x, three DrawCB forms each, and compares every byte;
 * the inside must hold texels.  Default on (exact) on every backend whose
 * shader table holds the modules; off for a start after a lost one
 * (ICO_LOSS_ROW).  ICO_RD_FX_STRAIGHT=0|1|sabotage (the tests' switch, no
 * config key): sabotage gives the split's first band another RGBAQ, so the
 * test must refuse. */
#ifndef PORT_RENDER_RD_FX_STRAIGHT_H
#define PORT_RENDER_RD_FX_STRAIGHT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct IcoDrawCB;
struct Replay;

#ifndef RD_FX_STRAIGHT_DEFAULT
#define RD_FX_STRAIGHT_DEFAULT 1
#endif

enum { RD_FXS_AURA = 0, RD_FXS_MBLUR, RD_FXS_COUNT };

#define RD_FXS_AURA_NAME "fx_straight_aura_ps"
#define RD_FXS_MBLUR_NAME "fx_straight_mblur_ps"

/* fx_straight.hlsl FXS_AURA_FLAGS, FXS_MBLUR_FLAGS: the flags each entry
 * holds; RD_FXS_FREE the ones it reads (or ignores) at run time */
#define RD_FXS_AURA_FLAGS                                                                          \
    ((uint32_t)RD_FXF_TEXTURED | (uint32_t)RD_FXF_TCC | (uint32_t)RD_FXF_LINEAR |                  \
     (uint32_t)RD_FXF_ABE | (uint32_t)RD_FXF_DST)
#define RD_FXS_MBLUR_FLAGS RD_FXS_AURA_FLAGS
#define RD_FXS_FREE                                                                                \
    ((uint32_t)RD_FXF_CLAMP_S | (uint32_t)RD_FXF_CLAMP_T | (uint32_t)RD_FXF_PABE |                 \
     (uint32_t)RD_FXF_FBA)
#define RD_FXS_AURA_REG 0x44u    /* ALPHA (Cs - Cd) As + Cd */
#define RD_FXS_MBLUR_REG 0x64u   /* ALPHA (Cs - Cd) FIX + Cd */
#define RD_FXS_MBLUR_TEXA 0x100u /* TEXFMT RGB24 << 8, TEXA mode 0 */

/* why a sprite the replaced entry drew was not split (the 10 s line, --stats) */
enum {
    RD_FXS_WHY_NONE = 0, /* its inside drawn by the straight-line entry */
    RD_FXS_WHY_OFF,      /* ICO_RD_FX_STRAIGHT=0, the default 0, the bench's variant, the ladder */
    RD_FXS_WHY_TEST,     /* its self-test has not passed (or its module is not in the table) */
    RD_FXS_WHY_KEY,      /* a multisampled pass */
    RD_FXS_WHY_FLAGS,    /* a flag the entry holds otherwise */
    RD_FXS_WHY_TEXA,     /* another texel format or TEXA word */
    RD_FXS_WHY_BLEND,    /* another ALPHA register, or COLCLAMP off */
    RD_FXS_WHY_ATEST,    /* the alpha test on */
    RD_FXS_WHY_SCALE,    /* the source's scale not set, or the target not above 1x on both axes */
    RD_FXS_WHY_FRAME,    /* the bound FrameCB not among the last 16 this file saw made */
    RD_FXS_WHY_INSIDE,   /* no destination texel with every tap inside, or not one run */
    RD_FXS_WHY_PIPE,     /* its pipeline not made */
    RD_FXS_WHY_COUNT
};

const char *rd__fx_straight_why_text(int why);
const char *rd__fx_straight_entry_name(int e);
/* the slot of entry e (RD_FS_FX_STRAIGHT_AURA, RD_FS_FX_STRAIGHT_MBLUR) */
int rd__fx_straight_fs(int e);
/* the entry name of a slot of this file, else NULL (rd_pipeline.c keyFsName) */
const char *rd__fx_straight_fs_name(int fs);

/* ICO_RD_FX_STRAIGHT: -1 unset, 0, 1, 2 sabotage; env NULL reads the
 * environment, else parses env */
int rd__fx_straight_env(const char *env);

/* which entry would replace the draw of the entry in use (key fs, the
 * DrawCB's form word aux0.x), -1 none: the aura's for fx_blend_ps, the
 * motion blur's for fx_mblur_ps, fx_mblur_gather_ps, fx_mblur_direct_ps and
 * fx_mblur_forms_ps with its direct taps (word mbfDirect), pure */
int rd__fx_straight_entry_of(int fs, uint32_t formWord, uint32_t mbfDirect);
/* the DrawCB against entry e's constants, pure */
int rd__fx_straight_why(int e, const struct IcoDrawCB *cb);

/* the FrameCB the replay binds, as fx_straight.hlsl reads it: origin
 * (g_origin.xy), the target's texels per GS pixel (g_z.yz) and a Full pixel
 * crop's left-out texels (g_vpo.z) */
typedef struct RdFxsView {
    float originX, originY;
    float sx, sy;
    float vpo;
} RdFxsView;

/* The destination texels (dw x dh) entry e draws: covered by the sprite and
 * both taps of the GS bilinear on each axis ((su - 8) >> 4 and the next)
 * inside the source's asz
 * texels and, with the crop's whole texels added, its TEX0 size lsz, each
 * quantity taken over the GPU's float steps' reach with a margin; false when
 * none or not one run on an axis.  Pure. */
bool rd__fx_straight_inside(int e, const struct IcoDrawCB *cb, const RdFxsView *v, uint32_t dw,
                            uint32_t dh, RhiRect *in);

/* rd_replay.c rd__frame_group_ex: the FrameCB just made, its uniform */
void rd__fx_straight_frame_note(RdUniform u, const RdFxsView *v);
/* the view of the FrameCB u, the newest made with its group and offset;
 * false when it is not among the last 16 made (rd_glow_straight.c too) */
bool rd__fx_straight_view(RdUniform u, RdFxsView *v);

/* rd_replay.c doBlurSpriteDraw, in place of its draw: where the entry in use
 * (use, pipe) is one the straight-line entries replace and the gate holds,
 * its inside drawn by the entry and the rest by pipe under scissors within
 * the replay's own (r->sc, set again after), true; else nothing drawn,
 * false (the caller draws as before) */
bool rd__fx_straight_draw(struct Replay *r, RhiCommandList cl, const struct IcoDrawCB *cb,
                          const RdPipeKeyInt *use, RhiPipeline pipe, const RdTargetRec *tc,
                          RdUniform draw, RhiBindGroup g2);

/* the twins of the start-up set's keys of the replaced entries, where on */
uint32_t rd__fx_straight_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint32_t n0);

/* rd_aura_lean.c's self-test: entry e's self-test cases (fx_blend_ps or
 * fx_mblur_ps whole against the split, every byte) with the split's inside
 * drawn by slot fs (its module made by the caller); sabotage gives the
 * split's first band another RGBAQ.  True passed; words what was found */
bool rd__fx_straight_check_inside(int e, int fs, bool sabotage, char *words, size_t size);
/* entry e in force: asked, its module made, its self-test passed */
bool rd__fx_straight_on(int e);
/* the bench's switch for entry e: 0 off, 1 on (behind the self-test), -1
 * back to the environment's and the default */
void rd__fx_straight_force(int e, int v);

/* rd_lamps.c: init (nothing on the device), the self-test (the modules made
 * there), the 10 s line, shutdown */
void rd__fx_straight_init(void);
bool rd__fx_straight_selftest(void);
void rd__fx_straight_line(void);
void rd__fx_straight_shutdown(void);
/* 0 not run, 1 passed, 2 failed or not run with a reason; the words */
int rd__fx_straight_test_state(int e, const char **words);

/* entry e's run: sprites split, seen (drawn by an entry it replaces), the
 * texels by it and beside it, the last reason one was not split */
void rd__fx_straight_counts(int e, uint64_t *taken, uint64_t *seen, uint64_t *inTexels,
                            uint64_t *restTexels, int *lastWhy);
/* the tool's --stats line of entry e: "fx straight aura|mblur on|off
 * (self-test WORDS): T of S split, I texels by NAME, R beside it[; last kept
 * whole: WHY]" */
void rd__fx_straight_text(int e, char *out, size_t size);

#ifdef __cplusplus
}
#endif

#endif
