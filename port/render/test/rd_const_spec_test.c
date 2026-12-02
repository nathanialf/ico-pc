/* rd_const_spec_test.c: the pure parts of the constant fold's alpha alone by
 * its own entry (port/render/rd_const_spec.c, CPU only).
 *   the flags fx_const_ps holds clear (RD_CONST_SPEC_HELD): their values from
 *     fx_sprite_ps's flags (rd_internal_interp.h RD_FXF_*, fx_sprite.hlsl
 *     FXF_*), FBA not among them
 *   rd__const_spec_why: the aura's paste over the proven rows as
 *     rd_fx_plan.c fxAuraSplitSnap fills its DrawCB (issue 179's frame,
 *     fx-mali-frame's list 8 command 55) taken; every free word any value;
 *     each held flag, an alpha test other than ALWAYS and each other key
 *     refused with its reason
 *   the keys: the general key is the blur family's Z ALWAYS key without a
 *     depth, the colour mask A; with the module (a stand-in id) the set gains
 *     the twin of each of rd__fx_enumerate's alpha-alone keys it holds and
 *     no other, and without it none
 *   rd__const_spec_pipe: the whole colour's constant fold neither taken nor
 *     counted; the alpha alone counted, kept with its reason where the
 *     module is missing
 *   the loss ladder: ICO_LOSS_ROW 1 at init turns it off for the start (no
 *     key, the alpha alone counted as off)
 *   ICO_RD_CONST_SPEC's words */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_const_spec.h"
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

/* fx-mali-frame's aura paste (list 8, command 55: FEED128 over SCENE 912 x
 * 512, rect [25472, 28672, 40064, 36864], UVs [8, 8, 3656, 2056], RGBAQ (64,
 * 64, 64, 128), LERP As, the GS bilinear) drawn as the alpha alone: fxDraw's
 * DrawCB with the sprite untextured, RGBAQ's alpha 0 and ABE, DST, PABE
 * cleared (the blur flags of an untextured sprite keep its clamps) */
static void alphaCb(IcoDrawCB *cb)
{
    memset(cb, 0, sizeof(*cb));
    cb->col[0] = cb->col[1] = cb->col[2] = 64u;
    cb->col[3] = 0u;
    cb->mode[0] = RD_FXF_LINEAR | RD_FXF_CLAMP_S | RD_FXF_CLAMP_T;
    cb->mode[1] = 0u;
    cb->mode[2] = 0u;
    cb->blend[0] = rd__alpha_register(RD_BLEND_LERP_AS);
    cb->blend[2] = 1u;
    cb->uvRect[0] = 8.0f;
    cb->uvRect[1] = 8.0f;
    cb->uvRect[2] = 3656.0f;
    cb->uvRect[3] = 2056.0f;
    cb->tex[0] = 256.0f;
    cb->tex[1] = 128.0f;
    cb->tex[2] = 228.0f;
    cb->tex[3] = 128.0f;
    cb->param[0] = 25472.0f;
    cb->param[1] = 28672.0f;
    cb->param[2] = 40064.0f;
    cb->param[3] = 36864.0f;
}

static void testBits(void)
{
    CHECK(RD_CONST_SPEC_HELD == 0x1481u); /* TEXTURED 1, ABE 128, DATE 1024, DST 4096 */
    CHECK((RD_CONST_SPEC_HELD & RD_FXF_FBA) == 0u);
}

static void testGate(void)
{
    const RdPipeKeyInt kg = rd__const_spec_general_key();
    IcoDrawCB cb;
    alphaCb(&cb);
    CHECK(rd__const_spec_why(&cb, &kg) == RD_CONST_SPEC_WHY_NONE);
    /* the free words: any value (read by fx_sprite_ps only inside the paths
     * the held flags open) */
    const uint32_t freeFlags[] = {RD_FXF_FBA,        RD_FXF_PABE,      RD_FXF_DATM,
                                  RD_FXF_TCC,        RD_FXF_ABOVE1X,   RD_FXF_FOLD,
                                  RD_FXF_LINEAR,     RD_FXF_CLAMP_S,   RD_FXF_ALPHA_ONLY,
                                  RD_FXF_OUT_PREMUL, RD_FXF_GLOW_MASK, 6u};
    for (size_t i = 0; i < sizeof freeFlags / sizeof freeFlags[0]; i++) {
        alphaCb(&cb);
        cb.mode[0] |= freeFlags[i];
        cb.mode[1] = 0x2Au | (2u << 8); /* a TEXA word for a 16-bit source: no texel read */
        cb.mode[3] = 99u;               /* AREF without ATE */
        cb.mode[2] = 5u | (2u << 16);
        cb.col[3] = 200u;
        CHECK(rd__const_spec_why(&cb, &kg) == RD_CONST_SPEC_WHY_NONE);
    }
    alphaCb(&cb);
    cb.mode[2] = (uint32_t)RD_ATST_ALWAYS | (1u << 8); /* ATE with ALWAYS: every alpha passes */
    CHECK(rd__const_spec_why(&cb, &kg) == RD_CONST_SPEC_WHY_NONE);
    /* every held flag refused */
    const uint32_t held[] = {RD_FXF_TEXTURED, RD_FXF_ABE, RD_FXF_DST, RD_FXF_DATE};
    for (size_t i = 0; i < sizeof held / sizeof held[0]; i++) {
        alphaCb(&cb);
        cb.mode[0] |= held[i];
        CHECK(rd__const_spec_why(&cb, &kg) == RD_CONST_SPEC_WHY_FLAGS);
    }
    alphaCb(&cb);
    cb.mode[2] = 6u | (1u << 8); /* ATE GREATER */
    CHECK(rd__const_spec_why(&cb, &kg) == RD_CONST_SPEC_WHY_ATEST);
    alphaCb(&cb);
    cb.mode[2] = 0u | (1u << 8); /* ATE NEVER */
    CHECK(rd__const_spec_why(&cb, &kg) == RD_CONST_SPEC_WHY_ATEST);
    /* keys: the whole colour, another entry, a format, a destination read,
     * samples */
    RdPipeKeyInt k = kg;
    k.gs.colorMask = 0xF;
    CHECK(rd__const_spec_why(&cb, &k) == RD_CONST_SPEC_WHY_KEY);
    alphaCb(&cb);
    k = kg;
    k.fs = RD_FS_FX_SPRITE_UINT;
    CHECK(rd__const_spec_why(&cb, &k) == RD_CONST_SPEC_WHY_KEY);
    k = kg;
    k.fs = RD_FS_FX_FRAME;
    CHECK(rd__const_spec_why(&cb, &k) == RD_CONST_SPEC_WHY_KEY);
    k = kg;
    k.colorFmt = (uint8_t)RHI_FMT_RGBA16F;
    CHECK(rd__const_spec_why(&cb, &k) == RD_CONST_SPEC_WHY_KEY);
    k = kg;
    k.dst = 1u;
    CHECK(rd__const_spec_why(&cb, &k) == RD_CONST_SPEC_WHY_KEY);
    k = kg;
    k.gs.msaa = 4;
    CHECK(rd__const_spec_why(&cb, &k) == RD_CONST_SPEC_WHY_KEY);
    /* a depth (the open pass's, attached and unused): the gate takes it */
    k = kg;
    k.depthFmt = (uint8_t)RHI_FMT_D32F_S8;
    CHECK(rd__const_spec_why(&cb, &k) == RD_CONST_SPEC_WHY_NONE);
    for (int w = 0; w < RD_CONST_SPEC_WHY_COUNT; w++) {
        CHECK(rd__const_spec_why_text(w) != NULL && rd__const_spec_why_text(w)[0] != '?');
    }
    CHECK(strcmp(rd__const_spec_why_text(RD_CONST_SPEC_WHY_COUNT), "?") == 0);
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
    const RdPipeKeyInt kg = rd__const_spec_general_key(), ks = rd__const_spec_twin(&kg);
    CHECK(kg.fs == RD_FS_FX_SPRITE && ks.fs == RD_FS_FX_CONST && kg.depthFmt == RHI_FMT_UNKNOWN &&
          kg.colorFmt == RHI_FMT_RGBA8_UNORM && kg.gs.colorMask == 8 && kg.vs == RD_VS_FX_RECT &&
          kg.gs.msaa == 0);
    RdPipeKeyInt kt = ks;
    kt.fs = RD_FS_FX_SPRITE;
    CHECK(memcmp(&kt, &kg, sizeof(kg)) == 0);
    const RhiShader keepSprite = g_rd.fs[RD_FS_FX_SPRITE], keepConst = g_rd.fs[RD_FS_FX_CONST];
    g_rd.fs[RD_FS_FX_SPRITE].id = 0x7F000010u; /* stand-ins: never made */
    /* a set of the general key, the whole colour's key and another entry's */
    static RdPipeKeyInt keys[16];
    keys[0] = kg;
    keys[1] = kg;
    keys[1].gs.colorMask = 0xF;
    keys[2] = kg;
    keys[2].fs = RD_FS_FX_FRAME;
    g_rd.fs[RD_FS_FX_CONST].id = 0;
    CHECK(rd__const_spec_keys(keys, 16, 3, 3) == 3u);
    g_rd.fs[RD_FS_FX_CONST].id = 0x7F000011u;
    const uint32_t n1 = rd__const_spec_keys(keys, 16, 3, 3);
    CHECK(n1 == 4u && keyIn(keys, n1, &ks)); /* the general key's twin alone */
    /* the twin of every alpha-alone key the blur family enumerates where the
     * profile plans the frame-size sprites (rd_fx_plan.c rd__fx_enumerate) */
    static RdPipeKeyInt blur[256];
    const bool keepPlan = g_rd.profile.fxPlan;
    g_rd.profile.fxPlan = true;
    const uint32_t nb = rd__enumerate_reachable_blur(blur, 256, 0);
    uint32_t alone = 0;
    for (uint32_t i = 0; i < nb && i < 256; i++) {
        alone += blur[i].fs == RD_FS_FX_SPRITE && blur[i].gs.colorMask == 8;
    }
    CHECK(nb > 0u && nb < 256u && keyIn(blur, nb, &kg) && alone >= 7u);
    /* rd_const_spec.c's own list of them (keysMade) is rd__fx_enumerate's:
     * its seven keys each found in the set, so seven twins */
    const uint32_t nt = rd__const_spec_keys(blur, 256, nb, nb);
    CHECK(nt == nb + 7u);
    for (uint32_t i = nb; i < nt && i < 256; i++) {
        CHECK(blur[i].fs == RD_FS_FX_CONST && blur[i].gs.colorMask == 8);
    }
    g_rd.profile.fxPlan = keepPlan;
    rd__const_spec_force(0); /* the bench's variant off: no key */
    CHECK(rd__const_spec_keys(keys, 16, 3, 3) == 3u);
    rd__const_spec_force(-1);
    g_rd.fs[RD_FS_FX_SPRITE] = keepSprite;
    g_rd.fs[RD_FS_FX_CONST] = keepConst;
}

static void testPipe(void)
{
    const RdPipeKeyInt kg = rd__const_spec_general_key();
    IcoDrawCB cb;
    alphaCb(&cb);
    RdPipeKeyInt spec;
    const RdPipeKeyInt *use = NULL;
    const RhiPipeline general = {0x55u};
    uint64_t t0 = 0, s0 = 0, t1 = 0, s1 = 0;
    int w = -1;
    rd__const_spec_counts(&t0, &s0, &w);
    /* the whole colour's constant fold: fx_sprite_ps, not counted */
    RdPipeKeyInt kf = kg;
    kf.gs.colorMask = 0xF;
    RhiPipeline p = rd__const_spec_pipe(&cb, &kf, general, &spec, &use);
    rd__const_spec_counts(&t1, &s1, &w);
    CHECK(p.id == general.id && use == &kf && s1 == s0 && t1 == t0);
    /* the alpha alone without the module: counted, kept */
    const RhiShader keepConst = g_rd.fs[RD_FS_FX_CONST];
    g_rd.fs[RD_FS_FX_CONST].id = 0;
    p = rd__const_spec_pipe(&cb, &kg, general, &spec, &use);
    rd__const_spec_counts(&t1, &s1, &w);
    CHECK(p.id == general.id && use == &kg && s1 == s0 + 1u && t1 == t0 &&
          w == RD_CONST_SPEC_WHY_MODULE);
    uint32_t rt = 9u, rs = 9u;
    rd__const_spec_replay(&rt, &rs);
    CHECK(rt == 0u && rs >= 1u);
    g_rd.fs[RD_FS_FX_CONST] = keepConst;
    CHECK(!rd__const_spec_on());
}

/* the loss ladder's rung: a start after a lost one draws fx_sprite_ps */
static void testLossRung(void)
{
    testSetEnv("ICO_LOSS_ROW", "1");
    rd__const_spec_init();
    const char *words = NULL;
    CHECK(!rd__const_spec_on() && rd__const_spec_test_state(&words) == 0);
    static RdPipeKeyInt keys[8];
    const RdPipeKeyInt kg = rd__const_spec_general_key();
    keys[0] = kg;
    const RhiShader keepSprite = g_rd.fs[RD_FS_FX_SPRITE], keepConst = g_rd.fs[RD_FS_FX_CONST];
    g_rd.fs[RD_FS_FX_SPRITE].id = 0x7F000010u;
    g_rd.fs[RD_FS_FX_CONST].id = 0x7F000011u;
    CHECK(rd__const_spec_keys(keys, 8, 1, 1) == 1u); /* no twin in the start-up set */
    IcoDrawCB cb;
    alphaCb(&cb);
    RdPipeKeyInt spec;
    const RdPipeKeyInt *use = NULL;
    const RhiPipeline general = {0x55u};
    const RhiPipeline p = rd__const_spec_pipe(&cb, &kg, general, &spec, &use);
    uint64_t t = 0, s = 0;
    int w = -1;
    rd__const_spec_counts(&t, &s, &w);
    CHECK(p.id == general.id && use == &kg && s == 1u && t == 0u && w == RD_CONST_SPEC_WHY_OFF);
    g_rd.fs[RD_FS_FX_SPRITE] = keepSprite;
    g_rd.fs[RD_FS_FX_CONST] = keepConst;
    testSetEnv("ICO_LOSS_ROW", NULL);
    rd__const_spec_init();
    g_rd.fs[RD_FS_FX_SPRITE].id = 0x7F000010u;
    g_rd.fs[RD_FS_FX_CONST].id = 0x7F000011u;
    CHECK(rd__const_spec_keys(keys, 8, 1, 1) == 2u); /* the next start: asked again */
    g_rd.fs[RD_FS_FX_SPRITE] = keepSprite;
    g_rd.fs[RD_FS_FX_CONST] = keepConst;
}

static void testEnv(void)
{
    CHECK(rd__const_spec_env("") == -1);
    CHECK(rd__const_spec_env("0") == 0);
    CHECK(rd__const_spec_env("1") == 1);
    CHECK(rd__const_spec_env("sabotage") == 2);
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
        printf("rd_const_spec_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_const_spec_test: ok\n");
    return 0;
}
