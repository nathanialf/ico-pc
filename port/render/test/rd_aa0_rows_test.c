/* rd_aa0_rows_test: the softening's SCENE into AA0 in two steps on the CPU
 * (port/render/rd_aa0_rows.h; aa0_rows.hlsl's aa0_rows_ps and aa0_col_ps
 * written out in C, the ROWS texel through a half float), against the area
 * box of above1x_ref.c (the oracle written from the definitions):
 *   - the windows (rd__aa0_rows_windows) hold the box at their steps: the
 *     count never past them, at every c16, for every step they take;
 *   - every texel the box's bytes at the phone's, the title's and a tall
 *     case's steps and at random steps the windows take, on images of
 *     random bytes and of single-texel stripes, sample points past every
 *     edge; each R' - 2040 a half float holds exactly;
 *   - the fit (rd__aa0_rows_fit): at the Pixel 4 XL's play (SCENE 3042
 *     wide at 3.75 with a crop of 9, AA0 408) every column's c16 is
 *     120 c - 99 with the margin 0.5; refused where a column's point lies
 *     within RD_AA0_ROWS_MARGIN of a rounding edge, where the product would
 *     wrap, and for an empty sprite; rd__aa0_rows_c16 floors negatives;
 *   - aa0_rows.hlsl holds the entries' tap lists for these windows. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "above1x_ref.h"
#include "rd_aa0_rows.h"

#define IW 120
#define IH 90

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

static int boxLo(int c16, int step)
{
    return 2 * c16 - ((step < A1X_BOX_MAX32 ? step : A1X_BOX_MAX32) >> 1);
}

static int boxCount(int c16, int step)
{
    const int lo = boxLo(c16, step), st = step < A1X_BOX_MAX32 ? step : A1X_BOX_MAX32;
    return ((lo + st - 1) >> 5) - (lo >> 5) + 1;
}

static int clampW(int lo, int hi, int t, int n)
{
    const int a = t <= 0 ? -1073741824 : 32 * t;
    const int b = t >= n - 1 ? 1073741824 : 32 * t + 32;
    const int w = (hi < b ? hi : b) - (lo > a ? lo : a);
    return w > 0 ? w : 0;
}

/* a float's value through a half float (round to nearest even): v when a
   half holds it */
static float viaHalf(float v)
{
    const float a = fabsf(v);
    if (a == 0.0f) {
        return v;
    }
    int e;
    (void)frexpf(a, &e);
    const float q = ldexpf(1.0f, e - 11); /* 11 bits of significand */
    return copysignf(rintf(a / q) * q, v);
}

/* aa0_rows_ps: R' of the x box at c16x on row y, through ROWS */
static void rowsTexel(int c16x, int y, int sx, int wx, uint32_t out[4])
{
    const int ox = wx / 2;
    const int lox = boxLo(c16x, sx), hix = lox + sx;
    int fx = lox >> 5;
    fx = fx < 0 ? 0 : fx > IW - wx ? IW - wx : fx;
    uint32_t row[4] = {0, 0, 0, 0};
    for (int k = 0; k < wx; k++) {
        const int dx = k - ox;
        CHECK(dx >= -8 && dx <= 7, "offset %d outside -8 .. 7", dx);
        const uint32_t w = (uint32_t)clampW(lox, hix, fx + k, IW);
        for (int ch = 0; ch < 4; ch++) {
            row[ch] += s_img[y][fx + ox + dx][ch] * w;
        }
    }
    for (int ch = 0; ch < 4; ch++) {
        const uint32_t r = (row[ch] * 16u + (uint32_t)sx / 2u) / (uint32_t)sx;
        const float st = viaHalf((float)r - (float)RD_AA0_ROWS_BIAS);
        CHECK(st == (float)r - (float)RD_AA0_ROWS_BIAS, "R' %u not held by a half float", r);
        out[ch] = (uint32_t)(st + (float)RD_AA0_ROWS_BIAS);
    }
}

/* aa0_col_ps's box: the y box at c16y over the rows of column c16x */
static void twoSteps(int c16x, int c16y, int sx, int sy, int wx, int wy, uint32_t out[4])
{
    const int oy = wy / 2;
    const int loy = boxLo(c16y, sy), hiy = loy + sy;
    int fy = loy >> 5;
    fy = fy < 0 ? 0 : fy > IH - wy ? IH - wy : fy;
    uint32_t sum[4] = {0, 0, 0, 0};
    for (int j = 0; j < wy; j++) {
        const int dy = j - oy;
        CHECK(dy >= -8 && dy <= 7, "offset %d outside -8 .. 7", dy);
        uint32_t r[4];
        rowsTexel(c16x, fy + oy + dy, sx, wx, r);
        const uint32_t w = (uint32_t)clampW(loy, hiy, fy + j, IH);
        for (int ch = 0; ch < 4; ch++) {
            sum[ch] += r[ch] * w;
        }
    }
    for (int ch = 0; ch < 4; ch++) {
        out[ch] = (sum[ch] + 8u * (uint32_t)sy) / (16u * (uint32_t)sy);
    }
}

static void testWindows(void)
{
    int taken = 0;
    for (uint32_t sx = 65; sx <= 400; sx++) {
        for (uint32_t sy = 65; sy <= 400; sy += 7) {
            int wx = 0, wy = 0;
            if (!rd__aa0_rows_windows(sx << 12 | sy, &wx, &wy)) {
                CHECK(sx > 385 || sy > 385, "steps %ux%u refused", sx, sy);
                continue;
            }
            taken++;
            for (int c16 = 0; c16 < 32 * 16; c16++) {
                CHECK(boxCount(c16, (int)sx) <= wx && boxCount(c16, (int)sy) <= wy,
                      "steps %ux%u c16 %d: the box past the window %dx%d", sx, sy, c16, wx, wy);
            }
        }
    }
    CHECK(taken > 0, "no steps taken");
    int wx = 0, wy = 0;
    CHECK(rd__aa0_rows_windows(240u << 12 | 206u, &wx, &wy) && wx == 9 && wy == 8,
          "play's windows %dx%d", wx, wy);
    CHECK(rd__aa0_rows_windows(380u << 12 | 180u, &wx, &wy) && wx == 13 && wy == 8,
          "title's windows %dx%d", wx, wy);
    CHECK(rd__aa0_rows_windows(224u << 12 | 308u, &wx, &wy) && wx == 9 && wy == 13,
          "tall's windows %dx%d", wx, wy);
    CHECK(!rd__aa0_rows_windows(64u << 12 | 206u, &wx, &wy), "64 32nds taken (not the box)");
}

static void runSteps(int sx, int sy, int print)
{
    int wx = 0, wy = 0;
    if (!rd__aa0_rows_windows((uint32_t)sx << 12 | (uint32_t)sy, &wx, &wy)) {
        CHECK(0, "steps %dx%d no window", sx, sy);
        return;
    }
    uint32_t texels = 0, same = 0;
    for (int c16y = -40; c16y < 16 * IH + 40; c16y += 7) {
        for (int c16x = -40; c16x < 16 * IW + 40; c16x += 11) {
            uint32_t box[4], got[4];
            texels++;
            twoSteps(c16x, c16y, sx, sy, wx, wy, got);
            a1x_resample(fetch, NULL, c16x, c16y, (uint32_t)sx, (uint32_t)sy, 1, box);
            if (memcmp(box, got, sizeof(box)) == 0) {
                same++;
            } else if (texels - same == 1) {
                CHECK(0, "steps %dx%d, c16 %d, %d: %u %u %u %u for the box's %u %u %u %u", sx, sy,
                      c16x, c16y, got[0], got[1], got[2], got[3], box[0], box[1], box[2], box[3]);
            }
        }
    }
    CHECK(same == texels, "steps %dx%d: %u of %u texels apart from the box", sx, sy, texels - same,
          texels);
    if (print) {
        printf("steps %d x %d (windows %d x %d): %u texels the box's bytes\n", sx, sy, wx, wy,
               texels);
    }
}

static void testFit(void)
{
    /* the Pixel 4 XL's play: postAaDownsample's sprite from -0.25 to 407.75
       GS pixels, U 0.25 .. 816.25, SCENE 3042 at 3.75 less 9 texels */
    RdAa0RowsMap m;
    memset(&m, 0, sizeof(m));
    m.xl = -0.25;
    m.xr = 407.75;
    m.ul = 0.25;
    m.ur = 816.25;
    m.texz = 3.75f / 3042.0f;
    m.scalez = 9.0f / 3042.0f;
    m.srcW = 3042;
    m.dstW = 408;
    RdAa0RowsFit f;
    CHECK(rd__aa0_rows_fit(&m, &f) == RD_A0R_WHY_NONE, "the phone's play refused (at %d)", f.at);
    CHECK(f.margin > 0.49, "the phone's margin %.4f", f.margin);
    for (int32_t c = 0; c < 408; c++) {
        CHECK(rd__aa0_rows_c16(f.a, f.b, c) == 120 * c - 99, "column %d: c16 %d", c,
              rd__aa0_rows_c16(f.a, f.b, c));
    }
    printf("fit at the phone's play: A %d, B %d, margin %.4f\n", f.a, f.b, f.margin);
    /* a column's point a hundredth of a 16th from an edge: refused */
    RdAa0RowsMap n = m;
    n.scalez = m.scalez - (float)((0.5 - 0.01) / (16.0 * 3042.0));
    CHECK(rd__aa0_rows_fit(&n, &f) == RD_A0R_WHY_MAP, "a point near an edge taken");
    /* the product past int32: refused */
    n = m;
    n.dstW = 200000;
    n.xr = 199999.75;
    n.ur = 0.25 + 2.0 * 200000.0;
    CHECK(rd__aa0_rows_fit(&n, &f) == RD_A0R_WHY_MAP, "a wrapping product taken");
    /* an empty sprite */
    n = m;
    n.xr = n.xl;
    CHECK(rd__aa0_rows_fit(&n, &f) == RD_A0R_WHY_MAP, "an empty sprite taken");
    CHECK(rd__aa0_rows_c16(-1, 0, 0) == -1 && rd__aa0_rows_c16(-16385, 0, 0) == -2 &&
              rd__aa0_rows_c16(16384, 0, 0) == 1 && rd__aa0_rows_c16(0, 16384, 3) == 3,
          "the shift's floor");
}

static void testShaderWords(void)
{
#ifdef ICO_TEST_ROWS_HLSL
    FILE *f = fopen(ICO_TEST_ROWS_HLSL, "rb");
    CHECK(f != NULL, "%s not read", ICO_TEST_ROWS_HLSL);
    if (!f) {
        return;
    }
    static char buf[1 << 16];
    const size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = '\0';
    static const char *const kWant[] = {
        "#if ICO_AA0_ROWS_WX == 9\n",     "#elif ICO_AA0_ROWS_WX == 13\n",
        "#if ICO_AA0_COL_WY == 8\n",      "#elif ICO_AA0_COL_WY == 13\n",
        "#define AA0_ROWS_BIAS 2040.0\n", ">> 14;\n"};
    for (size_t i = 0; i < sizeof(kWant) / sizeof(kWant[0]); i++) {
        CHECK(strstr(buf, kWant[i]) != NULL, "aa0_rows.hlsl has no \"%s\"", kWant[i]);
    }
#endif
}

int main(void)
{
    testWindows();
    testFit();
    uint32_t seed = 0x2545F491u;
    for (int round = 0; round < 2; round++) {
        for (int y = 0; y < IH; y++) {
            for (int x = 0; x < IW; x++) {
                for (int ch = 0; ch < 4; ch++) {
                    seed = seed * 1664525u + 1013904223u;
                    s_img[y][x][ch] =
                        round == 1 ? (uint8_t)((x + y + ch) % 2 ? 255 : 0) : (uint8_t)(seed >> 24);
                }
            }
        }
        runSteps(240, 206, round == 0);
        runSteps(380, 180, round == 0);
        runSteps(224, 308, round == 0);
        for (int k = 0; k < 6; k++) {
            seed = seed * 1664525u + 1013904223u;
            const int sx = 65 + (int)((seed >> 8) % 321u);
            seed = seed * 1664525u + 1013904223u;
            const int sy = 65 + (int)((seed >> 8) % 321u);
            runSteps(sx, sy, round == 0);
        }
    }
    testShaderWords();
    if (s_fails) {
        printf("rd_aa0_rows_test: %d failures\n", s_fails);
        return 1;
    }
    printf("rd_aa0_rows_test: ok\n");
    return 0;
}
