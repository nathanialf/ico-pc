/* rd_present_scene.c: the present from SCENE (rd_present_scene.h;
 * docs/port/RENDER_POST.md "The present from SCENE (off by default until
 * measured)").
 *
 * The reduction (rd_post.c postReduction: list 12's black sprite and the
 * textured sprite reading SCENE into DISPLAY) is, above 1x, a hardware
 * sprite (rd_blur.c rd__blur_screen_fallback) whose sample lies on a SCENE
 * texel's centre wherever its offset is snapped to a whole texel
 * (rd__blur_snap_verts: a scale that is not whole) and DISPLAY has SCENE's
 * texels per GS pixel (full height: one SCENE row a DISPLAY row).  There
 * DISPLAY(x, y) = g(SCENE(x + dx, y + dy)) exactly: g the reduction's
 * per-texel arithmetic (the fades fold's steps, sprite.hlsl sprite_fold
 * without bars, then its texture function with the tint), measured on the
 * Pixel's dump at 2364 x 1080 (dx 1, dy 0, every texel, the edges clamped
 * as the sprite's CLAMP holds them).  The present's box blit then samples
 * DISPLAY with the hardware filter.  Here the reduction is not drawn (its
 * pass on DISPLAY, 9.7 MB stored at 2364 x 1080, gone) and the box blit
 * samples SCENE at the same place moved by (dx, dy), then applies g
 * (blit.hlsl blit_scene_ps).  The order changes: g's rounding comes after
 * the filter instead of before it, so the picture is within a level of the
 * reduction's where the sampler weighs SCENE's taps as it weighed
 * DISPLAY's (the derivation in RENDER_POST.md), and is not byte for byte.
 *
 * The conditions (each with the site that decides it; any one keeps the
 * reduction, counted with its reason, RD_PS_WHY_*):
 *   - the switch (RD_PRESENT_SCENE_DEFAULT below, ICO_RD_PRESENT_SCENE);
 *   - a device and blit_scene_ps in the shader table (g_rd.fs);
 *   - no pass window (g_rdWin.first: the tool's bisect reads mid-frame);
 *   - the reduction's hardware sprite (rd__blur_screen_fallback: a scaled
 *     target; the GS sprite model at scale 1, the Original preset and 1x,
 *     is not taken);
 *   - no MSAA (rd_aa_samples), no GS state as shader data (rd__uber_on);
 *   - no upscaler set (RdSettings.upscale: FSR 1.0 reads DISPLAY at the
 *     present, a temporal one takes SCENE at the reduction:
 *     rd__upscale_point_on) and no display layer in force (rd__layer_active:
 *     SCENE's record lent to the composite this replay; rd__layer_on is only
 *     its [dev] switch, on everywhere, the layer itself needing the split);
 *   - the present reads DISPLAY in its box blit alone
 *     (rd__present_scene_present_why, rd_present.c: no CRT filter, no
 *     Downsampling, no doubled lines (full height), no effects depth, no
 *     capture armed or pending, no window reduce);
 *   - the border open (rd__replay_border_open: the scissor the whole target,
 *     CLAMP on both axes) without the exact width's repeated columns
 *     (rd_blur_border.c drawStrips, the strips argument);
 *   - the pair's form (planPair): the black sprite, then only state
 *     commands, NOPs and deferred text, then the textured sprite into
 *     DISPLAY reading SCENE's colour (PSMCT32) with MODULATE or DECAL, a
 *     flat tint of 0x80 (the texture function the identity), no blend, no
 *     DATE, no alpha test, no FBA, the colour mask whole, no Z test or
 *     write, no field offset or UV offset, covering every GS pixel
 *     (extendFullFrame leaves it alone) and every DISPLAY texel;
 *   - the map (rd__present_scene_axis): one SCENE texel a DISPLAY texel on
 *     both axes, each sample on a SCENE texel's centre at a whole offset;
 *   - the fades fold (rd__fades_fold_present) without bars, planned at the
 *     textured sprite if at all;
 *   - nothing after the textured sprite in the frame touches DISPLAY or
 *     SCENE (a draw into or from either, a copy, a clear, a command not
 *     known), the deferred text's quads aside.
 * When in doubt the reduction is drawn.
 *
 * DISPLAY is then owed (s_ps.owed, the plan's targets, their textures and
 * generations): every later reader gets it drawn first from the same SCENE
 * by the same arithmetic (blit_scene_ps reading one texel a pixel by Load),
 * the bytes the reduction would have stored:
 *   - the next replay (rd__present_scene_begin, from replayFrame after the
 *     store plan's scan, before anything is recorded on SCENE): its lists
 *     read with their state (rd__present_scene_settle); a read of DISPLAY
 *     before DISPLAY is written whole (a keep frame's KEEP sprite, the
 *     motion blur's DISPLAY, rd_interp.c's held copy at the head, the
 *     water's block of FBP 0) draws it in the replay's list, as does a
 *     frame that draws on SCENE without writing DISPLAY again; the
 *     reduction's black sprite over the whole of DISPLAY or a clear of it
 *     first drops the debt (DISPLAY written again before anything reads
 *     it); a frame touching neither (the still re-present's empty keep
 *     frame, rd_reshow.c) keeps it: its present samples SCENE again, which
 *     no replay changed;
 *   - a read outside a replay (rd__present_scene_readback: rd_replay.c
 *     rd__read_target, so the F12 dump, a save state's picture, the tests
 *     and the tool's PNGs; rd_display_probe), in a frame of its own;
 *   - a present that cannot read SCENE after all (rd__present_scene_draw
 *     from rd_present.c: a capture armed since the replay, a setting
 *     changed), in the present's list before its first pass.
 * SCENE is that frame's then: nothing but a replay draws on it, and every
 * replay settles the debt before its first command; its texture and
 * generation are checked (a SCENE made again with DISPLAY kept loses the
 * picture: said, and the switch is off from then on).
 *
 * Counters: RdPerfRecord.presentScene* (rd.h); rd_replay_tool --stats
 * "present from SCENE"; the 10 s line here, while on. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_present_scene.h"
#include "rd_crack_end.h"
#include "rd_layer.h"
#include "rd_present_fold.h"
#include "rd_reduce_float.h"
#include "rd_fold_float.h"  /* the present fold's body (g in float or in uint) */
#include "rd_reduce_rows.h" /* rd__reduce_rows_window: the rc bench's reduction rows */
#include "rd_replay.h"
#include "rd_upscale.h"

/* The build's default: off; the device table's PRESENT_SCENE
 * (RdProfile.presentScene) would turn it on for a device a row names, and no
 * row does (rhi_device_table.c: the right side flashed on the owner's Pixel
 * with it on).  The one place to flip for every device. */
#define RD_PRESENT_SCENE_DEFAULT 0

static const char *const kWhy[RD_PS_WHY_COUNT] = {
    "taken",
    "the switch off",
    "no device or no blit_scene_ps",
    "a pass window",
    "the reduction's GS sprite model (scale 1)",
    "MSAA",
    "GS state as shader data",
    "an upscaler",
    "the display layer",
    "the CRT filter",
    "Downsampling",
    "the present doubles DISPLAY's lines",
    "the effects depth",
    "a capture armed",
    "the present's reduce of DISPLAY",
    "the border closed",
    "the open border's repeated columns",
    "the reduction's sprites not in the form",
    "not one SCENE texel a DISPLAY texel at a whole offset",
    "the fades fold's bars",
    "DISPLAY or SCENE touched after the reduction",
    "a replay reads DISPLAY first",
    "a replay draws on SCENE first",
    "a read of DISPLAY outside a replay",
    "the present not one DISPLAY texel a pixel",
    "the present fold's self-test not passed",
};

/* The pair's form, the first condition it fails (the 10 s line's count of
 * "the reduction's sprites not in the form"), 0 in the form */
enum {
    PS_FORM_OK = 0,
    PS_FORM_NO_SPRITE, /* no textured sprite right after the black one */
    PS_FORM_TARGETS,   /* DISPLAY or SCENE not an RGBA8 target */
    PS_FORM_PAYLOAD,   /* its record or vertices not in the payload, or no hardware sprite */
    PS_FORM_DEST,      /* not drawn into DISPLAY */
    PS_FORM_SOURCE,    /* not reading SCENE's colour (PSMCT32) */
    PS_FORM_TEXFN,     /* its texture function not MODULATE or DECAL */
    PS_FORM_BLEND,     /* blending on */
    PS_FORM_TESTS,     /* DATE or an alpha test */
    PS_FORM_MASKS,     /* FBA, a colour mask or FBMSK, AA1 */
    PS_FORM_DEPTH,     /* a Z write or test */
    PS_FORM_OFFSET,    /* a field offset or a UV offset */
    PS_FORM_TINT,      /* the tint not a flat 0x80 */
    PS_FORM_GS_KEEP,   /* the GS's own sprite model kept (rd__a1x_gs_keep) */
    PS_FORM_COVER,     /* not covering every GS pixel of DISPLAY */
    PS_FORM_FOLD,      /* the fades fold not planned for the hardware sprite */
    PS_FORM_COUNT
};

static const char *const kForm[PS_FORM_COUNT] = {
    "in the form",
    "no textured sprite",
    "the targets",
    "its payload",
    "not into DISPLAY",
    "not SCENE's colour",
    "texture function",
    "blend",
    "DATE or alpha test",
    "masks",
    "Z",
    "offset",
    "tint not 0x80",
    "GS sprite model",
    "not covering",
    "fades fold",
};

const char *rd__present_scene_why_text(int why)
{
    return why >= 0 && why < RD_PS_WHY_COUNT ? kWhy[why] : "?";
}

/* ---------------------------------------------------------------- switch */

static int s_force = -1;
static bool s_lost;    /* a debt lost (SCENE made again): off from then on */
static long s_lossRow; /* ICO_LOSS_ROW at the context's start (rd__present_scene_init) */

/* the default here: the build's, or the device table's row; never on a
 * start after a lost one (the loss ladder) */
static bool defaultOn(void)
{
    return s_lossRow <= 0 && (RD_PRESENT_SCENE_DEFAULT != 0 || g_rd.profile.presentScene);
}

bool rd__present_scene_on(void)
{
    static int env = -2;
    if (env == -2) {
        const char *e = getenv("ICO_RD_PRESENT_SCENE");
        env = e && (e[0] == '0' || e[0] == '1') && e[1] == '\0' ? e[0] - '0' : -1;
        const bool on = env >= 0 ? env != 0 : defaultOn();
        const char *how = env >= 0
                              ? (on ? " (ICO_RD_PRESENT_SCENE=1)" : " (ICO_RD_PRESENT_SCENE=0)")
                          : s_lossRow > 0             ? " (for this start: the loss ladder, a "
                                                        "start before this one lost the graphics "
                                                        "device or hung its driver)"
                          : g_rd.profile.presentScene ? " (the device table's PRESENT_SCENE)"
                                                      : " (the default off this device)";
        if (on) {
            rd__log("present from SCENE: on%s: where only the present reads DISPLAY the "
                    "reduction is not drawn and the present samples SCENE through the "
                    "reduction's steps (within 2 levels a channel of the reduction's picture; "
                    "docs/port/RENDER_POST.md)",
                    how);
        } else {
            rd__log("present from SCENE: off%s: the reduction is drawn into DISPLAY and the "
                    "present reads DISPLAY",
                    how);
        }
    }
    if (s_lost || (s_lossRow > 0 && env < 0)) {
        return false; /* a debt lost; a start after a lost one (the bench's force too) */
    }
    if (s_force >= 0) {
        return s_force != 0;
    }
    return env >= 0 ? env != 0 : defaultOn();
}

void rd__present_scene_force(int mode)
{
    s_force = mode < 0 ? -1 : (mode != 0);
    s_lost = false;
}

/* ------------------------------------------------------------ predicate */

int rd__present_scene_why(const RdPresentSceneIn *in)
{
    if (!in->on) {
        return RD_PS_WHY_OFF;
    }
    if (!in->device) {
        return RD_PS_WHY_DEVICE;
    }
    if (in->window) {
        return RD_PS_WHY_WINDOW;
    }
    if (!in->scaled) {
        return RD_PS_WHY_SCALE1;
    }
    if (in->msaa) {
        return RD_PS_WHY_MSAA;
    }
    if (in->uber) {
        return RD_PS_WHY_UBER;
    }
    if (in->upscaler) {
        return RD_PS_WHY_UPSCALER;
    }
    if (in->layer) {
        return RD_PS_WHY_LAYER;
    }
    if (in->presentWhy) {
        return in->presentWhy;
    }
    if (!in->borderOpen) {
        return RD_PS_WHY_BORDER;
    }
    if (in->strips) {
        return RD_PS_WHY_STRIPS;
    }
    if (!in->formOk) {
        return RD_PS_WHY_FORM;
    }
    if (!in->mapOk) {
        return RD_PS_WHY_RESAMPLE;
    }
    if (in->bars) {
        return RD_PS_WHY_BARS;
    }
    if (in->after) {
        return RD_PS_WHY_AFTER;
    }
    return RD_PS_WHY_NONE;
}

/* the 12.4 coordinate rounded up to a whole GS pixel (rd_replay.c snapAxis) */
static int64_t ceil16(int64_t a)
{
    return (a + 15) & ~(int64_t)15;
}

bool rd__present_scene_axis(int32_t pa, int32_t pb, double ua, double ub, int32_t origin16,
                            double sd, double od, double ss, double os, uint32_t n, int32_t *shift)
{
    if (pa == pb || n == 0 || !(sd > 0.0) || !(ss > 0.0)) {
        return false;
    }
    /* GS texels a GS pixel; the sample shift setUvShift gives the bound
     * target's axis, (s - 1) / (2 s) GS pixels of it, taken off the UVs
     * (snapAxis); the corners' snap moves the UVs along their own line */
    const double dudp = (ub - ua) / ((double)pb - (double)pa);
    const double uvShift = sd > 1.0 ? (sd - 1.0) / (2.0 * sd) : 0.0;
    if (fabs(dudp * ss / sd - 1.0) * (double)n > 1.0 / 1024.0) {
        return false; /* not one SCENE texel a DISPLAY texel */
    }
    const int64_t lo = ceil16(pa < pb ? pa : pb), hi = ceil16(pa < pb ? pb : pa);
    double first = 0.0;
    for (int k = 0; k < 2; k++) {
        const double x = k == 0 ? 0.0 : (double)(n - 1u);
        /* texel x's centre is GS coordinate (x + od) / sd: the exact
         * viewport puts GS coordinate g at texel g sd - od + 1/2 (FrameCB's
         * half texel, rd_replay.c rd__frame_group_ex) */
        const double g16 = (double)origin16 + 16.0 * (x + od) / sd;
        if (!(g16 >= (double)lo && g16 < (double)hi)) {
            return false; /* a texel the sprite leaves (the rasteriser's top-left rule) */
        }
        const double u16 = ua + (g16 - (double)pa) * dudp - 16.0 * uvShift * dudp;
        /* the sampler's coordinate in SCENE's texels: u ss - os (common.hlsli
         * gs_uv_norm), centres at k + 1/2 */
        const double idx = u16 / 16.0 * ss - os - 0.5 - x;
        const double r = floor(idx + 0.5);
        /* on the centre but for the float error of the corners' UVs (about
         * 2e-4 texel at 2364 texels): a neighbour's weight under 1/1024
         * moves a sample less than a quarter level, so the filter returns
         * the texel itself, which Load reads */
        if (fabs(idx - r) > 1.0 / 1024.0 || fabs(r) > 64.0) {
            return false; /* between two texels: the filter blends them */
        }
        if (k == 0) {
            first = r;
        } else if (r != first) {
            return false;
        }
    }
    *shift = (int32_t)first;
    return true;
}

/* ---------------------------------------- the reduction one texel a pixel */

bool rd__reduce_one_texel(const RdScreenVtx v[2], uint32_t gsW, uint32_t gsH, const RdTargetRec *d,
                          const RdTargetRec *sc, int32_t *dx, int32_t *dy)
{
    if (!d || !sc) {
        return false;
    }
    const int32_t ox16 = 16 * (2048 - (int32_t)(gsW >> 1));
    const int32_t oy16 = 16 * (2048 - (int32_t)(gsH >> 1));
    int32_t x = 0, y = 0;
    const bool ok = rd__present_scene_axis(v[0].x, v[1].x, v[0].s, v[1].s, ox16, d->sx, d->ox,
                                           sc->sx, sc->ox, d->tw, &x) &&
                    rd__present_scene_axis(v[0].y, v[1].y, v[0].t, v[1].t, oy16, d->sy, 0.0, sc->sy,
                                           0.0, d->th, &y);
    if (dx) {
        *dx = x;
    }
    if (dy) {
        *dy = y;
    }
    return ok;
}

static struct {
    int env;                /* ICO_RD_REDUCE_NEAREST: -2 unread, -1 unset, 0 or 1 */
    bool on;                /* the window: the reduction's sprite read by nearest */
    bool saidNear, saidLin; /* each answer logged once */
    int32_t dx, dy;         /* the window's whole offset, DISPLAY texel to SCENE texel */
} s_rn = {-2, false, false, false, 0, 0};

bool rd__reduce_nearest_on(void)
{
    if (s_rn.env == -2) {
        const char *e = getenv("ICO_RD_REDUCE_NEAREST");
        s_rn.env = e && (e[0] == '0' || e[0] == '1') && e[1] == '\0' ? e[0] - '0' : -1;
    }
    return s_rn.env != 0;
}

void rd__reduce_nearest_begin(const RdStateBlock *st, const RdScreenVtx v[2], bool gs)
{
    s_rn.on = false;
    rd__reduce_rows_window(); /* the rc bench's reduction rows: the reduction's sprite */
    const RdTexRec *t = st->ds.texEnabled ? rd__tex_rec(st->tex) : NULL;
    const RdTargetRec *sc = t && t->kind == RD_TEXKIND_TARGET && t->view != RD_VIEW_DEPTH
                                ? rd__target_rec(t->target)
                                : NULL;
    const RdTargetRec *d = rd__target_rec(st->color);
    if (!sc || !d || sc == d) {
        rd__reduce_float_window(v, false, 0, 0);
        return; /* not the reduction's form: the state's sampler, nothing said */
    }
    int32_t dx = 0, dy = 0;
    const bool one = rd__reduce_one_texel(v, st->gsW, st->gsH, d, sc, &dx, &dy);
    const bool sw = rd__reduce_nearest_on();
    s_rn.on = one && gs && sw;
    s_rn.dx = dx;
    s_rn.dy = dy;
    rd__reduce_float_window(v, s_rn.on, dx, dy); /* the reduction in float (rd_reduce_float.c) */
    if (s_rn.on && !s_rn.saidNear) {
        s_rn.saidNear = true;
        rd__log("reduction: one texel a pixel: read by nearest (SCENE %ux%u at %.4gx%.4g into "
                "DISPLAY %ux%u at %.4gx%.4g, a whole offset (%d, %d): linear at a texel's "
                "centre takes a neighbour's weight on some devices; the open border's strips "
                "stay linear; reported once)",
                sc->tw, sc->th, (double)sc->sx, (double)sc->sy, d->tw, d->th, (double)d->sx,
                (double)d->sy, dx, dy);
    } else if (!s_rn.on && !s_rn.saidLin) {
        s_rn.saidLin = true;
        rd__log("reduction: read by linear, the GS's filter (SCENE %ux%u at %.4gx%.4g into "
                "DISPLAY %ux%u at %.4gx%.4g: %s; reported once)",
                sc->tw, sc->th, (double)sc->sx, (double)sc->sy, d->tw, d->th, (double)d->sx,
                (double)d->sy,
                !one  ? "not one SCENE texel a DISPLAY texel at a whole offset"
                : !gs ? "the above-1x kernel"
                      : "ICO_RD_REDUCE_NEAREST=0");
    }
}

void rd__reduce_nearest_end(void)
{
    s_rn.on = false;
    rd__reduce_rows_window_end();
    rd__reduce_float_window_end();
}

bool rd__reduce_nearest_window(int32_t *dx, int32_t *dy)
{
    *dx = s_rn.dx;
    *dy = s_rn.dy;
    return s_rn.on;
}

/* rd_replay.c texSampler: the window's sprite sampled NEAREST both ways */
void rd__reduce_nearest_filter(int *mag, int *min)
{
    if (s_rn.on) {
        *mag = 0;
        *min = 0;
    }
}

/* whether command c under st touches target id: a draw into it or on its
 * depth, its texture (enabled or not), a copy or exact blend naming it, a
 * clear of it, a command not known (rd_pass_cut.c touches, the clear a
 * touch here) */
static bool touches(const RdCmd *c, const RdStateBlock *st, uint32_t id)
{
    if (c->type == RDC_SCREEN && g_rd.deferText && c->b[3] == RD_SCREEN_TEXT_QUADS) {
        return false; /* drawn on the output (rd_replay.c doScreen) */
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
        const RdTexRec *t = rd__tex_rec(st->tex);
        return st->color == id || st->depth == id ||
               (t && t->kind == RD_TEXKIND_TARGET && t->target == id);
    }
    default:
        return true;
    }
}

/* the reduction's black sprite (untextured) into disp over the whole of it:
 * the scissor the target's (it writes every GS pixel the textured sprite
 * would have) */
static bool blackWhole(const RdCmd *c, const RdStateBlock *st, uint32_t disp)
{
    if (c->type != RDC_POST_STUB || c->b[0] != RD_POST_REDUCTION || st->ds.texEnabled ||
        st->color != disp) {
        return false;
    }
    const RdTargetRec *t = rd__target_rec(disp);
    const int32_t w = t && t->w ? (int32_t)t->w : (int32_t)st->gsW;
    const int32_t h = t && t->h ? (int32_t)t->h : (int32_t)st->gsH;
    return w > 0 && h > 0 && st->scissor[0] <= 0 && st->scissor[1] <= 0 &&
           st->scissor[2] >= w - 1 && st->scissor[3] >= h - 1;
}

int rd__present_scene_settle(const RdFrame *f, int keep, uint32_t disp, uint32_t scene, int *why)
{
    *why = RD_PS_WHY_NONE;
    if (!f) {
        return RD_PS_SETTLE_KEEP;
    }
    RdStateBlock st = f->startState;
    bool sceneTouched = false;
    for (int l = rd__first_list(keep); l < RD_LIST_COUNT; l++) {
        const RdCmdList *list = &f->lists[l];
        for (uint32_t i = 0; i < list->count; i++) {
            const RdCmd *c = &list->cmds[i];
            if (rd__cmd_is_state(c->type)) {
                (void)rd__apply_state(&st, c);
                continue;
            }
            if (blackWhole(c, &st, disp) || (c->type == RDC_CLEAR && c->u[0] == disp)) {
                return RD_PS_SETTLE_DROP;
            }
            if (touches(c, &st, disp)) {
                *why = RD_PS_WHY_READ;
                return RD_PS_SETTLE_DRAW;
            }
            sceneTouched = sceneTouched || touches(c, &st, scene);
        }
    }
    if (sceneTouched) {
        *why = RD_PS_WHY_SCENE;
        return RD_PS_SETTLE_DRAW;
    }
    return RD_PS_SETTLE_KEEP;
}

/* ----------------------------------------------------------------- state */

typedef struct PsPlan {
    uint32_t disp, scene;            /* the targets' ids */
    uint32_t dispGen, sceneGen;      /* RdTargetRec.gen */
    uint32_t dispTex, sceneTex;      /* their colour textures' ids */
    int32_t dx, dy;                  /* SCENE texel x + dx, y + dy for DISPLAY's x, y */
    uint32_t col[4];                 /* the tint (0x80 = 1.0) */
    uint32_t mode;                   /* ICO_DF_TEXTURED | DECAL | TCC_RGBA | FOLD */
    uint32_t steps[4], meta, alphas; /* the fades fold's words (sprite.hlsl sprite_fold) */
    uint32_t bars;                   /* its bars' SCENE rows (the fold's g_mode.z) */
    uint32_t frame;                  /* the frame's number (the log) */
    bool fold;                       /* the present fold's debt (rd_present_fold.h) */
    RdFoldStrips st;                 /* its strips (none: lcols 0) */
    uint32_t late[4]; /* the crack fill at the end's words (rd_crack_end.h; 0 none) */
} PsPlan;

static struct {
    bool owed;
    PsPlan debt;
    /* the textured sprite planned at the black one */
    bool armed;
    uint32_t armedReplay, armedOrd;
    /* the 10 s line */
    double since;
    uint32_t replays, skipped, shown, kept, drawn;
    /* the replay whose reduction was not drawn, plus one (0 none), and the passes
     * begun on its DISPLAY after that in the same replay
     * (rd__present_scene_pass_note) */
    uint64_t skipReplay;
    uint32_t dispPasses;
    uint32_t keptWhy[RD_PS_WHY_COUNT], drawWhy[RD_PS_WHY_COUNT];
    uint32_t keptReplay;             /* the replay a kept reduction was counted for */
    uint32_t formWhy[PS_FORM_COUNT]; /* RD_PS_WHY_FORM's kept, by the condition failed */
    /* a release candidate with the switch off: the plan made anyway, not
     * taken (PS_PROBE), its why a replay (RD_PS_WHY_NONE: it would be) */
    uint32_t probeReplays, probeReplay, probeWhy[RD_PS_WHY_COUNT], probeForm[PS_FORM_COUNT];
    int lastKept; /* the last kept reduction's why (the fold's count) */
} s_ps;

/* the switch or the present fold's: the plan made, the debt kept */
static bool active(void)
{
    return rd__present_scene_on() || rd__present_fold_wanted();
}

/* A release candidate (ICO_RC_TOOLS) plans the pair with the switch off
 * too, counting why it would be refused (its own 10 s line); a release
 * plans nothing with the switch off */
#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
#define PS_PROBE 1
#else
#define PS_PROBE 0
#endif

/* planPair's first form condition failed (PS_FORM_*), for noteKept */
static int s_formWhy;

static bool debtTargets(const RdTargetRec **d, const RdTargetRec **sc)
{
    *d = rd__target_rec(s_ps.debt.disp);
    *sc = rd__target_rec(s_ps.debt.scene);
    return *d && (*d)->gen == s_ps.debt.dispGen && (*d)->color.id == s_ps.debt.dispTex;
}

static bool sceneSame(const RdTargetRec *sc)
{
    return sc && sc->gen == s_ps.debt.sceneGen && sc->color.id == s_ps.debt.sceneTex;
}

void rd__present_scene_init(void)
{
    const char *row = getenv("ICO_LOSS_ROW"); /* the loss ladder (rhi_tile_rule.h) */
    s_lossRow = row != NULL ? strtol(row, NULL, 10) : 0;
    s_ps.owed = false;
    s_ps.armed = false;
    s_ps.keptReplay = 0;
}

bool rd__present_scene_owed(void)
{
    const RdTargetRec *d, *sc;
    return s_ps.owed && debtTargets(&d, &sc) && sceneSame(sc);
}

/* " (tint not 0x80 30, blend 2)": the form's kept reductions by the
 * condition failed; the bytes written (at most cap - 1) */
static size_t formText(const uint32_t n[PS_FORM_COUNT], char *out, size_t cap)
{
    size_t at = 0;
    for (int k = PS_FORM_OK + 1; k < PS_FORM_COUNT && cap > 0; k++) {
        if (!n[k]) {
            continue;
        }
        const int m = snprintf(out + at, cap - at, "%s%s %u", at ? ", " : " (", kForm[k], n[k]);
        if (m < 0 || (size_t)m >= cap - at) {
            out[at] = '\0';
            return at;
        }
        at += (size_t)m;
    }
    if (at && at + 1u < cap) {
        out[at++] = ')';
        out[at] = '\0';
    }
    return at;
}

/* the reasons n into out (cap bytes), the form's conditions after it */
static void whyText(const uint32_t n[RD_PS_WHY_COUNT], const uint32_t *form, char *out, size_t cap)
{
    size_t at = 0;
    out[0] = '\0';
    for (int k = 0; k < RD_PS_WHY_COUNT; k++) {
        if (!n[k]) {
            continue;
        }
        const int m = snprintf(out + at, cap - at, "%s%u %s", at ? ", " : "", n[k], kWhy[k]);
        if (m < 0 || (size_t)m >= cap - at) {
            break;
        }
        at += (size_t)m;
        if (form && k == RD_PS_WHY_FORM) {
            at += formText(form, out + at, cap - at); /* the condition failed */
        }
    }
}

/* the rc's plan with the switch off (PS_PROBE): its 10 s line */
static void probeLine(double now)
{
    char why[640];
    whyText(s_ps.probeWhy, s_ps.probeForm, why, sizeof(why));
    rd__log("present from SCENE (off: its plan made each replay, not taken): %u of %u replays "
            "would take it; held by %s (%.0f s)",
            s_ps.probeWhy[RD_PS_WHY_NONE], s_ps.probeReplays,
            s_ps.probeReplays > s_ps.probeWhy[RD_PS_WHY_NONE] ? why : "none",
            (now - s_ps.since) / 1000.0);
    s_ps.probeReplays = 0;
    memset(s_ps.probeWhy, 0, sizeof(s_ps.probeWhy));
    memset(s_ps.probeForm, 0, sizeof(s_ps.probeForm));
}

/* the 10 s line, at a replay's start while on (and the probe's) */
static void tenSeconds(void)
{
    const double now = rd__now_ms();
    if (s_ps.since == 0.0) {
        s_ps.since = now;
        return;
    }
    if (now - s_ps.since < 10000.0 || (s_ps.replays == 0 && s_ps.probeReplays == 0)) {
        return;
    }
    if (s_ps.probeReplays) {
        probeLine(now);
    }
    if (s_ps.replays == 0) {
        s_ps.since = now;
        return;
    }
    char kept[512] = "", drawn[512] = "";
    for (int pass = 0; pass < 2; pass++) {
        char *out = pass ? drawn : kept;
        const uint32_t *n = pass ? s_ps.drawWhy : s_ps.keptWhy;
        size_t at = 0;
        for (int k = 0; k < RD_PS_WHY_COUNT; k++) {
            if (!n[k]) {
                continue;
            }
            const int m =
                snprintf(out + at, sizeof(kept) - at, "%s%u %s", at ? ", " : "", n[k], kWhy[k]);
            if (m < 0 || (size_t)m >= sizeof(kept) - at) {
                break;
            }
            at += (size_t)m;
            if (pass == 0 && k == RD_PS_WHY_FORM) {
                at += formText(s_ps.formWhy, out + at, sizeof(kept) - at); /* the condition */
            }
        }
    }
    memset(s_ps.formWhy, 0, sizeof(s_ps.formWhy));
    const double r = (double)s_ps.replays;
    rd__log("present from SCENE: %.2f a replay (%.2f presents from SCENE), %.2f through DISPLAY "
            "(%s); %u drawn on demand (%s) (%u replays, %.0f s); %u DISPLAY passes begun after "
            "the reduction was not drawn",
            s_ps.skipped / r, s_ps.shown / r, s_ps.kept / r, kept[0] ? kept : "none", s_ps.drawn,
            drawn[0] ? drawn : "none", s_ps.replays, (now - s_ps.since) / 1000.0, s_ps.dispPasses);
    if (rd__present_fold_mode() != 0) {
        char fl[256];
        rd__present_fold_line(fl, sizeof(fl));
        rd__log("%s; %u DISPLAY passes begun after the reduction was not drawn (self-test %s)", fl,
                s_ps.dispPasses, rd__present_fold_test_text());
        if (rd__crack_end_mode() != 0) {
            rd__crack_end_line(fl, sizeof(fl));
            rd__log("%s", fl);
        }
    }
    s_ps.since = now;
    s_ps.replays = s_ps.skipped = s_ps.shown = s_ps.kept = s_ps.drawn = s_ps.dispPasses = 0;
    memset(s_ps.keptWhy, 0, sizeof(s_ps.keptWhy));
    memset(s_ps.drawWhy, 0, sizeof(s_ps.drawWhy));
}

/* the reduction drawn with the switch on: counted once a replay, its reason
 * logged the first time */
static void noteKept(int why, uint32_t frame)
{
    if (s_ps.keptReplay == g_rd.replayCounter) {
        return;
    }
    s_ps.keptReplay = g_rd.replayCounter;
    s_ps.kept++;
    s_ps.keptWhy[why]++;
    s_ps.lastKept = why;
    if (why == RD_PS_WHY_FORM && s_formWhy > PS_FORM_OK && s_formWhy < PS_FORM_COUNT) {
        s_ps.formWhy[s_formWhy]++;
    }
    g_rdPerf.presentSceneKept = 1;
    g_rdPerf.presentSceneWhy = (uint32_t)why;
    static bool said[RD_PS_WHY_COUNT];
    if (!said[why]) {
        said[why] = true;
        rd__log("present from SCENE: the reduction drawn into DISPLAY: %s (frame %u; reported "
                "once for this reason)",
                kWhy[why], frame);
    }
}

/* -------------------------------------------------------- the pair's plan */

/* the textured sprite's form and payload (planPair), its pair of vertices
 * after the snap in v: PS_FORM_OK or the first condition failed */
static int texturedForm(const RdStateBlock *st, const RdFrame *f, const RdCmd *c, uint32_t disp,
                        uint32_t scene, RdScreenVtx v[2], bool *scaled, bool fold)
{
    *scaled = false;
    if (c->u[1] > f->payloadSize || f->payloadSize - c->u[1] < sizeof(RdPostRec)) {
        return PS_FORM_PAYLOAD;
    }
    RdPostRec p;
    memcpy(&p, f->payload + c->u[1], sizeof(p));
    const uint32_t vo = rd__blur_screen_fallback(RD_POST_REDUCTION, &p, st);
    *scaled = vo != ~0u;
    if (!*scaled || vo > f->payloadSize || f->payloadSize - vo < 2u * sizeof(RdScreenVtx)) {
        return PS_FORM_PAYLOAD;
    }
    memcpy(v, f->payload + vo, 2u * sizeof(RdScreenVtx));
    rd__blur_snap_verts(st, v);
    const RdDrawState *d = &st->ds;
    const RdTexRec *t = rd__tex_rec(st->tex);
    if (st->color != disp) {
        return PS_FORM_DEST;
    }
    if (!(d->texEnabled && t && t->kind == RD_TEXKIND_TARGET && t->view == RD_VIEW_RGBA &&
          t->target == scene && t->src == ICO_TEXFMT_RGBA32)) {
        return PS_FORM_SOURCE;
    }
    if (d->texFn != RD_TEXFN_MODULATE && d->texFn != RD_TEXFN_DECAL) {
        return PS_FORM_TEXFN;
    }
    if (d->abe) {
        return PS_FORM_BLEND;
    }
    if (d->test.date != RD_DATE_OFF || (d->test.ate && d->test.atst != RD_ATST_ALWAYS)) {
        return PS_FORM_TESTS;
    }
    if (d->fba || d->colorMask != 0xF || d->fbmsk != 0 || st->aa1) {
        return PS_FORM_MASKS;
    }
    if (d->zwrite == RD_ZWRITE_ON || (d->test.zte && d->test.ztst != RD_ZTST_ALWAYS)) {
        return PS_FORM_DEPTH;
    }
    if (st->useOffset != 0 || st->uvOffset[0] != 0.0f || st->uvOffset[1] != 0.0f) {
        return PS_FORM_OFFSET;
    }
    /* a flat 0x80; under the present fold any flat tint with MODULATE and
     * TCC RGBA (the form its self-test draws) */
    const bool grey = v[0].rgba[0] == 0x80 && v[0].rgba[1] == 0x80 && v[0].rgba[2] == 0x80 &&
                      v[0].rgba[3] == 0x80;
    const bool modulate = d->texFn == RD_TEXFN_MODULATE && d->tcc == RD_TCC_RGBA;
    if (memcmp(v[0].rgba, v[1].rgba, 4) != 0 || !(grey || (fold && modulate))) {
        return PS_FORM_TINT;
    }
    return rd__a1x_gs_keep() ? PS_FORM_OK : PS_FORM_GS_KEEP;
}

/* every GS pixel of the target covered (rd_replay.c extendFullFrame then
 * leaves the pair as it is, so its UVs keep their line) */
static bool coversPixels(const RdScreenVtx v[2], const RdStateBlock *st, const RdTargetRec *d)
{
    const int32_t ox = 2048 - (int32_t)(st->gsW >> 1), oy = 2048 - (int32_t)(st->gsH >> 1);
    const int32_t x0 = v[0].x < v[1].x ? v[0].x : v[1].x, x1 = v[0].x < v[1].x ? v[1].x : v[0].x;
    const int32_t y0 = v[0].y < v[1].y ? v[0].y : v[1].y, y1 = v[0].y < v[1].y ? v[1].y : v[0].y;
    return (int32_t)(ceil16(x0) / 16) - ox <= 0 &&
           (int32_t)(ceil16(x1) / 16) - 1 - ox >= (int32_t)d->w - 1 &&
           (int32_t)(ceil16(y0) / 16) - oy <= 0 &&
           (int32_t)(ceil16(y1) / 16) - 1 - oy >= (int32_t)d->h - 1;
}

/* c the black sprite (untextured RD_POST_REDUCTION) the walk is at: the
 * plan of the pair, RD_PS_WHY_NONE when the reduction may go undrawn;
 * *texOrd the textured sprite's ordinal */
static int planPair(Replay *r, const RdFrame *f, const RdCmd *c, bool strips, PsPlan *out,
                    uint32_t *texOrd, bool foldOn)
{
    RdPresentSceneIn in;
    memset(&in, 0, sizeof(in));
    in.on = true;
    in.device = g_rd.hasDevice && g_rd.fs[RD_FS_BLIT_SCENE].id != 0;
    in.window = g_rdWin.first != 0;
    in.msaa = rd_aa_samples(rd__aa_mode()) > 1u;
    in.uber = rd__uber_on();
    in.upscaler = g_rd.settings.upscale != RD_UPSCALE_OFF || rd__upscale_point_on();
    /* the layer in force (SCENE lent to the composite), not its switch:
     * rd__layer_on is on on every device, the layer only runs under a
     * temporal upscaler (the phone's rc6: kept every replay for the switch) */
    in.layer = rd__layer_active();
    in.borderOpen = rd__replay_border_open();
    in.strips = strips && !foldOn; /* the fold draws them */
    in.presentWhy = rd__present_scene_present_why();
    memset(out, 0, sizeof(*out));
    const uint32_t disp = r->st.color, scene = rd_target(RD_TARGET_SCENE).id;
    /* the command's place in the frame */
    int l = -1;
    uint32_t i = 0;
    for (int k = 0; k < RD_LIST_COUNT && l < 0; k++) {
        const RdCmdList *list = &f->lists[k];
        if (list->count && c >= list->cmds && c < list->cmds + list->count) {
            l = k;
            i = (uint32_t)(c - list->cmds);
        }
    }
    const RdCmd *tc = NULL;
    RdStateBlock st = r->st;
    uint32_t j = i + 1u;
    if (l >= 0) {
        const RdCmdList *list = &f->lists[l];
        for (; j < list->count; j++) {
            const RdCmd *e = &list->cmds[j];
            if (rd__cmd_is_state(e->type)) {
                (void)rd__apply_state(&st, e);
                continue;
            }
            if (e->type == RDC_NOP || e->type == RDC_OVERLAY_TEXT) {
                continue;
            }
            if (e->type == RDC_POST_STUB && e->b[0] == RD_POST_REDUCTION && st.ds.texEnabled) {
                tc = e;
            }
            break;
        }
    }
    RdScreenVtx v[2];
    memset(v, 0, sizeof(v));
    const RdTargetRec *d = rd__target_rec(disp);
    const RdTargetRec *sc = rd__target_rec(scene);
    in.scaled = true; /* unless the textured sprite says otherwise */
    s_formWhy = !tc ? PS_FORM_NO_SPRITE : PS_FORM_TARGETS;
    if (tc && d && sc && d->color.id && sc->color.id && d->format == RHI_FMT_RGBA8_UNORM &&
        sc->format == RHI_FMT_RGBA8_UNORM) {
        bool scaled = false;
        s_formWhy = texturedForm(&st, f, tc, disp, scene, v, &scaled, foldOn);
        if (s_formWhy == PS_FORM_OK && !coversPixels(v, &st, d)) {
            s_formWhy = PS_FORM_COVER;
        }
        in.formOk = s_formWhy == PS_FORM_OK;
        in.scaled = scaled;
    }
    if (in.formOk) {
        /* the one test the replay's sampler asks too (the sprite read by
         * nearest wherever it holds: the fold's Load the same texel) */
        in.mapOk = rd__reduce_one_texel(v, st.gsW, st.gsH, d, sc, &out->dx, &out->dy);
    }
    *texOrd = g_rdStoreOrd + (j - i);
    RdFadesFold fold;
    memset(&fold, 0, sizeof(fold));
    const bool folded = in.formOk && rd__fades_fold_present(*texOrd, false, &fold);
    /* the fold planned for the hardware sprite (the steps after the
     * filter), at most RD_FADES_FOLD_STEPS of them, none on the bars alone */
    if (in.formOk && folded && !(fold.scaled && (fold.meta & 7u) <= 4u)) {
        in.formOk = false;
        s_formWhy = PS_FORM_FOLD;
    }
    /* the bars: the present fold's g takes them (blit_fold_ps and
     * blit_fold_float_ps test SCENE row q.y as sprite_fold tests the row it
     * reads: the same texel in the nearest window); blit_scene_ps does not */
    in.bars = folded && (fold.meta & 0xF0u) != 0u && !foldOn;
    /* nothing after the textured sprite touches DISPLAY or SCENE */
    if (in.formOk && l >= 0) {
        RdStateBlock at = st;
        for (int k = l; k < RD_LIST_COUNT && !in.after; k++) {
            const RdCmdList *list = &f->lists[k];
            for (uint32_t e = k == l ? j + 1u : 0u; e < list->count; e++) {
                const RdCmd *q = &list->cmds[e];
                if (rd__cmd_is_state(q->type)) {
                    (void)rd__apply_state(&at, q);
                    continue;
                }
                if (touches(q, &at, disp) || touches(q, &at, scene)) {
                    in.after = true;
                    break;
                }
            }
        }
    }
    const int why = rd__present_scene_why(&in);
    if (why != RD_PS_WHY_NONE) {
        return why;
    }
    if (foldOn) {
        /* the strips at the reduction's own U, the present's box one DISPLAY
         * texel a pixel, the self-test passed for these sizes (asked for
         * them the first time: the reduction drawn until it has run) */
        RdFoldTestIn t;
        memset(&t, 0, sizeof(t));
        if (strips && !rd__present_fold_strips(&st, f, tc, d, sc, &out->st, t.strip)) {
            return RD_PS_WHY_STRIPS;
        }
        if (!strips) {
            out->st.lcols = 0u;
            out->st.rfirst = 0xFFFFu;
        }
        if (!rd__present_fold_box(d->tw, d->th)) {
            return RD_PS_WHY_FOLD_BOX;
        }
        t.dispW = d->tw;
        t.dispH = d->th;
        t.dispGsW = st.gsW;
        t.dispGsH = st.gsH;
        t.dispSx = d->sx;
        t.dispSy = d->sy;
        t.dispOx = d->ox;
        t.sceneW = sc->tw;
        t.sceneH = sc->th;
        t.sceneGsW = sc->w;
        t.sceneGsH = sc->h;
        t.sceneSx = sc->sx;
        t.sceneOx = sc->ox;
        t.dx = out->dx;
        t.dy = out->dy;
        t.strips = strips;
        t.st = out->st;
        memcpy(t.tex, v, sizeof(t.tex));
        if (!rd__present_fold_ready(&t)) {
            rd__present_fold_ask(&t);
            return RD_PS_WHY_FOLD_TEST;
        }
        out->fold = true;
    }
    out->disp = disp;
    out->scene = scene;
    out->dispGen = d->gen;
    out->sceneGen = sc->gen;
    out->dispTex = d->color.id;
    out->sceneTex = sc->color.id;
    for (int k = 0; k < 4; k++) {
        out->col[k] = v[0].rgba[k];
    }
    out->mode = ICO_DF_TEXTURED | (st.ds.texFn == RD_TEXFN_DECAL ? ICO_DF_DECAL : 0u) |
                (st.ds.tcc == RD_TCC_RGBA ? ICO_DF_TCC_RGBA : 0u);
    if (folded) {
        out->mode |= ICO_DF_FOLD;
        memcpy(out->steps, fold.steps, sizeof(out->steps));
        out->meta = fold.meta;
        out->alphas = fold.alphas;
    }
    out->bars = folded ? fold.bars : 0xFFFF0000u;
    out->frame = f->number;
    return RD_PS_WHY_NONE;
}

bool rd__present_scene_skip(struct Replay *rp, const RdFrame *f, const RdCmd *c, bool strips)
{
    if (c->type != RDC_POST_STUB || c->b[0] != RD_POST_REDUCTION) {
        return false;
    }
    Replay *r = rp;
    if (s_ps.armed) {
        s_ps.armed = false;
        if (s_ps.armedReplay == g_rd.replayCounter && s_ps.armedOrd == g_rdStoreOrd) {
            return true; /* the textured sprite planned with the black one */
        }
    }
    if (r->st.ds.texEnabled) {
        rd__crack_end_settle(r, RD_CE_WHY_KEPT); /* an owed crack fill before it */
        return false; /* a textured sprite without its black one: drawn */
    }
    PsPlan plan;
    uint32_t texOrd = 0;
    const bool fold = rd__present_fold_wanted();
    if (!rd__present_scene_on() && !fold) {
        if (PS_PROBE && s_ps.probeReplay != g_rd.replayCounter) {
            /* the rc's count with the switch off: the plan, never taken */
            s_ps.probeReplay = g_rd.replayCounter;
            const int would = planPair(r, f, c, strips, &plan, &texOrd, false);
            s_ps.probeWhy[would]++;
            if (would == RD_PS_WHY_FORM && s_formWhy > PS_FORM_OK && s_formWhy < PS_FORM_COUNT) {
                s_ps.probeForm[s_formWhy]++;
            }
        }
        if (rd__fold_float_row_now() == 2 && !rd__present_scene_on() &&
            planPair(r, f, c, strips, &plan, &texOrd, true) == RD_PS_WHY_NONE) {
            g_rdPerf.rowReplaced++; /* the bench's fold-off row: a fold the row kept drawn */
        }
        rd__crack_end_settle(r, RD_CE_WHY_KEPT);
        return false;
    }
    const int why = planPair(r, f, c, strips, &plan, &texOrd, fold);
    if (why != RD_PS_WHY_NONE) {
        noteKept(why, f->number);
        rd__crack_end_settle(r, RD_CE_WHY_KEPT); /* the owed crack fill before the reduction */
        return false;
    }
    /* the crack fill at the end (rd_crack_end.h): a fold debt takes the owed
     * fill into blit_fold_ps; else it is drawn here, before the debt */
    memset(plan.late, 0, sizeof(plan.late));
    if (plan.fold) {
        (void)rd__crack_end_take(r, rd__target_rec(plan.scene), &plan.st, plan.late);
    } else {
        rd__crack_end_settle(r, RD_CE_WHY_NOFOLD);
    }
    if ((plan.mode & ICO_DF_FOLD) != 0u) {
        (void)rd__fades_fold_present(texOrd, true, NULL); /* the fold taken */
    }
    s_ps.debt = plan;
    s_ps.owed = true;
    s_ps.armed = true;
    s_ps.armedReplay = g_rd.replayCounter;
    s_ps.armedOrd = texOrd;
    s_ps.skipped++;
    s_ps.skipReplay = (uint64_t)g_rd.replayCounter + 1u;
    g_rdPerf.presentSceneSkipped = 1;
    static bool said;
    if (!said) {
        said = true;
        const RdTargetRec *sc = rd__target_rec(plan.scene);
        rd__log("present from SCENE: the reduction not drawn (frame %u): DISPLAY is SCENE "
                "through the reduction's steps at a whole offset (%d, %d) texels (SCENE %ux%u "
                "at %.4gx%.4g, %u fold steps); the present samples SCENE, every other reader "
                "gets DISPLAY drawn on demand (reported once)",
                plan.frame, plan.dx, plan.dy, sc ? sc->tw : 0, sc ? sc->th : 0,
                sc ? (double)sc->sx : 0.0, sc ? (double)sc->sy : 0.0, plan.meta & 7u);
    }
    return true;
}

/* -------------------------------------------------------------- the draw */

/* blit_scene_ps's DrawCB: the plan's g, the offset, load (DISPLAY drawn one
 * texel a pixel) or the present's filter, the colour adjustment */
static void fillCb(IcoDrawCB *cb, bool load, bool tone)
{
    if (s_ps.debt.fold) {
        /* blit_fold_ps: g's words, the offset, the strips (always one texel
         * a pixel: no load flag) */
        memcpy(cb->col, s_ps.debt.col, sizeof(cb->col));
        cb->mode[0] = s_ps.debt.mode;
        cb->mode[3] = tone ? 1u : 0u;
        memcpy(cb->aux0, s_ps.debt.steps, sizeof(cb->aux0));
        cb->aux1[0] = s_ps.debt.meta;
        cb->aux1[1] = s_ps.debt.alphas;
        cb->scale[0] = (float)s_ps.debt.dx;
        cb->scale[1] = (float)s_ps.debt.dy;
        rd__present_fold_cb(cb, &s_ps.debt.st);
        cb->mode[2] = s_ps.debt.bars; /* the fades fold's bars (blit_straight.hlsl) */
        memcpy(cb->blend, s_ps.debt.late, sizeof(cb->blend)); /* the crack fill at the end's */
        return;
    }
    memcpy(cb->col, s_ps.debt.col, sizeof(cb->col));
    cb->mode[0] = s_ps.debt.mode;
    cb->mode[3] = tone ? 1u : 0u;
    memcpy(cb->aux0, s_ps.debt.steps, sizeof(cb->aux0));
    cb->aux1[0] = s_ps.debt.meta;
    cb->aux1[1] = s_ps.debt.alphas;
    cb->scale[0] = (float)s_ps.debt.dx;
    cb->scale[1] = (float)s_ps.debt.dy;
    cb->scale[2] = load ? 1.0f : 0.0f;
}

static void countDrawn(int why)
{
    s_ps.drawn++;
    s_ps.drawWhy[why]++;
    g_rdPerf.presentSceneDrawn++;
    g_rdPerf.presentSceneDrawWhy = (uint32_t)why;
    static uint32_t seen;
    seen++;
    if (seen <= 8u || seen % 100u == 0u) {
        rd__log("present from SCENE: DISPLAY drawn on demand from SCENE (frame %u's): %s (the "
                "first 8, then every 100th: %u so far)",
                s_ps.debt.frame, kWhy[why], seen);
    }
}

bool rd__present_scene_draw(RhiCommandList cl, int why)
{
    if (!s_ps.owed) {
        return false;
    }
    s_ps.owed = false;
    s_ps.armed = false;
    const RdTargetRec *dc, *scc;
    if (!debtTargets(&dc, &scc)) {
        return false; /* DISPLAY made again: it holds nothing of that frame either way */
    }
    RdTargetRec *d = rd__target_rec(s_ps.debt.disp);
    RdTargetRec *sc = rd__target_rec(s_ps.debt.scene);
    const int fs = rd__present_scene_fs();
    RdPipeKeyInt k = rd__post_key(RD_VS_BLIT, (uint8_t)fs, d->format);
    const RhiPipeline pipe = g_rd.fs[fs].id ? rd__get_pipeline(&k) : (RhiPipeline){0};
    if (!sceneSame(scc) || !pipe.id) {
        s_lost = true;
        rd__log("present from SCENE: DISPLAY could not be drawn from SCENE (%s; frame %u): it "
                "holds an older picture; the present from SCENE is off from now on",
                pipe.id ? "SCENE made again" : "no blit_scene_ps or blit_fold_ps pipeline",
                s_ps.debt.frame);
        return false;
    }
    /* a plain pass, as the present's own (its pipeline is the box blit's
     * kind: rd__post_key), on whatever DISPLAY's passes are begun as */
    rd__transition(cl, sc->color, &sc->colorState, RHI_STATE_SHADER_READ);
    const bool late = s_ps.debt.fold && s_ps.debt.late[3] != 0u;
    if (late) {
        rd__transition(cl, sc->depth, &sc->depthState, RHI_STATE_DEPTH_READ); /* the end fill's */
    }
    rd__transition(cl, d->color, &d->colorState, RHI_STATE_RENDER_TARGET);
    RhiRenderPassDesc p;
    memset(&p, 0, sizeof(p));
    p.color[0].texture = d->color;
    p.color[0].load = RHI_LOAD_DONT_CARE; /* every texel written */
    p.colorCount = 1;
    p.width = d->tw;
    p.height = d->th;
    rhi_cmd_begin_render_pass(cl, &p);
    const RhiViewport vp = {0.0f, 0.0f, (float)d->tw, (float)d->th, 0.0f, 1.0f};
    rhi_cmd_set_viewport(cl, &vp);
    const RhiRect all = {0, 0, d->tw, d->th};
    rhi_cmd_set_scissor(cl, &all);
    IcoDrawCB cb;
    memset(&cb, 0, sizeof(cb));
    fillCb(&cb, true, false);
    cb.uvRect[2] = (float)d->tw;
    cb.uvRect[3] = (float)d->th;
    cb.tex[0] = (float)d->tw;
    cb.tex[1] = (float)d->th;
    cb.tex[2] = 1.0f / (float)d->tw;
    cb.tex[3] = 1.0f / (float)d->th;
    rd__set_pipeline(cl, pipe, &k);
    rd__bind_uniform(cl, 0, rd__frame_group(d->tw, d->th, 0.0f, 0.0f));
    rd__bind_uniform(cl, 1, rd__draw_group(&cb));
    /* the fold's strips sample with the reduction's LINEAR CLAMP sampler
     * (its middle reads by Load) */
    const RdFilter flt = s_ps.debt.fold ? RD_FILTER_LINEAR : RD_FILTER_NEAREST;
    rhi_cmd_set_bind_group(
        cl, 2,
        rd__present_scene_group(sc->color, rd__sampler(flt, flt, RD_WRAP_CLAMP, RD_WRAP_CLAMP)));
    rhi_cmd_draw(cl, 3, 0, 1);
    rhi_cmd_end_render_pass(cl);
    countDrawn(why >= 0 && why < RD_PS_WHY_COUNT ? why : RD_PS_WHY_READBACK);
    return true;
}

void rd__present_scene_begin(const RdFrame *f, int keep)
{
    s_ps.armed = false;
    if (active()) {
        s_ps.replays++;
        tenSeconds();
    } else if (PS_PROBE) {
        s_ps.probeReplays++;
        tenSeconds();
    }
    if (!s_ps.owed) {
        return;
    }
    const RdTargetRec *d, *sc;
    if (!debtTargets(&d, &sc)) {
        s_ps.owed = false; /* DISPLAY made again (cleared before the walk) */
        return;
    }
    if (d->clearPending) {
        s_ps.owed = false; /* DISPLAY cleared before the walk (rd__clear_new_targets) */
        return;
    }
    int why = RD_PS_WHY_NONE;
    int v = rd__present_scene_settle(f, keep, s_ps.debt.disp, s_ps.debt.scene, &why);
    if (sc && sc->clearPending && v == RD_PS_SETTLE_KEEP) {
        /* SCENE is cleared before the walk (a self-test's "the next replay
         * starts SCENE from its clear", rd_fog_path.c, rd_fx_plan.c,
         * rd_shadow_tile.c, rd_msaa_shadow.c) without a new texture: a frame
         * touching neither target would present the cleared SCENE, so
         * DISPLAY is drawn now, before the clear */
        v = RD_PS_SETTLE_DRAW;
        why = RD_PS_WHY_SCENE;
    }
    if (v == RD_PS_SETTLE_KEEP) {
        return; /* nothing touches either: the present reads SCENE again */
    }
    if (v == RD_PS_SETTLE_DROP && !g_rdWin.first) {
        /* DISPLAY written whole before anything reads it (a pass window
         * may stop the walk before that: drawn then) */
        s_ps.owed = false;
        return;
    }
    if (v == RD_PS_SETTLE_DROP) {
        why = RD_PS_WHY_SCENE;
    }
    /* in the replay's list before its first pass, with the plain FrameCB
     * mapping (the exact viewport is the lists' own: rd_replay.c
     * setViewport) */
    rd__replay_vp_exact(false);
    (void)rd__present_scene_draw(rd__replay_cl(), why);
    rd__replay_vp_exact(true);
}

void rd__present_scene_pass_note(uint32_t id)
{
    if (!s_ps.owed || id == 0u || id != s_ps.debt.disp ||
        s_ps.skipReplay != (uint64_t)g_rd.replayCounter + 1u) {
        return;
    }
    s_ps.dispPasses++;
    static bool said;
    if (!said) {
        said = true;
        rd__log("present from SCENE: a pass on DISPLAY begun at the frame's command %u after the "
                "reduction was not drawn (frame %u): DISPLAY's pass is kept (reported once)",
                g_rdStoreOrd, s_ps.debt.frame);
    }
}

void rd__present_scene_readback(uint32_t id)
{
    if (!s_ps.owed || id != s_ps.debt.disp || !g_rd.hasDevice) {
        return;
    }
    /* a frame of the renderer's own (the ring's slot for the two uniforms;
     * rd_video.c's way) */
    if (!rd__begin_own_frame(64u * 1024u)) {
        return;
    }
    RhiCommandList cl = rhi_begin_commands();
    if (!cl.id) {
        return;
    }
    (void)rd__present_scene_draw(cl, RD_PS_WHY_READBACK);
    rhi_end_commands(cl);
    rhi_submit(cl);
}

/* ----------------------------------------------------------- the present */

bool rd__present_scene_fold(void)
{
    return s_ps.owed && s_ps.debt.fold;
}

int rd__present_scene_fs(void)
{
    /* the fold's body: g in float where on and the form holds (rd_fold_float.c) */
    return s_ps.debt.fold ? rd__fold_float_fs(s_ps.debt.mode) : RD_FS_BLIT_SCENE;
}

const char *rd__present_scene_last_kept(void)
{
    return s_ps.lastKept > 0 && s_ps.lastKept < RD_PS_WHY_COUNT ? kWhy[s_ps.lastKept]
                                                                : "the reduction drawn";
}

bool rd__present_scene_ready(RhiFormat outFmt)
{
    const int fs = rd__present_scene_fs();
    if (!g_rd.fs[fs].id) {
        return false;
    }
    RdPipeKeyInt k = rd__post_key(RD_VS_BLIT, (uint8_t)fs, outFmt);
    return rd__get_pipeline(&k).id != 0;
}

RhiTexture rd__present_scene_texture(RhiCommandList cl)
{
    RdTargetRec *sc = rd__target_rec(s_ps.debt.scene);
    rd__transition(cl, sc->color, &sc->colorState, RHI_STATE_SHADER_READ);
    if (s_ps.debt.fold && s_ps.debt.late[3] != 0u) {
        rd__transition(cl, sc->depth, &sc->depthState, RHI_STATE_DEPTH_READ); /* the end fill's */
    }
    return sc->color;
}

RhiBindGroup rd__present_scene_group(RhiTexture color, RhiSampler s)
{
    const RdTargetRec *sc = rd__target_rec(s_ps.debt.scene);
    if (s_ps.debt.fold && s_ps.debt.late[3] != 0u && sc && sc->depth.id) {
        return rd__crack_end_group(color, s, sc->depth); /* t2 SCENE's depth */
    }
    return rd__tex_group(color, s);
}

void rd__present_scene_cb(struct IcoDrawCB *cb, bool tone)
{
    fillCb(cb, false, tone);
}

bool rd__present_scene_watch_cb(uint32_t disp, struct IcoDrawCB *cb)
{
    if (!rd__present_scene_owed() || s_ps.debt.disp != disp) {
        return false;
    }
    if ((s_ps.debt.meta & 0xF0u) != 0u) {
        return false; /* the bars: flick_tiles_ps's g takes none (a gap in the watch) */
    }
    memcpy(cb->col, s_ps.debt.col, sizeof(cb->col));
    cb->mode[0] = s_ps.debt.mode; /* ICO_DF_TEXTURED always: the shader's switch to g */
    memcpy(cb->aux0, s_ps.debt.steps, sizeof(cb->aux0));
    cb->aux1[1] = s_ps.debt.meta;
    cb->aux1[2] = s_ps.debt.alphas;
    cb->scale[2] = (float)s_ps.debt.dx;
    cb->scale[3] = (float)s_ps.debt.dy;
    /* the present fold's strips (flick_tiles_ps reads them as blit_fold_ps
       does; none: no column below 0 or from 0xFFFF) */
    cb->blend[0] = s_ps.debt.fold
                       ? (s_ps.debt.st.lcols & 0xFFFFu) | ((s_ps.debt.st.rfirst & 0xFFFFu) << 16)
                       : 0xFFFF0000u;
    memcpy(&cb->blend[1], &s_ps.debt.st.u[0], sizeof(float));
    memcpy(&cb->blend[2], &s_ps.debt.st.u[1], sizeof(float));
    return true;
}

void rd__present_scene_shown(void)
{
    s_ps.shown++;
    g_rdPerf.presentSceneShown = 1;
}
