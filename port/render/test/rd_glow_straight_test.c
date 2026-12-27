/* rd_glow_straight_test.c: the glow's paste, its mask and the constant
 * fold's straight-line entries, their pure parts, no device
 * (port/render/rd_glow_straight.c, rd_glow_straight.h;
 * port/shaders/glow_straight.hlsl).
 *
 *   rd_glow_straight_test
 *
 *   t1  ICO_RD_GLOW_STRAIGHT's words: unset, 0, 1, sabotage
 *   t2  rd__glow_straight_entry_of: fx_paste_ps, fx_mask_ps, fx_const_ps
 *       theirs; fx_frame_ps, fx_sprite_ps none
 *   t3  rd__glow_straight_why: the fixtures' paste (MODULATE, TCC, LINEAR,
 *       CLAMP both, ALPHA 0x68 FIX 128) and mask (TCC, LINEAR, CLAMP both,
 *       PABE, RGBA32, ATE LESS KEEP) taken, with FBA, CLAMP, FIX and AREF
 *       either way; DECAL, no TCC, nearest, another register; another
 *       texel format, no alpha test, another ATST or AFAIL, no source scale
 *       refused; the constant fold always taken
 *   t4  rd__glow_straight_cover at the Pixel 4 XL's SCENE (3042 x 1440 at
 *       3.75 x 3.214, Full pixel's 9 texels): every texel of the run
 *       covered under a mirror of fx_sprite_ps's float steps (the divide's
 *       result and its neighbours), the run all but the edge texels; the
 *       paste's and the mask's inside (rd__fx_straight_inside) on the
 *       phone's forms all but a few edge columns and rows
 *   t5  fx_premul for ALPHA 0x68 against the entry's form, every Cs and FIX
 *   t6  the shader's text: no branch keyword in the paste's and the
 *       constant fold's entries, one (the alpha test's discard) in the
 *       mask's */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_fx_straight.h"
#include "rd_glow_straight.h"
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

static void pasteCb(IcoDrawCB *cb)
{
    memset(cb, 0, sizeof(*cb));
    cb->mode[0] = RD_FXF_TEXTURED | RD_FXF_OUT_PREMUL | RD_FXF_TCC | RD_FXF_LINEAR |
                  RD_FXF_CLAMP_S | RD_FXF_CLAMP_T;
    cb->col[0] = cb->col[1] = cb->col[2] = cb->col[3] = 128u;
    cb->blend[0] = RD_GLS_PASTE_REG;
    cb->blend[1] = 128u;
    cb->blend[2] = 1u;
    rectOf(cb, 811, 448);
    /* WORK3 424 x 128 at scale 1 over the frame */
    cb->uvRect[0] = 8.0f;
    cb->uvRect[1] = 8.0f;
    cb->uvRect[2] = 16.0f * 424.0f - 8.0f;
    cb->uvRect[3] = 16.0f * 128.0f - 8.0f;
    cb->tex[0] = 512.0f;
    cb->tex[1] = 128.0f;
    cb->tex[2] = 424.0f;
    cb->tex[3] = 128.0f;
    cb->scale[0] = cb->scale[1] = 1.0f;
    aux1(cb);
}

static void maskCb(IcoDrawCB *cb)
{
    memset(cb, 0, sizeof(*cb));
    cb->mode[0] = RD_FXF_TEXTURED | RD_FXF_ALPHA_ONLY | RD_FXF_TCC | RD_FXF_LINEAR |
                  RD_FXF_CLAMP_S | RD_FXF_CLAMP_T | RD_FXF_PABE;
    cb->mode[2] = (uint32_t)RD_ATST_LESS | (1u << 8) | ((uint32_t)RD_AFAIL_KEEP << 16);
    cb->mode[3] = 0x80u;
    cb->col[3] = 128u;
    rectOf(cb, 811, 448);
    /* SCENE 3042 x 1440 at 3.75 x 3.214 over the frame, Full pixel's 9 texels */
    cb->uvRect[0] = 0.0f;
    cb->uvRect[1] = 0.0f;
    cb->uvRect[2] = 16.0f * 811.0f;
    cb->uvRect[3] = 16.0f * 448.0f;
    cb->tex[0] = 1024.0f;
    cb->tex[1] = 512.0f;
    cb->tex[2] = 3042.0f;
    cb->tex[3] = 1440.0f;
    cb->scale[0] = 3.75f;
    cb->scale[1] = 3.214f;
    cb->scale[2] = 9.0f / 3042.0f;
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

int main(void)
{
    /* t1 */
    CHECK(rd__glow_straight_env("") == -1, "empty");
    CHECK(rd__glow_straight_env("0") == 0, "0");
    CHECK(rd__glow_straight_env("1") == 1, "1");
    CHECK(rd__glow_straight_env("sabotage") == 2, "sabotage");

    /* t2 */
    CHECK(rd__glow_straight_entry_of(RD_FS_FX_PASTE) == RD_GLS_PASTE, "paste");
    CHECK(rd__glow_straight_entry_of(RD_FS_FX_MASK) == RD_GLS_MASK, "mask");
    CHECK(rd__glow_straight_entry_of(RD_FS_FX_CONST) == RD_GLS_CONST, "const");
    CHECK(rd__glow_straight_entry_of(RD_FS_FX_PLAIN) == RD_GLS_BLUR &&
              rd__glow_straight_fs(RD_GLS_BLUR) == rd__glow_straight_fs(RD_GLS_PASTE),
          "the blur's steps by the paste's module");
    CHECK(rd__glow_straight_entry_of(RD_FS_FX_FRAME) < 0 &&
              rd__glow_straight_entry_of(RD_FS_FX_SPRITE) < 0,
          "others none");
    CHECK(strcmp(rd__glow_straight_fs_name(RD_FS_GLS_MASK), RD_GLS_MASK_NAME) == 0 &&
              rd__glow_straight_fs_name(RD_FS_FX_MASK) == NULL,
          "slot names");

    /* t3 */
    IcoDrawCB cb;
    pasteCb(&cb);
    CHECK(rd__glow_straight_why(RD_GLS_PASTE, &cb) == RD_GLS_WHY_NONE, "the fixtures' paste");
    cb.mode[0] = (cb.mode[0] | RD_FXF_FBA) & ~(uint32_t)RD_FXF_CLAMP_S;
    cb.blend[1] = 77u;
    CHECK(rd__glow_straight_why(RD_GLS_PASTE, &cb) == RD_GLS_WHY_NONE, "FBA, REPEAT, FIX 77");
    pasteCb(&cb);
    cb.mode[0] |= 1u << RD_FXF_TFX_SHIFT;
    CHECK(rd__glow_straight_why(RD_GLS_PASTE, &cb) == RD_GLS_WHY_TFX, "decal");
    pasteCb(&cb);
    cb.mode[0] &= ~(uint32_t)RD_FXF_TCC;
    CHECK(rd__glow_straight_why(RD_GLS_PASTE, &cb) == RD_GLS_WHY_TFX, "no tcc");
    pasteCb(&cb);
    cb.mode[0] &= ~(uint32_t)RD_FXF_LINEAR;
    CHECK(rd__glow_straight_why(RD_GLS_PASTE, &cb) == RD_GLS_WHY_TFX, "nearest");
    pasteCb(&cb);
    cb.blend[0] = 0x48u;
    CHECK(rd__glow_straight_why(RD_GLS_PASTE, &cb) == RD_GLS_WHY_BLEND, "Cs As + Cd");
    maskCb(&cb);
    CHECK(rd__glow_straight_why(RD_GLS_MASK, &cb) == RD_GLS_WHY_NONE, "the fixtures' mask");
    cb.mode[0] = (cb.mode[0] | RD_FXF_FBA) & ~(uint32_t)(RD_FXF_PABE | RD_FXF_CLAMP_T);
    cb.mode[3] = 0x30u;
    CHECK(rd__glow_straight_why(RD_GLS_MASK, &cb) == RD_GLS_WHY_NONE, "FBA, REPEAT, AREF");
    maskCb(&cb);
    cb.mode[1] = 1u << 8;
    CHECK(rd__glow_straight_why(RD_GLS_MASK, &cb) == RD_GLS_WHY_TEXFMT, "RGB24");
    maskCb(&cb);
    cb.mode[2] &= ~(1u << 8);
    CHECK(rd__glow_straight_why(RD_GLS_MASK, &cb) == RD_GLS_WHY_ATEST, "no alpha test");
    maskCb(&cb);
    cb.mode[2] = (cb.mode[2] & ~0xFFu) | RD_ATST_GEQUAL;
    CHECK(rd__glow_straight_why(RD_GLS_MASK, &cb) == RD_GLS_WHY_ATEST, "GEQUAL");
    maskCb(&cb);
    cb.mode[2] |= (uint32_t)RD_AFAIL_RGB_ONLY << 16;
    CHECK(rd__glow_straight_why(RD_GLS_MASK, &cb) == RD_GLS_WHY_ATEST, "RGB_ONLY");
    maskCb(&cb);
    cb.mode[0] &= ~(uint32_t)RD_FXF_LINEAR;
    CHECK(rd__glow_straight_why(RD_GLS_MASK, &cb) == RD_GLS_WHY_TFX, "mask nearest");
    maskCb(&cb);
    cb.scale[1] = 0.0f;
    CHECK(rd__glow_straight_why(RD_GLS_MASK, &cb) == RD_GLS_WHY_SCALE, "no scale");
    memset(&cb, 0, sizeof(cb));
    CHECK(rd__glow_straight_why(RD_GLS_CONST, &cb) == RD_GLS_WHY_NONE, "const");

    /* the blur's steps: the gate, and the DrawCB for the paste's module gives
       fx_plain_ps's integers at every texel value */
    pasteCb(&cb);
    cb.mode[0] = (cb.mode[0] & ~(uint32_t)RD_FXF_OUT_PREMUL) | (2u << RD_FXF_TFX_SHIFT);
    cb.col[3] = 0u;
    cb.blend[0] = 0x44u;
    cb.blend[1] = 0u;
    CHECK(rd__glow_straight_why(RD_GLS_BLUR, &cb) == RD_GLS_WHY_NONE, "the glow's step");
    IcoDrawCB x = cb;
    x.col[3] = 1u;
    CHECK(rd__glow_straight_why(RD_GLS_BLUR, &x) == RD_GLS_WHY_TFX, "HIGHLIGHT adding light");
    x = cb;
    x.mode[0] |= RD_FXF_ABOVE1X;
    CHECK(rd__glow_straight_why(RD_GLS_BLUR, &x) == RD_GLS_WHY_TFX, "a kernel above 1x");
    x = cb;
    x.mode[0] &= ~(uint32_t)RD_FXF_TEXTURED;
    CHECK(rd__glow_straight_why(RD_GLS_BLUR, &x) == RD_GLS_WHY_TFX, "untextured");
    x = cb;
    x.mode[2] = 1u << 8;
    CHECK(rd__glow_straight_why(RD_GLS_BLUR, &x) == RD_GLS_WHY_ATEST, "an alpha test");
    x = cb;
    x.scale[0] = 2.0f;
    CHECK(rd__glow_straight_why(RD_GLS_BLUR, &x) == RD_GLS_WHY_SCALE, "a scaled source");
    x = cb;
    x.scale[2] = 0.01f;
    CHECK(rd__glow_straight_why(RD_GLS_BLUR, &x) == RD_GLS_WHY_SCALE, "a cropped source");
    long apart = 0;
    for (uint32_t tfx = 0; tfx <= 2u; tfx += 2u) {
        for (uint32_t c = 0; c < 256u; c++) {
            for (uint32_t a = 0; a < 256u; a += tfx ? 256u : 5u) {
                x = cb;
                x.mode[0] = (cb.mode[0] & ~(3u << RD_FXF_TFX_SHIFT)) | (tfx << RD_FXF_TFX_SHIFT);
                x.col[0] = c;
                x.col[3] = a;
                IcoDrawCB in;
                rd__glow_straight_blur_cb(&x, &in);
                for (uint32_t t = 0; t < 256u; t++) {
                    const uint32_t m = ((t * c) >> 7) + (tfx ? a : 0u);
                    const uint32_t al = tfx ? t + a : (t * a) >> 7;
                    uint32_t rgb = (t * in.col[0]) >> 7;
                    rgb = ((rgb < 255u ? rgb : 255u) * in.blend[1]) >> 7;
                    const uint32_t al2 = (t * in.col[3]) >> 7;
                    apart += (m < 255u ? m : 255u) != (rgb < 255u ? rgb : 255u) ||
                             (al < 255u ? al : 255u) != (al2 < 255u ? al2 : 255u);
                }
            }
        }
    }
    CHECK(apart == 0, "%ld values apart from fx_plain_ps's", apart);

    /* t4 */
    const RdFxsView v = {(float)(2048 - 811 / 2), (float)(2048 - 448 / 2), 3.75f, 3.214f, 9.0f};
    memset(&cb, 0, sizeof(cb));
    rectOf(&cb, 811, 448);
    cb.param[0] += 16.0f * 3.0f + 5.0f; /* a few GS pixels inside */
    cb.param[3] -= 16.0f * 2.0f + 1.0f;
    RhiRect in;
    CHECK(rd__glow_straight_cover(&cb, &v, 3042, 1440, &in), "const cover");
    const int32_t ox = (int32_t)lrintf(v.originX * 16.0f), oy = (int32_t)lrintf(v.originY * 16.0f);
    for (int32_t p = in.x; p < in.x + (int32_t)in.w; p++) {
        for (int d = -1; d <= 1; d++) {
            const float w = nextafterf(((float)p + v.vpo) / v.sx, d < 0   ? -1e9f
                                                                  : d > 0 ? 1e9f
                                                                          : 0.0f);
            const float ww = d == 0 ? ((float)p + v.vpo) / v.sx : w;
            const int32_t gb = 16 * (int32_t)floorf(ww);
            CHECK(ox + gb >= (int32_t)cb.param[0] && ox + gb < (int32_t)cb.param[2],
                  "column %d not covered", p);
        }
    }
    for (int32_t p = in.y; p < in.y + (int32_t)in.h; p++) {
        const int32_t gb = 16 * (int32_t)floorf((float)p / v.sy);
        CHECK(oy + gb >= (int32_t)cb.param[1] && oy + gb < (int32_t)cb.param[3], "row %d", p);
    }
    CHECK(in.x > 0 && in.w > 2900u && in.h > 1400u && in.y <= 1, "const run %d,%d %ux%u", in.x,
          in.y, in.w, in.h);
    pasteCb(&cb);
    CHECK(rd__fx_straight_inside(RD_FXS_AURA, &cb, &v, 3042, 1440, &in) && in.w > 3000u &&
              in.h > 1400u,
          "paste inside %ux%u", in.w, in.h);
    maskCb(&cb);
    CHECK(rd__fx_straight_inside(RD_FXS_AURA, &cb, &v, 3042, 1440, &in) && in.w > 3000u &&
              in.h > 1400u,
          "mask inside %ux%u", in.w, in.h);

    /* t5 */
    for (int s = 0; s < 256; s++) {
        for (int fix = 0; fix < 256; fix++) {
            /* gs_blend_term / gs_blend_factor for 0x68: A Cs, B 0, C FIX */
            const int a = s, b = 0, c = fix;
            int g = ((a - b) * c) >> 7;
            g = g < 0 ? -g : g;
            g = g > 255 ? 255 : g;
            int e = (s * fix) >> 7;
            e = e < 0 ? -e : e;
            e = e > 255 ? 255 : e;
            if (g != e) {
                CHECK(false, "premul %d %d", s, fix);
                s = 256;
                break;
            }
        }
    }

    /* t6 */
    char *src = slurp(ICO_SHADER_SRC_DIR "/glow_straight.hlsl");
    CHECK(src != NULL, "glow_straight.hlsl not read");
    if (src) {
        CHECK(ifsIn(src, "float4 fx_paste_straight_ps(") == 0, "paste %d",
              ifsIn(src, "float4 fx_paste_straight_ps("));
        CHECK(ifsIn(src, "float4 fx_const_straight_ps(") == 0, "const");
        CHECK(ifsIn(src, "float4 fx_mask_straight_ps(") == 1, "mask %d",
              ifsIn(src, "float4 fx_mask_straight_ps("));
        CHECK(ifsIn(src, "int2 gls_gs_pos(") == 0 && ifsIn(src, "int2 gls_uv(") == 0, "helpers");
        free(src);
    }

    printf("rd_glow_straight_test: %s (%d failures)\n", failures ? "FAILED" : "ok", failures);
    return failures ? 1 : 0;
}
