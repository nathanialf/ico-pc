// blit_straight.hlsl: the straight-line entries of the full-window and
// full-DISPLAY blits (port/render/rd_sprite_straight.c; docs/port/RENDER_PERF_2.md,
// "Straight-line entries"), behind blit_vs: one basic block, no loop, no
// branch on a DrawCB word, each for the one DrawCB form its caller draws,
// statement for statement what the entry it replaces computes for it.
//
//   blit_copy_ps       blit_ps for the present's DrawCB (rd_present.c blit:
//                      DF_TEXTURED with TCC under MODULATE, the vertex colour
//                      0x80 on every channel, an RGBA32 texel): the texel,
//                      as (t 0x80) >> 7 = t at most 255 leaves it
//   blit_copy_tone_ps  blit_tone_ps for the same, the colour adjustment after
//   soft_fold_one_ps   soft_fold_ps for one composite (g_blend.x bit 24 alone)
//   soft_fold_two_ps   and for two (bits 24 and 25): each composite's
//                      texture function MODULATE with TCC and no FBA, the
//                      fixed-function blender's rounding (64), no fades fold,
//                      the reduction's g MODULATE with TCC (the tint g_col
//                      read as data); the clamp to SCENE arithmetic, as there
#if !defined(BS_ENTRY)
#error "blit_straight.hlsl: BS_ENTRY 1 (copy), 2 (copy with tone), 3 (fold one), 4 (fold two)"
#endif
#include "blit.hlsl"

#if BS_ENTRY == 1 || BS_ENTRY == 2
// blit_color for the present's DrawCB: the sampler's texel through TEXA's
// RGBA32 (no change) and MODULATE by 0x80 (no change)
uint4 bs_texel(float2 uv)
{
    return uint4(floor(g_texture.Sample(g_sampler, uv) * 255.0 + 0.5));
}
#endif

#if BS_ENTRY == 1
float4 blit_copy_ps(BlitVSOut i) : SV_Target0
{
    return float4(bs_texel(i.uv)) * (1.0 / 255.0);
}
#endif

#if BS_ENTRY == 2
float4 blit_copy_tone_ps(BlitVSOut i) : SV_Target0
{
    float4 c = float4(bs_texel(i.uv)) * (1.0 / 255.0);
    c.rgb = saturate(tone_adjust(c.rgb, g_param));
    return c;
}
#endif

#if BS_ENTRY == 3 || BS_ENTRY == 4
// soft_fold_texel for MODULATE with TCC, no FBA
uint4 bs_comp_texel(float4 tf, uint col)
{
    const uint4 t = uint4(floor(tf * 255.0 + 0.5));
    const uint4 c = uint4(col & 255u, (col >> 8) & 255u, (col >> 16) & 255u, col >> 24);
    return uint4(gs_tfx_modulate4(t, c).rgb, gs_tfx_mod(t.a, c.a));
}

// soft_fold_blend_ch with r 64 (the fixed-function blender's arithmetic)
uint bs_blend_ch(uint cs, uint cd, uint k)
{
    const uint f = (k * 255u + 64u) >> 7;
    return (cs * f + cd * (255u - f) + 127u) / 255u;
}

uint4 bs_lerp(uint4 d, uint4 s, uint k)
{
    return uint4(bs_blend_ch(s.r, d.r, k), bs_blend_ch(s.g, d.g, k), bs_blend_ch(s.b, d.b, k), s.a);
}

float4 bs_soft_fold(BlitVSOut i)
{
    uint w, h;
    g_texture.GetDimensions(w, h);
    const int2 last = int2(int(max(w, 1u)), int(max(h, 1u))) - int2(1, 1);
    const int2 q = clamp(int2(i.pos.xy) + int2(g_scale.xy), int2(0, 0), last);
    uint4 t = uint4(floor(g_texture.Load(int3(q, 0)) * 255.0 + 0.5));
    const float2 qf = float2(q);
    const uint b = g_blend.x;
    {
        const float2 uv = float2(qf.x * g_param.x + g_param.y, qf.y * g_param.z + g_param.w);
        const float4 tf = g_softFirst.SampleLevel(g_sampler, uv, 0.0);
        t = bs_lerp(t, bs_comp_texel(tf, g_blend.y), b & 255u);
    }
#if BS_ENTRY == 4
    {
        const float2 uv = float2(qf.x * g_uvRect.x + g_uvRect.y, qf.y * g_uvRect.z + g_uvRect.w);
        const float4 tf = g_softSecond.SampleLevel(g_sampler, uv, 0.0);
        t = bs_lerp(t, bs_comp_texel(tf, g_blend.z), (b >> 8) & 255u);
    }
#endif
    // gs_texture_function's MODULATE with TCC, the tint
    return float4(uint4(gs_tfx_modulate4(t, g_col).rgb, gs_tfx_mod(t.a, g_col.a))) * (1.0 / 255.0);
}
#endif

#if BS_ENTRY == 3
float4 soft_fold_one_ps(BlitVSOut i) : SV_Target0
{
    return bs_soft_fold(i);
}
#endif

#if BS_ENTRY == 4
float4 soft_fold_two_ps(BlitVSOut i) : SV_Target0
{
    return bs_soft_fold(i);
}
#endif
