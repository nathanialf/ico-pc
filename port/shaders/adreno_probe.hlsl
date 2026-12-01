// adreno_probe.hlsl: the rc bench's probe draws (port/render/rd_adreno_rows.h, the adreno rows
// PROBE_*): one full-target draw behind fx_rect_vs (a fullscreen triangle, the scissor the
// target) through the smallest pixel work of each kind, so the bench prices a full-target draw
// on a tile-based GPU by what it does a pixel and where it is drawn, apart from any effect's
// arithmetic.  Each entry is one block: no loop, no branch, no discard.
//   adreno_const_ps     the DrawCB's colour g_col / 255: no texture read
//   adreno_point_ps     one load of t1 at the fragment's own texel (Load at SV_Position)
//   adreno_bilinear_ps  one filtered sample of t1 through s1 at the fragment's centre moved a
//                       quarter texel (a bilinear tap at a computed coordinate)
// The output: g_blend.x / 255 times what the entry read, its alpha the same, so a DrawCB with
// g_blend.x 0 writes 0 (the bench's exact form: the pipeline adds Cd under the constant blend
// with its constant 0, the alpha masked) and 255 writes what was read (the unblended form,
// priced).  The read cannot be dropped by the compiler: g_blend.x is a run-time word.
// Bindings and DrawCB: fx_sprite.hlsl's (t1 the texture, s1 its sampler, g_tex.zw t1's size).
#ifndef ICO_ADRENO_PROBE
#error "adreno_probe.hlsl: ICO_ADRENO_PROBE=1 (const), 2 (point) or 3 (bilinear)"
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
