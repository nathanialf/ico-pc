/* rhi_gl.h: test-only extras of the OpenGL backend, and the dispatcher's
 * call for its leftovers; port/render never includes it. */
#ifndef PORT_RHI_GL_RHI_GL_H
#define PORT_RHI_GL_RHI_GL_H

#include <stdbool.h>
#include <stdint.h>

/* The next rhi_init reports RhiLimits.dualSourceBlend false whatever the
 * driver offers (the renderer's two-pass blend; ICO_GL_FAKE_NO_DUAL=1 does
 * the same).  Kept across rhi_shutdown. */
void rhi_gl_fake_no_dual(bool on);
/* Errors the driver's debug output (KHR_debug) reported since the last
 * rhi_init with RhiDeviceDesc.debugLayers (still readable after
 * rhi_shutdown): GL_DEBUG_TYPE_ERROR and _UNDEFINED_BEHAVIOR messages. */
uint32_t rhi_gl_debug_error_count(void);
/* The debug output was on for the last rhi_init (a context with
 * KHR_debug, debugLayers asked for). */
bool rhi_gl_debug_active(void);

/* The compile threads given up on (gl_compile.c) whose compiles have
 * since returned: joined, their contexts and own windows destroyed, the
 * library loads they held released, a line each naming when (NULL: the
 * window's pump); on the window's thread only, else nothing.  The
 * dispatcher's rhi_release_leftovers (rhi.h) calls it for every backend;
 * the OpenGL backend at its own start and end. */
void rhi_gl_release_leftovers(const char *when);
/* The compile threads given up on that are still inside the driver (after
 * a release pass, on the window's thread): their count, and in
 * *holdsWindow (may be NULL) whether one has its context current on window
 * (the game's, where no hidden window of its own could be made).  The
 * window's close leaves SDL's video to the process's end while any is
 * (rhi.h rhi_left_in_driver). */
uint32_t rhi_gl_left_in_driver(const void *window, bool *holdsWindow);

#endif /* PORT_RHI_GL_RHI_GL_H */
