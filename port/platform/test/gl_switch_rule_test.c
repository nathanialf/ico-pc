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
 *   walk      Automatic's walk (issue 243): a Vulkan that did not start
 *             (its first swapchain or its device) goes on to OpenGL, then
 *             OpenGL ES; a software Vulkan with OpenGL on a chip takes
 *             OpenGL; every API software ends on Vulkan with software
 *             allowed; OpenGL ES held: back to the software OpenGL; a
 *             build of Vulkan alone; the player's choice untouched;
 *             Windows' order without OpenGL ES or a refusal;
 *   unwaited  window_present.c, window_perf_hint.c and window_host.c ask the
 *             pacing's rules for presents that never wait (read from the
 *             sources);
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

/* the builds' renderers for the walk's tests */
static const char *s_linked[8];

static int fakeLinked(const char *name)
{
    for (int i = 0; s_linked[i] != NULL; i++) {
        if (strcmp(s_linked[i], name) == 0) {
            return 1;
        }
    }
    return 0;
}

static void link3(const char *a, const char *b, const char *c)
{
    s_linked[0] = a;
    s_linked[1] = b;
    s_linked[2] = c;
    s_linked[3] = NULL;
}

static const char *const kOrder[] = {"d3d12", "opengl"};

static IcoAutoFacts facts(int linuxDesktop, int chosen, const char *held)
{
    IcoAutoFacts f;
    memset(&f, 0, sizeof f);
    f.order = kOrder;
    f.n = 2;
    f.linuxDesktop = linuxDesktop;
    f.chosen = chosen;
    f.linked = fakeLinked;
    f.glesHeld = held;
    return f;
}

/* Automatic's walk (ico_auto_walk_next, issue 243) */
static void testAutoWalk(void)
{
    IcoAutoWalk w;
    IcoAutoFacts f;
    const char *held = "x";

    /* a Vulkan whose window's first swapchain could not be made (or whose
       device could not be made: the walk is told only that it did not
       start) goes on to OpenGL, then OpenGL ES, then nothing */
    link3("vulkan", "opengl", "opengles");
    f = facts(1, 0, NULL);
    memset(&w, 0, sizeof w);
    CHECK(ico_auto_refuse_software(1, 0, w.final) == 1);
    CHECK_STR(ico_auto_walk_next(&w, &f, "vulkan", 0, &held), "opengl");
    CHECK(held == NULL);
    CHECK_STR(ico_auto_walk_next(&w, &f, "opengl", 0, NULL), "opengles");
    CHECK(ico_auto_walk_next(&w, &f, "opengles", 0, NULL) == NULL);
    CHECK(w.passed[0] == '\0' && !w.final);

    /* a software Vulkan and OpenGL on a graphics chip: OpenGL, which
       starts (the walk is not asked again); its try still refuses software */
    memset(&w, 0, sizeof w);
    CHECK_STR(ico_auto_walk_next(&w, &f, "vulkan", 1, NULL), "opengl");
    CHECK_STR(w.passed, "vulkan");
    CHECK(ico_auto_refuse_software(1, 0, w.final) == 1);

    /* every API software: OpenGL, OpenGL ES, then Vulkan again with its
       software device taken; nothing after that */
    memset(&w, 0, sizeof w);
    CHECK_STR(ico_auto_walk_next(&w, &f, "vulkan", 1, NULL), "opengl");
    CHECK_STR(ico_auto_walk_next(&w, &f, "opengl", 1, NULL), "opengles");
    CHECK(!w.final);
    CHECK_STR(ico_auto_walk_next(&w, &f, "opengles", 1, NULL), "vulkan");
    CHECK(w.final == 1);
    CHECK(ico_auto_refuse_software(1, 0, w.final) == 0);
    CHECK(ico_auto_walk_next(&w, &f, "vulkan", 0, NULL) == NULL);

    /* Vulkan did not start at all, OpenGL software, OpenGL ES held by a
       compile thread: back to OpenGL, the choice before the rule */
    f = facts(1, 0, "held by a compile");
    memset(&w, 0, sizeof w);
    CHECK_STR(ico_auto_walk_next(&w, &f, "vulkan", 0, NULL), "opengl");
    held = NULL;
    CHECK_STR(ico_auto_walk_next(&w, &f, "opengl", 1, &held), "opengl");
    CHECK_STR(held, "held by a compile");
    CHECK(w.final == 1);

    /* a software Vulkan in a build without OpenGL or OpenGL ES: Vulkan
       again at once */
    s_linked[0] = "vulkan";
    s_linked[1] = NULL;
    f = facts(1, 0, NULL);
    memset(&w, 0, sizeof w);
    CHECK_STR(ico_auto_walk_next(&w, &f, "vulkan", 1, NULL), "vulkan");
    CHECK(w.final == 1);

    /* the player's choice: no walk, no refusal */
    link3("vulkan", "opengl", "opengles");
    f = facts(1, 1, NULL);
    memset(&w, 0, sizeof w);
    CHECK(ico_auto_walk_next(&w, &f, "vulkan", 1, NULL) == NULL);
    CHECK(ico_auto_refuse_software(1, 1, 0) == 0);

    /* Windows: Direct3D 12 then OpenGL, no OpenGL ES, never a refusal; the
       restart's Direct3D 12 marked first is skipped */
    link3("vulkan", "d3d12", "opengl");
    f = facts(0, 0, NULL);
    memset(&w, 0, sizeof w);
    CHECK(ico_auto_refuse_software(0, 0, 0) == 0);
    CHECK_STR(ico_auto_walk_next(&w, &f, "vulkan", 0, NULL), "d3d12");
    CHECK_STR(ico_auto_walk_next(&w, &f, "d3d12", 0, NULL), "opengl");
    CHECK(ico_auto_walk_next(&w, &f, "opengl", 0, NULL) == NULL);
    memset(&w, 0, sizeof w);
    ico_auto_walk_mark(&w, &f, "d3d12");
    CHECK_STR(ico_auto_walk_next(&w, &f, "vulkan", 0, NULL), "opengl");

    /* a try the window could not set up (NULL failed): the next one */
    link3("vulkan", "opengl", "opengles");
    f = facts(1, 0, NULL);
    memset(&w, 0, sizeof w);
    CHECK_STR(ico_auto_walk_next(&w, &f, "vulkan", 0, NULL), "opengl");
    CHECK_STR(ico_auto_walk_next(&w, &f, NULL, 0, NULL), "opengles");

    /* the walk's time: each try that did not start counted with what it
       took, whatever the walk does next (every API software: three tries
       before Vulkan's second start), and its words for the lines */
    {
        char t[64];

        memset(&w, 0, sizeof w);
        CHECK_STR(ico_auto_walk_spent_text(&w, t, sizeof t), "no try before it");
        ico_auto_walk_spent(&w, 210000000ull);
        CHECK_STR(ico_auto_walk_next(&w, &f, "vulkan", 1, NULL), "opengl");
        CHECK_STR(ico_auto_walk_spent_text(&w, t, sizeof t), "1 try that did not start, 0.21 s");
        ico_auto_walk_spent(&w, 330000000ull);
        CHECK_STR(ico_auto_walk_next(&w, &f, "opengl", 1, NULL), "opengles");
        ico_auto_walk_spent(&w, 300000000ull);
        CHECK_STR(ico_auto_walk_next(&w, &f, "opengles", 1, NULL), "vulkan");
        CHECK(w.final == 1 && w.failedTries == 3 && w.spentNs == 840000000ull, "%u %llu",
              w.failedTries, (unsigned long long)w.spentNs);
        CHECK_STR(ico_auto_walk_spent_text(&w, t, sizeof t), "3 tries that did not start, 0.84 s");
        /* the walk's steps do not touch the count, and a short buffer ends */
        CHECK(ico_auto_walk_next(&w, &f, "vulkan", 0, NULL) == NULL && w.failedTries == 3);
        ico_auto_walk_spent_text(&w, t, 8);
        CHECK(strlen(t) == 7, "%s", t);
        ico_auto_walk_spent(NULL, 1);
        CHECK(ico_auto_walk_spent_text(NULL, NULL, 0) == NULL);
    }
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
/* issue 253: a handheld whose screen has one mode (640x480) under SDL's
   kmsdrm, the option at its default (Windowed, 960x720) */
static void testDisplayOnly(void)
{
    enum { WINDOWED = 0, BORDERLESS = 1, FULL = 2 };

    static const IcoDisplaySize one[] = {{640, 480}};
    static const IcoDisplaySize three[] = {{0, 0}, {1280, 720}, {640, 480}};

    CHECK(ico_window_display_only("kmsdrm") == 1);
    CHECK(ico_window_display_only("vivante") == 1);
    CHECK(ico_window_display_only("x11") == 0);
    CHECK(ico_window_display_only("wayland") == 0);
    CHECK(ico_window_display_only("windows") == 0);
    CHECK(ico_window_display_only("cocoa") == 0);
    CHECK(ico_window_display_only("KMSDRM") == 0); /* SDL's own spelling only */
    CHECK(ico_window_display_only("") == 0);
    CHECK(ico_window_display_only(NULL) == 0);

    /* the reporter's device: the default window becomes the display's mode */
    IcoWindowPlace p = ico_window_start_place("kmsdrm", WINDOWED, FULL, 960, 720, 640, 480, one, 1);
    CHECK(p.displayOnly == 1 && p.changed == 1);
    CHECK(p.mode == FULL && p.w == 640 && p.h == 480);
    /* Borderless too; Fullscreen asked: the mode stands, the size is the display's */
    p = ico_window_start_place("kmsdrm", BORDERLESS, FULL, 960, 720, 640, 480, one, 1);
    CHECK(p.mode == FULL && p.w == 640 && p.h == 480 && p.changed == 1);
    p = ico_window_start_place("kmsdrm", FULL, FULL, 960, 720, 640, 480, one, 1);
    CHECK(p.mode == FULL && p.w == 640 && p.h == 480 && p.changed == 1);
    /* the display's own mode is the one lit, whatever else the list holds */
    p = ico_window_start_place("kmsdrm", WINDOWED, FULL, 960, 720, 640, 480, three, 3);
    CHECK(p.w == 640 && p.h == 480);
    /* the desktop mode unknown: the first listed mode with a size */
    p = ico_window_start_place("kmsdrm", WINDOWED, FULL, 960, 720, 0, 0, three, 3);
    CHECK(p.mode == FULL && p.w == 1280 && p.h == 720 && p.changed == 1);
    p = ico_window_start_place("kmsdrm", WINDOWED, FULL, 960, 720, 0, 480, three, 3);
    CHECK(p.w == 1280 && p.h == 720);
    /* nothing known: fullscreen at the size asked, SDL chooses the mode */
    p = ico_window_start_place("kmsdrm", WINDOWED, FULL, 960, 720, 0, 0, NULL, 0);
    CHECK(p.mode == FULL && p.w == 960 && p.h == 720 && p.changed == 1);
    p = ico_window_start_place("kmsdrm", FULL, FULL, 960, 720, 0, 0, three, 1);
    CHECK(p.mode == FULL && p.w == 960 && p.h == 720 && p.changed == 0);
    /* a display that is 960x720 and Fullscreen asked: nothing changed */
    p = ico_window_start_place("kmsdrm", FULL, FULL, 960, 720, 960, 720, NULL, 0);
    CHECK(p.displayOnly == 1 && p.changed == 0);

    /* a desktop: every mode as asked, the display's modes not consulted */
    for (int m = WINDOWED; m <= FULL; m++) {
        p = ico_window_start_place("x11", m, FULL, 960, 720, 640, 480, one, 1);
        CHECK(p.displayOnly == 0 && p.changed == 0);
        CHECK(p.mode == m && p.w == 960 && p.h == 720);
    }
    p = ico_window_start_place(NULL, WINDOWED, FULL, 960, 720, 640, 480, one, 1);
    CHECK(p.displayOnly == 0 && p.changed == 0 && p.mode == WINDOWED && p.w == 960);
}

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

/* the pacing of presents that never wait (OpenGL on Wayland): the window
   asks pace_policy.c's rules with the swapchain's own answer; their tables
   are pace_policy_test.c's, their rates pace_rate_test.c's */
static void testUnwaitedWired(void)
{
    char *pres = slurp("port/platform/window_present.c");
    char *host = slurp("port/platform/window_host.c");
    char *hint = slurp("port/platform/window_perf_hint.c");
    CHECK(pres != NULL && strstr(pres, "pace_fifo_waits(s_pres.fifoLock != 0, "
                                       "rhi_present_mailbox())") != NULL,
          "window_fifo_waits is not the rule's");
    const char *gap = pres != NULL ? strstr(pres, "gap = pace_timer_gap(") : NULL;
    const char *arg = gap != NULL ? strstr(gap, "rhi_present_mailbox(), refresh);") : NULL;
    CHECK(arg != NULL && arg - gap < 200, "the present gap is not the rule's");
    const char *gpu = pres != NULL ? strstr(pres, "gpu = pace_present_gpu(") : NULL;
    arg = gpu != NULL ? strstr(gpu, "rhi_present_mailbox());") : NULL;
    CHECK(arg != NULL && arg - gpu < 200 &&
              strstr(pres, "q->presentGpu = rt_present_gpu();") != NULL,
          "the swap's reading is not the rule's");
    CHECK(pres != NULL && strstr(pres, ".fifoLock = window_fifo_waits(),") != NULL,
          "the timer is given the FIFO asked, not the one in force");
    CHECK(hint != NULL && strstr(hint, "p.gapNs = pace_timer_gap(") != NULL,
          "the performance hint's gap is not the pace's");
    CHECK(host != NULL && strstr(host, "} else if (window_fifo_waits()) {") != NULL &&
              strstr(host, "if (s_pres.fifoLock) {") == NULL,
          "window_host.c reads the FIFO asked as the one in force");
    CHECK(host != NULL &&
              strstr(host, "rhi_present_mailbox() && !rhi_backend_is_gl(rhi_backend())") != NULL,
          "Resolution auto samples OpenGL's processor time");
    free(pres);
    free(host);
    free(hint);
}

static void testWired(void)
{
    char *sw = slurp("port/platform/window_switch.c");
    char *host = slurp("port/platform/window_host.c");
    char *place = slurp("port/platform/window_place.c");
    CHECK(sw != NULL && strstr(sw, "ico_gl_switch_refusal(") != NULL, "refusal not called");
    CHECK(sw != NULL && strstr(sw, "ico_gl_wait_limit_s(") != NULL, "limit not called");
    CHECK(sw != NULL && strstr(sw, "ico_switch_watch_s(") != NULL, "watch not called");
    CHECK(host != NULL && strstr(host, "ico_gles_start_fallback(") != NULL, "start not called");
    /* Automatic's last resort is the start's (window_fallback_backend), on
       the build's own answer, and both ways back pass the player's choice */
    CHECK(host != NULL &&
              strstr(host, "ico_auto_walk_next(&s_walk, &f, failedName, softPassed") != NULL,
          "the walk is not called by the start");
    CHECK(host != NULL && strstr(host, "f.linuxDesktop = ICO_LINUX_DESKTOP_BUILD;") != NULL &&
              strstr(host, "f.chosen = backendExplicit ? 1 : 0;") != NULL,
          "the walk is not given the build and the choice");
    /* issue 243: the start's try refuses a software device by the rule,
       and the switch is off again after it */
    CHECK(host != NULL &&
              strstr(host, "ico_auto_refuse_software(ICO_LINUX_DESKTOP_BUILD, backendExplicit, "
                           "s_walk.final)") != NULL &&
              strstr(host, "rhi_soft_set_refused(false);") != NULL,
          "the start's refusal is not the rule's");
    /* the walk's time is counted per try that did not start, from the
       try's window (open_window), and said in the line that ends a search
       on the processor */
    CHECK(host != NULL &&
              strstr(host, "ico_auto_walk_spent(&s_walk, SDL_GetTicksNS() - s_tryT0);") != NULL &&
              strstr(host, "open_window:\n    s_tryT0 = SDL_GetTicksNS();") != NULL &&
              strstr(host, "drawn by the processor (the search: %s, at every start") != NULL,
          "the walk's time is not counted or not said");
    /* issue 253: every try's window is made at the rule's place (the
       display's mode where the video driver has no window manager), the
       option is not written for it and the row is held */
    CHECK(host != NULL &&
              strstr(host, "window_start_place(start.windowMode, WINDOW_W, WINDOW_H);") != NULL &&
              strstr(host, "window_create(place.mode, place.w, place.h,") != NULL &&
              strstr(host, "window_attach(place.mode);") != NULL && place != NULL &&
              strstr(place, "ico_window_start_place(driver, mode, ICO_WINDOW_FULLSCREEN,") != NULL,
          "the start's window is not made at the rule's place");
    CHECK(host != NULL && strstr(host, "if (request && window_place_keeps(") != NULL &&
              strstr(host, "ui_settings_set_window_mode_fixed(window_place_display_only());") !=
                  NULL,
          "a display-only driver's window mode is asked of SDL, or its row steps");
    free(place);
    /* the window tests name their renderer (a chosen one never walks), so
       a run on a software Vulkan (CI's lavapipe) starts on it at once and
       tests the renderer its name says */
    {
        static const char *const kWindowTests[] = {"port/platform/test/backend_switch.cmake",
                                                   "port/platform/test/gl_compile_hold.cmake"};
        for (size_t i = 0; i < sizeof kWindowTests / sizeof kWindowTests[0]; i++) {
            char *t = slurp(kWindowTests[i]);
            CHECK(t != NULL && strstr(t, "\\nbackend=vulkan\\n") != NULL,
                  "%s does not choose its renderer: on a software device its start would walk",
                  kWindowTests[i]);
            free(t);
        }
    }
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
    testAutoWalk();
    testReuse();
    testDisplayOnly();
    testRow();
    testProbeMark();
    testWired();
    testUnwaitedWired();
    return ico_check_summary("gl_switch_rule_test");
}
