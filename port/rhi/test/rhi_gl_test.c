/* rhi_gl_test.c: the exact-texel RHI checks (rhi_test_common.c) on the
 * OpenGL backend, headless (a hidden window of the backend's own on SDL's
 * offscreen driver), with the debug output on: every error or
 * undefined-behaviour message the driver reports (KHR_debug) fails the run.
 * Then the copies the cells do not make (copyCell: a colour region into a
 * device buffer the vertex stage reads and on into a readback buffer, the
 * depth aspect of a D32F_S8 target as floats, an RGBA32_UINT target as
 * integers, each at a row pitch wider than the region; and a pass on a
 * texture made after one whose framebuffer was dropped), the busy clock
 * (busyCell: rhi_read_timestamps_busy against the timestamps), and the window
 * path (swapchainPass: six frames on an SDL offscreen window, cleared,
 * read back and presented, with a resize).
 *
 * Then the cells of the two profiles' differences: the provoking vertex
 * (provokingCell: a flat colour from the first vertex, or the last where
 * RhiLimits.provokingLast says so), the depth read-back (depthReadCell:
 * rhi_readback_texture of D32F and D32F_S8 depth, bit-exact floats; on
 * OpenGL ES by GL_NV_read_depth, or by the backend's draw when
 * ICO_GL_FAKE_NO_EXT=GL_NV_read_depth hides it, each path checked to have
 * run) and every colour format's read-back (readFormatCell: an upload read
 * back by rhi_readback_texture and by a copy into a buffer, byte for byte;
 * OpenGL ES reads some formats wide and narrows them), and the read order
 * (readOrderCell: a copy out of a target drawn after a pass that sampled it
 * reads the draw's texels), and a draw's storage block after a read copy in
 * the same list (storageCopyCell: OpenGL ES's copy by a compute dispatch
 * binds the draws' point 0; the draw after it reads its block's word).
 *
 * ICO_RHI_BACKEND=opengles (or gles) runs every check on the OpenGL ES
 * profile (rhi_gles, rhi_gles_31, rhi_gles_depth_draw); anything else,
 * desktop OpenGL.  Exit 0 on success, 1 on a mismatch or a debug output
 * error, 77 (skipped) when no OpenGL context can be made.  ctest runs it with
 * LIBGL_ALWAYS_SOFTWARE=1 and SDL_VIDEO_DRIVER=offscreen (Mesa's llvmpipe
 * in the container), and again with ICO_GL_FAKE_NO_DUAL=1 (rhi_gl_nodual). */
#include "gl/rhi_gl.h"
#include "rhi.h"
#include "rhi_test_common.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* the profile under test (main: ICO_RHI_BACKEND) */
static const char *s_backend = "opengl";
static bool s_es;

/* A pass that only clears the target (and its depth), into its state for
 * a copy. */
static void clearPass(RhiCommandList cl, RhiTexture colour, const float rgba[4], RhiTexture depth,
                      float z, uint32_t w, uint32_t h)
{
    RhiTextureBarrier to[2] = {{colour, RHI_STATE_UNDEFINED, RHI_STATE_RENDER_TARGET},
                               {depth, RHI_STATE_UNDEFINED, RHI_STATE_DEPTH_WRITE}};
    rhi_cmd_barrier(cl, colour.id ? to : &to[1], colour.id && depth.id ? 2u : 1u);
    RhiRenderPassDesc rp;
    memset(&rp, 0, sizeof(rp));
    if (colour.id) {
        rp.color[0].texture = colour;
        rp.color[0].load = RHI_LOAD_CLEAR;
        memcpy(rp.color[0].clear, rgba, sizeof(rp.color[0].clear));
        rp.colorCount = 1;
    }
    if (depth.id) {
        rp.depth.texture = depth;
        rp.depth.depthLoad = RHI_LOAD_CLEAR;
        rp.depth.stencilLoad = RHI_LOAD_CLEAR;
        rp.depth.clearDepth = z;
    }
    rp.width = w;
    rp.height = h;
    rhi_cmd_begin_render_pass(cl, &rp);
    rhi_cmd_end_render_pass(cl);
    RhiTextureBarrier back[2] = {{colour, RHI_STATE_RENDER_TARGET, RHI_STATE_COPY_SRC},
                                 {depth, RHI_STATE_DEPTH_WRITE, RHI_STATE_COPY_SRC}};
    rhi_cmd_barrier(cl, colour.id ? back : &back[1], colour.id && depth.id ? 2u : 1u);
}

static int copyCell(void)
{
    enum { CW = 8, CH = 4, PITCH = 64 };

    if (!rhi_create_backend(s_backend)) {
        return 0;
    }
    RhiDeviceDesc dd = {NULL, false, true, "rhi_gl_test copies", NULL};
    if (!rhi_init(&dd)) {
        return 0;
    }
    int failures = 0;
    const float rgba[4] = {10.0f / 255.0f, 20.0f / 255.0f, 30.0f / 255.0f, 40.0f / 255.0f};
    const float none[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    const float words[4] = {1.0f, 70000.0f, 3.0f, 4000000.0f};
    const RhiTexture noTex = {0};
    RhiTexture col = rhi_create_texture(&(RhiTextureDesc){CW, CH, 1, RHI_FMT_RGBA8_UNORM,
                                                          RHI_TEX_RENDER_TARGET | RHI_TEX_COPY_SRC,
                                                          "copy colour", 0});
    RhiTexture dep = rhi_create_texture(&(RhiTextureDesc){
        CW, CH, 1, RHI_FMT_D32F_S8, RHI_TEX_DEPTH_STENCIL | RHI_TEX_COPY_SRC, "copy depth", 0});
    RhiTexture u32 = rhi_create_texture(&(RhiTextureDesc){
        CW, CH, 1, RHI_FMT_RGBA32_UINT, RHI_TEX_RENDER_TARGET | RHI_TEX_COPY_SRC, "copy words", 0});
    RhiBuffer dev = rhi_create_buffer(&(RhiBufferDesc){
        4096, RHI_BUF_VERTEX | RHI_BUF_COPY_SRC | RHI_BUF_COPY_DST, RHI_MEM_DEVICE, "copy device"});
    RhiBuffer rb = rhi_create_buffer(&(RhiBufferDesc){8192, RHI_BUF_READBACK | RHI_BUF_COPY_DST,
                                                      RHI_MEM_READBACK, "copy readback"});
    const uint8_t *map = rb.id ? rhi_map_buffer(rb) : NULL;
    if (!col.id || !dep.id || !u32.id || !dev.id || !map) {
        rhi_test_log("FAIL copy cell: resources\n");
        rhi_shutdown();
        return 1;
    }
    RhiStats s0, s1;
    rhi_get_stats(&s0);
    rhi_wait_frame();
    RhiCommandList cl = rhi_begin_commands();
    clearPass(cl, col, rgba, noTex, 0.0f, CW, CH);
    clearPass(cl, noTex, none, dep, 0.375f, CW, CH);
    clearPass(cl, u32, words, noTex, 0.0f, CW, CH);
    /* the colour's 4 x 2 region at (2, 1) into the device buffer at 16, rows
     * 64 bytes apart, then on into the readback buffer */
    rhi_cmd_copy_texture_to_buffer(cl, col, RHI_ASPECT_COLOR, (RhiRect){2, 1, 4, 2}, dev, 16,
                                   PITCH);
    rhi_cmd_copy_buffer(cl, dev, 0, rb, 0, 16 + 2 * PITCH);
    /* the whole depth as floats at 1024; the words at 2048 */
    rhi_cmd_copy_texture_to_buffer(cl, dep, RHI_ASPECT_DEPTH, (RhiRect){0, 0, CW, CH}, rb, 1024,
                                   CW * 4 + 16);
    rhi_cmd_copy_texture_to_buffer(cl, u32, RHI_ASPECT_COLOR, (RhiRect){0, 0, CW, CH}, rb, 2048,
                                   CW * 16 + 32);
    rhi_end_commands(cl);
    rhi_submit(cl);
    rhi_wait_idle();
    rhi_get_stats(&s1);
    /* mapped again past the copies, as rhi.h asks of a read-back (OpenGL
       ES without buffer storage copies it out here: gl_es_fall.c) */
    map = rhi_map_buffer(rb);

    int bad = 0;
    for (int y = 0; y < 2; y++) {
        for (int x = 0; x < 4; x++) {
            const uint8_t *p = map + 16 + y * PITCH + x * 4;
            bad += p[0] != 10 || p[1] != 20 || p[2] != 30 || p[3] != 40;
        }
    }
    if (bad) {
        rhi_test_log("FAIL copy cell: %d colour texels wrong\n", bad);
        failures++;
    }
    bad = 0;
    for (int y = 0; y < CH; y++) {
        for (int x = 0; x < CW; x++) {
            float z;
            memcpy(&z, map + 1024 + y * (CW * 4 + 16) + x * 4, 4);
            bad += z != 0.375f;
        }
    }
    if (bad) {
        rhi_test_log("FAIL copy cell: %d depth values wrong\n", bad);
        failures++;
    }
    bad = 0;
    for (int y = 0; y < CH; y++) {
        for (int x = 0; x < CW; x++) {
            uint32_t w[4];
            memcpy(w, map + 2048 + y * (CW * 16 + 32) + x * 16, 16);
            bad += w[0] != 1u || w[1] != 70000u || w[2] != 3u || w[3] != 4000000u;
        }
    }
    if (bad) {
        rhi_test_log("FAIL copy cell: %d RGBA32_UINT texels wrong\n", bad);
        failures++;
    }
    if (s1.copies - s0.copies != 4 || s1.renderPasses - s0.renderPasses != 3) {
        rhi_test_log("FAIL copy cell: %llu copies and %llu passes counted (want 4 and 3)\n",
                     (unsigned long long)(s1.copies - s0.copies),
                     (unsigned long long)(s1.renderPasses - s0.renderPasses));
        failures++;
    }

    /* the colour target's framebuffer goes with it at the slot's recycle;
     * a texture made after (which may get its name) clears and reads back */
    rhi_destroy_texture(col);
    rhi_wait_frame();
    rhi_wait_frame();
    RhiTexture col2 = rhi_create_texture(&(RhiTextureDesc){CW, CH, 1, RHI_FMT_RGBA8_UNORM,
                                                           RHI_TEX_RENDER_TARGET | RHI_TEX_COPY_SRC,
                                                           "copy colour 2", 0});
    const float again[4] = {1.0f, 0.0f, 1.0f, 1.0f};
    cl = rhi_begin_commands();
    clearPass(cl, col2, again, noTex, 0.0f, CW, CH);
    rhi_end_commands(cl);
    rhi_submit(cl);
    uint8_t px[CW * CH * 4];
    uint32_t pitch = 0;
    memset(px, 0, sizeof(px));
    if (!col2.id || !rhi_readback_texture(col2, RHI_ASPECT_COLOR, px, sizeof(px), &pitch) ||
        px[0] != 255 || px[1] != 0 || px[2] != 255 || px[3] != 255) {
        rhi_test_log("FAIL copy cell: a target made after a destroyed one (got %u %u %u %u)\n",
                     px[0], px[1], px[2], px[3]);
        failures++;
    }
    rhi_destroy_texture(col2);
    rhi_destroy_texture(dep);
    rhi_destroy_texture(u32);
    rhi_destroy_buffer(dev);
    rhi_destroy_buffer(rb);
    rhi_wait_idle();
    rhi_shutdown();
    if (rhi_gl_debug_error_count()) {
        rhi_test_log("FAIL copy cell: %u debug output error(s)\n", rhi_gl_debug_error_count());
        failures++;
    }
    if (!failures) {
        rhi_test_log("rhi_gl_test: copy cell passed (colour region, depth, RGBA32_UINT, a "
                     "framebuffer dropped)\n");
    }
    return failures;
}

/* setenv: the mingw C runtime has _putenv_s instead */
static void setTestEnv(const char *name, const char *v)
{
#ifdef _WIN32
    (void)_putenv_s(name, v);
#else
    (void)setenv(name, v, 1);
#endif
}

/* The busy clock (rhi.h rhi_read_timestamps_busy): stamps 0, 1 and 3 of
 * one frame around two clears, written with RHI_TIMESTAMP_ISSUE_TIME, read
 * when the slot comes round again; the clock starts at stamp 0's time,
 * reads 0 for stamp 2 (not written), never runs backwards and never
 * advances more than the timestamps between two stamps.  Then a frame with
 * one stamp written without the flag: no clock (0 read), the timestamps
 * kept.  Then the driver's current time a minute off the stamps' clock,
 * either way (ICO_GL_FAKE_ISSUE_CLOCK, as a virtual GPU's is): no clock, the
 * timestamps kept.  0 passed (or no timestamps: skipped), 1 failed. */
static int busyCell(void)
{
    enum { BW = 16, BH = 16 };

    if (!rhi_create_backend(s_backend)) {
        return 0;
    }
    RhiDeviceDesc dd = {NULL, false, true, "rhi_gl_test busy clock", NULL};
    if (!rhi_init(&dd)) {
        return 0;
    }
    if (!rhi_timestamps_supported()) {
        rhi_test_log("rhi_gl_test: busy cell skipped (no GPU timestamps)\n");
        rhi_shutdown();
        return 0;
    }
    int failures = 0;
    const float rgba[4] = {0.25f, 0.5f, 0.75f, 1.0f};
    const RhiTexture noTex = {0};
    RhiTexture col = rhi_create_texture(&(RhiTextureDesc){BW, BH, 1, RHI_FMT_RGBA8_UNORM,
                                                          RHI_TEX_RENDER_TARGET | RHI_TEX_COPY_SRC,
                                                          "busy colour", 0});
    if (!col.id) {
        rhi_test_log("FAIL busy cell: resources\n");
        rhi_shutdown();
        return 1;
    }
    rhi_wait_frame();
    RhiCommandList cl = rhi_begin_commands();
    rhi_cmd_write_timestamp(cl, 0 | RHI_TIMESTAMP_ISSUE_TIME);
    clearPass(cl, col, rgba, noTex, 0.0f, BW, BH);
    rhi_cmd_write_timestamp(cl, 1 | RHI_TIMESTAMP_ISSUE_TIME);
    clearPass(cl, col, rgba, noTex, 0.0f, BW, BH);
    rhi_cmd_write_timestamp(cl, 3 | RHI_TIMESTAMP_ISSUE_TIME | RHI_TIMESTAMP_KEEP_BARRIERS);
    rhi_end_commands(cl);
    rhi_submit(cl);
    for (int i = 0; i < RHI_FRAMES_IN_FLIGHT; i++) {
        rhi_wait_frame(); /* the last one recycles the slot written above */
    }
    uint64_t ts[8], busy[8];
    memset(ts, 0, sizeof(ts));
    memset(busy, 0, sizeof(busy));
    const uint32_t n = rhi_read_timestamps(ts, 8);
    const uint32_t nb = rhi_read_timestamps_busy(busy, 8);
    if (n != 4 || nb != 4 || ts[0] == 0 || ts[1] < ts[0] || ts[3] < ts[1]) {
        rhi_test_log("FAIL busy cell: %u stamps and %u busy values read (want 4 and 4)\n", n, nb);
        failures++;
    } else if (busy[0] != ts[0] || busy[2] != 0 || busy[1] < busy[0] || busy[3] < busy[1] ||
               busy[1] - busy[0] > ts[1] - ts[0] || busy[3] - busy[1] > ts[3] - ts[1]) {
        rhi_test_log("FAIL busy cell: busy %llu %llu %llu %llu against stamps %llu %llu %llu\n",
                     (unsigned long long)busy[0], (unsigned long long)busy[1],
                     (unsigned long long)busy[2], (unsigned long long)busy[3],
                     (unsigned long long)ts[0], (unsigned long long)ts[1],
                     (unsigned long long)ts[3]);
        failures++;
    } else {
        rhi_test_log("rhi_gl_test: busy cell: span %llu ns, busy %llu ns\n",
                     (unsigned long long)(ts[3] - ts[0]), (unsigned long long)(busy[3] - busy[0]));
    }
    /* a stamp without the flag: no busy clock for the slot */
    cl = rhi_begin_commands();
    rhi_cmd_write_timestamp(cl, 0 | RHI_TIMESTAMP_ISSUE_TIME);
    clearPass(cl, col, rgba, noTex, 0.0f, BW, BH);
    rhi_cmd_write_timestamp(cl, 1);
    rhi_end_commands(cl);
    rhi_submit(cl);
    for (int i = 0; i < RHI_FRAMES_IN_FLIGHT; i++) {
        rhi_wait_frame();
    }
    const uint32_t n2 = rhi_read_timestamps(ts, 8);
    const uint32_t nb2 = rhi_read_timestamps_busy(busy, 8);
    if (n2 != 2 || nb2 != 0) {
        rhi_test_log("FAIL busy cell: a stamp without the issue time: %u stamps and %u busy "
                     "values read (want 2 and 0)\n",
                     n2, nb2);
        failures++;
    }
    static const char *const kOff[2] = {"60000", "-60000"};
    for (int k = 0; k < 2; k++) {
        setTestEnv("ICO_GL_FAKE_ISSUE_CLOCK", kOff[k]);
        cl = rhi_begin_commands();
        rhi_cmd_write_timestamp(cl, 0 | RHI_TIMESTAMP_ISSUE_TIME);
        clearPass(cl, col, rgba, noTex, 0.0f, BW, BH);
        rhi_cmd_write_timestamp(cl, 1 | RHI_TIMESTAMP_ISSUE_TIME);
        rhi_end_commands(cl);
        rhi_submit(cl);
        for (int i = 0; i < RHI_FRAMES_IN_FLIGHT; i++) {
            rhi_wait_frame();
        }
        setTestEnv("ICO_GL_FAKE_ISSUE_CLOCK", "");
        const uint32_t n3 = rhi_read_timestamps(ts, 8);
        const uint32_t nb3 = rhi_read_timestamps_busy(busy, 8);
        if (n3 != 2 || nb3 != 0) {
            rhi_test_log("FAIL busy cell: the current time %s ms off the stamps' clock: %u stamps "
                         "and %u busy values read (want 2 and 0)\n",
                         kOff[k], n3, nb3);
            failures++;
        }
    }
    rhi_destroy_texture(col);
    rhi_wait_idle();
    rhi_shutdown();
    if (rhi_gl_debug_error_count()) {
        rhi_test_log("FAIL busy cell: %u debug output error(s)\n", rhi_gl_debug_error_count());
        failures++;
    }
    if (!failures) {
        rhi_test_log("rhi_gl_test: busy cell passed\n");
    }
    return failures;
}

/* One frame on the backbuffer at w x h: clear to a colour from n, read it
 * back (RGBA8: rhi_swapchain_format), present.  0, or 1 with the reason. */
static int swapFrame(int n, uint32_t w, uint32_t h)
{
    static uint8_t px[128 * 96 * 4];
    rhi_wait_frame();
    RhiTexture bb = rhi_acquire_backbuffer();
    if (!bb.id) {
        rhi_test_log("FAIL swapchain frame %d: no backbuffer\n", n);
        return 1;
    }
    const uint8_t r = (uint8_t)(32 * n + 16), g = 0x80, b = 0xF0;
    const float rgba[4] = {(float)r / 255.0f, (float)g / 255.0f, (float)b / 255.0f, 1.0f};
    const RhiTexture noTex = {0};
    RhiCommandList cl = rhi_begin_commands();
    clearPass(cl, bb, rgba, noTex, 0.0f, w, h);
    rhi_submit(cl);
    int failures = 0;
    uint32_t pitch = 0;
    if ((size_t)w * h * 4 > sizeof(px) ||
        !rhi_readback_texture(bb, RHI_ASPECT_COLOR, px, sizeof(px), &pitch) || pitch != w * 4) {
        rhi_test_log("FAIL swapchain frame %d: readback (pitch %u)\n", n, pitch);
        failures++;
    } else {
        const uint8_t *p = px + (size_t)(h / 2) * pitch + (size_t)(w / 2) * 4;
        if (p[0] != r || p[1] != g || p[2] != b || p[3] != 255) {
            rhi_test_log("FAIL swapchain frame %d: got %u %u %u %u, expected %u %u %u 255\n", n,
                         p[0], p[1], p[2], p[3], r, g, b);
            failures++;
        }
    }
    RhiCommandList cl2 = rhi_begin_commands();
    RhiTextureBarrier toPresent = {bb, RHI_STATE_COPY_SRC, RHI_STATE_PRESENT};
    rhi_cmd_barrier(cl2, &toPresent, 1);
    rhi_submit(cl2);
    rhi_present();
    return failures;
}

/* ------------------------------------------------- the profiles' differences */
static int startDevice(const char *what)
{
    if (!rhi_create_backend(s_backend)) {
        return 0;
    }
    RhiDeviceDesc dd = {NULL, false, true, what, NULL};
    return rhi_init(&dd) ? 1 : 0;
}

static int endDevice(const char *cell, int failures)
{
    rhi_wait_idle();
    rhi_shutdown();
    if (rhi_gl_debug_error_count()) {
        rhi_test_log("FAIL %s: %u debug output error(s)\n", cell, rhi_gl_debug_error_count());
        failures++;
    }
    if (!failures) {
        rhi_test_log("rhi_gl_test: %s passed\n", cell);
    }
    return failures;
}

static RhiShader textShader(RhiShaderStage stage, const char *text, const char *name)
{
    RhiShaderDesc d;
    memset(&d, 0, sizeof(d));
    d.stage = stage;
    d.bytecode = text;
    d.bytecodeSize = strlen(text);
    d.entryPoint = "main";
    d.debugName = name;
    return rhi_create_shader(&d);
}

/* A flat colour per vertex of one triangle over a 4 x 4 target (vertex 0
 * red, 1 green, 2 blue): every pixel the provoking vertex's colour, red
 * where flat attributes come from the first vertex (D3D's rule, every
 * backend but OpenGL ES), blue from the last (RhiLimits.provokingLast). */
static int provokingCell(void)
{
    static const char vsDesk[] =
        "#version 430\n"
        "layout(location = 0) flat out vec4 c;\n"
        "void main()\n"
        "{\n"
        "    vec2 p[3] = vec2[3](vec2(-1.0, -1.0), vec2(3.0, -1.0), vec2(-1.0, 3.0));\n"
        "    vec4 k[3] = vec4[3](vec4(1.0, 0.0, 0.0, 1.0), vec4(0.0, 1.0, 0.0, 1.0),\n"
        "                        vec4(0.0, 0.0, 1.0, 1.0));\n"
        "    gl_Position = vec4(p[gl_VertexID], 0.0, 1.0);\n"
        "    c = k[gl_VertexID];\n"
        "}\n";
    static const char psDesk[] = "#version 430\n"
                                 "layout(location = 0) flat in vec4 c;\n"
                                 "layout(location = 0) out vec4 o;\n"
                                 "void main()\n"
                                 "{\n"
                                 "    o = c;\n"
                                 "}\n";
    static const char vsEs[] =
        "#version 320 es\n"
        "layout(location = 0) flat out highp vec4 c;\n"
        "void main()\n"
        "{\n"
        "    vec2 p[3] = vec2[3](vec2(-1.0, -1.0), vec2(3.0, -1.0), vec2(-1.0, 3.0));\n"
        "    vec4 k[3] = vec4[3](vec4(1.0, 0.0, 0.0, 1.0), vec4(0.0, 1.0, 0.0, 1.0),\n"
        "                        vec4(0.0, 0.0, 1.0, 1.0));\n"
        "    gl_Position = vec4(p[gl_VertexID], 0.0, 1.0);\n"
        "    c = k[gl_VertexID];\n"
        "}\n";
    static const char psEs[] = "#version 320 es\n"
                               "precision highp float;\n"
                               "layout(location = 0) flat in highp vec4 c;\n"
                               "layout(location = 0) out highp vec4 o;\n"
                               "void main()\n"
                               "{\n"
                               "    o = c;\n"
                               "}\n";

    enum { PW = 4, PH = 4 };

    if (!startDevice("rhi_gl_test provoking vertex")) {
        return 0;
    }
    int failures = 0;
    const bool last = rhi_limits()->provokingLast;
    if (last != s_es) {
        rhi_test_log("FAIL provoking cell: RhiLimits.provokingLast %d on %s\n", (int)last,
                     s_backend);
        failures++;
    }
    RhiShader vs = textShader(RHI_STAGE_VERTEX, s_es ? vsEs : vsDesk, "provoking vs");
    RhiShader ps = textShader(RHI_STAGE_FRAGMENT, s_es ? psEs : psDesk, "provoking ps");
    RhiTexture col = rhi_create_texture(&(RhiTextureDesc){PW, PH, 1, RHI_FMT_RGBA8_UNORM,
                                                          RHI_TEX_RENDER_TARGET | RHI_TEX_COPY_SRC,
                                                          "provoking colour", 0});
    RhiPipelineDesc pd;
    memset(&pd, 0, sizeof(pd));
    pd.vertex = vs;
    pd.fragment = ps;
    pd.topology = RHI_TOPO_TRIANGLE_LIST;
    pd.cullNone = true;
    pd.blend[0].writeMask = 0xF;
    pd.colorFormats[0] = RHI_FMT_RGBA8_UNORM;
    pd.colorCount = 1;
    pd.debugName = "provoking";
    RhiPipeline pipe = (vs.id && ps.id) ? rhi_create_pipeline(&pd) : (RhiPipeline){0};
    if (!col.id || !pipe.id) {
        rhi_test_log("FAIL provoking cell: resources (shaders %u %u, pipeline %u)\n", vs.id, ps.id,
                     pipe.id);
        return endDevice("provoking cell", failures + 1);
    }
    rhi_wait_frame();
    RhiCommandList cl = rhi_begin_commands();
    RhiTextureBarrier to = {col, RHI_STATE_UNDEFINED, RHI_STATE_RENDER_TARGET};
    rhi_cmd_barrier(cl, &to, 1);
    RhiRenderPassDesc rp;
    memset(&rp, 0, sizeof(rp));
    rp.color[0].texture = col;
    rp.color[0].load = RHI_LOAD_CLEAR;
    rp.colorCount = 1;
    rp.width = PW;
    rp.height = PH;
    rhi_cmd_begin_render_pass(cl, &rp);
    rhi_cmd_set_viewport(cl, &(RhiViewport){0.0f, 0.0f, (float)PW, (float)PH, 0.0f, 1.0f});
    rhi_cmd_set_scissor(cl, &(RhiRect){0, 0, PW, PH});
    rhi_cmd_set_pipeline(cl, pipe);
    rhi_cmd_draw(cl, 3, 0, 1);
    rhi_cmd_end_render_pass(cl);
    RhiTextureBarrier back = {col, RHI_STATE_RENDER_TARGET, RHI_STATE_COPY_SRC};
    rhi_cmd_barrier(cl, &back, 1);
    rhi_end_commands(cl);
    rhi_submit(cl);
    uint8_t px[PW * PH * 4];
    uint32_t pitch = 0;
    memset(px, 0, sizeof(px));
    const uint8_t want[4] = {last ? 0 : 255, 0, last ? 255 : 0, 255};
    if (!rhi_readback_texture(col, RHI_ASPECT_COLOR, px, sizeof(px), &pitch)) {
        rhi_test_log("FAIL provoking cell: readback\n");
        failures++;
    } else {
        int bad = 0;
        for (int i = 0; i < PW * PH; i++) {
            bad += memcmp(px + i * 4, want, 4) != 0;
        }
        if (bad) {
            rhi_test_log("FAIL provoking cell: %d pixels not the %s vertex's colour (first: %u %u "
                         "%u %u)\n",
                         bad, last ? "last" : "first", px[0], px[1], px[2], px[3]);
            failures++;
        }
    }
    rhi_destroy_pipeline(pipe);
    rhi_destroy_shader(vs);
    rhi_destroy_shader(ps);
    rhi_destroy_texture(col);
    return endDevice(
        last ? "provoking cell (the last vertex)" : "provoking cell (the first vertex)", failures);
}

/* D32F and D32F_S8 depth cleared to a value whose float has every byte
 * distinct, read back by rhi_readback_texture: the same bits.  On OpenGL ES
 * the path is checked as well: the backend's draw where
 * ICO_GL_FAKE_NO_EXT names GL_NV_read_depth (or the driver lacks it),
 * glReadPixels otherwise. */
static int depthReadCell(void)
{
    enum { DW = 8, DH = 4 };

    if (!startDevice("rhi_gl_test depth read")) {
        return 0;
    }
    int failures = 0;
    const float z = 0.3141592f;
    const RhiFormat formats[2] = {RHI_FMT_D32F, RHI_FMT_D32F_S8};
    const RhiTexture noTex = {0};
    for (int f = 0; f < 2; f++) {
        RhiTexture dep = rhi_create_texture(&(RhiTextureDesc){
            DW, DH, 1, formats[f], RHI_TEX_DEPTH_STENCIL | RHI_TEX_COPY_SRC, "depth read", 0});
        if (!dep.id) {
            rhi_test_log("FAIL depth read cell: format %d not made\n", (int)formats[f]);
            failures++;
            continue;
        }
        rhi_wait_frame();
        RhiCommandList cl = rhi_begin_commands();
        clearPass(cl, noTex, (const float[4]){0, 0, 0, 0}, dep, z, DW, DH);
        rhi_end_commands(cl);
        rhi_submit(cl);
        float got[DW * DH];
        uint32_t pitch = 0;
        memset(got, 0, sizeof(got));
        int bad = 0;
        if (!rhi_readback_texture(dep, RHI_ASPECT_DEPTH, got, sizeof(got), &pitch) ||
            pitch != DW * 4) {
            rhi_test_log("FAIL depth read cell: format %d: readback (pitch %u)\n", (int)formats[f],
                         pitch);
            failures++;
        } else {
            for (int i = 0; i < DW * DH; i++) {
                bad += memcmp(&got[i], &z, 4) != 0;
            }
            if (bad) {
                rhi_test_log("FAIL depth read cell: format %d: %d values wrong (first %.9g)\n",
                             (int)formats[f], bad, (double)got[0]);
                failures++;
            }
        }
        rhi_destroy_texture(dep);
    }
    if (s_es) {
        const char *fake = getenv("ICO_GL_FAKE_NO_EXT");
        const bool hidden = fake && strstr(fake, "GL_NV_read_depth") != NULL;
        const uint32_t draws = rhi_gl_es_depth_draws();
        const bool byRead = rhi_gl_es_reads_depth();
        if ((hidden && (byRead || draws < 2u)) || (byRead && draws != 0u) ||
            (!byRead && draws < 2u)) {
            rhi_test_log(
                "FAIL depth read cell: GL_NV_read_depth %s, glReadPixels path %d, %u draws\n",
                hidden ? "hidden" : "offered", (int)byRead, draws);
            failures++;
        } else {
            rhi_test_log("rhi_gl_test: depth read on OpenGL ES by %s (%u draws)\n",
                         byRead ? "GL_NV_read_depth" : "the backend's draw", draws);
        }
    }
    return endDevice("depth read cell", failures);
}

/* Every colour format the backend has (not BC): a 4 x 2 upload of known
 * bytes (halves for RGBA16F), read back by rhi_readback_texture and copied
 * into a buffer at a row pitch wider than the rows, byte for byte.  The
 * last two: R8 and R16 at 5 texels a row (5 and 10 bytes, not whole words)
 * from byte-tight upload rows, which come out sheared when a start-up step
 * left GL_UNPACK_ALIGNMENT at 4 (the device keeps it at 1, gl_device.c
 * gl_defaults; on OpenGL ES the read copy's self-tests, gl_es_readcopy.c,
 * ran at this cell's rhi_init); their line says they ran. */
static int readFormatCell(void)
{
    enum { RWMAX = 5, RH = 2, RPITCH = 160 };

    static const struct {
        RhiFormat f;
        uint32_t texel;
        bool half;
        uint32_t w;
    } k[] = {
        {RHI_FMT_RGBA8_UNORM, 4, false, 4},  {RHI_FMT_RGBA8_UINT, 4, false, 4},
        {RHI_FMT_R8_UNORM, 1, false, 4},     {RHI_FMT_R8_UINT, 1, false, 4},
        {RHI_FMT_R16_UINT, 2, false, 4},     {RHI_FMT_RGBA16F, 8, true, 4},
        {RHI_FMT_BGRA8_UNORM, 4, false, 4},  {RHI_FMT_R32_UINT, 4, false, 4},
        {RHI_FMT_RGBA32_UINT, 16, false, 4}, {RHI_FMT_RGBA16_UINT, 8, false, 4},
        {RHI_FMT_R8_UNORM, 1, false, 5},     {RHI_FMT_R16_UINT, 2, false, 5},
    };

    if (!startDevice("rhi_gl_test read formats")) {
        return 0;
    }
    int failures = 0;
    RhiBuffer up = rhi_create_buffer(
        &(RhiBufferDesc){4096, RHI_BUF_COPY_SRC, RHI_MEM_UPLOAD, "read formats upload"});
    RhiBuffer rb = rhi_create_buffer(&(RhiBufferDesc){4096, RHI_BUF_READBACK | RHI_BUF_COPY_DST,
                                                      RHI_MEM_READBACK, "read formats readback"});
    uint8_t *upMap = up.id ? rhi_map_buffer(up) : NULL;
    const uint8_t *rbMap = rb.id ? rhi_map_buffer(rb) : NULL;
    if (!upMap || !rbMap) {
        rhi_test_log("FAIL read format cell: buffers\n");
        return endDevice("read format cell", failures + 1);
    }
    int oddRows = 0; /* the 5-texel rows that came back exact */
    for (size_t i = 0; i < sizeof k / sizeof k[0]; i++) {
        const uint32_t rw = k[i].w;
        const uint32_t rowBytes = rw * k[i].texel;
        const int failed = failures;
        uint8_t src[RWMAX * RH * 16];
        for (uint32_t b = 0; b < rowBytes * RH; b++) {
            src[b] = (uint8_t)(17u * b + 3u * (uint32_t)i + 1u);
        }
        if (k[i].half) { /* finite halves: 0x3000 + n, exact through a float */
            for (uint32_t h = 0; h < rowBytes * RH / 2u; h++) {
                const uint16_t v = (uint16_t)(0x3000u + 37u * h);
                memcpy(src + 2u * h, &v, 2);
            }
        }
        memcpy(upMap, src, (size_t)rowBytes * RH);
        RhiTexture t = rhi_create_texture(&(RhiTextureDesc){
            rw, RH, 1, k[i].f, RHI_TEX_RENDER_TARGET | RHI_TEX_COPY_SRC | RHI_TEX_COPY_DST,
            "read format", 0});
        if (!t.id) {
            rhi_test_log("FAIL read format cell: format %d not made\n", (int)k[i].f);
            failures++;
            continue;
        }
        rhi_wait_frame();
        RhiCommandList cl = rhi_begin_commands();
        RhiTextureBarrier toDst = {t, RHI_STATE_UNDEFINED, RHI_STATE_COPY_DST};
        rhi_cmd_barrier(cl, &toDst, 1);
        rhi_cmd_copy_buffer_to_texture(cl, up, 0, rowBytes, t, 0, (RhiRect){0, 0, rw, RH});
        RhiTextureBarrier toSrc = {t, RHI_STATE_COPY_DST, RHI_STATE_COPY_SRC};
        rhi_cmd_barrier(cl, &toSrc, 1);
        rhi_cmd_copy_texture_to_buffer(cl, t, RHI_ASPECT_COLOR, (RhiRect){0, 0, rw, RH}, rb, 64,
                                       RPITCH);
        rhi_end_commands(cl);
        rhi_submit(cl);
        rhi_wait_idle();
        rbMap = rhi_map_buffer(rb); /* past the copy (rhi.h), as in copyCell */
        uint8_t got[RWMAX * RH * 16];
        uint32_t pitch = 0;
        memset(got, 0, sizeof(got));
        if (!rhi_readback_texture(t, RHI_ASPECT_COLOR, got, sizeof(got), &pitch) ||
            pitch != rowBytes || memcmp(got, src, (size_t)rowBytes * RH) != 0) {
            rhi_test_log("FAIL read format cell: format %d: rhi_readback_texture (pitch %u; first "
                         "bytes %02x %02x %02x %02x, want %02x %02x %02x %02x)\n",
                         (int)k[i].f, pitch, got[0], got[1], got[2], got[3], src[0], src[1], src[2],
                         src[3]);
            failures++;
        }
        for (uint32_t y = 0; y < RH; y++) {
            if (memcmp(rbMap + 64 + (size_t)y * RPITCH, src + (size_t)y * rowBytes, rowBytes) !=
                0) {
                rhi_test_log("FAIL read format cell: format %d: the copy into a buffer, row %u\n",
                             (int)k[i].f, y);
                failures++;
                break;
            }
        }
        rhi_destroy_texture(t);
        oddRows += rw % 4u != 0u && failures == failed;
    }
    rhi_destroy_buffer(up);
    rhi_destroy_buffer(rb);
    if (oddRows == 2) {
        rhi_test_log("rhi_gl_test: read format cell: R8 and R16 at 5 texels a row (rows of 5 and "
                     "10 bytes) uploaded and read back byte for byte\n");
    }
    return endDevice("read format cell", failures);
}

/* The window path on an SDL offscreen window, `frames` pictures of it: 0
 * passed, 1 failed, 77 no OpenGL window.  Run twice (main): the 10 s line of
 * OpenGL ES's calls counts from the device before nothing (gl_calls_forget),
 * the 7th present having begun a span that the first device never ended. */
static int swapchainPass(int frames)
{
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        rhi_test_log("SKIP rhi_gl_test swapchain: SDL_Init: %s\n", SDL_GetError());
        return 77;
    }
    SDL_Window *win = SDL_CreateWindow("rhi_gl_test", 64, 48, SDL_WINDOW_OPENGL);
    if (!win) {
        rhi_test_log("SKIP rhi_gl_test swapchain: no OpenGL window: %s\n", SDL_GetError());
        SDL_Quit();
        return 77;
    }
    int failures = 0;
    RhiDeviceDesc dd = {win, true, true, "rhi_gl_test swapchain", NULL};
    if (!rhi_create_backend(s_backend) || !rhi_init(&dd)) {
        rhi_test_log("FAIL swapchain: rhi_init with a window failed (see above)\n");
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 1;
    }
    if (rhi_swapchain_format() != RHI_FMT_RGBA8_UNORM) {
        rhi_test_log("FAIL swapchain format %d\n", (int)rhi_swapchain_format());
        failures++;
    }
    RhiStats s0, s1;
    rhi_get_stats(&s0);
    for (int n = 0; n < frames && !failures; n++) {
        uint32_t w = n < 3 ? 64u : 96u, h = n < 3 ? 48u : 64u;
        if (n == 3) {
            SDL_SetWindowSize(win, (int)w, (int)h);
            SDL_SyncWindow(win);
            if (!rhi_resize_swapchain(w, h, true)) {
                rhi_test_log("FAIL rhi_resize_swapchain\n");
                failures++;
                break;
            }
        }
        uint32_t sw = 0, sh = 0;
        if (!rhi_swapchain_size(&sw, &sh) || sw != w || sh != h) {
            rhi_test_log("FAIL swapchain frame %d: size %ux%u, expected %ux%u\n", n, sw, sh, w, h);
            failures++;
            break;
        }
        failures += swapFrame(n, w, h);
    }
    rhi_get_stats(&s1);
    const uint64_t presents = s1.presents - s0.presents;
    rhi_test_log("rhi_gl_test swapchain: %llu presents, mode %s, last shown %d\n",
                 (unsigned long long)presents, rhi_present_mode_name(), (int)rhi_present_shown());
    if (!failures && presents != (uint64_t)frames) {
        rhi_test_log("FAIL swapchain: %llu presents counted (want %d)\n",
                     (unsigned long long)presents, frames);
        failures++;
    }
    rhi_wait_idle();
    rhi_shutdown();
    if (rhi_gl_debug_error_count()) {
        rhi_test_log("FAIL swapchain: %u debug output error(s)\n", rhi_gl_debug_error_count());
        failures++;
    }
    SDL_DestroyWindow(win);
    SDL_Quit();
    if (!failures) {
        rhi_test_log("rhi_gl_test swapchain: all checks passed\n");
    }
    return failures ? 1 : 0;
}

static int stencilViewCell(void);
static int readOrderCell(void);
static int storageCopyCell(void);

int main(int argc, char **argv)
{
    const char *want = getenv("ICO_RHI_BACKEND");
    if (want && (strcmp(want, "opengles") == 0 || strcmp(want, "gles") == 0)) {
        s_backend = "opengles";
        s_es = true;
    }
    const RhiTestConfig cfg = {s_backend, s_es ? "rhi_gl_test (OpenGL ES)" : "rhi_gl_test", true,
                               NULL, rhi_gl_debug_error_count};
    if (argc > 1 && strcmp(argv[1], "stores") == 0) {
        /* rhi_gl_stores: the vertex shaders' stores (rhi_test_stores.c): 77
           until the OpenGL backend reports them (RhiLimits.vertexStores) */
        return rhi_test_vertex_stores(&cfg);
    }
    if (argc > 1 && strcmp(argv[1], "compute") == 0) {
        /* rhi_gl_compute: the compute stores (rhi_test_compute.c): 77 after
           checking that the bracket refuses and a dispatch counts nothing,
           until the OpenGL backend reports them (RhiLimits.computeStores) */
        return rhi_test_compute_stores(&cfg);
    }
    const int rc = rhi_test_run_cells(&cfg);
    if (rc == 77) {
        rhi_test_log("SKIP rhi_gl_test: no OpenGL context\n");
        return 77;
    }
    int failures = rc != 0;
    failures += copyCell();
    failures += busyCell();
    failures += provokingCell();
    failures += depthReadCell();
    failures += readFormatCell();
    failures += stencilViewCell();
    failures += readOrderCell();
    failures += storageCopyCell();
    failures += swapchainPass(7) == 1;
    const int swap = swapchainPass(6);
    failures += swap == 1;
    if (failures) {
        rhi_test_log("rhi_gl_test: FAILED\n");
        return 1;
    }
    rhi_test_log("rhi_gl_test: all checks passed%s\n",
                 swap == 77 ? " (the swapchain skipped: no OpenGL window)" : "");
    return 0;
}

/* The stencil read's view (RhiLimits.stencilView, gl_resource.c): a
 * sampled D32F_S8 texture made, with no debug output error.  Under the
 * tests' ICO_GL_FAKE_STENCIL_VIEW=refused (a driver that refuses a view of
 * a depth-stencil storage: the Adreno 640's GL error 0x0502 at the SCENE
 * texture) the device's start probes it, so the limit is off before any
 * texture asks for the view and no error is raised; otherwise llvmpipe
 * makes the view and the limit is on.  On OpenGL ES a refused view leaves
 * the stencil read to the texture's own mode (gl_device.c
 * gl_stencil_mode_limit): the limit stays on there, unless
 * ICO_RHI_GL_STENCIL_MODE=0 switches that off. */
static int stencilViewCell(void)
{
    enum { SW = 8, SH = 4 };

    if (!startDevice("rhi_gl_test stencil view")) {
        return 0;
    }
    int failures = 0;
    const char *fake = getenv("ICO_GL_FAKE_STENCIL_VIEW");
    const bool refused = fake && strcmp(fake, "refused") == 0;
    const char *modeEnv = getenv("ICO_RHI_GL_STENCIL_MODE");
    const bool byMode =
        strcmp(s_backend, "opengles") == 0 && !(modeEnv && strcmp(modeEnv, "0") == 0);
    const bool want = !refused || byMode;
    const bool before = rhi_limits()->stencilView;
    RhiTexture dep = rhi_create_texture(&(RhiTextureDesc){
        SW, SH, 1, RHI_FMT_D32F_S8, RHI_TEX_DEPTH_STENCIL | RHI_TEX_SAMPLED, "stencil view", 0});
    if (!dep.id) {
        rhi_test_log("FAIL stencil view cell: the sampled D32F_S8 texture not made\n");
        failures++;
    } else {
        rhi_destroy_texture(dep);
    }
    const bool after = rhi_limits()->stencilView;
    if (before != want || after != before) {
        rhi_test_log("FAIL stencil view cell: the limit %d at the start, %d after the texture "
                     "(the view %s)\n",
                     (int)before, (int)after,
                     refused ? (byMode ? "refused by the fake, the texture's own mode instead"
                                       : "refused by the fake")
                             : "offered");
        failures++;
    } else {
        rhi_test_log("rhi_gl_test: stencil view %s at the start\n", before ? "on" : "off");
    }
    return endDevice("stencil view cell", failures);
}

/* A copy out of a target drawn since a pass that sampled it (gl_cmd.c gl_read_order): per round,
 * A gets the held picture by a copy, a pass on B samples A, a pass on A clears it to the
 * round's colour, a pass clears D (the framebuffer moves on), and A's column 4 is copied into
 * C, read back.  The copy reads the round's colour every round.  Mesa's llvmpipe with its
 * rasterizer threads asks its scenes whether one writes A and stops at the first that names A
 * at all (lp_setup.c lp_setup_is_resource_referenced): the earlier scene that only samples A
 * answers "read", so the copy (a read of A) starts before the scene that writes A has run, and
 * reads the held picture; the backend's wait before such a copy on that driver keeps it in
 * order (the held scene's border columns, rd_hold.c and rd_blur_border.c, read this way) */
static int readOrderCell(void)
{
    static const char vsDesk[] =
        "#version 430\n"
        "void main()\n"
        "{\n"
        "    vec2 p[3] = vec2[3](vec2(-1.0, -1.0), vec2(3.0, -1.0), vec2(-1.0, 3.0));\n"
        "    gl_Position = vec4(p[gl_VertexID], 0.0, 1.0);\n"
        "}\n";
    static const char psDesk[] = "#version 430\n"
                                 "layout(binding = 16) uniform sampler2D s;\n"
                                 "layout(location = 0) out vec4 o;\n"
                                 "void main()\n"
                                 "{\n"
                                 "    o = texelFetch(s, ivec2(gl_FragCoord.xy), 0) * 0.5;\n"
                                 "}\n";
    static const char vsEs[] =
        "#version 320 es\n"
        "void main()\n"
        "{\n"
        "    vec2 p[3] = vec2[3](vec2(-1.0, -1.0), vec2(3.0, -1.0), vec2(-1.0, 3.0));\n"
        "    gl_Position = vec4(p[gl_VertexID], 0.0, 1.0);\n"
        "}\n";
    static const char psEs[] = "#version 320 es\n"
                               "precision highp float;\n"
                               "layout(binding = 16) uniform highp sampler2D s;\n"
                               "layout(location = 0) out highp vec4 o;\n"
                               "void main()\n"
                               "{\n"
                               "    o = texelFetch(s, ivec2(gl_FragCoord.xy), 0) * 0.5;\n"
                               "}\n";

    enum { OW = 256, OH = 128, ROUNDS = 8 };

    if (!startDevice("rhi_gl_test read order")) {
        return 0;
    }
    int failures = 0;
    const uint32_t rt = RHI_TEX_RENDER_TARGET | RHI_TEX_COPY_SRC;
    RhiTexture a = rhi_create_texture(&(RhiTextureDesc){
        OW, OH, 1, RHI_FMT_RGBA8_UNORM, rt | RHI_TEX_SAMPLED | RHI_TEX_COPY_DST, "order A", 0});
    RhiTexture b =
        rhi_create_texture(&(RhiTextureDesc){OW, OH, 1, RHI_FMT_RGBA8_UNORM, rt, "order B", 0});
    RhiTexture d =
        rhi_create_texture(&(RhiTextureDesc){OW, OH, 1, RHI_FMT_RGBA8_UNORM, rt, "order D", 0});
    RhiTexture held =
        rhi_create_texture(&(RhiTextureDesc){OW, OH, 1, RHI_FMT_RGBA8_UNORM, rt, "order held", 0});
    RhiTexture c = rhi_create_texture(&(RhiTextureDesc){
        2, OH, 1, RHI_FMT_RGBA8_UNORM, RHI_TEX_COPY_DST | RHI_TEX_COPY_SRC, "order C", 0});
    RhiShader vs = textShader(RHI_STAGE_VERTEX, s_es ? vsEs : vsDesk, "order vs");
    RhiShader ps = textShader(RHI_STAGE_FRAGMENT, s_es ? psEs : psDesk, "order ps");
    const RhiBindSlot slot = {0, RHI_BIND_SAMPLED_TEXTURE, 1u << RHI_STAGE_FRAGMENT};
    const RhiBindGroupLayout layout =
        rhi_create_bind_group_layout(&(RhiBindGroupLayoutDesc){&slot, 1, "order group"});
    RhiPipelineDesc pd;
    memset(&pd, 0, sizeof(pd));
    pd.vertex = vs;
    pd.fragment = ps;
    pd.layouts = &layout;
    pd.layoutCount = 1;
    pd.topology = RHI_TOPO_TRIANGLE_LIST;
    pd.cullNone = true;
    pd.blend[0].writeMask = 0xF;
    pd.colorFormats[0] = RHI_FMT_RGBA8_UNORM;
    pd.colorCount = 1;
    pd.debugName = "order sample A";
    RhiPipeline pipe = vs.id && ps.id && layout.id ? rhi_create_pipeline(&pd) : (RhiPipeline){0};
    if (!a.id || !b.id || !d.id || !held.id || !c.id || !pipe.id) {
        rhi_test_log("FAIL read order cell: resources (pipeline %u)\n", pipe.id);
        return endDevice("read order cell", failures + 1);
    }
    static const float heldCol[4] = {55.0f / 255.0f, 64.0f / 255.0f, 71.0f / 255.0f, 0.0f};
    static const float none[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    const RhiTexture noTex = {0};
    int bad = 0;
    uint8_t first[4] = {0, 0, 0, 0};
    for (int r = 0; r < ROUNDS; r++) {
        const uint8_t v = (uint8_t)(10 + 20 * r);
        const float col[4] = {(float)v / 255.0f, 26.0f / 255.0f, 29.0f / 255.0f, 76.0f / 255.0f};
        rhi_wait_frame();
        RhiCommandList cl = rhi_begin_commands();
        clearPass(cl, held, heldCol, noTex, 0.0f, OW, OH); /* left in COPY_SRC */
        RhiTextureBarrier toDst = {a, r ? RHI_STATE_COPY_SRC : RHI_STATE_UNDEFINED,
                                   RHI_STATE_COPY_DST};
        rhi_cmd_barrier(cl, &toDst, 1);
        rhi_cmd_copy_texture(cl, held, (RhiRect){0, 0, OW, OH}, a, 0, 0);
        RhiTextureBarrier toRead[2] = {{a, RHI_STATE_COPY_DST, RHI_STATE_SHADER_READ},
                                       {b, RHI_STATE_UNDEFINED, RHI_STATE_RENDER_TARGET}};
        rhi_cmd_barrier(cl, toRead, 2);
        RhiRenderPassDesc rp;
        memset(&rp, 0, sizeof(rp));
        rp.color[0].texture = b;
        rp.color[0].load = RHI_LOAD_CLEAR;
        rp.colorCount = 1;
        rp.width = OW;
        rp.height = OH;
        rhi_cmd_begin_render_pass(cl, &rp);
        rhi_cmd_set_viewport(cl, &(RhiViewport){0.0f, 0.0f, (float)OW, (float)OH, 0.0f, 1.0f});
        rhi_cmd_set_scissor(cl, &(RhiRect){0, 0, OW, OH});
        rhi_cmd_set_pipeline(cl, pipe);
        RhiBinding tb;
        memset(&tb, 0, sizeof(tb));
        tb.slot = 0;
        tb.type = RHI_BIND_SAMPLED_TEXTURE;
        tb.texture = a;
        rhi_cmd_set_bind_group(cl, 0, rhi_create_bind_group(&(RhiBindGroupDesc){layout, &tb, 1}));
        rhi_cmd_draw(cl, 3, 0, 1);
        rhi_cmd_end_render_pass(cl);
        RhiTextureBarrier toTarget = {a, RHI_STATE_SHADER_READ, RHI_STATE_UNDEFINED};
        rhi_cmd_barrier(cl, &toTarget, 1);
        clearPass(cl, a, col, noTex, 0.0f, OW, OH);  /* A written, left in COPY_SRC */
        clearPass(cl, d, none, noTex, 0.0f, OW, OH); /* the framebuffer moves on */
        RhiTextureBarrier toC = {c, r ? RHI_STATE_COPY_SRC : RHI_STATE_UNDEFINED,
                                 RHI_STATE_COPY_DST};
        rhi_cmd_barrier(cl, &toC, 1);
        rhi_cmd_copy_texture(cl, a, (RhiRect){4, 0, 2, OH}, c, 0, 0);
        RhiTextureBarrier back[2] = {{c, RHI_STATE_COPY_DST, RHI_STATE_COPY_SRC},
                                     {b, RHI_STATE_RENDER_TARGET, RHI_STATE_UNDEFINED}};
        rhi_cmd_barrier(cl, back, 2);
        rhi_end_commands(cl);
        rhi_submit(cl);
        uint8_t px[2 * OH * 4];
        uint32_t pitch = 0;
        memset(px, 0, sizeof(px));
        if (!rhi_readback_texture(c, RHI_ASPECT_COLOR, px, sizeof(px), &pitch)) {
            rhi_test_log("FAIL read order cell: readback\n");
            failures++;
            break;
        }
        const uint8_t *q = px + (size_t)(OH / 2) * pitch;
        if (q[0] != v || q[1] != 26 || q[2] != 29 || q[3] != 76) {
            if (!bad) {
                memcpy(first, q, 4);
            }
            bad++;
        }
    }
    if (bad) {
        rhi_test_log("FAIL read order cell: %d of %d rounds' copies read A before its clear "
                     "(the first: %u %u %u %u, the held picture is 55 64 71 0)\n",
                     bad, ROUNDS, first[0], first[1], first[2], first[3]);
        failures++;
    }
    rhi_destroy_pipeline(pipe);
    rhi_destroy_bind_group_layout(layout);
    rhi_destroy_shader(vs);
    rhi_destroy_shader(ps);
    rhi_destroy_texture(a);
    rhi_destroy_texture(b);
    rhi_destroy_texture(d);
    rhi_destroy_texture(held);
    rhi_destroy_texture(c);
    return endDevice("read order cell", failures);
}

/* A draw's storage block after a read copy in the same list (gl_es_readcopy.c): pass A draws
 * the word of a storage block at register t0 (OpenGL ES's point 0, desktop OpenGL's 16), A's
 * RGBA8 texels are copied into a read-back buffer (on OpenGL ES the compute dispatch, which
 * binds point 0 for its own block and unbinds it), and pass B draws with the same pipeline and
 * bind group: B must hold the word too, and the copy A's.  Before the dispatch forgot the
 * command code's shadow of the binding points, B's draw kept the shadow's word that the group
 * was bound and read an empty point 0 (zeros on llvmpipe): the fog's edge probe's depth copy
 * then darkened the VU draws after it with the VU pre-pass off (rd_gles_ab_prepass_default) */
static int storageCopyCell(void)
{
    static const char vsDesk[] =
        "#version 430\n"
        "void main()\n"
        "{\n"
        "    vec2 p[3] = vec2[3](vec2(-1.0, -1.0), vec2(3.0, -1.0), vec2(-1.0, 3.0));\n"
        "    gl_Position = vec4(p[gl_VertexID], 0.0, 1.0);\n"
        "}\n";
    static const char psDesk[] = "#version 430\n"
                                 "layout(std430, binding = 16) readonly buffer S { uint w[]; } s;\n"
                                 "layout(location = 0) out vec4 o;\n"
                                 "void main()\n"
                                 "{\n"
                                 "    o = unpackUnorm4x8(s.w[0]);\n"
                                 "}\n";
    static const char vsEs[] =
        "#version 320 es\n"
        "void main()\n"
        "{\n"
        "    vec2 p[3] = vec2[3](vec2(-1.0, -1.0), vec2(3.0, -1.0), vec2(-1.0, 3.0));\n"
        "    gl_Position = vec4(p[gl_VertexID], 0.0, 1.0);\n"
        "}\n";
    static const char psEs[] =
        "#version 320 es\n"
        "precision highp float;\n"
        "layout(std430, binding = 0) readonly buffer S { highp uint w[]; } s;\n"
        "layout(location = 0) out highp vec4 o;\n"
        "void main()\n"
        "{\n"
        "    o = unpackUnorm4x8(s.w[0]);\n"
        "}\n";

    enum { SW = 8, SH = 4 };

    static const uint8_t want[4] = {0x5A, 0x81, 0x3C, 0xC3};

    if (!startDevice("rhi_gl_test storage after copy")) {
        return 0;
    }
    int failures = 0;
    const uint32_t rt = RHI_TEX_RENDER_TARGET | RHI_TEX_COPY_SRC;
    RhiTexture a =
        rhi_create_texture(&(RhiTextureDesc){SW, SH, 1, RHI_FMT_RGBA8_UNORM, rt, "storage A", 0});
    RhiTexture b =
        rhi_create_texture(&(RhiTextureDesc){SW, SH, 1, RHI_FMT_RGBA8_UNORM, rt, "storage B", 0});
    RhiBuffer sb = rhi_create_buffer(&(RhiBufferDesc){256, RHI_BUF_STORAGE_READ | RHI_BUF_COPY_SRC,
                                                      RHI_MEM_UPLOAD, "storage word"});
    RhiBuffer rb = rhi_create_buffer(&(RhiBufferDesc){
        SW * SH * 4, RHI_BUF_READBACK | RHI_BUF_COPY_DST, RHI_MEM_READBACK, "storage readback"});
    RhiShader vs = textShader(RHI_STAGE_VERTEX, s_es ? vsEs : vsDesk, "storage vs");
    RhiShader ps = textShader(RHI_STAGE_FRAGMENT, s_es ? psEs : psDesk, "storage ps");
    const RhiBindSlot slot = {0, RHI_BIND_STORAGE_BUFFER, 1u << RHI_STAGE_FRAGMENT};
    const RhiBindGroupLayout layout =
        rhi_create_bind_group_layout(&(RhiBindGroupLayoutDesc){&slot, 1, "storage group"});
    RhiPipelineDesc pd;
    memset(&pd, 0, sizeof(pd));
    pd.vertex = vs;
    pd.fragment = ps;
    pd.layouts = &layout;
    pd.layoutCount = 1;
    pd.topology = RHI_TOPO_TRIANGLE_LIST;
    pd.cullNone = true;
    pd.blend[0].writeMask = 0xF;
    pd.colorFormats[0] = RHI_FMT_RGBA8_UNORM;
    pd.colorCount = 1;
    pd.debugName = "storage word";
    RhiPipeline pipe = vs.id && ps.id && layout.id ? rhi_create_pipeline(&pd) : (RhiPipeline){0};
    rhi_wait_frame();
    uint8_t *m = sb.id ? rhi_map_buffer(sb) : NULL;
    if (!a.id || !b.id || !rb.id || !m || !pipe.id) {
        rhi_test_log("FAIL storage after copy cell: resources (pipeline %u)\n", pipe.id);
        return endDevice("storage after copy cell", failures + 1);
    }
    memset(m, 0, 256);
    memcpy(m, want, 4);
    RhiBinding sbind;
    memset(&sbind, 0, sizeof(sbind));
    sbind.slot = 0;
    sbind.type = RHI_BIND_STORAGE_BUFFER;
    sbind.buffer = sb;
    sbind.offset = 0;
    sbind.size = 256;
    const RhiBindGroup g = rhi_create_bind_group(&(RhiBindGroupDesc){layout, &sbind, 1});
    RhiCommandList cl = rhi_begin_commands();
    for (int k = 0; k < 2; k++) {
        const RhiTexture t = k ? b : a;
        RhiTextureBarrier to = {t, RHI_STATE_UNDEFINED, RHI_STATE_RENDER_TARGET};
        rhi_cmd_barrier(cl, &to, 1);
        RhiRenderPassDesc rp;
        memset(&rp, 0, sizeof(rp));
        rp.color[0].texture = t;
        rp.color[0].load = RHI_LOAD_CLEAR;
        rp.colorCount = 1;
        rp.width = SW;
        rp.height = SH;
        rhi_cmd_begin_render_pass(cl, &rp);
        rhi_cmd_set_viewport(cl, &(RhiViewport){0.0f, 0.0f, (float)SW, (float)SH, 0.0f, 1.0f});
        rhi_cmd_set_scissor(cl, &(RhiRect){0, 0, SW, SH});
        rhi_cmd_set_pipeline(cl, pipe);
        rhi_cmd_set_bind_group(cl, 0, g);
        rhi_cmd_draw(cl, 3, 0, 1);
        rhi_cmd_end_render_pass(cl);
        RhiTextureBarrier back = {t, RHI_STATE_RENDER_TARGET, RHI_STATE_COPY_SRC};
        rhi_cmd_barrier(cl, &back, 1);
        if (k == 0) { /* between the two draws: A into the read-back buffer */
            rhi_cmd_copy_texture_to_buffer(cl, a, RHI_ASPECT_COLOR, (RhiRect){0, 0, SW, SH}, rb, 0,
                                           SW * 4);
        }
    }
    rhi_end_commands(cl);
    rhi_submit(cl);
    rhi_wait_idle();
    const uint8_t *rbMap = rhi_map_buffer(rb); /* past the copy (rhi.h), as in copyCell */
    for (int k = 0; k < 3; k++) {
        uint8_t px[SW * SH * 4];
        uint32_t pitch = SW * 4;
        memset(px, 0, sizeof(px));
        const char *what = k == 0 ? "A" : k == 1 ? "B (drawn after the copy)" : "the copy of A";
        if (k < 2 && !rhi_readback_texture(k ? b : a, RHI_ASPECT_COLOR, px, sizeof(px), &pitch)) {
            rhi_test_log("FAIL storage after copy cell: %s: readback\n", what);
            failures++;
            continue;
        }
        if (k == 2) {
            if (!rbMap) {
                rhi_test_log("FAIL storage after copy cell: the read-back buffer not mapped\n");
                failures++;
                continue;
            }
            memcpy(px, rbMap, sizeof(px));
        }
        int bad = 0;
        for (uint32_t y = 0; y < SH; y++) {
            for (uint32_t x = 0; x < SW; x++) {
                bad += memcmp(px + (size_t)y * pitch + x * 4u, want, 4) != 0;
            }
        }
        if (bad) {
            rhi_test_log("FAIL storage after copy cell: %s: %d of %d texels not the storage "
                         "block's word (the first: %02x %02x %02x %02x, want %02x %02x %02x "
                         "%02x)\n",
                         what, bad, SW * SH, px[0], px[1], px[2], px[3], want[0], want[1], want[2],
                         want[3]);
            failures++;
        }
    }
    if (!failures) {
        rhi_test_log("rhi_gl_test: storage after copy cell: the draw after a read copy in the "
                     "same list read its storage block's word (%02x %02x %02x %02x) at every "
                     "texel\n",
                     want[0], want[1], want[2], want[3]);
    }
    rhi_destroy_pipeline(pipe);
    rhi_destroy_bind_group_layout(layout);
    rhi_destroy_shader(vs);
    rhi_destroy_shader(ps);
    rhi_destroy_buffer(sb);
    rhi_destroy_buffer(rb);
    rhi_destroy_texture(a);
    rhi_destroy_texture(b);
    return endDevice("storage after copy cell", failures);
}
