/*
 * port/platform/test/gl_switch_rule_test.c
 *
 * The renderer switch's rules for OpenGL ES (gl_switch_rule.h):
 *   refusal   a switch between OpenGL and OpenGL ES with a compile thread
 *             left inside the driver is refused, either way, with its
 *             words; none left, a switch to Vulkan, from Vulkan or to the
 *             kind running is not;
 *   limit     the compile wait's limit: OpenGL ES at least 60 s (the GPU
 *             hang limit when longer), the others the hang limit as it is,
 *             no limit (0) kept on every kind;
 *   watch     the switch's watch: 60 s for Vulkan and OpenGL; for OpenGL
 *             ES the compile limit and 30 s more (90 s under the default
 *             15 s hang limit and with no limit, 150 s under a 120 s one),
 *             always past the compile limit;
 *   start     a start on OpenGL ES that did not come up goes on with
 *             Vulkan where the build has it; no other renderer has a way
 *             back here (Automatic's own order is window_host.c's);
 *   wired     window_switch.c and window_host.c call each rule (read from
 *             the sources: the rules would pass with nobody using them).
 */
#include "../gl_switch_rule.h"
#include "../../test/ico_check.h"

#include <stdio.h>
#include <stdlib.h>

static void testRefusal(void)
{
    const char *why = ico_gl_switch_refusal("opengles", "opengl", 1);
    CHECK(why != NULL && strstr(why, "desktop OpenGL library") != NULL, "%s", why ? why : "-");
    why = ico_gl_switch_refusal("opengl", "opengles", 2);
    CHECK(why != NULL && strstr(why, "OpenGL ES library") != NULL, "%s", why ? why : "-");
    CHECK(ico_gl_switch_refusal("opengles", "opengl", 0) == NULL);
    CHECK(ico_gl_switch_refusal("vulkan", "opengl", 1) == NULL);
    CHECK(ico_gl_switch_refusal("opengles", "vulkan", 1) == NULL);
    CHECK(ico_gl_switch_refusal("opengles", "opengles", 1) == NULL);
    CHECK(ico_gl_switch_refusal("opengl", "opengl", 1) == NULL);
    CHECK(ico_gl_switch_refusal(NULL, "opengl", 1) == NULL);
}

static void testLimit(void)
{
    CHECK(ico_gl_wait_limit_s("opengles", 15.0) == ICO_GLES_COMPILE_WALL_S);
    CHECK(ICO_GLES_COMPILE_WALL_S == 60.0);
    CHECK(ico_gl_wait_limit_s("opengles", 120.0) == 120.0);
    CHECK(ico_gl_wait_limit_s("opengles", 0.0) == 0.0);
    CHECK(ico_gl_wait_limit_s("opengl", 15.0) == 15.0);
    CHECK(ico_gl_wait_limit_s("vulkan", 15.0) == 15.0);
    CHECK(ico_gl_wait_limit_s("opengl", 0.0) == 0.0);
}

static void testWatch(void)
{
    CHECK(ico_switch_watch_s("vulkan", 15.0) == 60u);
    CHECK(ico_switch_watch_s("opengl", 15.0) == ICO_SWITCH_WATCH_S);
    CHECK(ico_switch_watch_s("opengles", 15.0) == 90u, "%u", ico_switch_watch_s("opengles", 15.0));
    CHECK(ico_switch_watch_s("opengles", 0.0) == 90u);
    CHECK(ico_switch_watch_s("opengles", 120.0) == 150u);
    for (double h = 1.0; h < 400.0; h += 7.5) {
        CHECK((double)ico_switch_watch_s("opengles", h) >
                  ico_gl_wait_limit_s("opengles", h) + ICO_SWITCH_WATCH_MARGIN_S - 1.0,
              "hang %.1f s: watch %u s, limit %.1f s", h, ico_switch_watch_s("opengles", h),
              ico_gl_wait_limit_s("opengles", h));
    }
}

static void testStart(void)
{
    CHECK_STR(ico_gles_start_fallback("opengles", 1, 1), "vulkan");
    CHECK(ico_gles_start_fallback("opengles", 0, 1) == NULL);
    CHECK(ico_gles_start_fallback("vulkan", 1, 1) == NULL);
    CHECK(ico_gles_start_fallback("opengl", 1, 1) == NULL);
    CHECK(ico_gles_start_fallback(NULL, 1, 1) == NULL);
    /* an OpenGL ES Automatic reached last has no way back: Vulkan and
       OpenGL were tried before it (a way back would try Vulkan twice) */
    CHECK(ico_gles_start_fallback("opengles", 1, 0) == NULL);
}

/* Automatic on a Linux desktop: Vulkan, OpenGL, then OpenGL ES, once */
static void testAutoLastResort(void)
{
    /* after OpenGL did not start (Vulkan before it) */
    CHECK_STR(ico_auto_last_resort(1, 0, 1, 0, "opengl"), "opengles");
    /* after Vulkan, in a build without desktop OpenGL (linux-arm64 links
       both, but a build may not) */
    CHECK_STR(ico_auto_last_resort(1, 0, 1, 0, "vulkan"), "opengles");
    /* once a start: not again after OpenGL ES itself did not start */
    CHECK(ico_auto_last_resort(1, 0, 1, 1, "opengl") == NULL);
    CHECK(ico_auto_last_resort(1, 0, 1, 0, "opengles") == NULL);
    /* the player's choice is never replaced */
    CHECK(ico_auto_last_resort(1, 1, 1, 0, "opengl") == NULL);
    CHECK(ico_auto_last_resort(1, 1, 1, 0, "vulkan") == NULL);
    /* a build without OpenGL ES */
    CHECK(ico_auto_last_resort(1, 0, 0, 0, "opengl") == NULL);
    /* Windows, macOS, Android: never */
    CHECK(ico_auto_last_resort(0, 0, 1, 0, "opengl") == NULL);
    CHECK(ico_auto_last_resort(0, 0, 1, 0, "vulkan") == NULL);
    CHECK(ico_auto_last_resort(1, 0, 1, 0, NULL) == NULL);
#if defined(__linux__) && !defined(__ANDROID__)
    CHECK(ICO_LINUX_DESKTOP_BUILD == 1);
#else
    CHECK(ICO_LINUX_DESKTOP_BUILD == 0);
#endif
}

/* Android's one SDL window (it is never made again in the process): a
   switch of the same window kind keeps it; Vulkan <-> OpenGL ES is the
   restart's, never a destroy and create; desktops make a new one */
static void testReuse(void)
{
    CHECK(ico_window_reuse(1, "vulkan", "opengles") == ICO_WINDOW_RESTART);
    CHECK(ico_window_reuse(1, "opengles", "vulkan") == ICO_WINDOW_RESTART);
    CHECK(ico_window_reuse(1, "vulkan", "vulkan") == ICO_WINDOW_KEEP);
    CHECK(ico_window_reuse(1, "opengles", "opengles") == ICO_WINDOW_KEEP);
    CHECK(ico_window_reuse(0, "vulkan", "opengles") == ICO_WINDOW_NEW);
    CHECK(ico_window_reuse(0, "vulkan", "vulkan") == ICO_WINDOW_NEW);
    CHECK(ico_window_reuse(1, NULL, "opengles") == ICO_WINDOW_RESTART);
}

/* the Graphics API row: OpenGL ES only after the probe's CAN, or running */
static void testRow(void)
{
    static const char *const all[3] = {"vulkan", "opengles", "opengl"};
    const char *out[3];

    CHECK(ico_gles_row_names(all, 3, ICO_GLES_PROBE_PENDING, "vulkan", out) == 2);
    CHECK_STR(out[0], "vulkan");
    CHECK_STR(out[1], "opengl");
    CHECK(ico_gles_row_names(all, 3, ICO_GLES_PROBE_CANNOT, "vulkan", out) == 2);
    CHECK(ico_gles_row_names(all, 3, ICO_GLES_PROBE_NONE, "vulkan", out) == 2);
    CHECK(ico_gles_row_names(all, 3, ICO_GLES_PROBE_CAN, "vulkan", out) == 3);
    CHECK_STR(out[1], "opengles");
    CHECK(ico_gles_row_names(all, 3, ICO_GLES_PROBE_CANNOT, "opengles", out) == 3);
}

/* the probe's marker (window_gles_probe.c): a start of the same version
   that ended inside a probe is never probed again; a probe that only got
   no answer is tried again at the next start */
static void testProbeMark(void)
{
    char text[160], why[96];
    ico_gles_probe_marker(text, sizeof text, "v0.12.3");
    CHECK_STR(text, "probing v0.12.3\n");
    CHECK(ico_gles_probe_mark(text, "v0.12.3", why, sizeof why) == ICO_GLES_MARK_ENDED);
    CHECK(ico_gles_probe_mark("probing v0.12.3", "v0.12.3", why, sizeof why) ==
          ICO_GLES_MARK_ENDED);
    /* another version's marker, or a longer label it begins: probed */
    CHECK(ico_gles_probe_mark(text, "v0.12.4", why, sizeof why) == ICO_GLES_MARK_PROBE);
    CHECK(ico_gles_probe_mark("probing v0.12.3-rc2\n", "v0.12.3", why, sizeof why) ==
          ICO_GLES_MARK_PROBE);
    CHECK(ico_gles_probe_mark("probing v0.12.3\n", "v0.12.3-rc2", why, sizeof why) ==
          ICO_GLES_MARK_PROBE);
    ico_gles_probe_unanswered(text, sizeof text, "v0.12.3", "the driver did not answer in 10 s");
    CHECK_STR(text, "unanswered v0.12.3: the driver did not answer in 10 s\n");
    CHECK(ico_gles_probe_mark(text, "v0.12.3", why, sizeof why) == ICO_GLES_MARK_RETRY);
    CHECK_STR(why, "the driver did not answer in 10 s");
    CHECK(ico_gles_probe_mark(text, "v0.12.4", why, sizeof why) == ICO_GLES_MARK_RETRY);
    /* a kept verdict, nothing, no text */
    CHECK(ico_gles_probe_mark("ico-pc gles probe 1\nkey k\nverdict 1\n", "v0.12.3", why,
                              sizeof why) == ICO_GLES_MARK_PROBE);
    CHECK(ico_gles_probe_mark("", "v0.12.3", why, sizeof why) == ICO_GLES_MARK_PROBE);
    CHECK(ico_gles_probe_mark(NULL, "v0.12.3", why, sizeof why) == ICO_GLES_MARK_PROBE);
}

static char *slurp(const char *rel)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/%s", ICO_SOURCE_DIR, rel);
    FILE *f = fopen(path, "rb");
    if (f == NULL) {
        CHECK(0, "cannot read %s", path);
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *buf = n > 0 ? malloc((size_t)n + 1) : NULL;
    if (buf != NULL) {
        const size_t got = fread(buf, 1, (size_t)n, f);
        buf[got] = '\0';
    }
    fclose(f);
    return buf;
}

static void testWired(void)
{
    char *sw = slurp("port/platform/window_switch.c");
    char *host = slurp("port/platform/window_host.c");
    CHECK(sw != NULL && strstr(sw, "ico_gl_switch_refusal(") != NULL, "refusal not called");
    CHECK(sw != NULL && strstr(sw, "ico_gl_wait_limit_s(") != NULL, "limit not called");
    CHECK(sw != NULL && strstr(sw, "ico_switch_watch_s(") != NULL, "watch not called");
    CHECK(host != NULL && strstr(host, "ico_gles_start_fallback(") != NULL, "start not called");
    /* Automatic's last resort is the start's (window_fallback_backend), on
       the build's own answer, and both ways back pass the player's choice */
    CHECK(host != NULL &&
              strstr(host, "ico_auto_last_resort(ICO_LINUX_DESKTOP_BUILD, backendExplicit") != NULL,
          "the last resort is not called by the start");
    int chosenPassed = 0;
    for (const char *p = host;
         p != NULL && (p = strstr(p, "ico_gles_start_fallback(backend,")) != NULL; p++) {
        /* the call's last argument, wherever the formatter broke the line */
        const char *arg = strstr(p, "backendExplicit) != NULL");
        chosenPassed += arg != NULL && arg - p < 200;
    }
    CHECK(chosenPassed == 2, "the start's two ways back do not pass the choice (%d)", chosenPassed);
    /* the abort's path: on Android the reopen never destroys the window
       for a restart's switch, the page's host restarts, the start's way
       back for OpenGL ES restarts (not a second window) */
    CHECK(host != NULL && strstr(host, "keep == ICO_WINDOW_RESTART") != NULL,
          "the reopen does not refuse a restart's switch");
    int guarded = 0;
    for (const char *p = host; p != NULL && (p = strstr(p, "!ICO_ANDROID_BUILD")) != NULL; p++) {
        guarded++;
    }
    CHECK(guarded >= 2, "the start's two ways back make a second window on Android (%d)", guarded);
    CHECK(host != NULL && strstr(host, "window_gfx_start_result(") != NULL,
          "the start does not report to the trial");
    /* the trial start's countdown: opened by the way to it once the title's
       menu is up, never by the bare title request (it only masks) */
    char *tr = slurp("port/platform/window_gfx_restart.c");
    CHECK(tr != NULL && strstr(tr, "gfx_trial_resume_next(") != NULL &&
              strstr(tr, "ui_settings_graphics_open_page(") != NULL &&
              strstr(tr, "ui_settings_graphics_title_menu_up(") != NULL,
          "the trial start does not open the Graphics page once the title's menu is up");
    free(tr);
    CHECK(sw != NULL && strstr(sw, "return window_gfx_restart_begin(") != NULL,
          "the page's switch does not restart on Android");
    CHECK(sw != NULL && strstr(sw, "ico_window_reuse(ICO_ANDROID_BUILD, old, name)") != NULL,
          "the switch's backend call does not refuse a restart's switch");
    free(sw);
    free(host);
    /* the probe: its marker read through the rule at the start, and both
       ways it gets no answer (past the limit, no thread) replace the marker
       with an unanswered one (a crash marker left by them hid OpenGL ES for
       the rest of the version) */
    char *pr = slurp("port/platform/window_gles_probe.c");
    int unanswered = 0;
    for (const char *p = pr; p != NULL && (p = strstr(p, "ico_gles_probe_unanswered(")) != NULL;
         p++) {
        unanswered++;
    }
    CHECK(pr != NULL && strstr(pr, "ico_gles_probe_mark(") != NULL &&
              strstr(pr, "ico_gles_probe_marker(") != NULL,
          "the probe's marker is not read and written through the rule");
    CHECK(unanswered >= 2, "a probe with no answer leaves the crash marker (%d writes)",
          unanswered);
    free(pr);
}

int main(void)
{
    testRefusal();
    testLimit();
    testWatch();
    testStart();
    testAutoLastResort();
    testReuse();
    testRow();
    testProbeMark();
    testWired();
    return ico_check_summary("gl_switch_rule_test");
}
