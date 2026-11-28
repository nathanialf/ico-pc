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

// The triangle form (rd_native.h): a prelit draw the vertex form cannot
// take (code 36's cut and kick draws, code 32 without the CPU's proof, a
// chain plane, the hide or later mark) through the program's own entry's
// statements (vu_prelit.hlsl vu_prelit_vs and vu_common.hlsli vu_mesh_out,
// in their order: the triangle's three vertices at each corner, the region
// rule with the cards, the side band and the camera rule, the scissor
// program's cut and reject, the chain plane's distance and cull, the later
// bias), without the attribute planes (vu_attr_planes: no pixel shader of
// this path reads them).  The draw's own flags (VU_F_CUT_ONLY,
// VU_F_KICK_ONLY) and list (kick * 4 + corner, never the shared list) are
// the reference's.  A fused pair's kick (vu_fused_out, the merge builds
// alone) is never drawn here.
VuNativeOut vu_native_tri_out(VuVtx a, VuVtx b, VuVtx c, uint kick, uint corner, uint marks,
                              uint mode)
{
    VuVtx me = vu_pick(a, b, c, corner);
    uint rule = VU_RULE_EXACT;
    if (mode == VU_CLIP_REGION) {
        uint own;
        rule = vu_region_rule(a, b, c, VU_LO0, VU_HI4094, own);
        rule = vu_rule_beside(vu_rule_card(rule, marks, kick), own, a, b, c, marks);
    }
    uint exact;
    VuVSOut t = vu_triangle_out_pos(a, b, c, me, mode, rule, exact);
    t.plane.y = rule == VU_RULE_CLIP_BESIDE ? 1.0 : 0.0; // the side bands' pixels
    if (vu_batch.z != 0u) {
        // vu_plane_out's distance and cull (its planes' lanes aside)
        float da = vu_plane_distance(kick - 2u), db = vu_plane_distance(kick - 1u);
        float dc = vu_plane_distance(kick);
        bool past = da < 0.0 && db < 0.0 && dc < 0.0;
        t.pos.x = past ? VU_CULLED.x : t.pos.x;
        t.pos.y = past ? VU_CULLED.y : t.pos.y;
        t.pos.z = past ? VU_CULLED.z : t.pos.z;
        t.pos.w = past ? VU_CULLED.w : t.pos.w;
        t.plane.x = corner == 0u ? da : (corner == 1u ? db : dc);
    }
    if ((marks & VU_MARK_LATER) != 0u) {
        t = vu_later_out(t, a, b, c);
    }
    VuNativeOut o;
    o.pos = t.pos;
    o.col = t.col;
    o.stq = t.stq;
    o.plane = t.plane;
    return o;
}

VuNativeOut vu_native_prelit_tri_vs(uint vid : SV_VertexID)
{
    const uint mode = vu_draw.z & VU_CLIP_MASK;
    const uint kick = vid >> 2;
    VuNativeOut o;
    o.pos = VU_CULLED;
    o.col = float4(0.0, 0.0, 0.0, 0.0);
    o.stq = float3(0.0, 0.0, 1.0);
    o.plane = float2(1.0, 0.0);
    const uint marks = vu_kick_marks(kick);
    if (vu_content_hidden(marks)) {
        return o;
    }
    VuVtx a = vu_prelit_vertex(kick - 2u, mode);
    VuVtx b = vu_prelit_vertex(kick - 1u, mode);
    VuVtx c = vu_prelit_vertex(kick, mode);
    return vu_native_tri_out(a, b, c, kick, vid & 3u, marks, mode);
}
