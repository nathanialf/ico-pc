/* rd_fx_plain_test.c: the pure parts of a staticBlur sprite without a
 * blend by its own entry (port/render/rd_fx_plain.c, CPU only).
 *   rd__fx_plain_why: a DrawCB of the free bits taken (textured above 1x,
 *     textured without the kernel, untextured); each held flag refused; a
 *     key of another entry (the UINT twin, fx_frame_ps, the twin itself),
 *     format, destination read or sample count refused
 *   the twin: fs RD_FS_FX_PLAIN, every other byte the same
 *   the start-up set: the twin of the unblended fx_sprite_ps key alone
 *   the draw's counting: not counted where another entry took it; kept for
 *     want of the module, off on the loss ladder's rung, by the switch's 0
 *     and the bench's force
 *   ICO_RD_FX_PLAIN's words */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_fx_plain.h"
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

static RdPipeKeyInt plainKey(void)
{
    RdPipeKeyInt k;
    memset(&k, 0, sizeof(k));
    k.fs = RD_FS_FX_SPRITE;
    k.colorFmt = RHI_FMT_RGBA8_UNORM;
    k.depthFmt = RHI_FMT_UNKNOWN;
    k.gs.blend = RD_BLEND_COUNT;
    k.gs.colorMask = 0xF;
    return k;
}

static void plainCb(IcoDrawCB *cb, uint32_t extra)
{
    memset(cb, 0, sizeof(*cb));
    cb->mode[0] = (uint32_t)RD_FXF_TEXTURED | (uint32_t)RD_FXF_ABOVE1X | extra;
    cb->col[3] = 128;
}

static void testGate(void)
{
    const RdPipeKeyInt k = plainKey();
    IcoDrawCB cb;
    plainCb(&cb, 0u);
    CHECK(rd__fx_plain_why(&cb, &k) == RD_FX_PLAIN_WHY_NONE);
    plainCb(&cb, RD_FX_PLAIN_FREE);
    CHECK(rd__fx_plain_why(&cb, &k) == RD_FX_PLAIN_WHY_NONE); /* every free bit */
    static const uint32_t held[] = {
        RD_FXF_ABE,        RD_FXF_DATE,       RD_FXF_DATM,      RD_FXF_DST,       RD_FXF_FOLD,
        RD_FXF_ALPHA_ONLY, RD_FXF_OUT_PREMUL, RD_FXF_GLOW_MASK, RD_FXF_AS_FACTOR,
    };
    for (size_t i = 0; i < sizeof(held) / sizeof(held[0]); i++) {
        plainCb(&cb, held[i]);
        CHECK(rd__fx_plain_why(&cb, &k) == RD_FX_PLAIN_WHY_FLAGS);
    }
    /* untextured, or textured without the kernel: taken too */
    memset(&cb, 0, sizeof(cb));
    cb.mode[0] = RD_FXF_FBA;
    CHECK(rd__fx_plain_why(&cb, &k) == RD_FX_PLAIN_WHY_NONE);
    cb.mode[0] = RD_FXF_TEXTURED | RD_FXF_TCC | RD_FXF_LINEAR;
    CHECK(rd__fx_plain_why(&cb, &k) == RD_FX_PLAIN_WHY_NONE);
    plainCb(&cb, 0u);
    RdPipeKeyInt r = k;
    r.fs = RD_FS_FX_FRAME;
    CHECK(rd__fx_plain_why(&cb, &r) == RD_FX_PLAIN_WHY_KEY);
    r = k;
    r.fs = RD_FS_FX_PLAIN;
    CHECK(rd__fx_plain_why(&cb, &r) == RD_FX_PLAIN_WHY_KEY);
    r = k;
    r.fs = RD_FS_FX_SPRITE_UINT; /* the UINT twin: not taken */
    CHECK(rd__fx_plain_why(&cb, &r) == RD_FX_PLAIN_WHY_KEY);
    r = k;
    r.colorFmt = RHI_FMT_RGBA8_UINT;
    CHECK(rd__fx_plain_why(&cb, &r) == RD_FX_PLAIN_WHY_KEY);
    r = k;
    r.dst = RHI_DST_READ_ATTACHMENT;
    CHECK(rd__fx_plain_why(&cb, &r) == RD_FX_PLAIN_WHY_KEY);
    r = k;
    r.gs.msaa = 4;
    CHECK(rd__fx_plain_why(&cb, &r) == RD_FX_PLAIN_WHY_KEY);
    /* the twin */
    const RdPipeKeyInt t = rd__fx_plain_twin(&k);
    RdPipeKeyInt back = t;
    back.fs = k.fs;
    CHECK(t.fs == RD_FS_FX_PLAIN && memcmp(&back, &k, sizeof(k)) == 0);
}

static void testKeysAndCounts(void)
{
    testSetEnv("ICO_LOSS_ROW", NULL);
    testSetEnv("ICO_RD_FX_PLAIN", NULL);
    rd__fx_plain_init(); /* no device: no module */
    RdPipeKeyInt set[8];
    memset(set, 0, sizeof(set));
    set[0] = plainKey();
    set[1] = plainKey();
    set[1].gs.blend = RD_BLEND_CS_AS_ADD_CD; /* the premultiplied add: fx_frame_ps, not the mask */
    set[2] = plainKey();
    set[2].fs = RD_FS_FX_FRAME;
    CHECK(rd__fx_plain_keys(set, 8, 3, 3) == 3);
    g_rd.fs[RD_FS_FX_PLAIN].id = 77;
    g_rd.fs[RD_FS_FX_SPRITE].id = 78;
    CHECK(rd__fx_plain_keys(set, 8, 3, 3) == 4);
    CHECK(set[3].fs == RD_FS_FX_PLAIN && set[3].gs.blend == RD_BLEND_COUNT);
    g_rd.fs[RD_FS_FX_PLAIN].id = 0;
    g_rd.fs[RD_FS_FX_SPRITE].id = 0;

    IcoDrawCB cb;
    plainCb(&cb, RD_FXF_TCC);
    const RdPipeKeyInt k = plainKey();
    const RhiPipeline general = {5};
    RdPipeKeyInt spec;
    const RdPipeKeyInt *use = &k;
    uint64_t taken = 9, seen = 9;
    int why = -1;
    CHECK(rd__fx_plain_pipe(&cb, &k, general, &spec, &use).id == 5 && use == &k);
    /* another entry took it: not counted */
    const RdPipeKeyInt other = k;
    const RdPipeKeyInt *taken0 = &other;
    (void)rd__fx_plain_pipe(&cb, &k, general, &spec, &taken0);
    rd__fx_plain_counts(&taken, &seen, &why);
    CHECK(taken == 0 && seen == 1 && why == RD_FX_PLAIN_WHY_MODULE);
    CHECK(!rd__fx_plain_on());
    testSetEnv("ICO_LOSS_ROW", "2");
    rd__fx_plain_init();
    use = &k;
    (void)rd__fx_plain_pipe(&cb, &k, general, &spec, &use);
    rd__fx_plain_counts(&taken, &seen, &why);
    CHECK(seen == 1 && why == RD_FX_PLAIN_WHY_OFF);
    testSetEnv("ICO_LOSS_ROW", NULL);
    testSetEnv("ICO_RD_FX_PLAIN", "0");
    rd__fx_plain_init();
    use = &k;
    (void)rd__fx_plain_pipe(&cb, &k, general, &spec, &use);
    rd__fx_plain_counts(&taken, &seen, &why);
    CHECK(seen == 1 && why == RD_FX_PLAIN_WHY_OFF);
    testSetEnv("ICO_RD_FX_PLAIN", NULL);
    rd__fx_plain_init();
    rd__fx_plain_force(0);
    use = &k;
    (void)rd__fx_plain_pipe(&cb, &k, general, &spec, &use);
    rd__fx_plain_counts(&taken, &seen, &why);
    CHECK(seen == 1 && why == RD_FX_PLAIN_WHY_OFF);
    rd__fx_plain_force(-1);
    printf("  keys and counts checked\n");
}

int main(void)
{
    printf("rd_fx_plain_test\n");
    testGate();
    testKeysAndCounts();
    CHECK(rd__fx_plain_env("0") == 0 && rd__fx_plain_env("1") == 1 &&
          rd__fx_plain_env("sabotage") == 2 && rd__fx_plain_env("") == -1);
    CHECK(strcmp(rd__fx_plain_why_text(RD_FX_PLAIN_WHY_NONE), "drawn by fx_plain_ps") == 0);
    CHECK(strcmp(rd__fx_plain_why_text(99), "?") == 0);
    if (failures) {
        printf("rd_fx_plain_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_fx_plain_test: ok\n");
    return 0;
}
