/* rd_aa0_pairs_test: the softening's AA0 by bilinear pairs on the CPU
 * (port/render/rd_aa0_pairs.h; sprite.hlsl sprite_above1x's DF_A1X_PAIRS
 * path written out in C), against the area box of above1x_ref.c (the
 * oracle written from the definitions):
 *   - with a filter that returns the pair's exact mean, every texel of
 *     every phase the box's bytes, at the Pixel 4 XL's steps (SCENE at
 *     3.75 x 3.214 and 3.728 x 3.214 texels a GS pixel into AA0: x 240 and
 *     239, y 206 in 32nds) and a sweep of box steps;
 *   - with a filter that rounds the mean to an 8-bit level (down, up, to
 *     the nearest), every texel within RD_A0P_GATE_LEVELS (1) of the box's
 *     and at least one texel apart (so the model is not trivially exact);
 *   - the fetches: fewer than the box's loads, the counts printed.
 * Images of random bytes; addressing clamped at the image's edges. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "above1x_ref.h"
#include "rd_aa0_pairs.h"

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

enum { MEAN_EXACT, MEAN_FLOOR, MEAN_CEIL, MEAN_NEAREST, MEAN_COUNT };

static const char *const kMean[MEAN_COUNT] = {"exact", "floored", "ceiled", "rounded"};

/* the filter's value at the pair's shared edge, in 8-bit levels, times 510
 * and rounded as the shader takes it (floor(m * 510 + 0.5), m = f / 255) */
static uint32_t pairSum(uint32_t a, uint32_t b, int mean)
{
    const uint32_t s = a + b; /* 2 f exactly with the exact mean */
    switch (mean) {
    case MEAN_FLOOR:
        return s & ~1u;
    case MEAN_CEIL:
        return (s + 1u) & ~1u;
    case MEAN_NEAREST:
        return (s + 1u) & ~1u; /* half up: an odd sum's mean ends in .5 */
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

/* sprite.hlsl sprite_above1x with DF_A1X_PAIRS, both axes the box */
static void pairsTexel(int c16x, int c16y, int sx, int sy, int mean, uint32_t out[4],
                       uint32_t *fetches, uint32_t *loads)
{
    int fx, fy, wx[64], wy[64];
    const int nx = boxTaps(c16x, sx, &fx, wx), ny = boxTaps(c16y, sy, &fy, wy);
    const uint32_t dx = (uint32_t)(sx > 1024 ? 1024 : sx), dy = (uint32_t)(sy > 1024 ? 1024 : sy);
    uint32_t sum[4] = {0, 0, 0, 0};
    for (int j = 0; j < ny; j++) {
        const int y = fy + j;
        uint32_t row[4] = {0, 0, 0, 0};
        int i = 0;
        while (i < nx) {
            const int x = fx + i;
            uint32_t t[4];
            if (y >= 0 && y < IH && i + 1 < nx && wx[i] == 32 && wx[i + 1] == 32 && x >= 0 &&
                x + 1 < IW) {
                uint32_t u[4];
                fetch(NULL, x, y, t);
                fetch(NULL, x + 1, y, u);
                for (int ch = 0; ch < 4; ch++) {
                    row[ch] += pairSum(t[ch], u[ch], mean) * 32u;
                }
                i += 2;
            } else {
                fetch(NULL, x, y, t);
                for (int ch = 0; ch < 4; ch++) {
                    row[ch] += t[ch] * (uint32_t)wx[i];
                }
                i += 1;
            }
            (*fetches)++;
        }
        *loads += (uint32_t)nx;
        for (int ch = 0; ch < 4; ch++) {
            sum[ch] += ((row[ch] * 16u + dx / 2u) / dx) * (uint32_t)wy[j];
        }
    }
    for (int ch = 0; ch < 4; ch++) {
        out[ch] = (sum[ch] + 8u * dy) / (16u * dy);
    }
}

static void runSteps(int sx, int sy, int print)
{
    uint32_t fetches = 0, loads = 0, texels = 0;
    int largest[MEAN_COUNT] = {0, 0, 0, 0}, apart[MEAN_COUNT] = {0, 0, 0, 0};
    for (int c16y = 16; c16y < 16 * (IH - 1); c16y += 3) {
        for (int c16x = 16; c16x < 16 * (IW - 1); c16x += 5) {
            uint32_t box[4];
            a1x_resample(fetch, NULL, c16x, c16y, (uint32_t)sx, (uint32_t)sy, 1, box);
            for (int mean = 0; mean < MEAN_COUNT; mean++) {
                uint32_t got[4], f = 0, l = 0;
                pairsTexel(c16x, c16y, sx, sy, mean, got, &f, &l);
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
    CHECK(largest[MEAN_EXACT] == 0,
          "steps %d x %d: the exact mean %d levels from the box (%d "
          "texels apart)",
          sx, sy, largest[MEAN_EXACT], apart[MEAN_EXACT]);
    for (int mean = MEAN_FLOOR; mean < MEAN_COUNT; mean++) {
        CHECK(largest[mean] <= (int)RD_A0P_GATE_LEVELS,
              "steps %d x %d: the %s mean %d levels from the box", sx, sy, kMean[mean],
              largest[mean]);
    }
    CHECK(fetches <= loads, "steps %d x %d: %u fetches for the box's %u loads", sx, sy, fetches,
          loads);
    if (print) {
        printf("steps %d x %d (32nds): %.2f fetches a texel by pairs, %.2f loads by the box; the "
               "mean floored: %d texels of %u apart, the largest by %d; ceiled %d (%d), rounded "
               "%d (%d)\n",
               sx, sy, (double)fetches / texels, (double)loads / texels, apart[MEAN_FLOOR], texels,
               largest[MEAN_FLOOR], apart[MEAN_CEIL], largest[MEAN_CEIL], apart[MEAN_NEAREST],
               largest[MEAN_NEAREST]);
    }
    /* the rounded means must differ somewhere at the phones' steps (the
       model is not trivially exact) */
    if (print) {
        CHECK(apart[MEAN_FLOOR] > 0, "steps %d x %d: the floored mean never apart", sx, sy);
        /* at the phones' steps about two fetches in three of the box's loads
           (41 of 63 a texel on this image, by the build-host model) */
        CHECK(fetches * 4u < loads * 3u,
              "steps %d x %d: %u fetches, not under three quarters of "
              "the box's %u loads",
              sx, sy, fetches, loads);
    }
}

int main(void)
{
    uint32_t seed = 0x9E3779B9u;
    for (int round = 0; round < 2; round++) {
        for (int y = 0; y < IH; y++) {
            for (int x = 0; x < IW; x++) {
                for (int ch = 0; ch < 4; ch++) {
                    seed = seed * 1664525u + 1013904223u;
                    s_img[y][x][ch] = (uint8_t)(seed >> 24);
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
    if (s_fails) {
        printf("rd_aa0_pairs_test: %d failures\n", s_fails);
        return 1;
    }
    printf("rd_aa0_pairs_test: ok\n");
    return 0;
}
