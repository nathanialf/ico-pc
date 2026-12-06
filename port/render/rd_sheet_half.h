/* rd_sheet_half.h: lists 4-6's sheets at reduced size (port/render/rd_sheet_half.c;
 * docs/port/WORK_BUFFERS.md, "Lists 4-6's sheets at reduced size").
 *
 * Why.  The Pixel 4 XL's rc bench (Enhanced, 3040x1440) prices lists 4-6
 * (the fog in list 4, then the smoke, spray and particle sheets the VU
 * programs draw over SCENE) at +5.4 to +15.6 ms on the boat (stage 42) and
 * +7.5 to +13.5 ms on stage 41, each a frame's step from list 3 to list 6.
 * The sheets cover large parts of the picture several times over: every
 * layer reads and writes SCENE's full 3042x1440.
 *
 * The form.  Each VU draw of lists 4-6 after the fog that blends into SCENE
 * by a lerp ((Cs - Cd) As + Cd, FIX or As) or an add (Cs As + Cd) is drawn
 * into a target of SCENE's size over RD_SHEET_HALF_DIV each way instead
 * (the "sheets target", a reserved slot below the display layer's,
 * BGRA8 with its own depth), whose colour holds C, what the sheets add,
 * and whose alpha holds T, how much of SCENE still shows through
 * (cleared to C 0, T 1).  The draw's colour blend is SCENE's own (the same
 * shaders, dual-source); the alpha takes T' = T (1 - f) for a lerp
 * (srcAlpha ZERO, dstAlpha ONE_MINUS_SRC1_ALPHA, f the factor the
 * dual-source output carries) and T' = T for an add.  Before anything else
 * touches SCENE (any other action, a refused draw, the end of list 6) the
 * target is composited: SCENE' = SCENE T + C, bilinear from the reduced
 * target (blit_copy_ps under the "Cd*A + Cs" single-output colour pass:
 * srcColor ONE, dstColor SRC_ALPHA, RGB written).  The target's depth is
 * SCENE's reduced at the span's first draw (depth_down_ps, the farthest of
 * each 2x2 block, RD_SHEET_HALF_DEPTH_FORM), so a sheet behind a solid edge
 * shows over half a reduced texel of it.
 *
 * What changes in the picture: the sheets' detail at a quarter of the
 * texels (soft edges on smoke and spray, most where they meet solid
 * edges), SCENE's alpha under them not written (the GS stores As where a
 * sheet lands), the per-layer clamp and rounding at 8 bits taken on C and T
 * apart.  Measured by the host A/B (rd_sheet_half_ab: the largest level
 * difference and the share of pixels over 2 levels, printed), not bounded.
 *
 * Refused (drawn into SCENE as before, the sheets so far composited first;
 * counted by reason): not SCENE (or another depth), DATE, a Z write,
 * blending off, a blend other than a lerp or an add (the subtractive, the
 * Cd*FIX + Cs and the Ad forms), a colour mask without RGB, a texture that
 * is a target, the exact blend or GS state as shader data (a destination
 * read), no dual-source blending (Mali and every *_nodual device keep
 * their single passes), MSAA, the temporal upscaler's jitter.
 *
 * Switch: off in every build (RD_SHEET_HALF_DEFAULT: its picture is not
 * within the owner's 2-level bound); on only where the tests ask, behind
 * its start-up self-test, under Vulkan alone; never on a start after
 * a lost one.  No config key: ICO_RD_SHEET_HALF=0|1|sabotage is the tests'
 * word.  Off, the replay takes today's path: no slot reserved, no key
 * added, no pass, no store kept (rd_sheet_half_test cpu, rd_sheet_half_off).
 * The rc bench's row "lists 4-6's sheets at full size (not reduced)" (or
 * the other way) prices the unit beside "the fog alone not drawn" and
 * "lists 4-6 without the fog not drawn".
 *
 * Self-test (rd__sheet_half_selftest, RD_CHECK_SHEET_HALF): a 16x16 RGBA8
 * picture of 4x4 blocks and an 8x8 sheets target of 2x2 blocks (C, T) are
 * cleared on the device, the composite drawn, read back and held to
 * SCENE T + C from the bilinear taps within RD_SHEET_HALF_TEST_BOUND levels
 * (the alpha unchanged).  Sabotage: the composite's source one reduced
 * texel to the right, which must fail.
 *
 * Lines:
 *   rd: sheet half: asked, held until its start-up self-test passes (...)
 *   rd: sheet half: on (self-test passed: ...)
 *   rd: sheet half: off for the run (self-test failed at texel ...)
 *   rd: sheet half: the sheets target WxH (SCENE's TWxTH over 2 each way),
 *       BGRA8 with depth                               (at each new size)
 *   rd: sheet half: a sheet drawn at full size: REASON (once a reason)
 *   window: sheet half: N sheets reduced in S spans (K composites); R at
 *       full size: REASON n, ...                       (the 10 s line)
 *   stats: sheet half on (self-test ...): N sheets reduced, R refused, K
 *       composites; refused by reason: ...             (--stats) */
#ifndef PORT_RENDER_RD_SHEET_HALF_H
#define PORT_RENDER_RD_SHEET_HALF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct Replay; /* rd_replay.h */

/* off in every build: the owner's ruling allows a reduced-size form only
 * where its picture stays within 2 levels everywhere, and the host A/B on
 * repo fixtures at the Pixel 4 XL's setting measured the largest level
 * difference at 20 (fx-lamps-opening) to 128 (fx-tile-2809) levels
 * (docs/port/WORK_BUFFERS.md, "Lists 4-6's sheets at reduced size") */
#define RD_SHEET_HALF_DEFAULT 0

/* the reduction: SCENE's texels per the sheets target's, each direction */
#define RD_SHEET_HALF_DIV 2u
/* the sheets target's colour: 8-bit fixed point (the blender clamps the
 * factor and each step as on SCENE), a format no GS draw on another target
 * has (its pipelines' blend is told apart by it) */
#define RD_SHEET_HALF_FORMAT RHI_FMT_BGRA8_UNORM
/* depth_down_ps's form for the target's depth: the farthest of the four */
#define RD_SHEET_HALF_DEPTH_FORM 2
/* the self-test's bound on a channel, levels: the filter's and the
 * blender's own rounding (lavapipe, Mesa 25.0.7: at most 1.77 levels from
 * the exact S T + C over the pattern, measured with this test) */
#define RD_SHEET_HALF_TEST_BOUND 2
/* the sheets target's slot: below the display layer's (rd_layer.h), out of
 * the temporaries' reach while the unit is asked */
#define RD_SHEET_HALF_SLOT (RD_MAX_TARGETS - 5)
/* the first list and the last whose sheets are taken */
#define RD_SHEET_HALF_LIST_FIRST 4
#define RD_SHEET_HALF_LIST_LAST 6

/* why a draw of lists 4-6 after the fog was drawn into SCENE (the 10 s
 * line, --stats); NONE taken */
enum {
    RD_SHH_WHY_NONE = 0,
    RD_SHH_WHY_TARGET,   /* not SCENE's colour, or a depth not SCENE's */
    RD_SHH_WHY_DATE,     /* DATE */
    RD_SHH_WHY_ZWRITE,   /* a Z write */
    RD_SHH_WHY_OPAQUE,   /* blending off */
    RD_SHH_WHY_BLEND,    /* not a lerp or an add */
    RD_SHH_WHY_MASK,     /* a colour mask without R, G and B */
    RD_SHH_WHY_READ,     /* its texture is a target */
    RD_SHH_WHY_DST,      /* the exact blend or GS state as shader data */
    RD_SHH_WHY_NODUAL,   /* no dual-source blending */
    RD_SHH_WHY_MSAA,     /* the MSAA epoch */
    RD_SHH_WHY_UPSCALER, /* the temporal upscaler's jitter */
    RD_SHH_WHY_DEVICE,   /* its target or a pipeline could not be made */
    RD_SHH_WHY_COUNT
};

const char *rd__sheet_half_why_text(int why);

/* a draw's facts for the gate (rd__sheet_half_why) */
typedef struct RdSheetHalfDraw {
    bool scene;       /* the colour is SCENE and the depth SCENE's or none */
    bool date;        /* DATE on */
    bool zwrite;      /* the Z write on */
    bool abe;         /* blending on */
    uint8_t blend;    /* RdBlend */
    uint8_t mask;     /* the colour mask (bits R G B A) */
    bool readsTarget; /* texturing on, its texture a target's view */
    bool dst;         /* the exact blend or GS state as shader data */
    bool nodual;      /* no dual-source blending */
    bool msaa;        /* the MSAA epoch's count above 1 */
    bool jitter;      /* the temporal upscaler's jitter */
} RdSheetHalfDraw;

/* the gate, pure: the first reason that holds, NONE when taken */
int rd__sheet_half_why(const RdSheetHalfDraw *d);

/* the sheets target's texture size over SCENE's tw x th, pure */
void rd__sheet_half_size(uint32_t tw, uint32_t th, uint32_t *w, uint32_t *h);

/* the pipeline rule, pure: a key drawn into the sheets target (its colour
 * RD_SHEET_HALF_FORMAT, a VU program, a lerp or an add) */
bool rd__sheet_half_key(const RdPipeKeyInt *k);
/* rd_pipeline.c, the blend state of every key: b's alpha (and its write
 * mask) for the sheets target where rd__sheet_half_key holds, else b
 * unchanged */
void rd__sheet_half_blend(const RdPipeKeyInt *k, RhiBlendState *b);
/* rd_pipeline.c rd__enumerate_reachable: the sheets target's twin of every
 * key of out[0, n) that a taken draw can make, where the unit is asked */
uint32_t rd__sheet_half_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n);
/* the composite's key (blit_copy_ps, or blit_ps without it, into SCENE's
 * format under the "Cd*A + Cs" single-output colour pass) */
RdPipeKeyInt rd__sheet_half_composite_key(void);

/* ICO_RD_SHEET_HALF: -1 unset, 0, 1, 2 sabotage (env NULL: the
 * environment's, read once; else env parsed) */
int rd__sheet_half_env(const char *env);
/* asked: the switch or the build's default, not on a start after a lost
 * one (said once) */
bool rd__sheet_half_asked(void);
/* in force: asked (or the bench's variant), Vulkan, the self-test passed */
bool rd__sheet_half_on(void);
/* the bench (rd_bench.c): 0 full size, 1 reduced (behind the self-test),
 * -1 back */
void rd__sheet_half_force(int v);
/* 0 not run, 1 passed, 2 failed or not run with a reason; words its line's */
int rd__sheet_half_test_state(const char **words);

/* rd_core.c rd__temp_target_alloc_ex: the slot past the temporaries' last
 * (RD_SHEET_HALF_SLOT while asked, else the display layer's first) */
int rd__sheet_half_temp_end(void);
/* rd_store_plan.c rd__store_plan_pass: a depth the plan leaves loaded and
 * stored (the sheets target's own; SCENE's up to the end of list 6 while
 * on: the reduced depth reads it where the plan saw a pass go on) */
bool rd__sheet_half_keeps_depth(uint32_t did);

/* rd_replay.c replayCmd, every command first: the fog noted; the sheets
 * so far composited before any other action */
void rd__sheet_half_cmd(struct Replay *r, const RdCmd *c);
/* rd_replay_vu.c rd__replay_vu, around the draw: enter decides, and when
 * taken points the state's colour and depth at the sheets target (true:
 * leave puts them back) */
bool rd__sheet_half_enter(struct Replay *r);
void rd__sheet_half_leave(struct Replay *r, bool taken);
/* rd_replay.c, the walk's end of list l: the sheets composited after list
 * 6 (or at the pass window's end) */
void rd__sheet_half_list_end(struct Replay *r, int l);

/* rd_lamps.c: this renderer's state (nothing made) */
void rd__sheet_half_init(void);
/* rd_start_checks.c RD_CHECK_SHEET_HALF: true when passed or not asked */
bool rd__sheet_half_selftest(void);

/* the 10 s line (rd_lamps.c rd_lamps_line) */
void rd__sheet_half_line(void);
/* --stats (rd_replay_tool.c) */
void rd__sheet_half_text(char *out, size_t size);
/* the run's counts since rd_init: draws reduced, refused, composites */
void rd__sheet_half_counts(uint64_t *taken, uint64_t *refused, uint64_t *composites);

#ifdef __cplusplus
}
#endif

#endif
