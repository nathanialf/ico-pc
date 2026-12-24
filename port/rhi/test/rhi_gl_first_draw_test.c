/* rhi_gl_first_draw_test.c: a pipeline's first draw made when the pipeline
 * is (port/rhi/gl/gl_warm.c, issue 243), on llvmpipe taken as a virtual
 * graphics device whose driver holds each program pair's first draw
 * (ICO_GL_FAKE_LATE_COMPILE_MS), headless:
 *   slow  a batch of four pipelines with four program pairs, each first draw
 *         held 150 ms under a GPU hang limit of 0.12 s: all made, the device
 *         not lost (the time an OpenGL driver is given is four times the
 *         limit; the limit itself, the rule before, lost it at the first),
 *         the batch's wait function called after each but the last with the
 *         count, the window's pump and moved hooks called meanwhile, 600 ms
 *         or more in all; a second pipeline of a held pair made at once;
 *   state a pipeline made inside an open render pass leaves the pass as it
 *         was: the pass's own pipeline then draws its colour into the pass's
 *         target, the new one draws right in a later pass;
 *   dead  a driver that never signals: lost at four times the limit (0.48 s),
 *         and later pipelines are made without a wait.
 * Exits 0 passed, 1 failed, 77 skipped (no OpenGL device). */
#include "rhi.h"
#include "rhi_patience.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W 8u
#define H 4u

static int s_fail;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: %s: ", __FILE__, __LINE__, #c);                                    \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            s_fail++;                                                                              \
        }                                                                                          \
    } while (0)

static const char kVs[] = "#version 430\n"
                          "out gl_PerVertex { vec4 gl_Position; };\n"
                          "void main() { vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);\n"
                          "gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0); }\n";

static void setVar(const char *name, const char *v)
{
#if defined(_WIN32)
    _putenv_s(name, v);
#else
    setenv(name, v, 1);
#endif
}

static int s_pumps, s_moved, s_waits;
static uint32_t s_counts[8];

static void pump(void *ctx, const char *what, uint64_t heldNs)
{
    (void)ctx;
    (void)heldNs;
    s_pumps += strstr(what, "first draw") != NULL;
}

static void moved(void *ctx)
{
    (void)ctx;
    s_moved++;
}

static void batchWait(void *ctx, uint32_t finished)
{
    (void)ctx;
    if (s_waits < 8) {
        s_counts[s_waits] = finished;
    }
    s_waits++;
}

static RhiShader shader(RhiShaderStage stage, const char *text, const char *name)
{
    RhiShaderDesc d;
    memset(&d, 0, sizeof(d));
    d.stage = stage;
    d.bytecode = text;
    d.bytecodeSize = strlen(text);
    d.debugName = name;
    return rhi_create_shader(&d);
}

/* a fragment shader of one colour (k/4, its own program) */
static RhiShader colour(int k)
{
    char text[200], name[32];
    snprintf(text, sizeof(text),
             "#version 430\nlayout(location = 0) out vec4 o;\n"
             "void main() { o = vec4(%d.0 / 4.0, 1.0, 0.0, 1.0); }\n",
             k);
    snprintf(name, sizeof(name), "first_draw_%d_ps", k);
    return shader(RHI_STAGE_FRAGMENT, text, name);
}

static RhiPipelineDesc desc(RhiShader vs, RhiShader fs, const char *name)
{
    RhiPipelineDesc d;
    memset(&d, 0, sizeof(d));
    d.vertex = vs;
    d.fragment = fs;
    d.cullNone = true;
    d.colorFormats[0] = RHI_FMT_RGBA8_UNORM;
    d.colorCount = 1;
    d.blend[0].writeMask = 15;
    d.debugName = name;
    return d;
}

static bool up(const char *holdMs, const RhiWaitHooks *hooks)
{
    setVar("ICO_GPU_HANG_LIMIT", "0.12");
    setVar("ICO_GL_FAKE_LATE_COMPILE_MS", holdMs);
    rhi_set_wait_hooks(hooks);
    RhiDeviceDesc dd = {NULL, false, false, "rhi_gl_first_draw_test", NULL};
    return rhi_create_backend("opengl") && rhi_init(&dd);
}

static void drawInto(RhiCommandList cl, RhiTexture t, RhiPipeline first, const RhiPipelineDesc *mid,
                     RhiPipeline *made)
{
    RhiRenderPassDesc rp;
    memset(&rp, 0, sizeof(rp));
    rp.color[0].texture = t;
    rp.color[0].load = RHI_LOAD_CLEAR;
    rp.color[0].store = RHI_STORE_STORE;
    rp.colorCount = 1;
    rp.width = W;
    rp.height = H;
    rhi_cmd_begin_render_pass(cl, &rp);
    rhi_cmd_set_pipeline(cl, first);
    if (mid) {
        *made = rhi_create_pipeline(mid);
    }
    rhi_cmd_draw(cl, 3, 0, 1);
    rhi_cmd_end_render_pass(cl);
}

static void checkTexture(RhiTexture t, int red, const char *what)
{
    uint8_t px[W * H * 4];
    uint32_t pitch = 0;
    memset(px, 0xCD, sizeof(px));
    CHECK(rhi_readback_texture(t, RHI_ASPECT_COLOR, px, sizeof(px), &pitch) && pitch == W * 4,
          "%s: read back", what);
    int bad = 0;
    for (uint32_t i = 0; i < W * H; i++) {
        bad += abs(px[i * 4] - red) > 1 || px[i * 4 + 1] != 255 || px[i * 4 + 2] != 0;
    }
    CHECK(bad == 0, "%s: %d of %u pixels differ (the first %d %d %d)", what, bad, W * H, px[0],
          px[1], px[2]);
}

/* a pass of two targets behind a draw that blended by the second source: the
 * other side of such a device keeps that function and refuses the pass's
 * draws (ICO_GL_FAKE_DUAL_KEPT; gl_cmd.c gl_host_blend) */
static void keptBlend(RhiShader vs)
{
    static const char dualFs[] = "#version 450\n"
                                 "layout(location = 0, index = 0) out vec4 a;\n"
                                 "layout(location = 0, index = 1) out vec4 b;\n"
                                 "void main() { a = vec4(1.0); b = vec4(0.5); }\n";
    static const char twoFs[] = "#version 450\n"
                                "layout(location = 0) out vec4 a;\n"
                                "layout(location = 1) out vec4 b;\n"
                                "void main() { a = vec4(1.0, 1.0, 0.0, 1.0); b = a; }\n";
    if (!rhi_limits()->dualSourceBlend) {
        return;
    }
    RhiPipelineDesc dd = desc(vs, shader(RHI_STAGE_FRAGMENT, dualFs, "dual_ps"), "dual");
    dd.blend[0].enable = true;
    dd.blend[0].srcColor = RHI_BF_ONE;
    dd.blend[0].dstColor = RHI_BF_SRC1_ALPHA;
    dd.blend[0].srcAlpha = RHI_BF_ONE;
    dd.blend[0].dstAlpha = RHI_BF_ZERO;
    RhiPipelineDesc td = desc(vs, shader(RHI_STAGE_FRAGMENT, twoFs, "two_ps"), "two");
    td.colorFormats[1] = RHI_FMT_RGBA8_UNORM;
    td.colorCount = 2;
    td.blend[1].writeMask = 15;
    RhiTexture t[3];
    for (int i = 0; i < 3; i++) {
        t[i] = rhi_create_texture(&(RhiTextureDesc){W, H, 1, RHI_FMT_RGBA8_UNORM,
                                                    RHI_TEX_RENDER_TARGET | RHI_TEX_COPY_SRC,
                                                    "kept blend target", 0});
    }
    const RhiPipeline two = rhi_create_pipeline(&td), dual = rhi_create_pipeline(&dd);
    RhiCommandList cl = rhi_begin_commands();
    drawInto(cl, t[2], dual, NULL, NULL);
    RhiRenderPassDesc rp;
    memset(&rp, 0, sizeof(rp));
    for (int i = 0; i < 2; i++) {
        rp.color[i].texture = t[i];
        rp.color[i].load = RHI_LOAD_CLEAR;
        rp.color[i].store = RHI_STORE_STORE;
    }
    rp.colorCount = 2;
    rp.width = W;
    rp.height = H;
    rhi_cmd_begin_render_pass(cl, &rp);
    rhi_cmd_set_pipeline(cl, two);
    rhi_cmd_draw(cl, 3, 0, 1);
    rhi_cmd_end_render_pass(cl);
    rhi_end_commands(cl);
    rhi_submit(cl);
    rhi_wait_idle();
    checkTexture(t[0], 255, "two targets behind a dual-source blend, the first");
    checkTexture(t[1], 255, "two targets behind a dual-source blend, the second");
}

/* a second thread's view of the call in progress, as the watchdog's */
static SDL_AtomicInt s_seen, s_stop;

static int SDLCALL watchCall(void *u)
{
    (void)u;
    while (!SDL_GetAtomicInt(&s_stop)) {
        if (rhi_patience_call() != 0) {
            SDL_AddAtomicInt(&s_seen, 1);
        }
        SDL_Delay(10);
    }
    return 0;
}

int main(void)
{
    setVar("ICO_GL_FAKE_DUAL_KEPT", "1");
    const RhiWaitHooks hooks = {pump, NULL, NULL, NULL, 120000000ull, moved};
    if (!SDL_Init(SDL_INIT_VIDEO) || !up("150", &hooks)) {
        printf("rhi_gl_first_draw_test: skipped (no OpenGL device)\n");
        return 77;
    }
    CHECK(rhi_limits()->firstDrawCompiles, "the limit's flag");
    rhi_wait_frame();
    RhiShader vs = shader(RHI_STAGE_VERTEX, kVs, "first_draw_vs");
    RhiShader fs[5];
    RhiPipelineDesc d[4];
    RhiPipeline p[5];
    memset(p, 0, sizeof(p));
    static const char *const names[4] = {"one", "two", "three", "four"};
    for (int i = 0; i < 5; i++) {
        fs[i] = colour(i);
    }
    for (int i = 0; i < 4; i++) {
        d[i] = desc(vs, fs[i], names[i]);
    }
    float ms[4] = {0};
    RhiPipelineBatch batch;
    memset(&batch, 0, sizeof(batch));
    batch.wait = batchWait;
    batch.ms = ms;
    uint64_t t0 = SDL_GetTicksNS();
    const uint32_t made = rhi_create_pipelines(d, 4, p, &batch);
    const double all = (double)(SDL_GetTicksNS() - t0) / 1e6;
    CHECK(made == 4, "%u made", (unsigned)made);
    CHECK(!rhi_device_lost(), "a slow first draw taken for a lost device");
    CHECK(s_waits == 3 && s_counts[0] == 1 && s_counts[1] == 2 && s_counts[2] == 3,
          "the progress: %d calls (%u, %u, %u)", s_waits, (unsigned)s_counts[0],
          (unsigned)s_counts[1], (unsigned)s_counts[2]);
    CHECK(s_pumps >= 4 && s_moved >= 4, "%d pumps, %d moved", s_pumps, s_moved);
    CHECK(all >= 600.0 && ms[0] >= 150.0f && ms[3] >= 150.0f, "%.0f ms in all, %.0f and %.0f", all,
          (double)ms[0], (double)ms[3]);
    RhiPipelineDesc again = d[0];
    again.blend[0].writeMask = 7;
    again.debugName = "one again";
    t0 = SDL_GetTicksNS();
    RhiPipeline q = rhi_create_pipeline(&again);
    CHECK(q.id && (double)(SDL_GetTicksNS() - t0) / 1e6 < 100.0, "the same pair waited again");

    /* inside an open pass */
    RhiTexture t[2];
    for (int i = 0; i < 2; i++) {
        t[i] = rhi_create_texture(&(RhiTextureDesc){W, H, 1, RHI_FMT_RGBA8_UNORM,
                                                    RHI_TEX_RENDER_TARGET | RHI_TEX_COPY_SRC,
                                                    "first draw target", 0});
    }
    const RhiPipelineDesc mid = desc(vs, fs[4], "five");
    RhiCommandList cl = rhi_begin_commands();
    drawInto(cl, t[0], p[1], &mid, &p[4]);
    drawInto(cl, t[1], p[4], NULL, NULL);
    rhi_end_commands(cl);
    rhi_submit(cl);
    rhi_wait_idle();
    CHECK(p[4].id && !rhi_device_lost(), "the pipeline made in a pass");
    checkTexture(t[0], 64, "the open pass");
    checkTexture(t[1], 255, "the pipeline made in it");
    keptBlend(vs);
    rhi_shutdown();

    /* a pipeline left out of the first draws (three starts ended inside its
       own): made at once, though each draw is held for ten minutes */
    setVar("ICO_GL_FIRST_DRAW_SKIP", "first_draw_vs, first_draw_0_ps");
    if (!up("600000", NULL)) {
        printf("FAIL: OpenGL did not start again\n");
        return 1;
    }
    rhi_wait_frame();
    vs = shader(RHI_STAGE_VERTEX, kVs, "first_draw_vs");
    fs[0] = colour(0);
    d[0] = desc(vs, fs[0], names[0]);
    CHECK(rhi_create_pipelines(d, 1, p, NULL) == 1 && !rhi_device_lost(), "a skipped first draw");
    rhi_shutdown();

    /* the longest call of a picture: the first draw in play of the pipeline
       left out, 120 ms in its call, named with its shaders; its second draw
       is a quick one */
    setVar("ICO_GL_FAKE_FIRST_DRAW_BLOCK_MS", "120");
    if (!up("1", NULL)) {
        printf("FAIL: OpenGL did not start again\n");
        return 1;
    }
    rhi_wait_frame();
    vs = shader(RHI_STAGE_VERTEX, kVs, "first_draw_vs");
    fs[0] = colour(0);
    d[0] = desc(vs, fs[0], names[0]);
    CHECK(rhi_create_pipelines(d, 1, p, NULL) == 1, "the pipeline left out");
    t[0] = rhi_create_texture(&(RhiTextureDesc){W, H, 1, RHI_FMT_RGBA8_UNORM,
                                                RHI_TEX_RENDER_TARGET | RHI_TEX_COPY_SRC,
                                                "slow call target", 0});
    RhiStats st;
    memset(&st, 0, sizeof(st));
    rhi_get_stats(&st);
    CHECK(st.slowCallTake != NULL, "no slowest call on a virtual device");
    for (int i = 0; i < 2 && st.slowCallTake; i++) {
        char call[128];
        (void)st.slowCallTake(NULL, 0);
        cl = rhi_begin_commands();
        drawInto(cl, t[0], p[0], NULL, NULL);
        rhi_end_commands(cl);
        rhi_submit(cl);
        rhi_wait_idle();
        const double call0 = st.slowCallTake(call, sizeof(call));
        CHECK(strcmp(call, "a draw by first_draw_vs, first_draw_0_ps, not drawn with when it was "
                           "made") == 0,
              "draw %d: \"%s\"", i, call);
        CHECK(i == 0 ? call0 >= 120.0 : call0 < 100.0, "draw %d: %.1f ms", i, call0);
    }
    rhi_shutdown();
    setVar("ICO_GL_FAKE_FIRST_DRAW_BLOCK_MS", "0");
    setVar("ICO_GL_FIRST_DRAW_SKIP", "");

    /* a draw whose call itself blocks: another thread sees it the whole time */
    setVar("ICO_GL_FAKE_FIRST_DRAW_BLOCK_MS", "400");
    if (!up("1", NULL)) {
        printf("FAIL: OpenGL did not start again\n");
        return 1;
    }
    rhi_wait_frame();
    vs = shader(RHI_STAGE_VERTEX, kVs, "first_draw_vs");
    fs[0] = colour(0);
    d[0] = desc(vs, fs[0], names[0]);
    SDL_Thread *watcher = SDL_CreateThread(watchCall, "watch", NULL);
    (void)rhi_create_pipelines(d, 1, p, NULL);
    SDL_SetAtomicInt(&s_stop, 1);
    SDL_WaitThread(watcher, NULL);
    CHECK(SDL_GetAtomicInt(&s_seen) >= 5 && rhi_patience_call() == 0,
          "a blocked first draw seen %d times", SDL_GetAtomicInt(&s_seen));
    rhi_shutdown();
    setVar("ICO_GL_FAKE_FIRST_DRAW_BLOCK_MS", "0");

    /* a driver that never signals */
    if (!up("600000", NULL)) {
        printf("FAIL: OpenGL did not start again\n");
        return 1;
    }
    rhi_wait_frame();
    vs = shader(RHI_STAGE_VERTEX, kVs, "first_draw_vs");
    fs[0] = colour(0);
    fs[1] = colour(1);
    d[0] = desc(vs, fs[0], names[0]);
    d[1] = desc(vs, fs[1], names[1]);
    t0 = SDL_GetTicksNS();
    (void)rhi_create_pipelines(d, 2, p, NULL);
    const double dead = (double)(SDL_GetTicksNS() - t0) / 1e6;
    CHECK(rhi_device_lost(), "a driver that never signals is not found");
    CHECK(dead >= 470.0 && dead < 5000.0, "found after %.0f ms", dead);
    rhi_shutdown();
    SDL_Quit();
    if (s_fail) {
        printf("rhi_gl_first_draw_test: %d failure(s)\n", s_fail);
        return 1;
    }
    printf("rhi_gl_first_draw_test: ok (four held first draws %.0f ms, a dead driver found after "
           "%.0f ms)\n",
           all, dead);
    return 0;
}
