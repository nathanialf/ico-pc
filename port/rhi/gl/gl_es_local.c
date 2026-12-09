/* gl_es_local.c: OpenGL ES's local read (RhiLimits.localRead): a pass's
 * fragment shaders read its own colour and depth attachments through the
 * driver's framebuffer fetch, the shaders' ES texts written for it by
 * tools/spirv_to_glsl.py (the colour by GL_EXT_shader_framebuffer_fetch's
 * inout output 0, the depth by GL_ARM_shader_framebuffer_fetch_depth_stencil's
 * gl_LastFragDepthARM).
 *
 * The coherent form by default: each read sees every earlier primitive's
 * write to its pixel, the draw's own included, in rasterization order, as
 * Vulkan's local read after its by-region barrier does, so
 * rhi_cmd_local_read_barrier stays a no-op (gl_cmd.c).
 * ICO_RHI_GL_LOCAL_READ=noncoherent (a release candidate's A/B: the
 * coherent form may cost a tile-based driver its own order) takes
 * GL_QCOM_shader_framebuffer_fetch_noncoherent instead, the same shader
 * texts: GL_FRAMEBUFFER_FETCH_NONCOHERENT_QCOM enabled for the run, a read
 * of a sample touched earlier in the same pass undefined until
 * glFramebufferFetchBarrierQCOM (the Khronos registry's
 * QCOM_shader_framebuffer_fetch_noncoherent.txt), which
 * rhi_cmd_local_read_barrier calls where Vulkan's by-region barrier is: the
 * passes' own discipline (Vulkan's input attachments read nothing of the
 * same draw's earlier primitives either, RhiLimits.rasterOrderAttachment
 * false here), so the same picture.  The self-test then draws each of the
 * two colour reads alone with a barrier before it.  A driver with only the
 * non-coherent forms is not taken by default (off, its reason in the line).
 *
 * Held to a start-up self-test on the device (an 8 x 8 RGBA8 target with a
 * D32F_S8 depth of the backend's own, made and deleted here): a draw
 * writes a colour and a depth of each pixel's own; a draw of two
 * fullscreen triangles over each other adds 1 to every channel by the
 * colour read, so each pixel must come back 2 above its colour (the second
 * triangle read the first one's write: the coherent order inside a draw);
 * a draw writes the read depth's float bits as four bytes, which must be
 * the bits the first draw wrote (the depth test on, ALWAYS, no write: a
 * depth-reading pipeline is drawn so, GlPipeline.depthFetch).  Any texel apart, a program that does not
 * link or an incomplete target: off, with the first texel's values.  The
 * env switch ICO_RHI_GL_LOCAL_READ=0 (a release candidate's A/B) turns it
 * off before the test; the tests' ICO_GL_FAKE_NO_EXT removes an extension
 * as for every other item.  gl_device.c logs the line. */
#include "gl_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LR_SIZE 8u
#define LR_FETCH "GL_EXT_shader_framebuffer_fetch"
#define LR_DEPTH "GL_ARM_shader_framebuffer_fetch_depth_stencil"
#define LR_NC "GL_QCOM_shader_framebuffer_fetch_noncoherent"

static const char s_vs[] = "#version 310 es\n"
                           "void main()\n"
                           "{\n"
                           "    int v = gl_VertexID % 3;\n"
                           "    vec2 p = vec2(float((v & 1) << 2) - 1.0, float((v & 2) << 1) - "
                           "1.0);\n"
                           "    gl_Position = vec4(p, 0.0, 1.0);\n"
                           "}\n";

/* each pixel's own colour (k / 255, k below 253) and depth ((8y + x + 1) /
 * 128: exact in a 32-bit float) */
static const char s_fill[] = "#version 310 es\n"
                             "precision highp float;\n"
                             "precision highp int;\n"
                             "layout(location = 0) out highp vec4 o;\n"
                             "void main()\n"
                             "{\n"
                             "    uvec2 p = uvec2(gl_FragCoord.xy);\n"
                             "    o = vec4(float(p.x * 16u + p.y), float(p.y * 16u + p.x + 7u),\n"
                             "             float((p.x ^ p.y) * 9u), float(200u - p.x - p.y)) / "
                             "255.0;\n"
                             "    gl_FragDepth = float(p.y * 8u + p.x + 1u) / 128.0;\n"
                             "}\n";

static const char s_colour[] = "#version 310 es\n"
                               "#extension GL_EXT_shader_framebuffer_fetch : require\n"
                               "precision highp float;\n"
                               "layout(location = 0) inout highp vec4 o;\n"
                               "void main()\n"
                               "{\n"
                               "    o = (floor(o * 255.0 + 0.5) + 1.0) / 255.0;\n"
                               "}\n";

static const char s_depth[] =
    "#version 310 es\n"
    "#extension GL_ARM_shader_framebuffer_fetch_depth_stencil : require\n"
    "precision highp float;\n"
    "precision highp int;\n"
    "layout(location = 0) out highp vec4 o;\n"
    "void main()\n"
    "{\n"
    "    uint b = floatBitsToUint(gl_LastFragDepthARM);\n"
    "    o = vec4(float(b & 255u), float((b >> 8u) & 255u), float((b >> 16u) & 255u),\n"
    "             float(b >> 24u)) / 255.0;\n"
    "}\n";

static GLenum lr_error(void);

static GLuint lr_program(GLenum type, const char *text, char *why, size_t whySize, const char *name)
{
    const char *src = text;
    const GLuint p = glf.CreateShaderProgramv(type, 1, &src);
    GLint linked = GL_FALSE;
    if (p) {
        glf.GetProgramiv(p, GL_LINK_STATUS, &linked);
    }
    if (p && linked == GL_TRUE) {
        return p;
    }
    char log[160] = "";
    if (p) {
        glf.GetProgramInfoLog(p, (GLsizei)sizeof log, NULL, log);
        glf.DeleteProgram(p);
    }
    for (char *c = log; *c; c++) {
        *c = (*c == '\n' || *c == '\r') ? ' ' : *c;
    }
    snprintf(why, whySize, "the self-test's %s program did not link (%s)", name,
             log[0] ? log : "no log");
    return 0;
}

static void lr_draw(GLuint ppo, GLuint fs, GLuint vs, GLsizei vertices)
{
    glf.UseProgramStages(ppo, GL_VERTEX_SHADER_BIT, vs);
    glf.UseProgramStages(ppo, GL_FRAGMENT_SHADER_BIT, fs);
    glf.DrawArrays(GL_TRIANGLES, 0, vertices);
}

/* the self-test's draws and reads; true when every texel is right */
static bool lr_run(GLuint vs, GLuint fill, GLuint colour, GLuint depth, bool nc, char *why,
                   size_t whySize)
{
    GLuint tex[2] = {0, 0}, fbo = 0, ppo = 0, vao = 0;
    glf.ActiveTexture(GL_TEXTURE0); /* the scratch unit */
    glf.GenTextures(2, tex);
    glf.BindTexture(GL_TEXTURE_2D, tex[0]);
    glf.TexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, LR_SIZE, LR_SIZE);
    glf.BindTexture(GL_TEXTURE_2D, tex[1]);
    glf.TexStorage2D(GL_TEXTURE_2D, 1, gl_format(RHI_FMT_D32F_S8)->internal, LR_SIZE, LR_SIZE);
    glf.BindTexture(GL_TEXTURE_2D, 0);
    glf.GenFramebuffers(1, &fbo);
    glf.BindFramebuffer(GL_FRAMEBUFFER, fbo);
    glf.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex[0], 0);
    glf.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, tex[1], 0);
    const GLenum buf = GL_COLOR_ATTACHMENT0;
    glf.DrawBuffers(1, &buf);
    glf.ReadBuffer(GL_COLOR_ATTACHMENT0);
    bool ok = glf.CheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    if (!ok) {
        snprintf(why, whySize, "the self-test's RGBA8 and D32F_S8 target is incomplete");
    }
    uint8_t got[2][LR_SIZE * LR_SIZE * 4u];
    if (ok) {
        glf.GenProgramPipelines(1, &ppo);
        glf.GenVertexArrays(1, &vao);
        glf.BindProgramPipeline(ppo);
        glf.BindVertexArray(vao);
        glf.Disable(GL_SCISSOR_TEST);
        glf.Viewport(0, 0, LR_SIZE, LR_SIZE);
        glf.Enable(GL_DEPTH_TEST);
        glf.DepthFunc(GL_ALWAYS);
        glf.DepthMask(GL_TRUE);
        lr_draw(ppo, fill, vs, 3);
        glf.Disable(GL_DEPTH_TEST);
        glf.DepthMask(GL_FALSE);
        if (nc) {
            /* two draws, a barrier before each read: + 2 */
            glf.FramebufferFetchBarrierQCOM();
            lr_draw(ppo, colour, vs, 3);
            glf.FramebufferFetchBarrierQCOM();
            lr_draw(ppo, colour, vs, 3);
            glf.FramebufferFetchBarrierQCOM();
        } else {
            lr_draw(ppo, colour, vs, 6); /* two triangles over each other: + 2 */
        }
        glf.ReadPixels(0, 0, LR_SIZE, LR_SIZE, GL_RGBA, GL_UNSIGNED_BYTE, got[0]);
        /* the depth test on, ALWAYS, no write: as the backend draws a
           depth-reading pipeline (gl_cmd.c gl_want_raster; Mesa's llvmpipe
           reads 0 with the test off) */
        glf.Enable(GL_DEPTH_TEST);
        lr_draw(ppo, depth, vs, 3);
        glf.Disable(GL_DEPTH_TEST);
        glf.ReadPixels(0, 0, LR_SIZE, LR_SIZE, GL_RGBA, GL_UNSIGNED_BYTE, got[1]);
        /* OpenGL's defaults again (gl_cmd.c gl_cmd_backend_draw's state) */
        glf.DepthMask(GL_TRUE);
        glf.DepthFunc(GL_LESS);
        glf.Enable(GL_SCISSOR_TEST);
        glf.BindVertexArray(0);
        glf.BindProgramPipeline(0);
        glf.DeleteVertexArrays(1, &vao);
        glf.DeleteProgramPipelines(1, &ppo);
    }
    glf.BindFramebuffer(GL_FRAMEBUFFER, 0);
    glf.DeleteFramebuffers(1, &fbo);
    glf.DeleteTextures(2, tex);
    for (uint32_t i = 0; ok && i < LR_SIZE * LR_SIZE; i++) {
        const uint32_t x = i % LR_SIZE, y = i / LR_SIZE;
        const uint8_t c[4] = {(uint8_t)(x * 16u + y + 2u), (uint8_t)(y * 16u + x + 9u),
                              (uint8_t)((x ^ y) * 9u + 2u), (uint8_t)(202u - x - y)};
        const float d = (float)(y * 8u + x + 1u) / 128.0f;
        uint32_t bits = 0, gotBits = 0;
        memcpy(&bits, &d, 4);
        const uint8_t *g = got[1] + i * 4u;
        gotBits =
            (uint32_t)g[0] | (uint32_t)g[1] << 8 | (uint32_t)g[2] << 16 | (uint32_t)g[3] << 24;
        if (memcmp(got[0] + i * 4u, c, 4) != 0) {
            const uint8_t *h = got[0] + i * 4u;
            snprintf(why, whySize,
                     "the self-test's colour read failed at (%u, %u): %02X%02X%02X%02X for "
                     "%02X%02X%02X%02X (%s)",
                     x, y, h[0], h[1], h[2], h[3], c[0], c[1], c[2], c[3],
                     nc ? "two draws, a barrier before each" : "two reads in one draw");
            ok = false;
        } else if (gotBits != bits) {
            snprintf(why, whySize, "the self-test's depth read failed at (%u, %u): %08X for %08X",
                     x, y, gotBits, bits);
            ok = false;
        }
    }
    return ok;
}

bool gl_es_local_read_test(char *why, size_t whySize)
{
    if (whySize) {
        why[0] = '\0';
    }
    g_gl.localNonCoherent = false;
    const char *e = getenv("ICO_RHI_GL_LOCAL_READ");
    if (e && e[0] == '0') {
        snprintf(why, whySize, "ICO_RHI_GL_LOCAL_READ=0");
        return false;
    }
    const bool nc = e && strcmp(e, "noncoherent") == 0;
    if (nc && (!gl_has_extension(LR_NC) || !glf.FramebufferFetchBarrierQCOM)) {
        snprintf(why, whySize, "ICO_RHI_GL_LOCAL_READ=noncoherent without %s", LR_NC);
        return false;
    }
    const bool fetch = gl_has_extension(LR_FETCH), depth = gl_has_extension(LR_DEPTH);
    if (!fetch || !depth) {
        const bool nc = gl_has_extension("GL_EXT_shader_framebuffer_fetch_non_coherent") ||
                        gl_has_extension("GL_QCOM_shader_framebuffer_fetch_noncoherent");
        snprintf(why, whySize, "no %s%s%s%s", !fetch ? LR_FETCH : "",
                 !fetch && !depth ? " and no " : "", !depth ? LR_DEPTH : "",
                 !fetch && nc ? " (the non-coherent form alone is not taken)" : "");
        return false;
    }
    if (!glf.CreateShaderProgramv || !glf.GenProgramPipelines || !glf.TexStorage2D) {
        snprintf(why, whySize, "no separate programs or texture storage");
        return false;
    }
    (void)lr_error(); /* a leftover is not the test's */
    const GLuint vs = lr_program(GL_VERTEX_SHADER, s_vs, why, whySize, "vertex");
    const GLuint fill = vs ? lr_program(GL_FRAGMENT_SHADER, s_fill, why, whySize, "fill") : 0u;
    const GLuint colour =
        fill ? lr_program(GL_FRAGMENT_SHADER, s_colour, why, whySize, "colour read") : 0u;
    const GLuint depthFs =
        colour ? lr_program(GL_FRAGMENT_SHADER, s_depth, why, whySize, "depth read") : 0u;
    if (nc) {
        glf.Enable(GL_FRAMEBUFFER_FETCH_NONCOHERENT_QCOM);
    }
    bool ok = depthFs != 0u && lr_run(vs, fill, colour, depthFs, nc, why, whySize);
    const GLuint progs[4] = {vs, fill, colour, depthFs};
    for (int i = 0; i < 4; i++) {
        if (progs[i]) {
            glf.DeleteProgram(progs[i]);
        }
    }
    const GLenum err = lr_error();
    if (ok && err != GL_NO_ERROR) {
        snprintf(why, whySize, "GL error 0x%04x in the self-test", (unsigned)err);
        ok = false;
    }
    if (nc && !ok) {
        glf.Disable(GL_FRAMEBUFFER_FETCH_NONCOHERENT_QCOM);
        (void)lr_error();
    }
    g_gl.localNonCoherent = nc && ok;
    return ok;
}

/* the first GL error since the last call, the queue drained */
static GLenum lr_error(void)
{
    GLenum first = GL_NO_ERROR;
    for (int i = 0; i < 16; i++) {
        const GLenum e = glf.GetError();
        if (e == GL_NO_ERROR) {
            break;
        }
        first = first == GL_NO_ERROR ? e : first;
    }
    return first;
}
