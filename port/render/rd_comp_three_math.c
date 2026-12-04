/* rd_comp_three_math.c: the pure parts of the shadow composites as one draw
 * (rd_comp_three.h): the switch's word, the vertex checks, the UV map, the
 * rectangles, and the arithmetic of today's three blends and the one draw.
 * No device, no renderer state: the CPU test compiles it alone. */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "rd_comp_three.h"

int rd_c3_env(const char *env)
{
    const char *e = env ? env : getenv("ICO_RD_COMP_THREE"); /* the tests only: no config key */
    if (!e || !e[0]) {
        return -1;
    }
    if (strcmp(e, "sabotage") == 0) {
        return 2;
    }
    if (strcmp(e, "0") == 0 || strcmp(e, "off") == 0) {
        return 0;
    }
    if (strcmp(e, "1") == 0 || strcmp(e, "on") == 0) {
        return 1;
    }
    return -1; /* not a word of the switch: the build's default */
}

uint32_t rd_c3_pack(const uint8_t rgba[4])
{
    return (uint32_t)rgba[0] | (uint32_t)rgba[1] << 8 | (uint32_t)rgba[2] << 16 |
           (uint32_t)rgba[3] << 24;
}

bool rd_c3_one_colour(const IcoSpriteVertex *v, uint32_t n, uint32_t *packed)
{
    if (!v || n == 0) {
        return false;
    }
    for (uint32_t i = 1; i < n; i++) {
        if (memcmp(v[i].rgba, v[0].rgba, 4) != 0) {
            return false;
        }
    }
    *packed = rd_c3_pack(v[0].rgba);
    return true;
}

bool rd_c3_same_places(const IcoSpriteVertex *a, const IcoSpriteVertex *b, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) {
        if (a[i].x != b[i].x || a[i].y != b[i].y || a[i].z != b[i].z) {
            return false;
        }
    }
    return true;
}

/* one axis: l = c s + o at every vertex (c the last level's) */
static bool axisMap(const double *l, const double *c, uint32_t n, double *s, double *o)
{
    uint32_t lo = 0, hi = 0;
    for (uint32_t i = 1; i < n; i++) {
        lo = c[i] < c[lo] ? i : lo;
        hi = c[i] > c[hi] ? i : hi;
    }
    if (c[hi] - c[lo] > RD_C3_UV_EPS) {
        *s = (l[hi] - l[lo]) / (c[hi] - c[lo]);
        *o = l[lo] - c[lo] * *s;
    } else {
        *s = 0.0; /* one value across: the level's own, constant */
        *o = l[lo];
    }
    for (uint32_t i = 0; i < n; i++) {
        if (fabs(c[i] * *s + *o - l[i]) > RD_C3_UV_EPS) {
            return false;
        }
    }
    return true;
}

bool rd_c3_uv_map(const IcoSpriteVertex *lv, float lInvW, float lInvH, float lCrop,
                  const IcoSpriteVertex *cv, float cInvW, float cInvH, float cCrop, uint32_t n,
                  float map[4])
{
    if (!lv || !cv || n == 0 || n > 4096u) {
        return false;
    }
    double *buf = (double *)malloc(sizeof(double) * 4u * n);
    if (!buf) {
        return false;
    }
    double *lu = buf, *lvv = buf + n, *cu = buf + 2u * n, *cvv = buf + 3u * n;
    /* as the vertex entry normalises them (common.hlsli gs_uv_norm), in
     * floats, then widened */
    for (uint32_t i = 0; i < n; i++) {
        lu[i] = (double)(lv[i].u * lInvW - lCrop);
        lvv[i] = (double)(lv[i].v * lInvH);
        cu[i] = (double)(cv[i].u * cInvW - cCrop);
        cvv[i] = (double)(cv[i].v * cInvH);
    }
    double su = 0.0, ou = 0.0, sv = 0.0, ov = 0.0;
    const bool ok = axisMap(lu, cu, n, &su, &ou) && axisMap(lvv, cvv, n, &sv, &ov);
    free(buf);
    if (ok) {
        map[0] = (float)su;
        map[1] = (float)sv;
        map[2] = (float)ou;
        map[3] = (float)ov;
    }
    return ok;
}

RhiRect rd_c3_hull(RhiRect a, RhiRect b)
{
    if (a.w == 0 || a.h == 0) {
        return b;
    }
    if (b.w == 0 || b.h == 0) {
        return a;
    }
    const int64_t x0 = a.x < b.x ? a.x : b.x, y0 = a.y < b.y ? a.y : b.y;
    const int64_t ax1 = (int64_t)a.x + a.w, bx1 = (int64_t)b.x + b.w;
    const int64_t ay1 = (int64_t)a.y + a.h, by1 = (int64_t)b.y + b.h;
    const int64_t x1 = ax1 > bx1 ? ax1 : bx1, y1 = ay1 > by1 ? ay1 : by1;
    return (RhiRect){(int32_t)x0, (int32_t)y0, (uint32_t)(x1 - x0), (uint32_t)(y1 - y0)};
}

RhiRect rd_c3_cut(RhiRect a, RhiRect b)
{
    const int64_t x0 = a.x > b.x ? a.x : b.x, y0 = a.y > b.y ? a.y : b.y;
    const int64_t ax1 = (int64_t)a.x + a.w, bx1 = (int64_t)b.x + b.w;
    const int64_t ay1 = (int64_t)a.y + a.h, by1 = (int64_t)b.y + b.h;
    const int64_t x1 = ax1 < bx1 ? ax1 : bx1, y1 = ay1 < by1 ? ay1 : by1;
    if (x1 <= x0 || y1 <= y0) {
        return (RhiRect){(int32_t)x0, (int32_t)y0, 0, 0};
    }
    return (RhiRect){(int32_t)x0, (int32_t)y0, (uint32_t)(x1 - x0), (uint32_t)(y1 - y0)};
}

static double q8(double v)
{
    return floor(v * 255.0 + 0.5) / 255.0;
}

static double factor(int as)
{
    return (as > 128 ? 128 : as < 0 ? 0 : as) / 128.0;
}

static int clamp255(double v)
{
    return v < 0.0 ? 0 : v > 255.0 ? 255 : (int)v;
}

/* the blender's factor of a lerp at As (its c1 output As / 128, held at 8
 * bits but by the exact blender) */
static double blendFactor(int as, RdC3Blender b)
{
    return b == RD_C3_BL_EXACT ? factor(as) : q8(factor(as));
}

int rd_c3_model_today(int cd, const int *cs, const int *as, int n, RdC3Blender b)
{
    int x = cd;
    for (int k = 0; k < n; k++) {
        if (as[k] <= 0) {
            continue; /* ATST GREATER 0 failed: the destination kept */
        }
        const double f = blendFactor(as[k], b);
        if (b == RD_C3_BL_PRODUCTS) {
            /* each product rounded to 8 bits, then added */
            const double f8 = f * 255.0;
            x = clamp255(floor(cs[k] * f8 / 255.0 + 0.5) + floor(x * (255.0 - f8) / 255.0 + 0.5));
        } else if (b == RD_C3_BL_DOWN) {
            x = clamp255(floor(cs[k] * f + x * (1.0 - f) + 1e-9));
        } else {
            x = clamp255(floor(cs[k] * f + x * (1.0 - f) + 0.5));
        }
    }
    return x;
}

int rd_c3_model_one(int cd, const int *cs, const int *as, int n, RdC3Blender b, float bias)
{
    double s = 0.0, f = 1.0;
    bool kept = false;
    for (int k = 0; k < n; k++) {
        if (as[k] <= 0) {
            continue;
        }
        const double a = q8(factor(as[k])); /* sprite_comp3_level: the factor at 8 bits */
        s = s * (1.0 - a) + (cs[k] / 255.0) * a;
        f *= 1.0 - a;
        kept = true;
    }
    if (!kept) {
        return cd; /* discarded */
    }
    s += (double)bias / 255.0; /* sprite_comp3_ps's bias, clamped as the target clamps c0 */
    s = s < 0.0 ? 0.0 : s > 1.0 ? 1.0 : s;
    /* c0 converted to 8 bits; c1 held at 8 bits but by the exact blender */
    const double s8 = q8(s) * 255.0, fb = b == RD_C3_BL_EXACT ? f : q8(f);
    if (b == RD_C3_BL_PRODUCTS) {
        return clamp255(s8 + floor(cd * fb + 0.5));
    }
    if (b == RD_C3_BL_DOWN) {
        return clamp255(floor(s8 + cd * fb + 1e-9));
    }
    return clamp255(floor(s8 + cd * fb + 0.5));
}

float rd_c3_bias(bool measured, RdBlendRound kind)
{
    return measured && kind == RD_BLEND_ROUND_DOWN ? RD_C3_BIAS_DOWN : 0.0f;
}

/* the 8-bit blender's worst inputs (the test's brute force over Cd 0-255,
 * As 0-128 on each level, Cs 0, 32, 64, 128, 200, 255): the nine where the
 * one draw with F and S at 8 bits is 3 levels from today's three with each
 * factor at 8 bits, then the corners where each other model reaches its
 * largest, 2 levels (and today's 3 from the GS: Cs 0, As 1 1 1, Cd 3) */
const RdC3Case rd_c3_cases[RD_C3_CASES] = {
    {32, {56, 16, 3}, 254},  {32, {60, 56, 1}, 250},  {32, {63, 4, 3}, 254},
    {32, {63, 12, 2}, 254},  {64, {49, 27, 11}, 245}, {64, {57, 24, 6}, 233},
    {64, {58, 10, 11}, 241}, {64, {59, 44, 1}, 251},  {64, {61, 26, 1}, 249},
    {0, {1, 1, 1}, 64},      {0, {0, 4, 36}, 240},    {32, {1, 1, 1}, 99},
    {0, {0, 1, 1}, 33},      {0, {1, 1, 1}, 3},
};
