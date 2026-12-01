// aura_rows.hlsl: the aura's SCENE into ROWBOX by a fixed window of loads
// (port/render/rd_aura_rows.c says what, why and why exact; docs/port/
// RENDER_PERF_2.md, "The aura's rows at fixed taps").
//
// fx_aura_rows_ps (fx_sprite.hlsl, the first of the aura's two passes,
// port/render/rd_aura_box.c) writes, at ROWBOX texel (c, y), the area
// box's rounded row R' = (16 R + Dx / 2) / Dx of FEED128 column c on SCENE
// row y: a loop over the box's taps (15 or 16 on the Pixel 4 XL's play),
// each addressed by fx_axis_x (CLAMP or REPEAT, a crop's texels, the
// texture's clamp) and TEXA'd, its weight gs_resample_weight's.  This
// entry computes the same R' with the same column sample point (fx_pixel_gs
// and fx_sprite_su, the same statements) from a window of ICO_AURA_ROWS_WX
// loads at immediate offsets from one base texel (two bases for 24), each
// texel weighted by its clamped overlap with the box: no loop, no branch on
// a DrawCB word.  The CPU takes a draw only where that is the reference's
// sum (rd__aura_rows_why): the box kind (step above 64 32nds), the step
// within the window (S <= 32 WX - 31), CLAMP on x with the TEX0 size at
// least the texture's width and the crop (so fx_axis_x is clamp(c, 0, W -
// 1)), an RGBA32 source (TEXA leaves it as it is) and a texture at least
// the window wide.  Columns outside the sprite's rect are written too (the
// reference discards them); the sum pass reads only the columns it covers,
// the ones the reference wrote, so FEED128 holds the same bytes.
//   fx_aura_rows16_ps  ICO_AURA_ROWS_WX=16  offsets -8 .. 7 from one base
//   fx_aura_rows24_ps  ICO_AURA_ROWS_WX=24  offsets -8 .. 7, then -8 .. -1
//                                           from a second base 16 on
#ifndef ICO_AURA_ROWS_WX
#error "aura_rows.hlsl: ICO_AURA_ROWS_WX is 16 or 24"
#endif
#include "fx_sprite.hlsl"

// texel t's weight in the box [lo, hi) clamped to an axis of n texels: its
// cell's overlap, the first texel's cell reaching to minus infinity and the
// last's to plus infinity (every tap the clamp moves onto t added to it)
uint afr_clamp_w(int lo, int hi, int t, int n)
{
    const int a = ICO_SELECT(t <= 0, -1073741824, 32 * t);
    const int b = ICO_SELECT(t >= n - 1, 1073741824, 32 * t + 32);
    return uint(max(0, min(hi, b) - max(lo, a)));
}

#define AFR_TAP(B, DX, K)                                                                          \
    row += uint4(floor(g_texture.Load(int3(B, 0), int2(DX, 0)) * 255.0 + 0.5)) * wx[K];
#define AFR_TAPS16(B, K0)                                                                          \
    AFR_TAP(B, -8, K0 + 0) AFR_TAP(B, -7, K0 + 1) AFR_TAP(B, -6, K0 + 2) AFR_TAP(B, -5, K0 + 3)    \
    AFR_TAP(B, -4, K0 + 4) AFR_TAP(B, -3, K0 + 5) AFR_TAP(B, -2, K0 + 6) AFR_TAP(B, -1, K0 + 7)    \
    AFR_TAP(B, 0, K0 + 8) AFR_TAP(B, 1, K0 + 9) AFR_TAP(B, 2, K0 + 10) AFR_TAP(B, 3, K0 + 11)      \
    AFR_TAP(B, 4, K0 + 12) AFR_TAP(B, 5, K0 + 13) AFR_TAP(B, 6, K0 + 14) AFR_TAP(B, 7, K0 + 15)
#define AFR_TAPS8(B, K0)                                                                           \
    AFR_TAP(B, -8, K0 + 0) AFR_TAP(B, -7, K0 + 1) AFR_TAP(B, -6, K0 + 2) AFR_TAP(B, -5, K0 + 3)    \
    AFR_TAP(B, -4, K0 + 4) AFR_TAP(B, -3, K0 + 5) AFR_TAP(B, -2, K0 + 6) AFR_TAP(B, -1, K0 + 7)
#if ICO_AURA_ROWS_WX == 16
#define AFR_WINDOW AFR_TAPS16(base, 0)
#elif ICO_AURA_ROWS_WX == 24
#define AFR_WINDOW AFR_TAPS16(base, 0) AFR_TAPS8(base2, 16)
#else
#error "aura_rows.hlsl: ICO_AURA_ROWS_WX is 16 or 24"
#endif

uint4 fx_aura_rows_fixed_ps(float4 pos : SV_Position) : SV_Target0
{
    int2 gp, gb;
    fx_pixel_gs(pos.xy, gp, gb); // x: FEED128's column, as fx_aura_rows_ps
    const int sx = int(uint(g_scale.w) >> 12);
    // gs_resample_axis's box on x (the CPU: 64 < sx <= 32 WX - 31 <= 1024)
    const int lox = gs_rs_box_lo(fx_sprite_su(gp.x), sx), hix = lox + sx;
    const int n = int(g_tex.z); // t1's width: fx_axis_x's clamp (the CPU: n >= WX)
    const int firstx = clamp(lox >> 5, 0, n - ICO_AURA_ROWS_WX);
    uint wx[ICO_AURA_ROWS_WX];
    [unroll] for (int k = 0; k < ICO_AURA_ROWS_WX; k++) {
        wx[k] = afr_clamp_w(lox, hix, firstx + k, n);
    }
    const int2 base = int2(firstx + 8, int(pos.y));
#if ICO_AURA_ROWS_WX == 24
    const int2 base2 = int2(firstx + 24, int(pos.y));
#endif
    uint4 row = uint4(0u, 0u, 0u, 0u);
    AFR_WINDOW
    return (row * 16u + uint(sx) / 2u) / uint(sx);
}
