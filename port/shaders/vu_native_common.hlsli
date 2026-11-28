// vu_native_common.hlsli: what the native draw's vertex shaders share
// (vu_native.hlsl, vu_native_lit.hlsl, vu_native_skin.hlsl,
// vu_native_grid.hlsl; port/render/rd_native.h), after the program's own
// header (vu_prelit.hlsl, vu_lit.hlsl, vu_skin.hlsl, vu_grid.hlsl).

// The pixel shaders' no-planes input (vu_common.hlsli VuPSIn under
// ICO_VU_NO_PLANES): the same locations, types and interpolation
struct VuNativeOut {
    float4 pos : SV_Position;
    VK_LOC(0) noperspective float4 col : COLOR0;
    VK_LOC(1) noperspective float3 stq : TEXCOORD0;
    VK_LOC(2) noperspective float2 plane : TEXCOORD1;
};

// vu_rec.w in a native draw's VuCB (rd_replay_vu.c vuDraw; no record is
// read): bits 0..1 the program's variant, bit 2 every triangle of the
// command exact (VU_NATIVE_EXACT: clip mode none, or a region-test command
// the CPU proved inside the window)
#define VU_NATIVE_EXACT 4u

// A vertex's position.  Where every triangle of the command is exact the
// reference draws each corner at its GS position (vu_triangle_out_pos's
// pme, vu_vtx_position: the snapped X and Y and gs_depth of the ftoi4 Z, in
// every state, a saturated Z near the eye and a Z past 0 included), so the
// native draw does too, bit for bit.  Elsewhere (code 36, a grid drawn
// without the proof under the camera rule) the position the reference
// gives a corner of a clipped triangle (vu_corner_cut_position: the GS
// position where the vertex has one, else the homogeneous form the GPU
// clips).
float4 vu_native_position(VuVtx v)
{
    const float4 vtx = vu_vtx_position(v);
    return (vu_rec.w & VU_NATIVE_EXACT) != 0u ? vtx : vu_corner_cut_position(v, vtx);
}
