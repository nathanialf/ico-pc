/* rd_play_scale_test: the scales the start makes the renderer for are the ones
 * play has, to the last bit.  The host's thread rounds to nearest and makes
 * the renderer; the game's thread rounds toward zero and applies every change
 * after it.
 *
 *   bits      over the windows players have, at both frame heights, half and
 *             full rows: the scales, every named target's size, scale and left
 *             edge and a scene-sized temporary's, made on either thread, and
 *             made by the host's from the scales the game's worked out
 *   value     1080 rows over 448 lines are what the game's division gives
 *   mode      the thread's own mode is as it was after each
 *   pictures  (a device) one frame drawn after the start and the game's first
 *             frame size, and again after two other sizes: the same bytes, at
 *             full and half rows, half of an odd height among them, and where
 *             the memory left halves the scale; every draw mapped to the texel
 *             size its target's texture has; the hashes are printed (argv[1]
 *             "all": at every window of the list and both rows, to compare two builds by)
 *
 * CPU only but for the pictures, which are left out without a device. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fpenv.h"
#include "rd_internal.h"
#include "vk/rhi_vk.h"
#include "../../test/ico_check.h"

#define MAX_TARGETS 24

typedef struct Made {
    float req[2], scene[2], crop, ssaa;

    struct {
        uint32_t w, h, tw, th;
        float sx, sy, ox;
    } t[MAX_TARGETS];
} Made;

static void settings(RdSettings *st, uint32_t w, uint32_t h, int full)
{
    memset(st, 0, sizeof(*st));
    st->preset = RD_PRESET_ENHANCED;
    st->outputWidth = w;
    st->outputHeight = h;
    st->aspect = (float)w / (float)h; /* the window's, on the host's thread */
    if (st->aspect < 4.0f / 3.0f) {
        st->aspect = 4.0f / 3.0f;
    }
    st->fullHeightScene = (uint8_t)full;
    st->borderMask = 1;
}

/* the modes' control bits alone: the flags operations raise are not the mode */
static unsigned long long mode(void)
{
#if defined(__x86_64__)
    return ico_fpenv_raw() & ~0x3Full;
#else
    return ico_fpenv_raw();
#endif
}

static void take(Made *m, bool again)
{
    memset(m, 0, sizeof(*m));
    m->req[0] = g_rd.sceneReqSx;
    m->req[1] = g_rd.sceneReqSy;
    m->scene[0] = g_rd.sceneSx;
    m->scene[1] = g_rd.sceneSy;
    m->crop = g_rd.frameCropWe;
    m->ssaa = g_rd.ssaa;
    for (int i = 0; i <= RD_TARGET_COUNT && i < MAX_TARGETS; i++) {
        RdTargetRec t;
        if (i < RD_TARGET_COUNT) {
            t = g_rd.targets[i];
        } else {
            memset(&t, 0, sizeof(t));
            t.w = g_rd.gsW;
            t.h = g_rd.gsH;
        }
        if (again || i == RD_TARGET_COUNT) {
            rd__target_scale_of(&t, i < RD_TARGET_COUNT ? i : -1);
        }
        m->t[i].w = t.w;
        m->t[i].h = t.h;
        m->t[i].tw = t.tw;
        m->t[i].th = t.th;
        m->t[i].sx = t.sx;
        m->t[i].sy = t.sy;
        m->t[i].ox = t.ox;
    }
}

/* the renderer's sizes for these settings, on the thread whose mode is in force */
static void make(const RdSettings *st, uint32_t gsH)
{
    g_rd.settings = *st;
    g_rd.sceneReqSx = g_rd.sceneReqSy = 0.0f; /* every one a change */
    rd_reset_scene((uint32_t)ico_frame_width_for(st->aspect), gsH);
}

static const uint32_t kWin[][2] = {
    {1440, 1080}, {1920, 1080}, {3040, 1440}, {1500, 1080}, {810, 1080},  {1366, 768},
    {1280, 720},  {1280, 800},  {1024, 768},  {2364, 1080}, {2340, 1080}, {2400, 1080},
    {2556, 1179}, {2560, 1440}, {2560, 1600}, {3440, 1440}, {3840, 2160}, {3840, 1600},
    {5120, 1440}, {1600, 900},  {1680, 1050}, {900, 700},   {1001, 603},  {1437, 811},
    {1999, 1117}, {2880, 1800}, {2388, 1668}, {1111, 777},  {640, 480},   {1920, 1017},
};

static void bits(void)
{
    int half = 0, all = 0;
    for (size_t i = 0; i < sizeof(kWin) / sizeof(kWin[0]); i++) {
        for (int k = 0; k < 4; k++) {
            const uint32_t gsH = k & 1 ? 512u : 448u;
            RdSettings st;
            Made start, play, mixed;
            settings(&st, kWin[i][0], kWin[i][1], k >> 1);

            const unsigned long long host = mode();
            make(&st, gsH);
            const unsigned long long hostAfter = mode();
            take(&start, false);

            ico_fpenv_sim_enter();
            const unsigned long long sim = mode();
            make(&st, gsH);
            const unsigned long long simAfter = mode();
            ico_fpenv_host_enter();
            take(&play, false);
            take(&mixed, true); /* applySettings: the scales there, the targets here */

            CHECK(host == hostAfter && sim == simAfter && host != sim,
                  "%ux%u: the thread's mode changed: %llx -> %llx, %llx -> %llx", kWin[i][0],
                  kWin[i][1], host, hostAfter, sim, simAfter);
            all++;
            if (memcmp(&start, &play, sizeof(play)) != 0) {
                half++;
            }
            CHECK(memcmp(&start, &play, sizeof(play)) == 0,
                  "%ux%u, %u lines, %s rows: the start's scales are not play's: %.9g x %.9g, left "
                  "edge %.9g; %.9g x %.9g, %.9g",
                  kWin[i][0], kWin[i][1], gsH, k >> 1 ? "full" : "half", (double)start.scene[0],
                  (double)start.scene[1], (double)start.t[RD_TARGET_SCENE].ox,
                  (double)play.scene[0], (double)play.scene[1], (double)play.t[RD_TARGET_SCENE].ox);
            CHECK(memcmp(&mixed, &play, sizeof(play)) == 0,
                  "%ux%u, %u lines, %s rows: a target is made otherwise by the host's thread: "
                  "DISPLAY %ux%u, by the game's %ux%u",
                  kWin[i][0], kWin[i][1], gsH, k >> 1 ? "full" : "half",
                  mixed.t[RD_TARGET_DISPLAY].tw, mixed.t[RD_TARGET_DISPLAY].th,
                  play.t[RD_TARGET_DISPLAY].tw, play.t[RD_TARGET_DISPLAY].th);
        }
    }
    printf("play_scale: %d of %d windows differ\n", half, all);
}

static void value(void)
{
    volatile float rows = 1080.0f, lines = 448.0f;
    RdSettings st;
    const float nearest = rows / lines;
    ico_fpenv_sim_enter();
    const volatile float game = rows / lines;
    ico_fpenv_host_enter();
    settings(&st, 1440, 1080, 0);
    make(&st, 448);
    CHECK(game != nearest, "1080 / 448 is the same in both roundings");
    CHECK(g_rd.sceneSy == game, "1080 rows over 448 lines: %.9g, the game's division %.9g",
          (double)g_rd.sceneSy, (double)game);
}

/* ---------------------------------------------------------------- pictures */

static void hostCall(void (*fn)(void *), void *arg)
{
    ico_fpenv_host_enter(); /* port/platform/sched.c run_host_call */
    fn(arg);
    ico_fpenv_sim_enter();
}

static RdTex s_tex;

static RdScreenVtx vtx(uint32_t gsW, uint32_t gsH, int x, int y, uint32_t z, float s, float t,
                       uint32_t c)
{
    RdScreenVtx v;
    memset(&v, 0, sizeof(v));
    v.x = (int32_t)(2048 - gsW / 2) * 16 + x;
    v.y = (int32_t)(2048 - gsH / 2) * 16 + y;
    v.z = z;
    v.s = s;
    v.t = t;
    v.q = 1.0f;
    v.rgba[0] = (uint8_t)c;
    v.rgba[1] = (uint8_t)(c >> 8);
    v.rgba[2] = (uint8_t)(c >> 16);
    v.rgba[3] = 0x60;
    return v;
}

static void frame(uint32_t gsW, uint32_t gsH)
{
    static const uint8_t bg[4] = {16, 24, 32, 0x80};
    const RdTarget scene = rd_target(RD_TARGET_SCENE);
    const int w = (int)gsW, h = (int)gsH;

    rd_begin_frame();
    rd_select_list(0);
    rd_set_target(scene, scene, gsW, gsH, RD_TARGET_OFFSET);
    rd_clear_target(scene, bg, 1, 0);
    rd_test_gs(0x50000);
    rd_blend(RD_BLEND_LERP_AS, 0x80, 1);
    rd_sampler_filter(RD_FILTER_LINEAR, RD_FILTER_LINEAR);
    rd_texture(s_tex, RD_TEXFN_MODULATE, RD_TCC_RGBA);
    for (int i = 0; i < 40; i++) { /* edges at every sixteenth, over the whole width */
        RdScreenVtx s[8];
        for (int k = 0; k < 8; k++) {
            s[k] = vtx(gsW, gsH, (i * 97) % (w * 16) + (k / 2) * 611 + (k & 1) * 53,
                       (i * 1511) % (h * 12) + (k & 1) * 1303 + k * 7, 0x1000000u + (uint32_t)i,
                       (float)k / 3.0f, (float)(k & 1) * 1.7f, 0x406080u + (uint32_t)(i * 0x30507));
        }
        rd_screen_prims(RD_PRIM_TRIANGLE_STRIP, s, 8, RD_SPACE_WORLD, 0, RD_KEY(2, (uint32_t)i, 0));
    }
    rd_select_list(11);
    rd_set_target(scene, scene, gsW, gsH, RD_TARGET_OFFSET);
    rd_test_gs(0x30000);
    for (int i = 0; i < 24; i++) {
        const int x = i * w / 24 * 16 + i, y = (i * 37 % h) * 16 + i;
        RdScreenVtx s[2] = {
            vtx(gsW, gsH, x, y, 0xFFFFFFFFu, 0.0f, 0.0f, 0x808080u),
            vtx(gsW, gsH, x + 700, y + 500, 0xFFFFFFFFu, 64.0f * 16.0f, 64.0f * 16.0f, 0x808080u)};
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
    rd_end_frame(0);
}

#define PX_CAP ((size_t)5200 * 2200 * 4)

static uint64_t hashOf(const uint8_t *p, uint32_t w, uint32_t h)
{
    uint64_t x = 0xcbf29ce484222325ull;
    for (size_t i = 0; i < (size_t)w * h * 4u; i++) {
        x = (x ^ p[i]) * 0x100000001b3ull;
    }
    return x;
}

typedef struct Shot {
    uint64_t scene, display, present;
} Shot;

static bool shoot(uint8_t *px, Shot *s)
{
    uint32_t w = 0, h = 0;
    ico_fpenv_host_enter();
    bool ok = rd__read_target(rd_target(RD_TARGET_SCENE), px, PX_CAP, &w, &h);
    s->scene = ok ? hashOf(px, w, h) : 0;
    ok = ok && rd__read_target(rd_target(RD_TARGET_DISPLAY), px, PX_CAP, &w, &h);
    s->display = ok ? hashOf(px, w, h) : 0;
    ok = ok && rd__read_present(px, PX_CAP, &w, &h);
    s->present = ok ? hashOf(px, w, h) : 0;
    ico_fpenv_sim_enter();
    return ok;
}

/* a window's new size as the window hands it over and the game's flip takes it */
static void resize(uint32_t w, uint32_t h, int full)
{
    RdSettings st;
    ico_fpenv_host_enter();
    settings(&st, w, h, full);
    rd_set_settings(&st);
    ico_fpenv_sim_enter();
    rd_reset_scene((uint32_t)ico_frame_width_for(st.aspect), 448);
}

static void said(const char *when, uint32_t w, uint32_t h, int full, const Shot *s)
{
    const RdTargetRec *d = rd__target_rec(rd_target(RD_TARGET_DISPLAY).id);
    printf("picture %ux%u %s rows, %s (scale %.9g x %.9g, DISPLAY %ux%u): scene %016llx display "
           "%016llx present %016llx\n",
           w, h, full ? "full" : "half", when, (double)g_rd.sceneSx, (double)g_rd.sceneSy, d->tw,
           d->th, (unsigned long long)s->scene, (unsigned long long)s->display,
           (unsigned long long)s->present);
}

static bool s_halvedSeen; /* the last one's scale was lowered */

static bool pictures(uint32_t w, uint32_t h, int full)
{
    static uint8_t noise[64 * 64 * 4];
    RdSettings st;
    settings(&st, w, h, full);
    const uint32_t gsW = (uint32_t)ico_frame_width_for(st.aspect);
    if (!rd_init(gsW, 448, &st, NULL)) {
        return false;
    }
    uint8_t *px = malloc(PX_CAP);
    for (int i = 0; i < 64 * 64 * 4; i++) {
        noise[i] = (uint8_t)(((uint32_t)i * 2654435761u) >> 24);
    }
    s_tex = rd_create_texture(64, 64, noise, RD_TEXA_80_80, "play scale");
    rd_set_host_call(hostCall);
    ico_fpenv_sim_enter();
    rd_reset_scene(gsW, 448); /* the game's first frame */
    const uint32_t off = rd__frame_map_off();
    Shot a, b;
    frame(gsW, 448);
    frame(gsW, 448);
    CHECK(px && shoot(px, &a), "%ux%u: no readback", w, h);
    said("after the start", w, h, full, &a);
    resize(640, 480, full);
    frame(512, 448);
    resize(w, h, full);
    frame(gsW, 448);
    frame(gsW, 448);
    CHECK(px && shoot(px, &b), "%ux%u: no second readback", w, h);
    said("chosen again", w, h, full, &b);
    s_halvedSeen = g_rd.sceneFellBack;
    CHECK(memcmp(&a, &b, sizeof(a)) == 0,
          "%ux%u, %s rows: the picture after the start is not the one the size has when it is "
          "chosen again",
          w, h, full ? "full" : "half");
    CHECK(rd__frame_map_off() == off,
          "%ux%u, %s rows: %u times a target's draws were mapped for another texel size than its "
          "texture's",
          w, h, full ? "full" : "half", rd__frame_map_off() - off);
    ico_fpenv_host_enter();
    rd_set_host_call(NULL);
    rd_shutdown();
    free(px);
    return true;
}

/* the scale halved because its textures do not fit: half of 1243 rows is a
   tie at full rows, SCENE's too */
static void halved(void)
{
    vkr_test_fail_texels_above(2200u * 1243u); /* the targets are two texels wider */
    if (pictures(2200, 1243, 1)) {
        CHECK(s_halvedSeen, "2200x1243: the scale was not halved");
    }
    vkr_test_fail_texels_above(0);
}

int main(int argc, char **argv)
{
    _Static_assert(RD_TARGET_COUNT < MAX_TARGETS, "MAX_TARGETS");
    const bool every = argc > 1 && strcmp(argv[1], "all") == 0;
    setvbuf(stdout, NULL, _IONBF, 0); /* whole lines beside the log's */
    ico_fpenv_host_enter();
    if (!rd__init_record_only(512, 448)) {
        printf("FAIL rd__init_record_only\n");
        return 1;
    }
    bits();
    value();
    rd_shutdown();
    bool device = true;
    if (every) {
        for (size_t i = 0; device && i < 2u * sizeof(kWin) / sizeof(kWin[0]); i++) {
            device = pictures(kWin[i / 2u][0], kWin[i / 2u][1], (int)(i & 1u));
        }
    } else {
        device = pictures(1440, 1080, 1) && pictures(1437, 811, 1) && pictures(900, 700, 0) &&
                 pictures(1437, 811, 0) && pictures(1001, 603, 0) && pictures(1999, 1117, 0);
    }
    if (!device) {
        printf("play_scale: the pictures left out: no device\n");
    } else if (rhi_backend() == RHI_BACKEND_VULKAN) {
        halved(); /* the hook is the Vulkan backend's */
    }
    return ico_check_summary("rd_play_scale_test");
}
