// sheet_fold.hlsl: the fold of a run of stacked additive sheets into one draw (port/render/
// rd_sheet_fold_draw.h; docs/port/RENDER_PERF_3.md, "The boat's stacked sheets folded").
//
// One draw over the run's union box behind fx_rect_vs (a fullscreen triangle, the scissor the
// box), blended ONE / ONE onto SCENE inside the fog's read-only depth pass.  t1 the run's
// texture through s1 (the members' sampler), t2 SCENE's depth (read-only), t3 the layer table
// (RGBA32_UINT, Load only; rd_sheet_fold_draw.c lays it out):
//   row L < g_mode.x (layer L): texel 0 (triangles, GS Z, FIX | depth test << 8 | DECAL << 12,
//   anchor X bits), texel 1 the layer's GS box (x0, y0, x1, y1), texel 2 (anchor Y bits, 0, 0,
//   0), then 8 texels a triangle (SF_TRI_TEXELS): its three edges (A, B, C, top-left bit) and
//   its colour and STQ planes, every value in GS pixels from the layer's anchor;
//   row g_mode.z + ty, texel tx (g_mode.y tiles across, 0: no mask): the layers whose box
//   touches tile (tx, ty) of the grid from g_param.xy (GS pixels), 1 / g_param.z GS pixels a
//   side, g_param.w rows (bit L).
// A pixel's GS position from its texel as the VU pixel side places the planes' corners
// (common.hlsli gs_texel_offset, gs_plane_offset, run backwards); per layer touched: its depth
// test against SCENE's depth (gs_depth of its one GS Z, as the members' corners have it), the
// triangle that holds the pixel (edge functions, the top-left rule on a tie), the colour and
// STQ from that triangle's planes, the colour's integer (vu_col_int), one tap of t1 at S/Q,
// T/Q with the member's footprint (SampleGrad: its level of a generated chain), the texel's
// integer, MODULATE (or DECAL), the GS's premultiplied term
// min(floor(Cs FIX / 128), 255) (vu_dual_out_f DF_PREMUL), summed; the sum clamped once
// (rd_sheet_fold.h: the members' integer terms added one by one under COLCLAMP give the same
// bytes).  The output's alpha 0: SCENE's alpha under the run is written again before any read
// (the unit's plan holds the proof).
#define ICO_FX_FRAME 1
#include "fx_sprite.hlsl"

Texture2D<uint4> g_fold : ICO_REG(t3, 2);

#define SF_TRI_TEXELS 8u
#define SF_HEAD_TEXELS 3u

// one triangle's coverage at dg (GS pixels from the layer's anchor): every edge >= 0, a tie
// counted only on a top-left edge (bit e of tl)
bool sf_inside(float4 e0, float4 e1, float4 e2, uint tl, float2 dg)
{
    precise float a = e0.x * dg.x + e0.y * dg.y + e0.z;
    precise float b = e1.x * dg.x + e1.y * dg.y + e1.z;
    precise float c = e2.x * dg.x + e2.y * dg.y + e2.z;
    const bool ia = a > 0.0 || (a == 0.0 && (tl & 1u) != 0u);
    const bool ib = b > 0.0 || (b == 0.0 && (tl & 2u) != 0u);
    const bool ic = c > 0.0 || (c == 0.0 && (tl & 4u) != 0u);
    return ia && ib && ic;
}

float4 sheet_fold_ps(float4 pos : SV_Position) : SV_Target0
{
    const uint n = min(g_mode.x, 32u);
    const float d = g_dest.Load(int3(int2(pos.xy), 0)).r;
    // the texel's offset from the target's centre (gs_plane_offset with corner 0), and its
    // GS position (gs_texel_offset's inverse)
    precise float2 ct = g_target.xy * g_vp.zw * 0.5 - float2(g_vpo.z, 0.0);
    precise float2 pt = (pos.xy - ct - g_jitter.xy) - g_frame.w;
    precise float2 c = g_origin.xy + g_target.xy * 0.5;
    precise float2 gp = pt / g_vp.zw + c;
    uint mask = n >= 32u ? 0xFFFFFFFFu : ((1u << n) - 1u);
    if (g_mode.y != 0u) {
        // the tile of the mask's grid (GS pixels from g_param.xy, g_param.z tiles a GS pixel,
        // g_mode.y by g_param.w tiles) the pixel lies in; none outside it
        const float2 tf = floor((gp - g_param.xy) * g_param.z);
        if (tf.x < 0.0 || tf.y < 0.0 || tf.x >= float(g_mode.y) || tf.y >= g_param.w) {
            mask = 0u;
        } else {
            mask &= g_fold.Load(int3(int(tf.x), int(g_mode.z + uint(tf.y)), 0)).x;
        }
    }
    float3 sum = float3(0.0, 0.0, 0.0);
    while (mask != 0u) {
        const uint l = firstbitlow(mask);
        mask &= mask - 1u;
        const uint4 h = g_fold.Load(int3(0, int(l), 0));
        const float4 box = asfloat(g_fold.Load(int3(1, int(l), 0)));
        if (gp.x < box.x || gp.y < box.y || gp.x > box.z || gp.y > box.w) {
            continue;
        }
        // the depth test (GS ZTST: 1 ALWAYS, 2 GEQUAL, 3 GREATER) of the layer's one Z
        const uint ztst = (h.z >> 8) & 3u;
        const float z = gs_depth(h.y);
        if ((ztst == 2u && !(z >= d)) || (ztst == 3u && !(z > d)) || ztst == 0u) {
            continue;
        }
        const float2 anchor = float2(asfloat(h.w), asfloat(g_fold.Load(int3(2, int(l), 0)).x));
        precise float2 dg = gp - anchor;
        for (uint j = 0u; j < h.x; j++) {
            const int x0 = int(SF_HEAD_TEXELS + j * SF_TRI_TEXELS);
            const float4 e0 = asfloat(g_fold.Load(int3(x0, int(l), 0)));
            const float4 e1 = asfloat(g_fold.Load(int3(x0 + 1, int(l), 0)));
            const float4 e2 = asfloat(g_fold.Load(int3(x0 + 2, int(l), 0)));
            if (!sf_inside(e0, e1, e2, asuint(e0.w), dg)) {
                continue;
            }
            const float4 p0 = asfloat(g_fold.Load(int3(x0 + 3, int(l), 0))); // col a0, s a0
            const float4 px = asfloat(g_fold.Load(int3(x0 + 4, int(l), 0))); // col gx, s gx
            const float4 py = asfloat(g_fold.Load(int3(x0 + 5, int(l), 0))); // col gy, s gy
            const float4 tq = asfloat(g_fold.Load(int3(x0 + 6, int(l), 0))); // t a0 gx gy, q a0
            const float4 qq = asfloat(g_fold.Load(int3(x0 + 7, int(l), 0))); // q gx gy
            precise float4 cs = p0 + px * dg.x + py * dg.y;
            precise float tt = tq.x + tq.y * dg.x + tq.z * dg.y;
            precise float q = tq.w + qq.x * dg.x + qq.y * dg.y;
            const float3 col = max(floor(cs.rgb + 0.5), 0.0);
            const float2 uv = float2(cs.w, tt) / q;
            // the tap as the member's Sample takes it: its footprint from the UV's change a
            // target texel (the planes' derivative of S/Q and T/Q, a GS pixel being g_vp.zw
            // texels), so a mip chain the Enhanced filter generated is read at the member's
            // level (trilinear or anisotropic: the sampler s1 is the member's)
            const float2 ux = (float2(px.w, tq.y) - uv * qq.x) / q;
            const float2 uy = (float2(py.w, tq.z) - uv * qq.y) / q;
            const float3 t =
                max(floor(g_texture.SampleGrad(g_sampler, uv, ux / g_vp.z, uy / g_vp.w).rgb * 255.0 +
                          0.5),
                    0.0);
            const float3 m = (h.z & 0x1000u) != 0u ? t : min(floor(t * col * (1.0 / 128.0)), 255.0);
            sum += min(floor(m * float(h.z & 0xFFu) * (1.0 / 128.0)), 255.0);
            break;
        }
    }
    return float4(min(sum, 255.0) * (1.0 / 255.0), 0.0);
}
