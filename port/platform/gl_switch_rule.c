/*
 * port/platform/gl_switch_rule.c
 *
 * The renderer switch's rules for OpenGL ES (gl_switch_rule.h).  Pure C.
 */
#include "gl_switch_rule.h"

#include <stdio.h>
#include <string.h>

static int isGl(const char *name)
{
    return name != NULL && (strcmp(name, "opengl") == 0 || strcmp(name, "opengles") == 0);
}

static int isEs(const char *name)
{
    return name != NULL && strcmp(name, "opengles") == 0;
}

const char *ico_gl_switch_refusal(const char *want, const char *running, uint32_t leftInDriver)
{
    if (leftInDriver == 0 || !isGl(want) || !isGl(running) || strcmp(want, running) == 0) {
        return NULL;
    }
    return isEs(want) ? "an OpenGL compile the driver never finished still holds the desktop "
                        "OpenGL library; OpenGL ES needs it unloaded (restart the game first)"
                      : "an OpenGL ES compile the driver never finished still holds the OpenGL "
                        "ES library; OpenGL needs it unloaded (restart the game first)";
}

double ico_gl_wait_limit_s(const char *name, double hangLimitS)
{
    if (!isEs(name) || hangLimitS <= 0.0) {
        return hangLimitS;
    }
    return hangLimitS > ICO_GLES_COMPILE_WALL_S ? hangLimitS : ICO_GLES_COMPILE_WALL_S;
}

unsigned ico_switch_watch_s(const char *name, double hangLimitS)
{
    if (!isEs(name)) {
        return ICO_SWITCH_WATCH_S;
    }
    const double limit =
        hangLimitS > 0.0 ? ico_gl_wait_limit_s(name, hangLimitS) : ICO_GLES_COMPILE_WALL_S;
    const unsigned watch = (unsigned)(limit + 0.999) + ICO_SWITCH_WATCH_MARGIN_S;
    return watch > ICO_SWITCH_WATCH_S ? watch : ICO_SWITCH_WATCH_S;
}

const char *ico_gles_start_fallback(const char *backend, int vulkanLinked, int chosen)
{
    return isEs(backend) && vulkanLinked && chosen ? "vulkan" : NULL;
}

const char *ico_auto_last_resort(int linuxDesktop, int chosen, int glesLinked, int glesTried,
                                 const char *failed)
{
    return linuxDesktop && !chosen && glesLinked && !glesTried && failed != NULL && !isEs(failed)
               ? "opengles"
               : NULL;
}

void ico_auto_walk_mark(IcoAutoWalk *w, const IcoAutoFacts *f, const char *name)
{
    if (w == NULL || f == NULL || name == NULL) {
        return;
    }
    for (int i = 0; i < f->n && i < 32; i++) {
        if (f->order[i] != NULL && strcmp(f->order[i], name) == 0) {
            w->tried |= 1u << i;
        }
    }
    if (isEs(name)) {
        w->glesTried = 1;
    }
}

const char *ico_auto_walk_next(IcoAutoWalk *w, const IcoAutoFacts *f, const char *failed,
                               int failedSoftware, const char **held)
{
    if (held != NULL) {
        *held = NULL;
    }
    if (w == NULL || f == NULL || f->chosen) {
        return NULL;
    }
    if (failed != NULL) {
        ico_auto_walk_mark(w, f, failed);
        if (failedSoftware && !w->final && w->passed[0] == '\0') {
            snprintf(w->passed, sizeof w->passed, "%s", failed);
        }
    }
    for (int i = 0; i < f->n && i < 32; i++) {
        if (w->tried & (1u << i)) {
            continue;
        }
        w->tried |= 1u << i;
        if (f->order[i] != NULL && (f->linked == NULL || f->linked(f->order[i]))) {
            return f->order[i];
        }
    }
    if (!w->glesTried) {
        const int esLinked = f->linked != NULL && f->linked("opengles");
        const char *last = ico_auto_last_resort(f->linuxDesktop, f->chosen, esLinked, 0,
                                                failed != NULL ? failed : "");
        if (last != NULL) {
            w->glesTried = 1;
            if (f->glesHeld == NULL) {
                return last;
            }
            if (held != NULL) {
                *held = f->glesHeld;
            }
        }
    }
    if (!w->final && w->passed[0] != '\0' && (f->linked == NULL || f->linked(w->passed))) {
        w->final = 1;
        return w->passed;
    }
    return NULL;
}

void ico_auto_walk_spent(IcoAutoWalk *w, uint64_t ns)
{
    if (w == NULL) {
        return;
    }
    w->failedTries++;
    w->spentNs += ns;
}

const char *ico_auto_walk_spent_text(const IcoAutoWalk *w, char *out, size_t n)
{
    if (out == NULL || n == 0) {
        return out;
    }
    if (w == NULL || w->failedTries == 0) {
        snprintf(out, n, "no try before it");
    } else {
        snprintf(out, n, "%u %s that did not start, %.2f s", w->failedTries,
                 w->failedTries == 1 ? "try" : "tries", (double)w->spentNs / 1e9);
    }
    return out;
}

int ico_auto_refuse_software(int linuxDesktop, int chosen, int final)
{
    return linuxDesktop && !chosen && !final;
}

int ico_gles_row_names(const char *const *all, int n, int verdict, const char *running,
                       const char **out)
{
    int k = 0;

    for (int i = 0; all != NULL && i < n; i++) {
        if (all[i] == NULL) {
            continue;
        }
        if (isEs(all[i]) && verdict != ICO_GLES_PROBE_CAN && !isEs(running)) {
            continue;
        }
        out[k++] = all[i];
    }
    return k;
}

/* the window kind a renderer needs: 1 an OpenGL one (SDL_WINDOW_OPENGL),
   0 another (Vulkan's SDL_WINDOW_VULKAN) */
static int glWindow(const char *name)
{
    return isGl(name);
}

int ico_window_reuse(int android, const char *running, const char *want)
{
    if (!android) {
        return ICO_WINDOW_NEW;
    }
    return glWindow(running) == glWindow(want) ? ICO_WINDOW_KEEP : ICO_WINDOW_RESTART;
}

int ico_window_display_only(const char *driver)
{
    return driver != NULL && (strcmp(driver, "kmsdrm") == 0 || strcmp(driver, "vivante") == 0);
}

IcoWindowPlace ico_window_start_place(const char *driver, int mode, int fullMode, int w, int h,
                                      int deskW, int deskH, const IcoDisplaySize *modes, int n)
{
    IcoWindowPlace p = {mode, w, h, ico_window_display_only(driver), 0};

    if (!p.displayOnly) {
        return p;
    }
    p.mode = fullMode;
    if (deskW > 0 && deskH > 0) {
        p.w = deskW;
        p.h = deskH;
    } else {
        for (int i = 0; modes != NULL && i < n; i++) {
            if (modes[i].w > 0 && modes[i].h > 0) {
                p.w = modes[i].w;
                p.h = modes[i].h;
                break;
            }
        }
    }
    p.changed = p.mode != mode || p.w != w || p.h != h;
    return p;
}

#define MARK_PROBING "probing "
#define MARK_UNANSWERED "unanswered "

/* text starts with prefix, then version, then ':' (unanswered), '\n' or
   the end: the same version only, never a longer label it begins */
static const char *markOf(const char *text, const char *prefix, const char *version)
{
    const size_t p = strlen(prefix), v = strlen(version);
    if (strncmp(text, prefix, p) != 0 || strncmp(text + p, version, v) != 0) {
        return NULL;
    }
    const char *end = text + p + v;
    return *end == '\0' || *end == '\n' || *end == '\r' || *end == ':' ? end : NULL;
}

int ico_gles_probe_mark(const char *text, const char *version, char *why, size_t n)
{
    if (why != NULL && n > 0) {
        why[0] = '\0';
    }
    if (text == NULL || version == NULL) {
        return ICO_GLES_MARK_PROBE;
    }
    if (markOf(text, MARK_PROBING, version) != NULL) {
        return ICO_GLES_MARK_ENDED;
    }
    if (strncmp(text, MARK_UNANSWERED, sizeof(MARK_UNANSWERED) - 1) == 0) {
        /* any version's: its run went on, nothing crashed */
        const char *r = strchr(text, ':');
        if (why != NULL && n > 0 && r != NULL) {
            r += r[1] == ' ' ? 2 : 1;
            snprintf(why, n, "%.*s", (int)strcspn(r, "\r\n"), r);
        }
        return ICO_GLES_MARK_RETRY;
    }
    return ICO_GLES_MARK_PROBE;
}

void ico_gles_probe_marker(char *out, size_t n, const char *version)
{
    snprintf(out, n, "%s%s\n", MARK_PROBING, version);
}

void ico_gles_probe_unanswered(char *out, size_t n, const char *version, const char *why)
{
    snprintf(out, n, "%s%s: %s\n", MARK_UNANSWERED, version, why);
}
