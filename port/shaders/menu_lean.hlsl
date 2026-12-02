// menu_lean.hlsl: the pause menu's textured screen draws by straight-line
// entries of their own (port/render/rd_menu_lean.c; docs/port/RENDER_PERF_2.md,
// "The pause menu's draws by their own entries"), behind sprite_ui_vs and
// sprite_world_vs with sprite_ps's bind groups (t1 the texture and its
// sampler; t2 bound and unread).
//
// The pause menu (list 11 of a paused picture) draws, besides its untextured
// dim and box (sprite_flat_ps, sprite_straight_flat_ps), two bands of an
// RGBA8 image (sprite_ps: 11,558 SPIR-V words, 461 blocks, 4 loops) and its
// words from sheet textures above 1x (font_sheet_ps: 17,783 words, the 1x
// sheet's 14 x 10 coverage grid beside the scaled strip's path, chosen per
// pixel by a DrawCB word).  For the one DrawCB form every such draw of the
// paused frame carries (MODULATE with TCC, no DATE, no alpha test, no FBA,
// PABE, FIX factor or premultiplied output, an RGBA32 texel), each entry
// here is what the general entry computes, statement for statement, with
// those words constants:
//
//   ML_KIND 1  menu_tex_ps: sprite_ps's textured path (the GPU's
//              interpolation, gs_sample with neither DF_GS_LOD nor
//              DF_NEAREST: the sampler's texel; TEXA leaves an RGBA32 texel;
//              no above-1x kernel, no fades fold) then MODULATE with TCC
//   ML_KIND 2  menu_sheet<S>_ps (ML_SCALE S, 2..4): font_sheet_ps's scaled
//              strip (sheet_scaled at min(scale, SHEET_SCALE_MAX) = S, its
//              divisions by the constant S), the same bilinear blend of the
//              four texels, then MODULATE with TCC
//
// Both end in gs_dual_out with the constant flags (c0 the colour, c1 As /
// 128); the _nodual builds (ICO_NO_DUAL) take the two-pass blend's pass bits
// from the DrawCB as sprite_comp_ps_nodual does.  One basic block each: no
// loop, no branch on a DrawCB word, no discard.  The CPU's gate
// (rd_menu_lean.c rd__mlean_case) takes only that form; a start-up self-test
// holds every entry to sprite_ps and font_sheet_ps byte for byte.
#if !defined(ML_KIND) || ML_KIND < 1 || ML_KIND > 2
#error "menu_lean.hlsl: ML_KIND 1 or 2"
#endif

#if ML_KIND == 1
#include "sprite.hlsl"
#else
#if !defined(ML_SCALE) || ML_SCALE < 2 || ML_SCALE > 4
#error "menu_lean.hlsl: ML_SCALE 2..4 with ML_KIND 2"
#endif
#include "font.hlsl"
#endif

#define ML_FLAGS (DF_TEXTURED | DF_TCC_RGBA)
#ifdef ICO_NO_DUAL
#define ML_OUT_FLAGS (ML_FLAGS | (g_mode.x & (DF_NODUAL_FACTOR | DF_NODUAL_ALPHA_PASS)))
#else
#define ML_OUT_FLAGS ML_FLAGS
#endif

#if ML_KIND == 1
DualOut menu_tex_ps(SpriteVSOut i)
{
    uint4 col = uint4(floor(i.col + 0.5));
    // gs_sample's last arm and gs_texa_expand's RGBA32 arm (the texel as is)
    const uint4 t = uint4(floor(g_texture.Sample(g_sampler, i.uv) * 255.0 + 0.5));
    col = gs_texture_function(t, col, ML_FLAGS);
    return gs_dual_out(col, ML_OUT_FLAGS, g_blend.y);
}
#else
DualOut menu_sheet_ps(SpriteVSOut i)
{
    uint4 col = uint4(floor(i.col + 0.5));
    uint tw, th;
    g_atlas.GetDimensions(tw, th);
    const int2 size = int2((int)tw, (int)th);
    const uint4 style = uint4(g_param + 0.5);
    const uint dither = style.w & 1u;
    // font_sheet_ps's bilinear read of the four sheet texels
    precise float2 pos = i.uv * float2(size) - 0.5;
    const float2 base = floor(pos);
    const float2 f = pos - base;
    const int2 p0 = int2(base);
    float2 v[2][2];
    sheet_scaled(p0, size, style, dither, (uint)ML_SCALE, v);
    precise float2 m = lerp(lerp(v[0][0], v[0][1], f.x), lerp(v[1][0], v[1][1], f.x), f.y);
    const uint2 gm = uint2(floor(m + 0.5));
    col = gs_texture_function(uint4(gm.x, gm.x, gm.x, gm.y), col, ML_FLAGS);
    return gs_dual_out(col, ML_OUT_FLAGS, g_blend.y);
}
#endif
