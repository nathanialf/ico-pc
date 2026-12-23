/* rd_upload_count_test: the texture uploads a picture makes (issue 243: on a
 * driver that waits at each upload the title's 17 a picture in the Original
 * preset left it at 4.8 pictures a second, and a preset change uploaded every
 * texture again).  Counted as the device's copies (RhiStats.copies) between
 * settled pictures of one frame, and as the replays' own texture uploads
 * (g_rdPerf.textureUploads) over a settings change:
 *
 *   two 128x128 textures rewritten every picture, drawn without mipmapping,
 *     Original preset: one upload each, not the eight levels of their chains
 *   the same two under a TEX1 of MXL 3: the four levels its draws reach
 *   the same bytes given again, whole or as a store of authored GS levels:
 *     no upload
 *   the fog's table: one upload when it changes, none while it does not
 *   Custom with the original filter and back to Original, and an aspect
 *     change alone: no texture uploaded again but the two whose texels change;
 *     a texture whose draws reach a level keeps it through the changes
 *
 * Any backend (its OpenGL twin counts the driver's calls); 77 without a
 * device. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_tex.h"
#include "rhi.h"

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

#define W 512
#define H 448
#define SIDE 128
#define STILL 12
/* TEX1: MMAG linear, MMIN linear; and LINEAR_MIPMAP_NEAREST, MXL 3 */
#define TEX1_PLAIN 0x60ull
#define TEX1_MIPS (0x20ull | (4ull << 6) | (3ull << 2))

static RdTex s_moving[2], s_still[STILL], s_mip;
static uint8_t s_lut[256 * 4];
static uint64_t s_tex1 = TEX1_PLAIN;

static void texels(uint8_t *px, uint32_t side, uint32_t seed)
{
    for (uint32_t i = 0; i < side * side * 4u; i++) {
        px[i] = (uint8_t)((i * 31u + seed * 17u + (i >> 7)) & 0x7Fu);
    }
}

static void sprite(RdTex t, uint64_t tex1, int n)
{
    static const uint8_t grey[4] = {128, 128, 128, 128};
    RdScreenVtx v[2];
    memset(v, 0, sizeof(v));
    for (int i = 0; i < 2; i++) {
        v[i].x = (2048 - W / 2 + (n % 8) * 60 + i * 50) * 16;
        v[i].y = (2048 - H / 2 + (n / 8) * 60 + i * 50) * 16;
        v[i].z = 1000;
        v[i].s = v[i].t = (float)(i * SIDE * 16);
        v[i].q = 1.0f;
        memcpy(v[i].rgba, grey, 4);
    }
    rd_sampler_tex1(tex1);
    rd_texture(t, RD_TEXFN_MODULATE, RD_TCC_RGBA);
    rd_screen_prims(RD_PRIM_SPRITES, v, 2, RD_SPACE_UI, 1, RD_KEY(1, (uint32_t)n, 0));
}

static void frame(void)
{
    static const uint8_t bg[4] = {16, 24, 32, 0x80};
    const RdTarget scene = rd_target(RD_TARGET_SCENE);
    rd_begin_frame();
    rd_select_list(0);
    rd_set_target(scene, scene, W, H, RD_TARGET_OFFSET);
    rd_clear_target(scene, bg, 1, 0);
    rd_test_gs(0x30000);
    rd_abe(0);
    int n = 0;
    for (int i = 0; i < 2; i++) {
        sprite(s_moving[i], s_tex1, n++);
    }
    for (int i = 0; i < STILL; i++) {
        sprite(s_still[i], TEX1_PLAIN, n++);
    }
    sprite(s_mip, TEX1_MIPS, n++);
    rd_sampler_tex1(TEX1_PLAIN);
    rd_texture_off();
    /* the fog over SCENE's depth */
    rd_select_list(4);
    rd_set_target(scene, scene, W, H, 0);
    rd_pabe(0);
    rd_blend_func(RD_BLEND_LERP_AS, 128);
    rd_texture(rd_target_texture(scene, RD_VIEW_DEPTH), RD_TEXFN_MODULATE, RD_TCC_RGBA);
    rd_z_write(0);
    rd_test_gs(RD_TEST_Z_GEQUAL);
    rd_sampler_filter(RD_FILTER_NEAREST, RD_FILTER_NEAREST);
    rd_abe(1);
    rd_gouraud(0);
    RdPostParams pp;
    memset(&pp, 0, sizeof(pp));
    pp.lut = s_lut;
    memset(pp.rgba, 0x80, 4);
    pp.z = 0xFFFFFF;
    pp.rect[0] = (float)(0x8000 - W * 8);
    pp.rect[1] = (float)(0x8000 - H * 8);
    pp.rect[2] = (float)(0x8000 + W * 8);
    pp.rect[3] = (float)(0x8000 + H * 8);
    pp.uv[0] = pp.uv[1] = 8.0f;
    pp.uv[2] = (float)(8 + W * 16);
    pp.uv[3] = (float)(8 + H * 16);
    rd_post(RD_POST_FOG, &pp);
    rd_abe(0);
    rd_end_frame(0); /* replayed */
}

/* one frame's copies */
static uint64_t copies(void)
{
    RhiStats a, b;
    rhi_get_stats(&a);
    frame();
    rhi_get_stats(&b);
    return b.copies - a.copies;
}

/* the texture uploads of n frames, each replayed in its rd_end_frame */
static uint32_t uploads(int n)
{
    uint32_t sum = 0;
    for (int i = 0; i < n; i++) {
        frame();
        sum += g_rdPerf.textureUploads;
    }
    return sum;
}

static void moveTextures(uint32_t seed)
{
    static uint8_t px[SIDE * SIDE * 4];
    for (uint32_t i = 0; i < 2; i++) {
        texels(px, SIDE, seed * 2u + i);
        rd_update_texture(s_moving[i], px);
    }
}

static void settings(RdPreset preset, float aspect)
{
    RdSettings st;
    memset(&st, 0, sizeof(st));
    st.outputWidth = 640;
    st.outputHeight = 480;
    st.aspect = aspect;
    st.preset = preset;
    st.sceneScale = 1.0f;
    st.filterUpgrade = 0;
    rd_set_settings(&st);
}

/* a dark base under a bright level: authored (rd_tex.c levelsAuthored) */
static void authored(void)
{
    static uint8_t base[SIDE * SIDE * 4], level[SIDE * SIDE];
    memset(base, 10, sizeof(base));
    memset(level, 120, sizeof(level));
    RdTexImage im[2];
    memset(im, 0, sizeof(im));
    im[0].w = im[0].h = SIDE;
    im[0].psm = RDTEX_PSMCT32;
    im[0].pixels = base;
    im[1].w = im[1].h = SIDE / 2;
    im[1].psm = RDTEX_PSMCT32;
    im[1].pixels = level;
    const RdTex t = rdtex_store_levels(77, 1, RDTEX_TEXA_REPLAY, im, 2, NULL, "authored");
    rdtex_settle();
    const RdTexRec *r = rd__tex_rec(t.id);
    CHECK(r && r->gsLevels == 2, "authored: %u GS levels kept, 2 wanted", r ? r->gsLevels : 0);
    const uint32_t first = uploads(2);
    CHECK(first == 1, "authored: %u uploads after the store, 1 wanted", first);
    (void)rdtex_store_levels(77, 2, RDTEX_TEXA_REPLAY, im, 2, NULL, "authored");
    rdtex_settle();
    const uint32_t again = uploads(2);
    CHECK(again == 0, "authored: the same texels and levels stored again: %u uploads", again);
    memset(level, 90, sizeof(level));
    (void)rdtex_store_levels(77, 3, RDTEX_TEXA_REPLAY, im, 2, NULL, "authored");
    rdtex_settle();
    const uint32_t changed = uploads(2);
    CHECK(changed == 1, "authored: another level stored: %u uploads, 1 wanted", changed);
}

int main(void)
{
    static uint8_t px[SIDE * SIDE * 4];
    RdSettings st;
    memset(&st, 0, sizeof(st));
    st.outputWidth = 640;
    st.outputHeight = 480;
    st.aspect = 4.0f / 3.0f;
    st.preset = RD_PRESET_ORIGINAL;
    st.sceneScale = 1.0f;
    if (!rd_init(W, H, &st, NULL)) {
        printf("rd_upload_count_test: SKIP: no device\n");
        return 77;
    }
    for (uint32_t i = 0; i < 256; i++) {
        s_lut[i * 4] = (uint8_t)i;
        s_lut[i * 4 + 3] = (uint8_t)(i / 2);
    }
    for (uint32_t i = 0; i < STILL + 3; i++) {
        texels(px, SIDE, 100 + i);
        const RdTex t = rd_create_texture(SIDE, SIDE, px, RD_TEXA_80_80, "upload count");
        *(i < STILL ? &s_still[i] : i == STILL ? &s_mip : &s_moving[i - STILL - 1]) = t;
    }
    for (int i = 0; i < 4; i++) {
        frame(); /* the first uploads and the start's checks */
    }
    const uint64_t rest = copies();
    printf("a settled picture: %llu copies\n", (unsigned long long)rest);

    /* the two rewritten textures, level 0 alone */
    for (uint32_t i = 0; i < 3; i++) {
        moveTextures(i + 1);
        const uint64_t n = copies();
        CHECK(n == rest + 2, "two rewritten textures: %llu uploads, 2 wanted",
              (unsigned long long)(n - rest));
    }
    moveTextures(3); /* the same bytes */
    CHECK(copies() == rest, "the same bytes given again: uploaded");

    /* the fog's table */
    for (uint32_t i = 0; i < 2; i++) {
        s_lut[4 * 40] ^= 0x55;
        const uint64_t n = copies();
        CHECK(n == rest + 1, "the fog's table changed: %llu copies more than at rest, 1 wanted",
              (unsigned long long)(n - rest));
    }
    CHECK(copies() == rest, "the fog's table unchanged: copied");

    /* a texture's levels only as far as its draws reach */
    const RdTexRec *mip = rd__tex_rec(s_mip.id);
    CHECK(mip && mip->mipLevels == 4, "MXL 3: %u levels made, 4 wanted", mip ? mip->mipLevels : 0);

    /* settings, two textures rewritten beside each change as the title does
       every picture (the texture table is walked only then): those two alone */
    settings(RD_PRESET_ORIGINAL, 16.0f / 9.0f);
    moveTextures(4);
    uint32_t n = uploads(3);
    CHECK(n == 2, "another aspect: %u textures uploaded, 2 wanted", n);
    settings(RD_PRESET_ENHANCED, 16.0f / 9.0f); /* the original filter: Custom */
    moveTextures(5);
    n = uploads(3);
    CHECK(g_rd.filterUpgrade == 0, "the filter in force is %u", (unsigned)g_rd.filterUpgrade);
    CHECK(n == 2, "Original to Custom: %u textures uploaded, 2 wanted", n);
    settings(RD_PRESET_ORIGINAL, 4.0f / 3.0f);
    moveTextures(6);
    n = uploads(3);
    CHECK(n == 2, "Custom to Original: %u textures uploaded, 2 wanted", n);

    /* the two under MXL 3: made whole once, then four levels a rewrite */
    s_tex1 = TEX1_MIPS;
    n = uploads(3);
    CHECK(n == 2, "two textures drawn with levels for the first time: %u uploaded, 2 wanted", n);
    const uint64_t rest2 = copies();
    moveTextures(9);
    const uint64_t c = copies();
    CHECK(c == rest2 + 8, "two rewritten textures of 4 levels: %llu uploads, 8 wanted",
          (unsigned long long)(c - rest2));
    authored();

    rd_shutdown();
    printf("rd_upload_count_test: %d failure(s)\n", s_fail);
    return s_fail ? 1 : 0;
}
