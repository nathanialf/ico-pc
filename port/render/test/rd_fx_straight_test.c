/* rd_fx_straight_test.c: the straight-line entries' pure parts, no device
 * (port/render/rd_fx_straight.c, rd_fx_straight.h; port/shaders/fx_straight.hlsl).
 *
 *   rd_fx_straight_test
 *
 *   t1  ICO_RD_FX_STRAIGHT's words: unset, 0, 1, sabotage
 *   t2  rd__fx_straight_entry_of: fx_blend_ps the aura's; fx_mblur_ps,
 *       fx_mblur_gather_ps, fx_mblur_direct_ps and fx_mblur_forms_ps with its
 *       direct taps the motion blur's; fx_mblur_forms_ps with another word,
 *       fx_sprite_ps, fx_plain_ps none
 *   t3  rd__fx_straight_why: the phone's DrawCBs (rc40: the motion blur's
 *       flags 0x1099, TEXA word 0x100, ALPHA 0x64, FIX 36; the aura's paste
 *       flags 0x1099, ALPHA 0x44) taken, with CLAMP_S, CLAMP_T, PABE and FBA
 *       either way; ABOVE1X, DATE, DECAL, no TCC, another TEXA word, another
 *       register, COLCLAMP off, the aura's alpha test, a source scale of 0
 *       refused
 *   t4  rd__fx_straight_inside on the Pixel 4 XL's motion blur (SCENE 3042 x
 *       1440 at 3.75 x 3.214 with Full pixel's 9 texels cut, DISPLAY 3040 x
 *       1440 read over half its GS rows, REPEAT) and aura paste (FEED128 212
 *       x 128 at scale 1 magnified over the frame), and the self-test's two
 *       cases: every texel of the inside covered by the sprite with both taps
 *       of each axis inside the source and its TEX0 size, under a C mirror of
 *       fx_straight.hlsl's float steps at the divide's result and its two
 *       neighbours, both roundings of round() (to even, half away); the
 *       inside all but a few edge columns and rows
 *   t5  the shader's text: the entries' flags, TEXA words and registers as
 *       the C side's, and no branch keyword in the entries' bodies */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_fx_straight.h"
#include "rd_mblur_forms.h"
#include "rd_replay.h"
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

/* a sprite over a GS frame gw x gh (corners a quarter pixel before pixel 0)
 * reading uv0 .. uv1 of a source of sw x sh texels at (ssx, ssy), TEX0 tw0
 * x th0 */
static void spriteCb(IcoDrawCB *cb, int e, uint32_t gw, uint32_t gh, const float uv[4], uint32_t sw,
                     uint32_t sh, float ssx, float ssy, float tw0, float th0)
{
    memset(cb, 0, sizeof(*cb));
    const int32_t ox = (int32_t)(2048u - (gw >> 1)), oy = (int32_t)(2048u - (gh >> 1));
    cb->col[0] = cb->col[1] = cb->col[2] = cb->col[3] = 128u;
    cb->mode[0] = e == RD_FXS_AURA ? RD_FXS_AURA_FLAGS : RD_FXS_MBLUR_FLAGS;
    cb->mode[1] = e == RD_FXS_AURA ? 0u : RD_FXS_MBLUR_TEXA;
    cb->blend[0] = e == RD_FXS_AURA ? RD_FXS_AURA_REG : RD_FXS_MBLUR_REG;
    cb->blend[1] = 36u;
    cb->blend[2] = 1u;
    cb->param[0] = (float)(16 * ox - 4);
    cb->param[1] = (float)(16 * oy - 4);
    cb->param[2] = (float)(16 * ox - 4 + 16 * (int32_t)gw);
    cb->param[3] = (float)(16 * oy - 4 + 16 * (int32_t)gh);
    memcpy(cb->uvRect, uv, sizeof(cb->uvRect));
    cb->tex[0] = tw0;
    cb->tex[1] = th0;
    cb->tex[2] = (float)sw;
    cb->tex[3] = (float)sh;
    cb->scale[0] = ssx;
    cb->scale[1] = ssy;
    for (int k = 0; k < 2; k++) {
        const float l = rintf(cb->tex[k] * cb->scale[k]);
        cb->aux1[2 + k] = l >= 1.0f ? (uint32_t)l : 1u;
    }
}

static int32_t fl16(int32_t a)
{
    return a >= 0 ? a / 16 : -((-a + 15) / 16);
}

/* fx_straight.hlsl's position, U and taps on one axis for destination texel
 * p, in float as the GPU's steps: the divide's result moved by d ulps, round
 * by mode (0 half away, 1 to even); true when covered and both taps inside */
static bool axisHolds(int32_t p, float origin, float ts, float vpo, int32_t p0, int32_t p1,
                      int32_t uv0, int32_t uv1, float s, int32_t crop16, int32_t lsz, int32_t asz,
                      int d, int mode)
{
    const float fp = (float)p + 0.5f + vpo;
    float fc = fp / ts, fb = (fp - 0.5f) / ts;
    for (int k = 0; k < (d < 0 ? -d : d); k++) {
        fc = nextafterf(fc, d < 0 ? -INFINITY : INFINITY);
        fb = nextafterf(fb, d < 0 ? -INFINITY : INFINITY);
    }
    const int32_t gp = (int32_t)floorf((fc - 0.5f) * 16.0f + 0.5f);
    const int32_t gb = (int32_t)floorf(fb) * 16;
    const float o = origin * 16.0f;
    const int32_t o16 = (int32_t)(mode ? rintf(o) : roundf(o));
    if (o16 + gb < p0 || o16 + gb >= p1) {
        return false;
    }
    const int64_t X = (int64_t)o16 + gp;
    if (X < p0) {
        return false;
    }
    const int64_t u = uv0 + ((X - p0) * (int64_t)(uv1 - uv0)) / (int64_t)(p1 - p0);
    const float us = (float)u * s;
    const int32_t su = (int32_t)(mode ? rintf(us) : roundf(us)) - crop16;
    const int32_t c = fl16(su - 8), kc = fl16(crop16);
    return c >= 0 && c + 1 < asz && c + kc >= 0 && c + 1 + kc < lsz;
}

static void insideHolds(const char *what, int e, const IcoDrawCB *cb, const RdFxsView *v,
                        uint32_t dw, uint32_t dh, uint32_t edge)
{
    RhiRect in;
    if (!rd__fx_straight_inside(e, cb, v, dw, dh, &in)) {
        CHECK(false, "%s: no inside", what);
        return;
    }
    CHECK(in.x >= 0 && in.y >= 0 && (uint32_t)in.x + in.w <= dw && (uint32_t)in.y + in.h <= dh,
          "%s: inside %d,%d %ux%u past the target %ux%u", what, in.x, in.y, in.w, in.h, dw, dh);
    CHECK(in.w + edge >= dw && in.h + edge >= dh,
          "%s: inside %ux%u of %ux%u: more than %u edge texels left", what, in.w, in.h, dw, dh,
          edge);
    const float c = cb->scale[2] * cb->tex[2] * 16.0f;
    const int32_t crops[2] = {(int32_t)roundf(c), (int32_t)rintf(c)};
    int bad = 0;
    for (int axis = 0; axis < 2; axis++) {
        const int32_t a0 = axis ? in.y : in.x, n = (int32_t)(axis ? in.h : in.w);
        for (int32_t p = a0; p < a0 + n && bad < 4; p++) {
            for (int d = -2; d <= 2; d++) {
                for (int mode = 0; mode < 2; mode++) {
                    const bool ok =
                        axis ? axisHolds(p, v->originY, v->sy, 0.0f, (int32_t)cb->param[1],
                                         (int32_t)cb->param[3], (int32_t)cb->uvRect[1],
                                         (int32_t)cb->uvRect[3], cb->scale[1], 0,
                                         (int32_t)cb->aux1[3], (int32_t)cb->tex[3], d, mode)
                             : axisHolds(p, v->originX, v->sx, v->vpo, (int32_t)cb->param[0],
                                         (int32_t)cb->param[2], (int32_t)cb->uvRect[0],
                                         (int32_t)cb->uvRect[2], cb->scale[0], crops[mode],
                                         (int32_t)cb->aux1[2], (int32_t)cb->tex[2], d, mode);
                    if (!ok && bad++ < 4) {
                        CHECK(false, "%s: %s texel %d of the inside fails (ulps %d, round %s)",
                              what, axis ? "row" : "column", p, d, mode ? "even" : "away");
                    }
                }
            }
        }
    }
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
    char *b = n > 0 ? malloc((size_t)n + 1) : NULL;
    if (b && fread(b, 1, (size_t)n, f) != (size_t)n) {
        free(b);
        b = NULL;
    }
    if (b) {
        b[n] = '\0';
    }
    fclose(f);
    return b;
}

int main(void)
{
    /* t1 */
    CHECK(rd__fx_straight_env("") == -1, "unset");
    CHECK(rd__fx_straight_env("0") == 0, "0");
    CHECK(rd__fx_straight_env("1") == 1, "1");
    CHECK(rd__fx_straight_env("sabotage") == 2, "sabotage");

    /* t2 */
    const uint32_t dw = RD_MBF_DIRECT;
    CHECK(rd__fx_straight_entry_of(RD_FS_FX_BLEND, 0u, dw) == RD_FXS_AURA, "fx_blend_ps");
    CHECK(rd__fx_straight_entry_of(RD_FS_FX_MBLUR, 0u, dw) == RD_FXS_MBLUR, "fx_mblur_ps");
    CHECK(rd__fx_straight_entry_of(RD_FS_FX_MBLUR_GATHER, 0u, dw) == RD_FXS_MBLUR, "gather");
    CHECK(rd__fx_straight_entry_of(RD_FS_FX_MB_DIRECT, dw, dw) == RD_FXS_MBLUR, "direct");
    CHECK(rd__fx_straight_entry_of(RD_FS_FX_MBLUR_FORMS, dw, dw) == RD_FXS_MBLUR, "forms direct");
    CHECK(rd__fx_straight_entry_of(RD_FS_FX_MBLUR_FORMS, dw | 2u, dw) == -1, "forms other");
    CHECK(rd__fx_straight_entry_of(RD_FS_FX_SPRITE, 0u, dw) == -1, "fx_sprite_ps");
    CHECK(rd__fx_straight_entry_of(RD_FS_FX_PLAIN, 0u, dw) == -1, "fx_plain_ps");

    /* t3 */
    const float uvM[4] = {4.0f, 4.0f, 4.0f + 16.0f * 816.0f, 4.0f + 16.0f * 224.0f};
    IcoDrawCB m, a, x;
    spriteCb(&m, RD_FXS_MBLUR, 816, 448, uvM, 3040, 1440, 3040.0f / 816.0f, 1440.0f / 224.0f,
             1024.0f, 512.0f);
    CHECK(m.mode[0] == 0x1099u, "the motion blur's flags 0x%X (rc40 0x1099)", m.mode[0]);
    CHECK(rd__fx_straight_why(RD_FXS_MBLUR, &m) == RD_FXS_WHY_NONE, "the motion blur refused");
    const float uvA[4] = {8.0f, 8.0f, 8.0f + 16.0f * 211.0f, 8.0f + 16.0f * 127.0f};
    spriteCb(&a, RD_FXS_AURA, 816, 448, uvA, 212, 128, 1.0f, 1.0f, 256.0f, 128.0f);
    CHECK(rd__fx_straight_why(RD_FXS_AURA, &a) == RD_FXS_WHY_NONE, "the aura's paste refused");
    CHECK(rd__fx_straight_why(RD_FXS_MBLUR, &a) == RD_FXS_WHY_TEXA, "the aura as the blur");
    const uint32_t free4[4] = {RD_FXF_CLAMP_S, RD_FXF_CLAMP_T, RD_FXF_PABE, RD_FXF_FBA};
    for (int k = 0; k < 4; k++) {
        x = m;
        x.mode[0] |= free4[k];
        CHECK(rd__fx_straight_why(RD_FXS_MBLUR, &x) == RD_FXS_WHY_NONE, "free bit %d", k);
    }
    const uint32_t held[4] = {RD_FXF_ABOVE1X, RD_FXF_DATE, 1u << RD_FXF_TFX_SHIFT, RD_FXF_FOLD};
    for (int k = 0; k < 4; k++) {
        x = a;
        x.mode[0] |= held[k];
        CHECK(rd__fx_straight_why(RD_FXS_AURA, &x) == RD_FXS_WHY_FLAGS, "held bit %d", k);
    }
    x = m;
    x.mode[0] &= ~(uint32_t)RD_FXF_TCC;
    CHECK(rd__fx_straight_why(RD_FXS_MBLUR, &x) == RD_FXS_WHY_FLAGS, "no TCC");
    x = m;
    x.mode[1] = (uint32_t)RD_TEXA_7F_81_AEM | (1u << 8);
    CHECK(rd__fx_straight_why(RD_FXS_MBLUR, &x) == RD_FXS_WHY_TEXA, "AEM");
    x = a;
    x.mode[1] = 1u << 8;
    CHECK(rd__fx_straight_why(RD_FXS_AURA, &x) == RD_FXS_WHY_TEXA, "an RGB24 aura");
    x = m;
    x.blend[0] = RD_FXS_AURA_REG;
    CHECK(rd__fx_straight_why(RD_FXS_MBLUR, &x) == RD_FXS_WHY_BLEND, "the blur at 0x44");
    x = a;
    x.blend[2] = 0u;
    CHECK(rd__fx_straight_why(RD_FXS_AURA, &x) == RD_FXS_WHY_BLEND, "COLCLAMP off");
    x = a;
    x.mode[2] = 6u | (1u << 8);
    CHECK(rd__fx_straight_why(RD_FXS_AURA, &x) == RD_FXS_WHY_ATEST, "the aura's alpha test");
    x = m;
    x.scale[1] = 0.0f;
    CHECK(rd__fx_straight_why(RD_FXS_MBLUR, &x) == RD_FXS_WHY_SCALE, "no source scale");

    /* t4: the Pixel 4 XL's SCENE (816 x 448 GS at 3.75 x 3.214 = 3060 x
       1440, Full pixel keeping 3042: 9 texels cut at the left) */
    const RdFxsView p4 = {1640.0f, 1824.0f, 3.75f, 1440.0f / 448.0f, 9.0f};
    insideHolds("p4xl motion blur", RD_FXS_MBLUR, &m, &p4, 3042, 1440, 8);
    insideHolds("p4xl aura paste", RD_FXS_AURA, &a, &p4, 3042, 1440, 8);
    x = m;
    x.mode[0] |= RD_FXF_CLAMP_S | RD_FXF_CLAMP_T;
    x.scale[2] = 2.67f / 3040.0f; /* a source crop: its whole texels both ways */
    insideHolds("p4xl motion blur, a cropped source", RD_FXS_MBLUR, &x, &p4, 3042, 1440, 12);
    /* the self-test's cases (rd_fx_straight.c kCases, fsCb's geometry) */
    const RdFxsView sp = {2048.0f - 102.0f, 2048.0f - 56.0f, 3.75f, 3.214f, 0.0f};
    const RdFxsView s2 = {2048.0f - 48.0f, 2048.0f - 28.0f, 2.0f, 2.0f, 0.0f};
    const float uvS[4] = {4.0f, 4.0f, 4.0f + 16.0f * 204.0f, 4.0f + 16.0f * 56.0f};
    spriteCb(&x, RD_FXS_MBLUR, 204, 112, uvS, 763, 360, 763.0f / 204.0f, 360.0f / 56.0f, 256.0f,
             512.0f);
    insideHolds("self-test p4xl motion blur", RD_FXS_MBLUR, &x, &sp, 765, 360, 8);
    const float uvS2[4] = {4.0f, 4.0f, 4.0f + 16.0f * 96.0f, 4.0f + 16.0f * 28.0f};
    spriteCb(&x, RD_FXS_MBLUR, 96, 56, uvS2, 190, 112, 190.0f / 96.0f, 112.0f / 28.0f, 128.0f,
             512.0f);
    insideHolds("self-test 2x motion blur", RD_FXS_MBLUR, &x, &s2, 192, 112, 8);
    const float uvA2[4] = {8.0f, 8.0f, 16.0f * 51.0f - 8.0f, 16.0f * 28.0f - 8.0f};
    spriteCb(&x, RD_FXS_AURA, 204, 112, uvA2, 51, 28, 1.0f, 1.0f, 64.0f, 32.0f);
    insideHolds("self-test p4xl aura", RD_FXS_AURA, &x, &sp, 765, 360, 24);
    /* at 1x (Original's 624 x 448): the motion blur from DISPLAY's 624 x 224
       and the aura's paste from a quarter of the frame, all but the edges */
    const RdFxsView one = {2048.0f - 312.0f, 2048.0f - 224.0f, 1.0f, 1.0f, 0.0f};
    const float uv1[4] = {4.0f, 4.0f, 4.0f + 16.0f * 624.0f, 4.0f + 16.0f * 224.0f};
    spriteCb(&x, RD_FXS_MBLUR, 624, 448, uv1, 624, 224, 1.0f, 1.0f, 1024.0f, 512.0f);
    insideHolds("1x motion blur", RD_FXS_MBLUR, &x, &one, 624, 448, 4);
    const float uvA1[4] = {8.0f, 8.0f, 16.0f * 156.0f - 8.0f, 16.0f * 112.0f - 8.0f};
    spriteCb(&x, RD_FXS_AURA, 624, 448, uvA1, 156, 112, 1.0f, 1.0f, 256.0f, 128.0f);
    insideHolds("1x aura", RD_FXS_AURA, &x, &one, 624, 448, 12);
    /* below 1x, or a scale not set: no inside */
    const RdFxsView half = {1640.0f, 1824.0f, 0.5f, 1.0f, 0.0f},
                    unset = {1640.0f, 1824.0f, 0, 0, 0};
    RhiRect in;
    CHECK(!rd__fx_straight_inside(RD_FXS_MBLUR, &m, &half, 408, 448, &in), "half taken");
    CHECK(!rd__fx_straight_inside(RD_FXS_MBLUR, &m, &unset, 816, 448, &in), "no scale taken");

    /* t5 */
    char *src = slurp(ICO_SHADER_SRC_DIR "/fx_straight.hlsl");
    CHECK(src != NULL, "fx_straight.hlsl not read");
    if (src) {
        CHECK(strstr(src, "#define FXS_AURA_FLAGS (FXF_TEXTURED | FXF_TCC | FXF_LINEAR | FXF_ABE "
                          "| FXF_DST)") != NULL,
              "FXS_AURA_FLAGS");
        CHECK(strstr(src, "fxs_bilinear(pos, TEXFMT_RGBA32 << 8, 0x44u, FXS_AURA_FLAGS)") != NULL,
              "the aura's words");
        CHECK(strstr(src, "fxs_bilinear(pos, TEXFMT_RGB24 << 8, 0x64u, FXS_MBLUR_FLAGS)") != NULL,
              "the motion blur's words");
        const char *body = strstr(src, "float4 fxs_out(");
        CHECK(body != NULL, "fxs_out");
        for (const char *k = body; k && *k; k++) {
            if ((strncmp(k, " if (", 5) == 0 || strncmp(k, "for (", 5) == 0 ||
                 strncmp(k, "while (", 7) == 0 || strncmp(k, "discard", 7) == 0 ||
                 strncmp(k, " && ", 4) == 0 || strncmp(k, " || ", 4) == 0)) {
                CHECK(false, "a branch keyword in the entries' bodies: %.24s", k);
                break;
            }
        }
        free(src);
    }
    CHECK(RD_FXS_AURA_FLAGS == 0x1099u, "RD_FXS_AURA_FLAGS 0x%X", RD_FXS_AURA_FLAGS);

    printf("rd_fx_straight_test: %s (%d failures)\n", failures ? "FAILED" : "ok", failures);
    return failures ? 1 : 0;
}
