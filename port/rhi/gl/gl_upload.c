/* gl_upload.c: the form of the uploads into textures, measured on the device
 * (gl_upload.h; rhi_cmd_copy_buffer_to_texture, gl_cmd.c).
 *
 * Two forms give the same texels: the upload buffer bound as the pixel
 * unpack buffer, and its bytes handed over as client memory with no unpack
 * buffer bound (allowed in the core profile too, which forbids client
 * memory for vertices and indices only; glTexSubImage2D has read the bytes
 * when it returns, so the caller may write them again).
 *
 * Through a virtual graphics device (Mesa's virgl: ChromeOS's Linux) each
 * call from the unpack buffer is an exchange with the other side whatever
 * its size: 12 to 68 ms on the project's replica before any was measured,
 * 8.8 against 0.6 ms in the measuring, and 6 to 14 ms on a two-core
 * Chromebook, whose title drew 4.8 pictures a second for its 17 uploads a
 * picture.
 *
 * Desktop OpenGL: gl_upload_start times both forms at the device's start,
 * and client memory is kept from the first upload where the buffer's calls
 * wait (gl_upload_start_client).  Elsewhere nothing changes.  Client memory
 * needs an upload buffer the CPU may read: the copy in memory where there is
 * no buffer storage (gl_es_fall.c), else the mapping, made readable too
 * where the start chose client memory (gl_upload_map_read).
 *
 * OpenGL ES (the Adreno 640's title: 17 uploads a picture of 172 KB took 81
 * ms on the render thread), and desktop OpenGL without buffer storage where
 * the start saw no wait: a trial in play.  From the 120th present on
 * OpenGL ES, and at once after an upload that waited (GL_UP_WAITED_NS) where
 * the buffers keep copies, GL_UP_TRIAL uploads that can take either form (no
 * block format; OpenGL ES's BGRA8 has its own) alternate between the two,
 * each timed.  OpenGL ES keeps client memory where its mean is under half
 * the other's; desktop OpenGL times uploads of one size against each other
 * and decides by the start's rule (gl_upload_trial_add).  The lines:
 *   texture uploads on OpenGL: at the start, from the upload buffer M
 *   ms, from client memory N ms a call (...): ... kept
 *   texture uploads on OpenGL ES: from the upload buffer M ms, from client
 *   memory N ms a call (K of each, from present P): ... kept
 *   texture uploads on OpenGL: in play, from the upload buffer M ms, ...
 * The tests' ICO_GL_FAKE_UPLOAD_TRIAL=<present> (the trial from there, over
 * 8 uploads) and ICO_GL_FAKE_UPLOAD_MS=<buffer>,<client> (the start's
 * figures in place of the timed ones). */
#include "gl_upload.h"
#include "gl_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GL_UP_TRIAL 64u
#define GL_UP_TRIAL_FROM 120u
/* the start's test: uploads of SIDE x SIDE RGBA8 texels (a mip level's
 * bytes) out of a buffer of the renderer's first upload ring's size (a
 * driver that maps or reads back the whole buffer at each call is then
 * timed doing so); the rounds: gl_upload_start_more */
#define GL_UP_START_SIDE 32u
#define GL_UP_START_BUFFER (4u << 20)

static struct {
    uint32_t n[2];
    uint64_t ns[2];
    int chosen; /* -1 measuring or not yet, 0 the unpack buffer, 1 client memory */
    uint64_t from;
    bool started; /* the trial's first upload was made */
    bool waited;  /* an upload that waited: the trial at once */
    bool trialSet;
    uint64_t trial;     /* the trial's first present */
    GlUploadTrial desk; /* desktop OpenGL's trial (n, ns: OpenGL ES's) */
} s_up = {.chosen = -1, .trial = GL_UP_TRIAL_FROM};

static const char *up_api(void)
{
    return gl_profile_es() ? "OpenGL ES" : "OpenGL";
}

static bool up_copies(void)
{
    return (g_gl.esFall & GL_ES_FALL_BUFFER_COPIES) != 0;
}

/* the start's figures the tests give, ms */
static bool up_fake(uint64_t ns[2])
{
    const char *v = getenv("ICO_GL_FAKE_UPLOAD_MS");
    double b = 0.0, c = 0.0;
    if (!v || sscanf(v, "%lf,%lf", &b, &c) != 2 || b < 0.0 || c < 0.0) {
        return false;
    }
    ns[0] = (uint64_t)(b * 1e6);
    ns[1] = (uint64_t)(c * 1e6);
    return true;
}

/* both forms timed: each one's least call; the counted rounds, 0 when
 * nothing was */
static uint32_t up_time(uint64_t least[2])
{
    const GLsizei side = (GLsizei)GL_UP_START_SIDE;
    const size_t bytes = (size_t)GL_UP_START_SIDE * GL_UP_START_SIDE * 4u;
    uint8_t *px = malloc(bytes);
    GLuint tex = 0, buf = 0;
    uint64_t ns[2][GL_UP_START_ROUNDS] = {{0}};
    uint32_t r = 0;
    if (!px) {
        return 0;
    }
    glf.GenTextures(1, &tex);
    glf.ActiveTexture(GL_TEXTURE0); /* the scratch unit */
    glf.BindTexture(GL_TEXTURE_2D, tex);
    glf.TexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, side, side);
    glf.GenBuffers(1, &buf);
    glf.BindBuffer(GL_PIXEL_UNPACK_BUFFER, buf);
    glf.BufferData(GL_PIXEL_UNPACK_BUFFER, (GLsizeiptr)GL_UP_START_BUFFER, NULL, GL_DYNAMIC_DRAW);
    const uint64_t t0 = gl_now_ns();
    for (; gl_upload_start_more(r, gl_now_ns() - t0); r++) {
        /* bytes the driver has not seen, sent as the renderer's are */
        const GLintptr at = (GLintptr)(r * bytes);
        memset(px, (int)(r * 37u + 1u), bytes);
        glf.BindBuffer(GL_PIXEL_UNPACK_BUFFER, buf);
        glf.BufferSubData(GL_PIXEL_UNPACK_BUFFER, at, (GLsizeiptr)bytes, px);
        const uint64_t a = gl_now_ns();
        glf.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, side, side, GL_RGBA, GL_UNSIGNED_BYTE,
                          (const void *)at);
        const uint64_t b = gl_now_ns();
        glf.BindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
        const uint64_t c = gl_now_ns();
        glf.TexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, side, side, GL_RGBA, GL_UNSIGNED_BYTE, px);
        const uint64_t d = gl_now_ns();
        ns[0][r] = b - a;
        ns[1][r] = d - c;
    }
    glf.BindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    glf.BindTexture(GL_TEXTURE_2D, 0);
    glf.DeleteBuffers(1, &buf);
    glf.DeleteTextures(1, &tex);
    free(px);
    if (!gl_check("the texture uploads' test")) {
        return 0;
    }
    gl_upload_start_least(ns, r, least);
    return r - 1u;
}

void gl_upload_start(void)
{
    memset(&s_up, 0, sizeof s_up);
    s_up.chosen = -1;
    const char *v = getenv("ICO_GL_FAKE_UPLOAD_TRIAL");
    s_up.trialSet = v && v[0];
    s_up.trial = s_up.trialSet ? (uint64_t)strtoull(v, NULL, 10) : GL_UP_TRIAL_FROM;
    if (gl_profile_es()) {
        return; /* the trial in play */
    }
    uint64_t least[2] = {0, 0};
    const bool faked = up_fake(least);
    const uint32_t n = faked ? 0u : up_time(least);
    if (!faked && !n) {
        GL_LOG("texture uploads on OpenGL: not timed at the start: the upload buffer kept");
        return;
    }
    const bool client = gl_upload_start_client(least[0], least[1]);
    s_up.chosen = client ? 1 : up_copies() ? -1 : 0;
    char how[96];
    if (faked) {
        snprintf(how, sizeof how, "ICO_GL_FAKE_UPLOAD_MS");
    } else {
        snprintf(how, sizeof how, "the least of %u of each, %ux%u texels", n, GL_UP_START_SIDE,
                 GL_UP_START_SIDE);
    }
    GL_LOG("texture uploads on OpenGL: at the start, from the upload buffer %.3f ms, from client "
           "memory %.3f ms a call (%s): %s kept%s",
           (double)least[0] / 1e6, (double)least[1] / 1e6, how,
           client ? "client memory" : "the upload buffer",
           client ? " (this driver waits at each upload from the buffer)" : "");
}

bool gl_upload_map_read(void)
{
    return s_up.chosen == 1 && !gl_profile_es();
}

/* the bytes of an upload buffer may be read by the CPU */
static bool up_readable(const GlBuffer *sb)
{
    if (!sb->mapped || sb->memory != RHI_MEM_UPLOAD) {
        return false;
    }
    if (!gl_profile_es()) {
        return sb->shadow || gl_upload_map_read();
    }
    /* GL_ES_FALL_BUFFER_COPIES: the mapped bytes are the buffer's copy in
       memory, the bytes the unpack buffer would be sent */
    return (g_gl.esFall & ~(unsigned)(GL_ES_FALL_BUFFER_TEX | GL_ES_FALL_RECORD_TEX |
                                      GL_ES_FALL_BUFFER_COPIES)) == 0;
}

/* the trial's uploads begin at this present (UINT64_MAX: not by themselves) */
static uint64_t up_first(void)
{
    if (s_up.trialSet) {
        return s_up.trial;
    }
    return s_up.waited ? 0u : gl_profile_es() ? s_up.trial : UINT64_MAX;
}

int gl_upload_form(const GlBuffer *sb, const GlFormat *fm, uint32_t rowPitch, uint64_t bytes)
{
    const bool plain = !fm->block && rowPitch % fm->texelBytes == 0;
    if (s_up.chosen == 0 || !up_readable(sb) || !gl_upload_may_move(gl_profile_es(), plain)) {
        return GL_UPLOAD_BUFFER;
    }
    if (s_up.chosen == 1) {
        return GL_UPLOAD_CLIENT;
    }
    if (!plain || g_gl.presents < up_first()) {
        return GL_UPLOAD_BUFFER;
    }
    int k = (int)((s_up.n[0] + s_up.n[1]) & 1u);
    if (!gl_profile_es() && (k = gl_upload_trial_next(&s_up.desk, bytes)) < 0) {
        return GL_UPLOAD_BUFFER;
    }
    if (!s_up.started) {
        s_up.started = true;
        s_up.from = g_gl.presents;
    }
    return k ? GL_UPLOAD_TRIAL_CLIENT : GL_UPLOAD_TRIAL_BUFFER;
}

void gl_upload_done(int form, uint64_t ns, const GlFormat *fm, uint64_t bytes)
{
    if (form == GL_UPLOAD_CLIENT) {
        return;
    }
    if (form == GL_UPLOAD_BUFFER) {
        /* only where the buffers keep copies (no buffer storage, as on the
           devices whose calls waited): elsewhere OpenGL ES keeps its 120th
           present and desktop OpenGL the start's choice */
        if (s_up.waited || s_up.chosen >= 0 || ns < GL_UP_WAITED_NS || fm->block || !up_copies()) {
            return;
        }
        s_up.waited = true;
        GL_LOG("texture uploads on %s: one from the upload buffer took %.1f ms at present %llu (a "
               "call that waits, over %.0f ms), so the two forms are measured from here%s",
               up_api(), (double)ns / 1e6, (unsigned long long)g_gl.presents,
               (double)GL_UP_WAITED_NS / 1e6,
               gl_profile_es() ? ", not from the 120th present" : " in play");
        return;
    }
    const int k = form == GL_UPLOAD_TRIAL_CLIENT;
    s_up.n[k]++;
    s_up.ns[k] += ns;
    const uint32_t want = s_up.trialSet ? 8u : GL_UP_TRIAL;
    uint64_t m[2];
    if (!gl_profile_es()) {
        if (!gl_upload_trial_add(&s_up.desk, bytes, k, ns, want, m)) {
            return;
        }
        s_up.chosen = gl_upload_start_client(m[0], m[1]) ? 1 : 0;
        GL_LOG("texture uploads on OpenGL: in play, from the upload buffer %.3f ms, from client "
               "memory %.3f ms a call (the least of each size; %u and %u calls of %u sizes, from "
               "present %llu): %s kept",
               (double)m[0] / 1e6, (double)m[1] / 1e6, s_up.n[0], s_up.n[1], s_up.desk.sizes,
               (unsigned long long)s_up.from, s_up.chosen ? "client memory" : "the upload buffer");
        return;
    }
    if (s_up.n[0] + s_up.n[1] < want) {
        return;
    }
    m[0] = s_up.ns[0] / s_up.n[0];
    m[1] = s_up.ns[1] / s_up.n[1];
    s_up.chosen = gl_upload_half(m[0], m[1]) ? 1 : 0;
    GL_LOG("texture uploads on OpenGL ES: from the upload buffer %.3f ms, from client memory %.3f "
           "ms a call (%u of each, from present %llu): %s kept",
           (double)m[0] / 1e6, (double)m[1] / 1e6, s_up.n[0], (unsigned long long)s_up.from,
           s_up.chosen ? "client memory (under half the other)" : "the upload buffer");
}
