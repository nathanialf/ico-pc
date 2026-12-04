/* rd_comp_three_test.c: the shadow composites of one shadow as one draw
 * (rd_comp_three.c, rd_comp_three_math.c).
 *
 *   rd_comp_three_test cpu       (ctest rd_comp_three, ICO_RD_COMP_THREE=0):
 *                                the arithmetic (the one draw against the
 *                                three blends over Cd 0-255, As 0-128 in
 *                                steps of 7 and its ends on each level, six
 *                                Cs: within 2 rounding to nearest with the
 *                                factor exact or at 8 bits; rounding down
 *                                with RD_C3_BIAS_DOWN within 2 for Cs 32
 *                                and above, its Cs-0 counter-example 3; an
 *                                8-bit-products blender over 2 at every
 *                                bias -1 to 1, its counter-examples;
 *                                rd_c3_cases within 2; the bias by the
 *                                measured kind); the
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

/* the one draw's distance from today's three on blender b (the one draw's
 * bias in levels), over the sampled grid (As in steps of step and its
 * ends): the lowest and highest signed difference and how many inputs are
 * over 2; Cs from csMin */
static void sweepStep(RdC3Blender b, float bias, int csMin, int step, int *lo, int *hi, long *over2,
                      long *cases)
{
    static const int kCs[6] = {0, 32, 64, 128, 200, 255};
    int as[40], na = 0;
    for (int a = 0; a <= 126; a += step) {
        as[na++] = a;
    }
    as[na++] = 1;
    as[na++] = 127;
    as[na++] = 128;
    *lo = *hi = 0;
    *over2 = 0;
    *cases = 0;
    for (int c = 0; c < 6; c++) {
        if (kCs[c] < csMin) {
            continue;
        }
        const int cs[3] = {kCs[c], kCs[c], kCs[c]};
        for (int i = 0; i < na; i++) {
            for (int j = 0; j < na; j++) {
                for (int k = 0; k < na; k++) {
                    const int a[3] = {as[i], as[j], as[k]};
                    for (int cd = 0; cd < 256; cd++) {
                        const int d = rd_c3_model_one(cd, cs, a, 3, b, bias) -
                                      rd_c3_model_today(cd, cs, a, 3, b);
                        *lo = d < *lo ? d : *lo;
                        *hi = d > *hi ? d : *hi;
                        *over2 += d > 2 || d < -2;
                        (*cases)++;
                    }
                }
            }
        }
    }
}

static void sweep(RdC3Blender b, float bias, int csMin, int *lo, int *hi, long *over2, long *cases)
{
    sweepStep(b, bias, csMin, 7, lo, hi, over2, cases);
}

static int dist(int cd, int cs0, int a0, int a1, int a2, RdC3Blender b, float bias)
{
    const int cs[3] = {cs0, cs0, cs0}, a[3] = {a0, a1, a2};
    return rd_c3_model_one(cd, cs, a, 3, b, bias) - rd_c3_model_today(cd, cs, a, 3, b);
}

static void testArithmetic(void)
{
    int lo = 0, hi = 0;
    long over2 = 0, cases = 0;
    /* to nearest (no bias): within 2 with the factor exact or at 8 bits */
    sweep(RD_C3_BL_EXACT, 0.0f, 0, &lo, &hi, &over2, &cases);
    printf("  exact factor, to nearest: %d..%d levels over %ld inputs\n", lo, hi, cases);
    CHECK(lo >= -2 && hi <= 2 && over2 == 0, "exact factor: %d..%d, %ld over 2", lo, hi, over2);
    sweep(RD_C3_BL_Q8, 0.0f, 0, &lo, &hi, &over2, &cases);
    printf("  factor and colour at 8 bits, to nearest: %d..%d levels\n", lo, hi);
    CHECK(lo >= -2 && hi <= 2 && over2 == 0, "8 bits, to nearest: %d..%d, %ld over 2", lo, hi,
          over2);
    /* rounding down: the bias RD_C3_BIAS_DOWN holds 2 where S is not under
     * it; where every kept level's Cs is 0 S is 0, the bias is lost to the
     * target's clamp and the floors of the three can reach 3 */
    sweep(RD_C3_BL_DOWN, 0.0f, 0, &lo, &hi, &over2, &cases);
    const long downPlain = over2;
    printf("  rounding down, no bias: %d..%d levels, %ld over 2\n", lo, hi, over2);
    sweep(RD_C3_BL_DOWN, RD_C3_BIAS_DOWN, 1, &lo, &hi, &over2, &cases);
    printf("  rounding down, bias %g, Cs 32 and above: %d..%d levels\n", (double)RD_C3_BIAS_DOWN,
           lo, hi);
    CHECK(lo >= -2 && hi <= 2 && over2 == 0, "rounding down with its bias: %d..%d", lo, hi);
    sweep(RD_C3_BL_DOWN, RD_C3_BIAS_DOWN, 0, &lo, &hi, &over2, &cases);
    printf("  rounding down, bias %g, Cs 0 too: %d..%d levels, %ld over 2\n",
           (double)RD_C3_BIAS_DOWN, lo, hi, over2);
    CHECK(downPlain > over2 && over2 > 0, "the bias helps (%ld to %ld over 2)", downPlain, over2);
    CHECK(dist(158, 0, 21, 1, 1, RD_C3_BL_DOWN, RD_C3_BIAS_DOWN) == 3,
          "the down counter-example (Cs 0, As 21 1 1, Cd 158: 130 for 127): %d",
          dist(158, 0, 21, 1, 1, RD_C3_BL_DOWN, RD_C3_BIAS_DOWN));
    /* 8-bit products: each step's two roundings, either way: no bias holds */
    for (int i = -2; i <= 2; i++) {
        const float bias = 0.5f * (float)i;
        sweepStep(RD_C3_BL_PRODUCTS, bias, 0, 14, &lo, &hi, &over2, &cases); /* a coarser grid */
        printf("  8-bit products, bias %g: %d..%d levels, %ld over 2\n", (double)bias, lo, hi,
               over2);
        CHECK(lo < -2 || hi > 2, "8-bit products held by bias %g", (double)bias);
    }
    CHECK(dist(29, 32, 14, 14, 14, RD_C3_BL_PRODUCTS, 0.0f) == -3 &&
              dist(76, 32, 21, 1, 1, RD_C3_BL_PRODUCTS, 0.0f) == 3,
          "the products counter-examples (Cs 32, As 14 14 14, Cd 29: -3; Cs 32, As 21 1 1, Cd "
          "76: +3): %d %d",
          dist(29, 32, 14, 14, 14, RD_C3_BL_PRODUCTS, 0.0f),
          dist(76, 32, 21, 1, 1, RD_C3_BL_PRODUCTS, 0.0f));
    /* the bias by the measured rounding */
    CHECK(rd_c3_bias(true, RD_BLEND_ROUND_DOWN) == RD_C3_BIAS_DOWN &&
              rd_c3_bias(true, RD_BLEND_ROUND_NEAREST) == 0.0f &&
              rd_c3_bias(true, RD_BLEND_ROUND_LEVEL) == 0.0f &&
              rd_c3_bias(false, RD_BLEND_ROUND_DOWN) == 0.0f,
          "the bias by kind");
    /* the self-test's cases: the Adreno 640's reading at case 0 (today 0x89)
     * is the 8-bit model's; each case within 2 on the blenders that hold */
    const RdC3Case *c0 = &rd_c3_cases[0];
    const int cs0[3] = {c0->cs, c0->cs, c0->cs}, a0[3] = {c0->a[0], c0->a[1], c0->a[2]};
    CHECK(rd_c3_model_today(c0->cd, cs0, a0, 3, RD_C3_BL_Q8) == 0x89,
          "case 0 today at 8 bits: %d (the phone read 0x89)",
          rd_c3_model_today(c0->cd, cs0, a0, 3, RD_C3_BL_Q8));
    for (int i = 0; i < RD_C3_CASES; i++) {
        const RdC3Case *c = &rd_c3_cases[i];
        for (int b = RD_C3_BL_EXACT; b <= RD_C3_BL_DOWN; b++) {
            const float bias = b == RD_C3_BL_DOWN ? RD_C3_BIAS_DOWN : 0.0f;
            const int d = dist(c->cd, c->cs, c->a[0], c->a[1], c->a[2], (RdC3Blender)b, bias);
            CHECK(d >= -2 && d <= 2, "case %d, blender %d: %d levels", i, b, d);
        }
    }
    /* the identities: no level kept, one level, a level of alpha 0 */
    const int cs[3] = {50, 60, 70}, none[3] = {0, 0, 0}, one[3] = {0, 0, 128};
    CHECK(rd_c3_model_one(77, cs, none, 3, RD_C3_BL_Q8, 0.0f) == 77, "no level kept: Cd");
    CHECK(rd_c3_model_one(77, cs, one, 3, RD_C3_BL_Q8, 0.0f) == 70, "one level at 0x80: its Cs");
    CHECK(rd_c3_model_today(77, cs, one, 3, RD_C3_BL_Q8) == 70, "today's: its Cs");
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
