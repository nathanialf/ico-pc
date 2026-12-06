/* rd_soft_fold.h: the screen softening's composite applied in the
 * reduction, its own pass on SCENE not drawn (port/render/rd_soft_fold.c;
 * docs/port/RENDER_PERF.md, "The softening in the reduction").
 *
 * gsb_antiAlias's second half (rd_post.c postAaComposite, list 10) draws
 * AA1 and then AA0 (work buffers at the PS2's size) over the whole of SCENE,
 * each a LERP FIX sprite; list 12's reduction (postReduction) then reads
 * SCENE into DISPLAY.  On the Pixel 4 XL at 3042 x 1440 the composite is a
 * pass of its own on SCENE: two whole-target draws, SCENE loaded and stored
 * (8.76 Mpx of fragments, 35 MB of traffic a picture).  Where the reduction
 * reads SCENE texel for texel (one SCENE texel a DISPLAY texel at a whole
 * offset: Enhanced at the window's resolution, full height, a scale that is
 * not whole; rd_present_scene.c rd__present_scene_axis) and nothing but
 * the composites and the fades fold's sprites touches SCENE between them,
 * DISPLAY(x, y) = g(soften(SCENE(x + dx, y + dy))) is computed in one pass
 * (blit.hlsl soft_fold_ps): SCENE's texel loaded, each composite's AA
 * texel sampled where its sprite puts that SCENE texel (the sprite's map
 * as rd_replay.c draws it: snapAxis's corners and sample shift,
 * rd__soft_fold_axis), its texture function, its lerp in the blender's
 * arithmetic (rd__soft_fold_lerp: the factor FIX / 128 as an 8-bit level,
 * the sum rounded once), then the
 * reduction's own steps (the fades fold's, the tint).  The composites'
 * commands are not drawn (rd__soft_fold_skip, through
 * rd__fades_fold_skip: every scan and the walk read them as the fades
 * fold's sprites), and the reduction's hardware sprite is drawn by
 * soft_fold_ps instead (rd__soft_fold_draw, from rd_replay.c
 * doBlurSpriteDraw).  No dual-source blending, no blend at all: the same
 * pass on every device.
 *
 * Not exact: the blender's internal precision is the device's (lavapipe
 * rounds each product; the phones' counts match one rounding of the sum),
 * and the AA texel is sampled at the map's coordinate where the composite
 * took the rasterizer's interpolation of the same line.  (The fold first
 * took the exact quotient FIX / 128 where the blender holds the factor as
 * an 8-bit level: FIX 64 is 128 / 255, not a half, a level apart on a
 * quarter of the texels and a +0.25 level mean; both phones' checks failed
 * on it.)  The gate (docs/port/DIVERGENCES.md VD-37):
 * the start-up check (rd__soft_fold_selftest) draws the composites and the
 * reduction through the planner's own pipelines and the fold through
 * soft_fold_ps from the same random sources at the Pixel 4 XL's and the
 * owner's Pixel's scales, and holds DISPLAY to at most
 * RD_SOFT_FOLD_GATE_LEVELS levels a channel with a mean signed difference
 * of at most RD_SOFT_FOLD_GATE_BIAS256 / 256 of a level; the A/B on the
 * fixtures holds every target to RD_SOFT_FOLD_TINT_LEVELS (the reduction's
 * tint above 0x80 scales the softened texel's levels: rd_soft_fold_ab), and, through
 * the motion blur's feedback (DISPLAY is its history), the picture after
 * twelve replays to RD_SOFT_FOLD_DRIFT_LEVELS.
 *
 * SCENE then holds the picture without the softening.  Its readers after
 * the reduction (the enumeration, rd_soft_fold.c's header) are refused or
 * owed: a later replay that reads SCENE before clearing it (a keep frame's
 * lists 11-12) and a read outside a replay (rd_readback.c: the tools'
 * dumps, the F12 picture) get SCENE's softening drawn first
 * (rd__soft_fold_begin, rd__soft_fold_readback).
 *
 * Switch: RD_SOFT_FOLD_DEFAULT, on in a release and a release candidate
 * alike (the owner's ruling of 2026-12-02), behind its start-up check;
 * ICO_RD_SOFT_FOLD
 * =0|1|sabotage (the tests only, no config key; sabotage: the start-up
 * check's fold arm gets the second composite's FIX 16 higher, so the gate
 * must refuse); off for a start after a lost one (ICO_LOSS_ROW). */
#ifndef PORT_RENDER_RD_SOFT_FOLD_H
#define PORT_RENDER_RD_SOFT_FOLD_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct Replay;

#define RD_SOFT_FOLD_NAME "soft_fold_ps"

#ifndef RD_SOFT_FOLD_DEFAULT
#define RD_SOFT_FOLD_DEFAULT 1 /* on in a release too (behind its start-up check) */
#endif

/* the gate: a channel of the softened texel at most this many levels from
 * the two passes' (the start-up check's bands keep the reduction's tint at
 * 0x80 or under), the mean signed difference at most this many 256ths of a
 * level (a level the same way on every channel would be a shade; a blender
 * that rounds its ties to even where soft_fold_ps rounds them up sits at a
 * quarter level under FIX 64, where half the sums are ties); on DISPLAY a
 * stage's reduction tint above 0x80 (the fixtures' up to 156) scales that
 * by up to 156 / 128: 3 levels (RD_SOFT_FOLD_TINT_LEVELS); and after the
 * motion blur's feedback (FIX 36 in the fixtures: a history weight h of
 * 0.28), (3 + 1) / (1 - h) = 5.6: 6 */
#define RD_SOFT_FOLD_GATE_LEVELS 2u
#define RD_SOFT_FOLD_GATE_BIAS256 128u
#define RD_SOFT_FOLD_TINT_LEVELS 3u
#define RD_SOFT_FOLD_DRIFT_LEVELS 6u

/* the composites folded at most (AA1's, AA0's) */
#define RD_SOFT_FOLD_COMPS 2

/* why a picture with the softening kept its composite pass (the 10 s line,
 * --stats); RD_SF_WHY_NONE: folded */
enum {
    RD_SF_WHY_NONE = 0,
    RD_SF_WHY_OFF,          /* the switch, the bench's variant or the loss ladder */
    RD_SF_WHY_MODULE,       /* no soft_fold_ps, its layout or its pipeline */
    RD_SF_WHY_TEST,         /* the start-up check has not passed */
    RD_SF_WHY_WINDOW,       /* a pass window (the tool reads targets mid-frame) */
    RD_SF_WHY_MODE,         /* MSAA, the exact blend or GS state as shader data */
    RD_SF_WHY_UPSCALE,      /* a temporal upscaler takes SCENE (the display layer) */
    RD_SF_WHY_PRESENT,      /* the present from SCENE reads SCENE itself */
    RD_SF_WHY_HOLD,         /* the paused scene's hold copies SCENE at list 11 */
    RD_SF_WHY_COMPOSITE,    /* a composite not of the form folded */
    RD_SF_WHY_COVER,        /* a composite not over every SCENE texel */
    RD_SF_WHY_BETWEEN,      /* SCENE or an AA target touched between them and the reduction */
    RD_SF_WHY_NO_REDUCTION, /* no reduction reads SCENE after them */
    RD_SF_WHY_SCALE1,       /* the reduction's GS sprite model (scale 1: Original, 1x) */
    RD_SF_WHY_REDUCTION,    /* the reduction's sprite not of the form folded */
    RD_SF_WHY_MAP,          /* not one SCENE texel a DISPLAY texel at a whole offset */
    RD_SF_WHY_STRIPS,       /* the open border's repeated columns at the exact width */
    RD_SF_WHY_AFTER,        /* SCENE touched after the reduction in the frame */
    RD_SF_WHY_DRAW,         /* planned, but the reduction took another way */
    RD_SF_WHY_COUNT
};

const char *rd__soft_fold_why_text(int why);
/* ICO_RD_SOFT_FOLD's words: -1 unset, 0, 1, 2 sabotage */
int rd__soft_fold_env(const char *env);

/* ------------------------------------------------------------ pure parts */

/* One axis of a composite's sprite as rd_replay.c draws it on SCENE: its
 * corners pa, pb (12.4, after convVtx's clamp), UVs ua, ub (GS texels of
 * the AA target), the frame's pixel 0 at origin16 (12.4, the field's half
 * pixel included), SCENE's texels per GS pixel s and left-out texels od,
 * its n texels, the AA target's size on the axis aa.  The corners are
 * snapped up to whole GS pixels and the UVs shifted by (s - 1) / (2 s) of a
 * GS pixel's change where s > 1 (rd_replay.c snapAxis, setUvShift); SCENE
 * texel q's centre is GS coordinate origin + (q + od) / s (the exact
 * viewport, FrameCB's half texel).  *a, *b: the composite's normalised
 * sample coordinate at SCENE texel q is q a + b.  True when the sprite
 * covers every one of the n texels' centres (the top-left rule). */
bool rd__soft_fold_axis(int32_t pa, int32_t pb, double ua, double ub, int32_t origin16, double s,
                        double od, uint32_t n, uint32_t aa, double *a, double *b);
/* a composite's lerp as soft_fold_ps computes it (blit.hlsl
 * soft_fold_blend_ch), k at most 0x80: r 0 the GS's floor ((cs - cd) k >>
 * 7) + cd; else the fixed-function blender's arithmetic: the factor k / 128
 * held as the 8-bit level f = (255 k + 64) >> 7, then (cs f + cd (255 - f))
 * / 255 rounded to the nearest level (the two-pass form's bytes on the
 * Pixel 4 XL's and the owner's Pixel's blenders: their start-up check's
 * counts and mean match this model, not the exact quotient's) */
int rd__soft_fold_lerp(int cd, int cs, int k, int r);

/* The gate on two RGBA8 pictures of w x h texels (rows strideA, strideB
 * bytes apart): the channels compared and differing, the largest
 * difference, the signed sum (b - a), and whether it holds; where the
 * largest difference is first met (texel x, y, channel ch 0..3 for R, G,
 * B, A) and the two pictures' levels there */
typedef struct RdSoftFoldGate {
    uint64_t channels, differ;
    int64_t sum;
    uint32_t largest;
    bool holds;
    uint32_t x, y, ch;
    uint8_t va, vb;
} RdSoftFoldGate;

void rd__soft_fold_gate(const uint8_t *a, uint32_t strideA, const uint8_t *b, uint32_t strideB,
                        uint32_t w, uint32_t h, RdSoftFoldGate *out);

/* one composite of a plan */
typedef struct RdSoftFoldComp {
    uint32_t ord;         /* its command (the store plan's ordinal) */
    uint32_t aa;          /* its texture's target id (AA1, AA0) */
    uint32_t fix;         /* its FIX (at most 0x80) */
    uint32_t col;         /* its vertex colour, R | G << 8 | B << 16 | A << 24 */
    uint32_t flags;       /* ICO_DF_DECAL, ICO_DF_TCC_RGBA, ICO_DF_FBA */
    uint8_t wrapS, wrapT; /* the sampler's (RdWrap, the open border's clamp) */
    double map[4];        /* the sample at SCENE texel q: (q map[0] + map[1], q map[2] + map[3]) */
} RdSoftFoldComp;

/* a frame's plan */
typedef struct RdSoftFoldPlan {
    bool on;
    uint32_t replay, frame;
    uint32_t n; /* composites found (0: the frame draws no softening) */
    RdSoftFoldComp comp[RD_SOFT_FOLD_COMPS];
    uint32_t reductionOrd;
    uint32_t scene, disp; /* target ids */
    int32_t dx, dy;       /* DISPLAY texel x, y reads SCENE texel x + dx, y + dy */
    uint32_t tint;        /* the reduction's vertex colour, packed as col */
    uint32_t tfx;         /* the reduction's ICO_DF_DECAL, ICO_DF_TCC_RGBA */
    uint32_t round;       /* the blend: 64 (the fixed-function blender), 0 (the GS floor) */
} RdSoftFoldPlan;

typedef struct RdSoftFoldEnv {
    bool exact; /* the composites blend exactly (the GS's floor) */
} RdSoftFoldEnv;

/* The plan of frame f (rd__fades_fold_scan's plan already made: its
 * sprites pass over): RD_SF_WHY_NONE with out->on (folded), or with
 * out->n 0 (no softening in the frame), else why not (out->n the
 * composites seen) */
int rd__soft_fold_plan(const RdFrame *f, int keep, const RdSoftFoldEnv *env, RdSoftFoldPlan *out);

/* -------------------------------------------------------------- the hooks */

/* rd_store_plan.c rd__store_plan_scan, after the fades fold's scan: this
 * replay's plan, counted */
void rd__soft_fold_scan(const RdFrame *f, int keep);
/* rd_fades_fold.c rd__fades_fold_skip: command ord is a composite the
 * reduction draws */
bool rd__soft_fold_skip(uint32_t ord);
/* rd_replay.c doBlurSpriteDraw, the reduction's hardware sprite (scaled):
 * true when soft_fold_ps drew it (or, gathering pipelines, named its key) */
bool rd__soft_fold_draw(struct Replay *r, const RdCmd *c);
/* rd_store_plan.c rd__store_plan_end: a plan no reduction took */
void rd__soft_fold_end(void);
/* rd_replay.c replayFrame, before the walk: SCENE's owed softening drawn
 * when the frame reads SCENE before it clears it */
void rd__soft_fold_begin(const RdFrame *f, int keep);
/* rd_readback.c rd__read_target: SCENE's owed softening drawn before a
 * read of it outside a replay */
void rd__soft_fold_readback(uint32_t id);
/* SCENE lacks a softening a replay folded (the hold's take reads it) */
bool rd__soft_fold_owed(void);
/* this replay's reduction folds the softening (rd_present_scene.c: the
 * reduction into the window then refuses) */
bool rd__soft_fold_planned(void);

/* rd_pipeline.c enumerateAll: soft_fold_ps's key where it is made */
uint32_t rd__soft_fold_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n);
/* the pipeline key it draws with (an RGBA8 target) */
RdPipeKeyInt rd__soft_fold_key(void);

bool rd__soft_fold_on(void);
void rd__soft_fold_force(int v);
void rd__soft_fold_init(void);
bool rd__soft_fold_selftest(void);
void rd__soft_fold_shutdown(void);
int rd__soft_fold_test_state(const char **words);

/* the 10 s line; the run's counts (pictures with the softening seen,
 * folded, the last reason one kept its pass, SCENE's owed softenings
 * drawn); this replay's */
void rd__soft_fold_line(void);
void rd__soft_fold_counts(uint64_t *taken, uint64_t *seen, int *lastWhy, uint64_t *settled);
void rd__soft_fold_replay(uint32_t *taken, uint32_t *seen);

#ifdef __cplusplus
}
#endif

#endif
