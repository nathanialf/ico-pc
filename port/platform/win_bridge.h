/*
 * port/platform/win_bridge.h
 *
 * ChromeOS's window service for Linux apps, asked before SDL's video start
 * (issue 243).  On a Chromebook the game's window goes through ChromeOS's
 * window bridge (sommelier: a Wayland socket "wayland-0" from the user
 * service sommelier@0, and Xwayland under sommelier-x@0 for DISPLAY :0),
 * which opens one connection per Linux app to a Wayland socket that
 * ChromeOS makes once, when Linux's virtual machine starts.  A reporter's
 * Chromebook was in this state: DISPLAY :0's socket refused, wayland-0 took
 * a connection and the compositor never answered, so SDL's video start
 * waited the 30 s display start limit and the run ended with advice.
 *
 * What ChromeOS's sources say of that state (read at chromium HEAD; not run
 * on a Chromebook):
 *  - The Restart button of chrome://flags restarts Chrome inside the user's
 *    session ("On Chrome OS be less intrusive and restart inside the user
 *    session", chrome/browser/ui/webui/flags/flags_ui_handler.cc), and the
 *    Linux virtual machine keeps running through it (vm_concierge stops
 *    with the ui job only: vm_tools/init/vm_concierge.conf).
 *  - The virtual machine's one Wayland socket is bound by concierge when
 *    the machine starts and handed to Chrome, which keeps the server for it
 *    in its own memory (vm_tools/concierge/vm_wl_interface.cc,
 *    chrome/browser/ash/guest_os/public/guest_os_wayland_server.cc);
 *    nothing makes that server again after Chrome restarts, while
 *    concierge's copy of the listening socket keeps taking connections that
 *    nobody answers.
 *    https://chromium.googlesource.com/chromium/src/+/HEAD/chrome/browser/ui/webui/flags/flags_ui_handler.cc
 *    https://chromium.googlesource.com/chromiumos/platform2/+/HEAD/vm_tools/concierge/vm_wl_interface.cc
 *    https://chromium.googlesource.com/chromium/src/+/HEAD/chrome/browser/ash/guest_os/public/guest_os_wayland_server.cc
 *  - sommelier's parent instance starts one peer process per client, each
 *    with its own connection to ChromeOS (sommelier.cc sl_run_parent), so
 *    in that state every Linux app's window start hangs, not the game's
 *    alone, and no process inside Linux can reach another compositor: only
 *    a new start of the virtual machine makes a new socket (the Chromebook
 *    turned off and on again).
 *    https://chromium.googlesource.com/chromiumos/platform2/+/HEAD/vm_tools/sommelier/sommelier.cc
 *
 * So the game cannot cure that state.  What it does, on ChromeOS's Linux
 * environment only (gpu_access_linux.h's marks), automatically and logged:
 *  1. Asks the session's Wayland socket for its globals over a plain
 *     socket with a limit (win_bridge_probe_wayland: wl_display.get_registry
 *     and .sync written by hand, any answer counts; no library that could
 *     wait for good), and DISPLAY's socket for its connection setup
 *     (win_bridge_probe_x).
 *  2. Decides (win_bridge_decide, pure):
 *       the Wayland socket answers            -> the start as before;
 *       it does not, the X server answers     -> X11 alone;
 *       neither, and sommelier is installed   -> a window bridge of the
 *         game's own: "sommelier --parent --socket=ico-pc-wl-<pid>" as a
 *         child with the user's rights (what sommelier@0 runs, on another
 *         socket name; no service is touched, no other app's window), asked
 *         the same way; when it answers WAYLAND_DISPLAY names it for this
 *         run and Wayland goes first.  This covers a bridge whose services
 *         have ended or never started while ChromeOS itself answers; it
 *         cannot help in the state above (shown with real sommelier and
 *         weston standing in for ChromeOS: docs/port/PLATFORM_DIAGNOSTICS.md);
 *       nothing answers, and ChromeOS gave the game's own bridge no
 *       answer either or the Wayland socket took a connection without
 *       answering (SDL's start would wait its 30 s limit; Debian's SDL
 *       3.2.10 ended with SIGSEGV on a socket that closes at once)
 *                                             -> the run ends at once with
 *         what was found (win_bridge_fail_words) in the log and on the
 *         Terminal, and last-run.txt's end "ended by ..." which the start
 *         rule does not count (start_guard.h);
 *       any other case                        -> the start as before (SDL
 *         fails by itself and the box says why).
 *  3. The child is ended and collected at the run's end (atexit) and by the
 *     kernel when the game ends any other way (PR_SET_PDEATHSIG); its
 *     socket files are removed, and those of an earlier run that could not
 *     (a pid no longer there) at the next start.
 *
 * The pure parts are tested with made-up facts, the child handling with
 * fake bridge programs (port/platform/test/win_bridge_test.c); the
 * diagnostic runs the same probes as rows of its report (port/diagnose).
 */
#ifndef ICO_PLATFORM_WIN_BRIDGE_H
#define ICO_PLATFORM_WIN_BRIDGE_H

#include <stddef.h>

/* the session's Wayland socket's limit, milliseconds */
#define WIN_BRIDGE_PROBE_MS 4000
/* the limit of each probe after it (the X display, the game's own bridge):
   in the replica an answer took 0.04 s at most, and the three limits
   together are the time a start with no window service takes to say so */
#define WIN_BRIDGE_NEXT_MS 2000
/* The private bridge's socket: waited for until it takes a connection or
   the program ends, whichever comes first (asked every 20 ms), so a slow
   or busy machine costs the time its start takes and no more; this is only
   the ceiling for a program that stays alive and never makes one,
   milliseconds.  (In the replica the socket was there after 0.02 s; a
   3 s ceiling was missed once by a helper under an address sanitizer on a
   busy disk.) */
#define WIN_BRIDGE_START_MS 15000
/* the private bridge's socket name: this head and the game's pid */
#define WIN_BRIDGE_SOCKET_HEAD "ico-pc-wl-"
/* the program sommelier@.service runs (cros-sommelier's unit file:
   "ExecStart=/usr/bin/sommelier", the same file for the container and for
   the Linux without one,
   https://chromium.googlesource.com/chromiumos/containers/cros-container-guest-tools/+/HEAD/cros-sommelier/sommelier@.service) */
#define WIN_BRIDGE_PROGRAM "/usr/bin/sommelier"
/* every place the program can be, in the order looked at (NULL-ended): the
   unit's, the folder ChromeOS shares its own programs into Linux through
   (the same package's BUILD links sommelier.elf there, and the unit's
   failure notifier runs from it), and a system's own build */
#define WIN_BRIDGE_PROGRAM_PLACES                                                                  \
    {WIN_BRIDGE_PROGRAM, "/opt/google/cros-containers/bin/sommelier", "/usr/local/bin/sommelier",  \
     NULL}
/* The first of those places (under root: "" or NULL the system's, a test's
   made-up tree otherwise) that holds a program this user may run: its path
   in out and 1, else 0 with out "". */
int win_bridge_program_find(const char *root, char *out, size_t size);
/* last-run.txt's end for a run ended by the probes ("ended by": exit_info.c) */
#define WIN_BRIDGE_END_WORDS "ended by the window service's check: it does not answer"

typedef enum {
    WB_SOCK_NOT_SET = 0, /* the variable names none */
    WB_SOCK_MISSING,     /* no socket file */
    WB_SOCK_REFUSES,     /* connect() fails */
    WB_SOCK_SILENT,      /* took the connection, no answer in the limit */
    WB_SOCK_ENDS,        /* took the connection and closed it unanswered */
    WB_SOCK_ANSWERS,
} WbSock;

typedef enum {
    WB_PRIV_NOT_TRIED = 0,
    WB_PRIV_NO_PROGRAM,  /* sommelier is not installed */
    WB_PRIV_NOT_STARTED, /* it ended, or its socket never appeared */
    WB_PRIV_SILENT,      /* its socket took a connection, no answer */
    WB_PRIV_ENDS,        /* its socket closed the connection unanswered */
    WB_PRIV_ANSWERS,
} WbPrivate;

typedef enum {
    WB_ACT_NONE = 0, /* the start as before */
    WB_ACT_X11,      /* X11 alone: the Wayland socket does not answer, the X server does */
    WB_ACT_PRIVATE,  /* try a window bridge of the game's own */
    WB_ACT_FAIL,     /* end now with the words: no window can open */
} WbAction;

typedef struct {
    int cros;       /* ChromeOS's Linux environment */
    int asked;      /* SDL_VIDEODRIVER or SDL_VIDEO_DRIVER names a driver */
    WbSock wayland; /* win_bridge_probe_wayland on the session's socket */
    WbSock x;       /* win_bridge_probe_x on DISPLAY's socket */
    int program;    /* sommelier is installed */
    WbPrivate priv; /* the game's own bridge, once tried */
} WbFacts;

/* What to do with the facts.  Before the private bridge was tried (priv
   WB_PRIV_NOT_TRIED) it may return WB_ACT_PRIVATE; called again with its
   result it returns NONE (it answers: the caller uses it; or it could not
   be started and SDL's own start fails at once) or FAIL. */
WbAction win_bridge_decide(const WbFacts *f);
/* "answers", "takes a connection but gives no answer", "closes the
   connection without an answer", "refuses a connection", "is missing",
   "is not set" */
const char *win_bridge_sock_words(WbSock s);
const char *win_bridge_private_words(WbPrivate p);
/* The log's one line: what was asked, found and done.  wl, display: the
   variables' values (NULL not set); secs: the probes' time.  Returns the
   length. */
size_t win_bridge_line(const WbFacts *f, WbAction done, const char *wl, const char *display,
                       double secs, char *out, size_t size);
/* The Terminal's lines for WB_ACT_FAIL and for the display start limit on
   ChromeOS: what was found, what is known of it, where the log is (logs
   NULL or "": none) and the issue tracker.  No step that stops Linux. */
size_t win_bridge_fail_words(const WbFacts *f, const char *logs, char *out, size_t size);
/* What is known of a window service that does not answer on ChromeOS, one
   paragraph (the log's line, the box, the Terminal) */
#define WIN_BRIDGE_KNOWN                                                                           \
    "ChromeOS's window service for Linux apps is not answering, so no Linux app can open a "       \
    "window. This is known to happen after Chrome was restarted while Linux was running (for "     \
    "example by the Restart button on chrome://flags). It comes back when the Chromebook is "      \
    "turned off and on again. If it stays after that, please attach the log at "                   \
    "github.com/nathanialf/ico-pc/issues."
/* A stale socket name "ico-pc-wl-<pid>" (or with ".lock"): the pid, -1 for
   any other name */
long win_bridge_name_pid(const char *name);

/* --- Linux (elsewhere: WB_SOCK_NOT_SET, -1, nothing) ---------------------- */

/* Asks the Wayland socket at path for its globals; *secs (may be NULL) the
   time taken. */
WbSock win_bridge_probe_wayland(const char *path, int limitMs, double *secs);
/* Asks the X display's socket at path ("/tmp/.X11-unix/X0": its abstract
   name first, then the file) for its connection setup with no
   authorization: any answer, a refusal for the missing authorization
   included, is ANSWERS.  A socket that takes the connection says nothing of
   the server behind it: Xwayland makes its socket before it has reached its
   own window system, and waits there for good when that one is silent. */
WbSock win_bridge_probe_x(const char *path, int limitMs, double *secs);
/* A unix socket takes a connection: ANSWERS, REFUSES or MISSING.  abstract
   1: a Linux abstract name (no file). */
WbSock win_bridge_probe_connect(const char *path, int abstract);
/* Starts program (NULL: the one win_bridge_program_find finds) as "<program> --parent
   --socket=<head><pid> ..." with runtimeDir as its XDG_RUNTIME_DIR, waits
   for its socket (WIN_BRIDGE_START_MS) and asks it (limitMs).  The result;
   why one line.  On WB_PRIV_ANSWERS the child stays (win_bridge_name) until
   win_bridge_stop, the run's end, or the game's end by any other way; on
   any other result it is ended and collected before the return. */
WbPrivate win_bridge_start(const char *program, const char *runtimeDir, int limitMs, char *why,
                           size_t whySize);
/* That ceiling for the starts after this call (ms; 0: WIN_BRIDGE_START_MS
   again).  For the tests, whose helper that never makes a socket would
   otherwise cost the whole ceiling. */
void win_bridge_start_ceiling(int ms);
/* the running bridge's socket name ("" none) and pid (-1 none) */
const char *win_bridge_name(void);
long win_bridge_pid(void);
/* Ends and collects the child, removes its socket files (also at exit) */
void win_bridge_stop(void);
/* Removes socket files of earlier runs whose process is gone; the count */
int win_bridge_sweep(const char *runtimeDir);

#endif /* ICO_PLATFORM_WIN_BRIDGE_H */
