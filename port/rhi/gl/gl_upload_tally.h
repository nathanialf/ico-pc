/* gl_upload_tally.h: what the texture uploads cost on desktop OpenGL by the
 * form they took, every 10 s with an upload in them (gl_upload.c;
 * docs/port/BACKENDS.md, "The texture uploads' form"):
 *
 *   texture uploads on OpenGL: 214 in 11 of 412 pictures: from the upload
 *   buffer 34 calls, 310.2 ms, longest 21.0; from client memory 180 calls,
 *   25.4 ms, longest 1.1; the dearest picture 88.0 ms; client memory kept
 *
 * The arithmetic alone, no GL call, tested on made-up times
 * (port/rhi/test/rhi_gl_upload_test.c). */
#ifndef PORT_RHI_GL_GL_UPLOAD_TALLY_H
#define PORT_RHI_GL_GL_UPLOAD_TALLY_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define GL_UP_TALLY_NS 10000000000ull

typedef struct GlUploadTally {
    uint64_t since;
    uint32_t n[2], pictures, with; /* [0] the unpack buffer, [1] client memory */
    uint64_t ns[2], longest[2], picture, dearest;
} GlUploadTally;

static inline void gl_upload_tally_add(GlUploadTally *t, int client, uint64_t ns)
{
    t->n[client]++;
    t->ns[client] += ns;
    t->longest[client] = ns > t->longest[client] ? ns : t->longest[client];
    t->picture += ns;
}

/* a picture is over; the line at the period's end when an upload was in it.
 * Returns its length, 0 for none */
static inline int gl_upload_tally_picture(GlUploadTally *t, uint64_t now, int kept, char *buf,
                                          size_t size)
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
        n = snprintf(buf, size,
                     "%u in %u of %u pictures: from the upload buffer %u calls, %.1f ms, longest "
                     "%.1f; from client memory %u calls, %.1f ms, longest %.1f; the dearest "
                     "picture %.1f ms; %s kept",
                     t->n[0] + t->n[1], t->with, t->pictures, t->n[0], (double)t->ns[0] / 1e6,
                     (double)t->longest[0] / 1e6, t->n[1], (double)t->ns[1] / 1e6,
                     (double)t->longest[1] / 1e6, (double)t->dearest / 1e6,
                     kept ? "client memory" : "the upload buffer");
    }
    memset(t, 0, sizeof *t);
    t->since = now;
    return n;
}

#endif /* PORT_RHI_GL_GL_UPLOAD_TALLY_H */
