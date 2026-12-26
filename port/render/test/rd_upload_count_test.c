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
 *   a texture stored under the TEX1 its draws use has its levels with the
 *     store's upload, none at its first draw
 *   levels that find no memory: none, not the ones before
 *
 * --grow FILE: the pictures as a texture's levels grow from frame to frame
 * (test/rd_upload_grow.cmake).
 *
 * Any backend (its OpenGL twin counts the driver's calls); 77 without a
 * device. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_tex.h"
#include "rhi.h"
#include "rhi_checks.h"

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

/* TEX1 at level k alone (LCM 1), up to MXL mxl, MMIN 4 */
static uint64_t tex1At(uint32_t mxl, uint32_t k)
{
    return 1ull | ((uint64_t)mxl << 2) | 0x20ull | (4ull << 6) | ((uint64_t)(k * 16u) << 32);
}

/* a texture stored under its own TEX1 (an area's load) and drawn later */
static void storedLevels(void)
{
    static uint8_t px[SIDE * SIDE * 4];
    texels(px, SIDE, 400);
    RdTexImage im;
    memset(&im, 0, sizeof(im));
    im.w = im.h = SIDE;
    im.psm = RDTEX_PSMCT32;
    im.pixels = px;
    RdTexSampler smp;
    memset(&smp, 0, sizeof(smp));
    smp.tex1Lod = rd_tex1_lod(tex1At(2, 1));
    const RdTex t = rdtex_store(78, 1, RDTEX_TEXA_REPLAY, &im, &smp, "stored");
    rdtex_settle();
    uint32_t n = uploads(2);
    CHECK(n == 1, "stored under MXL 2, not drawn: %u uploads, 1 wanted", n);
    const RdTex was = s_mip;
    s_mip = t; /* drawn under MXL 3: one level more than stored for */
    n = uploads(2);
    CHECK(n == 1, "drawn past its stored MXL: %u uploads, 1 wanted", n);
    const RdTexRec *r = rd__tex_rec(t.id);
    CHECK(r && r->mipLevels == 4, "drawn past its stored MXL: %u levels", r ? r->mipLevels : 0);
    smp.tex1Lod = rd_tex1_lod(TEX1_MIPS);
    const RdTex u = rdtex_store(79, 1, RDTEX_TEXA_REPLAY, &im, &smp, "stored as drawn");
    rdtex_settle();
    n = uploads(2);
    CHECK(n == 1, "stored under the TEX1 of its draws: %u uploads, 1 wanted", n);
    s_mip = u;
    n = uploads(2);
    CHECK(n == 0, "its first draw after the load: %u uploads, 0 wanted", n);
    s_mip = was;
}

/* no memory for the levels stored: none, never the picture's before */
static void noMemory(void)
{
    static uint8_t chain[SIDE / 2 * SIDE / 2 * 4];
    static uint8_t px[SIDE * SIDE * 4];
    const RdTex t = rd_create_texture(SIDE, SIDE, px, RD_TEXA_80_80, "no memory");
    memset(chain, 1, sizeof(chain));
    rd__tex_set_levels(t, chain, 2);
    g_rdLevelsNoMemory = true;
    chain[0] = 2;
    rd__tex_set_levels(t, chain, 2);
    g_rdLevelsNoMemory = false;
    const RdTexRec *r = rd__tex_rec(t.id);
    CHECK(r && r->gsLevels == 0 && !r->gsChain, "no memory for new levels: the old ones kept");
    rd_destroy_texture(t);
}

/* --grow FILE: SCENE after each of these frames, one after the other, into
 * FILE (rd_upload_grow.cmake runs it with every chain whole and compares).
 * Each draws its textures small, at the level its TEX1 names: */
static int grow(const char *path)
{
    static const struct {
        const char *what;
        uint64_t tex1[3]; /* of three draws; the third's texture is the first's */
        bool rewrite;     /* the first texture's texels changed before it */
    } k[] = {
        {"plain", {TEX1_PLAIN, TEX1_PLAIN, TEX1_PLAIN}, false},
        {"the first under MXL 1", {0, TEX1_PLAIN, TEX1_PLAIN}, false},
        {"the first under MXL 3", {0, TEX1_PLAIN, TEX1_PLAIN}, false},
        {"plain again", {TEX1_PLAIN, TEX1_PLAIN, TEX1_PLAIN}, false},
        {"the second, then the first under two MXL", {0, 0, 0}, false},
        {"the first rewritten, under two MXL", {0, 0, 0}, true},
    };

    static uint8_t px[SIDE * SIDE * 4], got[W * H * 4], last[W * H * 4];
    static const uint8_t bg[4] = {16, 24, 32, 0x80};
    const RdTarget scene = rd_target(RD_TARGET_SCENE);
    RdTex t[2];
    for (uint32_t i = 0; i < 2; i++) {
        texels(px, SIDE, 7 + i);
        t[i] = rd_create_texture(SIDE, SIDE, px, RD_TEXA_80_80, "grow");
    }
    FILE *f = fopen(path, "wb");
    CHECK(f, "%s not made", path);
    for (uint32_t i = 0; f && i < sizeof k / sizeof k[0]; i++) {
        uint64_t x[3];
        memcpy(x, k[i].tex1, sizeof(x));
        if (i == 1) {
            x[0] = tex1At(1, 1);
        } else if (i == 2) {
            x[0] = tex1At(3, 3);
        } else if (i >= 4) {
            x[0] = tex1At(1, 1);
            x[1] = tex1At(2, 2);
            x[2] = tex1At(3, 3);
        }
        if (k[i].rewrite) {
            texels(px, SIDE, 90);
            rd_update_texture(t[0], px);
        }
        rd_begin_frame();
        rd_select_list(0);
        rd_set_target(scene, scene, W, H, RD_TARGET_OFFSET);
        rd_clear_target(scene, bg, 1, 0);
        rd_test_gs(0x30000);
        rd_abe(0);
        sprite(t[0], x[0], 0);
        sprite(t[1], x[1], 1);
        sprite(t[0], x[2], 2);
        rd_end_frame(0);
        uint32_t w = 0, h = 0;
        CHECK(rd__read_target(scene, got, sizeof(got), &w, &h) && w == W && h == H,
              "%s: SCENE not read", k[i].what);
        CHECK(i == 0 || memcmp(got, last, sizeof(got)) != 0,
              "%s: the picture before's: its levels were not drawn", k[i].what);
        memcpy(last, got, sizeof(got));
        CHECK(fwrite(got, 1, sizeof(got), f) == sizeof(got), "%s: not written", k[i].what);
        printf("%s: levels %u and %u\n", k[i].what, rd__tex_rec(t[0].id)->mipLevels,
               rd__tex_rec(t[1].id)->mipLevels);
    }
    if (f) {
        fclose(f);
    }
    rd_shutdown();
    printf("rd_upload_count_test --grow: %d failure(s)\n", s_fail);
    return s_fail ? 1 : 0;
}

/* --queue: pictures that rewrite six textures of one size, as an area or the
 * title does, on OpenGL with ICO_GL_FAKE_UPLOAD_QUEUE_MS: an upload from the
 * unpack buffer waits for the picture drawn before it, once.  The log says
 * which form was kept (rd_upload_queue_gl).  checks: --queue-checks, the
 * same pictures inside a start-up check, whose uploads are not judged, then 40
 * after it, which are */
static int queue(bool checks)
{
    static uint8_t px[SIDE * SIDE * 4];
    static const uint8_t bg[4] = {16, 24, 32, 0x80};
    const RdTarget scene = rd_target(RD_TARGET_SCENE);
    RdTex t[6];
    for (uint32_t i = 0; i < 6; i++) {
        texels(px, SIDE, i);
        t[i] = rd_create_texture(SIDE, SIDE, px, RD_TEXA_80_80, "queue");
    }
    for (uint32_t f = 1; f <= (checks ? 80u : 40u); f++) {
        if (checks && f <= 40u) {
            rhi_checks_begin();
        } else if (checks && f == 41u) {
            rhi_checks_end();
            fprintf(stderr, "queue: the check is over\n");
        }
        for (uint32_t i = 0; i < 6; i++) {
            texels(px, SIDE, f * 6u + i);
            rd_update_texture(t[i], px);
        }
        rd_begin_frame();
        rd_select_list(0);
        rd_set_target(scene, scene, W, H, RD_TARGET_OFFSET);
        rd_clear_target(scene, bg, 1, 0);
        rd_test_gs(0x30000);
        rd_abe(0);
        for (int i = 0; i < 6; i++) {
            sprite(t[i], TEX1_PLAIN, i);
        }
        rd_end_frame(0);
    }
    rd_shutdown();
    return s_fail ? 1 : 0;
}

int main(int argc, char **argv)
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
    if (argc > 2 && strcmp(argv[1], "--grow") == 0) {
        return grow(argv[2]);
    }
    if (argc > 1 && strcmp(argv[1], "--queue") == 0) {
        return queue(false);
    }
    if (argc > 1 && strcmp(argv[1], "--queue-checks") == 0) {
        return queue(true);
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
    const RdTexRec *before = rd__tex_rec(s_still[STILL - 1].id); /* bound as MXL 3 was written */
    CHECK(before && before->mipLevels == 1, "the texture bound before it: %u levels, 1 wanted",
          before ? before->mipLevels : 0);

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
    storedLevels();
    noMemory();

    rd_shutdown();
    printf("rd_upload_count_test: %d failure(s)\n", s_fail);
    return s_fail ? 1 : 0;
}
