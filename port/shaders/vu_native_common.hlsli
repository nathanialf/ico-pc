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
//
// The corner-cut position is the native form's own statement of
// vu_common.hlsli vu_corner_cut_position (the same values): its flags as
// 1-or-0 uints joined by &, each lane chosen apart, where the shared
// helper's && chain is a branch in the reference's modules but became a
// select between booleans in the marks form's (tools/check_spirv.py's
// shape rule), and the reference's modules must keep their words.
float4 vu_native_cut_position(VuVtx v, float4 vtx)
{
    const uint xyOk = (v.gx != 2147483647 ? 1u : 0u) & (v.gx != (int)0x80000000u ? 1u : 0u) &
                      (v.gy != 2147483647 ? 1u : 0u) & (v.gy != (int)0x80000000u ? 1u : 0u);
    const uint snap = ((vu_draw.z & VU_F_EXTENDED) != 0u ? 1u : 0u) & (v.h.w > 0.0 ? 1u : 0u) &
                      (v.gz == 2147483647 ? 1u : 0u) & (v.clipf == 0u ? 1u : 0u) & xyOk;
    const uint keep = vu_has_gs_position(v) | snap;
    const float4 hom = vu_homogeneous_position(v.h);
    float4 o;
    o.x = keep != 0u ? vtx.x : hom.x;
    o.y = keep != 0u ? vtx.y : hom.y;
    o.z = keep != 0u ? vtx.z : hom.z;
    o.w = keep != 0u ? vtx.w : hom.w;
    return o;
}

float4 vu_native_position(VuVtx v)
{
    const float4 vtx = vu_vtx_position(v);
    const float4 cut = vu_native_cut_position(v, vtx);
    const uint exact = (vu_rec.w & VU_NATIVE_EXACT) != 0u ? 1u : 0u;
    float4 o;
    o.x = exact != 0u ? vtx.x : cut.x;
    o.y = exact != 0u ? vtx.y : cut.y;
    o.z = exact != 0u ? vtx.z : cut.z;
    o.w = exact != 0u ? vtx.w : cut.w;
    return o;
}

// The exact cut form (rd_native.h RD_NATIVE_FORM_CUT): a code 36 batch drawn
// as the reference draws it, by two draws, first VU_F_CUT_ONLY under the
// fans' state, then VU_F_KICK_ONLY (with VU_F_FUSED where rd_replay_vu.c
// fuses the pair), each through the marks form on the mesh's own list, so
// each corner knows its triangle (kick - 2, kick - 1, kick).  The verdict is
// the triangle's own, the reference's (vu_common.hlsli vu_triangle_out_pos,
// VU_CLIP_SCISSOR): cut where any corner has a clip flag, rejected where all
// three share one.  A flag a vertex outputs and the GPU interpolates would
// not do: a vertex shared by a cut and a kicked triangle has one value, and
// on a cut triangle whose flagged corner is one the flag is 0 along the
// edge between the two others.  So every corner evaluates its two
// neighbours' clip flags too and all three give the same constant.
//
// The clip flags of vertex v as the program computes them (vu_prelit.hlsl
// vu_prelit_vertex, vu_lit.hlsl vu_lit_vertex: clipw of VU memory 20..23
// times (pos, pos.w) of the vertex's qword 0): the same precise statements
// on the same words, so the same bits as the corner's own clipf.
uint vu_native_clipf(uint v)
{
    const float4 pos = vu_stream_f(VU_POS_QW(v, vu_vertex_qw(v)));
    return vu_clipw(vu_matm(20u, pos, pos.w));
}

// The corner's triangle in this draw (me its own vertex, corner 0..2): 0
// drawn by neither this draw (the other draw's, or rejected), 1 kicked
// (drawn by the kick draw), 2 cut (drawn by the cut draw).  The other two
// vertices: rd_native.c rd__native_cut_others, the fate rd__native_cut_fate
// (their C statements, rd_native_proof's case x).
uint vu_native_cut_fate(VuVtx me, uint kick, uint corner)
{
    // (flags combined after they are computed are uints, 1 or 0, as
    // vu_clipw's: a choice between booleans is a select tools/check_spirv.py
    // refuses)
    const uint fb = vu_native_clipf(kick - 2u + (corner == 0u ? 1u : 0u));
    const uint fc = vu_native_clipf(kick - (corner == 2u ? 1u : 0u));
    const uint cut = (me.clipf | fb | fc) != 0u ? 1u : 0u;
    const uint rejected = (me.clipf & fb & fc) != 0u ? 1u : 0u;
    const uint cutFlag = (vu_draw.z & VU_F_CUT_ONLY) != 0u ? 1u : 0u;
    const uint kickFlag = (vu_draw.z & VU_F_KICK_ONLY) != 0u ? 1u : 0u;
    // both: the one draw under one plan (every triangle, no mark;
    // rd_replay_vu.c doVuDraw, VU_FUSE_SAME), which the reference never draws
    const uint one = cutFlag & kickFlag;
    const uint cutOnly = cutFlag & (1u - one);
    const uint kickOnly = kickFlag & (1u - one);
    // the kick draw's, the cut draw's, or the six fcor tests' reject
    const uint none = (cut & (kickOnly | rejected)) | ((1u - cut) & cutOnly);
    return none != 0u ? 0u : (cut != 0u ? 2u : 1u);
}

// A marks-form corner in the exact cut form (fate: vu_native_cut_fate): a
// kicked triangle at its GS position (vu_vtx_position: the reference's code
// 1 for every corner of a triangle no corner of which is flagged), its
// pixels written unblended in a fused pair's kick draw (vu_fused_out's mark,
// the plane distance -1: rd_replay_vu.c fuses no exact cut form's pair with
// a clip plane); a cut triangle at the corner-cut position the marks form
// gives every corner of code 36 already (vu_native_position: the
// reference's codes 1 and 2 put the same bits there, the corner's GS
// position where it has one).  Returns the fate, or 3 in every other draw
// (no flag of the three: drawn as it is).
uint vu_native_cut_corner(VuVtx me, uint kick, uint corner, uint mode, inout float4 pos,
                          inout float2 plane)
{
    uint fate = 3u;
    // the cut draw, the kick draw, or (VU_F_FUSED alone) the one fused draw
    // of the whole command: cut triangles blended under the fans' state,
    // kicked ones written unblended
    const uint split =
        (vu_draw.z & (VU_F_CUT_ONLY | VU_F_KICK_ONLY | VU_F_FUSED)) != 0u ? 1u : 0u;
    const uint scissor = mode == VU_CLIP_SCISSOR ? 1u : 0u;
    if ((split & scissor) != 0u) {
        fate = vu_native_cut_fate(me, kick, corner);
        if (fate == 1u) {
            pos = vu_vtx_position(me);
            const uint fused = (vu_draw.z & VU_F_FUSED) != 0u ? 1u : 0u;
            const uint mark = fused & (vu_batch.z == 0u ? 1u : 0u);
            plane.x = mark != 0u ? -1.0 : plane.x;
        }
    }
    return fate;
}
