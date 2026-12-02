/* rd_reduce_spec_test.c: the pure parts of the reduction by its own entry
 * (port/render/rd_reduce_spec.c, CPU only).
 *   the bits fx_reduce_ps holds (RD_REDUCE_SPEC_FIXED, RD_REDUCE_SPEC_FREE):
 *     their values from fx_sprite_ps's flags (rd_internal_interp.h RD_FXF_*,
 *     fx_sprite.hlsl FXF_*), apart, and every other flag held clear
 *   rd__reduce_spec_why: the reduction of issue 179's frame (fx-mali-frame's
 *     list 12) as doBlurSpriteDraw fills its DrawCB taken, with and without
 *     the fades fold; each word fx_reduce_ps holds as a constant refused when
 *     it differs, with its reason; the words it reads at run time free
 *   the keys: the general key is the blur family's Z ALWAYS key without a
 *     depth; with the module (a stand-in id) the set has its fx_reduce_ps
 *     twin, one key more, and without it none
 *   rd__reduce_spec_pipe: another post sprite is neither taken nor counted;
 *     the reduction is counted, kept with its reason where the module is
 *     missing
 *   the loss ladder: ICO_LOSS_ROW 1 at init turns it off for the start (no
 *     key, the reduction counted as off)
 *   ICO_RD_REDUCE_SPEC's words */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_reduce_spec.h"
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

/* fx-mali-frame's reduction (list 12, command 20: SCENE 912 x 512 into
 * DISPLAY 912 x 256, rect [25468, 30716, 40060, 34812], UVs [8, 8, 14600,
 * 8200]) as doBlurSpriteDraw fills its DrawCB: MODULATE with TCC, the GS
 * bilinear, CLAMP, RGBAQ 128, SCENE at scale 1 */
static void reduceCb(IcoDrawCB *cb)
{
    memset(cb, 0, sizeof(*cb));
    for (int k = 0; k < 4; k++) {
        cb->col[k] = 128u;
    }
    cb->mode[0] =
        RD_REDUCE_SPEC_FIXED | RD_FXF_TCC | RD_FXF_LINEAR | RD_FXF_CLAMP_S | RD_FXF_CLAMP_T;
    cb->mode[1] = 0u;
    cb->mode[2] = 0u;
    cb->blend[0] = rd__alpha_register(RD_BLEND_LERP_AS);
    cb->blend[2] = 1u;
    cb->uvRect[0] = 8.0f;
    cb->uvRect[1] = 8.0f;
    cb->uvRect[2] = 14600.0f;
    cb->uvRect[3] = 8200.0f;
    cb->tex[0] = 1024.0f;
    cb->tex[1] = 512.0f;
    cb->tex[2] = 912.0f;
    cb->tex[3] = 512.0f;
    cb->scale[0] = 1.0f;
    cb->scale[1] = 1.0f;
    cb->param[0] = 25468.0f;
    cb->param[1] = 30716.0f;
    cb->param[2] = 40060.0f;
    cb->param[3] = 34812.0f;
}

static void testBits(void)
{
    CHECK(RD_REDUCE_SPEC_FIXED == 0x1u);    /* TEXTURED 1 */
    CHECK(RD_REDUCE_SPEC_FREE == 0x1027Eu); /* TFX 6, TCC 8, LINEAR 16, CLAMP 32 64, FBA 512,
                                               FOLD 65536 */
    CHECK((RD_REDUCE_SPEC_FIXED & RD_REDUCE_SPEC_FREE) == 0u);
    /* the branches fx_reduce_ps leaves out: never free, never set */
    const uint32_t held[] = {
        RD_FXF_ABE,     RD_FXF_PABE,       RD_FXF_DATE,       RD_FXF_DATM,      RD_FXF_DST,
        RD_FXF_ABOVE1X, RD_FXF_ALPHA_ONLY, RD_FXF_OUT_PREMUL, RD_FXF_GLOW_MASK, RD_FXF_GLOW_KEPT};
    for (size_t i = 0; i < sizeof held / sizeof held[0]; i++) {
        CHECK((held[i] & (RD_REDUCE_SPEC_FIXED | RD_REDUCE_SPEC_FREE)) == 0u);
    }
}

static void testGate(void)
{
    const RdPipeKeyInt kg = rd__reduce_spec_general_key();
    IcoDrawCB cb;
    reduceCb(&cb);
    CHECK(rd__reduce_spec_why(&cb, &kg, &kg) == RD_REDUCE_SPEC_WHY_NONE);
    /* the fades fold's words (rd_fades_fold.c rd__fades_fold_fx): FOLD, the
     * steps in aux0, the count, alphas and bars in blend */
    reduceCb(&cb);
    cb.mode[0] |= RD_FXF_FOLD;
    cb.blend[0] = 2u;
    cb.blend[1] = 0x80808080u;
    cb.blend[2] = 0xFFFF0000u;
    cb.aux0[0] = 0x40102030u;
    cb.aux0[1] = 0x80FFFFFFu;
    CHECK(rd__reduce_spec_why(&cb, &kg, &kg) == RD_REDUCE_SPEC_WHY_NONE);
    /* the free words: any value */
    for (uint32_t t = 0; t < 4u; t++) {
        reduceCb(&cb);
        cb.mode[0] = RD_REDUCE_SPEC_FIXED | (t << RD_FXF_TFX_SHIFT) | RD_FXF_FBA;
        cb.mode[1] = 0x2Au; /* a TEXA mode word: RGBA32 ignores it */
        cb.mode[3] = 99u;   /* AREF without ATE */
        cb.mode[2] = 5u | (2u << 16);
        cb.col[0] = 7u;
        CHECK(rd__reduce_spec_why(&cb, &kg, &kg) == RD_REDUCE_SPEC_WHY_NONE);
    }
    reduceCb(&cb);
    cb.scale[0] = cb.scale[1] = 0.0f; /* unset: fx_src_scale's 1 */
    CHECK(rd__reduce_spec_why(&cb, &kg, &kg) == RD_REDUCE_SPEC_WHY_NONE);
    /* every held flag refused */
    const uint32_t held[] = {RD_FXF_ABE,        RD_FXF_PABE,       RD_FXF_DATE,
                             RD_FXF_DATM,       RD_FXF_DST,        RD_FXF_ABOVE1X,
                             RD_FXF_ALPHA_ONLY, RD_FXF_OUT_PREMUL, RD_FXF_GLOW_MASK,
                             RD_FXF_GLOW_KEPT,  1u << 20};
    for (size_t i = 0; i < sizeof held / sizeof held[0]; i++) {
        reduceCb(&cb);
        cb.mode[0] |= held[i];
        CHECK(rd__reduce_spec_why(&cb, &kg, &kg) == RD_REDUCE_SPEC_WHY_FLAGS);
    }
    reduceCb(&cb);
    cb.mode[0] &= ~(uint32_t)RD_FXF_TEXTURED; /* the black sprite */
    CHECK(rd__reduce_spec_why(&cb, &kg, &kg) == RD_REDUCE_SPEC_WHY_FLAGS);
    reduceCb(&cb);
    cb.mode[1] = 0x2Au | (1u << 8); /* a 24-bit source */
    CHECK(rd__reduce_spec_why(&cb, &kg, &kg) == RD_REDUCE_SPEC_WHY_TEXFMT);
    reduceCb(&cb);
    cb.mode[2] = 1u << 8; /* ATE */
    CHECK(rd__reduce_spec_why(&cb, &kg, &kg) == RD_REDUCE_SPEC_WHY_ATEST);
    reduceCb(&cb);
    cb.scale[0] = 2.0f;
    CHECK(rd__reduce_spec_why(&cb, &kg, &kg) == RD_REDUCE_SPEC_WHY_SOURCE);
    reduceCb(&cb);
    cb.scale[1] = 2.41071f;
    CHECK(rd__reduce_spec_why(&cb, &kg, &kg) == RD_REDUCE_SPEC_WHY_SOURCE);
    reduceCb(&cb);
    cb.scale[2] = 3.73f / 2366.0f; /* a Full pixel crop */
    CHECK(rd__reduce_spec_why(&cb, &kg, &kg) == RD_REDUCE_SPEC_WHY_SOURCE);
    /* keys: a depth, a mask, the UINT twin, another entry, format, samples */
    reduceCb(&cb);
    RdPipeKeyInt k = kg;
    k.depthFmt = (uint8_t)RHI_FMT_D32F_S8;
    k.gs.ztst = RD_ZTST_GEQUAL;
    CHECK(rd__reduce_spec_why(&cb, &k, &kg) == RD_REDUCE_SPEC_WHY_KEY);
    k = kg;
    k.gs.colorMask = 0x7;
    CHECK(rd__reduce_spec_why(&cb, &k, &kg) == RD_REDUCE_SPEC_WHY_KEY);
    k = kg;
    k.fs = RD_FS_FX_SPRITE_UINT;
    CHECK(rd__reduce_spec_why(&cb, &k, &kg) == RD_REDUCE_SPEC_WHY_KEY);
    k = kg;
    k.fs = RD_FS_FX_FRAME;
    CHECK(rd__reduce_spec_why(&cb, &k, &kg) == RD_REDUCE_SPEC_WHY_KEY);
    k = kg;
    k.colorFmt = (uint8_t)RHI_FMT_RGBA16F;
    CHECK(rd__reduce_spec_why(&cb, &k, &kg) == RD_REDUCE_SPEC_WHY_KEY);
    k = kg;
    k.gs.msaa = 4;
    CHECK(rd__reduce_spec_why(&cb, &k, &kg) == RD_REDUCE_SPEC_WHY_KEY);
    for (int w = 0; w < RD_REDUCE_SPEC_WHY_COUNT; w++) {
        CHECK(rd__reduce_spec_why_text(w) != NULL && rd__reduce_spec_why_text(w)[0] != '?');
    }
    CHECK(strcmp(rd__reduce_spec_why_text(RD_REDUCE_SPEC_WHY_COUNT), "?") == 0);
}

static bool keyIn(const RdPipeKeyInt *keys, uint32_t n, const RdPipeKeyInt *k)
{
    for (uint32_t i = 0; i < n; i++) {
        if (memcmp(&keys[i], k, sizeof(*k)) == 0) {
            return true;
        }
    }
    return false;
}

static void testKeys(void)
{
    static RdPipeKeyInt keys[8];
    const RdPipeKeyInt kg = rd__reduce_spec_general_key(), ks = rd__reduce_spec_key();
    CHECK(kg.fs == RD_FS_FX_SPRITE && ks.fs == RD_FS_FX_REDUCE && kg.depthFmt == RHI_FMT_UNKNOWN &&
          kg.colorFmt == RHI_FMT_RGBA8_UNORM && kg.gs.colorMask == 0xF && kg.vs == RD_VS_FX_RECT &&
          kg.gs.msaa == 0);
    RdPipeKeyInt kt = ks;
    kt.fs = RD_FS_FX_SPRITE;
    CHECK(memcmp(&kt, &kg, sizeof(kg)) == 0);
    const RhiShader keepSprite = g_rd.fs[RD_FS_FX_SPRITE], keepReduce = g_rd.fs[RD_FS_FX_REDUCE];
    g_rd.fs[RD_FS_FX_SPRITE].id = 0x7F000010u; /* stand-ins: never made */
    g_rd.fs[RD_FS_FX_REDUCE].id = 0;
    CHECK(rd__reduce_spec_keys(keys, 8, 0) == 0u);
    g_rd.fs[RD_FS_FX_REDUCE].id = 0x7F000011u;
    const uint32_t n1 = rd__reduce_spec_keys(keys, 8, 0);
    CHECK(n1 == 1u && keyIn(keys, n1, &ks));
    /* the twin of the very key the blur family enumerates (the start-up
     * set's fx_sprite_ps key the reduction draws with) */
    static RdPipeKeyInt blur[64];
    const uint32_t nb = rd__enumerate_reachable_blur(blur, 64, 0);
    CHECK(nb > 0u && keyIn(blur, nb, &kg));
    rd__reduce_spec_force(0); /* the bench's variant off: no key */
    CHECK(rd__reduce_spec_keys(keys, 8, 0) == 0u);
    rd__reduce_spec_force(-1);
    g_rd.fs[RD_FS_FX_SPRITE] = keepSprite;
    g_rd.fs[RD_FS_FX_REDUCE] = keepReduce;
}

static void testPipe(void)
{
    const RdPipeKeyInt kg = rd__reduce_spec_general_key();
    IcoDrawCB cb;
    reduceCb(&cb);
    RdPipeKeyInt spec;
    const RdPipeKeyInt *use = NULL;
    const RhiPipeline general = {0x55u};
    uint64_t t0 = 0, s0 = 0, t1 = 0, s1 = 0;
    int w = -1;
    rd__reduce_spec_counts(&t0, &s0, &w);
    /* another post sprite: fx_sprite_ps, not counted */
    RhiPipeline p = rd__reduce_spec_pipe(&cb, RD_POST_AURA, &kg, general, &spec, &use);
    rd__reduce_spec_counts(&t1, &s1, &w);
    CHECK(p.id == general.id && use == &kg && s1 == s0 && t1 == t0);
    /* the reduction's black sprite (untextured): not counted */
    IcoDrawCB black = cb;
    black.mode[0] &= ~(uint32_t)RD_FXF_TEXTURED;
    p = rd__reduce_spec_pipe(&black, RD_POST_REDUCTION, &kg, general, &spec, &use);
    rd__reduce_spec_counts(&t1, &s1, &w);
    CHECK(p.id == general.id && use == &kg && s1 == s0 && t1 == t0);
    /* the reduction without the module: counted, kept */
    const RhiShader keepReduce = g_rd.fs[RD_FS_FX_REDUCE];
    g_rd.fs[RD_FS_FX_REDUCE].id = 0;
    p = rd__reduce_spec_pipe(&cb, RD_POST_REDUCTION, &kg, general, &spec, &use);
    rd__reduce_spec_counts(&t1, &s1, &w);
    CHECK(p.id == general.id && use == &kg && s1 == s0 + 1u && t1 == t0 &&
          w == RD_REDUCE_SPEC_WHY_MODULE);
    g_rd.fs[RD_FS_FX_REDUCE] = keepReduce;
    CHECK(!rd__reduce_spec_on());
}

/* the loss ladder's rung: a start after a lost one draws fx_sprite_ps */
static void testLossRung(void)
{
    testSetEnv("ICO_LOSS_ROW", "1");
    rd__reduce_spec_init();
    const char *words = NULL;
    CHECK(!rd__reduce_spec_on() && rd__reduce_spec_test_state(&words) == 0);
    static RdPipeKeyInt keys[8];
    const RhiShader keepSprite = g_rd.fs[RD_FS_FX_SPRITE], keepReduce = g_rd.fs[RD_FS_FX_REDUCE];
    g_rd.fs[RD_FS_FX_SPRITE].id = 0x7F000010u;
    g_rd.fs[RD_FS_FX_REDUCE].id = 0x7F000011u;
    CHECK(rd__reduce_spec_keys(keys, 8, 0) == 0u); /* no key in the start-up set */
    IcoDrawCB cb;
    reduceCb(&cb);
    const RdPipeKeyInt kg = rd__reduce_spec_general_key();
    RdPipeKeyInt spec;
    const RdPipeKeyInt *use = NULL;
    const RhiPipeline general = {0x55u};
    const RhiPipeline p = rd__reduce_spec_pipe(&cb, RD_POST_REDUCTION, &kg, general, &spec, &use);
    uint64_t t = 0, s = 0;
    int w = -1;
    rd__reduce_spec_counts(&t, &s, &w);
    CHECK(p.id == general.id && use == &kg && s == 1u && t == 0u && w == RD_REDUCE_SPEC_WHY_OFF);
    g_rd.fs[RD_FS_FX_SPRITE] = keepSprite;
    g_rd.fs[RD_FS_FX_REDUCE] = keepReduce;
    testSetEnv("ICO_LOSS_ROW", NULL);
    rd__reduce_spec_init();
    g_rd.fs[RD_FS_FX_SPRITE].id = 0x7F000010u;
    g_rd.fs[RD_FS_FX_REDUCE].id = 0x7F000011u;
    CHECK(rd__reduce_spec_keys(keys, 8, 0) == 1u); /* the next start: asked again */
    g_rd.fs[RD_FS_FX_SPRITE] = keepSprite;
    g_rd.fs[RD_FS_FX_REDUCE] = keepReduce;
}

static void testEnv(void)
{
    CHECK(rd__reduce_spec_env("") == -1);
    CHECK(rd__reduce_spec_env("0") == 0);
    CHECK(rd__reduce_spec_env("1") == 1);
    CHECK(rd__reduce_spec_env("sabotage") == 2);
}

int main(void)
{
    testBits();
    testGate();
    testKeys();
    testPipe();
    testLossRung();
    testEnv();
    if (failures) {
        printf("rd_reduce_spec_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_reduce_spec_test: ok\n");
    return 0;
}
