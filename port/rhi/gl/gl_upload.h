/* gl_upload.h: where the texture uploads take their bytes from on OpenGL
 * and OpenGL ES, chosen by timing (gl_upload.c; docs/port/BACKENDS.md, "The
 * texture uploads' form").  The rules alone here, no GL call, so the tests
 * give them made-up times (port/rhi/test/rhi_gl_upload_test.c). */
#ifndef PORT_RHI_GL_GL_UPLOAD_H
#define PORT_RHI_GL_GL_UPLOAD_H

#include <stdbool.h>
#include <stdint.h>

/* A call that waited: far above one that only hands its bytes over (0.036
 * ms on the Adreno 640, under 0.1 ms on llvmpipe) and under every wait seen
 * through a virtual graphics device (6 to 68 ms).  In play one such call
 * starts the measuring (a driver's other work can hold one call up, so it
 * decides nothing by itself) */
#define GL_UP_WAITED_NS 5000000u
/* The least time of a small upload from the upload buffer from which the
 * driver is taken to wait at each call.  A picture makes tens of
 * them, so from here they cost whole refreshes; below it nothing changes */
#define GL_UP_START_NS 1000000u

/* OpenGL ES's trial in play: client memory where its mean is under half the
 * other's */
static inline bool gl_upload_half(uint64_t bufferNs, uint64_t clientNs)
{
    return clientNs * 2u < bufferNs;
}

/* desktop OpenGL: that, and the upload buffer's calls wait at all.  On the
 * least call of each form: a driver that waits at every call has no short
 * one, and a call held up by something else (a preemption) says nothing */
static inline bool gl_upload_start_client(uint64_t bufferNs, uint64_t clientNs)
{
    return bufferNs >= GL_UP_START_NS && gl_upload_half(bufferNs, clientNs);
}

/* Whether an upload may leave the unpack buffer at all.  plain: one call of
 * whole texels (no block format, a row pitch of whole texels), what the
 * trials time.  OpenGL ES moves those alone, whatever its trial chose;
 * desktop OpenGL's choice holds for the others too */
static inline bool gl_upload_may_move(bool es, bool plain)
{
    return !es || plain;
}

/* The start's test: rounds of one call a form, the first not counted (the
 * driver's first use of the objects), the ones after GL_UP_START_LEAST
 * counted begun only within GL_UP_START_BUDGET_NS */
#define GL_UP_START_ROUNDS 5u
#define GL_UP_START_LEAST 3u
#define GL_UP_START_BUDGET_NS 250000000u

static inline bool gl_upload_start_more(uint32_t roundsMade, uint64_t elapsedNs)
{
    return roundsMade < 1u + GL_UP_START_LEAST ||
           (roundsMade < GL_UP_START_ROUNDS && elapsedNs < GL_UP_START_BUDGET_NS);
}

/* each form's least counted call of the rounds made (ns[form][round]) */
static inline void gl_upload_start_least(uint64_t ns[2][GL_UP_START_ROUNDS], uint32_t rounds,
                                         uint64_t least[2])
{
    for (int k = 0; k < 2; k++) {
        least[k] = rounds > 1u ? ns[k][1] : 0u;
        for (uint32_t r = 2; r < rounds; r++) {
            least[k] = ns[k][r] < least[k] ? ns[k][r] : least[k];
        }
    }
}

/* Desktop OpenGL's trial in play.  Uploads of one size take turns between
 * the forms, so like is timed against like (a texture's base and its next
 * level alternate too); over when a size has GL_UP_PAIR_LEAST of each and
 * `uploads` were made.  The figures: the least call of each form, a mean over
 * the sizes that have them. */
#define GL_UP_SIZES 16u
#define GL_UP_PAIR_LEAST 3u

typedef struct GlUploadTrial {
    struct {
        uint64_t bytes, least[2];
        uint32_t n[2];
    } size[GL_UP_SIZES];

    uint32_t sizes, uploads;
} GlUploadTrial;

/* the form an upload of `bytes` takes now (0 the unpack buffer, 1 client
 * memory), -1: not in the trial (the table is full of other sizes) */
static inline int gl_upload_trial_next(GlUploadTrial *t, uint64_t bytes)
{
    uint32_t i = 0;
    while (i < t->sizes && t->size[i].bytes != bytes) {
        i++;
    }
    if (i == GL_UP_SIZES) {
        return -1;
    }
    if (i == t->sizes) {
        t->size[i].bytes = bytes;
        t->sizes++;
    }
    return t->size[i].n[1] < t->size[i].n[0] ? 1 : 0;
}

/* its time; true when the trial is over, the figures in ns */
static inline bool gl_upload_trial_add(GlUploadTrial *t, uint64_t bytes, int form, uint64_t took,
                                       uint32_t uploads, uint64_t ns[2])
{
    uint32_t pairs = 0;
    ns[0] = ns[1] = 0;
    t->uploads++;
    for (uint32_t i = 0; i < t->sizes; i++) {
        uint32_t *n = t->size[i].n;
        uint64_t *least = t->size[i].least;
        if (t->size[i].bytes == bytes) {
            least[form] = !n[form] || took < least[form] ? took : least[form];
            n[form]++;
        }
        if (n[0] >= GL_UP_PAIR_LEAST && n[1] >= GL_UP_PAIR_LEAST) {
            pairs++;
            ns[0] += least[0];
            ns[1] += least[1];
        }
    }
    if (!pairs || t->uploads < uploads) {
        return false;
    }
    ns[0] /= pairs;
    ns[1] /= pairs;
    return true;
}

#endif /* PORT_RHI_GL_GL_UPLOAD_H */
