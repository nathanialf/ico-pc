// fx_straight.hlsl: the straight-line entries of two full-target blended
// sprites (port/render/rd_fx_straight.c; docs/port/RENDER_PERF_2.md,
// "Straight-line entries"): no loop, no branch on a DrawCB word, no
// coverage or edge test, every fetch a Load at a constant offset from one
// base texel.  Each entry is compiled alone from fx_sprite.hlsl's build of
// the sprite it replaces (that file is not changed) and computes, statement
// for statement, what that build computes for the one DrawCB form the CPU
// admits (rd_fx_straight.c rd__fx_straight_why), over the destination
// texels the CPU proved inside the sprite's rect with every tap inside the
// source and its TEX0 size (rd__fx_straight_inside: there fx_axis is the
// identity under CLAMP and REPEAT alike and fx_sprite_ps's coverage test
// passes).  The CPU draws the rest of the sprite with the entry it replaces,
// under scissors in the same pass.
//
//   fx_straight_aura_ps   (ICO_FX_BLEND=1 ICO_FX_STRAIGHT=1) fx_blend_ps for
//       the aura's paste drawn whole (FEED128 over SCENE: a work buffer's
//       source, so the GS's own bilinear, no above-1x kernel): TEXTURED,
//       MODULATE, TCC, LINEAR, ABE and DST; an RGBA32 texel (TEXA leaves it);
//       no alpha test; ALPHA (Cs - Cd) As + Cd (0x44); COLCLAMP 1.
//   fx_straight_mblur_ps  (ICO_FX_MBLUR=1 ICO_FX_STRAIGHT=2) the motion
//       blur's fx_mblur_ps: the same flags, an RGB24 texel under TEXA mode 0
//       (word 0x100); ALPHA (Cs - Cd) FIX + Cd (0x64); COLCLAMP 1.
//   fx_local_straight_aura_ps  (ICO_FX_DST_LOCAL=1 ICO_FX_STRAIGHT=3) the first
//       with SCENE read by the local read in the open pass (fx_dest), beside
//       fx_local_ps (port/render/rd_aura_local.c).
// Each: the GS bilinear's four taps as four Loads at offsets (0, 0), (1, 0),
// (0, 1), (1, 1) from the first; PABE and FBA read from the DrawCB as
// arithmetic (no branch).
//
// What each statement is (fx_sprite_ps's, in its order): the texel's GS
// position (the divide by the target's scale made unconditionally: the CPU
// admits only a target above 1x on both axes, where fx_sprite_ps divides
// too), U and V by gs_div_trunc_rcp, the source's scale and crop, the
// texel, fx_tfx, fx_sprite_out's tail for that DrawCB.  A start-up self-test
// compares the split (this entry inside, the replaced entry beside it) with
// the replaced entry drawn whole, byte for byte (rd__fx_straight_selftest).
#if !defined(ICO_FX_STRAIGHT) || (ICO_FX_STRAIGHT == 1 && !defined(ICO_FX_BLEND)) ||              \
    (ICO_FX_STRAIGHT == 2 && !defined(ICO_FX_MBLUR)) ||                                            \
    (ICO_FX_STRAIGHT == 3 && !defined(ICO_FX_DST_LOCAL))
#error "fx_straight.hlsl: ICO_FX_STRAIGHT=1 with ICO_FX_BLEND=1, 2 with ICO_FX_MBLUR=1, 3 with ICO_FX_DST_LOCAL=1"
#endif
#include "fx_sprite.hlsl"

// the flags each entry holds (the CPU's gate: equal to these, CLAMP_S,
// CLAMP_T, PABE and FBA aside)
#define FXS_AURA_FLAGS (FXF_TEXTURED | FXF_TCC | FXF_LINEAR | FXF_ABE | FXF_DST)
#define FXS_MBLUR_FLAGS FXS_AURA_FLAGS

// the texel's GS position X, Y (12.4) as fx_sprite_ps computes it, the
// target's scale above 1 on both axes (the CPU's gate)
int2 fxs_gs_pos(float2 pos)
{
    const float2 fp = pos + float2(g_vpo.z, 0.0);
    const float2 fc = fp / g_z.yz;
    const int2 gp = int2(floor((fc - 0.5) * 16.0 + 0.5));
    const int ox = int(round(g_origin.x * 16.0)), oy = int(round(g_origin.y * 16.0));
    return int2(ox + gp.x, oy + gp.y);
}

// fx_sprite_ps's su, sv: U and V, then the source's scale and crop
int2 fxs_uv(int2 XY)
{
    const int x0 = int(g_param.x), y0 = int(g_param.y), x1 = int(g_param.z), y1 = int(g_param.w);
    const int u0 = int(g_uvRect.x), v0 = int(g_uvRect.y);
    const int u1 = int(g_uvRect.z), v1 = int(g_uvRect.w);
    const int u = u0 + gs_div_trunc_rcp((XY.x - x0) * (u1 - u0), x1 - x0, asfloat(g_aux1.x));
    const int v = v0 + gs_div_trunc_rcp((XY.y - y0) * (v1 - v0), y1 - y0, asfloat(g_aux1.y));
    // fx_src_scale: the CPU admits only a DrawCB with both scales above 0;
    // fx_src_crop16: round(0) is 0 where scale.z is 0, so no test is needed
    const int crop16 = int(round(g_scale.z * g_tex.z * 16.0));
    return int2(int(round(float(u) * g_scale.x)) - crop16, int(round(float(v) * g_scale.y)));
}

// fx_sprite_out's tail for a DrawCB without the alpha test and DATE, with
// ABE and DST: the blend by the register reg (a constant) unless PABE
// leaves Cs, FBA's bit on the alpha; PABE and FBA as arithmetic selects
float4 fxs_out(uint4 col, int2 px, uint reg)
{
    const uint4 dst = fx_dest(px);
    const uint fl = g_mode.x;
    const uint3 blended = gs_blend_int(col, dst, reg, g_blend.y, 1u).rgb;
    // PABE leaves Cs where As's MSB is clear: k 1 there, else 0 (no &&)
    const uint k = (fl >> 8) & 1u & ((col.a >> 7) ^ 1u); // FXF_PABE is 256
    uint4 res;
    res.rgb = blended + (col.rgb - blended) * k;
    res.a = col.a | ((fl & FXF_FBA) >> 2); // FXF_FBA is 512, 0x80 its bit shifted down
    return float4(res) * (1.0 / 255.0);
}

// the texel at the constant offset (DX, DY) from B, 0..255 as fx_load
#define FXS_LOAD(B, DX, DY) uint4(floor(g_texture.Load(int3(B, 0), int2(DX, DY)) * 255.0 + 0.5))

// fx_sprite_texel's LINEAR branch: the four taps around (su - 8, sv - 8),
// fx_axis the identity inside, each through TEXA (the word texa, a constant),
// then gs_bilerp; then fx_tfx (MODULATE with TCC) and the tail
float4 fxs_bilinear(float4 pos, uint texa, uint reg, uint flags)
{
    const int2 px = int2(pos.xy);
    const int2 s = fxs_uv(fxs_gs_pos(pos.xy));
    const int2 c = s - 8;
    const int2 base = c >> 4;
    const uint fu = uint(c.x & 15), fv = uint(c.y & 15);
    const uint m = texa & 0xFFu, f = texa >> 8;
    const uint4 t = gs_bilerp(gs_texa_expand(FXS_LOAD(base, 0, 0), m, f),
                              gs_texa_expand(FXS_LOAD(base, 1, 0), m, f),
                              gs_texa_expand(FXS_LOAD(base, 0, 1), m, f),
                              gs_texa_expand(FXS_LOAD(base, 1, 1), m, f), fu, fv);
    return fxs_out(fx_tfx(t, g_col, flags), px, reg);
}

#if ICO_FX_STRAIGHT == 1
float4 fx_straight_aura_ps(float4 pos : SV_Position) : SV_Target0
{
    return fxs_bilinear(pos, TEXFMT_RGBA32 << 8, 0x44u, FXS_AURA_FLAGS);
}
#endif

#if ICO_FX_STRAIGHT == 2
float4 fx_straight_mblur_ps(float4 pos : SV_Position) : SV_Target0
{
    return fxs_bilinear(pos, TEXFMT_RGB24 << 8, 0x64u, FXS_MBLUR_FLAGS);
}
#endif

#if ICO_FX_STRAIGHT == 3
float4 fx_local_straight_aura_ps(float4 pos : SV_Position) : SV_Target0
{
    return fxs_bilinear(pos, TEXFMT_RGBA32 << 8, 0x44u, FXS_AURA_FLAGS);
}
#endif
