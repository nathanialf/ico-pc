/* rd_sheet_page_test.c: a baked page of menu text that cannot have its memory
 * (rd_sheet_pages.c; docs/port/SHADERS.md, "The 3x bake").
 *
 *   rd_sheet_page_test
 *
 * Pages of strip scale 3 under a tile-based class's bake, drawn in a 1x scene:
 *
 *   texture  the graphics card refuses the baked texture (g_rdTexFailOver):
 *            the same picture draws the page by the sheet shader from its
 *            coverage, SCENE byte for byte the baked page's; one upload, none
 *            in the pictures after, nor once the memory is there again
 *   ring     a larger upload ring is refused (g_rdRingFailOver) for a page
 *            whose baked rows need one and whose coverage does not: the next
 *            picture draws it by the shader, the same bytes again
 *   ink      two baked pages get another language's ink: a picture uploads the
 *            page it draws and not the other, which goes up with the picture
 *            that draws it, in the new ink
 *   room     a page is baked where the memory holds its texture and the upload
 *            rings' growth, and not with a little less
 *
 * Any backend; 77 without a device. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE 1 /* asan_keep_driver.h */
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "asan_keep_driver.h"
#include "rd_internal.h"
#include "rd_ring.h"
#include "rd_tex_need.h"
#include "rd_tex_phases.h"
#include "shader_consts.h"

#define W 512
#define H 448
#define PAGE_W 240
#define PAGE_H 120 /* the coverage's rows; the rim's lie below */

static int s_fail;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            s_fail++;                                                                              \
        }                                                                                          \
    } while (0)

static const RdSheetStyle kInkEn = {1, 100, 255, 1, 0, 3}, kInkJa = {1, 34, 252, 1, 0, 3};

static uint64_t s_available;

static bool sheetPageMemory(uint64_t *bytes)
{
    *bytes = s_available;
    return true;
}

/* a w x h page: blocks of ink of several strengths and their rim */
static RdTex sheetPageMake(uint32_t w, uint32_t h, const RdSheetStyle *ink)
{
    uint8_t *cov = calloc((size_t)w * h * 2u, 1);
    if (!cov) {
        printf("FAIL: no memory\n");
        exit(1);
    }
    for (uint32_t y = 12; y + 12 < h; y++) {
        for (uint32_t x = 21; x + 21 < w; x++) {
            const uint32_t cell = x / 24u + y / 21u * 3u;
            cov[(size_t)y * w + x] =
                x % 24u < 12u && y % 21u < 9u ? (uint8_t)(255u - cell % 5u * 48u) : 0u;
        }
    }
    rd_sheet_rim(cov, w, h, 3, 0, 0, (int32_t)w, (int32_t)h, cov + (size_t)w * h);
    const RdTex t = rd_create_texture_sheet(w, 2u * h, cov, ink, "page");
    free(cov);
    return t;
}

/* one picture with the pages' corners, a and b (id 0: not drawn); its texture
 * uploads */
static uint32_t sheetPagePicture(RdTex a, RdTex b)
{
    static const uint8_t bg[4] = {90, 60, 30, 0x80}, grey[4] = {128, 128, 128, 128};
    const RdTarget scene = rd_target(RD_TARGET_SCENE);
    const RdTex t[2] = {a, b};
    rd_begin_frame();
    rd_select_list(0);
    rd_texture_off();
    rd_set_target(scene, scene, W, H, RD_TARGET_OFFSET);
    rd_clear_target(scene, bg, 1, 0);
    rd_test_gs(0x30000);
    rd_z_write(0);
    rd_blend(RD_BLEND_LERP_AS, 0x80, 0);
    rd_abe(1);
    for (int i = 0; i < 2; i++) {
        if (!t[i].id) {
            continue;
        }
        RdScreenVtx v[2];
        memset(v, 0, sizeof(v));
        for (int k = 0; k < 2; k++) {
            v[k].x = (2048 - W / 2 + 8 + i * (PAGE_W + 8) + k * PAGE_W) * 16;
            v[k].y = (2048 - H / 2 + 8 + k * PAGE_H) * 16;
            v[k].z = 1000;
            v[k].s = (float)(k * PAGE_W * 16 + 8);
            v[k].t = (float)(k * PAGE_H * 16 + 8);
            v[k].q = 1.0f;
            memcpy(v[k].rgba, grey, 4);
        }
        rd_sampler_tex1(0x60ull);
        rd_texture(t[i], RD_TEXFN_MODULATE, RD_TCC_RGBA);
        rd_screen_prims(RD_PRIM_SPRITES, v, 2, RD_SPACE_UI, 1, RD_KEY(1, (uint32_t)i, 0));
    }
    rd_abe(0);
    rd_texture_off();
    rd_end_frame(0); /* replayed */
    return g_rdPerf.textureUploads;
}

static void sheetPageScene(uint8_t *px)
{
    uint32_t w = 0, h = 0;
    CHECK(rd__read_target(rd_target(RD_TARGET_SCENE), px, (size_t)W * H * 4u, &w, &h) && w == W &&
              h == H,
          "SCENE not read");
}

static bool sheetPageBaked(RdTex t)
{
    const RdTexRec *r = rd__tex_rec(t.id);
    return r && r->rhi.id && r->sheetBaked;
}

static bool sheetPageDirty(RdTex t)
{
    const RdTexRec *r = rd__tex_rec(t.id);
    return r && r->dirty;
}

static uint64_t bakedBytes(uint32_t w, uint32_t rows)
{
    return ((uint64_t)w + 2u * ICO_SHEET_BAKE_AX) * ((uint64_t)rows + 2u * ICO_SHEET_BAKE_AY) * 4u;
}

static const RdTex kNoPage = {0};
static uint8_t s_baked[W * H * 4], s_got[W * H * 4];

static void refusedTexture(void)
{
    const RdTex page = sheetPageMake(PAGE_W, PAGE_H, &kInkEn);
    uint32_t up = sheetPagePicture(page, kNoPage);
    CHECK(up == 1 && sheetPageBaked(page), "a page with its room: %u uploads, baked %d", up,
          sheetPageBaked(page));
    sheetPageScene(s_baked);
    bool drawn = false;
    for (size_t i = 4; i < sizeof(s_baked) && !drawn; i += 4) {
        drawn = memcmp(&s_baked[i], s_baked, 4) != 0;
    }
    CHECK(drawn, "the baked page is not in the picture");
    rd_destroy_texture(page);

    const uint64_t whole = bakedBytes(PAGE_W, 2u * PAGE_H);
    CHECK(whole > (uint64_t)PAGE_W * PAGE_H * 2u, "the sizes");
    g_rdTexFailOver = whole - 1u;
    const RdTex other = sheetPageMake(PAGE_W, PAGE_H, &kInkEn);
    up = sheetPagePicture(other, kNoPage);
    sheetPageScene(s_got);
    CHECK(up == 1 && !sheetPageBaked(other) && !sheetPageDirty(other),
          "the texture refused: %u uploads, baked %d, still to upload %d", up,
          sheetPageBaked(other), sheetPageDirty(other));
    CHECK(memcmp(s_got, s_baked, sizeof(s_got)) == 0,
          "the texture refused: not the baked page's picture");
    for (int i = 0; i < 4; i++) {
        g_rdTexFailOver = i < 2 ? g_rdTexFailOver : 0u;
        up = sheetPagePicture(other, kNoPage);
        CHECK(up == 0 && !sheetPageBaked(other), "picture %d after it: %u uploads", i, up);
    }
    g_rdTexFailOver = 0;
    rd_destroy_texture(other);
}

static void refusedRing(void)
{
    uint64_t least = UINT64_MAX, most = 0;
    for (int i = 0; i < 2; i++) {
        (void)sheetPagePicture(kNoPage, kNoPage);
    }
    for (uint32_t i = 0; i < RHI_FRAMES_IN_FLIGHT; i++) {
        least = g_rd.ringCap[i] < least ? g_rd.ringCap[i] : least;
        most = g_rd.ringCap[i] > most ? g_rd.ringCap[i] : most;
    }
    /* baked rows past the largest ring, coverage in the smallest */
    const uint32_t w = 1023;
    const uint32_t h = (uint32_t)(most / (4u * w)) / 3u * 3u + 3u;
    if ((uint64_t)w * h * 2u + (512u << 10) > least) {
        printf("ring: not tried: rings of %llu and %llu KB\n", (unsigned long long)(least >> 10),
               (unsigned long long)(most >> 10));
        return;
    }
    const RdTex refused = sheetPageMake(w, h, &kInkEn);
    g_rdRingFailOver = 1;
    (void)sheetPagePicture(refused, kNoPage);
    CHECK(sheetPageDirty(refused), "a ring that cannot grow: the page went up all the same");
    const uint32_t up = sheetPagePicture(refused, kNoPage);
    g_rdRingFailOver = 0;
    CHECK(up == 1 && !sheetPageBaked(refused) && !sheetPageDirty(refused),
          "the picture after a refused ring: %u uploads, baked %d, still to upload %d", up,
          sheetPageBaked(refused), sheetPageDirty(refused));
    sheetPageScene(s_got);
    rd_destroy_texture(refused);
    const RdTex page = sheetPageMake(w, h, &kInkEn);
    (void)sheetPagePicture(page, kNoPage);
    CHECK(sheetPageBaked(page), "with a ring that grows: not baked");
    sheetPageScene(s_baked);
    CHECK(memcmp(s_got, s_baked, sizeof(s_got)) == 0,
          "the picture after a refused ring: not the baked page's");
    rd_destroy_texture(page);
}

static void otherInk(void)
{
    const RdTex want = sheetPageMake(PAGE_W, PAGE_H, &kInkJa);
    (void)sheetPagePicture(want, kNoPage);
    sheetPageScene(s_baked);
    rd_destroy_texture(want);

    const RdTex a = sheetPageMake(PAGE_W, PAGE_H, &kInkEn);
    const RdTex b = sheetPageMake(PAGE_W, PAGE_H, &kInkEn);
    (void)sheetPagePicture(a, b);
    CHECK(sheetPagePicture(a, b) == 0 && sheetPageBaked(a) && sheetPageBaked(b), "two pages");
    rd_set_texture_sheet_style(a, &kInkJa);
    rd_set_texture_sheet_style(b, &kInkJa);
    uint32_t up = sheetPagePicture(a, kNoPage);
    CHECK(up == 1 && !sheetPageDirty(a) && sheetPageDirty(b),
          "another ink, one page drawn: %u uploads, 1 wanted", up);
    sheetPageScene(s_got);
    CHECK(memcmp(s_got, s_baked, sizeof(s_got)) == 0, "the page drawn is not in the new ink");
    up = sheetPagePicture(a, kNoPage);
    CHECK(up == 0, "the page not drawn went up: %u uploads", up);
    up = sheetPagePicture(b, kNoPage);
    CHECK(up == 1 && !sheetPageDirty(b), "the other page drawn: %u uploads, 1 wanted", up);
    sheetPageScene(s_got);
    CHECK(memcmp(s_got, s_baked, sizeof(s_got)) == 0, "the other page is not in the new ink");
    CHECK(rd__tex_need_missed() == 0, "a page drawn while its ink waited");
    rd_destroy_texture(a);
    rd_destroy_texture(b);
}

static void roomWithRings(void)
{
    (void)sheetPagePicture(kNoPage, kNoPage);
    uint64_t caps = 0, most = 0;
    for (uint32_t i = 0; i < RHI_FRAMES_IN_FLIGHT; i++) {
        caps += g_rd.ringCap[i];
        most = g_rd.ringCap[i] > most ? g_rd.ringCap[i] : most;
    }
    const uint64_t grow = rd__ring_growth(most);
    CHECK(grow >= caps, "rings of %llu bytes grow by %llu for as much again",
          (unsigned long long)caps, (unsigned long long)grow);
    /* a page whose upload no ring here holds */
    const uint32_t w = 1023;
    const uint32_t h = (uint32_t)(most / (4u * w)) / 3u * 3u + 3u;
    const uint64_t rings = rd__ring_growth(bakedBytes(w, h));
    const uint64_t takes = bakedBytes(w, 2u * h) + rings;
    CHECK(rings > 0, "no ring grows for the page");
    for (int i = 0; i < 2; i++) {
        s_available = 8u * (i ? takes : takes - 1u);
        const RdTex t = sheetPageMake(w, h, &kInkEn);
        const RdTexRec *r = rd__tex_rec(t.id);
        CHECK(r && r->sheetFits == i, "%llu bytes available for %llu: %s",
              (unsigned long long)s_available, (unsigned long long)takes,
              r && r->sheetFits ? "baked" : "not baked");
        rd_destroy_texture(t);
    }
}

int main(void)
{
    RdSettings st;
    memset(&st, 0, sizeof(st));
    st.outputWidth = 640;
    st.outputHeight = 480;
    st.aspect = 4.0f / 3.0f;
    st.preset = RD_PRESET_ORIGINAL;
    st.sceneScale = 1.0f;
    if (!rd_init(W, H, &st, NULL)) {
        printf("rd_sheet_page_test: SKIP: no device\n");
        return 77;
    }
    asan_keep_driver();
    s_available = 1ull << 36;
    rd_tex_phases_memory(sheetPageMemory, NULL);
    rd__set_sheet_bake_2x(true);
    for (int i = 0; i < 4; i++) {
        (void)sheetPagePicture(kNoPage, kNoPage); /* the start's own work */
    }
    refusedTexture();
    refusedRing();
    otherInk();
    roomWithRings();
    rd_tex_phases_memory(NULL, NULL);
    rd_shutdown();
    printf("rd_sheet_page_test: %d failure(s)\n", s_fail);
    return s_fail ? 1 : 0;
}
