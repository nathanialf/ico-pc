// blit_fold.hlsl: the present fold's entries (port/render/rd_present_fold.c,
// port/render/rd_fold_float.c; docs/port/RENDER_POST.md "The present fold"),
// behind blit_vs; moved out of blit_straight.hlsl, whose entries are one basic
// block with no branch on a DrawCB word: these branch on the strips, the crack
// fill at the end, the fades fold and the colour adjustment.
//
//   blit_fold_ps       (BF_ENTRY 1) the present fold (port/render/rd_present_fold.c;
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
//   blit_fold_float_ps (BF_ENTRY 2) the same present fold with g in float
//                      alone (reduce_float.hlsli: the steps and MODULATE with
//                      TCC, exact on 8-bit values; port/render/rd_fold_float.c
//                      takes it for MODULATE with TCC behind its start-up
//                      self-test against blit_fold_ps): the same texel, the
//                      same strips and crack fill, the same colour adjustment
#if !defined(BF_ENTRY)
#error "blit_fold.hlsl: BF_ENTRY 1 (the present fold), 2 (the present fold in float)"
#endif
// the crack fill at the end's mode bits (EARLY) in g_blend.w, not g_mode.x (the
// reduction's TFX flags: its TCC is EARLY's bit); no GATHER (s1 is the
// strips' LINEAR sampler, and the CPU never asks it)
#define CRACK_MODE_WORD g_blend.w
#define CRACK_NO_GATHER
#include "blit.hlsl"
#if BF_ENTRY == 2
#include "reduce_float.hlsli"
#endif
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

#if BF_ENTRY == 1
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

#if BF_ENTRY == 2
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
