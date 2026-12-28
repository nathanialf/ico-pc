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
 *   the disc's reductions of a base: the Original preset's levels, the ones
 *     built from the base under Trilinear, and back
 *   levels that find no memory: none, not the ones before
 *   a texture that changes while no draw samples it (hidden, also alone as
 *     --hidden; rd_tex_need.h): its object left out by the draw filter or off
 *     the picture's side, 0 uploads, and no decode where the filter left it
 *     out; drawn again, one upload of the content of then; SCENE after every
 *     picture byte for byte what it is with every change uploaded at once
 *
 *     The same with: ten changes in a row, no walk of the commands or of the
 *     texture table made for them; a state kept, asked for only by the
 *     picture that draws it again; pictures between two ticks, and one
 *     shown again; the scene held while paused; the overlay as the only one
 *     that draws it; a film's picture with an overlay, whose ring has room
 *     for what waited
 *
 * --grow FILE: the pictures as a texture's levels grow from frame to frame
 * (test/rd_upload_grow.cmake).
 *
 * Any backend (its OpenGL twin counts the driver's calls); 77 without a
 * device. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../fmv/rd_video.h"
#include "rd_hold.h"
#include "rd_internal.h"
#include "rd_tex.h"
#include "rd_tex_need.h"
#include "rd_tex_phases.h"
#include "rd_vis.h"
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

/* the disc's reductions of the base (gsReduced): the Original preset's mips,
   the ones built from the base under the Enhanced filter, each change of
   preset one upload */
static void reduced(void)
{
    static uint8_t base[SIDE * SIDE * 4], level[SIDE * SIDE];
    memset(base, 100, sizeof(base));
    memset(level, 90, sizeof(level));
    RdTexImage im[2];
    memset(im, 0, sizeof(im));
    im[0].w = im[0].h = SIDE;
    im[1].w = im[1].h = SIDE / 2;
    im[0].psm = im[1].psm = RDTEX_PSMCT32;
    im[0].pixels = base;
    im[1].pixels = level;
    const RdTex t = rdtex_store_levels(80, 1, RDTEX_TEXA_REPLAY, im, 2, NULL, "reduced");
    rdtex_settle();
    const RdTexRec *r = rd__tex_rec(t.id);
    CHECK(r && r->gsLevels == 2 && r->gsReduced, "reduced: the disc's level kept (%u, %u)",
          r ? r->gsLevels : 0, r ? r->gsReduced : 0);
    const RdTex was = s_mip;
    s_mip = t;
    for (int i = 0; i < 2 && r; i++) {
        settings(RD_PRESET_ORIGINAL, 4.0f / 3.0f);
        (void)uploads(2);
        CHECK(r->mipLevels == 2 && r->mipOwn, "reduced: Original draws the disc's (%u, %u)",
              r->mipLevels, r->mipOwn);
        CHECK(uploads(2) == 0, "reduced: settled in Original");
        RdSettings st;
        memset(&st, 0, sizeof(st));
        st.outputWidth = 640;
        st.outputHeight = 480;
        st.aspect = 4.0f / 3.0f;
        st.preset = RD_PRESET_ENHANCED;
        st.sceneScale = 1.0f;
        st.filterUpgrade = RD_FILTER_UPGRADE_TRILINEAR;
        rd_set_settings(&st);
        (void)uploads(2);
        CHECK(r->mipLevels > 2 && !r->mipOwn, "reduced: Trilinear's built from the base (%u, %u)",
              r->mipLevels, r->mipOwn);
    }
    s_mip = was;
    settings(RD_PRESET_ORIGINAL, 4.0f / 3.0f);
    (void)uploads(2);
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
    rd__tex_set_levels(t, chain, 2, false);
    g_rdLevelsNoMemory = true;
    chain[0] = 2;
    rd__tex_set_levels(t, chain, 2, false);
    g_rdLevelsNoMemory = false;
    const RdTexRec *r = rd__tex_rec(t.id);
    CHECK(r && r->gsLevels == 0 && !r->gsChain, "no memory for new levels: the old ones kept");
    rd_destroy_texture(t);
}

/* ------------------------------------------ changed while not drawn */

enum { DRAWN, FILTERED, AWAY };

typedef struct Step {
    uint8_t object;  /* where the object that wears the texture is */
    uint8_t changes; /* stores before the picture, each another content */
    uint8_t uploads; /* of the texture, wanted */
    uint8_t decodes;
} Step;

static const Step kSteps[] = {
    {DRAWN, 1, 1, 1}, /* made */
    {DRAWN, 1, 1, 1},    {DRAWN, 0, 0, 0},
    {FILTERED, 1, 0, 1}, /* decoded: the picture before drew it */
    {FILTERED, 1, 0, 0}, {FILTERED, 5, 0, 0},
    {FILTERED, 0, 0, 0}, {FILTERED, 1, 0, 0},
    {DRAWN, 1, 1, 1}, /* back with another change */
    {DRAWN, 1, 1, 1},    {FILTERED, 1, 0, 1},
    {FILTERED, 1, 0, 0}, {DRAWN, 0, 1, 1}, /* back without one: the last store's content */
    {DRAWN, 0, 0, 0},    {AWAY, 1, 0, 1},  /* named, and dropped by the visibility test */
    {AWAY, 2, 0, 2},     {AWAY, 0, 0, 0},
    {DRAWN, 0, 1, 0},    {FILTERED, 1, 0, 1},
    {FILTERED, 1, 0, 0}, {AWAY, 0, 0, 1}, /* named again: its alpha is read, no draw */
    {FILTERED, 0, 0, 0}, {DRAWN, 1, 1, 1},
};

#define STEPS (sizeof kSteps / sizeof kSteps[0])

static RdMesh s_quad;
static uint32_t s_wornGen, s_wornSeed;
static const char kWorn, kOther;

static RdMesh texturedQuad(void)
{
    float qw[1 + 4 * 3][4];
    memset(qw, 0, sizeof(qw));
    const uint32_t tag = 0x8000u | 4u; /* NLOOP, EOP */
    memcpy(&qw[0][0], &tag, 4);
    for (int k = 0; k < 4; k++) {
        const float s = (float)(k & 1), t = (float)(k >> 1);
        float *p = qw[1 + k * 3];
        p[0] = 1900.0f + 150.0f * s;
        p[1] = 1900.0f + 150.0f * t;
        p[2] = 1000000.0f;
        p[3] = 1.0f;
        p[4] = s;
        p[5] = t;
        p[6] = 1.0f;                 /* Q */
        p[7] = k == 0 ? 0.0f : 1.0f; /* the strip flag */
        p[8] = p[9] = p[10] = 128.0f;
        p[11] = 128.0f;
    }
    const RdVuBatchDesc bd = {0, 0, 0};
    RdVuMeshDesc md;
    memset(&md, 0, sizeof(md));
    md.qw = (const float (*)[4])qw;
    md.qwCount = 1 + 4 * 3;
    md.qwPerVertex = RD_VU_QW_PRELIT;
    md.batchCount = 1;
    md.batches = &bd;
    md.debugName = "worn";
    return rd_create_vu_mesh(&md);
}

/* the texture's next content through the cache, as a palette scroll's */
static RdTex wear(void)
{
    static uint8_t px[SIDE * SIDE * 4];
    texels(px, SIDE, 1000u + s_wornSeed++);
    RdTexImage im;
    memset(&im, 0, sizeof(im));
    im.w = im.h = SIDE;
    im.psm = RDTEX_PSMCT32;
    im.pixels = px;
    const RdTex t = rdtex_store(90, ++s_wornGen, RDTEX_TEXA_REPLAY, &im, NULL, "worn");
    memset(px, 0xEE, sizeof(px)); /* the game's bytes change behind a decode kept back */
    return t;
}

static uint32_t decodesNow(void)
{
    return rdtex_stats()->decodes + rdtex_stats()->late;
}

/* one picture; its texture uploads */
static uint32_t wornPicture(RdTex t, int object)
{
    static const uint8_t bg[4] = {16, 24, 32, 0x80};
    const RdTarget scene = rd_target(RD_TARGET_SCENE);
    const void *others[1] = {&kOther};
    rd_set_draw_filter(object == FILTERED, others, 1);
    rd_begin_frame();
    rd_select_list(0);
    rd_set_target(scene, scene, W, H, RD_TARGET_OFFSET);
    rd_clear_target(scene, bg, 1, 0);
    rd_z_write(1);
    rd_test_gs(RD_TEST_Z_GEQUAL);
    rd_blend(RD_BLEND_LERP_AS, 0x80, 0);
    rd_abe(0);
    rd_pabe(0);
    rd_fba(0);
    rd_gouraud(1);
    rd_sampler_tex1(TEX1_PLAIN);
    rd_texture(t, RD_TEXFN_MODULATE, RD_TCC_RGBA); /* bound whatever the filter does */
    RdVuDraw d;
    memset(&d, 0, sizeof(d));
    d.prog = RD_PROG_PRELIT;
    d.code = 34;
    d.clip = RD_VU_CLIP_REGION;
    for (int c = 0; c < 4; c++) {
        d.vu.mem[16 + c][c] = 1.0f;
    }
    d.vu.mem[19][0] = object == AWAY ? 1500.0f : 0.0f;
    d.vu.mem[23][3] = 1.0f;
    d.vu.mem[22][2] = 1.0f / 1020000.0f;
    rd_draw_vu_mesh(s_quad, &d, RD_KEY(&kWorn, 0, 0));
    rd_texture(s_still[0], RD_TEXFN_MODULATE, RD_TCC_RGBA);
    rd_test_gs(0x30000);
    sprite(s_still[0], TEX1_PLAIN, 0);
    rd_end_frame(0); /* replayed */
    rd_set_draw_filter(false, NULL, 0);
    rdtex_frame_tick();
    return g_rdPerf.textureUploads;
}

static const uint8_t *sceneNow(void)
{
    static uint8_t px[W * H * 4];
    uint32_t w = 0, h = 0;
    CHECK(rd__read_target(rd_target(RD_TARGET_SCENE), px, sizeof(px), &w, &h) && w == W && h == H,
          "SCENE not read");
    return px;
}

/* the texture gone, and the frames that drew it */
static void unwear(void)
{
    rdtex_drop(90);
    for (int i = 0; i < 3; i++) {
        (void)wornPicture((RdTex){0}, DRAWN);
    }
}

/* content seed of entry id, side x side texels, through the cache */
static RdTex wearAs(uint32_t id, uint32_t side, uint32_t seed)
{
    static uint8_t px[1024 * 1024 * 4];
    texels(px, side, seed);
    RdTexImage im;
    memset(&im, 0, sizeof(im));
    im.w = im.h = side;
    im.psm = RDTEX_PSMCT32;
    im.pixels = px;
    const RdTex t = rdtex_store(id, ++s_wornGen, RDTEX_TEXA_REPLAY, &im, NULL, "worn as");
    return t;
}

static void drop(uint32_t id)
{
    rdtex_drop(id);
    unwear();
}

/* ten pictures with a change each, not drawn: no walk is made for them */
static void standing(void)
{
    rd__tex_need_off(false);
    for (int object = FILTERED; object <= AWAY; object++) {
        RdTex t = wear();
        (void)wornPicture(t, DRAWN);
        (void)wornPicture(wear(), object);
        const uint32_t looks = rd__tex_need_looks(), walks = rd__upload_table_walks();
        uint32_t up = 0;
        for (int i = 0; i < 10; i++) {
            t = wear();
            up += wornPicture(t, object);
        }
        const uint32_t dl = rd__tex_need_looks() - looks;
        const uint32_t dw = rd__upload_table_walks() - walks;
        printf("ten changes %s: %u uploads, %u looks at the commands, %u walks of the table\n",
               object == AWAY ? "out of sight" : "behind the filter", up, dl, dw);
        CHECK(up == 0 && dw == 0, "%u uploads, %u walks of the texture table, none wanted", up, dw);
        CHECK(dl == (object == AWAY ? 10u : 0u), "%u looks at the commands", dl);
        CHECK(wornPicture(t, DRAWN) == 1, "drawn again: not uploaded once");
    }
    unwear();
}

/* the changes the last pictures drew from a state kept */
static unsigned fromKept(void)
{
    char line[768];
    unsigned n = 0;
    if (rd_tex_phases_block(line, sizeof(line)) > 0) {
        const char *c = strstr(line, "changes: ");
        CHECK(c && sscanf(c, "changes: %u", &n) == 1, "the kept states' line: %s", line);
    }
    return n;
}

/* three contents in turn, each kept after its first round */
static void returning(void)
{
    static uint8_t want[3][W * H * 4];
    RdTex t = {0};
    for (uint32_t i = 0; i < 6; i++) {
        t = wearAs(92, SIDE, 2000 + i % 3);
        const uint32_t up = wornPicture(t, DRAWN);
        CHECK(i < 3 || up == 0, "content %u drawn again: %u uploads", i % 3, up);
        memcpy(want[i % 3], sceneNow(), sizeof(want[0]));
    }
    CHECK(memcmp(want[0], want[1], sizeof(want[0])) != 0, "the contents look the same");
    CHECK(fromKept() >= 3, "no content drawn from a state kept");
    for (uint32_t i = 0; i < 3; i++) {
        /* the other texture changes too, back to its own at the third */
        static uint8_t px[SIDE * SIDE * 4];
        texels(px, SIDE, 100 + (i + 1) % 3);
        rd_update_texture(s_still[0], px);
        CHECK(wornPicture(wearAs(92, SIDE, 2000 + i), AWAY) == 1,
              "out of sight: %u uploads, the other texture's wanted", g_rdPerf.textureUploads);
    }
    unsigned n = fromKept();
    CHECK(n == 0, "out of sight: %u states asked for", n);
    t = wearAs(92, SIDE, 2001);
    const uint32_t up = wornPicture(t, DRAWN);
    n = fromKept();
    CHECK(up == 0 && n == 1, "back with a content kept: %u uploads, %u states", up, n);
    CHECK(memcmp(want[1], sceneNow(), sizeof(want[1])) == 0, "back with a content kept: unlike");
    drop(92);
}

/* the picture `part` of the way between the last two ticks */
static uint32_t betweenPicture(float part, bool first)
{
    const RdFrame *f = rd__interp_frame(rd__prev_frame(), rd__last_frame(), part, first, NULL);
    CHECK(f && rd__replay_frame(f, 0, false), "no picture between two ticks");
    return g_rdPerf.textureUploads;
}

static void between(void)
{
    static const uint8_t object[] = {DRAWN, AWAY,  AWAY,     DRAWN,    DRAWN,
                                     AWAY,  DRAWN, FILTERED, FILTERED, DRAWN};

    enum { N = sizeof(object) };

    static uint8_t want[N][W * H * 4];
    for (int pass = 0; pass < 2; pass++) {
        rd__tex_need_off(pass == 0);
        uint32_t bad = 0;
        for (uint32_t i = 0; i < N; i++) {
            const RdTex t = wearAs(93, SIDE, 3000 + i);
            const uint32_t up = wornPicture(t, object[i]);
            CHECK(up == (pass == 0 || object[i] == DRAWN), "tick %u: %u uploads", i, up);
            for (int k = 0; i && k < 2; k++) {
                const uint32_t n = betweenPicture(k ? 0.7f : 0.3f, k == 0);
                /* a picture on the way out may still draw it, once */
                CHECK(n == 0 || (pass && object[i] != DRAWN && object[i - 1] == DRAWN && n == 1),
                      "tick %u, between: %u uploads", i, n);
            }
            if (pass == 0) {
                memcpy(want[i], sceneNow(), sizeof(want[i]));
            } else {
                bad += memcmp(want[i], sceneNow(), sizeof(want[i])) != 0;
            }
        }
        CHECK(bad == 0, "between ticks: %u pictures unlike", bad);
        if (pass) {
            /* two equal ticks: the second picture of the last is shown again,
               whatever waits */
            const RdTex t = wearAs(93, SIDE, 3100);
            (void)wornPicture(t, AWAY);
            (void)wornPicture(t, AWAY);
            const RdFrame *f = NULL;
            uint32_t made = 0;
            for (int k = 0; k < 3; k++) {
                f = rd__interp_frame(rd__prev_frame(), rd__last_frame(), 0.25f * (float)(k + 1),
                                     k == 0, NULL);
                const uint32_t r = g_rd.replayCounter;
                CHECK(f && rd__present_blended(f, k == 0, false), "not presented");
                made += g_rd.replayCounter - r;
            }
            CHECK(g_rd.texDirtyCount == 1 && made < 3,
                  "a still picture with a texture waiting: made %u times of 3", made);
        }
        drop(93);
    }
}

static int s_pausedNow;

static int pausedNow(void)
{
    return s_pausedNow;
}

static void pausedHidden(void)
{
    static uint8_t ref[W * H * 4];
    rd_set_paused_source(pausedNow);
    for (int pass = 0; pass < 2; pass++) {
        rd__tex_need_off(pass == 0);
        s_wornSeed = 0;
        (void)wornPicture(wear(), DRAWN);
        (void)wornPicture(wear(), FILTERED);
        s_pausedNow = 1;
        const RdTex last = wear();
        (void)wornPicture(last, FILTERED);
        uint32_t held = 0, up = 0;
        for (int i = 0; i < 24; i++) {
            up += wornPicture(last, FILTERED); /* the same picture, presented */
            held += rd_hold_replay_kind(g_rd.replayCounter) == RD_HOLD_KIND_HELD;
        }
        printf("paused, %s: %u of 24 pictures from the held scene, %u uploads\n",
               pass ? "a texture waiting" : "every change uploaded", held, up);
        static uint32_t want;
        want = pass ? want : held;
        /* the hold is Vulkan's and OpenGL's (rd_hold.c deviceWhy) */
        const bool holds = rhi_backend() == RHI_BACKEND_VULKAN || rhi_backend_is_gl(rhi_backend());
        CHECK((held != 0) == holds && held >= want && up == 0,
              "paused with a texture waiting: %u held, %u at least; %u up", held, want, up);
        s_pausedNow = 0;
        const RdTex t = wear();
        CHECK(wornPicture(t, DRAWN) == 1, "after the pause: not uploaded once");
        if (pass == 0) {
            memcpy(ref, sceneNow(), sizeof(ref));
        } else {
            CHECK(memcmp(ref, sceneNow(), sizeof(ref)) == 0, "after the pause: unlike");
        }
        unwear();
    }
    rd_set_paused_source(NULL);
}

static RdTex s_popup;

static void popup(const RdOverlayCtx *ctx, void *user)
{
    static const uint8_t grey[4] = {128, 128, 128, 128};
    RdScreenVtx v[2];
    (void)user;
    memset(v, 0, sizeof(v));
    for (int i = 0; i < 2; i++) {
        v[i].x = (int32_t)(ctx->box.x + 20 + i * SIDE) * 16;
        v[i].y = (int32_t)(ctx->box.y + 20 + i * SIDE) * 16;
        v[i].s = v[i].t = (float)(i * SIDE * 16);
        v[i].q = 1.0f;
        memcpy(v[i].rgba, grey, 4);
    }
    rd_overlay_prims(RD_PRIM_SPRITES, v, 2, s_popup, RD_BLEND_LERP_AS);
}

static void overlayOnly(void)
{
    static uint8_t want[4][640 * 480 * 4], got[640 * 480 * 4];
    rd_set_present_overlay(popup, NULL);
    for (int pass = 0; pass < 2; pass++) {
        rd__tex_need_off(pass == 0);
        s_popup = (RdTex){0};
        (void)wornPicture(wearAs(94, SIDE, 4000), DRAWN);
        for (uint32_t i = 0; i < 4; i++) {
            RdTex t = {0};
            for (uint32_t k = 0; k < 3; k++) { /* two decodes at least wait */
                t = wearAs(94, SIDE, 4001 + i * 3 + k);
                (void)wornPicture(t, FILTERED);
            }
            s_popup = t;
            uint32_t w = 0, h = 0;
            const uint32_t up = wornPicture(t, FILTERED);
            CHECK(up == (uint32_t)(pass != 0), "drawn by the overlay alone: %u uploads", up);
            CHECK(rd__read_present(got, sizeof(got), &w, &h) && w == 640 && h == 480, "not read");
            if (pass == 0) {
                memcpy(want[i], got, sizeof(got));
                CHECK(i == 0 || memcmp(want[i], want[i - 1], sizeof(got)) != 0,
                      "the overlay's texture is not seen");
            } else {
                CHECK(memcmp(want[i], got, sizeof(got)) == 0, "the overlay's picture %u unlike", i);
            }
            s_popup = (RdTex){0};
        }
        drop(94);
    }
    rd_set_present_overlay(NULL, NULL);
}

/* uploaded outside a replay (the camera probe's own commands), and changed
 * again: that change is owed to the next picture */
static void elsewhere(void)
{
    RdCamera cam;
    static const float at[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    float out[3][4];
    memset(&cam, 0, sizeof(cam));
    rd__tex_need_off(false);
    RdTex t = wearAs(96, SIDE, 6000);
    (void)wornPicture(t, DRAWN);
    (void)wornPicture(wearAs(96, SIDE, 6001), FILTERED);
    CHECK(!rd__tex_need_uploads_owed(), "behind the filter: owed");
    CHECK(rd__camera_probe(&cam, at, out), "no camera probe");
    const RdTexRec *r = rd__tex_rec(t.id);
    CHECK(r && !r->dirty, "the probe's commands left it");
    t = wearAs(96, SIDE, 6002);
    rdtex_settle();
    CHECK(rd__tex_need_uploads_owed(), "uploaded outside a replay, then changed: nothing owed");
    CHECK(wornPicture(t, DRAWN) == 1, "drawn after it: not uploaded once");
    drop(96);
}

/* a film's picture uploads what waited: its ring has room for it */
static void film(void)
{
    static const uint8_t black[4] = {0, 0, 0, 0x80};

    enum { BIG = 1024 }; /* 4 MB: the least ring's whole size */

    rd__tex_need_off(false);
    RdTex t = wearAs(95, BIG, 5000);
    (void)wornPicture(t, DRAWN);
    t = wearAs(95, BIG, 5001);
    CHECK(wornPicture(t, FILTERED) == 0, "behind the filter: uploaded");
    t = wearAs(95, BIG, 5002); /* its decode kept back */
    CHECK(wornPicture(t, FILTERED) == 0, "behind the filter: uploaded");
    uint32_t i = 0;
    while (i < RHI_FRAMES_IN_FLIGHT &&
           g_rd.ringCap[g_rd.replayCounter % RHI_FRAMES_IN_FLIGHT] > (4u << 20)) {
        (void)wornPicture(t, FILTERED);
        i++;
    }
    CHECK(i < RHI_FRAMES_IN_FLIGHT, "no frame slot with the least ring");
    s_popup = s_still[0];
    rd_set_present_overlay(popup, NULL);
    CHECK(rd_video_clear(black) == 0, "the film's picture was not presented");
    rd_set_present_overlay(NULL, NULL);
    const RdTexRec *r = rd__tex_rec(t.id);
    CHECK(r && !r->dirty && !r->late, "the film's ring had no room for a texture that waited");
    CHECK(r && !r->left, "uploaded, and still said to wait");
    t = wearAs(95, BIG, 5003);
    CHECK(rd__tex_need_uploads_owed(), "changed after the film: nothing owed");
    CHECK(wornPicture(t, DRAWN) == 1, "drawn after the film: not uploaded once");
    drop(95);
}

static void hidden(void)
{
    static uint8_t want[STEPS][W * H * 4];
    char line[512];
    s_quad = texturedQuad();
    settings(RD_PRESET_ORIGINAL, 4.0f / 3.0f);
    (void)wornPicture((RdTex){0}, DRAWN); /* the still texture's first upload */
    /* every change uploaded; when drawn; the same with the decode pool on */
    for (int pass = 0; pass < 3; pass++) {
        rd__tex_need_off(pass == 0);
        rdtex_set_decode_threads(pass == 2 ? 2 : 0);
        s_wornSeed = 0;
        RdTex t = {0};
        uint32_t bad = 0, total = 0, unlike = 0;
        (void)rd_tex_need_block(line, sizeof(line));
        for (uint32_t i = 0; i < STEPS; i++) {
            const Step *s = &kSteps[i];
            const uint32_t dec = decodesNow();
            for (uint32_t k = 0; k < s->changes; k++) {
                t = wear();
            }
            uint32_t states = rd__tex_phases_kept(NULL);
            const uint32_t up = wornPicture(t, s->object);
            const uint32_t n = decodesNow() - dec;
            states = rd__tex_phases_kept(NULL) - states;
            total += up;
            const uint8_t *px = sceneNow();
            if (pass == 0) {
                CHECK(up == (s->changes != 0), "step %u, every change uploaded: %u uploads", i, up);
                memcpy(want[i], px, sizeof(want[i]));
                unlike += i && s->object == DRAWN && s->changes &&
                          memcmp(want[i], want[i - 1], sizeof(want[i])) != 0;
                continue;
            }
            bad += memcmp(want[i], px, sizeof(want[i])) != 0;
            CHECK(up == s->uploads, "step %u: %u uploads, %u wanted", i, up, s->uploads);
            CHECK(n == s->decodes, "step %u: %u decodes, %u wanted", i, n, s->decodes);
            CHECK(up != 0 || states == 0, "step %u: %u states filed without an upload", i, states);
            CHECK(!rd__tex_need_uploads_owed(), "step %u: a picture shown again would wait", i);
            RdVisCounts vis;
            rd__vis_counts(&vis);
            CHECK((vis.skipped != 0) == (s->object == AWAY),
                  "step %u: the visibility test dropped %u draws", i, vis.skipped);
        }
        if (pass == 0) {
            CHECK(unlike == 4, "the changes are not seen: %u pictures of 4 changed", unlike);
        } else {
            CHECK(bad == 0,
                  "changed while not drawn: %u of %u pictures unlike those with every "
                  "change uploaded",
                  bad, (unsigned)STEPS);
            const int len = rd_tex_need_block(line, sizeof(line));
            CHECK(len > 0 && strstr(line, "10 changes left without an upload in the 10 s, 5 of "
                                          "them not decoded either; 0 textures wait") != NULL,
                  "the 10 s line: %s", len > 0 ? line : "none");
            CHECK(rd_tex_need_block(line, sizeof(line)) == 0, "a block without a change: %s", line);
        }
        printf("changed while not drawn, %s: %u uploads\n",
               pass ? "uploaded when drawn" : "every change uploaded", total);
        unwear();
    }

    rdtex_set_decode_threads(0);

    /* the levels asked for while it waits, and its texels read */
    static uint8_t ref[W * H * 4], got[SIDE * SIDE * 4], texel[SIDE * SIDE * 4];
    for (int pass = 0; pass < 2; pass++) {
        rd__tex_need_off(pass == 0);
        s_wornSeed = 0;
        settings(RD_PRESET_ORIGINAL, 4.0f / 3.0f);
        (void)wornPicture(wear(), DRAWN);
        for (int i = 0; i < 3; i++) {
            (void)wornPicture(wear(), FILTERED);
        }
        RdSettings st = g_rd.settings;
        st.preset = RD_PRESET_ENHANCED;
        st.filterUpgrade = RD_FILTER_UPGRADE_ANISOTROPIC;
        rd_set_settings(&st);
        (void)wornPicture(wear(), FILTERED);
        const RdTex t = wear();
        CHECK(rd_texture_texels(t, 0, 0, SIDE, SIDE, got, NULL) == 1, "its texels not read");
        texels(texel, SIDE, 1000u + s_wornSeed - 1u);
        CHECK(memcmp(got, texel, sizeof(got)) == 0, "its texels read: an older content");
        (void)wornPicture(t, FILTERED);
        (void)wornPicture(t, DRAWN);
        const RdTexRec *r = rd__tex_rec(t.id);
        CHECK(r && r->mipLevels == 8 && !r->dirty, "drawn with the filter's chain: %u levels",
              r ? r->mipLevels : 0);
        const uint8_t *px = sceneNow();
        if (pass == 0) {
            memcpy(ref, px, sizeof(ref));
        } else {
            CHECK(memcmp(ref, px, sizeof(ref)) == 0, "the filter changed while it waited");
        }
        /* a decode kept back as the texture goes: freed (the leak check) */
        (void)wornPicture(wear(), FILTERED);
        (void)wornPicture(wear(), FILTERED);
        unwear();
    }

    /* a picture of part of a frame names nothing: no wait begins there */
    settings(RD_PRESET_ORIGINAL, 4.0f / 3.0f);
    RdTex t = wear();
    (void)wornPicture(t, DRAWN);
    static RdFrame part;
    memset(&part, 0, sizeof(part));
    part.keep = 1;
    part.gsW = W;
    part.gsH = H;
    t = wear();
    CHECK(rd__replay_frame(&part, 1, false) && g_rdPerf.textureUploads == 1,
          "part of a frame: %u uploads, 1 wanted", g_rdPerf.textureUploads);
    unwear();
    standing();
    returning();
    between();
    pausedHidden();
    overlayOnly();
    elsewhere();
    film();
    CHECK(rd__tex_need_missed() == 0, "%u draws sampled a texture that waited",
          rd__tex_need_missed());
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

/* a frame of n sprites, each its own draw, the two textures taking turns every
   so many of them; the marks its close made */
static uint32_t marksOf(RdTex a, RdTex b, int n, int every)
{
    static const uint8_t bg[4] = {16, 24, 32, 0x80};
    const RdTarget scene = rd_target(RD_TARGET_SCENE);
    const uint32_t before = rd__tex_need_marks();
    rd_begin_frame();
    rd_select_list(0);
    rd_texture_off(); /* the frame before's is in force still, for the clear too */
    rd_set_target(scene, scene, W, H, RD_TARGET_OFFSET);
    rd_clear_target(scene, bg, 1, 0);
    rd_test_gs(0x30000);
    for (int i = 0; i < n; i++) {
        rd_abe(i & 1); /* a state between them: no two are one draw */
        sprite(i / every % 2 ? b : a, TEX1_PLAIN, i);
    }
    rd_abe(0);
    rd_end_frame(0);
    return rd__tex_need_marks() - before;
}

/* the frame's close marks a texture once for draws in a row with it, each frame
   anew, and every texture the frame draws: one changed in place goes up with
   the next picture whatever its place in a run */
static void marks(void)
{
    static uint8_t px[SIDE * SIDE * 4];
    RdTex t[2];
    for (uint32_t i = 0; i < 2; i++) {
        texels(px, SIDE, 7000 + i);
        t[i] = rd_create_texture(SIDE, SIDE, px, RD_TEXA_80_80, "marks");
    }
    for (int k = 0; k < 2; k++) {
        const uint32_t n = marksOf(t[0], t[1], 24, 24);
        CHECK(n == 1, "24 draws with one texture: %u marks, 1 wanted", n);
    }
    uint32_t n = marksOf(t[0], t[1], 24, 8);
    CHECK(n == 3, "three runs of eight: %u marks, 3 wanted", n);
    n = marksOf(t[0], t[1], 24, 1);
    CHECK(n == 24, "two textures in turn: %u marks, 24 wanted", n);
    for (uint32_t i = 0; i < 2; i++) {
        texels(px, SIDE, 7100 + i);
        rd_update_texture(t[i], px);
        (void)marksOf(t[0], t[1], 24, 23); /* the second in the last draw alone */
        CHECK(g_rdPerf.textureUploads == 1, "texture %u changed: %u uploads, 1 wanted", i,
              g_rdPerf.textureUploads);
    }
    CHECK(rd__tex_need_missed() == 0, "a draw sampled a texture that waited");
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
    if (argc > 1 && strcmp(argv[1], "--hidden") == 0) {
        texels(px, SIDE, 100);
        s_still[0] = rd_create_texture(SIDE, SIDE, px, RD_TEXA_80_80, "upload count");
        hidden();
        marks();
        rd_shutdown();
        printf("rd_upload_count_test --hidden: %d failure(s)\n", s_fail);
        return s_fail ? 1 : 0;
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
    reduced();
    storedLevels();
    noMemory();
    hidden();
    marks();

    rd_shutdown();
    printf("rd_upload_count_test: %d failure(s)\n", s_fail);
    return s_fail ? 1 : 0;
}
