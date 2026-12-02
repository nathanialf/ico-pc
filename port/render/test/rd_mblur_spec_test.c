/* rd_mblur_spec_test.c: the pure parts of the motion blur by its own entry
 * (port/render/rd_mblur_spec.c, CPU only).
 *   rd__mblur_spec_why: the motion blur's DrawCB taken; each held flag (and
 *     each missing fixed one) refused with its reason, the run-time ones
 *     free; an alpha test refused; another key refused
 *   the twin key: fs RD_FS_FX_MBLUR, every other byte the general key's
 *   the start-up set: no key without the module, one with a stand-in
 *   the draw's counting: a motion blur kept with its reason where the module
 *     is missing; another post kind not counted
 *   the loss ladder: ICO_LOSS_ROW 1 at init turns it off for the start
 *   ICO_RD_MBLUR_SPEC's words */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_mblur_spec.h"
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

static IcoDrawCB blurCb(void)
{
    IcoDrawCB cb;
    memset(&cb, 0, sizeof(cb));
    /* MotionBlur: MODULATE, TCC, LINEAR, CLAMP, ABE, the destination read */
    cb.mode[0] = RD_FXF_TEXTURED | RD_FXF_TCC | RD_FXF_LINEAR | RD_FXF_CLAMP_S | RD_FXF_CLAMP_T |
                 RD_FXF_ABE | RD_FXF_DST;
    cb.mode[1] = 1u << 8; /* PSMCT24 */
    cb.mode[2] = 6u;      /* an ATST word with ATE off */
    cb.blend[1] = 0x40;
    return cb;
}

static void testGate(void)
{
    const RdPipeKeyInt k = rd__mblur_spec_general_key();
    CHECK(k.fs == RD_FS_FX_SPRITE && k.depthFmt == RHI_FMT_UNKNOWN && k.gs.colorMask == 0xF);
    IcoDrawCB cb = blurCb();
    CHECK(rd__mblur_spec_why(&cb, &k) == RD_MBLUR_SPEC_WHY_NONE);
    const uint32_t freeBits[] = {1u << RD_FXF_TFX_SHIFT, 2u << RD_FXF_TFX_SHIFT, RD_FXF_PABE,
                                 RD_FXF_FBA};
    for (size_t i = 0; i < sizeof(freeBits) / sizeof(freeBits[0]); i++) {
        IcoDrawCB c = blurCb();
        c.mode[0] |= freeBits[i];
        CHECK(rd__mblur_spec_why(&c, &k) == RD_MBLUR_SPEC_WHY_NONE);
    }
    const uint32_t held[] = {RD_FXF_ABOVE1X, RD_FXF_DATE, RD_FXF_DATM, RD_FXF_FOLD};
    for (size_t i = 0; i < sizeof(held) / sizeof(held[0]); i++) {
        IcoDrawCB c = blurCb();
        c.mode[0] |= held[i];
        CHECK(rd__mblur_spec_why(&c, &k) == RD_MBLUR_SPEC_WHY_FLAGS);
    }
    const uint32_t fixed[] = {RD_FXF_TEXTURED, RD_FXF_ABE, RD_FXF_DST};
    for (size_t i = 0; i < sizeof(fixed) / sizeof(fixed[0]); i++) {
        IcoDrawCB c = blurCb();
        c.mode[0] &= ~fixed[i];
        CHECK(rd__mblur_spec_why(&c, &k) == RD_MBLUR_SPEC_WHY_FLAGS);
    }
    IcoDrawCB at = blurCb();
    at.mode[2] |= 1u << 8; /* ATE */
    CHECK(rd__mblur_spec_why(&at, &k) == RD_MBLUR_SPEC_WHY_ATEST);
    RdPipeKeyInt other = k;
    other.fs = RD_FS_FX_SPRITE_UINT;
    CHECK(rd__mblur_spec_why(&cb, &other) == RD_MBLUR_SPEC_WHY_KEY);
    other = k;
    other.depthFmt = RHI_FMT_D32F_S8;
    CHECK(rd__mblur_spec_why(&cb, &other) == RD_MBLUR_SPEC_WHY_KEY);
    other = k;
    other.gs.colorMask = 0x7;
    CHECK(rd__mblur_spec_why(&cb, &other) == RD_MBLUR_SPEC_WHY_KEY);
    RdPipeKeyInt t = rd__mblur_spec_key();
    CHECK(t.fs == RD_FS_FX_MBLUR);
    t.fs = k.fs;
    CHECK(memcmp(&t, &k, sizeof(t)) == 0);
}

static void testKeysAndPipe(void)
{
    rd__mblur_spec_init(); /* no device: no module */
    RdPipeKeyInt set[4];
    CHECK(rd__mblur_spec_keys(set, 4, 0) == 0);
    IcoDrawCB cb = blurCb();
    const RdPipeKeyInt k = rd__mblur_spec_general_key();
    RdPipeKeyInt spec;
    const RdPipeKeyInt *use = &k;
    const RhiPipeline g = {5};
    CHECK(rd__mblur_spec_pipe(&cb, RD_POST_MOTION_BLUR, &k, g, &spec, &use).id == 5 && use == &k);
    uint64_t taken = 9, seen = 9;
    int why = -1;
    rd__mblur_spec_counts(&taken, &seen, &why);
    CHECK(taken == 0 && seen == 1 && why == RD_MBLUR_SPEC_WHY_MODULE);
    (void)rd__mblur_spec_pipe(&cb, RD_POST_DOF, &k, g, &spec, &use); /* not counted */
    rd__mblur_spec_counts(&taken, &seen, &why);
    CHECK(seen == 1);
    CHECK(!rd__mblur_spec_on());
    testSetEnv("ICO_LOSS_ROW", "1");
    rd__mblur_spec_init();
    (void)rd__mblur_spec_pipe(&cb, RD_POST_MOTION_BLUR, &k, g, &spec, &use);
    rd__mblur_spec_counts(&taken, &seen, &why);
    CHECK(seen == 1 && taken == 0 && why == RD_MBLUR_SPEC_WHY_OFF);
    testSetEnv("ICO_LOSS_ROW", NULL);
    rd__mblur_spec_init();
    printf("  keys, the draw's counting and the loss rung checked\n");
}

int main(void)
{
    printf("rd_mblur_spec_test\n");
    testGate();
    testKeysAndPipe();
    CHECK(rd__mblur_spec_env("0") == 0 && rd__mblur_spec_env("1") == 1 &&
          rd__mblur_spec_env("sabotage") == 2 && rd__mblur_spec_env("") == -1);
    CHECK(strcmp(rd__mblur_spec_why_text(RD_MBLUR_SPEC_WHY_NONE), "drawn by fx_mblur_ps") == 0);
    CHECK(strcmp(rd__mblur_spec_why_text(99), "?") == 0);
    if (failures) {
        printf("rd_mblur_spec_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_mblur_spec_test: ok\n");
    return 0;
}
