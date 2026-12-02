/* rd_mask_spec_test.c: the pure parts of the glow's mask by its own entry
 * (port/render/rd_mask_spec.c, CPU only).
 *   rd__mask_spec_why: the mask's DrawCB (TEXTURED and ALPHA_ONLY, any of
 *     the free bits) taken; each held flag refused; a key of another entry,
 *     format, destination read or sample count refused
 *   the twin: fs RD_FS_FX_MASK, every other byte the same
 *   the start-up set: no twin without the module; with stand-in modules the
 *     twin of the alpha-alone fx_frame_ps key, none for its premultiplied
 *     form or another entry
 *   the draw's counting: kept for want of the module, off on the loss
 *     ladder's rung, by the switch's 0 and the bench's force
 *   ICO_RD_MASK_SPEC's words */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_mask_spec.h"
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

static RdPipeKeyInt maskKey(void)
{
    RdPipeKeyInt k;
    memset(&k, 0, sizeof(k));
    k.fs = RD_FS_FX_FRAME;
    k.colorFmt = RHI_FMT_RGBA8_UNORM;
    k.depthFmt = RHI_FMT_UNKNOWN;
    k.gs.blend = RD_BLEND_COUNT;
    k.gs.colorMask = 0xF;
    return k;
}

static void maskCb(IcoDrawCB *cb, uint32_t extra)
{
    memset(cb, 0, sizeof(*cb));
    cb->mode[0] = RD_MASK_SPEC_FIXED | extra;
    cb->col[3] = 128;
}

static void testGate(void)
{
    const RdPipeKeyInt k = maskKey();
    IcoDrawCB cb;
    maskCb(&cb, 0u);
    CHECK(rd__mask_spec_why(&cb, &k) == RD_MASK_SPEC_WHY_NONE);
    maskCb(&cb, RD_MASK_SPEC_FREE);
    CHECK(rd__mask_spec_why(&cb, &k) == RD_MASK_SPEC_WHY_NONE); /* every free bit */
    static const uint32_t held[] = {
        RD_FXF_ABE,        RD_FXF_DATE, RD_FXF_DATM,      RD_FXF_DST,       RD_FXF_ABOVE1X,
        RD_FXF_OUT_PREMUL, RD_FXF_FOLD, RD_FXF_GLOW_MASK, RD_FXF_GLOW_KEPT, RD_FXF_AS_FACTOR,
    };
    for (size_t i = 0; i < sizeof(held) / sizeof(held[0]); i++) {
        maskCb(&cb, held[i]);
        CHECK(rd__mask_spec_why(&cb, &k) == RD_MASK_SPEC_WHY_FLAGS);
    }
    /* TEXTURED or ALPHA_ONLY clear: not the mask */
    memset(&cb, 0, sizeof(cb));
    cb.mode[0] = RD_FXF_ALPHA_ONLY;
    CHECK(rd__mask_spec_why(&cb, &k) == RD_MASK_SPEC_WHY_FLAGS);
    cb.mode[0] = RD_FXF_TEXTURED | RD_FXF_TCC;
    CHECK(rd__mask_spec_why(&cb, &k) == RD_MASK_SPEC_WHY_FLAGS);
    maskCb(&cb, 0u);
    RdPipeKeyInt r = k;
    r.fs = RD_FS_FX_SPRITE;
    CHECK(rd__mask_spec_why(&cb, &r) == RD_MASK_SPEC_WHY_KEY);
    r = k;
    r.fs = RD_FS_FX_MASK;
    CHECK(rd__mask_spec_why(&cb, &r) == RD_MASK_SPEC_WHY_KEY);
    r = k;
    r.colorFmt = RHI_FMT_RGBA8_UINT;
    CHECK(rd__mask_spec_why(&cb, &r) == RD_MASK_SPEC_WHY_KEY);
    r = k;
    r.dst = RHI_DST_READ_ATTACHMENT;
    CHECK(rd__mask_spec_why(&cb, &r) == RD_MASK_SPEC_WHY_KEY);
    r = k;
    r.gs.msaa = 4;
    CHECK(rd__mask_spec_why(&cb, &r) == RD_MASK_SPEC_WHY_KEY);
    /* the twin */
    const RdPipeKeyInt t = rd__mask_spec_twin(&k);
    RdPipeKeyInt back = t;
    back.fs = k.fs;
    CHECK(t.fs == RD_FS_FX_MASK && memcmp(&back, &k, sizeof(k)) == 0);
}

static void testKeysAndCounts(void)
{
    testSetEnv("ICO_LOSS_ROW", NULL);
    testSetEnv("ICO_RD_MASK_SPEC", NULL);
    rd__mask_spec_init(); /* no device: no module */
    RdPipeKeyInt set[8];
    memset(set, 0, sizeof(set));
    set[0] = maskKey();
    set[1] = maskKey();
    set[1].gs.blend = RD_BLEND_CS_AS_ADD_CD; /* the premultiplied add: fx_frame_ps, not the mask */
    set[2] = maskKey();
    set[2].fs = RD_FS_FX_SPRITE;
    CHECK(rd__mask_spec_keys(set, 8, 3, 3) == 3);
    g_rd.fs[RD_FS_FX_MASK].id = 77;
    g_rd.fs[RD_FS_FX_FRAME].id = 78;
    CHECK(rd__mask_spec_keys(set, 8, 3, 3) == 4);
    CHECK(set[3].fs == RD_FS_FX_MASK && set[3].gs.blend == RD_BLEND_COUNT);
    g_rd.fs[RD_FS_FX_MASK].id = 0;
    g_rd.fs[RD_FS_FX_FRAME].id = 0;

    IcoDrawCB cb;
    maskCb(&cb, RD_FXF_TCC);
    const RdPipeKeyInt k = maskKey();
    const RhiPipeline general = {5};
    RdPipeKeyInt spec;
    const RdPipeKeyInt *use = NULL;
    uint64_t taken = 9, seen = 9;
    int why = -1;
    CHECK(rd__mask_spec_pipe(&cb, &k, general, &spec, &use).id == 5 && use == &k);
    rd__mask_spec_counts(&taken, &seen, &why);
    CHECK(taken == 0 && seen == 1 && why == RD_MASK_SPEC_WHY_MODULE);
    CHECK(!rd__mask_spec_on());
    testSetEnv("ICO_LOSS_ROW", "2");
    rd__mask_spec_init();
    (void)rd__mask_spec_pipe(&cb, &k, general, &spec, &use);
    rd__mask_spec_counts(&taken, &seen, &why);
    CHECK(seen == 1 && why == RD_MASK_SPEC_WHY_OFF);
    testSetEnv("ICO_LOSS_ROW", NULL);
    testSetEnv("ICO_RD_MASK_SPEC", "0");
    rd__mask_spec_init();
    (void)rd__mask_spec_pipe(&cb, &k, general, &spec, &use);
    rd__mask_spec_counts(&taken, &seen, &why);
    CHECK(seen == 1 && why == RD_MASK_SPEC_WHY_OFF);
    testSetEnv("ICO_RD_MASK_SPEC", NULL);
    rd__mask_spec_init();
    rd__mask_spec_force(0);
    (void)rd__mask_spec_pipe(&cb, &k, general, &spec, &use);
    rd__mask_spec_counts(&taken, &seen, &why);
    CHECK(seen == 1 && why == RD_MASK_SPEC_WHY_OFF);
    rd__mask_spec_force(-1);
    printf("  keys and counts checked\n");
}

int main(void)
{
    printf("rd_mask_spec_test\n");
    testGate();
    testKeysAndCounts();
    CHECK(rd__mask_spec_env("0") == 0 && rd__mask_spec_env("1") == 1 &&
          rd__mask_spec_env("sabotage") == 2 && rd__mask_spec_env("") == -1);
    CHECK(strcmp(rd__mask_spec_why_text(RD_MASK_SPEC_WHY_NONE), "drawn by fx_mask_ps") == 0);
    CHECK(strcmp(rd__mask_spec_why_text(99), "?") == 0);
    if (failures) {
        printf("rd_mask_spec_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_mask_spec_test: ok\n");
    return 0;
}
