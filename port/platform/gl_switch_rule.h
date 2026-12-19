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
 *  - the start's way back: a start on an OpenGL ES the player chose that
 *    did not come up goes on with Vulkan when the build has it, the setting
 *    left as it is;
 *  - Automatic's last resort: on a Linux desktop OpenGL ES is tried after
 *    Vulkan and OpenGL both did not start (ico_auto_last_resort); nowhere
 *    else does Automatic pick it;
 *  - Automatic's walk over those (ico_auto_walk_next), which on a Linux
 *    desktop passes over a device that draws with the processor while
 *    another API may have a graphics chip (issue 243).
 */
#ifndef ICO_PLATFORM_GL_SWITCH_RULE_H
#define ICO_PLATFORM_GL_SWITCH_RULE_H

#include <stddef.h>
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
   for none: "vulkan" after an "opengles" the player chose (chosen) when
   vulkanLinked.  An OpenGL ES that Automatic reached as its last resort
   (ico_auto_last_resort) has nothing after it: Vulkan was tried first. */
const char *ico_gles_start_fallback(const char *backend, int vulkanLinked, int chosen);

/* Automatic's last resort on a Linux desktop: the order there is Vulkan,
   then OpenGL (window_host.c s_fallbackOrder, every desktop's), then OpenGL
   ES, each tried only when the one before did not start, so a Linux system
   whose driver offers OpenGL ES alone (a virtual machine's, a small
   board's) gets a picture without a settings file edit.  Returns
   "opengles" when the build is a Linux desktop's (linuxDesktop), the player
   chose no renderer (chosen 0), the build links OpenGL ES (glesLinked),
   this start has not tried it (glesTried 0) and the renderer that just
   failed is not OpenGL ES itself; NULL otherwise.  Windows, macOS and
   Android never take it: Windows and macOS link no OpenGL ES, and on
   Android a start cannot make its one window again for another kind
   (ICO_WINDOW_RESTART). */
const char *ico_auto_last_resort(int linuxDesktop, int chosen, int glesLinked, int glesTried,
                                 const char *failed);

/* Automatic's walk at the start (window_host.c window_fallback_backend):
   after a renderer did not start, the next one to try.  The order: Vulkan
   first (the start's own), then the build's fallback order (order[0..n),
   window_host.c s_fallbackOrder: Direct3D 12 on Windows, then OpenGL),
   each once a start and only when linked; then OpenGL ES as the last
   resort on a Linux desktop (ico_auto_last_resort), once, unless a compile
   thread holds the desktop library (glesHeld: ico_gl_switch_refusal's
   words, which the walk hands back in *held instead of trying it).  The
   walk sees only that a renderer did not start: a Vulkan whose device
   could not be made and one whose window's first swapchain could not be
   made (port/rhi/vk/vk_device.c) are followed alike by OpenGL.

   Issue 243, a graphics chip on any API first: on a Linux desktop with
   no renderer chosen, each try refuses a device that draws with the
   processor (ico_auto_refuse_software, the window's rhi_soft_set_refused)
   and the try counts as not started with failedSoftware 1.  When the walk
   has nothing left and a renderer was passed over that way, it ends on
   the first one passed over (Vulkan when that was its software device),
   with a software device then taken (final 1): the choice the walk made
   before this rule.  A renderer the player chose is never walked (NULL).

   What a try that is passed over costs (read from the code, not timed on
   a device): each try judges its device at the cheapest question its API
   has an answer to, before anything of the renderer is made.  Vulkan: the
   window, the instance, the window's surface and the device list
   (port/rhi/vk/vk_device.c vkr_pick_device); no logical device, no
   swapchain, no shader.  OpenGL and OpenGL ES: the window, one context and
   its GL_RENDERER string (port/rhi/gl/gl_device.c gl_software_ok); no
   shader.  A context is the least OpenGL answers through, and SDL makes a
   window of the API's own kind for it, so the three windows cannot be
   one.  On a system whose every API draws with the processor the walk is
   therefore three passed-over tries (Vulkan, OpenGL, OpenGL ES) and then
   Vulkan's whole start, at every start: nothing is remembered between
   starts, since the fix the notice asks for (a group, a ChromeOS setting)
   changes the answer without changing any file the game could key on.
   The time the tries took is counted (ico_auto_walk_spent) and written
   in the walk's lines.  A start with a renderer chosen ([video] backend,
   as every window test's ini has) or a device named never walks. */
typedef struct IcoAutoWalk {
    unsigned tried;       /* bit i: order[i] tried this start */
    int glesTried;        /* OpenGL ES tried this start */
    char passed[16];      /* the first renderer passed over for drawing with the processor */
    int final;            /* the last step taken: passed[] again, software allowed */
    unsigned failedTries; /* tries that did not start (ico_auto_walk_spent) */
    uint64_t spentNs;     /* and the time they took, each from its window's making */
} IcoAutoWalk;

typedef struct IcoAutoFacts {
    const char *const *order; /* window_host.c s_fallbackOrder */
    int n;
    int linuxDesktop;                /* ICO_LINUX_DESKTOP_BUILD */
    int chosen;                      /* the player chose the renderer */
    int (*linked)(const char *name); /* the build has it */
    const char *glesHeld;            /* NULL, or why OpenGL ES cannot be tried now */
} IcoAutoFacts;

/* name tried this start outside the walk (the restart's Direct3D 12) */
void ico_auto_walk_mark(IcoAutoWalk *w, const IcoAutoFacts *f, const char *name);
/* The renderer to try after failed (NULL: a try the walk itself offered
   could not be set up, go on), NULL when nothing is left; *held (may be
   NULL) gets glesHeld when OpenGL ES was skipped for it. */
const char *ico_auto_walk_next(IcoAutoWalk *w, const IcoAutoFacts *f, const char *failed,
                               int failedSoftware, const char **held);
/* A try that did not start took ns (from the making of its window to the
   renderer's answer): counted, whatever the walk does next. */
void ico_auto_walk_spent(IcoAutoWalk *w, uint64_t ns);
/* "3 tries that did not start, 0.84 s" (or "1 try that did not start,
   0.21 s"; "no try before it" with none) into out for the walk's lines;
   out is returned. */
const char *ico_auto_walk_spent_text(const IcoAutoWalk *w, char *out, size_t n);
/* Whether this start's try refuses a software device: a Linux desktop, no
   renderer chosen, not the walk's last step (IcoAutoWalk.final). */
int ico_auto_refuse_software(int linuxDesktop, int chosen, int final);

/* 1 on a Linux desktop build (the first argument of ico_auto_last_resort) */
#if defined(__linux__) && !defined(__ANDROID__)
#define ICO_LINUX_DESKTOP_BUILD 1
#else
#define ICO_LINUX_DESKTOP_BUILD 0
#endif

/* The OpenGL ES probe's verdicts (window_gles_probe.c): whether this
   device can run the OpenGL ES renderer, judged at the start on an
   off-screen context of its own */
#define ICO_GLES_PROBE_PENDING 0 /* not known yet (the probe runs) */
#define ICO_GLES_PROBE_CAN 1     /* a context, every hard requirement met */
#define ICO_GLES_PROBE_CANNOT 2  /* a context that lacks a hard requirement */
#define ICO_GLES_PROBE_NONE 3    /* no OpenGL ES 3.1 context (or no answer in time) */

/* The Graphics API row's renderers from the build's list all (n names):
   "opengles" only when the probe said ICO_GLES_PROBE_CAN or it is the
   renderer running; the others as they are, in order.  Returns the count
   written to out (n at most). */
int ico_gles_row_names(const char *const *all, int n, int verdict, const char *running,
                       const char **out);

/* What a switch from the renderer running to want does with the window:
   ICO_WINDOW_NEW (destroyed and made again: every desktop),
   ICO_WINDOW_KEEP (the same window, the renderer made again on it: Android
   between two renderers of one window kind, Vulkan and Vulkan) or
   ICO_WINDOW_RESTART (Android between Vulkan and OpenGL ES: SDL's one
   window cannot be made again in the process, so the app restarts:
   gfx_trial.h). android is 1 on Android. */
#define ICO_WINDOW_NEW 0
#define ICO_WINDOW_KEEP 1
#define ICO_WINDOW_RESTART 2
int ico_window_reuse(int android, const char *running, const char *want);
/* 1 on an Android build (the first argument of ico_window_reuse) */
#ifdef __ANDROID__
#define ICO_ANDROID_BUILD 1
#else
#define ICO_ANDROID_BUILD 0
#endif

/* A video driver without a window manager (issue 253: SDL's kmsdrm on a
   handheld with one 640x480 mode): the game's window there is the display
   itself, so no window of another size can exist.  SDL does not say so
   through its API (its kmsdrm driver does not mark itself fullscreen-only,
   and gives an OpenGL window the display's closest mode on its own), and
   its Vulkan surface there fails for a window that is not one of the
   display's modes (SDL 3.4 src/video/kmsdrm/SDL_kmsdrmvulkan.c: "Vulkan
   couldn't find a predefined mode for that window size and couldn't create
   a suitable mode"), so the rule goes by the driver's name: 1 for "kmsdrm"
   and "vivante" (SDL's two Linux drivers that draw straight to a display),
   0 for every other name and for NULL. */
int ico_window_display_only(const char *driver);

/* The window the start makes (window_host.c ico_window_run, before
   SDL_CreateWindow) from the option's mode and the default size w x h.  On
   a display-only driver: fullMode (the Fullscreen mode's number) at the
   display's own mode, deskW x deskH (SDL's desktop mode), or, when that is
   unknown (0), the first of the display's listed modes with a size, or,
   with no list either, w x h as asked (SDL then chooses).  Elsewhere the
   option's mode and w x h unchanged.  changed is 1 where the mode or the
   size is not what was asked (the start says so in one line); the option
   and the config file are never written for it. */
typedef struct IcoDisplaySize {
    int w, h;
} IcoDisplaySize;

typedef struct IcoWindowPlace {
    int mode, w, h;
    int displayOnly; /* ico_window_display_only(driver) */
    int changed;
} IcoWindowPlace;

IcoWindowPlace ico_window_start_place(const char *driver, int mode, int fullMode, int w, int h,
                                      int deskW, int deskH, const IcoDisplaySize *modes, int n);

/* The probe's marker in its cache (window_gles_probe.c, gles-probe.txt).
   While a probe runs the cache holds "probing <version>": read again by the
   next start of the same version, the run ended inside the probe (a driver
   that crashed in it), and that build never probes again.  A probe that got
   no answer (the driver past GLES_PROBE_LIMIT_S, or no thread to run it) is
   not that: its run goes on, so the marker is replaced by "unanswered
   <version>: <why>", and the next start probes again (once a start: the
   row stays without OpenGL ES for the run that got no answer).
   ico_gles_probe_mark reads the cache's text: ICO_GLES_MARK_ENDED for this
   version's probing marker, ICO_GLES_MARK_RETRY for an unanswered one (*why
   its reason, up to the line's end, or ""), ICO_GLES_MARK_PROBE otherwise
   (no marker, a verdict kept, another version's marker). */
#define ICO_GLES_MARK_PROBE 0
#define ICO_GLES_MARK_ENDED 1
#define ICO_GLES_MARK_RETRY 2
int ico_gles_probe_mark(const char *text, const char *version, char *why, size_t n);
/* the marker's text while a probe runs, and after it got no answer */
void ico_gles_probe_marker(char *out, size_t n, const char *version);
void ico_gles_probe_unanswered(char *out, size_t n, const char *version, const char *why);

#endif /* ICO_PLATFORM_GL_SWITCH_RULE_H */
