// vu_native.hlsl: the native draw's vertex shader for the prelit meshes
// (docs/port/PIPELINES.md, "The native draw"; port/render/rd_native.h).
//
// The reference path draws a prelit command (normal_c, codes 32, 34 and 36)
// through the pre-pass's record and vu_main_vs, three invocations a
// triangle, each reading its triangle's three vertex records and writing
// VuVSOut's 148 bytes of varyings with the attribute planes, and code 36 as
// two draws a batch (the triangles the VU cuts, then the ones it kicks).
// This shader draws the same command from the mesh's own stream, in the
// device arena since the mesh's first upload, through the mesh's index list
// (the shared vertices' list where there is one, rd_vu_share.h), code 36's
// batch once: one invocation a vertex the GPU does not reuse, the program's
// own vertex statements (vu_prelit.hlsl vu_prelit_vertex: M * pos, the
// divide, ftoi4, the colour and ST), and no decision per triangle.  The
// position is the one the reference gives the vertex as a corner of a
// triangle the GPU clips (vu_corner_cut_position): its GS position (12.4 X
// and Y, gs_depth of the ftoi4 Z: the bits every exact triangle and every
// clipped triangle's in-range corner of the reference has) where it has
// one, else the homogeneous form (vu_homogeneous_position: the GS Z linear
// in clip space), which the GPU clips against the view volume (0 <= z <=
// w: behind the eye, past GS Z 0) and the target.  The colour, STQ and the
// chain plane's distance (vu_plane_distance; 1 without one) go to the
// pixel shaders' no-planes builds (vu_np_ps, vu_texa_np_ps: VuPSIn,
// locations 0 to 2), which take the GPU's own interpolation, linear in
// screen space as the GS's; a pixel past the chain plane is discarded
// there (DF_PLANE), so a triangle wholly past it draws nothing, as the
// reference's cull.
//
// The value is the mesh list's: kick * 4 + corner, or the shared list's
// canonical value of the same vertex; both name vertex kick - 2 + corner.
// The command's VuCB and stream are bound as for every VU draw (group 1,
// layoutVu); the merge build (ICO_VU_MERGE: vu_native_prelit_merge_vs)
// reads each draw's VuCB through the run's table, so consecutive native
// draws of one state are one GPU draw (rd_replay_vu.c vuDraw's run).
#include "vu_prelit.hlsl"

// The pixel shaders' no-planes input (vu_common.hlsli VuPSIn under
// ICO_VU_NO_PLANES): the same locations, types and interpolation
struct VuNativeOut {
    float4 pos : SV_Position;
    VK_LOC(0) noperspective float4 col : COLOR0;
    VK_LOC(1) noperspective float3 stq : TEXCOORD0;
    VK_LOC(2) noperspective float2 plane : TEXCOORD1;
};

VuNativeOut vu_native_prelit_vs(uint vid : SV_VertexID)
{
    vid = VU_MERGE_ENTRY(vid); // the merge build: the draw's own value, its VuCB
    const uint v = (vid >> 2) - 2u + (vid & 3u);
    const uint mode = vu_draw.z & VU_CLIP_MASK;
    VuVtx a = vu_prelit_vertex(v, mode);
    VuNativeOut o;
    o.pos = vu_corner_cut_position(a, vu_vtx_position(a));
    o.col = float4(a.rgba);
    o.stq = a.stq;
    // the chain plane's distance (no side band, not a fused kick)
    o.plane = float2(vu_batch.z != 0u ? vu_plane_distance(v) : 1.0, 0.0);
    return o;
}
