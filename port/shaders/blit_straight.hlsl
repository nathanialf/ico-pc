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
//   soft_fold_one_fades_ps, soft_fold_two_fades_ps  (BS_ENTRY 5, 6) the same
//                      with the fades fold on (DF_FOLD: the reduction of a
//                      picture whose full-picture fade sprites were folded
//                      in, rd_fades_fold.c): its at most four steps written
//                      out, each taken by a select where gs_fold_applies
//                      says (the step's count, its bars' rows: data and the
//                      texel's row, no branch), in soft_fold_ps's order
//   blit_fold_ps       (BS_ENTRY 7) the present fold (port/render/rd_present_fold.c;
//                      docs/port/RENDER_POST.md "The present fold"): the
//                      present at one DISPLAY texel a pixel reading SCENE
//                      where the reduction was not drawn, and DISPLAY drawn
//                      from SCENE on demand.  DISPLAY's texel x under the
//                      pixel is floor(uv g_tex.xy) (blit_vs's uv: the box,
//                      the crop, the mirror and the turns), its SCENE texel
//                      q = x + g_scale.xy clamped to SCENE.  Columns below
//                      g_aux1.z's low half (the left strip) and from its high
//                      half (the right strip) are the open border's repeated
//                      columns: SCENE sampled with s1 (the reduction's LINEAR
//                      CLAMP sampler) at the one normalised U the reduction's
//                      strip sprite samples (g_scale.z left, g_scale.w right,
//                      a constant the CPU computes once and both paths read)
//                      and row q.y's centre; every other column SCENE's texel
//                      q by Load.  Then blit_scene_g (the fades fold's steps,
//                      the texture function with the tint), then the colour
//                      adjustment where g_mode.w bit 0 says (blit_tone_ps's).
//                      With the crack fill at the end (g_blend.w bit 16) a middle
//                      texel q that crack_fill_ps's test (crack_test.hlsli,
//                      on SCENE's depth at t2) finds a crack reads its
//                      nearer end's texel instead: the fill moved to the
//                      frame's last read of SCENE.  The fades fold's steps
//                      take the letterbox bars (g_mode.z: the bars' SCENE
//                      rows, below its low half and from its high half, as
//                      sprite_fold's g_aux1.z; a bars-only step on a bar's
//                      row alone, gs_fold_applies at SCENE row q.y)
//   blit_fold_float_ps (BS_ENTRY 8) the same present fold with g in float
//                      alone (reduce_float.hlsli: the steps and MODULATE with
//                      TCC, exact on 8-bit values; port/render/rd_fold_float.c
//                      takes it for MODULATE with TCC behind its start-up
//                      self-test against blit_fold_ps): the same texel, the
//                      same strips and crack fill, the same colour adjustment
#if !defined(BS_ENTRY)
#error "blit_straight.hlsl: BS_ENTRY 1 (copy), 2 (copy with tone), 3 (fold one), 4 (fold two), 5 and 6 (with the fades fold), 7 (the present fold), 8 (the present fold in float)"
#endif
#if BS_ENTRY == 7 || BS_ENTRY == 8
// the crack fill at the end's mode bits (EARLY) in g_blend.w, not g_mode.x (the
// reduction's TFX flags: its TCC is EARLY's bit); no GATHER (s1 is the
// strips' LINEAR sampler, and the CPU never asks it)
#define CRACK_MODE_WORD g_blend.w
#define CRACK_NO_GATHER
#endif
#include "blit.hlsl"
#if BS_ENTRY == 8
#include "reduce_float.hlsli"
#endif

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

#if BS_ENTRY >= 3 && BS_ENTRY <= 6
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

#if BS_ENTRY == 5 || BS_ENTRY == 6
// a select of two values, both evaluated (HLSL 2021's ?: short-circuits and
// becomes a branch; 2018's, the D3D11 build's and FXC's, is a select)
#if defined(__HLSL_VERSION) && __HLSL_VERSION >= 2021
#define BS_SEL(C, A, B) select(C, A, B)
#else
#define BS_SEL(C, A, B) ((C) ? (A) : (B))
#endif
// gs_fold_applies(k, meta, bars, y) in bits, no short-circuit operator (HLSL
// 2021's && and || branch): k below the count, and the step not bars-only or
// the row on a bar
bool bs_fold_applies(uint k, uint meta, uint bars, int y)
{
    const uint band = (meta >> (4u + k)) & 1u;
    const uint bar = uint(y < int(bars & 0xFFFFu)) | uint(y >= int(bars >> 16));
    const uint inCount = uint(k < (meta & 7u));
    return (inCount & ((1u - band) | bar)) != 0u;
}

// step K (source word S): soft_fold_ps's statement under gs_fold_applies
#define BS_FADE_STEP(K, S)                                                                         \
    {                                                                                              \
        const uint4 f = uint4(gs_fold_ch(S, 0u, t.r, fr), gs_fold_ch(S, 1u, t.g, fr),              \
                              gs_fold_ch(S, 2u, t.b, fr), (alphas >> (8u * K)) & 255u);            \
        t = BS_SEL(bs_fold_applies(K, meta, bars, q.y), f, t);                                     \
    }
#endif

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
#if BS_ENTRY == 4 || BS_ENTRY == 6
    {
        const float2 uv = float2(qf.x * g_uvRect.x + g_uvRect.y, qf.y * g_uvRect.z + g_uvRect.w);
        const float4 tf = g_softSecond.SampleLevel(g_sampler, uv, 0.0);
        t = bs_lerp(t, bs_comp_texel(tf, g_blend.z), (b >> 8) & 255u);
    }
#endif
#if BS_ENTRY == 5 || BS_ENTRY == 6
    // soft_fold_ps's fades fold, its loop written out for the at most four
    // steps the CPU admits (aux1.x & 7 in 1..4): step k where
    // gs_fold_applies(k, ...) holds (k below the count, a bars-only step on
    // a bar's row), each step's arithmetic as there, taken by a select
    {
        const uint meta = g_aux1.x, alphas = g_aux1.y, bars = g_aux1.z;
        const int fr = BS_SEL((meta & 8u) != 0u, 64, 0);
        BS_FADE_STEP(0u, g_aux0.x)
        BS_FADE_STEP(1u, g_aux0.y)
        BS_FADE_STEP(2u, g_aux0.z)
        BS_FADE_STEP(3u, g_aux0.w)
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

#if BS_ENTRY == 5
float4 soft_fold_one_fades_ps(BlitVSOut i) : SV_Target0
{
    return bs_soft_fold(i);
}
#endif

#if BS_ENTRY == 6
float4 soft_fold_two_fades_ps(BlitVSOut i) : SV_Target0
{
    return bs_soft_fold(i);
}
#endif

#if BS_ENTRY == 7 || BS_ENTRY == 8
// the present fold's SCENE sample under the pixel (0..1 a channel) and its
// SCENE texel q (the row the fades fold's bars test)
float4 bs_fold_sample(BlitVSOut i, out int2 q)
{
    uint w, h;
    g_texture.GetDimensions(w, h);
    const int2 last = int2(int(max(w, 1u)), int(max(h, 1u))) - int2(1, 1);
    const int2 x = int2(floor(i.uv * g_tex.xy));
    q = clamp(x + int2(g_scale.xy), int2(0, 0), last);
    const uint cols = g_aux1.z;
    const bool left = x.x < int(cols & 0xFFFFu);
    const bool right = x.x >= int(cols >> 16);
    float4 s;
    [branch] if (left || right) {
        // the strip's sample: its constant U, the row's centre (a vertical
        // weight of 0 at 8 sub-texel bits, as the reduction's V within
        // 1/1024 texel of it gets)
        const float u = left ? g_scale.z : g_scale.w;
        const float v = (float(q.y) + 0.5) / float(last.y + 1);
        s = g_texture.SampleLevel(g_sampler, float2(u, v), 0.0);
    } else {
        // the crack fill at the end (port/render/rd_crack_end.c; g_blend.w bit 16):
        // crack_fill_ps's test at SCENE texel q on SCENE's depth (t2), the
        // reach g_blend.xy, the share g_blend.z's bits, EARLY g_blend.w bit 2;
        // a crack reads the texel of its nearer end, as the fill copies it
        int2 c = q;
        [branch] if ((g_blend.w & 0x10000u) != 0u) {
            uint zw, zh;
            g_sceneDepth.GetDimensions(zw, zh);
            int2 from;
            if (crack_at(g_sceneDepth, q, int2(int(zw), int(zh)), int2(g_blend.xy),
                         asfloat(g_blend.z), from)) {
                c = from;
            }
        }
        s = g_texture.Load(int3(c, 0));
    }
    return s;
}
#endif

#if BS_ENTRY == 7
// blit_scene_g with the bars: step k where gs_fold_applies(k, meta, bars,
// y) says (the step's count, a bars-only step on a bar's row alone)
float4 bs_fold_g(uint4 t, int y)
{
    [branch] if ((g_mode.x & DF_FOLD) != 0u)
    {
        const uint meta = g_aux1.x, alphas = g_aux1.y, bars = g_mode.z;
        const int r = (meta & 8u) != 0u ? 64 : 0;
        [loop] for (uint k = 0u; k < (meta & 7u); k++)
        {
            // step k without a dynamic index into the constant block (FXC)
            const uint s =
                k == 0u ? g_aux0.x : (k == 1u ? g_aux0.y : (k == 2u ? g_aux0.z : g_aux0.w));
            [branch] if (gs_fold_applies(k, meta, bars, y))
            {
                t = uint4(gs_fold_ch(s, 0u, t.r, r), gs_fold_ch(s, 1u, t.g, r),
                          gs_fold_ch(s, 2u, t.b, r), (alphas >> (8u * k)) & 255u);
            }
        }
    }
    return float4(gs_texture_function(t, g_col, g_mode.x)) * (1.0 / 255.0);
}

float4 blit_fold_ps(BlitVSOut i) : SV_Target0
{
    int2 q;
    const uint4 t = uint4(floor(bs_fold_sample(i, q) * 255.0 + 0.5));
    float4 c = bs_fold_g(t, q.y);
    [branch] if ((g_mode.w & 1u) != 0u) {
        c.rgb = saturate(tone_adjust(c.rgb, g_param));
    }
    return c;
}
#endif

#if BS_ENTRY == 8
float4 blit_fold_float_ps(BlitVSOut i) : SV_Target0
{
    int2 q;
    float4 t = rf_bytes(bs_fold_sample(i, q));
    [branch] if ((g_mode.x & DF_FOLD) != 0u) {
        t = rf_fold(t, float(q.y), g_aux0, g_aux1.x, g_aux1.y, g_mode.z);
    }
    float4 c = rf_modulate(t, float4(g_col)) * (1.0 / 255.0);
    [branch] if ((g_mode.w & 1u) != 0u) {
        c.rgb = saturate(tone_adjust(c.rgb, g_param));
    }
    return c;
}
#endif
