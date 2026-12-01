// fx_mblur_gather.hlsl: fx_mblur_gather_ps, the motion blur's entry with
// DISPLAY's GS bilinear by three gathers (port/render/rd_mblur_gather.c;
// docs/port/RENDER_PERF_2.md, "The motion blur's three gathers"): a pixel
// entry of its own, compiled alone (ICO_FX_MBLUR=1, fx_mblur_ps's build of
// fx_sprite.hlsl, whose functions it calls; that file is not changed), no
// run-time arm of another module.
//
// fx_mblur_ps's statements in its order, but the texel of a fragment whose
// four taps (x, y), (x + 1, y), (x, y + 1), (x + 1, y + 1) are inside the
// texture and the TEX0 size on both axes (fx_axis is then the identity
// under CLAMP and REPEAT alike): GatherRed, GatherGreen and GatherBlue at
// the corner the four share, (x + 1, y + 1) over the texture's size, half
// a texel from any other footprint, so each gather returns exactly those
// four texels of its channel whatever the sampler's filter (font.hlsl
// sheet_cov4's form); each channel k / 255 back to k as fx_load does; the
// alpha 0, which TEXA replaces for the RGB24 texel the CPU admits
// (gs_texa_expand reads an RGB24 texel's RGB alone); then TEXA and
// gs_bilerp: fx_texel_at's texels and the same integers, so the same
// bytes.  Every other fragment (the last column and row at the Pixel 4
// XL's sizes) takes fx_sprite_texel, fx_mblur_ps's own path.
// Bindings and DrawCB as fx_mblur_ps's (fx_sprite.hlsl's header); s1 is
// used by the gathers alone.
#ifndef ICO_FX_MBLUR
#error "fx_mblur_gather_ps is built with ICO_FX_MBLUR=1 (fx_mblur_ps's words)"
#endif
#include "fx_sprite.hlsl"

// columns (or rows) c and c + 1 inside the TEX0 size lsz and the texture's
// asz, with a Full pixel crop's k whole texels (fx_axis's operands)
bool fx_mbg_inside(int c, int lsz, int asz, int k)
{
    return c >= 0 && c + k >= 0 && c + 1 + k < lsz && c + 1 < asz;
}

// the GS bilinear at (x + fu / 16, y + fv / 16) by three gathers
uint4 fx_mbg_bilinear(int x, int y, uint fu, uint fv)
{
    const float2 p = (float2(float(x), float(y)) + 1.0) / float2(g_tex.z, g_tex.w);
    const uint4 r = uint4(floor(g_texture.GatherRed(g_sampler, p) * 255.0 + 0.5));
    const uint4 g = uint4(floor(g_texture.GatherGreen(g_sampler, p) * 255.0 + 0.5));
    const uint4 b = uint4(floor(g_texture.GatherBlue(g_sampler, p) * 255.0 + 0.5));
    const uint m = FX_TEXA_WORD & 0xFFu, f = FX_TEXA_WORD >> 8;
    // Gather's order: x (0, 1), y (1, 1), z (1, 0), w (0, 0)
    return gs_bilerp(gs_texa_expand(uint4(r.w, g.w, b.w, 0u), m, f),
                     gs_texa_expand(uint4(r.z, g.z, b.z, 0u), m, f),
                     gs_texa_expand(uint4(r.x, g.x, b.x, 0u), m, f),
                     gs_texa_expand(uint4(r.y, g.y, b.y, 0u), m, f), fu, fv);
}

float4 fx_mblur_gather_ps(float4 pos : SV_Position) : SV_Target0
{
    const uint flags = FX_FLAGS;
    const int2 px = int2(pos.xy);
    // fx_sprite_ps's coverage and GS position, the same statements
    const float2 ts = float2(g_z.y > 0.0 ? g_z.y : 1.0, g_z.z > 0.0 ? g_z.z : 1.0);
    const float2 fp = pos.xy + float2(g_vpo.z, 0.0);
    float2 fb = fp - 0.5, fc = fp;
    [branch] if (ts.x != 1.0 || ts.y != 1.0) {
        fb = fb / ts;
        fc = fc / ts;
    }
    const int2 gb = int2(floor(fb)) * 16;
    const int2 gp = int2(floor((fc - 0.5) * 16.0 + 0.5));
    const int ox = int(round(g_origin.x * 16.0)), oy = int(round(g_origin.y * 16.0));
    const int X = ox + gp.x;
    const int Y = oy + gp.y;
    const int x0 = int(g_param.x), y0 = int(g_param.y), x1 = int(g_param.z), y1 = int(g_param.w);
    if (ox + gb.x < x0 || ox + gb.x >= x1 || oy + gb.y < y0 || oy + gb.y >= y1) {
        discard;
    }

    uint4 col = g_col;
    if ((flags & FXF_TEXTURED) != 0u) {
        const int u0 = int(g_uvRect.x), v0 = int(g_uvRect.y);
        const int u1 = int(g_uvRect.z), v1 = int(g_uvRect.w);
        const int u = u0 + gs_div_trunc_rcp((X - x0) * (u1 - u0), x1 - x0, asfloat(g_aux1.x));
        const int v = v0 + gs_div_trunc_rcp((Y - y0) * (v1 - v0), y1 - y0, asfloat(g_aux1.y));
        const float2 ss = fx_src_scale();
        const int su = int(round(float(u) * ss.x)) - fx_src_crop16();
        const int sv = int(round(float(v) * ss.y));
        const int uu = su - 8, vv = sv - 8;
        uint4 t;
        [branch] if ((flags & FXF_LINEAR) != 0u &&
                     fx_mbg_inside(uu >> 4, int(g_aux1.z), int(g_tex.z), fx_src_crop16() >> 4) &&
                     fx_mbg_inside(vv >> 4, int(g_aux1.w), int(g_tex.w), 0)) {
            t = fx_mbg_bilinear(uu >> 4, vv >> 4, uint(uu & 15), uint(vv & 15));
        } else {
            t = fx_sprite_texel(su, sv, flags);
        }
        col = fx_tfx(t, col, flags);
    }
    return fx_sprite_out(col, px, flags);
}
