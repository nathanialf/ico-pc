/*
 * port/platform/test/card_route_test.c
 *
 * The game's way to the graphics chip on ChromeOS's Linux (card_route.h,
 * card_bridge.h) over made-up facts and fake bridge programs.
 *
 * The plan (card_route_plan):
 *  - not ChromeOS's Linux: nothing, and nothing to say
 *  - no graphics device, a render node that opens, no primary node that
 *    opens, a video driver asked for that is not Wayland, Vulkan chosen, no
 *    bridge program, a session that does not answer: not tried, each with
 *    its reason
 *  - Automatic: OpenGL ES, then OpenGL; a build with one of them: that one;
 *    OpenGL or OpenGL ES chosen: that one alone
 *  - the choice alone (card_route_choice_alone): only where Automatic would
 *    have tried it
 * The judgement (card_route_judge, _first):
 *  - a check that did not reach its end, with the step and its words
 *  - a renderer that is the processor's, or not named
 *  - the virtual device on a processor host: declined; accepted under the
 *    test's fake
 *  - pictures not all presented; no time from the fill test
 *  - slower than the processor path by the fill test's clock time (the
 *    device's own timer is not held against it): declined, both times in
 *    the words; a fill time of 0 (too quick to tell) is a time;
 *    as quick or quicker: used; a processor path without a figure: the
 *    name decides and the words say so
 * The lines: not tried, a check through the route and on the usual path, a
 * check that failed with its bridge program's end, both verdicts, the name.
 * The kept verdict: its text there and back with a part for each API, a
 * text that is not one (an older version's among them), its meaning at the
 * next start (another key: check; accepted: use, and which API; accepted
 * for an API not in the plan: check; one accepted and one declined side by
 * side; a mark still "starting": used once more, and after two such starts
 * in a row not used, the other API still checked; declined for every API of
 * the plan: not; declined for one of two: check), the key's parts.
 * The bridge process (Linux; the fake programs are this test under other
 * names, found by a symbolic link under argv[1]): the program's arguments
 * and its core limit, an end by itself when the client leaves, an end by
 * SIGSEGV when the client leaves (collected, said, no core file), the
 * answer asked on its connection before a client is given it (one
 * wl_display.sync: answered; a program that does not know the options and
 * ends instead, with its status; one that never answers, given up at the
 * limit; one whose answer is not a Wayland server's), one that stays (ended
 * by SIGTERM), one that ignores SIGTERM (SIGKILL), a program that is not
 * there, the client's end's inheritance, and the game's end without
 * collecting it (the kernel ends the bridge).  No step waits a fixed time
 * for a helper to start: each fake's answer on its socket ends the wait
 * (the one fixed wait, 0.15 s, is for the fake that never answers).
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../card_bridge.h"
#include "../card_bridge_echo.h"
#include "../card_bridge_x.h"
#include "../card_route.h"
#include "../gpu_reach.h"

#if defined(__linux__) && !defined(__ANDROID__)
#define CR_TEST_LINUX 1
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#else
#define CR_TEST_LINUX 0
#endif

static int failures;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)
#define HAS(text, part)                                                                            \
    CHECK(strstr((text), (part)) != NULL, "\"%s\" is not in:\n%s", (part), (text))
#define LACKS(text, part) CHECK(strstr((text), (part)) == NULL, "\"%s\" is in:\n%s", (part), (text))

static const char k_virgl[] = "virgl (Mesa Intel(R) UHD Graphics (JSL))";
static const char k_vsoft[] = "virgl (LLVMPIPE (LLVM 19.1.7, 256 bits))";
static const char k_soft[] = "llvmpipe (LLVM 19.1.7, 128 bits)";

static CardRouteFacts facts(void)
{
    CardRouteFacts f;
    memset(&f, 0, sizeof f);
    f.access = CARD_ROUTE_ACCESS_CLOSED;
    snprintf(f.card, sizeof f.card, "/dev/dri/card0");
    f.program = 1;
    f.sessionAnswers = 1;
    f.haveGl = f.haveGles = 1;
    return f;
}

static void test_plan(void)
{
    const char *apis[2];
    char why[400];
    int n = -1;
    CardRouteFacts f = facts();

    CHECK(card_route_plan(&f, apis, why, sizeof why) == 2 && strcmp(apis[0], "opengles") == 0 &&
              strcmp(apis[1], "opengl") == 0 && why[0] == '\0',
          "Automatic: OpenGL ES, then OpenGL (%s)", why);
    f.haveGles = 0;
    CHECK(card_route_plan(&f, apis, why, sizeof why) == 1 && strcmp(apis[0], "opengl") == 0,
          "a build without OpenGL ES");
    f = facts();
    snprintf(f.chosen, sizeof f.chosen, "opengl");
    CHECK(card_route_plan(&f, apis, why, sizeof why) == 1 && strcmp(apis[0], "opengl") == 0,
          "OpenGL chosen");
    snprintf(f.chosen, sizeof f.chosen, "opengles");
    CHECK(card_route_plan(&f, apis, why, sizeof why) == 1 && strcmp(apis[0], "opengles") == 0,
          "OpenGL ES chosen");
    snprintf(f.chosen, sizeof f.chosen, "vulkan");
    CHECK(card_route_plan(&f, apis, why, sizeof why) == 0 && apis[0] == NULL, "Vulkan chosen");
    HAS(why, "the Graphics API chosen is Vulkan, which has no way through the primary node");
    /* the choice alone, and not where Automatic would not try it either */
    CHECK(card_route_choice_alone(&f, apis, &n) == 1 && n == 2 && strcmp(apis[0], "opengles") == 0,
          "Vulkan chosen: the one reason");
    snprintf(f.chosen, sizeof f.chosen, "opengles");
    CHECK(card_route_choice_alone(&f, apis, &n) == 0, "OpenGL ES chosen: tried");
    f.haveGles = 0;
    CHECK(card_route_choice_alone(&f, apis, &n) == 1 && n == 1 && strcmp(apis[0], "opengl") == 0,
          "an API this build has not, chosen: Automatic has the other");
    f.haveGles = 1;
    f.chosen[0] = '\0';
    CHECK(card_route_choice_alone(&f, apis, &n) == 0, "Automatic: no choice");
    snprintf(f.chosen, sizeof f.chosen, "vulkan");
    f.program = 0;
    CHECK(card_route_choice_alone(&f, apis, &n) == 0, "Vulkan chosen, no bridge program");
    f.program = 1;
    f.sessionAnswers = 0;
    CHECK(card_route_choice_alone(&f, apis, &n) == 0, "Vulkan chosen, no answering session");
    f.sessionAnswers = 1;
    f.card[0] = '\0';
    CHECK(card_route_choice_alone(&f, apis, &n) == 0, "Vulkan chosen, no primary node");
    snprintf(f.card, sizeof f.card, "/dev/dri/card0");
    for (int a = CARD_ROUTE_ACCESS_NOT_CROS; a < CARD_ROUTE_ACCESS_CLOSED; a++) {
        f.access = (CardRouteAccess)a;
        CHECK(card_route_choice_alone(&f, apis, &n) == 0 && n == 0, "Vulkan chosen, access %d", a);
    }

    f = facts();
    f.access = CARD_ROUTE_ACCESS_NOT_CROS;
    CHECK(card_route_plan(&f, apis, why, sizeof why) == 0 && why[0] == '\0',
          "not ChromeOS: nothing said (%s)", why);
    f.access = CARD_ROUTE_ACCESS_NO_NODE;
    CHECK(card_route_plan(&f, apis, why, sizeof why) == 0, "no device");
    HAS(why, "ChromeOS gives Linux no graphics device");
    f.access = CARD_ROUTE_ACCESS_OPENABLE;
    CHECK(card_route_plan(&f, apis, why, sizeof why) == 0, "the render node opens");
    HAS(why, "the usual way reaches it");

    f = facts();
    f.card[0] = '\0';
    snprintf(f.cardWhy, sizeof f.cardWhy, "/dev/dri/card0: Permission denied");
    CHECK(card_route_plan(&f, apis, why, sizeof why) == 0, "no primary node");
    HAS(why, "no primary node of the graphics device opens for this user (/dev/dri/card0: "
             "Permission denied)");
    f = facts();
    snprintf(f.videoAsked, sizeof f.videoAsked, "x11");
    CHECK(card_route_plan(&f, apis, why, sizeof why) == 0, "x11 asked for");
    HAS(why, "asks SDL for the x11 video driver");
    snprintf(f.videoAsked, sizeof f.videoAsked, "wayland");
    CHECK(card_route_plan(&f, apis, why, sizeof why) == 2, "wayland asked for is the route's own");
    f = facts();
    f.program = 0;
    CHECK(card_route_plan(&f, apis, why, sizeof why) == 0 && apis[0] == NULL, "no program");
    HAS(why, "no window bridge program (sommelier) is installed");
    f = facts();
    f.sessionAnswers = 0;
    CHECK(card_route_plan(&f, apis, why, sizeof why) == 0 && apis[0] == NULL, "a silent session");
    HAS(why, "the session's Wayland socket gives no answer");
    f = facts();
    f.haveGl = f.haveGles = 0;
    CHECK(card_route_plan(&f, apis, why, sizeof why) == 0, "no renderer for it");
}

static CardRouteCheck check(const char *api, const char *renderer, double fill)
{
    CardRouteCheck c;
    memset(&c, 0, sizeof c);
    snprintf(c.api, sizeof c.api, "%s", api);
    c.ran = 1;
    c.step = CARD_ROUTE_STEP_MEASURED;
    snprintf(c.renderer, sizeof c.renderer, "%s", renderer);
    c.shown = c.of = 5;
    c.pictureMs = 16.7;
    c.fillHave = 1;
    c.fillMs = fill;
    c.texaNs = 0.41;
    c.shadeNs = 0.10;
    c.rendererMs = 2100.0;
    c.secs = 4.25;
    return c;
}

static void test_judge(void)
{
    char why[500];
    CardRouteCheck r = check("opengles", k_virgl, 3.2), b = check("opengles", k_soft, 310.5);

    CHECK(ico_gpu_reach_of(k_virgl) == ICO_GPU_REACH_CHIP &&
              ico_gpu_reach_of(k_vsoft) == ICO_GPU_REACH_HOST_SOFT &&
              ico_gpu_reach_of(k_soft) == ICO_GPU_REACH_PROCESSOR,
          "the names' reach");
    CHECK(card_route_judge_first(&r, 0, why, sizeof why) == CARD_ROUTE_USE && why[0] == '\0',
          "so far (%s)", why);
    CHECK(card_route_judge(&r, &b, 0, why, sizeof why) == CARD_ROUTE_USE, "used");
    HAS(why, "renderer virgl (Mesa Intel(R) UHD Graphics (JSL)); the fill test took 3.20 ms "
             "through it, 310.50 ms on the usual path (llvmpipe (LLVM 19.1.7, 128 bits))");
    /* too quick to tell: a time, and used */
    r.fillMs = 0.0;
    CHECK(card_route_judge(&r, &b, 0, why, sizeof why) == CARD_ROUTE_USE, "a fill time of 0");
    r.fillMs = 3.2;
    /* as quick: used; slower: not */
    b.fillMs = 3.2;
    CHECK(card_route_judge(&r, &b, 0, why, sizeof why) == CARD_ROUTE_USE, "as quick");
    b.fillMs = 3.1;
    CHECK(card_route_judge(&r, &b, 0, why, sizeof why) == CARD_ROUTE_NO_SLOWER, "slower");
    HAS(why, "it is slower than the processor path: the fill test took 3.20 ms through it (virgl "
             "(Mesa Intel(R) UHD Graphics (JSL))), 3.10 ms on the usual path (llvmpipe");
    /* the processor path gave no figure: the name decides */
    b.fillHave = 0;
    CHECK(card_route_judge(&r, &b, 0, why, sizeof why) == CARD_ROUTE_USE, "no base figure");
    HAS(why, "the processor path gave no time to hold it to, so the renderer's name decides");
    CHECK(card_route_judge(&r, NULL, 0, why, sizeof why) == CARD_ROUTE_USE, "no base at all");
    b.fillHave = 1;
    b.step = CARD_ROUTE_STEP_DEVICE; /* a base that did not finish gives no figure either */
    CHECK(card_route_judge(&r, &b, 0, why, sizeof why) == CARD_ROUTE_USE, "an unfinished base");
    b = check("opengles", k_soft, 310.5);

    /* the virtual device on a processor host: declined, by its name alone */
    r = check("opengles", k_vsoft, 420.0);
    CHECK(card_route_judge(&r, &b, 0, why, sizeof why) == CARD_ROUTE_NO_HOST, "a processor host");
    HAS(why, "it reaches the virtual graphics device, but ChromeOS's side draws with the "
             "processor (virgl (LLVMPIPE (LLVM 19.1.7, 256 bits))), so no graphics chip would "
             "be in use");
    /* under the test's fake: accepted, slower or not, and the words say so */
    CHECK(card_route_judge(&r, &b, 1, why, sizeof why) == CARD_ROUTE_USE, "the fake");
    HAS(why, "accepted under the test's fake (ICO_FAKE_CARD_ROUTE_HOST)");
    HAS(why, "the fill test 420.00 ms (the processor path: 310.50 ms)");

    /* Mesa went to the processor by itself; no name */
    r = check("opengl", k_soft, 27.0);
    CHECK(card_route_judge(&r, &b, 0, why, sizeof why) == CARD_ROUTE_NO_DEVICE, "the processor");
    HAS(why, "its renderer is not the virtual graphics device: llvmpipe");
    CHECK(card_route_judge(&r, &b, 1, why, sizeof why) == CARD_ROUTE_NO_DEVICE,
          "the fake does not accept the processor itself");
    r.renderer[0] = '\0';
    CHECK(card_route_judge(&r, &b, 0, why, sizeof why) == CARD_ROUTE_NO_DEVICE, "no name");
    HAS(why, "no name read");

    /* did not reach its end */
    r = check("opengl", "", 0.0);
    r.step = CARD_ROUTE_STEP_WINDOW;
    snprintf(r.fail, sizeof r.fail, "device: OpenGL did not start on the window");
    CHECK(card_route_judge(&r, &b, 0, why, sizeof why) == CARD_ROUTE_NO_END, "no end");
    HAS(why, "its check did not run to its end (it reached its window): device: OpenGL did not "
             "start on the window");
    r.ran = 0;
    snprintf(r.fail, sizeof r.fail, "its bridge program did not start: fork: no memory");
    CHECK(card_route_judge(&r, &b, 1, why, sizeof why) == CARD_ROUTE_NO_END, "not started");
    HAS(why, "it reached nothing (it ended before SDL's video start)): its bridge program did "
             "not start");

    /* pictures; the figure */
    r = check("opengles", k_virgl, 3.2);
    r.shown = 3;
    CHECK(card_route_judge(&r, &b, 0, why, sizeof why) == CARD_ROUTE_NO_PICTURES, "pictures");
    HAS(why, "only 3 of 5 pictures were presented through it");
    r.shown = 5;
    r.fillHave = 0;
    CHECK(card_route_judge(&r, &b, 0, why, sizeof why) == CARD_ROUTE_NO_FIGURE, "no figure");

    CHECK(card_route_step_of("measured") == CARD_ROUTE_STEP_MEASURED &&
              card_route_step_of("presented") == CARD_ROUTE_STEP_PRESENTED &&
              card_route_step_of("x") == CARD_ROUTE_STEP_NONE &&
              card_route_step_of(NULL) == CARD_ROUTE_STEP_NONE,
          "the steps' names");
}

static void test_lines(void)
{
    char t[1400];
    CardRouteCheck r = check("opengles", k_virgl, 3.2);

    (void)card_route_line_not_tried("the graphics device's render node opens for this user: the "
                                    "usual way reaches it",
                                    t, sizeof t);
    CHECK(strcmp(t, "the way to the graphics chip through the device's primary node is not "
                    "tried: the graphics device's render node opens for this user: the usual "
                    "way reaches it") == 0,
          "%s", t);
    (void)card_route_name("opengles", "/dev/dri/card0", t, sizeof t);
    CHECK(strcmp(t, "OpenGL ES through the game's own window bridge on /dev/dri/card0") == 0, "%s",
          t);
    (void)card_route_line_check(&r, "/dev/dri/card0", t, sizeof t);
    CHECK(strcmp(t, "check of OpenGL ES through the game's own window bridge on /dev/dri/card0: "
                    "reached its end; renderer virgl (Mesa Intel(R) UHD "
                    "Graphics (JSL)); the fill test 3.20 ms by the clock; 5 of 5 pictures "
                    "presented, 16.7 ms a picture; the renderer's start 2.1 s; by the device's "
                    "own timer a textured pixel 0.41 ns, a shaded pixel 0.10 ns; 4.2 s in "
                    "all") == 0 ||
              strstr(t, "4.3 s in all") != NULL,
          "%s", t);
    snprintf(r.bridgeEnd, sizeof r.bridgeEnd, "by SIGSEGV");
    (void)card_route_line_check(&r, "/dev/dri/card0", t, sizeof t);
    HAS(t, "; its bridge program ended by SIGSEGV once its client had left");
    /* the usual path's */
    r = check("opengles", k_soft, 310.5);
    (void)card_route_line_check(&r, NULL, t, sizeof t);
    HAS(t, "check of OpenGL ES on the usual path (the processor's): reached its end; renderer "
           "llvmpipe (LLVM 19.1.7, 128 bits); the fill test 310.50 ms by the clock; 5 of 5 "
           "pictures presented");
    LACKS(t, "bridge");
    /* the game's own checks: the route's without a renderer of its own (no
       start time, no timer figures), the usual path's the fill test alone,
       each with the test picture's two shares */
    r.fillOnly = 1;
    r.rendererMs = 0.0;
    r.sharesHave = 1;
    r.layersMs = 300.25;
    r.uploadsMs = 9.5;
    (void)card_route_line_check(&r, NULL, t, sizeof t);
    HAS(t, "check of OpenGL ES on the usual path (the processor's), the fill test alone with no "
           "window on screen: reached its end; renderer llvmpipe (LLVM 19.1.7, 128 bits); the "
           "fill test 310.50 ms by the clock (its layers alone 300.25 ms, its texture uploads "
           "alone 9.50 ms); ");
    LACKS(t, "pictures presented");
    LACKS(t, "the renderer's start");
    LACKS(t, "timer");
    r.fillOnly = 0;
    (void)card_route_line_check(&r, "/dev/dri/card0", t, sizeof t);
    HAS(t, "uploads alone 9.50 ms); 5 of 5 pictures presented, ");
    LACKS(t, "the renderer's start");
    LACKS(t, "timer");
    /* a check that failed early: only what it reached */
    r = check("opengl", "", 0.0);
    r.step = CARD_ROUTE_STEP_VIDEO;
    snprintf(r.fail, sizeof r.fail, "window: Could not create EGL window surface");
    snprintf(r.bridgeEnd, sizeof r.bridgeEnd, "with status 1");
    (void)card_route_line_check(&r, "/dev/dri/card0", t, sizeof t);
    HAS(t, "check of OpenGL through the game's own window bridge on /dev/dri/card0: reached "
           "SDL's video start; renderer not read; 4.");
    HAS(t, "; failed: window: Could not create EGL window surface; its bridge program ended "
           "with status 1 once its client had left");
    LACKS(t, "pictures presented");
    LACKS(t, "a textured pixel");
    LACKS(t, "fill test");
    r.ran = 0;
    snprintf(r.fail, sizeof r.fail,
             "its bridge program did not start: /usr/bin/sommelier: "
             "Permission denied");
    (void)card_route_line_check(&r, "/dev/dri/card0", t, sizeof t);
    HAS(t, ": not started: its bridge program did not start: /usr/bin/sommelier: Permission "
           "denied");

    (void)card_route_line_verdict("opengles", "/dev/dri/card0", CARD_ROUTE_USE, "renderer X", t,
                                  sizeof t);
    CHECK(strcmp(t, "OpenGL ES through the game's own window bridge on /dev/dri/card0 is in use "
                    "for this start: renderer X") == 0,
          "%s", t);
    (void)card_route_line_verdict("opengl", "/dev/dri/card0", CARD_ROUTE_NO_SLOWER, "it is slower",
                                  t, sizeof t);
    CHECK(strcmp(t, "OpenGL through the game's own window bridge on /dev/dri/card0 is not used: "
                    "it is slower; the start goes on as without it") == 0,
          "%s", t);
}

/* the accepted API in an X11 window: the picture's time decides beyond the
   first judgement */
static void test_x11(void)
{
    static const struct {
        double x, wayland;
        CardRouteVerdict v;
    } k[] = {{7.5, 7.5, CARD_ROUTE_USE},         {17.5, 7.5, CARD_ROUTE_USE},
             {40.0, 45.0, CARD_ROUTE_USE},       {29.9, 24.8, CARD_ROUTE_USE},
             {33.4, 16.7, CARD_ROUTE_NO_SLOWER}, {60.0, 16.7, CARD_ROUTE_NO_SLOWER}};

    char why[500], t[1600];
    const CardRouteCheck base = check("opengl", "llvmpipe (LLVM 19.1.7, 128 bits)", 159.75);
    CardRouteCheck w = check("opengl", k_virgl, 9.06), x = w;
    x.x11 = 1;
    for (size_t i = 0; i < sizeof k / sizeof k[0]; i++) {
        x.pictureMs = k[i].x;
        w.pictureMs = k[i].wayland;
        CHECK(card_route_judge_x11(&x, &w, &base, 0, why, sizeof why) == k[i].v, "%g, %g: %s",
              k[i].x, k[i].wayland, why);
    }
    HAS(why, "a picture takes 60.0 ms to show in an X11 window, 16.7 ms in a Wayland one");
    (void)card_route_line_check(&x, "/dev/dri/card0", t, sizeof t);
    HAS(t, "check of OpenGL through the game's own window bridge on /dev/dri/card0, in an X11 "
           "window: reached its end");
    /* an X server without the device: Mesa draws with the processor there */
    snprintf(x.renderer, sizeof x.renderer, "llvmpipe (LLVM 19.1.7, 128 bits)");
    CHECK(card_route_judge_x11(&x, &w, &base, 0, why, sizeof why) == CARD_ROUTE_NO_DEVICE, "%s",
          why);
}

static void test_kept(void)
{
    static const char *const both[] = {"opengles", "opengl"};
    static const char *const gl[] = {"opengl"};
    char key[400], other[400], text[4096], why[500];
    const char *api = NULL;
    CardRouteKept k, back;

    (void)card_route_key("5b3c-boot", "v0.12.7", "/usr/bin/sommelier", 1234567, 1766000000,
                         "/dev/dri/card0", 0, key, sizeof key);
    CHECK(strcmp(key, "boot 5b3c-boot; version v0.12.7; bridge /usr/bin/sommelier 1234567 "
                      "1766000000; node /dev/dri/card0") == 0,
          "%s", key);
    (void)card_route_key("5b3c-boot", "v0.12.7", "/usr/bin/sommelier", 1234567, 1766000000,
                         "/dev/dri/card0", 1, other, sizeof other);
    HAS(other, "; the test's fake host");
    (void)card_route_key("another", "v0.12.7", "/usr/bin/sommelier", 1234567, 1766000000,
                         "/dev/dri/card0", 0, other, sizeof other);
    CHECK(strcmp(key, other) != 0, "another start of Linux is another key");
    (void)card_route_key(NULL, "v", "p", 1, 2, "c", 0, other, sizeof other);
    HAS(other, "boot unknown;");

    memset(&k, 0, sizeof k);
    snprintf(k.key, sizeof k.key, "%s", key);
    CardRouteKeptApi *es = card_route_kept_api(&k, "opengles");
    CardRouteKeptApi *gl1 = card_route_kept_api(&k, "opengl");
    CHECK(es != NULL && gl1 != NULL && es != gl1 && card_route_kept_api(&k, "vulkan") == NULL,
          "each API's own part");
    es->verdict = CARD_ROUTE_API_USE;
    snprintf(es->renderer, sizeof es->renderer, "%s", k_virgl);
    snprintf(es->why, sizeof es->why, "renderer virgl; a textured pixel 0.41 ns\nthrough it");
    es->mark = CARD_ROUTE_MARK_UP;
    es->x11 = 1;
    k.missed = 1;
    snprintf(k.missedWhy, sizeof k.missedWhy, "it gave no answer\nin 10 s");
    (void)card_route_kept_format(&k, text, sizeof text);
    CHECK(strncmp(text, "ico card route 2\nkey boot 5b3c-boot;", 36) == 0, "%s", text);
    CHECK(card_route_kept_parse(text, &back) == 0, "its text read back");
    CHECK(strcmp(back.key, key) == 0 && back.api[0].verdict == CARD_ROUTE_API_USE &&
              back.api[1].verdict == CARD_ROUTE_API_UNKNOWN &&
              strcmp(back.api[0].renderer, k_virgl) == 0 &&
              back.api[0].mark == CARD_ROUTE_MARK_UP && back.api[0].x11 == 1 &&
              back.api[1].x11 == 0 &&
              strcmp(back.api[0].why, "renderer virgl; a textured pixel 0.41 ns through it") == 0,
          "the same there and back (a line break in the words is a space): %s", text);
    CHECK(back.missed == 1 && strcmp(back.missedWhy, "it gave no answer in 10 s") == 0,
          "the starts that could not look too: %s", text);
    k.missed = 0;
    CHECK(card_route_kept_parse("", &back) == -1 && card_route_kept_parse(NULL, &back) == -1 &&
              card_route_kept_parse("ico card route 1\nkey x\nverdict use\napi opengles\nmark up\n",
                                    &back) == -1 &&
              card_route_kept_parse("ico card route 2\nkey x\nopengles verdict maybe\nopengles "
                                    "mark up\nopengl verdict not\nopengl mark checked\n",
                                    &back) == -1 &&
              card_route_kept_parse("ico card route 2\nkey x\nopengles verdict use\nopengles mark "
                                    "up\n",
                                    &back) == -1 &&
              back.key[0] == '\0',
          "a text that is not one, an older version's among them");

    /* the next start */
    CHECK(card_route_kept_use(NULL, key, both, 2, &api, why, sizeof why) == CARD_ROUTE_KEPT_CHECK,
          "nothing kept");
    CHECK(card_route_kept_use(&k, other, both, 2, &api, why, sizeof why) == CARD_ROUTE_KEPT_CHECK,
          "another Linux start");
    CHECK(card_route_kept_use(&k, key, both, 2, &api, why, sizeof why) == CARD_ROUTE_KEPT_USE &&
              api != NULL && strcmp(api, "opengles") == 0,
          "accepted before");
    HAS(why, "checked earlier in this Linux (not again until Linux starts anew, or the game or "
             "the bridge program changes): renderer virgl");
    CHECK(card_route_kept_use(&k, key, gl, 1, &api, why, sizeof why) == CARD_ROUTE_KEPT_CHECK &&
              api == NULL,
          "accepted for an API the plan does not hold: checked");
    /* one accepted and one declined, side by side */
    gl1->verdict = CARD_ROUTE_API_NOT;
    snprintf(gl1->why, sizeof gl1->why, "no context");
    (void)card_route_kept_format(&k, text, sizeof text);
    CHECK(card_route_kept_parse(text, &back) == 0 && back.api[0].verdict == CARD_ROUTE_API_USE &&
              back.api[1].verdict == CARD_ROUTE_API_NOT &&
              strcmp(back.api[1].why, "no context") == 0,
          "both there and back: %s", text);
    CHECK(card_route_kept_use(&k, key, both, 2, &api, why, sizeof why) == CARD_ROUTE_KEPT_USE &&
              strcmp(api, "opengles") == 0,
          "Automatic: the accepted one");
    CHECK(card_route_kept_use(&k, key, gl, 1, &api, why, sizeof why) == CARD_ROUTE_KEPT_NOT,
          "OpenGL chosen: declined");
    memset(gl1, 0, sizeof *gl1);
    es->mark = CARD_ROUTE_MARK_CHECKED;
    CHECK(card_route_kept_use(&k, key, both, 2, &api, why, sizeof why) == CARD_ROUTE_KEPT_USE,
          "checked, no start yet");
    /* a start that ended before it was over counts when it was lost or got no
       further than the ones before: the third after two that count leaves
       the route alone.  One that finished a pipeline no earlier one had
       begins the row again, whoever closed it; one that got through ends it */
    CHECK(card_route_kept_begin(es) == 1 && es->mark == CARD_ROUTE_MARK_STARTING, "a first start");
    CHECK(!card_route_kept_closed(&k, "opengles"), "one that finished nothing: once more");
    CHECK(card_route_kept_begin(es) == CARD_ROUTE_STARTS_MAX, "the second in a row");
    CHECK(card_route_kept_closed(&k, "opengles"), "two that finished nothing: left alone");
    es->made = 4;
    CHECK(!card_route_kept_closed(&k, "opengles") && card_route_kept_begin(es) == 1,
          "the second closed after its fourth pipeline: a new row");
    es->made = 9;
    CHECK(card_route_kept_begin(es) == 1 && es->best == 9, "further again: a new row");
    es->made = 9;
    CHECK(card_route_kept_begin(es) == 2, "stopped at the same pipeline: counted");
    es->made = 12;
    es->lost = 1;
    CHECK(card_route_kept_closed(&k, "opengles"), "further, but lost: counted");
    CHECK(card_route_kept_format(&k, text, sizeof text) < sizeof text &&
              card_route_kept_parse(text, &back) == 0 && back.api[0].made == 12 &&
              back.api[0].best == 9 && back.api[0].lost == 1,
          "kept: %s", text);
    card_route_kept_up(es);
    CHECK(es->starts == 0 && !card_route_kept_closed(&k, "opengles") &&
              card_route_kept_begin(es) == 1 && es->best == 0 && !es->lost,
          "one that got through ends the row");
    /* one start that ended before its renderer was up (the window closed
       during the first shader compile): used once more; two in a row: not */
    es->mark = CARD_ROUTE_MARK_STARTING;
    es->starts = 1;
    CHECK(card_route_kept_use(&k, key, both, 2, &api, why, sizeof why) == CARD_ROUTE_KEPT_USE &&
              api != NULL && strcmp(api, "opengles") == 0 &&
              !card_route_kept_closed(&k, "opengles"),
          "one start that did not come up");
    HAS(why, "the last start on it ended before its renderer was up (start 2 of the 2 in a row "
             "it is given)");
    es->starts = CARD_ROUTE_STARTS_MAX;
    (void)card_route_kept_format(&k, text, sizeof text);
    CHECK(card_route_kept_parse(text, &back) == 0 && back.api[0].starts == CARD_ROUTE_STARTS_MAX &&
              back.api[0].mark == CARD_ROUTE_MARK_STARTING,
          "the count there and back: %s", text);
    CHECK(card_route_kept_closed(&k, "opengles") && !card_route_kept_closed(&k, "opengl") &&
              card_route_kept_use(&k, key, both, 2, &api, why, sizeof why) ==
                  CARD_ROUTE_KEPT_CHECK &&
              api == NULL,
          "its last starts all count: the other is checked");
    CHECK(card_route_kept_use(&k, key, both, 1, &api, why, sizeof why) == CARD_ROUTE_KEPT_NOT,
          "and that one alone is not used again");
    HAS(why,
        "OpenGL ES: the last 2 starts on it lost the graphics device or got no further than the one before");
    /* declined */
    memset(es, 0, sizeof *es);
    es->verdict = gl1->verdict = CARD_ROUTE_API_NOT;
    snprintf(es->why, sizeof es->why, "slower");
    snprintf(gl1->why, sizeof gl1->why, "no context");
    CHECK(card_route_kept_use(&k, key, both, 2, &api, why, sizeof why) == CARD_ROUTE_KEPT_NOT,
          "declined for both");
    HAS(why, "checked earlier in this Linux and declined");
    HAS(why, "OpenGL ES: slower; OpenGL: no context");
    /* long words of the first leave room for the second's */
    memset(es->why, 'x', sizeof es->why - 1);
    (void)card_route_kept_use(&k, key, both, 2, &api, why, sizeof why);
    HAS(why, "; OpenGL: no context");
    (void)card_route_kept_format(&k, text, sizeof text);
    CHECK(card_route_kept_parse(text, &back) == 0 && strcmp(back.api[1].why, "no context") == 0,
          "long words there and back");
    memset(es, 0, sizeof *es);
    CHECK(card_route_kept_use(&k, key, gl, 1, &api, why, sizeof why) == CARD_ROUTE_KEPT_NOT,
          "declined for the one chosen");
    CHECK(card_route_kept_use(&k, key, both, 2, &api, why, sizeof why) == CARD_ROUTE_KEPT_CHECK,
          "declined for one of two: the other is checked");
}

#if CR_TEST_LINUX

static char s_self[1024], s_dir[1024];

/* The bridge program in its X server form: its command line looked at, then
   what the real one does: the prefix run with the X server's command line
   (here a program that prints the render node's file and its namespace), and
   with the server up the program named last, with DISPLAY set */
static void fake_x(const char *base, int argc, char **argv)
{
    static const char kPrefix[] = "--xwayland-cmd-prefix=\"";
    char prefix[1200] = "", card[200] = "", render[200] = "";
    const char *told = getenv(CARD_BRIDGE_X_ENV);
    int seen = 0, fd = -1;
    for (int i = 1; i < argc; i++) {
        seen += strcmp(argv[i], "-X") == 0 || strcmp(argv[i], "--glamor") == 0 ||
                strcmp(argv[i], "--no-exit-with-child") == 0 ||
                strncmp(argv[i], "--force-drm-device=", 19) == 0;
        if (strncmp(argv[i], kPrefix, sizeof kPrefix - 1) == 0) {
            snprintf(prefix, sizeof prefix, "%s", argv[i] + sizeof kPrefix - 1);
            prefix[strcspn(prefix, "\"")] = '\0';
        }
    }
    if (seen != 4 || told == NULL || sscanf(told, "%d %199s %199s", &fd, card, render) != 3 ||
        prefix[0] == '\0' || strcmp(base, "xends") == 0) {
        _exit(1);
    }
    pid_t server = fork();
    if (server == 0) {
        execl(prefix, prefix, "/bin/sh", "-c",
              "cat \"$1\"; echo WAYLAND_DISPLAY=$WAYLAND_DISPLAY; "
              "echo in $(readlink /proc/self/ns/user)",
              "sh", render, (char *)NULL);
        _exit(127);
    }
    int st = 0;
    (void)waitpid(server, &st, 0);
    printf("the X server's end %d\n", WIFEXITED(st) ? WEXITSTATUS(st) : -1);
    fflush(stdout);
    if (strcmp(base, "xmute") != 0) {
        const pid_t last = fork();
        if (last == 0) {
            (void)setenv("DISPLAY", strcmp(base, "xodd") == 0 ? "nine" : ":9", 1);
            execl(argv[argc - 1], argv[argc - 1], (char *)NULL);
            _exit(127);
        }
        (void)waitpid(last, NULL, 0);
    }
    for (;;) {
        (void)pause();
    }
}

/* a fake bridge program: this test under the name "crfake-<kind>" */
static int fake_main(int argc, char **argv)
{
    const char *base = strrchr(argv[0], '/');
    const char *card = NULL;
    struct rlimit core;
    int fd = -1, dmabuf = 0, scaling = 0;
    char c;

    base = base != NULL ? base + 1 : argv[0];
    if (strncmp(base, "crfake-", 7) != 0) {
        return 0;
    }
    base += 7;
    if (base[0] == 'x') {
        fake_x(base, argc, argv);
    }
    if (strcmp(base, "noopt") == 0) {
        printf("sommelier: unrecognized option '--force-drm-device'\n");
        fflush(stdout);
        _exit(1);
    }
    for (int i = 1; i < argc; i++) {
        if (strncmp(argv[i], "--client-fd=", 12) == 0) {
            fd = atoi(argv[i] + 12);
        } else if (strncmp(argv[i], "--force-drm-device=", 19) == 0) {
            card = argv[i] + 19;
        } else if (strcmp(argv[i], "--enable-linux-dmabuf") == 0) {
            dmabuf = 1;
        } else if (strcmp(argv[i], "--stable-scaling") == 0) {
            scaling = 1;
        }
    }
    (void)getrlimit(RLIMIT_CORE, &core);
    printf("fake %s: client-fd %s, node %s, dmabuf %d, scaling %d, args %d, core limit %ld, "
           "WAYLAND_SOCKET %s\n",
           base, fd >= 0 ? "given" : "missing", card != NULL ? card : "missing", dmabuf, scaling,
           argc, (long)core.rlim_cur, getenv("WAYLAND_SOCKET") != NULL ? "set" : "unset");
    fflush(stdout);
    if (fd < 0) {
        _exit(3);
    }
    if (strcmp(base, "deaf") == 0) {
        (void)signal(SIGTERM, SIG_IGN);
    }
    /* a Wayland server's answer to the one request card_bridge_ready sends
       (wl_display.sync with callback 2): done on 2, delete_id 2 on 1 */
    {
        uint32_t ask[3] = {0, 0, 0};
        const uint32_t answer[6] = {2u, 12u << 16, 77u, 1u, (12u << 16) | 1u, 2u};
        const uint32_t junk[6] = {9u, 9u, 9u, 9u, 9u, 9u};
        if (read(fd, ask, sizeof ask) != (ssize_t)sizeof ask || ask[0] != 1u ||
            ask[1] != (12u << 16) || ask[2] != 2u) {
            _exit(4);
        }
        if (strcmp(base, "mute") == 0) {
            for (;;) {
                (void)pause();
            }
        }
        if (write(fd, strcmp(base, "junk") == 0 ? junk : answer, sizeof answer) !=
            (ssize_t)sizeof answer) {
            _exit(5);
        }
    }
    if (strcmp(base, "deaf") == 0 || strcmp(base, "stay") == 0) {
        for (;;) {
            (void)pause();
        }
    }
    /* until the client leaves */
    while (read(fd, &c, 1) > 0) {}
    if (strcmp(base, "segv") == 0) {
        (void)signal(SIGSEGV, SIG_DFL);
        (void)raise(SIGSEGV);
    }
    _exit(0);
}

static const char *fake(const char *kind)
{
    static char path[1200];
    snprintf(path, sizeof path, "%s/crfake-%s", s_dir, kind);
    (void)unlink(path);
    if (symlink(s_self, path) != 0) {
        printf("FAIL symlink %s: %s\n", path, strerror(errno));
        failures++;
    }
    return path;
}

/* the fake answered on its connection (a generous ceiling: the answer ends
   the wait, not the time) */
static int ready(CardBridge *b)
{
    char how[120];
    const int ok = card_bridge_ready(b, 60000, how, sizeof how);
    CHECK(ok || how[0] != '\0', "not ready and no word why");
    return ok;
}

static void log_text(const char *path, char *out, size_t size)
{
    FILE *f = fopen(path, "rb");
    out[0] = '\0';
    if (f != NULL) {
        const size_t n = fread(out, 1, size - 1, f);
        out[n] = '\0';
        fclose(f);
    }
}

static void test_bridge(void)
{
    char log[1200], why[300], how[120], text[1200];
    CardBridge b;

    snprintf(log, sizeof log, "%s/bridge.txt", s_dir);
    /* ends by itself when its client leaves */
    CHECK(card_bridge_start(fake("ok"), "/dev/dri/card0", log, &b, why, sizeof why) == 0, "%s",
          why);
    CHECK(b.pid > 0 && b.clientFd >= 0, "a process and the client's end");
    CHECK(ready(&b), "the fake says it is ready");
    CHECK(card_bridge_alive(&b, how, sizeof how) == 1, "running");
    CHECK((fcntl(b.clientFd, F_GETFD) & FD_CLOEXEC) != 0, "the client's end is close-on-exec");
    CHECK(card_bridge_client_inherit(&b, 1) == 0 && (fcntl(b.clientFd, F_GETFD) & FD_CLOEXEC) == 0,
          "inheritable for a child that takes it");
    CHECK(card_bridge_client_inherit(&b, 0) == 0 && (fcntl(b.clientFd, F_GETFD) & FD_CLOEXEC) != 0,
          "and back");
    card_bridge_stop(&b, 20000, how, sizeof how);
    CHECK(how[0] == '\0' && b.pid == -1 && b.clientFd == -1, "ended by itself, status 0: \"%s\"",
          how);
    log_text(log, text, sizeof text);
    HAS(text, "fake ok: client-fd given, node /dev/dri/card0, dmabuf 1, scaling 1, args 5, core "
              "limit 0, WAYLAND_SOCKET unset");

    /* ends by SIGSEGV when its client leaves: collected and said */
    CHECK(card_bridge_start(fake("segv"), "/dev/dri/card0", log, &b, why, sizeof why) == 0, "%s",
          why);
    CHECK(ready(&b), "ready");
    card_bridge_stop(&b, 20000, how, sizeof how);
    CHECK(strcmp(how, "by SIGSEGV") == 0 && b.pid == -1, "\"%s\"", how);

    /* a program that does not know the options ends instead of answering:
       seen when it ends, however long that takes on this machine */
    CHECK(card_bridge_start(fake("noopt"), "/dev/dri/card0", log, &b, why, sizeof why) == 0, "%s",
          why);
    CHECK(card_bridge_ready(&b, 60000, how, sizeof how) == 0 && strcmp(how, "with status 1") == 0,
          "\"%s\"", how);
    CHECK(b.pid == -1, "collected");
    card_bridge_stop(&b, 0, how, sizeof how);
    CHECK(b.clientFd == -1, "its client's end closed");
    log_text(log, text, sizeof text);
    HAS(text, "unrecognized option");

    /* stays after its client left: SIGTERM */
    CHECK(card_bridge_start(fake("stay"), "/dev/dri/card0", NULL, &b, why, sizeof why) == 0, "%s",
          why);
    CHECK(ready(&b), "ready");
    CHECK(card_bridge_alive(&b, how, sizeof how) == 1, "still running");
    card_bridge_stop(&b, 0, how, sizeof how);
    CHECK(strcmp(how, "at the game's SIGTERM") == 0, "\"%s\"", how);

    /* ignores SIGTERM: SIGKILL */
    CHECK(card_bridge_start(fake("deaf"), "/dev/dri/card0", NULL, &b, why, sizeof why) == 0, "%s",
          why);
    CHECK(ready(&b), "ready");
    card_bridge_stop(&b, 0, how, sizeof how);
    CHECK(strcmp(how, "at the game's SIGKILL (it did not end at SIGTERM)") == 0, "\"%s\"", how);

    /* takes the request and never answers: given up at the limit, then
       ended by SIGTERM */
    CHECK(card_bridge_start(fake("mute"), "/dev/dri/card0", NULL, &b, why, sizeof why) == 0, "%s",
          why);
    CHECK(card_bridge_ready(&b, 150, how, sizeof how) == 0 &&
              strcmp(how, "it gave no answer within 0.1 s") == 0 && b.pid > 0,
          "\"%s\"", how);
    card_bridge_stop(&b, 0, how, sizeof how);
    CHECK(strcmp(how, "at the game's SIGTERM") == 0, "\"%s\"", how);
    /* answers, but not as a Wayland server does */
    CHECK(card_bridge_start(fake("junk"), "/dev/dri/card0", NULL, &b, why, sizeof why) == 0, "%s",
          why);
    CHECK(card_bridge_ready(&b, 60000, how, sizeof how) == 0, "junk taken for an answer");
    HAS(how, "its answer is not a Wayland server's");
    card_bridge_stop(&b, 20000, how, sizeof how);
    CHECK(b.pid == -1, "collected");

    /* not there */
    snprintf(text, sizeof text, "%s/no-such-program", s_dir);
    CHECK(card_bridge_start(text, "/dev/dri/card0", NULL, &b, why, sizeof why) == -1 &&
              b.pid == -1 && b.clientFd == -1,
          "a program that is not there");
    HAS(why, "no-such-program: No such file or directory");
    CHECK(card_bridge_alive(&b, how, sizeof how) == 0, "none: not running");
    card_bridge_stop(&b, 0, how, sizeof how); /* nothing to do, nothing to crash on */
}

static void write_text(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb");
    CHECK(f != NULL, "%s: %s", path, strerror(errno));
    if (f != NULL) {
        fputs(text, f);
        fclose(f);
    }
}

/* the bridge program with an X server (card_bridge_x.h): two files stand for
   the device's two nodes */
/* the X server's child whose bridge program has ended, whoever its parent is
   by then: it does not become the X server */
static void test_x_orphan(const char *card, const char *render)
{
    int ws[2], p[2], st = 0;
    CHECK(socketpair(AF_UNIX, SOCK_STREAM, 0, ws) == 0 && pipe(p) == 0, "sockets");
    for (int left = 0; left < 2; left++) {
        const pid_t pid = fork();
        if (pid == 0) {
            char v[300];
            close(ws[1]);
            snprintf(v, sizeof v, "%d %.120s %.120s", p[1], card, render);
            (void)setenv(CARD_BRIDGE_X_ENV, v, 1);
            snprintf(v, sizeof v, "%d", ws[0]);
            (void)setenv("WAYLAND_SOCKET", v, 1);
            execl(s_self, s_self, "/bin/true", (char *)NULL);
            _exit(99);
        }
        if (left == 0) {
            (void)waitpid(pid, &st, 0);
            CHECK(WIFEXITED(st) && WEXITSTATUS(st) == 0, "its bridge there: %x", (unsigned)st);
            close(ws[1]); /* the bridge program's end, gone for the next */
            ws[1] = dup(p[0]);
        } else {
            (void)waitpid(pid, &st, 0);
            CHECK(WIFEXITED(st) && WEXITSTATUS(st) == 125, "its bridge gone: %x", (unsigned)st);
        }
    }
    close(ws[0]);
    close(ws[1]);
    close(p[0]);
    close(p[1]);
}

/* the files of a killed run's X server, by its marker; a live run's and a
   display's whose lock is held stay */
static void test_x_sweep(void)
{
    char rt[1100], path[1300];
    const char *was = getenv("XDG_RUNTIME_DIR");
    char old[1100];
    int st = 0;
    snprintf(old, sizeof old, "%s", was != NULL ? was : "");
    snprintf(rt, sizeof rt, "%s/rt", s_dir);
    (void)mkdir(rt, 0700);
    (void)setenv("XDG_RUNTIME_DIR", rt, 1);
    const pid_t dead = fork();
    if (dead == 0) {
        _exit(0);
    }
    (void)waitpid(dead, &st, 0);
    static const char *const kFiles[] = {"DISPLAY-:41-wl", "DISPLAY-:41-wl.lock", "DISPLAY-:0-wl",
                                         "DISPLAY-:0-wl.lock"};
    for (size_t i = 0; i < 4; i++) {
        snprintf(path, sizeof path, "%s/%s", rt, kFiles[i]);
        write_text(path, "");
    }
    snprintf(path, sizeof path, "%s/" CARD_BRIDGE_X_MARK "%ld", rt, (long)dead);
    write_text(path, ":41");
    snprintf(path, sizeof path, "%s/" CARD_BRIDGE_X_MARK "%ld", rt, (long)getppid());
    write_text(path, ":0");
    CHECK(card_bridge_x_sweep() == 1, "one killed run's");
    for (size_t i = 0; i < 4; i++) {
        snprintf(path, sizeof path, "%s/%s", rt, kFiles[i]);
        CHECK((access(path, F_OK) == 0) == (i >= 2), "%s", kFiles[i]);
        (void)unlink(path);
    }
    snprintf(path, sizeof path, "%s/" CARD_BRIDGE_X_MARK "%ld", rt, (long)getppid());
    CHECK(access(path, F_OK) == 0, "a live run's marker stays");
    (void)unlink(path);
    if (old[0] != '\0') {
        (void)setenv("XDG_RUNTIME_DIR", old, 1);
    } else {
        (void)unsetenv("XDG_RUNTIME_DIR");
    }
}

/* a view whose last step is refused (no render node to bind over): the X
   server starts where the game is, not in the namespace made for it */
static void test_x_half_view(const char *card)
{
    char log[1200], why[300], how[160], text[1200], display[24], ns[64] = "", in[80];
    CardBridge b;

    CHECK(readlink("/proc/self/ns/user", ns, sizeof ns - 1) > 0, "this process's namespace");
    snprintf(in, sizeof in, "in %s\n", ns);
    snprintf(log, sizeof log, "%s/bridge-x-half.txt", s_dir);
    CHECK(card_bridge_x_start(fake("xup"), s_self, card, "no-render-node", log, &b, why,
                              sizeof why) == 0,
          "%s", why);
    CHECK(card_bridge_x_ready(&b, 60000, display, sizeof display, how, sizeof how) == 1, "\"%s\"",
          how);
    card_bridge_stop(&b, 0, how, sizeof how);
    log_text(log, text, sizeof text);
    HAS(text, "could not be made: ");
    HAS(text, in);
}

static void test_bridge_x(void)
{
    char log[1200], card[1100], render[1100], why[300], how[160], text[1200], display[24];
    CardBridge b;

    snprintf(log, sizeof log, "%s/bridge-x.txt", s_dir);
    snprintf(card, sizeof card, "%s/card0", s_dir);
    snprintf(render, sizeof render, "%s/renderD128", s_dir);
    write_text(card, "the primary node\n");
    write_text(render, "the render node\n");
    if (strlen(card) > 90) { /* the paths of a deep build folder: by the folder */
        CHECK(chdir(s_dir) == 0, "chdir %s", s_dir);
        snprintf(card, sizeof card, "card0");
        snprintf(render, sizeof render, "renderD128");
    }
    CHECK(card_bridge_x_start(fake("xup"), s_self, card, render, log, &b, why, sizeof why) == 0,
          "%s", why);
    CHECK(card_bridge_x_ready(&b, 60000, display, sizeof display, how, sizeof how) == 1 &&
              strcmp(display, ":9") == 0 && b.clientFd == -1,
          "display \"%s\", \"%s\"", display, how);
    CHECK(card_bridge_alive(&b, how, sizeof how) == 1, "it stays");
    CHECK(b.xPid > 0 && b.xPid != b.pid, "the X server's process (%ld)", b.xPid);
    card_bridge_stop(&b, 0, how, sizeof how);
    CHECK(strcmp(how, "at the game's SIGTERM") == 0 && b.pid == -1, "\"%s\"", how);
    log_text(log, text, sizeof text);
    CHECK(strstr(text, "WAYLAND_DISPLAY=.") != NULL, "the X server's Wayland name: %s", text);
    HAS(text, "the X server's end 0");
    if (strstr(text, "the X server's view of") != NULL) {
        /* no namespace for this user here (a container, a hardened system):
           the X server starts all the same */
        HAS(text, "the render node");
        printf("card_route_test: this system allows no namespace: the node's second name is not "
               "checked\n");
    } else {
        HAS(text, "the primary node");
    }
    log_text(render, text, sizeof text);
    HAS(text, "the render node"); /* outside, nothing changed */
    test_x_half_view(card);

    CHECK(card_bridge_x_start(fake("xends"), s_self, card, render, log, &b, why, sizeof why) == 0,
          "%s", why);
    CHECK(card_bridge_x_ready(&b, 60000, display, sizeof display, how, sizeof how) == 0 &&
              strcmp(how, "with status 1") == 0 && b.pid == -1 && display[0] == '\0',
          "\"%s\"", how);
    card_bridge_stop(&b, 0, how, sizeof how);
    CHECK(b.clientFd == -1, "the pipe closed");
    CHECK(card_bridge_x_start(fake("xmute"), s_self, card, render, log, &b, why, sizeof why) == 0,
          "%s", why);
    CHECK(card_bridge_x_ready(&b, 300, display, sizeof display, how, sizeof how) == 0,
          "no display");
    HAS(how, "its X server was not up within 0.3 s");
    card_bridge_stop(&b, 0, how, sizeof how);
    CHECK(card_bridge_x_start(fake("xodd"), s_self, card, render, log, &b, why, sizeof why) == 0,
          "%s", why);
    CHECK(card_bridge_x_ready(&b, 60000, display, sizeof display, how, sizeof how) == 0, "odd");
    HAS(how, "it named no display (\"nine\")");
    card_bridge_stop(&b, 0, how, sizeof how);
    CHECK(card_bridge_x_start(fake("xup"), "a\"b", card, render, log, &b, why, sizeof why) == -1 &&
              b.pid == -1 && b.clientFd == -1,
          "a program file that cannot be named to it");
    test_x_orphan(card, render);
    test_x_sweep();
}

/* the game's end without collecting its bridge: the kernel ends it */
static void test_parent_death(void)
{
    int p[2];
    pid_t mid;
    long pid = -1;
    CHECK(pipe(p) == 0, "pipe");
    mid = fork();
    if (mid == 0) {
        CardBridge b;
        char why[200];
        close(p[0]);
        if (card_bridge_start(fake("stay"), "/dev/dri/card0", NULL, &b, why, sizeof why) == 0 &&
            ready(&b)) {
            pid = b.pid;
        }
        if (write(p[1], &pid, sizeof pid) != (ssize_t)sizeof pid) {
            _exit(2);
        }
        _exit(0); /* without collecting it */
    }
    close(p[1]);
    CHECK(read(p[0], &pid, sizeof pid) == (ssize_t)sizeof pid && pid > 0, "the bridge's process");
    close(p[0]);
    (void)waitpid(mid, NULL, 0);
    if (pid > 0) {
        /* gone, or a process no one has collected yet: waited for, up to a
           generous ceiling, by what the kernel says of it */
        int gone = 0;
        for (int i = 0; i < 4000 && !gone; i++) {
            char path[64], st[256] = "";
            const struct timespec ts = {0, 5 * 1000 * 1000};
            FILE *f;
            snprintf(path, sizeof path, "/proc/%ld/stat", pid);
            f = fopen(path, "r");
            if (f == NULL) {
                gone = 1;
                break;
            }
            if (fgets(st, sizeof st, f) != NULL) {
                const char *close = strrchr(st, ')');
                gone = close != NULL && close[1] == ' ' && close[2] == 'Z';
            }
            fclose(f);
            if (!gone) {
                nanosleep(&ts, NULL);
            }
        }
        CHECK(gone, "the bridge (process %ld) outlived the process that started it", pid);
    }
}

#endif /* CR_TEST_LINUX */

/* The bridge program's lines while the game runs (card_bridge_echo.h): each
   once, a line half written left for the next read, repeats and what is past
   the block's count said as a number, a file begun again read from its
   start, the program's timing lines never. */
static char s_echo[2048];

static void echo_take(const char *text)
{
    const size_t n = strlen(s_echo);
    snprintf(s_echo + n, sizeof s_echo - n, "%s|", text);
}

static void echo_file(const char *path, const char *mode, const char *text)
{
    FILE *f = fopen(path, mode);
    if (f != NULL) {
        fputs(text, f);
        fclose(f);
    }
}

/* what a look at the file gives (now, replay the caller's), and the block's
   end */
static unsigned echo_look(CardBridgeEcho *e, const char *path, double now, unsigned replay)
{
    s_echo[0] = '\0';
    return card_bridge_echo(e, path, now, replay, echo_take);
}

static int echo_block_is(CardBridgeEcho *e, const char *want)
{
    s_echo[0] = '\0';
    card_bridge_echo_block(e, echo_take);
    return strcmp(s_echo, want) == 0;
}

static void test_echo(const char *dir)
{
    CardBridgeEcho e;
    char path[600], all[1024];
    FILE *f;

    memset(&e, 0, sizeof e);
    snprintf(path, sizeof path, "%s/crt-echo.txt", dir);
    (void)remove(path);
    CHECK(echo_look(&e, path, 1.0, 1) == 0 && s_echo[0] == '\0', "no file: no line");
    echo_file(path, "wb", "ScopeTimer x 3 ms\n\nfence timeout\nhalf");
    CHECK(echo_look(&e, path, 64.25, 1498) == 1 &&
              strcmp(s_echo, "fence timeout (read at 64.2 s, after replay 1498)|") == 0,
          "the whole line alone, with its time and replay (%s)", s_echo);
    CHECK(echo_look(&e, path, 64.4, 1500) == 0 && s_echo[0] == '\0', "nothing new (%s)", s_echo);
    echo_file(path, "ab", " done\n");
    CHECK(echo_look(&e, path, 64.5, 1501) == 1 &&
              strcmp(s_echo, "half done (read at 64.5 s, after replay 1501)|") == 0,
          "the line once it is whole (%s)", s_echo);
    /* the program's file has the time too, after a whole line only, and our
       own line is not echoed */
    all[0] = '\0';
    f = fopen(path, "rb");
    if (f != NULL) {
        all[fread(all, 1, sizeof all - 1, f)] = '\0';
        fclose(f);
    }
    CHECK(
        strstr(all, "half done\n[ico_pc: the 1 line above read at 64.5 s, after replay 1501]\n") !=
            NULL,
        "the time in the program's file (%s)", all);
    CHECK(echo_look(&e, path, 64.6, 1502) == 0 && s_echo[0] == '\0',
          "our own line is not echoed (%s)", s_echo);
    CHECK(echo_block_is(&e, ""), "nothing counted (%s)", s_echo);
    echo_file(path, "ab", "a\na\nb\nc\nd\ne\n");
    CHECK(echo_look(&e, path, 70.0, 1600) == CARD_BRIDGE_ECHO_BLOCK, "the block's four (%s)",
          s_echo);
    echo_file(path, "ab", "f\n");
    CHECK(echo_look(&e, path, 71.5, 1622) == 0, "the block's count is over its looks (%s)", s_echo);
    CHECK(echo_block_is(&e,
                        "(3 more in these 10 s, 3 in all: its file has them; 2 at 70.0 s, after "
                        "replay 1600; 1 at 71.5 s, after replay 1622)|"),
          "a repeat and those past the fourth counted, with their times (%s)", s_echo);
    echo_file(path, "wb", "again\n");
    CHECK(echo_look(&e, path, 80.0, 1700) == 1 && strncmp(s_echo, "again (", 7) == 0,
          "a file begun again (%s)", s_echo);
    e.written = CARD_BRIDGE_ECHO_RUN;
    echo_file(path, "ab", "late\n");
    CHECK(echo_look(&e, path, 81.0, 1701) == 0 && s_echo[0] == '\0' && echo_block_is(&e, ""),
          "past the run's count: nothing (%s)", s_echo);
    e.skipped = 99;
    echo_file(path, "ab", "later\n");
    CHECK(echo_look(&e, path, 82.0, 1702) == 0, "nor here (%s)", s_echo);
    s_echo[0] = '\0';
    card_bridge_echo_block(&e, echo_take);
    CHECK(strstr(s_echo, "(1 more") == s_echo, "and at the hundredth the number (%s)", s_echo);
}

int main(int argc, char **argv)
{
#if CR_TEST_LINUX
    {
        if (getenv(CARD_BRIDGE_X_ENV) != NULL && strstr(argv[0], "crfake-") == NULL) {
            return card_bridge_x_child_main(argc, argv);
        }
        const int f = fake_main(argc, argv);
        if (f != 0) {
            return f;
        }
    }
#endif
    test_plan();
    test_judge();
    test_lines();
    test_kept();
    test_x11();
    test_echo(argc > 1 ? argv[1] : ".");
#if CR_TEST_LINUX
    if (argc < 2) {
        fprintf(stderr, "usage: card_route_test <work folder>\n");
        return 2;
    }
    {
        const ssize_t n = readlink("/proc/self/exe", s_self, sizeof s_self - 1);
        if (n <= 0) {
            fprintf(stderr, "card_route_test: /proc/self/exe is not readable\n");
            return 2;
        }
        s_self[n] = '\0';
        snprintf(s_dir, sizeof s_dir, "%s/crt", argv[1]);
        if (mkdir(s_dir, 0700) != 0 && errno != EEXIST) {
            fprintf(stderr, "card_route_test: mkdir %s: %s\n", s_dir, strerror(errno));
            return 2;
        }
    }
    test_bridge();
    test_bridge_x();
    test_parent_death();
#else
    (void)argc;
    (void)argv;
#endif
    if (failures != 0) {
        printf("card_route_test: %d failure(s)\n", failures);
        return 1;
    }
    printf("card_route_test: all passed\n");
    return 0;
}
