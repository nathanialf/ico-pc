/*
 * port/platform/gl_switch_rule.h
 *
 * The renderer switch's rules for the OpenGL ES renderer (window_switch.c,
 * window_host.c), free of SDL and the backend so a unit test checks each
 * one (gl_switch_rule_test):
 *
 *  - the refusal: a switch between OpenGL and OpenGL ES (Linux, the one
 *    platform that lists both) while a compile thread an earlier OpenGL
 *    start gave up on is still inside the driver.  That thread holds a load
 *    of the graphics library (port/rhi/gl/gl_compile.c), so SDL would not
 *    load the library again for the other kind: an OpenGL ES window would
 *    get the desktop library's context (GLX) or the other way round.  A
 *    switch to Vulkan, or to the same kind, is not refused;
 *  - the compile wait's limit on OpenGL ES (RhiWaitHooks.limitNs): a phone's
 *    driver may compile on threads of its own, which no clock tells from
 *    the game's, so the compile thread looks idle and the limit is wall
 *    time; it is at least ICO_GLES_COMPILE_WALL_S there (the GPU hang
 *    limit, 15 s by default, elsewhere);
 *  - the switch's watch (diag_host.h ico_diag_watchdog_switch): the time
 *    without a step, a shader or pipeline made, or a compile's progress
 *    that ends the run with the report; for OpenGL ES it is longer than the
 *    compile limit by ICO_SWITCH_WATCH_MARGIN_S, so a stalled compile is
 *    given up (the switch goes back with the box) before the watch ends
 *    the run;
 *  - the start's way back: a start on OpenGL ES (always the player's
 *    choice: Automatic never picks it) that did not come up goes on with
 *    Vulkan when the build has it, the setting left as it is.
 */
#ifndef ICO_PLATFORM_GL_SWITCH_RULE_H
#define ICO_PLATFORM_GL_SWITCH_RULE_H

#include <stdint.h>

/* the switch's watch for every renderer but OpenGL ES (issue 233: a cold
   driver's longest pipeline batch is about 12 s) */
#define ICO_SWITCH_WATCH_S 60u
/* OpenGL ES's compile wait: at least this long without progress (wall time
   when the driver compiles on threads of its own) */
#define ICO_GLES_COMPILE_WALL_S 60.0
/* OpenGL ES's watch: the compile limit and this much more */
#define ICO_SWITCH_WATCH_MARGIN_S 30u

/* Why a switch from running to want ("vulkan", "opengl", "opengles") is
   refused while left compile threads are inside the driver; NULL when it
   is not refused. */
const char *ico_gl_switch_refusal(const char *want, const char *running, uint32_t leftInDriver);

/* The compile wait's limit in seconds for the renderer name, from the GPU
   hang limit (0: none, kept). */
double ico_gl_wait_limit_s(const char *name, double hangLimitS);

/* The switch's watch in seconds for a switch to the renderer name, the
   GPU hang limit as for ico_gl_wait_limit_s. */
unsigned ico_switch_watch_s(const char *name, double hangLimitS);

/* The renderer a start on backend that did not come up goes on with, NULL
   for none: "vulkan" after "opengles" when vulkanLinked. */
const char *ico_gles_start_fallback(const char *backend, int vulkanLinked);

#endif /* ICO_PLATFORM_GL_SWITCH_RULE_H */
