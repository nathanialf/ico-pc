// plain_corner.hlsl: the plain path's vertex shader (docs/port/PIPELINES.md,
// "The plain path"; port/render/rd_plain_draw.c).  The CPU has evaluated
// every corner of a prelit VU draw's kept triangles as vu_tri.hlsl
// vu_main_vs outputs it (port/render/rd_plain_corner.c, RdPlainOut) and
// written it into the upload ring; this shader fetches the corner and hands
// it to the existing pixel shaders unchanged.  The index value is the
// corner's first qword in t5 (vu_ring, the ring from rd_replay_vu.c
// s_ringBase) times four plus its form k:
//   q0      pos
//   q1      stq.xyz, col a byte a channel (R lowest; the colours are the
//           VU's integers 0..255)
//   k 1, 3: q2 plane.xy (else the plane is (1, 0), vu_out_init's)
//   k 2, 3: then six qwords: (r.x, r.y, a0 a byte a channel, bit 0 r.z,
//           bit 1 r.w), a1, x0, x1, y0, y1 (else every flat lane is 0, as
//           vu_main_vs leaves a corner without planes)
// Built with the merge builds' declarations (ICO_VU_MERGE: vu_ring at t5),
// group 1 the VU layout as every VU draw's; every output word the CPU's
// (integers to float are exact for 0..255).
#ifndef ICO_VU_MERGE
#define ICO_VU_MERGE 1
#endif
#include "vu_common.hlsli"

// a byte a channel to 0..255 floats
float4 plain_bytes(uint w)
{
    return float4(uint4(w & 255u, (w >> 8) & 255u, (w >> 16) & 255u, w >> 24));
}

VuVSOut plain_corner_vs(uint vid : SV_VertexID)
{
    VuVSOut o = vu_out_init();
    uint q = vid >> 2;
    uint k = vid & 3u;
    uint4 q1 = vu_ring[q + 1u];
    o.pos = asfloat(vu_ring[q]);
    o.stq = asfloat(q1.xyz);
    o.col = plain_bytes(q1.w);
    uint f = q + 2u;
    if ((k & 1u) != 0u) {
        uint4 p = vu_ring[f];
        o.plane = asfloat(p.xy);
        f = f + 1u;
    }
    if ((k & 2u) != 0u) {
        uint4 r = vu_ring[f];
        o.r = float4(asfloat(r.x), asfloat(r.y), (r.w & 1u) != 0u ? 1.0 : 0.0,
                     (r.w & 2u) != 0u ? 1.0 : 0.0);
        o.a0 = plain_bytes(r.z);
        o.a1 = asfloat(vu_ring[f + 1u]);
        o.x0 = asfloat(vu_ring[f + 2u]);
        o.x1 = asfloat(vu_ring[f + 3u]);
        o.y0 = asfloat(vu_ring[f + 4u]);
        o.y1 = asfloat(vu_ring[f + 5u]);
    }
    return o;
}
