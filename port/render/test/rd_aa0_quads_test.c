/* rd_aa0_quads_test: the softening's AA0 by bilinear quads on the CPU
 * (port/render/rd_aa0_quads.h; sprite.hlsl sprite_a1x_quads written out in
 * C), against the area box of above1x_ref.c (the oracle written from the
 * definitions):
 *   - with a filter whose quad and pair values are the texels' exact mean,
 *     with one that floors, ceils or rounds the mean to an 8-bit level, and
 *     with one that truncates or rounds each axis's lerp to a level in turn
 *     (an 8-bit fixed-point filter), every texel of every phase within
 *     RD_A0Q_GATE_LEVELS (1) of the box at the Pixel 4 XL's steps (x 240
 *     and 239, y 206 in 32nds) and over a sweep of box steps, on images of
 *     random bytes and of single-texel stripes of 0 and 255; at least one
 *     texel apart (the model is not trivially exact);
 *   - the fetches: under half the box's loads at the phones' steps, the
 *     counts printed;
 *   - sprite.hlsl holds the quads' own entry (ICO_A1X_FORM A1XF_QUADS).
 * Addressing clamped at the image's edges. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "above1x_ref.h"
#include "rd_aa0_quads.h"

#define IW 72
#define IH 64

static uint8_t s_img[IH][IW][4];
static int s_fails;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            s_fails++;                                                                             \
        }                                                                                          \
    } while (0)

static void fetch(void *user, int x, int y, uint32_t out[4])
{
    (void)user;
    x = x < 0 ? 0 : x >= IW ? IW - 1 : x;
    y = y < 0 ? 0 : y >= IH ? IH - 1 : y;
    for (int ch = 0; ch < 4; ch++) {
        out[ch] = s_img[y][x][ch];
    }
}

enum {
    MEAN_EXACT,
    MEAN_FLOOR,
    MEAN_CEIL,
    MEAN_NEAREST,
    MEAN_AXIS_TRUNC,
    MEAN_AXIS_ROUND,
    MEAN_COUNT
};

static const char *const kMean[MEAN_COUNT] = {"exact",   "floored",      "ceiled",
                                              "rounded", "axes floored", "axes rounded"};

/* n texels' sum (2: a pair, 4: a quad a, b over c, d) as the shader takes
 * it from the filter's value: n times the mean, the mean as the filter
 * returns it in 8-bit levels */
static uint32_t filtSum(const uint32_t *v, int n, int mean)
{
    const uint32_t s = n == 2 ? v[0] + v[1] : v[0] + v[1] + v[2] + v[3];
    const uint32_t nn = (uint32_t)n;
    switch (mean) {
    case MEAN_FLOOR:
        return s / nn * nn;
    case MEAN_CEIL:
        return (s + nn - 1u) / nn * nn;
    case MEAN_NEAREST:
        return (s + nn / 2u) / nn * nn; /* half up */
    case MEAN_AXIS_TRUNC:
        return n == 2 ? (s / 2u) * 2u : (((v[0] + v[1]) / 2u + (v[2] + v[3]) / 2u) / 2u) * 4u;
    case MEAN_AXIS_ROUND:
        return n == 2 ? ((s + 1u) / 2u) * 2u
                      : (((v[0] + v[1] + 1u) / 2u + (v[2] + v[3] + 1u) / 2u + 1u) / 2u) * 4u;
    default:
        return s;
    }
}

/* the box's taps of an axis (common.hlsli gs_rs_box_lo, gs_rs_first,
 * gs_rs_count, gs_box_w) */
static int boxTaps(int c16, int step, int *first, int w[64])
{
    const int st = step > 1024 ? 1024 : step;
    const int lo = 2 * c16 - (st >> 1);
    *first = lo >> 5;
    const int n = ((lo + st - 1) >> 5) - (lo >> 5) + 1;
    for (int k = 0; k < n && k < 64; k++) {
        w[k] = a1x_box_w(lo, lo + st, *first + k);
    }
    return n;
}

/* sprite.hlsl sprite_a1x_quads, both axes the box */
static void quadsTexel(int c16x, int c16y, int sx, int sy, int mean, uint32_t out[4],
                       uint32_t *fetches, uint32_t *loads)
{
    int fx, fy, wx[64], wy[64];
    const int nx = boxTaps(c16x, sx, &fx, wx), ny = boxTaps(c16y, sy, &fy, wy);
    const uint32_t dx = (uint32_t)(sx > 1024 ? 1024 : sx), dy = (uint32_t)(sy > 1024 ? 1024 : sy);
    uint32_t sum[4] = {0, 0, 0, 0};
    int j = 0;
    while (j < ny) {
        const int y = fy + j;
        const int two = j + 1 < ny && wy[j] == 32 && wy[j + 1] == 32 && y >= 0 && y + 1 < IH;
        const int inRow = y >= 0 && y < IH;
        uint32_t row[4] = {0, 0, 0, 0};
        int i = 0;
        while (i < nx) {
            const int x = fx + i;
            const int pair = i + 1 < nx && wx[i] == 32 && wx[i + 1] == 32 && x >= 0 && x + 1 < IW;
            uint32_t a[4], b[4], c[4], d[4];
            if (two && pair) {
                fetch(NULL, x, y, a);
                fetch(NULL, x + 1, y, b);
                fetch(NULL, x, y + 1, c);
                fetch(NULL, x + 1, y + 1, d);
                for (int ch = 0; ch < 4; ch++) {
                    const uint32_t v[4] = {a[ch], b[ch], c[ch], d[ch]};
                    row[ch] += filtSum(v, 4, mean) * 32u;
                }
                i += 2;
            } else if (two && x >= 0 && x < IW) {
                fetch(NULL, x, y, a);
                fetch(NULL, x, y + 1, c);
                for (int ch = 0; ch < 4; ch++) {
                    const uint32_t v[2] = {a[ch], c[ch]};
                    row[ch] += filtSum(v, 2, mean) * (uint32_t)wx[i];
                }
                i += 1;
            } else if (two) {
                fetch(NULL, x, y, a);
                fetch(NULL, x, y + 1, c);
                for (int ch = 0; ch < 4; ch++) {
                    row[ch] += (a[ch] + c[ch]) * (uint32_t)wx[i];
                }
                (*fetches)++; /* two loads */
                i += 1;
            } else if (pair && inRow) {
                fetch(NULL, x, y, a);
                fetch(NULL, x + 1, y, b);
                for (int ch = 0; ch < 4; ch++) {
                    const uint32_t v[2] = {a[ch], b[ch]};
                    row[ch] += filtSum(v, 2, mean) * 32u;
                }
                i += 2;
            } else {
                fetch(NULL, x, y, a);
                for (int ch = 0; ch < 4; ch++) {
                    row[ch] += a[ch] * (uint32_t)wx[i];
                }
                i += 1;
            }
            (*fetches)++;
        }
        *loads += (uint32_t)nx * (two ? 2u : 1u);
        for (int ch = 0; ch < 4; ch++) {
            sum[ch] += ((row[ch] * 16u + dx / 2u) / dx) * (two ? 32u : (uint32_t)wy[j]);
        }
        j += two ? 2 : 1;
    }
    for (int ch = 0; ch < 4; ch++) {
        out[ch] = (sum[ch] + 8u * dy) / (16u * dy);
    }
}

static void runSteps(int sx, int sy, int print)
{
    uint32_t fetches = 0, loads = 0, texels = 0;
    int largest[MEAN_COUNT] = {0}, apart[MEAN_COUNT] = {0};
    for (int c16y = 16; c16y < 16 * (IH - 1); c16y += 3) {
        for (int c16x = 16; c16x < 16 * (IW - 1); c16x += 5) {
            uint32_t box[4];
            a1x_resample(fetch, NULL, c16x, c16y, (uint32_t)sx, (uint32_t)sy, 1, box);
            for (int mean = 0; mean < MEAN_COUNT; mean++) {
                uint32_t got[4], f = 0, l = 0;
                quadsTexel(c16x, c16y, sx, sy, mean, got, &f, &l);
                if (mean == MEAN_EXACT) {
                    fetches += f;
                    loads += l;
                    texels++;
                }
                int d = 0;
                for (int ch = 0; ch < 4; ch++) {
                    const int e = abs((int)got[ch] - (int)box[ch]);
                    d = e > d ? e : d;
                }
                largest[mean] = d > largest[mean] ? d : largest[mean];
                apart[mean] += d > 0;
            }
        }
    }
    for (int mean = 0; mean < MEAN_COUNT; mean++) {
        CHECK(largest[mean] <= (int)RD_A0Q_GATE_LEVELS,
              "steps %d x %d: the %s mean %d levels from the box", sx, sy, kMean[mean],
              largest[mean]);
    }
    CHECK(fetches <= loads, "steps %d x %d: %u fetches for the box's %u loads", sx, sy, fetches,
          loads);
    if (print) {
        printf("steps %d x %d (32nds): %.2f fetches a texel by quads, %.2f loads by the box; "
               "texels apart (of %u) and the largest: exact %d (%d), floored %d (%d), ceiled %d "
               "(%d), rounded %d (%d), axes floored %d (%d), axes rounded %d (%d)\n",
               sx, sy, (double)fetches / texels, (double)loads / texels, texels, apart[MEAN_EXACT],
               largest[MEAN_EXACT], apart[MEAN_FLOOR], largest[MEAN_FLOOR], apart[MEAN_CEIL],
               largest[MEAN_CEIL], apart[MEAN_NEAREST], largest[MEAN_NEAREST],
               apart[MEAN_AXIS_TRUNC], largest[MEAN_AXIS_TRUNC], apart[MEAN_AXIS_ROUND],
               largest[MEAN_AXIS_ROUND]);
        /* the model is not trivially exact, and at the phones' steps under
           half the box's loads (about 28 of 63 a texel by the build-host
           model) */
        CHECK(apart[MEAN_FLOOR] > 0, "steps %d x %d: the floored mean never apart", sx, sy);
        CHECK(fetches * 2u < loads, "steps %d x %d: %u fetches, not under half the box's %u loads",
              sx, sy, fetches, loads);
    }
}

static void testShaderWord(void)
{
#ifdef ICO_TEST_SPRITE_HLSL
    FILE *f = fopen(ICO_TEST_SPRITE_HLSL, "rb");
    CHECK(f != NULL, "%s not read", ICO_TEST_SPRITE_HLSL);
    if (!f) {
        return;
    }
    static char buf[1 << 17];
    const size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = '\0';
    /* the quads' own entry (rd_a1x_form.c: sprite_a1x_quads_ps) */
    const char *want = "#elif ICO_A1X_FORM == A1XF_QUADS\n";
    CHECK(strstr(buf, want) != NULL, "sprite.hlsl has no \"%s\"", want);
#endif
}

int main(void)
{
    uint32_t seed = 0x9E3779B9u;
    for (int round = 0; round < 3; round++) {
        for (int y = 0; y < IH; y++) {
            for (int x = 0; x < IW; x++) {
                for (int ch = 0; ch < 4; ch++) {
                    seed = seed * 1664525u + 1013904223u;
                    /* round 2: single-texel stripes of 0 and 255 (the
                       largest step a quad can straddle) */
                    s_img[y][x][ch] =
                        round == 2 ? (uint8_t)((x + ch) % 2 ? 255 : 0) : (uint8_t)(seed >> 24);
                }
            }
        }
        /* the Pixel 4 XL's: SCENE at 3.75 and 3.728 texels a GS pixel
           across (2 GS pixels an AA0 texel), 3.214 down (2 GS rows) */
        runSteps(240, 206, round == 0);
        runSteps(239, 206, round == 0);
        /* a sweep of box steps on both axes, on the first image */
        for (int sx = 65; round == 0 && sx <= 400; sx += 35) {
            runSteps(sx, 65 + (sx * 7) % 300, 0);
        }
    }
    testShaderWord();
    if (s_fails) {
        printf("rd_aa0_quads_test: %d failures\n", s_fails);
        return 1;
    }
    printf("rd_aa0_quads_test: ok\n");
    return 0;
}
