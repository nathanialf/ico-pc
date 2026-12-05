// sprite_float.hlsl: the shadow composite's straight-line entry
// (sprite_straight.hlsl SS_IN 2, SS_OUT 0: sprite_straight_date_gt_ps, DATE
// DATM 0 by the snapshot, GREATER KEEP, MODULATE with TCC, the factor As)
// with its per-pixel arithmetic in 32-bit float alone and its tests
// reordered (port/render/rd_float_shadow.c; docs/port/RENDER_PERF_3.md "The
// shadow composites and the fog in float").  Dual-source only.
//
// Exact on 8-bit values: the texel's and the colour's bytes are integers in
// float (reduce_float.hlsli rf_bytes, floor(c + 0.5)); MODULATE is
// min(floor(t c / 128), 255) with t c below 2^16 (rf_modulate); the alpha
// test compares integers held as floats; c0 and c1 are the same values
// sprite_straight.hlsl's ss_out writes.
#ifdef ICO_NO_DUAL
#error "sprite_float.hlsl: dual-source blending alone"
#endif
#include "sprite.hlsl"
#include "reduce_float.hlsli"

// SS_IN 2's statements in float, the empty-texel test first: the sampled
// texel's alpha through MODULATE and GREATER (As at or below the reference
// fails, so a level texel of alpha 0 is discarded here, the shadows' empty
// texels),
// then the snapshot read and DATE DATM 0 (its MSB set fails) for the
// fragments left, then the colour.  The two discards are one OR in
// sprite_straight.hlsl's SS_IN 2: taken one after the other they keep the same
// fragments, and a fragment discarded on its alpha does not read the snapshot.
DualOut sprite_float_ps(SpriteVSOut i)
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
