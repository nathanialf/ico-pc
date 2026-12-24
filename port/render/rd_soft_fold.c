/* rd_soft_fold.c: the screen softening's composite applied in the
 * reduction (rd_soft_fold.h says what and why; docs/port/RENDER_PERF.md,
 * "The softening in the reduction").
 *
 *   rd__soft_fold_axis, rd__soft_fold_lerp, rd__soft_fold_gate  pure
 *   rd__soft_fold_plan   the frame read before the walk (pure but for the
 *                        target and texture records it reads)
 *   rd__soft_fold_scan   rd_store_plan.c: this replay's plan, counted
 *   rd__soft_fold_skip   rd_fades_fold.c rd__fades_fold_skip: a composite
 *                        not drawn (every scan and doScreen ask that one)
 *   rd__soft_fold_draw   rd_replay.c doBlurSpriteDraw: the reduction's
 *                        hardware sprite drawn by soft_fold_ps
 *   rd__soft_fold_begin, rd__soft_fold_readback  SCENE's owed softening
 *   rd__soft_fold_selftest  the gate on the device (the file's end)
 *
 * SCENE's readers after the composites (the softening's list 10 pass), and
 * what each gets here:
 *   - list 11's draws onto SCENE: the fades fold's sprites (rd_fades_fold.c)
 *     are drawn by the reduction after the softening, in the game's order;
 *     any other command that touches SCENE (the menus' sprites, a copy, a
 *     clear) or an AA target refuses the fold (RD_SF_WHY_BETWEEN): the
 *     composites are drawn as before;
 *   - the reduction (list 12): soft_fold_ps;
 *   - list 12 after the reduction: a command that touches SCENE refuses
 *     the fold (RD_SF_WHY_AFTER);
 *   - the present from SCENE (rd_present_scene.c, off by default): it
 *     reads SCENE in place of DISPLAY; refused while it is on
 *     (RD_SF_WHY_PRESENT);
 *   - the paused scene's hold (rd_hold.c) copies SCENE at list 11 of a take
 *     and draws it back in held replays: refused in both (RD_SF_WHY_HOLD);
 *   - a temporal upscaler takes SCENE at the reduction (the display layer):
 *     refused (RD_SF_WHY_UPSCALE);
 *   - the border's repeated columns at the exact width (rd_blur_border.c
 *     drawStrips) read SCENE's columns 2 and W - 3 again: refused
 *     (RD_SF_WHY_STRIPS);
 *   - a pass window (the tool's bisect) reads targets mid-frame: refused;
 *   - a later replay that reads SCENE before it clears it (a keep frame's
 *     lists 11-12 over the picture before; the still re-present's empty
 *     frame reads nothing): SCENE's softening drawn first, in its list
 *     before its first pass (rd__soft_fold_begin: SCENE copied, soft_fold_ps
 *     from the copy back into SCENE with no offset and the identity for g);
 *     a replay that clears SCENE first drops the debt;
 *   - a read outside a replay (rd_readback.c rd__read_target: the F12 dump,
 *     a save state's picture, the tools' and tests' PNGs): the same, in a
 *     frame of its own (rd__soft_fold_readback).
 * The motion blur and the keep sprite read DISPLAY, which holds the folded
 * picture.  The composites' AA targets are read by the reduction: nothing
 * may touch them between (RD_SF_WHY_BETWEEN). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_flat_hw.h" /* the second-source guard's next level for a failed check */
#include "rd_check_kept.h"
#include "rd_floor.h" /* the floor rows' quiet switch */
#include "rd_hold.h"
#include "rd_layer.h"
#include "rd_start_checks.h" /* rd__above1x_now */
#include "rd_replay.h"
#include "rd_soft_fold.h"
#include "rd_sprite_straight.h" /* rd__sstr_fold_pipe */
#include "rd_reduce_rows.h"     /* rd__reduce_rows_elsewhere: the rc bench's rows */
#include "rd_upscale.h"
#include "shader_consts.h"
#include "shaders_gen.h"

static const char *const kWhy[RD_SF_WHY_COUNT] = {
    [RD_SF_WHY_NONE] = "applied in the reduction",
    [RD_SF_WHY_OFF] = "off (ICO_RD_SOFT_FOLD=0, the bench's variant or the loss ladder)",
    [RD_SF_WHY_MODULE] = "no soft_fold_ps module, layout or pipeline",
    [RD_SF_WHY_TEST] = "its start-up check has not passed",
    [RD_SF_WHY_WINDOW] = "a pass window",
    [RD_SF_WHY_MODE] = "MSAA, the exact blend or GS state as shader data",
    [RD_SF_WHY_UPSCALE] = "a temporal upscaler takes SCENE",
    [RD_SF_WHY_PRESENT] = "the present from SCENE reads SCENE",
    [RD_SF_WHY_HOLD] = "the paused scene's hold copies SCENE",
    [RD_SF_WHY_COMPOSITE] = ("a composite not of the form folded (its blend, texture, sampler, "
                             "tests, mask or sprite)"),
    [RD_SF_WHY_COVER] = "a composite not over every SCENE texel",
    [RD_SF_WHY_BETWEEN] = "SCENE or an AA target touched between the composites and the reduction",
    [RD_SF_WHY_NO_REDUCTION] = "no reduction reads SCENE after the composites",
    [RD_SF_WHY_SCALE1] = "the reduction's GS sprite model (scale 1)",
    [RD_SF_WHY_REDUCTION] = "the reduction's sprite not of the form folded",
    [RD_SF_WHY_MAP] = "not one SCENE texel a DISPLAY texel at a whole offset",
    [RD_SF_WHY_STRIPS] = "the open border's repeated columns at the exact width",
    [RD_SF_WHY_AFTER] = "SCENE touched after the reduction",
    [RD_SF_WHY_DRAW] = "planned, but the reduction took another way",
};

const char *rd__soft_fold_why_text(int why)
{
    return why >= 0 && why < RD_SF_WHY_COUNT ? kWhy[why] : "?";
}

static struct {
    int env;   /* rd__soft_fold_env, read at init */
    long lost; /* ICO_LOSS_ROW */
    int test;  /* 0 not run, 1 passed, 2 failed or not run with a reason */
    char words[288];
    bool off; /* a plan no reduction took: off from then on */
    char stateSaid[544];
    bool said[RD_SF_WHY_COUNT], firstSaid;
    uint64_t taken, seen, settled;
    int lastWhy;
    uint32_t replay, rTaken, rSeen;
} s_sf = {.env = -1};

static int s_force = -1; /* the bench's variant, kept apart from s_sf (init clears it) */

/* this replay's plan, and whether its reduction was drawn by soft_fold_ps */
static RdSoftFoldPlan s_plan;
static bool s_drawn;

/* the 10 s line's counts */
static struct {
    uint64_t taken, seen, settled, why[RD_SF_WHY_COUNT];
} s_blk;

/* SCENE lacks the softening a replay folded: the plan's composites, the
 * targets' generations and textures as they were */
static struct {
    bool owed;
    RdSoftFoldPlan plan;
    uint32_t sceneGen, sceneTex, aaGen[RD_SOFT_FOLD_COMPS], aaTex[RD_SOFT_FOLD_COMPS];
    /* the copy of SCENE the settle reads */
    RhiTexture copy;
    RhiState copyState;
    uint32_t cw, ch;
} s_debt;

int rd__soft_fold_env(const char *env)
{
    const char *e = env ? env : getenv("ICO_RD_SOFT_FOLD"); /* the tests only: no config key */
    if (!e || !e[0]) {
        return -1;
    }
    if (strcmp(e, "sabotage") == 0) {
        return 2;
    }
    return e[0] == '0' ? 0 : 1;
}

/* the rc bench's floor rows: the fold left out without a line at each of
   their variants (rd_floor.h) */
static bool s_floorOff;

void rd__soft_fold_floor_off(bool off)
{
    s_floorOff = off;
}

static bool wanted(void)
{
    if (s_sf.lost > 0 || s_floorOff) {
        return false;
    }
    if (s_force >= 0) {
        return s_force == 1;
    }
    return s_sf.env >= 1 || (s_sf.env < 0 && RD_SOFT_FOLD_DEFAULT);
}

static RhiShader module(void)
{
    return g_rd.fs[RD_FS_SOFT_FOLD];
}

static void stateNote(void);

void rd__soft_fold_force(int v)
{
    s_force = v < 0 ? -1 : (v ? 1 : 0);
    stateNote();
}

bool rd__soft_fold_on(void)
{
    return module().id && g_rd.layoutTex3.id && wanted() && s_sf.test == 1 && !s_sf.off;
}

RdPipeKeyInt rd__soft_fold_key(void)
{
    return rd__post_key(RD_VS_BLIT, RD_FS_SOFT_FOLD, RHI_FMT_RGBA8_UNORM);
}

uint32_t rd__soft_fold_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n)
{
    if (!module().id || !g_rd.layoutTex3.id || !wanted()) {
        return n;
    }
    const RdPipeKeyInt k = rd__soft_fold_key();
    return rd__add_pipe_key(out, max, n, &k);
}

/* ------------------------------------------------------------ pure parts */

bool rd__soft_fold_axis(int32_t pa, int32_t pb, double ua, double ub, int32_t origin16, double s,
                        double od, uint32_t n, uint32_t aa, double *a, double *b)
{
    if (pa == pb || n == 0 || aa == 0 || !(s > 0.0)) {
        return false;
    }
    if (pa > pb) { /* the same line from its other end */
        const int32_t p = pa;
        const double u = ua;
        pa = pb;
        pb = p;
        ua = ub;
        ub = u;
    }
    /* GS texels a GS pixel; snapAxis keeps the line, the corners snapped up
     * to whole GS pixels on a scaled axis, every UV less shift of a GS
     * pixel's change (setUvShift) */
    const double dudp = (ub - ua) / ((double)pb - (double)pa) * 16.0;
    const bool snap = s > 1.0;
    const double shift = snap ? (s - 1.0) / (2.0 * s) : 0.0;
    const int32_t ca = snap ? ((pa + 15) & ~15) : pa;
    const int32_t cb = snap ? ((pb + 15) & ~15) : pb;
    const double o = (double)origin16 / 16.0;
    /* texel q's centre o + (q + od) / s inside [ca, cb) / 16 */
    const double first = ceil(((double)ca / 16.0 - o) * s - od);
    const double end = ceil(((double)cb / 16.0 - o) * s - od);
    *a = dudp / (s * (double)aa);
    *b = (ua + (o + od / s - (double)pa / 16.0 - shift) * dudp) / (double)aa;
    return first <= 0.0 && end >= (double)n;
}

int rd__soft_fold_lerp(int cd, int cs, int k, int r)
{
    if (r == 0) {
        const int v = (cs - cd) * k;
        /* the shader's arithmetic shift: a floor */
        return (v >= 0 ? v / 128 : -((-v + 127) / 128)) + cd;
    }
    /* the blender's: the factor an 8-bit level, the sum rounded once */
    const int f = (k * 255 + 64) >> 7;
    return (cs * f + cd * (255 - f) + 127) / 255;
}

void rd__soft_fold_gate(const uint8_t *a, uint32_t strideA, const uint8_t *b, uint32_t strideB,
                        uint32_t w, uint32_t h, RdSoftFoldGate *out)
{
    memset(out, 0, sizeof(*out));
    for (uint32_t y = 0; y < h; y++) {
        const uint8_t *ra = a + (size_t)y * strideA;
        const uint8_t *rb = b + (size_t)y * strideB;
        for (uint32_t i = 0; i < w * 4u; i++) {
            const int d = (int)rb[i] - (int)ra[i];
            const uint32_t m = (uint32_t)(d < 0 ? -d : d);
            out->sum += d;
            out->differ += m != 0u;
            if (m > out->largest) {
                out->largest = m;
                out->x = i / 4u;
                out->y = y;
                out->ch = i % 4u;
                out->va = ra[i];
                out->vb = rb[i];
            }
        }
    }
    out->channels = (uint64_t)w * h * 4u;
    const uint64_t bias = (uint64_t)(out->sum < 0 ? -out->sum : out->sum);
    out->holds = out->largest <= RD_SOFT_FOLD_GATE_LEVELS &&
                 bias * 256u <= (uint64_t)RD_SOFT_FOLD_GATE_BIAS256 * out->channels;
}

/* ---------------------------------------------------------------- the plan */

static int32_t clamp16(int32_t v)
{
    return v < 0 ? 0 : (v > 0xFFFF ? 0xFFFF : v);
}

static uint32_t pack(const uint8_t c[4])
{
    return (uint32_t)c[0] | ((uint32_t)c[1] << 8) | ((uint32_t)c[2] << 16) | ((uint32_t)c[3] << 24);
}

/* whether command c under st touches target id's colour: a draw into it,
 * its texture sampled, a copy or exact blend naming it, a clear of it, a
 * command not known; the NOPs, the overlay text and the deferred text's
 * quads (drawn on the output) touch nothing */
static bool touches(const RdCmd *c, const RdStateBlock *st, uint32_t id)
{
    if (c->type == RDC_SCREEN && g_rd.deferText && c->b[3] == RD_SCREEN_TEXT_QUADS) {
        return false;
    }
    switch (c->type) {
    case RDC_NOP:
    case RDC_OVERLAY_TEXT:
        return false;
    case RDC_CLEAR:
        return c->u[0] == id;
    case RDC_COPY:
    case RDC_EXACT_BLEND:
        return c->u[0] == id || c->u[1] == id;
    case RDC_SCREEN:
    case RDC_MESH:
    case RDC_SKINNED:
    case RDC_GRID:
    case RDC_PARTICLES:
    case RDC_POST_STUB:
    case RDC_SHADOW_RESET:
    case RDC_SHADOW_STRIP:
    case RDC_SHADOW_RESOLVE:
    case RDC_WORLD_PRIMS: {
        if (st->color == id) {
            return true;
        }
        const RdTexRec *t = st->ds.texEnabled ? rd__tex_rec(st->tex) : NULL;
        return t && t->kind == RD_TEXKIND_TARGET && t->target == id;
    }
    default:
        return true;
    }
}

/* the texture's target of a screen draw into SCENE when it is AA0 or AA1
 * (a composite of the softening), else 0 */
static uint32_t compositeAa(const RdCmd *c, const RdStateBlock *st, uint32_t scene)
{
    if (c->type != RDC_SCREEN || st->color != scene || !st->ds.texEnabled) {
        return 0;
    }
    const RdTexRec *t = rd__tex_rec(st->tex);
    if (!t || t->kind != RD_TEXKIND_TARGET) {
        return 0;
    }
    return t->target == rd_target(RD_TARGET_AA0).id || t->target == rd_target(RD_TARGET_AA1).id
               ? t->target
               : 0u;
}

/* composite c (its AA target aa) under st, as rd_replay.c doScreen draws it
 * onto SCENE (sc): RD_SF_WHY_NONE and *out, or why it is not folded; half:
 * the draw offset loses the frame head's half pixel (a screen copy after
 * sceneKeepsHalf, as rd_fades_fold.c foldSprite) */
static int compositeForm(const RdFrame *f, const RdCmd *c, const RdStateBlock *st, int half,
                         uint32_t aa, const RdTargetRec *sc, RdSoftFoldComp *out)
{
    const RdDrawState *d = &st->ds;
    const RdTexRec *t = rd__tex_rec(st->tex);
    const RdTargetRec *a = rd__target_rec(aa);
    if (!t || !a || a->sx != 1.0f || a->sy != 1.0f || a->ox != 0.0f ||
        a->format != RHI_FMT_RGBA8_UNORM || t->view != RD_VIEW_RGBA ||
        t->src != ICO_TEXFMT_RGBA32 || a->tw == 0 || a->th == 0) {
        return RD_SF_WHY_COMPOSITE; /* an AA target at the PS2's size, read as RGBA32 */
    }
    if (c->b[0] != RD_PRIM_SPRITES || c->u[1] != 2 || c->b[4] != 0 ||
        c->b[1] != RD_SPACE_FULLFRAME || c->b[2] == 0 || c->b[2] == RD_UV_FIXED_CONTINUOUS ||
        (uint64_t)c->u[0] + 2u * sizeof(RdScreenVtx) > f->payloadSize) {
        return RD_SF_WHY_COMPOSITE; /* one full-frame sprite of UVs */
    }
    if (!d->abe || d->blend != RD_BLEND_LERP_FIX || d->blendFix > 0x80 || d->pabe) {
        return RD_SF_WHY_COMPOSITE; /* LERP FIX at most 0x80, PABE 0 */
    }
    if (d->colorMask != 0xF || d->fbmsk != 0 || st->aa1 || d->test.date != RD_DATE_OFF ||
        (d->test.ate && d->test.atst != RD_ATST_ALWAYS) ||
        (d->test.zte && d->test.ztst != RD_ZTST_ALWAYS) || d->zwrite == RD_ZWRITE_ON) {
        return RD_SF_WHY_COMPOSITE; /* nothing masked, tested or written but the colour */
    }
    if ((d->texFn != RD_TEXFN_MODULATE && d->texFn != RD_TEXFN_DECAL) ||
        d->magFilter != RD_FILTER_LINEAR || d->minFilter != RD_FILTER_LINEAR ||
        st->uvOffset[0] != 0.0f || st->uvOffset[1] != 0.0f) {
        return RD_SF_WHY_COMPOSITE; /* bilinear, no UV offset */
    }
    RdScreenVtx v[2];
    memcpy(v, f->payload + c->u[0], sizeof(v));
    /* XYOFFSET as frameRefresh puts it, the field's half pixel as drawOffset
     * keeps it for a screen copy */
    const uint32_t use = half ? st->useOffset & ~(uint32_t)RD_TARGET_HALF_Y : st->useOffset;
    const int32_t ox16 = 16 * (2048 - (int32_t)(st->gsW >> 1));
    const int32_t oy16 = 16 * (2048 - (int32_t)(st->gsH >> 1)) + ((use & RD_TARGET_HALF_Y) ? 8 : 0);
    const bool cx = rd__soft_fold_axis(clamp16(v[0].x), clamp16(v[1].x), v[0].s / 16.0,
                                       v[1].s / 16.0, ox16, (double)sc->sx, (double)sc->ox, sc->tw,
                                       a->tw, &out->map[0], &out->map[1]);
    const bool cy =
        rd__soft_fold_axis(clamp16(v[0].y), clamp16(v[1].y), v[0].t / 16.0, v[1].t / 16.0, oy16,
                           (double)sc->sy, 0.0, sc->th, a->th, &out->map[2], &out->map[3]);
    if (!cx || !cy) {
        return RD_SF_WHY_COVER;
    }
    out->aa = aa;
    out->fix = d->blendFix;
    out->col = pack(v[1].rgba); /* a sprite's colour: the second vertex's (flat) */
    out->flags = (d->texFn == RD_TEXFN_DECAL ? (uint32_t)ICO_DF_DECAL : 0u) |
                 (d->tcc == RD_TCC_RGBA ? (uint32_t)ICO_DF_TCC_RGBA : 0u) |
                 (d->fba ? (uint32_t)ICO_DF_FBA : 0u);
    /* rd_replay.c drawWrap: a target read under the open border clamps */
    const bool open = rd__border_open();
    out->wrapS = (uint8_t)(d->wrap.s == RD_WRAP_CLAMP || open ? RD_WRAP_CLAMP : RD_WRAP_REPEAT);
    out->wrapT = (uint8_t)(d->wrap.t == RD_WRAP_CLAMP || open ? RD_WRAP_CLAMP : RD_WRAP_REPEAT);
    return RD_SF_WHY_NONE;
}

/* the reduction's textured sprite c under st, reading SCENE (sc) into its
 * target, as rd_present_scene.c texturedForm and planPair read it (any flat
 * tint): RD_SF_WHY_NONE and out's reduction fields, or why not */
static int reductionForm(const RdFrame *f, const RdCmd *c, const RdStateBlock *st,
                         const RdTargetRec *sc, RdSoftFoldPlan *out)
{
    if ((uint64_t)c->u[1] + sizeof(RdPostRec) > f->payloadSize) {
        return RD_SF_WHY_REDUCTION;
    }
    RdPostRec p;
    memcpy(&p, f->payload + c->u[1], sizeof(p));
    const uint32_t vo = rd__blur_screen_fallback(RD_POST_REDUCTION, &p, st);
    if (vo == ~0u) {
        return RD_SF_WHY_SCALE1;
    }
    if (vo > f->payloadSize || f->payloadSize - vo < 2u * sizeof(RdScreenVtx)) {
        return RD_SF_WHY_REDUCTION;
    }
    RdScreenVtx v[2];
    memcpy(v, f->payload + vo, sizeof(v));
    rd__blur_snap_verts(st, v);
    const RdDrawState *d = &st->ds;
    const RdTexRec *t = rd__tex_rec(st->tex);
    const RdTargetRec *dt = rd__target_rec(st->color);
    if (!dt || dt == sc || dt->format != RHI_FMT_RGBA8_UNORM || sc->format != RHI_FMT_RGBA8_UNORM ||
        !t || t->kind != RD_TEXKIND_TARGET || t->view != RD_VIEW_RGBA ||
        t->src != ICO_TEXFMT_RGBA32 ||
        (d->texFn != RD_TEXFN_MODULATE && d->texFn != RD_TEXFN_DECAL) || d->abe ||
        d->test.date != RD_DATE_OFF || (d->test.ate && d->test.atst != RD_ATST_ALWAYS) || d->fba ||
        d->colorMask != 0xF || d->fbmsk != 0 || st->aa1 || d->zwrite == RD_ZWRITE_ON ||
        (d->test.zte && d->test.ztst != RD_ZTST_ALWAYS) || st->useOffset != 0 ||
        st->uvOffset[0] != 0.0f || st->uvOffset[1] != 0.0f ||
        memcmp(v[0].rgba, v[1].rgba, 4) != 0 || !rd__a1x_gs_keep()) {
        return RD_SF_WHY_REDUCTION;
    }
    const int32_t ox16 = 16 * (2048 - (int32_t)(st->gsW >> 1));
    const int32_t oy16 = 16 * (2048 - (int32_t)(st->gsH >> 1));
    if (!rd__present_scene_axis(v[0].x, v[1].x, v[0].s, v[1].s, ox16, dt->sx, dt->ox, sc->sx,
                                sc->ox, dt->tw, &out->dx) ||
        !rd__present_scene_axis(v[0].y, v[1].y, v[0].t, v[1].t, oy16, dt->sy, 0.0, sc->sy, 0.0,
                                dt->th, &out->dy)) {
        return RD_SF_WHY_MAP;
    }
    if (rd__border_open() && !rd__frame_cropped()) {
        return RD_SF_WHY_STRIPS; /* rd_blur_border.c drawStrips reads SCENE's columns again */
    }
    out->disp = st->color;
    out->tint = pack(v[0].rgba);
    out->tfx = (d->texFn == RD_TEXFN_DECAL ? (uint32_t)ICO_DF_DECAL : 0u) |
               (d->tcc == RD_TCC_RGBA ? (uint32_t)ICO_DF_TCC_RGBA : 0u);
    return RD_SF_WHY_NONE;
}

int rd__soft_fold_plan(const RdFrame *f, int keep, const RdSoftFoldEnv *env, RdSoftFoldPlan *out)
{
    memset(out, 0, sizeof(*out));
    if (!f) {
        return RD_SF_WHY_NONE;
    }
    const uint32_t scene = rd_target(RD_TARGET_SCENE).id;
    const RdTargetRec *sc = rd__target_rec(scene);
    if (!sc || sc->tw == 0 || sc->th == 0) {
        return RD_SF_WHY_NONE;
    }
    const uint32_t headHalf = rd__replay_scene_head_half(f);
    RdStateBlock st = f->startState;
    int half = 0;
    int why = RD_SF_WHY_NONE; /* the composites' refusal so far */
    bool reduced = false;
    uint32_t n = 0, ord = 0;
    for (int l = rd__first_list(keep); l < RD_LIST_COUNT; l++) {
        const RdCmdList *list = &f->lists[l];
        for (uint32_t i = 0; i < list->count; i++, ord++) {
            const RdCmd *c = &list->cmds[i];
            if (rd__apply_state(&st, c)) {
                if (c->type == RDC_TARGET) {
                    half = rd__replay_scene_keeps_half(&st, l, headHalf);
                }
                continue;
            }
            if (reduced) {
                if (touches(c, &st, scene)) {
                    out->n = n;
                    return RD_SF_WHY_AFTER;
                }
                continue;
            }
            const uint32_t aa = l == 10 ? compositeAa(c, &st, scene) : 0u;
            if (aa) {
                if (why == RD_SF_WHY_NONE) {
                    if (n == RD_SOFT_FOLD_COMPS) {
                        why = RD_SF_WHY_COMPOSITE; /* a third composite */
                    } else {
                        why = compositeForm(f, c, &st, half && c->b[1] == RD_SPACE_FULLFRAME, aa,
                                            sc, &out->comp[n]);
                        out->comp[n].ord = ord;
                        if (why == RD_SF_WHY_NONE && n > 0 &&
                            (out->comp[n].wrapS != out->comp[0].wrapS ||
                             out->comp[n].wrapT != out->comp[0].wrapT)) {
                            why = RD_SF_WHY_COMPOSITE; /* one sampler for both */
                        }
                    }
                }
                n++;
                continue;
            }
            if (rd__fades_fold_skip(ord)) {
                continue; /* drawn by the reduction, after the softening */
            }
            if (c->type == RDC_POST_STUB && c->b[0] == RD_POST_REDUCTION && st.ds.texEnabled &&
                touches(c, &st, scene) && st.color != scene) {
                if (n == 0) {
                    return RD_SF_WHY_NONE; /* no softening before it: nothing to fold */
                }
                if (why == RD_SF_WHY_NONE) {
                    why = reductionForm(f, c, &st, sc, out);
                }
                if (why != RD_SF_WHY_NONE) {
                    out->n = n;
                    return why;
                }
                reduced = true;
                out->reductionOrd = ord;
                continue;
            }
            if (n == 0) {
                continue; /* before the softening's composites */
            }
            bool touched = touches(c, &st, scene);
            for (uint32_t k = 0; k < n && k < RD_SOFT_FOLD_COMPS && !touched; k++) {
                touched = out->comp[k].aa && touches(c, &st, out->comp[k].aa);
            }
            if (touched && why == RD_SF_WHY_NONE) {
                why = RD_SF_WHY_BETWEEN;
            }
        }
    }
    out->n = n;
    if (n == 0) {
        return RD_SF_WHY_NONE;
    }
    if (!reduced) {
        return why != RD_SF_WHY_NONE ? why : RD_SF_WHY_NO_REDUCTION;
    }
    out->scene = scene;
    out->round = env && env->exact ? 0u : 64u;
    out->on = true;
    return RD_SF_WHY_NONE;
}

/* ------------------------------------------------------------- the counts */

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

static void kept(int why, uint32_t frame)
{
    s_sf.lastWhy = why;
    blkAdd(&s_blk.why[why], 1);
    if (why != RD_SF_WHY_OFF && !s_sf.said[why]) {
        s_sf.said[why] = true;
        rd__log("soft fold: a picture's softening drawn in its own pass on SCENE: %s (frame %u; "
                "reported once for this reason)",
                kWhy[why], frame);
    }
}

/* the reasons a fold is refused whatever the frame */
static int globalWhy(void)
{
    if (!module().id || !g_rd.layoutTex3.id) {
        return RD_SF_WHY_MODULE;
    }
    if (s_sf.test != 1) {
        /* at 1x no frame has its form and its check waits: say that */
        return rd__above1x_now() ? RD_SF_WHY_TEST : RD_SF_WHY_SCALE1;
    }
    if (s_sf.off) {
        return RD_SF_WHY_DRAW;
    }
    if (g_rdWin.first) {
        return RD_SF_WHY_WINDOW;
    }
    if (rd_aa_samples(rd__aa_mode()) > 1u || g_rd.dstMode != RD_BLEND_EXACT_OFF || rd__uber_on()) {
        return RD_SF_WHY_MODE;
    }
    if (rd__upscale_point_on() || rd__layer_active()) {
        return RD_SF_WHY_UPSCALE;
    }
    if (rd__present_scene_on()) {
        return RD_SF_WHY_PRESENT;
    }
    if (rd__hold_active()) {
        return RD_SF_WHY_HOLD;
    }
    return RD_SF_WHY_NONE;
}

void rd__soft_fold_scan(const RdFrame *f, int keep)
{
    /* the frame as recorded (rd_vis.c's shadow keeps every ordinal) */
    f = rd__vis_source(f);
    memset(&s_plan, 0, sizeof(s_plan));
    s_drawn = false;
    if (!f || !wanted() || rd__pipeline_gathering()) {
        return; /* off (nothing counted), or a gathering replay naming the composites' keys */
    }
    /* this replay's counts from here (a frame of the renderer's own, a
       read's settle among them, keeps the last replay's) */
    s_sf.replay = g_rd.replayCounter;
    s_sf.rTaken = s_sf.rSeen = 0;
    RdSoftFoldEnv env;
    memset(&env, 0, sizeof(env));
    RdSoftFoldPlan p;
    int why = rd__soft_fold_plan(f, keep, &env, &p);
    if (p.n == 0) {
        return; /* no softening in this frame */
    }
    s_sf.seen++;
    s_sf.rSeen++;
    blkAdd(&s_blk.seen, 1);
    const int g = globalWhy();
    why = g != RD_SF_WHY_NONE ? g : why;
    if (why == RD_SF_WHY_NONE) {
        const RdPipeKeyInt k = rd__soft_fold_key();
        if (!rd__get_pipeline(&k).id) {
            why = RD_SF_WHY_MODULE;
        }
    }
    if (why != RD_SF_WHY_NONE) {
        kept(why, f->number);
        return;
    }
    s_plan = p;
    s_plan.replay = g_rd.replayCounter;
    s_plan.frame = f->number;
}

bool rd__soft_fold_skip(uint32_t ord)
{
    if (!s_plan.on || s_plan.replay != g_rd.replayCounter) {
        return false;
    }
    for (uint32_t k = 0; k < s_plan.n && k < RD_SOFT_FOLD_COMPS; k++) {
        if (s_plan.comp[k].ord == ord) {
            return true;
        }
    }
    return false;
}

static bool active(void)
{
    return s_plan.on && s_plan.replay == g_rd.replayCounter;
}

bool rd__soft_fold_planned(void)
{
    return active();
}

/* a planned fold the reduction did not take: the frame lacks the softening */
static void notTaken(const char *why)
{
    if (rd__fold_bench_note("soft fold", why)) {
        kept(RD_SF_WHY_DRAW, s_plan.frame);
        s_plan.on = false; /* this replay's alone: a bench row's (rd_internal.h) */
        return;
    }
    s_sf.off = true;
    kept(RD_SF_WHY_DRAW, s_plan.frame);
    rd__log("soft fold: the reduction took another way (%s): frame %u's picture lacks the "
            "softening; the fold is off from now on",
            why, s_plan.frame);
    s_plan.on = false;
}

void rd__soft_fold_end(void)
{
    if (active() && !s_drawn) {
        notTaken("no reduction sprite reached");
    }
    s_plan.on = false;
}

/* --------------------------------------------------------------- the draw */

/* soft_fold_ps's DrawCB: the composites' words and the offset; g's words
 * (the tint, its texture function, the fades fold) the caller's */
static void compWords(IcoDrawCB *cb, const RdSoftFoldPlan *p, int sabotage)
{
    uint32_t b = p->round << 16;
    for (uint32_t k = 0; k < p->n && k < RD_SOFT_FOLD_COMPS; k++) {
        const RdSoftFoldComp *c = &p->comp[k];
        uint32_t fix = c->fix;
        if (sabotage && k == p->n - 1u) {
            fix = fix + 16u > 0x80u ? 0x80u : fix + 16u; /* the start-up check's sabotage */
        }
        b |= fix << (8u * k);
        b |= 1u << (24u + k);
        float *m = k == 0 ? cb->param : cb->uvRect;
        for (int i = 0; i < 4; i++) {
            m[i] = (float)c->map[i];
        }
        cb->blend[1 + k] = c->col;
        cb->mode[2 + k] = c->flags;
    }
    cb->blend[0] = b;
}

/* the group: t1 src, s1 the composites' sampler, t2 and t3 their AA
 * textures (the first again where there is one) */
static RhiBindGroup foldGroup(RhiTexture src, const RdSoftFoldPlan *p)
{
    RhiBinding bd[4];
    memset(bd, 0, sizeof(bd));
    const RdTargetRec *a0 = rd__target_rec(p->comp[0].aa);
    const RdTargetRec *a1 = p->n > 1 ? rd__target_rec(p->comp[1].aa) : a0;
    if (!a0 || !a1) {
        return (RhiBindGroup){0};
    }
    bd[0].slot = 1;
    bd[0].type = RHI_BIND_SAMPLED_TEXTURE;
    bd[0].texture = src;
    bd[0].aspect = RHI_ASPECT_COLOR;
    bd[1].slot = 1;
    bd[1].type = RHI_BIND_SAMPLER;
    bd[1].sampler = rd__sampler(RD_FILTER_LINEAR, RD_FILTER_LINEAR, (RdWrap)p->comp[0].wrapS,
                                (RdWrap)p->comp[0].wrapT);
    bd[2].slot = 2;
    bd[2].type = RHI_BIND_SAMPLED_TEXTURE;
    bd[2].texture = a0->color;
    bd[2].aspect = RHI_ASPECT_COLOR;
    bd[3].slot = 3;
    bd[3].type = RHI_BIND_SAMPLED_TEXTURE;
    bd[3].texture = a1->color;
    bd[3].aspect = RHI_ASPECT_COLOR;
    return rd__replay_bind_group(g_rd.layoutTex3, bd, 4);
}

bool rd__soft_fold_draw(Replay *r, const RdCmd *c)
{
    (void)c;
    if (!active() || g_rdStoreOrd != s_plan.reductionOrd || !r->st.ds.texEnabled) {
        return false;
    }
    if (s_drawn) {
        /* a second draw of the planned sprite (the border's strips the plan
           refused): drawn as before from SCENE */
        static bool s_twice;
        if (!s_twice) {
            s_twice = true;
            rd__log("soft fold: the reduction's sprite drawn twice in frame %u: the second as "
                    "before (reported once)",
                    s_plan.frame);
        }
        return false;
    }
    RdTargetRec *d = rd__target_rec(r->st.color);
    RdTargetRec *sc = rd__target_rec(s_plan.scene);
    RdTargetRec *aa[RD_SOFT_FOLD_COMPS] = {NULL, NULL};
    bool ok = d && r->st.color == s_plan.disp && sc && sc->color.id && d->color.id &&
              s_plan.n >= 1 && s_plan.n <= RD_SOFT_FOLD_COMPS;
    for (uint32_t k = 0; ok && k < s_plan.n; k++) {
        aa[k] = rd__target_rec(s_plan.comp[k].aa);
        ok = aa[k] && aa[k]->color.id;
    }
    if (!ok) {
        notTaken("its targets not the planned ones");
        return false;
    }
    const RdPipeKeyInt k = rd__soft_fold_key();
    const RhiPipeline pipe = rd__get_pipeline(&k);
    if (!pipe.id) {
        if (rd__pipeline_gathering()) {
            s_drawn = true;
            return true; /* the key named; nothing drawn while gathering */
        }
        notTaken("no soft_fold_ps pipeline");
        return false;
    }
    rd__replay_flush_run(r); /* the run's draws go before this one */
    RhiCommandList cl = rd__replay_cl();
    /* each texture made readable as the sprite's own read makes SCENE
       readable (rd_replay.c resolveTexture: endPassFor, no barrier inside a
       pass): DISPLAY's pending clear (the black sprite before the reduction,
       rd_fx_plan.c rd__fx_reduction_clears) stays pending for DISPLAY's pass
       to take as its load. A plain end of the pass recorded that clear as a
       pass of its own, so the fold saved no pass where the clear carries
       (the tile class) */
    if (sc->colorState != RHI_STATE_SHADER_READ) {
        rd__replay_end_pass_for(r, sc->color.id);
        rd__transition(cl, sc->color, &sc->colorState, RHI_STATE_SHADER_READ);
    }
    for (uint32_t i = 0; i < s_plan.n; i++) {
        if (aa[i]->colorState != RHI_STATE_SHADER_READ) {
            rd__replay_end_pass_for(r, aa[i]->color.id);
            rd__transition(cl, aa[i]->color, &aa[i]->colorState, RHI_STATE_SHADER_READ);
        }
    }
    DrawSetup ds;
    memset(&ds, 0, sizeof(ds));
    ds.tc = d;
    ds.depthFmt = RHI_FMT_UNKNOWN;
    ds.tex = sc->color;
    ds.dateTex = g_rd.dummy;
    ds.tw = sc->tw;
    ds.th = sc->th;
    ds.textured = 1;
    ds.screenCopy = 1;
    /* DISPLAY's pass (its pending clear the load), the reduction's scissor
       and FrameCB: the texels the sprite would have written */
    const RhiBindGroup g0 = rd__replay_bind_draw(r, &ds);
    s_drawn = true;
    /* the fades fold's steps after the softening, at SCENE's rows (taken
       here whether or not the scissor leaves anything, as the sprite would) */
    RdFadesFold fold;
    memset(&fold, 0, sizeof(fold));
    const bool folded = rd__fades_fold_present(s_plan.reductionOrd, true, &fold);
    if (g0.id) {
        const RhiBindGroup g = foldGroup(sc->color, &s_plan);
        if (!g.id) {
            notTaken("no bind group");
            return false; /* the sprite drawn as before, from SCENE without the softening */
        }
        IcoDrawCB cb;
        memset(&cb, 0, sizeof(cb));
        compWords(&cb, &s_plan, 0);
        cb.col[0] = s_plan.tint & 255u;
        cb.col[1] = (s_plan.tint >> 8) & 255u;
        cb.col[2] = (s_plan.tint >> 16) & 255u;
        cb.col[3] = s_plan.tint >> 24;
        cb.mode[0] = ICO_DF_TEXTURED | s_plan.tfx;
        if (folded) {
            cb.mode[0] |= ICO_DF_FOLD;
            memcpy(cb.aux0, fold.steps, sizeof(cb.aux0));
            cb.aux1[0] = fold.meta;
            cb.aux1[1] = fold.alphas;
            cb.aux1[2] = fold.bars;
        }
        cb.scale[0] = (float)s_plan.dx;
        cb.scale[1] = (float)s_plan.dy;
        /* the straight-line entry of the DrawCB's case where on
           (rd_sprite_straight.c), else soft_fold_ps */
        RdPipeKeyInt sk;
        const RhiPipeline sp = rd__sstr_fold_pipe(&cb, &k, pipe, &sk);
        rd__set_pipeline(cl, sp, &sk);
        rd__bind_uniform(cl, 0, r->frameBG);
        rd__bind_uniform(cl, 1, rd__draw_group(&cb));
        rhi_cmd_set_bind_group(cl, 2, g);
        rd__replay_draw(cl, 3, 0, 1);
        rd__stats_here()->draws++;
        r->writeSerial++;
    }
    s_sf.taken++;
    s_sf.rTaken++;
    blkAdd(&s_blk.taken, 1);
    rd__reduce_rows_elsewhere("drawn by the soft fold (soft_fold_ps), not as its sprite");
    s_sf.lastWhy = RD_SF_WHY_NONE;
    /* SCENE owes the softening from here */
    s_debt.owed = true;
    s_debt.plan = s_plan;
    s_debt.sceneGen = sc->gen;
    s_debt.sceneTex = sc->color.id;
    for (uint32_t i = 0; i < s_plan.n; i++) {
        s_debt.aaGen[i] = aa[i]->gen;
        s_debt.aaTex[i] = aa[i]->color.id;
    }
    if (!s_sf.firstSaid) {
        s_sf.firstSaid = true;
        char fixes[32];
        if (s_plan.n > 1) {
            snprintf(fixes, sizeof(fixes), "%u then %u", s_plan.comp[0].fix, s_plan.comp[1].fix);
        } else {
            snprintf(fixes, sizeof(fixes), "%u", s_plan.comp[0].fix);
        }
        rd__log("soft fold: the softening applied in the reduction, frame %u (%u composite%s, FIX "
                "%s; DISPLAY reads SCENE %ux%u at a whole offset (%d, %d); the composites' pass "
                "on SCENE not drawn; reported once)",
                s_plan.frame, s_plan.n, s_plan.n == 1 ? "" : "s", fixes, sc->tw, sc->th, s_plan.dx,
                s_plan.dy);
    }
    return true;
}

/* ------------------------------------------------------- SCENE's debt */

static bool debtValid(void)
{
    const RdTargetRec *sc = rd__target_rec(s_debt.plan.scene);
    if (!sc || sc->gen != s_debt.sceneGen || sc->color.id != s_debt.sceneTex) {
        return false;
    }
    for (uint32_t k = 0; k < s_debt.plan.n && k < RD_SOFT_FOLD_COMPS; k++) {
        const RdTargetRec *a = rd__target_rec(s_debt.plan.comp[k].aa);
        if (!a || a->gen != s_debt.aaGen[k] || a->color.id != s_debt.aaTex[k]) {
            return false;
        }
    }
    return true;
}

bool rd__soft_fold_owed(void)
{
    return s_debt.owed;
}

static void copyFree(void)
{
    if (s_debt.copy.id && g_rd.hasDevice) {
        rhi_wait_idle();
        rhi_destroy_texture(s_debt.copy);
    }
    s_debt.copy = (RhiTexture){0};
    s_debt.cw = s_debt.ch = 0;
}

/* SCENE's softening drawn into SCENE in cl, outside any pass: SCENE copied,
 * soft_fold_ps from the copy back with no offset and the identity for g
 * (MODULATE with TCC, the tint 0x80) */
static void settleDraw(RhiCommandList cl, const char *why)
{
    s_debt.owed = false;
    RdTargetRec *sc = rd__target_rec(s_debt.plan.scene);
    const RdPipeKeyInt k = rd__soft_fold_key();
    const RhiPipeline pipe = sc && sc->format == RHI_FMT_RGBA8_UNORM && g_rd.layoutTex3.id
                                 ? rd__get_pipeline(&k)
                                 : (RhiPipeline){0};
    if (pipe.id && (s_debt.cw != sc->tw || s_debt.ch != sc->th || !s_debt.copy.id)) {
        copyFree();
        s_debt.copy = rhi_create_texture(&(RhiTextureDesc){sc->tw, sc->th, 1, sc->format,
                                                           RHI_TEX_SAMPLED | RHI_TEX_COPY_DST,
                                                           "rd soft fold SCENE copy", 0});
        s_debt.copyState = RHI_STATE_UNDEFINED;
        s_debt.cw = s_debt.copy.id ? sc->tw : 0u;
        s_debt.ch = s_debt.copy.id ? sc->th : 0u;
    }
    const RhiBindGroup g =
        pipe.id && s_debt.copy.id ? foldGroup(s_debt.copy, &s_debt.plan) : (RhiBindGroup){0};
    if (!g.id) {
        s_sf.off = true;
        rd__log("soft fold: SCENE's softening could not be drawn (%s; %s): SCENE lacks it; the "
                "fold is off from now on",
                why, pipe.id ? "no copy of SCENE or no bind group" : "no soft_fold_ps pipeline");
        return;
    }
    rd__transition(cl, sc->color, &sc->colorState, RHI_STATE_COPY_SRC);
    rd__transition(cl, s_debt.copy, &s_debt.copyState, RHI_STATE_COPY_DST);
    rhi_cmd_copy_texture(cl, sc->color, (RhiRect){0, 0, sc->tw, sc->th}, s_debt.copy, 0, 0);
    rd__transition(cl, s_debt.copy, &s_debt.copyState, RHI_STATE_SHADER_READ);
    for (uint32_t i = 0; i < s_debt.plan.n && i < RD_SOFT_FOLD_COMPS; i++) {
        RdTargetRec *a = rd__target_rec(s_debt.plan.comp[i].aa);
        rd__transition(cl, a->color, &a->colorState, RHI_STATE_SHADER_READ);
    }
    rd__transition(cl, sc->color, &sc->colorState, RHI_STATE_RENDER_TARGET);
    RhiRenderPassDesc p;
    memset(&p, 0, sizeof(p));
    p.color[0].texture = sc->color;
    p.color[0].load = RHI_LOAD_DONT_CARE; /* every texel written */
    p.color[0].store = RHI_STORE_STORE;
    p.colorCount = 1;
    p.width = sc->tw;
    p.height = sc->th;
    rhi_cmd_begin_render_pass(cl, &p);
    const RhiViewport vp = {0.0f, 0.0f, (float)sc->tw, (float)sc->th, 0.0f, 1.0f};
    rhi_cmd_set_viewport(cl, &vp);
    const RhiRect all = {0, 0, sc->tw, sc->th};
    rhi_cmd_set_scissor(cl, &all);
    IcoDrawCB cb;
    memset(&cb, 0, sizeof(cb));
    compWords(&cb, &s_debt.plan, 0);
    cb.col[0] = cb.col[1] = cb.col[2] = cb.col[3] = 0x80u;
    cb.mode[0] = ICO_DF_TEXTURED | ICO_DF_TCC_RGBA;
    rd__set_pipeline(cl, pipe, &k);
    rd__bind_uniform(cl, 0, rd__frame_group(sc->tw, sc->th, 0.0f, 0.0f));
    rd__bind_uniform(cl, 1, rd__draw_group(&cb));
    rhi_cmd_set_bind_group(cl, 2, g);
    rhi_cmd_draw(cl, 3, 0, 1);
    rhi_cmd_end_render_pass(cl);
    s_sf.settled++;
    blkAdd(&s_blk.settled, 1);
    static uint32_t s_said;
    if (s_said < 8u || s_said % 100u == 0u) {
        rd__log("soft fold: SCENE's softening drawn on demand (%s; frame %u's; the first 8, then "
                "every 100th: %u so far)",
                why, s_debt.plan.frame, s_said + 1u);
    }
    s_said++;
}

enum { SETTLE_KEEP, SETTLE_DROP, SETTLE_DRAW };

/* the verdict of frame f on SCENE's debt: dropped by a clear of SCENE
 * before anything reads or draws on it, drawn when a command touches it
 * first, kept when nothing touches it */
static int settleWalk(const RdFrame *f, int keep, uint32_t scene)
{
    RdStateBlock st = f->startState;
    for (int l = rd__first_list(keep); l < RD_LIST_COUNT; l++) {
        const RdCmdList *list = &f->lists[l];
        for (uint32_t i = 0; i < list->count; i++) {
            const RdCmd *c = &list->cmds[i];
            if (rd__apply_state(&st, c)) {
                continue;
            }
            if (c->type == RDC_CLEAR && c->u[0] == scene) {
                return SETTLE_DROP;
            }
            if (touches(c, &st, scene)) {
                return SETTLE_DRAW;
            }
        }
    }
    return SETTLE_KEEP;
}

void rd__soft_fold_begin(const RdFrame *f, int keep)
{
    if (!s_debt.owed) {
        return;
    }
    const RdTargetRec *sc = rd__target_rec(s_debt.plan.scene);
    if (!debtValid() || !sc || sc->clearPending || !f) {
        s_debt.owed = false; /* SCENE made again or cleared before the walk */
        return;
    }
    const int v = settleWalk(f, keep, s_debt.plan.scene);
    if (v == SETTLE_KEEP) {
        return;
    }
    if (v == SETTLE_DROP && !g_rdWin.first) {
        s_debt.owed = false; /* SCENE cleared before anything reads it */
        return;
    }
    /* in the replay's list before its first pass, the plain viewport */
    rd__replay_vp_exact(false);
    settleDraw(rd__replay_cl(), v == SETTLE_DROP ? "a pass window" : "a replay reads SCENE first");
    rd__replay_vp_exact(true);
}

void rd__soft_fold_readback(uint32_t id)
{
    if (!s_debt.owed || id != s_debt.plan.scene || !g_rd.hasDevice) {
        return;
    }
    if (!debtValid()) {
        s_debt.owed = false;
        return;
    }
    /* a frame of the renderer's own (the ring's slot for the two uniforms) */
    if (!rd__begin_own_frame(64u * 1024u)) {
        return;
    }
    RhiCommandList cl = rhi_begin_commands();
    if (!cl.id) {
        return;
    }
    settleDraw(cl, "a read of SCENE outside a replay");
    rhi_end_commands(cl);
    rhi_submit(cl);
}

/* ------------------------------------------------------- switch and lines */

static void stateNote(void)
{
    char line[sizeof(s_sf.stateSaid)];
    char lostWords[192];
    snprintf(lostWords, sizeof(lostWords),
             "for this start: the loss ladder, %ld start%s in a row before this one lost the "
             "graphics device or hung its driver, ICO_LOSS_ROW %ld; nothing written to the "
             "settings",
             s_sf.lost, s_sf.lost == 1 ? "" : "s", s_sf.lost);
    const char *how = s_sf.lost > 0          ? lostWords
                      : s_force == 0         ? "the bench's variant: off"
                      : s_force == 1         ? "the bench's variant: on"
                      : s_sf.env == 0        ? "ICO_RD_SOFT_FOLD=0"
                      : s_sf.env == 1        ? "ICO_RD_SOFT_FOLD=1"
                      : s_sf.env == 2        ? "ICO_RD_SOFT_FOLD=sabotage"
                      : RD_SOFT_FOLD_DEFAULT ? "the build's default, on in a release"
                                             : "the build's default";
    if (!wanted()) {
        snprintf(line, sizeof(line), "off (%s)", how);
    } else if (!module().id || !g_rd.layoutTex3.id) {
        snprintf(line, sizeof(line), "off (%s): %s", how,
                 !g_rd.hasDevice       ? "no device"
                 : !g_rd.layoutTex3.id ? "no group of three textures on this backend"
                                       : "no soft_fold_ps module in the shader table");
    } else if (s_sf.test == 1) {
        snprintf(line, sizeof(line), "on (%s; start-up check %s)", how, s_sf.words);
    } else {
        snprintf(line, sizeof(line), "off until its start-up check passes (%s; start-up check %s)",
                 how, s_sf.words[0] ? s_sf.words : "not run yet");
    }
    if (strcmp(line, s_sf.stateSaid) != 0) {
        snprintf(s_sf.stateSaid, sizeof(s_sf.stateSaid), "%s", line);
        rd__log("soft fold: the screen softening applied in the reduction (soft_fold_ps; its own "
                "pass on SCENE not drawn): %s",
                line);
    }
}

void rd__soft_fold_init(void)
{
    rd__soft_fold_shutdown(); /* a renderer made again without a shutdown */
    memset(&s_sf, 0, sizeof(s_sf));
    memset(&s_plan, 0, sizeof(s_plan));
    s_drawn = false;
    s_sf.env = rd__soft_fold_env(NULL);
    const char *row = getenv("ICO_LOSS_ROW");
    s_sf.lost = row != NULL ? strtol(row, NULL, 10) : 0;
    s_sf.lost = s_sf.lost > 0 ? s_sf.lost : 0;
    if (g_rd.hasDevice && wanted() && g_rd.layoutTex3.id && ico_find_shader(RD_SOFT_FOLD_NAME)) {
        g_rd.fs[RD_FS_SOFT_FOLD] = rd__make_shader(RD_SOFT_FOLD_NAME);
    }
    stateNote();
}

void rd__soft_fold_shutdown(void)
{
    copyFree();
    memset(&s_debt, 0, sizeof(s_debt));
    if (g_rd.hasDevice && g_rd.fs[RD_FS_SOFT_FOLD].id) {
        rhi_destroy_shader(g_rd.fs[RD_FS_SOFT_FOLD]);
    }
    g_rd.fs[RD_FS_SOFT_FOLD] = (RhiShader){0};
}

int rd__soft_fold_test_state(const char **words)
{
    if (words) {
        *words = s_sf.words[0] ? s_sf.words : "not run";
    }
    return s_sf.test;
}

void rd__soft_fold_counts(uint64_t *taken, uint64_t *seen, int *lastWhy, uint64_t *settled)
{
    *taken = s_sf.taken;
    *seen = s_sf.seen;
    *lastWhy = s_sf.lastWhy;
    *settled = s_sf.settled;
}

void rd__soft_fold_replay(uint32_t *taken, uint32_t *seen)
{
    *taken = s_sf.rTaken;
    *seen = s_sf.rSeen;
}

void rd__soft_fold_line(void)
{
    const uint64_t taken = __atomic_exchange_n(&s_blk.taken, 0, __ATOMIC_RELAXED);
    const uint64_t seen = __atomic_exchange_n(&s_blk.seen, 0, __ATOMIC_RELAXED);
    const uint64_t settled = __atomic_exchange_n(&s_blk.settled, 0, __ATOMIC_RELAXED);
    uint64_t w[RD_SF_WHY_COUNT];
    for (int i = 0; i < RD_SF_WHY_COUNT; i++) {
        w[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
    }
    if (seen == 0 && settled == 0) {
        return;
    }
    char why[1024] = "";
    size_t at = 0;
    for (int i = 1; i < RD_SF_WHY_COUNT; i++) {
        if (!w[i]) {
            continue;
        }
        const int m = snprintf(why + at, sizeof(why) - at, "%s%llu %s", at ? ", " : " (",
                               (unsigned long long)w[i], kWhy[i]);
        if (m < 0 || (size_t)m >= sizeof(why) - at) {
            break;
        }
        at += (size_t)m;
    }
    fprintf(stderr,
            "window: soft fold: %llu pictures with the softening applied in the reduction of %llu "
            "with it, %llu drawn in its own pass%s%s; %llu owed softenings of SCENE drawn\n",
            (unsigned long long)taken, (unsigned long long)seen,
            (unsigned long long)(seen > taken ? seen - taken : 0u), why, at ? ")" : "",
            (unsigned long long)settled);
}

/* ------------------------------------------------------- the start-up check
 * The softening and the reduction drawn both ways from the same random
 * sources and compared under the gate (rd__soft_fold_gate):
 *   the two passes  SCENE (random RGBA8 at the case's scale) gets the
 *                   composites through the screen planner's own passes
 *                   for postAaComposite's state on this device (LERP FIX,
 *                   PABE 0, Z ALWAYS without a write: dual-source, the
 *                   two-pass blend's pair without it), AA1 then AA0 (random
 *                   RGBA8 at the PS2's sizes, a quarter and a half of the
 *                   frame), their sprites' corners and UVs as rd_post.c
 *                   records them (a quarter pixel before the frame, over 32
 *                   lines more than it, as gsb_antiAlias's 512 lines over
 *                   448) and snapped as rd_replay.c snapAxis snaps them;
 *                   then the reduction through the planner's passes for its
 *                   state (no blend) into DISPLAY, each DISPLAY texel the
 *                   centre of SCENE texel x + dx, y + dy;
 *   the fold        soft_fold_ps from the random SCENE and the AA textures
 *                   into DISPLAY, the composites' maps from
 *                   rd__soft_fold_axis on the same corners.
 * DISPLAY in two bands of rows: the reduction's identity (MODULATE with
 * TCC, tint 0x80), and a tint with the fades fold's two steps, the first on
 * the bars' rows alone (DF_FOLD).  The cases, the Pixel 4 XL's and the
 * owner's Pixel's play scales (their logs: SCENE 816x448 at 3042x1440,
 * 848x448 at 2366x1080) on a frame of 224 GS lines (each texture a few MB):
 *   p4xl   1521 x 720 texels for 408 x 224 GS (3.728 x 3.214), FIX 39 then 38
 *   pixel  1183 x 540 texels for 424 x 224 GS (2.790 x 2.411), FIX 24 then 64
 *   own    SCENE's own GS frame at its own scale (the third review's M2: the
 *          plan takes the fold at any window size and scale, so the gate is
 *          measured where it is taken), FIX 39 then 38; its texels the
 *          frame's whole width at that scale (round(w sx) x th: Full
 *          pixel's crop, which shifts the grid, is not drawn); left out at
 *          1x (no fold there).  Run again at every new SCENE size
 *          (rd_fog_path.c rd__scene_checks_note): the verdict is that size's,
 *          a failed gate the fold off for the run at that size
 * Every case runs; the line gives each case's numbers and where its largest
 * difference lies, with both pictures' levels there.
 * ICO_RD_SOFT_FOLD=sabotage: the fold arm's second FIX 16 higher, which the
 * gate refuses (the difference is FIX / 128 of the AA texel's distance). */
typedef struct SfCase {
    const char *name;
    uint32_t w, h;     /* SCENE's and DISPLAY's texels */
    uint32_t gsW, gsH; /* the GS frame */
    int32_t dx, dy;    /* the reduction's whole offset */
    uint32_t fix[RD_SOFT_FOLD_COMPS];
} SfCase;

static uint8_t sfLevel(uint32_t i, uint32_t seed)
{
    uint32_t x = i * 2654435761u + seed * 0x9E3779B9u + 0x7F4A7C15u;
    x ^= x >> 15;
    x *= 2246822519u;
    x ^= x >> 13;
    return (uint8_t)(x >> 24);
}

/* the passes the planner draws a screen sprite of state s in on this device */
static int sfPasses(const RdStateBlock *s, RdDrawPass out[4])
{
    RdDrawPass pl[2];
    const int n = rd__plan_screen_draw(s, RD_PRIM_TRIANGLES, RD_SPACE_FULLFRAME,
                                       RHI_FMT_RGBA8_UNORM, RHI_FMT_UNKNOWN, pl);
    if (n <= 0) {
        return 0;
    }
    if (!g_rd.noDual) {
        memcpy(out, pl, (size_t)n * sizeof(pl[0]));
        return n;
    }
    return rd__expand_no_dual(pl, n, out);
}

static void sfState(RdStateBlock *s, bool composite, uint32_t fix)
{
    rd__reset_state_block(s);
    s->ds.texEnabled = 1;
    s->ds.abe = composite ? 1 : 0;
    s->ds.pabe = 0;
    s->ds.blend = composite ? RD_BLEND_LERP_FIX : RD_BLEND_COUNT;
    s->ds.blendFix = (uint8_t)fix;
    s->ds.colclamp = 1;
    s->ds.colorMask = 0xF;
    s->ds.test = rd_test_from_gs(RD_TEST_Z_ALWAYS);
    s->ds.test.ztst = RD_ZTST_ALWAYS;
    s->ds.zwrite = RD_ZWRITE_OFF;
}

/* rd_replay.c snapAxis, the same float operations */
static void sfSnap(uint16_t *pa, uint16_t *pb, float *ua, float *ub, float shift)
{
    const int32_t a = *pa, b = *pb;
    if (a == b) {
        return;
    }
    const float dudp = (*ub - *ua) / ((float)(b - a) * (1.0f / 16.0f));
    const int32_t ca = (a + 15) & ~15, cb = (b + 15) & ~15;
    *ua += (float)(ca - a) * (1.0f / 16.0f) * dudp - shift * dudp;
    *ub += (float)(cb - b) * (1.0f / 16.0f) * dudp - shift * dudp;
    *pa = (uint16_t)(ca > 0xFFFF ? 0xFFF0 : ca);
    *pb = (uint16_t)(cb > 0xFFFF ? 0xFFF0 : cb);
}

/* a sprite's six corners (rd_replay.c expand's RD_PRIM_SPRITES order) */
static void sfSprite(IcoSpriteVertex v[6], uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1,
                     float u0, float v0, float u1, float v1, uint32_t rgba)
{
    const uint16_t px[6] = {x0, x1, x0, x0, x1, x1};
    const uint16_t py[6] = {y0, y0, y1, y1, y0, y1};
    const float pu[6] = {u0, u1, u0, u0, u1, u1};
    const float pv[6] = {v0, v0, v1, v1, v0, v1};
    for (int i = 0; i < 6; i++) {
        memset(&v[i], 0, sizeof(v[i]));
        v[i].x = px[i];
        v[i].y = py[i];
        v[i].rgba[0] = (uint8_t)(rgba & 255u);
        v[i].rgba[1] = (uint8_t)((rgba >> 8) & 255u);
        v[i].rgba[2] = (uint8_t)((rgba >> 16) & 255u);
        v[i].rgba[3] = (uint8_t)(rgba >> 24);
        v[i].u = pu[i];
        v[i].v = pv[i];
    }
}

/* the bands of DISPLAY: the identity, then a tint with two fold steps */
#define SF_BANDS 2u
static const uint32_t kSfTint[SF_BANDS] = {0x80808080u, 0x80285A70u}; /* at most 0x80 */

static void sfBandCb(IcoDrawCB *cb, uint32_t band, const SfCase *c)
{
    const uint32_t t = kSfTint[band];
    cb->col[0] = t & 255u;
    cb->col[1] = (t >> 8) & 255u;
    cb->col[2] = (t >> 16) & 255u;
    cb->col[3] = t >> 24;
    cb->mode[0] |= ICO_DF_TEXTURED | ICO_DF_TCC_RGBA;
    if (band == 1) {
        cb->mode[0] |= ICO_DF_FOLD;
        cb->aux0[0] = 0x3CC83Cu | (0x50u << 24); /* the bars alone */
        cb->aux0[1] = 0x8C1EDCu | (0x33u << 24);
        cb->aux1[0] = 2u | 8u | 0x10u;
        cb->aux1[1] = 0x5Au | (0x3Cu << 8);
        cb->aux1[2] = (c->h / 2u + c->h / 10u) | ((c->h - c->h / 10u) << 16);
    }
}

typedef struct SfRun {
    RdSoftFoldGate gate;
    const char *why;
} SfRun;

/* 1: the list's uploads and passes made twice, the second read (the check's
   second run after a failure: a device whose list's first pass, without a
   depth, blends by the first output, rd_flat_hw.c fhProbe; the two passes'
   first composite is such a pass.  Where the back end's second-source guard
   is on, rhi.h rhi_guard_dual_no_depth, the first run is already drawn
   under it) */
static int s_sfTwice;

static void sfRun(const SfCase *c, bool sabotage, SfRun *out)
{
    memset(out, 0, sizeof(*out));
    const RhiFormat fmt = RHI_FMT_RGBA8_UNORM;
    const uint32_t usage = RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC |
                           RHI_TEX_COPY_DST | rd__dst_target_usage(fmt, NULL);
    /* gsb_antiAlias's 512 lines over 448 (256 over 224 in the half cases) */
    const uint32_t compH = c->gsH + c->gsH / 7u;
    const uint32_t aw[RD_SOFT_FOLD_COMPS] = {c->gsW / 4u, c->gsW / 2u};
    const uint32_t ah[RD_SOFT_FOLD_COMPS] = {compH / 4u, compH / 2u};
    const uint32_t al = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t sPitch = (c->w * 4u + al - 1u) / al * al;
    uint32_t aPitch[RD_SOFT_FOLD_COMPS];
    uint64_t aOff[RD_SOFT_FOLD_COMPS];
    uint64_t bytes = (uint64_t)sPitch * c->h;
    for (int k = 0; k < RD_SOFT_FOLD_COMPS; k++) {
        aPitch[k] = (aw[k] * 4u + al - 1u) / al * al;
        bytes = (bytes + 511u) & ~(uint64_t)511u; /* a copy offset Direct3D 12 takes */
        aOff[k] = bytes;
        bytes += (uint64_t)aPitch[k] * ah[k];
    }
    RhiTexture scene = rhi_create_texture(
        &(RhiTextureDesc){c->w, c->h, 1, fmt, usage, "rd soft fold test SCENE", 0});
    RhiTexture sceneRef = rhi_create_texture(
        &(RhiTextureDesc){c->w, c->h, 1, fmt, usage, "rd soft fold test SCENE ref", 0});
    RhiTexture disp[2], aa[RD_SOFT_FOLD_COMPS];
    for (int k = 0; k < 2; k++) {
        disp[k] = rhi_create_texture(
            &(RhiTextureDesc){c->w, c->h, 1, fmt, usage, "rd soft fold test DISPLAY", 0});
    }
    for (int k = 0; k < RD_SOFT_FOLD_COMPS; k++) {
        aa[k] = rhi_create_texture(
            &(RhiTextureDesc){aw[k], ah[k], 1, fmt, usage, "rd soft fold test AA", 0});
    }
    RhiBuffer up = rhi_create_buffer(
        &(RhiBufferDesc){bytes, RHI_BUF_COPY_SRC, RHI_MEM_UPLOAD, "rd soft fold test"});
    const uint32_t nVerts = 6u * (RD_SOFT_FOLD_COMPS + SF_BANDS);
    RhiBuffer vb =
        rhi_create_buffer(&(RhiBufferDesc){nVerts * sizeof(IcoSpriteVertex), RHI_BUF_VERTEX,
                                           RHI_MEM_UPLOAD, "rd soft fold test corners"});
    uint8_t *m = up.id ? (uint8_t *)rhi_map_buffer(up) : NULL;
    IcoSpriteVertex *vm = vb.id ? (IcoSpriteVertex *)rhi_map_buffer(vb) : NULL;
    const size_t backSize = (size_t)(c->w * 4u + 1024u) * c->h + 4096u;
    uint8_t *back[2] = {(uint8_t *)malloc(backSize), (uint8_t *)malloc(backSize)};
    bool texOk = scene.id && sceneRef.id && disp[0].id && disp[1].id;
    for (int k = 0; k < RD_SOFT_FOLD_COMPS; k++) {
        texOk = texOk && aa[k].id;
    }
    if (!texOk || !m || !vm || !back[0] || !back[1]) {
        out->why = "no memory for its textures";
    }
    /* the planner's passes */
    RdDrawPass cp[RD_SOFT_FOLD_COMPS][4], rp[4];
    int ncp[RD_SOFT_FOLD_COMPS] = {0, 0}, nrp = 0;
    RdStateBlock st;
    for (int k = 0; !out->why && k < RD_SOFT_FOLD_COMPS; k++) {
        sfState(&st, true, c->fix[k]);
        ncp[k] = sfPasses(&st, cp[k]);
        if (ncp[k] <= 0) {
            out->why = "the screen planner gave no pass for a composite";
        }
    }
    if (!out->why) {
        sfState(&st, false, 0);
        nrp = sfPasses(&st, rp);
        if (nrp <= 0) {
            out->why = "the screen planner gave no pass for the reduction";
        }
    }
    /* the composites' corners as recorded, their snapped twins, the maps */
    RdSoftFoldPlan plan;
    memset(&plan, 0, sizeof(plan));
    const float sx = (float)c->w / (float)c->gsW, sy = (float)c->h / (float)c->gsH;
    const int32_t ox16 = 16 * (2048 - (int32_t)(c->gsW >> 1));
    const int32_t oy16 = 16 * (2048 - (int32_t)(compH >> 1));
    if (!out->why) {
        plan.n = RD_SOFT_FOLD_COMPS;
        plan.round = 64u;
        plan.dx = c->dx;
        plan.dy = c->dy;
        for (int k = 0; k < RD_SOFT_FOLD_COMPS && !out->why; k++) {
            const int32_t x0 = ox16 - 4, y0 = oy16 - 4;
            const int32_t x1 = x0 + 16 * (int32_t)c->gsW, y1 = y0 + 16 * (int32_t)compH;
            const float u0 = 0.25f, v0 = 0.25f;
            const float u1 = 0.25f + (float)aw[k], v1 = 0.25f + (float)ah[k];
            RdSoftFoldComp *cm = &plan.comp[k];
            cm->fix = c->fix[k];
            cm->col = 0x80808080u;
            cm->flags = ICO_DF_TCC_RGBA;
            cm->wrapS = cm->wrapT = RD_WRAP_CLAMP;
            if (!rd__soft_fold_axis(x0, x1, u0, u1, ox16, (double)sx, 0.0, c->w, aw[k], &cm->map[0],
                                    &cm->map[1]) ||
                !rd__soft_fold_axis(y0, y1, v0, v1, oy16, (double)sy, 0.0, c->h, ah[k], &cm->map[2],
                                    &cm->map[3])) {
                out->why = "a composite's map not over the case's SCENE";
                break;
            }
            uint16_t px0 = (uint16_t)x0, px1 = (uint16_t)x1, py0 = (uint16_t)y0, py1 = (uint16_t)y1;
            float su0 = u0, su1 = u1, sv0 = v0, sv1 = v1;
            sfSnap(&px0, &px1, &su0, &su1, sx > 1.0f ? (sx - 1.0f) / (2.0f * sx) : 0.0f);
            sfSnap(&py0, &py1, &sv0, &sv1, sy > 1.0f ? (sy - 1.0f) / (2.0f * sy) : 0.0f);
            sfSprite(vm + 6u * (uint32_t)k, px0, py0, px1, py1, su0, sv0, su1, sv1, 0x80808080u);
        }
    }
    if (!out->why) {
        /* the reduction's sprite: DISPLAY texel x samples the centre of
           SCENE texel x + dx (UVs in SCENE's texels, normalised by its size) */
        const uint16_t x0 = (uint16_t)(ox16), x1 = (uint16_t)(ox16 + 16 * (int32_t)c->gsW);
        const int32_t ry16 = 16 * (2048 - (int32_t)(c->gsH >> 1));
        const uint16_t y0 = (uint16_t)ry16, y1 = (uint16_t)(ry16 + 16 * (int32_t)c->gsH);
        for (uint32_t b = 0; b < SF_BANDS; b++) {
            sfSprite(vm + 6u * (RD_SOFT_FOLD_COMPS + b), x0, y0, x1, y1, (float)c->dx + 0.5f,
                     (float)c->dy + 0.5f, (float)c->w + (float)c->dx + 0.5f,
                     (float)c->h + (float)c->dy + 0.5f, kSfTint[b]);
        }
        rhi_unmap_buffer(vb);
        vm = NULL;
        for (uint32_t y = 0; y < c->h; y++) {
            for (uint32_t x = 0; x < c->w * 4u; x++) {
                m[(size_t)y * sPitch + x] = sfLevel(y * c->w * 4u + x, 1u);
            }
        }
        for (int k = 0; k < RD_SOFT_FOLD_COMPS; k++) {
            for (uint32_t y = 0; y < ah[k]; y++) {
                for (uint32_t x = 0; x < aw[k] * 4u; x++) {
                    m[aOff[k] + (size_t)y * aPitch[k] + x] =
                        sfLevel(y * aw[k] * 4u + x, 3u + (uint32_t)k);
                }
            }
        }
        rhi_unmap_buffer(up);
        m = NULL;
    }
    RhiCommandList cl =
        !out->why && rd__begin_own_frame(64u * 1024u) ? rhi_begin_commands() : (RhiCommandList){0};
    if (!out->why && !cl.id) {
        out->why = "no command list";
    }
    if (!out->why) {
        rd__upload_textures(cl);
        RhiState ss = RHI_STATE_UNDEFINED, sr = RHI_STATE_UNDEFINED;
        RhiState ds[2] = {RHI_STATE_UNDEFINED, RHI_STATE_UNDEFINED};
        RhiState as[RD_SOFT_FOLD_COMPS] = {RHI_STATE_UNDEFINED, RHI_STATE_UNDEFINED};
        for (int rep = 0; rep < (s_sfTwice ? 2 : 1); rep++) {
            rd__transition(cl, scene, &ss, RHI_STATE_COPY_DST);
            rhi_cmd_copy_buffer_to_texture(cl, up, 0, sPitch, scene, 0,
                                           (RhiRect){0, 0, c->w, c->h});
            rd__transition(cl, scene, &ss, RHI_STATE_SHADER_READ);
            rd__transition(cl, sceneRef, &sr, RHI_STATE_COPY_DST);
            rhi_cmd_copy_buffer_to_texture(cl, up, 0, sPitch, sceneRef, 0,
                                           (RhiRect){0, 0, c->w, c->h});
            for (int k = 0; k < RD_SOFT_FOLD_COMPS; k++) {
                rd__transition(cl, aa[k], &as[k], RHI_STATE_COPY_DST);
                rhi_cmd_copy_buffer_to_texture(cl, up, aOff[k], aPitch[k], aa[k], 0,
                                               (RhiRect){0, 0, aw[k], ah[k]});
                rd__transition(cl, aa[k], &as[k], RHI_STATE_SHADER_READ);
            }
            const RhiSampler lin =
                rd__sampler(RD_FILTER_LINEAR, RD_FILTER_LINEAR, RD_WRAP_CLAMP, RD_WRAP_CLAMP);
            const RhiViewport vp = {0.0f, 0.0f, (float)c->w, (float)c->h, 0.0f, 1.0f};
            const RhiRect all = {0, 0, c->w, c->h};
            /* the two passes: the composites onto SCENE ref */
            const RdUniform frameComp =
                rd__frame_group_ex(c->gsW, c->gsH, (float)(2048u - (c->gsW >> 1)),
                                   (float)(2048u - (compH >> 1)), 1.0f / 16777216.0f, 1.0f, sx, sy);
            rd__transition(cl, sceneRef, &sr, RHI_STATE_RENDER_TARGET);
            RhiRenderPassDesc p;
            memset(&p, 0, sizeof(p));
            p.color[0].texture = sceneRef;
            p.color[0].load = RHI_LOAD_LOAD;
            p.color[0].store = RHI_STORE_STORE;
            p.colorCount = 1;
            p.width = c->w;
            p.height = c->h;
            rhi_cmd_begin_render_pass(cl, &p);
            rhi_cmd_set_viewport(cl, &vp);
            rhi_cmd_set_scissor(cl, &all);
            for (int k = 0; k < RD_SOFT_FOLD_COMPS && !out->why; k++) {
                RhiBinding bd[3];
                memset(bd, 0, sizeof(bd));
                bd[0].slot = 1;
                bd[0].type = RHI_BIND_SAMPLED_TEXTURE;
                bd[0].texture = aa[k];
                bd[0].aspect = RHI_ASPECT_COLOR;
                bd[1].slot = 1;
                bd[1].type = RHI_BIND_SAMPLER;
                bd[1].sampler = lin;
                bd[2].slot = 2;
                bd[2].type = RHI_BIND_SAMPLED_TEXTURE;
                bd[2].texture = g_rd.dummy;
                bd[2].aspect = RHI_ASPECT_COLOR;
                const RhiBindGroup g = rd__replay_bind_group(g_rd.layoutTex, bd, 3);
                rhi_cmd_set_vertex_buffer(cl, 0, vb,
                                          (uint64_t)(6u * (uint32_t)k) * sizeof(IcoSpriteVertex));
                for (int j = 0; j < ncp[k] && !out->why; j++) {
                    const RhiPipeline pg = rd__get_pipeline(&cp[k][j].key);
                    if (!pg.id || !g.id || !frameComp.group.id) {
                        out->why = "its pipelines or groups missing";
                        break;
                    }
                    IcoDrawCB cb;
                    memset(&cb, 0, sizeof(cb));
                    cb.col[0] = cb.col[1] = cb.col[2] = cb.col[3] = 0x80u;
                    cb.mode[0] = ICO_DF_TEXTURED | ICO_DF_TCC_RGBA | cp[k][j].flags;
                    cb.mode[2] = cp[k][j].modeZ;
                    cb.mode[3] = cp[k][j].aref;
                    cb.blend[0] = rd__alpha_register(RD_BLEND_LERP_FIX);
                    cb.blend[1] = cp[k][j].fix;
                    cb.blend[2] = 1u;
                    cb.tex[0] = (float)aw[k];
                    cb.tex[1] = (float)ah[k];
                    cb.tex[2] = 1.0f / (float)aw[k];
                    cb.tex[3] = 1.0f / (float)ah[k];
                    cb.scale[0] = cb.scale[1] = 1.0f; /* a work buffer: scale 1 */
                    rd__set_pipeline(cl, pg, &cp[k][j].key);
                    rd__bind_uniform(cl, 0, frameComp);
                    rd__bind_uniform(cl, 1, rd__draw_group(&cb));
                    rhi_cmd_set_bind_group(cl, 2, g);
                    rhi_cmd_draw(cl, 6, 0, 1);
                }
            }
            rhi_cmd_end_render_pass(cl);
            rd__transition(cl, sceneRef, &sr, RHI_STATE_SHADER_READ);
            /* the reduction from SCENE ref, and the fold from SCENE */
            const RdUniform frameRed = rd__frame_group_ex(
                c->gsW, c->gsH, (float)(2048u - (c->gsW >> 1)), (float)(2048u - (c->gsH >> 1)),
                1.0f / 16777216.0f, 1.0f, sx, sy);
            const RdUniform frameFold = rd__frame_group(c->w, c->h, 0.0f, 0.0f);
            RhiBinding bd[3];
            memset(bd, 0, sizeof(bd));
            bd[0].slot = 1;
            bd[0].type = RHI_BIND_SAMPLED_TEXTURE;
            bd[0].texture = sceneRef;
            bd[0].aspect = RHI_ASPECT_COLOR;
            bd[1].slot = 1;
            bd[1].type = RHI_BIND_SAMPLER;
            bd[1].sampler = lin;
            bd[2].slot = 2;
            bd[2].type = RHI_BIND_SAMPLED_TEXTURE;
            bd[2].texture = g_rd.dummy;
            bd[2].aspect = RHI_ASPECT_COLOR;
            const RhiBindGroup gRed = rd__replay_bind_group(g_rd.layoutTex, bd, 3);
            RhiBinding bf[4];
            memset(bf, 0, sizeof(bf));
            bf[0].slot = 1;
            bf[0].type = RHI_BIND_SAMPLED_TEXTURE;
            bf[0].texture = scene;
            bf[0].aspect = RHI_ASPECT_COLOR;
            bf[1].slot = 1;
            bf[1].type = RHI_BIND_SAMPLER;
            bf[1].sampler = lin;
            bf[2].slot = 2;
            bf[2].type = RHI_BIND_SAMPLED_TEXTURE;
            bf[2].texture = aa[0];
            bf[2].aspect = RHI_ASPECT_COLOR;
            bf[3].slot = 3;
            bf[3].type = RHI_BIND_SAMPLED_TEXTURE;
            bf[3].texture = aa[1];
            bf[3].aspect = RHI_ASPECT_COLOR;
            const RhiBindGroup gFold = rd__replay_bind_group(g_rd.layoutTex3, bf, 4);
            const RdPipeKeyInt fk = rd__soft_fold_key();
            const RhiPipeline pf = rd__get_pipeline(&fk);
            if (!out->why &&
                (!gRed.id || !gFold.id || !pf.id || !frameRed.group.id || !frameFold.group.id)) {
                out->why = "its pipelines or groups missing";
            }
            for (int k = 0; k < 2 && !out->why; k++) {
                rd__transition(cl, disp[k], &ds[k], RHI_STATE_RENDER_TARGET);
                memset(&p, 0, sizeof(p));
                p.color[0].texture = disp[k];
                p.color[0].load = RHI_LOAD_DONT_CARE; /* every texel written by both arms */
                p.color[0].store = RHI_STORE_STORE;
                p.colorCount = 1;
                p.width = c->w;
                p.height = c->h;
                rhi_cmd_begin_render_pass(cl, &p);
                rhi_cmd_set_viewport(cl, &vp);
                for (uint32_t b = 0; b < SF_BANDS && !out->why; b++) {
                    const uint32_t y0 = c->h * b / SF_BANDS, y1 = c->h * (b + 1u) / SF_BANDS;
                    const RhiRect band = {0, (int32_t)y0, c->w, y1 - y0};
                    rhi_cmd_set_scissor(cl, &band);
                    if (k == 0) {
                        rhi_cmd_set_vertex_buffer(cl, 0, vb,
                                                  (uint64_t)(6u * (RD_SOFT_FOLD_COMPS + b)) *
                                                      sizeof(IcoSpriteVertex));
                        for (int j = 0; j < nrp && !out->why; j++) {
                            const RhiPipeline pg = rd__get_pipeline(&rp[j].key);
                            if (!pg.id) {
                                out->why = "its pipelines or groups missing";
                                break;
                            }
                            IcoDrawCB cb;
                            memset(&cb, 0, sizeof(cb));
                            cb.mode[0] = rp[j].flags & ((uint32_t)ICO_DF_NODUAL_FACTOR |
                                                        (uint32_t)ICO_DF_NODUAL_ALPHA_PASS);
                            sfBandCb(&cb, b, c);
                            cb.mode[2] = rp[j].modeZ;
                            cb.mode[3] = rp[j].aref;
                            cb.tex[0] = (float)c->w;
                            cb.tex[1] = (float)c->h;
                            cb.tex[2] = 1.0f / (float)c->w;
                            cb.tex[3] = 1.0f / (float)c->h;
                            cb.scale[0] = sx;
                            cb.scale[1] = sy;
                            rd__set_pipeline(cl, pg, &rp[j].key);
                            rd__bind_uniform(cl, 0, frameRed);
                            rd__bind_uniform(cl, 1, rd__draw_group(&cb));
                            rhi_cmd_set_bind_group(cl, 2, gRed);
                            rhi_cmd_draw(cl, 6, 0, 1);
                        }
                    } else {
                        IcoDrawCB cb;
                        memset(&cb, 0, sizeof(cb));
                        compWords(&cb, &plan, sabotage);
                        sfBandCb(&cb, b, c);
                        cb.scale[0] = (float)c->dx;
                        cb.scale[1] = (float)c->dy;
                        rd__set_pipeline(cl, pf, &fk);
                        rd__bind_uniform(cl, 0, frameFold);
                        rd__bind_uniform(cl, 1, rd__draw_group(&cb));
                        rhi_cmd_set_bind_group(cl, 2, gFold);
                        rhi_cmd_draw(cl, 3, 0, 1);
                    }
                }
                rhi_cmd_end_render_pass(cl);
                rd__transition(cl, disp[k], &ds[k], RHI_STATE_COPY_SRC);
            }
        }
        rhi_end_commands(cl);
        rhi_submit(cl);
        rhi_wait_idle();
    }
    uint32_t rpitch[2] = {0, 0};
    for (int k = 0; k < 2 && !out->why; k++) {
        if (!rhi_readback_texture(disp[k], RHI_ASPECT_COLOR, back[k], backSize, &rpitch[k]) ||
            rpitch[k] < c->w * 4u || (size_t)rpitch[k] * c->h > backSize) {
            out->why = "its readback failed";
        }
    }
    if (!out->why) {
        rd__soft_fold_gate(back[0], rpitch[0], back[1], rpitch[1], c->w, c->h, &out->gate);
    }
    if (m) {
        rhi_unmap_buffer(up);
    }
    if (vm) {
        rhi_unmap_buffer(vb);
    }
    rhi_wait_idle();
    RhiTexture all[4 + RD_SOFT_FOLD_COMPS] = {scene, sceneRef, disp[0], disp[1], aa[0], aa[1]};
    for (int k = 0; k < 4 + RD_SOFT_FOLD_COMPS; k++) {
        if (all[k].id) {
            rhi_destroy_texture(all[k]);
        }
    }
    if (up.id) {
        rhi_destroy_buffer(up);
    }
    if (vb.id) {
        rhi_destroy_buffer(vb);
    }
    free(back[0]);
    free(back[1]);
}

bool rd__soft_fold_selftest(void)
{
    s_sf.test = 0;
    s_sf.words[0] = '\0';
    if (!g_rd.inited || !g_rd.hasDevice || !module().id || !g_rd.layoutTex3.id || !wanted()) {
        stateNote();
        return true; /* not asked here: nothing to check */
    }
    bool kept;
    if (RD_CHECK_KEPT(&kept, RD_KEPT_P(s_sf.test), RD_KEPT_P(s_sf.words))) {
        stateNote();
        return kept; /* this size, drawn under the same state, before in this run */
    }
    s_sf.test = 2;
    /* SCENE's own size and scale first (where it is above 1x), then half the
     * phones' play SCENEs at their scales: the Pixel 4 XL's 3042 x 1440 for
     * 816 x 448 GS, the owner's Pixel's 2366 x 1080 for 848 x 448 */
    SfCase cases[3] = {
        {"own", 0, 0, 0, 0, 1, 0, {39, 38}},
        {"p4xl", 1521, 720, 408, 224, 1, 0, {39, 38}},
        {"pixel", 1183, 540, 424, 224, 1, 0, {24, 64}},
    };
    const RdTargetRec *sc = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    const bool own = sc && sc->w >= 16u && sc->h >= 16u && sc->th && sc->sx > 1.0f &&
                     sc->sy > 1.0f && (uint32_t)lrintf((float)sc->w * sc->sx) >= sc->w;
    if (own) {
        cases[0].w = (uint32_t)lrintf((float)sc->w * sc->sx);
        cases[0].h = sc->th;
        cases[0].gsW = sc->w;
        cases[0].gsH = sc->h;
    }
    const uint32_t first = own ? 0u : 1u, nCases = 3u;
    static const char kCh[4] = {'R', 'G', 'B', 'A'};
    const bool sabotage = s_sf.env == 2;
    /* under the back end's second-source guard (rd_flat_hw.h) the judged
       passes are not their list's first, as play's are not: each list's
       passes made twice from the start and the second read, so a guard level
       that only changes a list's first pass cannot pass the check for a pass
       it does not change in play */
    const bool guardForm = !sabotage && rd__flat_hw_guard_level() > 0;
    if (guardForm) {
        s_sfTwice = 1;
    }
again:;
    RdSoftFoldGate sum;
    memset(&sum, 0, sizeof(sum));
    const char *why = NULL;
    uint32_t bad = 0;
    bool holds = true;
    /* every case run (a failure's line names each case's numbers and where
       its largest difference lies, both pictures' levels there) */
    char each[720];
    size_t at = 0;
    each[0] = '\0';
    for (uint32_t i = first; i < nCases && !why; i++) {
        SfRun run;
        sfRun(&cases[i], sabotage, &run);
        why = run.why;
        if (why) {
            bad = i;
            break;
        }
        if (holds && !run.gate.holds) {
            bad = i;
        }
        holds = holds && run.gate.holds;
        sum.channels += run.gate.channels;
        sum.differ += run.gate.differ;
        sum.sum += run.gate.sum;
        sum.largest = run.gate.largest > sum.largest ? run.gate.largest : sum.largest;
        const RdSoftFoldGate *g = &run.gate;
        const int m = snprintf(
            each + at, sizeof(each) - at,
            "; case %s at %.3fx%.3f: %llu of %llu apart, the mean %+.4f, the largest by %u%s",
            cases[i].name, (double)cases[i].w / (double)cases[i].gsW,
            (double)cases[i].h / (double)cases[i].gsH, (unsigned long long)g->differ,
            (unsigned long long)g->channels,
            g->channels ? (double)g->sum / (double)g->channels : 0.0, g->largest,
            g->largest ? "" : " (equal)");
        at += m > 0 && (size_t)m < sizeof(each) - at ? (size_t)m : 0u;
        if (g->largest) {
            const int n = snprintf(each + at, sizeof(each) - at,
                                   " at texel (%u, %u) %c: the two passes %u, the fold %u", g->x,
                                   g->y, kCh[g->ch & 3u], (unsigned)g->va, (unsigned)g->vb);
            at += n > 0 && (size_t)n < sizeof(each) - at ? (size_t)n : 0u;
        }
    }
    const double mean = sum.channels ? (double)sum.sum / (double)sum.channels : 0.0;
    /* a failure (not the tests' sabotage): the cases once more with each
       list's passes made twice and the second read.  The gate held then:
       the failure was the list's first pass's (the Adreno 640's OpenGL ES
       blends a list's first pass, without a depth, by the first output:
       the two passes' first composite), not the fold's.  On that device
       the second run held at SCENE's own size and not at the two smaller
       cases, so the line names every case (each[] holds three) */
    if (!why && !holds && guardForm && rd__flat_hw_guard_raise("the softening's fold's check")) {
        goto again; /* the back end's second-source guard's next level (rd_flat_hw.h) */
    }
    if (!why && !holds && !sabotage && !s_sfTwice) {
        rd__log("soft fold: start-up check drawn once: failed in case %s: %llu of %llu channels "
                "apart, the largest by %u, the mean %+.4f level%s; run again with each list's "
                "passes made twice and the second read",
                cases[bad].name, (unsigned long long)sum.differ, (unsigned long long)sum.channels,
                sum.largest, mean, each);
        s_sfTwice = 1;
        goto again;
    }
    const bool twiceRun = s_sfTwice != 0;
    s_sfTwice = 0;
    if (!why && holds) {
        s_sf.test = 1;
        snprintf(
            s_sf.words, sizeof(s_sf.words),
            "passed: %llu of %llu channels apart, the largest by %u level%s, the mean %+.4f "
            "level at %s%.3fx%.3f, %.3fx%.3f and %.3fx%.3f, two composites and two bands "
            "each%s",
            (unsigned long long)sum.differ, (unsigned long long)sum.channels, sum.largest,
            sum.largest == 1 ? "" : "s", mean, own ? "SCENE's own " : "no own size at 1x, ",
            own ? (double)cases[0].w / (double)cases[0].gsW : 1.0,
            own ? (double)cases[0].h / (double)cases[0].gsH : 1.0,
            (double)cases[1].w / (double)cases[1].gsW, (double)cases[1].h / (double)cases[1].gsH,
            (double)cases[2].w / (double)cases[2].gsW, (double)cases[2].h / (double)cases[2].gsH,
            guardForm  ? ", each list's passes made twice, the second judged"
            : twiceRun ? ", each list's passes made twice"
                       : "");
        rd__log("soft fold: start-up check: the composites and the reduction against soft_fold_ps "
                "%s: %llu of %llu channels apart, the largest by %u (the gate %u), the mean "
                "%+.4f level (the gate %.2f)%s",
                g_rd.noDual ? "through the two-pass blend's passes" : "with dual-source blending",
                (unsigned long long)sum.differ, (unsigned long long)sum.channels, sum.largest,
                RD_SOFT_FOLD_GATE_LEVELS, mean, (double)RD_SOFT_FOLD_GATE_BIAS256 / 256.0, each);
    } else if (why) {
        snprintf(s_sf.words, sizeof(s_sf.words), "not run: %s, case %s", why, cases[bad].name);
        rd__log("soft fold: start-up check not run (%s, case %s): the softening keeps its pass",
                why, cases[bad].name);
    } else {
        snprintf(s_sf.words, sizeof(s_sf.words),
                 "failed in case %s: %llu of %llu channels apart, the largest by %u, the mean "
                 "%+.4f level",
                 cases[bad].name, (unsigned long long)sum.differ, (unsigned long long)sum.channels,
                 sum.largest, mean);
        rd__log("soft fold: start-up check failed in case %s: %llu of %llu channels apart, the "
                "largest by %u (the gate %u), the mean %+.4f level (the gate %.2f)%s: the "
                "softening keeps its pass%s",
                cases[bad].name, (unsigned long long)sum.differ, (unsigned long long)sum.channels,
                sum.largest, RD_SOFT_FOLD_GATE_LEVELS, mean,
                (double)RD_SOFT_FOLD_GATE_BIAS256 / 256.0,
                sabotage ? " (ICO_RD_SOFT_FOLD=sabotage)" : "", each);
    }
    stateNote();
    return s_sf.test == 1;
}
