// adreno_probe.hlsl: the rc bench's probe draws (port/render/rd_adreno_rows.h, the adreno rows
// PROBE_*): one full-target draw behind fx_rect_vs (a fullscreen triangle, the scissor the
// target) through the smallest pixel work of each kind, so the bench prices a full-target draw
// on a tile-based GPU by what it does a pixel and where it is drawn, apart from any effect's
// arithmetic.  Each entry but adreno_fold_ps is one block: no loop, no branch, no discard.
//   adreno_const_ps     the DrawCB's colour g_col / 255: no texture read
//   adreno_point_ps     one load of t1 at the fragment's own texel (Load at SV_Position)
//   adreno_bilinear_ps  one filtered sample of t1 through s1 at the fragment's centre moved a
//                       quarter texel (a bilinear tap at a computed coordinate)
// The output: g_blend.x / 255 times what the entry read, its alpha the same, so a DrawCB with
// g_blend.x 0 writes 0 (the bench's exact form: the pipeline adds Cd under the constant blend
// with its constant 0, the alpha masked) and 255 writes what was read (the unblended form,
// priced).  The read cannot be dropped by the compiler: g_blend.x is a run-time word.
// Bindings and DrawCB: fx_sprite.hlsl's (t1 the texture, s1 its sampler, g_tex.zw t1's size).
// The motion blur's pass (rd_adreno_rows.h, the rows MB_*): drawn in place of the motion blur's
// draws, in its pass, over the whole target, writing what they computed (priced), t1 the motion
// blur's source (DISPLAY on the Pixel), t2 its snapshot (the target before the sprite) or t1
// again; every DISPLAY load at the fragment's texel held to t1's size less 2 (g_tex.zw), the
// snapshot's at the fragment's own texel:
//   adreno_mb_d1_ps      one load of t1
//   adreno_mb_d4_ps      four loads of t1 at the constant offsets (0,0) (1,0) (0,1) (1,1)
//   adreno_mb_s1_ps      one load of t2
//   adreno_mb_d1s1_ps    one load of each
//   adreno_mb_full_ps    fx_mblur_axis_ps's arithmetic with constant offsets and weights: the GS
//                        bilinear of t1's four texels by g_col.xy sixteenths, then the lerp with
//                        t2's texel by FIX / 128 (g_blend.y), alpha 128
//   adreno_mb_nolerp_ps  the same without the lerp: the bilinear written, t2 not read
// The price of a fold of stacked additive sheets (port/render/rd_sheet_price.h): one full-target
// draw in place of a run of sheets, t1 the run's texture through s1 (bilinear), t2 SCENE's depth
// (read-only in the fog's pass) or the dummy:
//   adreno_fold_ps       g_param.x layers N (at most 32): per layer one bilinear tap of t1 at the
//                        pixel through the layer's own affine map (scale and offset from the
//                        layer's index), the term min(floor(T C / 128), 255) then
//                        floor(term FIX_i / 128) as the GS's premultiplied add floors it,
//                        summed, clamped once; with g_param.y non-zero one load of t2 and per
//                        layer the compare Z_i >= D selecting its term (every tap still made);
//                        g_param.zw the target's 1 / w, 1 / h; the output's alpha 0.5.  A loop
//                        over a run-time count, as the fold would draw.
#ifndef ICO_ADRENO_PROBE
#error "adreno_probe.hlsl: ICO_ADRENO_PROBE=1 (const), 2 (point), 3 (bilinear), 4 to 9 (mb_*), 10 (fold)"
#endif
#define ICO_FX_FRAME 1
#include "fx_sprite.hlsl"

float4 adreno_scale(float4 v)
{
    return v * (float(g_blend.x) * (1.0 / 255.0));
}

#if ICO_ADRENO_PROBE == 1
float4 adreno_const_ps(float4 pos : SV_Position) : SV_Target0
{
    return adreno_scale(float4(g_col) * (1.0 / 255.0));
}
#endif

#if ICO_ADRENO_PROBE == 2
float4 adreno_point_ps(float4 pos : SV_Position) : SV_Target0
{
    return adreno_scale(g_texture.Load(int3(int2(pos.xy), 0)));
}
#endif

#if ICO_ADRENO_PROBE == 3
float4 adreno_bilinear_ps(float4 pos : SV_Position) : SV_Target0
{
    const float2 uv = (pos.xy + 0.25) / g_tex.zw;
    return adreno_scale(g_texture.SampleLevel(g_sampler, uv, 0.0));
}
#endif

#if ICO_ADRENO_PROBE >= 4
// the fragment's texel in t1, held two texels inside t1 (the four loads' reach)
int2 adreno_mb_base(float4 pos)
{
    return min(int2(pos.xy), int2(g_tex.zw) - 2);
}

// a texel at a constant offset from B, the integer 0..255 as a float (post_lean.hlsl's PLN_LOAD)
#define ADR_MB_LOAD(T, B, DX, DY) floor(T.Load(int3(B, 0), int2(DX, DY)) * 255.0 + 0.5)

// the GS bilinear of t1's four texels by the DrawCB's sixteenths (fx_mblur_axis_ps's statements)
float3 adreno_mb_cs(float4 pos)
{
    const int2 b = adreno_mb_base(pos);
    const float fu = float(g_col.x) * 0.0625, fv = float(g_col.y) * 0.0625;
    const float3 t00 = ADR_MB_LOAD(g_texture, b, 0, 0).rgb;
    const float3 t10 = ADR_MB_LOAD(g_texture, b, 1, 0).rgb;
    const float3 t01 = ADR_MB_LOAD(g_texture, b, 0, 1).rgb;
    const float3 t11 = ADR_MB_LOAD(g_texture, b, 1, 1).rgb;
    const float3 top = t00 + floor((t10 - t00) * fu);
    const float3 bot = t01 + floor((t11 - t01) * fu);
    return top + floor((bot - top) * fv);
}
#endif

#if ICO_ADRENO_PROBE == 4
float4 adreno_mb_d1_ps(float4 pos : SV_Position) : SV_Target0
{
    return g_texture.Load(int3(adreno_mb_base(pos), 0));
}
#endif

#if ICO_ADRENO_PROBE == 5
float4 adreno_mb_d4_ps(float4 pos : SV_Position) : SV_Target0
{
    const int3 b = int3(adreno_mb_base(pos), 0);
    return (g_texture.Load(b, int2(0, 0)) + g_texture.Load(b, int2(1, 0)) +
            g_texture.Load(b, int2(0, 1)) + g_texture.Load(b, int2(1, 1))) *
           0.25;
}
#endif

#if ICO_ADRENO_PROBE == 6
float4 adreno_mb_s1_ps(float4 pos : SV_Position) : SV_Target0
{
    return g_dest.Load(int3(int2(pos.xy), 0));
}
#endif

#if ICO_ADRENO_PROBE == 7
float4 adreno_mb_d1s1_ps(float4 pos : SV_Position) : SV_Target0
{
    return (g_texture.Load(int3(adreno_mb_base(pos), 0)) + g_dest.Load(int3(int2(pos.xy), 0))) *
           0.5;
}
#endif

#if ICO_ADRENO_PROBE == 8
float4 adreno_mb_full_ps(float4 pos : SV_Position) : SV_Target0
{
    const float3 cs = adreno_mb_cs(pos);
    const float3 cd = ADR_MB_LOAD(g_dest, int2(pos.xy), 0, 0).rgb;
    const float3 o = cd + floor((cs - cd) * (float(g_blend.y) * 0.0078125));
    return float4(o * (1.0 / 255.0), 128.0 * (1.0 / 255.0));
}
#endif

#if ICO_ADRENO_PROBE == 9
float4 adreno_mb_nolerp_ps(float4 pos : SV_Position) : SV_Target0
{
    return float4(adreno_mb_cs(pos) * (1.0 / 255.0), 128.0 * (1.0 / 255.0));
}
#endif

#if ICO_ADRENO_PROBE == 10
float4 adreno_fold_ps(float4 pos : SV_Position) : SV_Target0
{
    const uint n = min(uint(g_param.x), 32u);
    const bool zt = g_param.y != 0.0;
    const float d = zt ? g_dest.Load(int3(int2(pos.xy), 0)).r : 0.0;
    const float2 p = pos.xy * g_param.zw;
    const float c = float(g_col.x);
    float3 sum = float3(0.0, 0.0, 0.0);
    for (uint i = 0u; i < n; i++) {
        const float fi = float(i);
        const float2 uv = p * (0.75 + 0.03 * fi) + float2(0.11 * fi, 0.07 * fi);
        const float3 t = floor(g_texture.SampleLevel(g_sampler, uv, 0.0).rgb * 255.0 + 0.5);
        const float3 cs = min(floor(t * c * (1.0 / 128.0)), 255.0);
        const float3 term = floor(cs * (8.0 + 3.0 * fi) * (1.0 / 128.0));
        const float zi = (fi + 0.5) / float(n);
        sum += (!zt || zi >= d) ? term : float3(0.0, 0.0, 0.0);
    }
    return float4(min(sum, 255.0) * (1.0 / 255.0), 0.5);
}
#endif
