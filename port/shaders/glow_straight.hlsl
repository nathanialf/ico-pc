// glow_straight.hlsl: the straight-line entries of the glow's paste, the
// glow's mask and the constant fold (port/render/rd_glow_straight.c;
// docs/port/RENDER_PERF_2.md, "The glow's paste, its mask and the constant
// fold"): no loop, no per-draw branch, no coverage or edge test, every texel
// load at a constant offset from one base texel.  Each entry is compiled
// from fx_sprite.hlsl's build of the entry it replaces (that file is not
// changed) and computes, statement for statement, what that build computes
// for the one case the committed fixtures draw (read from their commands,
// build-host's fxcases.py), over the destination texels the CPU proved
// covered by the sprite (and, textured, with every tap inside the source and
// its TEX0 size: rd_fx_straight.c rd__fx_straight_inside); the CPU draws the
// rest with the entry it replaces, under scissors in the same pass.
//
//   fx_paste_straight_ps  (ICO_FX_FRAME=1 ICO_FX_PASTE=1 GLOW_STRAIGHT=1)
//       fx_paste_ps for pasteFullScreenFlare (WORK3 over SCENE, 47 of 47 in
//       the fixtures): MODULATE with TCC, LINEAR, ALPHA 0x68 (Cs FIX + Cd)
//       through the premultiplied add; FIX, FBA, CLAMP either (arithmetic,
//       or the identity inside)
//   fx_mask_straight_ps   (ICO_FX_FRAME=1 ICO_FX_MASK=1 GLOW_STRAIGHT=2)
//       fx_mask_ps for makeMaskPatternToWork2 (SCENE's alpha into WORK2, 47
//       of 47): MODULATE with TCC, LINEAR, an RGBA32 source, the alpha test
//       ATST LESS with AFAIL KEEP (its discard, data, the one branch); AREF,
//       FBA, PABE, CLAMP either
//   fx_const_straight_ps  (ICO_FX_CONST=1 GLOW_STRAIGHT=3) fx_const_ps over
//       the texels the sprite covers: RGBAQ with FBA's bit (cleanUpFB's
//       sprites, the aura's paste over rows proven alpha 0)
// Each GS bilinear's four taps are Loads at offsets (0, 0), (1, 0), (0, 1),
// (1, 1) from the first.  A start-up self-test compares the split with the
// replaced entry drawn whole, byte for byte (rd__glow_straight_selftest).
#if !defined(GLOW_STRAIGHT) || (GLOW_STRAIGHT == 1 && !defined(ICO_FX_PASTE)) ||                  \
    (GLOW_STRAIGHT == 2 && !defined(ICO_FX_MASK)) || (GLOW_STRAIGHT == 3 && !defined(ICO_FX_CONST))
#error "glow_straight.hlsl: GLOW_STRAIGHT=1 with ICO_FX_PASTE, 2 with ICO_FX_MASK, 3 with ICO_FX_CONST"
#endif
#include "fx_sprite.hlsl"

#if GLOW_STRAIGHT != 3
// the texel's GS position X, Y (12.4) as fx_sprite_ps computes it (the
// divide made unconditionally: the CPU admits only a target above 1x on
// both axes, where fx_sprite_ps divides too)
int2 gls_gs_pos(float2 pos)
{
    const float2 fp = pos + float2(g_vpo.z, 0.0);
    const float2 fc = fp / g_z.yz;
    const int2 gp = int2(floor((fc - 0.5) * 16.0 + 0.5));
    const int ox = int(round(g_origin.x * 16.0)), oy = int(round(g_origin.y * 16.0));
    return int2(ox + gp.x, oy + gp.y);
}

// fx_sprite_ps's su, sv: U and V, then fx_src_scale and fx_src_crop16 (the
// paste's build holds them 1 and 0: the CPU admits it with the DrawCB's
// scale 1 and no crop, where these give the same; the mask's reads them)
int2 gls_uv(int2 XY)
{
    const int x0 = int(g_param.x), y0 = int(g_param.y), x1 = int(g_param.z), y1 = int(g_param.w);
    const int u0 = int(g_uvRect.x), v0 = int(g_uvRect.y);
    const int u1 = int(g_uvRect.z), v1 = int(g_uvRect.w);
    const int u = u0 + gs_div_trunc_rcp((XY.x - x0) * (u1 - u0), x1 - x0, asfloat(g_aux1.x));
    const int v = v0 + gs_div_trunc_rcp((XY.y - y0) * (v1 - v0), y1 - y0, asfloat(g_aux1.y));
    const float2 ss = fx_src_scale();
#ifdef ICO_FX_PASTE
    const int crop16 = fx_src_crop16(); // 0 (a work buffer)
#else
    // fx_src_crop16 without its test: round(0) is 0 where g_scale.z is 0
    const int crop16 = int(round(g_scale.z * g_tex.z * 16.0));
#endif
    return int2(int(round(float(u) * ss.x)) - crop16, int(round(float(v) * ss.y)));
}

#define GLS_LOAD(B, DX, DY) g_texture.Load(int3(B, 0), int2(DX, DY))
#endif

#if GLOW_STRAIGHT == 1
float4 fx_paste_straight_ps(float4 pos : SV_Position) : SV_Target0
{
    const int2 s = gls_uv(gls_gs_pos(pos.xy));
    const int2 c = s - 8;
    const int2 base = c >> 4;
    const uint fu = uint(c.x & 15), fv = uint(c.y & 15);
    // fx_sprite_texel's LINEAR branch, TEXA leaving RGBA32 as it is
    const uint4 t = gs_bilerp(uint4(floor(GLS_LOAD(base, 0, 0) * 255.0 + 0.5)),
                              uint4(floor(GLS_LOAD(base, 1, 0) * 255.0 + 0.5)),
                              uint4(floor(GLS_LOAD(base, 0, 1) * 255.0 + 0.5)),
                              uint4(floor(GLS_LOAD(base, 1, 1) * 255.0 + 0.5)), fu, fv);
    // fx_tfx: MODULATE with TCC
    const uint4 col = g_col;
    uint4 o;
    o.rgb = min((t.rgb * col.rgb) >> 7, uint3(255, 255, 255));
    o.a = min((t.a * col.a) >> 7, 255u);
    // fx_sprite_out with FXF_OUT_PREMUL: fx_premul for ALPHA 0x68 (A Cs, B
    // 0, C FIX): |((Cs - 0) FIX) >> 7| at most 255; FBA's bit on the alpha
    uint4 res;
    const int3 v = (int3(o.rgb) * int(g_blend.y)) >> 7;
    res.rgb = uint3(min(abs(v), int3(255, 255, 255)));
    res.a = o.a | ((g_mode.x & FXF_FBA) >> 2); // FXF_FBA is 512: 0x80
    return float4(res) * (1.0 / 255.0);
}
#endif

#if GLOW_STRAIGHT == 2
float4 fx_mask_straight_ps(float4 pos : SV_Position) : SV_Target0
{
    const int2 s = gls_uv(gls_gs_pos(pos.xy));
    // fx_alpha_only with TCC and LINEAR: the four taps' alphas (an RGBA32
    // source: fx_texel_alpha's first branch), fx_lerp16 across then down
    const int2 c = s - 8;
    const int2 base = c >> 4;
    const uint fu = uint(c.x & 15), fv = uint(c.y & 15);
    const int a00 = int(uint(floor(GLS_LOAD(base, 0, 0).a * 255.0 + 0.5)));
    const int a10 = int(uint(floor(GLS_LOAD(base, 1, 0).a * 255.0 + 0.5)));
    const int a01 = int(uint(floor(GLS_LOAD(base, 0, 1).a * 255.0 + 0.5)));
    const int a11 = int(uint(floor(GLS_LOAD(base, 1, 1).a * 255.0 + 0.5)));
    const int top = fx_lerp16(a00, a10, fu);
    const int bot = fx_lerp16(a01, a11, fu);
    const uint ta = uint(fx_lerp16(top, bot, fv));
    const uint a = min((ta * g_col.a) >> 7, 255u);
    // fx_sprite_out's alpha test: ATST LESS, AFAIL KEEP (the CPU's gate)
    [branch] if (!(a < g_mode.w)) {
        discard;
    }
    // no blend, no destination: RGB 0, the alpha with FBA's bit
    return float4(0.0, 0.0, 0.0, float(a | ((g_mode.x & FXF_FBA) >> 2))) * (1.0 / 255.0);
}
#endif

#if GLOW_STRAIGHT == 3
float4 fx_const_straight_ps(float4 pos : SV_Position) : SV_Target0
{
    // fx_const_ps inside the sprite's rect: RGBAQ, FBA's bit on the alpha
    const uint4 col = g_col;
    return float4(uint4(col.rgb, col.a | ((g_mode.x & FXF_FBA) >> 2))) * (1.0 / 255.0);
}
#endif
