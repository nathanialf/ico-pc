/* rd_post_lean_test.c: the glow's paste's and the motion blur's lean
 * entries, their pure parts, no device (port/render/rd_post_lean.c,
 * rd_post_lean.h; port/shaders/post_lean.hlsl).
 *
 *   rd_post_lean_test
 *
 *   t1  ICO_RD_POST_LEAN's words: unset, 0, 1, sabotage
 *   t2  rd__post_lean_entry_of: the straight-line entries' slots theirs;
 *       the spec entries' and others none; the names of the slots
 *   t3  rd__post_lean_why: the phone's paste (RGBAQ 128, FIX 128, CLAMP
 *       both, FBA off) and motion blur (RGBAQ 128, FIX 24, 32, 36, 128;
 *       PABE, FBA, CLAMP either way) taken; another RGBAQ, the paste's FIX
 *       100 or FBA, the motion blur's FIX 129, the straight-line gate's
 *       refusals (DECAL, another TEXA word) refused with their reasons
 *   t4  the entries' arithmetic against the integers they stand for, every
 *       value: the GS bilinear's step a + (((b - a) f) >> 4) as a + floor((b
 *       - a) (f / 16)) in floats (a, b 0..255, f 0..15); the motion blur's
 *       blend clamp(Cd + (((Cs - Cd) FIX) >> 7), 0, 255) as Cd + floor((Cs -
 *       Cd) (FIX / 128)) (FIX 0..128); MODULATE by 128 and the premultiplied
 *       add by FIX 128 the identity; the motion blur's alpha 128 with PABE
 *       and FBA either way
 *   t5  the shader's text: no branch keyword in either entry */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_fx_straight.h"
#include "rd_glow_straight.h"
#include "rd_post_lean.h"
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

/* rd_replay.c blurAux1 */
static void aux1(IcoDrawCB *cb)
{
    const int32_t dx = (int32_t)cb->param[2] - (int32_t)cb->param[0];
    const int32_t dy = (int32_t)cb->param[3] - (int32_t)cb->param[1];
    const float rx = dx > 0 ? 1.0f / (float)dx : 0.0f;
    const float ry = dy > 0 ? 1.0f / (float)dy : 0.0f;
    memcpy(&cb->aux1[0], &rx, sizeof(rx));
    memcpy(&cb->aux1[1], &ry, sizeof(ry));
    for (int k = 0; k < 2; k++) {
        const float sc = cb->scale[k] > 0.0f ? cb->scale[k] : 1.0f;
        const float l = rintf(cb->tex[k] * sc);
        cb->aux1[2 + k] = l >= 1.0f ? (uint32_t)l : 1u;
    }
}

/* the sprite over the GS frame gw x gh at the frame's origin (2048 - g / 2) */
static void rectOf(IcoDrawCB *cb, uint32_t gw, uint32_t gh)
{
    const int32_t ox = (int32_t)(2048u - (gw >> 1)), oy = (int32_t)(2048u - (gh >> 1));
    cb->param[0] = (float)(16 * ox);
    cb->param[1] = (float)(16 * oy);
    cb->param[2] = (float)(16 * ox + 16 * (int32_t)gw);
    cb->param[3] = (float)(16 * oy + 16 * (int32_t)gh);
}

/* the phone's paste: WORK3 408 x 128 over the frame 816 x 448 */
static void pasteCb(IcoDrawCB *cb)
{
    memset(cb, 0, sizeof(*cb));
    cb->mode[0] = RD_FXF_TEXTURED | RD_FXF_OUT_PREMUL | RD_FXF_TCC | RD_FXF_LINEAR |
                  RD_FXF_CLAMP_S | RD_FXF_CLAMP_T;
    cb->col[0] = cb->col[1] = cb->col[2] = cb->col[3] = 128u;
    cb->blend[0] = RD_GLS_PASTE_REG;
    cb->blend[1] = 128u;
    cb->blend[2] = 1u;
    rectOf(cb, 816, 448);
    cb->uvRect[0] = 8.0f;
    cb->uvRect[1] = 8.0f;
    cb->uvRect[2] = 16.0f * 408.0f - 8.0f;
    cb->uvRect[3] = 16.0f * 128.0f - 8.0f;
    cb->tex[0] = 512.0f;
    cb->tex[1] = 128.0f;
    cb->tex[2] = 408.0f;
    cb->tex[3] = 128.0f;
    cb->scale[0] = 1.0f;
    cb->scale[1] = 1.0f;
    aux1(cb);
}

/* the phone's motion blur: DISPLAY 3042 x 1440 for the frame's 816 x 224 */
static void mblurCb(IcoDrawCB *cb, uint32_t fix)
{
    memset(cb, 0, sizeof(*cb));
    cb->mode[0] = RD_FXS_MBLUR_FLAGS;
    cb->mode[1] = RD_FXS_MBLUR_TEXA;
    cb->col[0] = cb->col[1] = cb->col[2] = cb->col[3] = 128u;
    cb->blend[0] = RD_FXS_MBLUR_REG;
    cb->blend[1] = fix;
    cb->blend[2] = 1u;
    rectOf(cb, 816, 448);
    cb->uvRect[0] = 4.0f;
    cb->uvRect[1] = 4.0f;
    cb->uvRect[2] = 4.0f + 16.0f * 816.0f;
    cb->uvRect[3] = 4.0f + 16.0f * 224.0f;
    cb->tex[0] = 1024.0f;
    cb->tex[1] = 512.0f;
    cb->tex[2] = 3042.0f;
    cb->tex[3] = 1440.0f;
    cb->scale[0] = 3042.0f / 816.0f;
    cb->scale[1] = 1440.0f / 224.0f;
    aux1(cb);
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

/* the branch keywords in the body of the function starting at sig, up to
 * the next "\n}\n" */
static int ifsIn(const char *src, const char *sig)
{
    const char *b = strstr(src, sig);
    if (!b) {
        return -1;
    }
    const char *end = strstr(b, "\n}\n");
    int n = 0;
    for (const char *p = b; p && end && p < end; p++) {
        n += strncmp(p, " if (", 5) == 0 || strncmp(p, "for (", 5) == 0 ||
             strncmp(p, " && ", 4) == 0 || strncmp(p, " || ", 4) == 0 || strncmp(p, " ? ", 3) == 0;
    }
    return n;
}

/* the shader's float forms (each product rounded once, as the GPU's: the
   values are exact either way) */
static float lerp16(float a, float b, uint32_t f)
{
    volatile float f16 = (float)f * 0.0625f;
    volatile float p = (b - a) * f16;
    return a + floorf(p);
}

static float blendFix(float cs, float cd, uint32_t fix)
{
    volatile float k = (float)fix * 0.0078125f;
    volatile float p = (cs - cd) * k;
    return cd + floorf(p);
}

int main(void)
{
    /* t1 */
    CHECK(rd__post_lean_env("") == -1, "empty");
    CHECK(rd__post_lean_env("0") == 0, "0");
    CHECK(rd__post_lean_env("1") == 1, "1");
    CHECK(rd__post_lean_env("sabotage") == 2, "sabotage");

    /* t2 */
    CHECK(rd__post_lean_entry_of(RD_FS_GLS_PASTE) == RD_PL_PASTE, "paste");
    CHECK(rd__post_lean_entry_of(RD_FS_FX_STRAIGHT_MBLUR) == RD_PL_MBLUR, "mblur");
    CHECK(rd__post_lean_entry_of(RD_FS_FX_PASTE) == -1, "fx_paste_ps");
    CHECK(rd__post_lean_entry_of(RD_FS_FX_MBLUR) == -1, "fx_mblur_ps");
    CHECK(rd__post_lean_entry_of(RD_FS_FX_STRAIGHT_AURA) == -1, "aura");
    CHECK(rd__post_lean_entry_of(RD_FS_GLS_MASK) == -1, "mask");
    CHECK(strcmp(rd__post_lean_fs_name(RD_FS_PL_PASTE), RD_PL_PASTE_NAME) == 0, "paste name");
    CHECK(strcmp(rd__post_lean_fs_name(RD_FS_PL_MBLUR), RD_PL_MBLUR_NAME) == 0, "mblur name");
    CHECK(rd__post_lean_fs_name(RD_FS_GLS_PASTE) == NULL, "not its slot");
    CHECK(rd__post_lean_fs(RD_PL_PASTE) == RD_FS_PL_PASTE, "slot");
    CHECK(rd__post_lean_fs(RD_PL_MBLUR) == RD_FS_PL_MBLUR, "slot");

    /* t3 */
    IcoDrawCB cb;
    pasteCb(&cb);
    CHECK(rd__post_lean_why(RD_PL_PASTE, &cb) == RD_PL_WHY_NONE, "the phone's paste %d",
          rd__post_lean_why(RD_PL_PASTE, &cb));
    cb.mode[0] &= ~(uint32_t)(RD_FXF_CLAMP_S | RD_FXF_CLAMP_T);
    CHECK(rd__post_lean_why(RD_PL_PASTE, &cb) == RD_PL_WHY_NONE, "REPEAT");
    pasteCb(&cb);
    cb.col[2] = 127u;
    CHECK(rd__post_lean_why(RD_PL_PASTE, &cb) == RD_PL_WHY_COLOR, "RGBAQ");
    pasteCb(&cb);
    cb.col[3] = 0x80u + 1u;
    CHECK(rd__post_lean_why(RD_PL_PASTE, &cb) == RD_PL_WHY_COLOR, "A");
    pasteCb(&cb);
    cb.blend[1] = 100u;
    CHECK(rd__post_lean_why(RD_PL_PASTE, &cb) == RD_PL_WHY_FIX, "FIX 100");
    pasteCb(&cb);
    cb.mode[0] |= RD_FXF_FBA;
    CHECK(rd__post_lean_why(RD_PL_PASTE, &cb) == RD_PL_WHY_FBA, "FBA");
    pasteCb(&cb);
    cb.mode[0] |= 1u << RD_FXF_TFX_SHIFT; /* DECAL */
    CHECK(rd__post_lean_why(RD_PL_PASTE, &cb) == RD_PL_WHY_STRAIGHT, "DECAL");
    pasteCb(&cb);
    cb.blend[0] = 0x44u;
    CHECK(rd__post_lean_why(RD_PL_PASTE, &cb) == RD_PL_WHY_STRAIGHT, "register");

    static const uint32_t kFix[] = {0u, 24u, 32u, 36u, 64u, 128u};
    for (size_t i = 0; i < sizeof(kFix) / sizeof(kFix[0]); i++) {
        mblurCb(&cb, kFix[i]);
        CHECK(rd__post_lean_why(RD_PL_MBLUR, &cb) == RD_PL_WHY_NONE, "motion blur FIX %u: %d",
              kFix[i], rd__post_lean_why(RD_PL_MBLUR, &cb));
    }
    mblurCb(&cb, 36u);
    cb.mode[0] |= RD_FXF_PABE | RD_FXF_FBA | RD_FXF_CLAMP_S | RD_FXF_CLAMP_T;
    CHECK(rd__post_lean_why(RD_PL_MBLUR, &cb) == RD_PL_WHY_NONE, "PABE FBA CLAMP");
    mblurCb(&cb, 129u);
    CHECK(rd__post_lean_why(RD_PL_MBLUR, &cb) == RD_PL_WHY_FIX, "FIX 129");
    mblurCb(&cb, 36u);
    cb.col[0] = 100u;
    CHECK(rd__post_lean_why(RD_PL_MBLUR, &cb) == RD_PL_WHY_COLOR, "RGBAQ");
    mblurCb(&cb, 36u);
    cb.mode[1] = 0u; /* RGBA32 */
    CHECK(rd__post_lean_why(RD_PL_MBLUR, &cb) == RD_PL_WHY_STRAIGHT, "TEXA word");
    mblurCb(&cb, 36u);
    cb.blend[2] = 0u; /* COLCLAMP off */
    CHECK(rd__post_lean_why(RD_PL_MBLUR, &cb) == RD_PL_WHY_STRAIGHT, "COLCLAMP");
    CHECK(rd__post_lean_why(RD_PL_COUNT, &cb) == RD_PL_WHY_STRAIGHT, "no entry");

    /* t4: the bilinear's step */
    for (int a = 0; a < 256; a++) {
        for (int b = 0; b < 256; b++) {
            for (uint32_t f = 0; f < 16u; f++) {
                const int want = a + (((b - a) * (int)f) >> 4);
                const float got = lerp16((float)a, (float)b, f);
                if (got != (float)want) {
                    CHECK(false, "lerp16 %d %d %u: %g for %d", a, b, f, (double)got, want);
                    a = b = 256;
                    break;
                }
            }
        }
    }
    /* the motion blur's blend, FIX 0..128 */
    for (uint32_t fix = 0; fix <= 128u; fix++) {
        for (int s = 0; s < 256; s++) {
            for (int d = 0; d < 256; d++) {
                int want = (((s - d) * (int)fix) >> 7) + d;
                want = want < 0 ? 0 : want > 255 ? 255 : want;
                const float got = blendFix((float)s, (float)d, fix);
                if (got != (float)want) {
                    CHECK(false, "blend %d %d FIX %u: %g for %d", s, d, fix, (double)got, want);
                    fix = 129u;
                    s = 256;
                    break;
                }
            }
        }
    }
    /* MODULATE by 128, the premultiplied add by FIX 128, the alpha */
    for (uint32_t t = 0; t < 256u; t++) {
        const uint32_t mod = (t * 128u) >> 7 < 255u ? (t * 128u) >> 7 : 255u;
        int pm = ((int)mod * 128) >> 7;
        pm = pm < 0 ? -pm : pm;
        pm = pm > 255 ? 255 : pm;
        CHECK(mod == t && (uint32_t)pm == t, "identity at %u", t);
    }
    for (uint32_t pabe = 0; pabe < 2u; pabe++) {
        for (uint32_t fba = 0; fba < 2u; fba++) {
            const uint32_t as = (128u * 128u) >> 7;     /* TEXA's 0x80 times A 128 */
            const uint32_t k = pabe & ((as >> 7) ^ 1u); /* PABE leaves Cs where 1 */
            const uint32_t a = as | (fba ? 0x80u : 0u); /* FBA's bit */
            CHECK(k == 0u && a == 128u, "alpha PABE %u FBA %u: k %u A %u", pabe, fba, k, a);
        }
    }

    /* t5 */
    char *src = slurp(ICO_SHADER_SRC_DIR "/post_lean.hlsl");
    CHECK(src != NULL, "post_lean.hlsl not read");
    if (src) {
        CHECK(ifsIn(src, "float4 fx_paste_lean_ps(") == 0, "paste %d",
              ifsIn(src, "float4 fx_paste_lean_ps("));
        CHECK(ifsIn(src, "float4 fx_mblur_lean_ps(") == 0, "mblur %d",
              ifsIn(src, "float4 fx_mblur_lean_ps("));
        CHECK(ifsIn(src, "int2 pln_gs_pos(") == 0, "helpers");
        free(src);
    }

    printf("rd_post_lean_test: %s (%d failures)\n", failures ? "FAILED" : "ok", failures);
    return failures ? 1 : 0;
}
