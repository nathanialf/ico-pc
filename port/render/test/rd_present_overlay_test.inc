/* rd_present_test.c's overlay cases (checkOverlay, the CRT's and the top
 * layer's): included by rd_present_test.c where they stood, so they share
 * its helpers; a file of their own keeps it under the repository's file size
 * cap. */

/* ----------------------------------------------------------- the overlay */

typedef struct OvTest {
    int rects;  /* draw the two rectangles and the glyph */
    RdRect box; /* the ctx the callback saw */
    float boxScale;
    int mirror;
    int calls;
    int32_t hx0, hy0, hx1, hy1; /* the glyph quad, output pixels */
    int hquads;
} OvTest;

static OvTest s_ovt;

/* the box rectangle and the pillarbox one, output pixels from the box */
#define OV_RX0 100
#define OV_RY0 50
#define OV_RX1 140
#define OV_RY1 71

static void ovRect(int32_t x0, int32_t y0, int32_t x1, int32_t y1, const uint8_t c[4])
{
    RdScreenVtx v[2] = {vtx(x0 * 16, y0 * 16, 0, c, 0.0f, 0.0f),
                        vtx(x1 * 16, y1 * 16, 0, c, 0.0f, 0.0f)};
    rd_overlay_prims(RD_PRIM_SPRITES, v, 2, (RdTex){0}, RD_BLEND_LERP_AS);
}

/* the glyph's quad on its way to rd (font.c's overlay sink) */
static void ovSink(RdPrim type, const RdScreenVtx *v, uint32_t n, RdTex tex, RdBlend blend)
{
    if (n == 2) {
        s_ovt.hx0 = v[0].x / 16;
        s_ovt.hy0 = v[0].y / 16;
        s_ovt.hx1 = v[1].x / 16;
        s_ovt.hy1 = v[1].y / 16;
        s_ovt.hquads++;
    }
    rd_overlay_prims(type, v, n, tex, blend);
}

static void ovCallback(const RdOverlayCtx *ctx, void *user)
{
    OvTest *t = user;
    t->calls++;
    t->box = ctx->box;
    t->boxScale = ctx->boxScale;
    t->mirror = ctx->mirror;
    if (!t->rects) {
        return;
    }
    static const uint8_t red[4] = {255, 0, 0, 0x80}, green[4] = {0, 255, 0, 0x80},
                         white[4] = {0x80, 0x80, 0x80, 0x80};
    ovRect(ctx->box.x + OV_RX0, ctx->box.y + OV_RY0, ctx->box.x + OV_RX1, ctx->box.y + OV_RY1, red);
    /* the whole output is the overlay's, the pillarbox too (1080p) */
    if (ctx->box.x >= 30) {
        ovRect(10, 20, 30, 40, green);
    }
    ui__set_overlay_sink(ovSink);
    ui_begin_overlay(ctx);
    ui_draw_text(320.0f, 300.0f, 40.0f, white, "H", UI_ALIGN_CENTER | UI_VALIGN_BASELINE);
    ui_end_overlay();
    ui__set_overlay_sink(NULL);
}

/* the rich frame presented at w x h, mirror on or off, with the overlay
 * (rects) or without one; the output into dst */
static bool ovPresent(uint32_t w, uint32_t h, int mirror, int rects, uint8_t *dst)
{
    makeNoiseScene();
    RdSettings s = originalSettings();
    s.outputWidth = w;
    s.outputHeight = h;
    s.mirror = (uint8_t)mirror;
    if (!rd_init(512, 512, &s, NULL)) {
        return false;
    }
    memset(&s_ovt, 0, sizeof(s_ovt));
    s_ovt.rects = rects;
    if (rects) {
        rd_set_present_overlay(ovCallback, &s_ovt);
    }
    RdTex t = rd_create_texture(512, 512, s_scene, RD_TEXA_80_80, "scene");
    recordRichFrame(t, 1);
    uint32_t ow = 0, oh = 0;
    const bool ok = rd_read_presented(dst, &ow, &oh) && ow == w && oh == h;
    CHECK(ok, "overlay: the presented %ux%u output", w, h);
    CHECK(!rects || s_ovt.calls == 1, "overlay: one callback a present (%d)", s_ovt.calls);
    rd_set_present_overlay(NULL, NULL);
    ui_font_shutdown();
    rd_destroy_texture(t);
    CHECK(rhi_vk_validation_error_count() == 0, "overlay: %u validation errors",
          rhi_vk_validation_error_count());
    rd_shutdown();
    return ok;
}

static int ovInside(int32_t x, int32_t y, int32_t x0, int32_t y0, int32_t x1, int32_t y1)
{
    return x >= x0 && x < x1 && y >= y0 && y < y1;
}

static void checkOverlayAt(uint32_t w, uint32_t h)
{
    const size_t n = (size_t)w * h * 4;
    uint8_t *plain = malloc(n), *over = malloc(n), *plainM = malloc(n), *overM = malloc(n);
    if (!plain || !over || !plainM || !overM) {
        CHECK(0, "overlay: memory");
        free(plain);
        free(over);
        free(plainM);
        free(overM);
        return;
    }
    if (!ovPresent(w, h, 0, 0, plain) || !ovPresent(w, h, 0, 1, over)) {
        free(plain);
        free(over);
        free(plainM);
        free(overM);
        return;
    }
    const OvTest t = s_ovt;
    RhiRect box;
    rd__present_box(w, h, 4.0f / 3.0f, &box);
    CHECK(t.box.x == box.x && t.box.y == box.y && t.box.w == box.w && t.box.h == box.h &&
              fabsf(t.boxScale - (float)box.h / 448.0f) < 1e-6f && !t.mirror,
          "overlay %ux%u: the ctx (box %d,%d %ux%u scale %g)", w, h, t.box.x, t.box.y, t.box.w,
          t.box.h, (double)t.boxScale);
    const int32_t rx0 = box.x + OV_RX0, ry0 = box.y + OV_RY0;
    const int32_t rx1 = box.x + OV_RX1, ry1 = box.y + OV_RY1;
    const int pillar = box.x >= 30;
    /* the glyph: a px-pixel "H", its quad the bitmap's size */
    const int px = (int)lrintf(40.0f * (float)box.h / 448.0f);
    UiGlyph g;
    CHECK(t.hquads == 1 && ui_font_glyph('H', px, &g) && t.hx1 - t.hx0 == g.w &&
              t.hy1 - t.hy0 == g.h,
          "overlay %ux%u: one glyph quad of the %d px bitmap (%d x %d)", w, h, px, t.hx1 - t.hx0,
          t.hy1 - t.hy0);
    uint32_t badRect = 0, badOutside = 0, stem = 0, pillarBad = 0;
    for (int32_t y = 0; y < (int32_t)h; y++) {
        for (int32_t x = 0; x < (int32_t)w; x++) {
            const size_t i = ((size_t)y * w + (size_t)x) * 4;
            const uint8_t *o = &over[i];
            if (ovInside(x, y, rx0, ry0, rx1, ry1)) {
                badRect += !(o[0] == 255 && o[1] == 0 && o[2] == 0);
            } else if (pillar && ovInside(x, y, 10, 20, 30, 40)) {
                pillarBad += !(o[0] == 0 && o[1] == 255 && o[2] == 0);
            } else if (ovInside(x, y, t.hx0, t.hy0, t.hx1, t.hy1)) {
                stem += o[0] == 255 && o[1] == 255 && o[2] == 255;
            } else {
                badOutside += memcmp(o, &plain[i], 4) != 0;
            }
        }
    }
    CHECK(badRect == 0, "overlay %ux%u: %u pixels of the rectangle are not its red", w, h, badRect);
    CHECK(pillarBad == 0, "overlay %ux%u: %u pillarbox pixels are not its green", w, h, pillarBad);
    /* the stems: two bars about 0.1 em wide over the capitals' height */
    CHECK(stem > (uint32_t)(g.h * px / 8), "overlay %ux%u: %u solid white glyph pixels", w, h,
          stem);
    CHECK(badOutside == 0, "overlay %ux%u: %u pixels outside the overlay changed", w, h,
          badOutside);
    printf("  overlay %ux%u: box %d,%d %ux%u, H %d px at %d,%d (%u solid)\n", w, h, box.x, box.y,
           box.w, box.h, px, t.hx0, t.hy0, stem);

    /* the mirror flips the box blit, never the overlay */
    if (ovPresent(w, h, 1, 0, plainM) && ovPresent(w, h, 1, 1, overM)) {
        CHECK(s_ovt.mirror, "overlay %ux%u: ctx.mirror with the mirror on", w, h);
        /* the rich frame is all UI: the replay's flip and the present's
         * cancel, and the reduction samples the mirror image
         * too, so the box shows the same picture, exactly where the box's
         * horizontal scale gives mirrored bilinear weights equal ones, else within 1 LSB */
        int maxd = 0;
        for (size_t i = 0; i < n; i++) {
            const int d = abs((int)plain[i] - (int)plainM[i]);
            maxd = d > maxd ? d : maxd;
        }
        CHECK(maxd <= 1, "overlay %ux%u: the mirrored all-UI picture is the same (max %d LSB)", w,
              h, maxd);
        uint32_t same = 0, total = 0, outside = 0;
        for (int32_t y = 0; y < (int32_t)h; y++) {
            for (int32_t x = 0; x < (int32_t)w; x++) {
                const size_t i = ((size_t)y * w + (size_t)x) * 4;
                if (ovInside(x, y, rx0, ry0, rx1, ry1) ||
                    (pillar && ovInside(x, y, 10, 20, 30, 40))) {
                    total++;
                    same += memcmp(&over[i], &overM[i], 3) == 0;
                } else if (!ovInside(x, y, t.hx0, t.hy0, t.hx1, t.hy1)) {
                    outside += memcmp(&overM[i], &plainM[i], 4) != 0;
                }
            }
        }
        CHECK(same == total, "overlay %ux%u mirrored: %u of %u rectangle pixels where they were", w,
              h, same, total);
        CHECK(s_ovt.hx0 == t.hx0 && s_ovt.hy0 == t.hy0,
              "overlay %ux%u mirrored: the glyph where it was (%d,%d against %d,%d)", w, h,
              s_ovt.hx0, s_ovt.hy0, t.hx0, t.hy0);
        CHECK(outside == 0, "overlay %ux%u mirrored: %u pixels outside the overlay changed", w, h,
              outside);
    }
    free(plain);
    free(over);
    free(plainM);
    free(overM);
}

static void checkOverlay(uint64_t presentNoOverlay)
{
    checkOverlayAt(960, 720);
    checkOverlayAt(1920, 1080);
    /* registered and unregistered again: the Original present unchanged */
    rd_set_present_overlay(ovCallback, &s_ovt);
    rd_set_present_overlay(NULL, NULL);
    makeNoiseScene();
    RdSettings s = originalSettings();
    FrameHashes h;
    if (richFrame(&s, &h)) {
        CHECK(h.present == presentNoOverlay,
              "overlay: without a callback the present hashes %016llx, not %016llx",
              (unsigned long long)h.present, (unsigned long long)presentNoOverlay);
        CHECK(!s_llvmpipe ||
                  (h.exact == RD_BLEND_EXACT_ATTACHMENT ? h.present == GOLD_PRESENT_EXACT
                                                        : h.exact || h.present == GOLD_PRESENT),
              "overlay: without a callback the present is the recorded one");
    }
}

/* the overlay's frame drawn in white along its ctx box's top and bottom
 * lines (4 grid lines each) */
static RdOverlayCtx s_edgeCtx;
static int s_edgeCalls;

static void edgeCallback(const RdOverlayCtx *ctx, void *user)
{
    (void)user;
    s_edgeCtx = *ctx;
    s_edgeCalls++;
    static const uint8_t white[4] = {255, 255, 255, 0x80};
    const int32_t x0 = ctx->box.x, x1 = ctx->box.x + (int32_t)ctx->box.w;
    const int32_t y0 = ctx->box.y, y1 = ctx->box.y + (int32_t)ctx->box.h;
    ovRect(x0, y0, x1, y0 + 4, white);
    ovRect(x0, y1 - 4, x1, y1, white);
}

/* the CRT filter at 512 lines (50 Hz), 960 x 720, full pixel on or off: the
 * filter draws the whole grid into the box, so the overlay is laid out on
 * the whole grid and its top and bottom lines show inside the output.
 * boxOut gets the overlay's box. */
static void crtOverlayRun(int full, RdRect *boxOut)
{
    const uint32_t w = 960, h = 720;
    static uint8_t out[960 * 720 * 4];
    RdSettings s = originalSettings();
    s.fullPixel = (uint8_t)full;
    rd_crt_settings(&s, RD_CRT_SCANLINES, 1.0f);
    s.crtHalation = s.crtBloom = s.crtCurvature = 0.0f;
    s.crtScanlines = 0.0f; /* a flat beam: every output row of a lit line lit */
    if (!rd_init(512, 512, &s, NULL)) {
        return;
    }
    s_edgeCalls = 0;
    rd_set_present_overlay(edgeCallback, NULL);
    static const uint8_t black[4] = {0, 0, 0, 0x80};
    rd_begin_frame();
    rd_select_list(0);
    rd_clear_target(rd_target(RD_TARGET_SCENE), black, 1, 0);
    rd_select_list(12);
    RdPostParams pp;
    memset(&pp, 0, sizeof(pp));
    pp.rgba[0] = pp.rgba[1] = pp.rgba[2] = 128;
    rd_post(RD_POST_REDUCTION, &pp);
    rd_end_frame(0);
    uint32_t ow = 0, oh = 0;
    const bool ok = rd__read_present(out, sizeof(out), &ow, &oh) && ow == w && oh == h;
    rd_set_present_overlay(NULL, NULL);
    CHECK(rhi_vk_validation_error_count() == 0, "crt overlay (full pixel %d): %u validation errors",
          full, rhi_vk_validation_error_count());
    rd_shutdown();
    if (!ok) {
        CHECK(0, "crt overlay (full pixel %d): present readback", full);
        return;
    }
    const RdRect b = s_edgeCtx.box;
    printf("  full pixel crt overlay: grid %ux%u, box %d,%d %ux%u\n", s_edgeCtx.outW,
           s_edgeCtx.outH, b.x, b.y, b.w, b.h);
    CHECK(s_edgeCalls == 1, "crt overlay (full pixel %d): one callback (%d)", full, s_edgeCalls);
    CHECK(s_edgeCtx.outH == 512 && b.x == 0 && b.y == 0 && b.w == s_edgeCtx.outW &&
              b.h == s_edgeCtx.outH,
          "crt overlay (full pixel %d): the box is the whole grid (%d,%d %ux%u of %ux%u)", full,
          b.x, b.y, b.w, b.h, s_edgeCtx.outW, s_edgeCtx.outH);
    /* the centre column: the top and bottom bands lit within the output's
     * first and last 12 rows (4 grid lines are about 5.6 output rows) */
    int top = 0, bottom = 0;
    for (uint32_t y = 0; y < 12; y++) {
        top |= out[((size_t)y * w + w / 2) * 4] > 128;
        bottom |= out[((size_t)(h - 1 - y) * w + w / 2) * 4] > 128;
    }
    CHECK(top && bottom, "crt overlay (full pixel %d): the overlay's top (%d) and bottom (%d) show",
          full, top, bottom);
    /* the middle row stays the black scene */
    CHECK(out[((size_t)(h / 2) * w + w / 2) * 4] < 16, "crt overlay (full pixel %d): black between",
          full);
    *boxOut = b;
}

/* the overlay's box does not depend on the option: it is the whole grid
 * either way */
static void checkFullPixelCrtOverlay(void)
{
    RdRect off = {0}, on = {0};
    crtOverlayRun(0, &off);
    crtOverlayRun(1, &on);
    CHECK(off.x == on.x && off.y == on.y && off.w == on.w && off.h == on.h,
          "crt overlay: the box is the same with full pixel off (%d,%d %ux%u) and on (%d,%d %ux%u)",
          off.x, off.y, off.w, off.h, on.x, on.y, on.w, on.h);
}

/* the overlay drawn into the CRT filter's grid */
static void checkOverlayCrt(void)
{
    const uint32_t w = 1536, h = 1152;
    uint8_t *px = malloc((size_t)w * h * 4);
    makeNoiseScene();
    RdSettings s = originalSettings();
    s.outputWidth = w;
    s.outputHeight = h;
    rd_crt_settings(&s, RD_CRT_TRINITRON, 1.0f);
    s.crtHalation = s.crtBloom = s.crtCurvature = 0.0f;
    s.crtMask = 1.0f; /* pure stripes: the R column passes red alone (in a highlight,
                       * the overlay's full red, the strength eases to half: the G
                       * column leaks half the R column's red) */
    if (!px || !rd_init(512, 512, &s, NULL)) {
        free(px);
        return;
    }
    memset(&s_ovt, 0, sizeof(s_ovt));
    s_ovt.rects = 1;
    rd_set_present_overlay(ovCallback, &s_ovt);
    RdTex t = rd_create_texture(512, 512, s_scene, RD_TEXA_80_80, "scene");
    recordRichFrame(t, 1);
    uint32_t ow = 0, oh = 0;
    const bool ok = rd_read_presented(px, &ow, &oh) && ow == w && oh == h;
    rd_set_present_overlay(NULL, NULL);
    ui_font_shutdown();
    rd_destroy_texture(t);
    CHECK(rhi_vk_validation_error_count() == 0, "overlay crt: %u validation errors",
          rhi_vk_validation_error_count());
    rd_shutdown();
    CHECK(ok && s_ovt.calls == 1, "overlay crt: one callback, the present read");
    CHECK(s_ovt.box.x == 0 && s_ovt.box.y == 0 && s_ovt.box.w == 512 && s_ovt.box.h == 512 &&
              fabsf(s_ovt.boxScale - 512.0f / 448.0f) < 1e-6f,
          "overlay crt: the callback's box is the grid (%d, %d, %u x %u, scale %.3f)", s_ovt.box.x,
          s_ovt.box.y, s_ovt.box.w, s_ovt.box.h, s_ovt.boxScale);
    if (ok) {
        /* the rectangle: grid x 100..140, frame lines 50..71 (DISPLAY lines
         * 25..35): output columns 300..420, rows about 112..160 */
        const uint32_t y = 136;
        const float leak = powf(0.5f, 1.0f / 2.2f);
        int phosphors = 1;
        for (uint32_t gx = 104; gx < 136; gx++) {
            const uint8_t *r = &px[((size_t)y * w + gx * 3) * 4];
            const uint8_t *g = &px[((size_t)y * w + gx * 3 + 1) * 4];
            phosphors &= r[0] > 100 && r[1] < 30 && r[2] < 30 && g[1] < 30 &&
                         fabsf((float)g[0] / (float)r[0] - leak) < 0.05f;
        }
        const uint8_t *r = &px[((size_t)y * w + 360) * 4];
        printf("  overlay crt: red rectangle at (360, %u): R column %u %u %u, G column %u %u %u\n",
               y, r[0], r[1], r[2], r[4], r[5], r[6]);
        CHECK(phosphors, "overlay crt: the overlay's red is the R phosphors of its blocks");
    }
    free(px);
}

/* the top layer (rd_set_present_overlay_top) without the CRT
 * filter: one rectangle a layer, in output pixels from the box */
typedef struct LayerTest {
    RdOverlayCtx ctx;
    int calls;
    int32_t x0, y0, x1, y1;
    uint8_t c[4];
} LayerTest;

static void layerRect(const RdOverlayCtx *ctx, void *user)
{
    LayerTest *t = user;
    t->ctx = *ctx;
    t->calls++;
    ovRect(ctx->box.x + t->x0, ctx->box.y + t->y0, ctx->box.x + t->x1, ctx->box.y + t->y1, t->c);
}

static void checkOverlayTop(void)
{
    const uint32_t w = 960, h = 720;
    uint8_t *px = malloc((size_t)w * h * 4);
    makeNoiseScene();
    RdSettings s = originalSettings();
    s.outputWidth = w;
    s.outputHeight = h;
    if (!px || !rd_init(512, 512, &s, NULL)) {
        free(px);
        return;
    }
    /* the main layer's red, the top layer's blue across its lower right */
    LayerTest m = {.x0 = 100, .y0 = 50, .x1 = 140, .y1 = 71, .c = {255, 0, 0, 0x80}};
    LayerTest t = {.x0 = 120, .y0 = 60, .x1 = 180, .y1 = 90, .c = {0, 0, 255, 0x80}};
    /* the ring: both layers' batches counted, the counters reset by a
     * registration */
    const uint64_t align = rhi_limits()->uniformAlign;
    const uint64_t oneRect = sizeof(IcoDrawCB) + 2 * align + 16 + 2 * 6 * sizeof(IcoSpriteVertex);
    rd__overlay_collect(NULL, 0);
    CHECK(rd__overlay_ring_bytes() == 0, "overlay top: nothing registered, no ring");
    rd_set_present_overlay_top(layerRect, &t);
    rd__overlay_collect(NULL, 0);
    const uint64_t topOnly = rd__overlay_ring_bytes();
    rd_set_present_overlay_top(NULL, NULL);
    CHECK(rd__overlay_ring_bytes() == 0, "overlay top: a registration forgets the batches");
    rd_set_present_overlay(layerRect, &m);
    rd__overlay_collect(NULL, 0);
    const uint64_t mainOnly = rd__overlay_ring_bytes();
    rd_set_present_overlay_top(layerRect, &t);
    rd__overlay_collect(NULL, 0);
    const uint64_t both = rd__overlay_ring_bytes();
    CHECK(topOnly > 0 && topOnly == mainOnly && both == mainOnly + oneRect,
          "overlay top: the ring counts both layers (top %llu, main %llu, both %llu, a rect %llu)",
          (unsigned long long)topOnly, (unsigned long long)mainOnly, (unsigned long long)both,
          (unsigned long long)oneRect);
    /* the present */
    m.calls = t.calls = 0;
    RdTex tex = rd_create_texture(512, 512, s_scene, RD_TEXA_80_80, "scene");
    recordRichFrame(tex, 1);
    uint32_t ow = 0, oh = 0;
    const bool ok = rd_read_presented(px, &ow, &oh) && ow == w && oh == h;
    CHECK(rd__overlay_ring_bytes() == 0 && !rd__overlay_grid_pending(),
          "overlay top: the batches forgotten after the present");
    rd_set_present_overlay(NULL, NULL);
    rd_set_present_overlay_top(NULL, NULL);
    rd_destroy_texture(tex);
    CHECK(rhi_vk_validation_error_count() == 0, "overlay top: %u validation errors",
          rhi_vk_validation_error_count());
    rd_shutdown();
    CHECK(ok && m.calls == 1 && t.calls == 1, "overlay top: one call a layer (%d, %d)", m.calls,
          t.calls);
    CHECK(memcmp(&m.ctx, &t.ctx, sizeof(m.ctx)) == 0,
          "overlay top: without the filter both layers have the output's ctx");
    if (ok) {
        RhiRect box;
        rd__present_box(w, h, 4.0f / 3.0f, &box);
        uint32_t badMain = 0, badTop = 0, n = 0;
        for (int32_t y = box.y + m.y0; y < box.y + t.y1; y++) {
            for (int32_t x = box.x + m.x0; x < box.x + t.x1; x++) {
                const uint8_t *o = &px[((size_t)y * w + (size_t)x) * 4];
                const int inM =
                    ovInside(x, y, box.x + m.x0, box.y + m.y0, box.x + m.x1, box.y + m.y1);
                const int inT =
                    ovInside(x, y, box.x + t.x0, box.y + t.y0, box.x + t.x1, box.y + t.y1);
                if (inM) {
                    /* the main layer over the top one where they overlap */
                    badMain += !(o[0] == 255 && o[1] == 0 && o[2] == 0);
                    n += inT;
                } else if (inT) {
                    badTop += !(o[0] == 0 && o[1] == 0 && o[2] == 255);
                }
            }
        }
        CHECK(n == 20 * 11 && badMain == 0,
              "overlay top: %u pixels of the main red are not red (%u overlapping)", badMain, n);
        CHECK(badTop == 0, "overlay top: %u pixels of the top layer's blue are not blue", badTop);
    }
    free(px);
}
