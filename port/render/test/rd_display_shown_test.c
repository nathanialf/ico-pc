/* rd_display_shown_test: what reaches the screen around a display change.
 *
 *   layout  a frame recorded before a change of the frame's width, the preset
 *           or the aspect is not shown after it.  The flip as the game makes
 *           it: new settings and a new GS size with a frame open.  The output
 *           read back after that frame closed is the picture before the
 *           change, byte for byte; the first other picture is the first frame
 *           recorded after it, and is what a renderer started at the new
 *           state shows for it.  Frame rate Original (rd_end_frame shows) and
 *           above it (rd_present shows)
 *   same    a change of the scene's resolution alone, which leaves the layout
 *           as it was: the frame recorded before it is shown
 *   again   the last picture shown again at the same output (rd_present_again)
 *           is that picture byte for byte, whatever its exact width; one of
 *           the layout before a change is not shown
 *   resize  an output of another size with rd_set_layout_size: the last
 *           picture shown again (rd_present_again) is the one before it at
 *           its new place, the scene's targets stay as they are, no check
 *           runs, and the next frame is drawn at the size in use; the new
 *           layout size is followed at the next settings
 *   turned  a swapchain in the surface's turn (argv[1] "turned", under
 *           ICO_VK_FAKE_TRANSFORM): after a picture whose box blit drew the
 *           turned image itself, a blank present (a progress screen's) is
 *           turned into the image too.  Without it the window kept its old
 *           picture and the screen was never seen
 *
 * 77 without a device. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_start_checks.h"
#include "rd_turn_all.h"
#include "../../test/ico_check.h"

#define OUT_W 640
#define OUT_H 360
#define GS_H 224

static RdTex s_tex;

static void settings(RdSettings *st, bool wide, float scale, bool between)
{
    memset(st, 0, sizeof(*st));
    st->outputWidth = OUT_W;
    st->outputHeight = OUT_H;
    st->preset = wide ? RD_PRESET_ENHANCED : RD_PRESET_ORIGINAL;
    st->aspect = wide ? 16.0f / 9.0f : 4.0f / 3.0f;
    st->sceneScale = scale;
    st->interpolate = between;
}

static RdTex white(void)
{
    static uint8_t px[8 * 8 * 4];
    memset(px, 0x80, sizeof(px));
    return rd_create_texture(8, 8, px, RD_TEXA_80_80, "display shown white");
}

static bool start(uint32_t gsW, bool wide, float scale, bool between)
{
    RdSettings st;
    settings(&st, wide, scale, between);
    if (!rd_init(gsW, GS_H, &st, NULL)) {
        return false;
    }
    s_tex = white();
    return true;
}

static RdScreenVtx vtx(uint32_t gsW, int x, int y, uint8_t c)
{
    RdScreenVtx v;
    memset(&v, 0, sizeof(v));
    v.x = (2048 - (int)gsW / 2 + x) * 16;
    v.y = (2048 - GS_H / 2 + y) * 16;
    v.z = 0xFFFFFFFFu;
    v.q = 1.0f;
    v.rgba[0] = c;
    v.rgba[1] = (uint8_t)(128 - c);
    v.rgba[2] = 64;
    v.rgba[3] = 0x80;
    return v;
}

/* picture k of the game's at gsW: its own ground, and bars whose places
   follow the width, as the game's own layout does */
static void record(int k, uint32_t gsW)
{
    const uint8_t bg[4] = {(uint8_t)(20 + k * 37), (uint8_t)(200 - k * 41), 32, 0x80};
    const RdTarget scene = rd_target(RD_TARGET_SCENE);
    rd_select_list(0);
    rd_set_target(scene, scene, gsW, GS_H, 0);
    rd_clear_target(scene, bg, 1, 0);
    rd_select_list(11);
    rd_set_target(scene, scene, gsW, GS_H, 0);
    rd_test_gs(0x30000);
    rd_blend(RD_BLEND_LERP_AS, 0x80, 1);
    for (int i = 0; i < 5; i++) {
        const int x = (int)gsW * (2 * i + 1) / 11;
        const RdScreenVtx s[2] = {vtx(gsW, x, 20 + 10 * k, (uint8_t)(20 * i + 9)),
                                  vtx(gsW, x + (int)gsW / 11, 180, (uint8_t)(20 * i + 9))};
        rd_texture(s_tex, RD_TEXFN_MODULATE, RD_TCC_RGBA);
        rd_screen_prims(RD_PRIM_SPRITES, s, 2, RD_SPACE_UI, 1, RD_KEY(3, (uint32_t)i, 0));
    }
    rd_select_list(12);
    RdPostParams pp;
    memset(&pp, 0, sizeof(pp));
    pp.src = scene;
    pp.dst = rd_target(RD_TARGET_DISPLAY);
    pp.rgba[0] = pp.rgba[1] = pp.rgba[2] = pp.rgba[3] = 0x80;
    rd_post(RD_POST_REDUCTION, &pp);
}

/* the frame open closes and is shown, as the window does it */
static void show(bool between)
{
    rd_end_frame(0);
    if (between) {
        (void)rd_present(1.0f);
    }
}

typedef struct {
    uint8_t px[OUT_W * OUT_H * 4];
} Out;

static void grab(Out *o, const char *what)
{
    uint32_t w = 0, h = 0;
    memset(o, 0, sizeof(*o));
    CHECK(rd_read_presented(o->px, &w, &h) && w == OUT_W && h == OUT_H, "%s: not read (%ux%u)",
          what, w, h);
}

static size_t differ(const Out *a, const Out *b)
{
    size_t n = 0;
    for (size_t i = 0; i < sizeof(a->px); i += 4) {
        n += memcmp(a->px + i, b->px + i, 4) != 0;
    }
    return n;
}

static Out s_before, s_flip, s_first, s_want;

static void layout(const char *name, bool toWide, bool between)
{
    const uint32_t wWas = toWide ? 512 : 688, wNew = toWide ? 688 : 512;
    RdSettings st;
    /* what a renderer that starts there shows for frame 3 */
    if (!start(wNew, toWide, 1.0f, between)) {
        CHECK(false, "%s: no start at the new state", name);
        return;
    }
    rd_begin_frame();
    record(3, wNew);
    show(between);
    grab(&s_want, name);
    rd_shutdown();

    CHECK(start(wWas, !toWide, 1.0f, between), "%s: no start", name);
    for (int k = 0; k < 2; k++) {
        rd_begin_frame();
        record(k, wWas);
        show(between);
    }
    grab(&s_before, name);
    rd_begin_frame();
    record(2, wWas); /* the game's step in which the row was pressed */
    settings(&st, toWide, 1.0f, between);
    rd_set_settings(&st);
    rd_reset_scene(wNew, GS_H);
    show(between);
    grab(&s_flip, name);
    CHECK(
        differ(&s_flip, &s_before) == 0u,
        "%s: a frame of the layout before the change was shown after it (%zu pixels of %d changed)",
        name, differ(&s_flip, &s_before), OUT_W * OUT_H);
    rd_begin_frame();
    record(3, wNew);
    show(between);
    grab(&s_first, name);
    CHECK(differ(&s_first, &s_before) > 1000u, "%s: the first picture after the change not shown",
          name);
    CHECK(differ(&s_first, &s_want) == 0u,
          "%s: the first picture after the change is not the new "
          "state's: %zu pixels differ",
          name, differ(&s_first, &s_want));
    rd_shutdown();
}

static void same(void)
{
    RdSettings st;
    CHECK(start(512, false, 1.0f, false), "same: no start");
    rd_begin_frame();
    record(0, 512);
    show(false);
    grab(&s_before, "same");
    rd_begin_frame();
    record(1, 512);
    settings(&st, false, 2.0f, false);
    rd_set_settings(&st);
    rd_reset_scene(512, GS_H);
    show(false);
    grab(&s_flip, "same");
    CHECK(differ(&s_flip, &s_before) > 1000u, "same: a change of the resolution alone left the "
                                              "picture of its step out");
    rd_shutdown();
}

static void shownAgain(void)
{
    /* 16:9 with another exact width than the options' own */
    static const RdFrameHead head = {.rgba = {8, 8, 8, 0x80},
                                     .gsW = 688,
                                     .gsH = GS_H,
                                     .aspect = 1.6f,
                                     .wExact = 614.4f,
                                     .clear = 1};
    RdSettings st;
    CHECK(start(688, true, 1.0f, false), "again: no start");
    rd_begin_frame();
    rd_frame_head(&head);
    record(1, 688);
    show(false);
    grab(&s_before, "again");
    CHECK(rd_present_again(), "again: not shown");
    grab(&s_flip, "again");
    CHECK(differ(&s_flip, &s_before) == 0u, "again: %zu pixels of the picture shown again differ",
          differ(&s_flip, &s_before));
    rd_begin_frame();
    record(2, 688);
    settings(&st, false, 1.0f, false);
    rd_set_settings(&st);
    rd_reset_scene(512, GS_H);
    show(false);
    CHECK(!rd_present_again(), "again: a picture of the layout before the change shown");
    rd_shutdown();
}

static int s_named;

static void named(const char *name)
{
    s_named += name != NULL;
}

/* the first row of the output with something lit in its middle, and the rows
   from there to the last */
static void extent(const uint8_t *px, uint32_t w, uint32_t h, uint32_t *at, uint32_t *n)
{
    uint32_t lo = h, hi = 0;
    for (uint32_t y = 0; y < h; y++) {
        const uint8_t *p = px + ((size_t)y * w + w / 2u) * 4u;
        if (p[0] || p[1] || p[2]) {
            lo = y < lo ? y : lo;
            hi = y;
        }
    }
    *at = lo;
    *n = hi >= lo ? hi - lo + 1u : 0u;
}

static void resized(void)
{
    RdSettings st;
    uint32_t w = 0, h = 0, at = 0, n = 0;
    uint8_t *px = malloc((size_t)OUT_W * OUT_H * 4u);
    settings(&st, true, 0.0f, false); /* the window's size */
    rd_set_layout_size(OUT_W, OUT_H);
    if (!px || !rd_init(688, GS_H, &st, NULL)) {
        CHECK(false, "resize: no start");
        free(px);
        return;
    }
    s_tex = white();
    (void)rd_fog_selftest();
    rd_begin_frame();
    record(1, 688);
    show(false);
    const uint32_t th = rd__target_rec(rd_target(RD_TARGET_SCENE).id)->th;
    rd_set_late_check_fn(named);
    s_named = 0;
    for (int i = 0; i < 6; i++) {
        const uint32_t ow = 600u - 40u * (uint32_t)i, oh = 340u - 20u * (uint32_t)i;
        rd_resize_output(ow, oh);
        CHECK(rd_present_again(), "resize: %ux%u: nothing shown", ow, oh);
        memset(px, 0, (size_t)OUT_W * OUT_H * 4u);
        CHECK(rd_read_presented(px, &w, &h) && w == ow && h == oh, "resize: read %ux%u of %ux%u", w,
              h, ow, oh);
        extent(px, w, h, &at, &n);
        CHECK(n * 10u >= oh * 9u, "resize: %ux%u: the picture is %u rows from row %u", ow, oh, n,
              at);
        rd_begin_frame();
        record(1, 688);
        show(false);
        CHECK(rd__target_rec(rd_target(RD_TARGET_SCENE).id)->th == th,
              "resize: the scene's size followed the output");
    }
    CHECK(s_named == 0, "resize: %d checks ran", s_named);
    st.outputWidth = 400;
    st.outputHeight = 240;
    rd_set_layout_size(400, 240);
    rd_set_settings(&st);
    rd_begin_frame();
    record(1, 688);
    show(false);
    CHECK(rd__target_rec(rd_target(RD_TARGET_SCENE).id)->th != th,
          "resize: the scene did not follow the settled size");
    rd_set_late_check_fn(NULL);
    rd_set_layout_size(0, 0);
    rd_shutdown();
    free(px);
}

static int turned(void)
{
    if (!start(512, true, 1.0f, false)) {
        return 77;
    }
    (void)rd_fog_selftest(); /* the start's checks: the present turned whole among them */
    const char *words = NULL;
    if (rd__turn_all_test_state(&words) != 1) {
        printf("SKIP: the present is not drawn turned whole here (%s)\n", words ? words : "?");
        rd_shutdown();
        return 77;
    }
    rd_begin_frame();
    record(1, 512);
    show(false);
    CHECK(rd__prerotate_twin_pending(), "the picture's turned image was not drawn");
    CHECK(rd_present_blank(), "no blank present");
    CHECK(rd__prerotate_twin_pending(),
          "a progress screen after a picture was not turned into the image: the window keeps the "
          "picture before it");
    grab(&s_flip, "turned");
    size_t lit = 0;
    for (size_t i = 0; i < sizeof(s_flip.px); i += 4) {
        lit += s_flip.px[i] || s_flip.px[i + 1] || s_flip.px[i + 2];
    }
    CHECK(lit == 0u, "the blank screen's image has %zu lit pixels", lit);
    rd_begin_frame();
    record(2, 512);
    show(false);
    grab(&s_first, "turned");
    CHECK(differ(&s_first, &s_flip) > 1000u, "no picture after the blank screen");
    rd_shutdown();
    return ico_check_summary("rd_display_shown_test turned");
}

int main(int argc, char **argv)
{
    if (argc > 1 && strcmp(argv[1], "turned") == 0) {
        return turned();
    }
    if (!start(512, false, 1.0f, false)) {
        printf("SKIP: no device\n");
        return 77;
    }
    rd_shutdown();
    layout("Enhanced to Original", false, false);
    layout("Original to Enhanced", true, false);
    layout("Enhanced to Original, pictures between", false, true);
    layout("Original to Enhanced, pictures between", true, true);
    same();
    shownAgain();
    resized();
    return ico_check_summary("rd_display_shown_test");
}
