// try_fog_half.hlsl: the rc bench's experiment row "the fog at half (quarter)
// size" (port/render/rd_try_fog_half.c; docs/port/RENDER_PERF_3.md,
// "Experiments priced by rows").  Not drawn in play.
//
// fog_straight_ps drew the fog's colour and factor into a small target
// (half or a quarter of SCENE each way, the blend off: a discarded texel
// keeps its clear, factor 0) in a pass of its own before SCENE's pass that
// holds the fog.  try_fog_up_ps applies that small target to SCENE in the
// fog's own place, with the fog's own key (its blend, its DrawCB): per
// pixel
//   - the four small texels around it (the bilinear footprint) by four
//     loads; none with a factor above 0: discarded (no depth read);
//   - the fog's own Z test at the pixel (fog_straight_ps's address and
//     compare): a pixel whose stored depth is nearer than the sprite's is
//     not fogged, so the fog's edge against near geometry stays exact;
//   - depth-aware: each small texel's depth read where the small pass read
//     it (the full texel at its centre); all four within 2 % of the pixel's
//     depth: their bilinear mean (premultiplied by the factor), else the
//     texel of nearest depth (an edge keeps its side's fog);
//   - gs_dual_out's blended form, as fog_straight_ps: c0 = (RGB, the factor
//     with FBA's bit as the stored alpha) / 255, c1 the factor / 128 (the
//     small pass drew with FBA off, so its alpha is the factor).
// The factor of the small target (2 or 4) is the DrawCB's g_param.z (the
// fog's sabotage word, unused by this entry).
#ifndef FOG_STRAIGHT
#error "try_fog_half.hlsl: FOG_STRAIGHT=1"
#endif
#include "fog_lut.hlsl"

DualOut try_fog_up_ps(FogPSIn i)
{
    // the depth texel the fog reads (fog_straight_ps's address)
    const float2 sc = float2(g_scale.x > 0.0 ? g_scale.x : 1.0, g_scale.y > 0.0 ? g_scale.y : 1.0);
    float2 fsize = g_tex.xy * sc;
    uint dw, dh;
    g_fogDepth.GetDimensions(dw, dh);
    fsize.x = g_scale.z != 0.0 ? float(dw) : fsize.x;
    const int2 size = int2(round(fsize));
    const int2 tc = clamp(int2(floor(i.uv * fsize)), int2(0, 0), size - 1);
    // the small target's four texels around the pixel
    const int f = max(int(g_param.z), 1);
    uint hw, hh;
    g_fogLut.GetDimensions(hw, hh);
    const int2 hmax = int2(int(hw), int(hh)) - 1;
    const float2 hp = (float2(tc) + 0.5) / float(f) - 0.5;
    const int2 hb = int2(floor(hp));
    const float2 w = hp - float2(hb);
    int2 h[4];
    h[0] = clamp(hb, int2(0, 0), hmax);
    h[1] = clamp(hb + int2(1, 0), int2(0, 0), hmax);
    h[2] = clamp(hb + int2(0, 1), int2(0, 0), hmax);
    h[3] = clamp(hb + int2(1, 1), int2(0, 0), hmax);
    float4 t[4];
    [unroll] for (int k = 0; k < 4; k++) {
        t[k] = floor(g_fogLut.Load(int3(h[k], 0)) * 255.0 + 0.5);
    }
    [branch] if (t[0].a + t[1].a + t[2].a + t[3].a == 0.0) {
        discard; // no fog in the footprint
    }
    // the fog's Z test at the pixel (fog_straight_ps's GEQUAL)
    const float d = g_fogDepth.Load(int3(tc, 0));
    const float band = 1.0 - 1.0 / 256.0;
    const uint zs = g_col.x;
    const float dsTop = band + (float)(zs - 0xFFFF0000u) * (1.0 / 16777216.0);
    const float ds = zs >= 0xFFFF0000u ? dsTop : (float)zs * g_param.x;
    [branch] if (!(ds >= d)) {
        discard;
    }
    // each small texel's depth where the small pass read it
    float dd[4];
    float far = 0.0;
    int best = 0;
    [unroll] for (int k1 = 0; k1 < 4; k1++) {
        const int2 at = clamp(h[k1] * f + f / 2, int2(0, 0), size - 1);
        dd[k1] = abs(g_fogDepth.Load(int3(at, 0)) - d);
        far = max(far, dd[k1]);
        best = dd[k1] < dd[best] ? k1 : best;
    }
    float4 o;
    if (far <= 0.02 * d + 1e-7) {
        const float wk[4] = {(1.0 - w.x) * (1.0 - w.y), w.x * (1.0 - w.y), (1.0 - w.x) * w.y,
                             w.x * w.y};
        float a = 0.0;
        float3 c = float3(0.0, 0.0, 0.0);
        [unroll] for (int k2 = 0; k2 < 4; k2++) {
            a += wk[k2] * t[k2].a;
            c += wk[k2] * t[k2].a * t[k2].rgb;
        }
        o = float4(c / max(a, 1e-6), a);
    } else {
        o = t[best];
    }
    o = clamp(floor(o + 0.5), 0.0, 255.0);
    DualOut r;
    // FBA's bit on the stored alpha, as fog_straight_ps (the small pass drew without it)
    const uint a = uint(o.a) | ((g_mode.x & DF_FBA) << 4);
    r.c0 = float4(o.rgb, float(a)) * (1.0 / 255.0);
    r.c1 = float4(o.a, o.a, o.a, o.a) * (1.0 / 128.0);
    return r;
}
