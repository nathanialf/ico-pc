// post_lean.hlsl: the glow's paste and the motion blur by lean entries for
// the one DrawCB each draws on every picture of the play-through
// (port/render/rd_post_lean.c says what, why and why exact; docs/port/
// RENDER_PERF_2.md, "The paste's and the motion blur's lean entries").
//
// Both draws cover the whole picture (3042 x 1438 of SCENE on the Pixel 4
// XL) and are straight-line already (glow_straight.hlsl fx_paste_straight_ps,
// fx_straight.hlsl fx_straight_mblur_ps).  What is left in them is the
// arithmetic of every texel: the GS bilinear in 32-bit integers (twelve
// integer multiplies a texel), MODULATE by RGBAQ, the paste's premultiplied
// add by FIX, the motion blur's PABE, COLCLAMP and its alpha.  The committed
// fixtures draw every paste and every motion blur with RGBAQ 128 128 128 128
// (47 pastes with FIX 128; 25 motion blurs with FIX 24, 32 or 36: build-host's
// postcases.py), where those steps are the identity:
//   MODULATE   min((t c) >> 7, 255) with c 128 is t (t <= 255)
//   the paste's premultiplied add   min(|(o FIX) >> 7|, 255) with FIX 128 is o
//   the motion blur's alpha   TEXA mode 0 gives the RGB24 texel A 0x80, so
//              As = (128 128) >> 7 = 128: PABE never leaves Cs (As's MSB
//              set) and FBA's bit is already in it; the written alpha is 128
//   COLCLAMP   Cd + (((Cs - Cd) FIX) >> 7) with FIX <= 128 lies between Cd
//              and Cs, both 0..255: the clamp never acts
// and the GS bilinear's steps a + (((b - a) f) >> 4) are exact in floats:
// a, b integers 0..255 and f 0..15, so (b - a) (f / 16) is a multiple of
// 1/16 within 255 (exact in a float's 24 bits), floor() is the arithmetic
// shift's rounding for either sign, and the sum an integer; the motion
// blur's ((Cs - Cd) FIX) >> 7 the same with FIX / 128.  So each entry
// computes the same integers as the one it replaces, as floats.  The texel's
// position (the GS coordinate, U and V by gs_div_trunc_rcp, the source's
// scale and crop) is the replaced entry's statements unchanged.
//
//   fx_paste_lean_ps  (ICO_FX_FRAME=1 ICO_FX_PASTE=1 POST_LEAN=1) for
//       fx_paste_straight_ps where RGBAQ is 128 128 128 128, FIX 128 and FBA
//       off: the bilinear texel written as it is
//   fx_mblur_lean_ps  (ICO_FX_MBLUR=1 POST_LEAN=2) for fx_straight_mblur_ps
//       where RGBAQ is 128 128 128 128 and FIX at most 128: the bilinear
//       texel's RGB lerped with the snapshot's by FIX / 128, alpha 128
// The CPU admits a draw only where the straight-line entry took it (its
// inside: every tap inside the source and its TEX0 size) and the words
// above hold (rd__post_lean_why); a start-up self-test compares the split
// (this entry inside, the replaced entry beside it) with the replaced entry
// drawn whole, byte for byte (rd__post_lean_selftest).
#if !defined(POST_LEAN) || (POST_LEAN == 1 && !defined(ICO_FX_PASTE)) ||                           \
    (POST_LEAN == 2 && !defined(ICO_FX_MBLUR)) || (POST_LEAN == 3 && !defined(ICO_FX_BLEND))
#error "post_lean.hlsl: POST_LEAN=1 with ICO_FX_PASTE, 2 with ICO_FX_MBLUR, 3 with ICO_FX_BLEND"
#endif
#include "fx_sprite.hlsl"

// the texel's GS position X, Y (12.4): fx_straight.hlsl fxs_gs_pos and
// glow_straight.hlsl gls_gs_pos, statement for statement
int2 pln_gs_pos(float2 pos)
{
    const float2 fp = pos + float2(g_vpo.z, 0.0);
    const float2 fc = fp / g_z.yz;
    const int2 gp = int2(floor((fc - 0.5) * 16.0 + 0.5));
    const int ox = int(round(g_origin.x * 16.0)), oy = int(round(g_origin.y * 16.0));
    return int2(ox + gp.x, oy + gp.y);
}

// U and V (fx_sprite_ps's su, sv), then the source's scale and crop:
// glow_straight.hlsl gls_uv for the paste (its build holds the scale 1 and
// the crop 0), fx_straight.hlsl fxs_uv for the motion blur
int2 pln_uv(int2 XY)
{
    const int x0 = int(g_param.x), y0 = int(g_param.y), x1 = int(g_param.z), y1 = int(g_param.w);
    const int u0 = int(g_uvRect.x), v0 = int(g_uvRect.y);
    const int u1 = int(g_uvRect.z), v1 = int(g_uvRect.w);
    const int u = u0 + gs_div_trunc_rcp((XY.x - x0) * (u1 - u0), x1 - x0, asfloat(g_aux1.x));
    const int v = v0 + gs_div_trunc_rcp((XY.y - y0) * (v1 - v0), y1 - y0, asfloat(g_aux1.y));
#if POST_LEAN == 1
    const float2 ss = fx_src_scale();
    const int crop16 = fx_src_crop16(); // 0 (a work buffer)
    return int2(int(round(float(u) * ss.x)) - crop16, int(round(float(v) * ss.y)));
#else
    const int crop16 = int(round(g_scale.z * g_tex.z * 16.0));
    return int2(int(round(float(u) * g_scale.x)) - crop16, int(round(float(v) * g_scale.y)));
#endif
}

// the texel at the constant offset (DX, DY) from B, the integer 0..255 as a
// float (fx_load's floor(x 255 + 0.5) without the conversion to uint)
#define PLN_LOAD(B, DX, DY) floor(g_texture.Load(int3(B, 0), int2(DX, DY)) * 255.0 + 0.5)

// a + (((b - a) f) >> 4) with f16 = f / 16: every value exact (above)
float4 pln_lerp4(float4 a, float4 b, float f16)
{
    return a + floor((b - a) * f16);
}
float3 pln_lerp3(float3 a, float3 b, float f16)
{
    return a + floor((b - a) * f16);
}

#if POST_LEAN == 1
float4 fx_paste_lean_ps(float4 pos : SV_Position) : SV_Target0
{
    const int2 c = pln_uv(pln_gs_pos(pos.xy)) - 8;
    const int2 base = c >> 4;
    const float fu = float(c.x & 15) * 0.0625, fv = float(c.y & 15) * 0.0625;
    // gs_bilerp across then down; TEXA leaves an RGBA32 texel as it is
    const float4 top = pln_lerp4(PLN_LOAD(base, 0, 0), PLN_LOAD(base, 1, 0), fu);
    const float4 bot = pln_lerp4(PLN_LOAD(base, 0, 1), PLN_LOAD(base, 1, 1), fu);
    // MODULATE by 128 and the premultiplied add by FIX 128: the identity;
    // FBA off (the gate)
    return pln_lerp4(top, bot, fv) * (1.0 / 255.0);
}
#endif

#if POST_LEAN == 2
float4 fx_mblur_lean_ps(float4 pos : SV_Position) : SV_Target0
{
    const int2 px = int2(pos.xy);
    const int2 c = pln_uv(pln_gs_pos(pos.xy)) - 8;
    const int2 base = c >> 4;
    const float fu = float(c.x & 15) * 0.0625, fv = float(c.y & 15) * 0.0625;
    // gs_bilerp's RGB (TEXA's alpha 128 everywhere: its lerp is 128)
    const float3 top = pln_lerp3(PLN_LOAD(base, 0, 0).rgb, PLN_LOAD(base, 1, 0).rgb, fu);
    const float3 bot = pln_lerp3(PLN_LOAD(base, 0, 1).rgb, PLN_LOAD(base, 1, 1).rgb, fu);
    const float3 cs = pln_lerp3(top, bot, fv); // MODULATE by 128: the identity
    // fx_dest, then ALPHA (Cs - Cd) FIX + Cd with FIX <= 128 (no clamp acts)
    const float3 cd = floor(g_dest.Load(int3(px, 0)).rgb * 255.0 + 0.5);
    const float3 o = cd + floor((cs - cd) * (float(g_blend.y) * 0.0078125));
    // As 128: PABE leaves the blend, FBA's bit already set
    return float4(o * (1.0 / 255.0), 128.0 * (1.0 / 255.0));
}
#endif

#if POST_LEAN == 3
// fx_aura_lean_ps (ICO_FX_BLEND=1 POST_LEAN=3; port/render/rd_aura_lean.c):
// fx_straight_aura_ps (fx_straight.hlsl fxs_bilinear with TEXA's RGBA32
// identity, ALPHA 0x44 and its flags) with every texel's arithmetic in
// floats.  The position statements (GS coordinate, U and V, the source's
// scale and crop) are fxs_gs_pos and fxs_uv's, unchanged (pln_gs_pos,
// pln_uv's second form).  The rest is exact in floats because every value
// is an integer or a fraction with a power-of-two denominator whose
// numerator stays within 2^24:
//   the GS bilinear   a + (((b - a) f) >> 4): (b - a) (f / 16), |b - a| <= 255,
//                     f <= 15, then floor (the arithmetic shift's rounding)
//   MODULATE, TCC     min((t c) >> 7, 255) per channel: t c <= 65025, / 128
//   ALPHA 0x44        ((Cs - Cd) As >> 7) + Cd: |Cs - Cd| As <= 65025, / 128,
//                     floor; COLCLAMP 1 clamps to 0..255
//   PABE              Cs where As's MSB is clear (As < 128), else the blend
//   FBA               As | 0x80: As + 128 where As < 128
// No RGBAQ is assumed (the aura's paste draws 64 64 64 128).  The CPU swaps
// it in only over fx_straight_aura_ps's inside (rd__aura_lean_pick); its
// start-up self-test is fx_straight_aura_ps's own, with this entry inside
// (rd_fx_straight.c rd__fx_straight_check_inside).
float4 fx_aura_lean_ps(float4 pos : SV_Position) : SV_Target0
{
    const int2 px = int2(pos.xy);
    const int2 c = pln_uv(pln_gs_pos(pos.xy)) - 8;
    const int2 base = c >> 4;
    const float fu = float(c.x & 15) * 0.0625, fv = float(c.y & 15) * 0.0625;
    const float4 top = pln_lerp4(PLN_LOAD(base, 0, 0), PLN_LOAD(base, 1, 0), fu);
    const float4 bot = pln_lerp4(PLN_LOAD(base, 0, 1), PLN_LOAD(base, 1, 1), fu);
    const float4 t = pln_lerp4(top, bot, fv);
    // fx_tfx: MODULATE with TCC by RGBAQ (0..255)
    const float4 cs = min(floor(t * float4(g_col) * 0.0078125), 255.0);
    // fx_dest, then the blend by As with COLCLAMP
    const float3 cd = float3(fx_dest(px).rgb);
    const float3 bl = clamp(cd + floor((cs.rgb - cd) * (cs.a * 0.0078125)), 0.0, 255.0);
    const uint fl = g_mode.x;
    const bool low = cs.a < 128.0;
    const float3 rgb = ((fl & FXF_PABE) != 0u && low) ? cs.rgb : bl;
    const float a = ((fl & FXF_FBA) != 0u && low) ? cs.a + 128.0 : cs.a;
    return float4(rgb, a) * (1.0 / 255.0);
}
#endif
