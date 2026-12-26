/* gl_upload_tally.h: what the texture uploads cost on OpenGL and OpenGL ES,
 * by the form they took and by texture, every 10 s with an upload in them
 * (gl_upload.c; docs/port/BACKENDS.md, "The texture uploads' form"):
 *
 *   texture uploads on OpenGL ES: 214 in 11 of 412 pictures: from the upload
 *   buffer 34 calls, 2176 KB, 310.2 ms, longest 21.0; from client memory 180
 *   calls, 11520 KB, 25.4 ms, longest 1.1; the dearest picture 88.0 ms; 12
 *   of the calls and 96.0 ms in the start-up checks, not judged; the dearest
 *   textures: st19a_sea 128x128 11 calls, 704 KB, 120.3 ms, ...; client
 *   memory kept, 2 trials and 1 change so far
 *
 * The arithmetic alone, no GL call, tested on made-up times
 * (port/rhi/test/rhi_gl_upload_test.c). */
#ifndef PORT_RHI_GL_GL_UPLOAD_TALLY_H
#define PORT_RHI_GL_GL_UPLOAD_TALLY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define GL_UP_TALLY_NS 10000000000ull
/* the textures of a period told apart (an area change brings 60 to 120), the
 * ones after them counted together; the ones named */
#define GL_UP_TALLY_TEXTURES 160u
#define GL_UP_TALLY_NAMED 4u
#define GL_UP_TALLY_TEXT 900u

/* an upload */
typedef struct GlUploadCall {
    bool client, checks; /* its form; made in a start-up check */
    uint64_t ns, bytes;
    const char *name; /* its texture's */
    uint32_t w, h;
} GlUploadCall;

typedef struct GlUploadTally {
    uint64_t since;
    uint32_t n[2], pictures, with, checks; /* [0] the unpack buffer, [1] client memory */
    uint64_t ns[2], bytes[2], longest[2], picture, dearest, checksNs;
    uint32_t textures;

    struct {
        char name[32];
        uint32_t w, h, n;
        uint64_t ns, bytes;
    } tex[GL_UP_TALLY_TEXTURES + 1u];
} GlUploadTally;

static inline void gl_upload_tally_add(GlUploadTally *t, const GlUploadCall *c)
{
    const int k = c->client;
    t->n[k]++;
    t->ns[k] += c->ns;
    t->bytes[k] += c->bytes;
    t->longest[k] = c->ns > t->longest[k] ? c->ns : t->longest[k];
    t->picture += c->ns;
    t->checks += c->checks;
    t->checksNs += c->checks ? c->ns : 0u;
    uint32_t i = 0;
    while (i < t->textures && (t->tex[i].w != c->w || t->tex[i].h != c->h ||
                               strncmp(t->tex[i].name, c->name, sizeof t->tex[i].name - 1u) != 0)) {
        i++;
    }
    if (i == t->textures && i < GL_UP_TALLY_TEXTURES) {
        snprintf(t->tex[i].name, sizeof t->tex[i].name, "%s", c->name);
        t->tex[i].w = c->w;
        t->tex[i].h = c->h;
        t->textures++;
    }
    t->tex[i].n++; /* past the table: its last row, never named */
    t->tex[i].ns += c->ns;
    t->tex[i].bytes += c->bytes;
}

/* the dearest textures' part of the line, at buf */
static inline void gl_upload_tally_textures(const GlUploadTally *t, char *buf, size_t size)
{
    uint32_t said[GL_UP_TALLY_NAMED], n = 0;
    size_t at = 0;
    buf[0] = '\0';
    for (; n < GL_UP_TALLY_NAMED && n < t->textures; n++) {
        uint32_t best = UINT32_MAX;
        for (uint32_t i = 0; i < t->textures; i++) {
            bool told = false;
            for (uint32_t j = 0; j < n; j++) {
                told = told || said[j] == i;
            }
            if (!told && (best == UINT32_MAX || t->tex[i].ns > t->tex[best].ns)) {
                best = i;
            }
        }
        said[n] = best;
        const int w =
            snprintf(buf + at, size - at, "%s%s %ux%u %u calls, %.0f KB, %.1f ms", n ? "; " : "",
                     t->tex[best].name, t->tex[best].w, t->tex[best].h, t->tex[best].n,
                     (double)t->tex[best].bytes / 1024.0, (double)t->tex[best].ns / 1e6);
        if (w < 0 || (size_t)w >= size - at) {
            buf[at] = '\0';
            return;
        }
        at += (size_t)w;
    }
}

/* a picture is over; the line at the period's end when an upload was in it.
 * Returns its length, 0 for none */
static inline int gl_upload_tally_picture(GlUploadTally *t, uint64_t now, int kept, uint32_t trials,
                                          uint32_t changes, char *buf, size_t size)
{
    int n = 0;
    t->pictures++;
    t->with += t->picture != 0u;
    t->dearest = t->picture > t->dearest ? t->picture : t->dearest;
    t->picture = 0;
    if (!t->since) {
        t->since = now;
    }
    if (now - t->since < GL_UP_TALLY_NS) {
        return 0;
    }
    if (t->n[0] + t->n[1]) {
        char textures[400], checks[96] = "";
        gl_upload_tally_textures(t, textures, sizeof textures);
        if (t->checks) {
            snprintf(checks, sizeof checks,
                     "%u of the calls and %.1f ms in the start-up checks, not judged; ", t->checks,
                     (double)t->checksNs / 1e6);
        }
        n = snprintf(buf, size,
                     "%u in %u of %u pictures: from the upload buffer %u calls, %.0f KB, %.1f ms, "
                     "longest %.1f; from client memory %u calls, %.0f KB, %.1f ms, longest %.1f; "
                     "the dearest picture %.1f ms; %sthe dearest textures: %s; %s kept, %u trials "
                     "and %u changes so far",
                     t->n[0] + t->n[1], t->with, t->pictures, t->n[0], (double)t->bytes[0] / 1024.0,
                     (double)t->ns[0] / 1e6, (double)t->longest[0] / 1e6, t->n[1],
                     (double)t->bytes[1] / 1024.0, (double)t->ns[1] / 1e6,
                     (double)t->longest[1] / 1e6, (double)t->dearest / 1e6, checks, textures,
                     kept ? "client memory" : "the upload buffer", trials, changes);
    }
    memset(t, 0, sizeof *t);
    t->since = now;
    return n;
}

#endif /* PORT_RHI_GL_GL_UPLOAD_TALLY_H */
