/* rhi_vk_drvtime.c: the driver's recording time (port/rhi/vk/vk_drv_time.h;
 * RhiStats.driverNs and driverCalls by RHI_DRV_* kind), through the Vulkan
 * backend on whatever device is present, under the validation layer
 * (rhi_vk_test's environment).  Each picture is one list: a barrier, one
 * pass over a 16 x 16 target, three empty descriptor sets bound, ten draws
 * through two pipelines in turn (ten pipeline binds), the list ended and
 * submitted.
 *   picture 1 (the first after rhi_init: timed): one timed picture of one
 *     seen, VKR_DRV_TIMER_SPANS timer spans; the calls by kind against the
 *     backend's own counts of the same picture: draws = RhiStats.draws,
 *     pipeline binds = pipelineBinds, pass calls = two a render pass,
 *     descriptor set calls at most bindGroupBinds (and one at least where
 *     the backend bound any: one call can bind several), at least
 *     one barrier, some time; the list's end on this thread adds its
 *     closing barrier to the barriers;
 *   pictures 2-8: not timed (no call counted, the pictures seen counted);
 *   picture 9: timed again; its list ended and submitted on another thread
 *     (joined before anything else runs): the end's barrier not counted
 *     (every kind's calls as before the end);
 *   picture 17 under the tests' mutation (vkr_test_drv_drop(RHI_DRV_DRAW):
 *     the draws made, not counted): the check of picture 1 finds the draws
 *     differing (the check is not blind), and with the mutation off again
 *     picture 25 passes it;
 *   the target read back drawn (the draws ran in the timed pictures as in
 *     the others).
 * Then no validation error.  77 without a Vulkan device.  rhi_vk_test runs
 * it in its default run and alone with the argument `drivertime` (the
 * rhi_vk_driver_time ctest). */
#include "rhi.h"
#include "rhi_test_common.h"
#include "rhi_test_spv.h"
#include "ico_thread.h"
#include "vk/rhi_vk.h"
#include <stddef.h>
#include <stdio.h>
#include <string.h>

int rhi_vk_drvtime_cell(const RhiTestConfig *cfg);

enum { DT = 16, DT_DRAWS = 10, DT_SETS = 3 };

typedef struct DtVtx {
    float x, y, z;
    uint8_t rgba[4];
    float u, v;
} DtVtx;

static int s_failures;

#define DT_CHECK(cond, ...)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            rhi_test_log("FAIL %s driver time: ", cfg->label);                                     \
            rhi_test_log(__VA_ARGS__);                                                             \
            s_failures++;                                                                          \
        }                                                                                          \
    } while (0)

typedef struct DtRes {
    RhiTexture target;
    RhiShader vs, ps;
    RhiBindGroupLayout empty;
    RhiPipeline pipe[2];
    RhiBuffer ring;
} DtRes;

static RhiShader dtShader(RhiShaderStage stage, const void *code, size_t size, const char *entry)
{
    RhiShaderDesc sd;
    memset(&sd, 0, sizeof(sd));
    sd.stage = stage;
    sd.bytecode = code;
    sd.bytecodeSize = size;
    sd.entryPoint = entry;
    sd.debugName = entry;
    return rhi_create_shader(&sd);
}

static RhiPipeline dtPipeline(const DtRes *r, uint8_t writeMask, const char *name)
{
    static const RhiVertexBinding vb = {0, sizeof(DtVtx), false};
    static const RhiVertexAttr va[3] = {
        {0, 0, RHI_VTX_F32x3, offsetof(DtVtx, x)},
        {1, 0, RHI_VTX_U8x4_UNORM, offsetof(DtVtx, rgba)},
        {2, 0, RHI_VTX_F32x2, offsetof(DtVtx, u)},
    };
    const RhiBindGroupLayout layouts[DT_SETS] = {r->empty, r->empty, r->empty};
    RhiPipelineDesc d;
    memset(&d, 0, sizeof(d));
    d.vertex = r->vs;
    d.fragment = r->ps;
    d.layouts = layouts;
    d.layoutCount = DT_SETS;
    d.vertexBindings = &vb;
    d.vertexBindingCount = 1;
    d.vertexAttrs = va;
    d.vertexAttrCount = 3;
    d.topology = RHI_TOPO_TRIANGLE_LIST;
    d.cullNone = true;
    d.blend[0].writeMask = writeMask;
    d.colorFormats[0] = RHI_FMT_RGBA8_UNORM;
    d.colorCount = 1;
    d.debugName = name;
    return rhi_create_pipeline(&d);
}

/* one picture's list, begun after rhi_wait_frame, not ended */
static RhiCommandList dtRecord(const DtRes *r, bool first)
{
    RhiCommandList cl = rhi_begin_commands();
    const RhiTextureBarrier b = {r->target, first ? RHI_STATE_UNDEFINED : RHI_STATE_COPY_SRC,
                                 RHI_STATE_RENDER_TARGET};
    rhi_cmd_barrier(cl, &b, 1);
    RhiRenderPassDesc rp;
    memset(&rp, 0, sizeof(rp));
    rp.color[0].texture = r->target;
    rp.color[0].load = RHI_LOAD_CLEAR;
    rp.colorCount = 1;
    rp.width = rp.height = DT;
    rhi_cmd_begin_render_pass(cl, &rp);
    const RhiBindGroup ge = rhi_create_bind_group(&(RhiBindGroupDesc){r->empty, NULL, 0});
    rhi_cmd_set_vertex_buffer(cl, 0, r->ring, 0);
    for (uint32_t i = 0; i < DT_DRAWS; i++) {
        rhi_cmd_set_pipeline(cl, r->pipe[i & 1u]);
        for (uint32_t g = 0; g < DT_SETS; g++) {
            rhi_cmd_set_bind_group(cl, g, ge);
        }
        rhi_cmd_draw(cl, 6, 0, 1);
    }
    rhi_cmd_end_render_pass(cl);
    const RhiTextureBarrier e = {r->target, RHI_STATE_RENDER_TARGET, RHI_STATE_COPY_SRC};
    rhi_cmd_barrier(cl, &e, 1);
    return cl;
}

/* 0: the timed picture's calls agree with the backend's own counts (b less
   a); else a line saying which kind does not */
static int dtMismatch(const RhiStats *a, const RhiStats *b, char *why, size_t n)
{
    const uint64_t draws = b->driverCalls[RHI_DRV_DRAW] - a->driverCalls[RHI_DRV_DRAW];
    const uint64_t pipes = b->driverCalls[RHI_DRV_PIPELINE] - a->driverCalls[RHI_DRV_PIPELINE];
    const uint64_t sets = b->driverCalls[RHI_DRV_SETS] - a->driverCalls[RHI_DRV_SETS];
    const uint64_t pass = b->driverCalls[RHI_DRV_PASS] - a->driverCalls[RHI_DRV_PASS];
    const uint64_t bars = b->driverCalls[RHI_DRV_BARRIER] - a->driverCalls[RHI_DRV_BARRIER];
    uint64_t ns = 0;
    for (int k = 0; k < RHI_DRV_KINDS; k++) {
        ns += b->driverNs[k] - a->driverNs[k];
    }
    const uint64_t wantDraws = b->draws - a->draws, wantPipes = b->pipelineBinds - a->pipelineBinds;
    const uint64_t passes = b->renderPasses - a->renderPasses;
    const uint64_t binds = b->bindGroupBinds - a->bindGroupBinds;
    snprintf(why, n,
             "draws %llu (the backend's %llu), pipeline binds %llu (%llu), pass calls %llu (two "
             "a pass: %llu), set calls %llu (1 to %llu), barriers %llu (at least 1), %llu ns",
             (unsigned long long)draws, (unsigned long long)wantDraws, (unsigned long long)pipes,
             (unsigned long long)wantPipes, (unsigned long long)pass,
             (unsigned long long)(2u * passes), (unsigned long long)sets, (unsigned long long)binds,
             (unsigned long long)bars, (unsigned long long)ns);
    return draws != wantDraws || wantDraws != DT_DRAWS || pipes != wantPipes ||
           pass != 2u * passes || passes == 0u || (binds && sets < 1u) || sets > binds ||
           bars < 1u || ns == 0u;
}

static void dtEndOnThread(void *arg)
{
    const RhiCommandList *cl = arg;
    rhi_end_commands(*cl);
    rhi_submit(*cl);
}

static bool dtSameCalls(const RhiStats *a, const RhiStats *b)
{
    for (int k = 0; k < RHI_DRV_KINDS; k++) {
        if (a->driverCalls[k] != b->driverCalls[k] || a->driverNs[k] != b->driverNs[k]) {
            return false;
        }
    }
    return true;
}

/* pictures until the next one is timed: as many slots seen, none timed */
static void dtUntimed(const RhiTestConfig *cfg, const DtRes *r, uint32_t count)
{
    RhiStats a, b;
    rhi_get_stats(&a);
    for (uint32_t i = 0; i < count; i++) {
        rhi_wait_frame();
        RhiCommandList cl = dtRecord(r, false);
        rhi_end_commands(cl);
        rhi_submit(cl);
    }
    rhi_get_stats(&b);
    DT_CHECK(b.driverFrames == a.driverFrames && dtSameCalls(&a, &b) &&
                 b.driverFramesSeen - a.driverFramesSeen == count,
             "%u pictures not timed: %llu timed, %llu seen, calls changed %d\n", count,
             (unsigned long long)(b.driverFrames - a.driverFrames),
             (unsigned long long)(b.driverFramesSeen - a.driverFramesSeen),
             (int)!dtSameCalls(&a, &b));
}

int rhi_vk_drvtime_cell(const RhiTestConfig *cfg)
{
    s_failures = 0;
    if (!rhi_create_backend(cfg->backend)) {
        rhi_test_log("SKIP %s driver time: no %s backend\n", cfg->label, cfg->backend);
        return 77;
    }
    RhiDeviceDesc dd;
    memset(&dd, 0, sizeof(dd));
    dd.debugLayers = cfg->debugLayers;
    dd.appName = "rhi test driver time";
    if (!rhi_init(&dd)) {
        rhi_test_log("SKIP %s driver time: no device\n", cfg->label);
        return 77;
    }
    DtRes r;
    memset(&r, 0, sizeof(r));
    r.target = rhi_create_texture(&(RhiTextureDesc){DT, DT, 1, RHI_FMT_RGBA8_UNORM,
                                                    RHI_TEX_RENDER_TARGET | RHI_TEX_COPY_SRC,
                                                    "rhi test driver time target", 0});
    r.vs = dtShader(RHI_STAGE_VERTEX, spv_vs_main, sizeof(spv_vs_main), "vs_main");
    r.ps = dtShader(RHI_STAGE_FRAGMENT, spv_ps_color, sizeof(spv_ps_color), "ps_color");
    r.empty = rhi_create_bind_group_layout(&(RhiBindGroupLayoutDesc){NULL, 0, "driver time"});
    r.pipe[0] = dtPipeline(&r, 0xF, "driver time rgba");
    r.pipe[1] = dtPipeline(&r, 0x7, "driver time rgb");
    r.ring = rhi_create_buffer(
        &(RhiBufferDesc){4096, RHI_BUF_VERTEX, RHI_MEM_UPLOAD, "driver time verts"});
    uint8_t *map = r.ring.id ? rhi_map_buffer(r.ring) : NULL;
    if (!r.target.id || !r.vs.id || !r.ps.id || !r.empty.id || !r.pipe[0].id || !r.pipe[1].id ||
        !map) {
        DT_CHECK(0, "resources (target %u, shaders %u %u, layout %u, pipelines %u %u, ring %d)\n",
                 r.target.id, r.vs.id, r.ps.id, r.empty.id, r.pipe[0].id, r.pipe[1].id,
                 map != NULL);
    } else {
        /* one quad over the whole target */
        const float px[6] = {-1, 1, -1, -1, 1, 1}, py[6] = {1, 1, -1, -1, 1, -1};
        DtVtx v[6];
        for (int i = 0; i < 6; i++) {
            v[i] = (DtVtx){px[i], py[i], 0.0f, {200, 40, 90, 255}, 0.0f, 0.0f};
        }
        memcpy(map, v, sizeof(v));
        char why[512];
        RhiStats s0, s1, sE, sF;
        /* picture 1: the first after rhi_init, timed */
        rhi_get_stats(&s0);
        rhi_wait_frame();
        RhiCommandList cl = dtRecord(&r, true);
        rhi_get_stats(&sE);
        rhi_end_commands(cl);
        rhi_get_stats(&sF);
        rhi_submit(cl);
        rhi_get_stats(&s1);
        DT_CHECK(s1.driverFrames - s0.driverFrames == 1u &&
                     s1.driverFramesSeen - s0.driverFramesSeen == 1u &&
                     s1.driverTimerSpans - s0.driverTimerSpans == 16u,
                 "picture 1: %llu timed of %llu seen, %llu timer spans (1 of 1, 16 wanted)\n",
                 (unsigned long long)(s1.driverFrames - s0.driverFrames),
                 (unsigned long long)(s1.driverFramesSeen - s0.driverFramesSeen),
                 (unsigned long long)(s1.driverTimerSpans - s0.driverTimerSpans));
        const int bad = dtMismatch(&s0, &s1, why, sizeof(why));
        DT_CHECK(!bad, "picture 1's calls: %s\n", why);
        DT_CHECK(sF.driverCalls[RHI_DRV_BARRIER] > sE.driverCalls[RHI_DRV_BARRIER],
                 "the list's end on the timing thread: its closing barrier not counted (%llu "
                 "before, %llu after)\n",
                 (unsigned long long)sE.driverCalls[RHI_DRV_BARRIER],
                 (unsigned long long)sF.driverCalls[RHI_DRV_BARRIER]);
        if (!bad) {
            rhi_test_log("%s driver time: picture 1 timed: %s\n", cfg->label, why);
        }
        /* pictures 2-8 */
        dtUntimed(cfg, &r, 7);
        /* picture 9: timed; ended and submitted on another thread */
        RhiStats s8, sA, sB;
        rhi_get_stats(&s8);
        rhi_wait_frame();
        RhiCommandList cl9 = dtRecord(&r, false);
        rhi_get_stats(&sA);
        IcoThread *t = ico_thread_create(dtEndOnThread, &cl9);
        if (!t) {
            DT_CHECK(0, "picture 9: no thread\n");
            rhi_end_commands(cl9);
            rhi_submit(cl9);
        } else {
            ico_thread_join(t);
            rhi_get_stats(&sB);
            DT_CHECK(dtSameCalls(&sA, &sB),
                     "picture 9: the list's end on another thread counted (barriers %llu, then "
                     "%llu)\n",
                     (unsigned long long)sA.driverCalls[RHI_DRV_BARRIER],
                     (unsigned long long)sB.driverCalls[RHI_DRV_BARRIER]);
        }
        DT_CHECK(sA.driverFrames - s8.driverFrames == 1u, "picture 9 not timed (%llu)\n",
                 (unsigned long long)(sA.driverFrames - s8.driverFrames));
        DT_CHECK(!dtMismatch(&s8, &sA, why, sizeof(why)), "picture 9's calls: %s\n", why);
        /* pictures 10-16, then 17 under the mutation: the check finds it */
        dtUntimed(cfg, &r, 7);
        RhiStats s16, s17;
        rhi_get_stats(&s16);
        vkr_test_drv_drop(RHI_DRV_DRAW);
        rhi_wait_frame();
        RhiCommandList cl17 = dtRecord(&r, false);
        rhi_end_commands(cl17);
        rhi_submit(cl17);
        vkr_test_drv_drop(RHI_DRV_KINDS);
        rhi_get_stats(&s17);
        DT_CHECK(dtMismatch(&s16, &s17, why, sizeof(why)),
                 "picture 17: the draws not counted, yet the check passed: %s\n", why);
        /* pictures 18-24, then 25 with the mutation off: the check passes */
        dtUntimed(cfg, &r, 7);
        RhiStats s24, s25;
        rhi_get_stats(&s24);
        rhi_wait_frame();
        RhiCommandList cl25 = dtRecord(&r, false);
        rhi_end_commands(cl25);
        rhi_submit(cl25);
        rhi_get_stats(&s25);
        DT_CHECK(!dtMismatch(&s24, &s25, why, sizeof(why)), "picture 25's calls: %s\n", why);
        rhi_wait_idle();
        /* the draws ran: the last picture's quad over the whole target */
        static uint8_t img[DT * DT * 4];
        uint32_t pitch = 0;
        if (!rhi_readback_texture(r.target, RHI_ASPECT_COLOR, img, sizeof(img), &pitch)) {
            DT_CHECK(0, "readback\n");
        } else {
            const uint8_t *p = &img[(size_t)(DT / 2) * pitch + (size_t)(DT / 2) * 4u];
            DT_CHECK(p[0] == 200 && p[1] == 40 && p[2] == 90,
                     "the centre %u %u %u, want 200 40 90\n", p[0], p[1], p[2]);
        }
        if (s_failures == 0) {
            rhi_test_log("%s driver time: 4 timed pictures of 25 (1, 9, 17, 25), the calls by "
                         "kind as the backend's counts, the end on another thread not counted, "
                         "the mutation caught\n",
                         cfg->label);
        }
    }
    rhi_wait_idle();
    for (int i = 0; i < 2; i++) {
        if (r.pipe[i].id) {
            rhi_destroy_pipeline(r.pipe[i]);
        }
    }
    if (r.empty.id) {
        rhi_destroy_bind_group_layout(r.empty);
    }
    if (r.vs.id) {
        rhi_destroy_shader(r.vs);
    }
    if (r.ps.id) {
        rhi_destroy_shader(r.ps);
    }
    if (r.target.id) {
        rhi_destroy_texture(r.target);
    }
    if (r.ring.id) {
        rhi_destroy_buffer(r.ring);
    }
    rhi_shutdown();
    const uint32_t errs = cfg->validationErrors ? cfg->validationErrors() : 0u;
    DT_CHECK(errs == 0u, "%u validation errors\n", errs);
    return s_failures ? 1 : 0;
}
