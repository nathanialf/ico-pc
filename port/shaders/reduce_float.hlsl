// reduce_float.hlsl: the reduction's draw at one SCENE texel a DISPLAY texel
// (port/render/rd_reduce_float.c; docs/port/RENDER_PERF_2.md "The reduction's
// texel function in float"), behind sprite_vs, in place of the entry that
// draws it today (sprite_reduce_ps, sprite_comp_ps or the straight-line
// entries of sprite_straight.hlsl SS_IN 1 and 4).  The texel by Load at the
// pixel plus the window's whole offset (g_param.xy, written by
// rd_reduce_float.c into the reduction's DrawCB alone), g in float alone on
// per-pixel data (reduce_float.hlsli): no uint or int arithmetic on the
// texel, no loop, no branch.  Dual-source only (the reduction's key draws
// without a blend; c1 the texel function's alpha / 128 as gs_dual_out).
//   RF_ENTRY 1 reduce_float_tex_ps    the TEX case: MODULATE with TCC
//   RF_ENTRY 2 reduce_float_fades_ps  the TEX_FADES case: the fades fold's
//                                     one to four steps, then MODULATE
//   RF_ENTRY 3 reduce_float_copy_ps   the TEX case where the CPU sees the
//                                     identity (MODULATE with TCC, the tint
//                                     0x80 on every channel of both
//                                     vertices): the texel itself, no
//                                     arithmetic but its alpha's byte for c1
#if !defined(RF_ENTRY) || RF_ENTRY < 1 || RF_ENTRY > 3
#error "reduce_float.hlsl: RF_ENTRY 1..3"
#endif
#include "sprite.hlsl"
#include "reduce_float.hlsli"

// the texel read: the whole offset can put the last column or row past
// SCENE's edge (the Pixel 4 XL's (1, 0), the 2x setting's (1, 1)), where a
// Load is not defined (zero on some devices, the edge on others); the
// sprite this draw replaces reads the edge texel there (its sampler's
// CLAMP), so the coordinate is held inside the texture as
// reduce_window.hlsl holds it
int2 rf_texel(float2 q)
{
    uint w, h;
    g_texture.GetDimensions(w, h);
    return clamp(int2(q), int2(0, 0), int2(int(max(w, 1u)) - 1, int(max(h, 1u)) - 1));
}

DualOut rf_out(float4 c0, float as)
{
    DualOut o;
    o.c0 = c0;
    o.c1 = float4(as, as, as, as) * (1.0 / 128.0);
    return o;
}

#if RF_ENTRY == 3
DualOut reduce_float_copy_ps(SpriteVSOut i)
{
    const float4 s = g_texture.Load(int3(rf_texel(float2(int2(i.pos.xy)) + g_param.xy), 0));
    return rf_out(s, floor(s.a * 255.0 + 0.5));
}
#else
#if RF_ENTRY == 1
DualOut reduce_float_tex_ps(SpriteVSOut i)
#else
DualOut reduce_float_fades_ps(SpriteVSOut i)
#endif
{
    const float2 q = floor(i.pos.xy) + g_param.xy;
    float4 t = rf_bytes(g_texture.Load(int3(rf_texel(q), 0)));
#if RF_ENTRY == 2
    t = rf_fold(t, q.y, g_aux0, g_aux1.x, g_aux1.y, g_aux1.z);
#endif
    const float4 c = rf_modulate(t, floor(i.col + 0.5));
    return rf_out(c * (1.0 / 255.0), c.a);
}
#endif
