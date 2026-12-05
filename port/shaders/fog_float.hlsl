// fog_float.hlsl: the fog's straight-line entry (fog_straight.hlsl
// fog_straight_ps) with its per-pixel arithmetic in 32-bit float alone
// (port/render/rd_float_shadow.c; docs/port/RENDER_PERF_3.md "The shadow
// composites and the fog in float"): the same statements, each integer step
// written as the float operations that give the same integer, the GS Z's
// work moved past the Z test's discard (the test reads the depth alone).
//
// Exact: the GS Z of the stored depth is a 32-bit integer, which a float
// cannot hold, so it is carried as two floats, h = Z >> 16 and l = Z & 0xFFFF
// (each below 2^16).  On the linear branch x = d / scale (fog_straight_ps's
// own expression, clamped as there) is a float, and Z = floor(x): h =
// floor(x / 65536) (a power of two: exact), l = floor(x) - 65536 h (both
// multiples of x's spacing, the difference below 2^16: exact).  On the top
// band Z = 0xFFFF0000 + v with v = floor((d - band) 2^24) at most 2^16 (d -
// band exact by Sterbenz, the product a power of two): h = 0xFFFF + (v >>
// 16), l = v & 0xFFFF, and v = 2^16 (d = 1.0) wraps Z to 0 as the uint sum
// does.  min(Z, Zs) is the pair's order (h first, then l) against Zs's pair
// from the DrawCB's word (a uniform's bits).  The index is h & 0xFF and the
// fraction l >> 8, each a floor of an exact quotient by a power of two.  The
// channel (gs_fog_channel) is below 2^24 everywhere ((lo (256 - f) + hi f)
// mul at most 16 646 400, plus the dither's at most 32 512), so its float
// sum and the floor of its quotient by 32768 are the integers.  The Bayer
// cell's bits from the pixel's position modulo 8 (floor of quotients by 2,
// 4 and 8), the exclusive or of two bits as their difference's magnitude.
// No uint or int arithmetic on per-pixel data but the loads' addresses.
#ifndef FOG_FLOAT
#error "fog_float.hlsl: FOG_FLOAT=1"
#endif
#include "fog_lut.hlsl"

#define FF_SEL(C, A, B) ICO_SELECT(C, A, B)

// gs_bayer8 of the pixel (px, py), integers held as floats (any sign: the
// low three bits of the two's complement are the value modulo 8)
float ff_bayer8(float2 p)
{
    const float2 v = p - 8.0 * floor(p * 0.125);
    const float2 h1 = floor(v * 0.5), h2 = floor(v * 0.25);
    const float2 b0 = v - 2.0 * h1, b1 = h1 - 2.0 * h2;
    const float a0 = abs(b0.x - b0.y), a1 = abs(b1.x - b1.y), a2 = abs(h2.x - h2.y);
    return 32.0 * a0 + 16.0 * b0.y + 8.0 * a1 + 4.0 * b1.y + 2.0 * a2 + h2.y;
}

// gs_fog_channel in float: every value below 2^24
float4 ff_channel(float4 lo, float4 hi, float f, float4 mul, float b)
{
    const float4 x = (lo * (256.0 - f) + hi * f) * mul;
    return min(floor((x + 256.0 * (2.0 * b + 1.0)) * (1.0 / 32768.0)), 255.0);
}

DualOut fog_float_ps(FogPSIn i)
{
    // fog_straight_ps's texel address, unchanged
    const float2 sc = float2(FF_SEL(g_scale.x > 0.0, g_scale.x, 1.0),
                             FF_SEL(g_scale.y > 0.0, g_scale.y, 1.0));
    float2 fsize = g_tex.xy * sc;
    uint dw, dh;
    g_fogDepth.GetDimensions(dw, dh);
    fsize.x = FF_SEL(g_scale.z != 0.0, float(dw), fsize.x);
    const int2 size = int2(round(fsize));
    const int2 tc = clamp(int2(floor(i.uv * fsize)), int2(0, 0), size - 1);
    const float d = g_fogDepth.Load(int3(tc, 0));
    const float band = 1.0 - 1.0 / 256.0;
    // GS GEQUAL as fog_straight_ps (the sprite's Z a uniform): first, so a
    // discarded fragment pays the depth's read and this compare alone
    const uint zs = g_col.x;
    const float dsTop = band + (float)(zs - 0xFFFF0000u) * (1.0 / 16777216.0);
    const float ds = FF_SEL(zs >= 0xFFFF0000u, dsTop, (float)zs * g_param.x);
    [branch] if (!(ds >= d)) {
        discard;
    }
    // the top band: Z = 0xFFFF0000 + v (v = 2^16 wraps Z to 0)
    const float v = floor(max(d - band, 0.0) * 16777216.0);
    const float vh = floor(v * (1.0 / 65536.0));
    const float hTop = FF_SEL(vh != 0.0, 0.0, 65535.0);
    const float lTop = v - 65536.0 * vh;
    // the linear branch: Z = floor(x)
    const float x = floor(clamp(d / g_param.x, 0.0, 4294967040.0));
    const float hLin = floor(x * (1.0 / 65536.0));
    const float lLin = x - 65536.0 * hLin;
    const bool top = d >= band;
    float h = FF_SEL(top, hTop, hLin), l = FF_SEL(top, lTop, lLin);
    // min(Z, Zs) on the pairs
    const float hs = float(zs >> 16), ls = float(zs & 0xFFFFu);
    const bool below = ICO_SELECT(h < hs, true, ICO_AND(h == hs, l < ls));
    h = FF_SEL(below, h, hs);
    l = FF_SEL(below, l, ls);
    const float idx = h - 256.0 * floor(h * (1.0 / 256.0));
    const float f = floor(l * (1.0 / 256.0));
    const float4 t = floor(g_fogLut.Load(int3(int(idx), 0, 0)) * 255.0 + 0.5);
    const float4 hiT = floor(g_fogLut.Load(int3(int(min(idx + 1.0, 255.0)), 0, 0)) * 255.0 + 0.5);
    const float4 col = floor(i.col + 0.5);
    const float2 p = floor(i.pos.xy) - float2(int2(g_uvRect.xy)) + floor(g_jitter.xy * 16.0 + 0.5);
    const float4 o = ff_channel(t, hiT, f, col, ff_bayer8(p));
    // gs_dual_out's blended form: FBA's bit on the stored alpha
    const float fba = float((g_mode.x & DF_FBA) != 0u);
    const float a = o.a + fba * 128.0 * (1.0 - step(128.0, o.a));
    DualOut r;
    r.c0 = float4(o.rgb, a) * (1.0 / 255.0);
    r.c1 = float4(o.a, o.a, o.a, o.a) * (1.0 / 128.0);
    return r;
}
