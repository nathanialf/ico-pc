/* gl_current.c: see gl_current.h */
#include "gl_current.h"
#include <stdlib.h>
#include <string.h>

bool gl_current_no_surface_allowed(const GlCtxKind *kind)
{
    return kind != NULL && kind->egl && kind->eglNoSurface && kind->clientNoSurface;
}

bool gl_current_take(const GlCtxKind *kind, const GlCurrentOps *ops, void *window, void *context,
                     bool *noSurface)
{
    *noSurface = false;
    if (gl_current_no_surface_allowed(kind) && ops->makeCurrent(ops->user, NULL, context) &&
        ops->answers(ops->user)) {
        /* SDL 3.4's EGL drivers that do not allow it (its offscreen driver,
           seen on Mesa) release the context and still return true for a
           NULL window: current means a context answers */
        *noSurface = true;
        return true;
    }
    return window != NULL && ops->makeCurrent(ops->user, window, context) &&
           ops->answers(ops->user);
}

bool gl_current_egl_15(const char *version)
{
    if (version == NULL) {
        return false;
    }
    char *end = NULL;
    const long major = strtol(version, &end, 10);
    if (end == version || *end != '.') {
        return false;
    }
    const char *m = end + 1;
    const long minor = strtol(m, &end, 10);
    if (end == m) {
        return false;
    }
    return major > 1 || (major == 1 && minor >= 5);
}

bool gl_current_listed(const char *list, const char *name)
{
    const size_t n = strlen(name);
    for (const char *p = list; p && (p = strstr(p, name)) != NULL; p += n) {
        if ((p == list || p[-1] == ' ') && (p[n] == ' ' || p[n] == '\0')) {
            return true;
        }
    }
    return false;
}

const char *gl_current_kind_words(const GlCtxKind *kind)
{
    if (!kind->egl) {
        return "not an EGL context (GLX, WGL or the system's own OpenGL): never asked to go "
               "current without a surface";
    }
    if (!kind->eglNoSurface) {
        return "an EGL context whose display has neither EGL 1.5 nor "
               "EGL_KHR_surfaceless_context: never asked to go current without a surface";
    }
    if (!kind->clientNoSurface) {
        return "an EGL context whose OpenGL has no surfaceless form (before 3.0, or OpenGL ES "
               "without GL_OES_surfaceless_context): never asked to go current without a surface";
    }
    return "an EGL context that EGL and its OpenGL allow without a surface";
}
