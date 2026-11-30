/* rd_lowfx_test: the low effects' gate and mode decision, pure
 * (port/render/rd_lowfx_gate.c; rd_lowfx.h says the rule).  The cases are
 * port/render/test/lowfx_gate.py --selftest's, built the same way in whole
 * numbers, with the same verdicts (rd_lowfx_gate_py runs that side):
 *
 *   a 96 x 64 picture on a flat base of 160 grey, a shadow to the right of a
 *   vertical edge e, its change ramping from 0 to its depth d over w texels
 *   (dk(x) = (d t + w) / (2 w), t = 2 x + 1 - 2 e held to 0 .. 2 w), the rule
 *   a reach of 8 texels each way, 6 levels and 35 % of the larger change,
 *   darkness within 10 %, 128 levels, the share unbounded but in its case:
 *     same            the same picture: holds, nothing differs
 *     shift 4         the edge 4 texels on: holds (within the reach)
 *     shift 14        14 texels on: fails, pixels moved
 *     width           a ramp of 6 against 16 about the same edge: holds
 *     missing         no shadow: fails
 *     bar 30          4 columns deep in the shadow 30 % lighter: holds
 *     bar 75          the same 75 % lighter: fails, pixels moved
 *     darkness 12     the shadow 12 % lighter everywhere: fails on darkness
 *     plain shift 4   no base (the pictures themselves): holds
 *     plain shift 14  no base: fails
 *     spot            one black pixel outside the shadow: fails (160 levels)
 *     share           shift 4 with the share bound at 10 %: fails
 * and rd_lowfx_shadow_rule's reach at 2x, 2.8125 x 2.41 and 1x, and the
 * mode's decision for every word, row, release candidate and loss. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_lowfx.h"

#define W 96u
#define H 64u
#define BASE 160

static int s_fail;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__);                                   \
            fprintf(stderr, __VA_ARGS__);                                                          \
            fprintf(stderr, "\n");                                                                 \
            s_fail++;                                                                              \
        }                                                                                          \
    } while (0)

static int ramp(int x, int e, int w, int d)
{
    int t = 2 * x + 1 - 2 * e;
    t = t < 0 ? 0 : (t > 2 * w ? 2 * w : t);
    return (d * t + w) / (2 * w);
}

/* the shadow (e, w, d); bar columns b0 .. b0 + 3 at depth bd where b0 >= 0 */
static void paint(uint8_t *px, int e, int w, int d, int b0, int bd)
{
    for (uint32_t y = 0; y < H; y++) {
        for (uint32_t x = 0; x < W; x++) {
            int dk = d > 0 ? ramp((int)x, e, w, d) : 0;
            if (b0 >= 0 && (int)x >= b0 && (int)x < b0 + 4) {
                dk = bd;
            }
            const int v = BASE - dk;
            uint8_t *p = &px[((size_t)y * W + x) * 4u];
            p[0] = p[1] = p[2] = (uint8_t)(v < 0 ? 0 : v);
            p[3] = 255;
        }
    }
}

static RdLowfxRule testRule(void)
{
    RdLowfxRule r;
    memset(&r, 0, sizeof(r));
    r.reachX = r.reachY = 8;
    r.nearLevels = 6;
    r.relPct = 35;
    r.darkPct = 10;
    r.levels = 128;
    r.anyPpm = 1000000;
    return r;
}

typedef struct Case {
    const char *name;
    int le, lw, ld, lb, lbd; /* the low picture */
    int plain;               /* no base: the pictures themselves */
    int spot;                /* one black pixel at (20, 30) */
    uint32_t anyPpm;         /* 0: the test rule's */
    int holds;
    int moved; /* 1: some moved, 0: none, -1: not judged */
} Case;

static const Case kCases[] = {
    {"same", 40, 10, 80, -1, 0, 0, 0, 0, 1, 0},
    {"shift 4", 44, 10, 80, -1, 0, 0, 0, 0, 1, 0},
    {"shift 14", 54, 10, 80, -1, 0, 0, 0, 0, 0, 1},
    {"width", 40, 16, 80, -1, 0, 0, 0, 0, 1, 0},
    {"missing", 40, 10, 0, -1, 0, 0, 0, 0, 0, 1},
    {"bar 30", 40, 10, 80, 70, 56, 0, 0, 0, 1, 0},
    {"bar 75", 40, 10, 80, 70, 20, 0, 0, 0, 0, 1},
    {"darkness 12", 40, 10, 70, -1, 0, 0, 0, 0, 0, 0},
    {"plain shift 4", 44, 10, 80, -1, 0, 1, 0, 0, 1, 0},
    {"plain shift 14", 54, 10, 80, -1, 0, 1, 0, 0, 0, 1},
    {"spot", 40, 10, 80, -1, 0, 0, 1, 0, 0, 1},
    {"share", 44, 10, 80, -1, 0, 0, 0, 100000, 0, 0},
};

static void testGate(void)
{
    uint8_t *ref = malloc(W * H * 4u), *low = malloc(W * H * 4u);
    if (!ref || !low) {
        CHECK(0, "no memory");
        free(ref);
        free(low);
        return;
    }
    paint(ref, 40, 10, 80, -1, 0);
    static const uint8_t flat[3] = {BASE, BASE, BASE};
    for (size_t i = 0; i < sizeof(kCases) / sizeof(kCases[0]); i++) {
        const Case *c = &kCases[i];
        paint(low, c->le, c->lw, c->ld, c->lb, c->lbd);
        if (c->spot) {
            uint8_t *p = &low[((size_t)30 * W + 20) * 4u];
            p[0] = p[1] = p[2] = 0;
        }
        RdLowfxRule r = testRule();
        if (c->anyPpm) {
            r.anyPpm = c->anyPpm;
        }
        RdLowfxGate g;
        const bool ok = rd_lowfx_gate(ref, low, NULL, c->plain ? NULL : flat, W, H, W * 4u, &r, &g);
        char words[320];
        rd_lowfx_gate_words(&g, &r, words, sizeof(words));
        printf("  %-15s %s: %s\n", c->name, g.holds ? "holds" : "fails", words);
        CHECK(ok, "%s: not compared", c->name);
        CHECK((int)g.holds == c->holds, "%s: holds %d, want %d", c->name, (int)g.holds, c->holds);
        if (c->moved >= 0) {
            CHECK((g.moved != 0) == (c->moved != 0), "%s: %llu moved", c->name,
                  (unsigned long long)g.moved);
        }
        CHECK(g.based == !c->plain, "%s: based %d", c->name, (int)g.based);
        if (strcmp(c->name, "same") == 0) {
            CHECK(g.differ == 0 && g.largest == 0, "same: %llu differ",
                  (unsigned long long)g.differ);
        }
        if (strcmp(c->name, "spot") == 0) {
            CHECK(g.largest == 160u, "spot: largest %u", g.largest);
        }
        if (strcmp(c->name, "darkness 12") == 0) {
            CHECK(g.darkRef > 0.0 && g.darkLow / g.darkRef < 0.9, "darkness: %f of %f", g.darkLow,
                  g.darkRef);
        }
    }
    /* a picture that cannot be read */
    RdLowfxRule r = testRule();
    RdLowfxGate g;
    CHECK(!rd_lowfx_gate(NULL, low, NULL, flat, W, H, W * 4u, &r, &g), "NULL accepted");
    CHECK(!rd_lowfx_gate(ref, low, NULL, flat, W, H, W * 2u, &r, &g), "short stride accepted");
    free(ref);
    free(low);
}

static void testRuleOf(void)
{
    const RdLowfxRule a = rd_lowfx_shadow_rule(2.0f, 2.0f);
    CHECK(a.reachX == 8u && a.reachY == 8u, "2x: reach %u x %u", a.reachX, a.reachY);
    CHECK(a.nearLevels == RD_LOWFX_SHADOW_NEAR && a.relPct == RD_LOWFX_SHADOW_REL_PCT &&
              a.darkPct == RD_LOWFX_SHADOW_DARK_PCT && a.levels == RD_LOWFX_SHADOW_LEVELS &&
              a.anyPpm == RD_LOWFX_SHADOW_ANY_PPM,
          "2x: the header's numbers");
    const RdLowfxRule b = rd_lowfx_shadow_rule(2.8125f, 2.41071f);
    CHECK(b.reachX == 12u && b.reachY == 10u, "the owner's Pixel: reach %u x %u", b.reachX,
          b.reachY);
    const RdLowfxRule c = rd_lowfx_shadow_rule(1.0f, 1.0f);
    CHECK(c.reachX == 4u && c.reachY == 4u, "1x: reach %u x %u", c.reachX, c.reachY);
}

static void testMode(void)
{
    struct {
        const char *env;
        bool row, rc;
        long lost;
        int mode, by;
        bool forced, held, sabotage;
    } k[] = {
        {NULL, false, false, 0, RD_LOWFX_OFF, RD_LOWFX_BY_NONE, false, false, false},
        {NULL, false, true, 0, RD_LOWFX_ON, RD_LOWFX_BY_RC, false, true, false},
        {NULL, true, false, 0, RD_LOWFX_ON, RD_LOWFX_BY_ROW, false, true, false},
        {NULL, true, true, 0, RD_LOWFX_ON, RD_LOWFX_BY_ROW, false, true, false},
        {"", false, true, 0, RD_LOWFX_ON, RD_LOWFX_BY_RC, false, true, false},
        {"0", true, true, 0, RD_LOWFX_OFF, RD_LOWFX_BY_ENV, false, false, false},
        {"1", false, false, 0, RD_LOWFX_ON, RD_LOWFX_BY_ENV, true, false, false},
        {"held", false, false, 0, RD_LOWFX_ON, RD_LOWFX_BY_ENV, false, true, false},
        {"sabotage", false, false, 0, RD_LOWFX_ON, RD_LOWFX_BY_ENV, false, true, true},
        {"yes", false, true, 0, RD_LOWFX_OFF, RD_LOWFX_BY_ENV, false, false, false},
        {NULL, false, true, 1, RD_LOWFX_OFF, RD_LOWFX_BY_LOST, false, false, false},
        {"1", false, false, 2, RD_LOWFX_OFF, RD_LOWFX_BY_LOST, false, false, false},
        {NULL, false, false, 3, RD_LOWFX_OFF, RD_LOWFX_BY_NONE, false, false, false},
    };

    for (size_t i = 0; i < sizeof(k) / sizeof(k[0]); i++) {
        int by = -1;
        bool forced = true, held = true, sabotage = true;
        const int m = rd_lowfx_mode_of(k[i].env, k[i].row, k[i].rc, k[i].lost, &by, &forced, &held,
                                       &sabotage);
        CHECK(m == k[i].mode && by == k[i].by && forced == k[i].forced && held == k[i].held &&
                  sabotage == k[i].sabotage,
              "mode case %zu (%s, row %d, rc %d, lost %ld): mode %d by %d forced %d held %d "
              "sabotage %d",
              i, k[i].env ? k[i].env : "none", (int)k[i].row, (int)k[i].rc, k[i].lost, m, by,
              (int)forced, (int)held, (int)sabotage);
    }
}

int main(void)
{
    printf("rd_lowfx: the gate's cases\n");
    testGate();
    testRuleOf();
    testMode();
    if (s_fail) {
        fprintf(stderr, "rd_lowfx: %d failures\n", s_fail);
        return 1;
    }
    printf("rd_lowfx: ok\n");
    return 0;
}
