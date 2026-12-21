/*
 * port/diagnose/dg_verdict.c
 *
 * The summary's decision table (dg_verdict.h).
 */
#include "dg_verdict.h"

#include "dg_child.h" /* dg_signal_name */

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* The processor's speed classes, from the textured fragment of the rate
   card (a shaded fragment when that was not measured).  The two machines
   measured with the game: a two-core i9 under llvmpipe, 47 ns textured and
   7.4 ns shaded, about 15 pictures a second in play; the Celeron N4500
   Chromebook of the ChromeOS report, 229 to 263 ns textured and 53 to 55 ns
   shaded, 3 to 4 (docs/port/DIAGNOSE.md, "Speed classes"). */
#define DG_TEXA_SLOW_NS 60.0
#define DG_TEXA_VERY_SLOW_NS 150.0
#define DG_SHADE_SLOW_NS 15.0
#define DG_SHADE_VERY_SLOW_NS 35.0

/* Two working rows of one kind (both on a chip, or both on the processor)
   whose costs are within this factor of the lowest are equals, and the
   game's own order decides between them.  The same row's textured fragment
   read 41.42, 41.57, 41.87 and 44.09 ns on Vulkan and 40.68, 41.01, 42.27
   and 42.30 ns on OpenGL in four runs on one machine (6.4 % and 4.0 % from
   lowest to highest), and Vulkan against OpenGL differed by 1.0 to 4.2 % in
   one run with either one ahead: with a plain "lower wins" the line read
   Vulkan in one run and OpenGL in the next.  10 % is above that spread and
   far below a difference that matters (the speed classes are 2.5 times
   apart). */
#define DG_PICK_MARGIN 1.10

static const char *const k_video[DG_VIDEOS] = {"x11", "wayland"};
static const char *const k_videoPretty[DG_VIDEOS] = {"X11", "Wayland"};
static const char *const k_api[DG_APIS] = {"vulkan", "opengl", "opengles"};
static const char *const k_apiPretty[DG_APIS] = {"Vulkan", "OpenGL", "OpenGL ES"};

const char *dg_video_name(int v)
{
    return v >= 0 && v < DG_VIDEOS ? k_video[v] : "?";
}

const char *dg_api_name(int a)
{
    return a >= 0 && a < DG_APIS ? k_api[a] : "?";
}

const char *dg_video_pretty(int v)
{
    return v >= 0 && v < DG_VIDEOS ? k_videoPretty[v] : "?";
}

const char *dg_api_pretty(int a)
{
    return a >= 0 && a < DG_APIS ? k_apiPretty[a] : "?";
}

static int works(const DgCombo *c)
{
    return c->ran && c->reached >= DG_STEP_PRESENTED;
}

void dg_verdict_check_timers(DgFacts *f)
{
    for (int v = 0; v < DG_VIDEOS; v++) {
        for (int a = 0; a < DG_APIS; a++) {
            DgCombo *c = &f->combo[v][a];
            c->timerSuspect = 0;
            if (!works(c) || c->software != 1 || c->texaNs <= 0.0 || c->rcTotalMs <= 0.0) {
                continue;
            }
            for (int v2 = 0; v2 < DG_VIDEOS; v2++) {
                for (int a2 = 0; a2 < DG_APIS; a2++) {
                    const DgCombo *o = &f->combo[v2][a2];
                    if (o == c || !works(o) || o->software != 1 || o->rcTotalMs <= 0.0) {
                        continue;
                    }
                    const int texa = o->texaNs > 5.0 * c->texaNs;
                    const int shade = c->shadeNs > 0.0 && o->shadeNs > 5.0 * c->shadeNs;
                    if ((texa || shade) && c->rcTotalMs > 0.5 * o->rcTotalMs) {
                        c->timerSuspect = 1;
                    }
                }
            }
        }
    }
}

const char *dg_speed_class(const DgCombo *c)
{
    if (c->software == 0) {
        return "a graphics chip";
    }
    if (c->timerSuspect) {
        return "the processor, speed unclear (its timer disagrees with its wall time)";
    }
    if (c->texaNs > 0.0) {
        return c->texaNs < DG_TEXA_SLOW_NS        ? "the processor, slow"
               : c->texaNs < DG_TEXA_VERY_SLOW_NS ? "the processor, very slow"
                                                  : "the processor, far too slow to play";
    }
    if (c->shadeNs > 0.0) {
        return c->shadeNs < DG_SHADE_SLOW_NS        ? "the processor, slow"
               : c->shadeNs < DG_SHADE_VERY_SLOW_NS ? "the processor, very slow"
                                                    : "the processor, far too slow to play";
    }
    return c->software == 1 ? "the processor, speed not measured" : "speed not measured";
}

/* the measure that orders working combinations: lower is quicker; a
   combination not measured sorts after the measured ones */
static double cost(const DgCombo *c)
{
    if (c->timerSuspect) {
        return 1e11;
    }
    if (c->texaNs > 0.0) {
        return c->texaNs;
    }
    if (c->shadeNs > 0.0) {
        return c->shadeNs * (DG_TEXA_SLOW_NS / DG_SHADE_SLOW_NS);
    }
    return 1e12;
}

int dg_verdict_pick(const DgFacts *f, int *video, int *api)
{
    int best = -1, bv = -1, ba = -1;
    double low = 0.0;
    /* the game's own orders: Vulkan, OpenGL, OpenGL ES; on ChromeOS Wayland
       first, elsewhere X11 first */
    const int vorder[DG_VIDEOS] = {f->cros ? DG_VIDEO_WAYLAND : DG_VIDEO_X11,
                                   f->cros ? DG_VIDEO_X11 : DG_VIDEO_WAYLAND};
    /* the best kind there is (a chip before the processor) and its lowest
       cost */
    for (int v = 0; v < DG_VIDEOS; v++) {
        for (int a = 0; a < DG_APIS; a++) {
            const DgCombo *c = &f->combo[v][a];
            if (!works(c)) {
                continue;
            }
            const int chip = c->software == 0;
            const double k = cost(c);
            if (chip > best || (chip == best && k < low)) {
                best = chip;
                low = k;
            }
        }
    }
    /* the first in the game's orders within the margin of that cost: two
       rows a measurement's spread apart are equals, so the same system gets
       the same line from every run */
    for (int a = 0; a < DG_APIS && bv < 0; a++) {
        for (int i = 0; i < DG_VIDEOS && bv < 0; i++) {
            const int v = vorder[i];
            const DgCombo *c = &f->combo[v][a];
            if (works(c) && (c->software == 0) == best && cost(c) <= low * DG_PICK_MARGIN) {
                bv = v;
                ba = a;
            }
        }
    }
    if (video != NULL) {
        *video = bv;
    }
    if (api != NULL) {
        *api = ba;
    }
    return best;
}

typedef struct Out {
    char *p;
    size_t cap, at;
} Out;

#if defined(__GNUC__)
__attribute__((format(printf, 2, 3)))
#endif
static void put(Out *o, const char *fmt, ...)
{
    if (o->cap == 0 || o->at + 1 >= o->cap) {
        return;
    }
    va_list ap;
    va_start(ap, fmt);
    const int n = vsnprintf(o->p + o->at, o->cap - o->at, fmt, ap);
    va_end(ap);
    if (n > 0) {
        o->at = o->at + (size_t)n < o->cap ? o->at + (size_t)n : o->cap - 1;
    }
}

static const char *step_failed_at(DgStep reached)
{
    switch (reached) {
    case DG_STEP_NONE:
        return "the window system's start";
    case DG_STEP_VIDEO:
        return "the window";
    case DG_STEP_WINDOW:
        return "the graphics device";
    case DG_STEP_DEVICE:
        return "the first pictures";
    case DG_STEP_PRESENTED:
        return "the game's renderer (its shaders)";
    case DG_STEP_RENDERER:
        return "the draw test";
    case DG_STEP_MEASURED:
        break;
    }
    return "nothing";
}

size_t dg_combo_words(const DgCombo *c, char *out, size_t size)
{
    Out o = {out, size, 0};
    if (size == 0) {
        return 0;
    }
    out[0] = '\0';
    if (!c->ran) {
        put(&o, "not run%s%s", c->failWords[0] != '\0' ? ": " : "", c->failWords);
        return o.at;
    }
    if (works(c)) {
        put(&o, "works, %s", dg_speed_class(c));
        if (c->device[0] != '\0') {
            put(&o, " (%s)", c->device);
        }
        if (c->texaNs > 0.0) {
            put(&o, "; a textured pixel %.2f ns", c->texaNs);
        }
        if (c->shadeNs > 0.0) {
            put(&o, "; a shaded pixel %.2f ns", c->shadeNs);
        }
        if (c->presentMs > 0.0) {
            put(&o, "; an empty picture %.1f ms", c->presentMs);
        }
        if (c->rcTotalMs > 0.0) {
            put(&o, "; the draw test %.1f s", c->rcTotalMs / 1000.0);
        }
        if (c->reached < DG_STEP_MEASURED) {
            put(&o, "; then failed at %s", step_failed_at(c->reached));
            if (c->failWords[0] != '\0') {
                put(&o, ": %s", c->failWords);
            }
        }
        return o.at;
    }
    put(&o, "fails at %s", step_failed_at(c->reached));
    if (c->failWords[0] != '\0') {
        put(&o, ": %s", c->failWords);
    }
    return o.at;
}

/* the window systems' state: 1 a window opened, 0 not; how each failed */
static int video_opens(const DgFacts *f, int v)
{
    for (int a = 0; a < DG_APIS; a++) {
        if (f->combo[v][a].ran && f->combo[v][a].reached >= DG_STEP_WINDOW) {
            return 1;
        }
    }
    return 0;
}

static const DgCombo *video_failure(const DgFacts *f, int v)
{
    for (int a = 0; a < DG_APIS; a++) {
        if (f->combo[v][a].ran && f->combo[v][a].reached < DG_STEP_WINDOW) {
            return &f->combo[v][a];
        }
    }
    return NULL;
}

/* " Linux has been running for about 40 h 6 min; a setting changed since
   then is not in force." ("" when the uptime was not read): the plain fact,
   since ChromeOS reads its settings for Linux when Linux starts */
static void put_running(const DgFacts *f, Out *o)
{
    char up[48];
    if (dg_uptime_words(f->upS, up, sizeof up) > 0) {
        put(o, " Linux has been running for %s; a setting changed since then is not in force.", up);
    }
}

static void cause_no_chip(const DgFacts *f, Out *o)
{
    if (!f->driDir || !f->nodeExists) {
        if (f->cros) {
            put(o,
                "Cause: no graphics device: Linux has no /dev/dri/renderD128, so ChromeOS is not "
                "giving Linux the graphics chip. This is ChromeOS's setting, outside Linux: "
                "chrome://flags#crostini-gpu-support set to Enabled, then the Chromebook turned "
                "off and on again: ChromeOS reads the setting when Linux starts, and the Restart "
                "button on that page restarts Chrome only, with Linux still running.");
            put_running(f, o);
            put(o, "\n");
        } else {
            put(o, "Cause: no graphics device: there is no /dev/dri/renderD128 on this system%s.\n",
                f->linuxVm ? " (a virtual machine that gives Linux no graphics device)" : "");
        }
        return;
    }
    if (!f->nodeOpens) {
        if (f->openErr == EACCES && f->nodeMode != 0 && (f->nodeMode & 0066) == 0) {
            put(o,
                "Cause: the graphics device does not open: /dev/dri/renderD128 may be opened by "
                "its owner alone (its mode %04o: neither its group %s nor other users may open "
                "it).\n",
                f->nodeMode & 07777, f->nodeGroup[0] != '\0' ? f->nodeGroup : "(unnamed)");
        } else if (f->openErr == EACCES && f->holdsKnown && !f->holds && !f->listed) {
            put(o,
                "Cause: the graphics device does not open: /dev/dri/renderD128 belongs to the "
                "group %s and this user is not in it%s.\n",
                f->nodeGroup[0] != '\0' ? f->nodeGroup : "(unnamed)",
                f->cros ? " (ChromeOS makes the Linux user without that group)" : "");
        } else if (f->openErr == EACCES && f->holdsKnown && !f->holds && f->listed) {
            put(o,
                "Cause: the graphics device does not open: the user was added to its group %s, "
                "but %s).\n",
                f->nodeGroup[0] != '\0' ? f->nodeGroup : "(unnamed)",
                f->cros ? "Linux has not started again since (turn the Chromebook off and on again"
                        : "this user has not logged in again since (log out and in again, or "
                          "restart the computer");
        } else {
            put(o,
                "Cause: the graphics device does not open: /dev/dri/renderD128 refused it (%s)%s.\n",
                strerror(f->openErr),
                f->holdsKnown && f->holds ? ", though this user holds its group" : "");
        }
        return;
    }
    put(o, "Cause: the graphics device opens%s%s%s, but no graphics API draws on it",
        f->drmDriver[0] != '\0' ? " (its driver: " : "", f->drmDriver,
        f->drmDriver[0] != '\0' ? ")" : "");
    if (strcmp(f->drmDriver, "virtio_gpu") == 0 && f->virgl == 0 && f->venus != 1) {
        put(o, ": the virtual graphics device offers no 3D to Linux (neither virgl for OpenGL nor "
               "Venus for Vulkan), so Mesa draws with the processor");
    } else if (f->driverWords[0] != '\0') {
        put(o, ": the graphics driver said: %s", f->driverWords);
    } else {
        put(o, ": the graphics libraries chose the processor without a word (the detail below "
               "has every API's lines)");
    }
    put(o, ".\n");
}

const char *dg_bridge_unit_name(int which)
{
    return which == DG_BRIDGE_WL ? "sommelier@0.service" : "sommelier-x@0.service";
}

void dg_unit_parse(const char *text, DgUnit *u)
{
    memset(u, 0, sizeof *u);
    u->restarts = -1;
    for (const char *p = text; p != NULL && *p != '\0';) {
        const size_t len = strcspn(p, "\n");
        const char *eq = memchr(p, '=', len);
        if (eq != NULL) {
            const int klen = (int)(eq - p), vlen = (int)(len - (size_t)klen - 1);
            const char *v = eq + 1;
            if (klen == 9 && strncmp(p, "LoadState", 9) == 0) {
                u->asked = 1;
                u->loaded = vlen == 6 && strncmp(v, "loaded", 6) == 0;
            } else if (klen == 11 && strncmp(p, "ActiveState", 11) == 0) {
                u->asked = 1;
                snprintf(u->active, sizeof u->active, "%.*s", vlen, v);
            } else if (klen == 8 && strncmp(p, "SubState", 8) == 0) {
                snprintf(u->sub, sizeof u->sub, "%.*s", vlen, v);
            } else if (klen == 6 && strncmp(p, "Result", 6) == 0) {
                snprintf(u->result, sizeof u->result, "%.*s", vlen, v);
            } else if (klen == 9 && strncmp(p, "NRestarts", 9) == 0 && vlen > 0 && v[0] >= '0' &&
                       v[0] <= '9') {
                u->restarts = 0;
                for (int i = 0; i < vlen && v[i] >= '0' && v[i] <= '9' && u->restarts < 100000000;
                     i++) {
                    u->restarts = u->restarts * 10 + (v[i] - '0');
                }
            }
        }
        p += len;
        if (*p == '\n') {
            p++;
        }
    }
}

/* a unit that is not doing its work: failed, ended with a result other than
   success, or being started again and again */
static int unit_failed(const DgUnit *u)
{
    if (!u->asked || !u->loaded) {
        return 0;
    }
    return strcmp(u->active, "failed") == 0 ||
           (strcmp(u->active, "inactive") == 0 && u->result[0] != '\0' &&
            strcmp(u->result, "success") != 0) ||
           (strcmp(u->active, "activating") == 0 && u->restarts > 0);
}

/* "1 process", "3 processes" */
static void put_procs(Out *o, int n)
{
    put(o, "%d process%s", n, n == 1 ? "" : "es");
}

/* ChromeOS: what is known of the window bridge inside Linux (sommelier), one
   sentence, the first that holds ("" nothing known).  A new fact about the
   bridge (another probe's result) gets its sentence here, in the order of
   what it settles. */
static void bridge_words(const DgFacts *f, Out *o)
{
    const DgUnit *wl = &f->bridge[DG_BRIDGE_WL], *x = &f->bridge[DG_BRIDGE_X];
    const int answered = wl->asked && x->asked;
    int said = 0;
    for (int k = 0; k < DG_BRIDGE_UNITS; k++) {
        const DgUnit *u = &f->bridge[k];
        if (!unit_failed(u)) {
            continue;
        }
        put(o, "%s %s is not running: its state is %s%s%s%s%s",
            said ? ";" : " ChromeOS's window bridge for Linux has failed: its service",
            dg_bridge_unit_name(k), u->active, u->sub[0] != '\0' ? " (" : "", u->sub,
            u->sub[0] != '\0' ? ")" : "", u->result[0] != '\0' ? ", its result " : "");
        put(o, "%s", u->result);
        if (u->restarts > 0) {
            put(o, ", started again %d time%s by itself", u->restarts, u->restarts == 1 ? "" : "s");
        }
        said = 1;
    }
    if (said) {
        put(o, ".");
        return;
    }
    if (f->bridgeProcsHeld > 0) {
        if (f->bridgeProcs == 1) {
            put(o, " ChromeOS's window bridge for Linux (sommelier) is held: its one process is "
                   "stopped or ended without being collected.");
        } else {
            put(o,
                " ChromeOS's window bridge for Linux (sommelier) is held: %d of its %d processes "
                "%s stopped or ended without being collected.",
                f->bridgeProcsHeld, f->bridgeProcs, f->bridgeProcsHeld == 1 ? "is" : "are");
        }
        return;
    }
    if (f->bridgeProcs > 0 && wl->asked && wl->loaded && strcmp(wl->active, "active") == 0) {
        put(o,
            " ChromeOS's window bridge for Linux (sommelier) is running but does not answer: "
            "its service %s is %s (%s)",
            dg_bridge_unit_name(DG_BRIDGE_WL), wl->active, wl->sub[0] != '\0' ? wl->sub : "?");
        if (x->asked && x->loaded) {
            put(o, ", %s is %s (%s)", dg_bridge_unit_name(DG_BRIDGE_X), x->active,
                x->sub[0] != '\0' ? x->sub : "?");
        }
        put(o, ", and %d of its processes %s there.", f->bridgeProcs,
            f->bridgeProcs == 1 ? "is" : "are");
        return;
    }
    if (f->bridgeProcs > 0) {
        /* a process with no service seen running it */
        put(o, " ChromeOS's window bridge for Linux (sommelier) is running (");
        put_procs(o, f->bridgeProcs);
        if (answered && !wl->loaded && !x->loaded) {
            put(o, "), and this Linux has no services for it (sommelier@0, sommelier-x@0).");
        } else if (wl->asked && wl->loaded) {
            put(o, "), and its service %s is %s (%s).", dg_bridge_unit_name(DG_BRIDGE_WL),
                wl->active[0] != '\0' ? wl->active : "?", wl->sub[0] != '\0' ? wl->sub : "?");
        } else {
            /* no systemctl here, or its user manager gave no answer */
            put(o, "), and Linux's service manager gave no answer about its services.");
        }
        return;
    }
    if (answered && !wl->loaded && !x->loaded && !f->bridgeFiles) {
        put(o, " This Linux has no services of ChromeOS's window bridge (sommelier@0, "
               "sommelier-x@0): there is none to start again by itself.");
        return;
    }
    if (f->bridgeProcs == 0) {
        put(o, " No process of ChromeOS's window bridge for Linux (sommelier) is running.");
    }
}

int dg_verdict_session_stalled(const DgFacts *f)
{
    int wlSilent = f->wlAnswer == DG_ANSWER_SILENT;
    for (int v = 0; v < DG_VIDEOS; v++) {
        if (video_opens(f, v)) {
            return 0;
        }
    }
    for (int a = 0; a < DG_APIS; a++) {
        const DgCombo *c = &f->combo[DG_VIDEO_WAYLAND][a];
        wlSilent |= c->ran && c->reached == DG_STEP_NONE && c->endLimit;
    }
    return f->xSocket == DG_SOCK_DEAD || (f->wlSocket == DG_SOCK_ANSWERS && wlSilent);
}

size_t dg_uptime_words(double seconds, char *out, size_t size)
{
    Out o = {out, size, 0};
    if (size == 0) {
        return 0;
    }
    out[0] = '\0';
    if (seconds < 1.0) {
        return 0;
    }
    const unsigned long long s = (unsigned long long)seconds;
    const unsigned long long min = (s + 30) / 60; /* to the nearest minute */
    if (s < 60) {
        put(&o, "%llu s", s);
    } else if (min < 60) {
        put(&o, "about %llu min", min);
    } else {
        put(&o, "about %llu h %llu min", min / 60, min % 60);
    }
    return o.at;
}

size_t dg_window_words(const DgWindowFacts *w, char *out, size_t size)
{
    Out o = {out, size, 0};
    char on[48] = "";
    if (size == 0) {
        return 0;
    }
    out[0] = '\0';
    if (w->driver[0] != '\0') {
        const char *pretty = strcmp(w->driver, "x11") == 0       ? "X11"
                             : strcmp(w->driver, "wayland") == 0 ? "Wayland"
                                                                 : w->driver;
        snprintf(on, sizeof on, " on %s", pretty);
    }
    if (!w->started) {
        put(&o, "not started");
    } else if (w->alive) {
        switch (w->mark) {
        case DG_WINDOW_MARK_SHOWN:
            put(&o, "shown%s", on);
            break;
        case DG_WINDOW_MARK_WINDOW:
            put(&o, "its window was made%s, but no picture of it was presented", on);
            break;
        case DG_WINDOW_MARK_VIDEO:
            put(&o, "not shown: the window system started%s, but its window was not made", on);
            break;
        case DG_WINDOW_MARK_NONE:
            put(&o, "never shown: the window system's start had not returned by the check's end%s",
                w->ended ? " (its process was ended by the check)" : "");
            break;
        default:
            put(&o, "its process is running; whether a window is shown is not known");
            break;
        }
    } else if (w->exitStatus < 0) {
        put(&o, "%s: ended by %s",
            w->mark >= DG_WINDOW_MARK_SHOWN ? "was shown" : "no picture of it was presented",
            dg_signal_name(w->sig));
    } else if (w->mark >= DG_WINDOW_MARK_SHOWN) {
        put(&o, "was shown%s, then closed (status %d)", on, w->exitStatus);
    } else if (w->mark == DG_WINDOW_MARK_UNKNOWN) {
        put(&o, "did not open or was closed (status %d)", w->exitStatus);
    } else {
        put(&o, "did not open: %s (status %d)",
            w->mark == DG_WINDOW_MARK_NONE    ? "no window system started"
            : w->mark == DG_WINDOW_MARK_VIDEO ? "its window was not made"
                                              : "its drawing did not start",
            w->exitStatus);
    }
    return o.at;
}

/* The session's window system does not answer: what was found, and what is
   known of it (dg_verdict_session_stalled).

   On ChromeOS the cause is known from ChromeOS's own source, not from a run
   on a Chromebook, and the words say "known", never "tried":
   - the flags page's Restart button restarts Chrome inside the session
     ("On Chrome OS be less intrusive and restart inside the user session",
     https://chromium.googlesource.com/chromium/src/+/HEAD/chrome/browser/ui/webui/flags/flags_ui_handler.cc);
   - Linux keeps running through that (the virtual machines' service stops
     with the session, "stop on stopping ui", not with Chrome:
     https://chromium.googlesource.com/chromiumos/platform2/+/HEAD/vm_tools/init/vm_concierge.conf);
   - Linux's one window path is a Wayland socket made once, when the virtual
     machine starts, whose other side lives in the Chrome process and is not
     made again after Chrome restarts
     (https://chromium.googlesource.com/chromiumos/platform2/+/HEAD/vm_tools/concierge/vm_wl_interface.cc,
     https://chromium.googlesource.com/chromium/src/+/HEAD/chrome/browser/ash/guest_os/public/guest_os_wayland_server.cc).
   So the socket still takes connections and nobody answers them, which is
   the pattern found, and only a new start of the virtual machine makes a
   new one.  The summary names the Chromebook turned off and on again and
   nothing done inside Linux. */
static void cause_stalled(const DgFacts *f, Out *o)
{
    char up[48];
    const int xDead = f->xSocket == DG_SOCK_DEAD;
    int wlSilent = f->wlAnswer == DG_ANSWER_SILENT;
    for (int a = 0; a < DG_APIS; a++) {
        const DgCombo *c = &f->combo[DG_VIDEO_WAYLAND][a];
        wlSilent |= c->ran && c->reached == DG_STEP_NONE && c->endLimit;
    }
    wlSilent = wlSilent && f->wlSocket == DG_SOCK_ANSWERS;
    put(o, "Cause: %s:%s%s%s.",
        f->cros ? (f->bridgeOwn == 5
                       ? "Linux's part of ChromeOS's window service for Linux apps (its window "
                         "bridge) has stopped answering, so no Linux app can open a window "
                         "through it"
                       : "ChromeOS's window service for Linux apps has stopped answering, so no "
                         "Linux app can open a window")
                : "the window system of this session has stopped answering, so no window can "
                  "open",
        xDead ? " the X display's socket refuses or is missing" : "", xDead && wlSilent ? ";" : "",
        wlSilent ? " the Wayland socket takes a connection, but the compositor does not answer"
                 : "");
    if (f->cros) {
        bridge_words(f, o); /* in the cause's own line */
        /* the check's own bridge instance (dg_main.c bridge_own): whether
           ChromeOS itself answers a new one */
        if (f->bridgeOwn == 3 || f->bridgeOwn == 4) {
            put(o,
                " A new bridge instance started by this check got no answer from ChromeOS "
                "either%s.",
                f->bridgeOwn == 4 ? " (its connection was closed)" : "");
        } else if (f->bridgeOwn == 5) {
            put(o, " A new bridge instance started by this check did get ChromeOS's answer%s.",
                f->bridgeOwnVideo == 1
                    ? ", and the window system started through it"
                    : (f->bridgeOwnVideo == 0 ? ", but the window system did not start through it"
                                              : ""));
        } else if (f->bridgeOwn == 2) {
            put(o, " A new bridge instance could not be started by this check.");
        }
    }
    put(o, "\n");
    (void)dg_uptime_words(f->upS, up, sizeof up);
    if (f->cros && f->bridgeOwn == 5) {
        /* ChromeOS answers: Linux's own bridge services are what stopped */
        put(o, "What is known: ChromeOS itself answers a new window bridge, so it is Linux's own "
               "bridge services that have stopped. The game (v0.12.7 and later) starts a bridge "
               "of its own in this case and should open its window; if it does not, please "
               "attach its log with this report.");
        if (up[0] != '\0') {
            put(o, " Linux has been running for %s.", up);
        }
        put(o, " Nothing below can be judged before a window opens.\n");
        return;
    }
    if (f->cros) {
        put(o, "What is known: this happens after Chrome was restarted while Linux kept running "
               "(for example by the Restart button on chrome://flags): ChromeOS makes its side "
               "of the window service once, when Linux starts. It comes back when the "
               "Chromebook is turned off and on again; then run this check again.");
        if (up[0] != '\0') {
            put(o, " Linux has been running for %s.", up);
        }
        put(o, " Nothing below can be judged before a window opens.\n");
        return;
    }
    put(o, "Try this first: log out and in again, or restart the computer, then run this check "
           "again.");
    if (up[0] != '\0') {
        put(o, " This system has been running for %s.", up);
    }
    put(o, " Whether that cures it is not known until it is tried; nothing below can be judged "
           "before a window opens.\n");
}

static void window_line(const DgFacts *f, Out *o)
{
    put(o, "Window systems:");
    for (int v = 0; v < DG_VIDEOS; v++) {
        const DgCombo *bad = video_failure(f, v);
        put(o, " %s %s", dg_video_pretty(v), video_opens(f, v) ? "opens a window" : "fails");
        if (!video_opens(f, v) && bad != NULL) {
            if (bad->endSig != 0 || bad->endLimit) {
                put(o, " (%s)", bad->failWords);
            } else if (bad->failWords[0] != '\0') {
                put(o, " (%s)", bad->failWords);
            }
        } else if (!video_opens(f, v)) {
            put(o, " (not tried)");
        }
        put(o, "%s", v + 1 < DG_VIDEOS ? ";" : ".\n");
    }
}

size_t dg_verdict_text(const DgFacts *f, char *out, size_t size)
{
    Out o = {out, size, 0};
    int v = -1, a = -1;
    if (size == 0) {
        return 0;
    }
    out[0] = '\0';
    const int pick = dg_verdict_pick(f, &v, &a);
    if (pick >= 0) {
        const DgCombo *c = &f->combo[v][a];
        put(&o, "Use: %s with the %s window system (Options > Graphics > Graphics API: %s).\n",
            dg_api_pretty(a), dg_video_pretty(v), dg_api_pretty(a));
        if (f->cros && f->bridgeOwnUsed) {
            /* the session's bridge gave no answer; the rows are the game's
               own way through (win_bridge.h) */
            put(&o, "Window service: Linux's part of ChromeOS's window service for Linux apps "
                    "(its window bridge) gave no answer.");
            bridge_words(f, &o);
            put(&o, " ChromeOS itself answers: the Wayland rows here went through a window "
                    "bridge that this check started for itself, as the game (v0.12.7 and later) "
                    "does by itself. Other Linux apps may open no window until the Chromebook "
                    "is turned off and on again.\n");
        }
        if (pick == 1) {
            put(&o, "Graphics chip: reachable, through %s on %s (%s).\n", dg_api_pretty(a),
                dg_video_pretty(v), c->device[0] != '\0' ? c->device : "its name not read");
            /* the APIs that draw with the processor where another reaches the chip */
            for (int k = 0; k < DG_APIS; k++) {
                const DgCombo *ck = &f->combo[v][k];
                if (k != a && works(ck) && ck->software == 1) {
                    put(&o,
                        "Note: %s on %s draws with the processor here (%s); %s reaches the "
                        "chip.\n",
                        dg_api_pretty(k), dg_video_pretty(v),
                        ck->device[0] != '\0' ? ck->device : "a software renderer",
                        dg_api_pretty(a));
                }
            }
        } else {
            put(&o,
                "Graphics chip: NOT reachable: every graphics API that works draws with the "
                "processor (%s), which is %s.\n",
                c->device[0] != '\0' ? c->device : "a software renderer", dg_speed_class(c));
            cause_no_chip(f, &o);
        }
        /* an API that fails where the window system opens a window */
        for (int vv = 0; vv < DG_VIDEOS; vv++) {
            if (!video_opens(f, vv)) {
                continue;
            }
            for (int k = 0; k < DG_APIS; k++) {
                const DgCombo *ck = &f->combo[vv][k];
                if (ck->ran && !works(ck)) {
                    char w[400];
                    (void)dg_combo_words(ck, w, sizeof w);
                    put(&o, "Note: %s on %s %s.\n", dg_api_pretty(k), dg_video_pretty(vv), w);
                }
            }
        }
    } else {
        int anyWindow = 0;
        for (int k = 0; k < DG_VIDEOS; k++) {
            anyWindow |= video_opens(f, k);
        }
        put(&o, "Use: nothing here: no window system and graphics API presented a picture.\n");
        if (dg_verdict_session_stalled(f)) {
            cause_stalled(f, &o);
        } else if (!anyWindow) {
            put(&o, "Cause: the window system fails: no window opened on X11 or Wayland%s.\n",
                f->videoAsked ? " (SDL_VIDEODRIVER or SDL_VIDEO_DRIVER is set in the environment)"
                              : "");
        } else {
            put(&o, "Cause: a window opens, but every graphics API failed on it:");
            for (int k = 0; k < DG_APIS; k++) {
                char w[400];
                const int vv = video_opens(f, DG_VIDEO_WAYLAND) && f->cros ? DG_VIDEO_WAYLAND
                               : video_opens(f, DG_VIDEO_X11)              ? DG_VIDEO_X11
                                                                           : DG_VIDEO_WAYLAND;
                (void)dg_combo_words(&f->combo[vv][k], w, sizeof w);
                put(&o, " %s: %s%s", dg_api_pretty(k), w, k + 1 < DG_APIS ? ";" : ".\n");
            }
        }
        if (!f->driDir || !f->nodeExists || !f->nodeOpens) {
            cause_no_chip(f, &o);
        }
    }
    window_line(f, &o);
    return o.at;
}
