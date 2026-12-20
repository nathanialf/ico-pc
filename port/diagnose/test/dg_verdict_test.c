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
    HAS(t, "chrome://flags#crostini-gpu-support");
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
