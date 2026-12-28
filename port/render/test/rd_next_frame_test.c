/* rd_next_frame_test: Frame rate Original's next frame beside the picture's
 * walk (rd_thread.h "the next frame", rd.h rd_frame_go).
 *
 * A step as the game's scheduler makes it: the frame before closed
 * (rd_end_frame), the next one opened with its head's temporary target, then
 * rd_frame_go, then the game's own work, then the recording (VU meshes, one
 * of them rewritten in place, world strips, sprites, the reduction).  Every
 * picture's walk is held open on the render thread (rd__thread_test_hook).
 *
 *   rate      walk W ms, the step's own work G ms, G < W: a step takes about
 *             the longer of the two.  Kept back or handed over at the close
 *             (a caller without rd_frame_go), the median step's waits for the
 *             reads are under a quarter of G, and the frame's opening waits
 *             for nothing
 *   pictures  the window's own gate and pace (pace_policy.h
 *             pace_original_ask), W and T of light and heavy ticks: the
 *             pictures and the game's speed a second not under those of the
 *             picture handed over at the close
 *   order     per step, a mesh rewritten and a texture updated (every third
 *             step, before rd_frame_go) while the picture of the frame
 *             before is kept back or walked: DISPLAY of every picture byte
 *             for byte the one of the replay inside the step
 *             (RD_THREAD_OFF), the submit thread's GPU-first and ahead orders
 *             included; again with a skinned mesh, a grid, particles,
 *             a shadow volume, a render-to-texture block and a text item's
 *             quads recorded beside the walk (rd_next_frame_scene.inc), each
 *             shown to be on the picture
 *   kept      a glow source's mesh rewritten in its own tick is judged by its
 *             new shape; rd_reset_scene hands over a picture kept back
 *             first; rd_shutdown leaves no rewrite for the next renderer
 *   waits     the calls and their waits, by flags and not by the clock
 *             (rd_next_frame_waits.inc)
 *   no call   a caller without rd_frame_go: each picture is handed over at
 *             the close, the same bytes
 *
 * Exit 77 without a device or on OpenGL (no renderer's own thread there). */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE 1 /* asan_keep_driver.h */
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "asan_keep_driver.h"
#include "ico_thread.h"
#include "pace_policy.h"
#include "rd_beside.h"
#include "rd_internal.h"
#include "rd_mesh.h"
#include "rd_submit_thread.h"
#include "rd_tex.h"
#include "rd_thread.h"
#include "texpack.h"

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
#define MESHES 6
#define MESH_VERTS 300
#define QPV 3 /* normal_c: XYZ, ST (w = strip flag 1), RGBA */
#define DRAWS 12
#define ORDER_FRAMES 9
#define RATE_FRAMES 14
#define RATE_WARM 4 /* the first steps, whose replays make pipelines */
#define WALK_MS 60.0
#define GAME_MS 45.0

static RdMesh s_mesh[MESHES];
static RdTex s_tex[2];
static float s_qw[1 + MESH_VERTS * QPV][4];
static double s_holdMs;
/* the meshes' size: small in the rate's pictures, whose device's work is then
 * short (a software device's would bound the step in place of the walk) */
static float s_span = 1.0f;

static void spin(double ms)
{
    const double t0 = ico_thread_now_ms();
    while (ico_thread_now_ms() - t0 < ms) {
        /* the time a slow processor would take */
    }
}

static void walkHold(int at)
{
    if (at == RD_READ_WALK) {
        spin(s_holdMs);
    }
}

/* every frame shown (the bytes' runs) */
static int gateAll(int keep, bool busy)
{
    (void)keep;
    (void)busy;
    return RD_GATE_PRESENT;
}

/* the window's gate (window_lines.c window_orig_gate, window_host.c): its
 * rule on the real clock, the pace below.  once: asked once, no wait */
#define VSYNC_NS 16683333ull

static struct {
    PaceOrigAsk ask;
    uint64_t due;
    bool once;
    unsigned asked, shown;
} s_g;

static uint64_t nowNs(void)
{
    return (uint64_t)(ico_thread_now_ms() * 1e6);
}

static int gateWindow(int keep, bool busy)
{
    const uint64_t now = nowNs();
    PaceOrig g;
    if (s_g.once) {
        g = pace_original_gate(keep != 0, busy, now, s_g.due, VSYNC_NS);
    } else {
        g = pace_original_ask(&s_g.ask, keep != 0, busy, now, s_g.due, VSYNC_NS,
                              rd_original_reads_ago_ns(), rd_original_ended_ago_ns(),
                              rd_thread_read_wait_ns());
    }
    if (g == PACE_ORIG_WAIT) {
        spin(0.2);
        return RD_GATE_WAIT;
    }
    s_g.asked++;
    s_g.shown += g == PACE_ORIG_PRESENT;
    return g == PACE_ORIG_PRESENT ? RD_GATE_PRESENT
           : g == PACE_ORIG_LATE  ? RD_GATE_LATE
                                  : RD_GATE_BUSY;
}

static void meshQw(uint32_t seed)
{
    memset(s_qw, 0, sizeof(s_qw));
    const uint32_t tag = MESH_VERTS | 0x8000u; /* NLOOP, EOP */
    memcpy(s_qw[0], &tag, 4);
    for (uint32_t v = 0; v < MESH_VERTS; v++) {
        float *p = s_qw[1 + v * QPV], *st = p + 4, *c = p + 8;
        p[0] = ((float)((v * 37u + seed * 11u) % 400u) - 200.0f) * s_span;
        p[1] = ((float)((v * 53u + seed * 7u) % 300u) - 150.0f) * s_span;
        p[2] = 1000.0f + (float)(v % 17u);
        p[3] = 1.0f;
        st[0] = (float)(v % 8u) / 8.0f;
        st[1] = (float)(v % 5u) / 5.0f;
        st[2] = st[3] = 1.0f;
        c[0] = c[1] = c[2] = c[3] = 128.0f;
    }
}

static void texels(uint8_t *px, uint32_t seed)
{
    for (uint32_t i = 0; i < 64 * 64; i++) {
        px[i * 4 + 0] = (uint8_t)(i * (seed + 1));
        px[i * 4 + 1] = (uint8_t)(i >> 4);
        px[i * 4 + 2] = (uint8_t)(seed * 60);
        px[i * 4 + 3] = (uint8_t)((i & 1) ? 0x80 : 0x40);
    }
}

static void makeSkin(void);

static void makeAssets(void)
{
    static uint8_t px[64 * 64 * 4];
    for (int i = 0; i < MESHES; i++) {
        meshQw((uint32_t)i);
        RdVuBatchDesc b = {0};
        RdVuMeshDesc d;
        memset(&d, 0, sizeof(d));
        d.qw = (const float (*)[4])s_qw;
        d.qwCount = 1 + MESH_VERTS * QPV;
        d.qwPerVertex = QPV;
        d.batches = &b;
        d.batchCount = 1;
        d.debugName = "next frame mesh";
        s_mesh[i] = rd_create_vu_mesh(&d);
    }
    for (uint32_t t = 0; t < 2; t++) {
        texels(px, t);
        s_tex[t] = rd_create_texture(64, 64, px, RD_TEXA_80_80, "next frame texture");
    }
    makeSkin();
}

static RdMesh s_skin;

static void freeAssets(void)
{
    rd_destroy_vu_mesh(s_skin);
    for (int i = 0; i < MESHES; i++) {
        rd_destroy_vu_mesh(s_mesh[i]);
    }
    for (int t = 0; t < 2; t++) {
        rd_destroy_texture(s_tex[t]);
    }
}

static RdScreenVtx vtx(int x, int y, uint32_t z, float s, float t, uint8_t c)
{
    RdScreenVtx v;
    memset(&v, 0, sizeof(v));
    v.x = (2048 - W / 2 + x) * 16;
    v.y = (2048 - H / 2 + y) * 16;
    v.z = z;
    v.s = s;
    v.t = t;
    v.q = 1.0f;
    v.rgba[0] = v.rgba[1] = v.rgba[2] = c;
    v.rgba[3] = 0x80;
    return v;
}

#include "rd_next_frame_scene.inc"

/* the frame's opening: rd_begin_frame and its head's temporary target */
static RdTarget openFrame(void)
{
    static const uint8_t none[4] = {0, 0, 0, 0};
    rd_begin_frame();
    const RdTarget t = rd_temp_target(64, 64, 0, 0);
    (void)rd_target_texture(t, RD_VIEW_RGBA);
    rd_select_list(0);
    rd_set_target(t, (RdTarget){0}, 64, 64, 0);
    rd_clear_target(t, none, 1, 0);
    return t;
}

/* the recording; the meshes' places move with the step, so every picture
   is its own */
static void body(int step, RdTarget temp)
{
    static const uint8_t bg[4] = {16, 24, 32, 0x80};
    const RdTarget scene = rd_target(RD_TARGET_SCENE);

    rd_select_list(0);
    rd_set_target(scene, scene, W, H, RD_TARGET_OFFSET);
    rd_clear_target(scene, bg, 1, 0);
    rd_test_gs(0x50000);
    rd_blend(RD_BLEND_LERP_AS, 0x80, 1);
    rd_sampler_filter(RD_FILTER_LINEAR, RD_FILTER_LINEAR);
    /* one mesh rewritten in place, as a skinned face's packet */
    meshQw((uint32_t)(100 + step));
    CHECK(rd_update_vu_mesh(s_mesh[step % MESHES], (const float (*)[4])s_qw),
          "step %d: the mesh was not rewritten", step);
    for (int i = 0; i < DRAWS; i++) {
        RdVuDraw d;
        memset(&d, 0, sizeof(d));
        d.prog = RD_PROG_PRELIT;
        d.code = 32;
        d.clip = RD_VU_CLIP_REGION;
        d.vu.mem[4][0] = 1.0f;
        d.vu.mem[5][1] = 1.0f;
        d.vu.mem[6][2] = 1.0f;
        d.vu.mem[7][0] = 2048.0f + (float)step;
        d.vu.mem[7][1] = 2048.0f;
        d.vu.mem[7][3] = 1.0f;
        d.batchCount = 1;
        rd_texture(s_tex[i & 1], RD_TEXFN_MODULATE, RD_TCC_RGBA);
        rd_draw_vu_mesh(s_mesh[i % MESHES], &d, RD_KEY(1, (uint32_t)i, 0));
    }
    sceneParts(step, scene);
    rd_select_list(11);
    rd_set_target(scene, scene, W, H, RD_TARGET_OFFSET);
    rd_test_gs(0x30000);
    for (int i = 0; i < 12; i++) {
        const RdScreenVtx s[2] = {
            vtx(10 + i * 40 + step, 300, 0xFFFFFFFFu, 0.0f, 0.0f, 128),
            vtx(40 + i * 40 + step, 316, 0xFFFFFFFFu, 64.0f * 16.0f, 64.0f * 16.0f, 128)};
        /* the last one shows the head's temporary target: all zero */
        rd_texture(i == 11 ? rd_target_texture(temp, RD_VIEW_RGBA) : s_tex[i & 1],
                   RD_TEXFN_MODULATE, RD_TCC_RGBA);
        rd_screen_prims(RD_PRIM_SPRITES, s, 2, RD_SPACE_UI, 1, RD_KEY(3, (uint32_t)i, 0));
    }
    rd_select_list(12);
    RdPostParams pp;
    memset(&pp, 0, sizeof(pp));
    pp.src = scene;
    pp.dst = rd_target(RD_TARGET_DISPLAY);
    pp.rgba[0] = pp.rgba[1] = pp.rgba[2] = pp.rgba[3] = 0x80;
    rd_post(RD_POST_REDUCTION, &pp);
    rd_end_frame(0);
}

/* ------------------------------------------------------------ the order */

#define ORDER_CACHE_ID 0x7002u

/* the texture the pictures draw as s_tex[1], from the texture cache: its
 * next generation from src, and src written over right after the call, as
 * the game's own memory is */
static void orderStore(uint8_t *src, uint32_t gen, const char *name)
{
    RdTexImage im;
    memset(&im, 0, sizeof(im));
    im.w = im.h = 64;
    im.psm = RDTEX_PSMCT32;
    im.pixels = src;
    texels(src, gen);
    s_tex[1] = rdtex_store(ORDER_CACHE_ID, gen, RDTEX_TEXA_REPLAY, &im, NULL, "next frame order");
    CHECK(s_tex[1].id != 0, "%s: generation %u was not stored", name, gen);
    memset(src, 0xEE, 64 * 64 * 4);
}

/* ORDER_FRAMES steps, DISPLAY of each picture into px (cap bytes each) read
   after the next step's changes; pictures held back when go */
static void orderRun(uint8_t *px, size_t cap, bool go, const char *name)
{
    static uint8_t tx[64 * 64 * 4], cached[64 * 64 * 4];
    uint32_t w = 0, h = 0;
    makeAssets();
    rd_destroy_texture(s_tex[1]);
    orderStore(cached, 1, name);
    RdTarget t = openFrame();
    for (int k = 0; k < ORDER_FRAMES; k++) {
        body(k, t);
        t = openFrame();
        if (k % 3 == 2) {
            texels(tx, (uint32_t)(k + 2)); /* the picture closed drew the old texels */
            rd_update_texture(s_tex[0], tx);
        } else if (k % 3 == 1) {
            /* the cache's texture stored again with the picture still kept back */
            orderStore(cached, (uint32_t)(k + 2), name);
        }
        if (go) {
            rd_frame_go();
        }
        meshQw((uint32_t)(200 + k)); /* and the old mesh */
        CHECK(rd_update_vu_mesh(s_mesh[(k + 2) % MESHES], (const float (*)[4])s_qw),
              "%s: step %d: the mesh was not rewritten", name, k);
        (void)rd_thread_drain(); /* a read of a target is the renderer's own */
        CHECK(rd__read_target(rd_target(RD_TARGET_DISPLAY), px + (size_t)k * cap, cap, &w, &h),
              "%s: picture %d: DISPLAY not read", name, k);
    }
    rd_discard_frame();
    (void)rd_thread_drain();
    rdtex_drop(ORDER_CACHE_ID);
    freeAssets();
}

static void order(void)
{
    const size_t cap = (size_t)W * H * 4u;
    uint8_t *ref = calloc(ORDER_FRAMES, cap), *got = calloc(ORDER_FRAMES, cap);
    if (!ref || !got) {
        CHECK(0, "order: memory");
        free(ref);
        free(got);
        return;
    }
    orderRun(ref, cap, true, "inside the step");
    int moved = 0;
    for (int k = 1; k < ORDER_FRAMES; k++) {
        moved += memcmp(ref + (size_t)k * cap, ref + (size_t)(k - 1) * cap, cap) != 0;
    }
    CHECK(moved == ORDER_FRAMES - 1, "order: only %d of %d pictures differ from the one before",
          moved, ORDER_FRAMES - 1);
    s_holdMs = 12.0;
    static const char *const names[] = {"kept back", "without rd_frame_go",
                                        "kept back, the GPU's end first", "kept back, ahead"};
    for (int run = 0; run < 4; run++) {
        const char *name = names[run];
        /* the submit thread's other orders (rd_submit_thread.h) */
        rd__submit_test_gpu_first(run < 2 ? -1 : 2);
        rd__submit_test_ahead(run == 2 ? 0 : -1);
        rd__submit_test_ahead_fresh();
        const uint64_t waits0 = rd__submit_gpu_first_waits();
        RdAheadTally a0, a1;
        rd__submit_ahead_tally(&a0);
        if (!rd_thread_local_start(RD_THREAD_ON)) {
            CHECK(0, "order, %s: the renderer's own thread could not start", name);
            break;
        }
        rd__thread_test_hook(walkHold);
        orderRun(got, cap, run != 1, name);
        rd__thread_test_hook(NULL);
        rd_thread_local_stop();
        rd__submit_ahead_tally(&a1);
        const unsigned long long first = rd__submit_gpu_first_waits() - waits0,
                                 ahead = a1.submits - a0.submits;
        printf("order, %s: %llu waits for the GPU before a present, %llu submits ahead\n", name,
               first, ahead);
        CHECK(run < 2 || (run == 2 ? first : ahead) != 0, "order, %s: the order was not used",
              name);
        for (int k = 0; k < ORDER_FRAMES; k++) {
            size_t diff = 0;
            for (size_t i = 0; i < cap; i++) {
                diff += got[(size_t)k * cap + i] != ref[(size_t)k * cap + i];
            }
            CHECK(diff == 0, "order, %s: picture %d: %zu bytes differ from the replay in the step",
                  name, k, diff);
        }
    }
    rd__submit_test_gpu_first(-1);
    rd__submit_test_ahead(-1);
    free(ref);
    free(got);
}

/* --------------------------------------------- what is kept, elsewhere */

/* the commands list 7 holds after a glow source's marks (rd_glow_source_end):
 * one mesh far off the picture, rewritten over it in the tick of its draw.
 * Its triangles then overlap and it is recorded twice, its depth first */
static uint32_t sourceCommands(bool on)
{
    static const uint8_t bg[4] = {16, 24, 32, 0x80};
    const RdTarget scene = rd_target(RD_TARGET_SCENE);
    if (on && !rd_thread_local_start(RD_THREAD_ON)) {
        CHECK(0, "glow source: the renderer's own thread could not start");
        return 0;
    }
    makeAssets();
    meshQw(1);
    for (int v = 0; v < MESH_VERTS; v++) {
        s_qw[1 + v * QPV][0] += 9000.0f;
    }
    CHECK(rd_update_vu_mesh(s_mesh[0], (const float (*)[4])s_qw), "glow source: not rewritten");
    s_holdMs = 40.0;
    rd__thread_test_hook(on ? walkHold : NULL);
    body(1, openFrame());
    (void)openFrame();
    rd_frame_go();
    meshQw(1);
    CHECK(rd_update_vu_mesh(s_mesh[0], (const float (*)[4])s_qw), "glow source: not rewritten");
    CHECK(rd__mesh_update_kept(s_mesh[0].id) == on, "glow source: the rewrite kept %d, thread %d",
          !on, on);
    rd_select_list(7);
    rd_glow_source_begin();
    rd_set_target(scene, scene, W, H, RD_TARGET_OFFSET);
    rd_test_gs(0x50000);
    rd_blend(RD_BLEND_LERP_AS, 0x80, 1);
    rd_glow_source_ready();
    RdVuDraw d;
    memset(&d, 0, sizeof(d));
    d.prog = RD_PROG_PRELIT;
    d.code = 32;
    d.clip = RD_VU_CLIP_REGION;
    for (int at = 4; at <= 16; at += 12) { /* the program's matrix, and the draw's */
        d.vu.mem[at][0] = 1.0f;
        d.vu.mem[at + 1][1] = 1.0f;
        d.vu.mem[at + 2][2] = 1.0f;
        d.vu.mem[at + 3][0] = d.vu.mem[at + 3][1] = 2048.0f;
        d.vu.mem[at + 3][3] = 1.0f;
    }
    d.batchCount = 1;
    rd_texture(s_tex[0], RD_TEXFN_MODULATE, RD_TCC_RGBA);
    rd_draw_vu_mesh(s_mesh[0], &d, RD_KEY(1, 0u, 0));
    rd_glow_source_close();
    CHECK(rd_glow_source_end(), "glow source: none recorded");
    const uint32_t n = rd__rec_frame()->lists[7].count;
    rd_select_list(0);
    rd_clear_target(scene, bg, 1, 0);
    rd_discard_frame();
    (void)rd_thread_drain();
    rd__thread_test_hook(NULL);
    freeAssets();
    if (on) {
        rd_thread_local_stop();
    }
    return n;
}

/* a picture kept back and another scene size set before the next frame
 * opens: it goes first, walked at the size it was recorded for */
static uint32_t s_walkW;

static void walkWidth(int at)
{
    if (at == RD_READ_WALK) {
        s_walkW = g_rd.gsW; /* the render thread; read after the drain */
    }
}

static void resetScene(void)
{
    if (!rd_thread_local_start(RD_THREAD_ON)) {
        CHECK(0, "scene reset: the renderer's own thread could not start");
        return;
    }
    makeAssets();
    s_holdMs = 0.0;
    body(0, openFrame());
    const RdTarget t = openFrame();
    rd_frame_go();
    body(1, t);
    CHECK(rd__picture_held(), "scene reset: the picture is not kept back");
    (void)rd_thread_drain();
    s_walkW = 0;
    rd__thread_test_hook(walkWidth);
    rd_reset_scene(W + 128, H);
    CHECK(!rd__picture_held(), "scene reset: the picture is still kept back");
    (void)rd_thread_drain();
    CHECK(s_walkW == W, "scene reset: the picture kept back walked at a scene %u wide, not %d",
          s_walkW, W);
    rd__thread_test_hook(NULL);
    rd_reset_scene(W, H);
    freeAssets();
    rd_thread_local_stop();
}

/* the shutdown with a rewrite kept: none of it left for the next renderer */
static void shutDown(void)
{
    if (rd_thread_local_start(RD_THREAD_ON)) {
        makeAssets();
        s_holdMs = 40.0;
        rd__thread_test_hook(walkHold);
        body(0, openFrame());
        (void)openFrame();
        rd_frame_go();
        meshQw(3);
        CHECK(rd_update_vu_mesh(s_mesh[0], (const float (*)[4])s_qw), "shutdown: not rewritten");
        CHECK(rd__beside_held(), "shutdown: the rewrite is not kept");
    }
    rd_shutdown();
    CHECK(!rd__beside_held(), "shutdown: a mesh's rewrite is left for the next renderer");
    rd__thread_test_hook(NULL);
}

/* each part of the second scene is on the picture: without it the same step's
 * DISPLAY differs */
static void partsShow(void)
{
    static const char *const names[] = {"the skinned mesh", "the grid",  "the particles",
                                        "the shadow",       "the block", "the text"};
    const size_t cap = (size_t)W * H * 4u;
    uint8_t *all = calloc(1, cap), *px = calloc(1, cap);
    uint32_t w = 0, h = 0;
    if (!all || !px) {
        CHECK(0, "parts: memory");
        free(all);
        free(px);
        return;
    }
    makeAssets();
    for (int k = -1; k < 6; k++) {
        s_parts = k < 0 ? PART_ALL : PART_ALL & ~(1u << k);
        body(1, openFrame());
        CHECK(rd__read_target(rd_target(RD_TARGET_DISPLAY), k < 0 ? all : px, cap, &w, &h),
              "parts: DISPLAY not read");
        size_t diff = 0;
        for (size_t i = 0; k >= 0 && i < cap; i++) {
            diff += all[i] != px[i];
        }
        if (k >= 0) {
            CHECK(diff > 200, "parts: %s changes %zu bytes of the picture", names[k], diff);
        }
    }
    s_parts = 0;
    freeAssets();
    free(all);
    free(px);
}

#include "rd_next_frame_waits.inc"

/* ------------------------------------------------------------- the rate */

static int byMs(const void *a, const void *b)
{
    const double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y;
}

/* the medians of a step, its frame's opening and its waits for the picture's
 * reads, each picture's walk held */
typedef struct Rate {
    double step, open, reads;
} Rate;

static bool rateRun(bool go, Rate *r)
{
    double step[RATE_FRAMES], open[RATE_FRAMES], reads[RATE_FRAMES];
    if (!rd_thread_local_start(RD_THREAD_ON)) {
        CHECK(0, "rate: the renderer's own thread could not start");
        return false;
    }
    makeAssets();
    s_holdMs = WALK_MS;
    rd__thread_test_hook(walkHold);
    RdTarget t = openFrame();
    body(0, t);
    for (int k = 0; k < RATE_FRAMES; k++) {
        const double t0 = ico_thread_now_ms();
        const uint64_t w0 = rd_thread_read_wait_ns();
        t = openFrame();
        open[k] = ico_thread_now_ms() - t0;
        if (go) {
            rd_frame_go();
        }
        spin(GAME_MS);
        body(k + 1, t);
        step[k] = ico_thread_now_ms() - t0;
        reads[k] = (double)(rd_thread_read_wait_ns() - w0) / 1e6;
    }
    (void)rd_thread_drain();
    rd__thread_test_hook(NULL);
    freeAssets();
    rd_thread_local_stop();
    const int n = RATE_FRAMES - RATE_WARM;
    qsort(step + RATE_WARM, (size_t)n, sizeof(double), byMs);
    qsort(open + RATE_WARM, (size_t)n, sizeof(double), byMs);
    qsort(reads + RATE_WARM, (size_t)n, sizeof(double), byMs);
    *r = (Rate){step[RATE_WARM + n / 2], open[RATE_WARM + n / 2], reads[RATE_WARM + n / 2]};
    printf("rate: %s: walk %.0f ms and more, the step's own work %.0f ms: a step %.1f ms, its "
           "waits for the reads %.1f ms, its frame's opening %.2f ms\n",
           go ? "kept back" : "handed over at the close", WALK_MS, GAME_MS, r->step, r->reads,
           r->open);
    return true;
}

static void rate(void)
{
    Rate c, n;
    s_span = 0.05f;
    if (!rateRun(false, &c) || !rateRun(true, &n)) {
        return;
    }
    /* the step's own work runs beside the walk: most of it is saved (the
       waits, not the step's length: a loaded machine's rest of the picture's
       job, the software device's, is waited for too) */
    CHECK(n.reads < 0.25 * GAME_MS && c.reads < 0.25 * GAME_MS,
          "rate: a step waits %.1f ms for the reads, handed over at the close %.1f: the game waits "
          "for the walk",
          n.reads, c.reads);
    CHECK(n.open < WALK_MS / 4.0 && c.open < WALK_MS / 4.0,
          "rate: the next frame's opening takes %.1f ms, %.1f after a hand-over at the close: it "
          "waits for the walk",
          n.open, c.open);
}

/* The pictures and the game's speed: a walk of W ms and a tick of T ms on the
 * real renderer under the window's gate and pace (two steps a frame, a sleep
 * to each due time), as handed over at the close (no rd_frame_go: the order
 * before it), and kept back with the gate asked once and as the window asks
 * it.  Required: the last gives at least the pictures and the speed of the
 * first, within the clock's noise (5 %; another program's load on the machine
 * falls on one run and not the other, so a cell has three tries: an order
 * that loses pictures loses them in each).  35/3 asked once is printed: the
 * fault this is here for, which pace_rate_test holds on a simulated clock */
enum { FPS_CLOSE, FPS_ONCE, FPS_WINDOW };

#define FPS_FRAMES 60
#define FPS_WARM 12
#define FPS_TRIES 3

typedef struct Fps {
    double game, pictures;
} Fps;

static bool fpsRun(double walk, double tick, int order, Fps *out)
{
    if (!rd_thread_local_start(RD_THREAD_ON)) {
        CHECK(0, "pictures: the renderer's own thread could not start");
        return false;
    }
    memset(&s_g, 0, sizeof(s_g));
    s_g.once = order != FPS_WINDOW;
    makeAssets();
    s_holdMs = walk;
    rd__thread_test_hook(walkHold);
    rd_set_replay_gate(gateWindow);
    s_g.due = nowNs();
    double from = 0.0;
    RdTarget t = openFrame();
    for (int k = 0; k < FPS_FRAMES; k++) {
        if (k == FPS_WARM) {
            s_g.asked = s_g.shown = 0;
            from = ico_thread_now_ms();
        }
        body(k, t); /* ends in the close */
        t = openFrame();
        if (order != FPS_CLOSE) {
            rd_frame_go();
        }
        spin(tick);
        for (int v = 0; v < 2; v++) { /* the pace, a step at a time */
            const uint64_t now = nowNs();
            s_g.due += VSYNC_NS;
            if (now < s_g.due) {
                spin((double)(s_g.due - now) / 1e6);
                pace_original_slept(&s_g.ask, nowNs() - now);
            } else if (now - s_g.due > 100000000ull) {
                s_g.due = now;
            }
        }
    }
    const double s = (ico_thread_now_ms() - from) / 1000.0;
    *out = (Fps){s_g.asked / s, s_g.shown / s};
    rd_discard_frame();
    (void)rd_thread_drain();
    rd_set_replay_gate(gateAll);
    rd__thread_test_hook(NULL);
    freeAssets();
    rd_thread_local_stop();
    return true;
}

static void pictures(void)
{
    static const double cells[][2] = {{35, 3}, {45, 3}, {35, 27}, {10, 27}, {40, 25}, {50, 28}};
    s_span = 0.05f;
    for (size_t i = 0; i < sizeof(cells) / sizeof(cells[0]); i++) {
        const double w = cells[i][0], g = cells[i][1];
        Fps c, n;
        bool ok = false;
        for (int k = 0; k < FPS_TRIES && !ok; k++) {
            if (!fpsRun(w, g, FPS_CLOSE, &c) || !fpsRun(w, g, FPS_WINDOW, &n)) {
                return;
            }
            ok = n.pictures >= 0.95 * c.pictures && n.game >= 0.95 * c.game;
            printf("pictures: walk %.0f ms, tick %.0f ms: game / pictures a second %.1f/%.1f "
                   "(handed over at the close %.1f/%.1f)\n",
                   w, g, n.game, n.pictures, c.game, c.pictures);
        }
        CHECK(ok,
              "walk %.0f tick %.0f: fewer pictures or a slower game than handed over at the "
              "close, %d times",
              w, g, FPS_TRIES);
        if (i == 0 && fpsRun(w, g, FPS_ONCE, &n)) {
            printf("pictures: walk %.0f ms, tick %.0f ms, asked once: %.1f/%.1f\n", w, g, n.game,
                   n.pictures);
        }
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
    rd__set_not_implemented_fatal(true);
    if (!rd_init(W, H, &st, NULL)) {
        printf("no device: skipped\n");
        return 77;
    }
    asan_keep_driver();
    if (rhi_backend_is_gl(rhi_backend())) {
        printf("OpenGL: no renderer's own thread here: skipped\n");
        rd_shutdown();
        return 77;
    }
    rd_set_replay_gate(gateAll);
    order();
    partsShow();
    s_parts = PART_ALL;
    order();
    s_parts = 0;
    {
        const uint32_t ref = sourceCommands(false), got = sourceCommands(true);
        CHECK(ref != 0 && got == ref,
              "glow source: %u commands beside a walk, %u inside the step: the mesh's old shape",
              got, ref);
    }
    resetScene();
    reask();
    evicted(); /* before any other blended picture: its scratch mesh is a new one */
    for (int off = 0; off < 2; off++) {
        waits(true, off != 0);
        waits(false, off != 0);
    }
    rate();
    pictures();
    shutDown();
    if (s_fail) {
        printf("rd_next_frame_test: %d failures\n", s_fail);
        return 1;
    }
    printf("rd_next_frame_test: ok\n");
    return 0;
}
