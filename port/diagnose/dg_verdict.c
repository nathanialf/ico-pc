/*
 * port/diagnose/dg_verdict.c
 *
 * The summary's decision table (dg_verdict.h).
 */
#include "dg_verdict.h"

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
    double bc = 0.0;
    /* the game's own orders break ties: Vulkan, OpenGL, OpenGL ES; on
       ChromeOS Wayland first, elsewhere X11 first */
    const int vorder[DG_VIDEOS] = {f->cros ? DG_VIDEO_WAYLAND : DG_VIDEO_X11,
                                   f->cros ? DG_VIDEO_X11 : DG_VIDEO_WAYLAND};
    for (int a = 0; a < DG_APIS; a++) {
        for (int i = 0; i < DG_VIDEOS; i++) {
            const int v = vorder[i];
            const DgCombo *c = &f->combo[v][a];
            if (!works(c)) {
                continue;
            }
            const int chip = c->software == 0;
            const double k = cost(c);
            if (best < 0 || chip > best || (chip == best && k < bc)) {
                best = chip;
                bc = k;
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

static void cause_no_chip(const DgFacts *f, Out *o)
{
    if (!f->driDir || !f->nodeExists) {
        if (f->cros) {
            put(o,
                "Cause: no graphics device: Linux has no /dev/dri/renderD128, so ChromeOS is not "
                "giving Linux the graphics chip. This is ChromeOS's setting, outside Linux "
                "(chrome://flags#crostini-gpu-support, then restart the Chromebook).\n");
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
                "but Linux has not started again since (Shut down Linux, then start it again).\n",
                f->nodeGroup[0] != '\0' ? f->nodeGroup : "(unnamed)");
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
        if (!anyWindow) {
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
