// snap_tile.hlsl: the shadow tiles on DATE's snapshot path
// (port/render/rd_snap_tile.c; docs/port/RENDER_POST.md "The shadow tiles on
// the snapshot path").
//
// snap_tile_quad_vs: six corners an instance (SV_VertexID), one instance a
// texel of a shadow level's tile mask (SV_InstanceID: i % the mask's width
// across, i / it down), the texel itself the instance's input (the mask,
// RGBA8, copied into a vertex buffer). A live texel's quad covers every
// target texel whose UV under the composite's map falls in the texel's
// block of level texels [b B, min((b + 1) B, size)) at the copy's offset,
// one level texel wider each side (a clamped axis's first and last blocks
// reaching every UV past the level's edge), then two target texels wider,
// clamped to four texels past the target; a dead texel's six corners are
// one point (no area, nothing drawn). Drawn behind date_clear_ps (no
// output); the pipeline's stencil (RD_STENCIL_TILE_LIVE7) writes 1 into bit
// 7 under it. rd_snap_tile.c rd__snap_tile_span is the same arithmetic in C.
//
// DrawCB: g_param the composite's map (u = x g_param.x + g_param.y, v = y
// g_param.z + g_param.w, x, y the target's pixel centres); g_aux0 = (B, the
// mask's width, its height, the level's width); g_aux1 = (S repeated, T
// repeated, the level's height, 0); g_uvRect.xy the copy's offset in level
// texels (k times the level's width or height on a repeated axis, else 0),
// g_uvRect.zw the target's size in texels. FrameCB is the target's
// (rd__frame_group): the corners take fullscreen_triangle's map of the
// target onto the viewport.
#include "common.hlsli"

struct SnapTileIn {
    VK_LOC(0) float4 live : TEXCOORD0;
};

// one axis: the quad's pixel edges (lo, hi) for block b of n blocks, B
// level texels a block, size the level's, base the copy's offset, rep the
// axis repeated, a and c the map, t the target's size
float2 snap_tile_span(uint b, uint n, uint B, uint size, float base, uint rep, float a, float c,
                      float t)
{
    float lo = float(b * B) + base - 1.0;
    float hi = float(min((b + 1u) * B, size)) + base + 1.0;
    if (rep == 0u) {
        if (b == 0u) {
            lo = -1.0e7;
        }
        if (b + 1u == n) {
            hi = 1.0e7;
        }
    }
    const float x0 = (lo - c) / a;
    const float x1 = (hi - c) / a;
    const float e0 = clamp(floor(min(x0, x1)) - 2.0, -4.0, t + 4.0);
    const float e1 = clamp(ceil(max(x0, x1)) + 2.0, -4.0, t + 4.0);
    return float2(e0, e1);
}

float4 snap_tile_quad_vs(SnapTileIn i, uint vid : SV_VertexID, uint iid : SV_InstanceID)
    : SV_Position
{
    const uint mw = g_aux0.y;
    const uint bx = iid % mw;
    const uint by = iid / mw;
    const float2 sx = snap_tile_span(bx, mw, g_aux0.x, g_aux0.w, g_uvRect.x, g_aux1.x, g_param.x,
                                     g_param.y, g_uvRect.z);
    const float2 sy = snap_tile_span(by, g_aux0.z, g_aux0.x, g_aux1.z, g_uvRect.y, g_aux1.y,
                                     g_param.z, g_param.w, g_uvRect.w);
    // corners 0..5: (0,0) (1,0) (0,1) (0,1) (1,0) (1,1)
    const uint k = vid % 6u;
    const bool right = k == 1u || k == 4u || k == 5u;
    const bool down = k == 2u || k == 3u || k == 5u;
    float2 p = float2(right ? sx.y : sx.x, down ? sy.y : sy.x);
    if (i.live.x <= 0.0) {
        p = float2(sx.x, sy.x); // a dead texel: every corner one point
    }
    // fullscreen_triangle's map of the target's 0..1 onto the viewport
    const float2 t = p / g_uvRect.zw;
    const float2 s = g_misc.z != 0.0 ? g_misc.zw : float2(1.0, 1.0);
    return float4((t.x * 2.0 - 1.0) * s.x + (g_vpo.x - g_jitter.x) * g_vp.x,
                  (1.0 - t.y * 2.0) * s.y - (g_vpo.y - g_jitter.y) * g_vp.y, 0.0, 1.0);
}
