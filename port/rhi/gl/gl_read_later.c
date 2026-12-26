/* gl_read_later.c: a texture read by the compile thread's context
 * (gl_read_later.h). */
#include "gl_read_later.h"

#include <stdlib.h>

/* the fence is asked for in waits of a second, this many */
#define GL_READ_WAITS 30

void gl_read_fns(GlReadFns *f)
{
    f->clientWaitSync = glf.ClientWaitSync;
    f->deleteSync = glf.DeleteSync;
    f->genFramebuffers = glf.GenFramebuffers;
    f->deleteFramebuffers = glf.DeleteFramebuffers;
    f->bindFramebuffer = glf.BindFramebuffer;
    f->framebufferTexture2D = glf.FramebufferTexture2D;
    f->checkFramebufferStatus = glf.CheckFramebufferStatus;
    f->readBuffer = glf.ReadBuffer;
    f->pixelStorei = glf.PixelStorei;
    f->readPixels = glf.ReadPixels;
    f->getError = glf.GetError;
}

void gl_read_run(const GlReadFns *f, GlReadJob *r)
{
    GLenum st = GL_TIMEOUT_EXPIRED;
    GLuint fbo = 0;

    r->px = NULL;
    for (int i = 0; i < GL_READ_WAITS && st == GL_TIMEOUT_EXPIRED; i++) {
        st = f->clientWaitSync(r->fence, 0, 1000000000ull);
    }
    f->deleteSync(r->fence);
    r->fence = NULL;
    if (st != GL_ALREADY_SIGNALED && st != GL_CONDITION_SATISFIED) {
        return;
    }
    while (f->getError() != GL_NO_ERROR) {
        /* a compile's, not the read's */
    }
    f->genFramebuffers(1, &fbo);
    f->bindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
    f->framebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, r->tex, 0);
    f->readBuffer(GL_COLOR_ATTACHMENT0);
    if (f->checkFramebufferStatus(GL_READ_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) {
        uint8_t *px = malloc((size_t)r->w * r->h * 4u);
        if (px) {
            f->pixelStorei(GL_PACK_ALIGNMENT, 1);
            f->readPixels(0, 0, (GLsizei)r->w, (GLsizei)r->h, GL_RGBA, GL_UNSIGNED_BYTE, px);
            if (f->getError() == GL_NO_ERROR) {
                r->px = px;
            } else {
                free(px);
            }
        }
    }
    f->bindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    f->deleteFramebuffers(1, &fbo);
}
