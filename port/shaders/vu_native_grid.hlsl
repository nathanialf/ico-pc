// vu_native_grid.hlsl: the native draw's vertex shader for the grids (mesh:
// RD_PROG_GRID code 20, RD_PROG_GRID_LIT codes 22 and 24, the procedural
// grids of prim_DispMesh3D: cloth, flags, the queen's barrier;
// docs/port/PIPELINES.md, "The native draw"; port/render/rd_native.h).
// The same draw as vu_native.hlsl's, with the mesh program's own vertex
// statements (vu_grid.hlsl vu_grid_vertex: M * pos, the divide, ftoi4, the
// strip's colour, the lights of the lit variants), from the draw's payload
// stream in the ring as the reference binds it, through the list the CPU
// writes for the draw (kick * 4 + corner over every strip: doVuDraw), one
// invocation a value.  The variant is the draw's: vu_rec.w in the native
// draw's VuCB (0 code 20, 1 code 22, 2 code 24).  A grid is drawn
// two-sided under the camera rule (ICO_VU_TWO_SIDED: every triangle its
// region rule drops is drawn clipped), so every triangle is drawn and the
// GPU's clipping is the whole rule there; elsewhere the CPU took the draw
// only where every vertex is inside the region window (rd_native.c
// rd__native_command's grid proof).  No marks but the draw's joined bit
// (which the region rule's card test alone reads), no chain plane.
#include "vu_grid.hlsl"

struct VuNativeOut {
    float4 pos : SV_Position;
    VK_LOC(0) noperspective float4 col : COLOR0;
    VK_LOC(1) noperspective float3 stq : TEXCOORD0;
    VK_LOC(2) noperspective float2 plane : TEXCOORD1;
};

VuNativeOut vu_native_grid_vs(uint vid : SV_VertexID)
{
    vid = VU_MERGE_ENTRY(vid); // the merge build: the draw's own value, its VuCB
    const uint v = (vid >> 2) - 2u + (vid & 3u);
    VuVtx a = vu_grid_vertex(v, vu_rec.w & 3u);
    VuNativeOut o;
    o.pos = vu_corner_cut_position(a, vu_vtx_position(a));
    o.col = float4(a.rgba);
    o.stq = a.stq;
    o.plane = float2(1.0, 0.0); // no chain plane
    return o;
}
