// aura_alpha.hlsl: the aura's AURA_WORK into WORK0 by a fixed window of loads
// (port/render/rd_aura_alpha.c says what, why and why exact; docs/port/
// RENDER_PERF_2.md, "The aura's alpha into WORK0 at fixed taps").
//
// staticBlur.c reduceCopyAlphaChannelOfWork1ToWork0: AURA_WORK (the frame's
// size, scaled) into WORK0 (408 x 112 at scale 1 on the Pixel 4 XL),
// MODULATE with TCC by RGBAQ (0, 0, 0, 128), Cs As + Cd.  Where an aura
// object drew into AURA_WORK (stage 40's deja vu scene: twelve skinned
// meshes and three grids), the fx plan draws it as the premultiplied add above 1x
// (FXF_OUT_PREMUL with FXF_ABOVE1X), which fx_paste_ps refuses, so through
// fx_frame_ps, the general module: the area box over two nested loops, about
// 9 x 14 taps a texel.  RGBAQ's RGB 0 makes the texture function's RGB
// (t * 0) >> 7 = 0 and the premultiplied term 0 (fx_premul: the add's
// terms are Cs or 0), so fx_frame_ps writes (0, 0, 0, a) and the pipeline
// adds nothing to Cd's RGB; a is the box's alpha through MODULATE.
//
// fx_aura_alpha_ps computes that output with the same column and row sample
// points (fx_pixel_gs, fx_sprite_su, fx_sprite_sv: the reference's
// statements), the box's alpha from a window of 9 x 14 loads at immediate
// offsets from one base texel, each texel weighted on each axis by its
// clamped overlap with the box (aura_rows.hlsl's method on both axes), no
// loop, no branch but the coverage's discard.  The CPU takes a draw only
// where that is the reference's sum (rd__aura_alpha_why): the box on both
// axes within the window (x S <= 257, y S <= 417 in 32nds), CLAMP on both
// with the TEX0 sizes at least the texture and its crop (so fx_axis_x and
// fx_axis_y are clamp(c, 0, n - 1)), an RGBA32 source, a texture at least
// the window, MODULATE with TCC and RGBAQ's RGB 0, OUT_PREMUL and ABOVE1X
// set, no blend in the shader, DATE, destination read, alpha test or the
// other forms.  Per row the reference adds R'(row of tap j) wy(j) for every
// tap j, and a tap the clamp moves onto texel t adds t's R' with its weight:
// the sum of t's R' times the clamped weight, which is what this sums.
#include "fx_sprite.hlsl"

#define AAL_NX 9
#define AAL_NY 14

// texel t's weight in the box [lo, hi) clamped to an axis of n texels: its
// cell's overlap, the first texel's cell reaching to minus infinity and the
// last's to plus infinity (aura_rows.hlsl afr_clamp_w)
uint aal_clamp_w(int lo, int hi, int t, int n)
{
    const int a = ICO_SELECT(t <= 0, -1073741824, 32 * t);
    const int b = ICO_SELECT(t >= n - 1, 1073741824, 32 * t + 32);
    return uint(max(0, min(hi, b) - max(lo, a)));
}

// the alpha of the texel at offset (DX, DY) from base, 0..255 (fx_load's
// floor(k / 255 * 255 + 0.5) = k), times its x weight
#define AAL_TAP(DX, DY, K)                                                                         \
    row += uint(floor(g_texture.Load(int3(base, 0), int2(DX, DY)).a * 255.0 + 0.5)) * wx[K];
// window row J at y offset DY: its R' times its y weight
#define AAL_ROW(DY, J)                                                                             \
    {                                                                                              \
        uint row = 0u;                                                                             \
        AAL_TAP(-4, DY, 0) AAL_TAP(-3, DY, 1) AAL_TAP(-2, DY, 2) AAL_TAP(-1, DY, 3)                \
        AAL_TAP(0, DY, 4) AAL_TAP(1, DY, 5) AAL_TAP(2, DY, 6) AAL_TAP(3, DY, 7)                    \
        AAL_TAP(4, DY, 8)                                                                          \
        sum += ((row * 16u + dx / 2u) / dx) * wy[J];                                               \
    }
// the base the window's (4, 7)th texel: offsets -4 .. 4 by -7 .. 6
#define AAL_WINDOW                                                                                 \
    AAL_ROW(-7, 0) AAL_ROW(-6, 1) AAL_ROW(-5, 2) AAL_ROW(-4, 3) AAL_ROW(-3, 4) AAL_ROW(-2, 5)      \
    AAL_ROW(-1, 6) AAL_ROW(0, 7) AAL_ROW(1, 8) AAL_ROW(2, 9) AAL_ROW(3, 10) AAL_ROW(4, 11)         \
    AAL_ROW(5, 12) AAL_ROW(6, 13)

float4 fx_aura_alpha_ps(float4 pos : SV_Position) : SV_Target0
{
    int2 gp, gb;
    fx_pixel_gs(pos.xy, gp, gb); // fx_sprite_ps's X, Y and coverage cell
    const int x0 = int(g_param.x), y0 = int(g_param.y), x1 = int(g_param.z), y1 = int(g_param.w);
    // the coverage as one test (HLSL 2021's || would branch at each operand)
    if (any(bool4(gb.x < x0, gb.x >= x1, gb.y < y0, gb.y >= y1))) {
        discard;
    }
    const uint steps = uint(g_scale.w);
    // gs_resample_axis's box on each axis (the CPU: 64 < S within the window)
    const int sx = int(steps >> 12), sy = int(steps & 4095u);
    const int lox = gs_rs_box_lo(fx_sprite_su(gp.x), sx), hix = lox + sx;
    const int loy = gs_rs_box_lo(fx_sprite_sv(gp.y), sy), hiy = loy + sy;
    const int nx = int(g_tex.z), ny = int(g_tex.w); // fx_axis's clamps (the CPU: >= the window)
    const int fx0 = clamp(lox >> 5, 0, nx - AAL_NX), fy0 = clamp(loy >> 5, 0, ny - AAL_NY);
    uint wx[AAL_NX];
    [unroll] for (int i = 0; i < AAL_NX; i++) {
        wx[i] = aal_clamp_w(lox, hix, fx0 + i, nx);
    }
    uint wy[AAL_NY];
    [unroll] for (int j = 0; j < AAL_NY; j++) {
        wy[j] = aal_clamp_w(loy, hiy, fy0 + j, ny);
    }
    const uint dx = uint(sx), dy = uint(sy); // gs_resample_div: the box's width
    const int2 base = int2(fx0 + 4, fy0 + 7);
    uint sum = 0u;
    AAL_WINDOW
    const uint t = (sum + 8u * dy) / (16u * dy);
    // fx_tfx MODULATE with TCC on the alpha; RGB (t * 0) >> 7 and the
    // premultiplied term 0; fx_sprite_out's FBA
    const uint a = min((t * g_col.a) >> 7, 255u) | ((g_mode.x & FXF_FBA) != 0u ? 0x80u : 0u);
    return float4(uint4(0u, 0u, 0u, a)) * (1.0 / 255.0);
}
