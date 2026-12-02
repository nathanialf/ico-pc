/* rd_shadow_rects_test.c: the shadow count and composites over the volumes'
 * rectangles (rd_shadow_rects.c).
 *
 *   rd_shadow_rects_test cpu       (ctest rd_shadow_rects): the switch's words,
 *                                  the bands (rd_srect_bands) and their texels
 *                                  (rd_srect_texels) over random grids, and the
 *                                  per-copy map (rd_sb_map_axis_n) against
 *                                  rd_sb_map_axis; no device
 *   rd_shadow_rects_test frames    (ctest rd_shadow_rects_selftest,
 *                                  ICO_RD_SHADOW_RECTS=1, ICO_RD_DATE_PATH=snapshot;
 *                                  rd_shadow_rects_selftest_stencil the same on
 *                                  DATE's stencil path where it exists): the
 *                                  start-up self-test passed, then the shadow
 *                                  tiles' three frames (two casters at opposite
 *                                  corners, one in a corner, none), each with the
 *                                  B-spline composites off and on: SCENE byte for
 *                                  byte with the rectangles off and on, the two
 *                                  casters' count and composite over rectangles of
 *                                  fewer texels than their box; no validation error
 *   rd_shadow_rects_test sabotage  (ctest rd_shadow_rects_sabotage,
 *                                  ICO_RD_SHADOW_RECTS=sabotage): the self-test
 *                                  refused (each composite's largest rectangle
 *                                  left out: SCENE differs), the unit off
 * 77 without a Vulkan device or a one-draw count.
 *
 * The bands' rules, over random grids: at most RD_SRECT_MAX; every marked tile
 * inside a band; no two bands share a pixel; and in texels at the scales the
 * phone and the desktop take (with and without a Full pixel crop), no texel in
 * two rectangles, every texel whose centre lies in a band's pixels inside a
 * rectangle, and every texel rd__gs_rect_texels gives a band on the target's
 * outer edges inside the rectangles too. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_shadow_box.h"
#include "rd_shadow_rects.h"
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

static uint32_t s_rng = 0x5EC7u;

static uint32_t rnd(void)
{
    s_rng = s_rng * 1664525u + 1013904223u;
    return s_rng >> 8;
}

static float rndf(float lo, float hi)
{
    return lo + (hi - lo) * (float)(rnd() & 0xFFFFu) / 65535.0f;
}

static void cpuWords(void)
{
    CHECK(rd__shadow_rects_env("0") == 0 && rd__shadow_rects_env("off") == 0, "the word 0");
    CHECK(rd__shadow_rects_env("1") == 1 && rd__shadow_rects_env("on") == 1, "the word 1");
    CHECK(rd__shadow_rects_env("sabotage") == 2, "the word sabotage");
    CHECK(rd__shadow_rects_env("") == -1 && rd__shadow_rects_env("x") == -1, "no word");
}

static RdSrectGrid s_g;

/* the bands over random grids: count, cover, disjoint */
static void cpuBands(void)
{
    static uint8_t own[2048][4096 / 8];
    uint64_t tiles = 0, grids = 0, fewer = 0;
    for (int trial = 0; trial < 600; trial++) {
        const uint32_t w = 64u + rnd() % 1100u, h = 48u + rnd() % 600u;
        rd_srect_grid_init(&s_g, w, h);
        CHECK(s_g.ok, "a %ux%u grid", w, h);
        const unsigned nb = 1u + rnd() % 12u;
        RdSbBox marks[12];
        for (unsigned i = 0; i < nb; i++) {
            const int32_t x0 = (int32_t)(rnd() % (w + 40u)) - 20,
                          y0 = (int32_t)(rnd() % (h + 40u)) - 20;
            const int32_t x1 = x0 + (int32_t)(rnd() % (w / 3u + 1u)),
                          y1 = y0 + (int32_t)(rnd() % (h / 3u + 1u));
            marks[i] = (RdSbBox){x0, y0, x1, y1, 0};
            rd_srect_grid_mark(&s_g, marks[i]);
        }
        const unsigned kmax = 1u + rnd() % RD_SRECT_MAX;
        RdSbBox b[RD_SRECT_MAX];
        bool rows = true;
        const unsigned n = rd_srect_bands(&s_g, kmax, b, &rows);
        if (!s_g.any) {
            CHECK(n == 0, "no marks: no band");
            continue;
        }
        grids++;
        CHECK(n >= 1 && n <= kmax, "trial %d: %u bands of at most %u", trial, n, kmax);
        /* each band inside the target; every marked pixel in exactly one band */
        uint64_t area = 0;
        for (unsigned i = 0; i < n; i++) {
            CHECK(!b[i].empty && b[i].x0 >= 0 && b[i].y0 >= 0 && b[i].x1 < (int32_t)w &&
                      b[i].y1 < (int32_t)h,
                  "trial %d: band %u inside the target", trial, i);
            area += (uint64_t)(b[i].x1 - b[i].x0 + 1) * (uint64_t)(b[i].y1 - b[i].y0 + 1);
            for (unsigned j = 0; j < i; j++) {
                const bool meet = b[i].x0 <= b[j].x1 && b[j].x0 <= b[i].x1 && b[i].y0 <= b[j].y1 &&
                                  b[j].y0 <= b[i].y1;
                CHECK(!meet, "trial %d: bands %u and %u share pixels", trial, j, i);
            }
        }
        for (unsigned i = 0; i < nb; i++) {
            const RdSbBox m = rd_sb_clip(marks[i], w, h);
            for (int32_t y = m.empty ? 1 : m.y0; !m.empty && y <= m.y1; y++) {
                for (int32_t x = m.x0; x <= m.x1; x++) {
                    bool in = false;
                    for (unsigned k = 0; k < n && !in; k++) {
                        in = x >= b[k].x0 && x <= b[k].x1 && y >= b[k].y0 && y <= b[k].y1;
                    }
                    if (!in) {
                        CHECK(in, "trial %d: marked pixel %d %d in no band", trial, x, y);
                        return;
                    }
                }
            }
        }
        for (uint32_t r = 0; r < s_g.rows; r++) {
            for (uint32_t c = 0; c < s_g.cols; c++) {
                tiles += rd_srect_grid_has(&s_g, c, r);
            }
        }
        fewer += area < (uint64_t)w * h;
        /* in texels at the phone's scale (3.72), 2x, 1x, with and without a
           crop: disjoint and covering */
        static const float kS[4][3] = {{3.7279412f, 3.2142857f, 0.0f},
                                       {2.0f, 2.0f, 0.0f},
                                       {1.0f, 1.0f, 0.0f},
                                       {3.0f, 3.0f, 7.5f}};
        for (int si = 0; si < 4; si++) {
            const float sx = kS[si][0], sy = kS[si][1], ox = kS[si][2];
            const uint32_t tw = (uint32_t)lrintf((float)w * sx - 2.0f * ox),
                           th = (uint32_t)lrintf((float)h * sy);
            if (tw > 4096u || th > 2048u) {
                continue;
            }
            RhiRect t[RD_SRECT_MAX];
            const unsigned nt = rd_srect_texels(b, n, rows, sx, sy, ox, w, h, tw, th, t);
            for (uint32_t y = 0; y < th; y++) {
                memset(own[y], 0, (tw + 7u) / 8u);
            }
            for (unsigned i = 0; i < nt; i++) {
                for (uint32_t y = (uint32_t)t[i].y; y < (uint32_t)t[i].y + t[i].h; y++) {
                    for (uint32_t x = (uint32_t)t[i].x; x < (uint32_t)t[i].x + t[i].w; x++) {
                        if (own[y][x / 8u] & (1u << (x % 8u))) {
                            CHECK(false, "trial %d scale %d: texel %u %u in two rectangles", trial,
                                  si, x, y);
                            return;
                        }
                        own[y][x / 8u] |= (uint8_t)(1u << (x % 8u));
                    }
                }
            }
            /* every texel whose centre lies in a band's pixels is drawn */
            for (uint32_t y = 0; y < th; y++) {
                const float gy = ((float)y + 0.5f) / sy;
                for (uint32_t x = 0; x < tw; x++) {
                    const float gx = ((float)x + 0.5f + ox) / sx;
                    bool in = false;
                    for (unsigned k = 0; k < n && !in; k++) {
                        in = gx >= (float)b[k].x0 && gx < (float)b[k].x1 + 1.0f &&
                             gy >= (float)b[k].y0 && gy < (float)b[k].y1 + 1.0f;
                    }
                    if (in && !(own[y][x / 8u] & (1u << (x % 8u)))) {
                        CHECK(false, "trial %d scale %d: texel %u %u (centre in a band) left out",
                              trial, si, x, y);
                        return;
                    }
                }
            }
        }
    }
    printf("  the bands: %llu grids, %llu marked tiles, %llu of them on fewer pixels than the "
           "target\n",
           (unsigned long long)grids, (unsigned long long)tiles, (unsigned long long)fewer);
    CHECK(grids > 500u && fewer > 100u, "enough grids taken");
}

/* the per-copy map: each interval inside rd_sb_map_axis's, their hull its */
static void cpuCopies(void)
{
    uint64_t trials = 0, split = 0;
    for (int trial = 0; trial < 20000; trial++) {
        const bool repeat = (rnd() & 1u) != 0u;
        const uint32_t size = 16u + rnd() % 800u;
        const float xa = rndf(-20.0f, 40.0f), xb = xa + rndf(50.0f, 900.0f);
        const float ua = rndf(-0.5f * (float)size, 0.5f * (float)size);
        const float ub = ua + ((rnd() & 3u) == 0u ? -1.0f : 1.0f) * rndf(10.0f, 2.2f * (float)size);
        const int32_t b0 = (int32_t)(rnd() % size), b1 = b0 + (int32_t)(rnd() % (size / 4u + 1u));
        int32_t d0 = 0, d1 = 0;
        const bool any = rd_sb_map_axis(xa, xb, ua, ub, b0, b1, size, repeat, &d0, &d1);
        int32_t iv[RD_SB_WRAP_COPIES + 2][2];
        const unsigned n =
            rd_sb_map_axis_n(xa, xb, ua, ub, b0, b1, size, repeat, iv, RD_SB_WRAP_COPIES + 2);
        trials++;
        CHECK((n > 0) == any, "trial %d: %u intervals, any %d", trial, n, (int)any);
        if (!any || n == 0) {
            continue;
        }
        int32_t e0 = iv[0][0], e1 = iv[0][1];
        for (unsigned i = 0; i < n; i++) {
            CHECK(iv[i][0] >= d0 && iv[i][1] <= d1 && iv[i][0] <= iv[i][1],
                  "trial %d: interval %u inside the hull", trial, i);
            e0 = iv[i][0] < e0 ? iv[i][0] : e0;
            e1 = iv[i][1] > e1 ? iv[i][1] : e1;
        }
        CHECK(e0 == d0 && e1 == d1, "trial %d: the intervals' hull %d..%d, the map's %d..%d", trial,
              e0, e1, d0, d1);
        split += n > 1u;
    }
    printf("  the per-copy map: %llu maps, %llu of them in more than one interval\n",
           (unsigned long long)trials, (unsigned long long)split);
    CHECK(split > 100u, "enough maps with several copies");
}

int main(int argc, char **argv)
{
    printf("rd_shadow_rects_test\n");
    const char *mode = argc > 1 ? argv[1] : "cpu";
    cpuWords();
    cpuBands();
    cpuCopies();
    if (strcmp(mode, "cpu") == 0) {
        if (failures) {
            printf("rd_shadow_rects_test: %d failures\n", failures);
            return 1;
        }
        printf("rd_shadow_rects_test: ok\n");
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
        printf("rd_shadow_rects_test: SKIP: no usable Vulkan device\n");
        return failures ? 1 : 77;
    }
    if (!g_rd.profile.shadowOne) {
        printf("rd_shadow_rects_test: SKIP: no one-draw count\n");
        rd_shutdown();
        return failures ? 1 : 77;
    }
    const bool passed = rd__shadow_rects_selftest();
    const char *words = NULL;
    const int state = rd__shadow_rects_test_state(&words);
    printf("  the start-up self-test (DATE by %s): %s\n",
           g_rd.profile.dateStencil ? "the stencil" : "the snapshot", words);
    if (sabotage) {
        CHECK(!passed && state == 2 && strncmp(words, "failed", 6) == 0,
              "the sabotaged self-test refused: %s", words);
        CHECK(!rd__shadow_rects_on(), "the unit off after a refused self-test");
    } else {
        CHECK(passed && state == 1, "the start-up self-test passed: %s", words);
        CHECK(rd__shadow_rects_on(), "the unit on (ICO_RD_SHADOW_RECTS=1)");
        static const char *const kNames[3] = {"one caster in a corner", "two casters apart",
                                              "no shadow"};
        const bool bspline = g_rd.profile.shadowBspline;
        for (int b = 0; b < 2; b++) {
            g_rd.profile.shadowBspline = b != 0;
            for (int v = 0; v < 3; v++) {
                char w[240];
                const bool ok = rd__shadow_rects_selftest_variant(v, w, sizeof w);
                printf("  %s, B-spline %s: %s\n", kNames[v], b ? "on" : "off", w);
                CHECK(ok, "%s with the B-spline %s: %s", kNames[v], b ? "on" : "off", w);
            }
        }
        g_rd.profile.shadowBspline = bspline;
        char text[400];
        rd__shadow_rects_text(text, sizeof text);
        printf("  --stats: %s\n", text);
        CHECK(strncmp(text, "shadow rects on (self-test passed", 33) == 0, "the stats words: %s",
              text);
    }
    CHECK(rhi_vk_validation_error_count() == 0, "%u validation errors",
          rhi_vk_validation_error_count());
    rd_shutdown();
    if (failures) {
        printf("rd_shadow_rects_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_shadow_rects_test: ok\n");
    return 0;
}
