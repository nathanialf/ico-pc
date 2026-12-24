/* gl_upload.c: the form of the uploads into textures, measured on the device
 * (gl_upload.h; rhi_cmd_copy_buffer_to_texture, gl_cmd.c).
 *
 * Two forms give the same texels: the upload buffer bound as the pixel
 * unpack buffer, and its bytes handed over as client memory with no unpack
 * buffer bound (allowed in the core profile too, which forbids client
 * memory for vertices and indices only; glTexSubImage2D has read the bytes
 * when it returns, so the caller may write them again).
 *
 * Through a virtual graphics device (Mesa's virgl: ChromeOS's Linux) a call
 * from the unpack buffer waits for the work queued before it on the other
 * side: 6 to 14 ms a call on a two-core Chromebook, whose title drew 4.8
 * pictures a second for its 17 uploads a picture; on the project's replica 24
 * ms a picture at the title against 2.3 from client memory, and 460 against 60
 * ms at an area change of 85 textures.  With nothing queued the two are the
 * same there (0.005 and 0.004 ms), so only pictures of the game tell.
 *
 * Desktop OpenGL: gl_upload_start times both forms at the device's start,
 * which finds a driver that waits at every call.  Then, where the CPU may
 * read the upload buffers whatever was chosen (the copy in memory, where
 * there is no buffer storage: gl_es_fall.c), every picture's uploads are
 * watched and the forms tried against each other when they cost something
 * (gl_upload.h GlUploadWatch).  With buffer storage the start's choice is the
 * run's, the mapping made readable where it is client memory
 * (gl_upload_map_read).
 *
 * OpenGL ES (the Adreno 640's title: 17 uploads a picture of 172 KB took 81
 * ms on the render thread): one trial.  From the 120th present on, and at
 * once after an upload that waited (GL_UP_WAITED_NS) where the buffers keep
 * copies, GL_UP_TRIAL uploads that can take either form (no block format;
 * BGRA8 has its own) alternate between the two, each timed; client memory is
 * kept where its mean is under half the other's.  The lines:
 *   texture uploads on OpenGL: at the start, from the upload buffer M
 *   ms, from client memory N ms a call (...): ... kept
 *   texture uploads on OpenGL: a picture's uploads from F cost M ms a call at
 *   present P ...: the two forms are measured
 *   texture uploads on OpenGL: in play, from the upload buffer M ms, from
 *   client memory N ms a call (...): ... kept
 *   texture uploads on OpenGL ES: from the upload buffer M ms, from client
 *   memory N ms a call (K of each, from present P): ... kept
 * The tests' ICO_GL_FAKE_UPLOAD_TRIAL=<present> (the trial from there; OpenGL
 * ES's over 8 uploads), ICO_GL_FAKE_UPLOAD_MS=<buffer>,<client> (the start's
 * figures in place of the timed ones, its choice the run's) and
 * ICO_GL_FAKE_UPLOAD_QUEUE_MS=<ms> (desktop OpenGL's watch: made-up times, no
 * clock: an upload from the unpack buffer takes that long when something was
 * drawn since the last one did, 0 for a driver that never waits, and every
 * other one GL_UP_FAKE_QUICK_NS). */
#include "gl_upload.h"
#include "gl_upload_tally.h"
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
/* a call that waits for nothing, of ICO_GL_FAKE_UPLOAD_QUEUE_MS */
#define GL_UP_FAKE_QUICK_NS 5000u

static struct {
    uint32_t n[2];
    uint64_t ns[2];
    int chosen; /* -1 measuring or not yet, 0 the unpack buffer, 1 client memory */
    uint64_t from;
    bool started; /* the trial's first upload was made */
    bool waited;  /* an upload that waited: the trial at once */
    bool trialSet;
    uint64_t trial; /* the trial's first present */
    /* desktop OpenGL without buffer storage: watched (chosen stays -1; n, ns
       and waited are OpenGL ES's) */
    bool watch;
    GlUploadWatch w;
    uint32_t trials, changes; /* the watch's so far, for its lines */
    int was;                  /* the form kept at its last line's time */
    bool queueFake;           /* ICO_GL_FAKE_UPLOAD_QUEUE_MS */
    uint64_t queueNs;         /* its wait */
    uint64_t queueDraws;      /* the draws made when a call last waited for them */
} s_up = {.chosen = -1, .trial = GL_UP_TRIAL_FROM};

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
    v = getenv("ICO_GL_FAKE_UPLOAD_QUEUE_MS");
    s_up.queueFake = v && v[0];
    s_up.queueNs = v && atoi(v) > 0 ? (uint64_t)atoi(v) * 1000000u : 0u;
    if (gl_profile_es()) {
        return; /* the trial in play */
    }
    s_up.watch = up_copies();
    s_up.w.trial = s_up.trialSet;
    uint64_t least[2] = {0, 0};
    const bool faked = up_fake(least);
    const uint32_t n = faked ? 0u : up_time(least);
    if (!faked && !n) {
        GL_LOG("texture uploads on OpenGL: not timed at the start: the upload buffer kept");
        return;
    }
    const bool client = gl_upload_start_client(least[0], least[1]);
    if (faked && !s_up.trialSet && !s_up.queueFake) {
        s_up.watch = false;
    }
    s_up.chosen = s_up.watch ? -1 : client;
    s_up.w.kept = s_up.was = client;
    s_up.w.other = client ? least[0] : 0u; /* the buffer kept: nothing seen that counts */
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
           client       ? " (this driver waits at each upload from the buffer)"
           : s_up.watch ? "; watched in play"
                        : "");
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

/* OpenGL ES: the trial's uploads begin at this present */
static uint64_t up_first(void)
{
    return s_up.waited && !s_up.trialSet ? 0u : s_up.trial;
}

static const char *up_form(int k)
{
    return k ? "client memory" : "the upload buffer";
}

/* the watch's news in the log: a trial's two lines for the first 4 and every
 * 100th; a change of form always (32 of them, then every 100th), with the
 * trials before it */
static void up_news(GlUploadNews news, const uint64_t figures[2])
{
    if (news == GL_UPLOAD_NOTHING) {
        return;
    }
    const bool opened = news == GL_UPLOAD_OPENED;
    s_up.trials += opened || !s_up.trials;
    const bool change = !opened && s_up.w.kept != s_up.was;
    s_up.was = s_up.w.kept;
    s_up.changes += change;
    const bool said = change ? s_up.changes <= 32u || s_up.changes % 100u == 0u
                             : s_up.trials <= 4u || s_up.trials % 100u == 0u;
    if (opened) {
        s_up.from = g_gl.presents;
        if (said) {
            GL_LOG("texture uploads on OpenGL: a picture's uploads from %s cost %.3f ms a call at "
                   "present %llu, twice in a row over %.0f ms a picture: the two forms are "
                   "measured",
                   up_form(s_up.w.kept), (double)figures[s_up.w.kept] / 1e6,
                   (unsigned long long)g_gl.presents, (double)GL_UP_FLOOR_NS / 1e6);
        }
    } else if (said) {
        GL_LOG("texture uploads on OpenGL: in play, from the upload buffer %.3f ms, from client "
               "memory %.3f ms a call (the middle of %u samples, %u and %u calls, %u samples for a "
               "change, presents %llu to %llu, trial %u): %s kept",
               (double)figures[0] / 1e6, (double)figures[1] / 1e6, GL_UP_SAMPLES, s_up.w.count[0],
               s_up.w.count[1], s_up.w.votes, (unsigned long long)s_up.from,
               (unsigned long long)g_gl.presents, s_up.trials, up_form(s_up.w.kept));
    }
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
    if (s_up.watch) {
        int k = s_up.w.kept;
        if (plain && !(s_up.trialSet && g_gl.presents < s_up.trial)) {
            uint64_t figures[2] = {0, 0};
            up_news(gl_upload_next(&s_up.w, g_gl.frameIndex, bytes, &k, figures), figures);
            return k ? GL_UPLOAD_TRIAL_CLIENT : GL_UPLOAD_TRIAL_BUFFER;
        }
        return k ? GL_UPLOAD_CLIENT : GL_UPLOAD_BUFFER;
    }
    if (!plain || g_gl.presents < up_first()) {
        return GL_UPLOAD_BUFFER;
    }
    if (!s_up.started) {
        s_up.started = true;
        s_up.from = g_gl.presents;
    }
    return ((s_up.n[0] + s_up.n[1]) & 1u) ? GL_UPLOAD_TRIAL_CLIENT : GL_UPLOAD_TRIAL_BUFFER;
}

/* what an upload of the watch takes under ICO_GL_FAKE_UPLOAD_QUEUE_MS */
static uint64_t up_queue_fake(bool client)
{
    if (client || s_up.queueDraws == g_gl.counts.draws) {
        return GL_UP_FAKE_QUICK_NS;
    }
    s_up.queueDraws = g_gl.counts.draws;
    return s_up.queueNs + GL_UP_FAKE_QUICK_NS;
}

static GlUploadTally s_tally;

void gl_upload_picture_end(void)
{
    char text[400];
    if (!gl_profile_es() && /* OpenGL ES has gl_calls_picture's lines */
        gl_upload_tally_picture(&s_tally, gl_now_ns(), s_up.watch ? s_up.w.kept : s_up.chosen == 1,
                                text, sizeof text) > 0) {
        GL_LOG("texture uploads on OpenGL: %s", text);
    }
}

void gl_upload_done(int form, uint64_t ns, const GlFormat *fm)
{
    if (!gl_profile_es()) {
        gl_upload_tally_add(&s_tally, form == GL_UPLOAD_CLIENT || form == GL_UPLOAD_TRIAL_CLIENT,
                            ns);
    }
    if (form == GL_UPLOAD_CLIENT) {
        return;
    }
    if (form == GL_UPLOAD_BUFFER) {
        /* OpenGL ES, only where the buffers keep copies (no buffer storage, as
           on the devices whose calls waited): elsewhere it keeps its 120th
           present */
        if (!gl_profile_es() || s_up.waited || s_up.chosen >= 0 || ns < GL_UP_WAITED_NS ||
            fm->block || !up_copies()) {
            return;
        }
        s_up.waited = true;
        GL_LOG("texture uploads on OpenGL ES: one from the upload buffer took %.1f ms at present "
               "%llu (a call that waits, over %.0f ms), so the two forms are measured from here, "
               "not from the 120th present",
               (double)ns / 1e6, (unsigned long long)g_gl.presents, (double)GL_UP_WAITED_NS / 1e6);
        return;
    }
    const int k = form == GL_UPLOAD_TRIAL_CLIENT;
    if (s_up.watch) {
        uint64_t figures[2] = {0, 0};
        const uint64_t took = s_up.queueFake ? up_queue_fake(k == 1) : ns;
        up_news(gl_upload_took(&s_up.w, k, took, figures), figures);
        return;
    }
    s_up.n[k]++;
    s_up.ns[k] += ns;
    if (s_up.n[0] + s_up.n[1] < (s_up.trialSet ? 8u : GL_UP_TRIAL)) {
        return;
    }
    const uint64_t m0 = s_up.ns[0] / s_up.n[0], m1 = s_up.ns[1] / s_up.n[1];
    s_up.chosen = gl_upload_half(m0, m1) ? 1 : 0;
    GL_LOG("texture uploads on OpenGL ES: from the upload buffer %.3f ms, from client memory %.3f "
           "ms a call (%u of each, from present %llu): %s kept",
           (double)m0 / 1e6, (double)m1 / 1e6, s_up.n[0], (unsigned long long)s_up.from,
           s_up.chosen ? "client memory (under half the other)" : "the upload buffer");
}
