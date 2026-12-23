/*
 * port/platform/card_route.h
 *
 * The game's own way to the graphics chip on ChromeOS's Linux when the
 * usual one is closed to its user (issue 243).
 *
 * ChromeOS makes the Linux user without the group of the graphics device's
 * render node (/dev/dri/renderD128, group render), so Mesa opens no device
 * and every picture is drawn by the processor.  The device's other node,
 * its primary node (/dev/dri/card0, group video, which the user has), takes
 * the same drawing calls from a client that is not its master: the kernel
 * lets a non-master client make every call marked DRM_RENDER_ALLOW
 * (drm_ioctl_permit,
 * https://elixir.bootlin.com/linux/v6.6/source/drivers/gpu/drm/drm_ioctl.c#L530),
 * and the virtual graphics device's driver marks all of its own so (since
 * Linux 5.4, virtgpu_ioctl.c).  Mesa's Wayland platform opens the node the
 * compositor names (wl_drm.device), and ChromeOS's window bridge,
 * sommelier, names the node it is told to with --force-drm-device
 * (sommelier.cc real_main,
 * https://chromium.googlesource.com/chromiumos/platform2/+/HEAD/vm_tools/sommelier/sommelier.cc).
 *
 * So the route ("A" in docs/port/PLATFORM.md): a bridge process of the
 * game's own for the game's one Wayland connection,
 *     sommelier --client-fd=<fd> --force-drm-device=<card> \
 *               --enable-linux-dmabuf --stable-scaling
 * the form sommelier's own parent starts for each client (sl_run_parent),
 * given one end of a socket pair; the game's SDL takes the other end
 * (WAYLAND_SOCKET).  The OpenGL and OpenGL ES backends then run unchanged
 * through Mesa's Wayland EGL on the primary node; no service is touched,
 * no other app's window, nothing is asked of the player and no rights.
 * The connection lasts as long as SDL's video system, so a Graphics API
 * switch and a new window stay on it.
 *
 * Nothing is known beforehand of the Chromebook the game runs on, so the
 * route is checked there before it is used, by this program again as a
 * child (CARD_ROUTE_CHECK_ENV; nothing of the game runs in it) through a
 * bridge of its own: SDL's Wayland video start, one black window, the fill
 * test, the backend's device (its requirement checks), five pictures
 * presented.  A second child measures the fill test on the usual path (the
 * processor) with no window on screen.  On a later start in the same
 * Linux a third kind makes SDL's video start alone through a bridge of
 * that start, so the game's own never meets a bridge that leaves SDL.  card_route_judge accepts the route when the
 * check ran to its end, the renderer's name is the virtual graphics device
 * with a graphics chip behind it (gpu_reach.h), every picture was
 * presented, and the fill test (gfx_fill.h: a test picture of texture
 * uploads and textured, blended layers timed by the clock) is not slower
 * than the processor path's.  The rate card's pixel figures are logged beside it and
 * not held against the route: they come from the device's own timer, which
 * Mesa's drivers do not agree on (gfx_fill.h has the figures).  Anything
 * else and the start goes on exactly as it would without this file.
 *
 * The verdict is kept for the running Linux (logs/card-route.txt: its key
 * is the kernel's boot id, the game's version, the bridge program's file
 * and the node), so the check, which costs a cold start of the renderer,
 * is made once per start of Linux.  A start on the route marks the file
 * "starting" and "up" once the renderer is up; a mark still "starting" at
 * the next start means that start never came up, and after two of them in a
 * row the route is not used with that API again in this Linux.
 *
 * What is kept is a verdict for each API, so neither API's replaces the
 * other's.  A check that ran and did not pass declines its API for this
 * Linux, whatever made it fail (a slow moment of the system included); one
 * whose process or bridge program did not start or answer says nothing
 * about the chip and leaves the verdicts as they are.  Such a start is a
 * miss, counted beside them: the next start looks again, and after
 * CARD_ROUTE_MISSED_MAX of them in a row none does in this Linux (a program
 * that never answers costs its whole wait each time).
 *
 * Every decision is one line of the log, each starting "window: route:".
 * This file is the pure part (the plan, the judgement, the lines, the
 * kept verdict's text), tested over made-up facts (card_route_test); the
 * processes are card_route_host.c's.
 */
#ifndef ICO_PLATFORM_CARD_ROUTE_H
#define ICO_PLATFORM_CARD_ROUTE_H

#include <stddef.h>

/* The one switch of the X11 form of the route (card_bridge_x.h, for the
   window's title bar): 0 and no start checks it, keeps it or uses it; the
   route is a Wayland connection alone, a kept "window x11" is passed over.
   It never costs the chip: whatever goes wrong on it, the same start goes on
   through the Wayland form where it still can, and the next start does.
   0 is in force: a window on the way to the chip is a Wayland one without a
   title bar.  window_soft_test is built with 0 and with 1. */
#ifndef CARD_ROUTE_X11_WINDOW
#define CARD_ROUTE_X11_WINDOW 0
#endif
/* the check child's mark: its value is the API ("opengl", "opengles") */
#define CARD_ROUTE_CHECK_ENV "ICO_CARD_ROUTE_CHECK"
/* A test fake, read by the tests and the replica's proof only
   (docs/port/TESTING_PROGRAMS.md): "chip" judges a virtual device whose
   host draws with the processor as if a graphics chip were behind it, and
   does not hold the route to the processor path's speed.  Not a setting:
   on a player's system such a host is declined. */
#define CARD_ROUTE_FAKE_HOST_ENV "ICO_FAKE_CARD_ROUTE_HOST"
/* the kept verdict's file in the logs folder, and the bridge's own lines */
#define CARD_ROUTE_FILE "card-route.txt"
#define CARD_ROUTE_BRIDGE_LOG "card-route-bridge.txt"
/* the check child's limit before it names its first stage, seconds; each
   stage then names its own (gfx_check.h: the renderer's, a cold compile of
   every start-up shader through the virtual device, is the longest) */
#define CARD_ROUTE_LIMIT_VIDEO_S 20

/* gpu_access_linux.h's cases as this file needs them (no include: pure) */
typedef enum CardRouteAccess {
    CARD_ROUTE_ACCESS_NOT_CROS = 0,
    CARD_ROUTE_ACCESS_NO_NODE,  /* ChromeOS gives Linux no graphics device */
    CARD_ROUTE_ACCESS_OPENABLE, /* the render node opens: the usual way works */
    CARD_ROUTE_ACCESS_CLOSED,   /* the render node is there and does not open */
} CardRouteAccess;

typedef struct CardRouteFacts {
    CardRouteAccess access;
    char card[64];        /* the first primary node that opened for reading and writing ("" none) */
    char cardWhy[96];     /* why none did ("" one did) */
    int program;          /* the bridge program is installed */
    int sessionAnswers;   /* the session's Wayland socket answered */
    char videoAsked[24];  /* SDL_VIDEODRIVER or SDL_VIDEO_DRIVER's driver ("" none) */
    char chosen[12];      /* the Graphics API chosen ("" Automatic) */
    int haveGl, haveGles; /* the build links the backend */
} CardRouteFacts;

/* The APIs to check, in order, into apis (at most two; each "opengl" or
   "opengles"); the count.  0: the route is not tried, why says so ("" when
   the system is not ChromeOS's Linux: nothing to say).  Automatic checks
   OpenGL ES first and OpenGL only when that does not pass: ChromeOS draws
   the virtual device's pictures with OpenGL ES on its side, so the guest's
   OpenGL ES is the one its host carries whole, and a check costs a cold
   start of the renderer. */
int card_route_plan(const CardRouteFacts *f, const char *apis[2], char *why, size_t size);

/* 1 when the Graphics API chosen is the one reason the plan has nothing to
   check: with the same facts Automatic would have (its APIs into apis, the
   count into *n).  0 on Automatic, with a plan, and where Automatic would
   not try the route either. */
int card_route_choice_alone(const CardRouteFacts *f, const char *apis[2], int *n);

typedef enum CardRouteStep {
    CARD_ROUTE_STEP_NONE = 0,
    CARD_ROUTE_STEP_VIDEO,
    CARD_ROUTE_STEP_WINDOW,
    CARD_ROUTE_STEP_DEVICE,
    CARD_ROUTE_STEP_PRESENTED,
    CARD_ROUTE_STEP_RENDERER,
    CARD_ROUTE_STEP_MEASURED,
} CardRouteStep;

/* one check child's result (card_route_host.c fills it from the child's lines) */
typedef struct CardRouteCheck {
    char api[12];
    int x11;            /* through the bridge's X server (card_bridge_x.h) */
    int ran;            /* the child was started */
    CardRouteStep step; /* the last step it reached */
    char renderer[160]; /* the device's name ("" not reached) */
    int shown, of;      /* pictures presented and acknowledged, of those asked */
    double pictureMs;   /* a picture presented, median */
    int fillHave;       /* the fill test ran (gfx_fill.h) */
    double fillMs;      /* the test picture's time by the clock (0 is a time) */
    int fillOnly;       /* the usual path's measure: the fill test alone, no window shown */
    int sharesHave;     /* the two shares below were given */
    double layersMs;    /* its layers alone */
    double uploadsMs;   /* its texture uploads alone */
    double texaNs;      /* the rate card's textured pixel by the device's timer (0: none) */
    double shadeNs;     /* its shaded pixel, the same */
    double rendererMs;  /* the renderer's start */
    double secs;        /* the whole child */
    char fail[320];     /* its own failure text, or how it ended ("" neither) */
    char bridgeEnd[96]; /* how the bridge program ended after it ("" well, or none) */
} CardRouteCheck;

CardRouteStep card_route_step_of(const char *name);
const char *card_route_step_name(CardRouteStep s);

typedef enum CardRouteVerdict {
    CARD_ROUTE_USE = 1,
    CARD_ROUTE_NO_END,      /* the check did not run to its end */
    CARD_ROUTE_NO_DEVICE,   /* its renderer is the processor's, or has no name */
    CARD_ROUTE_NO_HOST,     /* the virtual device, its host drawing with the processor */
    CARD_ROUTE_NO_PICTURES, /* not every picture was presented */
    CARD_ROUTE_NO_FIGURE,   /* the fill test gave no time */
    CARD_ROUTE_NO_SLOWER,   /* slower than the processor path */
} CardRouteVerdict;

/* The first part needs the route's check alone: CARD_ROUTE_USE means "so
   far", and the caller then measures the processor path. */
CardRouteVerdict card_route_judge_first(const CardRouteCheck *route, int fakeChip, char *why,
                                        size_t size);
/* The whole judgement; base NULL or without a figure: the name alone
   decides, and why says that the processor path gave no time. */
CardRouteVerdict card_route_judge(const CardRouteCheck *route, const CardRouteCheck *base,
                                  int fakeChip, char *why, size_t size);

/* The X11 form of an API whose Wayland form (wayland) was accepted, for the
   window's frame (win_frame.h): used when it passes the same first
   judgement, is not slower than the processor path by the fill test, and
   shows a picture in no more than 25 ms (one refresh of a 60 Hz display
   waited for, not two) or 1.5 times what the Wayland form takes (five
   pictures are measured: less is their noise). */
CardRouteVerdict card_route_judge_x11(const CardRouteCheck *x, const CardRouteCheck *wayland,
                                      const CardRouteCheck *base, int fakeChip, char *why,
                                      size_t size);

/* The log's lines (without "window: route: "); each returns its length.
   - not tried: "not tried: <why>"
   - a check:   "check of OpenGL ES through the game's own window bridge on
                 /dev/dri/card0: reached <step>; renderer ...; 5 of 5
                 pictures presented, 16.7 ms a picture; the renderer's start
                 the fill test 3.20 ms by the clock; 5 of 5 pictures
                 presented, 16.7 ms a picture; the renderer's start 2.1 s;
                 by the device's own timer a textured pixel 0.41 ns, a
                 shaded pixel 0.12 ns; 12.3 s in all[; failed: ...][; its
                 bridge program ended ...]"
   - the processor path's the same with "on the usual path"
   - the verdict: "OpenGL ES through ... is in use: ..." or "... is not
     used: <why>; the start goes on as without it" */
size_t card_route_line_not_tried(const char *why, char *out, size_t size);
size_t card_route_line_check(const CardRouteCheck *c, const char *card, char *out, size_t size);
size_t card_route_line_verdict(const char *api, const char *card, CardRouteVerdict v,
                               const char *why, char *out, size_t size);
/* "OpenGL ES through the game's own window bridge on /dev/dri/card0": the
   route's name for the summary and performance lines */
size_t card_route_name(const char *api, const char *card, char *out, size_t size);
const char *card_route_api_pretty(const char *api);

/* --- the kept verdict (logs/card-route.txt) ------------------------------- */

typedef enum CardRouteMark {
    CARD_ROUTE_MARK_CHECKED = 0, /* judged, no start on it yet */
    CARD_ROUTE_MARK_STARTING,    /* a start on it is under way */
    CARD_ROUTE_MARK_UP,          /* the last start on it got through */
} CardRouteMark;

typedef enum CardRouteVerdictKept {
    CARD_ROUTE_API_UNKNOWN = 0, /* not judged in this Linux */
    CARD_ROUTE_API_USE,         /* accepted */
    CARD_ROUTE_API_NOT,         /* declined */
} CardRouteVerdictKept;

typedef struct CardRouteKeptApi {
    CardRouteVerdictKept verdict;
    char renderer[160]; /* its renderer at the check */
    char why[900];      /* the verdict's words */
    CardRouteMark mark;
    int x11;    /* its window is an X11 one (card_bridge_x.h), for the system's frame */
    int starts; /* starts on it in a row that counted (card_route_kept_counts), this
                   one included; 0 once one got through */
    int made;   /* the pipelines this (the last) start on it finished */
    int best;   /* the most an earlier start in the row finished */
    int lost;   /* this (the last) start lost the graphics device or hung the driver */
} CardRouteKeptApi;

typedef struct CardRouteKept {
    char key[400];           /* boot id, version, program's file, node, the fake: one line */
    CardRouteKeptApi api[2]; /* OpenGL ES, OpenGL (card_route_kept_api) */
    int missed;              /* starts in a row that could not look: the bridge program or the
                                check's process did not start or answer */
    char missedWhy[300];     /* the last one's words */
} CardRouteKept;

/* the API's own part ("opengles", "opengl"); NULL for any other name */
CardRouteKeptApi *card_route_kept_api(CardRouteKept *k, const char *api);
/* 1 when api is not used in this Linux again: declined, or its last
   CARD_ROUTE_STARTS_MAX starts all counted against it */
int card_route_kept_closed(const CardRouteKept *k, const char *api);

/* 1 when the last start on it did not get through and counts against it: it
   lost the device or hung, or it finished no pipeline that an earlier start
   in the row had not.  A start that got further, closed by the player or not,
   does not count: ChromeOS's side keeps what it compiled */
int card_route_kept_counts(const CardRouteKeptApi *a);
/* the kept starts of one API: a start on it begins (one more in a row where
   the last counts, else the first; the count is returned), and is over (so
   is the row) */
int card_route_kept_begin(CardRouteKeptApi *a);
/* a start on its X11 form met trouble there: that form is left alone, and the
   start is not counted, for it says nothing of the Wayland form, whose row
   begins anew */
void card_route_kept_x11_ended(CardRouteKeptApi *a);
void card_route_kept_up(CardRouteKeptApi *a);

/* how many starts on the route in a row may count against it
   (card_route_kept_counts) before it is left alone for this Linux: the start
   guard's own count for a Graphics API (start_guard.h) */
#define CARD_ROUTE_STARTS_MAX 2
/* how many starts in a row may miss (CardRouteKept.missed) before none
   looks again in this Linux */
#define CARD_ROUTE_MISSED_MAX 2

/* the key's line from its parts (program: path, size, time of its file) */
size_t card_route_key(const char *bootId, const char *version, const char *program,
                      long long programSize, long long programTime, const char *card, int fakeChip,
                      char *out, size_t size);
size_t card_route_kept_format(const CardRouteKept *k, char *out, size_t size);
/* 0, or -1 for a text that is not one (an older version's among them: one
   verdict for both APIs, checked again) */
int card_route_kept_parse(const char *text, CardRouteKept *k);

typedef enum CardRouteKeptUse {
    CARD_ROUTE_KEPT_CHECK = 0, /* nothing kept for this Linux and API: check now */
    CARD_ROUTE_KEPT_USE,       /* accepted before: start on it without a check */
    CARD_ROUTE_KEPT_NOT,       /* declined before, or CARD_ROUTE_STARTS_MAX starts on it in a
                                  row never came up */
} CardRouteKeptUse;

/* What a kept verdict (NULL: none) means for this start, whose key is key
   and whose plan is apis (n of them): USE when it accepted one of them that
   is not closed (*api: the first), NOT when every one of them is closed,
   CHECK otherwise (another Linux start, another version or bridge program,
   an API not yet judged: the check leaves out the closed ones).  why: the
   line's words for USE and NOT. */
CardRouteKeptUse card_route_kept_use(const CardRouteKept *k, const char *key,
                                     const char *const *apis, int n, const char **api, char *why,
                                     size_t size);

#endif /* ICO_PLATFORM_CARD_ROUTE_H */
