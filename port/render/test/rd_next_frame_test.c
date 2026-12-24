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
 *             the longer of the two.  Handed over at the close (a caller
 *             without rd_frame_go), the next rd_begin_frame waits for the
 *             whole walk and a step takes G + W.  The median step is at least
 *             0.6 G shorter, and the frame's opening waits for nothing
 *   order     per step, a mesh rewritten and a texture updated (every third
 *             step, before rd_frame_go) while the picture of the frame
 *             before is kept back or walked: DISPLAY of every picture byte
 *             for byte the one of the replay inside the step
 *             (RD_THREAD_OFF)
 *   no call   a caller without rd_frame_go: each picture is handed over at
 *             the close, the same bytes
 *
 * Exit 77 without a device or on OpenGL (no renderer's own thread there). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ico_thread.h"
#include "rd_internal.h"
#include "rd_mesh.h"
#include "rd_thread.h"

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

static int gateAll(int keep, bool busy)
{
    (void)keep;
    (void)busy;
    return RD_GATE_PRESENT;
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
}

static void freeAssets(void)
{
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

/* ORDER_FRAMES steps, DISPLAY of each picture into px (cap bytes each) read
   after the next step's changes; pictures held back when go */
static void orderRun(uint8_t *px, size_t cap, bool go, const char *name)
{
    static uint8_t tx[64 * 64 * 4];
    uint32_t w = 0, h = 0;
    makeAssets();
    RdTarget t = openFrame();
    for (int k = 0; k < ORDER_FRAMES; k++) {
        body(k, t);
        t = openFrame();
        if (k % 3 == 2) {
            texels(tx, (uint32_t)(k + 2)); /* the picture closed drew the old texels */
            rd_update_texture(s_tex[0], tx);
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
    for (int run = 0; run < 2; run++) {
        const char *name = run == 0 ? "kept back" : "without rd_frame_go";
        if (!rd_thread_local_start(RD_THREAD_ON)) {
            CHECK(0, "order, %s: the renderer's own thread could not start", name);
            break;
        }
        rd__thread_test_hook(walkHold);
        orderRun(got, cap, run == 0, name);
        rd__thread_test_hook(NULL);
        rd_thread_local_stop();
        for (int k = 0; k < ORDER_FRAMES; k++) {
            size_t diff = 0;
            for (size_t i = 0; i < cap; i++) {
                diff += got[(size_t)k * cap + i] != ref[(size_t)k * cap + i];
            }
            CHECK(diff == 0, "order, %s: picture %d: %zu bytes differ from the replay in the step",
                  name, k, diff);
        }
    }
    free(ref);
    free(got);
}

/* ------------------------------------------------------------- the rate */

static int byMs(const void *a, const void *b)
{
    const double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y;
}

/* the median step and the median opening, each picture's walk held */
static bool rateRun(bool go, double *ms, double *op)
{
    double step[RATE_FRAMES], open[RATE_FRAMES];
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
        t = openFrame();
        open[k] = ico_thread_now_ms() - t0;
        if (go) {
            rd_frame_go();
        }
        spin(GAME_MS);
        body(k + 1, t);
        step[k] = ico_thread_now_ms() - t0;
    }
    (void)rd_thread_drain();
    rd__thread_test_hook(NULL);
    freeAssets();
    rd_thread_local_stop();
    const int n = RATE_FRAMES - RATE_WARM;
    qsort(step + RATE_WARM, (size_t)n, sizeof(double), byMs);
    qsort(open + RATE_WARM, (size_t)n, sizeof(double), byMs);
    *ms = step[RATE_WARM + n / 2];
    *op = open[RATE_WARM + n / 2];
    printf("rate: %s: walk %.0f ms and more, the step's own work %.0f ms: a step %.1f ms (%.1f a "
           "second), its frame's opening %.2f ms\n",
           go ? "kept back" : "handed over at the close", WALK_MS, GAME_MS, *ms, 1000.0 / *ms, *op);
    return true;
}

static void rate(void)
{
    double ms = 0.0, op = 0.0, msClose = 0.0, opClose = 0.0;
    s_span = 0.05f;
    if (!rateRun(false, &msClose, &opClose) || !rateRun(true, &ms, &op)) {
        return;
    }
    /* the step's own work runs beside the walk: most of it is saved */
    CHECK(ms < msClose - 0.6 * GAME_MS,
          "rate: a step takes %.1f ms, handed over at the close %.1f: the game waits for the walk",
          ms, msClose);
    CHECK(op < WALK_MS / 4.0, "rate: the next frame's opening takes %.1f ms: it waits for the walk",
          op);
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
    if (rhi_backend_is_gl(rhi_backend())) {
        printf("OpenGL: no renderer's own thread here: skipped\n");
        rd_shutdown();
        return 77;
    }
    rd_set_replay_gate(gateAll);
    order();
    rate();
    rd_shutdown();
    if (s_fail) {
        printf("rd_next_frame_test: %d failures\n", s_fail);
        return 1;
    }
    printf("rd_next_frame_test: ok\n");
    return 0;
}
