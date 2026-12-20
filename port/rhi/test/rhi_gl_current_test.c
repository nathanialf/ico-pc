/* rhi_gl_current_test: how a compile thread's context goes current
 * (gl/gl_current.c), on a fake of SDL 3.4's SDL_GL_MakeCurrent.
 *
 * The fake keeps what SDL keeps: one flag for the whole video device
 * (gl_allow_no_surface) that making an EGL context sets and nothing
 * clears, and a make-current that passes a NULL window on to the driver
 * once the flag is set.  Its GLX driver reads the window (SDL's
 * X11_GL_MakeCurrent: window->internal->xwindow): a NULL one there is the
 * crash of v0.12.7's release candidates, counted here as a fault. */
#include "gl/gl_current.h"
#include <stdio.h>
#include <string.h>

typedef struct FakeCtx {
    bool egl;       /* made through EGL (else GLX) */
    bool noSurface; /* the driver takes it without a surface */
} FakeCtx;

typedef struct FakeSdl {
    bool allowNoSurface; /* SDL's gl_allow_no_surface: sticky */
    const FakeCtx *current;
    const void *currentWindow;
    int faults;    /* GLX's make-current given a NULL window */
    int nullCalls; /* make-current asked with a NULL window */
    int calls;
} FakeSdl;

static int s_failed;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "rhi_gl_current_test: FAILED: " __VA_ARGS__);                          \
            fprintf(stderr, " (%s:%d)\n", __FILE__, __LINE__);                                     \
            s_failed++;                                                                            \
        }                                                                                          \
    } while (0)

/* SDL_EGL_CreateContext: the flag set where EGL and the client allow it */
static void fakeCreate(FakeSdl *sdl, const FakeCtx *c)
{
    if (c->egl && c->noSurface) {
        sdl->allowNoSurface = true;
    }
}

static bool fakeMakeCurrent(void *user, void *window, void *context)
{
    FakeSdl *sdl = user;
    const FakeCtx *c = context;
    sdl->calls++;
    if (window == NULL) {
        sdl->nullCalls++;
        if (!sdl->allowNoSurface) {
            return false; /* "Use of OpenGL without a window is not supported" */
        }
        if (!c->egl) {
            sdl->faults++; /* X11_GL_MakeCurrent reads the NULL window */
            return false;
        }
        if (!c->noSurface) {
            sdl->current = NULL; /* released, and SDL still says true */
            sdl->currentWindow = NULL;
            return true;
        }
    }
    sdl->current = c;
    sdl->currentWindow = window;
    return true;
}

static bool fakeAnswers(void *user)
{
    const FakeSdl *sdl = user;
    return sdl->current != NULL;
}

static GlCurrentOps opsOf(FakeSdl *sdl)
{
    GlCurrentOps ops;
    ops.user = sdl;
    ops.makeCurrent = fakeMakeCurrent;
    ops.answers = fakeAnswers;
    return ops;
}

static void testRule(void)
{
    const GlCtxKind glx = {false, false, true};
    const GlCtxKind glxStale = {false, true, true}; /* a display's words never make it EGL */
    const GlCtxKind egl = {true, true, true};
    const GlCtxKind eglOld = {true, false, true};
    const GlCtxKind eglEs = {true, true, false};
    CHECK(!gl_current_no_surface_allowed(NULL), "no kind allowed");
    CHECK(!gl_current_no_surface_allowed(&glx), "GLX allowed");
    CHECK(!gl_current_no_surface_allowed(&glxStale), "GLX allowed by a display's words");
    CHECK(gl_current_no_surface_allowed(&egl), "EGL with both not allowed");
    CHECK(!gl_current_no_surface_allowed(&eglOld), "EGL before 1.5 allowed");
    CHECK(!gl_current_no_surface_allowed(&eglEs), "OpenGL ES without its extension allowed");
    CHECK(strstr(gl_current_kind_words(&glx), "not an EGL context") != NULL, "GLX's words");
    CHECK(strstr(gl_current_kind_words(&egl), "allow without a surface") != NULL, "EGL's words");

    CHECK(gl_current_egl_15("1.5"), "1.5");
    CHECK(gl_current_egl_15("1.5 Mesa"), "1.5 Mesa");
    CHECK(gl_current_egl_15("2.0"), "2.0");
    CHECK(gl_current_egl_15("1.10"), "1.10");
    CHECK(!gl_current_egl_15("1.4 Android META-EGL"), "1.4");
    CHECK(!gl_current_egl_15(NULL) && !gl_current_egl_15("") && !gl_current_egl_15("x.y") &&
              !gl_current_egl_15("1"),
          "not a version");
    CHECK(
        gl_current_listed("EGL_A EGL_KHR_surfaceless_context EGL_B", "EGL_KHR_surfaceless_context"),
        "listed in the middle");
    CHECK(gl_current_listed("EGL_KHR_surfaceless_context", "EGL_KHR_surfaceless_context"),
          "listed alone");
    CHECK(!gl_current_listed("EGL_KHR_surfaceless_context2 EGL_B", "EGL_KHR_surfaceless_context"),
          "a longer name taken");
    CHECK(!gl_current_listed(NULL, "EGL_B"), "no list");
}

/* Automatic's search on a system of software renderers, then OpenGL: an
   OpenGL ES context (EGL) was made and destroyed, then OpenGL's (GLX) and
   its compile thread's */
static void testGlxAfterEgl(void)
{
    FakeSdl sdl;
    memset(&sdl, 0, sizeof sdl);
    const FakeCtx es = {true, true};
    fakeCreate(&sdl, &es); /* the try that leaves SDL's flag set */
    CHECK(sdl.allowNoSurface, "the fake's flag not set by an EGL context");

    const FakeCtx glxCtx = {false, false};
    fakeCreate(&sdl, &glxCtx);
    const GlCtxKind glx = {false, false, true};
    GlCurrentOps ops = opsOf(&sdl);
    int window = 0;
    bool noSurface = true;
    const bool up = gl_current_take(&glx, &ops, &window, (void *)&glxCtx, &noSurface);
    CHECK(sdl.faults == 0, "GLX's make-current was given a NULL window %d times: the crash",
          sdl.faults);
    CHECK(sdl.nullCalls == 0, "a GLX context was asked to go current without a surface");
    CHECK(up && !noSurface, "the GLX context is not current on its window");
    CHECK(sdl.current == &glxCtx && sdl.currentWindow == &window, "not current on the window");
}

static void testKinds(void)
{
    GlCurrentOps ops;
    int window = 0;
    bool noSurface = false;

    /* EGL with a surfaceless form: taken without a surface */
    FakeSdl sdl;
    memset(&sdl, 0, sizeof sdl);
    const FakeCtx es = {true, true};
    fakeCreate(&sdl, &es);
    const GlCtxKind egl = {true, true, true};
    ops = opsOf(&sdl);
    CHECK(gl_current_take(&egl, &ops, &window, (void *)&es, &noSurface) && noSurface,
          "an EGL context not taken without a surface");
    CHECK(sdl.calls == 1 && sdl.currentWindow == NULL, "not one call without a window");

    /* a fresh process's GLX context (the flag never set): on its window,
       SDL not asked for the other form */
    memset(&sdl, 0, sizeof sdl);
    const FakeCtx glxCtx = {false, false};
    const GlCtxKind glx = {false, false, true};
    ops = opsOf(&sdl);
    CHECK(gl_current_take(&glx, &ops, &window, (void *)&glxCtx, &noSurface) && !noSurface,
          "a GLX context not taken on its window");
    CHECK(sdl.nullCalls == 0 && sdl.faults == 0, "GLX asked without a window");

    /* an EGL driver that says true and releases the context: the window */
    memset(&sdl, 0, sizeof sdl);
    sdl.allowNoSurface = true;
    const FakeCtx off = {true, false};
    ops = opsOf(&sdl);
    CHECK(gl_current_take(&egl, &ops, &window, (void *)&off, &noSurface) && !noSurface,
          "a context that does not answer without a surface not taken on its window");
    CHECK(sdl.calls == 2 && sdl.current == &off, "not tried on the window after");

    /* SDL refuses the NULL window (its flag unset): the window */
    memset(&sdl, 0, sizeof sdl);
    ops = opsOf(&sdl);
    CHECK(gl_current_take(&egl, &ops, &window, (void *)&es, &noSurface) && !noSurface,
          "refused without a surface and not taken on its window");

    /* no window and no surfaceless form: not current */
    memset(&sdl, 0, sizeof sdl);
    ops = opsOf(&sdl);
    CHECK(!gl_current_take(&glx, &ops, NULL, (void *)&glxCtx, &noSurface) && !noSurface,
          "current without a window or a surfaceless form");
    CHECK(sdl.calls == 0, "SDL asked with nothing to go current on");
}

int main(void)
{
    testRule();
    testGlxAfterEgl();
    testKinds();
    if (s_failed) {
        fprintf(stderr, "rhi_gl_current_test: %d checks failed\n", s_failed);
        return 1;
    }
    printf("rhi_gl_current_test: ok\n");
    return 0;
}
