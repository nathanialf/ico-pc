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
 * which finds a driver that waits at every call.  With buffer storage the
 * start's choice is the run's, the mapping made readable where it is client
 * memory (gl_upload_map_read).  Without it (gl_es_fall.c) the CPU may read
 * the upload buffers' copy in memory whatever was chosen, and the choice is
 * the watch's.
 *
 * OpenGL ES times nothing at the start: the upload buffer is kept at first,
 * the first uploads after the start-up checks are a trial, and the choice is
 * the watch's, where the buffers keep copies and where
 * they are mapped (the mapping is asked for writing alone, as it always was:
 * its bytes are read only in a trial and where a trial moved the uploads).
 * A device with one of gl_es_fall.c's other replacements keeps the upload
 * buffer for the run (up_readable).  Block formats and odd row pitches keep
 * it on every device; BGRA8 has a way of its own.
 *
 * The watch (gl_upload.h GlUploadWatch): every picture's uploads are timed
 * and the forms tried against each other when they cost something, all
 * through the run, so no verdict is the last.  What the renderer's start-up
 * checks upload (rhi_checks.h) is not judged: the driver compiles there and
 * its queue is full.  On a Chromebook (OpenGL ES) 64 uploads in the checks
 * said 14.1 against 17.0 ms and were the run's verdict; its title then paid
 * 28 ms a picture, and the next start's checks said 0.620 against 0.167.
 *
 * The lines (API: OpenGL or OpenGL ES):
 *   texture uploads on OpenGL: at the start, from the upload buffer M
 *   ms, from client memory N ms a call (...): ... kept
 *   texture uploads on OpenGL ES: the upload buffer kept at the start; ...
 *   texture uploads on API: a picture's uploads from F cost M ms a call at
 *   present P, WHY: the two forms are measured
 *   texture uploads on API: in play, from the upload buffer M ms, from
 *   client memory N ms a call (...; the samples ...): ... kept
 *   texture uploads on API: 214 in 11 of 412 pictures: ... (every 10 s,
 *   gl_upload_tally.h)
 * The tests' ICO_GL_FAKE_UPLOAD_TRIAL=<present> (the first trial from
 * there), ICO_GL_FAKE_UPLOAD_MS=<buffer>,<client> (desktop OpenGL: the
 * start's figures in place of the timed ones, its choice the run's) and
 * ICO_GL_FAKE_UPLOAD_QUEUE_MS=<ms> (the watch: made-up times, no
 * clock: an upload from the unpack buffer takes that long when something was
 * drawn since the last one did, 0 for a driver that never waits, and every
 * other one GL_UP_FAKE_QUICK_NS), with ICO_GL_FAKE_UPLOAD_SEND_MS=<ms> what
 * sending the bytes to the buffer first takes. */
#include "gl_upload.h"
#include "gl_upload_tally.h"
#include "gl_internal.h"
#include "rhi_checks.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* the start's test: uploads of SIDE x SIDE RGBA8 texels (a mip level's
 * bytes) out of a buffer of the renderer's first upload ring's size (a
 * driver that maps or reads back the whole buffer at each call is then
 * timed doing so); the rounds: gl_upload_start_more */
#define GL_UP_START_SIDE 32u
#define GL_UP_START_BUFFER (4u << 20)
/* a call that waits for nothing, of ICO_GL_FAKE_UPLOAD_QUEUE_MS */
#define GL_UP_FAKE_QUICK_NS 5000u

static struct {
    int chosen;    /* -1 the watch's, 0 the unpack buffer, 1 client memory for the run */
    uint64_t from; /* the trial's first present */
    bool trialSet;
    uint64_t trial;   /* the tests' first trial's first present */
    bool watch;       /* chosen stays -1 */
    uint32_t checked; /* rhi_checks_state at the last upload */
    GlUploadWatch w;
    uint32_t trials, changes; /* the watch's so far, for its lines */
    int was;                  /* the form kept at its last line's time */
    bool queueFake;           /* ICO_GL_FAKE_UPLOAD_QUEUE_MS */
    uint64_t queueNs;         /* its wait */
    uint64_t queueDraws;      /* the draws made when a call last waited for them */
    uint64_t sendNs;          /* ICO_GL_FAKE_UPLOAD_SEND_MS */
    uint64_t at, sent;        /* a timed upload's start: the clock, the bytes sent so far */
} s_up = {.chosen = -1};

static GlUploadTally s_tally;

static const char *up_api(void)
{
    return gl_profile_es() ? "OpenGL ES" : "OpenGL";
}

static bool up_copies(void)
{
    return (g_gl.esFall & GL_ES_FALL_BUFFER_COPIES) != 0;
}

/* OpenGL ES: the upload buffers' bytes may be taken as client memory: a copy
 * in memory (GL_ES_FALL_BUFFER_COPIES: the bytes the unpack buffer would be
 * sent) or the mapping */
static bool up_es_readable(void)
{
    return (g_gl.esFall & ~(unsigned)(GL_ES_FALL_BUFFER_TEX | GL_ES_FALL_RECORD_TEX |
                                      GL_ES_FALL_BUFFER_COPIES)) == 0;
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
    memset(&s_tally, 0, sizeof s_tally); /* another device's */
    s_up.chosen = -1;
    const char *v = getenv("ICO_GL_FAKE_UPLOAD_TRIAL");
    s_up.trialSet = v && v[0];
    s_up.trial = s_up.trialSet ? (uint64_t)strtoull(v, NULL, 10) : 0u;
    v = getenv("ICO_GL_FAKE_UPLOAD_QUEUE_MS");
    s_up.queueFake = v && v[0];
    s_up.queueNs = v && atoi(v) > 0 ? (uint64_t)atoi(v) * 1000000u : 0u;
    v = getenv("ICO_GL_FAKE_UPLOAD_SEND_MS");
    s_up.sendNs = v && atoi(v) > 0 ? (uint64_t)atoi(v) * 1000000u : 0u;
    s_up.checked = rhi_checks_state();
    s_up.w.trial = s_up.trialSet;
    if (gl_profile_es()) {
        s_up.watch = up_es_readable();
        s_up.chosen = s_up.watch ? -1 : 0;
        s_up.w.trial = s_up.w.first = true;
        GL_LOG("texture uploads on OpenGL ES: the upload buffer kept at the start; %s",
               !s_up.watch   ? "not measured (a replacement of the device's keeps it for the run)"
               : up_copies() ? "watched in play (the buffers' copies in memory are the other form)"
                             : "watched in play (the buffers' mapping is the other form)");
        return;
    }
    s_up.watch = up_copies();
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
    /* the buffer kept: nothing seen that counts */
    s_up.w.other = s_up.w.start = client ? least[0] : 0u;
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
    return gl_profile_es() ? up_es_readable() : sb->shadow || gl_upload_map_read();
}

static const char *up_form(int k)
{
    return k ? "client memory" : "the upload buffer";
}

/* whether the watch's nth trial or change of form has its lines: the first 32
 * of each and every 100th */
static bool up_said(uint32_t n)
{
    return n <= 32u || n % 100u == 0u;
}

static void up_opened(const uint64_t figures[2])
{
    const int k = s_up.w.kept;
    char why[160];
    if (s_up.w.why == GL_UPLOAD_OLD) {
        snprintf(why, sizeof why,
                 "%.0f ms of uploads since the last trial, whose figure for %s (%.3f ms) is old",
                 (double)s_up.w.spent / 1e6, up_form(!k), (double)figures[!k] / 1e6);
    } else if (s_up.w.why == GL_UPLOAD_DEAR) {
        snprintf(why, sizeof why,
                 "twice in a row over %.0f ms a picture and over twice what %s last cost (%.3f ms)",
                 (double)GL_UP_FLOOR_NS / 1e6, up_form(!k), (double)figures[!k] / 1e6);
    } else {
        snprintf(why, sizeof why, "twice in a row over %.0f ms a picture, %s not timed yet",
                 (double)GL_UP_FLOOR_NS / 1e6, up_form(!k));
    }
    GL_LOG("texture uploads on %s: a picture's uploads from %s cost %.3f ms a call at present "
           "%llu, %s: the two forms are measured",
           up_api(), up_form(k), (double)figures[k] / 1e6, (unsigned long long)g_gl.presents, why);
}

static void up_decided(const uint64_t figures[2])
{
    char samples[200] = "";
    size_t at = 0;
    for (uint32_t i = 0; i < GL_UP_SAMPLES && at < sizeof samples; i++) {
        const int n = snprintf(samples + at, sizeof samples - at, "%s%.3f/%.3f", i ? " " : "",
                               (double)s_up.w.call[0][i] / 1e6, (double)s_up.w.call[1][i] / 1e6);
        at += n > 0 ? (size_t)n : 0u;
    }
    GL_LOG("texture uploads on %s: in play, from the upload buffer %.3f ms, from client "
           "memory %.3f ms a call (the mean of %u samples, %u and %u calls, "
           "presents %llu to %llu, trial %u; the samples %s): %s kept",
           up_api(), (double)figures[0] / 1e6, (double)figures[1] / 1e6, GL_UP_SAMPLES,
           s_up.w.count[0], s_up.w.count[1], (unsigned long long)s_up.from,
           (unsigned long long)g_gl.presents, s_up.trials, samples, up_form(s_up.w.kept));
}

/* the watch's news in the log */
static void up_news(GlUploadNews news, const uint64_t figures[2])
{
    if (news == GL_UPLOAD_NOTHING) {
        return;
    }
    if (news == GL_UPLOAD_OPENED) {
        s_up.from = g_gl.presents;
        if (up_said(s_up.trials + 1u)) {
            up_opened(figures);
        }
        return;
    }
    s_up.trials++;
    const bool change = s_up.w.kept != s_up.was;
    s_up.was = s_up.w.kept;
    s_up.changes += change;
    if (up_said(s_up.trials) || (change && up_said(s_up.changes))) {
        up_decided(figures);
    }
}

/* whether the upload about to be made is a start-up check's: not judged, and
 * what was measured before the check is forgotten at the first one after it
 * (OpenGL ES's first trial is then due again) */
static bool up_in_checks(void)
{
    const uint32_t at = rhi_checks_state();
    if (at & 1u) {
        return true;
    }
    if (at != s_up.checked) {
        s_up.checked = at;
        s_up.from = g_gl.presents; /* of a trial in hand, or OpenGL ES's first */
        gl_upload_forget(&s_up.w);
        if (gl_profile_es()) {
            s_up.w.trial = s_up.w.first = true;
        }
    }
    return false;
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
    int k = s_up.w.kept;
    if (!s_up.watch || !plain || (s_up.trialSet && g_gl.presents < s_up.trial) || up_in_checks()) {
        return k ? GL_UPLOAD_CLIENT : GL_UPLOAD_BUFFER;
    }
    uint64_t figures[2] = {0, 0};
    up_news(gl_upload_next(&s_up.w, g_gl.frameIndex, bytes, &k, figures), figures);
    /* timed from here: the buffer's form has its bytes sent first where it
       keeps a copy (gl_es_fall_read), client memory does not */
    s_up.sent = g_gl.counts.uploadWriteBytes;
    s_up.at = gl_now_ns();
    return k ? GL_UPLOAD_TRIAL_CLIENT : GL_UPLOAD_TRIAL_BUFFER;
}

/* what an upload of the watch takes under ICO_GL_FAKE_UPLOAD_QUEUE_MS, and
 * ICO_GL_FAKE_UPLOAD_SEND_MS where bytes were sent to the buffer within it */
static uint64_t up_queue_fake(bool client)
{
    const uint64_t send = g_gl.counts.uploadWriteBytes != s_up.sent ? s_up.sendNs : 0u;
    if (client || s_up.queueDraws == g_gl.counts.draws) {
        return send + GL_UP_FAKE_QUICK_NS;
    }
    s_up.queueDraws = g_gl.counts.draws;
    return send + s_up.queueNs + GL_UP_FAKE_QUICK_NS;
}

void gl_upload_picture_end(void)
{
    char text[GL_UP_TALLY_TEXT];
    if (gl_upload_tally_picture(&s_tally, gl_now_ns(), s_up.watch ? s_up.w.kept : s_up.chosen == 1,
                                s_up.trials, s_up.changes, text, sizeof text) > 0) {
        GL_LOG("texture uploads on %s: %s", up_api(), text);
    }
}

void gl_upload_tally(int form, uint64_t ns, uint64_t bytes, const GlTexture *t)
{
    gl_upload_tally_add(&s_tally, &(GlUploadCall){.client = gl_upload_client(form),
                                                  .checks = (rhi_checks_state() & 1u) != 0,
                                                  .ns = ns,
                                                  .bytes = bytes,
                                                  .name = t->debugName,
                                                  .w = t->width,
                                                  .h = t->height});
}

void gl_upload_done(int form)
{
    if (form != GL_UPLOAD_TRIAL_BUFFER && form != GL_UPLOAD_TRIAL_CLIENT) {
        return;
    }
    const uint64_t ns = gl_now_ns() - s_up.at;
    const bool client = form == GL_UPLOAD_TRIAL_CLIENT;
    uint64_t figures[2] = {0, 0};
    up_news(gl_upload_took(&s_up.w, client, s_up.queueFake ? up_queue_fake(client) : ns, figures),
            figures);
}
