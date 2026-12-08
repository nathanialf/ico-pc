/*
 * port/platform/window_gles.c
 *
 * The window's side of the OpenGL ES renderer (window_gles.h).
 */
#include "window_gles.h"

#include <stdio.h>

#include "diag_host.h" /* ico_diag_watchdog_pause */
#include "gl_switch_rule.h"
#include "rhi.h"

/* the context the window asks SDL for (the backend asks 3.2 again, then
   3.1: port/rhi/gl/gl_device.c gl_create_context_es) */
#define WINDOW_GLES_MAJOR 3
#define WINDOW_GLES_MINOR 2

void window_gles_attributes(void)
{
    static unsigned s_lines;

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, WINDOW_GLES_MAJOR);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, WINDOW_GLES_MINOR);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_FRAMEBUFFER_SRGB_CAPABLE, 0);
#if defined(__linux__) && !defined(__ANDROID__)
    /* X11: EGL and the system's OpenGL ES library, not GLX's ES profile;
       read by SDL when it loads the graphics library for the window (the
       last OpenGL window of the other kind is gone by then: a compile
       thread left in the driver refuses the switch, gl_switch_rule.h) */
    SDL_SetHint(SDL_HINT_OPENGL_ES_DRIVER, "1");
#endif
    if (s_lines++ < 4) {
        const char *drv = SDL_GetCurrentVideoDriver();
        fprintf(stderr,
                "window: OpenGL ES window: the ES profile %d.%d asked of SDL's %s driver%s\n",
                WINDOW_GLES_MAJOR, WINDOW_GLES_MINOR, drv != NULL ? drv : "(none)",
#if defined(__linux__) && !defined(__ANDROID__)
                " (SDL_OPENGL_ES_DRIVER=1: EGL with the system's OpenGL ES library)"
#else
                " (EGL)"
#endif
        );
    }
}

void window_gles_desktop(void)
{
#if defined(__linux__) && !defined(__ANDROID__)
    SDL_ResetHint(SDL_HINT_OPENGL_ES_DRIVER); /* the environment's, or SDL's default */
#endif
}

void window_gles_up(SDL_Window *window)
{
    const SDL_EGLDisplay dpy = SDL_EGL_GetCurrentDisplay();
    const SDL_EGLSurface surf = window != NULL ? SDL_EGL_GetWindowSurface(window) : NULL;
    const char *drv = SDL_GetCurrentVideoDriver();
    int interval = -2;

    if (!SDL_GL_GetSwapInterval(&interval)) {
        interval = -2;
    }
    fprintf(stderr,
            "window: OpenGL ES up on SDL's %s driver: the context %s (EGL display %p, window "
            "surface %p); swap interval %d\n",
            drv != NULL ? drv : "(none)",
            dpy != NULL ? "through EGL" : "not through EGL (GLX's ES profile)", dpy, surf,
            interval);
    fprintf(stderr, "window: OpenGL ES paces by the swap interval alone: no present timing, no "
                    "FIFO from the start and no mailbox switch (Vulkan's), no pre-rotation (the "
                    "system turns an EGL surface)\n");
#ifdef __ANDROID__
    /* Options > Graphics driver loads a Vulkan driver package
       (gpu_driver_android.c): nothing of it is used here, and its trial,
       loss count and hang note stay Vulkan's */
    fprintf(stderr, "window: OpenGL ES runs on the phone's own driver (a graphics driver "
                    "package is Vulkan's alone)\n");
#endif
}

int window_gles_android_step(const char *backend, const char *step, SDL_Window *window)
{
#ifdef __ANDROID__
    void *nw = NULL, *es = NULL;

    if (window != NULL) {
        const SDL_PropertiesID p = SDL_GetWindowProperties(window);
        nw = SDL_GetPointerProperty(p, SDL_PROP_WINDOW_ANDROID_WINDOW_POINTER, NULL);
        es = SDL_GetPointerProperty(p, SDL_PROP_WINDOW_ANDROID_SURFACE_POINTER, NULL);
    }
    fprintf(stderr, "window: switch to %s: Android: %s (ANativeWindow %p, EGL surface %p)\n",
            backend, step, nw, es);
    if (window != NULL && nw == NULL) {
        fprintf(stderr,
                "window: switch to %s: Android: the window has no surface of the activity's; "
                "the switch goes back\n",
                backend);
        return 0;
    }
    return 1;
#else
    (void)backend;
    (void)step;
    (void)window;
    return 1;
#endif
}

void window_gles_start_back(const char **backend)
{
    const char *to = ico_gles_start_fallback(*backend, 1);

    fprintf(stderr,
            "window: OpenGL ES did not start (the lines above say why): this start goes on with "
            "%s; the Graphics API setting is kept (Options > Graphics names OpenGL ES, and "
            "Apply tries it again)\n",
            to);
    ico_diag_watchdog_pause(1);
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "ICO PC",
                             "OpenGL ES could not start on this device. The game uses Vulkan "
                             "this time.\n\nOptions > Graphics > Graphics API still says "
                             "OpenGL ES. The log in the logs folder says why.",
                             NULL);
    ico_diag_watchdog_pause(0);
    *backend = to;
    (void)rhi_create_backend(to);
}
