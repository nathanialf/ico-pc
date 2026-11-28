// vu_native.hlsl: the native draw's vertex shader for the prelit meshes
// (docs/port/PIPELINES.md, "The native draw"; port/render/rd_native.h).
//
// The reference path draws a prelit command (normal_c, codes 32 and 34)
// through the pre-pass's record and vu_main_vs, three invocations a
// triangle, each reading its triangle's three vertex records and writing
// VuVSOut's 148 bytes of varyings with the attribute planes.  This shader
// draws the same command from the mesh's own stream, in the device arena
// since the mesh's first upload, through the mesh's index list (the
// shared vertices' list where there is one, rd_vu_share.h): one invocation
// a vertex the GPU does not reuse, which runs the program's own vertex
// statements (vu_prelit.hlsl vu_prelit_vertex: M * pos, the divide, ftoi4,
// the colour and ST) and outputs the position the reference gives that
// vertex as a corner of an exact triangle:
//   - vu_vtx_position: the 12.4 X and Y and gs_depth of the ftoi4 Z, so
//     the same position and depth bits as every other draw of the surface;
//   - code 34 (VU_CLIP_NONE): the 16-bit wrapped GS position where the
//     wrap changes X or Y (vu_triangle_out_pos's code 3), else the above;
//   - code 32 (VU_CLIP_REGION) only for a command the CPU proved wholly
//     inside the region window (rd_native.c rd__native_region_proof), so
//     every triangle is the rule's VU_RULE_EXACT and no corner is cut.
// The colour, STQ and plane (1, 0) go to the pixel shaders' no-planes
// builds (vu_np_ps, vu_texa_np_ps: VuPSIn, locations 0 to 2), which take
// the GPU's own interpolation, linear in screen space as the GS's.  What
// the reference's attribute planes made exact at every frame width is the
// one thing this path gives up: a colour or ST a few ulp apart, a level
// apart on a pixel where the value sits on a rounding edge (the native
// draw's gate, rd_native.h).
//
// The value is the mesh list's: kick * 4 + corner, or the shared list's
// canonical value of the same vertex; both name vertex kick - 2 + corner.
// The command's VuCB and stream are bound as for every VU draw (group 1,
// layoutVu; not a merge build: one draw a command).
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
    const uint v = (vid >> 2) - 2u + (vid & 3u);
    const uint mode = vu_draw.z & VU_CLIP_MASK;
    VuVtx a = vu_prelit_vertex(v, mode);
    float4 p = vu_vtx_position(a);
    if (mode == VU_CLIP_NONE && ((a.gx & 65535) != a.gx || (a.gy & 65535) != a.gy)) {
        // the vertex's own wrap test, as vu_triangle_out_pos's code 3
        p = vu_gs_position(a.gx, a.gy, a.gz, true);
    }
    VuNativeOut o;
    o.pos = p;
    o.col = float4(a.rgba);
    o.stq = a.stq;
    o.plane = float2(1.0, 0.0); // no chain plane, no side band, not a fused kick
    return o;
}
