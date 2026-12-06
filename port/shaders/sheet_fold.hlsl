// sheet_fold.hlsl: the fold of a run of stacked additive sheets into one draw (port/render/
// rd_sheet_fold_draw.h; docs/port/RENDER_PERF_3.md, "The boat's stacked sheets folded").
//
// One draw over the run's union box behind fx_rect_vs (a fullscreen triangle, the scissor the
// box), blended ONE / ONE onto SCENE inside the fog's read-only depth pass.  t1 the run's
// texture through s1, t2 SCENE's depth (read-only), t3 the layer table (RGBA32_UINT, Load
// only; read by the TABLE form alone).  The form in g_mode.w (rd_sheet_fold_draw.h
// RD_SFD_FORM_*): 1 the lean form, the bits 2 (LEVEL) and 4 (TABLE) the bench's variants.
//
// The lean form: every layer's constants in the draw's block after DrawCB's words (g_sfL,
// SF_LVEC words of four a layer, rd_sheet_fold_draw.c rd_sfd_lean lays them out): word 0 (GS
// Z, FIX | depth test << 8 | DECAL << 12, the anchor's X and Y bits), 1 (S/Q from the anchor:
// a0, gx, gy; the layer's level of detail), 2 (T/Q: a0, gx, gy), 3 the outline's GS box, 4 to
// 6 the colour's plane (R a0 gx gy, G a0 gx gy, B a0 gx gy; word 2's w and word 6's yzw two
// corners where the outline's answer is turned, NaN for none), 7 to 14 the outline's edges (A,
// B, C, bit 0 the top-left rule, bit 1 the edge's group goes on: the corner after it is
// reflex, the region there the union of the two half-planes).  The layers walked in order
// (a loop uniform over the draw); a layer whose box the pixel's 2 x 2 quad nears (its first
// texel within two texels up and left of the box: g_uvRect.xy) takes one implicit tap of t1
// through the members' sampler in the quad's uniform flow (the device's own level and filter,
// as the members' taps), and adds its term where the pixel is live: inside the box, the depth
// test (gs_depth of its one GS Z against SCENE's) and the outline; the colour's integer
// (vu_col_int), MODULATE (or DECAL), the GS's premultiplied term min(floor(Cs FIX / 128), 255)
// (vu_dual_out_f DF_PREMUL), summed; the sum clamped once (rd_sheet_fold.h: the members'
// integer terms added one by one under COLCLAMP give the same bytes).  The texture reads:
// SCENE's depth once and a tap a layer near the quad; no table read.
//
// LEVEL (the bench's variant): the tap SampleLevel at the layer's level (the CPU's, from the
// one UV map and the members' sampler: rd_sheet_fold_draw.c lodOf) through the trilinear set,
// behind the box, depth and outline tests (a failing layer takes no tap).
// TABLE (the bench's variant): the layers from t3 as the earlier form read them (row L <
// g_mode.x: texel 0 the triangles, GS Z, flags, the anchor's X bits; texel 1 the box; texel 2
// the anchor's Y bits; 8 texels a triangle: three edges and the colour and STQ planes; row
// g_mode.z + ty, texel tx: the tile's layer mask over the grid from g_param.xy, 1 / g_param.z
// GS pixels a side), every triangle of a layer the quad's tile names walked; with the implicit
// tap it is the earlier form.
// A pixel's GS position from its texel as the VU pixel side places the planes' corners
// (common.hlsli gs_texel_offset, gs_plane_offset, run backwards).  The output's alpha 0:
// SCENE's alpha under the run is written again before any read (the unit's plan holds the
// proof).
#define ICO_FX_FRAME 1
#define SF_LVEC 15u
#define ICO_DRAWCB_TAIL uint4 g_sfL[32u * SF_LVEC];
#include "fx_sprite.hlsl"

Texture2D<uint4> g_fold : ICO_REG(t3, 2);

#define SF_TRI_TEXELS 8u
#define SF_HEAD_TEXELS 3u
#define SF_LEVEL 2u
#define SF_TABLE 4u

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

// a lean layer's outline at dg: its edges' half-planes, a group's (edges joined at a reflex
// corner) united, the groups intersected, the answer turned at the (up to two) corners where
// the triangles' union answers otherwise (rd_sfd_lean_inside on the CPU)
bool sf_outline(uint b, float2 dg)
{
    const float4 t0 = asfloat(g_sfL[b + 6u]);
    const bool turn = (dg.x == asfloat(g_sfL[b + 2u].w) && dg.y == t0.y) ||
                      (dg.x == t0.z && dg.y == t0.w);
    bool inside = true;
    bool grp = false;
    [unroll] for (uint j = 0u; j < 8u; j++) {
        const uint4 e = g_sfL[b + 7u + j];
        precise float a = asfloat(e.x) * dg.x + asfloat(e.y) * dg.y + asfloat(e.z);
        grp = grp || a > 0.0 || (a == 0.0 && (e.w & 1u) != 0u);
        if ((e.w & 2u) == 0u) {
            inside = inside && grp;
            grp = false;
        }
    }
    return inside != turn;
}

// the layer's depth test (GS ZTST: 1 ALWAYS, 2 GEQUAL, 3 GREATER) of its one Z against d
bool sf_depth(uint flags, uint zi, float d)
{
    const uint ztst = (flags >> 8) & 3u;
    const float z = gs_depth(zi);
    return !((ztst == 2u && !(z >= d)) || (ztst == 3u && !(z > d)) || ztst == 0u);
}

// the texel's integer
float3 sf_texel(float4 s)
{
    return max(floor(s.rgb * 255.0 + 0.5), 0.0);
}

// one layer's premultiplied term from its texel t and colour cs (flags: FIX, DECAL)
float3 sf_term(float3 t, float3 cs, uint flags)
{
    const float3 col = max(floor(cs + 0.5), 0.0);
    const float3 m = (flags & 0x1000u) != 0u ? t : min(floor(t * col * (1.0 / 128.0)), 255.0);
    return min(floor(m * float(flags & 0xFFu) * (1.0 / 128.0)), 255.0);
}

// the lean layer's colour and UV at dg
float3 sf_colour(uint b, float2 dg)
{
    const float4 c0 = asfloat(g_sfL[b + 4u]);
    const float4 c1 = asfloat(g_sfL[b + 5u]);
    const float4 c2 = asfloat(g_sfL[b + 6u]);
    precise float r = c0.x + c0.y * dg.x + c0.z * dg.y;
    precise float g = c0.w + c1.x * dg.x + c1.y * dg.y;
    precise float bl = c1.z + c1.w * dg.x + c2.x * dg.y;
    return float3(r, g, bl);
}

float2 sf_uv(uint b, float2 dg)
{
    const float4 mu = asfloat(g_sfL[b + 1u]);
    const float4 mv = asfloat(g_sfL[b + 2u]);
    precise float u = mu.x + mu.y * dg.x + mu.z * dg.y;
    precise float v = mv.x + mv.y * dg.x + mv.z * dg.y;
    return float2(u, v);
}

// the earlier form's walk of the table (TABLE), its tap implicit or at the layer's level (LEVEL)
float3 sf_table(uint n, float2 gp, float2 gq, float d, bool aniso)
{
    uint mask = n >= 32u ? 0xFFFFFFFFu : ((1u << n) - 1u);
    if (g_mode.y != 0u) {
        // the tile of the mask's grid the quad lies in; none outside it
        const float2 tf = floor((gq - g_param.xy) * g_param.z);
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
        bool live = !(gp.x < box.x || gp.y < box.y || gp.x > box.z || gp.y > box.w) &&
                    sf_depth(h.z, h.y, d);
        const float2 anchor = float2(asfloat(h.w), asfloat(g_fold.Load(int3(2, int(l), 0)).x));
        precise float2 dg = gp - anchor;
        uint hit = 0xFFFFFFFFu;
        for (uint j = 0u; j < h.x; j++) {
            const int xj = int(SF_HEAD_TEXELS + j * SF_TRI_TEXELS);
            const float4 e0 = asfloat(g_fold.Load(int3(xj, int(l), 0)));
            const float4 e1 = asfloat(g_fold.Load(int3(xj + 1, int(l), 0)));
            const float4 e2 = asfloat(g_fold.Load(int3(xj + 2, int(l), 0)));
            if (hit == 0xFFFFFFFFu && sf_inside(e0, e1, e2, asuint(e0.w), dg)) {
                hit = j;
            }
        }
        live = live && hit != 0xFFFFFFFFu;
        const int x0 = int(SF_HEAD_TEXELS + (hit != 0xFFFFFFFFu ? hit : 0u) * SF_TRI_TEXELS);
        const float4 p0 = asfloat(g_fold.Load(int3(x0 + 3, int(l), 0))); // col a0, s a0
        const float4 px = asfloat(g_fold.Load(int3(x0 + 4, int(l), 0))); // col gx, s gx
        const float4 py = asfloat(g_fold.Load(int3(x0 + 5, int(l), 0))); // col gy, s gy
        const float4 tq = asfloat(g_fold.Load(int3(x0 + 6, int(l), 0))); // t a0 gx gy, q a0
        const float4 qq = asfloat(g_fold.Load(int3(x0 + 7, int(l), 0))); // q gx gy
        precise float4 cs = p0 + px * dg.x + py * dg.y;
        precise float tt = tq.x + tq.y * dg.x + tq.z * dg.y;
        precise float q = tq.w + qq.x * dg.x + qq.y * dg.y;
        const float2 uv = float2(cs.w, tt) / q;
        if (aniso) {
            const float3 t = sf_texel(g_texture.Sample(g_sampler, uv));
            if (live) {
                sum += sf_term(t, cs.rgb, h.z);
            }
        } else if (live) {
            const float lod = asfloat(g_sfL[l * SF_LVEC + 1u].w);
            sum += sf_term(sf_texel(g_texture.SampleLevel(g_sampler, uv, lod)), cs.rgb, h.z);
        }
    }
    return sum;
}

float4 sheet_fold_ps(float4 pos : SV_Position) : SV_Target0
{
    const uint n = min(g_mode.x, 32u);
    const uint form = g_mode.w;
    const float d = g_dest.Load(int3(int2(pos.xy), 0)).r;
    // the texel's GS position (gs_texel_offset's inverse); the same for its 2 x 2 quad's first
    // texel (the implicit tap's and the table's quad-uniform choices)
    precise float2 ct = g_target.xy * g_vp.zw * 0.5 - float2(g_vpo.z, 0.0);
    precise float2 c = g_origin.xy + g_target.xy * 0.5;
    precise float2 gp = ((pos.xy - ct - g_jitter.xy) - g_frame.w) / g_vp.zw + c;
    precise float2 gq =
        ((floor(pos.xy * 0.5) * 2.0 + 0.5 - ct - g_jitter.xy) - g_frame.w) / g_vp.zw + c;
    const bool aniso = (form & SF_LEVEL) == 0u; // the implicit tap through the members' sampler
    float3 sum = float3(0.0, 0.0, 0.0);
    if ((form & SF_TABLE) != 0u) {
        sum = sf_table(n, gp, gq, d, aniso);
    } else {
        for (uint l = 0u; l < n; l++) {
            const uint b = l * SF_LVEC;
            const uint4 h = g_sfL[b];
            const float4 box = asfloat(g_sfL[b + 3u]);
            if (aniso) {
                // the quad near the box (its first texel within two texels up and left): the
                // implicit tap in the quad's uniform flow, live or not
                if (gq.x < box.x - g_uvRect.x || gq.y < box.y - g_uvRect.y || gq.x > box.z ||
                    gq.y > box.w) {
                    continue;
                }
                precise float2 dg = gp - asfloat(h.zw);
                const bool live = !(gp.x < box.x || gp.y < box.y || gp.x > box.z || gp.y > box.w) &&
                                  sf_depth(h.y, h.x, d) && sf_outline(b, dg);
                const float3 t = sf_texel(g_texture.Sample(g_sampler, sf_uv(b, dg)));
                if (live) {
                    sum += sf_term(t, sf_colour(b, dg), h.y);
                }
                continue;
            }
            if (gp.x < box.x || gp.y < box.y || gp.x > box.z || gp.y > box.w ||
                !sf_depth(h.y, h.x, d)) {
                continue;
            }
            precise float2 dg = gp - asfloat(h.zw);
            if (!sf_outline(b, dg)) {
                continue;
            }
            const float lod = asfloat(g_sfL[b + 1u].w);
            const float3 t = sf_texel(g_texture.SampleLevel(g_sampler, sf_uv(b, dg), lod));
            sum += sf_term(t, sf_colour(b, dg), h.y);
        }
    }
    return float4(min(sum, 255.0) * (1.0 / 255.0), 0.0);
}
