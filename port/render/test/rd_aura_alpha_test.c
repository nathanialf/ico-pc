/* rd_aura_alpha_test: the aura's AURA_WORK into WORK0 at fixed taps on the
 * CPU (port/render/rd_aura_alpha.h; aura_alpha.hlsl's fx_aura_alpha_ps and
 * fx_sprite.hlsl's fx_frame_ps on that sprite written out in C):
 *   - the window holds the box: rd__aura_alpha_taps at every step the gate
 *     takes and every phase is at most 9 across, 14 down, and its edges
 *     (64, 65, 257, 258, 417, 418 32nds);
 *   - every output alpha the reference's (fx_sprite_texel's two loops over
 *     the box's taps at fx_axis_x and fx_axis_y under CLAMP with a crop and
 *     TEX0 sizes, each row's rounding, then MODULATE with TCC and FBA) at
 *     random steps, sample points before, inside and past the texture,
 *     textures from the window's size to the phone's 3042 x 1440, on random
 *     bytes, sparse stripes and bright edges; the phone's sprite texel by
 *     texel at its geometry (steps 240 x 411, the crop of 9);
 *   - the gate (rd__aura_alpha_why) on the phone's DrawCB and key, and its
 *     refusals: another key, a flag the entry holds otherwise, REPEAT,
 *     RGBAQ's RGB not 0, DECAL, no TCC, an RGB24 source, an alpha test, a
 *     step past either window, not the box, a TEX0 size short of the
 *     texture and its crop, a texture smaller than the window;
 *   - rd__aura_alpha_seen: a premultiplied add above 1x alone;
 *   - aura_alpha.hlsl holds the window's tap lists and its placement. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_aura_alpha.h"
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

#define MAXW 3042
#define MAXH 206

static uint8_t s_a[MAXH][MAXW]; /* the source's alpha */

static uint32_t s_rng = 0x6C8E9CF5u;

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
   whole texels, lsz the TEX0 size, asz the texture's size */
static int axisClamp(int c, int lsz, int asz, int k)
{
    c += k;
    c = c < 0 ? 0 : c > lsz - 1 ? lsz - 1 : c;
    c -= k;
    return c < 0 ? 0 : c > asz - 1 ? asz - 1 : c;
}

typedef struct Geo {
    int w, h;       /* the texture */
    int k;          /* the crop's whole texels (x) */
    int lszx, lszy; /* the TEX0 sizes at the scale (DrawCB.aux1.zw) */
} Geo;

/* fx_frame_ps on the sprite: fx_sprite_texel's FXF_ABOVE1X branch on the
   alpha, fx_tfx MODULATE with TCC, fx_sprite_out's FBA */
static uint32_t refAlpha(const Geo *g, int c16x, int c16y, int sx, int sy, uint32_t a, int fba)
{
    const int lox = boxLo(c16x, sx), loy = boxLo(c16y, sy);
    const int stx = imin(sx, 1024), sty = imin(sy, 1024);
    const int fx = shr5(lox), fy = shr5(loy);
    const int nx = imin(shr5(lox + stx - 1) - fx + 1, 33);
    const int ny = imin(shr5(loy + sty - 1) - fy + 1, 33);
    uint32_t sum = 0;
    for (int j = 0; j < ny; j++) {
        const int y = axisClamp(fy + j, g->lszy, g->h, 0);
        uint32_t row = 0;
        for (int i = 0; i < nx; i++) {
            row += (uint32_t)s_a[y][axisClamp(fx + i, g->lszx, g->w, g->k)] *
                   (uint32_t)boxW(lox, lox + stx, fx + i);
        }
        sum += ((row * 16u + (uint32_t)stx / 2u) / (uint32_t)stx) *
               (uint32_t)boxW(loy, loy + sty, fy + j);
    }
    const uint32_t t = (sum + 8u * (uint32_t)sty) / (16u * (uint32_t)sty);
    const uint32_t m = (t * a) >> 7;
    return (m < 255u ? m : 255u) | (fba ? 0x80u : 0u);
}

/* aura_alpha.hlsl aal_clamp_w */
static uint32_t clampW(int lo, int hi, int t, int n)
{
    const int a = t <= 0 ? -1073741824 : 32 * t;
    const int b = t >= n - 1 ? 1073741824 : 32 * t + 32;
    const int w = imin(hi, b) - imax(lo, a);
    return w > 0 ? (uint32_t)w : 0u;
}

/* fx_aura_alpha_ps */
static uint32_t fixAlpha(const Geo *g, int c16x, int c16y, int sx, int sy, uint32_t a, int fba)
{
    const int lox = boxLo(c16x, sx), loy = boxLo(c16y, sy);
    const int hix = lox + sx, hiy = loy + sy;
    int fx0 = shr5(lox), fy0 = shr5(loy);
    fx0 = fx0 < 0 ? 0 : fx0 > g->w - RD_AURA_ALPHA_NX ? g->w - RD_AURA_ALPHA_NX : fx0;
    fy0 = fy0 < 0 ? 0 : fy0 > g->h - RD_AURA_ALPHA_NY ? g->h - RD_AURA_ALPHA_NY : fy0;
    uint32_t sum = 0;
    for (int j = 0; j < RD_AURA_ALPHA_NY; j++) {
        uint32_t row = 0;
        for (int i = 0; i < RD_AURA_ALPHA_NX; i++) {
            row += (uint32_t)s_a[fy0 + j][fx0 + i] * clampW(lox, hix, fx0 + i, g->w);
        }
        sum += ((row * 16u + (uint32_t)sx / 2u) / (uint32_t)sx) * clampW(loy, hiy, fy0 + j, g->h);
    }
    const uint32_t t = (sum + 8u * (uint32_t)sy) / (16u * (uint32_t)sy);
    const uint32_t m = (t * a) >> 7;
    return (m < 255u ? m : 255u) | (fba ? 0x80u : 0u);
}

static void testTaps(void)
{
    CHECK(rd__aura_alpha_taps(64) == 0, "64 is not the box");
    CHECK(rd__aura_alpha_taps(65) == 3, "65: 3 taps"); /* lo & 31 = 31: (31 + 64) >> 5 = 2, + 1 */
    CHECK(rd__aura_alpha_taps(240) == 9, "the phone's 240: 9 taps");
    CHECK(rd__aura_alpha_taps(257) == 9, "257: 9 taps");
    CHECK(rd__aura_alpha_taps(258) == 10, "258: 10 taps");
    CHECK(rd__aura_alpha_taps(411) == 14, "the phone's 411: 14 taps");
    CHECK(rd__aura_alpha_taps(417) == 14, "417: 14 taps");
    CHECK(rd__aura_alpha_taps(418) == 15, "418: 15 taps");
    /* the count never past the taps, at every phase */
    for (int s = 65; s <= 1024; s++) {
        const int n = rd__aura_alpha_taps((uint32_t)s);
        for (int c16 = 0; c16 < 64; c16++) {
            const int lo = boxLo(c16, s);
            if (shr5(lo + s - 1) - shr5(lo) + 1 > n) {
                CHECK(0, "step %d at c16 %d: past %d taps", s, c16, n);
                return;
            }
        }
    }
}

static void fill(const Geo *g, int mode)
{
    for (int y = 0; y < g->h; y++) {
        for (int x = 0; x < g->w; x++) {
            s_a[y][x] = mode == 0   ? (uint8_t)(rnd() >> 24)
                        : mode == 1 ? (uint8_t)(((x * 7 + y * 3) % 11) == 0 ? 255 : 0)
                                    : (uint8_t)(x == 0 || y == 0 || x == g->w - 1 || y == g->h - 1
                                                    ? 255
                                                    : (x * 37 + y) & 255);
        }
    }
}

static void testAlpha(void)
{
    static const int widths[] = {9, 10, 16, 40, 192, 256, 3042};
    static const int heights[] = {14, 15, 20, 64, 112, 206};
    static const uint32_t alphas[] = {128, 200, 77, 255, 1};
    uint64_t compared = 0;
    for (size_t wi = 0; wi < sizeof(widths) / sizeof(widths[0]); wi++) {
        for (size_t hi = 0; hi < sizeof(heights) / sizeof(heights[0]); hi++) {
            for (int mode = 0; mode < 3; mode++) {
                Geo g = {widths[wi], heights[hi], 0, 0, 0};
                fill(&g, mode);
                for (int trial = 0; trial < 60; trial++) {
                    const int sx = 65 + (int)(rnd() % (257u - 65u + 1u));
                    const int sy = 65 + (int)(rnd() % (417u - 65u + 1u));
                    g.k = (rnd() & 1u) ? 9 : 0;
                    /* the gate: aux1.z >= W + ceil(crop) + 1, aux1.w >= H */
                    g.lszx = g.w + g.k + 1 + (int)(rnd() % 900u);
                    g.lszy = g.h + (int)(rnd() % 300u);
                    const int c16x = -sx + (int)(rnd() % (uint32_t)(16 * g.w + 2 * sx));
                    const int c16y = -sy + (int)(rnd() % (uint32_t)(16 * g.h + 2 * sy));
                    const uint32_t a = alphas[rnd() % 5u];
                    const int fba = (rnd() % 4u) == 0u;
                    const uint32_t want = refAlpha(&g, c16x, c16y, sx, sy, a, fba);
                    const uint32_t got = fixAlpha(&g, c16x, c16y, sx, sy, a, fba);
                    if (want != got) {
                        CHECK(0, "%dx%d mode %d steps %d x %d c16 %d %d crop %d: %u for %u", g.w,
                              g.h, mode, sx, sy, c16x, c16y, g.k, got, want);
                        return;
                    }
                    compared++;
                }
            }
        }
    }
    /* the phone's sprite (AURA_WORK 3042 x 1440 at 3.75 x 3.214, the crop of
       9, into WORK0 408 x 112): su = round(U 3.75) - 144, U = 16 + trunc(16 c
       13056 / 6528); sv = round(V 3.214), V = 16 + trunc(16 r 7168 / 1792);
       the rows of AURA_WORK held here are those the first rows read */
    Geo g = {3042, MAXH, 9, 3840, 1646};
    fill(&g, 0);
    for (int r = 0; r < 12; r++) {
        const int v = 16 + (16 * r * 7168) / 1792;
        const int c16y = (int)floor((double)v * 3.214 + 0.5);
        for (int c = 0; c < 408; c++) {
            const int u = 16 + (16 * c * 13056) / 6528;
            const int c16x = (int)floor((double)u * 3.75 + 0.5) - 144;
            CHECK(refAlpha(&g, c16x, c16y, 240, 411, 128, 0) ==
                      fixAlpha(&g, c16x, c16y, 240, 411, 128, 0),
                  "the phone's texel %d, %d", c, r);
            compared++;
        }
    }
    CHECK(compared > 10000, "only %llu compared", (unsigned long long)compared);
    printf("alpha: %llu compared\n", (unsigned long long)compared);
}

/* the sprite's DrawCB as rd_fx_plan.c fxDraw fills it for the phone's
   reduceCopyAlphaChannelOfWork1ToWork0 (AURA_WORK GS 816 x 448 at 3.75 x
   3.214 with the crop of 9, into WORK0 408 x 112) */
static void phoneCb(IcoDrawCB *cb)
{
    memset(cb, 0, sizeof(*cb));
    cb->col[3] = 128u;
    cb->mode[0] = RD_AURA_ALPHA_FIXED | (uint32_t)RD_FXF_LINEAR; /* flags 0xA079 */
    cb->mode[1] = (uint32_t)ICO_TEXFMT_RGBA32 << 8;
    cb->tex[0] = 1024.0f;
    cb->tex[1] = 512.0f;
    cb->tex[2] = 3042.0f;
    cb->tex[3] = 1440.0f;
    cb->scale[0] = 3.75f;
    cb->scale[1] = 3.214f;
    cb->scale[2] = 9.0f / 3042.0f;
    cb->scale[3] = (float)(240u * 4096u + 411u);
    cb->aux1[2] = 3840u;
    cb->aux1[3] = 1646u;
}

static void testGate(void)
{
    RdPipeKeyInt key, other;
    memset(&key, 0, sizeof(key));
    key.fs = RD_FS_FX_FRAME;
    key.gs.blend = RD_BLEND_CS_AS_ADD_CD;
    key.gs.colorMask = 0xF;
    other = key;
    other.gs.blend = RD_BLEND_CD_SUB_CS_AS;
    IcoDrawCB cb;
    phoneCb(&cb);
    CHECK(cb.mode[0] == 0xA079u, "the phone's flags 0x%X", cb.mode[0]);
    CHECK(rd__aura_alpha_why(&cb, &key, &key) == RD_AAL_WHY_NONE, "the phone's sprite taken");
    CHECK(rd__aura_alpha_seen(&cb), "the phone's sprite seen");
    cb.mode[0] |= (uint32_t)RD_FXF_FBA;
    CHECK(rd__aura_alpha_why(&cb, &key, &key) == RD_AAL_WHY_NONE, "FBA taken");

    phoneCb(&cb);
    CHECK(rd__aura_alpha_why(&cb, &other, &key) == RD_AAL_WHY_KEY, "another key refused");
    RdPipeKeyInt paste = key;
    paste.fs = RD_FS_FX_PASTE;
    CHECK(rd__aura_alpha_why(&cb, &paste, &paste) == RD_AAL_WHY_KEY, "not fx_frame_ps refused");
    CHECK(rd__aura_alpha_why(NULL, &key, &key) == RD_AAL_WHY_KEY, "no DrawCB refused");
    static const uint32_t kOther[] = {RD_FXF_ABE,
                                      RD_FXF_PABE,
                                      RD_FXF_DATE,
                                      RD_FXF_DST,
                                      RD_FXF_ALPHA_ONLY,
                                      RD_FXF_FOLD,
                                      RD_FXF_GLOW_MASK,
                                      RD_FXF_AS_FACTOR,
                                      1u << RD_FXF_TFX_SHIFT,
                                      2u << RD_FXF_TFX_SHIFT};
    for (size_t i = 0; i < sizeof(kOther) / sizeof(kOther[0]); i++) {
        phoneCb(&cb);
        cb.mode[0] |= kOther[i];
        CHECK(rd__aura_alpha_why(&cb, &key, &key) == RD_AAL_WHY_FLAGS, "flag 0x%X refused",
              kOther[i]);
    }
    static const uint32_t kNeeded[] = {RD_FXF_TCC,        RD_FXF_CLAMP_S, RD_FXF_CLAMP_T,
                                       RD_FXF_OUT_PREMUL, RD_FXF_ABOVE1X, RD_FXF_TEXTURED};
    for (size_t i = 0; i < sizeof(kNeeded) / sizeof(kNeeded[0]); i++) {
        phoneCb(&cb);
        cb.mode[0] &= ~kNeeded[i];
        CHECK(rd__aura_alpha_why(&cb, &key, &key) == RD_AAL_WHY_FLAGS, "without 0x%X refused",
              kNeeded[i]);
    }
    phoneCb(&cb);
    cb.mode[0] &= ~(uint32_t)RD_FXF_ABOVE1X;
    CHECK(!rd__aura_alpha_seen(&cb), "at 1x not seen");
    phoneCb(&cb);
    cb.mode[0] &= ~(uint32_t)RD_FXF_OUT_PREMUL;
    CHECK(!rd__aura_alpha_seen(&cb), "not a premultiplied add: not seen");
    for (int ch = 0; ch < 3; ch++) {
        phoneCb(&cb);
        cb.col[ch] = 1u;
        CHECK(rd__aura_alpha_why(&cb, &key, &key) == RD_AAL_WHY_COLOUR, "RGBAQ %d not 0 refused",
              ch);
    }
    phoneCb(&cb);
    cb.mode[1] = (uint32_t)ICO_TEXFMT_RGB24 << 8;
    CHECK(rd__aura_alpha_why(&cb, &key, &key) == RD_AAL_WHY_TEXA, "an RGB24 source refused");
    phoneCb(&cb);
    cb.mode[2] = 1u << 8;
    CHECK(rd__aura_alpha_why(&cb, &key, &key) == RD_AAL_WHY_TEXA, "an alpha test refused");
    phoneCb(&cb);
    cb.scale[3] = (float)(258u * 4096u + 411u);
    CHECK(rd__aura_alpha_why(&cb, &key, &key) == RD_AAL_WHY_STEPS, "x 258 refused");
    cb.scale[3] = (float)(240u * 4096u + 418u);
    CHECK(rd__aura_alpha_why(&cb, &key, &key) == RD_AAL_WHY_STEPS, "y 418 refused");
    cb.scale[3] = (float)(64u * 4096u + 411u);
    CHECK(rd__aura_alpha_why(&cb, &key, &key) == RD_AAL_WHY_STEPS, "x 64 (not the box) refused");
    cb.scale[3] = (float)(240u * 4096u + 64u);
    CHECK(rd__aura_alpha_why(&cb, &key, &key) == RD_AAL_WHY_STEPS, "y 64 (not the box) refused");
    cb.scale[3] = (float)(257u * 4096u + 417u);
    CHECK(rd__aura_alpha_why(&cb, &key, &key) == RD_AAL_WHY_NONE, "257 x 417 taken");
    phoneCb(&cb);
    cb.aux1[2] = 3042u + 9u; /* short of W + ceil(crop) + 1 */
    CHECK(rd__aura_alpha_why(&cb, &key, &key) == RD_AAL_WHY_SIZE, "a TEX0 width short refused");
    phoneCb(&cb);
    cb.aux1[3] = 1439u;
    CHECK(rd__aura_alpha_why(&cb, &key, &key) == RD_AAL_WHY_SIZE, "a TEX0 height short refused");
    phoneCb(&cb);
    cb.scale[2] = -0.01f;
    CHECK(rd__aura_alpha_why(&cb, &key, &key) == RD_AAL_WHY_SIZE, "a negative crop refused");
    phoneCb(&cb);
    cb.tex[2] = 8.0f;
    CHECK(rd__aura_alpha_why(&cb, &key, &key) == RD_AAL_WHY_SIZE, "a texture of 8 refused");
    phoneCb(&cb);
    cb.tex[3] = 13.0f;
    cb.aux1[3] = 13u;
    CHECK(rd__aura_alpha_why(&cb, &key, &key) == RD_AAL_WHY_SIZE, "13 rows refused");
    for (int i = 0; i < RD_AAL_WHY_COUNT; i++) {
        CHECK(strcmp(rd__aura_alpha_why_text(i), "?") != 0, "reason %d named", i);
    }
    CHECK(rd__aura_alpha_fs_name(RD_FS_AURA_ALPHA) != NULL &&
              strcmp(rd__aura_alpha_fs_name(RD_FS_AURA_ALPHA), "fx_aura_alpha_ps") == 0,
          "the entry's name");
    CHECK(rd__aura_alpha_fs_name(RD_FS_FX_FRAME) == NULL, "fx_frame_ps not named here");
}

static void testShader(void)
{
#ifdef ICO_TEST_AURA_ALPHA_HLSL
    FILE *f = fopen(ICO_TEST_AURA_ALPHA_HLSL, "rb");
    CHECK(f != NULL, "%s not found", ICO_TEST_AURA_ALPHA_HLSL);
    if (!f) {
        return;
    }
    static char text[16384];
    const size_t n = fread(text, 1, sizeof(text) - 1, f);
    fclose(f);
    text[n] = '\0';
    CHECK(strstr(text, "#define AAL_NX 9") != NULL, "the window 9 across");
    CHECK(strstr(text, "#define AAL_NY 14") != NULL, "the window 14 down");
    CHECK(strstr(text, "AAL_TAP(-4, DY, 0) AAL_TAP(-3, DY, 1)") != NULL, "the row's first taps");
    CHECK(strstr(text, "AAL_TAP(4, DY, 8)") != NULL, "the row's ninth tap at 4");
    CHECK(strstr(text, "AAL_ROW(-7, 0) AAL_ROW(-6, 1)") != NULL, "the window's first rows");
    CHECK(strstr(text, "AAL_ROW(5, 12) AAL_ROW(6, 13)") != NULL, "the window's last rows");
    CHECK(strstr(text, "int2(fx0 + 4, fy0 + 7)") != NULL, "the base the window's (4, 7)th");
    CHECK(strstr(text, "clamp(lox >> 5, 0, nx - AAL_NX)") != NULL, "the window placed across");
    CHECK(strstr(text, "clamp(loy >> 5, 0, ny - AAL_NY)") != NULL, "the window placed down");
#endif
}

int main(void)
{
    testTaps();
    testAlpha();
    testGate();
    testShader();
    if (s_fails) {
        printf("rd_aura_alpha_test: %d failures\n", s_fails);
        return 1;
    }
    printf("rd_aura_alpha_test: ok\n");
    return 0;
}
