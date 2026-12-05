// shadow_cells.hlsl: the shadow composites over their live cells
// (port/render/rd_shadow_cells.c; docs/port/RENDER_PERF_2.md "The shadow
// composites over their live cells").
//
// shadow_cells_vs: a vertex twin of sprite_world_vs for one composite sprite
// drawn as a grid of cells over one of its rectangles: six corners an
// instance (SV_VertexID), one instance a cell (SV_InstanceID: i % the
// columns across, i / them down), no vertex buffer.  A cell's corners are
// the sprite's own vertex at those GS 12.4 places: the position through
// gs_xy_to_ndc and gs_depth as sprite_vertex takes them, the sprite's one
// colour, the UV the sprite's corners' UV taken in proportion to the place.
// A cell where no bilinear tap of any of its pixels, widened by the margin,
// reaches a level texel with alpha above 0 has its six corners at one point
// (no area, nothing drawn): there the composite's alpha test discards every
// fragment (As 0 after MODULATE), so nothing it would write is left out.
// The fragment entry is the composite's own.
//
// DrawCB: the composite's own, with
//   g_aux0   x, y the sprite's two corners (GS 12.4, x | y << 16), z its Z,
//            w its colour (RGBA8, R in the low byte)
//   g_aux1   x the columns | the rows << 16, y and z the cells' area's
//            first and last corner (GS 12.4, x | y << 16, inside the
//            sprite), w the margin in level texels (low byte) | 1 << 16
//            for the sabotage (every cell tested half the grid away) |
//            1 << 17 where s repeats | 1 << 18 where t repeats (the window's
//            texels wrapped as the sampler's REPEAT wraps them)
//   g_uvRect the UV (t1's texels) at the sprite's first corner (xy) and at
//            its second (zw), as its vertices hold them
// FrameCB is the composite's.
#include "sprite.hlsl"

// a cell's window of level texels past this many on an axis: taken live
// without reading it (the test stays conservative, the loop bounded)
#define SC_CAP 48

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

// the level texels [lo, hi] the bilinear taps of UVs between u0 and u1 can
// read, widened by m texels each side; clamped to the level's size where
// the axis clamps, left unwrapped where it repeats (sc_texel wraps each)
int2 sc_window(float u0, float u1, int m, int size, bool rep)
{
    const float lo = min(u0, u1), hi = max(u0, u1);
    const int a = int(floor(lo - 0.5)) - m;
    const int b = int(floor(hi - 0.5)) + 1 + m;
    return rep ? int2(a, b) : int2(clamp(a, 0, size - 1), clamp(b, 0, size - 1));
}

// texel i of a repeating axis of size texels (the sampler's REPEAT)
int sc_texel(int i, int size)
{
    const int r = i % size;
    return r < 0 ? r + size : r;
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

    // the cell's test: its window of level texels (the sabotage's half the
    // grid away), every texel's alpha read
    uint tx = cx, ty = cy;
    if (((g_aux1.w >> 16) & 1u) != 0u) {
        tx = (cx + cols / 2u) % cols;
        ty = (cy + rows / 2u) % rows;
    }
    const uint wx0 = sc_edge(lx, hx, tx, cols), wx1 = sc_edge(lx, hx, tx + 1u, cols);
    const uint wy0 = sc_edge(ly, hy, ty, rows), wy1 = sc_edge(ly, hy, ty + 1u, rows);
    uint lw, lh;
    g_texture.GetDimensions(lw, lh);
    const int m = int(g_aux1.w & 0xFFu);
    const bool repS = ((g_aux1.w >> 17) & 1u) != 0u, repT = ((g_aux1.w >> 18) & 1u) != 0u;
    const int2 wu = sc_window(sc_uv(wx0, ax, bx, g_uvRect.x, g_uvRect.z),
                              sc_uv(wx1, ax, bx, g_uvRect.x, g_uvRect.z), m, int(lw), repS);
    const int2 wv = sc_window(sc_uv(wy0, ay, by, g_uvRect.y, g_uvRect.w),
                              sc_uv(wy1, ay, by, g_uvRect.y, g_uvRect.w), m, int(lh), repT);
    // a window at the cap, or a repeating one as wide as its axis: live
    bool live = wu.y - wu.x >= SC_CAP || wv.y - wv.x >= SC_CAP ||
                (repS && wu.y - wu.x + 1 >= int(lw)) || (repT && wv.y - wv.x + 1 >= int(lh));
    [loop] for (int y = wv.x; y <= wv.y && !live; y++)
    {
        [loop] for (int x = wu.x; x <= wu.y && !live; x++)
        {
            const int tu = repS ? sc_texel(x, int(lw)) : x;
            const int tv = repT ? sc_texel(y, int(lh)) : y;
            live = g_texture.Load(int3(tu, tv, 0)).a > 0.0;
        }
    }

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
