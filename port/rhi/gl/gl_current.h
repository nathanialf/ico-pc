/* gl_current.h: how a compile thread's context goes current (gl_compile.c
 * gl_compile_main), apart from GL and SDL so a unit test drives it with a
 * fake of SDL's make-current (rhi_gl_current_test).
 *
 * A context may go current without a surface only when it is an EGL
 * context and both EGL and its client API allow that for it: EGL 1.5 or
 * EGL_KHR_surfaceless_context on the display, and OpenGL 3.0 or later or,
 * on OpenGL ES, GL_OES_surfaceless_context.  GLX, WGL and macOS's OpenGL
 * have no such form.  The port decides it from the context's own kind
 * (GlCtxKind, read on the window's thread with the device's context
 * current: gl_compile.c gl_ctx_kind_read), never from whether SDL refuses
 * the call: SDL 3.4's SDL_GL_MakeCurrent refuses a NULL window while its
 * video device's gl_allow_no_surface is false, SDL_EGL_CreateContext sets
 * that true and nothing sets it back, so after one EGL context in the
 * process (an OpenGL ES try of Automatic's search, a switch through OpenGL
 * ES) the call for a GLX context reached X11_GL_MakeCurrent, which reads
 * the NULL window (SIGSEGV reading address 0x188, v0.12.7's release
 * candidates on a system whose Vulkan and OpenGL are both software
 * renderers: at Options > Graphics > OpenGL > Apply, and at every start
 * without a Vulkan driver). */
#ifndef PORT_RHI_GL_GL_CURRENT_H
#define PORT_RHI_GL_GL_CURRENT_H

#include <stdbool.h>
#include <stddef.h>

/* what is proven of one context (and of those SDL makes in its share
   group through the same driver) */
typedef struct GlCtxKind {
    bool egl;             /* EGL's: eglGetCurrentContext answered this context */
    bool eglNoSurface;    /* its display: EGL 1.5, or EGL_KHR_surfaceless_context */
    bool clientNoSurface; /* OpenGL 3.0 or later; OpenGL ES: GL_OES_surfaceless_context */
} GlCtxKind;

/* SDL_GL_MakeCurrent and the check that a context answers on the thread */
typedef struct GlCurrentOps {
    void *user;
    bool (*makeCurrent)(void *user, void *window, void *context);
    bool (*answers)(void *user);
} GlCurrentOps;

/* true when the context may be asked to go current without a surface */
bool gl_current_no_surface_allowed(const GlCtxKind *kind);

/* The context current on the calling thread: without a surface where the
   kind allows it and the context then answers, else on window.  False when
   neither holds; *noSurface says which */
bool gl_current_take(const GlCtxKind *kind, const GlCurrentOps *ops, void *window, void *context,
                     bool *noSurface);

/* "1.5" or later in EGL_VERSION's "<major>.<minor> ..." */
bool gl_current_egl_15(const char *version);

/* name as a whole word in a space separated list (EGL_EXTENSIONS) */
bool gl_current_listed(const char *list, const char *name);

/* the kind in the compile thread's line: why with or without a surface */
const char *gl_current_kind_words(const GlCtxKind *kind);

#endif
