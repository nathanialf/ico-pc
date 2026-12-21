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
 *   - the group listed but not held: Linux not started again (ChromeOS:
 *     the Chromebook off and on; elsewhere log out and in)
 *   - another refusal (EPERM)
 *   - the node opens, virtio_gpu without virgl or Venus: no 3D offered
 *   - the node opens, the driver's own words
 *   - X11 ended by SIGPIPE in its start, Wayland works (ChromeOS): Wayland
 *     first, the window line names the SIGPIPE
 *   - nothing opens a window at all
 *   - nothing opens a window because the session's window system has
 *     stopped answering (issue 243's report from a Chromebook): on ChromeOS
 *     the cause named as ChromeOS's window service with what is known of
 *     it, before the graphics device's cause, with the uptime; and with
 *     the window bridge inside Linux known: its service failed, running
 *     but silent, a process held (one, or some of several), kept being
 *     started again, running with no services or with no answer about
 *     them, no such services, no process; elsewhere the step to try first
 *   - no summary names "Shut down Linux", says Linux has to start again,
 *     or gives a systemctl line (every text made here is checked)
 *   - the uptime's words (to the nearest minute, "about") and the progress
 *     window's words
 *   - a window opens, every API fails
 *   - the quickest processor combination is picked; those within 10 % of
 *     the lowest cost are equals and the game's own order decides (both
 *     sides of the margin, and the harness's two runs that read Vulkan in
 *     one and OpenGL in the other)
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

/* the summary's text, with the words no summary may hold: the owner's rule
   is that nothing asks the player to shut Linux down or to type a line */
static void summary(const DgFacts *f, char *t, size_t size)
{
    (void)dg_verdict_text(f, t, size);
    LACKS(t, "Shut down Linux");
    LACKS(t, "systemctl");
    LACKS(t, "Linux has to start again");
    LACKS(t, "Terminal icon");
    LACKS(t, "sudo");
}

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

/* the graphics chip through the device's primary node (dg_card_text) over
   made-up results:
   - not tried: no text
   - the one rule for who draws (dg_reach_of): a chip's name, the virtual
     device with a chip behind it, the virtual device with a processor
     renderer behind it in any case of letters (virgl, Venus), a processor
     renderer alone, no name
   - issue 243's Chromebook as the idea hopes: OpenGL ES on the node reaches
     the chip (virgl), OpenGL has no context, pictures shown without a copy
     and read back: both routes named, each figure with its measure
   - the same renderer reads the same in every row and in the Route line:
     the virtual device with a processor host is "reached" everywhere, with
     the host's clause, never "the processor" in one row and "the chip" in
     another
   - the session's bridge silent and the check's own instance used: the
     copy-free row names that instance, the session line says that no
     process of the session's bridge is running
   - a row that failed at both sizes: each size named, the second "the same"
   - the node gives a context drawn by the processor all the same (Mesa's
     quiet fall back): no route
   - the chip is reached but no picture got to a window
   - the game's needs not met on the chip: said in the row
   - a second bridge of the check's own reaches the chip: its route named
     in the block's own words; its program ending with a fault after the
     row: the row works, the fault said after it
   - Vulkan with the node in the render node's place: its route named; the
     place refused: the reason
   - the summary's words: no "the port", no "the game's own" for the
     check's bridge, the line for the game's makers first
   - nothing asks the player for anything (the summary's forbidden words) */
static void card_text(const DgCard *c, char *t, size_t size)
{
    (void)dg_card_text(c, t, size);
    LACKS(t, "Shut down Linux");
    LACKS(t, "systemctl");
    LACKS(t, "sudo");
    LACKS(t, "usermod");
    LACKS(t, "the port");
    LACKS(t, "of the game's own");
}

static void card_gl(DgCardGl *g, const char *renderer, const char *version, double tex,
                    double shade)
{
    memset(g, 0, sizeof *g);
    g->ran = g->made = g->drawn = 1;
    g->reach = dg_reach_of(renderer);
    g->needsOk = 1;
    snprintf(g->renderer, sizeof g->renderer, "%s", renderer);
    snprintf(g->version, sizeof g->version, "%s", version);
    g->texNs = tex;
    g->shadeNs = shade;
    g->read448Ms = 1.25;
    g->readDispMs = 6.5;
}

static void card_show(DgCardShow *s, int ok, const char *renderer, int shown, double work,
                      const char *fail)
{
    memset(s, 0, sizeof *s);
    s->ran = 1;
    s->ok = ok;
    s->reach = dg_reach_of(renderer);
    s->shown = shown;
    s->of = 30;
    s->w = 960;
    s->h = 720;
    s->workMs = work;
    s->drawMs = 1.5;
    s->presentMs = work > 1.5 ? work - 1.5 : 0.0;
    snprintf(s->fail, sizeof s->fail, "%s", fail);
}

static void card_cases(void)
{
    static const char k_virgl[] = "virgl (Mesa Intel(R) UHD Graphics (JSL))";
    static const char k_soft[] = "llvmpipe (LLVM 19.1.7, 128 bits)";
    static const char k_vsoft[] = "virgl (LLVMPIPE (LLVM 19.1.7, 256 bits))";
    static char t[12288];
    DgCard c;

    CHECK(dg_reach_of("Mesa Intel(R) UHD Graphics (JSL)") == DG_REACH_CHIP, "a chip");
    CHECK(dg_reach_of(k_virgl) == DG_REACH_CHIP, "virgl on a chip");
    CHECK(dg_reach_of(k_vsoft) == DG_REACH_HOST_SOFT, "virgl on LLVMPIPE");
    CHECK(dg_reach_of("virgl (llvmpipe (LLVM 19.1.7, 256 bits))") == DG_REACH_HOST_SOFT, "case");
    CHECK(dg_reach_of("Virtio-GPU Venus (llvmpipe (LLVM 19.1.7, 256 bits))") == DG_REACH_HOST_SOFT,
          "Venus on lavapipe's llvmpipe");
    CHECK(dg_reach_of("Virtio-GPU Venus (Intel(R) UHD Graphics)") == DG_REACH_CHIP, "Venus");
    CHECK(dg_reach_of("virgl (Google SwiftShader)") == DG_REACH_HOST_SOFT, "SwiftShader host");
    CHECK(dg_reach_of(k_soft) == DG_REACH_PROCESSOR, "llvmpipe");
    CHECK(dg_reach_of("SWRAST") == DG_REACH_PROCESSOR, "any case");
    CHECK(dg_reach_of("") == DG_REACH_UNKNOWN && dg_reach_of(NULL) == DG_REACH_UNKNOWN, "none");

    memset(&c, 0, sizeof c);
    snprintf(t, sizeof t, "?");
    CHECK(dg_card_text(&c, t, sizeof t) == 0 && t[0] == '\0', "not tried: no text");
    CHECK(dg_card_reached(&c) == 0, "not tried: not reached");

    /* the Chromebook as hoped */
    c.tried = 1;
    snprintf(c.node, sizeof c.node, "/dev/dri/card0");
    c.ns = -1;
    c.xDri3 = 0;
    c.bridgeHolds = 0;
    c.gl.ran = 1;
    snprintf(c.gl.fail, sizeof c.gl.fail, "context: no OpenGL 4.3, 4.2 or 3.3 core context");
    card_gl(&c.gles, k_virgl, "OpenGL ES 3.2 Mesa 25.0.7-2", 3.21, 0.52);
    card_gl(&c.softGl, k_soft, "4.5 (Core Profile) Mesa 25.0.7-2", 117.0, 16.0);
    card_gl(&c.softGles, k_soft, "OpenGL ES 3.2 Mesa 25.0.7-2", 118.5, 16.4);
    card_show(&c.shmX[0], 1, k_virgl, 30, 9.75, "");
    card_show(&c.shmWl[0], 1, k_virgl, 30, 8.5, "");
    c.shmWl[0].waitMs = 16.5;
    card_show(&c.dmabufWl[0], 1, k_virgl, 30, 2.25, "");
    c.dmabufWl[0].waitMs = 15.25;
    c.venus.ran = 1;
    snprintf(c.venus.fail, sizeof c.venus.fail,
             "the driver lists no device (it opens the render node only)");
    card_text(&c, t, sizeof t);
    CHECK(dg_card_reached(&c) == 1, "reached");
    CHECK(strncmp(t,
                  "The lines from here to \"Route:\" are for the game's makers and ask nothing "
                  "of you.\nGraphics chip through /dev/dri/card0 (the graphics device's other "
                  "node, which this user may open; these checks changed nothing on the system "
                  "and asked for no rights):\n",
                  200) == 0,
          "the head:\n%s", t);
    HAS(t, "  OpenGL on it: no context: context: no OpenGL 4.3, 4.2 or 3.3 core context.\n");
    HAS(t, "  OpenGL ES on it: reaches the graphics chip (virgl (Mesa Intel(R) UHD Graphics "
           "(JSL)); OpenGL ES 3.2 Mesa 25.0.7-2); what the game needs of it is there; a "
           "textured pixel 3.21 ns, a shaded pixel 0.52 ns (the same test drawn by this "
           "Linux's processor: 118.50 and 16.40 ns); a 640x448 picture read back in 1.25 ms, "
           "one of the display's size in 6.50 ms.\n");
    HAS(t, "read back through shared memory: X11: 960x720: 30 of 30 pictures shown, a picture "
           "drawn in 1.50 ms and presented in 8.25 ms; Wayland: 960x720: 30 of 30 pictures "
           "shown, a picture drawn in 1.50 ms and presented in 7.00 ms (then 16.50 ms until the "
           "window system's frame).\n");
    HAS(t, "without a copy (Wayland, the session's own window service): 960x720: 30 of 30 "
           "pictures shown, a picture drawn in 1.50 ms and presented in 0.75 ms (then 15.25 ms "
           "until the window system's frame).\n");
    HAS(t, "A second window bridge of this check's own, told to use that node (Mesa's ordinary "
           "way to a window): not tried (no bridge program on this system).\n");
    HAS(t, "as the system is it lists no device: the driver lists no device (it opens the "
           "render node only).\n");
    HAS(t, "  The session's own: the X server has no DRI3 (it hands no program the graphics "
           "device); its window bridge's processes hold no graphics device node open.\n");
    /* every figure of the Route line with its measure */
    HAS(t, "Route: OpenGL ES drawn on /dev/dri/card0 and shown without a copy on Wayland (a "
           "picture presented in 0.75 ms, then 15.25 ms until the window system's frame); "
           "OpenGL ES drawn on /dev/dri/card0 and read back into the window (a picture "
           "presented in: X11 8.25 ms, Wayland 7.00 ms, then 16.50 ms until the window system's "
           "frame): these reached the graphics chip.\n");
    /* the display's size as a second figure of each */
    card_show(&c.shmX[1], 1, k_virgl, 30, 31.5, "");
    c.shmX[1].w = 1664;
    c.shmX[1].h = 939;
    card_text(&c, t, sizeof t);
    HAS(t, "presented in 8.25 ms; 1664x939: 30 of 30 pictures shown, a picture drawn in 1.50 ms "
           "and presented in 30.00 ms; Wayland: 960x720:");

    /* a row that failed at both sizes: named, the second "the same"; a
       different second failure in its own words */
    card_show(&c.shmX[0], 0, "", 0, 0.0, "video: SDL's x11 video driver did not start");
    card_show(&c.shmX[1], 0, "", 0, 0.0, "video: SDL's x11 video driver did not start");
    c.shmX[1].w = 1664;
    c.shmX[1].h = 939;
    card_text(&c, t, sizeof t);
    HAS(t, "X11: 960x720: failed: video: SDL's x11 video driver did not start; 1664x939: failed "
           "the same way; Wayland:");
    snprintf(c.shmX[1].fail, sizeof c.shmX[1].fail, "window: no window");
    c.shmX[0].w = c.shmX[0].h = 0; /* a size not read: named by what it is */
    card_text(&c, t, sizeof t);
    HAS(t, "X11: the game's window size: failed: video: SDL's x11 video driver did not start; "
           "1664x939: failed: window: no window; Wayland:");
    HAS(t, "read back into the window (a picture presented in: Wayland 7.00 ms, then 16.50 ms");
    memset(&c.shmX[1], 0, sizeof c.shmX[1]);
    card_show(&c.shmX[0], 1, k_virgl, 30, 9.75, "");

    /* the session's bridge silent, the rows through the check's own
       instance: named so, and the session line reads the session alone */
    c.ownBridge = 1;
    c.bridgeHolds = -2;
    c.xDri3 = -1;
    card_text(&c, t, sizeof t);
    HAS(t, "without a copy (Wayland, through the window bridge this check started for itself, "
           "the session's own giving no answer): 960x720:");
    LACKS(t, "(Wayland, the session's own window service)");
    HAS(t, "  The session's own: the X server gave no answer; no process of its window bridge "
           "is running.\n");
    LACKS(t, "hold no graphics device node open");
    c.ownBridge = 0;
    c.bridgeHolds = 0;
    c.xDri3 = 0;

    /* no copy refused: the read back alone is the route, the refusal in its row */
    card_show(&c.dmabufWl[0], 0, k_virgl, 0, 0.0,
              "dmabuf: the window service refused the buffer: zwp_linux_buffer_params_v1 error 7");
    card_text(&c, t, sizeof t);
    HAS(t, "window service): 960x720: failed: dmabuf: the window service refused the buffer: "
           "zwp_linux_buffer_params_v1 error 7.\n");
    HAS(t, "Route: OpenGL ES drawn on /dev/dri/card0 and read back into the window (a picture "
           "presented in: X11 8.25 ms, Wayland 7.00 ms, then 16.50 ms until the window system's "
           "frame): these reached the graphics chip.\n");
    LACKS(t, "shown without a copy on Wayland (");

    /* reached, nothing shown */
    card_show(&c.shmX[0], 0, "", 0, 0.0, "window: no window");
    card_show(&c.shmWl[0], 0, "", 0, 0.0, "window: no window");
    card_text(&c, t, sizeof t);
    HAS(t, "Route: OpenGL ES drawn on /dev/dri/card0, but none of its pictures reached a "
           "window: these reached the graphics chip.\n");

    /* the game's needs not met on the chip */
    c.gles.needsOk = 0;
    snprintf(c.gles.needsMissing, sizeof c.gles.needsMissing, "GL_EXT_clip_control");
    card_text(&c, t, sizeof t);
    HAS(t, "; the game's needs are NOT met: GL_EXT_clip_control; a textured pixel");

    /* Mesa's quiet fall back: a context on the node drawn by the processor */
    card_gl(&c.gles, k_soft, "OpenGL ES 3.2 Mesa 25.0.7-2", 118.0, 16.0);
    card_show(&c.shmX[0], 1, k_soft, 30, 30.0, "");
    card_text(&c, t, sizeof t);
    CHECK(dg_card_reached(&c) == 0, "the processor is not the chip");
    HAS(t, "  OpenGL ES on it: drawn by the processor all the same (llvmpipe");
    HAS(t, "X11: 960x720: 30 of 30 pictures shown, a picture drawn in 1.50 ms and presented in "
           "28.50 ms (drawn by the processor)");
    HAS(t, "Route: no route through /dev/dri/card0 reached the graphics device.\n");

    /* a second bridge of the check's own on the node reaches the chip */
    c.bridge = 1;
    works(&c.bridgeGles, 0, k_virgl, 3.4, 0.6);
    fails(&c.bridgeGl, DG_STEP_WINDOW, "device: no OpenGL 4.3", 0, 0);
    card_text(&c, t, sizeof t);
    CHECK(dg_card_reached(&c) == 1, "the bridge's route");
    HAS(t, "OpenGL ES: works, reaches the graphics chip (virgl (Mesa Intel(R) UHD Graphics "
           "(JSL))); a textured pixel 3.40 ns; a shaded pixel 0.60 ns; an empty picture shown "
           "in 12.0 ms, its wait for the frame included.\n");
    HAS(t, "Route: a second window bridge of this check's own on /dev/dri/card0 (OpenGL ES, a "
           "textured pixel 3.40 ns, an empty picture shown in 12.0 ms, its wait for the frame "
           "included): these reached the graphics chip.\n");
    /* its program ended with a fault after the row: the row works, the
       fault after it */
    snprintf(c.bridgeFault[1], sizeof c.bridgeFault[1], "SIGSEGV");
    card_text(&c, t, sizeof t);
    HAS(t, "its wait for the frame included; after the row had ended the bridge program itself "
           "ended with a fault (SIGSEGV).\n");
    HAS(t, "OpenGL ES: works, reaches the graphics chip");
    c.bridgeFault[1][0] = '\0';

    /* One report, one renderer, one reading (the replica's: the virtual
       device with a processor renderer behind it, which the game's flag
       calls software): reached in every row and in the Route line, the
       host's clause with each, "the processor" alone nowhere */
    card_gl(&c.gl, k_vsoft, "4.3 (Core Profile) Mesa 25.0.7-2", 0.27, 0.12);
    card_gl(&c.gles, k_vsoft, "OpenGL ES 3.2 Mesa 25.0.7-2", 0.28, 0.12);
    card_show(&c.shmX[0], 1, k_vsoft, 30, 12.0, "");
    card_show(&c.shmWl[0], 1, k_vsoft, 30, 12.0, "");
    card_show(&c.dmabufWl[0], 1, k_vsoft, 30, 2.0, "");
    works(&c.bridgeGl, 1, k_vsoft, 0.0, 0.0);
    works(&c.bridgeGles, 1, k_vsoft, 9.46, 2.84);
    card_text(&c, t, sizeof t);
    CHECK(dg_card_reached(&c) == 1, "virgl on a processor host is reached");
    HAS(t, "  OpenGL on it: reaches the virtual graphics device, but the host behind it "
           "(ChromeOS's side) draws with the processor (virgl (LLVMPIPE (LLVM 19.1.7, 256 "
           "bits)); 4.3 (Core Profile) Mesa 25.0.7-2)");
    HAS(t, "  OpenGL ES on it: reaches the virtual graphics device, but the host behind it "
           "(ChromeOS's side) draws with the processor (virgl (LLVMPIPE");
    HAS(t, "presented in 10.50 ms (the host behind the device draws with the processor); "
           "Wayland: 960x720:");
    HAS(t, "OpenGL: works, reaches the virtual graphics device, but the host behind it "
           "(ChromeOS's side) draws with the processor (virgl (LLVMPIPE (LLVM 19.1.7, 256 "
           "bits))); an empty picture shown in 12.0 ms, its wait for the frame included; OpenGL "
           "ES: works, reaches the virtual graphics device, but the host behind it (ChromeOS's "
           "side) draws with the processor (virgl (LLVMPIPE (LLVM 19.1.7, 256 bits))); a "
           "textured pixel 9.46 ns;");
    LACKS(t, "works, the processor");
    LACKS(t, "reaches the graphics chip");
    LACKS(t, "drawn by the processor all the same");
    HAS(t, "a second window bridge of this check's own on /dev/dri/card0 (OpenGL and OpenGL ES, "
           "a textured pixel 9.46 ns, an empty picture shown in 12.0 ms, its wait for the frame "
           "included): these reached the virtual graphics device, but the host behind it "
           "(ChromeOS's side) draws with the processor, so no graphics chip is in use.\n");
    LACKS(t, "these reached the graphics chip");

    /* Vulkan with the node in the render node's place */
    memset(&c.bridgeGl, 0, sizeof c.bridgeGl);
    memset(&c.bridgeGles, 0, sizeof c.bridgeGles);
    card_gl(&c.gles, k_soft, "OpenGL ES 3.2 Mesa 25.0.7-2", 118.0, 16.0);
    memset(&c.gl, 0, sizeof c.gl);
    c.ns = 1;
    c.venusNs.ran = 1;
    c.venusNs.devices = 1;
    snprintf(c.venusNs.device, sizeof c.venusNs.device, "Virtio-GPU Venus (Intel(R) UHD Graphics)");
    c.venusNs.reach = dg_reach_of(c.venusNs.device);
    works(&c.nsVk[DG_VIDEO_WAYLAND], 0, "Virtio-GPU Venus (Intel(R) UHD Graphics)", 2.9, 0.4);
    card_text(&c, t, sizeof t);
    HAS(t, "; with that node in the render node's place for the check's own process alone it "
           "lists Virtio-GPU Venus (Intel(R) UHD Graphics); in a window on Wayland so: works, "
           "reaches the graphics chip (Virtio-GPU Venus (Intel(R) UHD Graphics))");
    HAS(t, "Route: Vulkan on Wayland with the node in the render node's place for the process "
           "(a textured pixel 2.90 ns, an empty picture shown in 12.0 ms, its wait for the "
           "frame included): these reached the graphics chip.\n");
    /* the replica's Venus: the device listed, its host a processor */
    snprintf(c.venusNs.device, sizeof c.venusNs.device,
             "Virtio-GPU Venus (llvmpipe (LLVM 19.1.7, 256 bits))");
    c.venusNs.reach = dg_reach_of(c.venusNs.device);
    fails(&c.nsVk[DG_VIDEO_WAYLAND], DG_STEP_WINDOW,
          "device: Vulkan did not start on the window (this row's own lines in the report's "
          "detail say why)",
          0, 0);
    card_text(&c, t, sizeof t);
    HAS(t, "it lists Virtio-GPU Venus (llvmpipe (LLVM 19.1.7, 256 bits)) (the virtual graphics "
           "device; the host behind it draws with the processor); in a window on Wayland so: "
           "fails at");
    HAS(t, "Route: no route through /dev/dri/card0 reached the graphics device.\n");
    c.ns = 0;
    memset(c.nsVk, 0, sizeof c.nsVk);
    snprintf(c.nsWhy, sizeof c.nsWhy, "unshare: Operation not permitted");
    card_text(&c, t, sizeof t);
    HAS(t, "could not be put in the render node's place for the check's own process: unshare: "
           "Operation not permitted.\n");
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
    summary(&f, t, sizeof t);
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
    summary(&f, t, sizeof t);
    HAS(t, "Graphics chip: NOT reachable");
    HAS(t, "far too slow to play");
    HAS(t, "Cause: no graphics device: Linux has no /dev/dri/renderD128");
    HAS(t, "Cause: no graphics device: Linux has no /dev/dri/renderD128, so ChromeOS is not "
           "giving Linux the graphics chip. This is ChromeOS's setting, outside Linux: "
           "chrome://flags#crostini-gpu-support set to Enabled, then the Chromebook turned off "
           "and on again: ChromeOS reads the setting when Linux starts, and the Restart button "
           "on that page restarts Chrome only, with Linux still running.\n");
    LACKS(t, "has been running"); /* the uptime not read: nothing said of it */
    f.upS = 143793.0;
    summary(&f, t, sizeof t);
    HAS(t, "with Linux still running. Linux has been running for about 39 h 57 min; a setting "
           "changed since then is not in force.\n");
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
    summary(&f, t, sizeof t);
    HAS(t, "belongs to the group render and this user is not in it (ChromeOS makes");

    /* the owner alone may open it (WSL's renderD128, root 0600) */
    f.nodeMode = 0600;
    summary(&f, t, sizeof t);
    HAS(t, "may be opened by its owner alone (its mode 0600: neither its group render");
    f.nodeMode = 0660;

    /* listed but not held: Linux not started again */
    f.listed = 1;
    summary(&f, t, sizeof t);
    HAS(t, "Cause: the graphics device does not open: the user was added to its group render, "
           "but Linux has not started again since (turn the Chromebook off and on again).\n");
    f.cros = 0;
    summary(&f, t, sizeof t);
    HAS(t, "the user was added to its group render, but this user has not logged in again since "
           "(log out and in again, or restart the computer).\n");
    LACKS(t, "Chromebook");
    f.cros = 1;

    /* refused for another reason */
    f.openErr = EPERM;
    f.holds = 1;
    summary(&f, t, sizeof t);
    HAS(t, "refused it (Operation not permitted), though this user holds its group");

    /* opens, virtio_gpu offering no 3D */
    base(&f);
    f.cros = 1;
    snprintf(f.drmDriver, sizeof f.drmDriver, "virtio_gpu");
    f.virgl = 0;
    f.venus = 0;
    all_soft(&f, 229.35);
    summary(&f, t, sizeof t);
    HAS(t, "the graphics device opens (its driver: virtio_gpu)");
    HAS(t, "offers no 3D to Linux (neither virgl for OpenGL nor Venus for Vulkan)");

    /* opens, virgl offered, the driver's own words */
    f.virgl = 1;
    snprintf(f.driverWords, sizeof f.driverWords, "MESA-LOADER: failed to open virtio_gpu");
    summary(&f, t, sizeof t);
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
    summary(&f, t, sizeof t);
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
    summary(&f, t, sizeof t);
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
    summary(&f, t, sizeof t);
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
    /* the margin's two sides: the others at 100 are within 10 % of 91 (its
       limit 100.1) and equals, so the game's order decides; they are not
       within 10 % of 90 (99), so the quicker one is taken */
    f.combo[DG_VIDEO_WAYLAND][DG_API_OPENGLES].texaNs = 91.0;
    CHECK(dg_verdict_pick(&f, &v, &a) == 0 && v == DG_VIDEO_X11 && a == DG_API_VULKAN,
          "inside the margin, the game's order: %d %d", v, a);
    f.cros = 1;
    CHECK(dg_verdict_pick(&f, &v, &a) == 0 && v == DG_VIDEO_WAYLAND && a == DG_API_VULKAN,
          "inside the margin on ChromeOS, Wayland first: %d %d", v, a);
    f.cros = 0;
    f.combo[DG_VIDEO_WAYLAND][DG_API_OPENGLES].texaNs = 90.0;
    CHECK(dg_verdict_pick(&f, &v, &a) == 0 && v == DG_VIDEO_WAYLAND && a == DG_API_OPENGLES,
          "outside the margin, the quicker: %d %d", v, a);
    f.combo[DG_VIDEO_WAYLAND][DG_API_OPENGLES].texaNs = 100.0;
    /* the harness's two runs of one machine (X11 on llvmpipe and lavapipe,
       a textured pixel): Vulkan 41.87 ns against OpenGL 42.27 in one, 41.42
       against 41.01 in the other.  The same line from both */
    {
        static const double k_runs[2][2] = {{41.87, 42.27}, {41.42, 41.01}};
        for (int run = 0; run < 2; run++) {
            DgFacts h;
            base(&h);
            works(&h.combo[DG_VIDEO_X11][DG_API_VULKAN], 1, "llvmpipe", k_runs[run][0], 6.0);
            works(&h.combo[DG_VIDEO_X11][DG_API_OPENGL], 1, "llvmpipe", k_runs[run][1], 8.2);
            CHECK(dg_verdict_pick(&h, &v, &a) == 0 && v == DG_VIDEO_X11 && a == DG_API_VULKAN,
                  "run %d: %d %d", run, v, a);
            summary(&h, t, sizeof t);
            HAS(t, "Use: Vulkan with the X11 window system (Options > Graphics > Graphics API: "
                   "Vulkan).\n");
        }
    }
    /* a chip is never an equal of the processor, whatever the costs; among
       chips the margin holds too */
    {
        DgFacts h;
        base(&h);
        works(&h.combo[DG_VIDEO_X11][DG_API_VULKAN], 1, "llvmpipe", 0.3, 0.1);
        works(&h.combo[DG_VIDEO_X11][DG_API_OPENGL], 0, "a chip", 0.52, 0.1);
        works(&h.combo[DG_VIDEO_X11][DG_API_OPENGLES], 0, "a chip", 0.5, 0.1);
        CHECK(dg_verdict_pick(&h, &v, &a) == 1 && v == DG_VIDEO_X11 && a == DG_API_OPENGL,
              "chips 4 %% apart, the game's order: %d %d", v, a);
        h.combo[DG_VIDEO_X11][DG_API_OPENGL].texaNs = 0.6;
        CHECK(dg_verdict_pick(&h, &v, &a) == 1 && v == DG_VIDEO_X11 && a == DG_API_OPENGLES,
              "chips 20 %% apart, the quicker: %d %d", v, a);
    }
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
        summary(&f, t, sizeof t);
        HAS(t, "Use: nothing here");
        HAS(t, "Cause: ChromeOS's window service for Linux apps has stopped answering, so no "
               "Linux app can open a window: the X display's socket refuses or is missing; the "
               "Wayland socket takes a connection, but the compositor does not answer.\n");
        /* no new bridge instance was asked (that report's check had none):
           neither side is named as the cause */
        HAS(t, "Not told apart: whether ChromeOS's side or Linux's side of the window service "
               "has stopped. The one test that separates them, a new window bridge started by "
               "this check and asked for ChromeOS's answer, was not made. Both are known to "
               "give this picture: ChromeOS's side stops answering after Chrome was restarted "
               "while Linux kept running (for example by the Restart button on chrome://flags), "
               "because ChromeOS makes its side once, when Linux starts; and Linux's own bridge "
               "can stop while ChromeOS still answers. Either way it comes back when the "
               "Chromebook is turned off and on again; then run this check again. Linux has "
               "been running for about 40 h 6 min. Nothing below can be judged before a window "
               "opens.\n");
        LACKS(t, "What is known");
        LACKS(t, "Cause: the window system fails");
        /* known from ChromeOS's source, not from a run on a Chromebook:
           nothing says it was tried, and nothing is asked inside Linux */
        LACKS(t, "Try this");
        LACKS(t, "tried");
        cause = strstr(t, "Cause: ChromeOS's window service");
        step = strstr(t, "Not told apart:");
        chip = strstr(t, "chrome://flags#crostini-gpu-support");
        CHECK(cause != NULL && step != NULL && chip != NULL && cause < step && step < chip,
              "the window service before the flag:\n%s", t);
        /* one "Cause:" line in a summary: the window service's; the graphics
           device's finding beside it under another name */
        {
            int causes = 0;
            for (const char *p = t; (p = strstr(p, "Cause: ")) != NULL; p += 7) {
                causes += p == t || p[-1] == '\n';
            }
            CHECK(causes == 1, "%d Cause lines in:\n%s", causes, t);
        }
        /* with the checks through the device's other node in the summary,
           the sentence says what can and what cannot be judged */
        f.cardTried = 1;
        summary(&f, t, sizeof t);
        HAS(t, " The rows that need a window cannot be judged before one opens; the lines on "
               "the graphics device further down that need none stand.\nAlso found: ");
        LACKS(t, "Nothing below can be judged");
        f.cardTried = 0;
        summary(&f, t, sizeof t);
        HAS(t,
            "Also found: no graphics device: Linux has no /dev/dri/renderD128, so ChromeOS is not "
            "giving Linux the graphics chip. This is ChromeOS's setting, outside Linux: "
            "chrome://flags#crostini-gpu-support set to Enabled, then the Chromebook turned "
            "off and on again: ChromeOS reads the setting when Linux starts, and the Restart "
            "button on that page restarts Chrome only, with Linux still running. Linux has "
            "been running for about 40 h 6 min; a setting changed since then is not in "
            "force.\n");
        HAS(t, "Window systems: X11 fails (video: SDL's x11 video driver did not start: x11 not "
               "available); Wayland fails (did not end in its stage \"video\"'s limit");

        /* (the report of 2026-12-20 held nothing of the window bridge: no
           word of it) */
        LACKS(t, "sommelier");

        /* The same pattern with the bridge's facts, each made up from what
           systemd prints.  Its X service failed after systemd gave up
           starting it again: named in the cause's line, and nothing to
           type follows */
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
        summary(&f, t, sizeof t);
        HAS(t, "but the compositor does not answer. ChromeOS's window bridge for Linux has "
               "failed: its service sommelier-x@0.service is not running: its state is failed "
               "(failed), its result exit-code, started again 5 times by itself.\n"
               "Not told apart: whether ChromeOS's side or Linux's side");
        /* a failed service with no new instance asked: Linux's side is
           pointed to, ChromeOS's cause is not given as known */
        HAS(t, "Linux's own bridge can stop while ChromeOS still answers (its services' state "
               "above points to that one). Either way");
        LACKS(t, "What is known");
        HAS(t,
            "Nothing below can be judged before a window opens.\nAlso found: no graphics device");
        /* both services running and a process there, yet no answer */
        dg_unit_parse("LoadState=loaded\nActiveState=active\nSubState=running\nResult=success\n",
                      &f.bridge[DG_BRIDGE_X]);
        f.bridgeProcs = 2;
        summary(&f, t, sizeof t);
        HAS(t, "ChromeOS's window bridge for Linux (sommelier) is running but does not answer: "
               "its service sommelier@0.service is active (running), sommelier-x@0.service is "
               "active (running), and 2 of its processes are there.\n");
        /* a bridge process stopped (T) or a zombie: one of two, both, and
           the only one */
        f.bridgeProcsHeld = 1;
        summary(&f, t, sizeof t);
        HAS(t, "ChromeOS's window bridge for Linux (sommelier) is held: 1 of its 2 processes is "
               "stopped or ended without being collected.\n");
        f.bridgeProcsHeld = 2;
        summary(&f, t, sizeof t);
        HAS(t, "is held: 2 of its 2 processes are stopped or ended without being collected.\n");
        f.bridgeProcs = 1;
        f.bridgeProcsHeld = 1;
        summary(&f, t, sizeof t);
        HAS(t, "ChromeOS's window bridge for Linux (sommelier) is held: its one process is "
               "stopped or ended without being collected.\n");
        LACKS(t, "1 of its 1");
        f.bridgeProcs = 2;
        f.bridgeProcsHeld = 0;
        /* the check's own bridge instance (dg_main.c bridge_own, win_bridge.h's
           results): ChromeOS silent to it too, its connection closed, not
           started, and answering (then it is Linux's own services) */
        f.bridgeOwn = 3;
        f.bridgeOwnVideo = -1;
        summary(&f, t, sizeof t);
        HAS(t, "and 2 of its processes are there. A new bridge instance started by this check got "
               "no answer from ChromeOS either.\nWhat is known: this happens after Chrome was "
               "restarted");
        f.bridgeOwn = 4;
        summary(&f, t, sizeof t);
        HAS(t, "got no answer from ChromeOS either (its connection was closed).\nWhat is known: "
               "this happens after");
        f.bridgeOwn = 2;
        summary(&f, t, sizeof t);
        HAS(t, " A new bridge instance could not be started by this check.\nNot told apart: ");
        HAS(t, "asked for ChromeOS's answer, was not made: the new bridge did not start. Both");
        LACKS(t, "What is known");
        f.bridgeOwn = 1; /* no bridge program on this Linux */
        summary(&f, t, sizeof t);
        LACKS(t, "A new bridge instance");
        HAS(t, " No window bridge program was found on this Linux, so this check could start no "
               "new instance.\nNot told apart: ");
        HAS(t, "was not made: no bridge program was found on this Linux. Both are known");
        LACKS(t, "What is known");
        LACKS(t, "points to that one"); /* no service failed in these facts */
        f.bridgeOwn = 5;
        f.bridgeOwnVideo = 1;
        summary(&f, t, sizeof t);
        HAS(t, " A new bridge instance started by this check did get ChromeOS's answer, and the "
               "window system started through it.\nWhat is known: ChromeOS itself answers a new "
               "window bridge, so it is Linux's own bridge services that have stopped. The game "
               "(v0.12.7 and later) starts a bridge of its own in this case and should open its "
               "window; if it does not, please attach its log with this report.");
        LACKS(t, "this happens after Chrome was restarted");
        LACKS(t, "turned off and on again; then run");
        HAS(t,
            "Nothing below can be judged before a window opens.\nAlso found: no graphics device");
        f.bridgeOwnVideo = 0;
        summary(&f, t, sizeof t);
        HAS(t, "did get ChromeOS's answer, but the window system did not start through it.\n");
        HAS(t, "Cause: Linux's part of ChromeOS's window service for Linux apps (its window "
               "bridge) has stopped answering, so no Linux app can open a window through it:");
        /* the rows went through the check's own bridge and one presented:
           the Use line stands and the window service has a line of its own */
        {
            DgFacts u = f;
            u.bridgeOwnVideo = 1;
            u.bridgeOwnUsed = 1;
            works(&u.combo[DG_VIDEO_WAYLAND][DG_API_VULKAN], 1, "llvmpipe (LLVM 19.1.7, 256 bits)",
                  40.0, 40.0);
            summary(&u, t, sizeof t);
            HAS(t, "Use: Vulkan with the Wayland window system (Options > Graphics > Graphics "
                   "API: Vulkan).\nWindow service: Linux's part of ChromeOS's window service for "
                   "Linux apps (its window bridge) gave no answer. ChromeOS's window bridge for "
                   "Linux (sommelier) is running");
            HAS(t, " ChromeOS itself answers: the Wayland rows here went through a window bridge "
                   "that this check started for itself, as the game (v0.12.7 and later) does by "
                   "itself. Other Linux apps may open no window until the Chromebook is turned "
                   "off and on again.\n");
            LACKS(t, "Use: nothing here");
            /* not used (the session's own socket answered): no such line */
            u.bridgeOwnUsed = 0;
            summary(&u, t, sizeof t);
            LACKS(t, "Window service:");
        }
        f.bridgeOwn = 0;
        f.bridgeOwnVideo = 0;
        /* a service that systemd keeps starting again */
        dg_unit_parse("LoadState=loaded\nActiveState=activating\nSubState=auto-restart\n"
                      "Result=signal\nNRestarts=212\n",
                      &f.bridge[DG_BRIDGE_WL]);
        summary(&f, t, sizeof t);
        HAS(t, "its service sommelier@0.service is not running: its state is activating "
               "(auto-restart), its result signal, started again 212 times by itself.\n");
        /* the units do not exist (systemctl answered: not-found), no files,
           no process: said */
        dg_unit_parse("LoadState=not-found\nActiveState=inactive\nSubState=dead\n"
                      "Result=success\nNRestarts=0\n",
                      &f.bridge[DG_BRIDGE_WL]);
        f.bridge[DG_BRIDGE_X] = f.bridge[DG_BRIDGE_WL];
        f.bridgeFiles = 0;
        f.bridgeProcs = 0;
        summary(&f, t, sizeof t);
        HAS(t, "This Linux has no services of ChromeOS's window bridge (sommelier@0, "
               "sommelier-x@0): there is none to start again by itself.\n");
        /* ... and a process of it runs all the same (the harness's made-up
           process with no units): the process is named, with the services
           that are not there */
        f.bridgeProcs = 1;
        summary(&f, t, sizeof t);
        HAS(t, "but the compositor does not answer. ChromeOS's window bridge for Linux "
               "(sommelier) is running (1 process), and this Linux has no services for it "
               "(sommelier@0, sommelier-x@0).\n");
        /* a process runs and its service is there but not active (ended
           cleanly): the service's state with it */
        dg_unit_parse("LoadState=loaded\nActiveState=inactive\nSubState=dead\nResult=success\n",
                      &f.bridge[DG_BRIDGE_WL]);
        f.bridgeProcs = 3;
        summary(&f, t, sizeof t);
        HAS(t, "(sommelier) is running (3 processes), and its service sommelier@0.service is "
               "inactive (dead).\n");
        /* systemctl gave nothing (not there, or no user manager answers)
           and a process runs: the process is named, and that nothing is
           known of its services (the harness's run without systemctl said
           nothing of the bridge here) */
        memset(f.bridge, 0, sizeof f.bridge);
        f.bridgeProcs = 2;
        summary(&f, t, sizeof t);
        HAS(t, "but the compositor does not answer. ChromeOS's window bridge for Linux "
               "(sommelier) is running (2 processes), and Linux's service manager gave no "
               "answer about its services.\n");
        f.bridgeFiles = 1; /* the unit files there or not: the same words */
        summary(&f, t, sizeof t);
        HAS(t, "is running (2 processes), and Linux's service manager gave no answer about its "
               "services.\n");
        /* systemctl gave nothing, the files are there, no process runs */
        f.bridgeProcs = 0;
        summary(&f, t, sizeof t);
        HAS(t, "No process of ChromeOS's window bridge for Linux (sommelier) is running.\n");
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
        summary(&f, t, sizeof t);
        HAS(t, "so no Linux app can open a window: the Wayland socket takes a connection, but "
               "the compositor does not answer.\n");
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
        summary(&f, t, sizeof t);
        HAS(t, "Cause: the window system of this session has stopped answering, so no window "
               "can open: the X display's socket refuses or is missing.\n");
        HAS(t, "Try this first: log out and in again, or restart the computer, then run this "
               "check again. Whether that cures it is not known until it is tried; nothing "
               "below can be judged before a window opens.\n");
        LACKS(t, "Chromebook");
        LACKS(t, "What is known");
        f.upS = 176.0; /* the harness's run: "2 min" for 176 s */
        summary(&f, t, sizeof t);
        HAS(t, "check again. This system has been running for about 3 min. Whether that cures "
               "it");
        f.upS = 0.0;
        /* ... and nothing of ChromeOS's bridge, whatever the facts hold */
        f.bridgeFiles = 1;
        f.bridgeProcs = 0;
        summary(&f, t, sizeof t);
        LACKS(t, "sommelier");
        f.bridgeFiles = 0;
        f.bridgeProcs = -1;
        /* not this cause: the sockets answer and the starts fail by
           themselves; a Wayland start silent on a socket that is missing;
           a window that opens on the other window system */
        f.xSocket = DG_SOCK_ANSWERS;
        CHECK(dg_verdict_session_stalled(&f) == 0, "sockets answer");
        summary(&f, t, sizeof t);
        HAS(t, "Cause: the window system fails: no window opened on X11 or Wayland.");
        LACKS(t, "Try this first");
        LACKS(t, "What is known");
        f.wlSocket = DG_SOCK_DEAD;
        fails(&f.combo[DG_VIDEO_WAYLAND][DG_API_VULKAN], DG_STEP_NONE, k_wl, 0, 1);
        CHECK(dg_verdict_session_stalled(&f) == 0, "Wayland's socket missing");
        f.xSocket = DG_SOCK_DEAD;
        f.wlSocket = DG_SOCK_ANSWERS;
        works(&f.combo[DG_VIDEO_WAYLAND][DG_API_OPENGL], 1, "llvmpipe", 47.0, 7.4);
        CHECK(dg_verdict_session_stalled(&f) == 0, "a window opens on Wayland");
        summary(&f, t, sizeof t);
        LACKS(t, "Try this first");
    }

    /* the uptime in hours and minutes (the report's 144333 s, 40 h 5 min
       33 s; the game logs' 143793 s of the same boot) */
    {
        char u[48];
        CHECK(dg_uptime_words(144333.0, u, sizeof u) == 16 && strcmp(u, "about 40 h 6 min") == 0,
              "%s", u);
        (void)dg_uptime_words(143793.0, u, sizeof u);
        CHECK(strcmp(u, "about 39 h 57 min") == 0, "%s", u);
        /* to the nearest minute, and "about" says so: the harness's 176 s
           read "2 min" and its 479 s "7 min" */
        (void)dg_uptime_words(176.0, u, sizeof u);
        CHECK(strcmp(u, "about 3 min") == 0, "%s", u);
        (void)dg_uptime_words(479.0, u, sizeof u);
        CHECK(strcmp(u, "about 8 min") == 0, "%s", u);
        (void)dg_uptime_words(60.0, u, sizeof u);
        CHECK(strcmp(u, "about 1 min") == 0, "%s", u);
        (void)dg_uptime_words(89.0, u, sizeof u);
        CHECK(strcmp(u, "about 1 min") == 0, "%s", u);
        (void)dg_uptime_words(90.0, u, sizeof u);
        CHECK(strcmp(u, "about 2 min") == 0, "%s", u);
        (void)dg_uptime_words(3569.0, u, sizeof u);
        CHECK(strcmp(u, "about 59 min") == 0, "%s", u);
        (void)dg_uptime_words(3599.9, u, sizeof u); /* not "60 min" */
        CHECK(strcmp(u, "about 1 h 0 min") == 0, "%s", u);
        (void)dg_uptime_words(7199.0, u, sizeof u);
        CHECK(strcmp(u, "about 2 h 0 min") == 0, "%s", u);
        /* under a minute the seconds are exact: no "about" */
        (void)dg_uptime_words(45.2, u, sizeof u);
        CHECK(strcmp(u, "45 s") == 0, "%s", u);
        (void)dg_uptime_words(59.9, u, sizeof u);
        CHECK(strcmp(u, "59 s") == 0, "%s", u);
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
    /* a step ended at its limit: the summary says the report is short */
    {
        DgFacts f;
        static char t[8192];
        base(&f);
        all_soft(&f, 110.0);
        summary(&f, t, sizeof t);
        LACKS(t, "Not finished");
        snprintf(f.shortStep, sizeof f.shortStep,
                 "the graphics and sound libraries' step did not end in its stage \"load\"'s "
                 "limit of 20 s: ended by the check (SIGTERM) after 20.0 s");
        summary(&f, t, sizeof t);
        HAS(t, "\nNot finished: the graphics and sound libraries' step did not end in its stage "
               "\"load\"'s limit of 20 s: ended by the check (SIGTERM) after 20.0 s. The report is "
               "short of what that step reads;");
    }

    card_cases();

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
