/* rd_filter_test.c: the draw filter (rd.h rd_set_draw_filter) on synthetic
 * keys, recorded without a device (rd__init_record_only):
 *   - off (the default and after rd_set_draw_filter(false, ...)): every draw
 *     is recorded;
 *   - on: a world draw (screen prims in RD_SPACE_WORLD, also through a
 *     space override, world prims, shadow strips and triangles, grids) is
 *     recorded only when its key's object is in the set, whatever its part
 *     and ordinal; key 0 is not; UI and full-screen prims always are;
 *   - open: every world draw is recorded and its object joins the set, so
 *     the same object's draws pass once the window closes; key 0 is
 *     recorded but learns nothing;
 *   - rd_draw_filter_keeps agrees and learns nothing.
 * Exit 0, 1 on a mismatch. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rd_internal.h"
#include "rd_mesh.h"

static int failures;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

static const char kObjA, kObjB, kObjC, kObjD, kObjE;

static void screen(RdSpace space, RdKey key)
{
    RdScreenVtx v[2];
    memset(v, 0, sizeof(v));
    v[1].x = v[1].y = 160;
    v[0].q = v[1].q = 1.0f;
    rd_screen_prims(RD_PRIM_SPRITES, v, 2, space, 0, key);
}

static void worldPrims(RdKey key)
{
    RdWorldVtx v[2];
    float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    memset(v, 0, sizeof(v));
    rd_world_prims(RD_PRIM_LINES, v, 2, m, key);
}

static void shadowStrip(RdKey key)
{
    float v[3][4];
    memset(v, 0, sizeof(v));
    rd_shadow_strip((const float (*)[4])v, 3, 1.0f, key);
}

static void shadowTris(RdKey key)
{
    RdScreenVtx v[3];
    int8_t sign[1] = {1};
    memset(v, 0, sizeof(v));
    rd_shadow_tris(v, sign, 1, key);
}

static void grid(RdKey key)
{
    static float qw[3 * RD_VU_QW_GRID + 4][4];
    RdVuGridDraw d;
    memset(&d, 0, sizeof(d));
    d.qw = (const float (*)[4])qw;
    d.strips = 1;
    d.stripLen = 3;
    d.code = 20;
    rd_draw_vu_grid(&d, key);
}

/* the draws of the open frame's current list with this key */
static int count(RdKey key)
{
    const RdFrame *f = rd__rec_frame();
    const int l = rd_current_list();
    int n = 0;
    for (uint32_t i = 0; f && i < f->lists[l].count; i++) {
        const RdCmd *c = &f->lists[l].cmds[i];
        if (!rd__cmd_is_state(c->type) && c->keyLo == (uint32_t)key &&
            c->keyHi == (uint32_t)(key >> 32)) {
            n++;
        }
    }
    return n;
}

/* every kind of world draw once with key: how many were recorded */
static int worldDraws(RdKey key)
{
    const int before = count(key);
    screen(RD_SPACE_WORLD, key);
    worldPrims(key);
    shadowStrip(key);
    shadowTris(key);
    grid(key);
    return count(key) - before;
}

static int s_asked0;

static bool hideB(const void *obj, RdSpace space)
{
    (void)space;
    s_asked0 += obj == NULL;
    return obj == (const void *)&kObjB;
}

int main(void)
{
    /* the PS2's region rule ([dev] region_rule = ps2): this test's
       pictures and counts are its drops' (the camera rule's are vu1's,
       rd_native's and rd_region_camera_ab's) */
#ifdef _WIN32
    _putenv_s("ICO_RD_REGION_RULE", "ps2");
#else
    setenv("ICO_RD_REGION_RULE", "ps2", 1);
#endif
    rd__set_not_implemented_fatal(true); /* a stub command replayed stops the test */
    if (!rd__init_record_only(512, 512)) {
        printf("rd_filter_test: no context\n");
        return 1;
    }
    const RdKey a0 = RD_KEY(&kObjA, 0, 0), a1 = RD_KEY(&kObjA, 3, 17);
    const RdKey b0 = RD_KEY(&kObjB, 0, 0), c0 = RD_KEY(&kObjC, 2, 5), c1 = RD_KEY(&kObjC, 7, 1);

    rd_begin_frame();
    rd_select_list(3);
    CHECK(worldDraws(b0) == 5, "off: every world draw recorded");
    CHECK(rd_draw_filter_keeps(b0) && rd_draw_filter_keeps(0), "off: everything kept");

    const void *own[1] = {&kObjA};
    rd_set_draw_filter(true, own, 1);
    CHECK(worldDraws(a0) == 5, "on: the object's draws recorded");
    CHECK(worldDraws(a1) == 5, "on: another part and ordinal of the object recorded");
    CHECK(worldDraws(b0) == 0, "on: another object's world draws left out");
    CHECK(worldDraws(0) == 0, "on: key 0's world draws left out");
    const RdKey d0 = RD_KEY(&kObjD, 0, 0), e0 = RD_KEY(&kObjE, 0, 0);
    screen(RD_SPACE_UI, d0);
    screen(RD_SPACE_FULLFRAME, e0);
    CHECK(count(d0) == 1 && count(e0) == 1, "on: UI and full-screen prims recorded");
    int prev = rd_set_space_override(RD_SPACE_WORLD);
    screen(RD_SPACE_UI, d0);
    rd_set_space_override(prev);
    CHECK(count(d0) == 1, "on: a UI prim drawn as world space left out");
    CHECK(rd_draw_filter_keeps(a1) && !rd_draw_filter_keeps(b0) && !rd_draw_filter_keeps(c0),
          "on: rd_draw_filter_keeps");

    rd_draw_filter_open(true);
    CHECK(rd_draw_filter_keeps(c0), "open: everything kept");
    CHECK(worldDraws(c0) == 5, "open: an unknown object recorded");
    CHECK(worldDraws(0) == 5, "open: key 0 recorded");
    rd_draw_filter_open(false);
    CHECK(worldDraws(c1) == 5, "closed: the learned object's draws recorded");
    CHECK(worldDraws(0) == 0, "closed: key 0 learned nothing");
    CHECK(worldDraws(b0) == 0, "closed: another object still left out");

    rd_set_draw_filter(true, NULL, 0);
    CHECK(worldDraws(a0) == 0 && worldDraws(c0) == 0, "on again: the set emptied");
    rd_draw_filter_open(true);
    rd_set_draw_filter(false, NULL, 0);
    CHECK(worldDraws(b0) == 5, "off: every world draw recorded again");
    rd_draw_filter_open(true);
    rd_set_draw_filter(true, own, 1);
    CHECK(worldDraws(c0) == 0, "rd_set_draw_filter closes the window");
    rd_set_draw_filter(false, NULL, 0);

    /* the menus' sprites left out (rd_set_screen_hide_fn): list 11, UI and
       full-screen, by the key's object */
    rd_set_screen_hide_fn(hideB);
    rd_select_list(11);
    screen(RD_SPACE_UI, b0);
    screen(RD_SPACE_FULLFRAME, b0);
    screen(RD_SPACE_UI, c0);
    CHECK(count(b0) == 0 && count(c0) == 1, "hidden: that object's sprites alone (%d, %d)",
          count(b0), count(c0));
    screen(RD_SPACE_UI, 0);
    CHECK(count(0) == 1 && s_asked0 == 0, "a sprite without a key is not asked about");
    rd_set_screen_hide_fn(NULL);
    screen(RD_SPACE_UI, b0);
    CHECK(count(b0) == 1, "and recorded again");
    rd_set_screen_hide_fn(hideB);
    rd_select_list(3);
    {
        const int n = count(b0);
        screen(RD_SPACE_UI, b0);
        CHECK(count(b0) == n + 1, "another list's stay");
    }
    rd_set_screen_hide_fn(NULL);
    rd_end_frame(0);
    rd_shutdown();
    if (failures == 0) {
        printf("rd_filter_test: ok\n");
    }
    return failures ? 1 : 0;
}
