/* rd_mblur_gather_test.c: the motion blur's three gathers on the CPU
 * (port/render/rd_mblur_gather.h; port/shaders/fx_mblur_gather.hlsl):
 *   the gate: the motion blur's own DrawCB (flags 0x1099, TEXA word 0x100)
 *     and RGB24 under AEM take the gathers whatever RGBAQ and FIX; RGBA32, a
 *     16-bit texel, nearest, untextured do not
 *   the corner: (x + 1) / n in float32, times n, less half a texel (the
 *     gather's footprint) floors to x with the fraction a half to within
 *     1/64, for every x + 1 < n, every n up to 4096 and every power of
 *     two and its neighbours up to 16384: the four texels
 *     the gather returns are the bilinear's, by a margin the hardware's
 *     sub-texel precision keeps
 *   no device: no module, the pipe hook leaves the draw, no key, the loss
 *   rung, ICO_RD_MBLUR_GATHER's words, the --stats text */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_mblur_gather.h"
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
    CHECK(rd__mblur_gather_gate(&cb));
    cb.col[0] = 255u;
    cb.blend[1] = 200u; /* the same texels whatever follows them */
    CHECK(rd__mblur_gather_gate(&cb));
    cb = mbCb();
    cb.mode[1] = (uint32_t)RD_TEXA_7F_81_AEM | (1u << 8); /* AEM reads the gathered RGB */
    CHECK(rd__mblur_gather_gate(&cb));
    cb.mode[1] = 0u; /* RGBA32: its alpha would take a fourth gather */
    CHECK(!rd__mblur_gather_gate(&cb));
    cb.mode[1] = 2u << 8; /* a 16-bit texel: its A bit */
    CHECK(!rd__mblur_gather_gate(&cb));
    cb = mbCb();
    cb.mode[0] &= ~(uint32_t)RD_FXF_LINEAR;
    CHECK(!rd__mblur_gather_gate(&cb));
    cb = mbCb();
    cb.mode[0] &= ~(uint32_t)RD_FXF_TEXTURED;
    CHECK(!rd__mblur_gather_gate(&cb));
    printf("  the gate checked\n");
}

static void testCorner(void)
{
    uint64_t n = 0;
    float worst = 0.0f;
    static const int kLarge[] = {4097, 8191, 8192, 8193, 16383, 16384};
    for (int i = 2; i <= 4096 + (int)(sizeof(kLarge) / sizeof(kLarge[0])); i++) {
        const int size = i <= 4096 ? i : kLarge[i - 4097];
        const float fs = (float)size;
        for (int x = 0; x + 1 < size; x++) {
            const float p = ((float)x + 1.0f) / fs;
            const float u = p * fs - 0.5f;
            const float f = u - floorf(u);
            const float off = fabsf(f - 0.5f);
            worst = off > worst ? off : worst;
            if ((int)floorf(u) != x) {
                printf("  size %d x %d: u %.9g\n", size, x, (double)u);
                CHECK((int)floorf(u) == x);
                return;
            }
            n++;
        }
    }
    CHECK(worst < 1.0f / 64.0f);
    printf("  the gathers' corner: %llu columns, the fraction within %.3g of a half\n",
           (unsigned long long)n, (double)worst);
}

static void testNoDevice(void)
{
    rd__mbg_init(); /* no device: no module */
    RdPipeKeyInt set[4];
    CHECK(rd__mbg_keys(set, 4, 0) == 0);
    CHECK(!rd__mblur_gather_on());
    IcoDrawCB cb = mbCb();
    RdPipeKeyInt k = rd__mblur_gather_key();
    CHECK(k.fs == RD_FS_FX_MBLUR_GATHER);
    k.fs = RD_FS_FX_MBLUR;
    const RdPipeKeyInt *use = &k;
    RdPipeKeyInt own;
    const RhiPipeline p = {7};
    CHECK(rd__mblur_gather_pipe(&cb, RD_POST_MOTION_BLUR, p, &own, &use).id == 7 && use == &k);
    uint64_t d = 9, s = 9;
    uint32_t rd = 9, rs = 9;
    rd__mblur_gather_counts(&d, &s, &rd, &rs);
    CHECK(d == 0 && s == 0 && rd == 0 && rs == 0); /* no module: not counted */
    CHECK(rd__mblur_gather_test_state(NULL) == 0);
    CHECK(rd__mbg_selftest()); /* not asked here: nothing to check */
    char text[320];
    rd__mblur_gather_text(text, sizeof(text));
    CHECK(strcmp(text, "mblur gather off (self-test not run): 0 of 0 in the last replay, 0 of 0 "
                       "in the run") == 0);
    testSetEnv("ICO_LOSS_ROW", "1");
    testSetEnv("ICO_RD_MBLUR_GATHER", "1");
    rd__mbg_init();
    CHECK(!rd__mblur_gather_on());
    testSetEnv("ICO_LOSS_ROW", NULL);
    testSetEnv("ICO_RD_MBLUR_GATHER", NULL);
    rd__mbg_init();
    CHECK(rd__mblur_gather_word_env("0") == 0 && rd__mblur_gather_word_env("1") == 1 &&
          rd__mblur_gather_word_env("sabotage") == 2 && rd__mblur_gather_word_env("") == -1 &&
          rd__mblur_gather_word_env(NULL) == -1);
    printf("  no device: no module, the draw alone, the loss rung, the words\n");
}

int main(void)
{
    printf("rd_mblur_gather_test\n");
    testGate();
    testCorner();
    testNoDevice();
    if (failures) {
        printf("rd_mblur_gather_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_mblur_gather_test: ok\n");
    return 0;
}
