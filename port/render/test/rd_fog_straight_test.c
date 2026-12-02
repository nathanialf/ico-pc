/* rd_fog_straight_test.c: the fog's straight-line entry, its pure parts and
 * a C mirror of its Z against fog_lut_ps's, no device
 * (port/render/rd_fog_straight.c, rd_fog_straight.h;
 * port/shaders/fog_straight.hlsl, fog_lut.hlsl).
 *
 *   rd_fog_straight_test
 *
 *   t1  ICO_RD_FOG_STRAIGHT's words: unset, 0, 1, sabotage
 *   t2  rd__fog_straight_why: the game's fog (ZFog.c: Z GEQUAL, MODULATE
 *       with TCC, PABE 0, LERP As, no alpha test; the phone's D32F_S8 at
 *       PSMZ32's 2^-33, above 1x) taken, with FBA and C1_DST either way;
 *       another key (the buffer path's, the local read's, the per-sample
 *       one, the two-pass build, a destination read, MSAA), Z ALWAYS or
 *       GREATER, D24S8's scale or steps, the reads sabotaged, at 1x, DECAL,
 *       no TCC, PABE, FIX, the premultiplied form, the alpha test refused
 *   t3  the mirror: fog_lut_ps's fog_gs_z, gs_z_to_depth and its GEQUAL
 *       test against the entry's selects (the band's difference at 0 or
 *       above, both forms computed) over depths across the float range,
 *       the top band and sprite Zs past 0xFFFF0000: the same Z and the same
 *       verdict everywhere
 *   t4  the shader's text: one branch (the discard), no alpha test, no
 *       per-draw flag read but FBA */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_fog_straight.h"
#include "rd_nodiscard.h" /* RD_NODUAL_ON, RD_NODUAL_NODISCARD */
#include "rd_onepass.h"   /* RD_NODUAL_ONEPASS */
#include "shader_consts.h"

static int failures;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

#define ZSCALE_32F (1.0f / 8589934592.0f)

/* fog_lut.hlsl fog_gs_z */
static uint32_t gsZ(float d, float scale)
{
    if (scale < 1.5e-10f && d >= 1.0f - 1.0f / 256.0f) {
        return 0xFFFF0000u + (uint32_t)((d - (1.0f - 1.0f / 256.0f)) * 16777216.0f);
    }
    float zf = fminf(fmaxf(d / scale, 0.0f), 4294967040.0f);
    return (uint32_t)zf;
}

/* gs_math.hlsli gs_z_to_depth */
static float zToDepth(uint32_t z, float scale)
{
    if (scale < 1.5e-10f) {
        if (z >= 0xFFFF0000u) {
            return (1.0f - 1.0f / 256.0f) + (float)(z - 0xFFFF0000u) * (1.0f / 16777216.0f);
        }
        return (float)z * scale;
    }
    return 0.0f; /* not the entry's case */
}

/* fog_lut_ps: the Z the table is read at, false where it discards */
static bool lutZ(float d, uint32_t spriteZ, float scale, uint32_t *z)
{
    *z = gsZ(d, scale);
    const float ds = zToDepth(spriteZ, scale);
    if (!(ds >= d)) {
        return false;
    }
    *z = *z < spriteZ ? *z : spriteZ;
    return true;
}

/* fog_straight.hlsl: both forms computed, then the selects */
static bool straightZ(float d, uint32_t spriteZ, float scale, uint32_t *z)
{
    const float band = 1.0f - 1.0f / 256.0f;
    const uint32_t zTop = 0xFFFF0000u + (uint32_t)(fmaxf(d - band, 0.0f) * 16777216.0f);
    const uint32_t zLin = (uint32_t)fminf(fmaxf(d / scale, 0.0f), 4294967040.0f);
    uint32_t zz = d >= band ? zTop : zLin;
    const float dsTop = band + (float)(spriteZ - 0xFFFF0000u) * (1.0f / 16777216.0f);
    const float ds = spriteZ >= 0xFFFF0000u ? dsTop : (float)spriteZ * scale;
    if (!(ds >= d)) {
        return false;
    }
    *z = zz < spriteZ ? zz : spriteZ;
    return true;
}

static char *slurp(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *b = n > 0 ? (char *)malloc((size_t)n + 1u) : NULL;
    if (b && fread(b, 1, (size_t)n, f) != (size_t)n) {
        free(b);
        b = NULL;
    }
    fclose(f);
    if (b) {
        b[n] = '\0';
    }
    return b;
}

static void gameFog(RdPipeKeyInt *k, IcoDrawCB *cb)
{
    memset(k, 0, sizeof(*k));
    k->fs = RD_FS_FOG;
    k->depthFmt = RHI_FMT_UNKNOWN;
    k->dst = RHI_DST_READ_NONE;
    memset(cb, 0, sizeof(*cb));
    cb->mode[0] = (uint32_t)ICO_DF_TEXTURED | (uint32_t)ICO_DF_TCC_RGBA;
    cb->col[0] = 0xFFFFFFu;
    cb->col[1] = RD_ZTST_GEQUAL;
    cb->param[0] = ZSCALE_32F;
    cb->param[1] = 0.0f;
    cb->param[2] = 0.0f;
    cb->param[3] = 1.0f;
    cb->scale[0] = 3.75f;
    cb->scale[1] = 3.214f;
}

int main(void)
{
    /* t1 */
    CHECK(rd__fog_straight_env("") == -1, "empty");
    CHECK(rd__fog_straight_env("0") == 0, "0");
    CHECK(rd__fog_straight_env("1") == 1, "1");
    CHECK(rd__fog_straight_env("sabotage") == 2, "sabotage");

    /* t2 */
    RdPipeKeyInt k;
    IcoDrawCB cb;
    gameFog(&k, &cb);
    CHECK(rd__fog_straight_why(&k, &cb) == RD_FST_WHY_NONE, "the game's fog");
    cb.mode[0] |= (uint32_t)ICO_DF_FBA | (uint32_t)ICO_DF_C1_DST;
    CHECK(rd__fog_straight_why(&k, &cb) == RD_FST_WHY_NONE, "FBA, C1_DST");
    k.depthFmt = RHI_FMT_D32F_S8; /* the fog inside SCENE's pass (rd_fog_early.c) */
    CHECK(rd__fog_straight_why(&k, &cb) == RD_FST_WHY_NONE, "the early fog's key");
    static const uint8_t kOther[] = {RD_FS_FOG_BUFFER, RD_FS_FOG_LOCAL, RD_FS_FOG_MS,
                                     RD_FS_FOG_CRACK};
    for (size_t i = 0; i < sizeof(kOther); i++) {
        gameFog(&k, &cb);
        k.fs = kOther[i];
        CHECK(rd__fog_straight_why(&k, &cb) == RD_FST_WHY_KEY, "another fog entry %zu", i);
    }
    /* the two-pass build's passes (a device without dual-source blending:
       whether fog_straight_ps_nodual is made is the renderer's), the
       one-pass blend's carry; no other build */
    gameFog(&k, &cb);
    k.gs.nodual = RD_NODUAL_ON;
    CHECK(rd__fog_straight_why(&k, &cb) == RD_FST_WHY_NONE, "two-pass build");
    k.gs.nodual = RD_NODUAL_ON | RD_NODUAL_ONEPASS;
    CHECK(rd__fog_straight_why(&k, &cb) == RD_FST_WHY_NONE, "the one-pass carry");
    k.gs.nodual = RD_NODUAL_ON | RD_NODUAL_NODISCARD;
    CHECK(rd__fog_straight_why(&k, &cb) == RD_FST_WHY_KEY, "the discard-free build");
    k.gs.nodual = RD_NODUAL_ONEPASS;
    CHECK(rd__fog_straight_why(&k, &cb) == RD_FST_WHY_KEY, "the one-pass bit alone");
    gameFog(&k, &cb);
    k.dst = RHI_DST_READ_ATTACHMENT;
    CHECK(rd__fog_straight_why(&k, &cb) == RD_FST_WHY_KEY, "destination read");
    gameFog(&k, &cb);
    k.gs.msaa = 4;
    CHECK(rd__fog_straight_why(&k, &cb) == RD_FST_WHY_KEY, "msaa");
    gameFog(&k, &cb);
    cb.col[1] = RD_ZTST_ALWAYS;
    CHECK(rd__fog_straight_why(&k, &cb) == RD_FST_WHY_ZTEST, "always");
    cb.col[1] = RD_ZTST_GREATER;
    CHECK(rd__fog_straight_why(&k, &cb) == RD_FST_WHY_ZTEST, "greater");
    gameFog(&k, &cb);
    cb.param[0] = 1.0f / 4294967296.0f; /* D24S8's scale */
    CHECK(rd__fog_straight_why(&k, &cb) == RD_FST_WHY_DEPTH, "D24S8 scale");
    gameFog(&k, &cb);
    cb.param[1] = 16777215.0f;
    CHECK(rd__fog_straight_why(&k, &cb) == RD_FST_WHY_DEPTH, "24-bit steps");
    gameFog(&k, &cb);
    cb.param[2] = 1.0f;
    CHECK(rd__fog_straight_why(&k, &cb) == RD_FST_WHY_DEPTH, "sabotaged reads");
    gameFog(&k, &cb);
    cb.param[3] = 0.0f;
    CHECK(rd__fog_straight_why(&k, &cb) == RD_FST_WHY_SCALE, "1x");
    gameFog(&k, &cb);
    cb.mode[0] |= (uint32_t)ICO_DF_DECAL;
    CHECK(rd__fog_straight_why(&k, &cb) == RD_FST_WHY_TFX, "decal");
    gameFog(&k, &cb);
    cb.mode[0] &= ~(uint32_t)ICO_DF_TCC_RGBA;
    CHECK(rd__fog_straight_why(&k, &cb) == RD_FST_WHY_TFX, "no tcc");
    static const uint32_t kBlend[] = {ICO_DF_PABE, ICO_DF_FIX_FACTOR, ICO_DF_PREMUL};
    for (size_t i = 0; i < sizeof(kBlend) / sizeof(kBlend[0]); i++) {
        gameFog(&k, &cb);
        cb.mode[0] |= kBlend[i];
        CHECK(rd__fog_straight_why(&k, &cb) == RD_FST_WHY_BLEND, "blend flag %zu", i);
    }
    gameFog(&k, &cb);
    cb.mode[2] = 0x100u | 4u; /* ATE, GEQUAL */
    CHECK(rd__fog_straight_why(&k, &cb) == RD_FST_WHY_ATEST, "alpha test");

    /* t3 */
    uint64_t n = 0, passed = 0, top = 0;
    static const uint32_t kSprite[] = {0xFFFFFFu, 0x00800000u, 0xFFFF0000u, 0xFFFF8000u,
                                       0xFFFFFF00u};
    for (size_t s = 0; s < sizeof(kSprite) / sizeof(kSprite[0]); s++) {
        for (uint32_t i = 0; i < 400000u; i++) {
            /* depths across the float range: whole Z steps, their neighbours,
               the top band and past 1 */
            uint32_t bits = i * 2654435761u;
            float d;
            if (i % 4u == 0u) {
                d = (float)(i * 4099u) * ZSCALE_32F;
            } else if (i % 4u == 1u) {
                d = (1.0f - 1.0f / 256.0f) + (float)(i % 65536u) * (1.0f / 16777216.0f);
            } else if (i % 4u == 2u) {
                d = nextafterf((float)(i * 977u) * ZSCALE_32F, 1.0f);
            } else {
                memcpy(&d, &bits, sizeof(d));
                d = fabsf(d);
                if (!(d <= 1.0f)) {
                    d = 0.0f;
                }
            }
            uint32_t za = 0, zb = 0;
            const bool a = lutZ(d, kSprite[s], ZSCALE_32F, &za);
            const bool b = straightZ(d, kSprite[s], ZSCALE_32F, &zb);
            if (a != b || (a && za != zb)) {
                CHECK(false, "mirror apart: d %a sprite 0x%X: %d 0x%X / %d 0x%X", (double)d,
                      kSprite[s], a, za, b, zb);
                goto mirrorDone;
            }
            n++;
            passed += a;
            top += d >= 1.0f - 1.0f / 256.0f;
        }
    }
mirrorDone:
    printf("mirror: %llu depths, %llu fogged, %llu in the top band\n", (unsigned long long)n,
           (unsigned long long)passed, (unsigned long long)top);
    CHECK(passed > 0 && passed < n && top > 0, "the mirror's cases all ran");

    /* t4 */
    char *src = slurp(ICO_SHADER_SRC_DIR "/fog_straight.hlsl");
    CHECK(src != NULL, "fog_straight.hlsl not read");
    if (src) {
        const char *body = strstr(src, "DualOut fog_straight_ps(FogPSIn i)");
        CHECK(body != NULL, "the entry");
        int ifs = 0;
        for (const char *p = body; p && *p; p++) {
            ifs += strncmp(p, " if (", 5) == 0;
            CHECK(strncmp(p, "gs_alpha_discard", 16) != 0, "an alpha test in the entry");
            CHECK(strncmp(p, " && ", 4) != 0 && strncmp(p, " || ", 4) != 0,
                  "a short circuit in the entry");
            CHECK(strncmp(p, "DF_DECAL", 8) != 0 && strncmp(p, "DF_PABE", 7) != 0 &&
                      strncmp(p, "DF_TCC_RGBA", 11) != 0,
                  "a flag the gate fixes read in the entry");
        }
        CHECK(ifs == 1, "%d ifs in the entry (want the discard's alone)", ifs);
        free(src);
    }

    printf("rd_fog_straight_test: %s (%d failures)\n", failures ? "FAILED" : "ok", failures);
    return failures ? 1 : 0;
}
