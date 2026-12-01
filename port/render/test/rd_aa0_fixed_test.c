/* rd_aa0_fixed_test: the softening's AA0 at fixed taps on the CPU
 * (port/render/rd_aa0_fixed.h; sprite.hlsl sprite_a1x_fixed written out in
 * C), against the area box of above1x_ref.c (the oracle written from the
 * definitions):
 *   - the window by the steps as the shader picks it (9 x 8 up to 256 x 224,
 *     13 x 8 up to 384 x 224 in 32nds) holds every phase's box: the count
 *     never past the window, for every c16 at every step pair up to each
 *     class's limits;
 *   - every texel whose window lies inside the image the same bytes as the
 *     box, at the Pixel 4 XL's steps (play 240 x 206, 239 x 180 at its
 *     3.725 x 2.871, the title's 380 x 161) and a sweep of steps in both classes, on images of random
 *     bytes and of single-texel stripes of 0 and 255; most texels inside
 *     (the path is not trivially empty);
 *   - the offsets inside Vulkan's guaranteed -8 .. 7;
 *   - the shader's A1X_FIXED and A1X_FIXED_MARK words equal RD_A0F_WORD and
 *     RD_A0F_MARK (sprite.hlsl read).
 * Addressing clamped at the image's edges (the oracle's; the window form is
 * only taken where every tap is inside). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "above1x_ref.h"
#include "rd_aa0_fixed.h"

#define IW 96
#define IH 72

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

/* common.hlsli gs_rs_box_lo, gs_rs_first, gs_rs_count for the box */
static int boxLo(int c16, int step)
{
    return 2 * c16 - ((step < A1X_BOX_MAX32 ? step : A1X_BOX_MAX32) >> 1);
}

static int boxCount(int c16, int step)
{
    const int lo = boxLo(c16, step), st = step < A1X_BOX_MAX32 ? step : A1X_BOX_MAX32;
    return ((lo + st - 1) >> 5) - (lo >> 5) + 1;
}

/* the shader's window class: 1 (9 x 8, base offsets 4, 4), 2 (13 x 8, 6,
   4), 0 none */
static int windowOf(int sx, int sy, int *wx, int *wy, int *ox, int *oy)
{
    if (sx <= 256 && sy <= 224) {
        *wx = 9, *wy = 8, *ox = 4, *oy = 4;
        return 1;
    }
    if (sx <= 384 && sy <= 224) {
        *wx = 13, *wy = 8, *ox = 6, *oy = 4;
        return 2;
    }
    return 0;
}

/* sprite_a1x_fixed: false where the window leaves the image or the box's
   count is past it (the general path's) */
static int fixedTexel(int c16x, int c16y, int sx, int sy, uint32_t out[4])
{
    int wx, wy, ox, oy;
    if (!windowOf(sx, sy, &wx, &wy, &ox, &oy)) {
        return 0;
    }
    const int lox = boxLo(c16x, sx), hix = lox + (sx < A1X_BOX_MAX32 ? sx : A1X_BOX_MAX32);
    const int loy = boxLo(c16y, sy), hiy = loy + (sy < A1X_BOX_MAX32 ? sy : A1X_BOX_MAX32);
    const int fx = lox >> 5, fy = loy >> 5;
    if (boxCount(c16x, sx) > wx || boxCount(c16y, sy) > wy || fx < 0 || fy < 0 || fx + wx > IW ||
        fy + wy > IH) {
        return 0;
    }
    const uint32_t divx = (uint32_t)(hix - lox), divy = (uint32_t)(hiy - loy);
    uint32_t sum[4] = {0, 0, 0, 0};
    const int bx = fx + ox, by = fy + oy;
    for (int j = 0; j < wy; j++) {
        uint32_t row[4] = {0, 0, 0, 0};
        for (int i = 0; i < wx; i++) {
            const int dx = i - ox, dy = j - oy; /* the immediate offsets */
            CHECK(dx >= -8 && dx <= 7 && dy >= -8 && dy <= 7, "offset %d, %d outside -8 .. 7", dx,
                  dy);
            const uint32_t w = (uint32_t)a1x_box_w(lox, hix, fx + i);
            for (int ch = 0; ch < 4; ch++) {
                row[ch] += s_img[by + dy][bx + dx][ch] * w;
            }
        }
        const uint32_t w = (uint32_t)a1x_box_w(loy, hiy, fy + j);
        for (int ch = 0; ch < 4; ch++) {
            sum[ch] += ((row[ch] * 16u + divx / 2u) / divx) * w;
        }
    }
    for (int ch = 0; ch < 4; ch++) {
        out[ch] = (sum[ch] + 8u * divy) / (16u * divy);
    }
    return 1;
}

/* every step pair a window class takes: the box's count at every phase
   within the window on both axes */
static void testWindows(void)
{
    static int most[385];
    for (int s = 65; s <= 384; s++) {
        for (int c16 = 0; c16 < 32 * 16; c16++) {
            most[s] = boxCount(c16, s) > most[s] ? boxCount(c16, s) : most[s];
        }
    }
    for (int sx = 65; sx <= 384; sx++) {
        for (int sy = 65; sy <= 224; sy++) {
            int wx, wy, ox, oy;
            CHECK(windowOf(sx, sy, &wx, &wy, &ox, &oy) != 0, "steps %d x %d: no window", sx, sy);
            CHECK(most[sx] <= wx && most[sy] <= wy,
                  "steps %d x %d: up to %d x %d taps, window %d x %d", sx, sy, most[sx], most[sy],
                  wx, wy);
        }
    }
    int wx, wy, ox, oy;
    CHECK(windowOf(385, 100, &wx, &wy, &ox, &oy) == 0, "steps 385 across given a window");
    CHECK(windowOf(100, 225, &wx, &wy, &ox, &oy) == 0, "steps 225 down given a window");
}

static void runSteps(int sx, int sy, int print)
{
    uint32_t texels = 0, inside = 0, same = 0;
    for (int c16y = 8; c16y < 16 * IH; c16y += 3) {
        for (int c16x = 8; c16x < 16 * IW; c16x += 5) {
            uint32_t box[4], got[4];
            texels++;
            if (!fixedTexel(c16x, c16y, sx, sy, got)) {
                continue;
            }
            inside++;
            a1x_resample(fetch, NULL, c16x, c16y, (uint32_t)sx, (uint32_t)sy, 1, box);
            if (memcmp(box, got, sizeof(box)) == 0) {
                same++;
            } else if (inside - same == 1) {
                CHECK(0, "steps %d x %d, c16 %d, %d: %u %u %u %u for the box's %u %u %u %u", sx, sy,
                      c16x, c16y, got[0], got[1], got[2], got[3], box[0], box[1], box[2], box[3]);
            }
        }
    }
    CHECK(same == inside, "steps %d x %d: %u of %u texels inside apart from the box", sx, sy,
          inside - same, inside);
    CHECK(inside * 2u > texels, "steps %d x %d: only %u of %u texels inside a window", sx, sy,
          inside, texels);
    if (print) {
        printf("steps %d x %d (32nds): %u of %u texels at fixed taps, every one the box's bytes\n",
               sx, sy, inside, texels);
    }
}

static void testShaderWords(void)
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
    char want[64];
    snprintf(want, sizeof(want), "#define A1X_FIXED %uu\n", RD_A0F_WORD);
    CHECK(strstr(buf, want) != NULL, "sprite.hlsl has no \"%s\"", want);
    snprintf(want, sizeof(want), "#define A1X_FIXED_MARK %uu\n", RD_A0F_MARK);
    CHECK(strstr(buf, want) != NULL, "sprite.hlsl has no \"%s\"", want);
#endif
}

int main(void)
{
    testWindows();
    uint32_t seed = 0x2545F491u;
    for (int round = 0; round < 2; round++) {
        for (int y = 0; y < IH; y++) {
            for (int x = 0; x < IW; x++) {
                for (int ch = 0; ch < 4; ch++) {
                    seed = seed * 1664525u + 1013904223u;
                    /* round 1: single-texel stripes of 0 and 255 */
                    s_img[y][x][ch] =
                        round == 1 ? (uint8_t)((x + y + ch) % 2 ? 255 : 0) : (uint8_t)(seed >> 24);
                }
            }
        }
        /* the Pixel 4 XL's: play (SCENE at 3.75 x 3.214, two GS texels an AA0
           texel), its 3.725 x 2.871, the title at 5.94 x 2.51 */
        runSteps(240, 206, round == 0);
        runSteps(239, 180, round == 0);
        runSteps(380, 161, round == 0);
        /* a sweep of steps in both windows */
        for (int sx = 65; sx <= 384; sx += 29) {
            runSteps(sx, 65 + (sx * 7) % 160, 0);
        }
    }
    testShaderWords();
    if (s_fails) {
        printf("rd_aa0_fixed_test: %d failures\n", s_fails);
        return 1;
    }
    printf("rd_aa0_fixed_test: ok\n");
    return 0;
}
