/*
 * port/platform/start_guard.h
 *
 * Starts that end before their first picture (issue 243).  On a Chromebook
 * with ChromeOS's GPU setting for Linux on, two v0.12.6 starts ended inside
 * SDL's video start-up on the X11 driver (after "SDL revision", before
 * "window: video: SDL's x11 video driver"), with no word, and the game
 * never opened.  Whatever the cause, the next start must not do the same
 * thing again and again.
 *
 * Where a start ends is read from the previous run's last-run.txt (its
 * phase "starting: <the start's last step>" and its end), the start's own
 * step lines naming the display driver and the Graphics API:
 *
 *   START_GUARD_STEP_DISPLAY   "window: start: opening the display with
 *                              SDL's <driver> video driver first (...)"
 *   "window: start: creating the <api> window" and "window: start:
 *   starting the renderer on <api> (...)"
 *
 * The counts live in logs/start-ends.txt (start_guard_parse, _format),
 * beside the start-up activity file; never in the settings.  Deleting it
 * forgets them.
 *
 * The rules:
 *  - The display: a start that ended inside the display's start-up (on
 *    any end: without a word, a signal, an exit(), a crash; or still
 *    running there, start_guard_classify's stillRunning) makes the next
 *    start try each video driver of its order in a child process first
 *    (Linux: this program again with START_GUARD_PROBE_ENV set; nothing of
 *    the game runs there: SDL's video start-up and a hidden window, then
 *    the child ends), at most START_GUARD_PROBE_S seconds each; the first
 *    driver whose child answers goes first.  Two such ends in a row on the
 *    same driver put the other driver first even without a probe's
 *    answer.  A start that then reaches its first picture on the other
 *    driver keeps it first ("display_worked") until that driver ends two
 *    starts in a row in its turn.
 *  - The order before those rules: ChromeOS's Linux environment
 *    (gpu_access_linux.h's marks) "wayland,x11", ChromeOS's own choice;
 *    every other Linux desktop "x11,wayland" as before (video_start.c).
 *  - The Graphics API: two starts in a row that ended while the window or
 *    the renderer was being made on the same API make the next start use
 *    the next API of the build's order (Vulkan, OpenGL, OpenGL ES on
 *    Linux), whether the player chose that API or Automatic did; it stays
 *    passed over ("renderer_avoid") until the player applies a Graphics
 *    API in Options > Graphics (start_guard_forget_renderer).  The start
 *    says so in the log and on screen.
 *
 * The parts here are pure (tested with fakes); start_guard_host.c reads
 * and writes the files, checks whether the previous run is still running
 * (Linux /proc), quotes its log's last lines, and runs the probes.
 */
#ifndef ICO_PLATFORM_START_GUARD_H
#define ICO_PLATFORM_START_GUARD_H

#include <stdbool.h>
#include <stddef.h>

#include "last_run.h"

/* the probe child's variable (its value: the video driver to try) */
#define START_GUARD_PROBE_ENV "ICO_DISPLAY_PROBE"
/* one probe's limit, seconds */
#define START_GUARD_PROBE_S 8
/* the step line before SDL's video start-up (window_host.c) */
#define START_GUARD_STEP_DISPLAY "window: start: opening the display with SDL's "
/* the child's answer on its standard output */
#define START_GUARD_PROBE_OK "ico display probe: ok "
/* the state file in the logs folder */
#define START_GUARD_FILE "start-ends.txt"
#define START_GUARD_NAME_MAX 16

typedef enum {
    START_AT_NONE = 0, /* not an end inside the start (or nothing known) */
    START_AT_DISPLAY,  /* inside the display's start-up */
    START_AT_RENDERER, /* while the window or the renderer was being made */
} StartAt;

typedef struct {
    StartAt at;
    char name[START_GUARD_NAME_MAX]; /* the driver or the API */
    int passed; /* the run got past its start (a picture, or a clean end): counts reset */
    int known;  /* there was a previous run to read */
} StartEnd;

typedef struct {
    char displayName[START_GUARD_NAME_MAX];
    int displayCount;
    char rendererName[START_GUARD_NAME_MAX];
    int rendererCount;
    char displayWorked[START_GUARD_NAME_MAX];
    char rendererAvoid[START_GUARD_NAME_MAX];
} StartGuardState;

/* Where the previous run ended (f NULL: nothing known).  stillRunning: the
   previous process is still there (start_guard_host.c), counted as an end
   at its phase. */
void start_guard_classify(const LastRunFacts *f, int stillRunning, StartEnd *out);
/* logs/start-ends.txt's text; unknown lines are skipped.  0 */
int start_guard_parse(const char *text, StartGuardState *s);
size_t start_guard_format(const StartGuardState *s, char *out, size_t size);
/* The previous end into the counts */
void start_guard_count(StartGuardState *s, const StartEnd *e);
/* The display order for this start: cros 1 on ChromeOS's Linux
   environment; probe[0], probe[1]: the base order's two drivers' probe
   answers (1 answered, 0 failed, -1 not run).  out gets "wayland,x11" or
   "x11,wayland"; why one line in plain words.  Returns 1 when the order
   differs from the base order. */
int start_guard_display_order(int cros, const StartGuardState *s, const int probe[2], char *out,
                              size_t outSize, char *why, size_t whySize);
/* The base order: "wayland,x11" on ChromeOS, "x11,wayland" elsewhere */
const char *start_guard_base_order(int cros);
/* Whether the display probes run at this start (an end in the display's
   start-up last time) */
int start_guard_display_probe_wanted(const StartGuardState *s);
/* The API this start uses instead of backend (have: the build's APIs in
   Automatic's order, n of them), NULL to keep it; why one line.  Also
   records the avoid mark in s when the count reached two. */
const char *start_guard_renderer(const char *backend, StartGuardState *s, const char *const *have,
                                 int n, char *why, size_t whySize);
/* "Vulkan", "OpenGL", "OpenGL ES", "Direct3D 12", "Direct3D 11", "X11",
   "Wayland" (the name itself for any other) */
const char *start_guard_pretty(const char *name);
/* /proc/<pid>/stat's text: its state letter and start time (clock ticks
   after the boot), 0; -1 unreadable */
int start_guard_stat_fields(const char *stat, char *state, unsigned long long *startTicks);
/* The last n lines (at most) of text, joined with " | " into out (blank
   lines left out); returns the lines taken */
int start_guard_tail_lines(const char *text, size_t len, int n, char *out, size_t size);

/* The session's sockets, for the line before SDL's video start-up (issue
   243: a start right after ChromeOS restarted may find the display, the
   Wayland bridge or the session bus not there yet).  Each fills out with a
   path ("" when the value names none this file checks: a TCP display, an
   address that is not a unix socket) and returns 0; -1 for a value not
   understood.  *abstract: 1 for a Linux abstract socket name (no file). */
/* DISPLAY ":0", ":0.0", "unix:1" -> "/tmp/.X11-unix/X0"; a host name before
   the colon (TCP) -> "" */
int start_guard_x_socket(const char *display, char *out, size_t size);
/* WAYLAND_DISPLAY "wayland-0" under runtimeDir, or an absolute path */
int start_guard_wayland_socket(const char *waylandDisplay, const char *runtimeDir, char *out,
                               size_t size);
/* DBUS_SESSION_BUS_ADDRESS "unix:path=/run/user/1000/bus" or
   "unix:abstract=/tmp/dbus-XXXX,guid=..." (the first of a ';' list) */
int start_guard_dbus_socket(const char *address, char *out, size_t size, int *abstract);

/* --- The run's own (start_guard_host.c sets; diag_host.c calls) --------- */

/* called once at the run's first picture */
void start_guard_set_first_picture_fn(void (*fn)(void));
void start_guard_first_picture(void);

/* start_guard_host.c (the window build) */
/* At the window's start, after exit_info_begin and ico_gpu_access_start:
   reads the counts, logs what it finds.  cros: ChromeOS's Linux. */
void start_guard_begin(const char *logsDir, int cros);
/* One line before SDL's video start-up (Linux): DISPLAY, WAYLAND_DISPLAY,
   XDG_RUNTIME_DIR, XDG_SESSION_TYPE, DBUS_SESSION_BUS_ADDRESS, the
   SDL_VIDEODRIVER and SDL_VIDEO_DRIVER requests, whether each socket is
   there and takes a connection (opened and closed at once), and how long
   Linux has been up with its boot id. */
void start_guard_session_line(void);
/* window_host.c's two calls (desktop): at the start, before the backend is
   made, start_guard_begin with the logs folder and ChromeOS's mark, then the
   Graphics API to use (backend, or the next one after two ends; have says
   which this build links); and SDL's video start in place of
   ico_video_start("window"): the session line, the order, the step, the
   start and the hand-over of SIGINT and SIGTERM. */
/* The display's start limit in seconds (0 off): a start whose SDL video start
   has not returned by then logs it, marks last-run.txt's end and ends, so
   the next start tests the drivers (Linux).  main_host.c sets the watchdog's
   start limit. */
void start_guard_set_display_limit(unsigned seconds);
const char *start_guard_window_begin(const char *backend, bool (*have)(const char *name));
bool start_guard_video_start(void);
/* the order for ico_video_start_orders (probes run here when wanted) */
const char *start_guard_video_order(void);
/* the API to use instead of backend, NULL to keep it (logged) */
const char *start_guard_backend(const char *backend, const char *const *have, int n);
/* the driver and API this start came up with (before the first picture) */
void start_guard_up(const char *driver, const char *backend);
/* the player applied an API in Options > Graphics */
void start_guard_forget_renderer(void);
/* the probe child's whole run (main_host.c main, START_GUARD_PROBE_ENV
   set): its exit status */
int start_guard_probe_child_main(void);

#endif /* ICO_PLATFORM_START_GUARD_H */
