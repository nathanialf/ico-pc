/* gl_es_readcopy.c: OpenGL ES's RGBA8 colour copies into a read-back buffer
 * by a compute dispatch, not glReadPixels (gl_internal.h, "OpenGL ES read
 * copies"; docs/port/BACKENDS.md, "OpenGL ES").
 *
 * Why: the Adreno 640 (Qualcomm's driver V@0490.0), an rc's first room in
 * play: the render thread's read-backs class 1.1 calls a picture at 34.2 ms
 * a picture, about the GPU's whole span; the calls were the flicker watch's
 * glReadPixels of its 34x16 tile means into a pixel pack buffer, one a
 * presented picture.  The call came back when the GPU had finished the
 * picture up to it, so the render thread and the GPU took turns.  A compute
 * dispatch that reads the texture and writes the bytes into the buffer
 * through a storage block is the GPU's own work: nothing on the CPU waits
 * for it; the buffer's persistent coherent mapping (gl_resource.c) is read
 * after the frame slot's fence, as on Vulkan.
 *
 * The copy: texelFetch of each texel of the region (RGBA8: the unorm value
 * k / 255 as a float, k back by rounding v * 255), its four bytes packed
 * lowest first (red first in memory, as glReadPixels gives GL_RGBA /
 * GL_UNSIGNED_BYTE) into the word at the destination's offset / 4 + row *
 * pitch / 4 + column; then glMemoryBarrier with the client-mapped bit (a
 * shader's writes seen through a persistent mapping after a fence) and the
 * buffer bits.  Taken where: OpenGL ES, an RGBA8_UNORM texture, a READBACK
 * buffer mapped persistently (not gl_es_fall.c's CPU copy), the offset and
 * pitch whole words, the buffer within GL_MAX_SHADER_STORAGE_BLOCK_SIZE,
 * the start-up self-test passed and ICO_RHI_GL_READ_COPY not 0.  Anything
 * else keeps glReadPixels (gl_es_read.c).
 *
 * The self-test (at the device's start, gl_device.c): a 37x23 RGBA8 texture
 * of every byte value, its 29x17 region at (3, 2) copied by the dispatch
 * into a persistently mapped buffer at byte 20, rows 128 bytes apart, the
 * rest of the buffer filled with 0xCD first; after a fence the region's
 * bytes must equal the texels written and every other byte stay 0xCD.  The
 * tests' sabotage ICO_GL_FAKE_READ_COPY_BAD=1 flips the lowest bit of every
 * word the shader writes: the self-test must find it and refuse the path.
 * Logged once:
 *   read copy self-test: ... the same as the texels written: RGBA8 colour
 *   copies into a read-back buffer by a compute dispatch from now ...
 *   | ... N of M bytes differ ...: copies keep glReadPixels
 * the first copy so taken once, and every 10 s with the GL calls' lines the
 * read-backs by source texture (gl_es_read_names_line). */
#include "gl_internal.h"
#include "gl_cpu_clock.h"
#include <stdlib.h>
#include <string.h>

#define GL_RCP_TW 37u
#define GL_RCP_TH 23u
#define GL_RCP_X 3u
#define GL_RCP_Y 2u
#define GL_RCP_W 29u
#define GL_RCP_H 17u
#define GL_RCP_OFF 20u
#define GL_RCP_PITCH 128u
#define GL_RCP_FILL 0xCDu
/* the work group (8 x 8 texels) */
#define GL_RCP_GROUP 8u
/* the self-test's fence: given up after this long (a stuck driver logs
   the test as not finished, the path stays off) */
#define GL_RCP_WAIT_NS 2000000000ull
/* the 10 s line's names: the first GL_RCP_NAMES source textures, the rest
   "other" */
#define GL_RCP_NAMES 8

static const char s_cs[] = "#version 310 es\n"
                           "precision highp float;\n"
                           "precision highp int;\n"
                           "layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;\n"
                           "layout(binding = 0) uniform highp sampler2D src;\n"
                           "layout(std430, binding = 0) writeonly buffer D { uint w[]; } d;\n"
                           "layout(location = 0) uniform highp uint rx;\n"
                           "layout(location = 1) uniform highp uint ry;\n"
                           "layout(location = 2) uniform highp uint rw;\n"
                           "layout(location = 3) uniform highp uint rh;\n"
                           "layout(location = 4) uniform highp uint first;\n"
                           "layout(location = 5) uniform highp uint pitch;\n"
                           "layout(location = 6) uniform highp uint flip;\n"
                           "void main()\n"
                           "{\n"
                           "    uvec2 g = gl_GlobalInvocationID.xy;\n"
                           "    if (g.x >= rw || g.y >= rh) {\n"
                           "        return;\n"
                           "    }\n"
                           "    vec4 v = texelFetch(src, ivec2(int(rx + g.x), int(ry + g.y)), 0);\n"
                           "    uvec4 b = uvec4(floor(clamp(v, 0.0, 1.0) * 255.0 + 0.5));\n"
                           "    d.w[first + g.y * pitch + g.x] =\n"
                           "        (b.x | (b.y << 8u) | (b.z << 16u) | (b.w << 24u)) ^ flip;\n"
                           "}\n";

static struct {
    GLuint cs, ppo;
    bool on;             /* the self-test passed and the switch allows it */
    bool firstSaid;      /* the first copy's line */
    bool lastByDispatch; /* the last copy went by the dispatch (the names line) */
    GLint64 maxBlock;    /* GL_MAX_SHADER_STORAGE_BLOCK_SIZE */
    uint32_t flip;       /* ICO_GL_FAKE_READ_COPY_BAD=1: 1 */
    uint64_t dispatches; /* since the start */

    struct {
        char name[32];
        uint64_t n, ns, cpuNs, byDispatch;
    } names[GL_RCP_NAMES + 1]; /* the last: "other" */

    uint64_t worstNs;
    char worstName[32];
    uint32_t worstW, worstH;

    /* the depth copies (the file's end) */
    GLuint depthCs, depthPpo;
    bool depthOn;        /* their self-test passed */
    bool depthFirstSaid; /* the first depth copy's line */
    uint32_t depthFlip;  /* ICO_GL_FAKE_READ_COPY_BAD=depth: 1 */
} s_rc;

/* the depth copies' self-test, after the colour's passed; their program
   and pipeline freed (the file's end) */
static void gl_rcp_depth_test(void);
static void gl_rcp_depth_free(void);

static GLuint gl_rcp_program(char *why, size_t whySize)
{
    const char *src = s_cs;
    const GLuint p = glf.CreateShaderProgramv(GL_COMPUTE_SHADER, 1, &src);
    GLint linked = GL_FALSE;
    if (p) {
        glf.GetProgramiv(p, GL_LINK_STATUS, &linked);
    }
    if (!p || linked != GL_TRUE) {
        char log[256] = "";
        if (p) {
            glf.GetProgramInfoLog(p, (GLsizei)sizeof log, NULL, log);
            glf.DeleteProgram(p);
        }
        snprintf(why, whySize, "its compute program did not link (%s)", log[0] ? log : "no log");
        return 0;
    }
    return p;
}

/* the dispatch: the texture name's region into the buffer name's words
   from first, pitch words a row; the state the command code shadows
   marked unknown first (gl_cmd_backend_draw), scratch unit 0 and storage
   binding 0.  Binding 0 is no scratch point on OpenGL ES: the draws'
   storage blocks sit at gl_es_bind.h's compact points 0-3 (t0 vu_stream at
   0), so the dispatch leaves the command code's shadow of the binding
   points forgotten (gl_forget_units): the next draw binds its groups again.
   Without it a VU draw after a copy in the same list kept the shadow's
   word that vu_stream was bound and read an empty point 0 (the fog's edge
   probe's depth copy, with the VU pre-pass off: OpenGL ES's default) */
static void gl_rcp_dispatch(GLuint ppo, GLuint cs, uint32_t flip, GLuint tex, RhiRect region,
                            GLuint buf, uint64_t bufSize, uint32_t first, uint32_t pitch)
{
    gl_cmd_backend_draw();
    glf.ActiveTexture(GL_TEXTURE0);
    glf.BindTexture(GL_TEXTURE_2D, tex);
    glf.BindSampler(0, 0); /* texelFetch: the texture's own state */
    glf.BindBufferRange(GL_SHADER_STORAGE_BUFFER, 0, buf, 0, (GLsizeiptr)bufSize);
    const uint32_t u[7] = {
        (uint32_t)region.x, (uint32_t)region.y, region.w, region.h, first, pitch, flip};
    for (GLint k = 0; k < 7; k++) {
        glf.ProgramUniform1ui(cs, k, u[k]);
    }
    glf.BindProgramPipeline(ppo);
    glf.DispatchCompute((region.w + GL_RCP_GROUP - 1u) / GL_RCP_GROUP,
                        (region.h + GL_RCP_GROUP - 1u) / GL_RCP_GROUP, 1u);
    /* the shader's writes seen through the persistent mapping after the
       slot's fence, and by any later buffer command or shader read */
    glf.MemoryBarrier(GL_CLIENT_MAPPED_BUFFER_BARRIER_BIT | GL_BUFFER_UPDATE_BARRIER_BIT |
                      GL_PIXEL_BUFFER_BARRIER_BIT | GL_SHADER_STORAGE_BARRIER_BIT);
    glf.BindProgramPipeline(0);
    /* binding 0 and the general storage binding back to none (BindBufferBase:
       no size, which BindBufferRange's 0 might be refused for) */
    glf.BindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, 0);
    glf.BindTexture(GL_TEXTURE_2D, 0);
    gl_forget_units(); /* the draws' groups bound again (the comment above) */
    s_rc.dispatches++;
}

/* the self-test's bytes: every value 0-255 in each channel */
static uint8_t gl_rcp_byte(uint32_t i)
{
    return (uint8_t)(i * 7u + (i >> 8) * 13u + 1u);
}

/* false: not finished (why says), else *bad the bytes that differ and the
   first of them */
static bool gl_rcp_test_run(uint32_t *bad, uint32_t *at, uint8_t *got, uint8_t *want, char *why,
                            size_t whySize)
{
    const size_t texBytes = (size_t)GL_RCP_TW * GL_RCP_TH * 4u;
    const size_t bufBytes = GL_RCP_OFF + (size_t)GL_RCP_PITCH * GL_RCP_H + 64u;
    uint8_t *tex = malloc(texBytes);
    uint8_t *fill = malloc(bufBytes);
    if (!tex || !fill) {
        free(tex);
        free(fill);
        snprintf(why, whySize, "no memory");
        return false;
    }
    for (uint32_t i = 0; i < texBytes; i++) {
        tex[i] = gl_rcp_byte(i);
    }
    memset(fill, GL_RCP_FILL, bufBytes);
    GLuint t = 0, b = 0;
    glf.ActiveTexture(GL_TEXTURE0);
    glf.GenTextures(1, &t);
    glf.BindTexture(GL_TEXTURE_2D, t);
    glf.TexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, GL_RCP_TW, GL_RCP_TH);
    /* the device's pixel store (gl_defaults: GL_UNPACK_ALIGNMENT 1, the
       command code's uploads tight rows with GL_UNPACK_ROW_LENGTH, gl_cmd.c)
       is left as it is: these rows are byte-tight too */
    glf.BindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    glf.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, GL_RCP_TW, GL_RCP_TH, GL_RGBA, GL_UNSIGNED_BYTE, tex);
    glf.BindTexture(GL_TEXTURE_2D, 0);
    const GLbitfield flags = GL_MAP_READ_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT;
    glf.GenBuffers(1, &b);
    glf.BindBuffer(GL_COPY_WRITE_BUFFER, b);
    glf.BufferStorage(GL_COPY_WRITE_BUFFER, (GLsizeiptr)bufBytes, fill, flags);
    const uint8_t *m = glf.MapBufferRange(GL_COPY_WRITE_BUFFER, 0, (GLsizeiptr)bufBytes, flags);
    glf.BindBuffer(GL_COPY_WRITE_BUFFER, 0);
    bool ran = false;
    if (!m) {
        snprintf(why, whySize, "its buffer was not mapped");
    } else {
        gl_rcp_dispatch(s_rc.ppo, s_rc.cs, s_rc.flip, t,
                        (RhiRect){GL_RCP_X, GL_RCP_Y, GL_RCP_W, GL_RCP_H}, b, bufBytes,
                        GL_RCP_OFF / 4u, GL_RCP_PITCH / 4u);
        GLsync f = glf.FenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
        GLenum r =
            f ? glf.ClientWaitSync(f, GL_SYNC_FLUSH_COMMANDS_BIT, GL_RCP_WAIT_NS) : GL_WAIT_FAILED;
        if (f) {
            glf.DeleteSync(f);
        }
        if (r != GL_ALREADY_SIGNALED && r != GL_CONDITION_SATISFIED) {
            snprintf(why, whySize, "its fence did not signal within %.0f s",
                     (double)GL_RCP_WAIT_NS / 1e9);
        } else {
            ran = true;
            *bad = 0;
            *at = 0;
            for (uint32_t i = 0; i < bufBytes; i++) {
                uint8_t w = GL_RCP_FILL;
                if (i >= GL_RCP_OFF && i < GL_RCP_OFF + GL_RCP_PITCH * GL_RCP_H) {
                    const uint32_t row = (i - GL_RCP_OFF) / GL_RCP_PITCH;
                    const uint32_t col = (i - GL_RCP_OFF) % GL_RCP_PITCH;
                    if (col < GL_RCP_W * 4u) {
                        w = tex[((size_t)(GL_RCP_Y + row) * GL_RCP_TW + GL_RCP_X) * 4u + col];
                    }
                }
                if (m[i] != w) {
                    if (!*bad) {
                        *at = i;
                        *got = m[i];
                        *want = w;
                    }
                    (*bad)++;
                }
            }
        }
    }
    glf.DeleteBuffers(1, &b); /* deleting it unmaps it */
    glf.DeleteTextures(1, &t);
    free(tex);
    free(fill);
    return ran;
}

void gl_es_read_copy_test(void)
{
    s_rc.on = false;
    const char *sw = getenv("ICO_RHI_GL_READ_COPY");
    const char *bad = getenv("ICO_GL_FAKE_READ_COPY_BAD");
    s_rc.flip = bad && bad[0] == '1' ? 1u : 0u;
    s_rc.depthFlip = bad && strcmp(bad, "depth") == 0 ? 1u : 0u;
    char why[320] = "";
    if (!gl_profile_es()) {
        return; /* desktop OpenGL: glReadPixels into a pixel pack buffer, no line */
    }
    if (sw && sw[0] == '0') {
        GL_LOG_DIRECT("read copy: off (ICO_RHI_GL_READ_COPY=0): RGBA8 colour copies into a "
                      "read-back buffer by glReadPixels into a pixel pack buffer, depth copies "
                      "by the depth's draw and glReadPixels");
        return;
    }
    if (!glf.DispatchCompute || !glf.BufferStorage || !glf.ProgramUniform1ui) {
        GL_LOG_DIRECT("read copy self-test: not run (%s): copies into a read-back buffer keep "
                      "glReadPixels",
                      !glf.DispatchCompute ? "no glDispatchCompute"
                      : !glf.BufferStorage ? "no GL_EXT_buffer_storage: the read-back "
                                             "buffers are CPU copies here"
                                           : "no glProgramUniform1ui");
        return;
    }
    (void)gl_check("before the read copy self-test"); /* an earlier step's error is not its */
    glf.GetInteger64v(GL_MAX_SHADER_STORAGE_BLOCK_SIZE, &s_rc.maxBlock);
    s_rc.cs = gl_rcp_program(why, sizeof why);
    if (s_rc.cs) {
        glf.GenProgramPipelines(1, &s_rc.ppo);
        glf.UseProgramStages(s_rc.ppo, GL_COMPUTE_SHADER_BIT, s_rc.cs);
    }
    uint32_t nBad = 0, at = 0;
    uint8_t got = 0, want = 0;
    const bool ran =
        s_rc.cs && s_rc.ppo && gl_rcp_test_run(&nBad, &at, &got, &want, why, sizeof why);
    const GLenum err = glf.GetError();
    gl_cmd_backend_draw();       /* the command code's state shadow as unknown */
    glf.Enable(GL_SCISSOR_TEST); /* the device's state (gl_defaults) */
    const size_t bytes = GL_RCP_OFF + (size_t)GL_RCP_PITCH * GL_RCP_H + 64u;
    if (!ran) {
        GL_LOG_DIRECT("read copy self-test: not finished (%s): copies into a read-back buffer "
                      "keep glReadPixels",
                      why);
    } else if (nBad || err != GL_NO_ERROR) {
        GL_LOG_DIRECT("read copy self-test: a %ux%u RGBA8 texture's %ux%u region at (%u, %u) "
                      "copied by a compute dispatch into a persistently mapped buffer at byte "
                      "%u, rows %u bytes apart: %u of %zu bytes differ, the first at byte %u "
                      "(read 0x%02x for 0x%02x)%s%s: copies into a read-back buffer keep "
                      "glReadPixels",
                      GL_RCP_TW, GL_RCP_TH, GL_RCP_W, GL_RCP_H, GL_RCP_X, GL_RCP_Y, GL_RCP_OFF,
                      GL_RCP_PITCH, nBad, bytes, at, got, want,
                      err != GL_NO_ERROR ? "; a GL error after it" : "",
                      s_rc.flip ? " (ICO_GL_FAKE_READ_COPY_BAD=1: every word's lowest bit "
                                  "flipped)"
                                : "");
    } else {
        s_rc.on = true;
        GL_LOG_DIRECT("read copy self-test: a %ux%u RGBA8 texture's %ux%u region at (%u, %u) "
                      "copied by a compute dispatch into a persistently mapped buffer at byte "
                      "%u, rows %u bytes apart: the same as the texels written, the %zu bytes "
                      "around them untouched; RGBA8 colour copies into a read-back buffer by a "
                      "compute dispatch from now, no glReadPixels (storage blocks up to %lld "
                      "bytes; ICO_RHI_GL_READ_COPY=0 keeps glReadPixels)",
                      GL_RCP_TW, GL_RCP_TH, GL_RCP_W, GL_RCP_H, GL_RCP_X, GL_RCP_Y, GL_RCP_OFF,
                      GL_RCP_PITCH, bytes - (size_t)GL_RCP_W * 4u * GL_RCP_H,
                      (long long)s_rc.maxBlock);
    }
    if (!s_rc.on) {
        if (s_rc.ppo) {
            glf.DeleteProgramPipelines(1, &s_rc.ppo);
        }
        if (s_rc.cs) {
            glf.DeleteProgram(s_rc.cs);
        }
        s_rc.ppo = s_rc.cs = 0;
        return;
    }
    gl_rcp_depth_test();
}

bool gl_es_read_copy(const GlTexture *t, RhiRect region, const GlBuffer *db, uint64_t dstOffset,
                     uint32_t rowPitch)
{
    s_rc.lastByDispatch = false;
    if (!s_rc.on || !t || !db || t->format != RHI_FMT_RGBA8_UNORM || t->samples > 1u ||
        t->target != GL_TEXTURE_2D || db->memory != RHI_MEM_READBACK || db->shadow || !db->mapped ||
        dstOffset % 4u != 0u || rowPitch % 4u != 0u || region.w == 0u || region.h == 0u ||
        (s_rc.maxBlock > 0 && (GLint64)db->size > s_rc.maxBlock)) {
        return false;
    }
    gl_rcp_dispatch(s_rc.ppo, s_rc.cs, s_rc.flip, t->name, region, db->name, db->size,
                    (uint32_t)(dstOffset / 4u), rowPitch / 4u);
    s_rc.lastByDispatch = true;
    if (!s_rc.firstSaid) {
        s_rc.firstSaid = true;
        GL_LOG("read copy: the first RGBA8 colour copy into a read-back buffer by a compute "
               "dispatch: %ux%u from texture %s, %u bytes a row at byte %llu",
               region.w, region.h, t->debugName[0] ? t->debugName : "(no name)", rowPitch,
               (unsigned long long)dstOffset);
    }
    return true;
}

uint64_t gl_es_read_cpu0(void)
{
    uint64_t ns = 0;
    return gl_profile_es() && gl_cpu_self_ns(&ns) ? ns : 0u;
}

void gl_es_read_note(RhiTexture src, uint64_t t0, uint64_t cpu0, uint32_t w, uint32_t h)
{
    if (!t0) {
        return; /* desktop OpenGL: no GL calls' lines */
    }
    const uint64_t ns = gl_now_ns() - t0;
    uint64_t cpu1 = 0;
    const uint64_t cpuNs = cpu0 && gl_cpu_self_ns(&cpu1) && cpu1 >= cpu0 ? cpu1 - cpu0 : 0u;
    const GlTexture *t = gl_get_texture(src);
    const char *name = t && t->debugName[0] ? t->debugName : "(no name)";
    int k = 0;
    while (k < GL_RCP_NAMES && s_rc.names[k].name[0] && strcmp(s_rc.names[k].name, name) != 0) {
        k++;
    }
    if (k < GL_RCP_NAMES && !s_rc.names[k].name[0]) {
        snprintf(s_rc.names[k].name, sizeof s_rc.names[k].name, "%s", name);
    }
    s_rc.names[k].n++;
    s_rc.names[k].ns += ns;
    s_rc.names[k].cpuNs += cpuNs;
    s_rc.names[k].byDispatch += s_rc.lastByDispatch ? 1u : 0u;
    s_rc.lastByDispatch = false;
    if (ns > s_rc.worstNs) {
        s_rc.worstNs = ns;
        snprintf(s_rc.worstName, sizeof s_rc.worstName, "%s", name);
        s_rc.worstW = w;
        s_rc.worstH = h;
    }
}

void gl_es_read_names_line(double pics)
{
    if (pics <= 0.0) {
        return;
    }
    char text[768];
    size_t at = 0;
    text[0] = '\0';
    for (int k = 0; k <= GL_RCP_NAMES; k++) {
        if (!s_rc.names[k].n) {
            continue;
        }
        const int n = snprintf(
            text + at, sizeof text - at,
            "%s%s %.1f (%.2f ms, %.2f ms of it the thread's own CPU; %.1f by "
            "a compute dispatch)",
            at ? ", " : "", k < GL_RCP_NAMES ? s_rc.names[k].name : "other",
            (double)s_rc.names[k].n / pics, (double)s_rc.names[k].ns / 1e6 / pics,
            (double)s_rc.names[k].cpuNs / 1e6 / pics, (double)s_rc.names[k].byDispatch / pics);
        if (n < 0 || (size_t)n >= sizeof text - at) {
            break;
        }
        at += (size_t)n;
    }
    if (!at) {
        GL_LOG("GL calls' read-backs by source texture, a picture's mean: none");
    } else {
        GL_LOG("GL calls' read-backs by source texture, a picture's mean: %s; the slowest in the "
               "10 s %.2f ms (%s, %ux%u); read copy by a compute dispatch %s",
               text, (double)s_rc.worstNs / 1e6, s_rc.worstName, s_rc.worstW, s_rc.worstH,
               s_rc.on ? "on" : "off");
    }
    memset(s_rc.names, 0, sizeof s_rc.names);
    s_rc.worstNs = 0;
    s_rc.worstName[0] = '\0';
    s_rc.worstW = s_rc.worstH = 0;
}

void gl_es_read_copy_shutdown(void)
{
    gl_rcp_depth_free();
    if (glf.DeleteProgramPipelines && s_rc.ppo) {
        glf.DeleteProgramPipelines(1, &s_rc.ppo);
    }
    if (glf.DeleteProgram && s_rc.cs) {
        glf.DeleteProgram(s_rc.cs);
    }
    memset(&s_rc, 0, sizeof s_rc);
}

/* ------------------------------------------------------- the depth copies
 * The fog's edge probe (port/render/rd_fog_path.c rd__fog_edge_record)
 * copies the depth of the frame's first and last 8 GS columns, every row,
 * into a READBACK buffer every 32nd fogged replay and reads it RHI_FRAMES_
 * IN_FLIGHT replays later.  On OpenGL ES without GL_NV_read_depth that copy
 * was the backend's depth draw (gl_es_read.c gl_es_depth_draw: the whole
 * depth into an RGBA8 target of its size) and a glReadPixels of the region
 * into a pixel pack buffer, which on the Adreno 640 came back when the GPU
 * had finished the picture up to it: an rc's play blocks show "read-backs
 * 0.1 (0.8 to 1.5 ms)" a picture, the slowest calls 24 to 95 ms (SCENE,
 * 19x1440), and the GPU idle after it.  A compute dispatch writes the same
 * bytes: texelFetch of the depth (D32F and D32F_S8 are the backend's depth
 * formats: the float itself) and floatBitsToUint of it into the word at the
 * destination's offset / 4 + row * pitch / 4 + column, which is what the
 * draw's RGBA8 bytes and the desktop's glReadPixels(GL_DEPTH_COMPONENT,
 * GL_FLOAT) give.  Taken where the colour's dispatch is taken (its
 * conditions, a single-sampled 2D depth texture) and the depth's own
 * self-test passed: a 37x23 D32F_S8 texture of floats in [0, 1] (every
 * texel another mantissa, 0 and 1 among them), its 29x17 region at (3, 2)
 * copied by the dispatch into a persistently mapped buffer at byte 20, rows
 * 128 bytes apart, the rest 0xCD; the region's words must be the floats'
 * bits and every other byte stay 0xCD.  ICO_GL_FAKE_READ_COPY_BAD=depth
 * flips the lowest bit of every word the depth's shader writes: the
 * self-test must find it and leave the depth copies to the draw.  Logged
 * once:
 *   read copy self-test (depth): ... the same as the floats written ...:
 *   depth copies into a read-back buffer by a compute dispatch from now
 *   | ... N of M bytes differ ...: depth copies keep the depth's draw and
 *   glReadPixels
 * and the first depth copy so taken. */

/* a texel's float (in [0, 1]: no clamp at the upload changes it) */
static float gl_rcp_depth_value(uint32_t i)
{
    if (i == 0u) {
        return 0.0f;
    }
    if (i == 1u) {
        return 1.0f;
    }
    /* the bits from 0x3A000000 up to below 0x3F800000 (1.0): every
       texel another exponent and mantissa */
    const uint32_t bits = 0x3A000000u + (uint32_t)((i * 2654435761u) % 0x05800000u);
    float f;
    memcpy(&f, &bits, sizeof f);
    return f;
}

static const char s_depthCs[] =
    "#version 310 es\n"
    "precision highp float;\n"
    "precision highp int;\n"
    "layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;\n"
    "layout(binding = 0) uniform highp sampler2D src;\n"
    "layout(std430, binding = 0) writeonly buffer D { uint w[]; } d;\n"
    "layout(location = 0) uniform highp uint rx;\n"
    "layout(location = 1) uniform highp uint ry;\n"
    "layout(location = 2) uniform highp uint rw;\n"
    "layout(location = 3) uniform highp uint rh;\n"
    "layout(location = 4) uniform highp uint first;\n"
    "layout(location = 5) uniform highp uint pitch;\n"
    "layout(location = 6) uniform highp uint flip;\n"
    "void main()\n"
    "{\n"
    "    uvec2 g = gl_GlobalInvocationID.xy;\n"
    "    if (g.x >= rw || g.y >= rh) {\n"
    "        return;\n"
    "    }\n"
    "    float z = texelFetch(src, ivec2(int(rx + g.x), int(ry + g.y)), 0).r;\n"
    "    d.w[first + g.y * pitch + g.x] = floatBitsToUint(z) ^ flip;\n"
    "}\n";

static GLuint gl_rcp_depth_program(char *why, size_t whySize)
{
    const char *src = s_depthCs;
    const GLuint p = glf.CreateShaderProgramv(GL_COMPUTE_SHADER, 1, &src);
    GLint linked = GL_FALSE;
    if (p) {
        glf.GetProgramiv(p, GL_LINK_STATUS, &linked);
    }
    if (!p || linked != GL_TRUE) {
        char log[256] = "";
        if (p) {
            glf.GetProgramInfoLog(p, (GLsizei)sizeof log, NULL, log);
            glf.DeleteProgram(p);
        }
        snprintf(why, whySize, "its compute program did not link (%s)", log[0] ? log : "no log");
        return 0;
    }
    return p;
}

/* false: not finished (why says), else *bad the bytes that differ and the
   first of them */
static bool gl_rcp_depth_run(uint32_t *bad, uint32_t *at, uint8_t *got, uint8_t *want, char *why,
                             size_t whySize)
{
    const size_t texels = (size_t)GL_RCP_TW * GL_RCP_TH;
    const size_t bufBytes = GL_RCP_OFF + (size_t)GL_RCP_PITCH * GL_RCP_H + 64u;
    /* GL_FLOAT_32_UNSIGNED_INT_24_8_REV: the float, then a word whose
       low 8 bits are the stencil */
    uint32_t *up = malloc(texels * 8u);
    uint8_t *fill = malloc(bufBytes);
    if (!up || !fill) {
        free(up);
        free(fill);
        snprintf(why, whySize, "no memory");
        return false;
    }
    for (uint32_t i = 0; i < texels; i++) {
        const float f = gl_rcp_depth_value(i);
        memcpy(&up[2u * i], &f, sizeof f);
        up[2u * i + 1u] = i & 255u;
    }
    memset(fill, GL_RCP_FILL, bufBytes);
    GLuint t = 0, b = 0;
    glf.ActiveTexture(GL_TEXTURE0);
    glf.GenTextures(1, &t);
    glf.BindTexture(GL_TEXTURE_2D, t);
    glf.TexStorage2D(GL_TEXTURE_2D, 1, GL_DEPTH32F_STENCIL8, GL_RCP_TW, GL_RCP_TH);
    /* a float depth is not filterable: NEAREST, as the backend makes its
       depth textures (gl_resource.c), so texelFetch reads a complete one */
    glf.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glf.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glf.TexParameteri(GL_TEXTURE_2D, GL_DEPTH_STENCIL_TEXTURE_MODE, GL_DEPTH_COMPONENT);
    glf.BindBuffer(GL_PIXEL_UNPACK_BUFFER, 0); /* the pixel store as the colour's test */
    glf.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, GL_RCP_TW, GL_RCP_TH, GL_DEPTH_STENCIL,
                      GL_FLOAT_32_UNSIGNED_INT_24_8_REV, up);
    glf.BindTexture(GL_TEXTURE_2D, 0);
    const GLbitfield flags = GL_MAP_READ_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT;
    glf.GenBuffers(1, &b);
    glf.BindBuffer(GL_COPY_WRITE_BUFFER, b);
    glf.BufferStorage(GL_COPY_WRITE_BUFFER, (GLsizeiptr)bufBytes, fill, flags);
    const uint8_t *m = glf.MapBufferRange(GL_COPY_WRITE_BUFFER, 0, (GLsizeiptr)bufBytes, flags);
    glf.BindBuffer(GL_COPY_WRITE_BUFFER, 0);
    bool ran = false;
    if (!m) {
        snprintf(why, whySize, "its buffer was not mapped");
    } else {
        gl_rcp_dispatch(s_rc.depthPpo, s_rc.depthCs, s_rc.depthFlip, t,
                        (RhiRect){GL_RCP_X, GL_RCP_Y, GL_RCP_W, GL_RCP_H}, b, bufBytes,
                        GL_RCP_OFF / 4u, GL_RCP_PITCH / 4u);
        GLsync f = glf.FenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
        GLenum r =
            f ? glf.ClientWaitSync(f, GL_SYNC_FLUSH_COMMANDS_BIT, GL_RCP_WAIT_NS) : GL_WAIT_FAILED;
        if (f) {
            glf.DeleteSync(f);
        }
        if (r != GL_ALREADY_SIGNALED && r != GL_CONDITION_SATISFIED) {
            snprintf(why, whySize, "its fence did not signal within %.0f s",
                     (double)GL_RCP_WAIT_NS / 1e9);
        } else {
            ran = true;
            *bad = 0;
            *at = 0;
            for (uint32_t i = 0; i < bufBytes; i++) {
                uint8_t w = GL_RCP_FILL;
                if (i >= GL_RCP_OFF && i < GL_RCP_OFF + GL_RCP_PITCH * GL_RCP_H) {
                    const uint32_t row = (i - GL_RCP_OFF) / GL_RCP_PITCH;
                    const uint32_t col = (i - GL_RCP_OFF) % GL_RCP_PITCH;
                    if (col < GL_RCP_W * 4u) {
                        const size_t texel =
                            (size_t)(GL_RCP_Y + row) * GL_RCP_TW + GL_RCP_X + col / 4u;
                        w = ((const uint8_t *)&up[2u * texel])[col % 4u];
                    }
                }
                if (m[i] != w) {
                    if (!*bad) {
                        *at = i;
                        *got = m[i];
                        *want = w;
                    }
                    (*bad)++;
                }
            }
        }
    }
    glf.DeleteBuffers(1, &b); /* deleting it unmaps it */
    glf.DeleteTextures(1, &t);
    free(up);
    free(fill);
    return ran;
}

static void gl_rcp_depth_free(void)
{
    if (glf.DeleteProgramPipelines && s_rc.depthPpo) {
        glf.DeleteProgramPipelines(1, &s_rc.depthPpo);
    }
    if (glf.DeleteProgram && s_rc.depthCs) {
        glf.DeleteProgram(s_rc.depthCs);
    }
    s_rc.depthPpo = s_rc.depthCs = 0;
}

static void gl_rcp_depth_test(void)
{
    s_rc.depthOn = false;
    char why[320] = "";
    (void)gl_check("before the depth read copy self-test");
    s_rc.depthCs = gl_rcp_depth_program(why, sizeof why);
    if (s_rc.depthCs) {
        glf.GenProgramPipelines(1, &s_rc.depthPpo);
        glf.UseProgramStages(s_rc.depthPpo, GL_COMPUTE_SHADER_BIT, s_rc.depthCs);
    }
    uint32_t nBad = 0, at = 0;
    uint8_t got = 0, want = 0;
    const bool ran =
        s_rc.depthCs && s_rc.depthPpo && gl_rcp_depth_run(&nBad, &at, &got, &want, why, sizeof why);
    const GLenum err = glf.GetError();
    gl_cmd_backend_draw();       /* the command code's state shadow as unknown */
    glf.Enable(GL_SCISSOR_TEST); /* the device's state (gl_defaults) */
    const size_t bytes = GL_RCP_OFF + (size_t)GL_RCP_PITCH * GL_RCP_H + 64u;
    if (!ran) {
        GL_LOG_DIRECT("read copy self-test (depth): not finished (%s): depth copies into a "
                      "read-back buffer keep the depth's draw and glReadPixels",
                      why);
    } else if (nBad || err != GL_NO_ERROR) {
        GL_LOG_DIRECT("read copy self-test (depth): a %ux%u D32F_S8 texture's %ux%u region at "
                      "(%u, %u) copied by a compute dispatch into a persistently mapped buffer "
                      "at byte %u, rows %u bytes apart: %u of %zu bytes differ, the first at "
                      "byte %u (read 0x%02x for 0x%02x)%s%s: depth copies into a read-back "
                      "buffer keep the depth's draw and glReadPixels",
                      GL_RCP_TW, GL_RCP_TH, GL_RCP_W, GL_RCP_H, GL_RCP_X, GL_RCP_Y, GL_RCP_OFF,
                      GL_RCP_PITCH, nBad, bytes, at, got, want,
                      err != GL_NO_ERROR ? "; a GL error after it" : "",
                      s_rc.depthFlip ? " (ICO_GL_FAKE_READ_COPY_BAD=depth: every word's lowest "
                                       "bit flipped)"
                                     : "");
    } else {
        s_rc.depthOn = true;
        GL_LOG_DIRECT("read copy self-test (depth): a %ux%u D32F_S8 texture's %ux%u region at "
                      "(%u, %u) copied by a compute dispatch into a persistently mapped buffer "
                      "at byte %u, rows %u bytes apart: the same as the floats written, the %zu "
                      "bytes around them untouched; depth copies into a read-back buffer by a "
                      "compute dispatch from now, no depth draw or glReadPixels for them",
                      GL_RCP_TW, GL_RCP_TH, GL_RCP_W, GL_RCP_H, GL_RCP_X, GL_RCP_Y, GL_RCP_OFF,
                      GL_RCP_PITCH, bytes - (size_t)GL_RCP_W * 4u * GL_RCP_H);
    }
    if (!s_rc.depthOn) {
        gl_rcp_depth_free();
    }
}

bool gl_es_read_copy_depth(GlTexture *t, RhiRect region, const GlBuffer *db, uint64_t dstOffset,
                           uint32_t rowPitch)
{
    s_rc.lastByDispatch = false;
    if (!s_rc.on || !s_rc.depthOn || !t || !gl_format(t->format)->depth || t->samples > 1u ||
        t->target != GL_TEXTURE_2D || db->memory != RHI_MEM_READBACK || db->shadow || !db->mapped ||
        dstOffset % 4u != 0u || rowPitch % 4u != 0u || region.w == 0u || region.h == 0u ||
        (s_rc.maxBlock > 0 && (GLint64)db->size > s_rc.maxBlock)) {
        return false;
    }
    gl_ds_mode_depth(t); /* the stencil mode a draw left (gl_cmd.c gl_ds_mode) */
    gl_rcp_dispatch(s_rc.depthPpo, s_rc.depthCs, s_rc.depthFlip, t->name, region, db->name,
                    db->size, (uint32_t)(dstOffset / 4u), rowPitch / 4u);
    s_rc.lastByDispatch = true;
    if (!s_rc.depthFirstSaid) {
        s_rc.depthFirstSaid = true;
        GL_LOG("read copy: the first depth copy into a read-back buffer by a compute dispatch: "
               "%ux%u from texture %s, %u bytes a row at byte %llu",
               region.w, region.h, t->debugName[0] ? t->debugName : "(no name)", rowPitch,
               (unsigned long long)dstOffset);
    }
    return true;
}
