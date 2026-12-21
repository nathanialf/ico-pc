/*
 * port/platform/test/start_guard_test.c
 *
 * start_guard.h's pure part with fake last-run facts: where a start ended,
 * the counts file, the display order (ChromeOS's own, the probes' answers,
 * two ends in a row, the driver that worked kept first), the next Graphics
 * API after two ends (the note's start, the version that forgets it), what
 * is never counted (a requested end, a run still starting, a window the
 * player closed), /proc's stat fields and the log's last lines, and the
 * step named when the window system does not answer.
 */
#include "start_guard.h"

#include <stdio.h>
#include <string.h>

static int s_fail;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "start_guard_test: %s:%d: ", __FILE__, __LINE__);                      \
            fprintf(stderr, __VA_ARGS__);                                                          \
            fputc('\n', stderr);                                                                   \
            s_fail = 1;                                                                            \
        }                                                                                          \
    } while (0)

static void facts(LastRunFacts *f, int phase, int end, const char *phaseText)
{
    memset(f, 0, sizeof *f);
    f->found = 1;
    f->phase = phase;
    f->end = end;
    f->state[LAST_RUN_PHASE] = LAST_RUN_SLOT_READ;
    snprintf(f->value[LAST_RUN_PHASE], sizeof f->value[LAST_RUN_PHASE], "%s", phaseText);
}

static void test_classify(void)
{
    LastRunFacts f;
    StartEnd e;
    /* issue 243's log: v0.12.6's step (no driver named): not this file's */
    facts(&f, LAST_RUN_PHASE_STARTING, LAST_RUN_END_RUNNING,
          "starting: ico_pc: start: the game data is ready; opening the window and the renderer "
          "(since 0.1 s)");
    start_guard_classify(&f, 0, &e);
    CHECK(e.known && e.at == START_AT_NONE && !e.passed, "v0.12.6 step: %d", e.at);
    /* the display's step */
    facts(&f, LAST_RUN_PHASE_STARTING, LAST_RUN_END_RUNNING,
          "starting: " START_GUARD_STEP_DISPLAY "x11 video driver first (the order: x11,wayland) "
          "(since 0.1 s)");
    start_guard_classify(&f, 0, &e);
    CHECK(e.at == START_AT_DISPLAY && strcmp(e.name, "x11") == 0, "display: %d %s", e.at, e.name);
    /* as last_run.c writes it: the step without "window: start: " (the
       harness's SIGPIPE run's last-run.txt, word for word) */
    facts(&f, LAST_RUN_PHASE_STARTING, LAST_RUN_END_UNKNOWN,
          "starting: opening the display with SDL's x11 video driver first (the order: "
          "x11,wayland) (since 0.5 s)");
    start_guard_classify(&f, 0, &e);
    CHECK(e.at == START_AT_DISPLAY && strcmp(e.name, "x11") == 0, "as written: %d %s", e.at,
          e.name);
    facts(&f, LAST_RUN_PHASE_STARTING, LAST_RUN_END_RUNNING,
          "starting: creating the opengl window (since 0.7 s)");
    start_guard_classify(&f, 0, &e);
    CHECK(e.at == START_AT_RENDERER && strcmp(e.name, "opengl") == 0, "window as written: %s",
          e.name);
    facts(&f, LAST_RUN_PHASE_STARTING, LAST_RUN_END_RUNNING,
          "starting: opening the display with SDL's x11 video driver first (the order: "
          "x11,wayland) (since 0.1 s)");
    /* the same ended by a signal (end_watch.h's words: an unknown end) */
    f.end = LAST_RUN_END_UNKNOWN;
    start_guard_classify(&f, 0, &e);
    CHECK(e.at == START_AT_DISPLAY, "signal end counts");
    /* a clean end there (the player closed the box): not counted */
    f.end = LAST_RUN_END_CLEAN;
    start_guard_classify(&f, 0, &e);
    CHECK(e.at == START_AT_NONE && e.passed, "clean end");
    /* still running there: counted whatever the file says */
    start_guard_classify(&f, 1, &e);
    CHECK(e.at == START_AT_DISPLAY && !e.stillStarting, "stuck run");
    /* an end asked for from outside while the display opened (the terminal
       closed, Ctrl+C, a logout; end_watch.c's words): not counted, and the
       counts are not reset either */
    {
        static const char *const asked[] = {
            "ended by SIGTERM (a request to end the program), sent by process 4242 (user 1000)",
            "ended by SIGINT (Ctrl+C in the terminal the game was started from), sent by the "
            "kernel",
            "ended by SIGHUP (the terminal or session the game was started from closed), sent "
            "by the kernel",
            "ended by SIGQUIT (a request to end the program with a core dump), sender not known",
        };
        for (size_t i = 0; i < sizeof asked / sizeof asked[0]; i++) {
            f.end = LAST_RUN_END_UNKNOWN;
            f.state[LAST_RUN_END] = LAST_RUN_SLOT_READ;
            snprintf(f.value[LAST_RUN_END], sizeof f.value[LAST_RUN_END], "%s", asked[i]);
            start_guard_classify(&f, 0, &e);
            CHECK(e.known && e.at == START_AT_NONE && e.requested && !e.passed, "asked: %s",
                  asked[i]);
        }
        /* SIGPIPE is no request: counted */
        snprintf(f.value[LAST_RUN_END], sizeof f.value[LAST_RUN_END],
                 "ended by SIGPIPE (a write to a pipe or socket whose other end is closed, such "
                 "as the display server's connection), sent by the kernel");
        start_guard_classify(&f, 0, &e);
        CHECK(e.at == START_AT_DISPLAY && !e.requested, "SIGPIPE counts");
    }
    /* the renderer's steps */
    facts(&f, LAST_RUN_PHASE_STARTING, LAST_RUN_END_CRASH,
          "starting: window: start: creating the vulkan window (since 0.4 s)");
    start_guard_classify(&f, 0, &e);
    CHECK(e.at == START_AT_RENDERER && strcmp(e.name, "vulkan") == 0, "window: %s", e.name);
    facts(&f, LAST_RUN_PHASE_STARTING, LAST_RUN_END_RUNNING,
          "starting: window: start: starting the renderer on opengl (the device and its shaders) "
          "(since 1.0 s)");
    start_guard_classify(&f, 0, &e);
    CHECK(e.at == START_AT_RENDERER && strcmp(e.name, "opengl") == 0, "renderer: %s", e.name);
    /* the previous run still running while its renderer starts (a second
       launch during a long first start): not an end, not counted, the
       counts as they were; with the window being made the same */
    start_guard_classify(&f, 1, &e);
    CHECK(e.known && e.at == START_AT_NONE && e.stillStarting && !e.passed &&
              strcmp(e.name, "opengl") == 0,
          "still starting: %d %s", e.at, e.name);
    {
        StartGuardState s;
        memset(&s, 0, sizeof s);
        snprintf(s.rendererName, sizeof s.rendererName, "opengl");
        s.rendererCount = 1;
        s.displayCount = 1;
        start_guard_count(&s, &e);
        CHECK(s.rendererCount == 1 && s.displayCount == 1, "still starting: counts kept (%d %d)",
              s.rendererCount, s.displayCount);
    }
    facts(&f, LAST_RUN_PHASE_STARTING, LAST_RUN_END_RUNNING,
          "starting: creating the vulkan window (since 0.7 s)");
    start_guard_classify(&f, 1, &e);
    CHECK(e.at == START_AT_NONE && e.stillStarting, "still making the window");
    /* the window closed by the player while the start-up screen ran: the
       close is latched and taken by the first pump after the start
       (window_host.c s_quitLatched), the run ends through its own steps and
       writes "clean" (ico_window_close).  Whatever the phase the file
       holds then, a clean end is never counted and resets the counts */
    {
        static const int phases[] = {LAST_RUN_PHASE_STARTING, LAST_RUN_PHASE_SET,
                                     LAST_RUN_PHASE_SELFTEST, LAST_RUN_PHASE_GAME};
        for (size_t i = 0; i < sizeof phases / sizeof phases[0]; i++) {
            facts(&f, phases[i], LAST_RUN_END_CLEAN,
                  phases[i] == LAST_RUN_PHASE_STARTING
                      ? "starting: starting the renderer on opengl (the device and its shaders) "
                        "(since 40.0 s)"
                      : "the start-up set: 12 of 684 (since 3.0 s)");
            start_guard_classify(&f, 0, &e);
            CHECK(e.known && e.at == START_AT_NONE && e.passed, "closed by the player: phase %d",
                  phases[i]);
        }
        /* and a run ended without a word inside the start-up screen (past
           the window and the renderer) is not the API's either */
        facts(&f, LAST_RUN_PHASE_SET, LAST_RUN_END_RUNNING,
              "the start-up set: 12 of 684 (since 3.0 s)");
        start_guard_classify(&f, 0, &e);
        CHECK(e.at == START_AT_NONE && e.passed, "ended in the start-up set");
    }
    /* past the start: counts reset */
    facts(&f, LAST_RUN_PHASE_PLAY, LAST_RUN_END_RUNNING, "play: stage 3");
    start_guard_classify(&f, 0, &e);
    CHECK(e.passed && e.at == START_AT_NONE, "play passed");
    /* no previous run */
    start_guard_classify(NULL, 0, &e);
    CHECK(!e.known, "nothing");
}

static void test_file_and_counts(void)
{
    StartGuardState s, t;
    StartEnd e;
    char text[512];
    memset(&s, 0, sizeof s);
    memset(&e, 0, sizeof e);
    e.known = 1;
    e.at = START_AT_DISPLAY;
    snprintf(e.name, sizeof e.name, "x11");
    start_guard_count(&s, &e);
    start_guard_count(&s, &e);
    CHECK(s.displayCount == 2 && strcmp(s.displayName, "x11") == 0, "two x11 ends");
    snprintf(e.name, sizeof e.name, "wayland");
    start_guard_count(&s, &e);
    CHECK(s.displayCount == 1 && strcmp(s.displayName, "wayland") == 0, "another driver: 1");
    e.at = START_AT_RENDERER;
    snprintf(e.name, sizeof e.name, "vulkan");
    start_guard_count(&s, &e);
    CHECK(s.rendererCount == 1 && s.displayCount == 0, "renderer end: the display came up");
    snprintf(s.displayWorked, sizeof s.displayWorked, "wayland");
    snprintf(s.rendererAvoid, sizeof s.rendererAvoid, "vulkan");
    start_guard_format(&s, text, sizeof text);
    start_guard_parse(text, &t);
    CHECK(t.rendererCount == 1 && strcmp(t.rendererName, "vulkan") == 0 &&
              strcmp(t.displayWorked, "wayland") == 0 && strcmp(t.rendererAvoid, "vulkan") == 0,
          "round trip: %s", text);
    /* junk lines and bad names are left out */
    start_guard_parse("# c\ndisplay X11; 3\nrenderer ../x 4\nnonsense\ndisplay_worked wayland\n",
                      &t);
    CHECK(t.displayCount == 0 && t.rendererCount == 0 && strcmp(t.displayWorked, "wayland") == 0,
          "junk: %d %d", t.displayCount, t.rendererCount);
    /* the version line: kept through a round trip, spaces and all */
    {
        StartGuardState v;
        char was[START_GUARD_NAME_MAX];
        memset(&v, 0, sizeof v);
        snprintf(v.rendererAvoid, sizeof v.rendererAvoid, "vulkan");
        snprintf(v.rendererName, sizeof v.rendererName, "vulkan");
        v.rendererCount = 2;
        snprintf(v.displayWorked, sizeof v.displayWorked, "wayland");
        /* a file without the line (none was written before): another version */
        CHECK(start_guard_version(&v, "v0.12.7 (commit abc1234)", was) == 1 &&
                  strcmp(was, "vulkan") == 0 && v.rendererAvoid[0] == '\0' &&
                  v.rendererCount == 0 && strcmp(v.displayWorked, "wayland") == 0 &&
                  strcmp(v.version, "v0.12.7 (commit abc1234)") == 0,
              "no version line: forgotten (%s)", v.version);
        start_guard_format(&v, text, sizeof text);
        CHECK(strstr(text, "version v0.12.7 (commit abc1234)\n") != NULL, "version line: %s", text);
        start_guard_parse(text, &t);
        CHECK(strcmp(t.version, "v0.12.7 (commit abc1234)") == 0, "version read: %s", t.version);
        /* the same version: the mark stands, start after start */
        snprintf(t.rendererAvoid, sizeof t.rendererAvoid, "vulkan");
        CHECK(start_guard_version(&t, "v0.12.7 (commit abc1234)", was) == 0 &&
                  strcmp(t.rendererAvoid, "vulkan") == 0,
              "same version: kept");
        start_guard_format(&t, text, sizeof text);
        start_guard_parse(text, &v);
        CHECK(strcmp(v.rendererAvoid, "vulkan") == 0 &&
                  start_guard_version(&v, "v0.12.7 (commit abc1234)", was) == 0,
              "same version after a round trip");
        /* another version (or another build of it): tried again */
        CHECK(start_guard_version(&v, "v0.12.8 (commit def5678)", was) == 1 &&
                  strcmp(was, "vulkan") == 0 && v.rendererAvoid[0] == '\0',
              "new version: forgotten");
        {
            const char *linux3[] = {"vulkan", "opengl", "opengles"};
            char why[400];
            CHECK(start_guard_renderer("vulkan", &v, linux3, 3, why, sizeof why, NULL) == NULL,
                  "new version: Vulkan again");
        }
        /* nothing passed over: 0, the version still recorded */
        memset(&v, 0, sizeof v);
        CHECK(start_guard_version(&v, "v0.12.8 (commit def5678)", was) == 0 && was[0] == '\0' &&
                  strcmp(v.version, "v0.12.8 (commit def5678)") == 0,
              "nothing to forget");
        /* no version known: nothing done */
        snprintf(v.rendererAvoid, sizeof v.rendererAvoid, "opengl");
        CHECK(start_guard_version(&v, "", was) == 0 && start_guard_version(&v, NULL, was) == 0 &&
                  strcmp(v.rendererAvoid, "opengl") == 0,
              "no version");
    }
    /* a start that passed resets the counts, keeps the marks */
    e.passed = 1;
    start_guard_count(&s, &e);
    CHECK(s.rendererCount == 0 && s.displayCount == 0 && s.rendererAvoid[0] != '\0', "passed");
}

static void test_display_order(void)
{
    StartGuardState s;
    char order[32], why[400];
    const int none[2] = {-1, -1};
    memset(&s, 0, sizeof s);
    /* the plain starts: X11 first off ChromeOS, Wayland first on it */
    CHECK(!start_guard_display_order(0, &s, none, order, sizeof order, why, sizeof why) &&
              strcmp(order, "x11,wayland") == 0,
          "desktop: %s", order);
    CHECK(!start_guard_display_order(1, &s, none, order, sizeof order, why, sizeof why) &&
              strcmp(order, "wayland,x11") == 0 && strstr(why, "ChromeOS") != NULL,
          "ChromeOS: %s (%s)", order, why);
    /* one end in X11's start-up: the probes decide */
    snprintf(s.displayName, sizeof s.displayName, "x11");
    s.displayCount = 1;
    CHECK(start_guard_display_probe_wanted(&s), "probe wanted");
    {
        const int p[2] = {0, 1}; /* x11 failed, wayland opened */
        CHECK(start_guard_display_order(0, &s, p, order, sizeof order, why, sizeof why) &&
                  strcmp(order, "wayland,x11") == 0,
              "probe swap: %s", order);
    }
    {
        const int p[2] = {1, 1}; /* both opened in a child: one end is not enough */
        CHECK(!start_guard_display_order(0, &s, p, order, sizeof order, why, sizeof why),
              "both open: %s", order);
    }
    /* two ends in a row: the other first, whatever the probes said */
    s.displayCount = 2;
    {
        const int p[2] = {1, 1};
        CHECK(start_guard_display_order(0, &s, p, order, sizeof order, why, sizeof why) &&
                  strcmp(order, "wayland,x11") == 0 && strstr(why, "2 starts in a row") != NULL,
              "two ends: %s (%s)", order, why);
    }
    CHECK(start_guard_display_order(0, &s, none, order, sizeof order, why, sizeof why) &&
              strcmp(order, "wayland,x11") == 0,
          "two ends, no probe: %s", order);
    /* ChromeOS, Wayland died twice: X11 first */
    snprintf(s.displayName, sizeof s.displayName, "wayland");
    CHECK(start_guard_display_order(1, &s, none, order, sizeof order, why, sizeof why) &&
              strcmp(order, "x11,wayland") == 0,
          "ChromeOS wayland twice: %s", order);
    /* the driver that worked stays first, until it ends two starts */
    memset(&s, 0, sizeof s);
    snprintf(s.displayWorked, sizeof s.displayWorked, "wayland");
    CHECK(start_guard_display_order(0, &s, none, order, sizeof order, why, sizeof why) &&
              strcmp(order, "wayland,x11") == 0,
          "worked: %s", order);
    snprintf(s.displayName, sizeof s.displayName, "wayland");
    s.displayCount = 2;
    CHECK(!start_guard_display_order(0, &s, none, order, sizeof order, why, sizeof why) &&
              strcmp(order, "x11,wayland") == 0,
          "worked then died twice: %s", order);
}

static void test_renderer(void)
{
    StartGuardState s;
    char why[400];
    const char *linux3[] = {"vulkan", "opengl", "opengles"};
    int fresh = -1;
    memset(&s, 0, sizeof s);
    CHECK(start_guard_renderer("vulkan", &s, linux3, 3, why, sizeof why, &fresh) == NULL && !fresh,
          "no ends");
    snprintf(s.rendererName, sizeof s.rendererName, "vulkan");
    s.rendererCount = 1;
    CHECK(start_guard_renderer("vulkan", &s, linux3, 3, why, sizeof why, &fresh) == NULL && !fresh,
          "one end");
    s.rendererCount = 2;
    const char *n = start_guard_renderer("vulkan", &s, linux3, 3, why, sizeof why, &fresh);
    CHECK(n != NULL && strcmp(n, "opengl") == 0 && strcmp(s.rendererAvoid, "vulkan") == 0 &&
              strstr(why, "Vulkan ended the last two starts") != NULL,
          "two ends: %s (%s)", n ? n : "NULL", why);
    CHECK(fresh == 1, "the start that makes the switch: the note's start");
    /* the same start asked again (the counts as they are): no longer fresh */
    n = start_guard_renderer("vulkan", &s, linux3, 3, why, sizeof why, &fresh);
    CHECK(n != NULL && fresh == 0, "asked again: not fresh");
    /* the mark alone keeps it passed over, with the log's words and no
       note: the last starts used OpenGL */
    s.rendererCount = 0;
    n = start_guard_renderer("vulkan", &s, linux3, 3, why, sizeof why, &fresh);
    CHECK(n != NULL && strcmp(n, "opengl") == 0 && fresh == 0 &&
              strstr(why, "two starts in a row before") != NULL,
          "avoid mark: %s (%s)", n ? n : "NULL", why);
    /* OpenGL ES wraps to Vulkan */
    memset(&s, 0, sizeof s);
    snprintf(s.rendererAvoid, sizeof s.rendererAvoid, "opengles");
    n = start_guard_renderer("opengles", &s, linux3, 3, why, sizeof why, &fresh);
    CHECK(n != NULL && strcmp(n, "vulkan") == 0, "wrap: %s", n ? n : "NULL");
    /* one API only: nothing to move to */
    n = start_guard_renderer("opengles", &s, linux3 + 2, 1, why, sizeof why, NULL);
    CHECK(n == NULL, "one API");
}

static void test_proc_and_tail(void)
{
    char st = 0, out[256];
    unsigned long long t = 0;
    /* a comm with spaces and a parenthesis */
    const char *stat = "5219 (ico pc) x) S 1 5219 5219 0 -1 4194560 1 0 0 0 1 2 0 0 20 0 9 0 "
                       "123456 1000 50 18446744073709551615 0 0";
    CHECK(start_guard_stat_fields(stat, &st, &t) == 0 && st == 'S' && t == 123456, "stat: %c %llu",
          st, t);
    CHECK(start_guard_stat_fields("garbage", &st, &t) == -1, "garbage");
    const char *log = "a\nb\n\nX Error of failed request: BadWindow\n  Major opcode: 2\n";
    CHECK(start_guard_tail_lines(log, strlen(log), 2, out, sizeof out) == 2 &&
              strcmp(out, "X Error of failed request: BadWindow |   Major opcode: 2") == 0,
          "tail: %s", out);
    CHECK(start_guard_tail_lines("", 0, 3, out, sizeof out) == 0 && out[0] == '\0', "empty");
    CHECK(strcmp(start_guard_pretty("opengles"), "OpenGL ES") == 0, "pretty");
}

/* the socket names below are parsed, never opened */
static const char k_x0[] = "/tmp/.X11-unix/X0";   /* test-paths: ok */
static const char k_x12[] = "/tmp/.X11-unix/X12"; /* test-paths: ok */
static const char k_x1[] = "/tmp/.X11-unix/X1";   /* test-paths: ok */
static const char k_dbusAbs[] = "/tmp/dbus-AbC";  /* test-paths: ok */
static const char k_dbusAddr[] =
    "unix:abstract=/tmp/dbus-AbC,guid=12;tcp:host=x"; /* test-paths: ok */

static void test_sockets(void)
{
    char p[256];
    int abs = -1;
    CHECK(start_guard_x_socket(":0", p, sizeof p) == 0 && strcmp(p, k_x0) == 0, "x :0 %s", p);
    CHECK(start_guard_x_socket(":12.0", p, sizeof p) == 0 && strcmp(p, k_x12) == 0, "x :12.0 %s",
          p);
    CHECK(start_guard_x_socket("unix:1", p, sizeof p) == 0 && strcmp(p, k_x1) == 0, "x unix:1 %s",
          p);
    CHECK(start_guard_x_socket("host:0", p, sizeof p) == 0 && p[0] == '\0', "x tcp");
    CHECK(start_guard_x_socket("garbage", p, sizeof p) == -1, "x garbage");
    CHECK(start_guard_wayland_socket("wayland-0", "/run/user/1000", p, sizeof p) == 0 &&
              strcmp(p, "/run/user/1000/wayland-0") == 0,
          "wl %s", p);
    CHECK(start_guard_wayland_socket("wayland-0", NULL, p, sizeof p) == -1, "wl no dir");
    CHECK(start_guard_dbus_socket("unix:path=/run/user/1000/bus", p, sizeof p, &abs) == 0 &&
              strcmp(p, "/run/user/1000/bus") == 0 && abs == 0,
          "dbus path %s", p);
    CHECK(start_guard_dbus_socket(k_dbusAddr, p, sizeof p, &abs) == 0 &&
              strcmp(p, k_dbusAbs) == 0 && abs == 1,
          "dbus abstract %s", p);
    CHECK(start_guard_dbus_socket("tcp:host=localhost,port=1", p, sizeof p, &abs) == 0 &&
              p[0] == '\0',
          "dbus tcp");
}

/* The step named when no window can open (issue 243's diagnostic report: a
   Chromebook's Linux up for 144333 s whose DISPLAY :0 socket refused and
   whose Wayland socket took a connection without the compositor answering):
   the words, word for word, and the cases that name none */
static void test_window_step(void)
{
    static const char k_cros[] =
        "Linux's window system on this Chromebook has stopped answering, so no window can open. "
        "Linux has to start again. Try this: right-click the Terminal icon on the shelf, choose "
        "\"Shut down Linux\", then open the Terminal and start the game again.";
    /* with the window bridge's units installed: the line that restarts
       them, after the sure way, as something that may also work */
    static const char k_bridge[] =
        " If you would rather keep Linux running, this line in the Terminal may also work (it "
        "restarts Linux's window system alone and asks for no password): systemctl --user "
        "restart sommelier@0.service sommelier-x@0.service";
    static const char k_other[] =
        "The window system of this session does not answer, so no window can open. Try logging "
        "out and in again, or restart the computer, then start the game again.";
    char t[2400], want[2400], tiny[10];
    size_t n;
    /* the start that did not return */
    n = start_guard_window_step(1, 1, 1, 0, t, sizeof t);
    CHECK(strcmp(t, k_cros) == 0 && n == sizeof k_cros - 1, "cros hung: %s", t);
    CHECK(start_guard_window_step(1, 1, 0, 0, t, sizeof t) > 0 && strcmp(t, k_cros) == 0,
          "cros hung, no display named: %s", t);
    n = start_guard_window_step(1, 1, 1, 1, t, sizeof t);
    snprintf(want, sizeof want, "%s%s", k_cros, k_bridge);
    CHECK(strcmp(t, want) == 0 && n == strlen(want) && n < START_GUARD_STEP_MAX,
          "cros hung, the bridge's units there: %s", t);
    CHECK(strstr(t, "Shut down Linux") < strstr(t, "systemctl"), "the sure way first");
    CHECK(strstr(t, START_GUARD_BRIDGE_RESTART) != NULL, "the line as it is typed");
    n = start_guard_window_step(0, 1, 1, 0, t, sizeof t);
    CHECK(strcmp(t, k_other) == 0 && n == sizeof k_other - 1, "other hung: %s", t);
    /* off ChromeOS the bridge's line is never named */
    (void)start_guard_window_step(0, 1, 1, 1, t, sizeof t);
    CHECK(strcmp(t, k_other) == 0, "other hung, units by chance: %s", t);
    /* every video driver failed: ChromeOS with a display named only */
    CHECK(start_guard_window_step(1, 0, 1, 0, t, sizeof t) > 0 && strcmp(t, k_cros) == 0,
          "cros failed: %s", t);
    (void)start_guard_window_step(1, 0, 1, 1, t, sizeof t);
    CHECK(strcmp(t, want) == 0, "cros failed, the bridge's units there: %s", t);
    snprintf(t, sizeof t, "x");
    CHECK(start_guard_window_step(1, 0, 0, 1, t, sizeof t) == 0 && t[0] == '\0',
          "cros, a remote login: %s", t);
    snprintf(t, sizeof t, "x");
    CHECK(start_guard_window_step(0, 0, 1, 0, t, sizeof t) == 0 && t[0] == '\0', "other failed: %s",
          t);
    /* no privileged command; and nothing about restarting the Chromebook,
       which is not known to be needed or enough (Linux starting again is) */
    CHECK(strstr(k_cros, "sudo") == NULL && strstr(k_other, "sudo") == NULL &&
              strstr(k_bridge, "sudo") == NULL,
          "no sudo");
    CHECK(strstr(k_cros, "the Chromebook") == NULL, "no Chromebook restart");
    /* cut at the size, NUL-ended; no buffer */
    CHECK(start_guard_window_step(1, 1, 1, 1, tiny, sizeof tiny) == sizeof tiny - 1 &&
              strcmp(tiny, "Linux's w") == 0,
          "cut: %s", tiny);
    CHECK(start_guard_window_step(1, 1, 1, 1, NULL, 0) == 0, "no buffer");

    /* the Terminal's lines at the display's start limit */
    n = start_guard_limit_words(1, 0, 30, "wayland", "/home/u/ico/logs", t, sizeof t);
    CHECK(n == strlen(t), "limit length");
    snprintf(want, sizeof want,
             "ico_pc: the game's window did not open: the window system gave no answer for 30 s "
             "(the game asked Wayland first). The log is in /home/u/ico/logs.\nico_pc: %s\n",
             k_cros);
    CHECK(strcmp(t, want) == 0, "cros limit: %s", t);
    (void)start_guard_limit_words(1, 1, 30, "wayland", "/home/u/ico/logs", t, sizeof t);
    snprintf(want, sizeof want,
             "ico_pc: the game's window did not open: the window system gave no answer for 30 s "
             "(the game asked Wayland first). The log is in /home/u/ico/logs.\nico_pc: %s%s\n",
             k_cros, k_bridge);
    CHECK(strcmp(t, want) == 0, "cros limit with the bridge's line: %s", t);
    (void)start_guard_limit_words(0, 0, 45, "x11", NULL, t, sizeof t);
    snprintf(want, sizeof want,
             "ico_pc: the game's window did not open: the window system gave no answer for 45 s "
             "(the game asked X11 first).\nico_pc: %s\n",
             k_other);
    CHECK(strcmp(t, want) == 0, "other limit: %s", t);
    (void)start_guard_limit_words(0, 0, 45, "", "", t, sizeof t);
    snprintf(want, sizeof want,
             "ico_pc: the game's window did not open: the window system gave no answer for 45 "
             "s.\nico_pc: %s\n",
             k_other);
    CHECK(strcmp(t, want) == 0, "no driver named: %s", t);
    CHECK(start_guard_limit_words(1, 1, 30, "wayland", NULL, tiny, sizeof tiny) == sizeof tiny - 1,
          "limit cut");
}

int main(void)
{
    test_window_step();
    test_sockets();
    test_classify();
    test_file_and_counts();
    test_display_order();
    test_renderer();
    test_proc_and_tail();
    if (s_fail) {
        return 1;
    }
    printf("start_guard: ok\n");
    return 0;
}
