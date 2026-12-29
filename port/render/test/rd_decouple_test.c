/* rd_decouple_test: the game thread beside a picture's reads at 60 and
 * Uncapped (rd_thread.h "the hand-over", rd_beside.h), by flags and not by
 * the clock: each picture handed over is held at its interpolation, the
 * first thing it reads, until the game's next step is made whole.
 *
 *   pictures  while a picture is held: a mesh rewritten twice, a texture
 *             updated whole and in part, one freed and its slot asked for, a
 *             texture and a mesh made and drawn, a cache texture stored
 *             again, the next frame opened, recorded with a temporary target
 *             of a new size and one of a size a step before had, and closed.
 *             The step is not ordered before the picture's reads (letGo), so
 *             the thread sanitizer sees any record both touch.  Not one read
 *             wait, the picture's reads still open at the end, and DISPLAY of
 *             every picture byte for byte the one made inside the step
 *             (RD_THREAD_OFF)
 *   left out  a host whose idle wait ends before the picture does: the
 *             presents of the next frames are left out and none queued, the
 *             frames recorded with no read wait, and the next picture is the
 *             one of the newest frames, as inside the step
 *   bound     the frames and the changes kept are given back: after the
 *             last hand-over nothing is kept, and no texture, mesh or target
 *             of the run is left live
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
#include "rd_beside.h"
#include "rd_internal.h"
#include "rd_mesh.h"
#include "rd_tex.h"
#include "rd_submit.h"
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
#define VERTS 60
#define QPV 3 /* normal_c: XYZ, ST (w = strip flag 1), RGBA */
#define FRAMES 8
#define CACHE_ID 0x7100u
#define HOLD_LIMIT_MS 20000.0 /* a broken order fails, it does not hang */

static float s_qw[1 + VERTS * QPV][4];
static RdMesh s_mesh[2], s_made;
/* the first steps' own meshes, not freed by the step after (step): freed at
 * the run's end */
#define LEFT_MESHES 3
static RdMesh s_left[LEFT_MESHES];
static RdTex s_tex, s_old, s_fresh;

/* ------------------------------------------------------------- the hold */

static int s_hold, s_held, s_go; /* atomic */

static bool untilSet(int *flag)
{
    const double t0 = ico_thread_now_ms();
    while (!__atomic_load_n(flag, __ATOMIC_ACQUIRE)) {
        if (ico_thread_now_ms() - t0 > HOLD_LIMIT_MS) {
            return false;
        }
    }
    return true;
}

static void holdInterp(int at)
{
    if (at == RD_READ_INTERP && __atomic_load_n(&s_hold, __ATOMIC_ACQUIRE)) {
        __atomic_store_n(&s_held, 1, __ATOMIC_RELEASE);
        (void)untilSet(&s_go);
    }
}

static void holdNext(bool on)
{
    __atomic_store_n(&s_go, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&s_held, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&s_hold, on ? 1 : 0, __ATOMIC_RELEASE);
}

/* The picture held goes on.  Relaxed on purpose: the picture may read nothing
 * the step wrote, so the step is not ordered before it, and the thread
 * sanitizer reports each record that both touch */
static void letGo(void)
{
    __atomic_store_n(&s_hold, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&s_go, 1, __ATOMIC_RELAXED);
}

/* until the picture has read all it will, by a flag alone: a lock taken here
 * (rd_thread_drain) would order the step before the picture's later reads */
static bool readsEnd(void)
{
    const double t0 = ico_thread_now_ms();
    while (rd__reads_open()) {
        if (ico_thread_now_ms() - t0 > HOLD_LIMIT_MS) {
            return false;
        }
    }
    return true;
}

/* ------------------------------------------------------------- the scene */

static void meshQw(uint32_t seed)
{
    memset(s_qw, 0, sizeof(s_qw));
    const uint32_t tag = VERTS | 0x8000u; /* NLOOP, EOP */
    memcpy(s_qw[0], &tag, 4);
    for (uint32_t v = 0; v < VERTS; v++) {
        float *p = s_qw[1 + v * QPV], *st = p + 4, *c = p + 8;
        p[0] = (float)((v * 37u + seed * 11u) % 400u) - 200.0f;
        p[1] = (float)((v * 53u + seed * 7u) % 300u) - 150.0f;
        p[2] = 1000.0f + (float)(v % 17u);
        p[3] = 1.0f;
        st[0] = (float)(v % 8u) / 8.0f;
        st[1] = (float)(v % 5u) / 5.0f;
        st[2] = st[3] = 1.0f;
        c[0] = c[1] = c[2] = c[3] = 128.0f;
    }
}

static RdMesh mesh(uint32_t seed)
{
    meshQw(seed);
    RdVuBatchDesc b = {0};
    RdVuMeshDesc d;
    memset(&d, 0, sizeof(d));
    d.qw = (const float (*)[4])s_qw;
    d.qwCount = 1 + VERTS * QPV;
    d.qwPerVertex = QPV;
    d.batches = &b;
    d.batchCount = 1;
    d.debugName = "decouple mesh";
    return rd_create_vu_mesh(&d);
}

static const uint8_t *texels(uint32_t seed)
{
    static uint8_t px[32 * 32 * 4];
    for (uint32_t i = 0; i < 32 * 32; i++) {
        px[i * 4 + 0] = (uint8_t)(i * (seed + 1));
        px[i * 4 + 1] = (uint8_t)(i >> 3);
        px[i * 4 + 2] = (uint8_t)(seed * 40);
        px[i * 4 + 3] = 0x80;
    }
    return px;
}

static RdTex texture(uint32_t seed)
{
    return rd_create_texture(32, 32, texels(seed), RD_TEXA_80_80, "decouple texture");
}

/* the texture cache's, stored again under a new generation each step */
static RdTex cached(uint32_t step)
{
    RdTexImage im;
    RdTexSampler smp;
    memset(&im, 0, sizeof(im));
    memset(&smp, 0, sizeof(smp));
    im.w = im.h = 32;
    im.psm = RDTEX_PSMCT32;
    im.pixels = texels(step + 20u);
    const RdTex hit = rdtex_find(CACHE_ID, step, RDTEX_TEXA_REPLAY);
    CHECK(hit.id == 0, "step %u: the cache has a generation not stored yet", step);
    const RdTex t = rdtex_store(CACHE_ID, step, RDTEX_TEXA_REPLAY, &im, &smp, "decouple cache");
    CHECK(t.id != 0 && rdtex_find(CACHE_ID, step, RDTEX_TEXA_REPLAY).id == t.id,
          "step %u: the texture stored is not found", step);
    return t;
}

static void drawMesh(RdMesh m, uint32_t part, float move)
{
    RdVuDraw d;
    memset(&d, 0, sizeof(d));
    d.prog = RD_PROG_PRELIT;
    d.code = 32;
    d.clip = RD_VU_CLIP_REGION;
    d.vu.mem[4][0] = 1.0f;
    d.vu.mem[5][1] = 1.0f;
    d.vu.mem[6][2] = 1.0f;
    d.vu.mem[7][0] = 2048.0f + move;
    d.vu.mem[7][1] = 2048.0f;
    d.vu.mem[7][3] = 1.0f;
    d.batchCount = 1;
    rd_draw_vu_mesh(m, &d, RD_KEY(1, part, 0));
}

static void sprite(int x, int y, RdTex t, uint32_t part)
{
    RdScreenVtx v[2];
    memset(v, 0, sizeof(v));
    for (int i = 0; i < 2; i++) {
        v[i].x = (2048 - W / 2 + x + i * 40) * 16;
        v[i].y = (2048 - H / 2 + y + i * 40) * 16;
        v[i].z = 0xFFFFFFFFu;
        v[i].s = v[i].t = i ? 32.0f * 16.0f : 0.0f;
        v[i].q = 1.0f;
        v[i].rgba[0] = v[i].rgba[1] = v[i].rgba[2] = v[i].rgba[3] = 0x80;
    }
    rd_texture(t, RD_TEXFN_MODULATE, RD_TCC_RGBA);
    rd_screen_prims(RD_PRIM_SPRITES, v, 2, RD_SPACE_UI, 1, RD_KEY(3, part, 0));
}

/* a game step: what it changes, then its frame whole.  Step k's frame draws
 * what steps before it made too */
static void step(int k)
{
    static const uint8_t bg[4] = {16, 24, 32, 0x80}, red[4] = {200, 10, 10, 0x80},
                         green[4] = {10, 200, 10, 0x80};
    const RdTarget scene = rd_target(RD_TARGET_SCENE);

    /* a mesh the picture before draws, rewritten twice in the step */
    meshQw((uint32_t)(100 + k));
    CHECK(rd_update_vu_mesh(s_mesh[0], (const float (*)[4])s_qw), "step %d: not rewritten", k);
    meshQw((uint32_t)(200 + k));
    CHECK(rd_update_vu_mesh(s_mesh[0], (const float (*)[4])s_qw), "step %d: not rewritten", k);
    /* its texture, whole and a part of it */
    rd_update_texture(s_tex, texels((uint32_t)k));
    rd_update_texture_rect(s_tex, 4, 4, 8, 8, texels((uint32_t)(k + 9)));
    /* the texture and the mesh of the step before go; new ones come */
    rd_destroy_texture(s_old);
    CHECK(rd__tex_rec(s_old.id) == NULL, "step %d: a texture freed is still there", k);
    s_old = s_fresh;
    s_fresh = texture((uint32_t)(k + 40));
    CHECK(rd__tex_rec(s_fresh.id) != NULL, "step %d: a texture made is not there", k);
    const RdMesh gone = s_made;
    s_made = mesh((uint32_t)(300 + k));
    CHECK(rd_vu_mesh_valid(s_made), "step %d: a mesh made is not valid", k);
    if (k > LEFT_MESHES) {
        rd_destroy_vu_mesh(gone);
        CHECK(!rd_vu_mesh_valid(gone), "step %d: a mesh freed is still valid", k);
    } else if (k > 0) {
        s_left[k - 1] = gone;
    }
    const RdTex store = cached((uint32_t)(k + 1));

    rd_begin_frame();
    /* a size no step before had: its textures are the replay's to make */
    const RdTarget tmp = rd_temp_target((uint32_t)(64 + 8 * k), 64, 0, 0);
    rd_select_list(0);
    rd_set_target(tmp, (RdTarget){0}, (uint32_t)(64 + 8 * k), 64, 0);
    rd_clear_target(tmp, red, 1, 0);
    /* one size every step: it takes a parked one's textures over, in a slot
       the picture before walks past */
    const RdTarget same = rd_temp_target(48, 48, 0, 0);
    rd_set_target(same, (RdTarget){0}, 48, 48, 0);
    rd_clear_target(same, green, 1, 0);
    rd_set_target(scene, scene, W, H, RD_TARGET_OFFSET);
    rd_clear_target(scene, bg, 1, 0);
    rd_test_gs(0x50000);
    rd_blend(RD_BLEND_LERP_AS, 0x80, 1);
    rd_sampler_filter(RD_FILTER_LINEAR, RD_FILTER_LINEAR);
    rd_texture(s_tex, RD_TEXFN_MODULATE, RD_TCC_RGBA);
    drawMesh(s_mesh[0], 0, (float)k);
    drawMesh(s_mesh[1], 1, (float)(-2 * k));
    rd_texture(s_fresh, RD_TEXFN_MODULATE, RD_TCC_RGBA);
    drawMesh(s_made, 2, 60.0f);
    rd_select_list(11);
    rd_set_target(scene, scene, W, H, RD_TARGET_OFFSET);
    rd_test_gs(0x30000);
    sprite(20 + k, 20, s_tex, 0);
    sprite(80 + k, 20, s_old, 1);
    sprite(140 + k, 20, s_fresh, 2);
    sprite(200 + k, 20, store, 3);
    sprite(260 + k, 20, rd_target_texture(tmp, RD_VIEW_RGBA), 4);
    sprite(320 + k, 20, rd_target_texture(same, RD_VIEW_RGBA), 5);
    rd_select_list(12);
    RdPostParams pp;
    memset(&pp, 0, sizeof(pp));
    pp.src = scene;
    pp.dst = rd_target(RD_TARGET_DISPLAY);
    pp.rgba[0] = pp.rgba[1] = pp.rgba[2] = pp.rgba[3] = 0x80;
    rd_post(RD_POST_REDUCTION, &pp);
    rd_end_frame(0);
    rdtex_frame_tick();
}

static void interpolate(int on)
{
    RdSettings s = *rd_get_settings();
    s.interpolate = on;
    rd_set_settings(&s); /* taken by the next rd_begin_frame */
}

static void assets(void)
{
    s_mesh[0] = mesh(1);
    s_mesh[1] = mesh(2);
    s_made = (RdMesh){0};
    memset(s_left, 0, sizeof(s_left));
    s_tex = texture(1);
    s_old = texture(2);
    s_fresh = texture(3);
    interpolate(1);
}

static void freeAssets(void)
{
    interpolate(0);
    rd_begin_frame();
    rd_discard_frame();
    rd_destroy_vu_mesh(s_mesh[0]);
    rd_destroy_vu_mesh(s_mesh[1]);
    rd_destroy_vu_mesh(s_made);
    for (int i = 0; i < LEFT_MESHES; i++) {
        rd_destroy_vu_mesh(s_left[i]);
    }
    rd_destroy_texture(s_tex);
    rd_destroy_texture(s_old);
    rd_destroy_texture(s_fresh);
    rdtex_drop(CACHE_ID);
}

static void compare(const char *what, int k, const uint8_t *a, const uint8_t *b, size_t cap)
{
    size_t diff = 0;
    for (size_t i = 0; i < cap; i++) {
        diff += a[i] != b[i];
    }
    CHECK(diff == 0, "%s, picture %d: %zu bytes differ from the picture made in the step", what, k,
          diff);
}

/* ----------------------------------------------------------- the pictures */

/* FRAMES pictures, DISPLAY of each into px; held: each kept at its
 * interpolation until the step after it has been made */
static void run(uint8_t *px, size_t cap, bool held)
{
    uint32_t w = 0, h = 0;
    assets();
    step(0);
    step(1);
    (void)rd_thread_drain();
    for (int k = 0; k < FRAMES; k++) {
        const uint64_t waits = rd_thread_read_wait_ns();
        holdNext(held);
        CHECK(rd_present_post(0.5f), "picture %d was not made", k);
        if (held) {
            CHECK(untilSet(&s_held), "picture %d did not begin", k);
        }
        step(k + 2);
        if (held) {
            CHECK(rd__reads_open(), "picture %d: its reads ended before the step did", k);
            CHECK(rd_thread_read_wait_ns() == waits, "picture %d: the step waited for its reads",
                  k);
            CHECK(rd__beside_held(), "picture %d: nothing was kept for the next hand-over", k);
        }
        letGo();
        CHECK(readsEnd(), "picture %d: its reads did not end", k);
        (void)rd_thread_drain(); /* a read of a target is the renderer's own */
        CHECK(!rd__beside_held(), "picture %d: changes are still kept after the drain", k);
        CHECK(rd__read_target(rd_target(RD_TARGET_DISPLAY), px + (size_t)k * cap, cap, &w, &h),
              "picture %d: DISPLAY not read", k);
    }
    freeAssets();
}

static void pictures(void)
{
    const size_t cap = (size_t)W * H * 4u;
    uint8_t *ref = calloc(FRAMES, cap), *got = calloc(FRAMES, cap);
    if (!ref || !got) {
        CHECK(0, "pictures: memory");
        free(ref);
        free(got);
        return;
    }
    run(ref, cap, false);
    int moved = 0;
    for (int k = 1; k < FRAMES; k++) {
        moved += memcmp(ref + (size_t)k * cap, ref + (size_t)(k - 1) * cap, cap) != 0;
    }
    CHECK(moved == FRAMES - 1, "pictures: only %d of %d differ from the one before", moved,
          FRAMES - 1);
    static const int threads[] = {0, 2}; /* the decodes on the game thread; workers */
    for (int i = 0; i < 2; i++) {
        rdtex_set_decode_threads(threads[i]);
        if (!rd_thread_local_start(RD_THREAD_ON)) {
            CHECK(0, "pictures: the renderer's own thread could not start");
            break;
        }
        RdThreadBlock b;
        rd_thread_block_take(&b);
        rd__thread_test_hook(holdInterp);
        run(got, cap, true);
        (void)rd_thread_drain();
        rd__thread_test_hook(NULL);
        rd_thread_block_take(&b);
        char text[2048];
        rd_thread_read_waits_text(&b, text, sizeof(text));
        CHECK(b.besideOps > 0 && b.besideFull == 0 && strstr(text, "kept for the next hand-over"),
              "pictures: %u changes kept, %u past the bound: %s", b.besideOps, b.besideFull, text);
        printf("pictures, %d decode threads: %u changes kept, %.1f KB, %u hand-overs%s\n",
               threads[i], b.besideOps, (double)b.besideBytes / 1024.0, b.handOvers, text);
        rd_thread_local_stop();
        for (int k = 0; k < FRAMES; k++) {
            compare("pictures", k, got + (size_t)k * cap, ref + (size_t)k * cap, cap);
        }
    }
    rdtex_set_decode_threads(0);
    free(ref);
    free(got);
}

/* ----------------------------------------------------------- the left out */

/* the first picture held while `more` steps are made and their presents
 * asked for (inside the step: not asked for), then one present */
static void leftRun(uint8_t *px, size_t cap, bool held, int more)
{
    uint32_t w = 0, h = 0;
    assets();
    step(0);
    step(1);
    (void)rd_thread_drain();
    RdThreadBlock b;
    rd_thread_block_take(&b);
    holdNext(held);
    CHECK(rd_present_post(0.5f), "left out: the first picture was not made");
    if (held) {
        CHECK(untilSet(&s_held), "left out: the first picture did not begin");
    }
    const uint64_t waited = rd_submit_waited_ns();
    for (int k = 0; k < more; k++) {
        step(k + 2);
        if (held) {
            CHECK(!rd_present_post(0.5f), "left out: present %d was made", k);
            CHECK(rd__reads_open(), "left out: the first picture's reads ended at present %d", k);
        }
    }
    if (held) {
        CHECK(rd_present_left_out() && !rd_present_left_out(),
              "left out: the last present does not say so once");
        rd_thread_block_take(&b);
        /* the waits for the picture before are in the time a caller takes off
           a present's own cost, those of the presents left out too */
        CHECK((double)(rd_submit_waited_ns() - waited) / 1e6 >= b.leftOutMs * 0.99 &&
                  b.leftOutMs > 0.0,
              "left out: %.3f ms waited, %.3f counted", b.leftOutMs,
              (double)(rd_submit_waited_ns() - waited) / 1e6);
        CHECK(b.leftOut == (unsigned)more && b.readWaits == 0,
              "left out: %u presents of %d, %u read waits", b.leftOut, more, b.readWaits);
    }
    letGo();
    (void)rd_thread_drain();
    CHECK(rd_present_post(0.5f), "left out: the next picture was not made");
    CHECK(!rd_present_left_out(), "left out: a picture made says it was left out");
    (void)rd_thread_drain();
    if (held) {
        /* the render thread idle at the first look: no wait is counted */
        rd_thread_block_take(&b);
        CHECK(b.freshWaits + b.furtherWaits == 0, "left out: %u waits counted with nothing busy",
              b.freshWaits + b.furtherWaits);
    }
    CHECK(rd__read_target(rd_target(RD_TARGET_DISPLAY), px, cap, &w, &h),
          "left out: DISPLAY not read");
    freeAssets();
}

static void leftOut(void)
{
    const size_t cap = (size_t)W * H * 4u;
    uint8_t *ref = calloc(1, cap), *got = calloc(1, cap);
    if (!ref || !got) {
        CHECK(0, "left out: memory");
    } else {
        /* more frames than there are slots */
        const int more = RD_FRAME_RING + 2;
        leftRun(ref, cap, false, more);
        rd__thread_local_idle_ms(1.0);
        if (rd_thread_local_start(RD_THREAD_ON)) {
            rd__thread_test_hook(holdInterp);
            leftRun(got, cap, true, more);
            (void)rd_thread_drain();
            rd__thread_test_hook(NULL);
            rd_thread_local_stop();
            compare("left out", 0, got, ref, cap);
        } else {
            CHECK(0, "left out: the renderer's own thread could not start");
        }
        rd__thread_local_idle_ms(-1.0);
    }
    free(ref);
    free(got);
}

/* ------------------------------------------------------------- the bound */

typedef struct Live {
    unsigned textures, meshes, unmade;
} Live;

static Live liveNow(void)
{
    Live l = {0, 0, 0};
    for (uint32_t i = 0; i < RD_MAX_TEXTURES; i++) {
        const RdTexRec *t = &g_rd.textures[i];
        l.textures += t->live && t->kind == RD_TEXKIND_IMAGE;
        l.unmade += t->mine || t->gone;
    }
    for (uint32_t i = 0; i < RD_MAX_MESHES; i++) {
        l.meshes += g_rd.meshes[i].live;
        l.unmade += g_rd.meshes[i].mine || g_rd.meshes[i].gone || g_rd.meshes[i].next;
    }
    for (int i = 0; i < RD_MAX_TARGETS; i++) {
        l.unmade += g_rd.targets[i].mine || g_rd.targets[i].gone;
    }
    return l;
}

/* two ticks more: what the cache retired goes */
static Live settled(void)
{
    for (int i = 0; i < 3; i++) {
        rd_begin_frame();
        rd_discard_frame();
        rdtex_frame_tick();
    }
    (void)rd_thread_drain();
    return liveNow();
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
    const Live before = settled();
    pictures();
    leftOut();
    const Live after = settled();
    CHECK(after.unmade == 0, "bound: %u records are still between two hand-overs", after.unmade);
    CHECK(after.textures == before.textures && after.meshes == before.meshes,
          "bound: %u textures and %u meshes live, %u and %u before the runs", after.textures,
          after.meshes, before.textures, before.meshes);
    rd_shutdown();
    if (s_fail) {
        printf("rd_decouple_test: %d failures\n", s_fail);
        return 1;
    }
    printf("rd_decouple_test: ok\n");
    return 0;
}
