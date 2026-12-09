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

/* ---------------------------------------- the storage read self-test
 * OpenGL ES (the Pixel 4 XL's streaks, rc5 and rc7: a family of triangles
 * at the title's fly-by stretched into parallel streaks, as from corners
 * read from the wrong place): what the vertex stage reads from a storage
 * block bound on a buffer the CPU writes through the game's own mapping
 * (glBufferStorage with GL_MAP_WRITE_BIT | GL_MAP_PERSISTENT_BIT |
 * GL_MAP_COHERENT_BIT, gl_resource.c), checked against what was written.
 * Three rounds on a ring of two 64 KB segments: a pattern into segment 0
 * drawn and read back; a second into segment 1 with no wait (the ring
 * moving on while the GPU may still hold the first); a third into segment
 * 0 again after a fence (the ring wrapped).  Each value drawn as a point
 * into a 64 x 64 R32UI target by a vertex shader that reads it
 * (gl_VertexID's slot), then read back.  At the first present and at the
 * 600th (after the game's own rings have wrapped many times); logged
 *   storage read self-test (at present N): 3 rounds of 4096 values through
 *   a vertex-stage storage block on a persistent coherent mapping: the
 *   same | round R: K of 4096 differ, the first at slot S: read X for Y */
#define GL_SRT_W 64
#define GL_SRT_N (GL_SRT_W * GL_SRT_W)
#define GL_SRT_SEG 65536u

static const char s_srtVs[] =
    "#version 310 es\n"
    "precision highp float;\n"
    "precision highp int;\n"
    "layout(std430, binding = 0) readonly buffer B { uint v[]; } b;\n"
    "flat out highp uint c;\n"
    "void main()\n"
    "{\n"
    "    int i = gl_VertexID;\n"
    "    vec2 p = (vec2(float(i % 64), float(i / 64)) + 0.5) / 32.0 - 1.0;\n"
    "    gl_Position = vec4(p, 0.0, 1.0);\n"
    "    gl_PointSize = 1.0;\n"
    "    c = b.v[i];\n"
    "}\n";
static const char s_srtFs[] = "#version 310 es\n"
                              "precision highp float;\n"
                              "precision highp int;\n"
                              "flat in highp uint c;\n"
                              "layout(location = 0) out highp uvec4 o;\n"
                              "void main() { o = uvec4(c, 0u, 0u, 1u); }\n";

static uint32_t gl_srt_value(int round, int i)
{
    return 0x9E3779B9u * (uint32_t)(i + 1) ^ (0x5A5A0000u + (uint32_t)round * 0x01010101u);
}

void gl_es_storage_read_test(uint32_t presentNo)
{
    if (!gl_profile_es() || g_gl.lost || !glf.BufferStorage || !glf.MapBufferRange ||
        !glf.BindBufferRange || !glf.ReadPixels) {
        return;
    }
    const char *bad = NULL;
    const GLuint vs = gl_es_program(GL_VERTEX_SHADER, s_srtVs, "storage read test vertex");
    const GLuint fs =
        vs ? gl_es_program(GL_FRAGMENT_SHADER, s_srtFs, "storage read test fragment") : 0u;
    GLuint ppo = 0, vao = 0, tex = 0, fbo = 0, buf = 0;
    uint32_t *map = NULL;
    uint32_t *back = malloc((size_t)GL_SRT_N * 16u);
    char result[256] = "the same";
    if (!vs || !fs || !back) {
        bad = "its programs not made (the line above) or no memory";
    }
    if (!bad) {
        gl_cmd_backend_draw();
        glf.GenProgramPipelines(1, &ppo);
        glf.UseProgramStages(ppo, GL_VERTEX_SHADER_BIT, vs);
        glf.UseProgramStages(ppo, GL_FRAGMENT_SHADER_BIT, fs);
        glf.GenVertexArrays(1, &vao);
        glf.ActiveTexture(GL_TEXTURE0);
        glf.GenTextures(1, &tex);
        glf.BindTexture(GL_TEXTURE_2D, tex);
        glf.TexStorage2D(GL_TEXTURE_2D, 1, GL_R32UI, GL_SRT_W, GL_SRT_W);
        glf.BindTexture(GL_TEXTURE_2D, 0);
        glf.GenFramebuffers(1, &fbo);
        glf.BindFramebuffer(GL_FRAMEBUFFER, fbo);
        glf.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        const GLenum db = GL_COLOR_ATTACHMENT0;
        glf.DrawBuffers(1, &db);
        glf.ReadBuffer(GL_COLOR_ATTACHMENT0);
        if (glf.CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            bad = "its R32UI target incomplete";
        }
        glf.GenBuffers(1, &buf);
        glf.BindBuffer(GL_COPY_WRITE_BUFFER, buf);
        const GLbitfield fl = GL_MAP_WRITE_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT;
        glf.BufferStorage(GL_COPY_WRITE_BUFFER, 2 * GL_SRT_SEG, NULL, fl);
        map = (uint32_t *)glf.MapBufferRange(GL_COPY_WRITE_BUFFER, 0, 2 * GL_SRT_SEG, fl);
        glf.BindBuffer(GL_COPY_WRITE_BUFFER, 0);
        if (!map && !bad) {
            bad = "its buffer not mapped";
        }
    }
    int differ = 0;
    for (int round = 0; round < 3 && !bad; round++) {
        const uint32_t seg = round == 1 ? 1u : 0u;
        if (round == 2) {
            GLsync f = glf.FenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
            if (f) {
                glf.ClientWaitSync(f, GL_SYNC_FLUSH_COMMANDS_BIT, 2000000000ull);
                glf.DeleteSync(f);
            }
        }
        uint32_t *w = map + seg * (GL_SRT_SEG / 4u);
        /* the tests' ICO_GL_FAKE_STORAGE_STALE=1: round 3's writes left out,
           as a driver that reads the wrapped segment's older bytes */
        const char *stale = getenv("ICO_GL_FAKE_STORAGE_STALE");
        for (int i = 0; i < GL_SRT_N && !(round == 2 && stale && stale[0] == '1'); i++) {
            w[i] = gl_srt_value(round, i);
        }
        glf.BindFramebuffer(GL_FRAMEBUFFER, fbo);
        glf.Viewport(0, 0, GL_SRT_W, GL_SRT_W);
        glf.Disable(GL_SCISSOR_TEST);
        const GLuint zero[4] = {0, 0, 0, 0};
        glf.ClearBufferuiv(GL_COLOR, 0, zero);
        glf.BindBufferRange(GL_SHADER_STORAGE_BUFFER, 0, buf, (GLintptr)(seg * GL_SRT_SEG),
                            (GLsizeiptr)(GL_SRT_N * 4));
        glf.BindProgramPipeline(ppo);
        glf.BindVertexArray(vao);
        glf.DrawArrays(GL_POINTS, 0, GL_SRT_N);
        glf.BindVertexArray(0);
        glf.ReadPixels(0, 0, GL_SRT_W, GL_SRT_W, GL_RGBA_INTEGER, GL_UNSIGNED_INT, back);
        int n = 0, first = -1;
        for (int i = 0; i < GL_SRT_N; i++) {
            if (back[i * 4] != gl_srt_value(round, i)) {
                first = first < 0 ? i : first;
                n++;
            }
        }
        if (n && !differ) {
            snprintf(result, sizeof result,
                     "round %d (%s): %d of %d differ, the first at slot %d: read 0x%08x for "
                     "0x%08x%s",
                     round + 1,
                     round == 0   ? "segment 0"
                     : round == 1 ? "segment 1, no wait"
                                  : "segment 0 again after a fence",
                     n, GL_SRT_N, first, back[first * 4], gl_srt_value(round, first),
                     round == 2 && back[first * 4] == gl_srt_value(0, first)
                         ? " (the segment's value from round 1: stale)"
                         : "");
        }
        differ += n;
    }
    const GLenum err = glf.GetError();
    if (buf) {
        glf.DeleteBuffers(1, &buf); /* unmapped with it */
    }
    if (fbo) {
        glf.BindFramebuffer(GL_FRAMEBUFFER, 0);
        glf.DeleteFramebuffers(1, &fbo);
    }
    if (tex) {
        glf.DeleteTextures(1, &tex);
    }
    if (vao) {
        glf.DeleteVertexArrays(1, &vao);
    }
    if (ppo) {
        glf.DeleteProgramPipelines(1, &ppo);
    }
    if (vs) {
        glf.DeleteProgram(vs);
    }
    if (fs) {
        glf.DeleteProgram(fs);
    }
    free(back);
    glf.BindBufferRange(GL_SHADER_STORAGE_BUFFER, 0, 0, 0, 0); /* no BindBufferBase on ES here */
    glf.Enable(GL_SCISSOR_TEST); /* the device's state (gl_defaults) */
    gl_cmd_backend_draw();
    GL_LOG("storage read self-test (at present %u): 3 rounds of %d values through a vertex-stage "
           "storage block on a persistent coherent mapping: %s",
           presentNo, GL_SRT_N, bad ? bad : result);
    if (err != GL_NO_ERROR) {
        GL_LOG("storage read self-test: GL error 0x%04x", (unsigned)err);
    }
}

/* ----------------------------------------- the record copy self-test
 * OpenGL ES (the Pixel 4 XL's streaks, rc8: a picture either the same as
 * Vulkan's or with one family of triangles stretched, picture by picture,
 * while the storage read self-test above passed).  The VU pre-pass's
 * record on OpenGL ES (rd_replay_vu.c, "3 render targets copied") is drawn
 * into RGBA32UI targets in row passes, each pass begun with the targets
 * invalidated (its load DONT_CARE) and its rows copied into the frame
 * slot's buffer by glReadPixels into a pixel pack buffer, which the main
 * draws' vertex stage then reads through a storage block.  The same here,
 * GL_RC_PICS pictures in a row with no wait, the frame slots' two buffers
 * in turn: a pattern drawn into a 1024 x 64 RGBA32UI target in two row
 * passes (rows 0-31, then 32-63 after the target invalidated), each
 * pass's rows copied into the slot's buffer, then 65536 points whose
 * vertex stage reads the buffer drawn into an R32UI target and copied into
 * a pack buffer of the picture's own; all read at the end.  Two arms:
 * without a barrier (the backend's way so far), and with
 * glMemoryBarrier(GL_ALL_BARRIER_BITS) after each copy.  Where the first
 * differs and the second does not, every copy of a texture into a buffer
 * takes the barrier from then on (g_gl.esPackBarrier, logged).  The ES
 * specification asks no barrier there (glMemoryBarrier orders shader
 * writes; a pack is an ordinary command), so a difference is the
 * driver's.  Logged:
 *   record copy self-test (at present N): ...: without a barrier: the same
 *   | P of 8 pictures differ, the first picture p slot s: read X for Y
 *   (the value of picture q) ; with a barrier after each copy: ... */
#define GL_RC_W 1024
#define GL_RC_H 64
#define GL_RC_N (GL_RC_W * GL_RC_H)
#define GL_RC_OUT 256
#define GL_RC_PICS 8

static const char s_rcFillVs[] = "#version 310 es\n"
                                 "void main()\n"
                                 "{\n"
                                 "    vec2 p = vec2(float((gl_VertexID & 1) * 4 - 1),\n"
                                 "                  float((gl_VertexID & 2) * 2 - 1));\n"
                                 "    gl_Position = vec4(p, 0.0, 1.0);\n"
                                 "}\n";
static const char s_rcFillFs[] = "#version 310 es\n"
                                 "precision highp float;\n"
                                 "precision highp int;\n"
                                 "layout(location = 0) uniform highp uint pic;\n"
                                 "layout(location = 0) out highp uvec4 o;\n"
                                 "void main()\n"
                                 "{\n"
                                 "    uvec2 q = uvec2(gl_FragCoord.xy);\n"
                                 "    uint p = (q.y * 1024u + q.x) * 2654435761u + pic * 40503u;\n"
                                 "    o = uvec4(p, p ^ 0xA5A5A5A5u, p * 3u, pic);\n"
                                 "}\n";
static const char s_rcReadVs[] =
    "#version 310 es\n"
    "precision highp float;\n"
    "precision highp int;\n"
    "layout(std430, binding = 0) readonly buffer B { uvec4 v[]; } b;\n"
    "flat out highp uint c;\n"
    "void main()\n"
    "{\n"
    "    int i = gl_VertexID;\n"
    "    vec2 p = (vec2(float(i % 256), float(i / 256)) + 0.5) / 128.0 "
    "- 1.0;\n"
    "    gl_Position = vec4(p, 0.0, 1.0);\n"
    "    gl_PointSize = 1.0;\n"
    "    uvec4 t = b.v[i];\n"
    "    c = t.x + t.y * 3u + t.z * 5u + t.w * 7u;\n"
    "}\n";

static uint32_t gl_rc_value(uint32_t pic, uint32_t i)
{
    const uint32_t p = i * 2654435761u + pic * 40503u;
    return p + (p ^ 0xA5A5A5A5u) * 3u + p * 3u * 5u + pic * 7u;
}

typedef struct GlRcArm {
    int bad, firstPic, firstSlot;
    uint32_t got, want, fromPic; /* fromPic: ~0u none matched */
} GlRcArm;

/* one arm: GL_RC_PICS pictures, then every result read; false: not run */
static bool gl_rc_arm(bool barrier, GLuint fillFs, GLuint fill, GLuint read, GLuint vao,
                      const GLuint *fbo, const GLuint *slotBuf, uint32_t *back, GlRcArm *a)
{
    const GLuint fboPat = fbo[0], fboOut = fbo[1];
    GLuint packs[GL_RC_PICS] = {0};
    const GLsizeiptr outBytes = (GLsizeiptr)GL_RC_OUT * GL_RC_OUT * 16;
    glf.GenBuffers(GL_RC_PICS, packs);
    const char *stale = getenv("ICO_GL_FAKE_RECORD_STALE");
    for (uint32_t pic = 0; pic < GL_RC_PICS; pic++) {
        const GLuint buf = slotBuf[pic & 1u];
        glf.ProgramUniform1ui(fillFs, 0, pic); /* the picture's own number */
        glf.BindFramebuffer(GL_FRAMEBUFFER, fboPat);
        glf.Viewport(0, 0, GL_RC_W, GL_RC_H);
        glf.Enable(GL_SCISSOR_TEST);
        glf.BindProgramPipeline(fill);
        glf.BindVertexArray(vao);
        for (int half = 0; half < 2; half++) {
            const GLenum att = GL_COLOR_ATTACHMENT0;
            glf.InvalidateFramebuffer(GL_FRAMEBUFFER, 1, &att); /* the load's DONT_CARE */
            glf.Scissor(0, half * (GL_RC_H / 2), GL_RC_W, GL_RC_H / 2);
            glf.DrawArrays(GL_TRIANGLES, 0, 3);
            /* the tests' ICO_GL_FAKE_RECORD_STALE=1: picture 3's copies
               left out without the barrier (its slot keeps picture 1's) */
            if (!barrier && stale && stale[0] == '1' && pic == 3u) {
                continue;
            }
            glf.BindBuffer(GL_PIXEL_PACK_BUFFER, buf);
            glf.PixelStorei(GL_PACK_ROW_LENGTH, GL_RC_W);
            glf.ReadPixels(0, half * (GL_RC_H / 2), GL_RC_W, GL_RC_H / 2, GL_RGBA_INTEGER,
                           GL_UNSIGNED_INT,
                           (void *)(uintptr_t)((size_t)half * (GL_RC_H / 2) * GL_RC_W * 16u));
            glf.PixelStorei(GL_PACK_ROW_LENGTH, 0);
            glf.BindBuffer(GL_PIXEL_PACK_BUFFER, 0);
            if (barrier) {
                glf.MemoryBarrier(GL_ALL_BARRIER_BITS);
            }
        }
        glf.Disable(GL_SCISSOR_TEST);
        glf.BindFramebuffer(GL_FRAMEBUFFER, fboOut);
        glf.Viewport(0, 0, GL_RC_OUT, GL_RC_OUT);
        const GLuint zero[4] = {0, 0, 0, 0};
        glf.ClearBufferuiv(GL_COLOR, 0, zero);
        glf.BindBufferRange(GL_SHADER_STORAGE_BUFFER, 0, buf, 0, (GLsizeiptr)GL_RC_N * 16);
        glf.BindProgramPipeline(read);
        glf.DrawArrays(GL_POINTS, 0, GL_RC_N);
        glf.BindBuffer(GL_PIXEL_PACK_BUFFER, packs[pic]);
        glf.BufferData(GL_PIXEL_PACK_BUFFER, outBytes, NULL, GL_STREAM_READ);
        glf.ReadPixels(0, 0, GL_RC_OUT, GL_RC_OUT, GL_RGBA_INTEGER, GL_UNSIGNED_INT, NULL);
        glf.BindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    }
    glf.BindVertexArray(0);
    bool ok = true;
    memset(a, 0, sizeof *a);
    a->firstPic = -1;
    for (uint32_t pic = 0; pic < GL_RC_PICS && ok; pic++) {
        glf.BindBuffer(GL_PIXEL_PACK_BUFFER, packs[pic]);
        const uint32_t *m = glf.MapBufferRange(GL_PIXEL_PACK_BUFFER, 0, outBytes, GL_MAP_READ_BIT);
        if (!m) {
            ok = false;
        } else {
            memcpy(back, m, (size_t)outBytes);
            glf.UnmapBuffer(GL_PIXEL_PACK_BUFFER);
            int n = 0, first = -1;
            for (uint32_t i = 0; i < GL_RC_N; i++) {
                if (back[i * 4] != gl_rc_value(pic, i)) {
                    first = first < 0 ? (int)i : first;
                    n++;
                }
            }
            if (n) {
                a->bad++;
            }
            if (n && a->firstPic < 0) {
                a->firstPic = (int)pic;
                a->firstSlot = first;
                a->got = back[first * 4];
                a->want = gl_rc_value(pic, (uint32_t)first);
                a->fromPic = ~0u;
                for (uint32_t q = 0; q < GL_RC_PICS; q++) {
                    if (q != pic && a->got == gl_rc_value(q, (uint32_t)first)) {
                        a->fromPic = q;
                    }
                }
            }
        }
        glf.BindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    }
    glf.DeleteBuffers(GL_RC_PICS, packs);
    return ok;
}

static void gl_rc_words(const GlRcArm *a, bool ran, char *out, size_t n)
{
    if (!ran) {
        snprintf(out, n, "not read (a result buffer not mapped)");
    } else if (!a->bad) {
        snprintf(out, n, "the same");
    } else {
        char from[48] = "";
        if (a->fromPic != ~0u) {
            snprintf(from, sizeof from, " (picture %u's value)", a->fromPic);
        }
        snprintf(out, n,
                 "%d of %d pictures differ, the first picture %d slot %d: read 0x%08x for "
                 "0x%08x%s",
                 a->bad, GL_RC_PICS, a->firstPic, a->firstSlot, a->got, a->want, from);
    }
}

void gl_es_record_copy_test(uint32_t presentNo)
{
    if (!gl_profile_es() || g_gl.lost || !glf.MemoryBarrier || !glf.ProgramUniform1ui ||
        !glf.InvalidateFramebuffer) {
        return;
    }
    GLuint fvs = gl_es_program(GL_VERTEX_SHADER, s_rcFillVs, "record copy test fill vertex");
    GLuint ffs =
        fvs ? gl_es_program(GL_FRAGMENT_SHADER, s_rcFillFs, "record copy test fill fragment") : 0u;
    GLuint rvs =
        ffs ? gl_es_program(GL_VERTEX_SHADER, s_rcReadVs, "record copy test read vertex") : 0u;
    GLuint rfs =
        rvs ? gl_es_program(GL_FRAGMENT_SHADER, s_srtFs, "record copy test read fragment") : 0u;
    uint32_t *back = malloc((size_t)GL_RC_OUT * GL_RC_OUT * 16u);
    if (!rfs || !back) {
        GL_LOG("record copy self-test (at present %u): not run (its programs not made: the line "
               "above, or no memory)",
               presentNo);
        free(back);
        const GLuint made[4] = {fvs, ffs, rvs, rfs};
        for (int k = 0; k < 4; k++) {
            if (made[k]) {
                glf.DeleteProgram(made[k]);
            }
        }
        return;
    }
    gl_cmd_backend_draw();
    GLuint fill = 0, read = 0, vao = 0, tex[2] = {0, 0}, fbo[2] = {0, 0}, slotBuf[2] = {0, 0};
    glf.GenProgramPipelines(1, &fill);
    glf.UseProgramStages(fill, GL_VERTEX_SHADER_BIT, fvs);
    glf.UseProgramStages(fill, GL_FRAGMENT_SHADER_BIT, ffs);
    glf.GenProgramPipelines(1, &read);
    glf.UseProgramStages(read, GL_VERTEX_SHADER_BIT, rvs);
    glf.UseProgramStages(read, GL_FRAGMENT_SHADER_BIT, rfs);
    glf.GenVertexArrays(1, &vao);
    glf.ActiveTexture(GL_TEXTURE0);
    glf.GenTextures(2, tex);
    glf.GenFramebuffers(2, fbo);
    bool complete = true;
    for (int k = 0; k < 2; k++) {
        glf.BindTexture(GL_TEXTURE_2D, tex[k]);
        glf.TexStorage2D(GL_TEXTURE_2D, 1, k ? GL_R32UI : GL_RGBA32UI, k ? GL_RC_OUT : GL_RC_W,
                         k ? GL_RC_OUT : GL_RC_H);
        glf.BindFramebuffer(GL_FRAMEBUFFER, fbo[k]);
        glf.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex[k], 0);
        const GLenum db = GL_COLOR_ATTACHMENT0;
        glf.DrawBuffers(1, &db);
        glf.ReadBuffer(GL_COLOR_ATTACHMENT0);
        complete =
            complete && glf.CheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    }
    glf.BindTexture(GL_TEXTURE_2D, 0);
    /* the frame slots' record buffers: device memory, no mapping (as
       gl_resource.c makes a device buffer) */
    glf.GenBuffers(2, slotBuf);
    for (int k = 0; k < 2; k++) {
        glf.BindBuffer(GL_COPY_WRITE_BUFFER, slotBuf[k]);
        if (glf.BufferStorage) {
            glf.BufferStorage(GL_COPY_WRITE_BUFFER, (GLsizeiptr)GL_RC_N * 16, NULL, 0);
        } else {
            /* without GL_EXT_buffer_storage: the store gl_es_fall.c makes a
               device buffer with (rhi_gles_buffer_copies' fake) */
            glf.BufferData(GL_COPY_WRITE_BUFFER, (GLsizeiptr)GL_RC_N * 16, NULL, GL_STATIC_DRAW);
        }
    }
    glf.BindBuffer(GL_COPY_WRITE_BUFFER, 0);
    GlRcArm plain, fenced;
    bool ranPlain = false, ranFenced = false;
    memset(&plain, 0, sizeof plain);
    memset(&fenced, 0, sizeof fenced);
    if (complete) {
        ranPlain = gl_rc_arm(false, ffs, fill, read, vao, fbo, slotBuf, back, &plain);
        ranFenced = gl_rc_arm(true, ffs, fill, read, vao, fbo, slotBuf, back, &fenced);
    }
    const GLenum err = glf.GetError();
    glf.BindBufferRange(GL_SHADER_STORAGE_BUFFER, 0, 0, 0, 0);
    glf.BindFramebuffer(GL_FRAMEBUFFER, 0);
    glf.DeleteBuffers(2, slotBuf);
    glf.DeleteFramebuffers(2, fbo);
    glf.DeleteTextures(2, tex);
    glf.DeleteVertexArrays(1, &vao);
    glf.DeleteProgramPipelines(1, &fill);
    glf.DeleteProgramPipelines(1, &read);
    glf.DeleteProgram(fvs);
    glf.DeleteProgram(ffs);
    glf.DeleteProgram(rvs);
    glf.DeleteProgram(rfs);
    free(back);
    glf.Enable(GL_SCISSOR_TEST); /* the device's state (gl_defaults) */
    gl_cmd_backend_draw();
    char w0[160], w1[160];
    gl_rc_words(&plain, ranPlain, w0, sizeof w0);
    gl_rc_words(&fenced, ranFenced, w1, sizeof w1);
    GL_LOG("record copy self-test (at present %u): %d pictures in a row with no wait, each a "
           "1024x64 RGBA32UI target drawn in two row passes (invalidated at each), each pass's "
           "rows copied into the frame slot's buffer by glReadPixels into a pixel pack buffer "
           "(two slots in turn), 65536 values read by the vertex stage from a storage block: "
           "without a barrier: %s; with glMemoryBarrier(GL_ALL_BARRIER_BITS) after each copy: %s%s",
           presentNo, GL_RC_PICS, complete ? w0 : "not run (a target incomplete)",
           complete ? w1 : "not run", err != GL_NO_ERROR ? "; a GL error after it" : "");
    if (complete && ranPlain && ranFenced && plain.bad && !fenced.bad && !g_gl.esPackBarrier) {
        g_gl.esPackBarrier = true;
        GL_LOG("record copy: every copy of a texture into a buffer takes "
               "glMemoryBarrier(GL_ALL_BARRIER_BITS) from now (the self-test's copies read "
               "without it differed, with it the same)");
    }
}
