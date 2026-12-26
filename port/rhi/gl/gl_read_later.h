/* gl_read_later.h: a texture read by the compile thread's context
 * (rhi.h rhi_read_later; gl_compile.c posts the job).
 *
 * glReadPixels returns the bytes, so the thread that calls it waits for the
 * GPU, and over a virtual graphics device for the host's answer too, into a
 * pack buffer as well (issue 243: a paused game's picture for its save state,
 * 989 ms once, inside a present; why so long is not known).  The compile
 * thread has a context of the device's share group and nothing to do in
 * play, so the
 * read is made there: it waits for the fence of the commands that wrote the
 * texture, reads it through a framebuffer of its own and keeps the bytes;
 * the device's thread asks whether it is done and never waits. */
#ifndef PORT_RHI_GL_GL_READ_LATER_H
#define PORT_RHI_GL_GL_READ_LATER_H

#include "gl_internal.h"

/* the entry points it calls, a compile thread's own copies (glf is cleared
 * at rhi_shutdown) */
typedef struct GlReadFns {
    PFNGLCLIENTWAITSYNCPROC clientWaitSync;
    PFNGLDELETESYNCPROC deleteSync;
    PFNGLGENFRAMEBUFFERSPROC genFramebuffers;
    PFNGLDELETEFRAMEBUFFERSPROC deleteFramebuffers;
    PFNGLBINDFRAMEBUFFERPROC bindFramebuffer;
    PFNGLFRAMEBUFFERTEXTURE2DPROC framebufferTexture2D;
    PFNGLCHECKFRAMEBUFFERSTATUSPROC checkFramebufferStatus;
    PFNGLREADBUFFERPROC readBuffer;
    PFNGLPIXELSTOREIPROC pixelStorei;
    PFNGLREADPIXELSPROC readPixels;
    PFNGLGETERRORPROC getError;
} GlReadFns;

typedef struct GlReadJob {
    GLuint tex;
    GLsync fence; /* the commands that wrote it */
    uint32_t w, h;
    uint8_t *px; /* w * h * 4 bytes, R G B A; NULL not read */
} GlReadJob;

/* on the device's thread, glf loaded */
void gl_read_fns(GlReadFns *f);
/* on the compile thread, its context current; frees the fence */
void gl_read_run(const GlReadFns *f, GlReadJob *r);

#endif
