// plain_corner.hlsl: the plain path's vertex shader (docs/port/PIPELINES.md,
// "The plain path"; port/render/rd_plain_draw.c).  The CPU has evaluated
// every corner of a prelit VU draw as vu_tri.hlsl vu_main_vs outputs it
// (port/render/rd_plain_corner.c, RdPlainOut) and written it into the upload
// ring; this shader fetches the corner whose first qword of t5 (vu_ring, the
// ring from rd_replay_vu.c s_ringBase) is its index value and hands it to the
// existing pixel shaders unchanged.  A corner is four qwords, then seven
// more where it carries the flat planes (the triangle's provoking corner
// with planes; every other corner's flat lanes are 0, as vu_main_vs leaves
// them):
//   q0      pos
//   q1      col
//   q2      stq.xyz, plane.x
//   q3      plane.y, 1 when q4..q10 follow, 0, 0
//   q4..q10 a0, a1, x0, x1, y0, y1, r
// Built with the merge builds' declarations (ICO_VU_MERGE: vu_ring at t5),
// group 1 the VU layout as every VU draw's; no arithmetic, every output
// word the CPU's.
#ifndef ICO_VU_MERGE
#define ICO_VU_MERGE 1
#endif
#include "vu_common.hlsli"

VuVSOut plain_corner_vs(uint vid : SV_VertexID)
{
    VuVSOut o = vu_out_init();
    uint4 q2 = vu_ring[vid + 2u];
    uint4 q3 = vu_ring[vid + 3u];
    o.pos = asfloat(vu_ring[vid]);
    o.col = asfloat(vu_ring[vid + 1u]);
    o.stq = asfloat(q2.xyz);
    o.plane = float2(asfloat(q2.w), asfloat(q3.x));
    if (q3.y != 0u) {
        o.a0 = asfloat(vu_ring[vid + 4u]);
        o.a1 = asfloat(vu_ring[vid + 5u]);
        o.x0 = asfloat(vu_ring[vid + 6u]);
        o.x1 = asfloat(vu_ring[vid + 7u]);
        o.y0 = asfloat(vu_ring[vid + 8u]);
        o.y1 = asfloat(vu_ring[vid + 9u]);
        o.r = asfloat(vu_ring[vid + 10u]);
    }
    return o;
}
