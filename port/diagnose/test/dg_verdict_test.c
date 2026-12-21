/*
 * port/diagnose/test/dg_verdict_test.c
 *
 * The diagnostic program's summary (dg_verdict.h) over fake results, one
 * case for each row of its decision table:
 *   - a graphics chip on OpenGL, Vulkan on the processor (WSL's d3d12): use
 *     OpenGL, reachable, the note that Vulkan draws with the processor
 *   - every API on the processor, ChromeOS, no render node: the cause is
 *     ChromeOS's setting, with the flag
 *   - the node there, the user not in its group: the group named
 *   - the group listed but not held: Linux not started again
 *   - another refusal (EPERM)
 *   - the node opens, virtio_gpu without virgl or Venus: no 3D offered
 *   - the node opens, the driver's own words
 *   - X11 ended by SIGPIPE in its start, Wayland works (ChromeOS): Wayland
 *     first, the window line names the SIGPIPE
 *   - nothing opens a window at all
 *   - nothing opens a window because the session's window system has
 *     stopped answering (issue 243's report from a Chromebook): the step to
 *     try first, before the graphics device's cause, with the uptime;
 *     and with ChromeOS's window bridge known: its service failed, running
 *     but silent, a process held, kept being started again, no such
 *     services, no process: the Terminal line that restarts it second,
 *     only where its units exist
 *   - the uptime's words and the progress window's words
 *   - a window opens, every API fails
 *   - the quickest processor combination is picked, ties broken by the
 *     game's own order
 *   - a processor-drawn combination whose timer disagrees with its wall time
 *   - the speed classes
 */
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>

#include "dg_verdict.h"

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

#define HAS(text, words)                                                                           \
    CHECK(strstr((text), (words)) != NULL, "no \"%s\" in:\n%s", (words), (text))
#define LACKS(text, words)                                                                         \
    CHECK(strstr((text), (words)) == NULL, "\"%s\" should not be in:\n%s", (words), (text))

static void works(DgCombo *c, int software, const char *device, double texa, double shade)
{
    memset(c, 0, sizeof *c);
    c->ran = 1;
    c->reached = DG_STEP_MEASURED;
    c->software = software;
    snprintf(c->device, sizeof c->device, "%s", device);
    c->texaNs = texa;
    c->shadeNs = shade;
    c->presentMs = 12.0;
}

static void fails(DgCombo *c, DgStep reached, const char *words, int sig, int limit)
{
    memset(c, 0, sizeof *c);
    c->ran = 1;
    c->reached = reached;
    c->software = -1;
    snprintf(c->failWords, sizeof c->failWords, "%s", words);
    c->endSig = sig;
    c->endLimit = limit;
}

/* every combination on llvmpipe at the Chromebook's speed */
static void all_soft(DgFacts *f, double texa)
{
    for (int v = 0; v < DG_VIDEOS; v++) {
        for (int a = 0; a < DG_APIS; a++) {
            works(&f->combo[v][a], 1, "llvmpipe (LLVM 19.1.7, 128 bits)", texa, texa / 4.0);
        }
    }
}

static void base(DgFacts *f)
{
    memset(f, 0, sizeof *f);
    f->driDir = 1;
    f->nodeExists = 1;
    f->nodeOpens = 1;
    f->holdsKnown = 1;
    f->holds = 1;
    f->virgl = -1;
    f->venus = -1;
    f->bridgeProcs = -1;
    snprintf(f->nodeGroup, sizeof f->nodeGroup, "render");
}

int main(void)
{
    DgFacts f;
    char t[8192];
    int v, a;

    /* WSL: d3d12 on OpenGL and OpenGL ES, lavapipe on Vulkan */
    base(&f);
    f.linuxVm = 1;
    all_soft(&f, 47.0);
    works(&f.combo[DG_VIDEO_X11][DG_API_OPENGL], 0, "D3D12 (NVIDIA GeForce RTX 3090)", 0.4, 0.1);
    works(&f.combo[DG_VIDEO_X11][DG_API_OPENGLES], 0, "D3D12 (NVIDIA GeForce RTX 3090)", 0.5, 0.1);
    CHECK(dg_verdict_pick(&f, &v, &a) == 1 && v == DG_VIDEO_X11 && a == DG_API_OPENGL, "pick %d %d",
          v, a);
    (void)dg_verdict_text(&f, t, sizeof t);
    HAS(t, "Use: OpenGL with the X11 window system");
    HAS(t, "Graphics chip: reachable, through OpenGL on X11 (D3D12 (NVIDIA GeForce RTX 3090))");
    HAS(t, "Note: Vulkan on X11 draws with the processor here");
    LACKS(t, "Cause:");
    HAS(t, "Window systems: X11 opens a window; Wayland opens a window.");

    /* ChromeOS, no render node: every API on llvmpipe */
    base(&f);
    f.cros = 1;
    f.driDir = 0;
    f.nodeExists = 0;
    f.nodeOpens = 0;
    all_soft(&f, 229.35);
    CHECK(dg_verdict_pick(&f, &v, &a) == 0, "processor only");
    (void)dg_verdict_text(&f, t, sizeof t);
    HAS(t, "Graphics chip: NOT reachable");
    HAS(t, "far too slow to play");
    HAS(t, "Cause: no graphics device: Linux has no /dev/dri/renderD128");
    HAS(t, "chrome://flags#crostini-gpu-support set to Enabled (press Restart if Chrome offers "
           "it). ChromeOS reads it when Linux starts, so Linux has to start again after it: "
           "right-click the Terminal icon on the shelf, choose \"Shut down Linux\", then open "
           "the Terminal again.\n");
    /* restarting the Chromebook is not known to be needed or enough */
    LACKS(t, "restart the Chromebook");
    LACKS(t, "has been running"); /* the uptime not read: nothing said of it */
    f.upS = 143793.0;
    (void)dg_verdict_text(&f, t, sizeof t);
    HAS(t, "open the Terminal again. Linux has been running for 39 h 56 min; a setting changed "
           "since then is not in force.\n");
    /* ChromeOS: Wayland first among equals */
    CHECK(v == DG_VIDEO_WAYLAND && a == DG_API_VULKAN, "ChromeOS's tie: %d %d", v, a);

    /* the node there, not openable: the user not in its group */
    base(&f);
    f.cros = 1;
    f.nodeOpens = 0;
    f.openErr = EACCES;
    f.holds = 0;
    f.listed = 0;
    all_soft(&f, 229.35);
    (void)dg_verdict_text(&f, t, sizeof t);
    HAS(t, "belongs to the group render and this user is not in it (ChromeOS makes");

    /* the owner alone may open it (WSL's renderD128, root 0600) */
    f.nodeMode = 0600;
    (void)dg_verdict_text(&f, t, sizeof t);
    HAS(t, "may be opened by its owner alone (its mode 0600: neither its group render");
    f.nodeMode = 0660;

    /* listed but not held: Linux not started again */
    f.listed = 1;
    (void)dg_verdict_text(&f, t, sizeof t);
    HAS(t, "Linux has not started again since");

    /* refused for another reason */
    f.openErr = EPERM;
    f.holds = 1;
    (void)dg_verdict_text(&f, t, sizeof t);
    HAS(t, "refused it (Operation not permitted), though this user holds its group");

    /* opens, virtio_gpu offering no 3D */
    base(&f);
    f.cros = 1;
    snprintf(f.drmDriver, sizeof f.drmDriver, "virtio_gpu");
    f.virgl = 0;
    f.venus = 0;
    all_soft(&f, 229.35);
    (void)dg_verdict_text(&f, t, sizeof t);
    HAS(t, "the graphics device opens (its driver: virtio_gpu)");
    HAS(t, "offers no 3D to Linux (neither virgl for OpenGL nor Venus for Vulkan)");

    /* opens, virgl offered, the driver's own words */
    f.virgl = 1;
    snprintf(f.driverWords, sizeof f.driverWords, "MESA-LOADER: failed to open virtio_gpu");
    (void)dg_verdict_text(&f, t, sizeof t);
    HAS(t, "the graphics driver said: MESA-LOADER: failed to open virtio_gpu");

    /* X11 ends by SIGPIPE in its start (the Chromebook's ends), Wayland on
       a chip through virgl */
    base(&f);
    f.cros = 1;
    for (a = 0; a < DG_APIS; a++) {
        fails(
            &f.combo[DG_VIDEO_X11][a], DG_STEP_NONE,
            "ended by SIGPIPE (a write to a pipe or socket whose other end is closed) after 0.1 s",
            SIGPIPE, 0);
    }
    works(&f.combo[DG_VIDEO_WAYLAND][DG_API_VULKAN], 1, "llvmpipe", 229.0, 55.0);
    works(&f.combo[DG_VIDEO_WAYLAND][DG_API_OPENGL], 0, "virgl (Mesa Intel UHD Graphics)", 2.0,
          0.5);
    fails(&f.combo[DG_VIDEO_WAYLAND][DG_API_OPENGLES], DG_STEP_WINDOW, "device: no context", 0, 0);
    CHECK(dg_verdict_pick(&f, &v, &a) == 1 && v == DG_VIDEO_WAYLAND && a == DG_API_OPENGL,
          "virgl on Wayland: %d %d", v, a);
    (void)dg_verdict_text(&f, t, sizeof t);
    HAS(t, "Use: OpenGL with the Wayland window system");
    HAS(t, "X11 fails (ended by SIGPIPE");
    HAS(t, "Note: OpenGL ES on Wayland fails at the graphics device: device: no context.");
    HAS(t, "Wayland opens a window.");

    /* nothing opens a window */
    base(&f);
    for (v = 0; v < DG_VIDEOS; v++) {
        for (a = 0; a < DG_APIS; a++) {
            fails(&f.combo[v][a], DG_STEP_NONE, "video: SDL's video driver did not start", 0, 0);
        }
    }
    f.videoAsked = 1;
    CHECK(dg_verdict_pick(&f, &v, &a) == -1, "nothing works");
    (void)dg_verdict_text(&f, t, sizeof t);
    HAS(t, "Use: nothing here");
    HAS(t, "Cause: the window system fails: no window opened on X11 or Wayland (SDL_VIDEODRIVER");

    /* a window opens, every API fails */
    base(&f);
    for (v = 0; v < DG_VIDEOS; v++) {
        for (a = 0; a < DG_APIS; a++) {
            fails(&f.combo[v][a], DG_STEP_WINDOW, "device: did not start", 0, 0);
        }
    }
    f.combo[DG_VIDEO_X11][DG_API_OPENGL].endLimit = 1;
    (void)dg_verdict_text(&f, t, sizeof t);
    HAS(t, "Cause: a window opens, but every graphics API failed on it: Vulkan: fails at the "
           "graphics device: device: did not start");

    /* the quickest processor combination; ties in the game's order */
    base(&f);
    all_soft(&f, 100.0);
    f.combo[DG_VIDEO_WAYLAND][DG_API_OPENGLES].texaNs = 80.0;
    CHECK(dg_verdict_pick(&f, &v, &a) == 0 && v == DG_VIDEO_WAYLAND && a == DG_API_OPENGLES,
          "quickest: %d %d", v, a);
    f.combo[DG_VIDEO_WAYLAND][DG_API_OPENGLES].texaNs = 100.0;
    CHECK(dg_verdict_pick(&f, &v, &a) == 0 && v == DG_VIDEO_X11 && a == DG_API_VULKAN,
          "tie off ChromeOS: %d %d", v, a);
    /* one that failed after presenting still counts as working */
    f.combo[DG_VIDEO_X11][DG_API_VULKAN].reached = DG_STEP_PRESENTED;
    f.combo[DG_VIDEO_X11][DG_API_VULKAN].texaNs = 0.0;
    f.combo[DG_VIDEO_X11][DG_API_VULKAN].shadeNs = 0.0;
    snprintf(f.combo[DG_VIDEO_X11][DG_API_VULKAN].failWords, 320, "renderer: no");
    (void)dg_combo_words(&f.combo[DG_VIDEO_X11][DG_API_VULKAN], t, sizeof t);
    HAS(t, "works, the processor, speed not measured");
    HAS(t, "then failed at the game's renderer (its shaders): renderer: no");

    /* OpenGL ES's timer reading far quicker than its wall time allows (the
       harness's llvmpipe: 1.46 ns against 43-44 ns, its rate card 5.1 s
       against 3.6 and 5.6 s): not trusted, Vulkan picked */
    base(&f);
    all_soft(&f, 0.0);
    for (v = 0; v < DG_VIDEOS; v++) {
        works(&f.combo[v][DG_API_VULKAN], 1, "llvmpipe", 42.97, 6.45);
        f.combo[v][DG_API_VULKAN].rcTotalMs = 3633.6;
        works(&f.combo[v][DG_API_OPENGL], 1, "llvmpipe", 44.21, 8.63);
        f.combo[v][DG_API_OPENGL].rcTotalMs = 5627.3;
        works(&f.combo[v][DG_API_OPENGLES], 1, "llvmpipe", 1.46, 0.13);
        f.combo[v][DG_API_OPENGLES].rcTotalMs = 5089.3;
    }
    dg_verdict_check_timers(&f);
    CHECK(f.combo[DG_VIDEO_X11][DG_API_OPENGLES].timerSuspect &&
              !f.combo[DG_VIDEO_X11][DG_API_VULKAN].timerSuspect &&
              !f.combo[DG_VIDEO_X11][DG_API_OPENGL].timerSuspect,
          "timer suspect");
    CHECK(dg_verdict_pick(&f, &v, &a) == 0 && v == DG_VIDEO_X11 && a == DG_API_VULKAN,
          "trusted first: %d %d", v, a);
    (void)dg_combo_words(&f.combo[DG_VIDEO_X11][DG_API_OPENGLES], t, sizeof t);
    HAS(t, "speed unclear (its timer disagrees with its wall time)");
    HAS(t, "the draw test 5.1 s");
    /* under the 0.45 core quota: textured only 2.6 times quicker, shaded
       130 times: the shaded figure gives it away */
    works(&f.combo[DG_VIDEO_X11][DG_API_VULKAN], 1, "llvmpipe", 194.75, 21.13);
    f.combo[DG_VIDEO_X11][DG_API_VULKAN].rcTotalMs = 7700.0;
    works(&f.combo[DG_VIDEO_X11][DG_API_OPENGL], 1, "llvmpipe", 197.30, 8.65);
    f.combo[DG_VIDEO_X11][DG_API_OPENGL].rcTotalMs = 12500.0;
    works(&f.combo[DG_VIDEO_X11][DG_API_OPENGLES], 1, "llvmpipe", 73.66, 0.16);
    f.combo[DG_VIDEO_X11][DG_API_OPENGLES].rcTotalMs = 14000.0;
    for (a = 0; a < DG_APIS; a++) {
        memset(&f.combo[DG_VIDEO_WAYLAND][a], 0, sizeof f.combo[DG_VIDEO_WAYLAND][a]);
    }
    dg_verdict_check_timers(&f);
    CHECK(f.combo[DG_VIDEO_X11][DG_API_OPENGLES].timerSuspect, "suspect by its shaded figure");
    CHECK(dg_verdict_pick(&f, &v, &a) == 0 && v == DG_VIDEO_X11 && a == DG_API_VULKAN,
          "quota: %d %d", v, a);

    /* a genuinely quicker one (its wall time short too) stays trusted */
    f.combo[DG_VIDEO_X11][DG_API_OPENGLES].rcTotalMs = 400.0;
    dg_verdict_check_timers(&f);
    CHECK(!f.combo[DG_VIDEO_X11][DG_API_OPENGLES].timerSuspect, "a short wall time is believed");

    /* Issue 243's diagnostic report of 2026-12-20, its facts by hand: a
       Chromebook's Linux (the newer kind) up for 144333 s, no /dev/dri;
       "DISPLAY :0: its abstract socket refuses (Connection refused); its
       socket file /tmp/.X11-unix/X0 is missing"; "WAYLAND_DISPLAY wayland-0:
       its socket answers"; the X server's probe ended with status 2 in
       "connect"; the Wayland compositor's "did not end in its stage
       "globals"'s limit of 10 s"; every X11 combination failed at the video
       start, Wayland with Vulkan was ended at its limit there, the other
       two not run.  The step comes first, the graphics device's cause after */
    {
        static const char k_x11[] =
            "video: SDL's x11 video driver did not start: x11 not available";
        static const char k_wl[] = "did not end in its stage \"video\"'s limit of 20 s: ended by "
                                   "the check (SIGTERM) after 20.0 s; its last line: none";
        const char *cause, *step, *chip;
        base(&f);
        memset(f.combo, 0, sizeof f.combo);
        f.cros = 1;
        f.crosNew = 1;
        f.driDir = 0;
        f.nodeExists = 0;
        f.nodeOpens = 0;
        f.openErr = ENOENT;
        f.xSocket = DG_SOCK_DEAD;
        f.wlSocket = DG_SOCK_ANSWERS;
        f.xAnswer = DG_ANSWER_NO;
        f.wlAnswer = DG_ANSWER_SILENT;
        f.upS = 144333.0;
        for (a = 0; a < DG_APIS; a++) {
            fails(&f.combo[DG_VIDEO_X11][a], DG_STEP_NONE, k_x11, 0, 0);
        }
        fails(&f.combo[DG_VIDEO_WAYLAND][DG_API_VULKAN], DG_STEP_NONE, k_wl, 0, 1);
        snprintf(f.combo[DG_VIDEO_WAYLAND][DG_API_OPENGL].failWords, sizeof f.combo[0][0].failWords,
                 "Wayland's start did not answer with Vulkan: not tried again");
        CHECK(dg_verdict_session_stalled(&f) == 1, "the report's facts: stalled");
        CHECK(dg_verdict_pick(&f, &v, &a) == -1, "nothing works");
        (void)dg_verdict_text(&f, t, sizeof t);
        HAS(t, "Use: nothing here");
        HAS(t, "Cause: Linux's window system here has stopped answering, so no window can open: "
               "the X display's socket refuses or is missing; the Wayland socket takes a "
               "connection, but the compositor does not answer.\n");
        HAS(t, "Try this first: Linux has to start again. Right-click the Terminal icon on the "
               "shelf, choose \"Shut down Linux\", open the Terminal again, then run this check "
               "again. Linux has been running for 40 h 5 min. Whether that cures it is not known "
               "until it is tried; nothing below can be judged before a window opens.\n");
        LACKS(t, "Cause: the window system fails");
        LACKS(t, "sudo");
        LACKS(t, "the Chromebook");
        cause = strstr(t, "Cause: Linux's window system");
        step = strstr(t, "Try this first:");
        chip = strstr(t, "chrome://flags#crostini-gpu-support");
        CHECK(cause != NULL && step != NULL && chip != NULL && cause < step && step < chip,
              "the step before the flag:\n%s", t);
        HAS(t, "Window systems: X11 fails (video: SDL's x11 video driver did not start: x11 not "
               "available); Wayland fails (did not end in its stage \"video\"'s limit");

        /* (the report of 2026-12-20 held nothing of the window bridge: no
           word of it, and no line to restart it) */
        LACKS(t, "sommelier");
        LACKS(t, "systemctl");

        /* The same pattern with the bridge's facts, each made up from what
           systemd prints.  Its X service failed after systemd gave up
           starting it again: named, the sure way first, the Terminal line
           second as something that may also work */
        dg_unit_parse("LoadState=loaded\nActiveState=active\nSubState=running\nResult=success\n"
                      "NRestarts=0\nExecMainStatus=0\n",
                      &f.bridge[DG_BRIDGE_WL]);
        dg_unit_parse("LoadState=loaded\nActiveState=failed\nSubState=failed\n"
                      "Result=exit-code\nNRestarts=5\nExecMainStatus=1\n"
                      "ActiveEnterTimestamp=Fri 2026-12-18 01:02:03 UTC\n",
                      &f.bridge[DG_BRIDGE_X]);
        CHECK(f.bridge[DG_BRIDGE_X].asked && f.bridge[DG_BRIDGE_X].loaded &&
                  strcmp(f.bridge[DG_BRIDGE_X].active, "failed") == 0 &&
                  strcmp(f.bridge[DG_BRIDGE_X].result, "exit-code") == 0 &&
                  f.bridge[DG_BRIDGE_X].restarts == 5,
              "the unit's lines read");
        f.bridgeFiles = 1;
        f.bridgeProcs = 1;
        (void)dg_verdict_text(&f, t, sizeof t);
        HAS(t, "but the compositor does not answer. ChromeOS's window bridge for Linux has "
               "failed: its service sommelier-x@0.service is not running: its state is failed "
               "(failed), its result exit-code, started again 5 times by itself.\n");
        HAS(t, "Try this first: Linux has to start again. Right-click the Terminal icon on the "
               "shelf, choose \"Shut down Linux\", open the Terminal again, then run this check "
               "again. Linux has been running for 40 h 5 min. Whether that cures it is not known "
               "until it is tried; nothing below can be judged before a window opens. If you "
               "would rather keep Linux running, this line in the Terminal may also work (it "
               "starts the window bridge alone again and asks for no password; this check does "
               "not run it): systemctl --user restart sommelier@0.service "
               "sommelier-x@0.service\n");
        LACKS(t, "sudo");
        CHECK(strstr(t, "\"Shut down Linux\"") < strstr(t, "systemctl --user restart"),
              "the sure way first");
        /* both services running and a process there, yet no answer */
        dg_unit_parse("LoadState=loaded\nActiveState=active\nSubState=running\nResult=success\n",
                      &f.bridge[DG_BRIDGE_X]);
        f.bridgeProcs = 2;
        (void)dg_verdict_text(&f, t, sizeof t);
        HAS(t, "ChromeOS's window bridge for Linux (sommelier) is running but does not answer: "
               "its service sommelier@0.service is active (running), sommelier-x@0.service is "
               "active (running), and 2 of its processes are there.\n");
        HAS(t, "systemctl --user restart sommelier@0.service sommelier-x@0.service\n");
        /* a bridge process stopped (T) or a zombie */
        f.bridgeProcsHeld = 1;
        (void)dg_verdict_text(&f, t, sizeof t);
        HAS(t, "ChromeOS's window bridge for Linux (sommelier) is held: 1 of its 2 processes is "
               "stopped or ended without being collected.\n");
        f.bridgeProcsHeld = 0;
        /* a service that systemd keeps starting again */
        dg_unit_parse("LoadState=loaded\nActiveState=activating\nSubState=auto-restart\n"
                      "Result=signal\nNRestarts=212\n",
                      &f.bridge[DG_BRIDGE_WL]);
        (void)dg_verdict_text(&f, t, sizeof t);
        HAS(t, "its service sommelier@0.service is not running: its state is activating "
               "(auto-restart), its result signal, started again 212 times by itself.\n");
        /* the units do not exist (systemctl answered: not-found), no files:
           said, and no line to restart what is not there */
        dg_unit_parse("LoadState=not-found\nActiveState=inactive\nSubState=dead\n"
                      "Result=success\nNRestarts=0\n",
                      &f.bridge[DG_BRIDGE_WL]);
        f.bridge[DG_BRIDGE_X] = f.bridge[DG_BRIDGE_WL];
        f.bridgeFiles = 0;
        f.bridgeProcs = 0;
        (void)dg_verdict_text(&f, t, sizeof t);
        HAS(t, "This Linux has no services of ChromeOS's window bridge (sommelier@0, "
               "sommelier-x@0): there is none to start again by itself.\n");
        HAS(t, "Try this first: Linux has to start again.");
        LACKS(t, "systemctl");
        /* systemctl gave nothing (not there, or no user manager), the
           files are there, no process runs: the line is still named */
        memset(f.bridge, 0, sizeof f.bridge);
        f.bridgeFiles = 1;
        (void)dg_verdict_text(&f, t, sizeof t);
        HAS(t, "No process of ChromeOS's window bridge for Linux (sommelier) is running.\n");
        HAS(t, "systemctl --user restart sommelier@0.service sommelier-x@0.service\n");
        /* a unit that ended cleanly and is not wanted is no failure */
        {
            DgUnit u;
            dg_unit_parse("garbage\nLoadState=loaded\nActiveState=inactive\nSubState=dead\n"
                          "Result=success\nNRestarts=x\n",
                          &u);
            CHECK(u.asked && u.loaded && u.restarts == -1 && strcmp(u.sub, "dead") == 0,
                  "an inactive unit read");
            dg_unit_parse("", &u);
            CHECK(!u.asked && !u.loaded && u.restarts == -1, "no answer");
        }
        CHECK(strcmp(dg_bridge_unit_name(DG_BRIDGE_WL), "sommelier@0.service") == 0 &&
                  strcmp(dg_bridge_unit_name(DG_BRIDGE_X), "sommelier-x@0.service") == 0,
              "the units' names");
        memset(f.bridge, 0, sizeof f.bridge);
        f.bridgeFiles = 0;
        f.bridgeProcs = -1;

        /* each half alone is enough: the compositor silent with no DISPLAY */
        f.xSocket = DG_SOCK_UNKNOWN;
        CHECK(dg_verdict_session_stalled(&f) == 1, "Wayland silent alone");
        (void)dg_verdict_text(&f, t, sizeof t);
        HAS(t, "so no window can open: the Wayland socket takes a connection, but the compositor "
               "does not answer.\n");
        /* ... by a combination's end at the video start's limit, the
           compositor's own probe not run */
        f.wlAnswer = DG_ANSWER_UNKNOWN;
        CHECK(dg_verdict_session_stalled(&f) == 1, "by the combination's limit");
        /* DISPLAY's socket dead, Wayland not there: off ChromeOS the
           general step, the uptime not read */
        f.cros = 0;
        f.upS = 0.0;
        f.xSocket = DG_SOCK_DEAD;
        f.wlSocket = DG_SOCK_UNKNOWN;
        memset(f.combo[DG_VIDEO_WAYLAND], 0, sizeof f.combo[DG_VIDEO_WAYLAND]);
        CHECK(dg_verdict_session_stalled(&f) == 1, "DISPLAY dead alone");
        (void)dg_verdict_text(&f, t, sizeof t);
        HAS(t, "Cause: the window system of this session has stopped answering, so no window "
               "can open: the X display's socket refuses or is missing.\n");
        HAS(t, "Try this first: log out and in again, or restart the computer, then run this "
               "check again. Whether that cures it");
        LACKS(t, "Shut down Linux");
        /* ... and nothing of ChromeOS's bridge, whatever the facts hold */
        f.bridgeFiles = 1;
        f.bridgeProcs = 0;
        (void)dg_verdict_text(&f, t, sizeof t);
        LACKS(t, "sommelier");
        f.bridgeFiles = 0;
        f.bridgeProcs = -1;
        /* not this cause: the sockets answer and the starts fail by
           themselves; a Wayland start silent on a socket that is missing;
           a window that opens on the other window system */
        f.xSocket = DG_SOCK_ANSWERS;
        CHECK(dg_verdict_session_stalled(&f) == 0, "sockets answer");
        (void)dg_verdict_text(&f, t, sizeof t);
        HAS(t, "Cause: the window system fails: no window opened on X11 or Wayland.");
        LACKS(t, "Try this first");
        f.wlSocket = DG_SOCK_DEAD;
        fails(&f.combo[DG_VIDEO_WAYLAND][DG_API_VULKAN], DG_STEP_NONE, k_wl, 0, 1);
        CHECK(dg_verdict_session_stalled(&f) == 0, "Wayland's socket missing");
        f.xSocket = DG_SOCK_DEAD;
        f.wlSocket = DG_SOCK_ANSWERS;
        works(&f.combo[DG_VIDEO_WAYLAND][DG_API_OPENGL], 1, "llvmpipe", 47.0, 7.4);
        CHECK(dg_verdict_session_stalled(&f) == 0, "a window opens on Wayland");
        (void)dg_verdict_text(&f, t, sizeof t);
        LACKS(t, "Try this first");
    }

    /* the uptime in hours and minutes (the report's 144333 s; the game
       logs' 143793 s of the same boot) */
    {
        char u[48];
        CHECK(dg_uptime_words(144333.0, u, sizeof u) == 10 && strcmp(u, "40 h 5 min") == 0, "%s",
              u);
        (void)dg_uptime_words(143793.0, u, sizeof u);
        CHECK(strcmp(u, "39 h 56 min") == 0, "%s", u);
        (void)dg_uptime_words(3599.9, u, sizeof u);
        CHECK(strcmp(u, "59 min") == 0, "%s", u);
        (void)dg_uptime_words(45.2, u, sizeof u);
        CHECK(strcmp(u, "45 s") == 0, "%s", u);
        snprintf(u, sizeof u, "x");
        CHECK(dg_uptime_words(0.0, u, sizeof u) == 0 && u[0] == '\0', "none: %s", u);
    }

    /* the progress window's words: "shown" only with its first picture; a
       helper that is merely running is never called open (the report said
       "Progress window: open" while no window system answered) */
    {
        DgWindowFacts w;
        char u[200];
        memset(&w, 0, sizeof w);
        (void)dg_window_words(&w, u, sizeof u);
        CHECK(strcmp(u, "not started") == 0, "%s", u);
        w.started = 1;
        w.alive = 1;
        w.mark = DG_WINDOW_MARK_NONE;
        w.ended = 1;
        (void)dg_window_words(&w, u, sizeof u);
        CHECK(strcmp(u, "never shown: the window system's start had not returned by the check's "
                        "end (its process was ended by the check)") == 0,
              "%s", u);
        LACKS(u, "open");
        w.ended = 0;
        w.mark = DG_WINDOW_MARK_UNKNOWN;
        (void)dg_window_words(&w, u, sizeof u);
        CHECK(strcmp(u, "its process is running; whether a window is shown is not known") == 0,
              "%s", u);
        w.mark = DG_WINDOW_MARK_VIDEO;
        snprintf(w.driver, sizeof w.driver, "wayland");
        (void)dg_window_words(&w, u, sizeof u);
        CHECK(strcmp(u, "not shown: the window system started on Wayland, but its window was not "
                        "made") == 0,
              "%s", u);
        w.mark = DG_WINDOW_MARK_WINDOW;
        (void)dg_window_words(&w, u, sizeof u);
        CHECK(strcmp(u, "its window was made on Wayland, but no picture of it was presented") == 0,
              "%s", u);
        w.mark = DG_WINDOW_MARK_SHOWN;
        (void)dg_window_words(&w, u, sizeof u);
        CHECK(strcmp(u, "shown on Wayland") == 0, "%s", u);
        w.alive = 0;
        w.exitStatus = 0;
        snprintf(w.driver, sizeof w.driver, "x11");
        (void)dg_window_words(&w, u, sizeof u);
        CHECK(strcmp(u, "was shown on X11, then closed (status 0)") == 0, "%s", u);
        w.mark = DG_WINDOW_MARK_NONE;
        w.exitStatus = 2;
        w.driver[0] = '\0';
        (void)dg_window_words(&w, u, sizeof u);
        CHECK(strcmp(u, "did not open: no window system started (status 2)") == 0, "%s", u);
        w.mark = DG_WINDOW_MARK_VIDEO;
        w.exitStatus = 3;
        (void)dg_window_words(&w, u, sizeof u);
        CHECK(strcmp(u, "did not open: its window was not made (status 3)") == 0, "%s", u);
        w.mark = DG_WINDOW_MARK_UNKNOWN;
        (void)dg_window_words(&w, u, sizeof u);
        CHECK(strcmp(u, "did not open or was closed (status 3)") == 0, "%s", u);
        w.mark = DG_WINDOW_MARK_NONE;
        w.exitStatus = -1;
        w.sig = SIGPIPE;
        (void)dg_window_words(&w, u, sizeof u);
        CHECK(strcmp(u, "no picture of it was presented: ended by SIGPIPE") == 0, "%s", u);
    }

    /* speed classes */
    {
        DgCombo c;
        works(&c, 0, "chip", 0.5, 0.1);
        CHECK(strcmp(dg_speed_class(&c), "a graphics chip") == 0, "chip");
        works(&c, 1, "llvmpipe", 47.0, 7.4);
        CHECK(strcmp(dg_speed_class(&c), "the processor, slow") == 0, "slow");
        works(&c, 1, "llvmpipe", 100.0, 20.0);
        CHECK(strcmp(dg_speed_class(&c), "the processor, very slow") == 0, "very slow");
        works(&c, 1, "llvmpipe", 0.0, 55.0);
        CHECK(strcmp(dg_speed_class(&c), "the processor, far too slow to play") == 0, "by shade");
        (void)dg_combo_words(&c, t, sizeof t);
        HAS(t, "works, the processor, far too slow to play (llvmpipe); a shaded pixel 55.00 ns");
    }
    CHECK(strcmp(dg_video_name(DG_VIDEO_WAYLAND), "wayland") == 0 &&
              strcmp(dg_api_pretty(DG_API_OPENGLES), "OpenGL ES") == 0,
          "names");

    if (failures) {
        printf("dg_verdict_test: %d failures\n", failures);
        return 1;
    }
    printf("dg_verdict_test: all passed\n");
    return 0;
}
