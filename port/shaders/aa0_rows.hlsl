// aa0_rows.hlsl: the softening's SCENE into AA0 by the area box in two
// steps, split at the box's own seam (port/render/rd_aa0_rows.c says what,
// why and why the bytes are the same; docs/port/RENDER_PERF_2.md, "The
// softening's decimation in two steps").
//
// The box above 1x (sprite.hlsl sprite_a1x_form_ps, every form) is a row
// sum and its rounding, then a column sum of the rounded rows:
//   R'(row) = (16 sum_k(wx[k] t(x_k, row)) + Dx / 2) / Dx
//   t       = (sum_j(wy[j] R'(row_j)) + 8 Dy) / (16 Dy)
// R' depends on the AA0 column (its x box) and the SCENE row alone, so:
//   aa0_rows<WX>_ps  (ICO_AA0_ROWS_WX 9 or 13) behind fx_rect_vs into ROWS,
//     RGBA16F, AA0's width x SCENE's height: texel (c, y) holds R' of AA0
//     column c's x box on SCENE row y, less 2040.  Column c's sample point
//     in SCENE's 16ths, c16x(c), is (A + B c) >> 14 (DrawCB mode.x, mode.y,
//     integers the CPU fitted and checked column by column against the
//     reference's own interpolated UV, rd__aa0_rows_fit), the steps Dx in
//     mode.z.  The window's WX taps at immediate offsets from one base, as
//     the fixed-taps entries place it (clamped inside SCENE, each texel its
//     clamped overlap with the box): no loop, no branch.
//   aa0_col<WY>_ps  (ICO_AA0_COL_WY 8 or 13) AA0's own draw (the decimation's
//     sprite, its key's every fixed-function state, the pipeline's twin):
//     c16y from the interpolated UV as sprite_a1x_form_ps computes it, the
//     y box's WY rows of ROWS read at column int(pos.x) at immediate
//     offsets, then the column's rounding, the texture function, the alpha
//     test and the outputs as sprite_a1x_form_ps.  ROWS is bound at t2 (the
//     DATE snapshot's slot, a dummy in this draw), SCENE stays at t1, so the
//     entry a bind turns to reads ROWS and any other entry still SCENE.
// R' <= 4080 (R <= 255 Dx): R' - 2040 lies in [-2040, 2040], every integer
// of which a half float holds exactly; the column reads it back exactly.
#include "common.hlsli"

// texel t's weight in the clamped box [lo, hi) on an axis of n texels
// (sprite.hlsl a1x_clamp_w): its cell's overlap, the first texel's cell
// reaching to minus infinity and the last's to plus infinity
uint aa0_clamp_w(int lo, int hi, int t, int n)
{
    const int a = ICO_SELECT(t <= 0, -1073741824, 32 * t);
    const int b = ICO_SELECT(t >= n - 1, 1073741824, 32 * t + 32);
    return uint(max(0, min(hi, b) - max(lo, a)));
}

#define AA0_ROWS_BIAS 2040.0

#ifdef ICO_AA0_ROWS_WX
Texture2D<float4> g_texture : ICO_REG(t1, 2); // SCENE

#define AA0R_OX (ICO_AA0_ROWS_WX / 2)
#define AA0R_TAP(DX, K)                                                                            \
    row += uint4(floor(g_texture.Load(int3(base, 0), int2(DX, 0)) * 255.0 + 0.5)) * wx[K];
#if ICO_AA0_ROWS_WX == 9
#define AA0R_TAPS                                                                                  \
    AA0R_TAP(-4, 0) AA0R_TAP(-3, 1) AA0R_TAP(-2, 2) AA0R_TAP(-1, 3) AA0R_TAP(0, 4) AA0R_TAP(1, 5)  \
    AA0R_TAP(2, 6) AA0R_TAP(3, 7) AA0R_TAP(4, 8)
#elif ICO_AA0_ROWS_WX == 13
#define AA0R_TAPS                                                                                  \
    AA0R_TAP(-6, 0) AA0R_TAP(-5, 1) AA0R_TAP(-4, 2) AA0R_TAP(-3, 3) AA0R_TAP(-2, 4)                \
    AA0R_TAP(-1, 5) AA0R_TAP(0, 6) AA0R_TAP(1, 7) AA0R_TAP(2, 8) AA0R_TAP(3, 9) AA0R_TAP(4, 10)    \
    AA0R_TAP(5, 11) AA0R_TAP(6, 12)
#else
#error "ICO_AA0_ROWS_WX is 9 or 13"
#endif

float4 aa0_rows_ps(float4 pos : SV_Position) : SV_Target0
{
    uint w, h;
    g_texture.GetDimensions(w, h);
    const int2 size = max(int2(int(w), int(h)), int2(1, 1));
    const int c = int(pos.x), y = int(pos.y);
    // the column's sample point in 16ths, the reference's floor(16 tc + 0.5)
    const int c16 = (asint(g_mode.x) + asint(g_mode.y) * c) >> 14;
    const int sx = int(g_mode.z);
    const int lox = gs_rs_box_lo(c16, sx), hix = lox + sx;
    const int firstx = clamp(lox >> 5, 0, max(size.x - ICO_AA0_ROWS_WX, 0));
    uint wx[ICO_AA0_ROWS_WX];
    [unroll] for (int k = 0; k < ICO_AA0_ROWS_WX; k++) {
        wx[k] = aa0_clamp_w(lox, hix, firstx + k, size.x);
    }
    const int2 base = int2(firstx + AA0R_OX, y);
    uint4 row = uint4(0u, 0u, 0u, 0u);
    AA0R_TAPS
    const uint4 r = (row * 16u + uint(sx) / 2u) / uint(sx);
    return float4(r) - AA0_ROWS_BIAS;
}
#endif

#ifdef ICO_AA0_COL_WY
struct SpriteVSOut {
    float4 pos : SV_Position;
    VK_LOC(0) float4 col : COLOR0;   // 0..255, interpolated
    VK_LOC(1) float2 uv : TEXCOORD0; // normalised
};

Texture2D<float4> g_texture : ICO_REG(t1, 2); // SCENE: bound, not read here
SamplerState g_sampler : ICO_REG(s1, 2);
Texture2D<float4> g_rows : ICO_REG(t2, 2); // ROWS

#define AA0C_OY (ICO_AA0_COL_WY / 2)
#define AA0C_ROW(DY, J)                                                                            \
    sum += uint4(g_rows.Load(int3(base, 0), int2(0, DY)) + AA0_ROWS_BIAS) * wy[J];
#if ICO_AA0_COL_WY == 8
#define AA0C_ROWS                                                                                  \
    AA0C_ROW(-4, 0) AA0C_ROW(-3, 1) AA0C_ROW(-2, 2) AA0C_ROW(-1, 3) AA0C_ROW(0, 4) AA0C_ROW(1, 5)  \
    AA0C_ROW(2, 6) AA0C_ROW(3, 7)
#elif ICO_AA0_COL_WY == 13
#define AA0C_ROWS                                                                                  \
    AA0C_ROW(-6, 0) AA0C_ROW(-5, 1) AA0C_ROW(-4, 2) AA0C_ROW(-3, 3) AA0C_ROW(-2, 4)                \
    AA0C_ROW(-1, 5) AA0C_ROW(0, 6) AA0C_ROW(1, 7) AA0C_ROW(2, 8) AA0C_ROW(3, 9) AA0C_ROW(4, 10)    \
    AA0C_ROW(5, 11) AA0C_ROW(6, 12)
#else
#error "ICO_AA0_COL_WY is 8 or 13"
#endif

GS_PS_ATTR GS_PS_OUT aa0_col_ps(SpriteVSOut i)
{
    uint4 col = uint4(floor(i.col + 0.5));
    uint w, h;
    g_rows.GetDimensions(w, h);
    const int2 size = max(int2(int(w), int(h)), int2(1, 1)); // y: SCENE's height
    const float2 tc = i.uv * float2(size);
    const uint steps = uint(g_scale.w);
    const int sy = int(steps & 4095u);
    const int c16y = int(floor(tc.y * 16.0 + 0.5));
    const int loy = gs_rs_box_lo(c16y, sy), hiy = loy + sy;
    const int firsty = clamp(loy >> 5, 0, max(size.y - ICO_AA0_COL_WY, 0));
    uint wy[ICO_AA0_COL_WY];
    [unroll] for (int j = 0; j < ICO_AA0_COL_WY; j++) {
        wy[j] = aa0_clamp_w(loy, hiy, firsty + j, size.y);
    }
    const int2 base = int2(int(i.pos.x), firsty + AA0C_OY);
    uint4 sum = uint4(0u, 0u, 0u, 0u);
    AA0C_ROWS
    const uint4 t = (sum + 8u * uint(sy)) / (16u * uint(sy));
    col = gs_texture_function(t, col, g_mode.x);
    if (gs_alpha_discard(g_mode.z, g_mode.w, col.a)) {
        GS_DISCARD;
    }
    GS_RETURN(col, i.pos);
}
#endif
