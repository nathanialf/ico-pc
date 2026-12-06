// reduce_rows.hlsl: the rc bench's reduction rows (port/render/rd_reduce_rows.c;
// docs/port/ANDROID_DIAGNOSTICS_BENCH.md "The reduction's per-pixel work"): the
// reduction's sprite at one SCENE texel a DISPLAY texel drawn by other bodies
// in its place, behind sprite_vs, to split its per-pixel cost.  One block
// each, no loop, no branch.  g_param.xy (rd_reduce_rows.c, the reduction's
// DrawCB alone) the whole offset from the pixel to its SCENE texel.
//   RR_ENTRY 1 reduce_row_copy_ps       the present's plain copy (blit_copy_ps:
//                                       one Sample at the interpolated uv),
//                                       one output, drawn without a blend
//   RR_ENTRY 2 reduce_row_copy_dual_ps  the same in the reduction's state:
//                                       c1 the texel's alpha / 128 (its
//                                       dual-source output)
//   RR_ENTRY 3 reduce_row_load_ps       RR_ENTRY 2 with the texel read by Load
//                                       at the pixel plus the offset
//   RR_ENTRY 4 reduce_row_float_ps      RR_ENTRY 3 with the tint and the fades
//                                       fold in float (reduce_float.hlsli): the
//                                       candidate, the bytes of today's entry
//   RR_ENTRY 5 reduce_row_const_uv_ps   RR_ENTRY 2 with every pixel sampling
//                                       one constant SCENE texel (the uv a
//                                       constant): no spread of reads
//   RR_ENTRY 6 reduce_row_const_ps      RR_ENTRY 2's outputs with no texture
//                                       read: a constant colour, the fill and
//                                       DISPLAY's store alone
#if !defined(RR_ENTRY) || RR_ENTRY < 1 || RR_ENTRY > 6
#error "reduce_rows.hlsl: RR_ENTRY 1..6"
#endif
#include "sprite.hlsl"
#include "reduce_float.hlsli"

// the texel a Load reads: held inside the texture, as reduce_float.hlsl's
// rf_texel (the whole offset puts the last column or row past the edge)
int2 rr_texel(float2 q)
{
    uint w, h;
    g_texture.GetDimensions(w, h);
    return clamp(int2(q), int2(0, 0), int2(int(max(w, 1u)) - 1, int(max(h, 1u)) - 1));
}

#if RR_ENTRY == 1
float4 reduce_row_copy_ps(SpriteVSOut i) : SV_Target0
{
    return g_texture.Sample(g_sampler, i.uv);
}
#else
DualOut rr_out(float4 c0, float as)
{
    DualOut o;
    o.c0 = c0;
    o.c1 = float4(as, as, as, as) * (1.0 / 128.0);
    return o;
}

#if RR_ENTRY == 2
DualOut reduce_row_copy_dual_ps(SpriteVSOut i)
{
    const float4 s = g_texture.Sample(g_sampler, i.uv);
    return rr_out(s, floor(s.a * 255.0 + 0.5));
}
#elif RR_ENTRY == 5
DualOut reduce_row_const_uv_ps(SpriteVSOut i)
{
    const float4 s = g_texture.Sample(g_sampler, float2(0.5, 0.5));
    return rr_out(s, floor(s.a * 255.0 + 0.5));
}
#elif RR_ENTRY == 6
DualOut reduce_row_const_ps(SpriteVSOut i)
{
    return rr_out(float4(0.25, 0.5, 0.75, 0.5), 64.0);
}
#elif RR_ENTRY == 3
DualOut reduce_row_load_ps(SpriteVSOut i)
{
    const float4 s = g_texture.Load(int3(rr_texel(float2(int2(i.pos.xy)) + g_param.xy), 0));
    return rr_out(s, floor(s.a * 255.0 + 0.5));
}
#else
DualOut reduce_row_float_ps(SpriteVSOut i)
{
    const float2 q = floor(i.pos.xy) + g_param.xy;
    float4 t = rf_bytes(g_texture.Load(int3(rr_texel(q), 0)));
    t = rf_fold(t, q.y, g_aux0, g_aux1.x, g_aux1.y, g_aux1.z);
    const float4 c = rf_modulate(t, floor(i.col + 0.5));
    return rr_out(c * (1.0 / 255.0), c.a);
}
#endif
#endif
