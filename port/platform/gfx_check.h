/*
 * port/platform/gfx_check.h
 *
 * One window system and one graphics API checked as the game makes them,
 * in a process of its own: the Linux diagnostic's "gfx" probe
 * (port/diagnose/dg_probe_gfx.c) and the game's check of its way to the
 * graphics chip on ChromeOS's Linux (card_route.h), which is this program
 * again as a child.  Nothing of the game runs: no disc, no settings, no
 * file written.
 *
 * The stages, each named with its limit first (the parent ends one that
 * does not end in it), on the standard output as the child protocol's lines
 * (port/diagnose/dg_child.h: "@@stage <name> <seconds>", "@@ <key> <value>"):
 *   video     SDL's video start-up on that driver alone (the hint at
 *             override priority, as the game's display probe asks it,
 *             start_guard_host.c start_guard_probe_child_main)
 *   window    a 640x480 window with the API's flags and, for OpenGL and
 *             OpenGL ES, the game's own pixel format and profile
 *             (window_host.c window_gl_attributes, window_gles.c
 *             window_gles_attributes)
 *   device    the port's backend on the window (rhi_init): the devices it
 *             lists, the one it took, whether the processor draws
 *   present   five pictures cleared and presented through the backend alone
 *   renderer  the window made again and the game's renderer on it at the
 *             Original preset (rd_init: its start-up shader set)
 *   blend     the renderer's first start-up check (rd_blend_selftest)
 *   ratecard  the rate card's synthetic frames (rd_ratecard_run.c: shaded,
 *             textured, hidden and blended pixels, corners, triangles, an
 *             empty pass; its own 1.5 s budget), so a device that draws with
 *             the processor draws a few small pictures only
 *   pictures  ten empty Original pictures through the renderer's whole
 *             present (the reduction and the window's passes)
 * Each stage names its limit first; the parent ends a stage that does not
 * end in it.  The port's own log lines go to the standard error, which the
 * parent keeps for the report.
 * The results the game's check reads: "step" (video, window, device,
 * presented, renderer, measured: the last one reached), "device" (the
 * renderer's name), "present_shown" ("5 of 5"), "present_bare_ms",
 * "renderer_ms", "rc_texa" and "rc_shade" (ns), "fail" (its own words for
 * what did not work).  The port's own log lines go to the standard error.
 *
 * Linux desktop builds with the renderer and SDL3 only.
 */
#ifndef ICO_PLATFORM_GFX_CHECK_H
#define ICO_PLATFORM_GFX_CHECK_H

/* the pictures presented through the backend alone */
#define ICO_GFX_CHECK_PICTURES 5

/* how much of the check runs */
typedef enum IcoGfxCheckMode {
    ICO_GFX_CHECK_FULL = 0, /* the diagnostic's: every stage, two windows, tinted pictures */
    ICO_GFX_CHECK_SHORT,    /* the game's check of a way to the device (card_route.h): one
                               black window; video, window, fill test, device, pictures
                               presented, then "step measured" (the game's own start makes
                               the renderer) */
    ICO_GFX_CHECK_FILL,     /* the game's measure of the usual path: a window that is never
                               shown; video, window, fill test, then "step measured" with
                               the test's renderer as "device" */
    ICO_GFX_CHECK_VIDEO,    /* the game's look at a bridge before its own SDL start on one
                               (a later start in the same Linux): SDL's video start
                               alone, no window, then "step measured" */
} IcoGfxCheckMode;

/* video: SDL's driver name ("wayland", "x11"); api: "vulkan", "opengl",
   "opengles"; title: the windows' title (NULL: the diagnostic's own).  The
   process's exit status: 0 when every stage of the mode ran. */
int ico_gfx_check(const char *video, const char *api, const char *title, IcoGfxCheckMode mode);

#endif /* ICO_PLATFORM_GFX_CHECK_H */
