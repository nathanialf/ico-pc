// fog_straight.hlsl: the fog's straight-line entry (port/render/rd_fog_straight.c;
// docs/port/RENDER_PERF_2.md, "The fog by one entry for its one case"):
// fog_lut_ps (fog_lut.hlsl) for the one case the game's fog draws above 1x
// on a float depth with dual-source blending, every per-draw choice taken
// by the CPU's gate instead of a branch, no alpha test, one discard left.
//
//   fog_straight_ps  (FOG_STRAIGHT=1) what the CPU admits
//       (rd_fog_straight.c rd__fog_straight_why): fog_lut_ps's own key
//       (the dual-source build, no destination read, one sample); the Z
//       test GEQUAL (ZFog.c's TEST 0x50000); PSMZ32 on a float depth (the
//       GS Z scale under 1.5e-10, no 24-bit steps), no sabotage of the
//       reads; above 1x (the table read between its entries, dithered);
//       MODULATE with TCC (ZFog.c's TEX0), no alpha test, no PABE, no DATE,
//       the factor As (ALPHA 0x44: no FIX, no premultiplied form).  FBA and
//       Full pixel's crop (g_scale.z) are read as selects.
//
// The statements are fog_lut_ps's, in its order, each choice the gate
// fixes left out and each one it does not made a select: the texel the
// sprite's UV addresses (the crop's width from the depth's own size), the
// depth by one Load, fog_gs_z's top band and fog_lut_ps's Z test GEQUAL as
// selects (the test's discard is the one branch: a stored depth nearer
// than the sprite's is not fogged, ZFog.c's GEQUAL), the table's two
// entries by their loads at the index from the depth (the fog itself),
// gs_fog_channel over the Bayer cell, gs_dual_out's blended form.  A
// start-up self-test compares it with fog_lut_ps on a frame of its own,
// byte for byte (rd__fog_straight_selftest).
//
// fog_straight_ps_nodual (ICO_NO_DUAL): the same for a device without
// dual-source blending, whose fog is fog_lut_ps_nodual's pair (a colour
// pass and an alpha pass) or the one-pass blend's carry (its colour pass
// with the alpha by the blend constant: one pass, rd_onepass_screen.c).  The
// statements are gs_dual_out's ICO_NO_DUAL blended form: c0 = (RGB, the
// stored alpha) / 255, its alpha the factor As / 128 in the colour pass and
// the carry (DF_NODUAL_FACTOR, a DrawCB word read as a select: no branch);
// the alpha pass's RGB is masked off by its key.
//
// fog_straight_zt_ps (FOG_ZTEST=1, and its _nodual build): the same
// statements without the Z test's discard, for the fog drawn in SCENE's open
// pass with SCENE's depth bound read-only (port/render/rd_fog_ztest.c): the
// pipeline tests GEQUAL at the sprite's depth instead, gs_z_to_depth of its
// Z from the sprite vertex shader against the stored depth, the shader's own
// compare (ds >= d) done by the depth test before the pixel is shaded; the
// bound z = min(z, zs) kept.  With no discard and no depth written the depth
// test may run before the shader (early Z).  A start-up self-test holds it
// to fog_straight_ps byte for byte (rd__fog_zt_selftest).
#ifndef FOG_STRAIGHT
#error "fog_straight.hlsl: FOG_STRAIGHT=1"
#endif
#if defined(FOG_LOCAL) || defined(FOG_MS) || defined(FOG_BUFFER) || defined(FOG_CRACK) ||        \
    defined(ICO_DST_READ)
#error "fog_straight.hlsl: the plain build and its two-pass build alone"
#endif
#include "fog_lut.hlsl"

// a select of two values, both evaluated (HLSL 2021's ?: short-circuits and
// becomes a branch; 2018's, the D3D11 build's and FXC's, is a select)
#if defined(__HLSL_VERSION) && __HLSL_VERSION >= 2021
#define FS_SEL(C, A, B) select(C, A, B)
#else
#define FS_SEL(C, A, B) ((C) ? (A) : (B))
#endif

DualOut fog_straight_ps(FogPSIn i)
{
    // the texel the sprite's UV addresses, nearest, in the depth's texels
    const float2 sc = float2(FS_SEL(g_scale.x > 0.0, g_scale.x, 1.0),
                             FS_SEL(g_scale.y > 0.0, g_scale.y, 1.0));
    float2 fsize = g_tex.xy * sc;
    uint dw, dh;
    g_fogDepth.GetDimensions(dw, dh);
    fsize.x = FS_SEL(g_scale.z != 0.0, float(dw), fsize.x); // Full pixel's crop
    const int2 size = int2(round(fsize));
    const int2 tc = clamp(int2(floor(i.uv * fsize)), int2(0, 0), size - 1);
    const float d = g_fogDepth.Load(int3(tc, 0));
    // fog_gs_z on a float depth (the gate): the top band back to its steps,
    // else d / scale clamped (the band's difference taken at 0 or above:
    // the same value inside the band, no conversion of a negative outside)
    const float band = 1.0 - 1.0 / 256.0;
    const uint zTop = 0xFFFF0000u + (uint)(max(d - band, 0.0) * 16777216.0);
    const uint zLin = (uint)clamp(d / g_param.x, 0.0, 4294967040.0);
    uint z = FS_SEL(d >= band, zTop, zLin);
#ifndef FOG_ZTEST
    // GS GEQUAL: gs_z_to_depth of the sprite's Z (PSMZ32 on a float depth)
    const uint zs = g_col.x;
    const float dsTop = band + (float)(zs - 0xFFFF0000u) * (1.0 / 16777216.0);
    const float ds = FS_SEL(zs >= 0xFFFF0000u, dsTop, (float)zs * g_param.x);
    [branch] if (!(ds >= d)) {
        discard;
    }
#else
    // the depth test GEQUAL at the sprite's depth did the compare (the header)
    const uint zs = g_col.x;
#endif
    z = min(z, zs);
    // PSMT8H after the PSMT4 byte copy: bits 16..23 of the GS Z; above 1x
    // between the entries, dithered (fog_lut.hlsl's header)
    const uint idx = (z >> 16) & 0xFFu;
    const uint4 t = uint4(floor(g_fogLut.Load(int3(int(idx), 0, 0)) * 255.0 + 0.5));
    const uint4 col = uint4(floor(i.col + 0.5));
    const uint4 hi = uint4(floor(g_fogLut.Load(int3(int(min(idx + 1u, 255u)), 0, 0)) * 255.0 + 0.5));
    const uint f = (z >> 8) & 0xFFu;
    const int2 p =
        int2(floor(i.pos.xy)) - int2(g_uvRect.xy) + int2(floor(g_jitter.xy * 16.0 + 0.5));
    const uint b = gs_bayer8(uint(p.x), uint(p.y));
    uint4 o;
    o.r = gs_fog_channel(t.r, hi.r, f, col.r, b);
    o.g = gs_fog_channel(t.g, hi.g, f, col.g, b);
    o.b = gs_fog_channel(t.b, hi.b, f, col.b, b);
    o.a = gs_fog_channel(t.a, hi.a, f, col.a, b); // TCC
    // gs_dual_out's blended form: the factor As, FBA's bit on the stored alpha
    DualOut r;
    const uint a = o.a | ((g_mode.x & DF_FBA) << 4); // DF_FBA is 8: 0x80
    r.c0 = float4(float3(o.rgb), float(a)) * (1.0 / 255.0);
#ifdef ICO_NO_DUAL
    // the colour pass and the carry: the factor in c0.a (gs_dual_out's
    // float(f) * (1.0 / 128.0)); the alpha pass: the stored alpha
    r.c0.a = FS_SEL((g_mode.x & DF_NODUAL_FACTOR) != 0u, float(o.a) * (1.0 / 128.0), r.c0.a);
#else
    r.c1 = float4(o.a, o.a, o.a, o.a) * (1.0 / 128.0);
#endif
    return r;
}
