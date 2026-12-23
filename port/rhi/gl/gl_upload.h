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
/* The start's test: the mean of a small upload from the upload buffer from
 * which the driver is taken to wait at each call.  A picture makes tens of
 * them, so from here they cost whole refreshes; below it nothing changes */
#define GL_UP_START_NS 1000000u

/* the trial in play: client memory where its mean is under half the other's */
static inline bool gl_upload_half(uint64_t bufferNs, uint64_t clientNs)
{
    return clientNs * 2u < bufferNs;
}

/* the start's test: that, and the upload buffer's calls wait at all */
static inline bool gl_upload_start_client(uint64_t bufferNs, uint64_t clientNs)
{
    return bufferNs >= GL_UP_START_NS && gl_upload_half(bufferNs, clientNs);
}

#endif /* PORT_RHI_GL_GL_UPLOAD_H */
