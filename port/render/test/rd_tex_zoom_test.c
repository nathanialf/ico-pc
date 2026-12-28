/* rd_tex_zoom_test: the texture level under the view's zoom (rd_tex_zoom.h),
 * from a wall of its own: MMAG linear, MMIN 3 (nearest inside a level,
 * blended between two), K -148, at distances whose level is between 0.5 and
 * 0.9 at 100 %.
 *
 *   level    the level and the filter it picks: at 100 % between levels 0
 *            and 1 with nearest texels, at 296 % level 0 with MMAG's
 *            smooth one, the same whether the port scaled K or the disc's
 *            own code had
 *   record   rd_sampler_tex1: K scaled at 296 %, every bit kept at 100 %
 *            and where the disc's own code scales it
 *   between  a picture between a tick at 100 % and one at 200 %, for a disc
 *            the port scales and for one that scales itself: K at the zoom
 *            between the two, cur's and an inserted draw's of prev alike
 *            (the draw is there before the half, with its own K), never a
 *            step past either tick's; two ticks at one zoom keep K
 *   own      a texture whose levels are pictures of their own (a dark base
 *            under a bright level, as the mist's): the port leaves its K as
 *            the disc has it at any zoom, whichever of TEX1 and the texture
 *            comes first, and between two ticks, an inserted draw's too;
 *            the disc's own code's K is kept as given; a texture whose
 *            levels are reductions of its base is scaled as the wall is
 *   pending  a texture stored in the tick that first draws it, its decode
 *            with a worker: its K is decided from its levels all the same,
 *            under a zoom and in the tick after one, also where its new
 *            texels were kept undecoded while no draw named it; at 100 % the
 *            close waits for no decode
 *   picture  (a device) the wall enlarged as a 296 % zoom enlarges it: at
 *            the distance's own level runs of one texel's colour with hard
 *            steps between, with the rule no step over the smooth filter's;
 *            under Trilinear and Anisotropic the same bytes with the rule
 *            and without; the texture with levels of its own at 296 % the
 *            bytes of 100 %, bright from its smaller level
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_tex.h"
#include "rd_tex_decode.h"
#include "rd_tex_zoom.h"

static int failures;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

#define WALL_K (-148)

static RdTexZoom s_zoom = {100.0f, 0};

static void zoomNow(const RdCamera *cam, RdTexZoom *out)
{
    (void)cam;
    *out = s_zoom;
}

/* TEX1 with MXL 2, MMAG linear, MMIN 3 */
static uint64_t wallTex1(int k)
{
    return (2ull << 2) | (1ull << 5) | (3ull << 6) | ((uint64_t)(k & 0xFFF) << 32);
}

static double levelAt(uint32_t lod, double w)
{
    return log2(w) + RD_TEX1_K(lod) / 16.0;
}

static void camera(RdCamera *cam, float zoom)
{
    memset(cam, 0, sizeof(*cam));
    cam->view[0] = cam->view[5] = cam->view[10] = cam->view[15] = 1.0f;
    cam->zoom = zoom;
}

/* the TEX1 fields of the n-th RDC_FILTER of list l */
static uint32_t filterOf(const RdFrame *f, int l, uint32_t n)
{
    for (uint32_t i = 0; f && i < f->lists[l].count; i++) {
        const RdCmd *c = &f->lists[l].cmds[i];
        if (c->type == RDC_FILTER && n-- == 0) {
            return c->u[0];
        }
    }
    return 0;
}

/* the TEX1 fields of list l's last RDC_FILTER */
static uint32_t filterK(const RdFrame *f, int l)
{
    uint32_t last = 0;
    for (uint32_t i = 0; f && i < f->lists[l].count; i++) {
        const RdCmd *c = &f->lists[l].cmds[i];
        last = c->type == RDC_FILTER ? c->u[0] : last;
    }
    return last;
}

static const char kObjA, kObjB;

static void quad(int x, RdKey key)
{
    RdScreenVtx v[2];
    memset(v, 0, sizeof(v));
    v[0].x = (2048 - 128 + x) * 16;
    v[0].y = (2048 - 64) * 16;
    v[1].x = v[0].x + 32 * 16;
    v[1].y = v[0].y + 32 * 16;
    v[0].q = v[1].q = 1.0f;
    memset(v[0].rgba, 0x80, 4);
    memset(v[1].rgba, 0x80, 4);
    rd_screen_prims(RD_PRIM_SPRITES, v, 2, RD_SPACE_WORLD, 0, key);
}

/* the textures: a wall without levels, one whose level is a reduction of
   its base, and one whose level is a picture of its own (dark under bright) */
static RdTex s_wall, s_reduced, s_own;
#define OWN_K (-110)

static RdTex makeWall(void)
{
    static uint8_t px[16 * 16 * 4];
    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 16; x++) {
            uint8_t *p = px + (y * 16 + x) * 4;
            p[0] = p[1] = p[2] = (uint8_t)(60 + (x < 8 ? x : 15 - x) * 16);
            p[3] = 0x80;
        }
    }
    return rd_create_texture_src(16, 16, px, RD_TEXSRC_RGBA32, "zoom wall");
}

/* 16 x 16 of grey base with one more level of grey level */
static RdTex makeLevels(uint8_t base, uint8_t level, bool reduced, const char *name)
{
    static uint8_t px[16 * 16 * 4], chain[16 * 16 * 4];
    const size_t n = rd__gs_chain_bytes(16, 16, 2);
    for (size_t i = 0; i < sizeof(px); i++) {
        px[i] = (i & 3) == 3 ? 0x80 : base;
        chain[i] = (i & 3) == 3 ? 0x80 : level;
    }
    const RdTex t = rd_create_texture_src(16, 16, px, RD_TEXSRC_RGBA32, name);
    CHECK(n <= sizeof(chain), "%s: a chain of %u bytes", name, (unsigned)n);
    rd__tex_set_levels(t, chain, 2, reduced);
    const RdTexRec *r = rd__tex_rec(t.id);
    CHECK(r && r->gsLevels == 2 && r->gsReduced == (reduced ? 1 : 0), "%s: its level kept", name);
    return t;
}

static void makeTextures(void)
{
    s_wall = makeWall();
    s_reduced = makeLevels(100, 90, true, "zoom reduced");
    s_own = makeLevels(4, 200, false, "zoom own");
}

static void dropTextures(void)
{
    rd_destroy_texture(s_wall);
    rd_destroy_texture(s_reduced);
    rd_destroy_texture(s_own);
}

/* the second draw of a tick (extra): its texture and the K of its record */
static RdTex s_extraTex;
static int s_extraK = WALL_K;

/* one tick at percent: the wall bound as the disc gives it (K scaled
   already where game is set), a draw of its own; extra: a second one after
   it behind its own binding */
static void tick(float percent, int game, int extra)
{
    static const uint8_t black[4] = {0, 0, 0, 0x80};
    s_zoom.percent = percent;
    s_zoom.gameScales = (uint8_t)game;
    rd_begin_frame();
    RdCamera cam;
    camera(&cam, percent * 5.0f);
    rd_set_camera(&cam);
    rd_select_list(0);
    rd_set_target(rd_target(RD_TARGET_WORK0), (RdTarget){0}, 256, 128, 0);
    rd_clear_target(rd_target(RD_TARGET_WORK0), black, 0, 0);
    rd_sampler_tex1(wallTex1(game ? rd_tex_zoom_k(WALL_K, percent) : WALL_K));
    rd_texture(s_wall, RD_TEXFN_MODULATE, RD_TCC_RGBA);
    quad(0, RD_KEY(&kObjA, 0, 0));
    if (extra) {
        rd_sampler_tex1(wallTex1(game ? rd_tex_zoom_k(s_extraK, percent) : s_extraK));
        rd_texture(s_extraTex.id ? s_extraTex : s_wall, RD_TEXFN_MODULATE, RD_TCC_RGBA);
        quad(64, RD_KEY(&kObjB, 0, 0));
    }
    rd_end_frame(0);
}

/* list 0's RDC_FILTER commands */
static uint32_t filters(const RdFrame *f)
{
    uint32_t n = 0;
    for (uint32_t i = 0; f && i < f->lists[0].count; i++) {
        n += f->lists[0].cmds[i].type == RDC_FILTER;
    }
    return n;
}

static void testLevel(void)
{
    static const double w[4] = {885.0, 930.0, 1040.0, 1093.0};
    CHECK(rd_tex_zoom_k(WALL_K, 296.0f) == -438, "level: K %d at 296 %%, -438",
          rd_tex_zoom_k(WALL_K, 296.0f));
    tick(100.0f, 0, 0);
    const uint32_t euro = filterOf(rd__last_frame(), 0, 0);
    tick(296.0f, 0, 0);
    const uint32_t euroIn = filterOf(rd__last_frame(), 0, 0);
    tick(296.0f, 1, 0);
    const uint32_t naIn = filterOf(rd__last_frame(), 0, 0);
    CHECK(euroIn == naIn, "level: the two discs' TEX1 at 296 %% (%08x, %08x)", euroIn, naIn);
    for (int i = 0; i < 4; i++) {
        const double at = levelAt(euro, w[i]), in = levelAt(euroIn, w[i]);
        CHECK(at > 0.5 && at < 0.9 && RD_TEX1_MMIN(euro) == 3,
              "level: %.3f at 100 %%, distance %.0f: between levels 0 and 1, nearest", at, w[i]);
        CHECK(in <= 0.0, "level: %.3f at 296 %%, distance %.0f: level 0, MMAG's filter", in, w[i]);
    }
}

static void testRecord(void)
{
    const uint64_t t = wallTex1(WALL_K);
    tick(100.0f, 0, 0);
    CHECK(filterOf(rd__last_frame(), 0, 0) == rd_tex1_lod(t), "record: 100 %% keeps every bit");
    tick(296.0f, 0, 0);
    CHECK(filterOf(rd__last_frame(), 0, 0) == rd_tex1_with_k(rd_tex1_lod(t), -438),
          "record: K alone scaled at 296 %% (K %d)", RD_TEX1_K(filterOf(rd__last_frame(), 0, 0)));
    s_zoom.gameScales = 1;
    tick(296.0f, 1, 0);
    CHECK(filterOf(rd__last_frame(), 0, 0) == rd_tex1_with_k(rd_tex1_lod(t), -438),
          "record: the disc's own scaling kept, not scaled again (K %d)",
          RD_TEX1_K(filterOf(rd__last_frame(), 0, 0)));
}

/* between a tick with the second draw and one without it, alpha of the way:
   cur's K, and the second draw put in before the half at prev's state (its
   own filter, the draw, cur's filter again), its K wantB within tol */
static void betweenChecks(const char *what, float from, float to, int game, double wantB,
                          double tol)
{
    static const float a[5] = {0.1f, 0.25f, 0.5f, 0.75f, 0.999f};
    tick(from, game, 1);
    tick(to, game, 0);
    for (int i = 0; i < 5; i++) {
        const RdFrame *f = rd__interp_frame(rd__prev_frame(), rd__last_frame(), a[i], i == 0, NULL);
        const double z = (from + (to - from) * (double)a[i]) / 100.0, want = WALL_K * z;
        const int k = RD_TEX1_K(filterOf(f, 0, 0));
        CHECK(fabs(k - want) <= 1.0, "%s: alpha %.3f, %.0f to %.0f %%: K %d, %.1f", what,
              (double)a[i], (double)from, (double)to, k, want);
        CHECK(k <= WALL_K && k >= 2 * WALL_K, "%s: K %d within the ticks'", what, k);
        if (a[i] < 0.5f) {
            const double b = wantB != 0.0 ? wantB : s_extraK * z;
            const int kb = RD_TEX1_K(filterOf(f, 0, 1));
            CHECK(filters(f) == 3, "%s: alpha %.3f: the draw of prev alone is put in (%u filters)",
                  what, (double)a[i], filters(f));
            CHECK(fabs(kb - b) <= tol, "%s: alpha %.3f: the inserted draw's K %d, %.1f", what,
                  (double)a[i], kb, b);
            CHECK(RD_TEX1_K(filterOf(f, 0, 2)) == k, "%s: cur's K again after it (%d, %d)", what,
                  RD_TEX1_K(filterOf(f, 0, 2)), k);
        } else {
            CHECK(filters(f) == 1, "%s: alpha %.3f: prev's draw gone (%u filters)", what,
                  (double)a[i], filters(f));
        }
    }
}

static void testBetween(void)
{
    s_extraTex = s_wall;
    s_extraK = WALL_K - 24;
    for (int game = 0; game < 2; game++) {
        for (int out = 0; out < 2; out++) { /* zooming in, zooming out */
            betweenChecks("between", out ? 200.0f : 100.0f, out ? 100.0f : 200.0f, game, 0.0, 1.0);
        }
        tick(296.0f, game, 0);
        const uint32_t still = filterOf(rd__last_frame(), 0, 0);
        tick(296.0f, game, 0);
        const RdFrame *f = rd__interp_frame(rd__prev_frame(), rd__last_frame(), 0.5f, 1, NULL);
        CHECK(filterOf(f, 0, 0) == still && RD_TEX1_K(still) == -438,
              "between: one zoom, K kept (%d)", RD_TEX1_K(filterOf(f, 0, 0)));
    }
    s_extraK = WALL_K;
}

/* a frame at percent of one draw of tex, TEX1 (K k) before the texture or
   after it: the fields the draw is recorded with */
static uint32_t boundAt(float percent, int game, RdTex tex, int k, int texFirst)
{
    s_zoom.percent = percent;
    s_zoom.gameScales = (uint8_t)game;
    rd_begin_frame();
    RdCamera cam;
    camera(&cam, percent * 5.0f);
    rd_set_camera(&cam);
    rd_select_list(0);
    rd_set_target(rd_target(RD_TARGET_WORK0), (RdTarget){0}, 256, 128, 0);
    /* the wall before it, drawn */
    rd_sampler_tex1(wallTex1(game ? rd_tex_zoom_k(WALL_K, percent) : WALL_K));
    rd_texture(s_wall, RD_TEXFN_MODULATE, RD_TCC_RGBA);
    quad(0, RD_KEY(&kObjA, 0, 0));
    if (texFirst) {
        rd_texture(tex, RD_TEXFN_MODULATE, RD_TCC_RGBA);
        rd_sampler_tex1(wallTex1(k));
    } else {
        rd_sampler_tex1(wallTex1(k));
        rd_texture(tex, RD_TEXFN_MODULATE, RD_TCC_RGBA);
    }
    quad(64, RD_KEY(&kObjB, 0, 0));
    rd_end_frame(0);
    CHECK(RD_TEX1_K(filterOf(rd__last_frame(), 0, 0)) == rd_tex_zoom_k(WALL_K, percent),
          "own: the wall drawn before keeps the zoom's K (%d at %.0f %%)",
          RD_TEX1_K(filterOf(rd__last_frame(), 0, 0)), (double)percent);
    return filterOf(rd__last_frame(), 0, 1);
}

static void testOwn(void)
{
    static const float zooms[4] = {100.0f, 112.0f, 150.0f, 296.0f};
    const uint32_t disc = rd_tex1_lod(wallTex1(OWN_K));
    for (int i = 0; i < 4; i++) {
        for (int first = 0; first < 2; first++) {
            const uint32_t own = boundAt(zooms[i], 0, s_own, OWN_K, first);
            CHECK(own == disc, "own: at %.0f %% (texture %s): K %d, the disc's %d; %08x, %08x",
                  (double)zooms[i], first ? "first" : "after TEX1", RD_TEX1_K(own), OWN_K, own,
                  disc);
            const uint32_t red = boundAt(zooms[i], 0, s_reduced, OWN_K, first);
            CHECK(red == rd_tex1_with_k(disc, rd_tex_zoom_k(OWN_K, zooms[i])),
                  "own: reductions of the base at %.0f %% (texture %s): K %d, %d", (double)zooms[i],
                  first ? "first" : "after TEX1", RD_TEX1_K(red), rd_tex_zoom_k(OWN_K, zooms[i]));
        }
    }
    /* the disc's own code scales every texture's K: kept as it gives it */
    const uint32_t given = boundAt(296.0f, 1, s_own, rd_tex_zoom_k(OWN_K, 296.0f), 0);
    CHECK(RD_TEX1_K(given) == rd_tex_zoom_k(OWN_K, 296.0f), "own: the disc's own K kept (%d)",
          RD_TEX1_K(given));
    /* between two ticks: the disc's K in every picture, the inserted draw's
       too; a disc that scales it itself has it follow the zoom there */
    s_extraTex = s_own;
    s_extraK = OWN_K;
    betweenChecks("own between", 100.0f, 200.0f, 0, OWN_K, 0.0);
    betweenChecks("own between", 200.0f, 100.0f, 0, OWN_K, 0.0);
    betweenChecks("own between, the disc's code", 100.0f, 200.0f, 1, 0.0, 1.0);
    /* cur's own draw of it while the zoom eases */
    tick(100.0f, 0, 1);
    tick(200.0f, 0, 1);
    const RdFrame *f = rd__interp_frame(rd__prev_frame(), rd__last_frame(), 0.5f, 1, NULL);
    CHECK(filterOf(f, 0, 1) == disc && RD_TEX1_K(filterOf(f, 0, 0)) == WALL_K * 3 / 2,
          "own between: cur's draw at the disc's K beside the wall's at the zoom's (%d, %d)",
          RD_TEX1_K(filterOf(f, 0, 1)), RD_TEX1_K(filterOf(f, 0, 0)));
    tick(200.0f, 0, 1);
    tick(100.0f, 0, 1);
    f = rd__interp_frame(rd__prev_frame(), rd__last_frame(), 0.5f, 1, NULL);
    CHECK(filterOf(f, 0, 1) == disc && RD_TEX1_K(filterOf(f, 0, 0)) == WALL_K * 3 / 2,
          "own between, zooming out: the disc's K beside the wall's at the zoom's (%d, %d)",
          RD_TEX1_K(filterOf(f, 0, 1)), RD_TEX1_K(filterOf(f, 0, 0)));
    s_extraTex = s_wall;
    s_extraK = WALL_K;
}

/* a texture of the game's cache, 16 x 16 of grey base over 8 x 8 of level */
static RdTex storeLevels(uint32_t id, uint32_t gen, uint8_t base, uint8_t level)
{
    static uint8_t px[2][16 * 16 * 4];
    RdTexImage im[2];
    memset(im, 0, sizeof(im));
    for (int l = 0; l < 2; l++) {
        for (size_t i = 0; i < sizeof(px[l]); i++) {
            px[l][i] = (i & 3) == 3 ? 0x80 : l ? level : base;
        }
        im[l].w = im[l].h = 16u >> l;
        im[l].psm = RDTEX_PSMCT32;
        im[l].pixels = px[l];
    }
    return rdtex_store_levels(id, gen, RDTEX_TEXA_REPLAY, im, 2, NULL, "zoom stored");
}

static void testPending(void)
{
    static const float zooms[2] = {112.0f, 296.0f};
    const uint32_t disc = rd_tex1_lod(wallTex1(OWN_K));
    uint32_t id = 0x7100;
    rdtex_set_decode_threads(1);
    for (int i = 0; i < 2; i++) {
        for (int first = 0; first < 2; first++) {
            RdTex t = storeLevels(++id, 1, 4, 200);
            CHECK(t.id && rdtex__decode_pending() == 1 && rd__tex_rec(t.id)->gsLevels == 0,
                  "pending: its decode with the pool (%u)", rdtex__decode_pending());
            const uint32_t own = boundAt(zooms[i], 0, t, OWN_K, first);
            CHECK(own == disc, "pending: levels of its own at %.0f %%: K %d, the disc's %d",
                  (double)zooms[i], RD_TEX1_K(own), OWN_K);
            t = storeLevels(++id, 1, 100, 90);
            const uint32_t red = boundAt(zooms[i], 0, t, OWN_K, first);
            CHECK(red == rd_tex1_with_k(disc, rd_tex_zoom_k(OWN_K, zooms[i])),
                  "pending: reductions at %.0f %%: K %d, %d", (double)zooms[i], RD_TEX1_K(red),
                  rd_tex_zoom_k(OWN_K, zooms[i]));
        }
    }
    /* first drawn in the tick a zoom is over: the pictures on the way to it */
    s_extraTex = s_own;
    s_extraK = OWN_K;
    tick(200.0f, 0, 1);
    s_extraTex = storeLevels(++id, 1, 4, 200);
    tick(100.0f, 0, 1);
    const RdFrame *f = rd__interp_frame(rd__prev_frame(), rd__last_frame(), 0.75f, 1, NULL);
    CHECK(filterOf(f, 0, 1) == disc, "pending: on the way back to 100 %%: K %d, the disc's %d",
          RD_TEX1_K(filterOf(f, 0, 1)), OWN_K);
    s_extraTex = s_wall;
    s_extraK = WALL_K;
    /* new texels kept undecoded: the levels are those of the store before */
    RdTex t = storeLevels(++id, 1, 100, 90);
    rdtex_settle();
    RdTexRec *r = rd__tex_rec(t.id);
    CHECK(r && r->gsLevels == 2 && r->gsReduced, "pending: stored as reductions");
    if (r) {
        r->unnamed = 1;
        t = storeLevels(id, 2, 4, 200);
        CHECK(rd__tex_rec(t.id) == r && r->late && r->gsReduced,
              "pending: the new store kept back");
        const uint32_t own = boundAt(296.0f, 0, t, OWN_K, 0);
        CHECK(own == disc && !r->late, "pending: kept back, then drawn: K %d, the disc's %d",
              RD_TEX1_K(own), OWN_K);
    }
    /* no zoom, nor in the tick before: nothing waited for */
    tick(100.0f, 0, 0);
    s_zoom.percent = 100.0f;
    rd_begin_frame();
    RdCamera cam;
    camera(&cam, 500.0f);
    rd_set_camera(&cam);
    rd_sampler_tex1(wallTex1(OWN_K));
    rd_texture(storeLevels(++id, 1, 4, 200), RD_TEXFN_MODULATE, RD_TCC_RGBA);
    rd__tex_zoom_close(rd__rec_frame());
    CHECK(rdtex__decode_pending() == 1, "pending: the close at 100 %% waited for a decode (%u)",
          rdtex__decode_pending());
    rd_end_frame(0);
    rdtex_set_decode_threads(0);
}

/* ---------------------------------------------------------------- picture */

/* the wall, 16 texels across enlarged 12 times, at a level of 0.7 without
   the zoom: a grey ramp of steps of 8, up and down */
static uint8_t s_img[512 * 512 * 4];
static uint32_t s_w, s_h;

static bool wallPicture(RdTex tex, float percent)
{
    static const uint8_t black[4] = {0, 0, 0, 0}, white[4] = {0x80, 0x80, 0x80, 0x80};
    const float q = 1.0f / 990.0f;
    s_zoom.percent = percent;
    s_zoom.gameScales = 0;
    rd_begin_frame();
    RdCamera cam;
    camera(&cam, 500.0f);
    rd_set_camera(&cam);
    rd_select_list(11);
    rd_clear_target(rd_target(RD_TARGET_WORK1), black, 0, 0);
    rd_set_target(rd_target(RD_TARGET_WORK1), (RdTarget){0}, 256, 256, 0);
    rd_test_gs(RD_TEST_Z_ALWAYS);
    rd_z_write(0);
    rd_abe(0);
    rd_pabe(0);
    rd_fba(0);
    rd_sampler(RD_FILTER_LINEAR, RD_FILTER_LINEAR, RD_WRAP_REPEAT, RD_WRAP_REPEAT);
    rd_sampler_tex1(wallTex1(WALL_K));
    rd_texture(tex, RD_TEXFN_MODULATE, RD_TCC_RGBA);
    RdScreenVtx v[4];
    memset(v, 0, sizeof(v));
    for (int i = 0; i < 4; i++) {
        v[i].x = (2048 - 128 + (i & 2 ? 192 : 0)) * 16;
        v[i].y = (2048 - 128 + (i & 1 ? 32 : 0)) * 16;
        v[i].s = (i & 2 ? 1.0f : 0.0f) * q;
        v[i].t = 0.5f * q;
        v[i].q = q;
        memcpy(v[i].rgba, white, 4);
    }
    rd_screen_prims(RD_PRIM_TRIANGLE_STRIP, v, 4, RD_SPACE_WORLD, 0, 0);
    rd_end_frame(0);
    return rd__read_target(rd_target(RD_TARGET_WORK1), s_img, sizeof(s_img), &s_w, &s_h);
}

/* the largest step between two pixels of the wall's row, and how many
   pixels are the colour of the one before */
static int rowSteps(int *flat)
{
    int most = 0;
    *flat = 0;
    const uint32_t sx = s_w / 256u ? s_w / 256u : 1u;
    for (uint32_t x = 1; x < 192u * sx; x++) {
        const uint8_t *p = s_img + ((size_t)16u * sx * s_w + x) * 4;
        const int d = abs((int)p[0] - (int)p[-4]);
        most = d > most ? d : most;
        *flat += d == 0;
    }
    return most;
}

static void testPicture(void)
{
    static uint8_t ref[sizeof(s_img)];
    int flat = 0;
    CHECK(wallPicture(s_wall, 100.0f), "picture: read");
    const int hard = rowSteps(&flat);
    CHECK(hard >= 8 && flat > 150, "picture: at its distance's level steps of %d, %d flat pixels",
          hard, flat);
    CHECK(wallPicture(s_wall, 296.0f), "picture: read");
    const int smooth = rowSteps(&flat);
    CHECK(smooth <= 2, "picture: with the zoom's level the largest step is %d (%d flat pixels)",
          smooth, flat);
    /* levels of its own: between the dark base (4) and the bright level
       (200) at its distance, and the same bytes under the zoom */
    CHECK(wallPicture(s_own, 100.0f), "picture: read");
    const size_t n = (size_t)s_w * s_h * 4;
    const uint32_t sx = s_w / 256u ? s_w / 256u : 1u;
    const int at = s_img[((size_t)16u * sx * s_w + 96u * sx) * 4];
    memcpy(ref, s_img, n);
    CHECK(at > 100, "picture: levels of its own at 100 %%: %d, bright from the smaller level", at);
    CHECK(wallPicture(s_own, 296.0f), "picture: read");
    CHECK(memcmp(ref, s_img, n) == 0,
          "picture: levels of its own at 296 %%: %d where 100 %% has %d (the same bytes wanted)",
          s_img[((size_t)16u * sx * s_w + 96u * sx) * 4], at);
}

/* Trilinear and Anisotropic: the port's own sampling, no TEX1 level */
static void testFilters(int filter, const char *name)
{
    static uint8_t ref[sizeof(s_img)];
    RdSettings s;
    memset(&s, 0, sizeof(s));
    s.preset = RD_PRESET_ENHANCED;
    s.outputWidth = 640;
    s.outputHeight = 480;
    s.aspect = 4.0f / 3.0f;
    s.filterUpgrade = (uint8_t)filter;
    if (!rd_init(512, 512, &s, NULL)) {
        CHECK(0, "%s: no device", name);
        return;
    }
    RdTex t = makeWall(); /* the zoom hook stays from main's */
    CHECK(wallPicture(t, 100.0f), "%s: read", name);
    const size_t n = (size_t)s_w * s_h * 4;
    memcpy(ref, s_img, n);
    CHECK(wallPicture(t, 296.0f), "%s: read", name);
    CHECK(RD_TEX1_K(filterK(rd__last_frame(), 11)) == WALL_K, "%s: K as the disc has it", name);
    CHECK(memcmp(ref, s_img, n) == 0, "%s: the zoom changes no byte", name);
    rd_destroy_texture(t);
    rd_shutdown();
}

int main(void)
{
    RdSettings s;
    memset(&s, 0, sizeof(s));
    s.preset = RD_PRESET_ORIGINAL;
    s.outputWidth = 640;
    s.outputHeight = 480;
    s.aspect = 4.0f / 3.0f;
    const bool device = rd_init(512, 512, &s, NULL);
    if (!device && !rd__init_record_only(512, 512)) {
        printf("rd_tex_zoom_test: no context\n");
        return 1;
    }
    rd_set_tex_zoom_fn(zoomNow);
    makeTextures();
    testLevel();
    testRecord();
    testBetween();
    testOwn();
    testPending();
    if (device) {
        testPicture();
        dropTextures();
        rd_shutdown();
        rdtex_reset(); /* its textures went with the renderer */
        testFilters(1, "Trilinear");
        testFilters(2, "Anisotropic");
    }
    printf("rd_tex_zoom_test: %d failures%s\n", failures,
           device ? "" : "; SKIP the pictures: no usable device");
    return failures ? 1 : device ? 0 : 77;
}
