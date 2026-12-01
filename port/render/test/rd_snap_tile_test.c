/* rd_snap_tile_test.c: the shadow composites over the live tiles on DATE's
 * snapshot path (rd_snap_tile.c).
 *
 *   rd_snap_tile_test cpu       (ctest rd_snap_tile): the gate, the switch's
 *                               words, and the quads' arithmetic against the
 *                               mark's rule (below); no device
 *   rd_snap_tile_test frames    (ctest rd_snap_tile_selftest, ICO_RD_SNAP_TILE=1,
 *                               ICO_RD_DATE_PATH=snapshot): the start-up self-test
 *                               passed, then its three frames (a shadow in a
 *                               corner, shadows at the frame's edges, no shadow),
 *                               each with the B-spline composites off and on:
 *                               SCENE byte for byte with the tiles off and on,
 *                               the corner's and the edges' composite over a mask
 *                               with dead texels; no validation error
 *   rd_snap_tile_test sabotage  (ctest rd_snap_tile_sabotage,
 *                               ICO_RD_SNAP_TILE=sabotage): the self-test refused
 *                               (its quads half the mask away: SCENE differs),
 *                               the unit off
 * 77 without a Vulkan device or on DATE's stencil path.
 *
 * The quads' rule, checked over random maps, sizes and copies: every target
 * pixel centre x whose block under shadow_tile_mark_ps's rule (tx = floor(x
 * a + c) clamped or wrapped into the level, its block min(tx / B, blocks - 1))
 * is b lies inside the span rd__snap_tile_span gives block b at one of the
 * copies rd__snap_tile_copies names (a repeated axis), or at copy 0 (a
 * clamped one): the live quads cover every pixel the mark would keep live, so
 * a pixel they leave out is one the mark calls dead. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_snap_tile.h"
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

static uint32_t s_rng = 0x5EEDu;

static uint32_t rnd(void)
{
    s_rng = s_rng * 1664525u + 1013904223u;
    return s_rng >> 8;
}

static float rndf(float lo, float hi)
{
    return lo + (hi - lo) * (float)(rnd() & 0xFFFFu) / 65535.0f;
}

static int wrapi(int v, int n)
{
    return v - n * (int)floor((double)v / (double)n);
}

/* shadow_tile_mark_ps's block of the pixel centre p (floats as the GPU's) */
static uint32_t markBlock(float p, float a, float c, uint32_t size, uint32_t B, uint32_t blocks,
                          bool repeat)
{
    const float u = p * a + c;
    int t = (int)floorf(u);
    t = repeat ? wrapi(t, (int)size) : (t < 0 ? 0 : (t > (int)size - 1 ? (int)size - 1 : t));
    const uint32_t b = (uint32_t)t / B;
    return b < blocks - 1u ? b : blocks - 1u;
}

static void cpuGate(void)
{
    CHECK(rd__snap_tile_why(0, 1, 1) == RD_SNT_WHY_OFF, "not asked: off");
    CHECK(rd__snap_tile_why(1, 0, 1) == RD_SNT_WHY_BACKEND, "not Vulkan");
    CHECK(rd__snap_tile_why(1, 1, 0) == RD_SNT_WHY_TEST, "self-test not run");
    CHECK(rd__snap_tile_why(1, 1, 2) == RD_SNT_WHY_TEST, "self-test not passed");
    CHECK(rd__snap_tile_why(1, 1, 1) == RD_SNT_WHY_NONE, "on");
    CHECK(rd__snap_tile_env("0") == 0 && rd__snap_tile_env("off") == 0, "the word 0");
    CHECK(rd__snap_tile_env("1") == 1 && rd__snap_tile_env("on") == 1, "the word 1");
    CHECK(rd__snap_tile_env("sabotage") == 2, "the word sabotage");
    CHECK(rd__snap_tile_env("") == -1 && rd__snap_tile_env("x") == -1, "no word");
    for (int w = 0; w < RD_SNT_WHY_COUNT; w++) {
        CHECK(strcmp(rd__snap_tile_why_text(w), "?") != 0, "why %d has words", w);
    }
    float p0 = 0.0f, p1 = 0.0f;
    CHECK(!rd__snap_tile_span(0.0f, 1.0f, 0, 2, 4, 8, 0.0f, false, 100, &p0, &p1),
          "a map without a size refused");
    int k0 = 0, k1 = 0;
    CHECK(!rd__snap_tile_copies(50.0f, 0.0f, 8, 2, 100, &k0, &k1), "too many copies refused");
}

static void cpuQuads(void)
{
    uint64_t pixels = 0, trials = 0;
    for (int trial = 0; trial < 4000; trial++) {
        const bool repeat = (rnd() & 1u) != 0u;
        const uint32_t B = 2u;
        const uint32_t size = 8u + rnd() % 420u;
        const uint32_t blocks = (size + B - 1u) / B;
        const uint32_t tsize = 64u + rnd() % 3200u;
        /* the composites' maps: a level texel 2 to 30 target texels wide,
           either way, at an offset within a few levels */
        float a = 1.0f / rndf(1.5f, 30.0f);
        if ((rnd() & 7u) == 0u) {
            a = -a;
        }
        const float c = rndf(-0.6f * (float)size, 1.6f * (float)size);
        int k0 = 0, k1 = 0;
        if (repeat && !rd__snap_tile_copies(a, c, size, B, tsize, &k0, &k1)) {
            continue; /* refused: drawn whole */
        }
        trials++;
        for (uint32_t x = 0; x < tsize; x++) {
            const float p = (float)x + 0.5f;
            const uint32_t b = markBlock(p, a, c, size, B, blocks, repeat);
            bool in = false;
            for (int k = repeat ? k0 : 0; k <= (repeat ? k1 : 0) && !in; k++) {
                float s0 = 0.0f, s1 = 0.0f;
                if (rd__snap_tile_span(a, c, b, B, blocks, size, (float)k * (float)size, repeat,
                                       tsize, &s0, &s1)) {
                    in = (float)x >= s0 && (float)x + 1.0f <= s1;
                }
            }
            pixels++;
            if (!in) {
                CHECK(in,
                      "trial %d: pixel %u (block %u of %u, size %u, %s, a %.6f c %.3f) under no "
                      "quad",
                      trial, x, b, blocks, size, repeat ? "repeated" : "clamped", (double)a,
                      (double)c);
                return;
            }
        }
    }
    printf("  the quads cover the mark's every pixel: %llu pixels over %llu maps\n",
           (unsigned long long)pixels, (unsigned long long)trials);
    CHECK(trials > 1000u, "enough maps taken (%llu)", (unsigned long long)trials);
}

int main(int argc, char **argv)
{
    printf("rd_snap_tile_test\n");
    const char *mode = argc > 1 ? argv[1] : "cpu";
    cpuGate();
    cpuQuads();
    if (strcmp(mode, "cpu") == 0) {
        if (failures) {
            printf("rd_snap_tile_test: %d failures\n", failures);
            return 1;
        }
        printf("rd_snap_tile_test: ok\n");
        return 0;
    }
    const bool sabotage = strcmp(mode, "sabotage") == 0;
    RdSettings st;
    memset(&st, 0, sizeof(st));
    st.preset = RD_PRESET_ENHANCED;
    st.aspect = 16.0f / 9.0f;
    st.sceneScale = 2.0f;
    st.fullPixel = 1;
    st.outputWidth = 1280;
    st.outputHeight = 720;
    if (!rd_init(640, 448, &st, NULL)) {
        printf("rd_snap_tile_test: SKIP: no usable Vulkan device\n");
        return failures ? 1 : 77;
    }
    if (g_rd.profile.dateStencil || !g_rd.profile.shadowOne) {
        printf("rd_snap_tile_test: SKIP: DATE takes the stencil bit here, or no one-draw count\n");
        rd_shutdown();
        return failures ? 1 : 77;
    }
    const bool passed = rd__snap_tile_selftest();
    const char *words = NULL;
    const int state = rd__snap_tile_test_state(&words);
    printf("  the start-up self-test: %s\n", words);
    if (sabotage) {
        CHECK(!passed && state == 2 && strncmp(words, "failed", 6) == 0,
              "the sabotaged self-test refused: %s", words);
        CHECK(!rd__snap_tile_on(), "the unit off after a refused self-test");
    } else {
        CHECK(passed && state == 1, "the start-up self-test passed: %s", words);
        CHECK(rd__snap_tile_on(), "the unit on (ICO_RD_SNAP_TILE=1)");
        static const char *const kNames[3] = {"a corner", "the edges", "no shadow"};
        const bool bspline = g_rd.profile.shadowBspline;
        for (int b = 0; b < 2; b++) {
            g_rd.profile.shadowBspline = b != 0;
            for (int v = 0; v < 3; v++) {
                char w[240];
                const bool ok = rd__snap_tile_selftest_variant(v, w, sizeof w);
                printf("  %s, B-spline %s: %s\n", kNames[v], b ? "on" : "off", w);
                CHECK(ok, "%s with the B-spline %s: %s", kNames[v], b ? "on" : "off", w);
            }
        }
        g_rd.profile.shadowBspline = bspline;
        char text[400];
        rd__snap_tile_text(text, sizeof text);
        printf("  --stats: %s\n", text);
        CHECK(strncmp(text, "snap tiles on (self-test passed", 31) == 0, "the stats words: %s",
              text);
    }
    CHECK(rhi_vk_validation_error_count() == 0, "%u validation errors",
          rhi_vk_validation_error_count());
    rd_shutdown();
    if (failures) {
        printf("rd_snap_tile_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_snap_tile_test: ok\n");
    return 0;
}
