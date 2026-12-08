/* gl_es_read.c: the OpenGL ES reads the desktop path makes in one call
 * (gl_internal.h, "OpenGL ES reads").
 *
 *  - Depth: glReadPixels(GL_DEPTH_COMPONENT, GL_FLOAT) where the driver
 *    offers GL_NV_read_depth, else a draw: a fullscreen triangle whose
 *    fragment shader reads the depth texel (texelFetch, the texture's own
 *    NEAREST state) and writes floatBitsToUint of it as four bytes, lowest
 *    first, into an RGBA8 target of the backend's own, read as RGBA /
 *    UNSIGNED_BYTE: the float's bits, bit for bit (k / 255 back to k through
 *    the unorm conversion), so the caller gets the 32-bit floats the desktop
 *    read gives.  The target follows the largest depth read so far.
 *  - Colour: tight (the texture's own format and type) where OpenGL ES
 *    guarantees it or the framebuffer's implementation pair is it, else
 *    wide and narrowed on the CPU (gl_es_pixels.h); into a buffer that
 *    means a wait for the GPU (the first one of each format logged).
 *
 * The draw changes state the command code shadows: gl_cmd_backend_draw
 * marks it unknown first. */
#include "gl_internal.h"
#include "gl_es_pixels.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static const char s_depthVs[] = "#version 310 es\n"
                                "void main()\n"
                                "{\n"
                                "    vec2 p = vec2(float((gl_VertexID & 1) << 2) - 1.0,\n"
                                "                  float((gl_VertexID & 2) << 1) - 1.0);\n"
                                "    gl_Position = vec4(p, 0.0, 1.0);\n"
                                "}\n";

static const char s_depthFs[] =
    "#version 310 es\n"
    "precision highp float;\n"
    "precision highp int;\n"
    "layout(binding = 0) uniform highp sampler2D z;\n"
    "layout(location = 0) out highp vec4 o;\n"
    "void main()\n"
    "{\n"
    "    uint b = floatBitsToUint(texelFetch(z, ivec2(gl_FragCoord.xy), 0).r);\n"
    "    o = vec4(float(b & 255u), float((b >> 8u) & 255u), float((b >> 16u) & 255u),\n"
    "             float(b >> 24u)) / 255.0;\n"
    "}\n";

static struct {
    GLuint vs, fs, ppo, vao;
    GLuint tex, fbo;
    uint32_t w, h;
    bool failed;      /* the programs did not link: no depth read by draw (logged) */
    uint32_t widened; /* the formats whose first wide read was logged (bit per RhiFormat) */
    bool fractionalSaid;
} s_r;

static GLuint gl_es_program(GLenum type, const char *text, const char *name)
{
    const char *src = text;
    const GLuint p = glf.CreateShaderProgramv(type, 1, &src);
    GLint linked = GL_FALSE;
    if (p) {
        glf.GetProgramiv(p, GL_LINK_STATUS, &linked);
    }
    if (!p || linked != GL_TRUE) {
        char log[512] = "";
        if (p) {
            glf.GetProgramInfoLog(p, (GLsizei)sizeof log, NULL, log);
            glf.DeleteProgram(p);
        }
        GL_LOG_DIRECT("OpenGL ES depth read: the %s program did not link (%s); depth reads "
                      "without GL_NV_read_depth fail from now",
                      name, log[0] ? log : "no log");
        return 0;
    }
    return p;
}

static bool gl_es_depth_target(uint32_t w, uint32_t h)
{
    if (!s_r.ppo && !s_r.failed) {
        s_r.vs = gl_es_program(GL_VERTEX_SHADER, s_depthVs, "vertex");
        s_r.fs = s_r.vs ? gl_es_program(GL_FRAGMENT_SHADER, s_depthFs, "fragment") : 0u;
        if (!s_r.vs || !s_r.fs) {
            s_r.failed = true;
            return false;
        }
        glf.GenProgramPipelines(1, &s_r.ppo);
        glf.UseProgramStages(s_r.ppo, GL_VERTEX_SHADER_BIT, s_r.vs);
        glf.UseProgramStages(s_r.ppo, GL_FRAGMENT_SHADER_BIT, s_r.fs);
        glf.GenVertexArrays(1, &s_r.vao);
        GL_LOG("OpenGL ES depth read: by a draw (no GL_NV_read_depth): the depth's bits into an "
               "RGBA8 target, read as bytes");
    }
    if (s_r.failed) {
        return false;
    }
    if (s_r.tex && s_r.w >= w && s_r.h >= h) {
        return true;
    }
    const uint32_t nw = w > s_r.w ? w : s_r.w, nh = h > s_r.h ? h : s_r.h;
    if (s_r.fbo) {
        glf.DeleteFramebuffers(1, &s_r.fbo);
        s_r.fbo = 0;
    }
    if (s_r.tex) {
        glf.DeleteTextures(1, &s_r.tex);
        s_r.tex = 0;
    }
    glf.ActiveTexture(GL_TEXTURE0); /* the scratch unit */
    glf.GenTextures(1, &s_r.tex);
    glf.BindTexture(GL_TEXTURE_2D, s_r.tex);
    glf.TexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, (GLsizei)nw, (GLsizei)nh);
    glf.BindTexture(GL_TEXTURE_2D, 0);
    glf.GenFramebuffers(1, &s_r.fbo);
    glf.BindFramebuffer(GL_FRAMEBUFFER, s_r.fbo);
    glf.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s_r.tex, 0);
    const GLenum buf = GL_COLOR_ATTACHMENT0;
    glf.DrawBuffers(1, &buf);
    glf.ReadBuffer(GL_COLOR_ATTACHMENT0);
    const bool ok = glf.CheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glf.BindFramebuffer(GL_FRAMEBUFFER, 0);
    if (!ok) {
        GL_LOG("OpenGL ES depth read: the %ux%u RGBA8 target is incomplete", nw, nh);
        return false;
    }
    s_r.w = nw;
    s_r.h = nh;
    return true;
}

bool gl_es_depth_draw(GLuint depthTex, uint32_t w, uint32_t h)
{
    if (!gl_es_depth_target(w, h)) {
        return false;
    }
    gl_cmd_backend_draw();
    glf.BindFramebuffer(GL_FRAMEBUFFER, s_r.fbo);
    glf.Viewport(0, 0, (GLsizei)w, (GLsizei)h);
    glf.Disable(GL_SCISSOR_TEST);
    glf.ActiveTexture(GL_TEXTURE0);
    glf.BindTexture(GL_TEXTURE_2D, depthTex);
    glf.BindSampler(0, 0); /* the texture's own NEAREST state (gl_resource.c) */
    glf.BindProgramPipeline(s_r.ppo);
    glf.BindVertexArray(s_r.vao);
    glf.DrawArrays(GL_TRIANGLES, 0, 3);
    glf.BindVertexArray(0);
    glf.BindTexture(GL_TEXTURE_2D, 0);
    glf.Enable(GL_SCISSOR_TEST);                 /* the device's state (gl_defaults) */
    glf.BindFramebuffer(GL_DRAW_FRAMEBUFFER, 0); /* a pass binds its own at its start */
    glf.BindFramebuffer(GL_READ_FRAMEBUFFER, s_r.fbo);
    g_gl.esDepthDraws++;
    return true;
}

void gl_es_read_impl(GLenum *format, GLenum *type)
{
    GLint f = 0, t = 0;
    glf.GetIntegerv(GL_IMPLEMENTATION_COLOR_READ_FORMAT, &f);
    glf.GetIntegerv(GL_IMPLEMENTATION_COLOR_READ_TYPE, &t);
    *format = (GLenum)f;
    *type = (GLenum)t;
}

static void gl_es_wide_said(const GlFormat *fm, RhiFormat f, const GlEsPixPlan *p, bool buffer)
{
    if ((unsigned)f < 32u && !(s_r.widened & (1u << f))) {
        s_r.widened |= 1u << f;
        GL_LOG("OpenGL ES read-back of format %d (0x%04x / 0x%04x): read as 0x%04x / 0x%04x and "
               "narrowed on the CPU%s (reported once a format)",
               (int)f, (unsigned)fm->format, (unsigned)fm->type, p->format, p->type,
               buffer ? ", waiting for the GPU (a copy into a buffer)" : "");
    }
}

bool gl_es_read_colour(RhiFormat f, int32_t x, int32_t y, uint32_t w, uint32_t h, void *dst,
                       size_t dstPitch)
{
    const GlFormat *fm = gl_format(f);
    GLenum implF = 0, implT = 0;
    gl_es_read_impl(&implF, &implT);
    const GlEsPixPlan p =
        gl_es_pix_plan(fm->format, fm->type, fm->texelBytes, fm->integer, implF, implT);
    if (p.wide == GL_ES_PIX_TIGHT) {
        if (dstPitch % fm->texelBytes != 0) {
            return false;
        }
        glf.PixelStorei(GL_PACK_ROW_LENGTH, (GLint)(dstPitch / fm->texelBytes));
        glf.ReadPixels(x, y, (GLsizei)w, (GLsizei)h, p.format, p.type, dst);
        glf.PixelStorei(GL_PACK_ROW_LENGTH, 0);
        return true;
    }
    gl_es_wide_said(fm, f, &p, false);
    const size_t widePitch = (size_t)w * p.readTexel;
    uint8_t *wide = malloc(widePitch * h);
    if (!wide) {
        GL_LOG("OpenGL ES read-back: no memory for a %ux%u wide read", w, h);
        return false;
    }
    glf.ReadPixels(x, y, (GLsizei)w, (GLsizei)h, p.format, p.type, wide);
    gl_es_pix_narrow(&p, wide, widePitch, w, h, (uint8_t *)dst, dstPitch);
    free(wide);
    return true;
}

bool gl_es_read_colour_to_buffer(RhiFormat f, int32_t x, int32_t y, uint32_t w, uint32_t h,
                                 GLuint buffer, uint64_t offset, uint32_t rowPitch)
{
    const GlFormat *fm = gl_format(f);
    GLenum implF = 0, implT = 0;
    gl_es_read_impl(&implF, &implT);
    const GlEsPixPlan p =
        gl_es_pix_plan(fm->format, fm->type, fm->texelBytes, fm->integer, implF, implT);
    if (p.wide == GL_ES_PIX_TIGHT) {
        glf.BindBuffer(GL_PIXEL_PACK_BUFFER, buffer);
        if (rowPitch % fm->texelBytes == 0) {
            glf.PixelStorei(GL_PACK_ROW_LENGTH, (GLint)(rowPitch / fm->texelBytes));
            glf.ReadPixels(x, y, (GLsizei)w, (GLsizei)h, p.format, p.type,
                           (void *)(uintptr_t)offset);
            glf.PixelStorei(GL_PACK_ROW_LENGTH, 0);
        } else {
            for (uint32_t r = 0; r < h; r++) {
                glf.ReadPixels(x, y + (GLint)r, (GLsizei)w, 1, p.format, p.type,
                               (void *)(uintptr_t)(offset + (uint64_t)r * rowPitch));
            }
        }
        glf.BindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        return true;
    }
    /* wide into a buffer of its own, mapped (the wait), narrowed, and the
       rows copied on into the destination by the GPU */
    gl_es_wide_said(fm, f, &p, true);
    const size_t widePitch = (size_t)w * p.readTexel, rowBytes = (size_t)w * fm->texelBytes;
    uint8_t *tight = malloc(rowBytes * h);
    if (!tight) {
        GL_LOG("OpenGL ES read-back: no memory for a %ux%u read", w, h);
        return false;
    }
    GLuint pack = 0, up = 0;
    glf.GenBuffers(1, &pack);
    glf.BindBuffer(GL_PIXEL_PACK_BUFFER, pack);
    glf.BufferData(GL_PIXEL_PACK_BUFFER, (GLsizeiptr)(widePitch * h), NULL, GL_STREAM_READ);
    glf.ReadPixels(x, y, (GLsizei)w, (GLsizei)h, p.format, p.type, NULL);
    const uint8_t *m =
        glf.MapBufferRange(GL_PIXEL_PACK_BUFFER, 0, (GLsizeiptr)(widePitch * h), GL_MAP_READ_BIT);
    const bool mapped = m != NULL;
    if (mapped) {
        gl_es_pix_narrow(&p, m, widePitch, w, h, tight, rowBytes);
        glf.UnmapBuffer(GL_PIXEL_PACK_BUFFER);
    }
    glf.BindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    if (mapped) {
        glf.GenBuffers(1, &up);
        glf.BindBuffer(GL_COPY_READ_BUFFER, up);
        glf.BufferData(GL_COPY_READ_BUFFER, (GLsizeiptr)(rowBytes * h), tight, GL_STREAM_DRAW);
        glf.BindBuffer(GL_COPY_WRITE_BUFFER, buffer);
        for (uint32_t r = 0; r < h; r++) {
            glf.CopyBufferSubData(
                GL_COPY_READ_BUFFER, GL_COPY_WRITE_BUFFER, (GLintptr)(r * rowBytes),
                (GLintptr)(offset + (uint64_t)r * rowPitch), (GLsizeiptr)rowBytes);
        }
        glf.BindBuffer(GL_COPY_READ_BUFFER, 0);
        glf.BindBuffer(GL_COPY_WRITE_BUFFER, 0);
        glf.DeleteBuffers(1, &up);
    } else {
        GL_LOG("OpenGL ES read-back: the wide read's buffer was not mapped");
    }
    glf.DeleteBuffers(1, &pack);
    free(tight);
    return mapped;
}

void gl_es_viewport(float x, float y, float w, float h)
{
    if (glf.ViewportIndexedf) {
        glf.ViewportIndexedf(0, x, y, w, h); /* GL_OES_viewport_array */
        return;
    }
    const GLint ix = (GLint)floorf(x + 0.5f), iy = (GLint)floorf(y + 0.5f);
    const GLsizei iw = (GLsizei)floorf(w + 0.5f), ih = (GLsizei)floorf(h + 0.5f);
    if (!s_r.fractionalSaid &&
        ((float)ix != x || (float)iy != y || (float)iw != w || (float)ih != h)) {
        s_r.fractionalSaid = true;
        GL_LOG("OpenGL ES: a viewport at fractional pixels (%.3f, %.3f, %.3f x %.3f) drawn at "
               "%d, %d, %d x %d: no GL_OES_viewport_array (reported once)",
               (double)x, (double)y, (double)w, (double)h, ix, iy, iw, ih);
    }
    glf.Viewport(ix, iy, iw, ih);
}

void gl_es_read_shutdown(void)
{
    if (glf.DeleteFramebuffers && s_r.fbo) {
        glf.DeleteFramebuffers(1, &s_r.fbo);
    }
    if (glf.DeleteTextures && s_r.tex) {
        glf.DeleteTextures(1, &s_r.tex);
    }
    if (glf.DeleteProgramPipelines && s_r.ppo) {
        glf.DeleteProgramPipelines(1, &s_r.ppo);
    }
    if (glf.DeleteVertexArrays && s_r.vao) {
        glf.DeleteVertexArrays(1, &s_r.vao);
    }
    if (glf.DeleteProgram) {
        if (s_r.vs) {
            glf.DeleteProgram(s_r.vs);
        }
        if (s_r.fs) {
            glf.DeleteProgram(s_r.fs);
        }
    }
    memset(&s_r, 0, sizeof(s_r));
}
