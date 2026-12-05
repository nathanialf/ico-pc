/* rd_shadow_cells_test.c: the shadow composites over their live cells
 * (rd_shadow_cells.c).
 *
 *   rd_shadow_cells_test cpu       (ctest rd_shadow_cells): the switch's words;
 *                                  the cells' edges (each cell's last edge the
 *                                  next one's first, the ends the area's, the
 *                                  widths summing to the area: no gap, no
 *                                  overlap) over random areas and grids; and the
 *                                  collapse arithmetic (the level's mask,
 *                                  rd_shadow_cells_mask_build, and the verdict by
 *                                  it, rd_shadow_cells_mask_live: shadow_cells.hlsl's
 *                                  and shadow_tile_mask_ps's in C) over random
 *                                  levels and sprites: every cell the exact rule
 *                                  (rd_shadow_cells_live) keeps the mask keeps,
 *                                  and every bilinear tap of every pixel of a
 *                                  collapsed cell, its UV moved by up to half a
 *                                  texel each way (the interpolation's rounding),
 *                                  reads a texel of alpha 0; no device
 *   rd_shadow_cells_test frames    (ctest rd_shadow_cells_selftest,
 *                                  ICO_RD_SHADOW_CELLS=1, ICO_RD_DATE_PATH=snapshot):
 *                                  the start-up self-test passed (exact, or
 *                                  within RD_SHADOW_CELLS_LEVELS level with no
 *                                  pixel changed outside the live cells), its
 *                                  cover counted collapsed and live cells, the
 *                                  levels' masks drawn, the unit on; no
 *                                  validation error
 *   rd_shadow_cells_test sabotage  (ctest rd_shadow_cells_sabotage,
 *                                  ICO_RD_SHADOW_CELLS=sabotage): each cell's
 *                                  verdict inverted, the self-test
 *                                  refused, the unit off
 * 77 without a Vulkan device or with DATE by the stencil. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_shadow_cells.h"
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

static uint32_t s_rng = 0x5CE11u;

static uint32_t rnd(void)
{
    s_rng = s_rng * 1664525u + 1013904223u;
    return s_rng >> 8;
}

static uint32_t rndIn(uint32_t lo, uint32_t hi)
{
    return lo + rnd() % (hi - lo + 1u);
}

static double rndd(double lo, double hi)
{
    return lo + (hi - lo) * (double)(rnd() & 0xFFFFu) / 65535.0;
}

static void cpuWords(void)
{
    CHECK(rd__shadow_cells_env("0") == 0, "the word 0");
    CHECK(rd__shadow_cells_env("off") == 0, "the word off");
    CHECK(rd__shadow_cells_env("1") == 1, "the word 1");
    CHECK(rd__shadow_cells_env("on") == 1, "the word on");
    CHECK(rd__shadow_cells_env("sabotage") == 2, "the word sabotage");
    CHECK(rd__shadow_cells_env("2") == -1, "an unknown word");
}

/* the cells' edges: watertight over random areas and grids */
static void cpuEdges(void)
{
    uint64_t grids = 0;
    for (int t = 0; t < 20000; t++) {
        const uint32_t lo = rndIn(0, 60000u);
        const uint32_t hi = lo + rndIn(1, 65535u - lo > 4000u ? 4000u : 65535u - lo);
        const uint32_t n = (t & 3) == 0 ? 32u : (t & 3) == 1 ? 16u : rndIn(1, 64);
        uint32_t sum = 0, prev = rd_shadow_cells_edge(lo, hi, 0, n);
        CHECK(prev == lo, "edge 0 of [%u, %u] is %u", lo, hi, prev);
        for (uint32_t k = 0; k < n; k++) {
            const uint32_t a = rd_shadow_cells_edge(lo, hi, k, n);
            const uint32_t b = rd_shadow_cells_edge(lo, hi, k + 1u, n);
            if (a != prev || b < a) {
                CHECK(false, "cell %u of %u over [%u, %u]: [%u, %u] after %u", k, n, lo, hi, a, b,
                      prev);
                break;
            }
            sum += b - a;
            prev = b;
        }
        CHECK(prev == hi && sum == hi - lo, "the %u cells over [%u, %u] end at %u, sum %u", n, lo,
              hi, prev, sum);
        grids++;
    }
    printf("  edges: %llu grids, each cell's last edge the next one's first, no gap or overlap\n",
           (unsigned long long)grids);
}

/* the texels a bilinear tap of u reads on one axis, clamped, or wrapped
 * where the axis repeats (the sampler's REPEAT) */
static void taps(double u, int size, bool rep, int *a, int *b)
{
    const int f = (int)floor(u - 0.5);
    if (rep) {
        *a = ((f % size) + size) % size;
        *b = (((f + 1) % size) + size) % size;
        return;
    }
    *a = f < 0 ? 0 : (f > size - 1 ? size - 1 : f);
    *b = f + 1 < 0 ? 0 : (f + 1 > size - 1 ? size - 1 : f + 1);
}

static uint8_t s_alpha[64 * 64], s_mask[64 * 64];

/* the collapse arithmetic: no tap of a collapsed cell's pixels reaches a
 * live texel */
static void cpuCollapse(void)
{
    uint64_t maps = 0, cells = 0, dead = 0, points = 0, exactDead = 0;
    for (int t = 0; t < 1200; t++) {
        const int lw = (int)rndIn(4, 64), lh = (int)rndIn(4, 64);
        const uint32_t density = rndIn(1, 40); /* live texels per thousand */
        memset(s_alpha, 0, sizeof(s_alpha));
        for (int i = 0; i < lw * lh; i++) {
            s_alpha[i] = rnd() % 1000u < density ? (uint8_t)rndIn(1, 255) : 0u;
        }
        /* a sprite (GS 12.4) from a to b, either way round, its UV in level
         * texels (maybe flipped, maybe past the level's edges) */
        const uint32_t ax = rndIn(16000, 40000), ay = rndIn(16000, 40000);
        const uint32_t w = rndIn(64, 9000), h = rndIn(64, 9000);
        uint32_t sprite[4] = {ax, ay, ax + w, ay + h};
        float uv[4] = {(float)rndd(-4.0, lw + 4.0), (float)rndd(-4.0, lh + 4.0),
                       (float)rndd(-4.0, lw + 4.0), (float)rndd(-4.0, lh + 4.0)};
        if (rnd() & 1u) {
            const uint32_t sx = sprite[0];
            sprite[0] = sprite[2];
            sprite[2] = sx;
        }
        if (fabsf(uv[2] - uv[0]) < 0.5f || fabsf(uv[3] - uv[1]) < 0.5f) {
            continue; /* a UV constant on an axis is drawn as before (spriteOf) */
        }
        const uint32_t sl = sprite[0] < sprite[2] ? sprite[0] : sprite[2];
        const uint32_t sr = sprite[0] < sprite[2] ? sprite[2] : sprite[0];
        const uint32_t area[4] = {sl + rndIn(0, w / 4), ay + rndIn(0, h / 4), sr - rndIn(0, w / 4),
                                  ay + h - rndIn(0, h / 4)};
        if (area[0] >= area[2] || area[1] >= area[3]) {
            continue;
        }
        const uint32_t cols = (t % 3) == 0 ? 32u : (t % 3) == 1 ? 16u : rndIn(1, 40);
        const uint32_t rows = (t % 3) == 0 ? 16u : (t % 3) == 1 ? 8u : rndIn(1, 40);
        /* each axis clamped or repeating (the game's composites repeat) */
        const unsigned rep = (unsigned)(t / 3) & 3u;
        uint32_t bk, rc;
        rd_shadow_cells_mask_shape((uint32_t)lw, (uint32_t)lh, cols, rows, &bk, &rc);
        rd_shadow_cells_mask_build(s_alpha, lw, lh, (int)bk, (int)rc, s_mask);
        maps++;
        for (uint32_t cy = 0; cy < rows; cy++) {
            for (uint32_t cx = 0; cx < cols; cx++) {
                cells++;
                const bool exact = rd_shadow_cells_live(s_alpha, lw, lh, cols, rows, cx, cy, area,
                                                        sprite, uv, RD_SHADOW_CELLS_MARGIN, rep);
                exactDead += !exact;
                if (rd_shadow_cells_mask_live(s_mask, lw, lh, (int)bk, (int)rc, cols, rows, cx, cy,
                                              area, sprite, uv, RD_SHADOW_CELLS_MARGIN, rep)) {
                    continue;
                }
                dead++;
                CHECK(!exact,
                      "map %llu: cell %u %u of %ux%u collapsed by the mask (B %u R %u) "
                      "but live by the exact rule",
                      (unsigned long long)maps, cx, cy, cols, rows, bk, rc);
                const uint32_t x0 = rd_shadow_cells_edge(area[0], area[2], cx, cols);
                const uint32_t x1 = rd_shadow_cells_edge(area[0], area[2], cx + 1u, cols);
                const uint32_t y0 = rd_shadow_cells_edge(area[1], area[3], cy, rows);
                const uint32_t y1 = rd_shadow_cells_edge(area[1], area[3], cy + 1u, rows);
                bool bad = false;
                for (int p = 0; p < 10 && !bad; p++) {
                    /* pixel centres inside the cell, its corners and edges
                     * among them */
                    const double gx = p < 4 ? ((p & 1) ? x1 : x0) : rndd(x0, x1);
                    const double gy = p < 4 ? ((p & 2) ? y1 : y0) : rndd(y0, y1);
                    const double tu = (gx - sprite[0]) / ((double)sprite[2] - sprite[0]);
                    const double tv = (gy - sprite[1]) / ((double)sprite[3] - sprite[1]);
                    const double u0 = uv[0] + (uv[2] - uv[0]) * tu;
                    const double v0 = uv[1] + (uv[3] - uv[1]) * tv;
                    for (int j = -1; j <= 1 && !bad; j++) {
                        for (int i = -1; i <= 1 && !bad; i++) {
                            int ua, ub, va, vb;
                            taps(u0 + 0.5 * i, lw, (rep & 1u) != 0u, &ua, &ub);
                            taps(v0 + 0.5 * j, lh, (rep & 2u) != 0u, &va, &vb);
                            const int tx[2] = {ua, ub}, ty[2] = {va, vb};
                            for (int k = 0; k < 4; k++) {
                                if (s_alpha[ty[k >> 1] * lw + tx[k & 1]] != 0u) {
                                    CHECK(false,
                                          "map %llu: cell %u %u of %ux%u collapsed but the "
                                          "tap of (%.2f, %.2f) reads texel %d %d (alpha %u)",
                                          (unsigned long long)maps, cx, cy, cols, rows, u0, v0,
                                          tx[k & 1], ty[k >> 1],
                                          s_alpha[ty[k >> 1] * lw + tx[k & 1]]);
                                    bad = true;
                                    break;
                                }
                            }
                            points++;
                        }
                    }
                }
            }
        }
    }
    printf("  collapse: %llu maps, %llu cells, %llu collapsed by the mask (%llu by the exact "
           "rule), %llu taps of their pixels read alpha 0\n",
           (unsigned long long)maps, (unsigned long long)cells, (unsigned long long)dead,
           (unsigned long long)exactDead, (unsigned long long)points);
    CHECK(maps > 400u && dead > cells / 20u && dead < cells,
          "enough maps with collapsed and live cells (%llu of %llu)", (unsigned long long)dead,
          (unsigned long long)cells);
}

int main(int argc, char **argv)
{
    printf("rd_shadow_cells_test\n");
    const char *mode = argc > 1 ? argv[1] : "cpu";
    cpuWords();
    cpuEdges();
    cpuCollapse();
    if (strcmp(mode, "cpu") == 0) {
        if (failures) {
            printf("rd_shadow_cells_test: %d failures\n", failures);
            return 1;
        }
        printf("rd_shadow_cells_test: ok\n");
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
        printf("rd_shadow_cells_test: SKIP: no usable Vulkan device\n");
        return failures ? 1 : 77;
    }
    if (g_rd.profile.dateStencil) {
        printf("rd_shadow_cells_test: SKIP: DATE by the stencil (the cells are the snapshot "
               "path's)\n");
        rd_shutdown();
        return failures ? 1 : 77;
    }
    const bool passed = rd__shadow_cells_selftest();
    const char *words = NULL;
    const int state = rd__shadow_cells_test_state(&words);
    printf("  the start-up self-test: %s\n", words);
    if (sabotage) {
        CHECK(!passed && state == 2 && strncmp(words, "failed", 6) == 0,
              "the sabotaged self-test refused: %s", words);
        CHECK(!rd__shadow_cells_on(), "the unit off after a refused self-test");
    } else {
        CHECK(passed && state == 1 && strncmp(words, "passed", 6) == 0,
              "the start-up self-test passed: %s", words);
        CHECK(strstr(words, "collapsed (the cover's count)") != NULL,
              "the cover counted the collapsed cells: %s", words);
        CHECK(strstr(words, "level mask passes") != NULL && strstr(words, ", 0 level mask") == NULL,
              "the levels' masks drawn: %s", words);
        CHECK(rd__shadow_cells_on(), "the unit on (ICO_RD_SHADOW_CELLS=1)");
        char text[400];
        rd__shadow_cells_text(text, sizeof text);
        printf("  --stats: %s\n", text);
        CHECK(strncmp(text, "shadow cells on:", 16) == 0, "the stats words: %s", text);
    }
    CHECK(rhi_vk_validation_error_count() == 0, "%u validation errors",
          rhi_vk_validation_error_count());
    rd_shutdown();
    if (failures) {
        printf("rd_shadow_cells_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_shadow_cells_test: ok\n");
    return 0;
}
