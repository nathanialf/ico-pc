// reduce_float.hlsli: g, the reduction's texel function (blit.hlsl
// blit_scene_g: the fades fold's steps, then the texture function with the
// tint), in 32-bit float alone on per-pixel data: no uint or int arithmetic
// on the texel, no loop, no branch (docs/port/RENDER_PERF_2.md "The
// reduction's texel function in float").
//
// Exact on 8-bit values: a step is cd + ((cs - cd) k + r) >> 7 (gs_math.hlsli
// gs_fold_ch), written cd + floor((A - cd k) / 128) with A = cs k + r; every
// product is below 2^24 (cs, cd at most 255, k at most 0x80: the CPU's gate,
// port/render/rd_fades_fold.c), the shift by 7 of a signed value is the floor
// of its quotient by 128 (a power of two: the product by 1/128 is exact), so
// the float result is the integer one.  k at most 0x80 keeps every step's
// result in 0..255 (no wrap of the uint form to match).  MODULATE is
// min((t c) >> 7, 255) = min(floor(t c / 128), 255), t c below 2^16.
//
// A step applies where gs_fold_applies says: k below the count, and the step
// not bars-only or the row on a bar.  Here a factor 0 or 1 from step() on
// data (the count, the bars' rows, the texel's row y), the step's change
// multiplied by it (0 or the change itself: exact).  The constants' words are
// unpacked from the DrawCB's uint words: work on uniforms alone.
#ifndef ICO_REDUCE_FLOAT_HLSLI
#define ICO_REDUCE_FLOAT_HLSLI

// channel ch of a step's word S (R | G << 8 | B << 16 | k << 24), as a float
float rf_ch(uint s, uint ch)
{
    return float((s >> (8u * ch)) & 255u);
}

// step K (word S) on t at the row's bar factor BAR: its change times its
// factor ap (0 or 1), its alpha where it applies
#define RF_STEP(K, S)                                                                              \
    {                                                                                              \
        const float kk = float((S) >> 24);                                                         \
        const float3 a = float3(rf_ch(S, 0u), rf_ch(S, 1u), rf_ch(S, 2u)) * kk + rr;               \
        const float band = float((meta >> (4u + (K))) & 1u);                                       \
        const float ap = step(float(K) + 0.5, n) * max(1.0 - band, bar);                           \
        t.rgb += floor((a - t.rgb * kk) * (ap * (1.0 / 128.0)));                                   \
        t.a += ap * (float((alphas >> (8u * (K))) & 255u) - t.a);                                  \
    }

// the fades fold's at most four steps on texel t (0..255) of texture row y:
// steps the four words (g_aux0), meta the count (bits 0..2), the rounding
// (bit 3: 64) and the bars-only steps (bit 4 + k), alphas the steps' alphas,
// bars the bars' rows (below bars & 0xFFFF, from bars >> 16 on)
float4 rf_fold(float4 t, float y, uint4 steps, uint meta, uint alphas, uint bars)
{
    const float rr = float((meta >> 3) & 1u) * 64.0;
    const float n = float(meta & 7u);
    const float lo = float(bars & 0xFFFFu), hi = float(bars >> 16);
    // the row on a bar: y < lo (lo >= y + 1) or y >= hi
    const float bar = max(step(y + 1.0, lo), step(hi, y));
    RF_STEP(0u, steps.x)
    RF_STEP(1u, steps.y)
    RF_STEP(2u, steps.z)
    RF_STEP(3u, steps.w)
    return t;
}

// the texture function with the tint c (0..255): MODULATE with TCC
float4 rf_modulate(float4 t, float4 c)
{
    return min(floor(t * c * (1.0 / 128.0)), 255.0);
}

// a texel's bytes from a UNORM sample, in float
float4 rf_bytes(float4 s)
{
    return floor(s * 255.0 + 0.5);
}

#endif
