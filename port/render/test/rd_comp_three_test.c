/* rd_comp_three_test.c: the shadow composites of one shadow as one draw
 * (rd_comp_three.c, rd_comp_three_math.c).
 *
 *   rd_comp_three_test cpu       (ctest rd_comp_three, ICO_RD_COMP_THREE=0):
 *                                the arithmetic (the one draw against the
 *                                three blends: within 1 level with the
 *                                blender's factor and colour exact, within
 *                                2 with the factor at 8 bits, over Cd
 *                                0-255, As 0-128 in steps of 7 and its
 *                                ends on each level, six Cs; rd_c3_cases
 *                                each at its stated distance); the
 *                                switch's words; the vertex checks, the UV
 *                                map, the rectangles; off, the hooks take
 *                                nothing (the replay's state as it was,
 *                                nothing counted); the --stats words
 *   rd_comp_three_test selftest  (ctest rd_comp_three_selftest,
 *                                ICO_RD_COMP_THREE=1): the start-up
 *                                self-test passed on the device (both
 *                                shadows of its frame as one draw each,
 *                                every texel within 2 levels), the unit
 *                                on, no validation error
 *   rd_comp_three_test sabotage  (ctest rd_comp_three_sabotage,
 *                                ICO_RD_COMP_THREE=sabotage): the
 *                                self-test refused, the unit off
 * A device mode without a usable Vulkan device: SKIP (77). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_comp_three.h"
#include "rd_internal.h"
#include "rd_replay.h"
#include "vk/rhi_vk.h"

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

/* the largest distance of the one draw (f8, s8) from today's three (q8),
 * and how many inputs are over 2, over the sampled grid */
static void sweep(bool q8, bool f8, bool s8, int *worst, long *over2, long *cases)
{
    static const int kCs[6] = {0, 32, 64, 128, 200, 255};
    int as[22], na = 0;
    for (int a = 0; a <= 126; a += 7) {
        as[na++] = a;
    }
    as[na++] = 1;
    as[na++] = 127;
    as[na++] = 128;
    *worst = 0;
    *over2 = 0;
    *cases = 0;
    for (int c = 0; c < 6; c++) {
        const int cs[3] = {kCs[c], kCs[c], kCs[c]};
        for (int i = 0; i < na; i++) {
            for (int j = 0; j < na; j++) {
                for (int k = 0; k < na; k++) {
                    const int a[3] = {as[i], as[j], as[k]};
                    for (int cd = 0; cd < 256; cd++) {
                        const int d = abs(rd_c3_model_one(cd, cs, a, 3, f8, s8) -
                                          rd_c3_model_today(cd, cs, a, 3, q8));
                        *worst = d > *worst ? d : *worst;
                        *over2 += d > 2;
                        (*cases)++;
                    }
                }
            }
        }
    }
}

static void testArithmetic(void)
{
    int worst = 0;
    long over2 = 0, cases = 0;
    sweep(false, false, false, &worst, &over2, &cases);
    printf("  exact factor and colour: the largest %d levels over %ld inputs\n", worst, cases);
    CHECK(worst <= 1, "the one draw exact: %d levels from the three (1 expected)", worst);
    sweep(true, true, false, &worst, &over2, &cases);
    printf("  the factor at 8 bits: the largest %d levels, %ld over 2\n", worst, over2);
    CHECK(worst <= 2 && over2 == 0, "the factor at 8 bits: %d levels, %ld over 2", worst, over2);
    sweep(true, true, true, &worst, &over2, &cases);
    printf("  the factor and the colour at 8 bits: the largest %d levels, %ld over 2\n", worst,
           over2);
    CHECK(worst <= 3, "both at 8 bits: %d levels (3 at most, the self-test's cases)", worst);
    /* the cases the self-test draws first, each at its distance */
    for (int i = 0; i < RD_C3_CASES; i++) {
        const RdC3Case *c = &rd_c3_cases[i];
        const int cs[3] = {c->cs, c->cs, c->cs}, a[3] = {c->a[0], c->a[1], c->a[2]};
        const int d8 = abs(rd_c3_model_one(c->cd, cs, a, 3, true, true) -
                           rd_c3_model_today(c->cd, cs, a, 3, true));
        const int d = abs(rd_c3_model_one(c->cd, cs, a, 3, true, false) -
                          rd_c3_model_today(c->cd, cs, a, 3, true));
        if (i < 9) {
            CHECK(d8 == 3, "case %d: 3 levels with both at 8 bits, %d", i, d8);
        }
        CHECK(d <= 2, "case %d: %d levels with the factor at 8 bits", i, d);
    }
    /* the identities: no level kept, one level, a level of alpha 0 */
    const int cs[3] = {50, 60, 70}, none[3] = {0, 0, 0}, one[3] = {0, 0, 128};
    CHECK(rd_c3_model_one(77, cs, none, 3, true, true) == 77, "no level kept: Cd");
    CHECK(rd_c3_model_one(77, cs, one, 3, true, true) == 70, "one level at 0x80: its Cs");
    CHECK(rd_c3_model_today(77, cs, one, 3, true) == 70, "today's: its Cs");
}

static void testEnv(void)
{
    CHECK(rd_c3_env("0") == 0 && rd_c3_env("off") == 0, "0, off");
    CHECK(rd_c3_env("1") == 1 && rd_c3_env("on") == 1, "1, on");
    CHECK(rd_c3_env("sabotage") == 2, "sabotage");
    CHECK(rd_c3_env("") == -1 && rd_c3_env("maybe") == -1, "no word");
    for (int i = 0; i < RD_C3_WHY_COUNT; i++) {
        CHECK(strcmp(rd__c3_why_text(i), "?") != 0, "why %d has words", i);
    }
}

static void quad(IcoSpriteVertex v[6], float u0, float v0, float u1, float v1, uint8_t a)
{
    const float us[6] = {u0, u1, u0, u1, u1, u0}, vs[6] = {v0, v0, v1, v0, v1, v1};
    for (int i = 0; i < 6; i++) {
        memset(&v[i], 0, sizeof(v[i]));
        v[i].x = (uint16_t)(us[i] == u0 ? 100 : 900);
        v[i].y = (uint16_t)(vs[i] == v0 ? 200 : 600);
        v[i].z = 5;
        v[i].rgba[0] = v[i].rgba[1] = v[i].rgba[2] = 0x80;
        v[i].rgba[3] = a;
        v[i].u = us[i];
        v[i].v = vs[i];
    }
}

static void testVertices(void)
{
    IcoSpriteVertex a[6], b[6];
    quad(a, 0.0f, 0.0f, 106.0f, 64.0f, 0x64);
    quad(b, 0.0f, 0.0f, 424.0f, 256.0f, 0x64);
    uint32_t packed = 0;
    CHECK(rd_c3_one_colour(a, 6, &packed) && packed == 0x64808080u, "one colour: %08X", packed);
    CHECK(rd_c3_same_places(a, b, 6), "the same places");
    b[3].rgba[1] = 0x81;
    CHECK(!rd_c3_one_colour(b, 6, &packed), "two colours");
    b[3].rgba[1] = 0x80;
    b[4].x++;
    CHECK(!rd_c3_same_places(a, b, 6), "a vertex moved");
    b[4].x--;
    /* normalised the same: the identity map */
    float map[4] = {0};
    CHECK(rd_c3_uv_map(a, 1.0f / 106.0f, 1.0f / 64.0f, 0.0f, b, 1.0f / 424.0f, 1.0f / 256.0f, 0.0f,
                       6, map),
          "the levels' UVs normalised alike");
    CHECK(map[0] > 0.999999f && map[0] < 1.000001f && map[1] > 0.999999f && map[1] < 1.000001f &&
              map[2] > -1e-6f && map[2] < 1e-6f,
          "the identity: %g %g %g %g", map[0], map[1], map[2], map[3]);
    /* a half-texel inset (shadow.c's 4/16 texel offsets): affine */
    IcoSpriteVertex c[6];
    quad(c, 0.25f, 0.25f, 106.25f, 64.25f, 0x64);
    CHECK(rd_c3_uv_map(c, 1.0f / 106.0f, 1.0f / 64.0f, 0.0f, b, 1.0f / 424.0f, 1.0f / 256.0f, 0.0f,
                       6, map),
          "an offset level");
    CHECK(map[2] > 0.0f && map[3] > 0.0f, "its offset: %g %g", map[2], map[3]);
    /* not affine: one vertex's UV off */
    c[4].u += 3.0f;
    CHECK(!rd_c3_uv_map(c, 1.0f / 106.0f, 1.0f / 64.0f, 0.0f, b, 1.0f / 424.0f, 1.0f / 256.0f, 0.0f,
                        6, map),
          "no affine map");
}

static void testRects(void)
{
    const RhiRect a = {10, 20, 30, 40}, b = {35, 5, 10, 10}, z = {0, 0, 0, 0};
    const RhiRect h = rd_c3_hull(a, b);
    CHECK(h.x == 10 && h.y == 5 && h.w == 35 && h.h == 55, "hull %d %d %u %u", h.x, h.y, h.w, h.h);
    const RhiRect h2 = rd_c3_hull(z, a);
    CHECK(memcmp(&h2, &a, sizeof(a)) == 0, "an empty one left out");
    const RhiRect c = rd_c3_cut(a, b);
    CHECK(c.w == 0 && c.h == 0, "rows apart: empty (%u %u)", c.w, c.h);
    const RhiRect d = rd_c3_cut((RhiRect){0, 0, 10, 10}, (RhiRect){5, 5, 10, 10});
    CHECK(d.x == 5 && d.y == 5 && d.w == 5 && d.h == 5, "cut %d %d %u %u", d.x, d.y, d.w, d.h);
    const RhiRect e = rd_c3_cut((RhiRect){0, 0, 10, 10}, (RhiRect){20, 20, 5, 5});
    CHECK(e.w == 0 || e.h == 0, "apart: empty");
}

/* off (ICO_RD_COMP_THREE=0): nothing the hooks take */
static void flushNone(Replay *r)
{
    (void)r;
    failures++; /* never called: nothing held */
    printf("FAIL: the flush called back while off\n");
}

static void testOff(void)
{
    CHECK(rd_c3_env(NULL) == 0, "the ctest's ICO_RD_COMP_THREE=0");
    rd__c3_init();
    CHECK(!rd__c3_on(), "off");
    static Replay r;
    memset(&r, 0, sizeof(r));
    r.run.count = 6;
    r.run.ord = 3;
    r.run.key.fs = RD_FS_SPRITE;
    r.run.stride = sizeof(IcoSpriteVertex);
    r.run.passes = 1;
    static ScreenRun nr;
    nr = r.run;
    const RhiRect all = {0, 0, 640, 448};
    const Replay before = r;
    for (int i = 0; i < 3; i++) {
        CHECK(!rd__c3_hold(&r, &nr, &all), "nothing held");
        rd__c3_flush(&r, flushNone);
    }
    CHECK(memcmp(&r, &before, sizeof(r)) == 0, "the replay's state as it was");
    rd__c3_force(1);
    CHECK(!rd__c3_on(), "the bench's on without a module or self-test: still off");
    rd__c3_force(-1);
    CHECK(rd__c3_selftest(), "not asked: nothing asked of the self-test");
    CHECK(rd__c3_test_state(NULL) == 0, "the self-test not run");
    uint64_t t = 1, d = 1, s = 1;
    int w = -1;
    rd__c3_counts(&t, &d, &s, &w);
    CHECK(t == 0 && d == 0 && s == 0 && w == 0, "nothing counted: %llu %llu %llu",
          (unsigned long long)t, (unsigned long long)d, (unsigned long long)s);
    rd__c3_line(); /* nothing seen: no line */
    rd__c3_shutdown();
}

static int device(bool sabotage)
{
    RdSettings st;
    memset(&st, 0, sizeof(st));
    st.preset = RD_PRESET_ENHANCED;
    st.aspect = 16.0f / 9.0f;
    st.sceneScale = 2.0f;
    st.fullPixel = 1;
    st.outputWidth = 1280;
    st.outputHeight = 720;
    if (!rd_init(640, 448, &st, NULL)) {
        printf("rd_comp_three_test: SKIP: no usable Vulkan device\n");
        return failures ? 1 : 77;
    }
    if (!rhi_limits()->dualSourceBlend) {
        printf("rd_comp_three_test: SKIP: no dual-source blending (the unit is not offered)\n");
        rd_shutdown();
        return failures ? 1 : 77;
    }
    const bool passed = rd__c3_selftest();
    const char *words = NULL;
    const int state = rd__c3_test_state(&words);
    printf("  the start-up self-test: %s\n", words);
    if (sabotage) {
        CHECK(!passed && state == 2 && strncmp(words, "failed", 6) == 0,
              "the sabotaged self-test refused: %s", words);
        CHECK(!rd__c3_on(), "the unit off after a refused self-test");
    } else {
        CHECK(passed && state == 1, "the start-up self-test passed: %s", words);
        CHECK(rd__c3_on(), "the unit on (ICO_RD_COMP_THREE=1)");
        /* the self-test's replays counted apart from the run's */
        uint64_t t = 1, d = 1, s = 1;
        int w = 0;
        rd__c3_counts(&t, &d, &s, &w);
        CHECK(t == 0 && d == 0 && s == 0, "the self-test not in the run's counts");
    }
    CHECK(rhi_vk_validation_error_count() == 0, "%u validation errors",
          rhi_vk_validation_error_count());
    rd_shutdown();
    return -1;
}

int main(int argc, char **argv)
{
    printf("rd_comp_three_test\n");
    const char *mode = argc > 1 ? argv[1] : "cpu";
    testEnv();
    testVertices();
    testRects();
    if (strcmp(mode, "cpu") == 0) {
        testArithmetic();
        testOff();
    } else {
        const int skip = device(strcmp(mode, "sabotage") == 0);
        if (skip >= 0) {
            return skip;
        }
    }
    if (failures) {
        printf("rd_comp_three_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_comp_three_test: ok\n");
    return 0;
}
