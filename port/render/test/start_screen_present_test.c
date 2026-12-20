/* start_screen_present_test: the start-up screen drawn by the renderer
 * (port/platform/start_screen_draw.h) through rd_present_blank, its
 * presented output read back (rd_read_presented):
 *
 *   start     at 800x600 (4:3) and at 1280x576 (20:9) with a safe-area
 *             inset at the left and the bottom, the bar at a half: the
 *             overlay drew exactly the rectangles start_screen_rects gives
 *             for that layout (the ones the shaderless OpenGL screen
 *             clears), every pixel of the fill its colour and of the rest
 *             of the track its colour; the word "ICO" lit inside the
 *             centre box (light pixels there); no other pixel lit anywhere
 *   picture   a 64 x 16 white picture offered (start_screen_offer_picture):
 *             drawn in place of the word, filling the place
 *             start_screen_picture_rect gives it, nothing lit outside it
 *             and the bar
 *   offered   a picture offered from another thread (the title letters'
 *             worker's way, port/platform/start_letters.c): drawn at the
 *             place start_screen_picture_rect gives it at the next present
 *   fade      with the draw's clock: a picture new after the word drawn at
 *             half its weight (start_screen_fade) half of
 *             START_PICTURE_FADE_NS in (lit, none of it white), and whole
 *             at the fade's end
 *   lines     a line under the centre: lit inside its box only
 *   symbol    the music's speaker shown, On and Off: lit inside its box
 *             (StartLayout.symbol) and no pixel lit beside it: the screen
 *             has no volume control
 *   change    the change's look ("Changing the display"): the title lit
 *             inside the title box, its own bar, no word in the centre
 *             above and below the title box
 *
 * Exit 77 without a device.  Run time on lavapipe: about a second. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "font.h"
#include "ico_thread.h"
#include "rd.h"
#include "start_screen.h"
#include "start_screen_draw.h"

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

static int inRect(int x, int y, StartRectI r)
{
    return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

static int lit(const uint8_t *p)
{
    return p[0] > 2 || p[1] > 2 || p[2] > 2;
}

static int sameRgb(const uint8_t *p, int colour)
{
    const uint8_t *c = start_screen_rgb[colour];
    return abs(p[0] - c[0]) <= 2 && abs(p[1] - c[1]) <= 2 && abs(p[2] - c[2]) <= 2;
}

static int start(uint32_t w, uint32_t h)
{
    RdSettings s;
    memset(&s, 0, sizeof(s));
    s.preset = RD_PRESET_ORIGINAL;
    s.sceneScale = 1.0f;
    s.outputWidth = w;
    s.outputHeight = h;
    s.aspect = 4.0f / 3.0f;
    return rd_init(640, 448, &s, NULL) ? 1 : 0;
}

/* one present of v; the output into px (w x h) */
static int present(StartView *v, uint8_t *px, uint32_t w, uint32_t h)
{
    uint32_t ow = 0, oh = 0;
    start_screen_draw_prepare();
    rd_set_present_overlay(start_screen_overlay, v);
    const int ok = rd_present_blank() && rd_read_presented(px, &ow, &oh) && ow == w && oh == h;
    rd_set_present_overlay(NULL, NULL);
    CHECK(ok, "the %ux%u output presented and read", w, h);
    return ok;
}

/* the bar's pixels against the rectangles; returns the lit pixels outside
   allowed[0..n) and the bar */
static unsigned checkBar(const uint8_t *px, uint32_t w, uint32_t h, const StartLayout *L,
                         double fraction, const StartRectI *allowed, int n, unsigned *litIn)
{
    StartRect want[4], got[8];
    const int nw = start_screen_rects(L, fraction, want, 4);
    const int ng = start_screen_draw_last_rects(got, 8);
    unsigned bad = 0, outside = 0;
    CHECK(nw == ng && memcmp(want, got, sizeof(StartRect) * (size_t)nw) == 0,
          "the overlay drew the layout's %d rectangles (%d)", nw, ng);
    const StartRectI fill = nw > 1 ? want[1].r : (StartRectI){0, 0, 0, 0};
    for (int i = 0; i < n; i++) {
        litIn[i] = 0;
    }
    for (uint32_t y = 0; y < h; y++) {
        for (uint32_t x = 0; x < w; x++) {
            const uint8_t *p = &px[((size_t)y * w + x) * 4];
            if (inRect((int)x, (int)y, fill)) {
                bad += !sameRgb(p, START_COL_FILL);
                continue;
            }
            if (inRect((int)x, (int)y, L->bar)) {
                bad += !sameRgb(p, START_COL_TRACK);
                continue;
            }
            int in = 0;
            for (int i = 0; i < n; i++) {
                if (inRect((int)x, (int)y, allowed[i])) {
                    litIn[i] += lit(p);
                    in = 1;
                }
            }
            if (!in) {
                outside += lit(p);
            }
        }
    }
    CHECK(bad == 0, "%u pixels of the bar are not its colours", bad);
    return outside;
}

static void startCase(uint32_t w, uint32_t h, const StartInsets *in)
{
    const size_t n = (size_t)w * h * 4;
    uint8_t *px = malloc(n);
    StartView v;
    StartLayout L;
    unsigned litIn[2], outside;
    if (px == NULL) {
        CHECK(0, "memory");
        return;
    }
    memset(&v, 0, sizeof(v));
    v.mode = START_MODE_START;
    v.fraction = 0.5;
    if (in != NULL) {
        v.insets = *in;
    }
    start_screen_layout((int)w, (int)h, in, &L);
    CHECK(L.bar.y + L.bar.h <= (int)h - (in ? in->bottom : 0) && L.bar.x >= (in ? in->left : 0),
          "%ux%u: the bar inside the safe area", w, h);
    /* the word */
    if (present(&v, px, w, h)) {
        outside = checkBar(px, w, h, &L, 0.5, &L.centre, 1, litIn);
        CHECK(!start_screen_draw_last_picture(), "%ux%u: the word, no picture", w, h);
        CHECK(litIn[0] > (unsigned)(L.centre.w * L.centre.h) / 50u,
              "%ux%u: the word lit in the centre box (%u pixels)", w, h, litIn[0]);
        CHECK(outside == 0, "%ux%u: %u pixels lit outside the bar and the centre", w, h, outside);
    }
    /* a line under the centre */
    v.lines[0] = "Copying the disc image";
    v.nLines = 1;
    if (present(&v, px, w, h)) {
        const StartRectI boxes[2] = {L.centre, start_screen_line_box(&L, 0)};
        outside = checkBar(px, w, h, &L, 0.5, boxes, 2, litIn);
        CHECK(litIn[1] > 20u, "%ux%u: the line lit in its box (%u)", w, h, litIn[1]);
        CHECK(outside == 0, "%ux%u: %u pixels lit outside the bar, the centre and the line", w, h,
              outside);
    }
    v.nLines = 0;
    /* the music's speaker, On and Off: lit inside its box, and nothing
       beside it (the screen has no volume control: no pixel lit outside
       the bar, the centre and the speaker's box) */
    for (int on = 1; on >= 0; on--) {
        v.symbolShown = 1;
        v.symbolOn = on;
        v.symbolLevel = 1.0f;
        if (present(&v, px, w, h)) {
            const StartRectI boxes[2] = {L.centre, L.symbol};
            outside = checkBar(px, w, h, &L, 0.5, boxes, 2, litIn);
            CHECK(litIn[1] > (unsigned)(L.symbol.w * L.symbol.h) / 10u,
                  "%ux%u: the speaker (%s) lit in its box (%u pixels)", w, h, on ? "On" : "Off",
                  litIn[1]);
            CHECK(outside == 0,
                  "%ux%u: %u pixels lit outside the bar, the centre and the speaker (%s)", w, h,
                  outside, on ? "On" : "Off");
        }
    }
    v.symbolShown = 0;
    /* the picture in place of the word */
    StartPicture *pic = malloc(sizeof(*pic));
    if (pic != NULL) {
        pic->w = 64;
        pic->h = 16;
        pic->rgba = malloc(64 * 16 * 4);
        if (pic->rgba != NULL) {
            memset(pic->rgba, 255, 64 * 16 * 4);
        }
        start_screen_offer_picture(pic);
    }
    if (present(&v, px, w, h)) {
        const StartRectI r = start_screen_picture_rect(&L, 64, 16);
        /* one pixel in from the edges: the filtered border */
        const StartRectI core = {r.x + 1, r.y + 1, r.w - 2, r.h - 2};
        outside = checkBar(px, w, h, &L, 0.5, &r, 1, litIn);
        CHECK(start_screen_draw_last_picture(), "%ux%u: the picture drawn", w, h);
        unsigned white = 0;
        for (int y = core.y; y < core.y + core.h; y++) {
            for (int x = core.x; x < core.x + core.w; x++) {
                const uint8_t *p = &px[((size_t)y * w + (size_t)x) * 4];
                white += p[0] > 240 && p[1] > 240 && p[2] > 240;
            }
        }
        CHECK(white == (unsigned)(core.w * core.h), "%ux%u: the picture's place white (%u of %d)",
              w, h, white, core.w * core.h);
        CHECK(outside == 0, "%ux%u: %u pixels lit outside the bar and the picture", w, h, outside);
    }
    start_screen_drop_picture();
    start_screen_draw_prepare(); /* the texture freed with the picture gone */
    free(px);
}

/* a white w x h picture, offered on another thread */
static void offerWhite(void *arg)
{
    const uint32_t *wh = arg;
    StartPicture *pic = malloc(sizeof(*pic));

    if (pic == NULL) {
        return;
    }
    pic->w = wh[0];
    pic->h = wh[1];
    pic->rgba = malloc((size_t)wh[0] * wh[1] * 4u);
    if (pic->rgba != NULL) {
        memset(pic->rgba, 255, (size_t)wh[0] * wh[1] * 4u);
    }
    start_screen_offer_picture(pic);
}

/* the pixels of r's core (one in from the edges) brighter than lo and at
   most hi in every channel */
static unsigned countIn(const uint8_t *px, uint32_t w, StartRectI r, int lo, int hi)
{
    unsigned n = 0;

    for (int y = r.y + 1; y < r.y + r.h - 1; y++) {
        for (int x = r.x + 1; x < r.x + r.w - 1; x++) {
            const uint8_t *p = &px[((size_t)y * w + (size_t)x) * 4];
            n += p[0] > lo && p[1] > lo && p[2] > lo && p[0] <= hi && p[1] <= hi && p[2] <= hi;
        }
    }
    return n;
}

/* the picture from another thread, then the fade with the draw's clock */
static void offeredCase(uint32_t w, uint32_t h)
{
    const size_t n = (size_t)w * h * 4;
    uint8_t *px = malloc(n);
    const uint32_t wh[2] = {96, 24};
    const uint64_t t0 = 4000000000ull;
    StartView v;
    StartLayout L;
    IcoThread *t;
    if (px == NULL) {
        CHECK(0, "memory");
        return;
    }
    memset(&v, 0, sizeof(v));
    v.mode = START_MODE_START;
    v.fraction = 0.5;
    start_screen_layout((int)w, (int)h, NULL, &L);
    const StartRectI r = start_screen_picture_rect(&L, wh[0], wh[1]);
    const unsigned core = (unsigned)((r.w - 2) * (r.h - 2));
    /* offered: no clock, drawn whole at the next present */
    t = ico_thread_create(offerWhite, (void *)wh);
    CHECK(t != NULL, "offered: the thread");
    if (t != NULL) {
        ico_thread_join(t);
    }
    if (present(&v, px, w, h)) {
        CHECK(start_screen_draw_last_picture() && start_screen_draw_last_weight() == 1.0,
              "offered: the picture drawn whole (%g)", start_screen_draw_last_weight());
        const unsigned white = countIn(px, w, r, 240, 255);
        CHECK(white == core, "offered: white at its place (%u of %u)", white, core);
    }
    start_screen_drop_picture();
    /* the fade: the word at t0, a picture offered, a quarter in, the end */
    v.nowNs = t0;
    if (present(&v, px, w, h)) {
        CHECK(!start_screen_draw_last_picture() && start_screen_draw_last_weight() == 0.0,
              "fade: the word first");
    }
    t = ico_thread_create(offerWhite, (void *)wh);
    if (t != NULL) {
        ico_thread_join(t);
    }
    v.nowNs = t0 + 1000000ull;
    (void)present(&v, px, w, h); /* the fade's first draw: weight 0 */
    CHECK(start_screen_draw_last_weight() == 0.0, "fade: from 0 (%g)",
          start_screen_draw_last_weight());
    v.nowNs = t0 + 1000000ull + START_PICTURE_FADE_NS / 2;
    if (present(&v, px, w, h)) {
        const double wt = start_screen_draw_last_weight();
        /* half the weight: about half of white over black (the GS's
           alpha in 128ths), the word at the other half over it */
        const unsigned lit = countIn(px, w, r, 100, 255), whole = countIn(px, w, r, 240, 255);
        CHECK(wt == 0.5, "fade: half way %g", wt);
        CHECK(lit >= core * 9u / 10u && whole == 0,
              "fade: part white at its place (%u of %u lit, %u whole)", lit, core, whole);
    }
    v.nowNs = t0 + 1000000ull + START_PICTURE_FADE_NS;
    if (present(&v, px, w, h)) {
        const unsigned white = countIn(px, w, r, 240, 255);
        CHECK(start_screen_draw_last_weight() == 1.0 && white == core,
              "fade: whole at its end (%u of %u)", white, core);
    }
    start_screen_drop_picture();
    start_screen_draw_prepare();
    free(px);
}

static void changeCase(uint32_t w, uint32_t h)
{
    const size_t n = (size_t)w * h * 4;
    uint8_t *px = malloc(n);
    StartView v;
    StartLayout L;
    unsigned litIn[1];
    if (px == NULL) {
        CHECK(0, "memory");
        return;
    }
    memset(&v, 0, sizeof(v));
    v.mode = START_MODE_CHANGE;
    v.fraction = 0.25;
    v.title = "Changing the display";
    start_screen_layout((int)w, (int)h, NULL, &L);
    if (present(&v, px, w, h)) {
        const unsigned outside = checkBar(px, w, h, &L, 0.25, &L.title, 1, litIn);
        CHECK(litIn[0] > 100u, "change: the title lit (%u)", litIn[0]);
        CHECK(outside == 0, "change: %u pixels lit outside the bar and the title", outside);
    }
    free(px);
}

int main(void)
{
    const StartInsets cut = {60, 0, 0, 24};

    if (!start(800, 600)) {
        printf("start_screen_present: no device; skipped\n");
        return 77;
    }
    startCase(800, 600, NULL);
    offeredCase(800, 600);
    changeCase(800, 600);
    ui_font_shutdown();
    rd_shutdown();
    if (!start(1280, 576)) {
        CHECK(0, "the renderer at 1280x576");
    } else {
        startCase(1280, 576, &cut);
        ui_font_shutdown();
        rd_shutdown();
    }
    if (failures) {
        printf("start_screen_present: %d failures\n", failures);
        return 1;
    }
    printf("start_screen_present: all passed\n");
    return 0;
}
