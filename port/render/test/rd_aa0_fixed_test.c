/* rd_aa0_fixed_test: the softening's AA0 at fixed taps on the CPU
 * (port/render/rd_a1x_form.h; sprite.hlsl's ICO_A1X_FORM A1XF_FIXED entries
 * written out in C), against the area box of above1x_ref.c (the oracle
 * written from the definitions), for each entry the build makes
 * (port/shaders/CMakeLists.txt: 240 x 206 in a 9 x 8 window, 239 x 180 in
 * 9 x 7, 380 x 161 in 13 x 6):
 *   - the window holds the box at its steps: the count never past it, at
 *     every c16;
 *   - every texel the box's bytes (the loads form's under both TEXA clamps),
 *     the window at the box's first texel and moved inside the image at its
 *     edges (each texel weighing its clamped overlap), on images of random
 *     bytes and of single-texel stripes of 0 and 255, with sample points
 *     past every edge;
 *   - the offsets inside Vulkan's guaranteed -8 .. 7 (the base the window's
 *     (W / 2)th texel);
 *   - sprite.hlsl holds the entries' row lists for these windows. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "above1x_ref.h"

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

/* common.hlsli gs_rs_box_lo, gs_rs_count for the box */
static int boxLo(int c16, int step)
{
    return 2 * c16 - ((step < A1X_BOX_MAX32 ? step : A1X_BOX_MAX32) >> 1);
}

static int boxCount(int c16, int step)
{
    const int lo = boxLo(c16, step), st = step < A1X_BOX_MAX32 ? step : A1X_BOX_MAX32;
    return ((lo + st - 1) >> 5) - (lo >> 5) + 1;
}

/* the entries (port/shaders/CMakeLists.txt) */
static const struct {
    int sx, sy, wx, wy;
} kEntry[3] = {{240, 206, 9, 8}, {239, 180, 9, 7}, {380, 161, 13, 6}};

/* sprite.hlsl a1x_clamp_w: texel t's weight in the clamped box on an axis
   of n texels, the first texel's cell from minus infinity, the last's to
   plus infinity */
static int clampW(int lo, int hi, int t, int n)
{
    const int a = t <= 0 ? -1073741824 : 32 * t;
    const int b = t >= n - 1 ? 1073741824 : 32 * t + 32;
    const int w = (hi < b ? hi : b) - (lo > a ? lo : a);
    return w > 0 ? w : 0;
}

/* sprite.hlsl a1x_form_box for A1XF_FIXED: the window at the box's first
   texel or moved inside the image; *edge where it was moved */
static void fixedTexel(int e, int c16x, int c16y, uint32_t out[4], int *edge)
{
    const int sx = kEntry[e].sx, sy = kEntry[e].sy, wx = kEntry[e].wx, wy = kEntry[e].wy;
    const int ox = wx / 2, oy = wy / 2;
    const int lox = boxLo(c16x, sx), hix = lox + sx;
    const int loy = boxLo(c16y, sy), hiy = loy + sy;
    int fx = lox >> 5, fy = loy >> 5;
    const int gx = fx < 0 ? 0 : fx > IW - wx ? IW - wx : fx;
    const int gy = fy < 0 ? 0 : fy > IH - wy ? IH - wy : fy;
    *edge = gx != fx || gy != fy;
    fx = gx;
    fy = gy;
    uint32_t sum[4] = {0, 0, 0, 0};
    const int bx = fx + ox, by = fy + oy;
    for (int j = 0; j < wy; j++) {
        uint32_t row[4] = {0, 0, 0, 0};
        for (int i = 0; i < wx; i++) {
            const int dx = i - ox, dy = j - oy; /* the immediate offsets */
            CHECK(dx >= -8 && dx <= 7 && dy >= -8 && dy <= 7, "offset %d, %d outside -8 .. 7", dx,
                  dy);
            const uint32_t w = (uint32_t)clampW(lox, hix, fx + i, IW);
            for (int ch = 0; ch < 4; ch++) {
                row[ch] += s_img[by + dy][bx + dx][ch] * w;
            }
        }
        const uint32_t w = (uint32_t)clampW(loy, hiy, fy + j, IH);
        for (int ch = 0; ch < 4; ch++) {
            sum[ch] += ((row[ch] * 16u + (uint32_t)sx / 2u) / (uint32_t)sx) * w;
        }
    }
    for (int ch = 0; ch < 4; ch++) {
        out[ch] = (sum[ch] + 8u * (uint32_t)sy) / (16u * (uint32_t)sy);
    }
}

static void testWindows(void)
{
    for (int e = 0; e < 3; e++) {
        for (int c16 = 0; c16 < 64 * 16; c16++) {
            CHECK(boxCount(c16, kEntry[e].sx) <= kEntry[e].wx &&
                      boxCount(c16, kEntry[e].sy) <= kEntry[e].wy,
                  "entry %dx%d c16 %d: the box past the window", kEntry[e].sx, kEntry[e].sy, c16);
        }
    }
}

static void runEntry(int e, int print)
{
    uint32_t texels = 0, edges = 0, same = 0;
    const int sx = kEntry[e].sx, sy = kEntry[e].sy;
    for (int c16y = -40; c16y < 16 * IH + 40; c16y += 3) {
        for (int c16x = -40; c16x < 16 * IW + 40; c16x += 5) {
            uint32_t box[4], got[4];
            int edge = 0;
            texels++;
            fixedTexel(e, c16x, c16y, got, &edge);
            edges += (uint32_t)edge;
            a1x_resample(fetch, NULL, c16x, c16y, (uint32_t)sx, (uint32_t)sy, 1, box);
            if (memcmp(box, got, sizeof(box)) == 0) {
                same++;
            } else if (texels - same == 1) {
                CHECK(0, "entry %d x %d, c16 %d, %d: %u %u %u %u for the box's %u %u %u %u", sx, sy,
                      c16x, c16y, got[0], got[1], got[2], got[3], box[0], box[1], box[2], box[3]);
            }
        }
    }
    CHECK(same == texels, "entry %d x %d: %u of %u texels apart from the box", sx, sy,
          texels - same, texels);
    CHECK(edges > 0 && edges < texels, "entry %d x %d: %u of %u texels at the edge", sx, sy, edges,
          texels);
    if (print) {
        printf("entry %d x %d (32nds): %u texels the box's bytes, %u of them at the edge\n", sx, sy,
               texels, edges);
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
    static const char *const kWant[] = {"#elif ICO_A1X_FORM == A1XF_FIXED\n",
                                        "uint a1x_clamp_w(int lo, int hi, int t, int n)\n",
                                        "#if A1XF_WX == 9\n",
                                        "#elif A1XF_WX == 13\n",
                                        "#if A1XF_WY == 8\n",
                                        "#elif A1XF_WY == 7\n",
                                        "#elif A1XF_WY == 6\n"};
    for (size_t i = 0; i < sizeof(kWant) / sizeof(kWant[0]); i++) {
        CHECK(strstr(buf, kWant[i]) != NULL, "sprite.hlsl has no \"%s\"", kWant[i]);
    }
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
        for (int e = 0; e < 3; e++) {
            runEntry(e, round == 0);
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
