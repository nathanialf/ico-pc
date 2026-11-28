// vu_native_skin.hlsl: the native draw's vertex shader for the skinned
// meshes (cluster: RD_PROG_SKIN code 20, RD_PROG_SKIN_SPEC codes 22 and 24;
// docs/port/PIPELINES.md, "The native draw"; port/render/rd_native.h).
// The same draw as vu_native.hlsl's, with the cluster program's own vertex
// statements (vu_skin.hlsl vu_skin_vertex: the two bones' points from
// VuBoneCB blended by the weights, VU memory 4..7, the divide, ftoi4, the
// blended normal through the light matrices, the specular powers, the
// debug variant's fade and UV offset), one invocation a vertex, from the
// mesh's own list (a skinned mesh has no shared list).  The variant is the
// draw's: vu_rec.w in the native draw's VuCB (0 code 20, 1 code 22, 2 code
// 24; rd_replay_vu.c vuDraw), no record read.  The program has no chain
// plane, hide or later mark (vu_skin_main: chain false), and its region
// test reads memory 0 and 1: the CPU took the command only where every
// vertex is inside it (rd_native.c rd__native_skin_proof), so every
// triangle is the reference's exact one.  The position is
// vu_corner_cut_position, the outputs the no-planes pixel shaders' input.
#include "vu_skin.hlsl"

struct VuNativeOut {
    float4 pos : SV_Position;
    VK_LOC(0) noperspective float4 col : COLOR0;
    VK_LOC(1) noperspective float3 stq : TEXCOORD0;
    VK_LOC(2) noperspective float2 plane : TEXCOORD1;
};

VuNativeOut vu_native_skin_vs(uint vid : SV_VertexID)
{
    vid = VU_MERGE_ENTRY(vid); // the merge build: the draw's own value, its VuCB
    const uint v = (vid >> 2) - 2u + (vid & 3u);
    VuVtx a = vu_skin_vertex(v, vu_rec.w & 3u);
    VuNativeOut o;
    o.pos = vu_corner_cut_position(a, vu_vtx_position(a));
    o.col = float4(a.rgba);
    o.stq = a.stq;
    o.plane = float2(1.0, 0.0); // no chain plane
    return o;
}
