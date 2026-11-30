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
// the position-only stream where the draw's VuCB names one (vu_common.hlsli
// VU_POS_QW; port/render/rd_vtx_pos.h)
#define ICO_VU_NATIVE_POS 1
#include "vu_prelit.hlsl"
#include "vu_native_common.hlsli"


VuNativeOut vu_native_prelit_vs(uint vid : SV_VertexID)
{
    vid = VU_MERGE_ENTRY(vid); // the merge build: the draw's own value, its VuCB
    const uint v = (vid >> 2) - 2u + (vid & 3u);
    const uint mode = vu_draw.z & VU_CLIP_MASK;
    VuVtx a = vu_prelit_vertex(v, mode);
    VuNativeOut o;
    o.pos = vu_native_position(a);
    o.col = float4(a.rgba);
    o.stq = a.stq;
    // the chain plane's distance (no side band, not a fused kick)
    o.plane = float2(vu_batch.z != 0u ? vu_plane_distance(v) : 1.0, 0.0);
    return o;
}

// The same draw of a command whose triangles carry the content table's
// hide mark or the later mark (rd_native.h, "the marks form"), through the
// mesh's own list: every value kick * 4 + corner is one corner of one
// triangle (kick - 2, kick - 1, kick), so the invocation knows its triangle
// and reads its marks (vu_kick_marks, the stream's mark qwords the VuCB
// names, as the reference's vu_prelit_vs and triangle stage read them).  A
// hidden triangle's corners are VU_CULLED (the reference draws it nowhere:
// vu_prelit_vs returns vu_out_init, the triangle stage VU_TF_HIDDEN).  A
// later triangle's corners take vu_later_out's depth: the bias of its own
// three GS vertices (vu_later_bias, the same precise statements on the same
// VuVtx values in the same order a, b, c), where all three have their GS
// position and Z is below the top band, added to the position's z times w.
// That is the reference's depth bit for bit, so the later triangle orders
// against its coplanar base and every other draw as the reference's does.
// The two other vertices are evaluated only on a later triangle's corners.
// It is also the exact cut form's shader (rd_native.h RD_NATIVE_FORM_CUT):
// in code 36's cut draw (VU_F_CUT_ONLY) and kick draw (VU_F_KICK_ONLY) each
// corner reads its two neighbours' clip flags and draws its triangle only
// where the reference's draw of that pass draws it (vu_native_cut_corner).
VuNativeOut vu_native_prelit_marks_vs(uint vid : SV_VertexID)
{
    vid = VU_MERGE_ENTRY(vid); // the merge build: the draw's own value, its VuCB
    const uint kick = vid >> 2;
    const uint v = kick - 2u + (vid & 3u);
    const uint mode = vu_draw.z & VU_CLIP_MASK;
    VuVtx me = vu_prelit_vertex(v, mode);
    VuNativeOut o;
    float4 pos = vu_native_position(me);
    o.col = float4(me.rgba);
    o.stq = me.stq;
    o.plane = float2(vu_batch.z != 0u ? vu_plane_distance(v) : 1.0, 0.0);
    // code 36's cut or kick draw in the exact cut form: the triangle's own
    // verdict, its position and mark (vu_native_common.hlsli)
    const uint fate = vu_native_cut_corner(me, kick, vid & 3u, mode, pos, o.plane);
    const uint marks = vu_kick_marks(kick);
    if ((marks & VU_MARK_LATER) != 0u) {
        VuVtx a = vu_prelit_vertex(kick - 2u, mode);
        VuVtx b = vu_prelit_vertex(kick - 1u, mode);
        VuVtx c = vu_prelit_vertex(kick, mode);
        uint zmax = max(asuint(a.gz), max(asuint(b.gz), asuint(c.gz)));
        if ((vu_has_gs_position(a) & vu_has_gs_position(b) & vu_has_gs_position(c)) != 0u &&
            zmax < 0xF0000000u) {
            precise float z = pos.z + vu_later_bias(a, b, c) * g_z.x * pos.w;
            pos.z = z;
        }
    }
    // (each lane chosen apart, as vu_common.hlsli vu_plane_out: a whole
    // vector chosen after it is computed would be a select on a vector of
    // booleans)
    // (1 or 0 each: flags combined after they are computed are uints)
    const uint hide = (vu_content_hidden(marks) ? 1u : 0u) | (fate == 0u ? 1u : 0u);
    const bool hidden = hide != 0u;
    o.pos.x = hidden ? VU_CULLED.x : pos.x;
    o.pos.y = hidden ? VU_CULLED.y : pos.y;
    o.pos.z = hidden ? VU_CULLED.z : pos.z;
    o.pos.w = hidden ? VU_CULLED.w : pos.w;
    return o;
}
