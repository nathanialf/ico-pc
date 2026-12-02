/* rd_mblur_forms_test.c: the motion blur's forms on the CPU
 * (port/render/rd_mblur_forms.h; fx_sprite.hlsl ICO_FX_MB_FORMS written
 * out in C):
 *   the gate: the motion blur's own DrawCB (rc31's flags 0x1099, TEXA word
 *     0x100, FIX 36, RGBAQ 128) takes both hardware forms; AEM, a 16-bit
 *     texel, nearest, untextured take none; RGBAQ above 128, FIX above 128,
 *     PABE over an RGBA32 alpha take TWO alone
 *   DIRECT: fx_axis (CLAMP and REPEAT, a Full pixel crop) is the identity
 *     on both taps wherever fx_mb_inside holds, over every c of a sweep
 *   TWO: the floor of the exact across lerp after 1/32 of a level is the
 *     GS's step a + (((b - a) fu) >> 4) for every a, b, fu, also with the
 *     filter off by up to 1/64 of a level either way
 *   ONE: floor(r - 0.375) (1/32 where a fraction is 0) within a level of
 *     gs_bilerp for every fraction pair over random and edge texels, the
 *     filter off by up to 1/4 of a level; the texture function and the
 *     LERP FIX blend the gate admits move by at most a level for a level
 *   the shader's MB_FORM_* words equal RD_MBF_* (fx_sprite.hlsl read)
 *   no device: no module, the pipe hook leaves the draw alone, no key, the
 *   loss rung, ICO_RD_MBLUR_*'s words */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_mblur_forms.h"
#include "shader_consts.h"

/* setenv for the tests: the mingw C runtime has _putenv_s instead (an
   empty value removes the variable there; NULL removes it on both). */
static void testSetEnv(const char *name, const char *value)
{
#ifdef _WIN32
    (void)_putenv_s(name, value ? value : "");
#else
    if (value) {
        (void)setenv(name, value, 1);
    } else {
        (void)unsetenv(name);
    }
#endif
}

static int failures;
#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                 \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

static IcoDrawCB mbCb(void)
{
    IcoDrawCB cb;
    memset(&cb, 0, sizeof(cb));
    cb.mode[0] = RD_FXF_TEXTURED | RD_FXF_TCC | RD_FXF_LINEAR | RD_FXF_ABE | RD_FXF_DST;
    cb.mode[1] = 1u << 8; /* PSMCT24 under TEXA 0 */
    cb.col[0] = cb.col[1] = cb.col[2] = cb.col[3] = 128u;
    cb.blend[0] = rd__alpha_register(RD_BLEND_LERP_FIX);
    cb.blend[1] = 36u;
    cb.blend[2] = 1u;
    return cb;
}

static void testGate(void)
{
    IcoDrawCB cb = mbCb();
    CHECK(cb.mode[0] == 0x1099u);
    CHECK(rd__mblur_forms_gate(&cb) == (RD_MBF_TWO | RD_MBF_ONE));
    cb.mode[1] = (uint32_t)RD_TEXA_7F_81_AEM | (1u << 8);
    CHECK(rd__mblur_forms_gate(&cb) == 0u);
    cb.mode[1] = (uint32_t)RD_TEXA_80_80_AEM | (1u << 8);
    CHECK(rd__mblur_forms_gate(&cb) == 0u);
    cb.mode[1] = 2u << 8; /* a 16-bit texel: its A bit per tap */
    CHECK(rd__mblur_forms_gate(&cb) == 0u);
    cb = mbCb();
    cb.mode[0] &= ~(uint32_t)RD_FXF_LINEAR;
    CHECK(rd__mblur_forms_gate(&cb) == 0u);
    cb = mbCb();
    cb.mode[0] &= ~(uint32_t)RD_FXF_TEXTURED;
    CHECK(rd__mblur_forms_gate(&cb) == 0u);
    cb = mbCb();
    cb.mode[1] = 0u; /* RGBA32 */
    CHECK(rd__mblur_forms_gate(&cb) == (RD_MBF_TWO | RD_MBF_ONE));
    cb.col[2] = 129u;
    CHECK(rd__mblur_forms_gate(&cb) == RD_MBF_TWO);
    cb = mbCb();
    cb.blend[1] = 129u;
    CHECK(rd__mblur_forms_gate(&cb) == RD_MBF_TWO);
    cb = mbCb();
    cb.blend[0] = rd__alpha_register(RD_BLEND_CS_FIX_ADD_CD);
    CHECK(rd__mblur_forms_gate(&cb) == RD_MBF_TWO);
    cb.mode[0] &= ~(uint32_t)RD_FXF_ABE; /* no blend: the texel as it is */
    CHECK(rd__mblur_forms_gate(&cb) == (RD_MBF_TWO | RD_MBF_ONE));
    cb = mbCb();
    cb.mode[1] = 0u;
    cb.mode[0] |= RD_FXF_PABE;
    CHECK(rd__mblur_forms_gate(&cb) == RD_MBF_TWO);
    cb.mode[1] = 1u << 8; /* the alpha TA0 on every tap: PABE decided as before */
    CHECK(rd__mblur_forms_gate(&cb) == (RD_MBF_TWO | RD_MBF_ONE));
    cb = mbCb();
    cb.mode[0] |= 1u << RD_FXF_TFX_SHIFT; /* DECAL: RGBAQ unread on RGB */
    cb.col[0] = 255u;
    CHECK(rd__mblur_forms_gate(&cb) == (RD_MBF_TWO | RD_MBF_ONE));
    printf("  the gate checked\n");
}

/* fx_sprite.hlsl fx_axis and gs_wrap_repeat */
static int wrapRepeat(int c, int n)
{
    if ((n & (n - 1)) == 0) {
        return c & (n - 1);
    }
    return ((c % n) + n) % n;
}

static int fxAxis(int c, int clampAxis, int lsz, int asz, int k)
{
    c += k;
    c = clampAxis ? (c < 0 ? 0 : c > lsz - 1 ? lsz - 1 : c) : wrapRepeat(c, lsz);
    c -= k;
    return c < 0 ? 0 : c > asz - 1 ? asz - 1 : c;
}

static int inside(int c, int lsz, int asz, int k)
{
    return c >= 0 && c + k >= 0 && c + 1 + k < lsz && c + 1 < asz;
}

static void testDirect(void)
{
    static const int kSz[][3] = {{3815, 3040, 0}, {3291, 1440, 0}, {1024, 816, 0},
                                 {512, 3040, 0},  {1907, 3040, 3}, {2048, 2366, 5}};
    uint64_t taken = 0;
    for (size_t s = 0; s < sizeof(kSz) / sizeof(kSz[0]); s++) {
        for (int cl = 0; cl < 2; cl++) {
            for (int c = -40; c < kSz[s][1] + 40; c++) {
                if (!inside(c, kSz[s][0], kSz[s][1], kSz[s][2])) {
                    continue;
                }
                taken++;
                CHECK(fxAxis(c, cl, kSz[s][0], kSz[s][1], kSz[s][2]) == c);
                CHECK(fxAxis(c + 1, cl, kSz[s][0], kSz[s][1], kSz[s][2]) == c + 1);
            }
        }
    }
    /* the motion blur's sizes: every column but the last inside */
    int out = 0;
    for (int c = 0; c < 3040; c++) {
        out += !inside(c, 3815, 3040, 0);
    }
    CHECK(out == 1);
    CHECK(taken > 10000u);
    printf("  the direct taps: %llu columns the identity\n", (unsigned long long)taken);
}

static int gsStep(int a, int b, int f)
{
    const int d = (b - a) * f;
    return a + (d >= 0 ? d >> 4 : -((-d + 15) >> 4)); /* an arithmetic shift: floor */
}

static void testTwo(void)
{
    static const double kOff[] = {0.0, 1.0 / 64.0, -1.0 / 64.0};
    for (int a = 0; a < 256; a++) {
        for (int b = 0; b < 256; b++) {
            for (int f = 0; f < 16; f++) {
                const double r = a + (double)(b - a) * f / 16.0;
                for (size_t o = 0; o < 3; o++) {
                    const int got = (int)floor(r + kOff[o] + 1.0 / 32.0);
                    if (got != gsStep(a, b, f)) {
                        CHECK(got == gsStep(a, b, f));
                        printf("    a %d b %d fu %d off %g\n", a, b, f, kOff[o]);
                        return;
                    }
                }
            }
        }
    }
    printf("  two taps: every across step the GS's\n");
}

static int gsBilerp(int a, int b, int c, int d, int fu, int fv)
{
    const int top = gsStep(a, b, fu), bot = gsStep(c, d, fu);
    return gsStep(top, bot, fv);
}

/* the GS's lerp FIX blend: ((Cs - Cd) F >> 7) + Cd */
static int lerpFix(int cs, int cd, int f)
{
    const int v = (cs - cd) * f;
    return (v >= 0 ? v >> 7 : -((-v + 127) >> 7)) + cd;
}

static void testOne(void)
{
    uint32_t seed = 12345u;
    int worst = 0;
    uint64_t apart = 0, n = 0;
    static const int kEdge[] = {0, 1, 127, 128, 254, 255};
    for (int round = 0; round < 400000; round++) {
        int t[4];
        for (int k = 0; k < 4; k++) {
            seed = seed * 1664525u + 1013904223u;
            t[k] = (seed >> 20) % 8u == 0u ? kEdge[(seed >> 8) % 6u] : (int)(seed >> 24);
        }
        seed = seed * 1664525u + 1013904223u;
        const int fu = (int)((seed >> 4) & 15u), fv = (int)((seed >> 12) & 15u);
        const double off = ((double)((seed >> 20) & 255u) / 255.0 - 0.5) * 0.5; /* +-1/4 */
        const double r = (t[0] * (16 - fu) * (16 - fv) + t[1] * fu * (16 - fv) +
                          t[2] * (16 - fu) * fv + t[3] * fu * fv) /
                         256.0;
        const double bias = fu == 0 || fv == 0 ? 1.0 / 32.0 : -0.375;
        const double offUsed = fu == 0 || fv == 0 ? off / 16.0 : off; /* 1/64 there */
        int q = (int)floor(r + offUsed + bias);
        q = q < 0 ? 0 : q;
        const int g = gsBilerp(t[0], t[1], t[2], t[3], fu, fv);
        const int d = abs(q - g);
        worst = d > worst ? d : worst;
        apart += d > 0;
        n++;
    }
    CHECK(worst <= (int)RD_MBF_ONE_GATE_LEVELS);
    CHECK(apart > 0u); /* not trivially exact */
    /* a level of the texel through MODULATE at RGBAQ 128 or less and the
       LERP FIX blend at 128 or less: a level at most */
    for (int col = 0; col <= 128; col += 16) {
        for (int f = 0; f <= 128; f += 4) {
            for (int t0 = 0; t0 < 255; t0++) {
                for (int cd = 0; cd < 256; cd += 51) {
                    const int c0 = (t0 * col) >> 7, c1 = ((t0 + 1) * col) >> 7;
                    CHECK(abs(lerpFix(c1, cd, f) - lerpFix(c0, cd, f)) <= 1);
                }
            }
        }
    }
    printf("  one tap: %llu of %llu texels a level apart, the largest by %d\n",
           (unsigned long long)apart, (unsigned long long)n, worst);
}

static void testShaderWords(void)
{
#ifdef ICO_TEST_FX_SPRITE_HLSL
    FILE *f = fopen(ICO_TEST_FX_SPRITE_HLSL, "rb");
    CHECK(f != NULL);
    if (!f) {
        return;
    }
    static char buf[1 << 18];
    const size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = '\0';
    char want[64];

    static const struct {
        const char *name;
        uint32_t v;
    } kWord[] = {{"MB_FORM_DIRECT", RD_MBF_DIRECT},
                 {"MB_FORM_TWO", RD_MBF_TWO},
                 {"MB_FORM_ONE", RD_MBF_ONE},
                 {"MB_FORM_NO_DST", RD_MBF_NO_DST},
                 {"MB_FORM_NO_TEX", RD_MBF_NO_TEX}};

    for (size_t i = 0; i < sizeof(kWord) / sizeof(kWord[0]); i++) {
        snprintf(want, sizeof(want), "#define %s %uu\n", kWord[i].name, kWord[i].v);
        CHECK(strstr(buf, want) != NULL);
    }
    printf("  the shader's form words checked\n");
#endif
}

static void testNoDevice(void)
{
    rd__mblur_forms_init(); /* no device: no module */
    RdPipeKeyInt set[4];
    CHECK(rd__mblur_forms_keys(set, 4, 0) == 0);
    CHECK(!rd__mblur_forms_ready());
    CHECK(!rd__mblur_forms_on(RD_MBF_DIRECT) && !rd__mblur_forms_on(RD_MBF_TWO));
    IcoDrawCB cb = mbCb();
    RdPipeKeyInt k = rd__mblur_forms_key();
    CHECK(k.fs == RD_FS_FX_MBLUR_FORMS);
    k.fs = RD_FS_FX_MBLUR;
    const RdPipeKeyInt *use = &k;
    RdPipeKeyInt forms;
    const RhiPipeline p = {7};
    CHECK(rd__mblur_forms_pipe(&cb, RD_POST_MOTION_BLUR, p, &forms, &use).id == 7 && use == &k &&
          cb.aux0[0] == 0u);
    uint64_t d = 9, s = 9, t2 = 9, t1 = 9;
    rd__mblur_forms_counts(&d, &s, &t2, &t1);
    CHECK(d == 0 && s == 0); /* no module: not counted */
    CHECK(rd__mblur_forms_test_state(RD_MBF_DIRECT, NULL) == 0);
    CHECK(rd__mblur_forms_selftest()); /* not asked: nothing to check */
    testSetEnv("ICO_LOSS_ROW", "1");
    rd__mblur_forms_init();
    CHECK(!rd__mblur_forms_ready());
    testSetEnv("ICO_LOSS_ROW", NULL);
    rd__mblur_forms_init();
    CHECK(rd__mblur_forms_word_env("0") == 0 && rd__mblur_forms_word_env("1") == 1 &&
          rd__mblur_forms_word_env("sabotage") == 2 && rd__mblur_forms_word_env("") == -1 &&
          rd__mblur_forms_word_env(NULL) == -1);
    printf("  no device: no module, the draw alone, the loss rung, the words\n");
}

int main(void)
{
    printf("rd_mblur_forms_test\n");
    testGate();
    testDirect();
    testTwo();
    testOne();
    testShaderWords();
    testNoDevice();
    if (failures) {
        printf("rd_mblur_forms_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_mblur_forms_test: ok\n");
    return 0;
}
