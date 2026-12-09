// vfetch_probe.hlsl: the rc bench's vertex fetch rows (port/render/rd_vfetch_rows.h): one synthetic
// scene a row, the same triangles in every row, its per-vertex words read a different way in each,
// so the bench prices on the device how a vertex stage reads what vu_main_vs (vu_tri.hlsl) reads
// from its record.  The words (rd_vfetch_rows.c makes them):
//   the verdict word   one uint4 a triangle (vu_main_vs's slot A word a0): x the flags (bit 0 set:
//                      the triangle not drawn; 0 in every triangle), y to w words
//   the three planes   three uint4 a corner (vu_rec_vertex's three reads, the corner's record):
//                      p0 = the position x, y in 0..1 of the target, z, the red; p1 = green, blue,
//                      S, T; p2 = Q, fog, U, V (each a float's bits)
//   the six flat words six uint4 a triangle, read on corner 0 alone (vu_rec_planes's flat reads)
// Every word is the bits of a finite float of sign 0, so the OR of any of them is never 0xFFFFFFFF:
// the outputs depend on every word read (the reads cannot be dropped) and are the same in every
// row (the picture the same in every row: the rows' picture check).
//   vf_attr_vs    (row a) the three planes as vertex attributes (float4 x 3, the bits read back),
//                 no buffer or texture read in the vertex stage
//   vf_gather_vs  (row b) the verdict word and the three planes from storage blocks by the vertex
//                 index (kick * 4 + corner, as vu_main_vs), the six flat words on corner 0
//   vf_btex_vs    (row c) vf_gather_vs with the blocks named as vu_main_vs's (vu_stream, vu_rec_buf):
//                 under ICO_RHI_GL_RECORD_TEX=1 the OpenGL ES backend reads vu_rec_buf through a
//                 buffer texture (texelFetch on usamplerBuffer), as it does the game's record
//   vf_inst_vs    (row d) every word of the triangle as 16 per-instance attributes (one instance a
//                 triangle, 3 vertices, divisor 1), the corner's chosen by the vertex index
//   vf_dead_vs    (row e) vf_attr_vs with vf_gather_vs's blocks declared, bound and read only
//                 under a word of VfCB that is 0 at run time
//   vf_wide_vs    (row f) vf_gather_vs with vu_main_vs's outputs (VuVSOut: three noperspective,
//                 seven flat, all highp), the flat words and the verdict word in the flat ones
//   vf_ps         the minimal outputs' colour
//   vf_wide_ps    vf_wide_vs's colour, every other output read (their sum against 1e30: never
//                 above it, so the colour is vf_ps's)
// The forms are the envelope's (docs/port/SHADERS.md): scalar comparisons, ?: between numbers, a
// vector chosen value by value, no loop.
#include "reg.hlsli"

#ifdef __spirv__
#define VK_LOC(n) [[vk::location(n)]]
#else
#define VK_LOC(n)
#endif

// x the planes' stride (corners in the scene), y the flat words' first element, z the dead row's
// gate (0), w 0
cbuffer VfCB : ICO_REG(b0, 0)
{
    uint4 vf_n;
};

struct VfOut {
    float4 pos : SV_Position;
    VK_LOC(0) noperspective float4 col : COLOR0;
};

struct VfWideOut {
    float4 pos : SV_Position;
    VK_LOC(0) noperspective float4 col : COLOR0;
    VK_LOC(1) noperspective float3 stq : TEXCOORD0;
    VK_LOC(2) noperspective float2 plane : TEXCOORD1;
    VK_LOC(3) nointerpolation float4 a0 : TEXCOORD2;
    VK_LOC(4) nointerpolation float4 a1 : TEXCOORD3;
    VK_LOC(5) nointerpolation float4 x0 : TEXCOORD4;
    VK_LOC(6) nointerpolation float4 x1 : TEXCOORD5;
    VK_LOC(7) nointerpolation float4 y0 : TEXCOORD6;
    VK_LOC(8) nointerpolation float4 y1 : TEXCOORD7;
    VK_LOC(9) nointerpolation float4 r : TEXCOORD8;
};

uint vf_or4(uint4 v)
{
    return v.x | v.y | v.z | v.w;
}

// the corner's outputs from its planes; m the OR of every word read (never all ones)
VfOut vf_out(uint4 p0, uint4 p1, uint4 p2, uint m)
{
    VfOut o;
    o.pos.x = asfloat(p0.x) * 2.0 - 1.0;
    o.pos.y = asfloat(p0.y) * 2.0 - 1.0;
    o.pos.z = m == 0xFFFFFFFFu ? -1.0 : asfloat(p0.z);
    o.pos.w = 1.0;
    o.col.x = asfloat(p0.w);
    o.col.y = asfloat(p1.x);
    o.col.z = asfloat(p1.y);
    o.col.w = (p2.y | p2.z | p2.w | p1.z | p1.w | p2.x) == 0xFFFFFFFFu ? 0.0 : 1.0;
    return o;
}

VfOut vf_none()
{
    VfOut o;
    o.pos = float4(0.0, 0.0, 0.0, 1.0);
    o.col = float4(0.0, 0.0, 0.0, 0.0);
    return o;
}

#if defined(ICO_VFETCH_ATTR) || defined(ICO_VFETCH_DEAD)
struct VfAttrIn {
    VK_LOC(0) float4 p0 : TEXCOORD0;
    VK_LOC(1) float4 p1 : TEXCOORD1;
    VK_LOC(2) float4 p2 : TEXCOORD2;
};
#endif

#if defined(ICO_VFETCH_GATHER) || defined(ICO_VFETCH_DEAD) || defined(ICO_VFETCH_WIDE)
StructuredBuffer<uint4> vf_stream : ICO_REG(t0, 1);
StructuredBuffer<uint4> vf_rec : ICO_REG(t4, 1);
#define VF_STREAM vf_stream
#define VF_REC vf_rec
#elif defined(ICO_VFETCH_BTEX)
// vu_main_vs's names: the OpenGL ES text's second block is then of type vu_rec_buf, the block
// ICO_RHI_GL_RECORD_TEX=1 reads through a buffer texture (port/rhi/gl/gl_es_fall.c)
StructuredBuffer<uint4> vu_stream : ICO_REG(t0, 1);
StructuredBuffer<uint4> vu_rec_buf : ICO_REG(t4, 1);
#define VF_STREAM vu_stream
#define VF_REC vu_rec_buf
#endif

#ifdef VF_REC
// the corner's reads (vu_main_vs's common case): the verdict word, the three planes, and on
// corner 0 the six flat words; false: the triangle not drawn
bool vf_gather(uint vid, out uint4 a0, out uint4 p0, out uint4 p1, out uint4 p2, out uint m,
               out uint4 f0, out uint4 f1, out uint4 f2, out uint4 f3, out uint4 f4, out uint4 f5)
{
    uint t = vid >> 2;
    uint k = vid & 3u;
    a0 = VF_STREAM[t];
    p0 = uint4(0u, 0u, 0u, 0u);
    p1 = p0;
    p2 = p0;
    f0 = p0;
    f1 = p0;
    f2 = p0;
    f3 = p0;
    f4 = p0;
    f5 = p0;
    m = 0u;
    if ((a0.x & 1u) != 0u) {
        return false;
    }
    uint v = t * 3u + k;
    p0 = VF_REC[v];
    p1 = VF_REC[vf_n.x + v];
    p2 = VF_REC[vf_n.x * 2u + v];
    m = vf_or4(a0) | vf_or4(p0) | vf_or4(p1) | vf_or4(p2);
    if (k == 0u) {
        uint f = vf_n.y + t * 6u;
        f0 = VF_REC[f];
        f1 = VF_REC[f + 1u];
        f2 = VF_REC[f + 2u];
        f3 = VF_REC[f + 3u];
        f4 = VF_REC[f + 4u];
        f5 = VF_REC[f + 5u];
        m = m | vf_or4(f0) | vf_or4(f1) | vf_or4(f2) | vf_or4(f3) | vf_or4(f4) | vf_or4(f5);
    }
    return true;
}
#endif

#ifdef ICO_VFETCH_ATTR
VfOut vf_attr_vs(VfAttrIn i)
{
    uint4 p0 = asuint(i.p0);
    uint4 p1 = asuint(i.p1);
    uint4 p2 = asuint(i.p2);
    return vf_out(p0, p1, p2, vf_or4(p0) | vf_or4(p1) | vf_or4(p2));
}
#endif

#if defined(ICO_VFETCH_GATHER) || defined(ICO_VFETCH_BTEX)
VfOut ICO_VFETCH_ENTRY(uint vid : SV_VertexID)
{
    uint4 a0, p0, p1, p2, f0, f1, f2, f3, f4, f5;
    uint m;
    if (!vf_gather(vid, a0, p0, p1, p2, m, f0, f1, f2, f3, f4, f5)) {
        return vf_none();
    }
    return vf_out(p0, p1, p2, m);
}
#endif

#ifdef ICO_VFETCH_DEAD
VfOut vf_dead_vs(VfAttrIn i, uint vid : SV_VertexID)
{
    uint4 p0 = asuint(i.p0);
    uint4 p1 = asuint(i.p1);
    uint4 p2 = asuint(i.p2);
    uint m = vf_or4(p0) | vf_or4(p1) | vf_or4(p2);
    if (vf_n.z != 0u) {
        // never at run time (VfCB.z is 0): the reads are compiled, not made
        uint4 a0, q0, q1, q2, f0, f1, f2, f3, f4, f5;
        uint mg;
        if (vf_gather(vid, a0, q0, q1, q2, mg, f0, f1, f2, f3, f4, f5)) {
            m = m | mg;
        } else {
            m = 0xFFFFFFFFu;
        }
    }
    return vf_out(p0, p1, p2, m);
}
#endif

#ifdef ICO_VFETCH_INST
// every word of the triangle a per-instance attribute: i0 the verdict word, i1 .. i9 corner 0's,
// 1's and 2's planes, i10 .. i15 the flat words
struct VfInstIn {
    VK_LOC(0) float4 i0 : TEXCOORD0;
    VK_LOC(1) float4 i1 : TEXCOORD1;
    VK_LOC(2) float4 i2 : TEXCOORD2;
    VK_LOC(3) float4 i3 : TEXCOORD3;
    VK_LOC(4) float4 i4 : TEXCOORD4;
    VK_LOC(5) float4 i5 : TEXCOORD5;
    VK_LOC(6) float4 i6 : TEXCOORD6;
    VK_LOC(7) float4 i7 : TEXCOORD7;
    VK_LOC(8) float4 i8 : TEXCOORD8;
    VK_LOC(9) float4 i9 : TEXCOORD9;
    VK_LOC(10) float4 i10 : TEXCOORD10;
    VK_LOC(11) float4 i11 : TEXCOORD11;
    VK_LOC(12) float4 i12 : TEXCOORD12;
    VK_LOC(13) float4 i13 : TEXCOORD13;
    VK_LOC(14) float4 i14 : TEXCOORD14;
    VK_LOC(15) float4 i15 : TEXCOORD15;
};

// corner k's of three (value by value)
uint4 vf_pick(float4 a, float4 b, float4 c, uint k)
{
    uint4 r;
    r.x = k == 0u ? asuint(a.x) : (k == 1u ? asuint(b.x) : asuint(c.x));
    r.y = k == 0u ? asuint(a.y) : (k == 1u ? asuint(b.y) : asuint(c.y));
    r.z = k == 0u ? asuint(a.z) : (k == 1u ? asuint(b.z) : asuint(c.z));
    r.w = k == 0u ? asuint(a.w) : (k == 1u ? asuint(b.w) : asuint(c.w));
    return r;
}

VfOut vf_inst_vs(VfInstIn i, uint vid : SV_VertexID)
{
    uint k = vid;
    uint4 a0 = asuint(i.i0);
    if ((a0.x & 1u) != 0u) {
        return vf_none();
    }
    uint4 p0 = vf_pick(i.i1, i.i4, i.i7, k);
    uint4 p1 = vf_pick(i.i2, i.i5, i.i8, k);
    uint4 p2 = vf_pick(i.i3, i.i6, i.i9, k);
    uint m = vf_or4(a0) | vf_or4(p0) | vf_or4(p1) | vf_or4(p2);
    if (k == 0u) {
        m = m | vf_or4(asuint(i.i10)) | vf_or4(asuint(i.i11)) | vf_or4(asuint(i.i12)) |
            vf_or4(asuint(i.i13)) | vf_or4(asuint(i.i14)) | vf_or4(asuint(i.i15));
    }
    return vf_out(p0, p1, p2, m);
}
#endif

#ifdef ICO_VFETCH_WIDE
VfWideOut vf_wide_vs(uint vid : SV_VertexID)
{
    VfWideOut o;
    uint4 a0, p0, p1, p2, f0, f1, f2, f3, f4, f5;
    uint m;
    VfOut b = vf_none();
    if (vf_gather(vid, a0, p0, p1, p2, m, f0, f1, f2, f3, f4, f5)) {
        b = vf_out(p0, p1, p2, m);
    }
    o.pos = b.pos;
    o.col = b.col;
    o.stq.x = asfloat(p1.z);
    o.stq.y = asfloat(p1.w);
    o.stq.z = asfloat(p2.x);
    o.plane.x = asfloat(p2.z);
    o.plane.y = asfloat(p2.w);
    // corners 1 and 2 leave the flat ones 0 (vu_main_vs's ICO_VU_FLAT0)
    o.a0 = asfloat(f0);
    o.a1 = asfloat(f1);
    o.x0 = asfloat(f2);
    o.x1 = asfloat(f3);
    o.y0 = asfloat(f4);
    o.y1 = asfloat(f5);
    o.r = asfloat(a0);
    return o;
}
#endif

#ifdef ICO_VFETCH_PS
float4 vf_ps(VfOut i) : SV_Target0
{
    return i.col;
}
#endif

#ifdef ICO_VFETCH_WIDE_PS
float vf_sum4(float4 v)
{
    return abs(v.x) + abs(v.y) + abs(v.z) + abs(v.w);
}

float4 vf_wide_ps(VfWideOut i) : SV_Target0
{
    float s = abs(i.stq.x) + abs(i.stq.y) + abs(i.stq.z) + abs(i.plane.x) + abs(i.plane.y) +
              vf_sum4(i.a0) + vf_sum4(i.a1) + vf_sum4(i.x0) + vf_sum4(i.x1) + vf_sum4(i.y0) +
              vf_sum4(i.y1) + vf_sum4(i.r);
    float g = s > 1e30 ? 2.0 : 1.0;
    return i.col * g;
}
#endif
