// sprite_straight.hlsl: the straight-line entries of the screen sprites the
// lean sprite entries draw over the whole picture (port/render/rd_sprite_straight.c;
// docs/port/RENDER_PERF_2.md, "Straight-line entries"): one basic block, no
// loop, no branch on a DrawCB word, each for one per-draw case the CPU
// selects by the pipeline key (rd_sprite_straight.c rd__sstr_case, the
// DrawCB's words against the case's constants).  Each entry computes,
// statement for statement, what the lean entry it replaces computes for that
// case (sprite.hlsl sprite_reduce_ps, sprite_comp_ps and its DATE form,
// sprite_flat_ps; their run-time flags here constants), so the bytes are
// the same; a start-up self-test holds the device to it.
//
// Built with SS_IN, the input form, and SS_OUT, the output form, and once
// more with ICO_NO_DUAL=1 as the _nodual twin (port/shaders/CMakeLists.txt):
//   SS_IN 1  the texel: the vertex colour rounded, the sampler's texel
//            (neither DF_NEAREST nor the GS's levels), an RGBA32 texel (TEXA
//            leaves it), MODULATE with TCC, no alpha test: the reduction
//            above 1x, the shadow levels, the softening's composites
//   SS_IN 2  SS_IN 1 under DATE by the snapshot (DATM 0: the texel's
//            snapshot MSB clear passes) and ATST GREATER with AFAIL KEEP (the
//            reference g_mode.w read as data): the shadow composites without
//            the local read.  The two discards as one (no fragment is kept
//            by one and dropped by the other: either drops it)
//   SS_IN 3  untextured: the vertex colour rounded, no alpha test: the fog's
//            offset, the pause dim
//   SS_OUT 0 dual-source: c1 As / 128 (no blend, or LERP As); _nodual: c0
//            alone (one pass, or the two-pass blend's alpha pass)
//   SS_OUT 1 dual-source: c1 FIX / 128 (LERP FIX); _nodual: the colour pass,
//            c0.a FIX / 128
//   SS_OUT 2 _nodual only: the colour pass of LERP As, c0.a As / 128 (its
//            dual-source build would be SS_OUT 0's)
// None of PABE, FBA, the premultiplied forms or Cd * FIX: the CPU admits
// none of them (gs_dual_out's arms for them left out).
#if !defined(SS_IN) || !defined(SS_OUT) || SS_IN < 1 || SS_IN > 3 || SS_OUT < 0 || SS_OUT > 2
#error "sprite_straight.hlsl: SS_IN 1..3 and SS_OUT 0..2"
#endif
#include "sprite.hlsl"

// gs_dual_out's statements for a DrawCB without PABE, FBA, DF_PREMUL and
// DF_C1_DST, the factor (DF_FIX_FACTOR) and the pass (DF_NODUAL_FACTOR,
// DF_NODUAL_ALPHA_PASS) the case's constants
DualOut ss_out(uint4 col)
{
    DualOut o;
    o.c0 = float4(float3(col.rgb), float(col.a)) * (1.0 / 255.0);
#ifdef ICO_NO_DUAL
#if SS_OUT == 1
    o.c0.a = float(g_blend.y) * (1.0 / 128.0);
#elif SS_OUT == 2
    o.c0.a = float(col.a) * (1.0 / 128.0);
#endif
#else
#if SS_OUT == 1
    const uint f = g_blend.y;
#else
    const uint f = col.a;
#endif
    o.c1 = float4(f, f, f, f) * (1.0 / 128.0);
#endif
    return o;
}

// SS_EARLY (snap_tile_comp_ps, port/render/rd_snap_tile.c): the same
// statements with the depth and stencil tests before the entry runs (the
// shadow composite over the live tiles' stencil bit on DATE's snapshot path;
// it writes no depth and no stencil, so early or late decide alike)
#ifdef SS_EARLY
[earlydepthstencil]
#endif
DualOut sprite_straight_ps(SpriteVSOut i)
{
#if SS_IN == 2
    // sprite_comp_date_ps's first statement: the snapshot at the pixel
    const float snap = g_dateSnap.Load(int3(int2(i.pos.xy), 0));
#endif
    uint4 col = uint4(floor(i.col + 0.5));
#if SS_IN != 3
    const uint4 t = uint4(floor(g_texture.Sample(g_sampler, i.uv) * 255.0 + 0.5));
    // gs_texture_function's MODULATE with TCC
    col = uint4(gs_tfx_modulate4(t, col).rgb, gs_tfx_mod(t.a, col.a));
#endif
#if SS_IN == 2
    // DATE with DATM 0 (the snapshot's MSB set fails), then GREATER (As at
    // or below the reference fails): one test of the two, as integers
    if ((uint(snap >= 0.5) | uint(col.a <= g_mode.w)) != 0u) {
        discard;
    }
#endif
    return ss_out(col);
}
