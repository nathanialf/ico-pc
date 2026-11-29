// plain_corner.hlsl: the plain path's vertex shader (docs/port/PIPELINES.md,
// "The plain path"; port/render/rd_plain_draw.c).  The CPU has evaluated
// the corners of a prelit VU draw's kept triangles as vu_tri.hlsl
// vu_main_vs outputs them (port/render/rd_plain_corner.c) and written them
// into the upload ring, in t5 (vu_ring, the ring from rd_replay_vu.c
// s_ringBase); this shader fetches a corner and hands it to the existing
// pixel shaders unchanged.  The index value is a record's first qword times
// four plus its form k:
//   k 0  a GS record: q0 (GS X, Y, Z, flags), q1 (stq.xyz, col a byte a
//        channel, R lowest), q2.x plane.x where flags bit 2 (else 1); the
//        position vu_gs_position's (flags bit 0 the 16-bit wrap), plane.y
//        flags bit 1
//   k 1  a raw record: q0 pos, q1 (stq.xyz, col), q2 plane.xy
//   k 2  a GS record that is also the first corner of the triangle whose
//        corners are it and the two records after it (each its stride on:
//        two qwords, three where flags bit 2), the flat planes computed
//        here as the record stages compute them (vu_attr_planes; the
//        anchor flags bits 3..4; under the chain plane, flags bit 2, the
//        plane distance's: vu_plane_out)
//   k 3  a triangle's qword: x the corner's own record (k 0 or 1), y the
//        qword of its triangle's first GS record (as k 2)
// The corners' flat lanes are 0 but at a k 2 or 3 corner (vu_main_vs leaves
// them so but at a provoking corner whose planes hold).  Built with the
// merge builds' declarations (ICO_VU_MERGE: vu_ring at t5), group 1 the VU
// layout as every VU draw's.
#ifndef ICO_VU_MERGE
#define ICO_VU_MERGE 1
#endif
#include "vu_common.hlsli"

// a record of form k (0 or 1) at qword q into o's position, colour, STQ and
// plane; a GS record's vertex into v (GS X, Y, Z, RGBA, STQ) and its plane
// distance into d; its flags into f (0 for a raw record)
void plain_rec(uint q, uint k, inout VuVSOut o, inout VuVtx v, inout float d, inout uint f)
{
    uint4 q0 = vu_ring[q];
    uint4 q1 = vu_ring[q + 1u];
    uint4 rgba = uint4(q1.w & 255u, (q1.w >> 8) & 255u, (q1.w >> 16) & 255u, q1.w >> 24);
    o.stq = asfloat(q1.xyz);
    o.col = float4(rgba);
    if (k == 0u) {
        int gx = asint(q0.x);
        int gy = asint(q0.y);
        int gz = asint(q0.z);
        f = q0.w;
        o.pos = vu_gs_position(gx, gy, gz, (f & 1u) != 0u);
        d = 1.0;
        if ((f & 4u) != 0u) {
            d = asfloat(vu_ring[q + 2u].x);
        }
        o.plane = float2(d, (f & 2u) != 0u ? 1.0 : 0.0);
        v.gx = gx;
        v.gy = gy;
        v.gz = gz;
        v.rgba = rgba;
        v.stq = o.stq;
    } else {
        uint4 q2 = vu_ring[q + 2u];
        o.pos = asfloat(q0);
        o.plane = asfloat(q2.xy);
        d = o.plane.x;
        f = 0u;
    }
}

// the flat planes of the triangle whose first GS record is at qword q (its
// others a stride and two on) into o
VuVSOut plain_planes(VuVSOut o, uint q)
{
    VuVSOut oa = vu_out_init();
    VuVSOut ob = vu_out_init();
    VuVSOut oc = vu_out_init();
    VuVtx a = vu_vtx_init();
    VuVtx b = vu_vtx_init();
    VuVtx c = vu_vtx_init();
    float da = 1.0;
    float db = 1.0;
    float dc = 1.0;
    uint fa = 0u;
    uint fb = 0u;
    uint fc = 0u;
    plain_rec(q, 0u, oa, a, da, fa);
    uint s = (fa & 4u) != 0u ? 3u : 2u;
    plain_rec(q + s, 0u, ob, b, db, fb);
    plain_rec(q + 2u * s, 0u, oc, c, dc, fc);
    VuPlaneTri t;
    t.k = (fa >> 3) & 3u;
    float2 ta = vu_texel_offset(a);
    float2 tb = vu_texel_offset(b);
    float2 tc = vu_texel_offset(c);
    t.pa = vu_turn2(t.k, 0u, ta, tb, tc);
    t.pb = vu_turn2(t.k, 1u, ta, tb, tc);
    t.pc = vu_turn2(t.k, 2u, ta, tb, tc);
    t.g = vu_grad_basis(t.pa, t.pb, t.pc);
    o = vu_attr_planes(o, t, a, b, c, 1u);
    if ((fa & 4u) != 0u) {
        // vu_plane_out's planes of the distance
        float ra = vu_turn(t.k, 0u, da, db, dc);
        float rb = vu_turn(t.k, 1u, da, db, dc);
        float rc = vu_turn(t.k, 2u, da, db, dc);
        precise float x = (rb - ra) * t.g.x + (rc - ra) * t.g.y;
        precise float y = (rb - ra) * t.g.z + (rc - ra) * t.g.w;
        o.a1.w = ra;
        o.x1.w = x;
        o.y1.w = y;
    }
    return o;
}

VuVSOut plain_corner_vs(uint vid : SV_VertexID)
{
    VuVSOut o = vu_out_init();
    VuVtx v = vu_vtx_init();
    float d = 1.0;
    uint f = 0u;
    uint q = vid >> 2;
    uint k = vid & 3u;
    if (k == 3u) {
        uint4 s = vu_ring[q];
        plain_rec(s.x >> 2, s.x & 1u, o, v, d, f);
        return plain_planes(o, s.y);
    }
    plain_rec(q, k & 1u, o, v, d, f);
    if (k == 2u) {
        return plain_planes(o, q);
    }
    return o;
}
