/* gl_warm.c: a pipeline's first draw, made when the pipeline is (issue 243).
 *
 * Mesa's virtual graphics device (virgl: ChromeOS's Linux, virtual
 * machines) hands each shader to the other side of the machine and calls it
 * linked: the link status is the guest's own, the driver implements neither
 * a completion status (GL_COMPLETION_STATUS_KHR is always true) nor a reset
 * status, and the graphics driver on the other side (Mesa's iris: its
 * precompile runs on threads of its own) is waited for by the first draw that
 * names the program.  The whole device stands still meanwhile, the window
 * system's drawing included.  On a two-core Chromebook that was 17 s in the
 * start-up checks and 22 s in one picture of the opening, both taken for a
 * graphics card that had stopped.
 *
 * So on such a device rhi_create_pipeline(s) with a large program
 * (GL_WARM_TEXT; every one under the tests' fake) also draws three vertices with
 * the pipeline, in its own state and into a small target of its own formats
 * (a driver compiles again for a state it did not foresee), and waits for a
 * fence behind them.  The compile then belongs to the pipeline's creation, as
 * on the other graphics APIs: the start-up set counts it, its screen moves
 * from one pipeline to the next, and play draws with programs that are
 * ready.  The wait is gl_device.c's (the window's events between slices, the
 * time an OpenGL driver is given, rhi_patience.h).
 *
 * Everything the shaders read is zeros (uniforms, storage, vertices; no
 * texture), so their loops end at once and nothing of the game's is touched.
 * The driver is told by its name, which the virtual device gives to the
 * whole chain ("virgl (<the other side's renderer>)").
 *
 * ICO_GL_FAKE_LATE_COMPILE_MS=<ms> (the tests only): this device taken as
 * such a one, each program pair's first draw held for ms;
 * ICO_GL_FAKE_FIRST_DRAW_BLOCK_MS=<ms>: the draw's call itself takes ms, and
 * so does the first draw in play of a pipeline not drawn with here.
 *
 * Every draw and texture copy of play is timed on such a device (two clock
 * reads a call): the longest, with its shaders, for the renderer's line about
 * a slow picture (RhiStats.slowCallTake). */
#include "gl_internal.h"
#include "../rhi_patience.h"
#include <stdlib.h>
#include <string.h>

#define GL_WARM_SIZE 4u
/* the text of the larger of a pipeline's two programs from which it is drawn
 * with when made: the 3D programs of 300 KB took seconds each there, the
 * other 200 pipelines' small ones a moment each at their first use and
 * minutes together at the start */
#define GL_WARM_TEXT 65536u
#define GL_WARM_TARGETS 32u
#define GL_WARM_BYTES 65536u
#define GL_WARM_PAIRS 1024u
#define GL_WARM_LINE_NS 500000000ull /* a first draw this long gets a line */

typedef struct GlWarmTarget {
    RhiFormat color[RHI_MAX_COLOR_TARGETS];
    uint32_t colorCount;
    RhiFormat depth;
    uint32_t samples;
    GLuint fbo, tex[RHI_MAX_COLOR_TARGETS + 1];
} GlWarmTarget;

static struct {
    GlWarmTarget target[GL_WARM_TARGETS];
    uint32_t targets;
    GLuint zeros, sink;
    uint32_t fakeMs, fakeBlockMs;
    GLuint pair[GL_WARM_PAIRS]; /* the fake: program pipelines held already */
    uint32_t pairs;
    uint32_t drawn, skipped, slow, errors;
    uint64_t ns, longestNs;
    char longest[96];
    /* gl_warm_plain_draw's */
    GLuint plainVs, plainFs, plainPpo, plainVao, plainFbo, plainTex;
    bool plain, plainTried;
    /* the longest draw or copy call since the last take */
    uint64_t callNs;
    char call[128];
} s_w;

uint64_t gl_warm_call_begin(const GlPipeline *p)
{
    const uint64_t t0 = gl_now_ns();
    if (s_w.fakeBlockMs && p && p->warm == 2u) {
        SDL_Delay(s_w.fakeBlockMs);
    }
    return t0;
}

void gl_warm_call_end(const GlPipeline *p, uint64_t t0)
{
    const uint64_t ns = gl_now_ns() - t0;
    if (ns > s_w.callNs) {
        s_w.callNs = ns;
        if (p) {
            snprintf(s_w.call, sizeof(s_w.call), "a draw by %s, %s, %s", p->vsName, p->fsName,
                     p->warm == 1u ? "drawn with when it was made"
                                   : "not drawn with when it was made");
        } else {
            snprintf(s_w.call, sizeof(s_w.call), "a texture copy");
        }
    }
    if (p && p->warm == 2u) {
        ((GlPipeline *)p)->warm = 3u; /* its first draw in play made */
    }
}

static double slow_call_take(char *out, size_t size)
{
    const double ms = (double)s_w.callNs / 1e6;
    if (out && size) {
        snprintf(out, size, "%s", s_w.callNs ? s_w.call : "none");
    }
    s_w.callNs = 0;
    return ms;
}

void gl_warm_init(void)
{
    memset(&s_w, 0, sizeof(s_w));
    const char *fake = getenv("ICO_GL_FAKE_LATE_COMPILE_MS");
    const long ms = fake && fake[0] ? strtol(fake, NULL, 10) : 0;
    s_w.fakeMs = ms > 0 ? (uint32_t)ms : 0u;
    const char *block = getenv("ICO_GL_FAKE_FIRST_DRAW_BLOCK_MS");
    const long bms = block && block[0] ? strtol(block, NULL, 10) : 0;
    s_w.fakeBlockMs = bms > 0 ? (uint32_t)bms : 0u;
    g_gl.warm = s_w.fakeMs != 0u || SDL_strncasecmp(g_gl.adapterName, "virgl", 5) == 0;
    g_gl.limits.firstDrawCompiles = g_gl.warm;
    g_gl.counts.slowCallTake = g_gl.warm ? slow_call_take : NULL;
    rhi_patience_device(g_gl.warm);
    if (g_gl.warm) {
        GL_LOG_DIRECT(
            "first draws: this is a virtual graphics device%s: its shaders are compiled "
            "on the other side of the machine at a program's first draw, which the link "
            "status does not tell; each pipeline with a program of %u KB of text or more is "
            "drawn with once when it is made, and its fence waited for, so the long "
            "compiles are the start's",
            s_w.fakeMs ? " (ICO_GL_FAKE_LATE_COMPILE_MS, the tests)" : "",
            s_w.fakeMs ? 0u : GL_WARM_TEXT / 1024u);
    }
}

static GLuint warm_buffer(void)
{
    void *zeros = calloc(1, GL_WARM_BYTES);
    GLuint b = 0;
    if (!zeros) {
        return 0;
    }
    glf.GenBuffers(1, &b);
    glf.BindBuffer(GL_COPY_WRITE_BUFFER, b);
    glf.BufferData(GL_COPY_WRITE_BUFFER, GL_WARM_BYTES, zeros, GL_STATIC_DRAW);
    glf.BindBuffer(GL_COPY_WRITE_BUFFER, 0);
    free(zeros);
    return b;
}

static GLuint warm_texture(RhiFormat f, uint32_t samples)
{
    const GLenum target = samples > 1u ? GL_TEXTURE_2D_MULTISAMPLE : GL_TEXTURE_2D;
    GLuint t = 0;
    glf.ActiveTexture(GL_TEXTURE0); /* the scratch unit (gl_internal.h) */
    glf.GenTextures(1, &t);
    glf.BindTexture(target, t);
    if (samples > 1u) {
        glf.TexStorage2DMultisample(target, (GLsizei)samples, gl_format(f)->internal, GL_WARM_SIZE,
                                    GL_WARM_SIZE, GL_TRUE);
    } else {
        glf.TexStorage2D(target, 1, gl_format(f)->internal, GL_WARM_SIZE, GL_WARM_SIZE);
    }
    glf.BindTexture(target, 0);
    return t;
}

static void warm_target_free(GlWarmTarget *t)
{
    glf.DeleteFramebuffers(1, &t->fbo);
    for (uint32_t i = 0; i <= RHI_MAX_COLOR_TARGETS; i++) {
        if (t->tex[i]) {
            glf.DeleteTextures(1, &t->tex[i]);
        }
    }
    memset(t, 0, sizeof(*t));
}

/* a framebuffer of the pipeline's formats, kept for the next of them */
static GLuint warm_fbo(const GlPipeline *p)
{
    for (uint32_t i = 0; i < s_w.targets; i++) {
        const GlWarmTarget *t = &s_w.target[i];
        if (t->colorCount == p->colorCount && t->depth == p->depthFormat &&
            t->samples == p->samples &&
            memcmp(t->color, p->colorFormats, p->colorCount * sizeof(p->colorFormats[0])) == 0) {
            return t->fbo;
        }
    }
    if (s_w.targets == GL_WARM_TARGETS) {
        warm_target_free(&s_w.target[--s_w.targets]); /* its draws were waited for */
    }
    GlWarmTarget *t = &s_w.target[s_w.targets];
    t->colorCount = p->colorCount;
    t->depth = p->depthFormat;
    t->samples = p->samples;
    memcpy(t->color, p->colorFormats, sizeof(t->color));
    const GLenum target = p->samples > 1u ? GL_TEXTURE_2D_MULTISAMPLE : GL_TEXTURE_2D;
    GLenum bufs[RHI_MAX_COLOR_TARGETS + 1] = {GL_NONE};
    for (uint32_t i = 0; i < p->colorCount; i++) {
        t->tex[i] = warm_texture(p->colorFormats[i], p->samples);
        bufs[i] = GL_COLOR_ATTACHMENT0 + i;
    }
    glf.GenFramebuffers(1, &t->fbo);
    glf.BindFramebuffer(GL_FRAMEBUFFER, t->fbo);
    for (uint32_t i = 0; i < p->colorCount; i++) {
        glf.FramebufferTexture2D(GL_FRAMEBUFFER, bufs[i], target, t->tex[i], 0);
    }
    if (p->depthFormat != RHI_FMT_UNKNOWN) {
        GLuint *d = &t->tex[RHI_MAX_COLOR_TARGETS];
        *d = warm_texture(p->depthFormat, p->samples);
        glf.FramebufferTexture2D(GL_FRAMEBUFFER,
                                 gl_format(p->depthFormat)->stencil ? GL_DEPTH_STENCIL_ATTACHMENT
                                                                    : GL_DEPTH_ATTACHMENT,
                                 target, *d, 0);
    } else if (p->colorCount == 0) {
        glf.FramebufferParameteri(GL_FRAMEBUFFER, GL_FRAMEBUFFER_DEFAULT_WIDTH, GL_WARM_SIZE);
        glf.FramebufferParameteri(GL_FRAMEBUFFER, GL_FRAMEBUFFER_DEFAULT_HEIGHT, GL_WARM_SIZE);
    }
    glf.DrawBuffers(p->colorCount ? (GLsizei)p->colorCount : 1, bufs);
    const bool ok = glf.CheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glf.BindFramebuffer(GL_FRAMEBUFFER, 0);
    if (!ok) {
        warm_target_free(t);
        return 0;
    }
    s_w.targets++;
    return t->fbo;
}

/* the fake's: a program pair not held before */
static bool warm_pair_new(GLuint ppo)
{
    for (uint32_t i = 0; i < s_w.pairs; i++) {
        if (s_w.pair[i] == ppo) {
            return false;
        }
    }
    if (s_w.pairs < GL_WARM_PAIRS) {
        s_w.pair[s_w.pairs++] = ppo;
    }
    return true;
}

void gl_warm_pipeline(uint32_t pipelineId, const char *name, uint32_t textBytes)
{
    GlPipeline *p = g_gl.warm && !g_gl.lost ? d3dp_pool_get(&g_gl.pipelines, pipelineId) : NULL;
    if (!p) {
        return;
    }
    p->warm = 2u;
    if (!s_w.fakeMs && textBytes < GL_WARM_TEXT) {
        return;
    }
    if (!s_w.zeros) {
        s_w.zeros = warm_buffer();
        s_w.sink = warm_buffer();
    }
    char pair[96];
    snprintf(pair, sizeof(pair), "%s, %s", p->vsName, p->fsName);
    const char *skip = getenv("ICO_GL_FIRST_DRAW_SKIP"); /* diag_ends.c */
    if (skip && strcmp(skip, pair) == 0) {
        s_w.skipped++;
        GL_LOG_DIRECT("pipeline %s (%s): not drawn with when made: three starts in a row ended "
                      "inside its first draw; the driver compiles it at its first use",
                      name, pair);
        return;
    }
    const uint64_t t0 = gl_now_ns();
    rhi_patience_call_begin(pair); /* the watchdog's: any of these calls may not return */
    const GLuint fbo = s_w.zeros && s_w.sink ? warm_fbo(p) : 0u;
    if (!fbo) {
        s_w.skipped++;
        gl_cmd_warm_draw(pipelineId, 0u, 0u, 0u, 0u, 0u, 0u); /* the bindings tried forgotten */
        while (glf.GetError() != GL_NO_ERROR) {}
        rhi_patience_call_end();
        return; /* its first draw compiles it, as without this */
    }
    if (s_w.fakeBlockMs) {
        SDL_Delay(s_w.fakeBlockMs);
    }
    const bool drawn = gl_cmd_warm_draw(pipelineId, fbo, GL_WARM_SIZE, GL_WARM_SIZE, s_w.zeros,
                                        s_w.sink, GL_WARM_BYTES);
    const GLsync fence = glf.FenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    glf.Flush();
    char what[160];
    snprintf(what, sizeof(what), "pipeline %s's first draw (%s)", name, pair);
    const uint64_t hold = s_w.fakeMs && warm_pair_new(p->ppo) ? s_w.fakeMs * 1000000ull : 0u;
    (void)gl_wait_fence(fence, what, hold);
    if (fence) {
        glf.DeleteSync(fence);
    }
    rhi_patience_call_end();
    const uint64_t ns = gl_now_ns() - t0;
    bool failed = false;
    for (int i = 0; i < 16 && !g_gl.lost && glf.GetError() != GL_NO_ERROR; i++) {
        failed = true;
    }
    if (failed && s_w.errors++ == 0) {
        GL_LOG("%s raised a GL error (reported once): it may be compiled again in play", what);
    }
    if (!drawn) {
        s_w.skipped++;
        return;
    }
    p->warm = 1u;
    s_w.drawn++;
    s_w.ns += ns;
    if (ns > s_w.longestNs) {
        s_w.longestNs = ns;
        snprintf(s_w.longest, sizeof(s_w.longest), "%s", pair);
    }
    if (ns >= GL_WARM_LINE_NS && !g_gl.lost) {
        s_w.slow++;
        GL_LOG_DIRECT("%s took %.2f s: the driver compiled it there (first draws so far: %u in "
                      "%.1f s, %u of them over %.1f s)",
                      what, (double)ns / 1e9, s_w.drawn, (double)s_w.ns / 1e9, s_w.slow,
                      (double)GL_WARM_LINE_NS / 1e9);
    }
}

/* one of the two programs of gl_warm_plain_draw */
static GLuint plain_program(GLenum type, const char *body)
{
    char text[512];
    snprintf(text, sizeof(text), "%s%s",
             gl_profile_es() ? "#version 310 es\nprecision highp float;\n" : "#version 430 core\n",
             body);
    const char *src = text;
    const GLuint p = glf.CreateShaderProgramv(type, 1, &src);
    GLint linked = GL_FALSE;
    if (p) {
        glf.GetProgramiv(p, GL_LINK_STATUS, &linked);
    }
    if (p && linked != GL_TRUE) {
        glf.DeleteProgram(p);
        return 0;
    }
    return p;
}

static bool plain_make(void)
{
    s_w.plainTried = true;
    s_w.plainVs = plain_program(GL_VERTEX_SHADER,
                                "out gl_PerVertex { vec4 gl_Position; float gl_PointSize; };\n"
                                "void main() { gl_Position = vec4(0.0, 0.0, 0.0, 1.0); "
                                "gl_PointSize = 1.0; }\n");
    s_w.plainFs = plain_program(GL_FRAGMENT_SHADER, "layout(location = 0) out vec4 o;\n"
                                                    "void main() { o = vec4(0.0); }\n");
    if (s_w.plainVs && s_w.plainFs) {
        s_w.plainTex = warm_texture(RHI_FMT_RGBA8_UNORM, 1u);
        glf.GenProgramPipelines(1, &s_w.plainPpo);
        glf.UseProgramStages(s_w.plainPpo, GL_VERTEX_SHADER_BIT, s_w.plainVs);
        glf.UseProgramStages(s_w.plainPpo, GL_FRAGMENT_SHADER_BIT, s_w.plainFs);
        glf.GenVertexArrays(1, &s_w.plainVao);
        glf.GenFramebuffers(1, &s_w.plainFbo);
        glf.BindFramebuffer(GL_FRAMEBUFFER, s_w.plainFbo);
        glf.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s_w.plainTex,
                                 0);
        const GLenum buf = GL_COLOR_ATTACHMENT0;
        glf.DrawBuffers(1, &buf);
        s_w.plain = glf.CheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
        glf.BindFramebuffer(GL_FRAMEBUFFER, 0);
    }
    if (!s_w.plain) {
        GL_LOG_DIRECT("the plain blend draw could not be made: draws into several targets may be "
                      "refused by this virtual graphics device");
    }
    return s_w.plain;
}

bool gl_warm_plain_draw(void)
{
    if (!s_w.plain && (s_w.plainTried || !plain_make())) {
        return false;
    }
    gl_cmd_backend_draw(); /* the defaults: every factor ONE, ZERO; the shadow told */
    glf.BindFramebuffer(GL_FRAMEBUFFER, s_w.plainFbo);
    glf.Viewport(0, 0, GL_WARM_SIZE, GL_WARM_SIZE);
    glf.Disable(GL_SCISSOR_TEST);
    glf.BlendFuncSeparatei(0, GL_ONE, GL_ONE, GL_ONE, GL_ONE);
    glf.Enablei(GL_BLEND, 0);
    glf.BindProgramPipeline(s_w.plainPpo);
    glf.BindVertexArray(s_w.plainVao);
    glf.DrawArrays(GL_POINTS, 0, 1);
    glf.BindVertexArray(0);
    glf.Disablei(GL_BLEND, 0);
    glf.BlendFuncSeparatei(0, GL_ONE, GL_ZERO, GL_ONE, GL_ZERO);
    glf.Enable(GL_SCISSOR_TEST); /* the device's state (gl_defaults) */
    glf.BindFramebuffer(GL_FRAMEBUFFER, 0);
    return true;
}

void gl_warm_shutdown(void)
{
    if (!g_gl.warm) {
        return;
    }
    GL_LOG_DIRECT("first draws: %u pipelines drawn with when made, %.1f s in all, the longest "
                  "%.2f s (%s), %u over %.1f s; %u could not be",
                  s_w.drawn, (double)s_w.ns / 1e9, (double)s_w.longestNs / 1e9,
                  s_w.longest[0] ? s_w.longest : "none", s_w.slow, (double)GL_WARM_LINE_NS / 1e9,
                  s_w.skipped);
    if (!g_gl.lost) {
        while (s_w.targets) {
            warm_target_free(&s_w.target[--s_w.targets]);
        }
        glf.DeleteBuffers(1, &s_w.zeros);
        glf.DeleteBuffers(1, &s_w.sink);
        if (s_w.plainPpo) {
            glf.DeleteProgramPipelines(1, &s_w.plainPpo);
            glf.DeleteVertexArrays(1, &s_w.plainVao);
            glf.DeleteFramebuffers(1, &s_w.plainFbo);
            glf.DeleteTextures(1, &s_w.plainTex);
        }
        glf.DeleteProgram(s_w.plainVs); /* 0: nothing */
        glf.DeleteProgram(s_w.plainFs);
    }
    memset(&s_w, 0, sizeof(s_w));
}
