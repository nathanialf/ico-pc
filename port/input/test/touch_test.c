/*
 * port/input/test/touch_test.c
 *
 * The touch overlay's mapper (touch.c) on the CPU: the layouts over a table
 * of screens (phones, a notch inset, foldables open, bent and split, a
 * tablet, monitors) at every size, the hinge rule's edges, the floating left stick (centre,
 * deflection, dead zone, the run ring), the D-pad, face buttons under two
 * fingers, a finger sliding off a button, cancel, the look pad's decay,
 * hiding after 5 s and with a gamepad, the fades, and the merged pad
 * through ico_input_vpad_to_frame with the stick fix off and on; the menu
 * row tap's finger mark (touch_eaten.h) let go when the touch editor opens
 * or closes, so a reused finger id reaches the controls (review finding 4).
 */
#include <stdio.h>
#include <string.h>
#include "input.h"
#include "options.h"
#include "pad_script.h"
#include "pointer.h"
#include "touch.h"
#include "touch_eaten.h"
#include "touch_edit.h"
#include "touch_shapes.h"

static int failures;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                           \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

#define MS 1000000ull
#define S 1000000000ull

static float absf(float v)
{
    return v < 0 ? -v : v;
}

static int near_(float a, float b, float tol)
{
    return absf(a - b) <= tol;
}

static float sqrt_(float v)
{
    float x = v > 1.0f ? v : 1.0f;
    int i;

    if (v <= 0.0f) {
        return 0.0f;
    }
    for (i = 0; i < 40; i++) {
        x = 0.5f * (x + v / x);
    }
    return x;
}

static IcoTouchInsets no_insets(void)
{
    IcoTouchInsets in = {0.0f, 0.0f, 0.0f, 0.0f};

    return in;
}

/* events in output pixels */
static const IcoTouchLayout *g_l;

static void ev(IcoTouchState *t, uint64_t id, float px, float py, int kind, uint64_t now)
{
    ico_touch_event(t, id, px / (float)g_l->outW, py / (float)g_l->outH, kind, now);
}

static IcoVirtualPad step(IcoTouchState *t, uint64_t now)
{
    IcoVirtualPad v;

    ico_touch_step(t, g_l, &v);
    return v;
}

static void centre_of(const IcoTouchLayout *l, int z, float *x, float *y)
{
    *x = l->button[z].rect.x + 0.5f * l->button[z].rect.w;
    *y = l->button[z].rect.y + 0.5f * l->button[z].rect.h;
}

static int in_area(const IcoTouchRect *r, float x, float y)
{
    return x >= r->x && x < r->x + r->w && y >= r->y && y < r->y + r->h;
}

static int rect_inside(const IcoTouchRect *in, const IcoTouchRect *out)
{
    return in->x >= out->x - 0.01f && in->y >= out->y - 0.01f &&
           in->x + in->w <= out->x + out->w + 0.01f && in->y + in->h <= out->y + out->h + 0.01f;
}

static float maxf(float a, float b)
{
    return a > b ? a : b;
}

static float right_of(const IcoTouchRect *r)
{
    return r->x + r->w;
}

static float bottom_of(const IcoTouchRect *r)
{
    return r->y + r->h;
}

/* the gap between a disc (centre, radius) and a rect: 0 or less overlaps */
static float disc_rect_gap(float cx, float cy, float r, const IcoTouchRect *b)
{
    float dx = maxf(maxf(b->x - cx, cx - right_of(b)), 0.0f);
    float dy = maxf(maxf(b->y - cy, cy - bottom_of(b)), 0.0f);

    return sqrt_(dx * dx + dy * dy) - r;
}

/* the gap between two buttons, pixels (negative: they overlap) */
static float button_gap(const IcoTouchButton *a, const IcoTouchButton *b)
{
    float ra = 0.5f * a->rect.w, rb = 0.5f * b->rect.w;

    if (a->round && b->round) {
        float dx = (a->rect.x + ra) - (b->rect.x + rb), dy = (a->rect.y + ra) - (b->rect.y + rb);

        return sqrt_(dx * dx + dy * dy) - ra - rb;
    }
    if (a->round) {
        return disc_rect_gap(a->rect.x + ra, a->rect.y + ra, ra, &b->rect);
    }
    if (b->round) {
        return disc_rect_gap(b->rect.x + rb, b->rect.y + rb, rb, &a->rect);
    }
    return maxf(maxf(b->rect.x - right_of(&a->rect), a->rect.x - right_of(&b->rect)),
                maxf(b->rect.y - bottom_of(&a->rect), a->rect.y - bottom_of(&b->rect)));
}

static int is_dpad(int z)
{
    return z == ICO_TOUCH_B_UP || z == ICO_TOUCH_B_DOWN || z == ICO_TOUCH_B_LEFT ||
           z == ICO_TOUCH_B_RIGHT;
}

static float cx_of(const IcoTouchLayout *l, int z)
{
    return l->button[z].rect.x + 0.5f * l->button[z].rect.w;
}

static float cy_of(const IcoTouchLayout *l, int z)
{
    return l->button[z].rect.y + 0.5f * l->button[z].rect.h;
}

/* how far (x, y) is from a button's edge, pixels (negative: on it) */
static float point_gap(const IcoTouchButton *b, float x, float y)
{
    if (b->round) {
        float r = 0.5f * b->rect.w, dx = x - (b->rect.x + r), dy = y - (b->rect.y + r);

        return sqrt_(dx * dx + dy * dy) - r;
    }
    return disc_rect_gap(x, y, 0.0f, &b->rect);
}

/* A point in area at least 1q inside its edges and 1q from every button
   (a grid scan in quarter units); 0 when there is none. */
static int free_point(const IcoTouchLayout *l, IcoTouchRect area, float *x, float *y)
{
    const float q = l->unit, step = 0.25f * l->unit;
    float px, py;
    int z;

    for (py = area.y + q; py <= area.y + area.h - q; py += step) {
        for (px = area.x + q; px <= area.x + area.w - q; px += step) {
            for (z = 0; z < ICO_TOUCH_BUTTONS && point_gap(&l->button[z], px, py) >= q; z++) {}
            if (z == ICO_TOUCH_BUTTONS) {
                *x = px;
                *y = py;
                return 1;
            }
        }
    }
    return 0;
}

/* A free point of the look pad with room for the tests' moves: 2R from
   its left and right and R below its top, so a finger moved by up to 2R
   sideways or R up stays on the output (ico_touch_event clamps to it,
   which would shorten the move). */
static int look_point(const IcoTouchLayout *l, float *x, float *y)
{
    IcoTouchRect a = l->lookArea;

    a.x += 2.0f * l->lookR;
    a.w -= 4.0f * l->lookR;
    a.y += l->lookR;
    a.h -= l->lookR;
    return free_point(l, a, x, y);
}

/* the screen below the look pad between the stick's area and Square: no
   zone at all */
static IcoTouchRect gap_area(const IcoTouchLayout *l)
{
    IcoTouchRect r;

    r.x = right_of(&l->stickArea);
    r.y = bottom_of(&l->lookArea);
    r.w = l->button[ICO_TOUCH_B_SQUARE].rect.x - r.x;
    r.h = bottom_of(&l->region) - r.y;
    return r;
}

/* every shape and size: the controls inside the region, every pad bit once,
   no two buttons nearer than 2q (the D-pad's keys are one control), the
   arrangement touch.c's table gives, and the fold rule's sides */
static void check_layout_common(const IcoTouchLayout *l)
{
    const IcoTouchRect *R = &l->region;
    const IcoTouchButton *b = l->button;
    const float q = l->unit, c = R->x + 0.5f * R->w;
    unsigned int bits = 0;
    float hx0 = 0.0f, hx1 = 0.0f;
    int i, j, fails = failures;

    CHECK(q > 0.0f);
    for (i = 0; i < ICO_TOUCH_BUTTONS; i++) {
        CHECK(rect_inside(&b[i].rect, R));
        CHECK((bits & b[i].pad) == 0);
        bits |= b[i].pad;
        for (j = i + 1; j < ICO_TOUCH_BUTTONS; j++) {
            if (is_dpad(i) && is_dpad(j)) {
                continue;
            }
            if (button_gap(&b[i], &b[j]) < 2.0f * q - 0.01f) {
                fprintf(stderr, "  %ux%u size %d rule %d: zones %d and %d %.2f apart (q %.2f)\n",
                        l->outW, l->outH, l->size, l->rule, i, j, (double)button_gap(&b[i], &b[j]),
                        (double)q);
                CHECK(0);
            }
        }
    }
    CHECK(bits == 0xFFFFu); /* every button, L3 and R3 too (in place when left out) */
    CHECK(b[ICO_TOUCH_B_CROSS].round && b[ICO_TOUCH_B_R1].round && !b[ICO_TOUCH_B_UP].round &&
          !b[ICO_TOUCH_B_R2].round);
    CHECK(rect_inside(R, &l->safeRect));

    /* the stick: R = 11q, its home disc inside its area and clear of every
       button */
    CHECK(near_(l->stickR, ICO_TOUCH_STICK_MM * q, 0.01f));
    CHECK(near_(l->runR, ICO_TOUCH_RUN_RING * l->stickR, 0.01f));
    CHECK(near_(l->lookR, l->stickR, 0.01f));
    CHECK(rect_inside(&l->stickArea, R));
    CHECK(l->stickHomeX - l->stickR >= l->stickArea.x - 0.01f);
    CHECK(l->stickHomeX + l->stickR <= right_of(&l->stickArea) + 0.01f);
    CHECK(l->stickHomeY - l->stickR >= l->stickArea.y - 0.01f);
    CHECK(l->stickHomeY + l->stickR <= bottom_of(&l->stickArea) + 0.01f);
    for (i = 0; i < ICO_TOUCH_BUTTONS; i++) {
        IcoTouchButton home;

        home.rect.x = l->stickHomeX - l->stickR;
        home.rect.y = l->stickHomeY - l->stickR;
        home.rect.w = home.rect.h = 2.0f * l->stickR;
        home.round = 1;
        CHECK(button_gap(&home, &b[i]) >= 2.0f * q - 0.01f);
    }

    /* the fit clamp */
    CHECK(q <= R->h / ICO_TOUCH_BUDGET_H + 1e-3f);
    if (l->rule == ICO_TOUCH_RULE_SPLIT) {
        hx0 = l->band.x;
        hx1 = right_of(&l->band);
        CHECK(l->band.w >= 0.0f && hx0 > R->x && hx1 < right_of(R));
        CHECK(q <= (hx0 - R->x) / ICO_TOUCH_BUDGET_WL + 1e-3f);
        CHECK(q <= (right_of(R) - hx1) / ICO_TOUCH_BUDGET_WR + 1e-3f);
    } else {
        CHECK(q <= R->w / ICO_TOUCH_BUDGET_W + 1e-3f);
    }

    /* the arrangement: L2 above L1 on the left, R2 top right, Select left
       of Start, the diamond, R1 straight over Circle under R2, the D-pad
       beside the shoulders and above the stick's area */
    CHECK(bottom_of(&b[ICO_TOUCH_B_L2].rect) < b[ICO_TOUCH_B_L1].rect.y);
    CHECK(near_(b[ICO_TOUCH_B_L2].rect.x, R->x + 3.0f * q, 0.01f));
    CHECK(near_(b[ICO_TOUCH_B_L2].rect.y, R->y + 3.0f * q, 0.01f));
    CHECK(right_of(&b[ICO_TOUCH_B_L1].rect) < c);
    CHECK(near_(right_of(&b[ICO_TOUCH_B_R2].rect), right_of(R) - 3.0f * q, 0.01f));
    CHECK(near_(b[ICO_TOUCH_B_R2].rect.y, R->y + 3.0f * q, 0.01f));
    CHECK(b[ICO_TOUCH_B_R2].rect.x > c);
    CHECK(right_of(&b[ICO_TOUCH_B_SELECT].rect) < b[ICO_TOUCH_B_START].rect.x);
    CHECK(near_(b[ICO_TOUCH_B_SELECT].rect.y, R->y + 3.0f * q, 0.01f));
    CHECK(near_(b[ICO_TOUCH_B_START].rect.y, R->y + 3.0f * q, 0.01f));
    CHECK(cy_of(l, ICO_TOUCH_B_CROSS) > cy_of(l, ICO_TOUCH_B_CIRCLE));
    CHECK(near_(cy_of(l, ICO_TOUCH_B_CIRCLE), cy_of(l, ICO_TOUCH_B_SQUARE), 0.01f));
    CHECK(cy_of(l, ICO_TOUCH_B_TRIANGLE) < cy_of(l, ICO_TOUCH_B_CIRCLE));
    CHECK(cx_of(l, ICO_TOUCH_B_CIRCLE) > cx_of(l, ICO_TOUCH_B_CROSS));
    CHECK(cx_of(l, ICO_TOUCH_B_SQUARE) < cx_of(l, ICO_TOUCH_B_CROSS));
    CHECK(near_(cx_of(l, ICO_TOUCH_B_CROSS), cx_of(l, ICO_TOUCH_B_TRIANGLE), 0.01f));
    CHECK(near_(cx_of(l, ICO_TOUCH_B_CROSS), l->faceX, 0.01f));
    CHECK(near_(cx_of(l, ICO_TOUCH_B_R1), cx_of(l, ICO_TOUCH_B_CIRCLE), 0.01f));
    CHECK(b[ICO_TOUCH_B_R1].rect.y > bottom_of(&b[ICO_TOUCH_B_R2].rect));
    CHECK(bottom_of(&b[ICO_TOUCH_B_R1].rect) < b[ICO_TOUCH_B_CIRCLE].rect.y);
    CHECK(b[ICO_TOUCH_B_R1].rect.w > b[ICO_TOUCH_B_CIRCLE].rect.w);
    CHECK(b[ICO_TOUCH_B_LEFT].rect.x > right_of(&b[ICO_TOUCH_B_L1].rect));
    CHECK(bottom_of(&b[ICO_TOUCH_B_DOWN].rect) <= l->stickArea.y + 0.01f);
    CHECK(l->dpadX < c && l->dpadY < l->stickHomeY - l->stickR);

    /* the look pad: from the top, right of the stick's area, to the right
       edge, ending 2q above Triangle */
    CHECK(near_(l->lookArea.y, R->y, 0.01f));
    CHECK(l->lookArea.x >= right_of(&l->stickArea) - 0.01f);
    CHECK(near_(right_of(&l->lookArea), right_of(R), 0.01f));
    CHECK(bottom_of(&l->lookArea) <= b[ICO_TOUCH_B_TRIANGLE].rect.y - 2.0f * q + 0.01f);
    CHECK(near_(bottom_of(&l->stickArea), bottom_of(R), 0.01f));

    if (l->rule == ICO_TOUCH_RULE_SPLIT) {
        static const int left[] = {ICO_TOUCH_B_L1,     ICO_TOUCH_B_L2,   ICO_TOUCH_B_UP,
                                   ICO_TOUCH_B_DOWN,   ICO_TOUCH_B_LEFT, ICO_TOUCH_B_RIGHT,
                                   ICO_TOUCH_B_SELECT, ICO_TOUCH_B_L3};
        static const int right[] = {ICO_TOUCH_B_R1,       ICO_TOUCH_B_R2,     ICO_TOUCH_B_START,
                                    ICO_TOUCH_B_CROSS,    ICO_TOUCH_B_CIRCLE, ICO_TOUCH_B_SQUARE,
                                    ICO_TOUCH_B_TRIANGLE, ICO_TOUCH_B_R3};

        for (i = 0; i < (int)(sizeof(left) / sizeof(left[0])); i++) {
            CHECK(right_of(&b[left[i]].rect) <= hx0 + 0.01f);
        }
        for (i = 0; i < (int)(sizeof(right) / sizeof(right[0])); i++) {
            CHECK(b[right[i]].rect.x >= hx1 - 0.01f);
        }
        CHECK(l->lookArea.x >= hx1 - 0.01f);
        CHECK(right_of(&l->stickArea) <= hx0 + 0.01f);
        CHECK(near_(l->region.x, l->safeRect.x, 0.01f) && near_(l->region.w, l->safeRect.w, 0.01f));
    } else if (l->rule == ICO_TOUCH_RULE_TABLETOP) {
        const float y = bottom_of(&l->band);

        for (i = 0; i < ICO_TOUCH_BUTTONS; i++) {
            CHECK(b[i].rect.y >= y - 0.01f);
        }
        CHECK(near_(R->y, y, 0.01f) && l->stickArea.y >= y && l->lookArea.y >= y - 0.01f);
        CHECK(near_(bottom_of(R), bottom_of(&l->safeRect), 0.01f));
    } else {
        CHECK(l->rule == ICO_TOUCH_RULE_FULL);
        CHECK(l->band.x == 0.0f && l->band.y == 0.0f && l->band.w == 0.0f && l->band.h == 0.0f);
        CHECK(near_(R->x, l->safeRect.x, 0.01f) && near_(R->y, l->safeRect.y, 0.01f) &&
              near_(R->w, l->safeRect.w, 0.01f) && near_(R->h, l->safeRect.h, 0.01f));
        CHECK(near_(cx_of(l, ICO_TOUCH_B_START) - c, c - cx_of(l, ICO_TOUCH_B_SELECT), 0.01f));
    }

    /* a free point exists in the look pad and in the gap below it, and is
       in no zone (the tests below put fingers there) */
    {
        float x, y;
        IcoTouchRect g = gap_area(l);

        CHECK(free_point(l, l->lookArea, &x, &y));
        CHECK(free_point(l, g, &x, &y));
    }
    if (failures != fails) {
        fprintf(stderr, "  in the layout %ux%u size %d rule %d q %.3f\n", l->outW, l->outH, l->size,
                l->rule, (double)q);
    }
}

static IcoTouchLayout shape_layout(const Shape *s, int size)
{
    IcoTouchEnv env;

    env.pxPerMm = ico_touch_px_per_mm(s->dpi);
    env.fold = s->fold;
    return ico_touch_layout_env(s->w, s->h, s->insets, size, &env);
}

static IcoTouchEnv env_of(float dpi, int orientation, int half, int sep, float x, float y, float w,
                          float h)
{
    IcoTouchEnv e;

    e.pxPerMm = ico_touch_px_per_mm(dpi);
    e.fold.orientation = orientation;
    e.fold.halfOpened = half;
    e.fold.separating = sep;
    e.fold.bounds.x = x;
    e.fold.bounds.y = y;
    e.fold.bounds.w = w;
    e.fold.bounds.h = h;
    return e;
}

/* Look at Yorda (L3's setting: Hold when on) and Camera reset (R3's) for
   the layouts built next (touch_gate.c reads them at each build) */
static void gate_on(int l3, int r3)
{
    ico_touch_gate_set(l3 ? ICO_YORDA_LOOK_HOLD : ICO_YORDA_LOOK_OFF, r3);
}

static void test_layouts(void)
{
    const float k420 = 420.0f / 25.4f;
    IcoTouchInsets in;
    IcoTouchLayout l;
    IcoTouchEnv e;
    int r, sz;

    for (r = 0; r < SHAPE_COUNT; r++) {
        for (sz = 0; sz < 3; sz++) {
            l = shape_layout(&s_shapes[r], sz);
            if (l.rule != s_shapes[r].rule[sz]) {
                fprintf(stderr, "  shape %d size %d: rule %d, not %d\n", r, sz, l.rule,
                        s_shapes[r].rule[sz]);
                CHECK(0);
            }
            check_layout_common(&l);
            /* the defaults: full strength everywhere, no edits; L3 and R3
               left out (their settings are Off by default) */
            {
                int z;

                CHECK(l.absent == ICO_TOUCH_GATED);
                for (z = 0; z < ICO_TOUCH_BUTTONS; z++) {
                    CHECK(l.button[z].alpha == (ico_touch_zone_absent(&l, z) ? 0.0f : 1.0f));
                }
                CHECK(l.stickAlpha == 1.0f && l.lookAlpha == 1.0f && l.editGen == 0);
            }
        }
    }

    /* the density */
    CHECK(near_(ico_touch_px_per_mm(160.0f), 6.2992f, 1e-3f));
    CHECK(near_(ico_touch_px_per_mm(420.0f), 16.535f, 1e-3f));
    CHECK(ico_touch_px_per_mm(0.0f) == 0.0f && ico_touch_px_per_mm(-1.0f) == 0.0f);

    /* 2560 x 1600 at 320 dpi: real millimetres, nothing clamps */
    e = env_of(320.0f, ICO_TOUCH_FOLD_NONE, 0, 0, 0, 0, 0, 0);
    l = ico_touch_layout_env(2560, 1600, no_insets(), ICO_TOUCH_MEDIUM, &e);
    CHECK(near_(l.unit, 12.598f, 1e-2f) && near_(l.pxPerMm, 12.598f, 1e-2f));
    CHECK(near_(l.stickR, 11.0f * 12.598f, 0.05f));
    CHECK(near_(l.button[ICO_TOUCH_B_CROSS].rect.w, 11.0f * l.unit, 0.01f));
    CHECK(near_(ico_touch_layout_env(2560, 1600, no_insets(), ICO_TOUCH_SMALL, &e).unit,
                0.85f * l.unit, 0.01f));
    CHECK(near_(ico_touch_layout_env(2560, 1600, no_insets(), ICO_TOUCH_LARGE, &e).unit,
                1.2f * l.unit, 0.01f));

    /* 2340 x 1080 at 420 dpi: Medium real, Large capped by the height */
    e = env_of(420.0f, ICO_TOUCH_FOLD_NONE, 0, 0, 0, 0, 0, 0);
    l = ico_touch_layout_env(2340, 1080, no_insets(), ICO_TOUCH_MEDIUM, &e);
    CHECK(near_(l.unit, k420, 1e-3f) && l.rule == ICO_TOUCH_RULE_FULL);
    CHECK(near_(ico_touch_layout_env(2340, 1080, no_insets(), ICO_TOUCH_LARGE, &e).unit,
                1080.0f / 64.0f, 1e-3f));

    /* 2176 x 1812 at 420: Large capped by the width; portrait by the width
       at Medium too, Select still clear of the D-pad */
    CHECK(near_(ico_touch_layout_env(2176, 1812, no_insets(), ICO_TOUCH_LARGE, &e).unit,
                2176.0f / 114.0f, 1e-3f));
    l = ico_touch_layout_env(1812, 2176, no_insets(), ICO_TOUCH_MEDIUM, &e);
    CHECK(near_(l.unit, 1812.0f / 114.0f, 1e-3f));
    CHECK(l.button[ICO_TOUCH_B_SELECT].rect.x >=
          right_of(&l.button[ICO_TOUCH_B_RIGHT].rect) + 2.0f * l.unit);

    /* unknown density: the short side over 68 mm, the old look */
    l = ico_touch_layout(1920, 1080, no_insets(), ICO_TOUCH_MEDIUM);
    CHECK(near_(l.unit, 1080.0f / 68.0f, 1e-3f) && near_(l.pxPerMm, 1080.0f / 68.0f, 1e-3f));
    CHECK(near_(l.stickArea.x, 0.0f, 0.01f) && near_(l.stickArea.y, 29.0f * l.unit, 0.01f));
    CHECK(near_(l.stickArea.w, 768.0f, 0.01f)); /* 0.4 of the width */
    CHECK(near_(l.lookArea.x, 768.0f, 0.01f) && near_(l.lookArea.w, 1152.0f, 0.01f));
    CHECK(near_(l.lookArea.h, 1080.0f - 37.0f * l.unit, 0.01f));
    CHECK(near_(l.stickHomeX, 24.0f * l.unit, 0.01f) &&
          near_(l.stickHomeY, 1080.0f - 21.0f * l.unit, 0.01f));
    CHECK(near_(l.button[ICO_TOUCH_B_L2].rect.x, 3.0f * l.unit, 0.01f));
    CHECK(near_(l.button[ICO_TOUCH_B_L1].rect.y, 13.0f * l.unit, 0.01f));
    CHECK(near_(right_of(&l.button[ICO_TOUCH_B_R1].rect), 1920.0f - 4.0f * l.unit, 0.01f));
    CHECK(near_(bottom_of(&l.button[ICO_TOUCH_B_CROSS].rect), 1080.0f - 5.0f * l.unit, 0.01f));
    CHECK(near_(l.faceX, 1920.0f - 20.0f * l.unit, 0.01f));
    CHECK(near_(l.button[ICO_TOUCH_B_SELECT].rect.x, 960.0f - 13.0f * l.unit, 0.01f));
    CHECK(near_(l.button[ICO_TOUCH_B_START].rect.x, 960.0f + l.unit, 0.01f));
    {
        IcoTouchLayout n = ico_touch_layout_env(1920, 1080, no_insets(), ICO_TOUCH_MEDIUM, NULL);

        CHECK(memcmp(&n, &l, sizeof(l)) == 0);
    }
    CHECK(ico_touch_layout(1920, 1080, no_insets(), 7).size == ICO_TOUCH_MEDIUM);

    /* a big monitor's density is too low for a thumb: the short side over
       160 instead */
    e = env_of(96.0f, ICO_TOUCH_FOLD_NONE, 0, 0, 0, 0, 0, 0);
    CHECK(near_(ico_touch_layout_env(3840, 2160, no_insets(), ICO_TOUCH_MEDIUM, &e).unit,
                2160.0f / 160.0f, 1e-3f));

    /* a vertical fold at 1104 of 2208 (zero wide): the clusters beside its
       4 mm band, Select ending 3q before it and Start 3q after */
    e = env_of(420.0f, ICO_TOUCH_FOLD_VERTICAL, 0, 0, 1104.0f, 0.0f, 0.0f, 1840.0f);
    l = ico_touch_layout_env(2208, 1840, no_insets(), ICO_TOUCH_MEDIUM, &e);
    CHECK(l.rule == ICO_TOUCH_RULE_SPLIT && near_(l.unit, k420, 1e-3f));
    CHECK(near_(l.band.x, 1104.0f - 2.0f * k420, 0.01f) && near_(l.band.w, 4.0f * k420, 0.01f));
    CHECK(near_(l.button[ICO_TOUCH_B_SELECT].rect.x, 1104.0f - 17.0f * k420, 0.02f)); /* 823 */
    CHECK(near_(right_of(&l.button[ICO_TOUCH_B_SELECT].rect), 1104.0f - 5.0f * k420, 0.02f));
    CHECK(near_(l.button[ICO_TOUCH_B_START].rect.x, 1104.0f + 5.0f * k420, 0.02f)); /* 1187 */
    CHECK(near_(right_of(&l.button[ICO_TOUCH_B_START].rect), 1104.0f + 17.0f * k420, 0.02f));
    CHECK(near_(right_of(&l.stickArea), l.band.x, 0.01f));
    CHECK(near_(l.lookArea.x, right_of(&l.band), 0.01f));

    /* a horizontal fold half opened at 906 of 1812: everything below its
       band, the unit from the height left */
    e = env_of(420.0f, ICO_TOUCH_FOLD_HORIZONTAL, 1, 0, 0.0f, 906.0f, 2176.0f, 0.0f);
    l = ico_touch_layout_env(2176, 1812, no_insets(), ICO_TOUCH_MEDIUM, &e);
    CHECK(l.rule == ICO_TOUCH_RULE_TABLETOP);
    CHECK(near_(l.region.y, 906.0f + 2.0f * k420, 0.01f));
    CHECK(near_(l.bounds.x, 0.0f, 0.01f) && near_(l.bounds.w, 2176.0f, 0.01f) &&
          near_(l.bounds.y, l.region.y, 0.01f) && near_(l.bounds.h, 1812.0f - l.region.y, 0.01f));
    CHECK(near_(l.unit, (1812.0f - 906.0f - 2.0f * k420) / 64.0f, 1e-3f)); /* 13.64 */

    /* 2400 x 1080 with a 100 px notch on the left: everything moves in */
    in = no_insets();
    in.left = 100.0f;
    l = ico_touch_layout(2400, 1080, in, ICO_TOUCH_MEDIUM);
    CHECK(near_(l.safeRect.x, 100.0f, 0.01f) && near_(l.safeRect.w, 2300.0f, 0.01f));
    CHECK(near_(l.region.x, 100.0f, 0.01f));
    CHECK(near_(l.bounds.x, 0.0f, 0.01f) && near_(l.bounds.w, 2400.0f, 0.01f) &&
          near_(l.bounds.y, 0.0f, 0.01f) && near_(l.bounds.h, 1080.0f, 0.01f));
    CHECK(near_(l.stickArea.x, 100.0f, 0.01f) && near_(l.stickArea.w, 920.0f, 0.01f));
    CHECK(near_(l.button[ICO_TOUCH_B_L1].rect.x, 100.0f + 3.0f * l.unit, 0.01f));
    CHECK(near_(l.button[ICO_TOUCH_B_L2].rect.x, 100.0f + 3.0f * l.unit, 0.01f));
    CHECK(near_(l.lookArea.x, 1020.0f, 0.01f));
    CHECK(near_(l.button[ICO_TOUCH_B_SELECT].rect.x, 1250.0f - 13.0f * l.unit, 0.01f));
    CHECK(near_(right_of(&l.button[ICO_TOUCH_B_R2].rect), 2400.0f - 3.0f * l.unit, 0.01f));

    /* insets that leave nothing are ignored; negative ones are zero */
    in.left = 1500.0f;
    in.right = 1000.0f;
    l = ico_touch_layout(2400, 1080, in, ICO_TOUCH_MEDIUM);
    CHECK(near_(l.safeRect.x, 0.0f, 0.01f) && near_(l.safeRect.w, 2400.0f, 0.01f));
    CHECK(near_(l.button[ICO_TOUCH_B_L1].rect.x, 3.0f * l.unit, 0.01f));
    in = no_insets();
    in.top = -20.0f;
    l = ico_touch_layout(1920, 1080, in, ICO_TOUCH_MEDIUM);
    CHECK(near_(l.safeRect.y, 0.0f, 0.01f));
    CHECK(near_(l.button[ICO_TOUCH_B_L2].rect.y, 3.0f * l.unit, 0.01f));
}

/* The hinge rule's edges: folds it ignores, and a flat crease that would
   cross a button laying the controls out below it instead. */
static void test_fold_rules(void)
{
    const float k420 = 420.0f / 25.4f;
    IcoTouchLayout l, full;
    IcoTouchEnv e;
    IcoTouchInsets in;
    float y;

    e = env_of(420.0f, ICO_TOUCH_FOLD_NONE, 0, 0, 0, 0, 0, 0);
    full = ico_touch_layout_env(2208, 1840, no_insets(), ICO_TOUCH_MEDIUM, &e);
    CHECK(full.rule == ICO_TOUCH_RULE_FULL && near_(full.pxPerMm, k420, 1e-3f));

    /* a band touching the left edge: a side of nothing, ignored */
    e = env_of(420.0f, ICO_TOUCH_FOLD_VERTICAL, 1, 1, 0.0f, 0.0f, 10.0f, 1840.0f);
    l = ico_touch_layout_env(2208, 1840, no_insets(), ICO_TOUCH_MEDIUM, &e);
    CHECK(l.rule == ICO_TOUCH_RULE_FULL && memcmp(&l, &full, sizeof(l)) == 0);
    /* a side under a quarter of the safe area (left of 0.2 of the width) */
    e = env_of(420.0f, ICO_TOUCH_FOLD_VERTICAL, 0, 0, 0.2f * 2208.0f, 0.0f, 0.0f, 1840.0f);
    CHECK(ico_touch_layout_env(2208, 1840, no_insets(), ICO_TOUCH_MEDIUM, &e).rule ==
          ICO_TOUCH_RULE_FULL);
    /* at 0.3 of the width both sides are wide enough */
    e.fold.bounds.x = 0.3f * 2208.0f;
    l = ico_touch_layout_env(2208, 1840, no_insets(), ICO_TOUCH_MEDIUM, &e);
    CHECK(l.rule == ICO_TOUCH_RULE_SPLIT);
    check_layout_common(&l);
    /* bounds right of the output, and bounds in an inset only */
    e.fold.bounds.x = 3000.0f;
    CHECK(ico_touch_layout_env(2208, 1840, no_insets(), ICO_TOUCH_MEDIUM, &e).rule ==
          ICO_TOUCH_RULE_FULL);
    in = no_insets();
    in.left = 200.0f;
    e.fold.bounds.x = 100.0f;
    CHECK(ico_touch_layout_env(2208, 1840, in, ICO_TOUCH_MEDIUM, &e).rule == ICO_TOUCH_RULE_FULL);
    /* a horizontal band half opened at 0.2 of the height: ignored */
    e = env_of(420.0f, ICO_TOUCH_FOLD_HORIZONTAL, 1, 0, 0.0f, 0.2f * 1812.0f, 2176.0f, 0.0f);
    CHECK(ico_touch_layout_env(2176, 1812, no_insets(), ICO_TOUCH_MEDIUM, &e).rule ==
          ICO_TOUCH_RULE_FULL);
    /* an unknown orientation */
    e = env_of(420.0f, 7, 1, 1, 1000.0f, 0.0f, 0.0f, 1812.0f);
    CHECK(ico_touch_layout_env(2176, 1812, no_insets(), ICO_TOUCH_MEDIUM, &e).rule ==
          ICO_TOUCH_RULE_FULL);

    /* vertical, bent: split as when flat */
    e = env_of(420.0f, ICO_TOUCH_FOLD_VERTICAL, 1, 1, 1104.0f, 0.0f, 0.0f, 1840.0f);
    l = ico_touch_layout_env(2208, 1840, no_insets(), ICO_TOUCH_MEDIUM, &e);
    CHECK(l.rule == ICO_TOUCH_RULE_SPLIT);
    /* horizontal, flat but separating (two screens): below the band */
    e = env_of(420.0f, ICO_TOUCH_FOLD_HORIZONTAL, 0, 1, 0.0f, 900.0f, 2176.0f, 12.0f);
    l = ico_touch_layout_env(2176, 1812, no_insets(), ICO_TOUCH_MEDIUM, &e);
    CHECK(l.rule == ICO_TOUCH_RULE_TABLETOP && near_(l.region.y, 912.0f + 2.0f * k420, 0.01f));
    check_layout_common(&l);

    /* flat at 906: the crease crosses only the stick and look areas */
    e = env_of(420.0f, ICO_TOUCH_FOLD_HORIZONTAL, 0, 0, 0.0f, 906.0f, 2176.0f, 0.0f);
    l = ico_touch_layout_env(2176, 1812, no_insets(), ICO_TOUCH_MEDIUM, &e);
    CHECK(l.rule == ICO_TOUCH_RULE_FULL && near_(l.unit, k420, 1e-3f));
    CHECK(l.stickArea.y < 906.0f && bottom_of(&l.lookArea) > 906.0f);
    /* flat through R1's centre: below the band instead */
    y = cy_of(&l, ICO_TOUCH_B_R1);
    e.fold.bounds.y = y;
    l = ico_touch_layout_env(2176, 1812, no_insets(), ICO_TOUCH_MEDIUM, &e);
    CHECK(l.rule == ICO_TOUCH_RULE_TABLETOP);
    CHECK(near_(l.region.y, y + 2.0f * k420, 0.01f));
    CHECK(near_(l.unit, (1812.0f - y - 2.0f * k420) / 64.0f, 1e-3f));
    check_layout_common(&l);
}

static void test_stick(void)
{
    IcoTouchLayout l = ico_touch_layout(1920, 1080, no_insets(), ICO_TOUCH_MEDIUM);
    IcoTouchState t;
    IcoTouchDrawInfo d;
    IcoVirtualPad v;
    const float R = l.stickR, cx = l.stickHomeX, cy = l.stickHomeY;
    float x, y;

    g_l = &l;
    memset(&t, 0, sizeof(t));
    ico_touch_reset(&t, 1 * S);

    /* idle: the home ring */
    v = step(&t, 1 * S);
    d = ico_touch_draw_info(&t, &l);
    CHECK(!d.stickActive && near_(d.stickCX, l.stickHomeX, 0.01f) &&
          near_(d.knobY, l.stickHomeY, 0.01f));

    /* the finger down is the centre: no deflection yet */
    ev(&t, 7, cx, cy, ICO_TOUCH_DOWN, 1 * S);
    v = step(&t, 1 * S);
    d = ico_touch_draw_info(&t, &l);
    CHECK(d.stickActive && near_(d.stickCX, cx, 0.01f) && near_(d.stickCY, cy, 0.01f));
    CHECK(v.lx == 0.0f && v.ly == 0.0f && v.buttons == 0);

    /* half R to the right */
    ev(&t, 7, cx + 0.5f * R, cy, ICO_TOUCH_MOVE, 1 * S);
    v = step(&t, 1 * S);
    CHECK(near_(v.lx, 0.5f, 0.002f) && near_(v.ly, 0.0f, 0.002f));
    /* up is -1 (the pad's y grows downwards) */
    ev(&t, 7, cx, cy - 0.75f * R, ICO_TOUCH_MOVE, 1 * S);
    v = step(&t, 1 * S);
    CHECK(near_(v.lx, 0.0f, 0.002f) && near_(v.ly, -0.75f, 0.002f));
    /* past R: clamped, the knob on the ring, the centre stays */
    ev(&t, 7, cx + 1.2f * R, cy - 1.6f * R, ICO_TOUCH_MOVE, 1 * S);
    v = step(&t, 1 * S);
    d = ico_touch_draw_info(&t, &l);
    CHECK(near_(v.lx, 0.6f, 0.002f) && near_(v.ly, -0.8f, 0.002f));
    CHECK(near_(d.knobX, cx + 0.6f * R, 0.05f) && near_(d.knobY, cy - 0.8f * R, 0.05f));
    CHECK(near_(d.stickCX, cx, 0.01f) && near_(d.stickMag, 1.0f, 0.002f));
    /* the dead zone: under 5 % of R is centred, just past it is not rescaled */
    ev(&t, 7, cx + 0.04f * R, cy, ICO_TOUCH_MOVE, 1 * S);
    v = step(&t, 1 * S);
    CHECK(v.lx == 0.0f && v.ly == 0.0f);
    d = ico_touch_draw_info(&t, &l);
    CHECK(d.stickActive && d.knobX > cx); /* the knob still follows */
    ev(&t, 7, cx + 0.06f * R, cy, ICO_TOUCH_MOVE, 1 * S);
    v = step(&t, 1 * S);
    CHECK(near_(v.lx, 0.06f, 0.002f));
    /* the run ring: the magnitude there is ICO_TOUCH_RUN_RING */
    ev(&t, 7, cx - l.runR, cy, ICO_TOUCH_MOVE, 1 * S);
    v = step(&t, 1 * S);
    d = ico_touch_draw_info(&t, &l);
    CHECK(ICO_TOUCH_RUN_RING == 0.94f);
    CHECK(near_(v.lx, -ICO_TOUCH_RUN_RING, 0.002f) && near_(d.stickMag, 0.94f, 0.002f));
    CHECK(near_(absf(d.knobX - d.stickCX), d.runR, 0.05f));

    /* a second finger in the stick's area does not take the stick */
    CHECK(in_area(&l.stickArea, cx + R, cy));
    ev(&t, 8, cx + R, cy, ICO_TOUCH_DOWN, 1 * S);
    v = step(&t, 1 * S);
    d = ico_touch_draw_info(&t, &l);
    CHECK(near_(d.stickCX, cx, 0.01f) && near_(v.lx, -0.94f, 0.002f));
    ev(&t, 8, cx + R, cy, ICO_TOUCH_UP, 1 * S);

    /* the stick follows a finger that leaves its area */
    ev(&t, 7, cx + 0.5f * R, cy - 3.0f * R, ICO_TOUCH_MOVE, 1 * S);
    v = step(&t, 1 * S);
    CHECK(v.ly < -0.9f && step(&t, 1 * S).buttons == 0);

    /* lifted: centred, home again; the next finger down is a new centre */
    ev(&t, 7, cx + 0.5f * R, cy, ICO_TOUCH_UP, 1 * S);
    v = step(&t, 1 * S);
    d = ico_touch_draw_info(&t, &l);
    CHECK(v.lx == 0.0f && v.ly == 0.0f && !d.stickActive);
    CHECK(near_(d.stickCX, l.stickHomeX, 0.01f));
    x = cx + 0.5f * R;
    y = cy - 0.5f * R;
    CHECK(in_area(&l.stickArea, x, y));
    ev(&t, 9, x, y, ICO_TOUCH_DOWN, 1 * S);
    ev(&t, 9, x, y + R, ICO_TOUCH_MOVE, 1 * S);
    v = step(&t, 1 * S);
    CHECK(near_(v.ly, 1.0f, 0.002f) && near_(v.lx, 0.0f, 0.002f));
    d = ico_touch_draw_info(&t, &l);
    CHECK(near_(d.stickCX, x, 0.01f) && near_(d.stickCY, y, 0.01f));

    /* a finger outside every zone does nothing, even moved onto the look
       pad */
    memset(&t, 0, sizeof(t));
    CHECK(free_point(&l, gap_area(&l), &x, &y)); /* bottom middle */
    ev(&t, 1, x, y, ICO_TOUCH_DOWN, 1 * S);
    CHECK(free_point(&l, l.lookArea, &x, &y));
    ev(&t, 1, x, y, ICO_TOUCH_MOVE, 1 * S);
    v = step(&t, 1 * S);
    CHECK(v.buttons == 0 && v.lx == 0.0f && v.rx == 0.0f && v.ry == 0.0f);
}

static void test_dpad(void)
{
    static const int zone[4] = {ICO_TOUCH_B_UP, ICO_TOUCH_B_DOWN, ICO_TOUCH_B_LEFT,
                                ICO_TOUCH_B_RIGHT};
    static const unsigned int bit[4] = {ICO_PAD_UP, ICO_PAD_DOWN, ICO_PAD_LEFT, ICO_PAD_RIGHT};
    IcoTouchLayout l = ico_touch_layout(2340, 1080, no_insets(), ICO_TOUCH_MEDIUM);
    IcoTouchState t;
    IcoVirtualPad v;
    float x, y;
    int i;

    g_l = &l;
    memset(&t, 0, sizeof(t));
    for (i = 0; i < 4; i++) {
        centre_of(&l, zone[i], &x, &y);
        ev(&t, 3, x, y, ICO_TOUCH_DOWN, 1 * S);
        v = step(&t, 1 * S);
        CHECK(v.buttons == bit[i]);
        CHECK(ico_touch_draw_info(&t, &l).pressed == 1u << zone[i]);
        CHECK(v.lx == 0.0f && v.rx == 0.0f); /* not the stick, not the look pad */
        ev(&t, 3, x, y, ICO_TOUCH_UP, 1 * S);
        CHECK(step(&t, 1 * S).buttons == 0);
    }
    /* the cluster's centre is between the rects: nothing */
    ev(&t, 3, l.dpadX, l.dpadY, ICO_TOUCH_DOWN, 1 * S);
    CHECK(step(&t, 1 * S).buttons == 0);
    /* rolling the thumb from up to right */
    centre_of(&l, ICO_TOUCH_B_UP, &x, &y);
    ev(&t, 3, x, y, ICO_TOUCH_MOVE, 1 * S);
    CHECK(step(&t, 1 * S).buttons == 0); /* went down on no button: stays nothing */
    ev(&t, 3, x, y, ICO_TOUCH_UP, 1 * S);
    ev(&t, 4, x, y, ICO_TOUCH_DOWN, 1 * S);
    CHECK(step(&t, 1 * S).buttons == ICO_PAD_UP);
    centre_of(&l, ICO_TOUCH_B_RIGHT, &x, &y);
    ev(&t, 4, x, y, ICO_TOUCH_MOVE, 1 * S);
    CHECK(step(&t, 1 * S).buttons == ICO_PAD_RIGHT);
    ev(&t, 4, x, y, ICO_TOUCH_UP, 1 * S);
    CHECK(step(&t, 1 * S).buttons == 0);

    /* a tap down and up between two steps is held for one step */
    centre_of(&l, ICO_TOUCH_B_DOWN, &x, &y);
    ev(&t, 5, x, y, ICO_TOUCH_DOWN, 2 * S);
    ev(&t, 5, x, y, ICO_TOUCH_UP, 2 * S);
    CHECK(step(&t, 2 * S).buttons == ICO_PAD_DOWN);
    CHECK(step(&t, 2 * S).buttons == 0);
}

static void test_buttons(void)
{
    IcoTouchLayout l = ico_touch_layout(1920, 1080, no_insets(), ICO_TOUCH_LARGE);
    IcoTouchState t;
    IcoVirtualPad v;
    float x, y, x2, y2, gx, gy, px, py;
    int z;

    g_l = &l;
    memset(&t, 0, sizeof(t));
    CHECK(free_point(&l, gap_area(&l), &gx, &gy)); /* no zone */
    CHECK(look_point(&l, &px, &py));               /* the look pad */

    /* every button by its centre (L3 and R3, left out by default, press
       nothing: their places are the stick's area and the look pad's) */
    for (z = 0; z < ICO_TOUCH_BUTTONS; z++) {
        const unsigned int want = ico_touch_zone_absent(&l, z) ? 0u : l.button[z].pad;

        centre_of(&l, z, &x, &y);
        ev(&t, 1, x, y, ICO_TOUCH_DOWN, 1 * S);
        v = step(&t, 1 * S);
        CHECK(v.buttons == want);
        CHECK(v.menu_buttons == want); /* the glyphs are positions */
        ev(&t, 1, x, y, ICO_TOUCH_UP, 1 * S);
        CHECK(step(&t, 1 * S).buttons == 0);
    }
    /* a disc: the corner of Cross's bounding square is not Cross */
    ev(&t, 1, l.button[ICO_TOUCH_B_CROSS].rect.x + 2.0f,
       l.button[ICO_TOUCH_B_CROSS].rect.y + l.button[ICO_TOUCH_B_CROSS].rect.h - 2.0f,
       ICO_TOUCH_DOWN, 1 * S);
    CHECK(step(&t, 1 * S).buttons == 0);
    ev(&t, 1, 0, 0, ICO_TOUCH_UP, 1 * S);

    /* the stick and Cross at once */
    ev(&t, 10, l.stickHomeX, l.stickHomeY, ICO_TOUCH_DOWN, 1 * S);
    ev(&t, 10, l.stickHomeX + l.stickR, l.stickHomeY, ICO_TOUCH_MOVE, 1 * S);
    centre_of(&l, ICO_TOUCH_B_CROSS, &x, &y);
    ev(&t, 11, x, y, ICO_TOUCH_DOWN, 1 * S);
    v = step(&t, 1 * S);
    CHECK(v.buttons == ICO_PAD_CROSS && near_(v.lx, 1.0f, 0.002f));
    /* Cross and Circle with two fingers, the stick still held */
    centre_of(&l, ICO_TOUCH_B_CIRCLE, &x2, &y2);
    ev(&t, 12, x2, y2, ICO_TOUCH_DOWN, 1 * S);
    v = step(&t, 1 * S);
    CHECK(v.buttons == (ICO_PAD_CROSS | ICO_PAD_CIRCLE) && near_(v.lx, 1.0f, 0.002f));
    CHECK(ico_touch_draw_info(&t, &l).pressed ==
          ((1u << ICO_TOUCH_B_CROSS) | (1u << ICO_TOUCH_B_CIRCLE)));
    /* one lifts: the other stays */
    ev(&t, 11, x, y, ICO_TOUCH_UP, 1 * S);
    v = step(&t, 1 * S);
    CHECK(v.buttons == ICO_PAD_CIRCLE && near_(v.lx, 1.0f, 0.002f));

    /* slide out: Circle's finger moves to empty screen, released; the stick
       finger is not affected */
    ev(&t, 12, gx, gy, ICO_TOUCH_MOVE, 1 * S);
    v = step(&t, 1 * S);
    CHECK(v.buttons == 0 && near_(v.lx, 1.0f, 0.002f));
    /* and back onto a button (Square): a button finger presses what it is on */
    centre_of(&l, ICO_TOUCH_B_SQUARE, &x, &y);
    ev(&t, 12, x, y, ICO_TOUCH_MOVE, 1 * S);
    CHECK(step(&t, 1 * S).buttons == ICO_PAD_SQUARE);
    /* sliding onto the look pad does not turn it into a look finger */
    ev(&t, 12, px, py, ICO_TOUCH_MOVE, 1 * S);
    v = step(&t, 1 * S);
    CHECK(v.buttons == 0 && v.rx == 0.0f && v.ry == 0.0f);

    /* a button over the look pad (R1) wins over the pad */
    centre_of(&l, ICO_TOUCH_B_R1, &x, &y);
    CHECK(x >= l.lookArea.x && y < l.lookArea.y + l.lookArea.h);
    ev(&t, 13, x, y, ICO_TOUCH_DOWN, 1 * S);
    ev(&t, 13, x - 2.0f * l.button[ICO_TOUCH_B_R1].rect.w, y, ICO_TOUCH_MOVE, 1 * S);
    v = step(&t, 1 * S);
    CHECK(v.buttons == 0 && v.rx == 0.0f); /* moved off before the step: nothing */
    ev(&t, 13, x, y, ICO_TOUCH_MOVE, 1 * S);
    CHECK(step(&t, 1 * S).buttons & ICO_PAD_R1);

    /* cancel: everything released at once */
    ev(&t, 14, px, py, ICO_TOUCH_DOWN, 1 * S); /* the look pad */
    ev(&t, 14, px + l.lookR, py, ICO_TOUCH_MOVE, 1 * S);
    v = step(&t, 1 * S);
    CHECK(near_(v.rx, 1.0f, 0.002f) && near_(v.lx, 1.0f, 0.002f) && (v.buttons & ICO_PAD_R1));
    ico_touch_event(&t, 0, 0.0f, 0.0f, ICO_TOUCH_CANCEL, 1 * S);
    v = step(&t, 1 * S);
    CHECK(v.buttons == 0 && v.lx == 0.0f && v.ly == 0.0f && v.rx == 0.0f && v.ry == 0.0f);
    CHECK(ico_touch_draw_info(&t, &l).pressed == 0 && !ico_touch_draw_info(&t, &l).stickActive);
    /* the fingers are gone: their moves and lifts do nothing */
    ev(&t, 10, l.stickHomeX + l.stickR, l.stickHomeY + l.stickR, ICO_TOUCH_MOVE, 1 * S);
    ev(&t, 11, x, y, ICO_TOUCH_UP, 1 * S);
    v = step(&t, 1 * S);
    CHECK(v.buttons == 0 && v.lx == 0.0f && v.ly == 0.0f);

    /* more fingers than slots: the extra ones are ignored */
    centre_of(&l, ICO_TOUCH_B_START, &x, &y);
    for (z = 0; z < ICO_TOUCH_FINGERS; z++) {
        ev(&t, 100 + (uint64_t)z, gx, gy, ICO_TOUCH_DOWN, 1 * S);
    }
    ev(&t, 200, x, y, ICO_TOUCH_DOWN, 1 * S);
    CHECK(step(&t, 1 * S).buttons == 0);
    ico_touch_event(&t, 0, 0.0f, 0.0f, ICO_TOUCH_CANCEL, 1 * S);
    ev(&t, 200, x, y, ICO_TOUCH_DOWN, 1 * S);
    CHECK(step(&t, 1 * S).buttons == ICO_PAD_START);
    ico_touch_event(&t, 0, 0.0f, 0.0f, ICO_TOUCH_CANCEL, 1 * S);

    /* an Off button (the edits' alpha 0, active 0) is under no finger: L2
       Off, a finger on its spot presses nothing (no area is there either) */
    {
        IcoTouchEdits e;
        IcoTouchLayout h;

        ico_touch_edits_defaults(&e);
        CHECK(ico_touch_edit_parse(&e.ctl[ICO_TOUCH_RULE_FULL][ICO_TOUCH_CTL_L2], ICO_TOUCH_CTL_L2,
                                   "off") == 0);
        h = ico_touch_layout_edits(1920, 1080, no_insets(), ICO_TOUCH_LARGE, NULL, &e);
        CHECK(h.button[ICO_TOUCH_B_L2].alpha == 0.0f && h.button[ICO_TOUCH_B_L1].alpha == 1.0f);
        CHECK(!h.button[ICO_TOUCH_B_L2].active && h.button[ICO_TOUCH_B_L1].active);
        CHECK(memcmp(&h.button[ICO_TOUCH_B_L2].rect, &l.button[ICO_TOUCH_B_L2].rect,
                     sizeof(IcoTouchRect)) == 0);
        g_l = &h;
        centre_of(&h, ICO_TOUCH_B_L2, &x, &y);
        ev(&t, 300, x, y, ICO_TOUCH_DOWN, 1 * S);
        v = step(&t, 1 * S);
        CHECK(v.buttons == 0 && v.lx == 0.0f && v.rx == 0.0f);
        ev(&t, 300, x, y, ICO_TOUCH_UP, 1 * S);
        step(&t, 1 * S);
        /* L1 below it still presses */
        centre_of(&h, ICO_TOUCH_B_L1, &x, &y);
        ev(&t, 301, x, y, ICO_TOUCH_DOWN, 1 * S);
        CHECK(step(&t, 1 * S).buttons == ICO_PAD_L1);
        ev(&t, 301, x, y, ICO_TOUCH_UP, 1 * S);
        step(&t, 1 * S);
    }
}

static void test_look(void)
{
    IcoTouchLayout l = ico_touch_layout(1920, 1080, no_insets(), ICO_TOUCH_MEDIUM);
    IcoTouchState t;
    IcoTouchDrawInfo d;
    IcoVirtualPad v;
    float R = l.lookR, lx = 0.0f, ly = 0.0f;

    g_l = &l;
    CHECK(look_point(&l, &lx, &ly));
    memset(&t, 0, sizeof(t));
    ico_touch_reset(&t, 1 * S);
    CHECK(near_(t.look_decay, 0.80f, 1e-6f));

    ev(&t, 1, lx, ly, ICO_TOUCH_DOWN, 1 * S);
    v = step(&t, 1 * S);
    CHECK(v.rx == 0.0f && v.ry == 0.0f && v.lx == 0.0f);
    ev(&t, 1, lx + 0.5f * R, ly - 0.25f * R, ICO_TOUCH_MOVE, 1 * S);
    v = step(&t, 1 * S);
    CHECK(near_(v.rx, 0.5f, 0.002f) && near_(v.ry, -0.25f, 0.002f));
    d = ico_touch_draw_info(&t, &l);
    CHECK(d.lookActive && near_(d.lookCX, lx, 0.01f) && near_(d.lookFX, lx + 0.5f * R, 0.01f));
    /* held still: the deflection holds (a stick, not mouse motion) */
    v = step(&t, 1 * S);
    CHECK(near_(v.rx, 0.5f, 0.002f));
    /* clamped to the unit circle */
    ev(&t, 1, lx - 2.0f * R, ly, ICO_TOUCH_MOVE, 1 * S);
    v = step(&t, 1 * S);
    CHECK(near_(v.rx, -1.0f, 0.002f) && near_(v.ry, 0.0f, 0.002f));
    /* a second finger on the pad does nothing */
    ev(&t, 2, lx, ly, ICO_TOUCH_DOWN, 1 * S);
    v = step(&t, 1 * S);
    CHECK(near_(v.rx, -1.0f, 0.002f));
    ev(&t, 2, lx, ly, ICO_TOUCH_UP, 1 * S);
    /* released: decays like the mouse look, 0.8 per step */
    ev(&t, 1, lx - 2.0f * R, ly, ICO_TOUCH_UP, 1 * S);
    v = step(&t, 1 * S);
    CHECK(near_(v.rx, -0.8f, 0.002f));
    CHECK(!ico_touch_draw_info(&t, &l).lookActive);
    v = step(&t, 1 * S);
    CHECK(near_(v.rx, -0.64f, 0.002f));
    {
        int i;

        for (i = 0; i < 60; i++) {
            v = step(&t, 1 * S);
        }
    }
    CHECK(v.rx == 0.0f && v.ry == 0.0f);
    /* the bindings' mouse_decay carried over */
    t.look_decay = 0.5f;
    ev(&t, 3, lx, ly, ICO_TOUCH_DOWN, 1 * S);
    ev(&t, 3, lx + R, ly, ICO_TOUCH_MOVE, 1 * S);
    step(&t, 1 * S);
    ev(&t, 3, lx + R, ly, ICO_TOUCH_UP, 1 * S);
    CHECK(near_(step(&t, 1 * S).rx, 0.5f, 0.002f));
    /* a zeroed state centres at once */
    memset(&t, 0, sizeof(t));
    ev(&t, 3, lx, ly, ICO_TOUCH_DOWN, 1 * S);
    ev(&t, 3, lx + R, ly, ICO_TOUCH_MOVE, 1 * S);
    CHECK(near_(step(&t, 1 * S).rx, 1.0f, 0.002f));
    ev(&t, 3, lx + R, ly, ICO_TOUCH_UP, 1 * S);
    CHECK(step(&t, 1 * S).rx == 0.0f);
}

static void test_visibility(void)
{
    IcoTouchLayout l = ico_touch_layout(1920, 1080, no_insets(), ICO_TOUCH_MEDIUM);
    IcoTouchState t;
    uint64_t T = 10 * S, L;

    g_l = &l;
    memset(&t, 0, sizeof(t));
    /* never touched: hidden */
    CHECK(!ico_touch_visible(&t, 0, T) && ico_touch_opacity(&t, 0, T) == 0.0f);

    /* a reset shows it for 5 s, fading in over 300 ms */
    ico_touch_reset(&t, T);
    CHECK(ico_touch_visible(&t, 0, T));
    CHECK(near_(ico_touch_opacity(&t, 0, T), 0.0f, 1e-4f));
    CHECK(near_(ico_touch_opacity(&t, 0, T + 150 * MS), 0.5f, 1e-3f));
    CHECK(near_(ico_touch_opacity(&t, 0, T + 300 * MS), 1.0f, 1e-4f));
    CHECK(ico_touch_visible(&t, 0, T + 4999 * MS));
    CHECK(!ico_touch_visible(&t, 0, T + 5 * S));
    /* fading out over the next 300 ms */
    CHECK(near_(ico_touch_opacity(&t, 0, T + 5 * S + 150 * MS), 0.5f, 1e-3f));
    CHECK(ico_touch_opacity(&t, 0, T + 5 * S + 300 * MS) == 0.0f);
    CHECK(ico_touch_opacity(&t, 0, T + 60 * S) == 0.0f);

    /* a finger down shows it; held, it stays however long */
    T = 100 * S;
    ev(&t, 1, 300.0f, 700.0f, ICO_TOUCH_DOWN, T);
    step(&t, T);
    CHECK(ico_touch_visible(&t, 0, T));
    CHECK(near_(ico_touch_opacity(&t, 0, T + 150 * MS), 0.5f, 1e-3f));
    CHECK(ico_touch_visible(&t, 0, T + 30 * S));
    CHECK(ico_touch_opacity(&t, 0, T + 30 * S) == 1.0f);
    /* lifted at L: 5 s more */
    L = T + 30 * S;
    ev(&t, 1, 300.0f, 700.0f, ICO_TOUCH_UP, L);
    step(&t, L);
    CHECK(ico_touch_visible(&t, 0, L + 4 * S));
    CHECK(!ico_touch_visible(&t, 0, L + 5 * S + 1));
    /* a move or a lift of another finger counts as a finger event too:
       touching again half way through the fade out continues from there */
    CHECK(near_(ico_touch_opacity(&t, 0, L + 5 * S + 150 * MS), 0.5f, 1e-3f));
    ev(&t, 2, 1300.0f, 300.0f, ICO_TOUCH_DOWN, L + 5 * S + 150 * MS);
    CHECK(ico_touch_visible(&t, 0, L + 5 * S + 150 * MS));
    CHECK(near_(ico_touch_opacity(&t, 0, L + 5 * S + 150 * MS), 0.5f, 1e-3f));
    CHECK(near_(ico_touch_opacity(&t, 0, L + 5 * S + 225 * MS), 0.75f, 1e-3f));
    CHECK(ico_touch_opacity(&t, 0, L + 5 * S + 300 * MS) == 1.0f);
    ev(&t, 2, 1300.0f, 300.0f, ICO_TOUCH_UP, L + 6 * S);
    step(&t, L + 6 * S);

    /* a gamepad hides it, at once for visible(), fading for opacity */
    T = L + 7 * S;
    ev(&t, 3, 1300.0f, 300.0f, ICO_TOUCH_DOWN, T);
    step(&t, T);
    CHECK(ico_touch_visible(&t, 0, T + S) && !ico_touch_visible(&t, 1, T + S));
    CHECK(ico_touch_opacity(&t, 1, T + S) == 0.0f); /* no hotplug noted: gone */
    ico_touch_set_gamepads(&t, 1, T + S);
    CHECK(near_(ico_touch_opacity(&t, 1, T + S + 150 * MS), 0.5f, 1e-3f));
    CHECK(ico_touch_opacity(&t, 1, T + S + 300 * MS) == 0.0f);
    ico_touch_set_gamepads(&t, 2, T + 2 * S); /* a second pad: no new fade */
    CHECK(ico_touch_opacity(&t, 2, T + 2 * S) == 0.0f);
    /* touches still map, unseen, while a gamepad is connected */
    {
        float x, y;
        IcoVirtualPad v;

        centre_of(&l, ICO_TOUCH_B_CROSS, &x, &y);
        ev(&t, 4, x, y, ICO_TOUCH_DOWN, T + 2 * S);
        v = step(&t, T + 2 * S);
        CHECK(v.buttons == ICO_PAD_CROSS && !ico_touch_visible(&t, 2, T + 2 * S));
        ev(&t, 4, x, y, ICO_TOUCH_UP, T + 2 * S);
        step(&t, T + 2 * S);
    }
    /* unplugged with a finger still down: fades back in */
    ico_touch_set_gamepads(&t, 0, T + 3 * S);
    CHECK(ico_touch_visible(&t, 0, T + 3 * S));
    CHECK(near_(ico_touch_opacity(&t, 0, T + 3 * S + 150 * MS), 0.5f, 1e-3f));
    CHECK(ico_touch_opacity(&t, 0, T + 3 * S + 300 * MS) == 1.0f);
    /* a reset keeps the gamepad count */
    ico_touch_set_gamepads(&t, 1, T + 4 * S);
    ico_touch_reset(&t, T + 5 * S);
    CHECK(t.gamepads == 1 && !ico_touch_visible(&t, 1, T + 5 * S));
    CHECK(ico_touch_opacity(&t, 1, T + 6 * S) == 0.0f);
    /* cancel counts as the last finger event */
    memset(&t, 0, sizeof(t));
    ev(&t, 1, 300.0f, 700.0f, ICO_TOUCH_DOWN, 50 * S);
    ico_touch_event(&t, 0, 0.0f, 0.0f, ICO_TOUCH_CANCEL, 52 * S);
    CHECK(ico_touch_visible(&t, 0, 56 * S) && !ico_touch_visible(&t, 0, 57 * S));
}

/* fumi/ios/pad.c iosPadNormalizeStick on a frame's stick bytes: the
   magnitude the game reads (0 in its dead zone, 1 from 120 after the
   off-axis divisor; the game truncates the angle to whole degrees, this
   uses vpad.c's continuous one) */
static float game_magnitude(unsigned char bx, unsigned char by)
{
    float x = (float)bx - 127.5f, y = (float)by - 127.5f;
    float len = sqrt_(x * x + y * y);

    if (len <= 48.0f) {
        return 0.0f;
    }
    len /= ico_input_stick_fix_scale(x, y);
    if (len < 48.0f) {
        len = 48.0f;
    }
    if (len >= 120.0f) {
        return 1.0f;
    }
    return (len - 48.0f) / 72.0f;
}

static void test_merged_frame(void)
{
    IcoTouchLayout l = ico_touch_layout(2400, 1080, no_insets(), ICO_TOUCH_MEDIUM);
    IcoTouchState t;
    IcoVirtualPad bind, tv, v;
    IcoPadFrame f;
    const float R = l.stickR, hx = l.stickHomeX, hy = l.stickHomeY;
    float x, y, px = 0.0f, py = 0.0f;

    g_l = &l;
    CHECK(look_point(&l, &px, &py));
    memset(&t, 0, sizeof(t));
    ico_touch_reset(&t, S);

    /* the bindings' pad: Start held, a small keyboard push left (walk) */
    memset(&bind, 0, sizeof(bind));
    bind.buttons = ICO_PAD_START;
    bind.lx = -0.3f;

    /* touch: the stick full down-right at 45 degrees, Cross */
    ev(&t, 1, hx, hy, ICO_TOUCH_DOWN, S);
    ev(&t, 1, hx + R, hy + R, ICO_TOUCH_MOVE, S); /* 1.41 R: clamped, on the output */
    centre_of(&l, ICO_TOUCH_B_CROSS, &x, &y);
    ev(&t, 2, x, y, ICO_TOUCH_DOWN, S);
    ico_touch_step(&t, &l, &tv);
    CHECK(tv.buttons == ICO_PAD_CROSS);
    CHECK(near_(tv.lx, 0.70711f, 0.002f) && near_(tv.ly, 0.70711f, 0.002f));

    v = bind;
    ico_vpad_merge(&v, &tv);
    CHECK(v.buttons == (ICO_PAD_START | ICO_PAD_CROSS));
    CHECK(near_(v.lx, tv.lx, 1e-6f) && near_(v.ly, tv.ly, 1e-6f)); /* the longer stick */
    CHECK(v.rx == 0.0f && v.ry == 0.0f);

    /* stick fix off: (0.707 + 1) * 127.5 = 218; the game divides a diagonal
       by 1.2, so a full diagonal push walks, as on a round gamepad gate */
    ico_input_vpad_to_frame(&v, 0, 0, &f);
    CHECK(f.buttons == (ICO_PAD_START | ICO_PAD_CROSS));
    CHECK(f.lx == 218 && f.ly == 218 && f.rx == 128 && f.ry == 128);
    CHECK(game_magnitude(f.lx, f.ly) < 0.99f);
    /* stick fix on: scaled by 1.2 -> 236, the game reads 1.0 (runs) */
    ico_input_vpad_to_frame(&v, 1, 0, &f);
    CHECK(f.lx == 236 && f.ly == 236);
    CHECK(game_magnitude(f.lx, f.ly) == 1.0f);
    /* mirror negates the touch stick's X like any other source */
    ico_input_vpad_to_frame(&v, 0, 1, &f);
    CHECK(f.lx == 37 && f.ly == 218);

    /* along an axis, fix or not: a full push is 255 and runs; the run ring
       (0.94 R) is a deflection of 0.94 -> 247, which the game reads as 0.99
       or more (it runs: the ring is drawn where running starts); 0.6 R is
       204, about 0.40 (it walks); 0.92 R still walks */
    ev(&t, 1, hx + 2.0f * R, hy, ICO_TOUCH_MOVE, S);
    ico_touch_step(&t, &l, &tv);
    v = bind;
    ico_vpad_merge(&v, &tv);
    ico_input_vpad_to_frame(&v, 0, 0, &f);
    CHECK(f.lx == 255 && f.ly == 128 && game_magnitude(f.lx, f.ly) == 1.0f);
    ico_input_vpad_to_frame(&v, 1, 0, &f);
    CHECK(f.lx == 255 && f.ly == 128);
    ev(&t, 1, hx + l.runR, hy, ICO_TOUCH_MOVE, S);
    ico_touch_step(&t, &l, &tv);
    v = bind;
    ico_vpad_merge(&v, &tv);
    ico_input_vpad_to_frame(&v, 0, 0, &f);
    CHECK(f.lx == 247 && f.ly == 128 && game_magnitude(f.lx, f.ly) >= 0.99f);
    ev(&t, 1, hx + 0.6f * R, hy, ICO_TOUCH_MOVE, S);
    ico_touch_step(&t, &l, &tv);
    v = bind;
    ico_vpad_merge(&v, &tv);
    ico_input_vpad_to_frame(&v, 0, 0, &f);
    CHECK(f.lx == 204 && near_(game_magnitude(f.lx, f.ly), 0.3958f, 0.002f));
    ev(&t, 1, hx + 0.94f * R, hy, ICO_TOUCH_MOVE, S);
    ico_touch_step(&t, &l, &tv);
    ico_input_vpad_to_frame(&tv, 0, 0, &f);
    CHECK(game_magnitude(f.lx, f.ly) >= 0.99f);
    ev(&t, 1, hx + 0.92f * R, hy, ICO_TOUCH_MOVE, S);
    ico_touch_step(&t, &l, &tv);
    ico_input_vpad_to_frame(&tv, 0, 0, &f);
    CHECK(game_magnitude(f.lx, f.ly) < 0.99f);

    /* the touch stick in its dead zone loses to the keyboard's push */
    ev(&t, 1, hx + 0.03f * R, hy, ICO_TOUCH_MOVE, S);
    ico_touch_step(&t, &l, &tv);
    v = bind;
    ico_vpad_merge(&v, &tv);
    ico_input_vpad_to_frame(&v, 0, 0, &f);
    CHECK(near_(v.lx, -0.3f, 1e-6f) && f.lx == ico_input_quantise(-0.3f) && f.ly == 128);

    /* the look pad merges into the right stick */
    ev(&t, 3, px, py, ICO_TOUCH_DOWN, S);
    ev(&t, 3, px, py - R, ICO_TOUCH_MOVE, S);
    ico_touch_step(&t, &l, &tv);
    v = bind;
    ico_vpad_merge(&v, &tv);
    ico_input_vpad_to_frame(&v, 0, 0, &f);
    CHECK(f.rx == 128 && f.ry == 0);
}

/* Android: the touch stick in every direction (1 degree
   steps) and at every reach (inside the dead zone to past the ring) gives
   the bytes a round gamepad stick deflected as far gives: the same frame
   from ico_input_vpad_to_frame, stick fix off and on, so Ico walks and runs
   on the phone where he does with a pad. Off, no byte pair is further than
   128 from the centre (the PS2's circle) and the game's magnitude never
   passes 1. No libm: the directions are a rotation repeated 360 times. */
static void test_stick_every_direction(void)
{
    static const float reach[] = {0.03f, 0.3f, 0.5f, 0.6f, 0.92f, 0.94f, 1.0f, 1.2f, 1.5f};
    IcoTouchLayout l = ico_touch_layout(2340, 1080, no_insets(), ICO_TOUCH_MEDIUM);
    IcoTouchState t;
    IcoVirtualPad tv, pad;
    IcoPadFrame f, g;
    const float R = l.stickR, cx = l.stickHomeX, cy = l.stickHomeY;
    const double c1 = 0.99984769515639124, s1 = 0.017452406437283512; /* 1 degree */
    double c = 1.0, s = 0.0;
    int a, k, fix, diff = 0, outside = 0, over = 0;

    g_l = &l;
    for (a = 0; a < 360; a++) {
        for (k = 0; k < (int)(sizeof(reach) / sizeof(reach[0])); k++) {
            const float r = reach[k];
            const float dx = (float)(c * r * R), dy = (float)(s * r * R);
            const float m = r > 1.0f ? 1.0f : r;

            memset(&t, 0, sizeof(t));
            ico_touch_reset(&t, S);
            ev(&t, 1, cx, cy, ICO_TOUCH_DOWN, S);
            ev(&t, 1, cx + dx, cy + dy, ICO_TOUCH_MOVE, S);
            ico_touch_step(&t, &l, &tv);
            /* the round pad deflected as far, with the touch dead zone */
            memset(&pad, 0, sizeof(pad));
            if (r >= ICO_TOUCH_STICK_DEADZONE) {
                pad.lx = (float)(c * m);
                pad.ly = (float)(s * m);
            }
            for (fix = 0; fix < 2; fix++) {
                ico_input_vpad_to_frame(&tv, fix, 0, &f);
                ico_input_vpad_to_frame(&pad, fix, 0, &g);
                if (absf((float)f.lx - (float)g.lx) > 1.0f ||
                    absf((float)f.ly - (float)g.ly) > 1.0f) {
                    if (diff++ < 5) {
                        fprintf(stderr,
                                "FAIL %d degrees at %.2f R (fix %d): touch %u %u, pad %u %u\n", a,
                                (double)r, fix, f.lx, f.ly, g.lx, g.ly);
                    }
                }
                if (!fix) {
                    const float x = (float)f.lx - 127.5f, y = (float)f.ly - 127.5f;

                    if (x * x + y * y > 128.5f * 128.5f) {
                        outside++;
                    }
                    if (game_magnitude(f.lx, f.ly) > 1.0f) {
                        over++;
                    }
                }
            }
        }
        {
            const double nc = c * c1 - s * s1;

            s = s * c1 + c * s1;
            c = nc;
        }
    }
    CHECK(diff == 0);
    CHECK(outside == 0);
    CHECK(over == 0);
    printf("touch stick: 360 directions x %d reaches match a round pad's bytes\n",
           (int)(sizeof(reach) / sizeof(reach[0])));
}

/* The device layer's gate (ico_touch_update): with a gamepad connected in
   Auto the overlay is hidden and the touches are dropped, so nothing unseen
   is pressed; Always maps them with a gamepad too; Off never. A tap made
   while dropped is not replayed once the gamepad goes. */
static void test_gamepad_drop(void)
{
    IcoTouchLayout l = ico_touch_layout(1920, 1080, no_insets(), ICO_TOUCH_MEDIUM);
    IcoTouchState t;
    IcoVirtualPad v;
    float x, y;

    g_l = &l;
    memset(&t, 0, sizeof(t));
    ico_touch_reset(&t, S);
    CHECK(ico_touch_accepts(ICO_TOUCH_MODE_AUTO, 0) && !ico_touch_accepts(ICO_TOUCH_MODE_AUTO, 1));
    CHECK(ico_touch_accepts(ICO_TOUCH_MODE_ALWAYS, 0) &&
          ico_touch_accepts(ICO_TOUCH_MODE_ALWAYS, 2));
    CHECK(!ico_touch_accepts(ICO_TOUCH_MODE_OFF, 0) && !ico_touch_accepts(ICO_TOUCH_MODE_OFF, 1));
    /* a phone never keeps Off without a gamepad: nothing else could turn
       the buttons back on; a gamepad, or a computer, keeps the mode */
    CHECK(ico_touch_effective_mode(ICO_TOUCH_MODE_OFF, 0, 1) == ICO_TOUCH_MODE_AUTO);
    CHECK(ico_touch_effective_mode(ICO_TOUCH_MODE_OFF, 1, 1) == ICO_TOUCH_MODE_OFF);
    CHECK(ico_touch_effective_mode(ICO_TOUCH_MODE_OFF, 0, 0) == ICO_TOUCH_MODE_OFF);
    CHECK(ico_touch_effective_mode(ICO_TOUCH_MODE_AUTO, 0, 1) == ICO_TOUCH_MODE_AUTO);
    CHECK(ico_touch_effective_mode(ICO_TOUCH_MODE_ALWAYS, 0, 1) == ICO_TOUCH_MODE_ALWAYS);

    /* Auto, one gamepad: Cross held and the stick pushed give nothing */
    ico_touch_set_gamepads(&t, 1, S);
    centre_of(&l, ICO_TOUCH_B_CROSS, &x, &y);
    ev(&t, 1, x, y, ICO_TOUCH_DOWN, S);
    ev(&t, 2, l.stickHomeX, l.stickHomeY, ICO_TOUCH_DOWN, S);
    ev(&t, 2, l.stickHomeX + l.stickR, l.stickHomeY, ICO_TOUCH_MOVE, S);
    memset(&v, 0, sizeof(v));
    CHECK(ico_touch_update(&t, &l, ICO_TOUCH_MODE_AUTO, 1, &v, S) == 0);
    CHECK(v.buttons == 0 && v.lx == 0.0f && v.ly == 0.0f && v.rx == 0.0f && v.ry == 0.0f);
    CHECK(ico_touch_mode_opacity(&t, ICO_TOUCH_MODE_AUTO, 1, 2 * S) == 0.0f);
    /* the same fingers in Always: merged, drawn at full opacity */
    memset(&v, 0, sizeof(v));
    CHECK(ico_touch_update(&t, &l, ICO_TOUCH_MODE_ALWAYS, 1, &v, S) == 1);
    CHECK(v.buttons == ICO_PAD_CROSS && near_(v.lx, 1.0f, 0.002f));
    CHECK(ico_touch_mode_opacity(&t, ICO_TOUCH_MODE_ALWAYS, 1, 2 * S) == 1.0f);
    /* Off: nothing, never drawn */
    memset(&v, 0, sizeof(v));
    CHECK(ico_touch_update(&t, &l, ICO_TOUCH_MODE_OFF, 0, &v, S) == 0 && v.buttons == 0);
    CHECK(ico_touch_mode_opacity(&t, ICO_TOUCH_MODE_OFF, 0, 2 * S) == 0.0f);
    ev(&t, 1, x, y, ICO_TOUCH_UP, S);
    ev(&t, 2, l.stickHomeX, l.stickHomeY, ICO_TOUCH_UP, S);

    /* a tap while dropped: down and up between two steps, not replayed
       after the gamepad goes */
    ev(&t, 3, x, y, ICO_TOUCH_DOWN, 3 * S);
    ev(&t, 3, x, y, ICO_TOUCH_UP, 3 * S);
    memset(&v, 0, sizeof(v));
    CHECK(ico_touch_update(&t, &l, ICO_TOUCH_MODE_AUTO, 1, &v, 3 * S) == 0 && v.buttons == 0);
    ico_touch_set_gamepads(&t, 0, 4 * S);
    memset(&v, 0, sizeof(v));
    CHECK(ico_touch_update(&t, &l, ICO_TOUCH_MODE_AUTO, 0, &v, 4 * S) == 1 && v.buttons == 0);
    /* Auto without a gamepad maps, and the overlay shows with its fade */
    ev(&t, 4, x, y, ICO_TOUCH_DOWN, 5 * S);
    memset(&v, 0, sizeof(v));
    CHECK(ico_touch_update(&t, &l, ICO_TOUCH_MODE_AUTO, 0, &v, 5 * S) == 1 &&
          v.buttons == ICO_PAD_CROSS);
    CHECK(near_(ico_touch_mode_opacity(&t, ICO_TOUCH_MODE_AUTO, 0, 6 * S),
                ico_touch_opacity(&t, 0, 6 * S), 1e-6f) &&
          ico_touch_mode_opacity(&t, ICO_TOUCH_MODE_AUTO, 0, 6 * S) > 0.99f);
}

/* Hidden (alpha 0, still taking touches) against Off (neither), on the
   mapper: a Hidden button hits and an Off one does not, a Hidden stick or
   look pad starts as a shown one, an Off one starts nothing; what a finger
   is taken by (ico_touch_takes), each control's state, and when the menus
   take taps (the D-pad, Cross or Circle Off: ico_touch_menu_taps) */
static void test_hidden_off(void)
{
    static const struct {
        int ctl;
        const char *name;
    } kAll[] = {{ICO_TOUCH_CTL_DPAD, "dpad"},
                {ICO_TOUCH_CTL_CROSS, "cross"},
                {ICO_TOUCH_CTL_CIRCLE, "circle"},
                {ICO_TOUCH_CTL_SQUARE, "square"},
                {ICO_TOUCH_CTL_TRIANGLE, "triangle"},
                {ICO_TOUCH_CTL_R1, "r1"},
                {ICO_TOUCH_CTL_L1, "l1"},
                {ICO_TOUCH_CTL_L2, "l2"},
                {ICO_TOUCH_CTL_R2, "r2"},
                {ICO_TOUCH_CTL_SELECT, "select"},
                {ICO_TOUCH_CTL_START, "start"},
                {ICO_TOUCH_CTL_L3, "l3"},
                {ICO_TOUCH_CTL_R3, "r3"},
                {ICO_TOUCH_CTL_STICK, "stick"},
                {ICO_TOUCH_CTL_LOOK, "look"}};

    IcoTouchLayout base;
    IcoTouchEdits e;
    IcoTouchLayout l;
    IcoTouchState t;
    IcoVirtualPad v;
    float x, y;
    unsigned i;
    int k;

    /* L3 and R3 on the screen (their settings on), so every control of the
       list can be Hidden and Off; back to the defaults at the end */
    gate_on(1, 1);
    base = ico_touch_layout(1920, 1080, no_insets(), ICO_TOUCH_MEDIUM);
    CHECK(sizeof(kAll) / sizeof(kAll[0]) == ICO_TOUCH_CTL_COUNT && base.absent == 0);
    for (k = 0; k < ICO_TOUCH_CTL_COUNT; k++) {
        CHECK(ico_touch_ctl_state(&base, k) == ICO_TOUCH_SHOWN);
    }
    CHECK(ico_touch_ctl_state(&base, -1) == ICO_TOUCH_SHOWN && !ico_touch_menu_taps(&base));
    centre_of(&base, ICO_TOUCH_B_START, &x, &y);
    CHECK(ico_touch_takes(&base, x, y) && ico_touch_takes(&base, base.stickHomeX, base.stickHomeY));

    /* Start Hidden presses Start; Off presses nothing */
    for (k = 0; k < 2; k++) {
        ico_touch_edits_defaults(&e);
        CHECK(ico_touch_edit_parse(&e.ctl[ICO_TOUCH_RULE_FULL][ICO_TOUCH_CTL_START],
                                   ICO_TOUCH_CTL_START, k == 0 ? "hidden" : "off") == 0);
        l = ico_touch_layout_edits(1920, 1080, no_insets(), ICO_TOUCH_MEDIUM, NULL, &e);
        g_l = &l;
        CHECK(l.button[ICO_TOUCH_B_START].alpha == 0.0f &&
              l.button[ICO_TOUCH_B_START].active == (k == 0));
        CHECK(ico_touch_ctl_state(&l, ICO_TOUCH_CTL_START) ==
              (k == 0 ? ICO_TOUCH_HIDDEN : ICO_TOUCH_OFF));
        CHECK(!ico_touch_menu_taps(&l)); /* Start Off: Back is Start */
        memset(&t, 0, sizeof(t));
        ico_touch_reset(&t, 1 * S);
        ev(&t, 1, x, y, ICO_TOUCH_DOWN, 1 * S);
        v = step(&t, 1 * S);
        CHECK(v.buttons == (k == 0 ? ICO_PAD_START : 0u) && v.menu_buttons == v.buttons);
        /* taken either way: Hidden by Start, Off by the look pad's area under it */
        CHECK(ico_touch_takes(&l, x, y));
    }

    /* the stick and the look pad: Hidden starts them, Off does not */
    for (k = 0; k < 2; k++) {
        ico_touch_edits_defaults(&e);
        CHECK(ico_touch_edit_parse(&e.ctl[ICO_TOUCH_RULE_FULL][ICO_TOUCH_CTL_STICK],
                                   ICO_TOUCH_CTL_STICK, k == 0 ? "hidden" : "off") == 0);
        CHECK(ico_touch_edit_parse(&e.ctl[ICO_TOUCH_RULE_FULL][ICO_TOUCH_CTL_LOOK],
                                   ICO_TOUCH_CTL_LOOK,
                                   k == 0 ? "l50 t0 w60 h30 hidden" : "l50 t0 w60 h30 off") == 0);
        l = ico_touch_layout_edits(1920, 1080, no_insets(), ICO_TOUCH_MEDIUM, NULL, &e);
        g_l = &l;
        CHECK(l.stickActive == (k == 0) && l.lookActive == (k == 0) && l.stickAlpha == 0.0f &&
              l.lookAlpha == 0.0f);
        memset(&t, 0, sizeof(t));
        ico_touch_reset(&t, 1 * S);
        ev(&t, 1, l.stickHomeX, l.stickHomeY, ICO_TOUCH_DOWN, 1 * S);
        ev(&t, 1, l.stickHomeX + 0.5f * l.stickR, l.stickHomeY, ICO_TOUCH_MOVE, 1 * S);
        x = l.lookArea.x + 0.5f * l.lookArea.w;
        y = l.lookArea.y + 0.5f * l.lookArea.h;
        ev(&t, 2, x, y, ICO_TOUCH_DOWN, 1 * S);
        ev(&t, 2, x, y + l.lookR, ICO_TOUCH_MOVE, 1 * S);
        v = step(&t, 1 * S);
        if (k == 0) {
            CHECK(near_(v.lx, 0.5f, 0.002f) && near_(v.ry, 1.0f, 0.002f) && t.stickActive &&
                  t.lookActive);
        } else {
            CHECK(v.lx == 0.0f && v.ry == 0.0f && !t.stickActive && !t.lookActive);
            CHECK(!ico_touch_takes(&l, l.stickHomeX, l.stickHomeY) && !ico_touch_takes(&l, x, y));
        }
    }

    /* the menus take taps with the D-pad, Cross or Circle Off, not for any
       other control Off or for those three Hidden */
    for (i = 0; i < sizeof(kAll) / sizeof(kAll[0]); i++) {
        const int menu = kAll[i].ctl == ICO_TOUCH_CTL_DPAD || kAll[i].ctl == ICO_TOUCH_CTL_CROSS ||
                         kAll[i].ctl == ICO_TOUCH_CTL_CIRCLE;

        CHECK(strcmp(ico_touch_ctl_name(kAll[i].ctl), kAll[i].name) == 0);
        ico_touch_edits_defaults(&e);
        CHECK(ico_touch_edit_parse(&e.ctl[ICO_TOUCH_RULE_FULL][kAll[i].ctl], kAll[i].ctl, "off") ==
              0);
        l = ico_touch_layout_edits(1920, 1080, no_insets(), ICO_TOUCH_MEDIUM, NULL, &e);
        CHECK(ico_touch_ctl_state(&l, kAll[i].ctl) == ICO_TOUCH_OFF);
        if (ico_touch_menu_taps(&l) != menu) {
            fprintf(stderr, "  %s off: menu taps %d\n", kAll[i].name, ico_touch_menu_taps(&l));
            CHECK(0);
        }
        CHECK(ico_touch_edit_parse(&e.ctl[ICO_TOUCH_RULE_FULL][kAll[i].ctl], kAll[i].ctl,
                                   "hidden") == 0);
        l = ico_touch_layout_edits(1920, 1080, no_insets(), ICO_TOUCH_MEDIUM, NULL, &e);
        CHECK(ico_touch_ctl_state(&l, kAll[i].ctl) == ICO_TOUCH_HIDDEN && !ico_touch_menu_taps(&l));
    }
    gate_on(0, 0);
}

/* The menus' tap click on a 2340 x 1080 phone at 420 dpi with the disc's
   confirm Off: the look pad's area never blocks it, the stick's only while
   the confirm works, a working button always. */
static void test_menu_tap_areas(void)
{
    const IcoTouchEnv env = env_of(420.0f, ICO_TOUCH_FOLD_NONE, 0, 0, 0, 0, 0, 0);
    IcoTouchEdits e;
    IcoTouchLayout l;
    float lx = 0.0f, ly = 0.0f, sx = 0.0f, sy = 0.0f, bx, by;
    int k;

    for (k = 0; k < 2; k++) {
        /* k 0: the European disc, Cross confirms and is Off; k 1: the
           Japanese and Korean discs, Circle */
        const int confirm = k == 0 ? ICO_TOUCH_CTL_CROSS : ICO_TOUCH_CTL_CIRCLE;
        const int other = k == 0 ? ICO_TOUCH_CTL_CIRCLE : ICO_TOUCH_CTL_CROSS;

        ico_touch_edits_defaults(&e);
        CHECK(ico_touch_edit_parse(&e.ctl[ICO_TOUCH_RULE_FULL][confirm], confirm, "off") == 0);
        l = ico_touch_layout_edits(2340, 1080, no_insets(), ICO_TOUCH_MEDIUM, &env, &e);
        CHECK(l.rule == ICO_TOUCH_RULE_FULL && ico_touch_menu_taps(&l));
        CHECK(l.stickActive && l.lookActive);
        CHECK(look_point(&l, &lx, &ly) && free_point(&l, l.stickArea, &sx, &sy));
        CHECK(!in_area(&l.stickArea, lx, ly) && !in_area(&l.lookArea, sx, sy));
        /* the mapper still takes both: only the menus' click goes past them */
        CHECK(ico_touch_takes(&l, lx, ly) && ico_touch_takes(&l, sx, sy));
        CHECK(!ico_touch_blocks_menu_tap(&l, lx, ly, confirm));
        CHECK(!ico_touch_blocks_menu_tap(&l, sx, sy, confirm));
        /* with the other disc's confirm (working) the stick blocks, the
           look pad still not */
        CHECK(ico_touch_blocks_menu_tap(&l, sx, sy, other));
        CHECK(!ico_touch_blocks_menu_tap(&l, lx, ly, other));
        /* a working button blocks either way, a Hidden one too */
        centre_of(&l, ICO_TOUCH_B_SQUARE, &bx, &by);
        CHECK(ico_touch_blocks_menu_tap(&l, bx, by, confirm) &&
              ico_touch_blocks_menu_tap(&l, bx, by, other));
        CHECK(ico_touch_edit_parse(&e.ctl[ICO_TOUCH_RULE_FULL][ICO_TOUCH_CTL_SQUARE],
                                   ICO_TOUCH_CTL_SQUARE, "hidden") == 0);
        l = ico_touch_layout_edits(2340, 1080, no_insets(), ICO_TOUCH_MEDIUM, &env, &e);
        CHECK(ico_touch_blocks_menu_tap(&l, bx, by, confirm));
        /* the Off confirm's own place is a click */
        centre_of(&l, k == 0 ? ICO_TOUCH_B_CROSS : ICO_TOUCH_B_CIRCLE, &bx, &by);
        CHECK(!ico_touch_blocks_menu_tap(&l, bx, by, confirm) || in_area(&l.stickArea, bx, by));
    }

    /* the D-pad Off with Cross working: the stick still blocks (it moves the
       cursor, Cross confirms), the look pad does not; the stick Off never */
    ico_touch_edits_defaults(&e);
    CHECK(ico_touch_edit_parse(&e.ctl[ICO_TOUCH_RULE_FULL][ICO_TOUCH_CTL_DPAD], ICO_TOUCH_CTL_DPAD,
                               "off") == 0);
    l = ico_touch_layout_edits(2340, 1080, no_insets(), ICO_TOUCH_MEDIUM, &env, &e);
    CHECK(ico_touch_menu_taps(&l) && free_point(&l, l.stickArea, &sx, &sy));
    CHECK(ico_touch_blocks_menu_tap(&l, sx, sy, ICO_TOUCH_CTL_CROSS));
    CHECK(look_point(&l, &lx, &ly) && !ico_touch_blocks_menu_tap(&l, lx, ly, ICO_TOUCH_CTL_CROSS));
    CHECK(ico_touch_edit_parse(&e.ctl[ICO_TOUCH_RULE_FULL][ICO_TOUCH_CTL_STICK],
                               ICO_TOUCH_CTL_STICK, "off") == 0);
    l = ico_touch_layout_edits(2340, 1080, no_insets(), ICO_TOUCH_MEDIUM, &env, &e);
    CHECK(!l.stickActive && !ico_touch_blocks_menu_tap(&l, sx, sy, ICO_TOUCH_CTL_CROSS));
}

/* the menu row probe the menu layer registers: a row where y is in the band */
static int probe_row(float nx, float ny, int *layout, int *row)
{
    (void)nx;
    if (ny >= 0.0f && ny <= 1.0f) {
        *layout = 3;
        *row = 7;
        return 1;
    }
    return 0;
}

static int probe_none(float nx, float ny, int *layout, int *row)
{
    (void)nx, (void)ny, (void)layout, (void)row;
    return 0;
}

/* what the device layer (input_sdl.c touch_menu_tap) decides for a finger
   going down at (x, y): 1 the row takes it (clicked, never shown to the
   controls), 0 the controls get it. menu is ico_pointer_menu(). */
static int row_takes(const IcoTouchLayout *l, int menu, float x, float y, int confirm)
{
    int ctl = -1;
    int cover;

    if (!menu || !ico_touch_menu_taps(l)) {
        return 0;
    }
    cover = ico_touch_menu_tap_cover(l, x, y, confirm, &ctl);
    if (cover == ICO_TOUCH_COVER_NONE) {
        return 1;
    }
    return cover == ICO_TOUCH_COVER_HIDDEN &&
           ico_pointer_row_at(x / (float)l->outW, y / (float)l->outH, NULL, NULL);
}

/* A tap on a menu row against a control under it: a Hidden Triangle (not
   drawn) over a row gives way, the row is clicked and Triangle is not
   pressed; a shown one wins and is pressed; with no menu up the Hidden one
   takes the finger as in play. Hidden Start (the report) the same; a Hidden
   control with no row under the finger keeps the finger. */
static void test_menu_tap_cover(void)
{
    const IcoTouchEnv env = env_of(420.0f, ICO_TOUCH_FOLD_NONE, 0, 0, 0, 0, 0, 0);

    static const struct {
        int ctl, zone;
        unsigned int pad;
    } kC[] = {{ICO_TOUCH_CTL_TRIANGLE, ICO_TOUCH_B_TRIANGLE, ICO_PAD_TRIANGLE},
              {ICO_TOUCH_CTL_START, ICO_TOUCH_B_START, ICO_PAD_START}};

    IcoTouchEdits e;
    IcoTouchLayout l;
    IcoTouchState t;
    IcoVirtualPad v;
    float x, y;
    int k, ctl = -1, layout = -1, row = -1;

    CHECK(!ico_pointer_row_at(0.5f, 0.5f, NULL, NULL)); /* no probe: no row */
    ico_pointer_set_row_probe(probe_row);
    CHECK(ico_pointer_row_at(0.5f, 0.5f, &layout, &row) && layout == 3 && row == 7);
    for (k = 0; k < 2; k++) {
        int pass;

        for (pass = 0; pass < 3; pass++) {
            /* pass 0: Hidden, 1: shown, 2: Hidden with Cross working (no taps) */
            ico_touch_edits_defaults(&e);
            if (pass != 2) {
                CHECK(ico_touch_edit_parse(&e.ctl[ICO_TOUCH_RULE_FULL][ICO_TOUCH_CTL_CROSS],
                                           ICO_TOUCH_CTL_CROSS, "off") == 0);
            }
            if (pass != 1) {
                CHECK(ico_touch_edit_parse(&e.ctl[ICO_TOUCH_RULE_FULL][kC[k].ctl], kC[k].ctl,
                                           "hidden") == 0);
            }
            l = ico_touch_layout_edits(2340, 1080, no_insets(), ICO_TOUCH_MEDIUM, &env, &e);
            g_l = &l;
            centre_of(&l, kC[k].zone, &x, &y);
            ico_pointer_set_row_probe(probe_row);
            CHECK(ico_touch_menu_tap_cover(&l, x, y, ICO_TOUCH_CTL_CROSS, &ctl) ==
                      (pass == 1 ? ICO_TOUCH_COVER_SHOWN : ICO_TOUCH_COVER_HIDDEN) &&
                  ctl == kC[k].ctl);
            /* the row wins over a Hidden control only; a shown one wins; Cross
               working: no row taps at all */
            CHECK(row_takes(&l, 1, x, y, ICO_TOUCH_CTL_CROSS) == (pass == 0));
            /* no menu up: gameplay, the control keeps the finger */
            CHECK(!row_takes(&l, 0, x, y, ICO_TOUCH_CTL_CROSS));
            /* a Hidden control with no row under the finger keeps it */
            ico_pointer_set_row_probe(probe_none);
            CHECK(!row_takes(&l, 1, x, y, ICO_TOUCH_CTL_CROSS));
            /* a finger the controls do get presses the control, Hidden or shown */
            memset(&t, 0, sizeof(t));
            ico_touch_reset(&t, 1 * S);
            ev(&t, 1, x, y, ICO_TOUCH_DOWN, 1 * S);
            v = step(&t, 1 * S);
            CHECK(v.buttons == kC[k].pad);
        }
    }
    /* the stick: Hidden gives way, drawn wins (Cross Off, Circle confirms on
       the Japanese disc's side) */
    ico_touch_edits_defaults(&e);
    CHECK(ico_touch_edit_parse(&e.ctl[ICO_TOUCH_RULE_FULL][ICO_TOUCH_CTL_CROSS],
                               ICO_TOUCH_CTL_CROSS, "off") == 0);
    l = ico_touch_layout_edits(2340, 1080, no_insets(), ICO_TOUCH_MEDIUM, &env, &e);
    CHECK(ico_touch_menu_tap_cover(&l, l.stickHomeX, l.stickHomeY, ICO_TOUCH_CTL_CIRCLE, &ctl) ==
              ICO_TOUCH_COVER_SHOWN &&
          ctl == ICO_TOUCH_CTL_STICK);
    CHECK(ico_touch_edit_parse(&e.ctl[ICO_TOUCH_RULE_FULL][ICO_TOUCH_CTL_STICK],
                               ICO_TOUCH_CTL_STICK, "hidden") == 0);
    l = ico_touch_layout_edits(2340, 1080, no_insets(), ICO_TOUCH_MEDIUM, &env, &e);
    CHECK(ico_touch_menu_tap_cover(&l, l.stickHomeX, l.stickHomeY, ICO_TOUCH_CTL_CIRCLE, &ctl) ==
              ICO_TOUCH_COVER_HIDDEN &&
          ctl == ICO_TOUCH_CTL_STICK);
    /* the boxes the start-up lines print */
    {
        IcoTouchRect b;

        CHECK(ico_touch_ctl_box(&l, ICO_TOUCH_CTL_START, &b) && b.w > 0.0f && b.h > 0.0f);
        CHECK(ico_touch_ctl_box(&l, ICO_TOUCH_CTL_DPAD, &b) && b.w > 0.0f);
        CHECK(!ico_touch_ctl_box(&l, ICO_TOUCH_CTL_COUNT, &b));
    }
    ico_pointer_set_row_probe(NULL);
}

/* Review finding 4: the row tap's finger mark (touch_eaten.h, as
   input_sdl.c drives it).  The row eats finger 0: its MOVE and UP stay from
   the controls, and the UP lets it go.  A row tap that opens the touch
   editor: its lift goes to the editor, the editor's opening (and closing)
   drops the mark, so the next finger 0 reaches the controls for its DOWN,
   MOVE and UP.  A DOWN of the marked id is a new finger.  Another finger's
   events and cancel are never the row's. */
static void test_menu_tap_eaten(void)
{
    IcoTouchEaten e;

    memset(&e, 0, sizeof(e));
    /* the row eats finger 0 down to its lift */
    CHECK(!ico_touch_eaten_event(&e, 0, ICO_TOUCH_DOWN));
    ico_touch_eaten_take(&e, 0);
    CHECK(ico_touch_eaten_event(&e, 0, ICO_TOUCH_MOVE));
    CHECK(!ico_touch_eaten_event(&e, 1, ICO_TOUCH_MOVE));
    CHECK(!ico_touch_eaten_event(&e, 1, ICO_TOUCH_CANCEL));
    CHECK(ico_touch_eaten_event(&e, 0, ICO_TOUCH_UP));
    CHECK(!e.on);
    CHECK(!ico_touch_eaten_event(&e, 0, ICO_TOUCH_DOWN));
    CHECK(!ico_touch_eaten_event(&e, 0, ICO_TOUCH_UP));
    /* the tap opens the editor: its lift goes there, the mark is dropped
       (ico_input_sdl_touch_edit_begin, touch_tap_drop) */
    ico_touch_eaten_take(&e, 0);
    ico_touch_eaten_drop(&e); /* the editor opens */
    ico_touch_eaten_drop(&e); /* ... and closes */
    CHECK(!ico_touch_eaten_event(&e, 0, ICO_TOUCH_DOWN));
    CHECK(!ico_touch_eaten_event(&e, 0, ICO_TOUCH_MOVE));
    CHECK(!ico_touch_eaten_event(&e, 0, ICO_TOUCH_UP));
    /* the mark kept by a lost lift: a DOWN of its id is a new finger */
    ico_touch_eaten_take(&e, 0);
    CHECK(!ico_touch_eaten_event(&e, 0, ICO_TOUCH_DOWN));
    CHECK(!ico_touch_eaten_event(&e, 0, ICO_TOUCH_MOVE));
    CHECK(!ico_touch_eaten_event(&e, 0, ICO_TOUCH_UP));
    /* its cancel lets it go too */
    ico_touch_eaten_take(&e, 2);
    CHECK(ico_touch_eaten_event(&e, 2, ICO_TOUCH_CANCEL));
    CHECK(!e.on);
}

/* L3 and R3 (touch_gate.c): left out with their settings Off, on the screen
   with them on, and nothing else moves. Over the shape table at every size
   (FULL, SPLIT and TABLETOP among them): the gate off and on give the same
   layout to the byte but L3's and R3's alpha and active and the absent
   mask, so the other 14 zones, the areas, the unit and the rule are
   unchanged, and the gate-off layout is the one the tests above pin; on,
   L3 and R3 pass every gap rule; each setting brings its own button only. */
static void test_gate_layouts(void)
{
    static const int kYorda[3] = {ICO_YORDA_LOOK_OFF, ICO_YORDA_LOOK_HOLD, ICO_YORDA_LOOK_TOGGLE};
    unsigned int rules = 0;
    int r, sz, y, c;

    /* the one function: L3 out while Look at Yorda is Off, R3 while Camera
       reset is Off */
    for (y = 0; y < 3; y++) {
        for (c = 0; c < 2; c++) {
            const unsigned int want =
                (kYorda[y] == ICO_YORDA_LOOK_OFF ? 1u << ICO_TOUCH_CTL_L3 : 0u) |
                (c == 0 ? 1u << ICO_TOUCH_CTL_R3 : 0u);

            ico_touch_gate_set(kYorda[y], c);
            CHECK(ico_touch_gate_absent() == want);
            CHECK(ico_touch_layout(1920, 1080, no_insets(), ICO_TOUCH_MEDIUM).absent == want);
        }
    }
    gate_on(0, 0);
    CHECK(ico_touch_gate_absent() == ICO_TOUCH_GATED);

    for (r = 0; r < SHAPE_COUNT; r++) {
        for (sz = 0; sz < 3; sz++) {
            IcoTouchLayout off, on, mixed;
            int z;

            gate_on(0, 0);
            off = shape_layout(&s_shapes[r], sz);
            gate_on(1, 1);
            on = shape_layout(&s_shapes[r], sz);
            gate_on(0, 0);
            rules |= 1u << on.rule;
            CHECK(off.absent == ICO_TOUCH_GATED && on.absent == 0);
            CHECK(off.rule == on.rule && off.unit == on.unit);
            for (z = 0; z < ICO_TOUCH_BUTTONS; z++) {
                const IcoTouchButton *a = &off.button[z], *b = &on.button[z];

                CHECK(memcmp(&a->rect, &b->rect, sizeof(a->rect)) == 0 && a->round == b->round &&
                      a->pad == b->pad && b->alpha == 1.0f && b->active == 1);
                if (z == ICO_TOUCH_B_L3 || z == ICO_TOUCH_B_R3) {
                    CHECK(a->alpha == 0.0f && a->active == 0 && a->round);
                    CHECK(ico_touch_zone_absent(&off, z) && !ico_touch_zone_absent(&on, z));
                } else {
                    CHECK(memcmp(a, b, sizeof(*a)) == 0);
                    CHECK(!ico_touch_zone_absent(&off, z));
                }
            }
            /* the off layout with the two buttons and the mask from the on
               one is the on one to the byte */
            memcpy(&mixed, &off, sizeof(mixed));
            memcpy(&mixed.button[ICO_TOUCH_B_L3], &on.button[ICO_TOUCH_B_L3],
                   sizeof(mixed.button[0]));
            memcpy(&mixed.button[ICO_TOUCH_B_R3], &on.button[ICO_TOUCH_B_R3],
                   sizeof(mixed.button[0]));
            mixed.absent = on.absent;
            CHECK(memcmp(&mixed, &on, sizeof(on)) == 0);
            CHECK(ico_touch_ctl_state(&off, ICO_TOUCH_CTL_L3) == ICO_TOUCH_OFF &&
                  ico_touch_ctl_state(&off, ICO_TOUCH_CTL_R3) == ICO_TOUCH_OFF);
            CHECK(ico_touch_ctl_state(&on, ICO_TOUCH_CTL_L3) == ICO_TOUCH_SHOWN &&
                  ico_touch_ctl_state(&on, ICO_TOUCH_CTL_R3) == ICO_TOUCH_SHOWN);
            /* on: L3 in the stick's area, R3 on the look pad, every rule
               of the layout kept */
            check_layout_common(&on);
            CHECK(rect_inside(&on.button[ICO_TOUCH_B_L3].rect, &on.stickArea));
            CHECK(rect_inside(&on.button[ICO_TOUCH_B_R3].rect, &on.lookArea));
        }
    }
    CHECK(rules == ((1u << ICO_TOUCH_RULE_FULL) | (1u << ICO_TOUCH_RULE_SPLIT) |
                    (1u << ICO_TOUCH_RULE_TABLETOP)));
}

/* L3 and R3 under a finger: pressed with the gate on (one setting each),
   with it off the finger is the stick's (L3's place) or the look pad's
   (R3's), as before the buttons existed; in Always, Start only in scenes
   both fade with the other controls that lack Start */
static void test_gate_presses(void)
{
    IcoTouchLayout l;
    IcoTouchState t;
    IcoVirtualPad v;
    IcoTouchSceneFade f;
    float lx, ly, rx, ry;
    int on;

    for (on = 0; on < 2; on++) {
        gate_on(on, on);
        l = ico_touch_layout(1920, 1080, no_insets(), ICO_TOUCH_MEDIUM);
        g_l = &l;
        centre_of(&l, ICO_TOUCH_B_L3, &lx, &ly);
        centre_of(&l, ICO_TOUCH_B_R3, &rx, &ry);
        CHECK(in_area(&l.stickArea, lx, ly) && in_area(&l.lookArea, rx, ry));
        memset(&t, 0, sizeof(t));
        ico_touch_reset(&t, 1 * S);
        ev(&t, 1, lx, ly, ICO_TOUCH_DOWN, 1 * S);
        v = step(&t, 1 * S);
        CHECK(v.buttons == (on ? (unsigned int)ICO_PAD_L3 : 0u) && t.stickActive == !on);
        CHECK(ico_touch_pressed_pad(&t, &l) == (on ? (unsigned int)ICO_PAD_L3 : 0u));
        ev(&t, 2, rx, ry, ICO_TOUCH_DOWN, 1 * S);
        v = step(&t, 1 * S);
        CHECK(v.buttons == (on ? (unsigned int)(ICO_PAD_L3 | ICO_PAD_R3) : 0u) &&
              t.lookActive == !on);
        ev(&t, 1, lx, ly, ICO_TOUCH_UP, 1 * S);
        ev(&t, 2, rx, ry, ICO_TOUCH_UP, 1 * S);
        CHECK(step(&t, 1 * S).buttons == 0);
        CHECK(ico_touch_takes(&l, lx, ly) && ico_touch_takes(&l, rx, ry)); /* areas or buttons */
        /* a scene in Always, Start only in scenes: faded with the others */
        memset(&f, 0, sizeof(f));
        ico_touch_scene_alpha(&l, &f, ICO_TOUCH_MODE_ALWAYS_SCENES, 1, 1 * S);
        CHECK(l.button[ICO_TOUCH_B_L3].alpha == 0.0f && l.button[ICO_TOUCH_B_R3].alpha == 0.0f &&
              l.button[ICO_TOUCH_B_START].alpha == 1.0f);
    }
    gate_on(0, 0);
}

int scePadRead(int port, int slot, void *data); /* pad_host.c, port/compat/libpad.h */

/* the game's read of port 0: whether the logical word holds bit */
static int game_reads(unsigned int bit)
{
    unsigned char d[32];
    unsigned int word;

    CHECK(scePadRead(0, 0, d) == 32);
    word = ~(((unsigned int)d[2] << 8) | d[3]) & 0xFFFFu;
    CHECK(ico_pad_menu_word(d) == word); /* the menus have a kept tap too */
    return (word & bit) != 0;
}

/* One run on the clock of 600ths of a second: the display's vsync every 5
   (120 Hz: the touch step, the pad set, the hold as input_sdl.c touch_step
   makes them), the game's read every `period` from `phase` (12: 50 Hz, 10:
   60 Hz), a vsync and a read at the same instant in that order.  A finger
   goes down on zone z just before the step at 600; steps 1 lifts it before
   that same step (the mapper's tap, held for that one step), steps n > 1
   just before the step n vsyncs later (held for the n steps 600 ..
   600 + 5 (n - 1)).
   Returns the reads that saw bit; *held the steps whose pad had it. */
static int tap_run(const IcoTouchLayout *l, int z, unsigned int bit, int period, int phase,
                   int hold, int steps, int *held)
{
    IcoTouchState t;
    IcoVirtualPad v;
    float x, y;
    int u, seen = 0;

    g_l = l;
    memset(&t, 0, sizeof(t));
    ico_touch_reset(&t, 1 * S);
    ico_input_set_live(0); /* nothing kept from the last run */
    ico_input_set_live(1);
    centre_of(l, z, &x, &y);
    *held = 0;
    for (u = 0; u < 1200; u++) {
        const uint64_t now = 1 * S + (uint64_t)u * (S / 600);

        if (u % 5 == 0) {
            int merged;

            if (u == 600) {
                ev(&t, 1, x, y, ICO_TOUCH_DOWN, now);
            }
            if (u == (steps == 1 ? 600 : 600 + 5 * steps)) {
                /* steps 1: down and up between two steps, the mapper's tap;
                   else a lift before the step after the last held one */
                ev(&t, 1, x, y, ICO_TOUCH_UP, now);
            }
            memset(&v, 0, sizeof(v));
            merged = ico_touch_update(&t, l, ICO_TOUCH_MODE_ALWAYS, 0, &v, now);
            *held += (v.buttons & bit) != 0;
            ico_input_set_vpad(&v);
            if (hold) {
                ico_input_tap_hold(0, merged ? ico_touch_pressed_pad(&t, l) : 0u, 0xFFFFu, now);
            }
        }
        if (u >= phase && (u - phase) % period == 0) {
            seen += game_reads(bit);
        }
    }
    ico_input_set_live(0);
    return seen;
}

/* A touch tap of a button (L3, R3, Cross, Start) held for one vsync reaches exactly one game
   read (input.h ico_input_tap_hold), at game rates of 50 and 60 Hz on a
   120 Hz display, at every phase of the read against the vsync: without
   the hold some phases miss it (the path matters), with it none does and
   none sees it twice; the reads the hold alone carried are counted. A
   press held 30 vsyncs is read as it was without the hold (the live pad's
   from the first read on). With the gate off the tap presses nothing. */
static void test_tap_hold(void)
{
    static const int kPeriod[2] = {12, 10};
    static const int kZone[4] = {ICO_TOUCH_B_L3, ICO_TOUCH_B_R3, ICO_TOUCH_B_CROSS,
                                 ICO_TOUCH_B_START};
    static const unsigned int kBit[4] = {ICO_PAD_L3, ICO_PAD_R3, ICO_PAD_CROSS, ICO_PAD_START};
    IcoTouchLayout l;
    int p, k, phase, held, missed = 0;
    unsigned long kept0;

    gate_on(1, 1);
    l = ico_touch_layout(2340, 1080, no_insets(), ICO_TOUCH_MEDIUM);
    for (p = 0; p < 2; p++) {
        for (k = 0; k < 4; k++) {
            int lost = 0;

            for (phase = 0; phase < kPeriod[p]; phase++) {
                const int bare = tap_run(&l, kZone[k], kBit[k], kPeriod[p], phase, 0, 1, &held);
                int kept;

                CHECK(held == 1 && bare <= 1);
                lost += bare == 0;
                kept0 = ico_input_tap_kept();
                kept = tap_run(&l, kZone[k], kBit[k], kPeriod[p], phase, 1, 1, &held);
                if (kept != 1) {
                    fprintf(stderr, "  tap hold: period %d zone %d phase %d: %d reads\n",
                            kPeriod[p], kZone[k], phase, kept);
                    CHECK(0);
                }
                CHECK(held == 1);
                /* the hold alone carried it exactly where the bare run lost it */
                CHECK(ico_input_tap_kept() - kept0 == (bare == 0 ? 1ul : 0ul));
                /* held 30 vsyncs: read as without the hold */
                kept = tap_run(&l, kZone[k], kBit[k], kPeriod[p], phase, 1, 30, &held);
                CHECK(held == 30 && kept >= 1);
                CHECK(kept == tap_run(&l, kZone[k], kBit[k], kPeriod[p], phase, 0, 30, &held));
                CHECK(held == 30);
            }
            /* 50 Hz: 7 of the 12 phases put no read inside the tap's
               vsync; 60 Hz: 5 of the 10 */
            CHECK(lost == (kPeriod[p] == 12 ? 7 : 5));
            missed += lost;
        }
    }
    CHECK(missed > 0);
    /* the gate off: L3's place is the stick's, nothing to read */
    gate_on(0, 0);
    l = ico_touch_layout(2340, 1080, no_insets(), ICO_TOUCH_MEDIUM);
    CHECK(tap_run(&l, ICO_TOUCH_B_L3, ICO_PAD_L3, 10, 0, 1, 1, &held) == 0 && held == 0);
}

/* Where L3 lands on a control the player moved there (here: on Cross),
   a touch presses Cross (the lowest zone wins) and the overlay draws Cross
   after L3, on top, so what shows on top is what a touch does; every zone
   is drawn once. */
static void test_draw_order(void)
{
    IcoTouchLayout l;
    IcoTouchState t;
    IcoVirtualPad v;
    int pos[ICO_TOUCH_BUTTONS], i, z, once = 1;
    float x, y;

    for (z = 0; z < ICO_TOUCH_BUTTONS; z++) {
        pos[z] = -1;
    }
    for (i = 0; i < ICO_TOUCH_BUTTONS; i++) {
        z = ico_touch_draw_zone(i);
        once &= z >= 0 && z < ICO_TOUCH_BUTTONS && pos[z] < 0;
        if (z >= 0 && z < ICO_TOUCH_BUTTONS) {
            pos[z] = i;
        }
    }
    CHECK(once);
    gate_on(1, 0);
    l = ico_touch_layout(2340, 1080, no_insets(), ICO_TOUCH_MEDIUM);
    g_l = &l;
    CHECK(!ico_touch_zone_absent(&l, ICO_TOUCH_B_L3) && l.button[ICO_TOUCH_B_L3].active);
    l.button[ICO_TOUCH_B_L3].rect = l.button[ICO_TOUCH_B_CROSS].rect;
    l.button[ICO_TOUCH_B_L3].round = l.button[ICO_TOUCH_B_CROSS].round;
    centre_of(&l, ICO_TOUCH_B_CROSS, &x, &y);
    memset(&t, 0, sizeof(t));
    ico_touch_reset(&t, 1 * S);
    ev(&t, 1, x, y, ICO_TOUCH_DOWN, 1 * S);
    memset(&v, 0, sizeof(v));
    (void)ico_touch_update(&t, &l, ICO_TOUCH_MODE_ALWAYS, 0, &v, 1 * S);
    CHECK((v.buttons & ICO_PAD_CROSS) != 0 && (v.buttons & ICO_PAD_L3) == 0);
    CHECK(pos[ICO_TOUCH_B_CROSS] > pos[ICO_TOUCH_B_L3]);
    /* every pair: the zone a shared touch presses is drawn after the other */
    for (z = 1; z < ICO_TOUCH_BUTTONS; z++) {
        CHECK(pos[z - 1] > pos[z]);
    }
    gate_on(0, 0);
}

/* A kept press the game never reads is dropped after
   ICO_INPUT_TAP_MAX_CALLS vsyncs (a long disc read, the app in the
   background: a real controller's press would be lost too), and nothing is
   kept while a pad script drives port 0 (its frame is read, not the live
   pad's), so no old press reaches the first read after it. */
static void test_tap_drop(void)
{
    const unsigned int m = ICO_PAD_L3 | ICO_PAD_R3;
    int i;

    ico_input_set_live(1);
    ico_input_tap_hold(0, ICO_PAD_L3, m, 0);
    ico_input_tap_hold(0, 0, m, 0);
    CHECK(ico_input_tap_held(0) == ICO_PAD_L3);
    for (i = 1; i < ICO_INPUT_TAP_MAX_CALLS; i++) {
        ico_input_tap_hold(0, 0, m, 0);
    }
    CHECK(ico_input_tap_held(0) == ICO_PAD_L3); /* 30 vsyncs after it: still kept */
    ico_input_tap_hold(0, 0, m, 0);
    CHECK(ico_input_tap_held(0) == 0); /* the 31st: dropped */
    /* by time: two calls and more than 0.5 s without a read */
    ico_input_tap_hold(0, ICO_PAD_CROSS, 0xFFFFu, 1 * S);
    ico_input_tap_hold(0, 0, 0xFFFFu, 4 * S);
    CHECK(ico_input_tap_held(0) == ICO_PAD_CROSS);
    ico_input_tap_hold(0, 0, 0xFFFFu, 4 * S + 1);
    CHECK(ico_input_tap_held(0) == 0);
    /* a slide across the d-pad: the last direction */
    ico_input_tap_hold(0, ICO_PAD_UP, 0xFFFFu, 5 * S);
    ico_input_tap_hold(0, ICO_PAD_DOWN, 0xFFFFu, 5 * S);
    CHECK(ico_input_tap_held(0) == ICO_PAD_DOWN);
    /* a save state loaded */
    ico_input_state_loaded();
    CHECK(ico_input_tap_held(0) == 0);
    ico_input_tap_hold(0, 0, 0xFFFFu, 5 * S);
    /* a new press after it is kept again */
    ico_input_tap_hold(0, ICO_PAD_R3, m, 0);
    CHECK(ico_input_tap_held(0) == ICO_PAD_R3);
    /* a pad script on port 0: the hold cleared, nothing kept */
    CHECK(ico_pad_script_parse("0 0000 128 128 128 128\n", "tap_drop") == 0 &&
          ico_pad_script_active());
    ico_input_tap_hold(0, 0, m, 0);
    CHECK(ico_input_tap_held(0) == 0);
    ico_input_tap_hold(0, ICO_PAD_L3, m, 0);
    CHECK(ico_input_tap_held(0) == 0);
    ico_pad_script_clear();
    /* the script ended: a new press is kept again */
    ico_input_tap_hold(0, 0, m, 0);
    ico_input_tap_hold(0, ICO_PAD_L3, m, 0);
    CHECK(ico_input_tap_held(0) == ICO_PAD_L3);
    ico_input_set_live(0);
}

int main(void)
{
    test_menu_tap_eaten();
    test_layouts();
    test_fold_rules();
    test_stick();
    test_dpad();
    test_buttons();
    test_look();
    test_visibility();
    test_merged_frame();
    test_stick_every_direction();
    test_gamepad_drop();
    test_hidden_off();
    test_menu_tap_areas();
    test_menu_tap_cover();
    test_gate_layouts();
    test_gate_presses();
    test_tap_hold();
    test_tap_drop();
    test_draw_order();
    if (failures != 0) {
        fprintf(stderr, "touch_test: %d failure(s)\n", failures);
        return 1;
    }
    printf("touch_test: ok\n");
    return 0;
}
