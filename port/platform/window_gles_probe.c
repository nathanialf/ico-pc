/*
 * port/platform/window_gles_probe.c
 *
 * The OpenGL ES probe at the start (window_gfx_restart.h, gles_probe.h): on
 * a thread of its own, never the window's or a game fiber, so a driver
 * that takes long holds nothing; given GLES_PROBE_LIMIT_S to answer, after
 * which OpenGL ES stays off the Graphics API row for the run (the thread is
 * left to end by itself; nothing waits for it).  Gentle: one small
 * context, no drawing, once per driver (the cache, gles-probe.txt in the
 * logs folder, keyed by the driver's libraries).  A start that ended during
 * a probe (a driver that crashed in it) leaves the cache's "probing" line,
 * and no later start of the same build probes again: OpenGL ES stays off the
 * row, said in the line.  A probe that got no answer (past the limit, or no
 * thread) replaces that line with an "unanswered" one, and the next start
 * probes again (gl_switch_rule.h ico_gles_probe_mark).
 */
#include "window_gfx_restart.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>

#include "gl_switch_rule.h"
#include "gles_probe.h"
#include "host_config.h"
#include "host_fs.h"
#include "ico_version.h"
#include "rhi.h"

/* the probe's answer awaited this long (a driver that hangs in it keeps
   OpenGL ES off the row for the run; the start is never held) */
#define GLES_PROBE_LIMIT_S 10u

static struct {
    SDL_AtomicInt done; /* 1: res holds the answer */
    int started, said, verdict;
    Uint64 t0;
    GlesProbeResult res, cache;
    int haveCache;
} s_pr;

static int cache_path(char *out, size_t n)
{
    char logs[ICO_PATH_MAX];

    return ico_host_logs_dir(logs, sizeof(logs)) == 0 &&
                   ico_path_join(out, n, logs, GLES_PROBE_CACHE) == 0
               ? 0
               : -1;
}

/* the cache's text, "" when none */
static void cache_text(char *text, size_t n)
{
    char path[ICO_PATH_MAX + 32];
    FILE *f;
    size_t got = 0;

    text[0] = '\0';
    if (cache_path(path, sizeof(path)) == 0 && (f = ico_fopen(path, "rb")) != NULL) {
        got = fread(text, 1, n - 1, f);
        fclose(f);
    }
    text[got] = '\0';
}

static void cache_write(const char *text)
{
    char path[ICO_PATH_MAX + 32], tmp[ICO_PATH_MAX + 40];
    FILE *f;
    int ok;

    if (cache_path(path, sizeof(path)) != 0) {
        return;
    }
    snprintf(tmp, sizeof(tmp), "%s.new", path);
    if ((f = ico_fopen(tmp, "wb")) == NULL) {
        return;
    }
    ok = fwrite(text, 1, strlen(text), f) == strlen(text);
    ok = ico_fsync(f) == 0 && ok;
    ok = fclose(f) == 0 && ok;
    if (!ok || ico_rename_replace(tmp, path) != 0) {
        (void)ico_remove(tmp);
    }
}

int window_gles_probe_cached(char *line, unsigned n)
{
    static char text[GLES_PROBE_TEXT + GLES_PROBE_KEY + 128];
    GlesProbeResult r;

    cache_text(text, sizeof(text));
    if (gles_probe_cache_parse(text, &r) != 0) {
        snprintf(line, n, "no verdict kept");
        return ICO_GLES_PROBE_PENDING;
    }
    snprintf(line, n, "%.400s", r.line);
    return r.verdict;
}

static int SDLCALL probe_thread(void *user)
{
    (void)user;
    (void)gles_probe_run(&s_pr.res, s_pr.haveCache ? &s_pr.cache : NULL);
    SDL_SetAtomicInt(&s_pr.done, 1);
    return 0;
}

void window_gles_probe_start(void)
{
    static char text[GLES_PROBE_TEXT + GLES_PROBE_KEY + 128];
    SDL_Thread *th;
    int listed = 0;

    if (s_pr.started) {
        return;
    }
    s_pr.started = 1;
    s_pr.verdict = ICO_GLES_PROBE_PENDING;
    for (uint32_t i = 0; rhi_backend_name(i) != NULL; i++) {
        listed |= strcmp(rhi_backend_name(i), "opengles") == 0;
    }
    if (!listed || rhi_backend() == RHI_BACKEND_OPENGL_ES) {
        /* not in this build, or running (its own start judged it) */
        s_pr.said = 1;
        return;
    }
    cache_text(text, sizeof(text));
    char why[160];
    const int mark = ico_gles_probe_mark(text, ICO_VERSION_LABEL, why, sizeof(why));
    if (mark == ICO_GLES_MARK_ENDED) {
        s_pr.verdict = ICO_GLES_PROBE_NONE;
        s_pr.said = 1;
        fprintf(stderr,
                "window: OpenGL ES on this device: not probed: a start of this build ended "
                "while it probed (%s); OpenGL ES is not listed\n",
                GLES_PROBE_CACHE);
        return;
    }
    if (mark == ICO_GLES_MARK_RETRY) {
        fprintf(stderr,
                "window: OpenGL ES on this device: the probe of a start before got no answer "
                "(%s): probed again\n",
                why[0] != '\0' ? why : "no reason kept");
    }
    s_pr.haveCache = gles_probe_cache_parse(text, &s_pr.cache) == 0;
    ico_gles_probe_marker(text, sizeof(text), ICO_VERSION_LABEL);
    cache_write(text);
    SDL_SetAtomicInt(&s_pr.done, 0);
    s_pr.t0 = SDL_GetTicks();
    th = SDL_CreateThread(probe_thread, "gles_probe", NULL);
    if (th == NULL) {
        s_pr.verdict = ICO_GLES_PROBE_NONE;
        s_pr.said = 1;
        fprintf(stderr,
                "window: OpenGL ES on this device: no context: no thread for the probe "
                "(%s); OpenGL ES is not listed this run, and the next start probes again\n",
                SDL_GetError());
        ico_gles_probe_unanswered(text, sizeof(text), ICO_VERSION_LABEL, "no thread for the probe");
        cache_write(text);
        return;
    }
    SDL_DetachThread(th);
    fprintf(stderr,
            "window: OpenGL ES on this device: probing on a thread of its own (an off-screen "
            "context; %u s at most)%s\n",
            GLES_PROBE_LIMIT_S, s_pr.haveCache ? "; a verdict is kept for a driver" : "");
}

int window_gles_probe_verdict(void)
{
    return s_pr.verdict;
}

int window_gles_probe_pump(void)
{
    static char text[GLES_PROBE_TEXT + GLES_PROBE_KEY + 128];
    char why[64];

    if (!s_pr.started || s_pr.said) {
        return 0;
    }
    if (!SDL_GetAtomicInt(&s_pr.done)) {
        if (SDL_GetTicks() - s_pr.t0 > (Uint64)GLES_PROBE_LIMIT_S * 1000u) {
            s_pr.said = 1;
            s_pr.verdict = ICO_GLES_PROBE_NONE;
            fprintf(stderr,
                    "window: OpenGL ES on this device: no context: the driver did not answer in "
                    "%u s; OpenGL ES is not listed this run, and the next start probes again\n",
                    GLES_PROBE_LIMIT_S);
            snprintf(why, sizeof(why), "the driver did not answer in %u s", GLES_PROBE_LIMIT_S);
            ico_gles_probe_unanswered(text, sizeof(text), ICO_VERSION_LABEL, why);
            cache_write(text);
        }
        return 0;
    }
    s_pr.said = 1;
    s_pr.verdict = s_pr.res.verdict;
    fprintf(stderr, "window: OpenGL ES on this device: %s (%.1f ms%s; %s)\n", s_pr.res.line,
            s_pr.res.ms, s_pr.res.cached ? ", the verdict kept for this driver" : "",
            s_pr.verdict == ICO_GLES_PROBE_CAN ? "listed in Options > Graphics"
                                               : "not listed in Options > Graphics");
    if (s_pr.res.key[0] != '\0' && gles_probe_cache_format(&s_pr.res, text, sizeof(text)) == 0) {
        cache_write(text);
    } else {
        cache_write(""); /* no key: nothing kept, the next start probes again */
    }
    return s_pr.verdict == ICO_GLES_PROBE_CAN;
}
