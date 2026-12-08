/*
 * port/platform/gles_probe.h
 *
 * Whether this device can run the OpenGL ES renderer, asked once at the
 * start on an off-screen context of its own, so the Graphics API row lists
 * OpenGL ES only where it would start (Linux and Android; gl_switch_rule.h
 * ico_gles_row_names).
 *
 * The context is not SDL's: SDL makes a GL context on a window made with
 * SDL_WINDOW_OPENGL, and the game's window is Vulkan's; a second window is
 * not made (Android has one).  So the probe opens the system's EGL and
 * OpenGL ES libraries itself (dlopen: libEGL and libGLESv2, never linked),
 * takes the default display, asks for an OpenGL ES 3.2 context and then
 * 3.1 with no surface where EGL_KHR_surfaceless_context is offered (else a
 * 1x1 pbuffer), makes it current on its own thread, reads the version, the
 * extension list and the two storage limits, judges them with the
 * renderer's own table (port/rhi/gl/gl_es_needs.h gl_es_needs_judge, the
 * same verdict the renderer's start gives), and destroys what it made.
 * eglTerminate is never called: on Android the display is the process's
 * one, which SDL takes later for an OpenGL ES window, and terminating it
 * would end every context on it.  No Java call is made.
 *
 * gles_probe_run is the synchronous probe (its test runs it on llvmpipe);
 * the start runs it on a thread of its own with a time limit and a cache
 * (window_gles_probe.c).
 */
#ifndef ICO_PLATFORM_GLES_PROBE_H
#define ICO_PLATFORM_GLES_PROBE_H

#include <stddef.h>

#define GLES_PROBE_KEY 512
#define GLES_PROBE_TEXT 3200

typedef struct GlesProbeResult {
    int verdict;                /* gl_switch_rule.h ICO_GLES_PROBE_CAN, _CANNOT or _NONE */
    int major, minor;           /* the context made (0.0: none) */
    char key[GLES_PROBE_KEY];   /* the driver's identity for the cache ("" none) */
    char line[GLES_PROBE_TEXT]; /* the log line's words after "OpenGL ES on this device: " */
    double ms;                  /* how long it took */
    int cached;                 /* 1: the verdict is the cache's (no context made) */
} GlesProbeResult;

/* The probe, on the calling thread (never a game fiber): fills out and
   returns its verdict.  The driver's identity first (EGL's display
   initialised: its vendor and version, and every EGL, OpenGL ES and
   driver library then loaded, by path, size and time); when cache (NULL:
   none) has that key its verdict is taken and no context is made.  Reads
   ICO_GL_FAKE_NO_EXT (names, comma separated) as the renderer does: those
   extensions read as absent (tests); with it set the cache is not used. */
int gles_probe_run(GlesProbeResult *out, const GlesProbeResult *cache);

/* The cache's text for a result (key, verdict, the line), and back: 0, or
   -1 for a text that is not one.  The cache file is GLES_PROBE_CACHE in
   the logs folder. */
#define GLES_PROBE_CACHE "gles-probe.txt"
int gles_probe_cache_format(const GlesProbeResult *r, char *out, size_t n);
int gles_probe_cache_parse(const char *text, GlesProbeResult *r);

#endif /* ICO_PLATFORM_GLES_PROBE_H */
