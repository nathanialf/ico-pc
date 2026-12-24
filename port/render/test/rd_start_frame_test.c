/* rd_start_frame_test.c: the start-up checks run at the size play has, so
 * the game's first step runs none again (rd_fog_path.c rd__scene_checks_note;
 * the platform's window_start_frame makes the renderer at the game's first
 * frame).
 *
 *   rd_start_frame test/rd_start_frame_test play|base [<out w> <out h>]
 *
 * The phone's setting at half its size by default: the Enhanced window
 * resolution in a 1520 x 720 output (the 3040 x 1440 display's shape), Full
 * pixel on, the full-height scene.  The game's first frame for that window
 * is ico_frame_make's (port/include/ico_frame.h: the function its latch
 * calls, GsBase.c gsbHostFrameLatch through ico_video_frame), 816 x 448 GS
 * pixels, cropped to its exact width 810.67: SCENE is the window's columns
 * and a guard texel a side, 1522 x 720.
 *
 *   play  the renderer made at that frame, as the window makes it: the
 *         start's checks (the blend's, the VU pre-pass's, the fog's and the
 *         table's) run at SCENE 1522 x 720, and the game's first latch
 *         (rd_reset_scene at the frame it asks for) finds the same size:
 *         SCENE's texels and GS size unchanged, no check begun
 *         (rd__checks_begun the same), the line "start-up checks: SCENE made
 *         again at ... the size they ran at: none runs again", and no
 *         "start-up checks again" round.  A real change after it (the frame
 *         of another aspect) still runs the checks that depend on the size.
 *   base  the renderer made at 512 x 512, the size the window gave it
 *         before: the same latch is a new SCENE size (1520 x 720 before,
 *         1522 x 720 after) and the checks that depend on it run again.
 *         This arm holds the test itself: it fails if a latch at another
 *         size stops running them.
 *
 * 77 without a Vulkan device.  The log lines are matched by
 * test/rd_start_frame.cmake. */
#include "../../include/ico_frame.h"
#include "../../rhi/vk/rhi_vk.h"
#include "../rd.h"
#include "../rd_internal.h"
#include "../rd_start_checks.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("  FAIL %s:%d: ", __FILE__, __LINE__);                                          \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

typedef struct Size {
    uint32_t w, h, tw, th;
} Size;

static Size sceneSize(void)
{
    const RdTargetRec *t = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    Size s = {0, 0, 0, 0};

    if (t) {
        s = (Size){t->w, t->h, t->tw, t->th};
    }
    return s;
}

static bool sameSize(Size a, Size b)
{
    return a.w == b.w && a.h == b.h && a.tw == b.tw && a.th == b.th;
}

int main(int argc, char **argv)
{
    printf("rd_start_frame_test\n");
    if (argc < 2 || (strcmp(argv[1], "play") != 0 && strcmp(argv[1], "base") != 0)) {
        printf("usage: rd_start_frame_test play|base [<out w> <out h>]\n");
        return 2;
    }
    const bool play = strcmp(argv[1], "play") == 0;
    const uint32_t outW = argc > 3 ? (uint32_t)atoi(argv[2]) : 1520u;
    const uint32_t outH = argc > 3 ? (uint32_t)atoi(argv[3]) : 720u;
    const float aspect = (float)outW / (float)outH; /* aspect "auto": the window's */
    RdSettings st;

    memset(&st, 0, sizeof(st));
    st.preset = RD_PRESET_ENHANCED;
    st.aspect = aspect;
    st.fullPixel = 1;
    st.fullHeightScene = 1;
    st.outputWidth = outW;
    st.outputHeight = outH;

    /* the game's first frame: 448 lines (the boot's 60 Hz mode) */
    IcoFrame game;
    ico_frame_make(&game, aspect, 448);
    CHECK(game.w > ICO_FRAME_BASE_W && game.wExact < (float)game.w,
          "a wide, cropped frame (%d wide, exact %.2f)", game.w, (double)game.wExact);
    const uint32_t startW = play ? (uint32_t)game.w : 512u;
    const uint32_t startH = play ? (uint32_t)game.h : 512u;

    if (!rd_init(startW, startH, &st, NULL)) {
        printf("rd_start_frame_test: SKIP: no usable Vulkan device\n");
        return 77;
    }
    const Size start = sceneSize();
    printf("  the start: %ux%u GS pixels, SCENE %ux%u texels; the game's first frame %dx%d\n",
           start.w, start.h, start.tw, start.th, game.w, game.h);
    if (play) {
        CHECK(start.tw == outW + 2u * RD_FULL_PIXEL_GUARD && start.th == outH,
              "the start's SCENE is play's: the window's %ux%u and the guard (%ux%u)", outW, outH,
              start.tw, start.th);
    } else {
        CHECK(start.tw == outW && start.th == outH, "the 512 frame's SCENE is the window's (%ux%u)",
              start.tw, start.th);
    }

    /* the start's checks, in the window's order */
    rd_blend_selftest();
    rd_vuprepass_selftest();
    const bool passed = rd_fog_selftest();
    CHECK(passed, "the fog's self-test passed");
    const uint32_t begunStart = rd__checks_begun();
    CHECK(begunStart >= (uint32_t)RD_CHECK_COUNT / 2u, "the start's round ran (%u checks begun)",
          begunStart);

    /* the game's first step: its latch asks for its frame */
    rd_reset_scene((uint32_t)game.w, (uint32_t)game.h);
    const Size first = sceneSize();
    const uint32_t begunFirst = rd__checks_begun();
    printf("  the game's first latch: SCENE %ux%u texels, %u checks begun in it\n", first.tw,
           first.th, begunFirst - begunStart);
    CHECK(first.w == (uint32_t)game.w && first.h == (uint32_t)game.h &&
              first.tw == outW + 2u * RD_FULL_PIXEL_GUARD && first.th == outH,
          "play's SCENE: %ux%u GS pixels, %ux%u texels", first.w, first.h, first.tw, first.th);
    if (play) {
        CHECK(sameSize(start, first), "the latch found the start's SCENE");
        CHECK(begunFirst == begunStart, "no check runs again at the game's first step (%u begun)",
              begunFirst - begunStart);
        /* a real change of the size in play: the checks that depend on it */
        IcoFrame other;
        ico_frame_make(&other, 16.0f / 9.0f, 448);
        rd_reset_scene((uint32_t)other.w, (uint32_t)other.h);
        const Size next = sceneSize();
        CHECK(!sameSize(first, next), "another frame (%d wide) is another SCENE (%ux%u texels)",
              other.w, next.tw, next.th);
        CHECK(rd__checks_begun() > begunFirst, "a new SCENE size in play runs its checks (%u)",
              rd__checks_begun() - begunFirst);
    } else {
        CHECK(!sameSize(start, first), "the 512 frame's SCENE is not play's");
        CHECK(begunFirst > begunStart, "a new SCENE size runs its checks again (%u begun)",
              begunFirst - begunStart);
    }

    CHECK(rhi_vk_validation_error_count() == 0, "%u validation errors",
          rhi_vk_validation_error_count());
    rd_shutdown();
    if (failures) {
        printf("rd_start_frame_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_start_frame_test: ok\n");
    return 0;
}
