/* rd_fx_box_test.c: the glow's reduction at fixed taps, its pure parts, no
 * device (port/render/rd_fx_box.c, rd_fx_box.h; port/shaders/box_fixed.hlsli).
 *
 *   rd_fx_box_test
 *
 *   t1  rd__fx_box_taps: the box's most taps an axis at a step (the 9 x 13
 *       window holds steps up to 257 across and 385 down)
 *   t2  rd__fx_box_why: the glow's DrawCB (flags 0x2179, steps 240 x 360,
 *       RGBA32) under fx_plain_ps's key taken; another key, a blend, DATE,
 *       untextured, at 1x, a TEXA format, steps past the window or not the
 *       box refused
 *   t3  rd__fx_box_inside on the self-test's two cases and the Pixel 4 XL's
 *       glow (WORK2 816 x 448 GS at 3.75 x 3.214 with Full pixel's 2.67
 *       columns a side cut, 3040 x 1440 texels, into WORK0 408 x 128): every
 *       texel of the inside has its whole window inside the source and its
 *       TEX0 size, under both of the GPU's roundings of U s (to even, half
 *       away) and either neighbour of the crop's round (a C mirror of
 *       fx_sprite_ps's su and gs_rs_first); the inside holds all but a few
 *       edge columns and rows
 *   t4  rd__fx_box_rest: the inside and the rest tile the scissor, each texel
 *       once, for an inside within, across an edge of, and outside it
 *   t5  the shader's text: box_fixed.hlsli's 9 x 13 window (base (4, 6),
 *       offsets -4 .. 4 by -6 .. 6, 117 taps), common.hlsli's box bounds
 *       (64, 1024) as the C side's */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_fx_box.h"
#include "rd_fx_plain.h"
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

/* the glow's DrawCB as rd_replay.c doBlurSpriteDraw fills it: a destination
 * dw x dh at scale 1 from a source GS frame of 2 dw x 3.5 dh at (sx, sy),
 * sw x sh texels, crop texels cut at its left (Full pixel) */
static void glowCb(IcoDrawCB *cb, uint32_t dw, uint32_t dh, float sx, float sy, uint32_t sw,
                   uint32_t sh, float crop)
{
    memset(cb, 0, sizeof(*cb));
    const int32_t ox = (int32_t)(2048u - (dw >> 1)), oy = (int32_t)(2048u - (dh >> 1));
    cb->col[0] = cb->col[1] = cb->col[2] = cb->col[3] = 128u;
    cb->mode[0] = RD_FXF_TEXTURED | RD_FXF_TCC | RD_FXF_LINEAR | RD_FXF_CLAMP_S | RD_FXF_CLAMP_T |
                  RD_FXF_PABE | RD_FXF_ABOVE1X;
    cb->param[0] = (float)(16 * ox);
    cb->param[1] = (float)(16 * oy);
    cb->param[2] = (float)(16 * ox + 16 * (int32_t)dw);
    cb->param[3] = (float)(16 * oy + 16 * (int32_t)dh);
    cb->uvRect[0] = 8.0f;
    cb->uvRect[1] = 8.0f;
    cb->uvRect[2] = 8.0f + 32.0f * (float)dw;
    cb->uvRect[3] = 8.0f + 56.0f * (float)dh;
    cb->tex[0] = 1024.0f;
    cb->tex[1] = 512.0f;
    cb->tex[2] = (float)sw;
    cb->tex[3] = (float)sh;
    cb->scale[0] = sx;
    cb->scale[1] = sy;
    cb->scale[2] = crop > 0.0f ? crop / (float)sw : 0.0f;
    const uint32_t stx = (uint32_t)(64.0f * sx + 0.5f), sty = (uint32_t)(112.0f * sy + 0.5f);
    cb->scale[3] = (float)(stx * 4096u + sty);
    for (int k = 0; k < 2; k++) {
        const float l = rintf(cb->tex[k] * cb->scale[k]);
        cb->aux1[2 + k] = l >= 1.0f ? (uint32_t)l : 1u;
    }
}

static int32_t fl32(int32_t a)
{
    return a >= 0 ? a / 32 : -((-a + 31) / 32);
}

/* one axis's window at destination texel p as the shader takes it: U, then
 * su = round(float(U) s) - crop16 under a rounding (even or away), the
 * box's first tap; the window first .. first + win - 1 inside [0, asz) and,
 * the crop's k added, [0, lsz) */
static bool windowInside(int32_t org16, int32_t p, int32_t p0, int32_t p1, int32_t uv0, int32_t uv1,
                         float s, int32_t crop16, int32_t step32, int32_t win, int32_t lsz,
                         int32_t asz, bool even)
{
    const int32_t X = org16 + 16 * p;
    const int32_t U = uv0 + (int32_t)(((int64_t)(X - p0) * (uv1 - uv0)) / (p1 - p0));
    const float f = (float)U * s;
    const int32_t su = (int32_t)(even ? rintf(f) : roundf(f)) - crop16;
    const int32_t lo = 2 * su - ((step32 < 1024 ? step32 : 1024) >> 1);
    const int32_t first = fl32(lo), last = first + win - 1, k = crop16 >> 4;
    return first >= 0 && last <= asz - 1 && first + k >= 0 && last + k <= lsz - 1;
}

static void insideHolds(const char *what, const IcoDrawCB *cb, uint32_t dw, uint32_t dh,
                        uint32_t minIn)
{
    const int32_t ox16 = 16 * (int32_t)(2048u - (dw >> 1)),
                  oy16 = 16 * (int32_t)(2048u - (dh >> 1));
    RhiRect in = {0, 0, 0, 0};
    const bool ok = rd__fx_box_inside(cb, ox16, oy16, dw, dh, &in);
    CHECK(ok, "%s: no inside", what);
    if (!ok) {
        return;
    }
    const uint32_t steps = (uint32_t)cb->scale[3];
    int bad = 0;
    for (int crop = 0; crop < 2; crop++) {
        const double c = (double)cb->scale[2] * (double)cb->tex[2] * 16.0;
        const int32_t crop16 = cb->scale[2] != 0.0f ? (int32_t)(crop ? ceil(c) : floor(c)) : 0;
        for (int even = 0; even < 2; even++) {
            for (int32_t x = in.x; x < in.x + (int32_t)in.w; x++) {
                bad += !windowInside(ox16, x, (int32_t)cb->param[0], (int32_t)cb->param[2],
                                     (int32_t)cb->uvRect[0], (int32_t)cb->uvRect[2], cb->scale[0],
                                     crop16, (int32_t)(steps >> 12), RD_FX_BOX_NX,
                                     (int32_t)cb->aux1[2], (int32_t)cb->tex[2], even != 0);
            }
            for (int32_t y = in.y; y < in.y + (int32_t)in.h; y++) {
                bad += !windowInside(oy16, y, (int32_t)cb->param[1], (int32_t)cb->param[3],
                                     (int32_t)cb->uvRect[1], (int32_t)cb->uvRect[3], cb->scale[1],
                                     0, (int32_t)(steps & 4095u), RD_FX_BOX_NY,
                                     (int32_t)cb->aux1[3], (int32_t)cb->tex[3], even != 0);
            }
        }
    }
    CHECK(bad == 0, "%s: %d columns or rows of the inside %ux%u at %d,%d with a window outside",
          what, bad, in.w, in.h, in.x, in.y);
    CHECK(in.w * in.h >= minIn && in.x + (int32_t)in.w <= (int32_t)dw &&
              in.y + (int32_t)in.h <= (int32_t)dh,
          "%s: the inside %ux%u at %d,%d (want at least %u texels within %ux%u)", what, in.w, in.h,
          in.x, in.y, minIn, dw, dh);
}

static void restTiles(const char *what, RhiRect sc, RhiRect in)
{
    RhiRect out[4];
    const uint32_t n = rd__fx_box_rest(sc, in, out);
    int bad = 0;
    for (int32_t y = sc.y; y < sc.y + (int32_t)sc.h; y++) {
        for (int32_t x = sc.x; x < sc.x + (int32_t)sc.w; x++) {
            int hits =
                x >= in.x && y >= in.y && x < in.x + (int32_t)in.w && y < in.y + (int32_t)in.h;
            for (uint32_t k = 0; k < n; k++) {
                hits += x >= out[k].x && y >= out[k].y && x < out[k].x + (int32_t)out[k].w &&
                        y < out[k].y + (int32_t)out[k].h;
            }
            bad += hits != 1;
        }
    }
    for (uint32_t k = 0; k < n; k++) {
        bad += !out[k].w || !out[k].h || out[k].x < sc.x || out[k].y < sc.y ||
               out[k].x + (int32_t)out[k].w > sc.x + (int32_t)sc.w ||
               out[k].y + (int32_t)out[k].h > sc.y + (int32_t)sc.h;
    }
    CHECK(bad == 0, "%s: %d texels not covered once (%u rects)", what, bad, n);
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
    char *b = n > 0 ? (char *)malloc((size_t)n + 1) : NULL;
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
    CHECK(rd__fx_box_taps(240) == 9 && rd__fx_box_taps(257) == 9 && rd__fx_box_taps(258) == 10,
          "taps across: %d %d %d", rd__fx_box_taps(240), rd__fx_box_taps(257),
          rd__fx_box_taps(258));
    CHECK(rd__fx_box_taps(360) == 13 && rd__fx_box_taps(385) == 13 && rd__fx_box_taps(386) == 14,
          "taps down: %d %d %d", rd__fx_box_taps(360), rd__fx_box_taps(385), rd__fx_box_taps(386));
    CHECK(rd__fx_box_taps(4000) == 33, "a box at its widest: %d", rd__fx_box_taps(4000));

    /* t2 */
    RdPipeKeyInt plain;
    memset(&plain, 0, sizeof(plain));
    plain.fs = RD_FS_FX_PLAIN;
    plain.colorFmt = (uint8_t)RHI_FMT_RGBA8_UNORM;
    RdPipeKeyInt general = plain;
    general.fs = RD_FS_FX_SPRITE;
    IcoDrawCB cb;
    glowCb(&cb, 408, 128, 3.75f, 3.21429f, 3040, 1440, 10.0f);
    CHECK(cb.mode[0] == 0x2179u, "the glow's flags 0x%X", cb.mode[0]);
    CHECK((uint32_t)cb.scale[3] == 240u * 4096u + 360u, "the glow's steps %u",
          (uint32_t)cb.scale[3]);
    CHECK(rd__fx_box_why(&cb, &plain) == RD_FX_BOX_WHY_NONE, "the glow's: %d",
          rd__fx_box_why(&cb, &plain));
    CHECK(rd__fx_box_why(&cb, &general) == RD_FX_BOX_WHY_KEY, "fx_sprite_ps's key taken");
    CHECK(rd__fx_box_why(&cb, NULL) == RD_FX_BOX_WHY_KEY, "no key taken");
    RdPipeKeyInt ms = plain;
    ms.gs.msaa = 4;
    CHECK(rd__fx_box_why(&cb, &ms) == RD_FX_BOX_WHY_KEY, "a multisampled key taken");
    static const uint32_t badFlags[] = {RD_FXF_ABE, RD_FXF_DST, RD_FXF_DATE, RD_FXF_FOLD,
                                        RD_FXF_ALPHA_ONLY};
    for (size_t i = 0; i < sizeof(badFlags) / sizeof(badFlags[0]); i++) {
        IcoDrawCB b = cb;
        b.mode[0] |= badFlags[i];
        CHECK(rd__fx_box_why(&b, &plain) == RD_FX_BOX_WHY_FLAGS, "flag 0x%X taken", badFlags[i]);
    }
    {
        IcoDrawCB b = cb;
        b.mode[0] &= ~(uint32_t)RD_FXF_ABOVE1X;
        CHECK(rd__fx_box_why(&b, &plain) == RD_FX_BOX_WHY_FLAGS, "at 1x taken");
        b = cb;
        b.mode[0] &= ~(uint32_t)RD_FXF_TEXTURED;
        CHECK(rd__fx_box_why(&b, &plain) == RD_FX_BOX_WHY_FLAGS, "untextured taken");
        b = cb;
        b.mode[1] = 2u << 8; /* TEXFMT RGB24 */
        CHECK(rd__fx_box_why(&b, &plain) == RD_FX_BOX_WHY_TEXA, "a TEXA format taken");
        b = cb;
        b.scale[3] = (float)(258u * 4096u + 360u);
        CHECK(rd__fx_box_why(&b, &plain) == RD_FX_BOX_WHY_STEPS, "ten taps across taken");
        b.scale[3] = (float)(240u * 4096u + 386u);
        CHECK(rd__fx_box_why(&b, &plain) == RD_FX_BOX_WHY_STEPS, "fourteen taps down taken");
        b.scale[3] = (float)(64u * 4096u + 360u);
        CHECK(rd__fx_box_why(&b, &plain) == RD_FX_BOX_WHY_STEPS, "an axis not the box taken");
        b = cb;
        b.mode[0] |= RD_FXF_FBA | (1u << RD_FXF_TFX_SHIFT);
        CHECK(rd__fx_box_why(&b, &plain) == RD_FX_BOX_WHY_NONE, "FBA with DECAL refused");
    }

    /* t3: the self-test's cases, the Pixel 4 XL's glow with its crop */
    {
        IcoDrawCB a;
        glowCb(&a, 204, 64, 3.75f, 3.214f, 1530, 720, 0.0f);
        insideHolds("self-test p4xl", &a, 204, 64, 196u * 56u);
        glowCb(&a, 96, 56, 2.0f, 2.0f, 384, 392, 0.0f);
        insideHolds("self-test 2x", &a, 96, 56, 88u * 48u);
        insideHolds("the Pixel 4 XL's glow", &cb, 408, 128, 398u * 120u);
        CHECK(cb.scale[2] > 0.0f, "the glow's crop");
        /* a source narrower than the window's reach: no inside */
        glowCb(&a, 8, 8, 3.75f, 3.214f, 10, 10, 0.0f);
        RhiRect in;
        CHECK(!rd__fx_box_inside(&a, 16 * (2048 - 4), 16 * (2048 - 4), 8, 8, &in),
              "a source too small for any window: an inside");
    }

    /* t4 */
    restTiles("within", (RhiRect){0, 0, 40, 30}, (RhiRect){3, 4, 30, 20});
    restTiles("across the right edge", (RhiRect){0, 0, 40, 30}, (RhiRect){10, 0, 50, 30});
    restTiles("outside", (RhiRect){0, 0, 40, 30}, (RhiRect){50, 50, 5, 5});
    restTiles("the whole", (RhiRect){5, 5, 20, 10}, (RhiRect){5, 5, 20, 10});

    /* t5 */
#ifdef ICO_SHADER_SRC_DIR
    {
        char *box = slurp(ICO_SHADER_SRC_DIR "/box_fixed.hlsli");
        char *common = slurp(ICO_SHADER_SRC_DIR "/common.hlsli");
        CHECK(box && common, "the shaders' text not read");
        if (box && common) {
            int taps = 0;
            for (const char *p = box; (p = strstr(p, "GS_BOX_TAP(")) != NULL; p++) {
                taps++;
            }
            /* the macro's definition and its 9 uses in GS_BOX_ROW9 */
            CHECK(taps == 10, "GS_BOX_TAP named %d times (want 10)", taps);
            int rows = 0;
            for (const char *p = box; (p = strstr(p, "GS_BOX_ROW9(")) != NULL; p++) {
                rows++;
            }
            CHECK(rows == 14, "GS_BOX_ROW9 named %d times (want 14: its definition, 13 rows)",
                  rows);
            CHECK(strstr(box, "GS_BOX_TAP(-4, DY, 0)") && strstr(box, "GS_BOX_TAP(4, DY, 8)") &&
                      strstr(box, "GS_BOX_ROW9(-6, 0)") && strstr(box, "GS_BOX_ROW9(6, 12)") &&
                      strstr(box, "#define GS_BOX_9X13_BX 4") &&
                      strstr(box, "#define GS_BOX_9X13_BY 6") &&
                      strstr(box, "#define GS_BOX_9X13_NX 9") &&
                      strstr(box, "#define GS_BOX_9X13_NY 13"),
                  "the 9 x 13 window's offsets and base");
            CHECK(strstr(common, "#define GS_RS_BOX_MIN32 64") &&
                      strstr(common, "#define GS_RS_BOX_MAX32 1024"),
                  "common.hlsli's box bounds");
        }
        free(box);
        free(common);
    }
#endif
    printf("rd_fx_box_test: %s (%d failures)\n", failures ? "FAILED" : "ok", failures);
    return failures ? 1 : 0;
}
