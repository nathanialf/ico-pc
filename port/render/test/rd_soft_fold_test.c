/* rd_soft_fold_test.c: the softening applied in the reduction
 * (port/render/rd_soft_fold.c), CPU only, without a device
 * (rd__init_record_only):
 *
 *   lerp    rd__soft_fold_lerp (soft_fold_ps's soft_fold_blend_ch) with r
 *           64 is the fixed-function blender's bytes (the factor k / 128
 *           held as an 8-bit level, Cs F + Cd (1 - F) in floats, the
 *           nearest level) for every Cs, Cd and k 0..0x80; the fold's first
 *           form (the exact quotient) a level up on a quarter of FIX 64's
 *           pairs (what the phones' checks failed on); with r 0 the GS's
 *           floor ((Cs - Cd) k >> 7) + Cd
 *   chain   the start-up check's two FIX pairs (39 then 38, 24 then 64)
 *           over every SCENE level and both composites' levels: the two
 *           passes' model (each composite stored) equals the fold's lerps
 *   axis    rd__soft_fold_axis on rd_post.c's composite corners at scale 2.5
 *           (the map worked by hand: AA0 u = 0.225 + 0.2 q texels, AA1
 *           0.2375 + 0.1 q), at scale 1 (no snap, no shift), a sprite
 *           short of the target's texels refused, a degenerate one refused;
 *           at the phones' scales (SCENE 3042x1440 for 816x448 GS, 2366x1080
 *           for 848x448, 3040x1440 and 2364x1080 for 512x512) the map is
 *           the snapped sprite's line interpolated at every texel centre
 *           and the sprite covers every texel
 *   gate    rd__soft_fold_gate: equal pictures hold; two levels on one
 *           channel hold, three fail; a level on every channel (a shade)
 *           or on three quarters of them fails on the mean, a level on an
 *           eighth or on half of them holds
 *   plan    rd__soft_fold_plan on frames recorded through rd_post as the
 *           game records them (list 10's downsample and composite, list
 *           12's reduction) with SCENE at scale 2.5 and DISPLAY at full
 *           height: both composites folded (AA1 then AA0, their FIX, their
 *           ordinals the list's third and fourth screen commands, the
 *           reduction's textured sprite's, the offset (1, 0), the maps
 *           above); AA0 alone; no composite (nothing counted); a menu
 *           sprite onto SCENE in list 11 (between); a draw onto SCENE after
 *           the reduction (after); the composites' FIX above 0x80 or a
 *           nearest filter (composite); scale 1 (the GS sprite model); a
 *           keep frame (nothing of list 10)
 *   words   ICO_RD_SOFT_FOLD's words, the reasons' texts, no key and no
 *           skip without a device */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "rd_replay.h"
#include "rd_soft_fold.h"
#include "shader_consts.h"
#include "../../test/ico_check.h"

/* The composite's pass on the device: the fixed-function blender with the
 * factor FIX / 128 (dual-source c1 or the colour pass's alpha) converted to
 * the 8-bit attachment's precision to the nearest, then Cs F + Cd (1 - F)
 * in floats, stored to the nearest level.  (The model the phones' start-up
 * checks fit: on the Pixel 4 XL and the owner's Pixel the old fold's
 * exact quotient was a level apart on 638379 and 667177 of 6935760
 * channels, mean +0.0495 and +0.0550; this model gives 607373 and +0.0504
 * on the check's own random sources.) */
static int blenderModel(int cd, int cs, int k)
{
    const double f = floor((double)k / 128.0 * 255.0 + 0.5) / 255.0;
    const double v = (double)cs / 255.0 * f + (double)cd / 255.0 * (1.0 - f);
    return (int)floor(v * 255.0 + 0.5);
}

static void checkLerp(void)
{
    long bad = 0, badFloor = 0, oldApart = 0, oldSum = 0;
    for (int k = 0; k <= 0x80; k++) {
        for (int cs = 0; cs < 256; cs++) {
            for (int cd = 0; cd < 256; cd++) {
                const int want = blenderModel(cd, cs, k);
                const int got = rd__soft_fold_lerp(cd, cs, k, 64);
                bad += got != want || got < 0 || got > 255;
                const int floorGs = (((cs - cd) * k) >> 7) + cd;
                badFloor += rd__soft_fold_lerp(cd, cs, k, 0) != floorGs;
                if (k == 64) {
                    /* the fold's first form: the exact quotient, half up */
                    const int old = (cs * k + cd * (128 - k) + 64) / 128;
                    oldApart += old != want;
                    oldSum += old - want;
                }
            }
        }
    }
    CHECK(bad == 0, "the blender's arithmetic: %ld values apart", bad);
    CHECK(badFloor == 0, "the GS's floor: %ld values apart", badFloor);
    /* the test the first form failed: FIX 64 is 128 / 255 to the blender */
    CHECK(oldApart == 16384 && oldSum == 16384,
          "the exact quotient at FIX 64 against the blender: %ld apart, sum %+ld (want a level "
          "up on 16384 of 65536)",
          oldApart, oldSum);
}

/* The start-up check's cases over their whole input range: SCENE's texel
 * cd and the two composites' texels cs1, cs2 at every level, the
 * composites drawn by the blender model one after the other (each stored
 * to 8 bits) against the fold's two lerps in one go */
static void checkChain(void)
{
    static const int kFix[2][2] = {{39, 38}, {24, 64}};
    for (int c = 0; c < 2; c++) {
        long apart = 0;
        for (int cd = 0; cd < 256; cd++) {
            for (int a = 0; a < 256; a++) {
                const int fold1 = rd__soft_fold_lerp(cd, a, kFix[c][0], 64);
                const int pass1 = blenderModel(cd, a, kFix[c][0]);
                for (int b = 0; b < 256; b++) {
                    apart += rd__soft_fold_lerp(fold1, b, kFix[c][1], 64) !=
                             blenderModel(pass1, b, kFix[c][1]);
                }
            }
        }
        CHECK(apart == 0, "FIX %d then %d over every level: %ld texels apart", kFix[c][0],
              kFix[c][1], apart);
    }
}

static void checkAxis(void)
{
    double a = 0.0, b = 0.0;
    /* AA0's composite over a 512-line frame of 512 GS pixels (rd_post.c
     * postAaComposite): corners a quarter pixel before the frame, UVs 4 ..
     * 4 + 4096 (12.4), SCENE at 2.5 texels a GS pixel, 1280 of them */
    const int32_t o16 = 16 * (2048 - 256), x0 = o16 - 4, x1 = x0 + 16 * 512;
    CHECK(rd__soft_fold_axis(x0, x1, 0.25, 256.25, o16, 2.5, 0.0, 1280, 256, &a, &b),
          "AA0 at 2.5: refused");
    CHECK(fabs(a * 256.0 - 0.2) < 1e-9 && fabs(b * 256.0 - 0.225) < 1e-9,
          "AA0 at 2.5: u = %.9f q + %.9f texels (want 0.2 q + 0.225)", a * 256.0, b * 256.0);
    CHECK(rd__soft_fold_axis(x1, x0, 256.25, 0.25, o16, 2.5, 0.0, 1280, 256, &a, &b) &&
              fabs(a * 256.0 - 0.2) < 1e-9 && fabs(b * 256.0 - 0.225) < 1e-9,
          "the corners the other way round: the same line");
    CHECK(rd__soft_fold_axis(x0, x1, 0.25, 128.25, o16, 2.5, 0.0, 1280, 128, &a, &b) &&
              fabs(a * 128.0 - 0.1) < 1e-9 && fabs(b * 128.0 - 0.2375) < 1e-9,
          "AA1 at 2.5: u = %.9f q + %.9f texels (want 0.1 q + 0.2375)", a * 128.0, b * 128.0);
    /* scale 1: no snap, no shift: u = 0.25 + (q + 0.25) / 2 */
    CHECK(rd__soft_fold_axis(x0, x1, 0.25, 256.25, o16, 1.0, 0.0, 512, 256, &a, &b) &&
              fabs(a * 256.0 - 0.5) < 1e-9 && fabs(b * 256.0 - 0.375) < 1e-9,
          "AA0 at 1: u = %.9f q + %.9f texels (want 0.5 q + 0.375)", a * 256.0, b * 256.0);
    /* a sprite ending a GS pixel short of the target's last texels */
    CHECK(!rd__soft_fold_axis(x0, x1 - 16, 0.25, 256.25, o16, 2.5, 0.0, 1280, 256, &a, &b),
          "a sprite short of the target covers it");
    CHECK(!rd__soft_fold_axis(x0, x0, 0.25, 256.25, o16, 2.5, 0.0, 1280, 256, &a, &b),
          "a degenerate sprite taken");
}

/* One axis of a composite at a phone's scale against the rasterizer's
 * line: the corners snapped up to whole GS pixels and the UVs moved along
 * the line less the sample shift (rd_replay.c snapAxis, setUvShift), the
 * snapped corners placed in SCENE's texels (GS g at texel (g - o) s + 1/2,
 * FrameCB's half texel), the UV interpolated linearly between them at each
 * texel centre q + 1/2, and the top-left rule on every centre */
static void axisPhone(const char *what, uint32_t n, uint32_t gs, uint32_t span, uint32_t aa)
{
    const double s = (double)n / (double)gs;
    const int32_t o16 = 16 * (2048 - (int32_t)(gs / 2u)), pa = o16 - 4,
                  pb = pa + 16 * (int32_t)span;
    const double ua = 0.25, ub = 0.25 + (double)aa;
    double a = 0.0, b = 0.0;
    const bool ok = rd__soft_fold_axis(pa, pb, ua, ub, o16, s, 0.0, n, aa, &a, &b);
    const double dudp = (ub - ua) / ((double)(pb - pa) / 16.0);
    const double shift = (s - 1.0) / (2.0 * s);
    const int32_t ca = (pa + 15) & ~15, cb = (pb + 15) & ~15;
    const double su0 = ua + (double)(ca - pa) / 16.0 * dudp - shift * dudp;
    const double su1 = ub + (double)(cb - pb) / 16.0 * dudp - shift * dudp;
    const double xa = ((double)(ca - o16) / 16.0) * s + 0.5;
    const double xb = ((double)(cb - o16) / 16.0) * s + 0.5;
    double worst = 0.0;
    bool covered = true;
    for (uint32_t q = 0; q < n; q++) {
        const double px = (double)q + 0.5;
        covered = covered && px >= xa && px < xb;
        const double u = su0 + (px - xa) * (su1 - su0) / (xb - xa);
        const double d = fabs(u - ((double)q * a + b) * (double)aa);
        worst = d > worst ? d : worst;
    }
    CHECK(ok && covered && worst < 1e-6,
          "%s (%u texels for %u GS, %.4f a GS pixel, AA %u): map %s, covered %d, %.3g texels "
          "from the line",
          what, n, gs, s, aa, ok ? "taken" : "refused", (int)covered, worst);
}

static void checkAxisPhones(void)
{
    /* SCENE and the GS frame: the Pixel 4 XL's play (its log: 816x448 at
     * 3042x1440) and start-up (512x512 at 3040x1440), the owner's Pixel's
     * play (848x448 at 2366x1080) and start-up (512x512 at 2364x1080);
     * gsb_antiAlias's sprite 512 lines over 448 (the same share over 512),
     * AA1 a quarter and AA0 a half of the frame */
    static const struct {
        const char *name;
        uint32_t w, h, gsW, gsH;
    } kPhone[4] = {
        {"p4xl play", 3042, 1440, 816, 448},
        {"p4xl start", 3040, 1440, 512, 512},
        {"pixel play", 2366, 1080, 848, 448},
        {"pixel start", 2364, 1080, 512, 512},
    };

    for (int i = 0; i < 4; i++) {
        const uint32_t span = kPhone[i].gsH + kPhone[i].gsH / 7u;
        for (uint32_t d = 4; d >= 2; d /= 2) {
            axisPhone(kPhone[i].name, kPhone[i].w, kPhone[i].gsW, kPhone[i].gsW, kPhone[i].gsW / d);
            axisPhone(kPhone[i].name, kPhone[i].h, kPhone[i].gsH, span, span / d);
        }
    }
}

static void checkGate(void)
{
    enum { W = 8, H = 4 };

    uint8_t a[W * H * 4], b[W * H * 4];
    for (int i = 0; i < W * H * 4; i++) {
        /* below 251: a level or three added never wraps past 255 (i * 7 + 3
           is 255 at i 36, where a level more read back as 255 levels less) */
        a[i] = (uint8_t)((i * 7 + 3) % 251);
    }
    RdSoftFoldGate g;
    memcpy(b, a, sizeof(b));
    rd__soft_fold_gate(a, W * 4, b, W * 4, W, H, &g);
    CHECK(g.holds && g.differ == 0 && g.largest == 0 && g.channels == W * H * 4, "equal");
    b[5] = (uint8_t)(a[5] + 2);
    rd__soft_fold_gate(a, W * 4, b, W * 4, W, H, &g);
    CHECK(g.holds && g.differ == 1 && g.largest == 2 && g.sum == 2, "two levels on a channel");
    b[5] = (uint8_t)(a[5] + 3);
    rd__soft_fold_gate(a, W * 4, b, W * 4, W, H, &g);
    CHECK(!g.holds && g.largest == 3, "three levels on a channel held");
    for (int i = 0; i < W * H * 4; i++) {
        b[i] = (uint8_t)(a[i] + 1);
    }
    rd__soft_fold_gate(a, W * 4, b, W * 4, W, H, &g);
    CHECK(!g.holds && g.largest == 1, "a level on every channel held (a shade)");
    memcpy(b, a, sizeof(b));
    for (int i = 0; i < W * H * 4; i += 8) {
        b[i] = (uint8_t)(a[i] + 1);
    }
    rd__soft_fold_gate(a, W * 4, b, W * 4, W, H, &g);
    CHECK(g.holds && g.differ == W * H / 2, "a level on an eighth of the channels refused");
    for (int i = 0; i < W * H * 4; i += 2) {
        b[i] = (uint8_t)(a[i] + 1);
    }
    rd__soft_fold_gate(a, W * 4, b, W * 4, W, H, &g);
    CHECK(g.holds && g.differ == W * H * 2, "a level on half the channels refused (the mean 0.5)");
    for (int i = 1; i < W * H * 4; i += 4) {
        b[i] = (uint8_t)(a[i] + 1);
    }
    rd__soft_fold_gate(a, W * 4, b, W * 4, W, H, &g);
    CHECK(!g.holds && g.largest == 1, "a level on three quarters of the channels held");
}

/* ------------------------------------------------------------- the plan */

enum { P_AA1 = 1, P_AA0 = 2, P_MENU = 4, P_AFTER = 8 };

static uint8_t s_fix1 = 39, s_fix0 = 38;
static bool s_nearest;

static const RdFrame *record(int what)
{
    rd_begin_frame();
    rd_select_list(0);
    rd_set_target(rd_target(RD_TARGET_SCENE), rd_target(RD_TARGET_SCENE), 512, 448,
                  RD_TARGET_OFFSET);
    static const uint8_t grey[4] = {60, 70, 80, 0x80};
    rd_clear_target(rd_target(RD_TARGET_SCENE), grey, 1, 0);
    rd_select_list(10);
    RdPostParams p;
    memset(&p, 0, sizeof(p));
    if (what & (P_AA1 | P_AA0)) {
        /* the game's frames reach list 10 with a bilinear filter (the
           glow's or the aura's last FILTER, the reduction's the frame
           before); a fresh state block holds nearest */
        rd__rec_filter(RD_FILTER_LINEAR, RD_FILTER_LINEAR);
        p.lines = 2;
        rd_post(RD_POST_AA_DOWNSAMPLE, &p);
        memset(&p, 0, sizeof(p));
        p.rgba[0] = (what & P_AA0) ? s_fix0 : 0;
        p.rgba[1] = (what & P_AA1) ? s_fix1 : 0;
        if (s_nearest) {
            rd__rec_filter(RD_FILTER_NEAREST, RD_FILTER_NEAREST);
        }
        rd_post(RD_POST_AA_COMPOSITE, &p);
        memset(&p, 0, sizeof(p));
    }
    rd_select_list(11);
    if (what & P_MENU) {
        static const uint8_t c[4] = {128, 128, 128, 128};
        rd_texture(rd_target_texture(rd_target(RD_TARGET_WORK0), RD_VIEW_RGBA), RD_TEXFN_MODULATE,
                   RD_TCC_RGBA);
        RdScreenVtx v[2];
        memset(v, 0, sizeof(v));
        v[0].x = 0x8000 - 16 * 16;
        v[0].y = 0x8000 - 16 * 16;
        v[1].x = 0x8000 + 16 * 16;
        v[1].y = 0x8000 + 16 * 16;
        v[1].s = v[1].t = 16.0f;
        v[0].q = v[1].q = 1.0f;
        memcpy(v[0].rgba, c, 4);
        memcpy(v[1].rgba, c, 4);
        rd_screen_prims(RD_PRIM_SPRITES, v, 2, RD_SPACE_UI, 1, 0);
    }
    rd_select_list(12);
    static const uint8_t tint[4] = {0x80, 0x80, 0x80, 0x80};
    memcpy(p.rgba, tint, 4);
    rd_post(RD_POST_REDUCTION, &p);
    if (what & P_AFTER) {
        rd_set_target(rd_target(RD_TARGET_SCENE), rd_target(RD_TARGET_SCENE), 512, 448,
                      RD_TARGET_OFFSET);
        rd_clear_target(rd_target(RD_TARGET_SCENE), grey, 0, 0);
    }
    rd_end_frame(0);
    return rd__last_frame();
}

/* the ordinals of list l's commands of type t, from the frame's first list */
static uint32_t ordsOf(const RdFrame *f, int list, uint8_t type, uint32_t *out, uint32_t max)
{
    uint32_t n = 0, ord = 0;
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        for (uint32_t i = 0; i < f->lists[l].count; i++, ord++) {
            if (l == list && f->lists[l].cmds[i].type == type && n < max) {
                out[n++] = ord;
            }
        }
    }
    return n;
}

static void checkPlan(void)
{
    RdTargetRec *sc = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    RdTargetRec *dc = rd__target_rec(rd_target(RD_TARGET_DISPLAY).id);
    const uint32_t aa0 = rd_target(RD_TARGET_AA0).id, aa1 = rd_target(RD_TARGET_AA1).id;
    CHECK(sc && dc && rd__target_rec(aa0) && rd__target_rec(aa1), "the targets' records");
    if (!sc || !dc || !rd__target_rec(aa0) || !rd__target_rec(aa1)) {
        return;
    }
    RdSoftFoldEnv env;
    memset(&env, 0, sizeof(env));
    RdSoftFoldPlan p;
    uint32_t ords[16];

    /* scale 1: the reduction's GS sprite model */
    int why = rd__soft_fold_plan(record(P_AA1 | P_AA0), 0, &env, &p);
    CHECK(why == RD_SF_WHY_SCALE1 && !p.on && p.n == 2, "scale 1: %s, %u composites",
          rd__soft_fold_why_text(why), p.n);

    /* SCENE at 2.5, DISPLAY at full height (one SCENE row a DISPLAY row) */
    const RdTargetRec s0 = *sc, d0 = *dc;
    sc->sx = sc->sy = 2.5f;
    sc->tw = (uint32_t)(sc->w * 2.5f + 0.5f);
    sc->th = (uint32_t)(sc->h * 2.5f + 0.5f);
    dc->sx = 2.5f;
    dc->tw = (uint32_t)(dc->w * 2.5f + 0.5f);
    dc->th = sc->th;
    dc->sy = (float)sc->th / (float)dc->h;

    const RdFrame *f = record(P_AA1 | P_AA0);
    why = rd__soft_fold_plan(f, 0, &env, &p);
    CHECK(why == RD_SF_WHY_NONE && p.on && p.n == 2, "both composites at 2.5: %s, %u composites",
          rd__soft_fold_why_text(why), p.n);
    CHECK(p.comp[0].aa == aa1 && p.comp[1].aa == aa0 && p.comp[0].fix == s_fix1 &&
              p.comp[1].fix == s_fix0,
          "AA1 then AA0 at their FIX (%u, %u)", p.comp[0].fix, p.comp[1].fix);
    CHECK(p.comp[0].col == 0x80808080u && p.comp[0].flags == (uint32_t)ICO_DF_TCC_RGBA &&
              p.round == 64u,
          "the composite's colour 0x%08x, flags 0x%x, rounding %u", p.comp[0].col, p.comp[0].flags,
          p.round);
    CHECK(ordsOf(f, 10, RDC_SCREEN, ords, 16) == 4 && p.comp[0].ord == ords[2] &&
              p.comp[1].ord == ords[3],
          "the composites' ordinals");
    CHECK(ordsOf(f, 12, RDC_POST_STUB, ords, 16) == 2 && p.reductionOrd == ords[1],
          "the reduction's textured sprite's ordinal");
    CHECK(p.dx == 1 && p.dy == 0, "the offset (%d, %d), want (1, 0)", p.dx, p.dy);
    CHECK(fabs(p.comp[1].map[0] * 256.0 - 0.2) < 1e-6 &&
              fabs(p.comp[1].map[1] * 256.0 - 0.225) < 1e-6 &&
              fabs(p.comp[1].map[2] * 256.0 - 0.2) < 1e-6 &&
              fabs(p.comp[1].map[3] * 256.0 - 0.225) < 1e-6,
          "AA0's map (%.6f, %.6f, %.6f, %.6f) texels", p.comp[1].map[0] * 256.0,
          p.comp[1].map[1] * 256.0, p.comp[1].map[2] * 256.0, p.comp[1].map[3] * 256.0);
    CHECK(fabs(p.comp[0].map[0] * 128.0 - 0.1) < 1e-6 &&
              fabs(p.comp[0].map[1] * 128.0 - 0.2375) < 1e-6,
          "AA1's map across (%.6f, %.6f) texels", p.comp[0].map[0] * 128.0,
          p.comp[0].map[1] * 128.0);
    CHECK(p.tint == 0x80808080u && p.tfx == (uint32_t)ICO_DF_TCC_RGBA,
          "the reduction's tint 0x%08x, flags 0x%x", p.tint, p.tfx);
    env.exact = true;
    why = rd__soft_fold_plan(f, 0, &env, &p);
    CHECK(why == RD_SF_WHY_NONE && p.round == 0u, "the exact blend: the GS's floor");
    env.exact = false;

    /* AA0 alone */
    why = rd__soft_fold_plan(record(P_AA0), 0, &env, &p);
    CHECK(why == RD_SF_WHY_NONE && p.on && p.n == 1 && p.comp[0].aa == aa0,
          "AA0 alone: %s, %u composites", rd__soft_fold_why_text(why), p.n);
    /* no softening */
    why = rd__soft_fold_plan(record(0), 0, &env, &p);
    CHECK(why == RD_SF_WHY_NONE && !p.on && p.n == 0, "no softening: %s, %u composites",
          rd__soft_fold_why_text(why), p.n);
    /* a menu over SCENE between them and the reduction */
    why = rd__soft_fold_plan(record(P_AA1 | P_AA0 | P_MENU), 0, &env, &p);
    CHECK(why == RD_SF_WHY_BETWEEN && !p.on && p.n == 2, "a menu sprite: %s",
          rd__soft_fold_why_text(why));
    /* SCENE cleared after the reduction */
    why = rd__soft_fold_plan(record(P_AA1 | P_AA0 | P_AFTER), 0, &env, &p);
    CHECK(why == RD_SF_WHY_AFTER && !p.on, "a clear of SCENE after the reduction: %s",
          rd__soft_fold_why_text(why));
    /* a FIX above 0x80 */
    s_fix0 = 200;
    why = rd__soft_fold_plan(record(P_AA1 | P_AA0), 0, &env, &p);
    CHECK(why == RD_SF_WHY_COMPOSITE && !p.on, "FIX 200: %s", rd__soft_fold_why_text(why));
    s_fix0 = 38;
    /* the composites under a nearest filter */
    s_nearest = true;
    why = rd__soft_fold_plan(record(P_AA1 | P_AA0), 0, &env, &p);
    CHECK(why == RD_SF_WHY_COMPOSITE && !p.on, "the composites nearest: %s",
          rd__soft_fold_why_text(why));
    s_nearest = false;
    /* a keep frame (lists 11-12): nothing of list 10 */
    why = rd__soft_fold_plan(record(P_AA1 | P_AA0), 1, &env, &p);
    CHECK(why == RD_SF_WHY_NONE && !p.on && p.n == 0, "a keep frame: %s, %u composites",
          rd__soft_fold_why_text(why), p.n);
    *sc = s0;
    *dc = d0;
}

static void checkWords(void)
{
    CHECK(rd__soft_fold_env("0") == 0 && rd__soft_fold_env("1") == 1 &&
              rd__soft_fold_env("sabotage") == 2 && rd__soft_fold_env("") == -1,
          "ICO_RD_SOFT_FOLD's words");
    CHECK_STR(rd__soft_fold_why_text(RD_SF_WHY_NONE), "applied in the reduction");
    CHECK_STR(rd__soft_fold_why_text(99), "?");
    for (int i = 0; i < RD_SF_WHY_COUNT; i++) {
        CHECK(rd__soft_fold_why_text(i)[0] != '?', "reason %d has no text", i);
    }
    RdPipeKeyInt keys[4];
    memset(keys, 0, sizeof(keys));
    CHECK(rd__soft_fold_keys(keys, 4, 0) == 0, "a key without the module");
    CHECK(!rd__soft_fold_skip(0) && !rd__soft_fold_on() && !rd__soft_fold_owed(),
          "a skip, the switch on or a debt without a device");
    const RdPipeKeyInt k = rd__soft_fold_key();
    CHECK(k.fs == RD_FS_SOFT_FOLD && k.vs == RD_VS_BLIT && k.colorFmt == RHI_FMT_RGBA8_UNORM,
          "the key's entries");
}

int main(void)
{
    checkLerp();
    checkChain();
    checkAxis();
    checkAxisPhones();
    checkGate();
    if (!rd__init_record_only(512, 448)) {
        printf("rd_soft_fold_test: no context\n");
        return 1;
    }
    checkPlan();
    checkWords();
    rd_shutdown();
    return ico_check_summary("rd_soft_fold_test");
}
