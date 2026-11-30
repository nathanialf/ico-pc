// vu_native_lit.hlsl: the native draw's vertex shaders for the lit meshes
// (normal_l: RD_PROG_LIT codes 32 and 36, RD_PROG_LIT_SPEC code 34,
// RD_PROG_REFLECT code 38; docs/port/PIPELINES.md, "The native draw";
// port/render/rd_native.h).  The same draw as vu_native.hlsl's for the
// prelit meshes, with the lit program's own vertex statements
// (vu_lit.hlsl vu_lit_vertex: M * pos, the divide, ftoi4, the two light
// matrices and the colour clamp, the specular power, the reflection's ST),
// one invocation a vertex the GPU does not reuse.  The variant is the
// draw's: vu_rec.w, which the native draw's VuCB carries in place of the
// triangle stage's rule (rd_replay_vu.c vuDraw: 0 normal_l, 1 its specular
// pass, 2 the reflection; no record is read), and its clip mode the
// reference's (vu_lit_mode: codes 34 and 38 the region test).  The
// position is vu_corner_cut_position, the colour, STQ and the chain
// plane's distance the no-planes pixel shaders' input.
// vu_native_lit_marks_vs is the marks form (vu_native.hlsl
// vu_native_prelit_marks_vs): the mesh's own list, the triangle's marks
// read, a hidden triangle culled, a later one's depth raised by the
// reference's vu_later_bias of its three GS vertices, and the exact cut
// form's code 36 cut and kick draws (vu_native_common.hlsli
// vu_native_cut_corner).
// the position-only stream where the draw's VuCB names one (vu_common.hlsli
// VU_POS_QW; port/render/rd_vtx_pos.h)
#define ICO_VU_NATIVE_POS 1
#include "vu_lit.hlsl"
#include "vu_native_common.hlsli"


VuNativeOut vu_native_lit_vs(uint vid : SV_VertexID)
{
    vid = VU_MERGE_ENTRY(vid); // the merge build: the draw's own value, its VuCB
    const uint v = (vid >> 2) - 2u + (vid & 3u);
    const uint variant = vu_rec.w & 3u;
    const uint mode = vu_lit_mode(variant);
    VuVtx a = vu_lit_vertex(v, mode, variant);
    VuNativeOut o;
    o.pos = vu_native_position(a);
    o.col = float4(a.rgba);
    o.stq = a.stq;
    o.plane = float2(vu_batch.z != 0u ? vu_plane_distance(v) : 1.0, 0.0);
    return o;
}

VuNativeOut vu_native_lit_marks_vs(uint vid : SV_VertexID)
{
    vid = VU_MERGE_ENTRY(vid);
    const uint kick = vid >> 2;
    const uint v = kick - 2u + (vid & 3u);
    const uint variant = vu_rec.w & 3u;
    const uint mode = vu_lit_mode(variant);
    VuVtx me = vu_lit_vertex(v, mode, variant);
    VuNativeOut o;
    float4 pos = vu_native_position(me);
    o.col = float4(me.rgba);
    o.stq = me.stq;
    o.plane = float2(vu_batch.z != 0u ? vu_plane_distance(v) : 1.0, 0.0);
    // code 36's cut or kick draw in the exact cut form (vu_native_common.hlsli)
    const uint fate = vu_native_cut_corner(me, kick, vid & 3u, mode, pos, o.plane);
    const uint marks = vu_kick_marks(kick);
    if ((marks & VU_MARK_LATER) != 0u) {
        VuVtx a = vu_lit_vertex(kick - 2u, mode, variant);
        VuVtx b = vu_lit_vertex(kick - 1u, mode, variant);
        VuVtx c = vu_lit_vertex(kick, mode, variant);
        uint zmax = max(asuint(a.gz), max(asuint(b.gz), asuint(c.gz)));
        if ((vu_has_gs_position(a) & vu_has_gs_position(b) & vu_has_gs_position(c)) != 0u &&
            zmax < 0xF0000000u) {
            precise float z = pos.z + vu_later_bias(a, b, c) * g_z.x * pos.w;
            pos.z = z;
        }
    }
    // each lane chosen apart (vu_common.hlsli vu_plane_out)
    // (1 or 0 each: flags combined after they are computed are uints)
    const uint hide = (vu_content_hidden(marks) ? 1u : 0u) | (fate == 0u ? 1u : 0u);
    const bool hidden = hide != 0u;
    o.pos.x = hidden ? VU_CULLED.x : pos.x;
    o.pos.y = hidden ? VU_CULLED.y : pos.y;
    o.pos.z = hidden ? VU_CULLED.z : pos.z;
    o.pos.w = hidden ? VU_CULLED.w : pos.w;
    return o;
}
