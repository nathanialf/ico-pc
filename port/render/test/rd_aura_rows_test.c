/* rd_aura_rows_test: the aura's rows at fixed taps on the CPU
 * (port/render/rd_aura_rows.h; aura_rows.hlsl's fx_aura_rows_fixed_ps and
 * fx_sprite.hlsl's fx_aura_rows_ps written out in C):
 *   - the window (rd__aura_rows_window) holds the box: at every step it
 *     takes and every sample point, the box's count of taps is at most the
 *     window's, and its edges (64, 65, 481, 482, 737, 738 32nds);
 *   - every R' the reference's (fx_kernel_row: the box's taps i at
 *     fx_axis_x(first + i) under CLAMP with a crop and a TEX0 size, each
 *     weighted by gs_box_w) at random steps, sample points before, inside
 *     and past the texture, textures from the window's width to the phone's
 *     3042 with and without the crop, on random bytes and single-texel
 *     stripes;
 *   - the gate (rd__aura_rows_why) on the phone's DrawCB (step 480: the 16
 *     window), the PowerVR phone's (590: 24), and its refusals: REPEAT, a
 *     TEX0 size short of the texture and its crop, an RGB24 source, a texture
 *     narrower than the window, a step no window holds, not the box;
 *   - aura_rows.hlsl holds the tap lists of both windows. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_aura_rows.h"
#include "shader_consts.h"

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

#define MAXW 3100

static uint8_t s_row[MAXW][4];

static uint32_t s_rng = 0x2545F491u;

static uint32_t rnd(void)
{
    s_rng ^= s_rng << 13;
    s_rng ^= s_rng >> 17;
    s_rng ^= s_rng << 5;
    return s_rng;
}

/* the shaders' arithmetic shift right by 5 (a floor) */
static int shr5(int v)
{
    return v >= 0 ? v >> 5 : -((-v + 31) >> 5);
}

static int imin(int a, int b)
{
    return a < b ? a : b;
}

static int imax(int a, int b)
{
    return a > b ? a : b;
}

/* common.hlsli gs_box_w, gs_rs_box_lo */
static int boxW(int lo, int hi, int i)
{
    return imax(0, imin(hi, 32 * i + 32) - imax(lo, 32 * i));
}

static int boxLo(int c16, int s)
{
    return 2 * c16 - (imin(s, 1024) >> 1);
}

/* fx_sprite.hlsl fx_axis under CLAMP: c in the crop's texels, k the crop's
   whole texels, lsz the TEX0 size, asz the texture's width */
static int axisClamp(int c, int lsz, int asz, int k)
{
    c += k;
    c = c < 0 ? 0 : c > lsz - 1 ? lsz - 1 : c;
    c -= k;
    return c < 0 ? 0 : c > asz - 1 ? asz - 1 : c;
}

/* fx_kernel_row's R' (channel ch) for the box of s 32nds at c16 */
static uint32_t refRow(int c16, int s, int lsz, int asz, int k, int ch)
{
    const int lo = boxLo(c16, s), st = imin(s, 1024);
    const int first = shr5(lo), count = shr5(lo + st - 1) - first + 1;
    const int nx = imin(count, 33);
    uint32_t row = 0;
    for (int i = 0; i < nx; i++) {
        row += (uint32_t)s_row[axisClamp(first + i, lsz, asz, k)][ch] *
               (uint32_t)boxW(lo, lo + st, first + i);
    }
    return (row * 16u + (uint32_t)st / 2u) / (uint32_t)st;
}

/* aura_rows.hlsl afr_clamp_w */
static uint32_t clampW(int lo, int hi, int t, int n)
{
    const int a = t <= 0 ? -1073741824 : 32 * t;
    const int b = t >= n - 1 ? 1073741824 : 32 * t + 32;
    const int w = imin(hi, b) - imax(lo, a);
    return w > 0 ? (uint32_t)w : 0u;
}

/* fx_aura_rows_fixed_ps's R' (channel ch) with the window wx */
static uint32_t fixedRow(int c16, int s, int n, int wx, int ch)
{
    const int lo = boxLo(c16, s), hi = lo + s;
    int firstx = shr5(lo);
    firstx = firstx < 0 ? 0 : firstx > n - wx ? n - wx : firstx;
    uint32_t row = 0;
    for (int k = 0; k < wx; k++) {
        row += (uint32_t)s_row[firstx + k][ch] * clampW(lo, hi, firstx + k, n);
    }
    return (row * 16u + (uint32_t)s / 2u) / (uint32_t)s;
}

static void testWindow(void)
{
    CHECK(rd__aura_rows_window(64) == 0, "64 is not the box");
    CHECK(rd__aura_rows_window(65) == 16, "65: 16");
    CHECK(rd__aura_rows_window(480) == 16, "the phone's 480: 16");
    CHECK(rd__aura_rows_window(481) == 16, "481: 16");
    CHECK(rd__aura_rows_window(482) == 24, "482: 24");
    CHECK(rd__aura_rows_window(590) == 24, "the PowerVR phone's 590: 24");
    CHECK(rd__aura_rows_window(737) == 24, "737: 24");
    CHECK(rd__aura_rows_window(738) == 0, "738: none");
    /* the count never past the window, at every sample point's phase */
    for (int s = 65; s <= 737; s++) {
        const int w = rd__aura_rows_window((uint32_t)s);
        for (int c16 = 0; c16 < 64; c16++) {
            const int lo = boxLo(c16, s);
            const int count = shr5(lo + s - 1) - shr5(lo) + 1;
            if (count > w) {
                CHECK(0, "step %d at c16 %d: %d taps, window %d", s, c16, count, w);
                return;
            }
        }
    }
}

static void fill(int n, int mode)
{
    for (int x = 0; x < n; x++) {
        for (int ch = 0; ch < 4; ch++) {
            s_row[x][ch] = mode == 0 ? (uint8_t)(rnd() >> 24)
                           : mode == 1
                               ? (uint8_t)((x % 7) == 3 ? 255 : 0)
                               : (uint8_t)(x == 0 || x == n - 1 ? 255 : (x * 37 + ch) & 255);
        }
    }
}

static void testRows(void)
{
    static const int widths[] = {16, 24, 25, 40, 64, 512, 2364, 3042};
    uint64_t compared = 0;
    for (size_t wi = 0; wi < sizeof(widths) / sizeof(widths[0]); wi++) {
        const int n = widths[wi];
        for (int mode = 0; mode < 3; mode++) {
            fill(n, mode);
            for (int trial = 0; trial < 400; trial++) {
                const int s = 65 + (int)(rnd() % (737 - 65 + 1));
                const int wx = rd__aura_rows_window((uint32_t)s);
                if (wx == 0 || n < wx) {
                    continue;
                }
                const int k = (rnd() & 1u) ? 9 : 0;
                const int lsz = n + k + (int)(rnd() % 900u);
                /* sample points from a box before the texture to one past it */
                const int span = 16 * n + 2 * s;
                const int c16 = -s + (int)(rnd() % (uint32_t)span);
                for (int ch = 0; ch < 4; ch++) {
                    const uint32_t want = refRow(c16, s, lsz, n, k, ch);
                    const uint32_t got = fixedRow(c16, s, n, wx, ch);
                    if (want != got) {
                        CHECK(0, "width %d mode %d step %d c16 %d crop %d lsz %d ch %d: %u for %u",
                              n, mode, s, c16, k, lsz, ch, got, want);
                        return;
                    }
                    CHECK(want <= 4080u, "R' %u above 4080", want);
                }
                compared++;
            }
        }
    }
    /* the phone's play: every ROWBOX column's sample point at the step 480 */
    fill(3042, 0);
    for (int c = 0; c < 204; c++) {
        /* fx_sprite_su: U = 8 + trunc(16 c 13048 / 3264) (the sprite's U
           from 8 to 13056 over 204 columns), su = round(U 3.75) - 144 */
        const int u = 8 + (16 * c * 13048) / 3264;
        const int c16 = (int)floor((double)u * 3.75 + 0.5) - 144;
        for (int ch = 0; ch < 4; ch++) {
            CHECK(refRow(c16, 480, 3840, 3042, 9, ch) == fixedRow(c16, 480, 3042, 16, ch),
                  "the phone's column %d channel %d", c, ch);
        }
        compared++;
    }
    CHECK(compared > 1000, "only %llu rows compared", (unsigned long long)compared);
    printf("rows: %llu compared\n", (unsigned long long)compared);
}

/* the rows pass's DrawCB as rd_replay.c doBlurSpriteDraw fills it for
   copyCurrentFBToFeedBackArea: GS gw at the scale, a crop of k texels */
static void phoneCb(IcoDrawCB *cb, uint32_t gw, float scale, uint32_t crop, uint32_t tex0)
{
    memset(cb, 0, sizeof(*cb));
    const uint32_t sw = (uint32_t)lrintf((float)gw * scale) - 2u * crop;
    cb->mode[0] = (uint32_t)RD_FXF_TEXTURED | (uint32_t)RD_FXF_TCC | (uint32_t)RD_FXF_LINEAR |
                  (uint32_t)RD_FXF_CLAMP_S | (uint32_t)RD_FXF_CLAMP_T | (uint32_t)RD_FXF_ABOVE1X;
    cb->mode[1] = (uint32_t)ICO_TEXFMT_RGBA32 << 8;
    cb->tex[0] = (float)tex0;
    cb->tex[2] = (float)sw;
    cb->scale[0] = scale;
    cb->scale[2] = crop ? (float)crop / (float)sw : 0.0f;
    const double kx = (double)(16 * gw - 8) / (double)(16 * (gw / 4u)) * (double)scale * 32.0;
    cb->scale[3] = (float)((uint32_t)floor(kx + 0.5) * 4096u + 411u);
    cb->aux1[2] = (uint32_t)lrintf((float)tex0 * scale);
}

static void testGate(void)
{
    IcoDrawCB cb;
    int wx = 0;
    phoneCb(&cb, 816, 3.75f, 9, 1024);
    CHECK((uint32_t)cb.scale[3] >> 12 == 480u, "the phone's step %u", (uint32_t)cb.scale[3] >> 12);
    CHECK(rd__aura_rows_why(&cb, &wx) == RD_AFR_WHY_NONE && wx == 16, "the phone's: taken, 16");
    phoneCb(&cb, 512, 4.617f, 0, 512);
    CHECK(rd__aura_rows_why(&cb, &wx) == RD_AFR_WHY_NONE && wx == 24, "the PowerVR's: taken, 24");

    phoneCb(&cb, 816, 3.75f, 9, 1024);
    cb.mode[0] &= ~(uint32_t)RD_FXF_CLAMP_S;
    CHECK(rd__aura_rows_why(&cb, NULL) == RD_AFR_WHY_CLAMP, "REPEAT on x refused");
    phoneCb(&cb, 816, 3.75f, 9, 1024);
    cb.aux1[2] = 3042u + 9u; /* short of W + ceil(crop) + 1 */
    CHECK(rd__aura_rows_why(&cb, NULL) == RD_AFR_WHY_CLAMP, "a TEX0 size short refused");
    phoneCb(&cb, 816, 3.75f, 9, 1024);
    cb.scale[2] = -0.01f;
    CHECK(rd__aura_rows_why(&cb, NULL) == RD_AFR_WHY_CLAMP, "a negative crop refused");
    phoneCb(&cb, 816, 3.75f, 9, 1024);
    cb.mode[1] = (uint32_t)ICO_TEXFMT_RGB24 << 8;
    CHECK(rd__aura_rows_why(&cb, NULL) == RD_AFR_WHY_TEXA, "an RGB24 source refused");
    phoneCb(&cb, 816, 3.75f, 9, 1024);
    cb.tex[2] = 15.0f;
    CHECK(rd__aura_rows_why(&cb, NULL) == RD_AFR_WHY_WIDTH, "a texture of 15 refused");
    phoneCb(&cb, 816, 3.75f, 9, 1024);
    cb.scale[3] = (float)(738u * 4096u + 411u);
    CHECK(rd__aura_rows_why(&cb, NULL) == RD_AFR_WHY_STEPS, "738 refused");
    cb.scale[3] = (float)(64u * 4096u + 411u);
    CHECK(rd__aura_rows_why(&cb, NULL) == RD_AFR_WHY_STEPS, "64 (not the box) refused");
    CHECK(rd__aura_rows_why(NULL, NULL) == RD_AFR_WHY_STEPS, "no DrawCB refused");
    for (int i = 0; i < RD_AFR_WHY_COUNT; i++) {
        CHECK(strcmp(rd__aura_rows_why_text(i), "?") != 0, "reason %d named", i);
    }
}

static void testShader(void)
{
#ifdef ICO_TEST_AURA_ROWS_HLSL
    FILE *f = fopen(ICO_TEST_AURA_ROWS_HLSL, "rb");
    CHECK(f != NULL, "%s not found", ICO_TEST_AURA_ROWS_HLSL);
    if (!f) {
        return;
    }
    static char text[16384];
    const size_t n = fread(text, 1, sizeof(text) - 1, f);
    fclose(f);
    text[n] = '\0';
    CHECK(strstr(text, "AFR_TAP(B, -8, K0 + 0)") != NULL, "the window's first tap at -8");
    CHECK(strstr(text, "AFR_TAP(B, 7, K0 + 15)") != NULL, "the window's 16th tap at 7");
    CHECK(strstr(text, "AFR_TAPS16(base, 0) AFR_TAPS8(base2, 16)") != NULL, "24: two bases");
    CHECK(strstr(text, "int2(firstx + 24, int(pos.y))") != NULL, "the second base 16 on");
    CHECK(strstr(text, "int2(firstx + 8, int(pos.y))") != NULL, "the first base 8 on");
    CHECK(strstr(text, "clamp(lox >> 5, 0, n - ICO_AURA_ROWS_WX)") != NULL, "the window placed");
#endif
}

int main(void)
{
    testWindow();
    testRows();
    testGate();
    testShader();
    if (s_fails) {
        printf("rd_aura_rows_test: %d failures\n", s_fails);
        return 1;
    }
    printf("rd_aura_rows_test: ok\n");
    return 0;
}
