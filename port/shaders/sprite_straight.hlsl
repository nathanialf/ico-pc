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
//   SS_IN 4  SS_IN 1 with the fades fold (DF_FOLD, one to four steps: the
//            reduction above 1x of a picture whose full-picture fade sprites
//            were folded in, rd_fades_fold.c): sprite_fold's loop written
//            out, each step taken by a select where gs_fold_applies says;
//            the bars' row split (the filter's two rows on either side of a
//            bar's edge) kept as sprite_fold has it, its one branch on the
//            row (the rows at a bar's edge alone take it)
//   SS_OUT 0 dual-source: c1 As / 128 (no blend, or LERP As); _nodual: c0
//            alone (one pass, or the two-pass blend's alpha pass)
//   SS_OUT 1 dual-source: c1 FIX / 128 (LERP FIX); _nodual: the colour pass,
//            c0.a FIX / 128
//   SS_OUT 2 _nodual only: the colour pass of LERP As, c0.a As / 128 (its
//            dual-source build would be SS_OUT 0's)
// None of PABE, FBA, the premultiplied forms or Cd * FIX: the CPU admits
// none of them (gs_dual_out's arms for them left out).
//   SS_FLOAT 1 (SS_IN 2, SS_OUT 0, dual-source alone: sprite_float_date_gt_ps,
//            port/render/rd_float_shadow.c): the same statements in 32-bit float
//            alone on per-pixel data (reduce_float.hlsli rf_bytes and
//            rf_modulate: MODULATE is min(floor(t c / 128), 255) with t c
//            below 2^16, exact; the alpha test's compare on integers held
//            as floats), no uint arithmetic on the texel; the alpha test on
//            the sampled texel before the snapshot's read
#if !defined(SS_IN) || !defined(SS_OUT) || SS_IN < 1 || SS_IN > 4 || SS_OUT < 0 || SS_OUT > 2
#error "sprite_straight.hlsl: SS_IN 1..4 and SS_OUT 0..2"
#endif
#include "sprite.hlsl"
#ifdef SS_FLOAT
#if SS_IN != 2 || SS_OUT != 0 || defined(ICO_NO_DUAL)
#error "sprite_straight.hlsl: SS_FLOAT with SS_IN 2, SS_OUT 0 and dual-source blending alone"
#endif
#include "reduce_float.hlsli"
#endif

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

#if SS_IN == 4
// a select of two values, both evaluated (HLSL 2021's ?: short-circuits and
// becomes a branch; 2018's, the D3D11 build's and FXC's, is a select)
#if defined(__HLSL_VERSION) && __HLSL_VERSION >= 2021
#define SS_SEL(C, A, B) select(C, A, B)
#else
#define SS_SEL(C, A, B) ((C) ? (A) : (B))
#endif
// gs_fold_applies(k, meta, bars, y) in bits, no short-circuit operator (HLSL
// 2021's && and || branch): k below the count, and the step not bars-only or
// the row on a bar
bool ss_fold_applies(uint k, uint meta, uint bars, int y)
{
    const uint band = (meta >> (4u + k)) & 1u;
    const uint bar = uint(y < int(bars & 0xFFFFu)) | uint(y >= int(bars >> 16));
    const uint inCount = uint(k < (meta & 7u));
    return (inCount & ((1u - band) | bar)) != 0u;
}

// sprite_fold's step K (source word S) on texel T of row Y, where it applies
#define SS_FADE_STEP(T, Y, K, S)                                                                   \
    {                                                                                              \
        const uint4 f = uint4(gs_fold_ch(S, 0u, T.r, fr), gs_fold_ch(S, 1u, T.g, fr),              \
                              gs_fold_ch(S, 2u, T.b, fr), (alphas >> (8u * K)) & 255u);            \
        T = SS_SEL(ss_fold_applies(K, meta, bars, Y), f, T);                                       \
    }

// sprite_fold for the at most four steps the CPU admits (aux1.x & 7 in 1..4),
// its statements in its order: the rows of the bilinear's two taps, the
// split where they lie on either side of a bar's edge and a bars-only step
// exists (each row sampled alone at its centre), the steps on each, the two
// rows weighed as the filter weighs them
uint4 ss_fold(float2 uv, uint4 t)
{
    const uint meta = g_aux1.x, alphas = g_aux1.y, bars = g_aux1.z;
    uint w, h;
    g_texture.GetDimensions(w, h);
    const float y = uv.y * float(h) - 0.5;
    const float y0 = floor(y);
    const int hi = max(int(h), 1) - 1;
    const int r0 = clamp(int(y0), 0, hi), r1 = clamp(int(y0) + 1, 0, hi);
    // (in bits: no short-circuit operator, HLSL 2021's && and || branch)
    const uint b0 = uint(r0 < int(bars & 0xFFFFu)) | uint(r0 >= int(bars >> 16));
    const uint b1 = uint(r1 < int(bars & 0xFFFFu)) | uint(r1 >= int(bars >> 16));
    const uint split = uint((meta & 0xF0u) != 0u) & (b0 ^ b1);
    const int fr = SS_SEL((meta & 8u) != 0u, 64, 0);
    // the split's two rows (each sampled alone at its centre) in u0 and u1,
    // else the sampled texel in both, row r0's steps on the second too (its
    // value then unused): one small branch on the row, the steps once each
    uint4 u0 = t, u1 = t;
    int rb = r0;
    [branch] if (split != 0u)
    {
        const float ih = 1.0 / float(hi + 1);
        const float4 s0 = g_texture.SampleLevel(g_sampler, float2(uv.x, (y0 + 0.5) * ih), 0.0);
        const float4 s1 = g_texture.SampleLevel(g_sampler, float2(uv.x, (y0 + 1.5) * ih), 0.0);
        // TEXA's expansion of an RGBA32 texel leaves it (the CPU's gate)
        u0 = uint4(floor(s0 * 255.0 + 0.5));
        u1 = uint4(floor(s1 * 255.0 + 0.5));
        rb = r1;
    }
    SS_FADE_STEP(u0, r0, 0u, g_aux0.x)
    SS_FADE_STEP(u0, r0, 1u, g_aux0.y)
    SS_FADE_STEP(u0, r0, 2u, g_aux0.z)
    SS_FADE_STEP(u0, r0, 3u, g_aux0.w)
    SS_FADE_STEP(u1, rb, 0u, g_aux0.x)
    SS_FADE_STEP(u1, rb, 1u, g_aux0.y)
    SS_FADE_STEP(u1, rb, 2u, g_aux0.z)
    SS_FADE_STEP(u1, rb, 3u, g_aux0.w)
    const uint4 m = uint4(floor(lerp(float4(u0), float4(u1), y - y0) + 0.5));
    return SS_SEL(split != 0u, m, u0);
}
#endif

// SS_EARLY (snap_tile_comp_ps, port/render/rd_snap_tile.c): the same
// statements with the depth and stencil tests before the entry runs (the
// shadow composite over the live tiles' stencil bit on DATE's snapshot path;
// it writes no depth and no stencil, so early or late decide alike)
#ifdef SS_EARLY
[earlydepthstencil]
#endif
#ifdef SS_FLOAT
// SS_IN 2's statements in float, the empty-texel test first: the sampled
// texel's alpha through MODULATE and GREATER (As at or below the reference
// fails, so a level texel of alpha 0 is discarded here, the shadows' empty
// texels, 81 to 97 % of the composites' fragments on the phone's frames),
// then the snapshot read and DATE DATM 0 (its MSB set fails) for the
// fragments left, then the colour.  The two discards are one OR in
// sprite_straight_ps: taken one after the other they keep the same
// fragments, and a discarded fragment no longer reads the snapshot.
DualOut sprite_straight_ps(SpriteVSOut i)
{
    const float4 t = rf_bytes(g_texture.Sample(g_sampler, i.uv));
    const float4 c = floor(i.col + 0.5);
    const float as = min(floor(t.a * c.a * (1.0 / 128.0)), 255.0);
    [branch] if (as <= float(g_mode.w)) {
        discard;
    }
    [branch] if (g_dateSnap.Load(int3(int2(i.pos.xy), 0)) >= 0.5) {
        discard;
    }
    DualOut o;
    o.c0 = float4(rf_modulate(t, c).rgb, as) * (1.0 / 255.0);
    o.c1 = float4(as, as, as, as) * (1.0 / 128.0);
    return o;
}
#else
DualOut sprite_straight_ps(SpriteVSOut i)
{
#if SS_IN == 2
    // sprite_comp_date_ps's first statement: the snapshot at the pixel
    const float snap = g_dateSnap.Load(int3(int2(i.pos.xy), 0));
#endif
    uint4 col = uint4(floor(i.col + 0.5));
#if SS_IN != 3
    const uint4 t0 = uint4(floor(g_texture.Sample(g_sampler, i.uv) * 255.0 + 0.5));
#if SS_IN == 4
    // sprite_reduce_ps's fades fold on the sampled texel (sprite_fold)
    const uint4 t = ss_fold(i.uv, t0);
#else
    const uint4 t = t0;
#endif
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
#endif
