/* rd_lowfx_selftest.c: the low effects' start-up check (rd_lowfx.h,
 * rd__lowfx_selftest), on the device's own GPU and SCENE at its real size and
 * scale.
 *
 * A frame of its own (never recorded, never presented), list 3 as Shadow.c
 * shadow_Draw records it, with SCENE standing for the count target (as the
 * count's own self-test, rd_shadow_selftest.c: the count's resolve into SCENE
 * with its depth; the one draw then keeps the full-size pass there,
 * rd_shadow_one.c):
 *   - the count: a reset, four broad volumes at sub-pixel edges (a
 *     rectangle, a band slanted about 23 degrees, a triangle, an octagon),
 *     each counted once, every face (Z ALWAYS), and the resolve;
 *   - the chain: TEST 0x30000, COLCLAMP 1, FBA 0, TEXA 0x80 AEM, bilinear,
 *     REPEAT (the game leaves the levels' wrap at REPEAT), and the game's
 *     three level sprites into SHADOW0..2 at their rects and UVs (Shadow.c
 *     chainRect and chainUV at the frame's width), colour (128, 128, 128,
 *     0x80);
 *   - the base: SCENE drawn over whole in a flat grey (LF_BASE, alpha 0 so
 *     DATE passes everywhere), the colour the gate's changes are read from;
 *   - the composites: ALPHA 0x44, TEST 0x3400D, SHADOW2, SHADOW1, SHADOW0 in
 *     the game's order with the off rect and its UVs, a dark blue tint at the
 *     blends 0x30, 0x40 and 0x60.
 * Replayed twice from SCENE's clear: the reference arm (the levels at the
 * scene's scale, rd_shadowres.c's rule: g_rdPerf.shadowFineChains must be 1)
 * and the low arm (the PS2's sizes: no chain at the scene's scale, the path's
 * own count 1); SCENE read back after each and held to the gate
 * (rd_lowfx_gate with the flat base) at the scene's scale.  Its line:
 *   rd: low effects: the shadow levels at the PS2's sizes: on (start-up
 *     check passed: ...) on SCENE WxH at TWxTH texels, ...
 *   rd: low effects: the shadow levels at the PS2's sizes: off for the run
 *     (start-up check failed: ...) ...
 * At a scale of 1 or above the levels' cap the levels are the PS2's
 * already: "not run at this scale", the path stays held and the check runs
 * again at the next SCENE size.  ICO_RD_LOWFX_SHADOW=sabotage moves the low
 * arm's volumes RD_LOWFX_SABOTAGE_SHIFT_GS GS pixels right, so the gate must
 * fail (rd_lowfx_shadow_sabotage). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_lowfx.h"
#include "rd_shadowres.h" /* the levels' scale and cap */

#define LF_BASE 160u
#define LF_CHAIN_ALPHA 0x80u

/* the four volumes' triangles: the rectangle 2, the band 2, the triangle
 * 1, the octagon 8 */
#define LF_TRIS 13u

static int32_t gsAt(uint32_t size, float px)
{
    /* a GS coordinate in 1/16 pixels of a frame size wide (XYOFFSET at
       2048 - size / 2), px pixels in */
    return (2048 - (int32_t)(size / 2u)) * 16 + (int32_t)lroundf(px * 16.0f);
}

static void triAt(RdScreenVtx *o, uint32_t w, uint32_t h, float shift, const float xy[6])
{
    for (int i = 0; i < 3; i++) {
        memset(&o[i], 0, sizeof(o[i]));
        o[i].x = gsAt(w, xy[i * 2] + shift);
        o[i].y = gsAt(h, xy[i * 2 + 1]);
        o[i].q = 1.0f;
    }
}

/* the volumes at the frame's own fractions, the edges a few sixteenths past
 * a pixel; shift moves them right (the sabotage) */
static uint32_t volumes(RdScreenVtx *v, uint32_t w, uint32_t h, float shift)
{
    const float W = (float)w, H = (float)h;
    uint32_t n = 0;
    /* the rectangle */
    const float rx0 = W * 0.08f + 0.3125f, rx1 = W * 0.36f + 0.6875f;
    const float ry0 = H * 0.12f + 0.4375f, ry1 = H * 0.48f + 0.1875f;
    const float r1[6] = {rx0, ry0, rx1, ry0, rx0, ry1}, r2[6] = {rx0, ry1, rx1, ry0, rx1, ry1};
    triAt(&v[n], w, h, shift, r1);
    n += 3;
    triAt(&v[n], w, h, shift, r2);
    n += 3;
    /* the band, its long edges about 23 degrees off the vertical */
    const float b[8] = {W * 0.45f + 0.25f,   H * 0.10f + 0.5625f, W * 0.62f + 0.75f,
                        H * 0.10f + 0.5625f, W * 0.80f + 0.125f,  H * 0.52f + 0.3125f,
                        W * 0.63f + 0.875f,  H * 0.52f + 0.3125f};
    const float b1[6] = {b[0], b[1], b[2], b[3], b[6], b[7]},
                b2[6] = {b[6], b[7], b[2], b[3], b[4], b[5]};
    triAt(&v[n], w, h, shift, b1);
    n += 3;
    triAt(&v[n], w, h, shift, b2);
    n += 3;
    /* the triangle */
    const float t[6] = {W * 0.10f + 0.4375f, H * 0.62f + 0.125f,  W * 0.42f + 0.8125f,
                        H * 0.94f + 0.625f,  W * 0.06f + 0.0625f, H * 0.90f + 0.375f};
    triAt(&v[n], w, h, shift, t);
    n += 3;
    /* the octagon, a fan of eight about its centre */
    const float cx = W * 0.70f + 0.3125f, cy = H * 0.75f + 0.5625f;
    const float rad = (W < H ? W : H) * 0.14f;
    for (int k = 0; k < 8; k++) {
        const float a0 = (float)k * 0.785398163f + 0.2f, a1 = a0 + 0.785398163f;
        const float o[6] = {cx,
                            cy,
                            cx + rad * cosf(a0),
                            cy + rad * sinf(a0),
                            cx + rad * cosf(a1),
                            cy + rad * sinf(a1)};
        triAt(&v[n], w, h, shift, o);
        n += 3;
    }
    return n; /* vertices: LF_TRIS * 3 */
}

static bool push2(RdFrame *f, uint8_t type, uint8_t b0, uint8_t b1)
{
    RdCmd *c = rd__st_push(f, 3, type);
    if (c) {
        c->b[0] = b0;
        c->b[1] = b1;
    }
    return c != NULL;
}

static bool target(RdFrame *f, uint32_t color, uint32_t depth, uint32_t w, uint32_t h,
                   uint8_t offset)
{
    RdCmd *c = rd__st_push(f, 3, RDC_TARGET);
    if (c) {
        c->u[0] = color;
        c->u[1] = depth;
        c->u[2] = (w & 0xFFFF) | ((h & 0xFFFF) << 16);
        c->b[0] = offset;
    }
    return c != NULL;
}

static bool texture(RdFrame *f, uint32_t tex)
{
    RdCmd *c = rd__st_push(f, 3, RDC_TEXTURE);
    if (c) {
        c->u[0] = tex;
        c->b[0] = RD_TEXFN_MODULATE;
        c->b[1] = RD_TCC_RGBA;
    }
    return c != NULL;
}

/* Shadow.c shadowHostSprite: the rect r and the UVs uv in 1/16 (12.4 from
 * the 0x8000 base), Z 0xFFFFFFFF, flat; uvFixed 1 */
static bool sprite(RdFrame *f, const int32_t r[4], const int32_t uv[4], const uint8_t col[4],
                   uint8_t textured)
{
    RdScreenVtx v[2];
    memset(v, 0, sizeof(v));
    v[0].x = (int32_t)((r[0] + 0x8000) & 0xFFFF);
    v[0].y = (int32_t)((r[1] + 0x8000) & 0xFFFF);
    v[1].x = (int32_t)((r[0] + r[2] + 0x8000) & 0xFFFF);
    v[1].y = (int32_t)((r[1] + r[3] + 0x8000) & 0xFFFF);
    v[0].s = (float)uv[0];
    v[0].t = (float)uv[1];
    v[1].s = (float)(uv[0] + uv[2]);
    v[1].t = (float)(uv[1] + uv[3]);
    for (int i = 0; i < 2; i++) {
        v[i].z = 0xFFFFFFFFu;
        v[i].q = 1.0f;
        memcpy(v[i].rgba, col, 4);
    }
    RdCmd *c = rd__st_push(f, 3, RDC_SCREEN);
    if (c) {
        c->b[0] = RD_PRIM_SPRITES;
        c->b[1] = RD_SPACE_WORLD; /* Shadow.c's sprites */
        c->b[2] = textured;       /* UVs in 12.4 texels */
        c->u[0] = rd__frame_payload(f, v, (uint32_t)sizeof(v));
        c->u[1] = 2;
    }
    return c != NULL;
}

static uint32_t viewOf(RdTargetId id)
{
    return rd_target_texture(rd_target(id), RD_VIEW_RGBA).id;
}

static bool buildFrame(RdFrame *f, uint32_t scene, uint32_t w, uint32_t h, uint32_t step,
                       float shift)
{
    memset(f, 0, sizeof(*f));
    rd__reset_state_block(&f->startState);
    f->gsW = w;
    f->gsH = h;
    const uint8_t b0 = (uint8_t)(step == 8 ? 8 : 0);
    /* the count into SCENE with its depth: reset, volumes, resolve */
    bool ok = target(f, scene, scene, w, h, 0) && rd__st_push(f, 3, RDC_TEXTURE_OFF) &&
              rd__st_push1(f, 3, RDC_ABE, 0) && rd__st_push1(f, 3, RDC_SHADE, 0) &&
              rd__st_test(f, 3, RD_TEST_Z_ALWAYS) &&
              rd__st_push1(f, 3, RDC_ZWRITE, RD_ZWRITE_OFF) &&
              rd__st_push1(f, 3, RDC_SHADOW_RESET, b0);
    RdScreenVtx v[LF_TRIS * 3u];
    const uint32_t nv = volumes(v, w, h, shift);
    const uint32_t off = rd__frame_payload(f, v, nv * (uint32_t)sizeof(RdScreenVtx));
    RdCmd *c = ok ? rd__st_push(f, 3, RDC_SHADOW_STRIP) : NULL;
    if (c) {
        c->b[0] = RD_SHADOW_TRIS;
        c->u[0] = nv;
        c->u[1] = off;
        c->u[2] = nv * (uint32_t)sizeof(RdScreenVtx);
        c->u[3] = 0;
    }
    ok = c != NULL && rd__st_push1(f, 3, RDC_SHADOW_RESOLVE, b0);
    /* the chain's state (shadowHostDrawBegin) */
    ok = ok && rd__st_test(f, 3, RD_TEST_Z_ALWAYS) &&
         rd__st_push1(f, 3, RDC_ZWRITE, RD_ZWRITE_OFF) && rd__st_push1(f, 3, RDC_COLCLAMP, 1) &&
         rd__st_push1(f, 3, RDC_FBA, 0) && rd__st_push1(f, 3, RDC_TEXA, RD_TEXA_80_80_AEM) &&
         push2(f, RDC_FILTER, RD_FILTER_LINEAR, RD_FILTER_LINEAR) &&
         push2(f, RDC_WRAP, RD_WRAP_REPEAT, RD_WRAP_REPEAT);
    /* the three level sprites (Shadow.c's levelRect, levelUV, chainRect,
     * chainUV at the frame's width w) */
    static const int32_t levelRect[4][4] = {{-4100, -4100, 8192, 8192},
                                            {-2052, -2052, 4096, 4096},
                                            {-1028, -1028, 2048, 2048},
                                            {-516, -516, 1024, 1024}};
    static const int32_t levelUV[4] = {8192, 4096, 2048, 1024};
    static const uint8_t col[4] = {128, 128, 128, LF_CHAIN_ALPHA};
    for (int i = 0; i < 3 && ok; i++) {
        const int k = i + 1;
        const int32_t lw = (int32_t)(w >> k), sw = (int32_t)(w >> i);
        const int32_t rect[4] = {-(lw / 2) * 16 + (levelRect[k][0] + (512 >> k) / 2 * 16),
                                 levelRect[k][1], lw * 16, levelRect[k][3]};
        const int32_t uv[4] = {4, 4, sw * 16, levelUV[i]};
        const uint32_t src = i == 0 ? rd_target_texture((RdTarget){scene}, RD_VIEW_RGBA).id
                                    : viewOf((RdTargetId)(RD_TARGET_SHADOW0 + i - 1));
        ok =
            target(f, rd_target((RdTargetId)(RD_TARGET_SHADOW0 + i)).id, 0, w >> k, 512u >> k, 0) &&
            src != 0 && texture(f, src) && rd__st_push1(f, 3, RDC_ABE, 0) &&
            sprite(f, rect, uv, col, 1);
    }
    /* the base: SCENE in a flat grey, alpha 0 (DATE passes everywhere) */
    const int32_t whole[4] = {-(int32_t)(w >> 1) * 16, -(int32_t)(h >> 1) * 16, (int32_t)w * 16,
                              (int32_t)h * 16};
    static const int32_t noUv[4] = {0, 0, 0, 0};
    static const uint8_t base[4] = {LF_BASE, LF_BASE, LF_BASE, 0};
    ok = ok && target(f, scene, scene, w, h, RD_TARGET_OFFSET) &&
         rd__st_push(f, 3, RDC_TEXTURE_OFF) && rd__st_push1(f, 3, RDC_ABE, 0) &&
         rd__st_test(f, 3, RD_TEST_Z_ALWAYS) && sprite(f, whole, noUv, base, 0);
    /* the composites (shadowHostCompositeBegin, shadowHostComposite): ALPHA
     * 0x44, TEST 0x3400D, level i from 3 down to 1 */
    RdCmd *bl = ok ? rd__st_push(f, 3, RDC_BLEND) : NULL;
    if (bl) {
        bl->b[0] = RD_BLEND_LERP_AS;
        bl->b[1] = 0;
        bl->b[2] = 1;
    }
    ok = bl != NULL && rd__st_test(f, 3, 0x3400Du);
    static const uint8_t kBlend[4] = {0, 0x60, 0x40, 0x30};
    for (int i = 3; i > 0 && ok; i--) {
        const int32_t uv[4] = {4, 4, (int32_t)w * (16 >> i), (int32_t)h * (16 >> i)};
        const uint8_t tint[4] = {24, 20, 40, kBlend[i]};
        ok = texture(f, viewOf((RdTargetId)(RD_TARGET_SHADOW0 + i - 1))) &&
             push2(f, RDC_FILTER, RD_FILTER_LINEAR, RD_FILTER_LINEAR) &&
             rd__st_push1(f, 3, RDC_ABE, 1) && sprite(f, whole, uv, tint, 1);
    }
    return ok;
}

/* One replay of f from SCENE's clear (the frame has none of its own), SCENE
 * read back into px */
static bool run(const RdFrame *f, RdTargetRec *t, uint8_t *px, size_t size)
{
    uint32_t rw = 0, rh = 0;
    t->clearPending = 1;
    return rd__replay_frame(f, 0, false) &&
           rd__read_target(rd_target(RD_TARGET_SCENE), px, size, &rw, &rh) && rw == t->tw &&
           rh == t->th;
}

static void sayVerdict(int state, const char *words, const RdTargetRec *t, float cx, float cy,
                       double ms)
{
    rd__lowfx_verdict(state, words);
    const char *what = state == 1 ? "on"
                       : state == 2
                           ? (rd__lowfx_shadow_asked() ? "on (the tests' word)" : "off for the run")
                       : rd__lowfx_shadow_held() ? "held"
                                                 : "on";
    if (t) {
        rd__log("low effects: the shadow levels at the PS2's sizes: %s (start-up check %s) on "
                "SCENE %ux%u at %ux%u texels, the scene at %.4gx%.4g texels a GS pixel, in %.1f "
                "ms",
                what, words, t->w, t->h, t->tw, t->th, (double)cx, (double)cy, ms);
    } else {
        rd__log("low effects: the shadow levels at the PS2's sizes: %s (start-up check %s)", what,
                words);
    }
}

/* the SCENE size the check last ran on (rd__lowfx_scene_remade) */
static uint32_t s_lastW, s_lastH, s_lastTw, s_lastTh;

bool rd__lowfx_selftest(void)
{
    if (!rd__lowfx_shadow_asked()) {
        return true; /* not asked: nothing to check */
    }
    char words[448];
    if (!g_rd.inited || !g_rd.hasDevice) {
        sayVerdict(3, "not run: no device", NULL, 0.0f, 0.0f, 0.0);
        return false;
    }
    const uint32_t scene = rd_target(RD_TARGET_SCENE).id;
    RdTargetRec *t = scene ? rd__target_rec(scene) : NULL;
    if (!t || !t->withDepth || !t->color.id || !t->depth.id || t->format != RHI_FMT_RGBA8_UNORM ||
        t->w < 64u || t->h < 64u) {
        sayVerdict(3, "not run: no SCENE target to run it on", NULL, 0.0f, 0.0f, 0.0);
        return false;
    }
    s_lastW = t->w;
    s_lastH = t->h;
    s_lastTw = t->tw;
    s_lastTh = t->th;
    const float cx = rd_sr_count_scale(t->w, t->tw, t->sx, t->ox);
    const float cy = rd_sr_count_scale(t->h, t->th, t->sy, 0.0f);
    if (!(cx > 1.0f || cy > 1.0f) || !rd_sr_within_cap(cx, cy)) {
        snprintf(words, sizeof(words),
                 "not run at this scale: the levels are the PS2's sizes there already, %s",
                 cx > 1.0f || cy > 1.0f ? "above the cap" : "at 1x");
        sayVerdict(3, words, t, cx, cy, 0.0);
        return true;
    }
    const double t0 = rd__now_ms();
    /* the targets still owed their first clear keep it owed (rd_comp_spec.c) */
    static uint32_t owed[RD_MAX_TARGETS];
    for (int i = 0; i < RD_MAX_TARGETS; i++) {
        const RdTargetRec *o = &g_rd.targets[i];
        owed[i] = o->live && o->clearPending ? o->color.id : 0u;
    }
    const size_t size = (size_t)t->tw * t->th * 4u;
    uint8_t *ref = malloc(size), *low = malloc(size);
    const uint32_t step = rd__shadow_disc_step();
    const bool sabotage = rd__lowfx_sabotaged();
    const bool wasBlocked = g_rd.msaaBlocked;
    g_rd.msaaBlocked = true; /* SCENE's colour is this frame's count */
    const char *err = !ref || !low ? "no memory for its readbacks" : NULL;
    uint32_t fineChains = 0, lowFine = 0, lowChains = 0;
    for (int arm = 1; arm <= 2 && !err; arm++) {
        static RdFrame f;
        memset(&f, 0, sizeof(f));
        const float shift = arm == 2 && sabotage ? (float)RD_LOWFX_SABOTAGE_SHIFT_GS : 0.0f;
        if (!buildFrame(&f, scene, t->w, t->h, step, shift)) {
            err = "could not build its frame";
            rd__frame_free(&f);
            break;
        }
        rd__lowfx_self_arm(arm);
        const bool done = run(&f, t, arm == 1 ? ref : low, size);
        if (arm == 1) {
            fineChains = g_rdPerf.shadowFineChains;
        } else {
            lowFine = g_rdPerf.shadowFineChains;
            lowChains = rd__lowfx_self_low_chains();
        }
        rd__lowfx_self_arm(0);
        rd__frame_free(&f);
        if (!done) {
            err = "replay or readback error";
        }
    }
    rd__lowfx_self_arm(0);
    g_rd.msaaBlocked = wasBlocked;
    rd__shadow_count_forget(); /* the count's target was SCENE */
    t->clearPending = 1;       /* the next replay starts SCENE from its clear */
    for (int i = 0; i < RD_MAX_TARGETS; i++) {
        RdTargetRec *o = &g_rd.targets[i];
        if (owed[i] && o->live && o->color.id == owed[i]) {
            o->clearPending = 1;
        }
    }
    const double ms = rd__now_ms() - t0;
    int state = 2;
    if (err) {
        snprintf(words, sizeof(words), "not run: %s", err);
    } else if (fineChains != 1u || lowFine != 0u || lowChains != 1u) {
        snprintf(words, sizeof(words),
                 "not run: the arms did not draw as asked, %u shadows at the scene's scale in the "
                 "reference arm, %u in the low arm and %u at the PS2's sizes by the path",
                 fineChains, lowFine, lowChains);
    } else {
        const RdLowfxRule rule = rd_lowfx_shadow_rule(cx, cy);
        static const uint8_t flat[3] = {LF_BASE, LF_BASE, LF_BASE};
        RdLowfxGate g;
        char gw[320];
        if (!rd_lowfx_gate(ref, low, NULL, flat, t->tw, t->th, t->tw * 4u, &rule, &g)) {
            snprintf(words, sizeof(words), "not run: its pictures could not be compared");
        } else if (g.darkRef < (double)g.pixels * 0.02) {
            /* the frame's shadows darken a good part of SCENE: a picture
               without them measured nothing */
            rd_lowfx_gate_words(&g, &rule, gw, sizeof(gw));
            snprintf(words, sizeof(words), "not run: its reference drew no shadow to compare, %s",
                     gw);
        } else {
            rd_lowfx_gate_words(&g, &rule, gw, sizeof(gw));
            state = g.holds ? 1 : 2;
            snprintf(words, sizeof(words),
                     "%s: the gate %s against the levels at the scene's "
                     "scale: %s%s",
                     g.holds ? "passed" : "failed", g.holds ? "held" : "failed", gw,
                     sabotage ? ", ICO_RD_LOWFX_SHADOW=sabotage" : "");
        }
    }
    free(ref);
    free(low);
    sayVerdict(state, words, t, cx, cy, ms);
    return state == 1;
}

void rd__lowfx_scene_remade(void)
{
    /* at a new SCENE size, while it has not failed: the check again (the
       gate's reach and the levels' scale follow the scene's); the same size
       as the last check's keeps its verdict */
    if (!g_rd.hasDevice || !rd__lowfx_shadow_asked() || rd__lowfx_test_state(NULL) == 2) {
        return;
    }
    const RdTargetRec *t = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    if (t && t->w == s_lastW && t->h == s_lastH && t->tw == s_lastTw && t->th == s_lastTh) {
        return;
    }
    (void)rd__lowfx_selftest();
}
