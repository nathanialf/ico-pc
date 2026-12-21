/*
 * port/platform/gles_library.h
 *
 * The library SDL takes OpenGL ES's entry points from on a Linux desktop
 * (issue 243).  For an OpenGL ES context SDL's EGL code loads
 * "libGLESv2.so.2" and nothing else, and without it no OpenGL ES window is
 * made ("Could not initialize OpenGL / GLES library": SDL_egl.c
 * SDL_EGL_LoadLibraryInternal), although the entry points are all there:
 * SDL asks EGL for each (eglGetProcAddress, every function since EGL 1.5 or
 * with EGL_KHR_get_all_proc_addresses) and looks in the library only for
 * what EGL does not give.  A system may hold Mesa's EGL and OpenGL without
 * the libGLESv2 package (libgles2 on Debian), ChromeOS's Linux among them.
 *
 * So the library is chosen: the first of ICO_GLES_LIBRARIES that loads,
 * SDL's own first; when that is not SDL's own, the game names it to SDL
 * (SDL_HINT_OPENGL_LIBRARY) for the OpenGL ES window alone and takes the
 * hint back for an OpenGL one (window_gles.c), and the start-up probe
 * (gles_probe.c) loads the same one and takes the entry points it lacks
 * from eglGetProcAddress.  One log line says which was taken and why.
 */
#ifndef ICO_PLATFORM_GLES_LIBRARY_H
#define ICO_PLATFORM_GLES_LIBRARY_H

/* SDL's own, its unversioned name (a development package's link), glvnd's
   OpenGL dispatch library (OpenGL and OpenGL ES entry points), the desktop
   library, and EGL's own (no gl entry point: every one comes from
   eglGetProcAddress) */
#define ICO_GLES_LIBRARIES                                                                         \
    {"libGLESv2.so.2", "libGLESv2.so", "libOpenGL.so.0", "libGL.so.1", "libEGL.so.1", NULL}

/* The first of them that loads(name, user) says is there (1); NULL when
   none is.  Pure. */
const char *ico_gles_library_pick(int (*loads)(const char *name, void *user), void *user);
/* 1 when name is not SDL's own choice: SDL must be told */
int ico_gles_library_needs_hint(const char *name);
/* the pick on this system (dlopen and dlclose of each until one loads);
   NULL where none loads or the platform has no dlopen */
const char *ico_gles_library_system(void);

#endif /* ICO_PLATFORM_GLES_LIBRARY_H */
