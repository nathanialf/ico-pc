/*
 * port/input/test/remote_touch_test.c
 *
 * A release candidate's remote's fingers (remote_touch.h; the commands
 * finger and drag, port/platform/remote_cmd.h) on the CPU, no SDL: the
 * command's line read by the remote's own parser, its SPOTs placed on the
 * touch layout, its finger events into the touch mapper (touch.c) as
 * input_sdl.c puts them there, the mapper's pad into the pad host
 * (pad_host.c) and read by the game's scePadRead:
 * - every control placed by name on the layouts of the test phone (3040 x
 *   1440 at 560 dpi, with and without insets) and of a monitor, at every
 *   size: the mapper gives the place to that control (the button's pad
 *   bits, the stick, the look pad); L3 and R3 refused while their settings
 *   leave them out, placed once on; an Off control refused; a control whose
 *   middle another covers placed on a point of its own; pixels inside and
 *   past the window, fractions;
 * - drag look look:1,0 over 30 ticks, held 3: the camera stick as pushed
 *   grows tick by tick to 255,128 (the path ran: every tick read, the live
 *   pad), and the stick given is turned by Invert camera X and by Mirror in
 *   the four combinations (right, left, left, right); look:0,1 down with
 *   Invert camera Y off and on, Mirror both ways; after the lift the stick
 *   decays back to the centre;
 * - a remote finger on each button presses it in the game's read (the
 *   frame's active-low bytes) and lifts with it; one on R2 held while drag's
 *   finger drags the look pad right: R2 and the full stick in the same read;
 * - a pad script's frame: the camera stick given from the script, as
 *   written; no pad: none;
 * - the remote's finger ids apart from a screen's.
 */
#include <libpad.h>
#include <stdio.h>
#include <string.h>
#include "input.h"
#include "options.h"
#include "pad_script.h"
#include "remote_cmd.h"
#include "remote_touch.h"
#include "touch.h"

static int failures;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                           \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

/* the test phone (Pixel 4 XL: 3040 x 1440 pixels, 560 dpi, SDL's display
   scale 3.5 x Android's 160, window_host.c touch_env_build) and a monitor */
typedef struct Screen {
    const char *name;
    uint32_t w, h;
    float dpi;
    IcoTouchInsets in;
} Screen;

static const Screen kScreens[] = {
    {"phone", 3040, 1440, 560.0f, {0.0f, 0.0f, 0.0f, 0.0f}},
    {"phone with insets", 3040, 1440, 560.0f, {130.0f, 0.0f, 0.0f, 63.0f}},
    {"monitor", 1920, 1080, 96.0f, {0.0f, 0.0f, 0.0f, 0.0f}},
};

static IcoTouchLayout layout_of(const Screen *s, int size)
{
    IcoTouchEnv e;

    memset(&e, 0, sizeof(e));
    e.pxPerMm = ico_touch_px_per_mm(s->dpi);
    return ico_touch_layout_env(s->w, s->h, s->in, size, &e);
}

static IcoRemoteCmd parse(const char *line)
{
    IcoRemoteCmd c;
    char why[200];

    CHECK(ico_remote_parse_line(line, &c, why, sizeof(why)) == 1);
    return c;
}

static int place(const IcoTouchLayout *l, const char *spot, float *nx, float *ny, char *why,
                 size_t n)
{
    IcoRemoteSpot s;

    if (ico_remote_spot(spot, &s, why, n) != 0) {
        return -2;
    }
    return ico_remote_spot_place(l, &s, nx, ny, why, n);
}

/* ------------------------------------------------------------ the places */

static void places(void)
{
    char why[200];
    float nx, ny;

    for (size_t si = 0; si < sizeof(kScreens) / sizeof(kScreens[0]); si++) {
        for (int size = ICO_TOUCH_SMALL; size <= ICO_TOUCH_LARGE; size++) {
            for (int gated = 0; gated < 2; gated++) {
                IcoTouchLayout l;

                ico_touch_gate_set(gated ? ICO_YORDA_LOOK_HOLD : ICO_YORDA_LOOK_OFF, gated);
                l = layout_of(&kScreens[si], size);
                for (int c = 0; c < ICO_RSPOT_CTLS; c++) {
                    const char *name = ico_remote_spot_ctl_name(c);
                    const int left = (c == ICO_TOUCH_B_L3 || c == ICO_TOUCH_B_R3) && !gated;
                    const int r = place(&l, name, &nx, &ny, why, sizeof(why));
                    unsigned int pad = 0;
                    int role;

                    if (left) {
                        CHECK(r == -1 && strstr(why, "is Off in the touch layout") != NULL);
                        continue;
                    }
                    if (r != 0) {
                        fprintf(stderr, "  %s size %d: %s: %s\n", kScreens[si].name, size, name,
                                why);
                    }
                    CHECK(r == 0);
                    CHECK(nx >= 0.0f && nx <= 1.0f && ny >= 0.0f && ny <= 1.0f);
                    role = ico_remote_touch_role(&l, nx * (float)l.outW, ny * (float)l.outH, &pad);
                    if (c == ICO_RSPOT_STICK) {
                        CHECK(role == ICO_RT_STICK);
                    } else if (c == ICO_RSPOT_LOOK) {
                        CHECK(role == ICO_RT_LOOK);
                    } else {
                        CHECK(role == ICO_RT_BUTTON && pad == l.button[c].pad && pad != 0);
                    }
                }
                /* look:1,0 is the look pad's middle plus lookR across */
                {
                    float x0, y0, x1, y1;
                    CHECK(place(&l, "look", &x0, &y0, why, sizeof(why)) == 0);
                    CHECK(place(&l, "look:1,0", &x1, &y1, why, sizeof(why)) == 0);
                    CHECK(y1 == y0 && x1 > x0);
                    CHECK((x1 - x0) * (float)l.outW > l.lookR - 0.5f &&
                          (x1 - x0) * (float)l.outW < l.lookR + 0.5f);
                    CHECK(place(&l, "stick:0,-1", &x1, &y1, why, sizeof(why)) == 0);
                    CHECK(place(&l, "stick", &x0, &y0, why, sizeof(why)) == 0);
                    CHECK(x1 == x0 && (y0 - y1) * (float)l.outH > l.stickR - 0.5f &&
                          (y0 - y1) * (float)l.outH < l.stickR + 0.5f);
                }
            }
        }
    }
    ico_touch_gate_set(ICO_YORDA_LOOK_OFF, 0);

    /* pixels and fractions */
    {
        const IcoTouchLayout l = layout_of(&kScreens[0], ICO_TOUCH_MEDIUM);
        CHECK(place(&l, "3039,1439", &nx, &ny, why, sizeof(why)) == 0 && nx < 1.0f && nx > 0.999f &&
              ny < 1.0f && ny > 0.999f);
        CHECK(place(&l, "0,0", &nx, &ny, why, sizeof(why)) == 0 && nx > 0.0f && nx < 0.001f);
        CHECK(place(&l, "3040,0", &nx, &ny, why, sizeof(why)) == -1 &&
              strstr(why, "past the window (3040 x 1440 pixels)") != NULL);
        CHECK(place(&l, "0.25,0.75", &nx, &ny, why, sizeof(why)) == 0 && nx == 0.25f &&
              ny == 0.75f);
    }
    /* no layout yet: refused, but fractions need none */
    {
        IcoTouchLayout none;
        memset(&none, 0, sizeof(none));
        CHECK(place(&none, "look", &nx, &ny, why, sizeof(why)) == -1 &&
              strstr(why, "no touch layout yet") != NULL);
        CHECK(place(&none, "0.5,0.5", &nx, &ny, why, sizeof(why)) == 0);
    }
    /* an Off control (the layout editor's Off: active 0) refused */
    {
        IcoTouchLayout l = layout_of(&kScreens[0], ICO_TOUCH_MEDIUM);
        l.lookActive = 0;
        l.button[ICO_TOUCH_B_R2].active = 0;
        CHECK(place(&l, "look", &nx, &ny, why, sizeof(why)) == -1 &&
              strstr(why, "look is Off") != NULL);
        CHECK(place(&l, "r2", &nx, &ny, why, sizeof(why)) == -1 &&
              strstr(why, "r2 is Off") != NULL);
    }
    /* the look pad's middle covered by a button moved there: another point
       of the look pad, which the mapper gives to it */
    {
        IcoTouchLayout l = layout_of(&kScreens[0], ICO_TOUCH_MEDIUM);
        IcoTouchButton *b = &l.button[ICO_TOUCH_B_R1];
        const float cx = l.lookArea.x + 0.5f * l.lookArea.w,
                    cy = l.lookArea.y + 0.5f * l.lookArea.h;

        b->round = 0;
        b->rect.x = cx - 0.2f * l.lookArea.w;
        b->rect.y = cy - 0.2f * l.lookArea.h;
        b->rect.w = 0.4f * l.lookArea.w;
        b->rect.h = 0.4f * l.lookArea.h;
        CHECK(ico_remote_touch_role(&l, cx, cy, NULL) == ICO_RT_BUTTON);
        CHECK(place(&l, "look", &nx, &ny, why, sizeof(why)) == 0);
        CHECK(ico_remote_touch_role(&l, nx * (float)l.outW, ny * (float)l.outH, NULL) ==
              ICO_RT_LOOK);
        /* a button wholly under another (its every point the other's) */
        l.button[ICO_TOUCH_B_R2].rect = l.button[ICO_TOUCH_B_L2].rect;
        l.button[ICO_TOUCH_B_R2].round = l.button[ICO_TOUCH_B_L2].round;
        CHECK(place(&l, "r2", &nx, &ny, why, sizeof(why)) == -1 &&
              strstr(why, "another control covers it") != NULL);
    }
    /* the ids */
    CHECK(ico_remote_finger_is(ico_remote_finger_id(0)) &&
          ico_remote_finger_is(ico_remote_finger_id(9)));
    CHECK(ico_remote_finger_id(3) != ico_remote_finger_id(4));
    for (uint64_t id = 0; id < 4096; id++) {
        CHECK(!ico_remote_finger_is(id));
    }
}

/* ------------------------------------------------------------ the game */

static void pad_open(void)
{
    static unsigned char dma[256];

    ico_pad_script_clear();
    ico_input_set_live(1);
    ico_input_set_stick_fix(0);
    ico_input_set_mirror(0);
    CHECK(scePadInit(0) == 1 && scePadPortOpen(0, 0, dma) == 1);
    CHECK(scePadSetMainMode(0, 0, 1, 3) == 1);
    CHECK(scePadInfoMode(0, 0, 1, 0) == 7); /* analog: the sticks' bytes are sent */
}

/* one vsync and the game's read after it: the mapper stepped (Auto, no
   gamepad: input_sdl.c's touch_step on a phone), its pad set for port 0 */
static void vsync_read(IcoTouchState *t, const IcoTouchLayout *l, uint64_t now, unsigned char d[32])
{
    IcoVirtualPad v;

    memset(&v, 0, sizeof(v));
    CHECK(ico_touch_update(t, l, ICO_TOUCH_MODE_AUTO, 0, &v, now) == 1);
    ico_input_set_vpad(&v);
    memset(d, 0xEE, 32);
    CHECK(scePadRead(0, 0, d) == 32);
}

/* the buttons of a read (bytes 2 and 3, active low), active high */
static unsigned int read_buttons(const unsigned char d[32])
{
    return ~(((unsigned int)d[2] << 8) | d[3]) & 0xFFFFu;
}

/* the window's drag (window_remote.c drag_begin / drag_step) over the
   mapper: its finger down at the first place, moved each Main tick, at the
   end of the hold the stick read, then lifted; one read per tick.  Returns
   the stick given at the end; *pushed the stick as pushed */
static IcoCameraGiven drag(const IcoTouchLayout *l, IcoTouchState *t, const char *line,
                           unsigned int alsoHeld)
{
    const IcoRemoteCmd c = parse(line);
    float from[2], to[2], at[2], was[2];
    char why[200];
    unsigned char d[32];
    IcoCameraGiven g, prev;
    uint64_t now = 1000;
    unsigned long reads0;

    CHECK(c.verb == ICO_RV_DRAG);
    CHECK(ico_remote_spot_place(l, &c.spot[0], &from[0], &from[1], why, sizeof(why)) == 0);
    CHECK(ico_remote_spot_place(l, &c.spot[1], &to[0], &to[1], why, sizeof(why)) == 0);
    ico_touch_event(t, ico_remote_finger_id(0), from[0], from[1], ICO_TOUCH_DOWN, now);
    was[0] = from[0];
    was[1] = from[1];
    ico_input_camera_given(&prev);
    reads0 = prev.reads;
    for (unsigned tick = 0; tick < c.ticks + c.hold; tick++) {
        ico_remote_drag_at(from, to, c.ticks, tick, at);
        if (at[0] != was[0] || at[1] != was[1]) {
            ico_touch_event(t, ico_remote_finger_id(0), at[0], at[1], ICO_TOUCH_MOVE, now);
            was[0] = at[0];
            was[1] = at[1];
        }
        now += 16666666ull;
        vsync_read(t, l, now, d);
        ico_input_camera_given(&g);
        CHECK(g.from == 1 && g.reads == prev.reads + 1);
        /* the stick as pushed grows with the drag, never back */
        if (c.spot[1].x > 0.0f) {
            CHECK(g.pushedRx >= prev.pushedRx || tick == 0);
        }
        if (c.spot[1].y > 0.0f) {
            CHECK(g.pushedRy >= prev.pushedRy || tick == 0);
        }
        CHECK((read_buttons(d) & alsoHeld) == alsoHeld);
        CHECK(d[4] == g.rx && d[5] == g.ry); /* the bytes the game's camera reads */
        prev = g;
    }
    CHECK(g.reads == reads0 + c.ticks + c.hold);
    ico_touch_event(t, ico_remote_finger_id(0), to[0], to[1], ICO_TOUCH_UP, now);
    return g;
}

static void drags(void)
{
    static const struct {
        int mirror, invert;
        unsigned char rx; /* the stick given for a drag to the right */
    } kTable[4] = {
        {0, 0, 255}, /* as pushed */
        {0, 1, 0},   /* Invert camera left/right */
        {1, 0, 0},   /* Mirror negates x */
        {1, 1, 255}, /* both */
    };

    IcoBindings *live = ico_input_live_bindings();
    const IcoTouchLayout l = layout_of(&kScreens[0], ICO_TOUCH_MEDIUM);
    IcoTouchState t;
    IcoCameraGiven g;
    unsigned char d[32];

    pad_open();
    for (int i = 0; i < 4; i++) {
        live->camera_invert_x = kTable[i].invert;
        live->camera_invert_y = 0;
        ico_input_set_mirror(kTable[i].mirror);
        memset(&t, 0, sizeof(t));
        ico_touch_reset(&t, 1);
        g = drag(&l, &t, "1 drag look look:1,0 30 3", 0u);
        if (g.rx != kTable[i].rx) {
            fprintf(stderr, "  mirror %d invert %d: given %u,%u pushed %u,%u\n", kTable[i].mirror,
                    kTable[i].invert, g.rx, g.ry, g.pushedRx, g.pushedRy);
        }
        CHECK(g.pushedRx == 255 && g.pushedRy == 128);
        CHECK(g.rx == kTable[i].rx && g.ry == 128);
        CHECK(g.turned == (kTable[i].invert ? 1u : 0u) && g.mirror == kTable[i].mirror);
        /* lifted: the look decays back to the centre */
        for (int k = 0; k < 120; k++) {
            vsync_read(&t, &l, 5000000000ull + (uint64_t)k * 16666666ull, d);
        }
        ico_input_camera_given(&g);
        CHECK(g.pushedRx == 128 && g.pushedRy == 128 && g.rx == 128 && g.ry == 128);
    }
    /* down, with Invert camera up/down off and on, Mirror both ways */
    for (int mirror = 0; mirror < 2; mirror++) {
        for (int invy = 0; invy < 2; invy++) {
            live->camera_invert_x = 0;
            live->camera_invert_y = invy;
            ico_input_set_mirror(mirror);
            memset(&t, 0, sizeof(t));
            ico_touch_reset(&t, 1);
            g = drag(&l, &t, "2 drag look look:0,1 12 2", 0u);
            CHECK(g.pushedRx == 128 && g.pushedRy == 255);
            CHECK(g.rx == 128 && g.ry == (invy ? 0 : 255));
            CHECK(g.turned == (invy ? 2u : 0u));
        }
    }
    live->camera_invert_x = live->camera_invert_y = 0;
    ico_input_set_mirror(0);
}

static void buttons(void)
{
    const IcoTouchLayout l0 = layout_of(&kScreens[0], ICO_TOUCH_MEDIUM);
    IcoTouchLayout l;
    IcoTouchState t;
    unsigned char d[32];
    char why[200];

    pad_open();
    ico_touch_gate_set(ICO_YORDA_LOOK_HOLD, 1); /* L3 and R3 on the screen */
    l = layout_of(&kScreens[0], ICO_TOUCH_MEDIUM);
    for (int c = 0; c < ICO_TOUCH_BUTTONS; c++) {
        char line[64];
        IcoRemoteCmd cmd;
        float nx, ny;

        snprintf(line, sizeof(line), "3 finger 1 down %s", ico_remote_spot_ctl_name(c));
        cmd = parse(line);
        CHECK(cmd.verb == ICO_RV_FINGER && cmd.touch == ICO_RF_DOWN);
        CHECK(ico_remote_spot_place(&l, &cmd.spot[0], &nx, &ny, why, sizeof(why)) == 0);
        memset(&t, 0, sizeof(t));
        ico_touch_reset(&t, 1);
        ico_touch_event(&t, ico_remote_finger_id(1), nx, ny, cmd.touch, 10);
        vsync_read(&t, &l, 20, d);
        if (read_buttons(d) != l.button[c].pad) {
            fprintf(stderr, "  %s: read %#x, its pad %#x\n", ico_remote_spot_ctl_name(c),
                    read_buttons(d), l.button[c].pad);
        }
        CHECK(read_buttons(d) == l.button[c].pad);
        cmd = parse("4 finger 1 up");
        CHECK(cmd.touch == ICO_RF_UP);
        ico_touch_event(&t, ico_remote_finger_id(1), nx, ny, cmd.touch, 30);
        vsync_read(&t, &l, 40, d);
        /* L3 and R3 are kept for the game's next read (input.h
           ico_input_tap_hold): the device layer's hold is not run here */
        CHECK(read_buttons(d) == 0);
    }
    ico_touch_gate_set(ICO_YORDA_LOOK_OFF, 0);

    /* R2 held by finger 1 while drag's finger drags the look pad right */
    {
        IcoRemoteCmd cmd = parse("5 finger 1 down r2");
        IcoCameraGiven g;
        float nx, ny;

        CHECK(ico_remote_spot_place(&l0, &cmd.spot[0], &nx, &ny, why, sizeof(why)) == 0);
        memset(&t, 0, sizeof(t));
        ico_touch_reset(&t, 1);
        ico_touch_event(&t, ico_remote_finger_id(1), nx, ny, ICO_TOUCH_DOWN, 10);
        g = drag(&l0, &t, "6 drag look look:1,0 20", ICO_PAD_R2);
        CHECK(g.pushedRx == 255 && g.rx == 255 && g.ry == 128);
        CHECK(t.pressed == (1u << ICO_TOUCH_B_R2));
        ico_touch_event(&t, ico_remote_finger_id(1), nx, ny, ICO_TOUCH_UP, 2000000000ull);
        vsync_read(&t, &l0, 2100000000ull, d);
        CHECK(read_buttons(d) == 0);
    }
}

/* a pad script's frame: the camera stick as written, from the script */
static void script(void)
{
    IcoCameraGiven g;
    unsigned char d[32];
    const unsigned long r0 = ico_input_pad_reads(0);

    pad_open();
    ico_input_set_mirror(1);
    ico_input_live_bindings()->camera_invert_x = 1;
    CHECK(ico_pad_script_parse("0 0 128 128 255 40\n", "remote_touch_test") == 0);
    CHECK(scePadRead(0, 0, d) == 32);
    ico_input_camera_given(&g);
    CHECK(g.from == 2 && g.rx == 255 && g.ry == 40 && g.pushedRx == 255 && g.pushedRy == 40);
    CHECK(g.turned == 0 && g.mirror == 0 && g.reads == r0 + 1);
    ico_pad_script_clear();
    ico_input_set_live(0);
    CHECK(scePadRead(0, 0, d) == 0);
    ico_input_camera_given(&g);
    CHECK(g.from == 0);
    ico_input_live_bindings()->camera_invert_x = 0;
    ico_input_set_mirror(0);
}

int main(void)
{
    places();
    drags();
    buttons();
    script();
    if (failures) {
        fprintf(stderr, "remote_touch: %d failures\n", failures);
        return 1;
    }
    printf("remote_touch: ok\n");
    return 0;
}
