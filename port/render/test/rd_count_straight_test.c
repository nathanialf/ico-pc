/* rd_count_straight_test.c: the shadow count by a fixed window
 * (rd_count_straight.c, port/shaders/shadow_count_straight.hlsl), CPU only.
 *
 *   1. the window: floor(f) + 2 texels a side, 3 at least, none past 6;
 *   2. the gate: the window from the DrawCB's scale, the loads or the
 *      view's green channel refused, a scale no window holds refused;
 *   3. the arithmetic, written out in C as both entries compute it (float,
 *      no contraction): shadow_count_ps's loops (a term only where m != 0,
 *      the table texel of a run held) against the window's N x N terms (each
 *      weight its overlap inside the box, +0.0 past it, every table texel
 *      read), over random stencils at the Pixel 4 XL's scales (3042 / 816 x
 *      1440 / 448 and x 1286 / 448), the PowerVR phone's 4.62, 2x and 1x,
 *      with Full pixel's crop and without: every GS pixel's four floats the
 *      same bits, and each box within its window;
 *   4. the words and the --stats text without a device. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_count_straight.h"
#include "rd_internal.h"
#include "shader_consts.h"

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

static void testWindow(void)
{
    CHECK(rd__count_straight_window(1.0f, 1.0f) == 3, "1x: 3");
    CHECK(rd__count_straight_window(0.5f, 0.5f) == 3, "under 1: 3");
    CHECK(rd__count_straight_window(2.0f, 2.0f) == 4, "2x: 4");
    CHECK(rd__count_straight_window(3042.0f / 816.0f, 1440.0f / 448.0f) == 5, "the Pixel: 5");
    CHECK(rd__count_straight_window(3042.0f / 816.0f, 1286.0f / 448.0f) == 5,
          "the Pixel with its bars: 5");
    CHECK(rd__count_straight_window(4.617f, 4.62f) == 6, "the PowerVR phone: 6");
    CHECK(rd__count_straight_window(5.0f, 1.0f) == 0, "5 texels: none");
    CHECK(rd__count_straight_window(0.0f, 1.0f) == 0, "0: none");
    CHECK(rd__count_straight_window(NAN, 1.0f) == 0, "NaN: none");
}

static void testGate(void)
{
    IcoDrawCB cb;
    memset(&cb, 0, sizeof(cb));
    cb.param[0] = 3042.0f / 816.0f;
    cb.param[1] = 1440.0f / 448.0f;
    cb.param[2] = 3042.0f;
    cb.param[3] = 1440.0f;
    int n = 0;
    CHECK(rd__count_straight_why(&cb, &n) == RD_CST_WHY_NONE && n == 5, "the Pixel: taken, 5");
    cb.mode[1] = 1u;
    CHECK(rd__count_straight_why(&cb, NULL) == RD_CST_WHY_FORM, "the loads: refused");
    cb.mode[1] = 0u;
    cb.mode[0] = 1u;
    CHECK(rd__count_straight_why(&cb, NULL) == RD_CST_WHY_FORM, "green: refused");
    cb.mode[0] = 0u;
    cb.param[0] = 7.0f;
    CHECK(rd__count_straight_why(&cb, NULL) == RD_CST_WHY_SCALE, "7 texels: refused");
    CHECK(rd__count_straight_why(NULL, NULL) == RD_CST_WHY_SCALE, "no DrawCB: refused");
}

/* ----------------------------------------------- the two entries, in C */

static float tableTexel(uint32_t m, int ch)
{
    /* RGBA8_UNORM's float of rd__shadow_table_texel (the step 4) */
    uint8_t rgba[4];
    rd__shadow_table_texel(m, 4u, rgba);
    return (float)rgba[ch] / 255.0f;
}

typedef struct Src {
    uint32_t w, h;
    const uint8_t *m; /* the stencil's bits 0-5 */
} Src;

static uint32_t at(const Src *s, int x, int y)
{
    /* the gathers' clamp (texels past the edge are never weighted) */
    x = x < 0 ? 0 : x >= (int)s->w ? (int)s->w - 1 : x;
    y = y < 0 ? 0 : y >= (int)s->h ? (int)s->h - 1 : y;
    return s->m[(size_t)y * s->w + (size_t)x] & 0x3Fu;
}

typedef struct Box {
    float lo[2], hi[2];
    int first[2], last[2];
} Box;

static Box box(const float px[2], const float f[2], float z, uint32_t w, uint32_t h)
{
    Box b;
    b.lo[0] = floorf(px[0]) * f[0] - z;
    b.lo[1] = floorf(px[1]) * f[1];
    b.hi[0] = b.lo[0] + f[0];
    b.hi[1] = b.lo[1] + f[1];
    const int size[2] = {(int)w, (int)h};
    for (int a = 0; a < 2; a++) {
        const int fl = (int)floorf(b.lo[a]);
        b.first[a] = fl > 0 ? fl : 0;
        const int ce = (int)ceilf(b.hi[a]);
        b.last[a] = ce < size[a] ? ce : size[a];
    }
    return b;
}

static void reference(const Src *s, const Box *b, const float f[2], float out[4])
{
    float sum[4] = {0.0f, 0.0f, 0.0f, 0.0f}, v[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    uint32_t held = 64u;
    for (int y = b->first[1]; y < b->last[1]; y++) {
        const float wy = fminf(b->hi[1], (float)(y + 1)) - fmaxf(b->lo[1], (float)y);
        for (int x = b->first[0]; x < b->last[0]; x++) {
            const uint32_t m = at(s, x, y);
            if (m != 0u) {
                if (m != held) {
                    for (int c = 0; c < 4; c++) {
                        v[c] = tableTexel(m, c);
                    }
                    held = m;
                }
                const float wx = fminf(b->hi[0], (float)(x + 1)) - fmaxf(b->lo[0], (float)x);
                for (int c = 0; c < 4; c++) {
                    sum[c] += v[c] * (wx * wy);
                }
            }
        }
    }
    for (int c = 0; c < 4; c++) {
        out[c] = sum[c] / (f[0] * f[1]);
    }
}

static void window(const Src *s, const Box *b, const float f[2], int n, float out[4])
{
    float wx[RD_CST_MAX], wy[RD_CST_MAX], sum[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    for (int k = 0; k < n; k++) {
        const int x = b->first[0] + k, y = b->first[1] + k;
        const float ox = fminf(b->hi[0], (float)(x + 1)) - fmaxf(b->lo[0], (float)x);
        const float oy = fminf(b->hi[1], (float)(y + 1)) - fmaxf(b->lo[1], (float)y);
        wx[k] = x < b->last[0] ? ox : 0.0f;
        wy[k] = y < b->last[1] ? oy : 0.0f;
    }
    for (int r = 0; r < n; r++) {
        for (int c = 0; c < n; c++) {
            const uint32_t m = at(s, b->first[0] + c, b->first[1] + r);
            for (int ch = 0; ch < 4; ch++) {
                sum[ch] += tableTexel(m, ch) * (wx[c] * wy[r]);
            }
        }
    }
    for (int c = 0; c < 4; c++) {
        out[c] = sum[c] / (f[0] * f[1]);
    }
}

static uint32_t rng(uint32_t *s)
{
    *s ^= *s << 13;
    *s ^= *s >> 17;
    *s ^= *s << 5;
    return *s;
}

static void testSums(void)
{
    static const struct {
        const char *name;
        uint32_t gw, gh, tw, th;
        float crop; /* Full pixel's left-out texels */
    } kCases[] = {
        {"p4xl", 816, 448, 3042, 1440, 0.0f},      {"p4xl bars", 816, 448, 3042, 1286, 0.0f},
        {"p4xl crop", 816, 448, 3042, 1440, 1.0f}, {"pvr", 512, 448, 2364, 2070, 0.0f},
        {"2x", 640, 448, 1280, 896, 0.0f},         {"1x", 640, 448, 640, 448, 0.0f},
    };

    uint32_t seed = 0x2545F491u;
    for (size_t ci = 0; ci < sizeof(kCases) / sizeof(kCases[0]); ci++) {
        const uint32_t tw = kCases[ci].tw, th = kCases[ci].th;
        uint8_t *m = malloc((size_t)tw * th);
        if (!m) {
            CHECK(0, "no memory");
            return;
        }
        /* bands of equal values with random edges, zeros among them: the
           count's runs and its m == 0 skips */
        for (uint32_t y = 0; y < th; y++) {
            uint32_t v = 0, left = 0;
            for (uint32_t x = 0; x < tw; x++) {
                if (left == 0) {
                    v = rng(&seed) % 3u == 0 ? 0u : rng(&seed) & 0x3Fu;
                    left = 1u + rng(&seed) % 9u;
                }
                m[(size_t)y * tw + x] = (uint8_t)(v | (rng(&seed) & 0xC0u)); /* DATE's bits */
                left--;
            }
        }
        const Src s = {tw, th, m};
        const float f[2] = {kCases[ci].crop > 0.0f ? (float)(tw - 2) / (float)kCases[ci].gw
                                                   : (float)tw / (float)kCases[ci].gw,
                            (float)th / (float)kCases[ci].gh};
        const int n = rd__count_straight_window(f[0], f[1]);
        CHECK(n >= RD_CST_MIN && n <= RD_CST_MAX, "%s: a window", kCases[ci].name);
        uint64_t texels = 0, apart = 0, wide = 0;
        for (uint32_t gy = 0; gy < kCases[ci].gh && n; gy++) {
            for (uint32_t gx = 0; gx < kCases[ci].gw; gx++) {
                const float px[2] = {(float)gx + 0.5f, (float)gy + 0.5f};
                const Box b = box(px, f, kCases[ci].crop, tw, th);
                if (b.last[0] - b.first[0] > n || b.last[1] - b.first[1] > n) {
                    wide++;
                }
                float a[4], c[4];
                reference(&s, &b, f, a);
                window(&s, &b, f, n, c);
                apart += memcmp(a, c, sizeof(a)) != 0;
                texels++;
            }
        }
        printf("  %s: scale %.4f x %.4f, window %d: %llu GS pixels, %llu apart, %llu wider\n",
               kCases[ci].name, (double)f[0], (double)f[1], n, (unsigned long long)texels,
               (unsigned long long)apart, (unsigned long long)wide);
        CHECK(apart == 0 && wide == 0 && texels > 0, "%s: %llu apart, %llu wider than the window",
              kCases[ci].name, (unsigned long long)apart, (unsigned long long)wide);
        free(m);
    }
}

static void testWords(void)
{
    char text[512];
    rd__count_straight_text(text, sizeof text);
    printf("  --stats: %s\n", text);
    static const char kHead[] = "count straight off (self-test not run): 0 shadow counts by a "
                                "fixed window";
    CHECK(strncmp(text, kHead, sizeof(kHead) - 1) == 0, "the stats words: %s", text);
    CHECK(strcmp(rd__count_straight_why_text(RD_CST_WHY_SCALE), "a scale no window holds") == 0,
          "a why's words");
    CHECK(rd__count_straight_fs_name(RD_FS_SCS5) &&
              strcmp(rd__count_straight_fs_name(RD_FS_SCS5), "shadow_count_straight5_ps") == 0,
          "the slot's name");
    CHECK(rd__count_straight_fs_name(RD_FS_SHADOW_COUNT) == NULL, "not its slot");
}

int main(void)
{
    printf("rd_count_straight_test\n");
    testWindow();
    testGate();
    testSums();
    testWords();
    if (failures) {
        printf("rd_count_straight_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_count_straight_test: ok\n");
    return 0;
}
