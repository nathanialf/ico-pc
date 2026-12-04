/* rd_aura_lerp_test: the aura's moved paste by its own entry on the CPU
 * (port/render/rd_aura_lerp.h; aura_lerp.hlsl's fx_aura_lerp_ps and
 * fx_sprite.hlsl's fx_frame_ps on that sprite written out in C, the GS
 * arithmetic from gs_math.hlsli itself):
 *   - every output the reference's (the coverage's discard, U and V by
 *     gs_div_trunc_rcp, fx_sprite_texel's LINEAR or nearest branch with
 *     fx_axis under CLAMP or REPEAT, a Full pixel crop and TEX0 sizes, TEXA,
 *     fx_tfx, fx_sprite_out's alpha test and As factor) wherever the gate
 *     (rd__aura_lerp_why) takes the sprite: the phone's sprite at its
 *     geometry, texel by texel over a grid of SCENE, and random sizes,
 *     scales, UVs before and past the texture, TEX0 sizes short of it and
 *     past it, colours and random sources;
 *   - the gate on the phone's DrawCB (taken) and its refusals, each counted
 *     by its reason: another key, REPEAT, the nearest texel, DECAL, no TCC,
 *     untextured, a blend in the shader, FBA, an RGB24 source, an alpha
 *     test, a crop, a size under one texel; and each refused form but the
 *     key's, FBA's (fx_sprite_out's As factor returns before FBA is read) and
 *     the size's shown to give another output somewhere, so the gate is
 *     needed;
 *   - rd__aura_lerp_seen: the As factor alone;
 *   - aura_lerp.hlsl holds the reference's statements and no loop. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_aura_lerp.h"
#include "shader_consts.h"

/* gs_math.hlsli as C (its own test's shim), after every other header */
#include "test/hlsl_shim.h"
/* clang-format off */
#include "gs_math.hlsli"
/* clang-format on */

static int s_fails;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            s_fails++;                                                                             \
        }                                                                                          \
    } while (0)

#define SRC_MAX_W 300
#define SRC_MAX_H 160

static uint8_t s_src[SRC_MAX_H][SRC_MAX_W][4];
static int s_sw, s_sh;

static uint32_t s_rng = 0x2F6B1E3Du;

static uint32_t rnd(void)
{
    s_rng ^= s_rng << 13;
    s_rng ^= s_rng >> 17;
    s_rng ^= s_rng << 5;
    return s_rng;
}

static void fillSource(int w, int h, int kind)
{
    s_sw = w;
    s_sh = h;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            for (int c = 0; c < 4; c++) {
                uint8_t v = (uint8_t)(rnd() >> 24);
                if (kind == 1 && c == 3) {
                    v = (uint8_t)((x + y) % 3 == 0 ? 0 : v); /* alpha 0 in places */
                } else if (kind == 2) {
                    v = (uint8_t)(x == 0 || y == 0 || x == w - 1 || y == h - 1 ? 255 : v >> 3);
                }
                s_src[y][x][c] = v;
            }
        }
    }
}

/* the texel the GPU's fx_load returns: floor(k / 255 * 255 + 0.5) = k */
static void load(int x, int y, uint32_t t[4])
{
    for (int c = 0; c < 4; c++) {
        t[c] = s_src[y][x][c];
    }
}

/* the frame the destination is drawn in (FrameCB): its origin and scale */
typedef struct Frame {
    float ox, oy; /* g_origin.xy, GS pixels */
    float sx, sy; /* g_z.yz */
} Frame;

/* fx_sprite.hlsl fx_pixel_gs (fx_sprite_ps's first lines; g_vpo.z 0) */
static void pixelGs(const Frame *f, int px, int py, int gp[2], int gb[2])
{
    const float ts[2] = {f->sx > 0.0f ? f->sx : 1.0f, f->sy > 0.0f ? f->sy : 1.0f};
    const float fp[2] = {(float)px + 0.5f, (float)py + 0.5f};
    float fb[2] = {fp[0] - 0.5f, fp[1] - 0.5f}, fc[2] = {fp[0], fp[1]};
    if (ts[0] != 1.0f || ts[1] != 1.0f) {
        for (int k = 0; k < 2; k++) {
            fb[k] = fb[k] / ts[k];
            fc[k] = fc[k] / ts[k];
        }
    }
    const int o[2] = {(int)rintf(f->ox * 16.0f), (int)rintf(f->oy * 16.0f)};
    for (int k = 0; k < 2; k++) {
        gb[k] = o[k] + (int)floorf(fb[k]) * 16;
        gp[k] = o[k] + (int)floorf((fc[k] - 0.5f) * 16.0f + 0.5f);
    }
}

static float rcpOf(const IcoDrawCB *cb, int k)
{
    float r;
    memcpy(&r, &cb->aux1[k], sizeof(r));
    return r;
}

/* fx_src_crop16 (fx_frame_ps's build) */
static int crop16(const IcoDrawCB *cb)
{
    return cb->scale[2] != 0.0f ? (int)rintf(cb->scale[2] * cb->tex[2] * 16.0f) : 0;
}

/* fx_sprite_su, fx_sprite_sv */
static int spriteU(const IcoDrawCB *cb, int X)
{
    const int x0 = (int)cb->param[0], x1 = (int)cb->param[2];
    const int u0 = (int)cb->uvRect[0], u1 = (int)cb->uvRect[2];
    const int u = u0 + gs_div_trunc_rcp((X - x0) * (u1 - u0), x1 - x0, rcpOf(cb, 0));
    const float ss = cb->scale[0] > 0.0f ? cb->scale[0] : 1.0f;
    return (int)rintf((float)u * ss) - crop16(cb);
}

static int spriteV(const IcoDrawCB *cb, int Y)
{
    const int y0 = (int)cb->param[1], y1 = (int)cb->param[3];
    const int v0 = (int)cb->uvRect[1], v1 = (int)cb->uvRect[3];
    const int v = v0 + gs_div_trunc_rcp((Y - y0) * (v1 - v0), y1 - y0, rcpOf(cb, 1));
    const float ss = cb->scale[1] > 0.0f ? cb->scale[1] : 1.0f;
    return (int)rintf((float)v * ss);
}

/* a pixel's output: discarded, or the integer words the shader turns into
   its float4 (the same conversion in both entries) */
typedef struct Out {
    int discard;
    uint32_t c[4];
} Out;

static int covered(const IcoDrawCB *cb, const int gb[2])
{
    return !(gb[0] < (int)cb->param[0] || gb[0] >= (int)cb->param[2] || gb[1] < (int)cb->param[1] ||
             gb[1] >= (int)cb->param[3]);
}

/* fx_sprite.hlsl fx_axis */
static int axis(int c, int clampAxis, int lsz, int asz, int k)
{
    c += k;
    c = clampAxis ? clamp(c, 0, lsz - 1) : gs_wrap_repeat(c, lsz);
    return clamp(c - k, 0, asz - 1);
}

static void texelAt(const IcoDrawCB *cb, int x, int y, uint32_t t[4])
{
    load(x, y, t);
    const uint32_t fmt = cb->mode[1] >> 8;
    if (fmt != (uint32_t)ICO_TEXFMT_RGBA32) {
        t[3] = gs_texa_alpha(t[0], t[1], t[2], t[3], cb->mode[1] & 0xFFu, fmt);
    }
}

static uint32_t lerp16(uint32_t a, uint32_t b, uint32_t f)
{
    const int ia = (int)a, ib = (int)b;
    return (uint32_t)(ia + (((ib - ia) * (int)f) >> 4));
}

static void bilerp(const uint32_t a[4], const uint32_t b[4], const uint32_t c[4],
                   const uint32_t d[4], uint32_t fu, uint32_t fv, uint32_t t[4])
{
    for (int k = 0; k < 4; k++) {
        t[k] = lerp16(lerp16(a[k], b[k], fu), lerp16(c[k], d[k], fu), fv);
    }
}

/* fx_frame_ps (fx_sprite_ps, ICO_FX_FRAME) on the sprite: no ABOVE1X, no
   destination read, DATE, blend, OUT_PREMUL, ALPHA_ONLY or GLOW forms (the
   test's DrawCBs set none); a sprite without FXF_AS_FACTOR returns its
   colour with FBA's bit (its blend off) */
static Out refPixel(const IcoDrawCB *cb, const Frame *f, int px, int py)
{
    Out o;
    memset(&o, 0, sizeof(o));
    const uint32_t fl = cb->mode[0];
    int gp[2], gb[2];
    pixelGs(f, px, py, gp, gb);
    if (!covered(cb, gb)) {
        o.discard = 1;
        return o;
    }
    uint32_t col[4] = {cb->col[0], cb->col[1], cb->col[2], cb->col[3]};
    if (fl & (uint32_t)RD_FXF_TEXTURED) {
        const int su = spriteU(cb, gp[0]), sv = spriteV(cb, gp[1]);
        const int k = crop16(cb) >> 4;
        const int cs = (fl & (uint32_t)RD_FXF_CLAMP_S) != 0u,
                  ct = (fl & (uint32_t)RD_FXF_CLAMP_T) != 0u;
        const int lx = (int)cb->aux1[2], ly = (int)cb->aux1[3];
        const int ax = (int)cb->tex[2], ay = (int)cb->tex[3];
        uint32_t t[4];
        if (fl & (uint32_t)RD_FXF_LINEAR) {
            const int uu = su - 8, vv = sv - 8;
            const int x0 = axis(uu >> 4, cs, lx, ax, k), x1 = axis((uu >> 4) + 1, cs, lx, ax, k);
            const int y0 = axis(vv >> 4, ct, ly, ay, 0), y1 = axis((vv >> 4) + 1, ct, ly, ay, 0);
            uint32_t a[4], b[4], c[4], d[4];
            texelAt(cb, x0, y0, a);
            texelAt(cb, x1, y0, b);
            texelAt(cb, x0, y1, c);
            texelAt(cb, x1, y1, d);
            bilerp(a, b, c, d, (uint32_t)(uu & 15), (uint32_t)(vv & 15), t);
        } else {
            texelAt(cb, axis(su >> 4, cs, lx, ax, k), axis(sv >> 4, ct, ly, ay, 0), t);
        }
        /* fx_tfx */
        const uint32_t tfx = (fl >> RD_FXF_TFX_SHIFT) & 3u;
        const int tcc = (fl & (uint32_t)RD_FXF_TCC) != 0u;
        uint32_t r[4];
        if (tfx == 1u) {
            r[0] = t[0];
            r[1] = t[1];
            r[2] = t[2];
            r[3] = tcc ? t[3] : col[3];
        } else {
            for (int q = 0; q < 3; q++) {
                r[q] = min((t[q] * col[q]) >> 7, 255u);
                if (tfx >= 2u) {
                    r[q] = min(r[q] + col[3], 255u);
                }
            }
            r[3] = !tcc        ? col[3]
                   : tfx == 0u ? min((t[3] * col[3]) >> 7, 255u)
                   : tfx == 2u ? min(t[3] + col[3], 255u)
                               : t[3];
        }
        memcpy(col, r, sizeof(col));
    }
    /* fx_sprite_out: the alpha test (KEEP and ZB_ONLY discard; RGB_ONLY keeps
       the destination's alpha, which the As factor never reads) */
    const int ate = ((cb->mode[2] >> 8) & 1u) != 0u;
    if (ate && !gs_alpha_pass(cb->mode[2] & 0xFFu, cb->mode[3], col[3])) {
        const uint32_t afail = (cb->mode[2] >> 16) & 3u;
        if (afail == 0u || afail == 2u) {
            o.discard = 1;
            return o;
        }
    }
    if (fl & (uint32_t)RD_FXF_AS_FACTOR) {
        const uint32_t a = min(col[3], 128u);
        o.c[0] = (col[0] * a) >> 7;
        o.c[1] = (col[1] * a) >> 7;
        o.c[2] = (col[2] * a) >> 7;
        o.c[3] = a;
        return o;
    }
    memcpy(o.c, col, sizeof(o.c));
    o.c[3] |= (fl & (uint32_t)RD_FXF_FBA) != 0u ? 0x80u : 0u;
    o.c[3] += 1000u; /* another output form: never equal to the As factor's */
    return o;
}

/* aura_lerp.hlsl fx_aura_lerp_ps */
static Out leanPixel(const IcoDrawCB *cb, const Frame *f, int px, int py)
{
    Out o;
    memset(&o, 0, sizeof(o));
    int gp[2], gb[2];
    pixelGs(f, px, py, gp, gb);
    if (!covered(cb, gb)) {
        o.discard = 1;
        return o;
    }
    const int uu = spriteU(cb, gp[0]) - 8, vv = spriteV(cb, gp[1]) - 8;
    const int nx = min((int)cb->aux1[2], (int)cb->tex[2]) - 1;
    const int ny = min((int)cb->aux1[3], (int)cb->tex[3]) - 1;
    const int xa = clamp(uu >> 4, 0, nx), xb = clamp((uu >> 4) + 1, 0, nx);
    const int ya = clamp(vv >> 4, 0, ny), yb = clamp((vv >> 4) + 1, 0, ny);
    uint32_t a[4], b[4], c[4], d[4], t[4];
    load(xa, ya, a);
    load(xb, ya, b);
    load(xa, yb, c);
    load(xb, yb, d);
    bilerp(a, b, c, d, (uint32_t)(uu & 15), (uint32_t)(vv & 15), t);
    uint32_t rgb[3];
    for (int q = 0; q < 3; q++) {
        rgb[q] = min((t[q] * cb->col[q]) >> 7, 255u);
    }
    const uint32_t al = min(min((t[3] * cb->col[3]) >> 7, 255u), 128u);
    for (int q = 0; q < 3; q++) {
        o.c[q] = (rgb[q] * al) >> 7;
    }
    o.c[3] = al;
    return o;
}

static int sameOut(const Out *a, const Out *b)
{
    return a->discard == b->discard && (a->discard || memcmp(a->c, b->c, sizeof(a->c)) == 0);
}

/* a sprite's DrawCB as rd_fx_plan.c fxDraw fills it for the moved paste
   (blurFlags of pasteFeedBackAreaToFB's state, the move's set and clear) */
typedef struct Sprite {
    int rx0, ry0, rw, rh; /* its rect, GS pixels */
    int u0, v0, u1, v1;   /* its UV, 12.4 */
    int lszW, lszH;       /* TEX0's sizes */
    int srcW, srcH;       /* the texture's */
    uint8_t col[4];
} Sprite;

static void spriteCb(const Sprite *s, IcoDrawCB *cb)
{
    memset(cb, 0, sizeof(*cb));
    for (int k = 0; k < 4; k++) {
        cb->col[k] = s->col[k];
    }
    cb->mode[0] = RD_AURA_LERP_FLAGS;
    cb->mode[1] = (uint32_t)ICO_TEXFMT_RGBA32 << 8;
    cb->blend[0] = 0x44u; /* LERP As: no blend in the shader under the move's flags */
    cb->blend[2] = 1u;
    cb->param[0] = (float)(16 * s->rx0);
    cb->param[1] = (float)(16 * s->ry0);
    cb->param[2] = (float)(16 * (s->rx0 + s->rw));
    cb->param[3] = (float)(16 * (s->ry0 + s->rh));
    cb->uvRect[0] = (float)s->u0;
    cb->uvRect[1] = (float)s->v0;
    cb->uvRect[2] = (float)s->u1;
    cb->uvRect[3] = (float)s->v1;
    cb->tex[0] = (float)s->lszW;
    cb->tex[1] = (float)s->lszH;
    cb->tex[2] = (float)s->srcW;
    cb->tex[3] = (float)s->srcH;
    cb->scale[0] = 1.0f;
    cb->scale[1] = 1.0f;
    /* rd_replay.c blurAux1 */
    const int32_t dx = (int32_t)cb->param[2] - (int32_t)cb->param[0];
    const int32_t dy = (int32_t)cb->param[3] - (int32_t)cb->param[1];
    const float rx = dx > 0 ? 1.0f / (float)dx : 0.0f, ry = dy > 0 ? 1.0f / (float)dy : 0.0f;
    memcpy(&cb->aux1[0], &rx, sizeof(rx));
    memcpy(&cb->aux1[1], &ry, sizeof(ry));
    for (int k = 0; k < 2; k++) {
        const float l = rintf(cb->tex[k] * cb->scale[k]);
        cb->aux1[2 + k] = l >= 1.0f ? (uint32_t)l : 1u;
    }
}

/* over the destination's texels [0, w) x [0, h) by step: how many texels the
   two entries give apart (the first's place in *bx, *by), and how many the
   reference covered */
static long compare(const IcoDrawCB *cb, const Frame *f, int w, int h, int step, long *drawn,
                    int *bx, int *by)
{
    long apart = 0;
    *drawn = 0;
    for (int y = 0; y < h; y += step) {
        for (int x = 0; x < w; x += step) {
            const Out r = refPixel(cb, f, x, y), l = leanPixel(cb, f, x, y);
            *drawn += !r.discard;
            if (!sameOut(&r, &l)) {
                if (apart++ == 0) {
                    *bx = x;
                    *by = y;
                }
            }
        }
    }
    return apart;
}

static RdPipeKeyInt frameKey(void)
{
    RdPipeKeyInt k;
    memset(&k, 0, sizeof(k));
    k.fs = RD_FS_FX_FRAME;
    return k;
}

/* the phone's sprite: SCENE 3042 x 1440 at 3.728 x 3.214 texels a GS pixel
   over the GS frame 816 x 448 from (2048 - 408, 2048 - 224), FEED128 164 x
   128 (TEX0 256 x 128), UV (8, 8) to (2611, 1792), RGBAQ (64, 64, 64, 128) */
static void testPhone(void)
{
    fillSource(164, 128, 1);
    const Sprite s = {2048 - 408, 2048 - 224,       816, 448, 8, 8, 2611, 1792, 256, 128, 164,
                      128,        {64, 64, 64, 128}};
    IcoDrawCB cb;
    spriteCb(&s, &cb);
    const RdPipeKeyInt key = frameKey();
    CHECK(rd__aura_lerp_why(&cb, &key) == RD_ALP_WHY_NONE, "the phone's paste refused: %s",
          rd__aura_lerp_why_text(rd__aura_lerp_why(&cb, &key)));
    CHECK(rd__aura_lerp_seen(&cb), "the phone's paste not seen");
    const Frame f = {2048.0f - 408.0f, 2048.0f - 224.0f, 3042.0f / 816.0f, 1440.0f / 448.0f};
    long drawn = 0;
    int bx = 0, by = 0;
    /* every texel of every 7th row and column, and the last rows and columns
       whole (the clamps at the texture's end) */
    long apart = compare(&cb, &f, 3042, 1440, 7, &drawn, &bx, &by);
    CHECK(apart == 0, "the phone's paste: %ld texels apart, the first at %d %d", apart, bx, by);
    CHECK(drawn > 80000, "the phone's paste drew %ld of the grid's texels", drawn);
    for (int y = 1400; y < 1440; y++) {
        for (int x = 0; x < 3042; x += 3) {
            const Out r = refPixel(&cb, &f, x, y), l = leanPixel(&cb, &f, x, y);
            CHECK(sameOut(&r, &l), "the phone's paste apart at %d %d", x, y);
            if (!sameOut(&r, &l)) {
                return;
            }
        }
    }
}

/* random sprites the gate takes */
static void testRandom(void)
{
    static const float kScale[][2] = {{1.0f, 1.0f},     {2.0f, 2.0f},  {1.5f, 1.5f},
                                      {3.728f, 3.214f}, {2.25f, 3.0f}, {4.0f, 4.0f}};
    long texels = 0;
    for (int it = 0; it < 400; it++) {
        const int sw = 1 + (int)(rnd() % 120), sh = 1 + (int)(rnd() % 90);
        fillSource(sw, sh, (int)(rnd() % 3));
        Sprite s;
        memset(&s, 0, sizeof(s));
        s.rx0 = 2048 + (int)(rnd() % 7);
        s.ry0 = 2048 + (int)(rnd() % 7);
        s.rw = 1 + (int)(rnd() % 60);
        s.rh = 1 + (int)(rnd() % 40);
        /* UV from a few texels before the texture to a few past it, or inside */
        const int before = (int)(rnd() % 64), past = (int)(rnd() % 64);
        s.u0 = (int)(rnd() % 2) ? 8 - before : 8;
        s.v0 = (int)(rnd() % 2) ? 8 - before : 8;
        s.u1 = 16 * sw + ((int)(rnd() % 2) ? past : -(int)(rnd() % (8 * sw + 1)));
        s.v1 = 16 * sh + ((int)(rnd() % 2) ? past : -(int)(rnd() % (8 * sh + 1)));
        /* TEX0's size: a power of two at least the texture, or short of it */
        int lw = 1, lh = 1;
        while (lw < sw) {
            lw <<= 1;
        }
        while (lh < sh) {
            lh <<= 1;
        }
        if (rnd() % 4 == 0) {
            lw = 1 + (int)(rnd() % (unsigned)sw);
        }
        if (rnd() % 4 == 0) {
            lh = 1 + (int)(rnd() % (unsigned)sh);
        }
        s.lszW = lw;
        s.lszH = lh;
        s.srcW = sw;
        s.srcH = sh;
        for (int k = 0; k < 4; k++) {
            s.col[k] = (uint8_t)(rnd() >> 24);
        }
        if (it % 3 == 0) {
            s.col[0] = s.col[1] = s.col[2] = 64;
            s.col[3] = 128;
        }
        IcoDrawCB cb;
        spriteCb(&s, &cb);
        const RdPipeKeyInt key = frameKey();
        CHECK(rd__aura_lerp_why(&cb, &key) == RD_ALP_WHY_NONE, "case %d refused: %s", it,
              rd__aura_lerp_why_text(rd__aura_lerp_why(&cb, &key)));
        const float *sc = kScale[it % (int)(sizeof(kScale) / sizeof(kScale[0]))];
        const Frame f = {2048.0f, 2048.0f, sc[0], sc[1]};
        const int w = (int)ceilf((float)(s.rw + 10) * sc[0]);
        const int h = (int)ceilf((float)(s.rh + 10) * sc[1]);
        long drawn = 0;
        int bx = 0, by = 0;
        const long apart = compare(&cb, &f, w, h, 1, &drawn, &bx, &by);
        CHECK(apart == 0,
              "case %d (source %d x %d, TEX0 %d x %d, UV %d %d %d %d, scale %g x %g): %ld texels "
              "apart, the first at %d %d",
              it, sw, sh, lw, lh, s.u0, s.v0, s.u1, s.v1, (double)sc[0], (double)sc[1], apart, bx,
              by);
        CHECK(drawn > 0, "case %d drew nothing", it);
        texels += drawn;
    }
    printf("rd_aura_lerp_test: %ld texels of 400 random sprites the same both ways\n", texels);
}

/* the gate's refusals, counted by reason; each refused form but FBA's gives
   another output somewhere (the reference's path is not the entry's) */
typedef void (*Mutate)(IcoDrawCB *cb, RdPipeKeyInt *key);

static void mKey(IcoDrawCB *cb, RdPipeKeyInt *key)
{
    (void)cb;
    key->fs = RD_FS_FX_SPRITE;
}

static void mRepeat(IcoDrawCB *cb, RdPipeKeyInt *key)
{
    (void)key;
    cb->mode[0] &= ~(uint32_t)RD_FXF_CLAMP_S;
}

static void mNearest(IcoDrawCB *cb, RdPipeKeyInt *key)
{
    (void)key;
    cb->mode[0] &= ~(uint32_t)RD_FXF_LINEAR;
}

static void mDecal(IcoDrawCB *cb, RdPipeKeyInt *key)
{
    (void)key;
    cb->mode[0] |= 1u << RD_FXF_TFX_SHIFT;
}

static void mNoTcc(IcoDrawCB *cb, RdPipeKeyInt *key)
{
    (void)key;
    cb->mode[0] &= ~(uint32_t)RD_FXF_TCC;
}

static void mUntextured(IcoDrawCB *cb, RdPipeKeyInt *key)
{
    (void)key;
    cb->mode[0] &= ~(uint32_t)RD_FXF_TEXTURED;
}

static void mNoFactor(IcoDrawCB *cb, RdPipeKeyInt *key)
{
    (void)key;
    cb->mode[0] &= ~(uint32_t)RD_FXF_AS_FACTOR;
}

static void mFba(IcoDrawCB *cb, RdPipeKeyInt *key)
{
    (void)key;
    cb->mode[0] |= (uint32_t)RD_FXF_FBA;
}

static void mRgb24(IcoDrawCB *cb, RdPipeKeyInt *key)
{
    (void)key;
    cb->mode[1] = 0u | ((uint32_t)ICO_TEXFMT_RGB24 << 8); /* TA0 0x80 */
}

static void mAlphaTest(IcoDrawCB *cb, RdPipeKeyInt *key)
{
    (void)key;
    cb->mode[2] = 0u | (1u << 8); /* ATST NEVER, ATE, AFAIL KEEP */
}

static void mCrop(IcoDrawCB *cb, RdPipeKeyInt *key)
{
    (void)key;
    cb->scale[2] = 16.0f / cb->tex[2]; /* 16 texels left out */
}

static void mNoSize(IcoDrawCB *cb, RdPipeKeyInt *key)
{
    (void)key;
    cb->tex[3] = 0.0f;
}

static void testGate(void)
{
    static const struct {
        const char *name;
        Mutate m;
        int why;
        int differs; /* the reference's output differs somewhere */
    } kRefuse[] = {
        {"another key", mKey, RD_ALP_WHY_KEY, 0},
        {"REPEAT", mRepeat, RD_ALP_WHY_FLAGS, 1},
        {"the nearest texel", mNearest, RD_ALP_WHY_FLAGS, 1},
        {"DECAL", mDecal, RD_ALP_WHY_FLAGS, 1},
        {"no TCC", mNoTcc, RD_ALP_WHY_FLAGS, 1},
        {"untextured", mUntextured, RD_ALP_WHY_FLAGS, 1},
        {"no As factor", mNoFactor, RD_ALP_WHY_FLAGS, 1},
        {"FBA", mFba, RD_ALP_WHY_FLAGS, 0},
        {"an RGB24 source", mRgb24, RD_ALP_WHY_TEXA, 1},
        {"an alpha test", mAlphaTest, RD_ALP_WHY_TEXA, 1},
        {"a crop", mCrop, RD_ALP_WHY_FORM, 1},
        {"no texel down", mNoSize, RD_ALP_WHY_FORM, 0},
    };

    long counted[RD_ALP_WHY_COUNT];
    memset(counted, 0, sizeof(counted));
    /* a source short of its TEX0 size with UVs past both ends (REPEAT and the
       crop move the taps), sampled at 2 x 2 */
    fillSource(40, 24, 0);
    const Sprite s = {2048,
                      2048,
                      48,
                      28,
                      -40,
                      -40,
                      16 * 40 + 48,
                      16 * 24 + 48,
                      32,
                      16,
                      40,
                      24,
                      {90, 60, 200, 100}};
    const Frame f = {2048.0f, 2048.0f, 2.0f, 2.0f};
    for (size_t i = 0; i < sizeof(kRefuse) / sizeof(kRefuse[0]); i++) {
        IcoDrawCB cb;
        spriteCb(&s, &cb);
        RdPipeKeyInt key = frameKey();
        kRefuse[i].m(&cb, &key);
        const int why = rd__aura_lerp_why(&cb, &key);
        CHECK(why == kRefuse[i].why, "%s: refused as \"%s\", not \"%s\"", kRefuse[i].name,
              rd__aura_lerp_why_text(why), rd__aura_lerp_why_text(kRefuse[i].why));
        if (why >= 0 && why < RD_ALP_WHY_COUNT) {
            counted[why]++;
        }
        if (kRefuse[i].differs) {
            long drawn = 0;
            int bx = 0, by = 0;
            const long apart = compare(&cb, &f, 110, 66, 1, &drawn, &bx, &by);
            CHECK(apart > 0,
                  "%s: the entry gives the reference's output everywhere (the gate "
                  "need not refuse it)",
                  kRefuse[i].name);
        }
    }
    CHECK(counted[RD_ALP_WHY_KEY] == 1 && counted[RD_ALP_WHY_FLAGS] == 7 &&
              counted[RD_ALP_WHY_TEXA] == 2 && counted[RD_ALP_WHY_FORM] == 2,
          "the refusals by reason: key %ld, flags %ld, TEXA %ld, form %ld", counted[RD_ALP_WHY_KEY],
          counted[RD_ALP_WHY_FLAGS], counted[RD_ALP_WHY_TEXA], counted[RD_ALP_WHY_FORM]);
    CHECK(rd__aura_lerp_why(NULL, NULL) == RD_ALP_WHY_KEY, "no DrawCB taken");
    /* the As factor alone makes a moved paste */
    IcoDrawCB cb;
    spriteCb(&s, &cb);
    CHECK(rd__aura_lerp_seen(&cb), "the moved paste not seen");
    cb.mode[0] &= ~(uint32_t)RD_FXF_AS_FACTOR;
    CHECK(!rd__aura_lerp_seen(&cb), "a sprite without the As factor seen");
    CHECK(!rd__aura_lerp_seen(NULL), "no DrawCB seen");
    for (int w = 0; w < RD_ALP_WHY_COUNT; w++) {
        CHECK(strcmp(rd__aura_lerp_why_text(w), "?") != 0 && rd__aura_lerp_why_text(w)[0],
              "reason %d has no words", w);
    }
    CHECK(strcmp(rd__aura_lerp_why_text(RD_ALP_WHY_COUNT), "?") == 0, "a reason past the list");
}

static void testShader(void)
{
#ifdef ICO_TEST_AURA_LERP_HLSL
    FILE *f = fopen(ICO_TEST_AURA_LERP_HLSL, "rb");
    CHECK(f != NULL, "cannot open %s", ICO_TEST_AURA_LERP_HLSL);
    if (!f) {
        return;
    }
    static char text[16384];
    const size_t n = fread(text, 1, sizeof(text) - 1, f);
    fclose(f);
    text[n] = '\0';
    const char *body = strstr(text, "float4 fx_aura_lerp_ps(");
    CHECK(body != NULL, "no fx_aura_lerp_ps");
    if (!body) {
        return;
    }
    CHECK(strstr(body, "fx_pixel_gs(pos.xy, gp, gb)") != NULL, "the reference's X, Y");
    CHECK(strstr(body, "fx_sprite_su(gp.x) - 8") != NULL, "the reference's U");
    CHECK(strstr(body, "fx_sprite_sv(gp.y) - 8") != NULL, "the reference's V");
    CHECK(strstr(body, "min(int(g_aux1.z), int(g_tex.z)) - 1") != NULL, "the clamp across");
    CHECK(strstr(body, "min(int(g_aux1.w), int(g_tex.w)) - 1") != NULL, "the clamp down");
    CHECK(strstr(body, "gs_bilerp(") != NULL, "the GS bilinear");
    int loads = 0;
    for (const char *p = body; (p = strstr(p, "fx_load(g_texture, ")) != NULL; p++) {
        loads++;
    }
    CHECK(loads == 4, "%d loads, not 4", loads);
    CHECK(strstr(body, "for (") == NULL && strstr(body, "while") == NULL &&
              strstr(body, "[loop]") == NULL,
          "a loop in the entry");
    CHECK(strstr(body, "float(a) * (1.0 / 128.0)") != NULL, "the As factor's output");
#endif
}

int main(void)
{
    testGate();
    testPhone();
    testRandom();
    testShader();
    printf("rd_aura_lerp_test: %s\n", s_fails ? "FAILED" : "ok");
    return s_fails ? 1 : 0;
}
