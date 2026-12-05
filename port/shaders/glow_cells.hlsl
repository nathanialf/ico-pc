// glow_cells.hlsl: the glow's paste over its live cells
// (port/render/rd_glow_cells.c; docs/port/RENDER_PERF_2.md "The glow's paste
// over its live cells").
//
// glow_cells_vs: a vertex twin of fx_rect_vs for the paste's inside (the
// part fx_paste_lean_ps or fx_paste_straight_ps draws, under its scissor):
// six corners an instance (SV_VertexID), one instance a cell (SV_InstanceID:
// i % the columns across, i / them down) of a grid over a GS rectangle that
// holds the scissor, no vertex buffer.  The fragment entry is the paste's
// own, and it takes U and V from the pixel's position (SV_Position), so a
// live cell's fragments are the whole draw's, byte for byte.
//
// A cell is dead (its six corners at one point: no area, nothing drawn)
// where every WORK3 texel any bilinear tap of its pixels reads, widened by
// the margin, is (0, 0, 0, 0): there the paste would add 0 to RGB and write
// alpha 0.  So a cell is also kept live where it holds a lamp texel (the
// CPU's lamps' boxes): SCENE's alpha there may be cleanUpFB's 192, which the
// paste rewrites.
//
// DrawCB: the paste's own (U and V from g_param, g_uvRect, g_aux1.xy, the
// source's scale and crop: post_lean.hlsl pln_uv), with
//   g_aux0   x the columns | the rows << 8 (each 1..255) | the margin in
//            WORK3 texels << 16 | 1 << 24 for the sabotage (every cell tested
//            half the grid away); y and z the cells' area's first and last
//            corner (GS 12.4, x | y << 16); w the first lamp box
//   g_mode   y and z the second and third lamp box (the inside's entries do
//            not read them: rd__glow_cells_why)
// A lamp box is in cells: x0 | y0 << 8 | x1 << 16 | y1 << 24, both ends in;
// 0x0000FFFF none.
// FrameCB is the paste's.
#include "post_lean.hlsl"

// a cell's window of WORK3 texels past this many on an axis: taken live
// without reading it (the test stays conservative, the loop bounded)
#define GC_CAP 48

// edge k of n over [lo, hi] (GS 12.4): integers, so two neighbouring cells
// take the same edge
uint gc_edge(uint lo, uint hi, uint k, uint n)
{
    return lo + ((hi - lo) * k) / n;
}

// the first texel of the bilinear taps at GS place XY: fx_paste_lean_ps's
int2 gc_base(int2 XY)
{
    return (pln_uv(XY) - 8) >> 4;
}

bool gc_in_box(uint b, uint cx, uint cy)
{
    return cx >= (b & 255u) && cy >= ((b >> 8) & 255u) && cx <= ((b >> 16) & 255u) &&
           cy <= (b >> 24);
}

float4 glow_cells_vs(uint vid : SV_VertexID, uint iid : SV_InstanceID) : SV_Position
{
    const uint cols = g_aux0.x & 255u, rows = (g_aux0.x >> 8) & 255u;
    const int m = int((g_aux0.x >> 16) & 255u);
    const uint lx = g_aux0.y & 0xFFFFu, ly = g_aux0.y >> 16;
    const uint hx = g_aux0.z & 0xFFFFu, hy = g_aux0.z >> 16;
    const uint cx = iid % cols, cy = iid / cols;
    const uint x0 = gc_edge(lx, hx, cx, cols), x1 = gc_edge(lx, hx, cx + 1u, cols);
    const uint y0 = gc_edge(ly, hy, cy, rows), y1 = gc_edge(ly, hy, cy + 1u, rows);

    bool live = gc_in_box(g_aux0.w, cx, cy) || gc_in_box(g_mode.y, cx, cy) ||
                gc_in_box(g_mode.z, cx, cy);
    if (!live) {
        // the cell's test (the sabotage's half the grid away): its window
        // of WORK3 texels, every byte read
        uint tx = cx, ty = cy;
        if ((g_aux0.x >> 24) != 0u) {
            tx = (cx + cols / 2u) % cols;
            ty = (cy + rows / 2u) % rows;
        }
        const int2 a = gc_base(int2(gc_edge(lx, hx, tx, cols), gc_edge(ly, hy, ty, rows)));
        const int2 b =
            gc_base(int2(gc_edge(lx, hx, tx + 1u, cols), gc_edge(ly, hy, ty + 1u, rows)));
        uint tw, th;
        g_texture.GetDimensions(tw, th);
        const int2 lo = clamp(min(a, b) - m, int2(0, 0), int2(tw, th) - 1);
        const int2 hi = clamp(max(a, b) + 1 + m, int2(0, 0), int2(tw, th) - 1);
        live = hi.x - lo.x >= GC_CAP || hi.y - lo.y >= GC_CAP;
        [loop] for (int y = lo.y; y <= hi.y && !live; y++)
        {
            [loop] for (int x = lo.x; x <= hi.x && !live; x++)
            {
                live = any(g_texture.Load(int3(x, y, 0)) != 0.0);
            }
        }
    }

    // corners 0..5: (0,0) (1,0) (0,1) (0,1) (1,0) (1,1); a dead cell's all
    // at its first
    const uint k = vid % 6u;
    const bool right = live && (k == 1u || k == 4u || k == 5u);
    const bool down = live && (k == 2u || k == 3u || k == 5u);
    return float4(gs_xy_to_ndc(uint2(right ? x1 : x0, down ? y1 : y0)),
                  gs_z_to_depth(g_blend.w, g_z.x), 1.0);
}
