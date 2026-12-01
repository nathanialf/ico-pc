// mblur_axis.hlsl: the motion blur's inside with its texel's position read
// from a table (port/render/rd_mblur_axis.c says what, why and why exact;
// docs/port/RENDER_PERF_2.md, "The motion blur's axis table").
//
// fx_mblur_lean_ps (post_lean.hlsl) computes, for every destination texel,
// the GS bilinear's sample point in DISPLAY: c = (su - 8, sv - 8) in
// sixteenths of a DISPLAY texel, from the texel's GS position (a divide by
// the target's scale, floors and rounds), U and V (gs_div_trunc_rcp, an
// integer multiply and a remainder step each) and the source's scale and
// crop (a product and a round each).  Every one of those steps reads the
// texel's x alone for c.x and its y alone for c.y: the sprite is a
// rectangle, so c.x is a function of the column and c.y of the row.  The
// CPU computes both functions once for the draw's words over the inside
// (rd__mblur_axis_table, every float step held a margin away from its
// rounding edge, else refused) and uploads them into AXIS, an RGBA8 texture
// of 4096 x 2: row 0 holds c.x of column x at texel x, row 1 c.y of row y at
// texel y, each as its low byte in R and its high byte in G.  This entry
// reads the two and goes on as fx_mblur_lean_ps does, statement for
// statement: no divide, no integer multiply, no round left.
//
//   fx_mblur_axis_ps  (ICO_FX_MBLUR=1) the gate of fx_mblur_lean_ps
//       (RGBAQ 128 128 128 128, FIX at most 128) over the inside the
//       straight-line entry takes; t3 the table (rd's group of three
//       textures, layoutTex3), t1 DISPLAY, t2 the snapshot as before.
//
// Exact: c.x and c.y are the integers fx_mblur_lean_ps computes (the CPU's
// proof, then a start-up self-test against fx_mblur_ps whole on the
// device's own SCENE size); the rest is fx_mblur_lean_ps's float arithmetic
// on the same integers.  Each table value v < 65536 (the gate: DISPLAY at
// most 4095 texels a side): r + 256 g exact in a float, v / 16 exact, so
// floor and the fraction are the integer's >> 4 and & 15 (as sixteenths).
#ifndef ICO_FX_MBLUR
#error "mblur_axis.hlsl: ICO_FX_MBLUR=1"
#endif
#include "fx_sprite.hlsl"

Texture2D<float4> g_axis : ICO_REG(t3, 2);

// a byte of an RGBA8 texel, 0..255 as a float (fx_load's rounding)
#define MBA_LOAD(T, P) floor(T.Load(int3(P, 0)) * 255.0 + 0.5)

float4 fx_mblur_axis_ps(float4 pos : SV_Position) : SV_Target0
{
    const int2 px = int2(pos.xy);
    // c.x of the column, c.y of the row: low byte + 256 high byte
    const float2 ax = MBA_LOAD(g_axis, int2(px.x, 0)).rg;
    const float2 ay = MBA_LOAD(g_axis, int2(px.y, 1)).rg;
    const float2 c16 = float2(ax.x + 256.0 * ax.y, ay.x + 256.0 * ay.y) * 0.0625;
    const float2 b = floor(c16);
    const int2 base = int2(b);
    const float fu = c16.x - b.x, fv = c16.y - b.y; // (c & 15) / 16
    // gs_bilerp's RGB across then down, a + floor((b - a) f) (post_lean.hlsl)
    const float3 t00 = MBA_LOAD(g_texture, base).rgb;
    const float3 t10 = floor(g_texture.Load(int3(base, 0), int2(1, 0)).rgb * 255.0 + 0.5);
    const float3 t01 = floor(g_texture.Load(int3(base, 0), int2(0, 1)).rgb * 255.0 + 0.5);
    const float3 t11 = floor(g_texture.Load(int3(base, 0), int2(1, 1)).rgb * 255.0 + 0.5);
    const float3 top = t00 + floor((t10 - t00) * fu);
    const float3 bot = t01 + floor((t11 - t01) * fu);
    const float3 cs = top + floor((bot - top) * fv); // MODULATE by 128: the identity
    // fx_dest, then ALPHA (Cs - Cd) FIX + Cd with FIX <= 128 (no clamp acts)
    const float3 cd = MBA_LOAD(g_dest, px).rgb;
    const float3 o = cd + floor((cs - cd) * (float(g_blend.y) * 0.0078125));
    // As 128: PABE leaves the blend, FBA's bit already set
    return float4(o * (1.0 / 255.0), 128.0 * (1.0 / 255.0));
}
