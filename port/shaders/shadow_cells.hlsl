// shadow_cells.hlsl: the shadow composites over their live cells, the
// verdicts read from a mask of each level (port/render/rd_shadow_cells.c;
// docs/port/RENDER_PERF_3.md "The shadow composites over a mask of cells").
//
// shadow_cells_vs: a vertex twin of sprite_world_vs for one composite sprite
// drawn as a grid of cells over one of its rectangles: six corners an
// instance (SV_VertexID), one instance a cell (SV_InstanceID: i % the
// columns across, i / them down), no vertex buffer.  A cell's corners are
// the sprite's own vertex at those GS 12.4 places: the position through
// gs_xy_to_ndc and gs_depth as sprite_vertex takes them, the sprite's one
// colour, the UV the sprite's corners' UV taken in proportion to the place.
// A cell whose window of level texels (every bilinear tap of its pixels,
// widened by the margin) holds no texel of alpha above 0 by the level's mask
// has its six corners at one point (no area, nothing drawn): there the
// composite's alpha test discards every fragment (As 0 after MODULATE), so
// nothing it would write is left out.  The fragment entry is the
// composite's own.
//
// The mask (t3, made once a replay by shadow_tile_mask_ps with both axes
// wrapped, rd_shadow_cells.c maskDraw): texel j is 1 where any level texel
// of [j B - R, j B + B - 1 + R] (each axis, every index wrapped as REPEAT)
// holds alpha above 0.  A cell's window [a, b] on an axis is covered by mask
// texels j0 = floor((a + R) / B) and j1 = max(j0, floor((b - R) / B)) where
// j1 <= j0 + 1; a window no two mask texels cover, one reaching past the
// mask, or a repeating one as wide as its axis is live without a read.  So
// four fixed Loads of the mask, no loop and no read of the level here: a
// straight-line vertex shader (tools/check_spirv.py, the named rule
// VS_MASK_READ).  Float arithmetic throughout (small integers, exact), the
// comparisons and selects scalar (the vertex-shader envelope).
//
// DrawCB: the composite's own, with
//   g_aux0   x, y the sprite's two corners (GS 12.4, x | y << 16), z its Z,
//            w its colour (RGBA8, R in the low byte)
//   g_aux1   x the columns | the rows << 16, y and z the cells' area's
//            first and last corner (GS 12.4, x | y << 16, inside the
//            sprite), w the margin in level texels (bits 0-7) | the mask's
//            B (bits 8-11) | its R (bits 12-15) | 1 << 16 for the sabotage
//            (every cell's verdict inverted) | 1 << 17 where s repeats |
//            1 << 18 where t repeats (the window left unwrapped)
//   g_uvRect the UV (t1's texels) at the sprite's first corner (xy) and at
//            its second (zw), as its vertices hold them
//   g_tex    xy the level's texels (t1's, as the composite's own DrawCB)
// FrameCB is the composite's.
#include "sprite.hlsl"

// the level's mask (rd_shadow_cells.c; the layout's t3, read by this stage)
Texture2D<float4> g_cellMask : ICO_REG(t3, 2);

// edge k of n over [lo, hi] (GS 12.4): integers, so two neighbouring cells
// take the same edge
uint sc_edge(uint lo, uint hi, uint k, uint n)
{
    return lo + ((hi - lo) * k) / n;
}

// the UV at GS place g on one axis: the corners' UV in proportion (the ends
// exactly the corners')
float sc_uv(uint g, uint a, uint b, float ua, float ub)
{
    const float t = (float(g) - float(a)) / (float(b) - float(a));
    return ua * (1.0 - t) + ub * t;
}

// one axis of a cell: x its window's first texel, y its last (the taps of
// UVs between u0 and u1, m wider each side; clamped to the level where the
// axis clamps, left unwrapped where it repeats), z the first mask texel and
// w the second (clamped into the mask), plus *wide 1.0 where the window is
// live unread (a repeating window as wide as its axis, one before the mask's
// first texel or past its last, or one no two mask texels cover)
float4 sc_axis(float u0, float u1, float m, float size, float rep, float bk, float rc,
               out float wide)
{
    const float lo = min(u0, u1), hi = max(u0, u1);
    const float ra = floor(lo - 0.5) - m, rb = floor(hi - 0.5) + 1.0 + m;
    const float a = rep > 0.5 ? ra : clamp(ra, 0.0, size - 1.0);
    const float b = rep > 0.5 ? rb : clamp(rb, 0.0, size - 1.0);
    const float mw = floor((size + bk - 1.0) / bk);
    const float j0 = floor((a + rc) / bk);
    const float j1 = max(j0, floor((b - rc) / bk));
    const float full = rep > 0.5 ? float(b - a + 1.0 >= size) : 0.0;
    wide = max(max(full, float(j0 < 0.0)), max(float(j1 > mw - 1.0), float(j1 > j0 + 1.0)));
    return float4(a, b, clamp(j0, 0.0, mw - 1.0), clamp(j1, 0.0, mw - 1.0));
}

SpriteVSOut shadow_cells_vs(uint vid : SV_VertexID, uint iid : SV_InstanceID)
{
    const uint cols = g_aux1.x & 0xFFFFu, rows = g_aux1.x >> 16;
    const uint ax = g_aux0.x & 0xFFFFu, ay = g_aux0.x >> 16;
    const uint bx = g_aux0.y & 0xFFFFu, by = g_aux0.y >> 16;
    const uint lx = g_aux1.y & 0xFFFFu, ly = g_aux1.y >> 16;
    const uint hx = g_aux1.z & 0xFFFFu, hy = g_aux1.z >> 16;
    const uint cx = iid % cols, cy = iid / cols;
    const uint x0 = sc_edge(lx, hx, cx, cols), x1 = sc_edge(lx, hx, cx + 1u, cols);
    const uint y0 = sc_edge(ly, hy, cy, rows), y1 = sc_edge(ly, hy, cy + 1u, rows);

    // the cell's test: its window's mask texels, four fixed Loads
    const float m = float(g_aux1.w & 0xFFu);
    const float bk = float((g_aux1.w >> 8) & 0xFu), rc = float((g_aux1.w >> 12) & 0xFu);
    const float repS = float((g_aux1.w >> 17) & 1u), repT = float((g_aux1.w >> 18) & 1u);
    float wideU, wideV;
    const float4 au = sc_axis(sc_uv(x0, ax, bx, g_uvRect.x, g_uvRect.z),
                              sc_uv(x1, ax, bx, g_uvRect.x, g_uvRect.z), m, g_tex.x, repS, bk,
                              rc, wideU);
    const float4 av = sc_axis(sc_uv(y0, ay, by, g_uvRect.y, g_uvRect.w),
                              sc_uv(y1, ay, by, g_uvRect.y, g_uvRect.w), m, g_tex.y, repT, bk,
                              rc, wideV);
    const int u0 = int(au.z), u1 = int(au.w), v0 = int(av.z), v1 = int(av.w);
    const float hit = max(max(g_cellMask.Load(int3(u0, v0, 0)).r,
                              g_cellMask.Load(int3(u1, v0, 0)).r),
                          max(g_cellMask.Load(int3(u0, v1, 0)).r,
                              g_cellMask.Load(int3(u1, v1, 0)).r));
    const float livef = max(max(wideU, wideV), float(hit > 0.0));
    // the sabotage: every cell's verdict inverted (the live cells collapse)
    const float sab = float((g_aux1.w >> 16) & 1u);
    const bool live = abs(livef - sab) > 0.5;

    // corners 0..5: (0,0) (1,0) (0,1) (0,1) (1,0) (1,1); a dead cell's all
    // at its first
    const uint k = vid % 6u;
    const bool right = live && (k == 1u || k == 4u || k == 5u);
    const bool down = live && (k == 2u || k == 3u || k == 5u);
    const uint gx = right ? x1 : x0, gy = down ? y1 : y0;
    SpriteVSOut o;
    o.pos = float4(gs_xy_to_ndc(uint2(gx, gy)), gs_depth(g_aux0.z), 1.0);
    const uint c = g_aux0.w;
    o.col = float4(uint4(c & 255u, (c >> 8) & 255u, (c >> 16) & 255u, c >> 24));
    o.uv = gs_uv_norm(float2(sc_uv(gx, ax, bx, g_uvRect.x, g_uvRect.z),
                             sc_uv(gy, ay, by, g_uvRect.y, g_uvRect.w)));
    return o;
}
