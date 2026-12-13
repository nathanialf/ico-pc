/* rhi_vk_test.c: the exact-texel RHI checks (rhi_test_common.c) on the
 * Vulkan backend, headless, then a hazard-tracking cell, the render-area
 * check (a pass larger than an attachment is clamped), a pass with a
 * render area inside its target (renderAreaCell: only the area's texels
 * are loaded, drawn, cleared and stored) and the pipeline
 * cache file (rhi_set_pipeline_cache_path: written by rhi_pipeline_cache_save
 * while the device is up and at shutdown, each with a version
 * one header, read back at the next init, a file of another device or of
 * garbage ignored and replaced), the drop of other builds' cache files
 * (vkr_cache_drop_others), the pipeline pool (poolCell: every
 * pipeline the pool holds, RHI_PIPELINE_POOL_MAX, made and alive at once)
 * the occlusion queries (occlusionCell: a quad, a quad behind it, one in
 * front: W*H, 0, W*H samples, read after the slot is recycled)
 * and the submission sync (syncCell: the timeline semaphore, or the fence
 * ring under ICO_VK_FAKE_API=1.1 and =1.0, ctests rhi_vk_vk11 and rhi_vk_vk10;
 * =1.0bare, ctest rhi_vk_vk10bare: a 1.0 loader without
 * VK_KHR_get_physical_device_properties2 is taken, the device without the
 * extended queries; review finding 5), and the [video] adapter rule
 * (adapterCell: a wanted name no device has still starts the device, the
 * same one a plain start picks, with one device marked current), and the
 * recycled slot's clock (clockCell: rhi_read_timestamp_clock's submit
 * times, stamps, calibrated pair and the trace of a blocked wait), the
 * submit thread's wait before its present (waitSubmittedCell:
 * rhi_wait_submitted on a held list from another thread, seen by
 * rhi_gpu_progress beside this thread's fence wait, a loss found there;
 * the counter read rhi_submitted_finished; the samples' wait
 * rhi_wait_value_ns on a held list, a forced VK_NOT_READY returned as it
 * is; none on the fence ring), and the
 * range checks of the commands robust access does not cover (rangeCell), and
 * after the vertex and compute stores' cells the buffer barriers' scopes
 * (rhi_vk_scope.c; alone with the argument `scopes`), and a pass's own
 * colour read in it with a depth target bound, through dynamic rendering's
 * local read or the VkRenderPass path's subpass read (rhi_vk_subpass.c;
 * alone with the argument `subpass`), and the driver's recording time
 * (rhi_vk_drvtime.c; alone with the argument `drivertime`).
 *
 * Exit 0 on success, 1 on a mismatch or a validation error, 77 (skipped)
 * when no Vulkan device can be created.  Set VK_ICD_FILENAMES to pick a
 * driver (lavapipe in the container). */
#include "rhi.h"
#include "rhi_test_common.h"
#include "rhi_test_spv.h"
#include "vk/rhi_vk.h"
#include "ico_thread.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#define MKDIR(d) _mkdir(d)
#else
#define MKDIR(d) mkdir((d), 0755)
#endif

/* The barriers one render pass adds to a list, read from RhiStats. */
static uint64_t passBarriers(RhiCommandList cl, RhiTexture target)
{
    RhiStats a, b;
    rhi_get_stats(&a);
    RhiRenderPassDesc p = {0};
    p.color[0].texture = target;
    p.color[0].load = RHI_LOAD_CLEAR;
    p.colorCount = 1;
    p.width = p.height = 16;
    rhi_cmd_begin_render_pass(cl, &p);
    rhi_cmd_end_render_pass(cl);
    rhi_get_stats(&b);
    return b.barriers - a.barriers;
}

/* The hazard tracking (vk_cmd.c "Hazards"): a second pass on the same target adds one
 * hazard barrier (write after write), a pass on another target none.
 * ICO_VK_GLOBAL_BARRIERS=1 emits a global barrier before every pass, so the
 * exact counts do not apply and only the run itself is checked. */
static int hazardCell(void)
{
    const char *gb = getenv("ICO_VK_GLOBAL_BARRIERS");
    const bool global = gb && gb[0] && gb[0] != '0';
    if (!rhi_create_backend("vulkan")) {
        return 0;
    }
    RhiDeviceDesc dd = {NULL, false, true, "rhi_vk_test hazards", NULL};
    if (!rhi_init(&dd)) {
        return 0;
    }
    int failures = 0;
    RhiTextureDesc td = {16, 16, 1, RHI_FMT_RGBA8_UNORM, RHI_TEX_RENDER_TARGET, "hazardA", 0};
    RhiTexture a = rhi_create_texture(&td);
    td.debugName = "hazardB";
    RhiTexture b = rhi_create_texture(&td);
    RhiCommandList cl = rhi_begin_commands();
    if (!a.id || !b.id || !cl.id) {
        rhi_test_log("FAIL hazard cell: setup\n");
        failures++;
    } else {
        const RhiTextureBarrier to[2] = {{a, RHI_STATE_UNDEFINED, RHI_STATE_RENDER_TARGET},
                                         {b, RHI_STATE_UNDEFINED, RHI_STATE_RENDER_TARGET}};
        rhi_cmd_barrier(cl, to, 2);
        passBarriers(cl, a);
        const uint64_t again = passBarriers(cl, a);
        const uint64_t other = passBarriers(cl, b);
        rhi_test_log("hazard cell: second pass on A +%llu, pass on B +%llu%s\n",
                     (unsigned long long)again, (unsigned long long)other,
                     global ? " (ICO_VK_GLOBAL_BARRIERS: not asserted)" : "");
        if (!global && (again != 1 || other != 0)) {
            rhi_test_log("FAIL hazard cell: want +1 and +0\n");
            failures++;
        }
        rhi_end_commands(cl);
        rhi_submit(cl);
    }
    rhi_wait_idle();
    rhi_destroy_texture(a);
    rhi_destroy_texture(b);
    rhi_shutdown();
    failures += (int)rhi_vk_validation_error_count();
    return failures;
}

/* The render-area check (vk_cmd.c vkr_pass_area_fits): a pass larger than
 * its attachments is counted, logged once and clamped (no validation error
 * follows: the area the driver sees fits); a pass that fits is untouched.
 * rhi_cmd_checkpoint and rhi_set_submit_tag are no-ops to the picture
 * (checkpoints off, or not offered: lavapipe has no
 * VK_NV_device_diagnostic_checkpoints). After the wait, rhi_gpu_progress
 * says the submission finished, no wait in progress, under tag 7/3. */
static int passAreaCell(void)
{
    if (!rhi_create_backend("vulkan")) {
        return 0;
    }
    RhiDeviceDesc dd = {NULL, false, true, "rhi_vk_test pass area", NULL};
    if (!rhi_init(&dd)) {
        return 0;
    }
    int failures = 0;
    vkr_test_pass_area_no_assert(true); /* the debug build's assert: the bad passes are wanted */
    RhiTextureDesc td = {16, 16, 1, RHI_FMT_RGBA8_UNORM, RHI_TEX_RENDER_TARGET, "areaColour", 0};
    RhiTexture col = rhi_create_texture(&td);
    RhiTextureDesc dd2 = {16, 8, 1, RHI_FMT_D32F_S8, RHI_TEX_DEPTH_STENCIL, "areaDepth", 0};
    RhiTexture dep = rhi_create_texture(&dd2);
    rhi_set_submit_tag(7, 3);
    RhiCommandList cl = rhi_begin_commands();
    if (!col.id || !dep.id || !cl.id) {
        rhi_test_log("FAIL pass area cell: setup\n");
        failures++;
    } else {
        const RhiTextureBarrier to[2] = {{col, RHI_STATE_UNDEFINED, RHI_STATE_RENDER_TARGET},
                                         {dep, RHI_STATE_UNDEFINED, RHI_STATE_DEPTH_WRITE}};
        rhi_cmd_barrier(cl, to, 2);
        const uint32_t n0 = vkr_test_pass_area_count();
        RhiRenderPassDesc p = {0};
        p.color[0].texture = col;
        p.color[0].load = RHI_LOAD_CLEAR;
        p.colorCount = 1;
        p.width = p.height = 16; /* fits */
        rhi_cmd_begin_render_pass(cl, &p);
        rhi_cmd_checkpoint(cl, (const void *)(uintptr_t)1);
        rhi_cmd_end_render_pass(cl);
        const uint32_t n1 = vkr_test_pass_area_count();
        p.width = 32; /* wider than the colour */
        p.height = 24;
        rhi_cmd_begin_render_pass(cl, &p);
        rhi_cmd_end_render_pass(cl);
        const uint32_t n2 = vkr_test_pass_area_count();
        p.width = p.height = 16; /* the colour fits, the depth is 8 high */
        p.depth.texture = dep;
        p.depth.depthLoad = RHI_LOAD_CLEAR;
        p.depth.stencilLoad = RHI_LOAD_CLEAR;
        p.depth.clearDepth = 1.0f;
        rhi_cmd_begin_render_pass(cl, &p);
        rhi_cmd_end_render_pass(cl);
        const uint32_t n3 = vkr_test_pass_area_count();
        rhi_test_log("pass area cell: fitting +%u, too wide +%u, depth too short +%u\n", n1 - n0,
                     n2 - n1, n3 - n2);
        if (n1 != n0 || n2 != n1 + 1 || n3 != n2 + 1) {
            rhi_test_log("FAIL pass area cell: want +0, +1, +1\n");
            failures++;
        }
        rhi_end_commands(cl);
        rhi_submit(cl);
    }
    rhi_wait_idle();
    {
        /* rhi_gpu_progress after the wait: the submission seen finished,
         * no wait in progress, the tag it was made under */
        RhiGpuProgress gp;
        const bool tracked = rhi_gpu_progress(&gp);
        rhi_test_log("gpu progress: tracked %d, submitted %llu, finished %llu, waiting for %llu, "
                     "replay %u, frame %u\n",
                     (int)tracked, (unsigned long long)gp.submitted,
                     (unsigned long long)gp.finished, (unsigned long long)gp.waitingFor, gp.replay,
                     gp.frame);
        if (!tracked || gp.submitted == 0 || gp.finished != gp.submitted || gp.waitingFor != 0 ||
            gp.replay != 7 || gp.frame != 3) {
            rhi_test_log("FAIL gpu progress: want tracked, finished == submitted > 0, no wait, "
                         "replay 7, frame 3\n");
            failures++;
        }
    }
    vkr_test_pass_area_no_assert(false);
    rhi_destroy_texture(col);
    rhi_destroy_texture(dep);
    rhi_shutdown();
    failures += (int)rhi_vk_validation_error_count();
    return failures;
}

/* the cache file's header words (size, version), 0 0 when unreadable */
static void cacheHeader(const char *path, uint32_t h[2])
{
    h[0] = h[1] = 0;
    FILE *fp = fopen(path, "rb");
    if (fp) {
        if (fread(h, 4, 2, fp) != 2) {
            h[0] = h[1] = 0;
        }
        fclose(fp);
    }
}

static int cacheCell(void)
{
    static const char *path = "rhi_vk_test.vkcache";
    int failures = 0;
    remove(path);
    rhi_set_pipeline_cache_path(path);
    for (int pass = 0; pass < 3; pass++) {
        if (pass == 2) {
            /* garbage (another device's file reads the same): ignored */
            FILE *fp = fopen(path, "wb");
            if (fp) {
                static const uint8_t junk[64] = {32, 0, 0, 0, 1, 0, 0, 0, 0xAB};
                fwrite(junk, 1, sizeof(junk), fp);
                fclose(fp);
            }
        }
        RhiDeviceDesc dd = {NULL, false, true, "rhi_vk_test cache", NULL};
        if (!rhi_create_backend("vulkan") || !rhi_init(&dd)) {
            rhi_test_log("FAIL cache cell: init %d\n", pass);
            failures++;
            break;
        }
        if (pass == 0) {
            /* written while the device is up (the window's save after the
               start-up set), before any shutdown */
            remove(path);
            uint32_t s[2] = {0, 0};
            const bool saved = rhi_pipeline_cache_save();
            cacheHeader(path, s);
            rhi_test_log("cache cell: saved while up: %d, header size %u version %u\n", (int)saved,
                         s[0], s[1]);
            if (!saved || s[0] < 32 || s[1] != 1) {
                rhi_test_log("FAIL cache cell: rhi_pipeline_cache_save wrote no version one "
                             "header\n");
                failures++;
            }
        }
        rhi_shutdown();
        uint32_t h[2];
        cacheHeader(path, h);
        rhi_test_log("cache cell: pass %d: header size %u version %u\n", pass, h[0], h[1]);
        if (h[0] < 32 || h[1] != 1) {
            rhi_test_log("FAIL cache cell: pass %d: no version one header\n", pass);
            failures++;
        }
    }
    rhi_set_pipeline_cache_path(NULL);
    remove(path);
    return failures + (int)rhi_vk_validation_error_count();
}

static void touchFile(const char *dir, const char *name)
{
    char p[256];
    snprintf(p, sizeof(p), "%s/%s", dir, name);
    FILE *fp = fopen(p, "wb");
    if (fp) {
        fputc(1, fp);
        fclose(fp);
    }
}

static int fileExists(const char *dir, const char *name)
{
    char p[256];
    snprintf(p, sizeof(p), "%s/%s", dir, name);
    FILE *fp = fopen(p, "rb");
    if (fp) {
        fclose(fp);
    }
    return fp != NULL;
}

/* The other builds' caches: with the file pipelines-<key>.vkcache, every
 * other pipelines*.vkcache and pipelines*.vkcache.tmp in its folder goes
 * (one log name each), the current file, its own .tmp and unrelated files
 * stay; a missing folder and a file of another name drop nothing. */
static int cacheDropCell(void)
{
    static const char *dir = "rhi_vk_test_cachedrop";
    static const char *const old[] = {"pipelines-old.vkcache", "pipelines.vkcache",
                                      "pipelines-old2.vkcache.tmp"};
    static const char *const keep[] = {"pipelines-now.vkcache", "notes.txt", "other.vkcache"};
    char path[256], logbuf[512];
    int failures = 0;
    MKDIR(dir);
    for (size_t i = 0; i < sizeof(old) / sizeof(old[0]); i++) {
        touchFile(dir, old[i]);
    }
    for (size_t i = 0; i < sizeof(keep) / sizeof(keep[0]); i++) {
        touchFile(dir, keep[i]);
    }
    snprintf(path, sizeof(path), "%s/pipelines-now.vkcache", dir);
    const uint32_t n = vkr_cache_drop_others(path, logbuf, sizeof(logbuf));
    rhi_test_log("cache drop cell: dropped %u: %s\n", n, logbuf);
    if (n != 3) {
        rhi_test_log("FAIL cache drop cell: dropped %u files, expected 3\n", n);
        failures++;
    }
    for (size_t i = 0; i < sizeof(old) / sizeof(old[0]); i++) {
        if (fileExists(dir, old[i]) || strstr(logbuf, old[i]) == NULL) {
            rhi_test_log("FAIL cache drop cell: %s is still there or was not logged\n", old[i]);
            failures++;
        }
    }
    for (size_t i = 0; i < sizeof(keep) / sizeof(keep[0]); i++) {
        if (!fileExists(dir, keep[i])) {
            rhi_test_log("FAIL cache drop cell: %s was removed\n", keep[i]);
            failures++;
        }
    }
    /* a file of another name (the cache cell's) leaves its neighbours */
    snprintf(path, sizeof(path), "%s/custom.vkcache", dir);
    touchFile(dir, "pipelines-old.vkcache");
    if (vkr_cache_drop_others(path, NULL, 0) != 0 || !fileExists(dir, "pipelines-old.vkcache")) {
        rhi_test_log("FAIL cache drop cell: a file not named pipelines*.vkcache dropped one\n");
        failures++;
    }
    /* a folder that does not exist: nothing, no crash */
    if (vkr_cache_drop_others("rhi_vk_test_nonexistent/pipelines-now.vkcache", NULL, 0) != 0) {
        rhi_test_log("FAIL cache drop cell: a missing folder dropped something\n");
        failures++;
    }
    /* rhi_init does it: the old file is gone after the init */
    snprintf(path, sizeof(path), "%s/pipelines-now.vkcache", dir);
    rhi_set_pipeline_cache_path(path);
    RhiDeviceDesc dd = {NULL, false, true, "rhi_vk_test cache drop", NULL};
    if (!rhi_create_backend("vulkan") || !rhi_init(&dd)) {
        rhi_test_log("FAIL cache drop cell: init\n");
        failures++;
    } else {
        if (fileExists(dir, "pipelines-old.vkcache")) {
            rhi_test_log("FAIL cache drop cell: rhi_init left the other build's cache\n");
            failures++;
        }
        rhi_shutdown();
    }
    rhi_set_pipeline_cache_path(NULL);
    for (size_t i = 0; i < sizeof(keep) / sizeof(keep[0]); i++) {
        char p[256];
        snprintf(p, sizeof(p), "%s/%s", dir, keep[i]);
        remove(p);
    }
    snprintf(path, sizeof(path), "%s/pipelines-now.vkcache", dir);
    remove(path);
    snprintf(path, sizeof(path), "%s/pipelines-old.vkcache", dir);
    remove(path);
    return failures;
}

/* Android: under ICO_VK_FAKE_LIMITS=mali (ctest rhi_vk_mali) the
 * device has a Mali-G68's limits, the cells above still draw within them,
 * and what goes past them is refused by the limit's name: a pipeline with
 * five descriptor sets, one with 17 sampled images in the fragment stage,
 * and the memory allocation after maxMemoryAllocationCount (4096, every
 * texture having its own).  Without the variable the cell does nothing. */
static int limitsCell(void)
{
    const char *e = getenv("ICO_VK_FAKE_LIMITS");
    if (!e || strcmp(e, "mali") != 0) {
        return 0;
    }
    RhiDeviceDesc dd = {NULL, false, true, "rhi_vk_test limits", NULL};
    if (!rhi_create_backend("vulkan") || !rhi_init(&dd)) {
        rhi_test_log("FAIL limits cell: init\n");
        return 1;
    }
    int failures = 0;
#define LIMIT_CHECK(cond, ...)                                                                     \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            rhi_test_log("FAIL limits cell: " __VA_ARGS__);                                        \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)
    LIMIT_CHECK(vkr_test_limit("maxBoundDescriptorSets") <= 4 &&
                    vkr_test_limit("maxPerStageDescriptorSampledImages") <= 16 &&
                    vkr_test_limit("maxPushConstantsSize") <= 128 &&
                    vkr_test_limit("maxMemoryAllocationCount") == 4096 &&
                    vkr_test_limit("minStorageBufferOffsetAlignment") >= 256,
                "the limits are not a Mali-G68's\n");
    LIMIT_CHECK(rhi_limits()->uniformAlign >= 256, "uniformAlign %u, want 256 or more\n",
                rhi_limits()->uniformAlign);

    const uint32_t FS = 1u << RHI_STAGE_FRAGMENT;
    const RhiBindSlot ubo = {0, RHI_BIND_UNIFORM_BUFFER, FS};
    RhiBindSlot images[16];
    for (uint32_t i = 0; i < 16; i++) {
        images[i] = (RhiBindSlot){i, RHI_BIND_SAMPLED_TEXTURE, FS};
    }
    const RhiBindGroupLayout one =
        rhi_create_bind_group_layout(&(RhiBindGroupLayoutDesc){&ubo, 1, "limits ubo"});
    const RhiBindGroupLayout sixteen =
        rhi_create_bind_group_layout(&(RhiBindGroupLayoutDesc){images, 16, "limits 16 images"});
    const RhiBindGroupLayout single =
        rhi_create_bind_group_layout(&(RhiBindGroupLayoutDesc){images, 1, "limits 1 image"});
    LIMIT_CHECK(one.id && sixteen.id && single.id, "bind group layouts\n");
    RhiPipelineDesc d;
    memset(&d, 0, sizeof(d));
    d.colorCount = 1;
    d.colorFormats[0] = RHI_FMT_RGBA8_UNORM;
    d.blend[0].writeMask = 0xF;
    const RhiBindGroupLayout five[5] = {one, one, one, one, one};
    d.layouts = five;
    d.layoutCount = 5;
    d.debugName = "limits five sets";
    RhiPipeline p = rhi_create_pipeline(&d);
    const char *hit = vkr_test_last_limit();
    LIMIT_CHECK(!p.id && hit && strcmp(hit, "maxBoundDescriptorSets") == 0,
                "five descriptor sets: %s\n", hit ? hit : "not refused by a limit");
    const RhiBindGroupLayout seventeen[2] = {sixteen, single};
    d.layouts = seventeen;
    d.layoutCount = 2;
    d.debugName = "limits 17 images";
    p = rhi_create_pipeline(&d);
    hit = vkr_test_last_limit();
    LIMIT_CHECK(!p.id && hit && strcmp(hit, "maxPerStageDescriptorSampledImages") == 0,
                "17 sampled images: %s\n", hit ? hit : "not refused by a limit");

    /* textures until the allocation limit refuses one */
    enum { MAX_TRY = 4200 };

    RhiTexture *tex = calloc(MAX_TRY, sizeof(*tex));
    uint32_t made = 0;
    while (tex && made < MAX_TRY) {
        RhiTextureDesc td = {4, 4, 1, RHI_FMT_RGBA8_UNORM, RHI_TEX_SAMPLED, "limits", 0};
        tex[made] = rhi_create_texture(&td);
        if (!tex[made].id) {
            break;
        }
        made++;
    }
    RhiStats st;
    rhi_get_stats(&st);
    hit = vkr_test_last_limit();
    rhi_test_log("limits cell: %u textures made, %llu allocations alive (limit %llu, most %llu, "
                 "%.1f MB)\n",
                 made, (unsigned long long)st.memoryLive, (unsigned long long)st.memoryLimit,
                 (unsigned long long)st.memoryPeak, (double)st.memoryLiveBytes / 1048576.0);
    LIMIT_CHECK(made < MAX_TRY && st.memoryLive == 4096 && st.memoryLimit == 4096 && hit &&
                    strcmp(hit, "maxMemoryAllocationCount") == 0,
                "the allocation limit: %u made, %llu alive, %s\n", made,
                (unsigned long long)st.memoryLive, hit ? hit : "not refused by a limit");
    for (uint32_t i = 0; i < made; i++) {
        rhi_destroy_texture(tex[i]);
    }
    free(tex);
    rhi_destroy_bind_group_layout(one);
    rhi_destroy_bind_group_layout(sixteen);
    rhi_destroy_bind_group_layout(single);
#undef LIMIT_CHECK
    rhi_wait_idle();
    rhi_shutdown();
    return failures + (int)rhi_vk_validation_error_count();
}

static bool envOn(const char *name)
{
    const char *v = getenv(name);
    return v && v[0] && v[0] != '0';
}

/* The pipeline pool (port/rhi/rhi_pipeline_pool.h): RHI_PIPELINE_POOL_MAX
 * pipelines alive at once (the renderer's cache and the headroom for the
 * pipelines made outside it), the first 1100 made one at a time and the
 * rest in batches of 32 (rhi_create_pipelines, as the start-up set), none
 * refused and every id distinct; the 1025th (a slot past 1024) and the
 * last drawn with, each into its half of a target, read
 * back in its colour (the ids resolve to their pipelines); one more past
 * the pool refused and counted (RhiStats pipelinePoolFull), the most alive
 * at once the pool's size, none alive after they are destroyed.  Run once,
 * not again under the fake devices (rhi_vk_nodual, _d24s8, _mali). */
typedef struct PoolVtx {
    float x, y, z;
    uint8_t rgba[4];
    float u, v;
} PoolVtx;

static int poolCell(void)
{
    if (envOn("ICO_VK_FAKE_NO_DUAL") || envOn("ICO_VK_FAKE_D24S8") || envOn("ICO_VK_FAKE_LIMITS")) {
        return 0;
    }
    RhiDeviceDesc dd = {NULL, false, true, "rhi_vk_test pool", NULL};
    if (!rhi_create_backend("vulkan") || !rhi_init(&dd)) {
        rhi_test_log("FAIL pool cell: init\n");
        return 1;
    }
    int failures = 0;
#define POOL_CHECK(cond, ...)                                                                      \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            rhi_test_log("FAIL pool cell: " __VA_ARGS__);                                          \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)
    const RhiShader vs = rhi_create_shader(&(RhiShaderDesc){.stage = RHI_STAGE_VERTEX,
                                                            .bytecode = spv_vs_main,
                                                            .bytecodeSize = sizeof(spv_vs_main),
                                                            .entryPoint = "vs_main",
                                                            .debugName = "pool vs_main"});
    const RhiShader ps = rhi_create_shader(&(RhiShaderDesc){.stage = RHI_STAGE_FRAGMENT,
                                                            .bytecode = spv_ps_color,
                                                            .bytecodeSize = sizeof(spv_ps_color),
                                                            .entryPoint = "ps_color",
                                                            .debugName = "pool ps_color"});
    static const RhiVertexBinding vb = {0, sizeof(PoolVtx), false};
    static const RhiVertexAttr va[3] = {
        {0, 0, RHI_VTX_F32x3, offsetof(PoolVtx, x)},
        {1, 0, RHI_VTX_U8x4_UNORM, offsetof(PoolVtx, rgba)},
        {2, 0, RHI_VTX_F32x2, offsetof(PoolVtx, u)},
    };
    RhiPipelineDesc d;
    memset(&d, 0, sizeof(d));
    d.vertex = vs;
    d.fragment = ps;
    d.vertexBindings = &vb;
    d.vertexBindingCount = 1;
    d.vertexAttrs = va;
    d.vertexAttrCount = 3;
    d.topology = RHI_TOPO_TRIANGLE_LIST;
    d.cullNone = true;
    d.blend[0].writeMask = 0xF;
    d.colorFormats[0] = RHI_FMT_RGBA8_UNORM;
    d.colorCount = 1;
    d.debugName = "pool";
    RhiStats a, b;
    rhi_get_stats(&a);
    const uint32_t cap = (uint32_t)a.pipelinePoolSize, live0 = (uint32_t)a.pipelinesLive;
    POOL_CHECK(vs.id && ps.id, "shaders\n");
    POOL_CHECK(cap == RHI_PIPELINE_POOL_MAX && live0 == 0, "pool size %u (want %d), %u alive\n",
               cap, RHI_PIPELINE_POOL_MAX, live0);
    RhiPipeline *p = calloc(RHI_PIPELINE_POOL_MAX, sizeof(*p));
    uint32_t made = 0, refused = 0;
    if (p && vs.id && ps.id && cap == RHI_PIPELINE_POOL_MAX) {
        for (; made < 1100u; made++) {
            p[made] = rhi_create_pipeline(&d);
            refused += p[made].id == 0;
        }
        RhiPipelineDesc descs[32];
        for (uint32_t i = 0; i < 32u; i++) {
            descs[i] = d;
        }
        while (made < cap) {
            const uint32_t nb = cap - made < 32u ? cap - made : 32u;
            rhi_create_pipelines(descs, nb, &p[made], NULL);
            for (uint32_t i = 0; i < nb; i++) {
                refused += p[made + i].id == 0;
            }
            made += nb;
        }
    }
    uint32_t same = 0;
    for (uint32_t i = 0; i < made; i++) {
        for (uint32_t j = i + 1; j < made && p[i].id; j++) {
            same += p[i].id == p[j].id;
        }
    }
    rhi_get_stats(&b);
    rhi_test_log("pool cell: %u pipelines made (%u refused, %u ids shared), %llu alive, most %llu "
                 "of %llu\n",
                 made, refused, same, (unsigned long long)b.pipelinesLive,
                 (unsigned long long)b.pipelinesPeak, (unsigned long long)b.pipelinePoolSize);
    POOL_CHECK(made == RHI_PIPELINE_POOL_MAX && refused == 0 && same == 0,
               "%u made, %u refused, %u ids shared\n", made, refused, same);
    POOL_CHECK(b.pipelinesLive == cap && b.pipelinesPeak == cap &&
                   b.pipelinePoolFull == a.pipelinePoolFull &&
                   b.pipelineFailures == a.pipelineFailures,
               "%llu alive, most %llu, %llu refused for a full pool, %llu failed\n",
               (unsigned long long)b.pipelinesLive, (unsigned long long)b.pipelinesPeak,
               (unsigned long long)(b.pipelinePoolFull - a.pipelinePoolFull),
               (unsigned long long)(b.pipelineFailures - a.pipelineFailures));
    if (made == RHI_PIPELINE_POOL_MAX && refused == 0) {
        /* one more: the pool refuses it and counts it */
        const RhiPipeline over = rhi_create_pipeline(&d);
        rhi_get_stats(&b);
        POOL_CHECK(over.id == 0 && b.pipelinePoolFull == a.pipelinePoolFull + 1u,
                   "one past the pool: id %u, %llu refused for a full pool\n", over.id,
                   (unsigned long long)(b.pipelinePoolFull - a.pipelinePoolFull));
        rhi_destroy_pipeline(over);
        /* the 1025th and the last pipeline draw: red on the left half of a
           4x2 target, green on the right */
        RhiTexture tgt = rhi_create_texture(&(RhiTextureDesc){
            4, 2, 1, RHI_FMT_RGBA8_UNORM, RHI_TEX_RENDER_TARGET | RHI_TEX_COPY_SRC, "pool", 0});
        RhiBuffer vbuf = rhi_create_buffer(
            &(RhiBufferDesc){12 * sizeof(PoolVtx), RHI_BUF_VERTEX, RHI_MEM_UPLOAD, "pool verts"});
        PoolVtx *v = vbuf.id ? rhi_map_buffer(vbuf) : NULL;
        POOL_CHECK(tgt.id && v, "target or vertex buffer\n");
        if (tgt.id && v) {
            static const float qx[6] = {0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f};
            static const float qy[6] = {1.0f, 1.0f, -1.0f, -1.0f, 1.0f, -1.0f};
            for (int h = 0; h < 2; h++) {
                for (int i = 0; i < 6; i++) {
                    v[h * 6 + i] = (PoolVtx){qx[i] - 1.0f + (float)h,
                                             qy[i],
                                             0.0f,
                                             {h ? 0 : 255, h ? 255 : 0, 0, 255},
                                             0.0f,
                                             0.0f};
                }
            }
            rhi_wait_frame();
            RhiCommandList cl = rhi_begin_commands();
            RhiTextureBarrier pre = {tgt, RHI_STATE_UNDEFINED, RHI_STATE_RENDER_TARGET};
            rhi_cmd_barrier(cl, &pre, 1);
            RhiRenderPassDesc rp = {0};
            rp.color[0].texture = tgt;
            rp.color[0].load = RHI_LOAD_CLEAR;
            rp.colorCount = 1;
            rp.width = 4;
            rp.height = 2;
            rhi_cmd_begin_render_pass(cl, &rp);
            rhi_cmd_set_vertex_buffer(cl, 0, vbuf, 0);
            rhi_cmd_set_pipeline(cl, p[1024]);
            rhi_cmd_draw(cl, 6, 0, 1);
            rhi_cmd_set_pipeline(cl, p[RHI_PIPELINE_POOL_MAX - 1]);
            rhi_cmd_draw(cl, 6, 6, 1);
            rhi_cmd_end_render_pass(cl);
            RhiTextureBarrier post = {tgt, RHI_STATE_RENDER_TARGET, RHI_STATE_COPY_SRC};
            rhi_cmd_barrier(cl, &post, 1);
            rhi_end_commands(cl);
            rhi_submit(cl);
            uint8_t img[4 * 2 * 4];
            uint32_t pitch = 0;
            const bool read = rhi_readback_texture(tgt, RHI_ASPECT_COLOR, img, sizeof(img), &pitch);
            static const uint8_t red[4] = {255, 0, 0, 255}, green[4] = {0, 255, 0, 255};
            POOL_CHECK(read && pitch == 16 && memcmp(&img[0], red, 4) == 0 &&
                           memcmp(&img[1 * 16 + 3 * 4], green, 4) == 0,
                       "the 1025th and the last pipeline's draws: read %d pitch %u, left %u %u %u "
                       "%u, right %u %u %u %u\n",
                       (int)read, pitch, img[0], img[1], img[2], img[3], img[28], img[29], img[30],
                       img[31]);
        }
        rhi_destroy_buffer(vbuf);
        rhi_destroy_texture(tgt);
    }
    for (uint32_t i = 0; i < made; i++) {
        rhi_destroy_pipeline(p[i]);
    }
    free(p);
    rhi_get_stats(&b);
    POOL_CHECK(b.pipelinesLive == 0, "%llu pipelines alive after they were destroyed\n",
               (unsigned long long)b.pipelinesLive);
    rhi_destroy_shader(vs);
    rhi_destroy_shader(ps);
#undef POOL_CHECK
    rhi_wait_idle();
    rhi_shutdown();
    return failures + (int)rhi_vk_validation_error_count();
}

/* A pass with a render area (rhi.h RhiRenderPassDesc.area; vk_cmd.c
 * rhi_cmd_begin_render_pass): on a 16x16 target cleared blue by a pass of
 * its own, a pass loaded with the area (4, 6) 5x3 draws a quad over the
 * whole target in red, after a scissor set to the whole target (the
 * backend cuts it to the area): the area's 15 texels red, every other
 * texel still blue.  The Vulkan specification restricts "the effects of
 * attachment load, store, and multisample resolve operations" to the
 * pixels inside the render area (VkRenderPassBeginInfo, VkRenderingInfo)
 * and asks that all rendering stay inside it ("using scissor if
 * necessary": the cut scissor), so the texels outside keep the
 * first pass's blue on every device, a tile-based one too.  A third pass
 * with the area (10, 0) 6x2 and a CLEAR load to green, no draw: those 12
 * texels green, the rest as the second pass left them (the clear is a
 * load operation: the area only).  An area past the target's edge is cut
 * to it, one that leaves nothing is the whole target (an extent above
 * zero).  Both pass paths: dynamic rendering here, the VkRenderPass under
 * ICO_VK_FAKE_API=1.0 / 1.1 (the rhi_vk_vk10 and rhi_vk_vk11 ctests).  No
 * validation message. */
static int renderAreaCell(void)
{
    RhiDeviceDesc dd = {NULL, false, true, "rhi_vk_test render area", NULL};
    if (!rhi_create_backend("vulkan") || !rhi_init(&dd)) {
        rhi_test_log("FAIL render area cell: init\n");
        return 1;
    }
    int failures = 0;
#define AREA_CHECK(cond, ...)                                                                      \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            rhi_test_log("FAIL render area cell: " __VA_ARGS__);                                   \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)
    const RhiShader vs = rhi_create_shader(&(RhiShaderDesc){.stage = RHI_STAGE_VERTEX,
                                                            .bytecode = spv_vs_main,
                                                            .bytecodeSize = sizeof(spv_vs_main),
                                                            .entryPoint = "vs_main",
                                                            .debugName = "area vs_main"});
    const RhiShader ps = rhi_create_shader(&(RhiShaderDesc){.stage = RHI_STAGE_FRAGMENT,
                                                            .bytecode = spv_ps_color,
                                                            .bytecodeSize = sizeof(spv_ps_color),
                                                            .entryPoint = "ps_color",
                                                            .debugName = "area ps_color"});
    static const RhiVertexBinding vb = {0, sizeof(PoolVtx), false};
    static const RhiVertexAttr va[3] = {
        {0, 0, RHI_VTX_F32x3, offsetof(PoolVtx, x)},
        {1, 0, RHI_VTX_U8x4_UNORM, offsetof(PoolVtx, rgba)},
        {2, 0, RHI_VTX_F32x2, offsetof(PoolVtx, u)},
    };
    RhiPipelineDesc d;
    memset(&d, 0, sizeof(d));
    d.vertex = vs;
    d.fragment = ps;
    d.vertexBindings = &vb;
    d.vertexBindingCount = 1;
    d.vertexAttrs = va;
    d.vertexAttrCount = 3;
    d.topology = RHI_TOPO_TRIANGLE_LIST;
    d.cullNone = true;
    d.blend[0].writeMask = 0xF;
    d.colorFormats[0] = RHI_FMT_RGBA8_UNORM;
    d.colorCount = 1;
    d.debugName = "area";
    const RhiPipeline pipe = vs.id && ps.id ? rhi_create_pipeline(&d) : (RhiPipeline){0};

    enum { AW = 16, AH = 16 };

    RhiTexture tgt = rhi_create_texture(&(RhiTextureDesc){
        AW, AH, 1, RHI_FMT_RGBA8_UNORM, RHI_TEX_RENDER_TARGET | RHI_TEX_COPY_SRC, "area", 0});
    RhiBuffer vbuf = rhi_create_buffer(
        &(RhiBufferDesc){6 * sizeof(PoolVtx), RHI_BUF_VERTEX, RHI_MEM_UPLOAD, "area verts"});
    PoolVtx *v = vbuf.id ? rhi_map_buffer(vbuf) : NULL;
    AREA_CHECK(pipe.id && tgt.id && v, "setup: pipeline %u, target %u, vertices %d\n", pipe.id,
               tgt.id, v != NULL);
    if (pipe.id && tgt.id && v) {
        /* the whole target in red (two triangles over NDC -1..1) */
        static const float qx[6] = {-1.0f, 1.0f, -1.0f, -1.0f, 1.0f, 1.0f};
        static const float qy[6] = {1.0f, 1.0f, -1.0f, -1.0f, 1.0f, -1.0f};
        for (int i = 0; i < 6; i++) {
            v[i] = (PoolVtx){qx[i], qy[i], 0.0f, {255, 0, 0, 255}, 0.0f, 0.0f};
        }
        RhiCommandList cl = rhi_begin_commands();
        RhiTextureBarrier pre = {tgt, RHI_STATE_UNDEFINED, RHI_STATE_RENDER_TARGET};
        rhi_cmd_barrier(cl, &pre, 1);
        RhiRenderPassDesc rp = {0};
        rp.color[0].texture = tgt;
        rp.color[0].load = RHI_LOAD_CLEAR;
        rp.color[0].clear[2] = 1.0f; /* blue */
        rp.color[0].clear[3] = 1.0f;
        rp.colorCount = 1;
        rp.width = AW;
        rp.height = AH;
        rhi_cmd_begin_render_pass(cl, &rp); /* the whole target blue */
        rhi_cmd_end_render_pass(cl);
        rp.color[0].load = RHI_LOAD_LOAD;
        rp.area = (RhiRect){4, 6, 5, 3};
        rhi_cmd_begin_render_pass(cl, &rp);
        rhi_cmd_set_scissor(cl, &(RhiRect){0, 0, AW, AH}); /* cut to the area */
        rhi_cmd_set_vertex_buffer(cl, 0, vbuf, 0);
        rhi_cmd_set_pipeline(cl, pipe);
        rhi_cmd_draw(cl, 6, 0, 1);
        rhi_cmd_end_render_pass(cl);
        rp.color[0].load = RHI_LOAD_CLEAR;
        rp.color[0].clear[1] = 1.0f; /* green */
        rp.color[0].clear[2] = 0.0f;
        rp.area = (RhiRect){10, 0, 40, 2}; /* past the right edge: cut to 6 wide */
        rhi_cmd_begin_render_pass(cl, &rp);
        rhi_cmd_end_render_pass(cl);
        RhiTextureBarrier post = {tgt, RHI_STATE_RENDER_TARGET, RHI_STATE_COPY_SRC};
        rhi_cmd_barrier(cl, &post, 1);
        rhi_end_commands(cl);
        rhi_submit(cl);
        static uint8_t img[AW * AH * 4];
        uint32_t pitch = 0;
        const bool read = rhi_readback_texture(tgt, RHI_ASPECT_COLOR, img, sizeof(img), &pitch);
        AREA_CHECK(read && pitch == AW * 4, "readback %d, pitch %u\n", (int)read, pitch);
        if (read && pitch == AW * 4) {
            static const uint8_t red[4] = {255, 0, 0, 255}, blue[4] = {0, 0, 255, 255},
                                 green[4] = {0, 255, 0, 255};
            uint32_t bad = 0, nRed = 0, nGreen = 0, nBlue = 0;
            for (uint32_t y = 0; y < AH; y++) {
                for (uint32_t x = 0; x < AW; x++) {
                    const bool inRed = x >= 4 && x < 9 && y >= 6 && y < 9;
                    const bool inGreen = x >= 10 && y < 2;
                    const uint8_t *want = inGreen ? green : inRed ? red : blue;
                    const uint8_t *got = &img[y * pitch + x * 4];
                    if (memcmp(got, want, 4) != 0) {
                        if (bad++ < 4) {
                            rhi_test_log("render area cell: texel (%u,%u) %u %u %u %u, want %u %u "
                                         "%u %u\n",
                                         x, y, got[0], got[1], got[2], got[3], want[0], want[1],
                                         want[2], want[3]);
                        }
                    } else {
                        nRed += inRed;
                        nGreen += inGreen;
                        nBlue += !inRed && !inGreen;
                    }
                }
            }
            rhi_test_log("render area cell: %u red (the area's draw), %u green (the area's clear), "
                         "%u blue (outside both), %u wrong\n",
                         nRed, nGreen, nBlue, bad);
            AREA_CHECK(bad == 0 && nRed == 15 && nGreen == 12,
                       "%u texels wrong; want 15 red inside the drawn area, 12 green inside the "
                       "cleared one, the rest blue\n",
                       bad);
        }
    }
    rhi_wait_idle();
    rhi_destroy_buffer(vbuf);
    rhi_destroy_texture(tgt);
    rhi_destroy_pipeline(pipe);
    rhi_destroy_shader(vs);
    rhi_destroy_shader(ps);
#undef AREA_CHECK
    rhi_shutdown();
    return failures + (int)rhi_vk_validation_error_count();
}

/* The occlusion queries (rhi.h rhi_cmd_begin_occlusion, vk_cmd.c): on an
 * 8x8 target with a depth cleared to 0 and a GEQUAL test with writes, a
 * full quad at depth 0.5 (query 0), the same quad at 0.25 behind it (query
 * 1) and at 0.75 in front (query 2): 64, 0 and 64 samples; an index not
 * begun reads RHI_OCCLUSION_NONE, a begin outside a pass is dropped, and
 * the read says 3 indices.  Twice: the first frame's pool is made and reset
 * at the first begin (inside the pass, a one-time submit), the second
 * frame's reset in the slot's first list.  Then again under
 * ICO_VK_DEPTH_ALWAYS=1 (vk_cmd.c: every depth test passes, the
 * measurement's run without the depth): 64, 64 and 64.  Then once more
 * with the pools made beforehand for 4 queries (rhi_occlusion_prepare:
 * outside any recording; each slot resets 4): the same counts, and query 5
 * begun in the first frame, past the 4, dropped (RHI_OCCLUSION_NONE, the
 * read still 3).  No validation message. */
static void testSetEnv(const char *name, const char *value)
{
#ifdef _WIN32
    _putenv_s(name, value ? value : "");
#else
    if (value) {
        setenv(name, value, 1);
    } else {
        unsetenv(name);
    }
#endif
}

static int occlusionRun(bool always, uint32_t prepare)
{
    RhiDeviceDesc dd = {NULL, false, true, "rhi_vk_test occlusion", NULL};
    if (!rhi_create_backend("vulkan") || !rhi_init(&dd)) {
        rhi_test_log("FAIL occlusion cell: init\n");
        return 1;
    }
    int failures = 0;
#define OCC_CHECK(cond, ...)                                                                       \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            rhi_test_log("FAIL occlusion cell: " __VA_ARGS__);                                     \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)
    OCC_CHECK(rhi_occlusion_supported(), "not supported on Vulkan\n");
    if (prepare) {
        OCC_CHECK(rhi_occlusion_prepare(prepare), "the pools not made for %u\n", prepare);
        OCC_CHECK(rhi_occlusion_prepare(prepare), "a second prepare refused\n");
    }
    const RhiShader vs = rhi_create_shader(&(RhiShaderDesc){.stage = RHI_STAGE_VERTEX,
                                                            .bytecode = spv_vs_main,
                                                            .bytecodeSize = sizeof(spv_vs_main),
                                                            .entryPoint = "vs_main",
                                                            .debugName = "occ vs_main"});
    const RhiShader ps = rhi_create_shader(&(RhiShaderDesc){.stage = RHI_STAGE_FRAGMENT,
                                                            .bytecode = spv_ps_color,
                                                            .bytecodeSize = sizeof(spv_ps_color),
                                                            .entryPoint = "ps_color",
                                                            .debugName = "occ ps_color"});
    static const RhiVertexBinding vb = {0, sizeof(PoolVtx), false};
    static const RhiVertexAttr va[3] = {
        {0, 0, RHI_VTX_F32x3, offsetof(PoolVtx, x)},
        {1, 0, RHI_VTX_U8x4_UNORM, offsetof(PoolVtx, rgba)},
        {2, 0, RHI_VTX_F32x2, offsetof(PoolVtx, u)},
    };
    RhiPipelineDesc d;
    memset(&d, 0, sizeof(d));
    d.vertex = vs;
    d.fragment = ps;
    d.vertexBindings = &vb;
    d.vertexBindingCount = 1;
    d.vertexAttrs = va;
    d.vertexAttrCount = 3;
    d.topology = RHI_TOPO_TRIANGLE_LIST;
    d.cullNone = true;
    d.blend[0].writeMask = 0xF;
    d.colorFormats[0] = RHI_FMT_RGBA8_UNORM;
    d.colorCount = 1;
    d.depthFormat = RHI_FMT_D32F_S8;
    d.depthStencil.depthTest = true;
    d.depthStencil.depthWrite = true;
    d.depthStencil.depthCompare = RHI_CMP_GEQUAL;
    d.debugName = "occlusion";
    const RhiPipeline pipe = vs.id && ps.id ? rhi_create_pipeline(&d) : (RhiPipeline){0};
    const RhiTexture col = rhi_create_texture(
        &(RhiTextureDesc){8, 8, 1, RHI_FMT_RGBA8_UNORM, RHI_TEX_RENDER_TARGET, "occ colour", 0});
    const RhiTexture dep = rhi_create_texture(
        &(RhiTextureDesc){8, 8, 1, RHI_FMT_D32F_S8, RHI_TEX_DEPTH_STENCIL, "occ depth", 0});
    const RhiBuffer vbuf = rhi_create_buffer(
        &(RhiBufferDesc){18 * sizeof(PoolVtx), RHI_BUF_VERTEX, RHI_MEM_UPLOAD, "occ verts"});
    PoolVtx *v = vbuf.id ? rhi_map_buffer(vbuf) : NULL;
    OCC_CHECK(pipe.id && col.id && dep.id && v, "setup\n");
    if (pipe.id && col.id && dep.id && v) {
        /* three full quads at depth 0.5, 0.25 and 0.75 */
        static const float qx[6] = {-1.0f, 1.0f, -1.0f, -1.0f, 1.0f, 1.0f};
        static const float qy[6] = {1.0f, 1.0f, -1.0f, -1.0f, 1.0f, -1.0f};
        static const float qz[3] = {0.5f, 0.25f, 0.75f};
        for (int q = 0; q < 3; q++) {
            for (int i = 0; i < 6; i++) {
                v[q * 6 + i] = (PoolVtx){qx[i], qy[i], qz[q], {255, 255, 255, 255}, 0.0f, 0.0f};
            }
        }
        RhiState colState = RHI_STATE_UNDEFINED, depState = RHI_STATE_UNDEFINED;
        for (int round = 0; round < 2; round++) {
            rhi_wait_frame();
            const uint32_t slot = rhi_frame_slot();
            RhiCommandList cl = rhi_begin_commands();
            const RhiTextureBarrier pre[2] = {{col, colState, RHI_STATE_RENDER_TARGET},
                                              {dep, depState, RHI_STATE_DEPTH_WRITE}};
            rhi_cmd_barrier(cl, pre, 2);
            colState = RHI_STATE_RENDER_TARGET;
            depState = RHI_STATE_DEPTH_WRITE;
            rhi_cmd_begin_occlusion(cl, 7); /* outside a pass: dropped */
            rhi_cmd_end_occlusion(cl, 7);
            RhiRenderPassDesc rp = {0};
            rp.color[0].texture = col;
            rp.color[0].load = RHI_LOAD_CLEAR;
            rp.colorCount = 1;
            rp.depth.texture = dep;
            rp.depth.depthLoad = RHI_LOAD_CLEAR;
            rp.depth.stencilLoad = RHI_LOAD_CLEAR;
            rp.depth.clearDepth = 0.0f;
            rp.width = rp.height = 8;
            rhi_cmd_begin_render_pass(cl, &rp);
            rhi_cmd_set_vertex_buffer(cl, 0, vbuf, 0);
            rhi_cmd_set_pipeline(cl, pipe);
            for (uint32_t q = 0; q < 3; q++) {
                rhi_cmd_begin_occlusion(cl, q);
                rhi_cmd_draw(cl, 6, q * 6u, 1);
                rhi_cmd_end_occlusion(cl, q);
            }
            if (prepare && round == 0) {
                /* past the prepared range: dropped */
                rhi_cmd_begin_occlusion(cl, prepare + 1u);
                rhi_cmd_draw(cl, 6, 0, 1);
                rhi_cmd_end_occlusion(cl, prepare + 1u);
            }
            rhi_cmd_end_render_pass(cl);
            rhi_end_commands(cl);
            rhi_submit(cl);
            /* the slot's counts once rhi_wait_frame recycles it */
            for (uint32_t k = 0; k < RHI_FRAMES_IN_FLIGHT; k++) {
                rhi_wait_frame();
                if (rhi_frame_slot() == slot) {
                    break;
                }
            }
            uint64_t got[8];
            for (int i = 0; i < 8; i++) {
                got[i] = 12345u;
            }
            const uint32_t n = rhi_read_occlusion(got, 8);
            const uint64_t behind = always ? 64u : 0u;
            rhi_test_log("occlusion cell%s, frame %d: %u read: in front of nothing %llu, behind "
                         "%llu, in front %llu\n",
                         always ? " (ICO_VK_DEPTH_ALWAYS)" : "", round, n,
                         (unsigned long long)got[0], (unsigned long long)got[1],
                         (unsigned long long)got[2]);
            OCC_CHECK(n == 3u && got[0] == 64u && got[1] == behind && got[2] == 64u,
                      "frame %d%s: %u read, %llu %llu %llu (want 3 read, 64 %llu 64)\n", round,
                      always ? " (ICO_VK_DEPTH_ALWAYS)" : "", n, (unsigned long long)got[0],
                      (unsigned long long)got[1], (unsigned long long)got[2],
                      (unsigned long long)behind);
            OCC_CHECK(got[7] == 12345u, "frame %d: index 7 written past the count read\n", round);
            if (prepare) {
                OCC_CHECK(got[prepare + 1u] == 12345u,
                          "frame %d: the query past the prepared %u was read\n", round, prepare);
            }
        }
        /* a frame without queries reads none */
        rhi_wait_frame();
        RhiCommandList cl = rhi_begin_commands();
        rhi_end_commands(cl);
        rhi_submit(cl);
        const uint32_t slot = rhi_frame_slot();
        for (uint32_t k = 0; k < RHI_FRAMES_IN_FLIGHT; k++) {
            rhi_wait_frame();
            if (rhi_frame_slot() == slot) {
                break;
            }
        }
        uint64_t none[4];
        OCC_CHECK(rhi_read_occlusion(none, 4) == 0u, "a frame without queries read some\n");
    }
    rhi_wait_idle();
    rhi_destroy_buffer(vbuf);
    rhi_destroy_texture(col);
    rhi_destroy_texture(dep);
    rhi_destroy_pipeline(pipe);
    rhi_destroy_shader(vs);
    rhi_destroy_shader(ps);
#undef OCC_CHECK
    rhi_shutdown();
    return failures + (int)rhi_vk_validation_error_count();
}

static int occlusionCell(void)
{
    int failures = occlusionRun(false, 0);
    testSetEnv("ICO_VK_DEPTH_ALWAYS", "1");
    failures += occlusionRun(true, 0);
    testSetEnv("ICO_VK_DEPTH_ALWAYS", NULL);
    failures += occlusionRun(false, 4);
    return failures;
}

/* The submission sync (vk_sync.c): the kind in use is the timeline
 * semaphore, or the fence ring under ICO_VK_FAKE_API=1.1 and =1.0 (ctests
 * rhi_vk_vk11, rhi_vk_vk10); then three frames of 8 command lists each (24 submissions,
 * three times around the ring of 8: slots taken again while their frame's
 * slot is still in flight, waits for numbers whose fence slot holds a
 * later one), each list clearing a 4x4 target to its own colour, and a
 * readback: the last list's colour, every submission counted
 * (rhi_gpu_progress: 25 more submitted) and all of them seen finished
 * after the readback's wait; no validation message. */
static int syncCell(void)
{
    const char *api = getenv("ICO_VK_FAKE_API");
    const bool vk10 = api && (strcmp(api, "1.0") == 0 || strcmp(api, "1.0bare") == 0);
    const bool fences = api && (strcmp(api, "1.1") == 0 || vk10);
    RhiDeviceDesc dd = {NULL, false, true, "rhi_vk_test sync", NULL};
    if (!rhi_create_backend("vulkan") || !rhi_init(&dd)) {
        rhi_test_log("FAIL sync cell: init\n");
        return 1;
    }
    int failures = 0;
#define SYNC_CHECK(cond, ...)                                                                      \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            rhi_test_log("FAIL sync cell: " __VA_ARGS__);                                          \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)
    const char *kind = vkr_test_sync_kind();
    SYNC_CHECK(strcmp(kind, fences ? "fences" : "timeline") == 0, "sync %s (want %s)\n", kind,
               fences ? "fences" : "timeline");
    /* ICO_VK_FAKE_API=1.0 (issue 158): the device used at Vulkan 1.0
     * (VK_MAKE_API_VERSION(0, 1, 0, 0) = 1 << 22) on the VkRenderPass path,
     * the UINT views with their usage structure (lavapipe offers
     * VK_KHR_maintenance2); =1.1 at 1.1 */
    if (vk10) {
        const bool bare = strcmp(api, "1.0bare") == 0;
        SYNC_CHECK(vkr_test_api_version() == (1u << 22), "Vulkan version 0x%x (want 1.0)\n",
                   (unsigned)vkr_test_api_version());
        SYNC_CHECK(vkr_test_legacy_passes(), "dynamic rendering on a Vulkan 1.0 device\n");
        SYNC_CHECK(vkr_test_view_usage(), "no VK_KHR_maintenance2 on lavapipe\n");
        /* =1.0bare: no extended queries, and the device still made */
        SYNC_CHECK(vkr_test_props2() == !bare, "extended queries %d (want %d)\n",
                   (int)vkr_test_props2(), (int)!bare);
    } else if (api && strcmp(api, "1.1") == 0) {
        SYNC_CHECK((vkr_test_api_version() >> 12) == (1u << 10 | 1u),
                   "Vulkan version 0x%x (want 1.1)\n", (unsigned)vkr_test_api_version());
    }
    RhiTexture tgt = rhi_create_texture(&(RhiTextureDesc){
        4, 4, 1, RHI_FMT_RGBA8_UNORM, RHI_TEX_RENDER_TARGET | RHI_TEX_COPY_SRC, "sync", 0});
    SYNC_CHECK(tgt.id != 0, "target\n");
    RhiGpuProgress p0, p1;
    rhi_gpu_progress(&p0);
    uint32_t made = 0;
    uint8_t last[4] = {0, 0, 0, 0};
    for (uint32_t frame = 0; frame < 3u && tgt.id; frame++) {
        rhi_wait_frame();
        for (uint32_t k = 0; k < 8u; k++) {
            const uint32_t n = frame * 8u + k;
            RhiCommandList cl = rhi_begin_commands();
            RhiTextureBarrier pre = {tgt, n == 0 ? RHI_STATE_UNDEFINED : RHI_STATE_COPY_SRC,
                                     RHI_STATE_RENDER_TARGET};
            rhi_cmd_barrier(cl, &pre, 1);
            RhiRenderPassDesc rp = {0};
            rp.color[0].texture = tgt;
            rp.color[0].load = RHI_LOAD_CLEAR;
            /* exact in UNORM8: n * 10 / 255 */
            last[0] = (uint8_t)(n * 10u);
            last[1] = (uint8_t)(255u - n * 10u);
            last[2] = (uint8_t)(n & 1u ? 255u : 0u);
            last[3] = 255u;
            for (int c = 0; c < 4; c++) {
                rp.color[0].clear[c] = (float)last[c] / 255.0f;
            }
            rp.colorCount = 1;
            rp.width = rp.height = 4;
            rhi_cmd_begin_render_pass(cl, &rp);
            rhi_cmd_end_render_pass(cl);
            RhiTextureBarrier post = {tgt, RHI_STATE_RENDER_TARGET, RHI_STATE_COPY_SRC};
            rhi_cmd_barrier(cl, &post, 1);
            rhi_end_commands(cl);
            rhi_submit(cl);
            made++;
        }
    }
    uint8_t img[4 * 4 * 4];
    uint32_t pitch = 0;
    const bool read =
        tgt.id && rhi_readback_texture(tgt, RHI_ASPECT_COLOR, img, sizeof(img), &pitch);
    rhi_gpu_progress(&p1);
    rhi_test_log("sync cell: %s, %u lists submitted, %llu submissions (%llu finished), %u waits "
                 "for a fence slot\n",
                 kind, made, (unsigned long long)(p1.submitted - p0.submitted),
                 (unsigned long long)p1.finished, vkr_test_sync_recycle_waits());
    SYNC_CHECK(made == 24u && read && pitch == 16u && memcmp(&img[0], last, 4) == 0 &&
                   memcmp(&img[15 * 4], last, 4) == 0,
               "%u lists, read %d pitch %u, %u %u %u %u (want %u %u %u %u)\n", made, (int)read,
               pitch, img[0], img[1], img[2], img[3], last[0], last[1], last[2], last[3]);
    SYNC_CHECK(p1.submitted - p0.submitted == 25u && p1.finished == p1.submitted &&
                   p1.waitingFor == 0,
               "%llu submitted (want 25), %llu finished of %llu, waiting for %llu\n",
               (unsigned long long)(p1.submitted - p0.submitted), (unsigned long long)p1.finished,
               (unsigned long long)p1.submitted, (unsigned long long)p1.waitingFor);
    SYNC_CHECK(fences || vkr_test_sync_recycle_waits() == 0,
               "%u fence slot waits on the timeline\n", vkr_test_sync_recycle_waits());
    rhi_destroy_texture(tgt);
#undef SYNC_CHECK
    rhi_wait_idle();
    rhi_shutdown();
    return failures + (int)rhi_vk_validation_error_count();
}

/* the CPU's clock as the backend reads it (vk_device.c vkr_now_ns) */
static uint64_t clockNowNs(void)
{
#ifdef _WIN32
    LARGE_INTEGER f, c;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return (uint64_t)((double)c.QuadPart * 1e9 / (double)f.QuadPart);
#else
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000ull + (uint64_t)t.tv_nsec;
#endif
}

/* The recycled slot's clock (rhi.h rhi_read_timestamp_clock, vk_tsclock.c;
 * issue 123).  Slot a's first use: stamps 0 and 1 around clears of a
 * 1024x1024 target; slot b one light list; then slot a again, its first
 * list (the slot's query reset and stamp 0) held on the host
 * (vkr_test_hold_next_submit) and released by another thread 150 ms later,
 * stamp 1 in a second list.  The recycle's wait for that use blocks while
 * the GPU runs none of it, the slot's results still its first use's: the
 * trace's first point holds both stamps, stale (the previous use's first
 * value), and the longest still stretch is stale with both; nothing fell
 * after the slot's own results came (no second run); the use's two
 * submissions and their times before the wait, both stamps recorded and
 * written in the end; with calibrated clocks (where offered: lavapipe's
 * VK_EXT_calibrated_timestamps) the pair read after the wait and stamp 0
 * placed after the release and before the wait's end.  On the fence path
 * (ICO_VK_FAKE_API=1.1 and =1.0) there is no hold: the rest is checked. */
static void clockList(uint32_t stampA, uint32_t stampB, RhiTexture heavy, uint32_t passes,
                      RhiState *state, RhiCommandList *out)
{
    RhiCommandList cl = rhi_begin_commands();
    if (stampA != UINT32_MAX) {
        rhi_cmd_write_timestamp(cl, stampA);
    }
    for (uint32_t k = 0; k < passes; k++) {
        RhiTextureBarrier pre = {heavy, *state, RHI_STATE_RENDER_TARGET};
        rhi_cmd_barrier(cl, &pre, 1);
        *state = RHI_STATE_RENDER_TARGET;
        RhiRenderPassDesc rp = {0};
        rp.color[0].texture = heavy;
        rp.color[0].load = RHI_LOAD_CLEAR;
        rp.color[0].clear[0] = (float)(k & 1u);
        rp.color[0].clear[3] = 1.0f;
        rp.colorCount = 1;
        rp.width = rp.height = 1024;
        rhi_cmd_begin_render_pass(cl, &rp);
        rhi_cmd_end_render_pass(cl);
    }
    if (stampB != UINT32_MAX) {
        rhi_cmd_write_timestamp(cl, stampB);
    }
    rhi_end_commands(cl);
    *out = cl;
}

static void clockSleepMs(unsigned ms)
{
#ifdef _WIN32
    Sleep(ms);
#else
    struct timespec t = {(time_t)(ms / 1000u), (long)(ms % 1000u) * 1000000L};
    nanosleep(&t, NULL);
#endif
}

static uint64_t s_releaseNs;

static void clockRelease(void *arg)
{
    (void)arg;
    clockSleepMs(150);
    s_releaseNs = clockNowNs();
    if (!vkr_test_release_hold()) {
        rhi_test_log("FAIL clock cell: the hold not released\n");
    }
}

static int clockCell(void)
{
    RhiDeviceDesc dd = {NULL, false, true, "rhi_vk_test clock", NULL};
    if (!rhi_create_backend("vulkan") || !rhi_init(&dd)) {
        rhi_test_log("FAIL clock cell: init\n");
        return 1;
    }
    int failures = 0;
#define CLK_CHECK(cond, ...)                                                                       \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            rhi_test_log("FAIL clock cell: " __VA_ARGS__);                                         \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)
    if (!rhi_timestamps_supported()) {
        rhi_test_log("clock cell: no timestamps on this device: skipped\n");
        rhi_shutdown();
        return 0;
    }
    RhiTexture heavy = rhi_create_texture(&(RhiTextureDesc){
        1024, 1024, 1, RHI_FMT_RGBA8_UNORM, RHI_TEX_RENDER_TARGET, "clock heavy", 0});
    CLK_CHECK(heavy.id != 0, "target\n");
    RhiState state = RHI_STATE_UNDEFINED;
    RhiTimestampClock c;
    RhiCommandList l1, l2;
    /* slot a, its first use */
    rhi_wait_frame();
    clockList(0, 1, heavy, 8, &state, &l1);
    rhi_submit(l1);
    /* slot b, no stamps: its recycle reads no query (on lavapipe a query
       read waits for the queue, the held submission's included) */
    rhi_wait_frame();
    clockList(UINT32_MAX, UINT32_MAX, heavy, 1, &state, &l1);
    rhi_submit(l1);
    /* slot a again (its first use recycled): the clears before its reset */
    rhi_wait_frame();
    CLK_CHECK(rhi_read_timestamp_clock(&c) && c.submits == 1 && rhi_ts_has(c.available, 0) &&
                  rhi_ts_has(c.available, 1),
              "the first use: %u submissions, stamps %d %d\n", c.submits,
              (int)rhi_ts_has(c.available, 0), (int)rhi_ts_has(c.available, 1));
    clockList(0, UINT32_MAX, heavy, 2, &state, &l1); /* the slot's reset, stamp 0 */
    clockList(UINT32_MAX, 1, heavy, 0, &state, &l2);
    const uint64_t t0 = clockNowNs();
    const bool held = vkr_test_hold_next_submit();
    s_releaseNs = 0;
    rhi_submit(l1);
    rhi_submit(l2);
    IcoThread *rel = held ? ico_thread_create(clockRelease, NULL) : NULL;
    CLK_CHECK(!held || rel != NULL, "the release thread\n");
    rhi_wait_frame(); /* slot b */
    rhi_wait_frame(); /* slot a: the wait for its second use */
    const uint64_t t1 = clockNowNs();
    if (rel != NULL) {
        ico_thread_join(rel);
    }
    vkr_test_hold_destroy();
    CLK_CHECK(rhi_read_timestamp_clock(&c), "no clock\n");
    const double waitMs = c.waitBeginNs ? (double)(c.waitEndNs - c.waitBeginNs) / 1e6 : 0.0;
    rhi_test_log("clock cell: waited %.1f ms, %u trace points (%u more), first %u available "
                 "stale %u, still %.1f ms (stale %d), again %d, calibrated %d (deviation %llu "
                 "ns), %u valid bits\n",
                 waitMs, c.traceN, c.traceMore, c.traceN ? (unsigned)c.trace[0].avail : 0u,
                 c.traceN ? (unsigned)c.trace[0].stale : 0u, (double)c.stillUs / 1e3,
                 (int)c.stillStale, (int)c.again, (int)c.calibrated,
                 (unsigned long long)c.deviationNs, c.validBits);
    CLK_CHECK(c.submits == 2 && c.firstSubmitNs >= t0 && c.lastSubmitNs >= c.firstSubmitNs &&
                  c.lastSubmitNs <= t1,
              "%u submissions (want 2), times %llu .. %llu outside %llu .. %llu\n", c.submits,
              (unsigned long long)c.firstSubmitNs, (unsigned long long)c.lastSubmitNs,
              (unsigned long long)t0, (unsigned long long)t1);
    CLK_CHECK(rhi_ts_has(c.recorded, 0) && rhi_ts_has(c.recorded, 1) &&
                  rhi_ts_has(c.available, 0) && rhi_ts_has(c.available, 1) && !c.again,
              "stamps recorded %d %d written %d %d, again %d\n", (int)rhi_ts_has(c.recorded, 0),
              (int)rhi_ts_has(c.recorded, 1), (int)rhi_ts_has(c.available, 0),
              (int)rhi_ts_has(c.available, 1), (int)c.again);
    uint64_t ts[2] = {0, 0};
    CLK_CHECK(rhi_read_timestamps(ts, 2) == 2 && ts[1] >= ts[0], "stamps %llu %llu\n",
              (unsigned long long)ts[0], (unsigned long long)ts[1]);
    if (c.calibrated) {
        /* stamp 0 after the release (the submit without a hold), and before
           the pair (read after the wait) */
        const double at0 = (double)c.cpuNs - (double)(c.gpuNs - ts[0]);
        const double from = (double)(s_releaseNs ? s_releaseNs : c.firstSubmitNs) - 1e6;
        CLK_CHECK(c.cpuNs <= t1 && c.gpuNs >= ts[1] &&
                      (c.waitEndNs == 0 || c.cpuNs >= c.waitEndNs) && at0 >= from &&
                      at0 <= (double)c.cpuNs + 1e6,
                  "calibrated pair %llu / %llu, stamp 0 at %.0f outside %.0f .. the pair\n",
                  (unsigned long long)c.gpuNs, (unsigned long long)c.cpuNs, at0, from);
    }
    CLK_CHECK(!held || waitMs >= 100.0, "a held wait of %.1f ms (the release after 150 ms)\n",
              waitMs);
    /* the single wait (rhi_tile_rule.h: a tile-based phone GPU or two lost
       starts; rhi_vk_clock_arm fakes Arm's vendor id): one
       wait, no trace, no calibrated pair; ICO_TEST_POLLED_WANT (1 or 0)
       names the wait the device must run */
    const bool polled = rhi_limits()->polledWait;
    const char *pw = getenv("ICO_TEST_POLLED_WANT");
    CLK_CHECK(!pw || !pw[0] || (pw[0] != '0') == polled, "the %s wait (%s), %s wanted\n",
              polled ? "polled" : "single", rhi_limits()->waitWords ? rhi_limits()->waitWords : "?",
              pw ? pw : "");
    if (!polled) {
        CLK_CHECK(c.traceN == 0 && c.traceMore == 0 && !c.calibrated && !c.again,
                  "the single wait: %u trace points, calibrated %d, again %d (none wanted)\n",
                  c.traceN, (int)c.calibrated, (int)c.again);
        rhi_test_log("clock cell: the single wait (%s): no trace, no calibrated pair\n",
                     rhi_limits()->waitWords ? rhi_limits()->waitWords : "?");
    } else if (waitMs >= (double)RHI_TS_TRACE_AFTER_MS + 2.0 * RHI_TS_TRACE_STEP_MS) {
        /* a read that does not wait (a phone's driver): the first point
           before the release holds the first use's stamps, stale, and the
           still stretch is theirs; lavapipe's read waits for the queue, so
           its one point comes after the release, the use's own */
        const bool early = c.traceN >= 1 && c.trace[0].atUs < 140000u;
        CLK_CHECK(c.traceN >= 1 && c.trace[0].avail == 2 && c.trace[0].firstNs != 0 &&
                      c.trace[0].atUs >= RHI_TS_TRACE_AFTER_MS * 1000u &&
                      c.trace[0].stale == (early ? 1u : 0u),
                  "trace %u points, the first %u available stale %u at %u us\n", c.traceN,
                  c.traceN ? (unsigned)c.trace[0].avail : 0u,
                  c.traceN ? (unsigned)c.trace[0].stale : 0u, c.traceN ? c.trace[0].atUs : 0u);
        CLK_CHECK(!early || (c.stillUs > 0 && c.stillStale && c.stillAvail == 2),
                  "still %u us with %u available, stale %d\n", c.stillUs, c.stillAvail,
                  (int)c.stillStale);
    } else {
        rhi_test_log("clock cell: the wait did not pass %u ms: the trace not checked\n",
                     (unsigned)RHI_TS_TRACE_AFTER_MS);
    }
    rhi_destroy_texture(heavy);
#undef CLK_CHECK
    rhi_wait_idle();
    rhi_shutdown();
    return failures + (int)rhi_vk_validation_error_count();
}

/* rhi_wait_submitted (rhi.h; the submit thread's wait before its present,
 * port/render/rd_submit_thread.h "the GPU's end first").  A finished list:
 * true at once.  A list held on the host (vkr_test_hold_next_submit) is
 * waited for on another thread, as the submit thread does: while it blocks
 * rhi_gpu_progress names that submission, unfinished, with a wait time
 * that grows (the GPU hang limit's input, port/platform/gpu_hang.h: one
 * submission's wait counted while it is not finished), still after this
 * thread's own fence wait for a finished slot came and went beside it
 * (rhi_wait_frame, the recording thread's); it returns true only after the
 * release 150 ms in, and the progress then shows it finished and no wait.
 * The samples' wait (rhi_wait_value_ns, the GPU's end first's verdict):
 * rhi_last_submitted names the list just submitted; a finished one and
 * value 0 return 0 at once; a held one is waited for on another thread
 * (seen by the watchdog as rhi_wait_submitted's), returns 0 only after the
 * release with the time it blocked, and while it blocks this thread
 * submits the next list on the other slot (the ahead order's shape: the
 * wait on a third thread beside a submit), which lands with the next
 * number, leaves the wait and the watchdog's view on the held one, and
 * finishes after the release; a forced VK_NOT_READY comes back as
 * it is (1: the submit thread's sample then counts unknown, never a class,
 * rd_submit_queue_test), the device not lost, and the next wait is 0.
 * A wait that reports the device lost (vkr_test_force_wait_result) returns
 * false, the device lost and the failed wait's submission noted; a wait
 * after it makes none.  On the fence sync (ICO_VK_FAKE_API=1.1, 1.0: the
 * slots not apart) both waits return at once with none made. */
static int s_wsDone;
static bool s_wsResult;
static uint64_t s_wsEndNs;
static uint64_t s_wvValue, s_wvNs, s_wvNext;
static int32_t s_wvResult;

static void wsWait(void *arg)
{
    (void)arg;
    s_wsResult = rhi_wait_submitted();
    s_wsEndNs = clockNowNs();
    __atomic_store_n(&s_wsDone, 1, __ATOMIC_RELEASE);
}

static void wvWait(void *arg)
{
    (void)arg;
    s_wvResult = rhi_wait_value_ns(s_wvValue, &s_wvNs);
    s_wsEndNs = clockNowNs();
    __atomic_store_n(&s_wsDone, 1, __ATOMIC_RELEASE);
}

/* The other thread's wait seen begun by the watchdog's view (waitingFor the
 * value), or ended, within 5 s: the times asked of a held wait below are
 * counted from the wait's begin, so the thread's start (tens of ms late on a
 * loaded host: the cell once read 37.3 ms of the 40 wanted after a 60 ms
 * sleep) is not part of them */
static void wsWaitBegun(uint64_t value)
{
    for (int i = 0; i < 5000; i++) {
        RhiGpuProgress p;
        rhi_gpu_progress(&p);
        if (p.waitingFor == value || __atomic_load_n(&s_wsDone, __ATOMIC_ACQUIRE)) {
            return;
        }
        clockSleepMs(1);
    }
}

static int waitSubmittedCell(void)
{
    RhiDeviceDesc dd = {NULL, false, true, "rhi_vk_test wait submitted", NULL};
    if (!rhi_create_backend("vulkan") || !rhi_init(&dd)) {
        rhi_test_log("FAIL wait submitted cell: init\n");
        return 1;
    }
    int failures = 0;
#define WS_CHECK(cond, ...)                                                                        \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            rhi_test_log("FAIL wait submitted cell: " __VA_ARGS__);                                \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)
    RhiTexture heavy = rhi_create_texture(&(RhiTextureDesc){
        1024, 1024, 1, RHI_FMT_RGBA8_UNORM, RHI_TEX_RENDER_TARGET, "wait submitted", 0});
    WS_CHECK(heavy.id != 0, "target\n");
    RhiState state = RHI_STATE_UNDEFINED;
    RhiCommandList l;
    RhiGpuProgress p;
    rhi_wait_frame(); /* slot a: one list, finished */
    clockList(UINT32_MAX, UINT32_MAX, heavy, 1, &state, &l);
    rhi_submit(l);
    if (!rhi_limits()->slotOverlap) {
        uint64_t none = 0, ns = 1;
        const int32_t wv = rhi_wait_value_ns(rhi_last_submitted(), &ns);
        WS_CHECK(!rhi_wait_submitted() && rhi_submitted_finished(&none) == -1 &&
                     wv == RHI_WAIT_NONE && ns == 0,
                 "the fence sync: a wait made (%d, %llu ns), or the counter read, where none is "
                 "offered\n",
                 (int)wv, (unsigned long long)ns);
        rhi_test_log("wait submitted cell: the slots not apart (the fence sync): no wait, as "
                     "wanted\n");
        rhi_destroy_texture(heavy);
        rhi_wait_idle();
        rhi_shutdown();
        return failures + (int)rhi_vk_validation_error_count();
    }
    rhi_wait_idle();
    WS_CHECK(rhi_wait_submitted(), "a finished list: false returned\n");
    rhi_gpu_progress(&p);
    WS_CHECK(p.waitingFor == 0 && p.finished >= p.submitted,
             "after a finished wait: waiting for %llu, finished %llu of %llu\n",
             (unsigned long long)p.waitingFor, (unsigned long long)p.finished,
             (unsigned long long)p.submitted);
    rhi_wait_frame(); /* slot b: held on the host */
    clockList(UINT32_MAX, UINT32_MAX, heavy, 1, &state, &l);
    const bool held = vkr_test_hold_next_submit();
    rhi_submit(l);
    rhi_gpu_progress(&p);
    const uint64_t value = p.submitted;
    __atomic_store_n(&s_wsDone, 0, __ATOMIC_RELEASE);
    s_wsResult = false;
    IcoThread *th = held ? ico_thread_create(wsWait, NULL) : NULL;
    WS_CHECK(!held || th != NULL, "the waiting thread\n");
    if (th != NULL) {
        wsWaitBegun(value);
        clockSleepMs(60);
        rhi_gpu_progress(&p);
        const uint64_t ns1 = p.waitingNs;
        {
            /* the verdict's read (rhi_submitted_finished): the held one still
               running, the newest taken when asked with 0 */
            uint64_t v = value, newest = 0;
            const int held1 = rhi_submitted_finished(&v), held0 = rhi_submitted_finished(&newest);
            WS_CHECK(held1 == 0 && held0 == 0 && newest == value && rhi_last_submitted() == value,
                     "the counter read while held: %d, %d (newest %llu, last submitted %llu, want "
                     "%llu)\n",
                     held1, held0, (unsigned long long)newest,
                     (unsigned long long)rhi_last_submitted(), (unsigned long long)value);
        }
        WS_CHECK(!__atomic_load_n(&s_wsDone, __ATOMIC_ACQUIRE) && p.waitingFor == value &&
                     p.finished < value && ns1 >= 40000000ull,
                 "held: done %d, waiting for %llu (want %llu), finished %llu, %.1f ms\n",
                 __atomic_load_n(&s_wsDone, __ATOMIC_ACQUIRE), (unsigned long long)p.waitingFor,
                 (unsigned long long)value, (unsigned long long)p.finished, (double)ns1 / 1e6);
        /* this thread's fence wait beside it: slot a recycled (its list
           finished: the wait's pair set and cleared) */
        rhi_wait_frame();
        clockSleepMs(40);
        rhi_gpu_progress(&p);
        WS_CHECK(!__atomic_load_n(&s_wsDone, __ATOMIC_ACQUIRE) && p.waitingFor == value &&
                     p.waitingNs > ns1,
                 "after this thread's fence wait: done %d, waiting for %llu (want %llu), %.1f "
                 "ms (before %.1f)\n",
                 __atomic_load_n(&s_wsDone, __ATOMIC_ACQUIRE), (unsigned long long)p.waitingFor,
                 (unsigned long long)value, (double)p.waitingNs / 1e6, (double)ns1 / 1e6);
        clockSleepMs(50);
        const uint64_t rel = clockNowNs();
        WS_CHECK(vkr_test_release_hold(), "the hold not released\n");
        ico_thread_join(th);
        rhi_gpu_progress(&p);
        uint64_t vAfter = value;
        WS_CHECK(s_wsResult && s_wsEndNs >= rel && p.waitingFor == 0 && p.finished >= value &&
                     rhi_submitted_finished(&vAfter) == 1,
                 "released: %d, ended %s the release, waiting for %llu, finished %llu of %llu\n",
                 (int)s_wsResult, s_wsEndNs >= rel ? "after" : "before",
                 (unsigned long long)p.waitingFor, (unsigned long long)p.finished,
                 (unsigned long long)value);
        rhi_test_log("wait submitted cell: submission %llu waited for beside the recording "
                     "thread's fence wait, seen by the watchdog %.1f ms in\n",
                     (unsigned long long)value, (double)ns1 / 1e6);
    } else {
        rhi_test_log("wait submitted cell: no hold on this device: the held wait not driven\n");
    }
    vkr_test_hold_destroy();
    rhi_wait_idle();
    {
        /* the samples' wait: a finished submission and 0 at once */
        rhi_gpu_progress(&p);
        uint64_t ns = 1;
        const int32_t done = rhi_wait_value_ns(p.submitted, &ns);
        uint64_t ns0 = 1;
        const int32_t zero = rhi_wait_value_ns(0, &ns0);
        WS_CHECK(done == 0 && zero == 0 && ns0 == 0 && ns < 50000000ull,
                 "the samples' wait on a finished submission: %d in %.1f ms, on 0: %d\n", (int)done,
                 (double)ns / 1e6, (int)zero);
    }
    rhi_wait_frame(); /* a held one, waited for on another thread */
    clockList(UINT32_MAX, UINT32_MAX, heavy, 1, &state, &l);
    const bool heldV = vkr_test_hold_next_submit();
    rhi_submit(l);
    s_wvValue = rhi_last_submitted();
    rhi_gpu_progress(&p);
    WS_CHECK(s_wvValue == p.submitted && s_wvValue != 0,
             "rhi_last_submitted %llu after the submit, the progress's %llu\n",
             (unsigned long long)s_wvValue, (unsigned long long)p.submitted);
    __atomic_store_n(&s_wsDone, 0, __ATOMIC_RELEASE);
    s_wvResult = RHI_WAIT_NONE;
    s_wvNs = 0;
    IcoThread *tv = heldV ? ico_thread_create(wvWait, NULL) : NULL;
    WS_CHECK(!heldV || tv != NULL, "the samples' waiting thread\n");
    if (tv != NULL) {
        wsWaitBegun(s_wvValue);
        const uint64_t start = clockNowNs();
        clockSleepMs(60);
        rhi_gpu_progress(&p);
        WS_CHECK(!__atomic_load_n(&s_wsDone, __ATOMIC_ACQUIRE) && p.waitingFor == s_wvValue,
                 "the samples' wait held: done %d, the watchdog waiting for %llu (want %llu)\n",
                 __atomic_load_n(&s_wsDone, __ATOMIC_ACQUIRE), (unsigned long long)p.waitingFor,
                 (unsigned long long)s_wvValue);
        {
            /* the ahead order's shape (port/render/rd_submit_thread.h
               "ahead"): the wait on a third thread while this thread, the
               submit thread's part, records and submits the next list (the
               other slot, behind the held one on the one queue): the submit
               lands (a new number), the wait goes on for its own value, the
               watchdog still names it */
            rhi_wait_frame();
            RhiCommandList l2;
            clockList(UINT32_MAX, UINT32_MAX, heavy, 1, &state, &l2);
            rhi_submit(l2);
            const uint64_t next = rhi_last_submitted();
            clockSleepMs(20);
            rhi_gpu_progress(&p);
            WS_CHECK(next > s_wvValue && !__atomic_load_n(&s_wsDone, __ATOMIC_ACQUIRE) &&
                         p.waitingFor == s_wvValue && p.submitted == next &&
                         p.finished < s_wvValue && !rhi_device_lost(),
                     "a submit beside the samples' wait on another thread: submission %llu (past "
                     "%llu wanted), done %d, the watchdog waiting for %llu (want %llu), finished "
                     "%llu, lost %d\n",
                     (unsigned long long)next, (unsigned long long)s_wvValue,
                     __atomic_load_n(&s_wsDone, __ATOMIC_ACQUIRE), (unsigned long long)p.waitingFor,
                     (unsigned long long)s_wvValue, (unsigned long long)p.finished,
                     (int)rhi_device_lost());
            s_wvNext = next;
        }
        clockSleepMs(20);
        const uint64_t rel = clockNowNs();
        WS_CHECK(vkr_test_release_hold(), "the samples' hold not released\n");
        ico_thread_join(tv);
        rhi_gpu_progress(&p);
        /* it blocked from its start (at most this thread's start, before
           the 100 ms of sleeps) to the release: at least the sleeps less
           the thread's own start, and it ended after the release */
        WS_CHECK(s_wvResult == 0 && s_wsEndNs >= rel && s_wvNs + 20000000ull >= rel - start &&
                     p.waitingFor == 0 && p.finished >= s_wvValue,
                 "the samples' wait released: %d, ended %s the release, blocked %.1f ms of the "
                 "%.1f ms held, waiting for %llu, finished %llu of %llu\n",
                 (int)s_wvResult, s_wsEndNs >= rel ? "after" : "before", (double)s_wvNs / 1e6,
                 (double)(rel - start) / 1e6, (unsigned long long)p.waitingFor,
                 (unsigned long long)p.finished, (unsigned long long)s_wvValue);
        rhi_test_log("wait submitted cell: the samples' wait for submission %llu blocked %.1f ms "
                     "until the release\n",
                     (unsigned long long)s_wvValue, (double)s_wvNs / 1e6);
        {
            /* the list submitted beside it ran after the release, in order */
            uint64_t ns2 = 0;
            const int32_t w2 = rhi_wait_value_ns(s_wvNext, &ns2);
            uint64_t v2 = s_wvNext;
            WS_CHECK(
                w2 == 0 && rhi_submitted_finished(&v2) == 1 && rhi_vk_validation_error_count() == 0,
                "the list submitted beside the wait: wait %d, finished %d, %u validation "
                "errors\n",
                (int)w2, rhi_submitted_finished(&v2), (unsigned)rhi_vk_validation_error_count());
            rhi_test_log("wait submitted cell: submission %llu landed beside the third thread's "
                         "wait for %llu and finished after its release\n",
                         (unsigned long long)s_wvNext, (unsigned long long)s_wvValue);
        }
    } else {
        rhi_test_log("wait submitted cell: no hold on this device: the samples' held wait not "
                     "driven\n");
    }
    vkr_test_hold_destroy();
    rhi_wait_idle();
    {
        /* a forced VK_NOT_READY: returned as it is (the sample's unknown),
           no loss, and the next wait is the driver's again */
        rhi_gpu_progress(&p);
        uint64_t ns = 0;
        vkr_test_force_wait_result(RHI_VK_TEST_NOT_READY);
        const int32_t notReady = rhi_wait_value_ns(p.submitted, &ns);
        const bool lost = rhi_device_lost();
        const int32_t again = rhi_wait_value_ns(p.submitted, &ns);
        rhi_gpu_progress(&p);
        WS_CHECK(notReady == RHI_VK_TEST_NOT_READY && !lost && again == 0 && p.waitingFor == 0,
                 "the samples' wait forced not ready: %d (want %d), lost %d, the next %d, "
                 "waiting for %llu\n",
                 (int)notReady, RHI_VK_TEST_NOT_READY, (int)lost, (int)again,
                 (unsigned long long)p.waitingFor);
    }
    /* a loss found by the wait (as the driver reports it there) */
    rhi_wait_frame();
    clockList(UINT32_MAX, UINT32_MAX, heavy, 1, &state, &l);
    rhi_submit(l);
    rhi_gpu_progress(&p);
    const uint64_t lostValue = p.submitted;
    vkr_test_force_wait_result(RHI_VK_TEST_DEVICE_LOST);
    const bool lostOk = rhi_wait_submitted();
    rhi_gpu_progress(&p);
    WS_CHECK(!lostOk && rhi_device_lost() && p.waitingFor == 0 && !rhi_wait_submitted(),
             "a lost wait: returned %d, lost %d, waiting for %llu (submission %llu), a second "
             "wait made\n",
             (int)lostOk, (int)rhi_device_lost(), (unsigned long long)p.waitingFor,
             (unsigned long long)lostValue);
    rhi_destroy_texture(heavy);
#undef WS_CHECK
    rhi_shutdown();
    return failures + (int)rhi_vk_validation_error_count();
}

/* The commands robust access does not cover (vk_range.c, issue 123): no
 * indexed draw or copy of the cells before this one reached past its
 * resource (no line), and each check's cases at the edge and one past it
 * (vkr_test_range_cases: 16- and 32-bit indices, buffer copies, texture
 * regions and mips, a copy's buffer rows, BC1 blocks). */
static int rangeCell(void)
{
    const uint32_t before = vkr_test_range_bad();
    const uint32_t wrong = vkr_test_range_cases();
    rhi_test_log("range cell: %u commands past their resource in the cells before, %u cases "
                 "wrong\n",
                 before, wrong);
    if (before != 0 || wrong != 0) {
        rhi_test_log("FAIL range cell: %u commands past their resource, %u cases wrong\n", before,
                     wrong);
        return 1;
    }
    return 0;
}

/* ICO_VK_FAKE_NO_D32F_ATTACHMENT (ctest rhi_vk_vk10_nod32f): the device is
 * still picked and RhiLimits.depth32Attachment is false; without the
 * variable lavapipe (D32F is an attachment there) reports true. */
static int d32fCell(void)
{
    const char *e = getenv("ICO_VK_FAKE_NO_D32F_ATTACHMENT");
    const bool fake = e && e[0] && e[0] != '0';
    RhiDeviceDesc dd = {NULL, false, true, "rhi_vk_test d32f", NULL};
    if (!rhi_create_backend("vulkan") || !rhi_init(&dd)) {
        rhi_test_log("FAIL d32f cell: init\n");
        return 1;
    }
    int failures = 0;
    if ((rhi_limits()->depth32Attachment != 0) == fake) {
        rhi_test_log("FAIL d32f cell: depth32Attachment %d under the fake %d\n",
                     (int)rhi_limits()->depth32Attachment, (int)fake);
        failures++;
    }
    rhi_wait_idle();
    rhi_shutdown();
    return failures + (int)rhi_vk_validation_error_count();
}

/* rhi_set_adapter_wanted (vk_device.c vkr_pick_device): a plain start's
 * device and list; then a name no device has: the start still succeeds
 * (the automatic pick, a log line), on the same device, the list the same
 * length with exactly one entry current, the automatic one; then the
 * plain start's own name: that device again; "" back to automatic.  Under
 * ICO_VK_DEVICE the variable wins and the cell checks only the start. */
static int adapterCell(void)
{
    RhiDeviceDesc dd = {NULL, false, true, "rhi_vk_test adapter", NULL};
    char plain[256];
    RhiAdapterInfo list[RHI_MAX_ADAPTERS];
    int failures = 0;
#define ADAPTER_CHECK(cond, ...)                                                                   \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            rhi_test_log("FAIL adapter cell: " __VA_ARGS__);                                       \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)
    const char *env = getenv("ICO_VK_DEVICE");
    const bool forced = env != NULL && env[0] != '\0';
    rhi_set_adapter_wanted("");
    if (!rhi_create_backend("vulkan") || !rhi_init(&dd)) {
        rhi_test_log("FAIL adapter cell: init\n");
        return 1;
    }
    snprintf(plain, sizeof(plain), "%s", rhi_adapter_name());
    const uint32_t n = rhi_adapter_list(list, RHI_MAX_ADAPTERS);
    ADAPTER_CHECK(n >= 1, "no device listed\n");
    rhi_shutdown();

    rhi_set_adapter_wanted("No Such Graphics Card 9000");
    ADAPTER_CHECK(strcmp(rhi_adapter_wanted(), "No Such Graphics Card 9000") == 0,
                  "the wanted name kept (%s)\n", rhi_adapter_wanted());
    if (!rhi_create_backend("vulkan") || !rhi_init(&dd)) {
        rhi_test_log("FAIL adapter cell: an unknown name did not start\n");
        rhi_set_adapter_wanted("");
        return 1;
    }
    ADAPTER_CHECK(strcmp(rhi_adapter_name(), plain) == 0, "an unknown name: %s, a plain start %s\n",
                  rhi_adapter_name(), plain);
    const uint32_t m = rhi_adapter_list(list, RHI_MAX_ADAPTERS);
    ADAPTER_CHECK(m == n, "%u devices listed, %u before\n", m, n);
    int current = 0, at = -1;
    for (uint32_t i = 0; i < m && i < RHI_MAX_ADAPTERS; i++) {
        if (list[i].current) {
            current++;
            at = (int)i;
        }
    }
    ADAPTER_CHECK(current == 1, "%d devices current\n", current);
    ADAPTER_CHECK(at >= 0 && strcmp(list[at].name, plain) == 0 && (forced || list[at].automatic),
                  "the current entry is not the plain start's automatic one\n");
    rhi_shutdown();

    rhi_set_adapter_wanted(plain);
    if (!rhi_create_backend("vulkan") || !rhi_init(&dd)) {
        rhi_test_log("FAIL adapter cell: the plain start's own name did not start\n");
        rhi_set_adapter_wanted("");
        return 1;
    }
    ADAPTER_CHECK(strcmp(rhi_adapter_name(), plain) == 0, "by name: %s, want %s\n",
                  rhi_adapter_name(), plain);
    rhi_shutdown();
    rhi_set_adapter_wanted(NULL);
    ADAPTER_CHECK(rhi_adapter_wanted()[0] == '\0', "NULL is automatic\n");
#undef ADAPTER_CHECK
    return failures != 0;
}

/* rhi_vk_budget, rhi_vk_budget_phone: VK_EXT_memory_budget's numbers in
 * rhi_get_stats (videoMem*): read twice, the free part the budget less the
 * use (0 past it), never above the budget; ICO_TEST_BUDGET_WANT=0 none at
 * all (a tile-based phone GPU faked: not asked), =1 a budget (the device
 * must list the extension); unset, either.  77 without a device */
static int budgetCell(void)
{
    RhiDeviceDesc dd = {NULL, false, true, "rhi_vk_test budget", NULL};
    if (!rhi_create_backend("vulkan") || !rhi_init(&dd)) {
        rhi_test_log("SKIP budget: no Vulkan device\n");
        return 77;
    }
    RhiStats a, b;
    rhi_get_stats(&a);
    rhi_get_stats(&b);
    const char *want = getenv("ICO_TEST_BUDGET_WANT");
    int fails = 0;
    rhi_test_log(
        "budget: %llu MB, %llu MB in use, %llu MB free (again: %llu, %llu, %llu)\n",
        (unsigned long long)(a.videoMemBudget >> 20), (unsigned long long)(a.videoMemUsage >> 20),
        (unsigned long long)(a.videoMemAvailable >> 20),
        (unsigned long long)(b.videoMemBudget >> 20), (unsigned long long)(b.videoMemUsage >> 20),
        (unsigned long long)(b.videoMemAvailable >> 20));
    if (want && strcmp(want, "0") == 0 &&
        (a.videoMemBudget || a.videoMemUsage || a.videoMemAvailable)) {
        rhi_test_log("FAIL budget: a budget where none is asked\n");
        fails++;
    }
    if (want && strcmp(want, "1") == 0 && a.videoMemBudget == 0) {
        rhi_test_log("FAIL budget: no budget where the device offers one\n");
        fails++;
    }
    for (int k = 0; k < 2; k++) {
        const RhiStats *s = k ? &b : &a;
        const uint64_t left =
            s->videoMemBudget > s->videoMemUsage ? s->videoMemBudget - s->videoMemUsage : 0u;
        if (s->videoMemAvailable != left || s->videoMemAvailable > s->videoMemBudget) {
            rhi_test_log("FAIL budget: read %d: %llu free of a %llu budget with %llu in use\n", k,
                         (unsigned long long)s->videoMemAvailable,
                         (unsigned long long)s->videoMemBudget,
                         (unsigned long long)s->videoMemUsage);
            fails++;
        }
    }
    if (a.videoMemBudget != b.videoMemBudget) {
        /* the second read inside 250 ms gives the first's numbers */
        rhi_test_log("FAIL budget: two reads in a moment differ\n");
        fails++;
    }
    rhi_shutdown();
    return fails ? 1 : 0;
}

/* rhi_vk_scope.c: the buffer barriers' scopes (RhiStats.fragmentHolds) */
int rhi_vk_scope_cell(const RhiTestConfig *cfg);
/* rhi_vk_subpass.c: the pass's own colour read with a depth target bound */
int rhi_vk_subpass_cell(const RhiTestConfig *cfg);
/* rhi_vk_drvtime.c: the driver's recording time (RhiStats.driverNs) */
int rhi_vk_drvtime_cell(const RhiTestConfig *cfg);

int main(int argc, char **argv)
{
    const RhiTestConfig cfg = {"vulkan", "rhi_vk_test", true, NULL, rhi_vk_validation_error_count};
    if (argc > 1 && strcmp(argv[1], "scopes") == 0) {
        /* rhi_vk_scopes*: the buffer barriers' first scopes alone
           (rhi_vk_scope.c), 77 without a device */
        return rhi_vk_scope_cell(&cfg);
    }
    if (argc > 1 && strcmp(argv[1], "clock") == 0) {
        /* rhi_vk_clock_arm: the recycled slot's clock alone (the single wait
           on a faked Arm vendor id, ICO_TEST_POLLED_WANT=0) */
        RhiDeviceDesc probe = {NULL, false, true, "rhi_vk_test clock probe", NULL};
        if (!rhi_create_backend("vulkan") || !rhi_init(&probe)) {
            rhi_test_log("SKIP clock: no Vulkan device\n");
            return 77;
        }
        rhi_shutdown();
        return clockCell() ? 1 : 0;
    }
    if (argc > 1 && strcmp(argv[1], "budget") == 0) {
        /* rhi_vk_budget*: VK_EXT_memory_budget's numbers alone */
        return budgetCell();
    }
    if (argc > 1 && strcmp(argv[1], "subpass") == 0) {
        /* rhi_vk_subpass*: the local read with a depth target alone
           (rhi_vk_subpass.c), 77 without a device */
        return rhi_vk_subpass_cell(&cfg);
    }
    if (argc > 1 && strcmp(argv[1], "drivertime") == 0) {
        /* rhi_vk_driver_time: the driver's recording time alone
           (rhi_vk_drvtime.c), 77 without a device */
        return rhi_vk_drvtime_cell(&cfg);
    }
    if (argc > 1 && strcmp(argv[1], "stores") == 0) {
        /* rhi_vk_stores: the vertex shaders' stores alone (rhi_test_stores.c),
           77 without them */
        return rhi_test_vertex_stores(&cfg);
    }
    if (argc > 1 && strcmp(argv[1], "nostores") == 0) {
        /* rhi_vk_nostores (ICO_VK_FAKE_NO_VERTEX_STORES=1): the device
           reports none and the bracket refuses */
        return rhi_test_vertex_stores(&cfg) == 77 ? 0 : 1;
    }
    if (argc > 1 && strcmp(argv[1], "compute") == 0) {
        /* rhi_vk_compute*: the compute shaders' stores alone
           (rhi_test_compute.c), 77 without them */
        return rhi_test_compute_stores(&cfg);
    }
    if (argc > 1 && strcmp(argv[1], "nocompute") == 0) {
        /* rhi_vk_nocompute (ICO_VK_FAKE_NO_COMPUTE_STORES=1): the device
           reports none, the bracket refuses, a dispatch records nothing */
        return rhi_test_compute_stores(&cfg) == 77 ? 0 : 1;
    }
    int rc = rhi_test_run_cells(&cfg);
    if (rc != 0) {
        return rc;
    }
    return (hazardCell() || passAreaCell() || cacheCell() || cacheDropCell() || limitsCell() ||
            poolCell() || renderAreaCell() || occlusionCell() || syncCell() || clockCell() ||
            waitSubmittedCell() || d32fCell() || rangeCell() || adapterCell() ||
            rhi_test_vertex_stores(&cfg) == 1 || rhi_test_compute_stores(&cfg) == 1 ||
            rhi_vk_scope_cell(&cfg) == 1 || rhi_vk_subpass_cell(&cfg) == 1 ||
            rhi_vk_drvtime_cell(&cfg) == 1)
               ? 1
               : 0;
}
