// blit.hlsl: fullscreen copy with an optional tint, for the reduction, keep
// and fade passes. The destination rectangle is the viewport and scissor;
// the source rectangle is DrawCB.g_uvRect in texels of t1. No vertex buffer:
// draw 3 vertices.
//   blit_ps      single colour output; colour = texture function(texel, tint)
//   blit_depth_ps blit_ps plus SV_Depth from the scene's depth (the present's
//                effects depth)
//   blit_tone_ps, blit_depth_tone_ps the two with the colour adjustment
//                (tone.hlsli; DrawCB.g_param: rd__tone_params), for the
//                present's box blit when a Picture tone row is not 50
//   blit_scene_ps the present's box blit reading SCENE where the reduction
//                was not drawn, and DISPLAY drawn from SCENE on demand
//                (port/render/rd_present_scene.c)
//   soft_fold_ps the reduction's DISPLAY with the screen softening's
//                composite applied to each SCENE texel it reads
//                (port/render/rd_soft_fold.c)
//   aa_reduce_ps the supersampled DISPLAY box-averaged to the present box
//   flick_tiles_ps a release candidate's flicker watch: the presented
//                picture (DISPLAY, or SCENE through the reduction's steps)
//                through a fixed grid of bilinear taps, one texel a tile
//   msaa_resolve_ps, depth_resolve_ps, depth_upsample_ps the MSAA epoch
//   crack_fill_ps, crack_count_ps the crack filler above 1x (rd_crack_fill.c)
//   crack_fill1_ps crack_fill_ps for a reach of at most 1 (CRACK_REACH_1)
// Texture function flags are DrawCB.g_mode.x: with DF_TEXTURED clear the
// pass writes the tint colour alone (fade, letterbox).
#include "common.hlsli"
#include "tone.hlsli"

struct BlitVSOut {
    float4 pos : SV_Position;
    VK_LOC(0) float2 uv : TEXCOORD0;
};

BlitVSOut blit_vs(uint id : SV_VertexID)
{
    BlitVSOut o;
    float2 t;
    fullscreen_triangle(id, o.pos, t);
    // The present into a pre-rotated swapchain (port/render/rd_prerotate.c):
    // g_aux1.w quarter turns clockwise, 0 in every other blit.  t is the
    // image's own 0..1 position (U, V), V down; the source is read where
    // the unturned picture has that pixel: 1 (V, 1 - U), 2 (1 - U, 1 - V),
    // 3 (1 - V, U) (VkSurfaceTransformFlagBitsKHR: ROTATE_90 turns the
    // content 90 degrees clockwise).  An affine map of t, so the vertices'
    // values interpolate to it at every pixel
    const uint q = g_aux1.w;
    if (q == 1u) {
        t = float2(t.y, 1.0 - t.x);
    } else if (q == 2u) {
        t = float2(1.0, 1.0) - t;
    } else if (q == 3u) {
        t = float2(1.0 - t.y, t.x);
    }
    o.uv = (g_uvRect.xy + t * (g_uvRect.zw - g_uvRect.xy)) * g_tex.zw;
    return o;
}

Texture2D<float4> g_texture : ICO_REG(t1, 2);
SamplerState g_sampler : ICO_REG(s1, 2);

uint4 blit_color(float2 uv)
{
    uint4 col = g_col;
    if ((g_mode.x & DF_TEXTURED) != 0u) {
        uint4 t = uint4(floor(g_texture.Sample(g_sampler, uv) * 255.0 + 0.5));
        t = gs_texa_expand(t, g_mode.y & 0xFFu, g_mode.y >> 8);
        col = gs_texture_function(t, g_col, g_mode.x);
    }
    return col;
}

float4 blit_ps(BlitVSOut i) : SV_Target0
{
    return float4(blit_color(i.uv)) * (1.0 / 255.0);
}

// blit_tone_ps (rd_present.c blit): blit_ps's colour through the colour
// adjustment, g_param its four factors (brightness, contrast, saturation,
// gamma; tone.hlsli), clamped to 0..1. Alpha as blit_ps's
float4 blit_tone_ps(BlitVSOut i) : SV_Target0
{
    float4 c = float4(blit_color(i.uv)) * (1.0 / 255.0);
    c.rgb = saturate(tone_adjust(c.rgb, g_param));
    return c;
}

// blit_depth_ps (rd_present.c): blit_ps's colour, and
// SV_Depth from t2, the scene's depth (sampled in place), at the same normalised uv
// (the source rectangle covers the whole scene; a mirrored blit flips both)
// read nearest: the texel under uv. Drawn into the output's box with an
// output-size depth target cleared to 0.0, so an effects program hooked into
// the API (ReShade) finds the scene's depth at the picture's pixels and far in
// the bars. Depth grows with GS Z, near 1 and far 0 (gs_z_to_depth):
// RESHADE_DEPTH_INPUT_IS_REVERSED=1.
Texture2D<float> g_sceneDepth : ICO_REG(t2, 2);

struct BlitDepthOut {
    VK_LOC(0) float4 c : SV_Target0;
    float d : SV_Depth;
};

BlitDepthOut blit_depth_ps(BlitVSOut i)
{
    BlitDepthOut o;
    o.c = float4(blit_color(i.uv)) * (1.0 / 255.0);
    uint w, h;
    g_sceneDepth.GetDimensions(w, h);
    int2 p = int2(floor(saturate(i.uv) * float2(w, h)));
    p = min(p, int2(int(w) - 1, int(h) - 1));
    o.d = g_sceneDepth.Load(int3(p, 0));
    return o;
}

// blit_depth_tone_ps: blit_depth_ps with blit_tone_ps's colour (the depth
// read written out again rather than shared, so blit_depth_ps's module
// stays the one it was)
BlitDepthOut blit_depth_tone_ps(BlitVSOut i)
{
    BlitDepthOut o;
    o.c = float4(blit_color(i.uv)) * (1.0 / 255.0);
    o.c.rgb = saturate(tone_adjust(o.c.rgb, g_param));
    uint w, h;
    g_sceneDepth.GetDimensions(w, h);
    int2 p = int2(floor(saturate(i.uv) * float2(w, h)));
    p = min(p, int2(int(w) - 1, int(h) - 1));
    o.d = g_sceneDepth.Load(int3(p, 0));
    return o;
}

// g of a SCENE texel's bytes t (blit_scene_ps, flick_tiles_ps): the fades
// fold's steps (DF_FOLD: g_aux0 the steps, meta their count and rounding,
// alphas their alphas), then the texture function with the tint (g_col,
// g_mode.x), as a colour 0..1.
float4 blit_scene_g(uint4 t, uint meta, uint alphas)
{
    [branch] if ((g_mode.x & DF_FOLD) != 0u) {
        const int r = (meta & 8u) != 0u ? 64 : 0;
        [loop] for (uint k = 0u; k < (meta & 7u); k++) {
            // step k without a dynamic index into the constant block (FXC)
            const uint s = k == 0u ? g_aux0.x : (k == 1u ? g_aux0.y : (k == 2u ? g_aux0.z : g_aux0.w));
            t = uint4(gs_fold_ch(s, 0u, t.r, r), gs_fold_ch(s, 1u, t.g, r),
                      gs_fold_ch(s, 2u, t.b, r), (alphas >> (8u * k)) & 255u);
        }
    }
    return float4(gs_texture_function(t, g_col, g_mode.x)) * (1.0 / 255.0);
}

// blit_scene_ps (port/render/rd_present_scene.c; docs/port/RENDER_POST.md
// "The present from SCENE"): DISPLAY's colour where the reduction was not
// drawn, from SCENE (t1).  The reduction's sample of DISPLAY texel x, y is
// SCENE texel x + g_scale.x, y + g_scale.y (a whole offset), and its texel
// is g of that SCENE texel: the fades fold's steps (DF_FOLD: g_aux0 the
// steps, g_aux1.x their count and rounding, g_aux1.y their alphas, as
// sprite.hlsl sprite_fold takes them; no bar steps here, so every row takes
// every step), then the texture function with the tint (g_col, g_mode.x's
// TFX and TCC bits, as sprite_ps).  g_scale.z not 0: one texel a pixel by
// Load, DISPLAY itself drawn (the fragment's texel plus the offset, clamped
// to SCENE as the reduction's CLAMP holds it).  Else the present's box blit:
// uv (blit_vs, g_tex DISPLAY's size) is the place in DISPLAY the box blit
// would have sampled, clamped to DISPLAY's texel centres (its CLAMP
// sampler's edge), moved by the offset and sampled in SCENE with the box
// blit's filter; then g.  Within a level of the DISPLAY sample where the
// filter weighs the taps alike (g affine but for its rounding, the weights
// summing to one).  g_mode.w bit 0: the colour adjustment after it, as
// blit_tone_ps (g_param).
float4 blit_scene_ps(BlitVSOut i) : SV_Target0
{
    uint w, h;
    g_texture.GetDimensions(w, h);
    const float2 size = float2(max(w, 1u), max(h, 1u));
    uint4 t;
    [branch] if (g_scale.z != 0.0) {
        const int2 q = clamp(int2(i.pos.xy) + int2(g_scale.xy), int2(0, 0),
                             int2(size) - int2(1, 1));
        t = uint4(floor(g_texture.Load(int3(q, 0)) * 255.0 + 0.5));
    } else {
        const float2 p =
            clamp(i.uv * g_tex.xy, float2(0.5, 0.5), g_tex.xy - float2(0.5, 0.5)) + g_scale.xy;
        t = uint4(floor(g_texture.SampleLevel(g_sampler, p / size, 0.0) * 255.0 + 0.5));
    }
    float4 c = blit_scene_g(t, g_aux1.x, g_aux1.y);
    [branch] if ((g_mode.w & 1u) != 0u) {
        c.rgb = saturate(tone_adjust(c.rgb, g_param));
    }
    return c;
}

// soft_fold_ps (port/render/rd_soft_fold.c; docs/port/RENDER_PERF.md "The
// softening in the reduction"): the reduction's texel of DISPLAY with the
// screen softening's composite applied to the SCENE texel it reads, so the
// composite's own pass on SCENE is not drawn.  t1 SCENE, read by Load: the
// reduction's sample of DISPLAY texel x, y is the centre of SCENE texel
// q = (x, y) + g_scale.xy (a whole offset), clamped to SCENE as the
// reduction's CLAMP holds it.  t2 and t3 the composites' textures (AA1 and
// AA0, the PS2's sizes), drawn first and second, sampled with s1 (the
// composites' own sampler) where each composite's sprite puts SCENE texel
// q: normalised (q.x A + B, q.y C + D), the first's map in g_param, the
// second's in g_uvRect (A, B, C, D each).  g_blend.x: the first's FIX in
// bits 0..7, the second's in 8..15, the blend's rounding in 16..23 (64: the
// nearest level of the fixed-function blend; 0: the GS's floor), bits 24
// and 25 which of the two are drawn.  Each composite's texel goes through
// its texture function with its vertex colour (g_blend.y, g_blend.z: R | G
// << 8 | B << 16 | A << 24) and flags (g_mode.z, g_mode.w: DF_DECAL,
// DF_TCC_RGBA, DF_FBA), then its lerp onto the texel in the blender's
// arithmetic, ((Cs - Cd) FIX + r) >> 7 + Cd (gs_fold_ch), the alpha the
// source's (the GS does not blend it).  Then the reduction's g as
// blit_scene_ps's: the fades fold's steps (DF_FOLD: g_aux0, g_aux1.x the
// count, rounding and bar flags, .y their alphas, .z the bars' SCENE rows at
// the texel's row q.y), the texture function with the tint (g_col,
// g_mode.x).  The settle of a SCENE owed its softening draws this entry
// into SCENE from a copy of it: offset 0, no step, the tint 0x80 under
// MODULATE with TCC (the identity).  g_aux1.w stays 0 (blit_vs's turns).
Texture2D<float4> g_softFirst : ICO_REG(t2, 2);
Texture2D<float4> g_softSecond : ICO_REG(t3, 2);

// a composite's texel after its texture function, FBA's MSB added
uint4 soft_fold_texel(float4 tf, uint col, uint flags)
{
    const uint4 t = uint4(floor(tf * 255.0 + 0.5));
    const uint4 c = uint4(col & 255u, (col >> 8) & 255u, (col >> 16) & 255u, col >> 24);
    uint4 s = gs_texture_function(t, c, flags);
    if ((flags & DF_FBA) != 0u) {
        s.a |= 0x80u;
    }
    return s;
}

// the composite's lerp of source s onto the texel d at FIX k, rounding r
uint4 soft_fold_lerp(uint4 d, uint4 s, uint k, int r)
{
    const uint w = s.r | (s.g << 8) | (s.b << 16) | (k << 24);
    return uint4(gs_fold_ch(w, 0u, d.r, r), gs_fold_ch(w, 1u, d.g, r), gs_fold_ch(w, 2u, d.b, r),
                 s.a);
}

float4 soft_fold_ps(BlitVSOut i) : SV_Target0
{
    uint w, h;
    g_texture.GetDimensions(w, h);
    const int2 last = int2(int(max(w, 1u)), int(max(h, 1u))) - int2(1, 1);
    const int2 q = clamp(int2(i.pos.xy) + int2(g_scale.xy), int2(0, 0), last);
    uint4 t = uint4(floor(g_texture.Load(int3(q, 0)) * 255.0 + 0.5));
    const float2 qf = float2(q);
    const uint b = g_blend.x;
    const int r = int((b >> 16) & 255u);
    [branch] if ((b & 0x1000000u) != 0u) {
        const float2 uv = float2(qf.x * g_param.x + g_param.y, qf.y * g_param.z + g_param.w);
        const float4 tf = g_softFirst.SampleLevel(g_sampler, uv, 0.0);
        t = soft_fold_lerp(t, soft_fold_texel(tf, g_blend.y, g_mode.z), b & 255u, r);
    }
    [branch] if ((b & 0x2000000u) != 0u) {
        const float2 uv = float2(qf.x * g_uvRect.x + g_uvRect.y, qf.y * g_uvRect.z + g_uvRect.w);
        const float4 tf = g_softSecond.SampleLevel(g_sampler, uv, 0.0);
        t = soft_fold_lerp(t, soft_fold_texel(tf, g_blend.z, g_mode.w), (b >> 8) & 255u, r);
    }
    [branch] if ((g_mode.x & DF_FOLD) != 0u) {
        const uint meta = g_aux1.x, alphas = g_aux1.y, bars = g_aux1.z;
        const int fr = (meta & 8u) != 0u ? 64 : 0;
        [loop] for (uint k = 0u; k < (meta & 7u); k++) {
            // step k without a dynamic index into the constant block (FXC)
            const uint s = k == 0u ? g_aux0.x : (k == 1u ? g_aux0.y : (k == 2u ? g_aux0.z : g_aux0.w));
            if (gs_fold_applies(k, meta, bars, q.y)) {
                t = uint4(gs_fold_ch(s, 0u, t.r, fr), gs_fold_ch(s, 1u, t.g, fr),
                          gs_fold_ch(s, 2u, t.b, fr), (alphas >> (8u * k)) & 255u);
            }
        }
    }
    return float4(gs_texture_function(t, g_col, g_mode.x)) * (1.0 / 255.0);
}

// box_reduce_ps (rd_replay.c doShadowResolve): the exact box
// average of a scaled target down to its GS size, t1 read with Load. The
// output pixel p averages the source texels under [p * f, (p + 1) * f), f =
// DrawCB.g_param.xy the source texels per output pixel (not necessarily an
// integer: a texel counts by its overlap), g_param.zw the source size in
// texels. Drawn with blit_vs into an RGBA8 target of the GS size, the
// viewport the target. g_scale.z: a Full pixel source's left-out texels
// (rd_replay.c shadowReduce; the GS pixel p is then [p f - z, (p + 1) f -
// z), the texels outside the source not counted), else 0.
// BLIT_SPAN_MAX: the most texels an output pixel's span covers on an
// axis in box_reduce_ps and aa_reduce_ps, which clamp their loops' ends
// to first + it so that an end the GPU computed wrong cannot lengthen
// them. box_reduce_ps's f is the scene scale, at most 32768 texels over the
// GS frame's 224 rows (146.3: 148 texels with the partial ones);
// aa_reduce_ps's sums hold 32 bits up to 256 source texels a pixel on each
// axis (255 * (16 * 256)^2 < 2^32: 258 texels with the partial ones).
#define BLIT_SPAN_MAX 258

float4 box_reduce_ps(BlitVSOut i) : SV_Target0
{
    float2 lo = floor(i.pos.xy) * g_param.xy - float2(g_scale.z, 0.0);
    float2 hi = lo + g_param.xy;
    int2 first = max(int2(floor(lo)), int2(0, 0));
    int2 last = min(min(int2(ceil(hi)), int2(g_param.zw)), first + BLIT_SPAN_MAX);
    float4 sum = float4(0.0, 0.0, 0.0, 0.0);
    for (int y = first.y; y < last.y; y++) {
        float wy = min(hi.y, float(y + 1)) - max(lo.y, float(y));
        for (int x = first.x; x < last.x; x++) {
            float wx = min(hi.x, float(x + 1)) - max(lo.x, float(x));
            sum += g_texture.Load(int3(x, y, 0)) * (wx * wy);
        }
    }
    return sum / (g_param.x * g_param.y);
}

// aa_reduce_ps (rd_present.c, supersampling): DISPLAY box-averaged into
// the present box's own size, exact in integers. Each output pixel p covers
// the source span [lo, hi) per axis in 1/16 texels:
//   lo = c + p * a + (p * b) / B,  hi the same at p + 1
// (a = S / B and b = S % B for the source extent S in 1/16 texels and the
// box's size B in pixels, so lo = c + floor(p * S / B) without forming p * S;
// c the crop at the left in 1/16 texels). A texel's weight is its overlap
// with the span in 1/16 texels, its value the stored byte (t1 read with
// Load), and the pixel is the weighted sum over the span's area, rounded
// half up: (sum + area / 2) / area, written as k / 255 (stored exactly).
//   g_col   x a, y b, z B, w c   (columns)
//   g_blend x a, y b, z B, w c   (rows)
//   g_mode.xy  the source's size in texels (reads stop at it)
// Integer ratios (2x, 4x) are the exact box mean; others the mean over the
// 1/16-texel grid. The sums fit 32 bits up to 256 source texels a pixel
// on each axis (BLIT_SPAN_MAX).
float4 aa_reduce_ps(BlitVSOut i) : SV_Target0
{
    uint2 p = uint2(i.pos.xy);
    uint2 a = uint2(g_col.x, g_blend.x);
    uint2 b = uint2(g_col.y, g_blend.y);
    uint2 bb = max(uint2(g_col.z, g_blend.z), uint2(1u, 1u));
    uint2 c = uint2(g_col.w, g_blend.w);
    uint2 lo = c + p * a + (p * b) / bb;
    uint2 hi = c + (p + 1u) * a + ((p + 1u) * b) / bb;
    uint2 first = lo >> 4;
    uint2 last = min(min((hi + 15u) >> 4, g_mode.xy), first + uint(BLIT_SPAN_MAX));
    uint4 sum = uint4(0u, 0u, 0u, 0u);
    for (uint y = first.y; y < last.y; y++) {
        uint wy = min(hi.y, (y + 1u) * 16u) - max(lo.y, y * 16u);
        uint4 row = uint4(0u, 0u, 0u, 0u);
        for (uint x = first.x; x < last.x; x++) {
            uint wx = min(hi.x, (x + 1u) * 16u) - max(lo.x, x * 16u);
            row += uint4(floor(g_texture.Load(int3(int(x), int(y), 0)) * 255.0 + 0.5)) * wx;
        }
        sum += row * wy;
    }
    uint area = max((hi.x - lo.x) * (hi.y - lo.y), 1u);
    return float4((sum + area / 2u) / area) * (1.0 / 255.0);
}

// flick_tiles_ps (port/render/rd_live_flick.c: a release candidate's flicker
// watch, port/platform/flick_watch.h): the presented picture (t1, a linear
// sampler) read straight into one texel a tile, drawn with blit_vs into the
// tile target, the viewport the target. The output pixel (tx, ty) is the
// mean of n x n bilinear taps, n = DrawCB.g_aux1.x (at most FLICK_TAPS_MAX
// on each axis), tap (i, j) at the corner shared by the 2 x 2 texels from
//   x = 2 floor((g_param.z + (tx n + i + 0.5) g_param.x) / 2),
//   y = 2 floor((ty n + j + 0.5) g_param.y / 2),
// clamped to [g_param.z, g_scale.x] and [0, g_scale.y] (the picture's last
// pair), so each tap is those four texels' mean; g_param.xy the taps'
// spacing in texels, g_param.z the left-out columns (Full pixel's guard);
// written rounded to 8 bits. ico_flick_tap (flick_watch.c) places the same
// taps on the CPU (the same float arithmetic). t1 is DISPLAY (g_mode.x 0,
// g_scale.zw 0), or, where the reduction was not drawn and the present
// samples SCENE (port/render/rd_present_scene.c), SCENE: each tap moved by
// the whole offset g_scale.zw (DISPLAY texel x, y is SCENE texel x + z,
// y + w) and its sample put through g as the present's blit_scene_ps does
// (g_mode.x DF_TEXTURED set, the fold's meta and alphas in g_aux1.yz).
#define FLICK_TAPS_MAX 8u

float4 flick_tiles_ps(BlitVSOut i) : SV_Target0
{
    uint w, h;
    g_texture.GetDimensions(w, h);
    const float2 size = float2(max(w, 1u), max(h, 1u));
    const uint n = min(g_aux1.x, FLICK_TAPS_MAX);
    const float2 tile = floor(i.pos.xy) * float(n);
    const float2 lo = float2(g_param.z, 0.0);
    const bool scene = (g_mode.x & DF_TEXTURED) != 0u;
    float4 sum = float4(0.0, 0.0, 0.0, 0.0);
    for (uint y = 0u; y < n; y++) {
        for (uint x = 0u; x < n; x++) {
            const float2 p = lo + ((tile + float2(float(x), float(y))) + 0.5) * g_param.xy;
            const float2 t = clamp(floor(p * 0.5) * 2.0, lo, g_scale.xy) + g_scale.zw;
            float4 s = g_texture.SampleLevel(g_sampler, (t + 1.0) / size, 0.0);
            [branch] if (scene) {
                s = blit_scene_g(uint4(floor(s * 255.0 + 0.5)), g_aux1.y, g_aux1.z);
            }
            sum += s;
        }
    }
    return floor(sum * (255.0 / float(max(n * n, 1u))) + 0.5) * (1.0 / 255.0);
}

// MSAA (rd_replay.c, the MSAA epoch; docs/port/MSAA.md). The epoch's close
// resolves SCENE_MS into SCENE. msaa_resolve_ps, when the epoch drew both the
// colour and the depth: the colour (t1) and the depth (t2), each a
// Texture2DMS read with Load at each sample, into SCENE's colour (SV_Target0)
// and depth (SV_Depth) in one pass over the whole target, test ALWAYS with
// writes. DrawCB.g_param:
//   x  the sample count n (2, 4 or 8; the loop stops at 8)
//   y  the depth the epoch cleared SCENE_MS's depth to (passed bit for bit)
//   z  1: the covered-majority rule; 0 (the epoch loaded the depth from
//      SCENE, no clear to tell an uncovered sample by): the mean and the
//      smallest of all samples
// A sample is uncovered when its depth is the clear's exactly (no draw
// reached it). A pixel is uncovered only when more than half its samples
// are (2u > n): it resolves to the mean colour and the smallest depth of
// all its samples, as the hardware resolve and the smallest sample did.
// Otherwise it resolves to the mean colour and the smallest depth of its
// covered samples: a gap between two parts thinner than half a pixel takes
// the surfaces beside it, not the clear's depth (which the fog's table reads
// as its entry 0 and the glow's mask as a sky texel). Where every sample is
// covered (a silhouette between two surfaces) that is the mean and smallest
// of all: edge anti-aliasing stays. The mean is integer, each channel
// (sum + k / 2) / k over the k samples' 8-bit values, so every backend
// rounds alike. Scalar accumulators only (no array-typed values: the
// Pascal and Adreno compilers, tools/check_spirv.py).
// depth_resolve_ps, when the epoch drew the depth alone: the smallest
// sample (n in g_param.x) into SCENE's depth, a depth-only pass. Both take
// the smallest because the depth grows with GS Z and the game tests GEQUAL
// (the farthest depth any sample saw); the sample patterns are centred on
// the pixel centre, so on a plane the smallest sample is at or below the
// centre's depth: a surface drawn again after the epoch single-sampled (the
// glow's GEQUAL re-draws) passes where it passed at 1x; the largest sample
// lies above the centre on any slope and would fail them.
// Neither asks the texture for its sample count (GetDimensions on a
// Texture2DMS is GLSL 4.50's textureSamples): both stay GLSL 4.30.
// depth_upsample_ps: the other way, the single-sampled depth (t1) into
// every sample of the multisampled one, when an epoch starts on a scene
// that already holds a picture.
Texture2DMS<float> g_msDepth : ICO_REG(t1, 2);
Texture2DMS<float4> g_msColor : ICO_REG(t1, 2);
Texture2DMS<float> g_msColorDepth : ICO_REG(t2, 2);

float depth_resolve_ps(BlitVSOut i) : SV_Depth
{
    const uint n = min(uint(g_param.x), 8u);
    const int2 p = int2(i.pos.xy);
    float d = 1.0;
    for (uint s = 0u; s < n; s++) {
        d = min(d, g_msDepth.Load(p, int(s)));
    }
    return d;
}

struct MsaaResolveOut {
    VK_LOC(0) float4 c : SV_Target0;
    float d : SV_Depth;
};

MsaaResolveOut msaa_resolve_ps(BlitVSOut i)
{
    const uint n = min(uint(g_param.x), 8u);
    const float clearDepth = g_param.y;
    const bool rule = g_param.z != 0.0;
    const int2 p = int2(i.pos.xy);
    // all samples, then the covered ones
    uint ar = 0u, ag = 0u, ab = 0u, aa = 0u;
    uint cr = 0u, cg = 0u, cb = 0u, ca = 0u, k = 0u;
    float dAll = 1.0, dCov = 1.0;
    for (uint s = 0u; s < n; s++) {
        const float4 c = g_msColor.Load(p, int(s));
        const float d = g_msColorDepth.Load(p, int(s));
        const uint r = uint(floor(c.x * 255.0 + 0.5));
        const uint g = uint(floor(c.y * 255.0 + 0.5));
        const uint b = uint(floor(c.z * 255.0 + 0.5));
        const uint a = uint(floor(c.w * 255.0 + 0.5));
        ar += r;
        ag += g;
        ab += b;
        aa += a;
        dAll = min(dAll, d);
        if (!rule || d != clearDepth) {
            cr += r;
            cg += g;
            cb += b;
            ca += a;
            k += 1u;
            dCov = min(dCov, d);
        }
    }
    // uncovered: more than half the samples held the clear's depth
    if (2u * (n - k) > n) {
        cr = ar;
        cg = ag;
        cb = ab;
        ca = aa;
        k = n;
        dCov = dAll;
    }
    k = max(k, 1u);
    const uint h = k / 2u;
    MsaaResolveOut o;
    o.c = float4(float((cr + h) / k), float((cg + h) / k), float((cb + h) / k),
                 float((ca + h) / k)) * (1.0 / 255.0);
    o.d = dCov;
    return o;
}

Texture2D<float> g_ssDepth : ICO_REG(t1, 2);

float depth_upsample_ps(BlitVSOut i) : SV_Depth
{
    return g_ssDepth.Load(int3(int2(i.pos.xy), 0));
}

// depth_down_ps: SCENE's depth (t1, a scaled target) at the GS frame's own size, into the
// lamps' WORK2 depth above 1x (port/render/rd_lamps.c RD_LAMPS_LOWRES), a depth-only pass.
// The GS samples pixel p at its integer coordinate; the port draws a GS integer coordinate
// on a pixel's centre at 1x and on the centre of its block's first texel on a scaled target
// (rd_replay.c rd__frame_group_ex: origin 0.5 / scale), so WORK2 texel p's sample point is
// SCENE texel index at = p * k - crop + g_scale.xy (g_param.xy k, SCENE's texels per WORK2
// texel: SCENE's scale over WORK2's, WORK2 at the GS size or twice it (lowres2x); g_param.z
// SCENE's Full pixel crop ox; g_scale.xy 0: a jittered frame moves WORK2 by the same GS
// distance as SCENE, rd_jitter.c; g_tex.xy SCENE's size).  The lamps
// test GEQUAL (a larger depth is nearer: gs_z_to_depth), so a smaller depth passes more.
// Where at is a texel's own centre on both axes (a whole-number scale and crop, no jitter)
// and g_param.w is 1, that texel's depth: the 1x lamp's own sample point, the original's
// own test (exact).  Elsewhere g_uvRect.x picks the form, g_uvRect.w a constant allowance
// (a few GS Z units in depth):
//   0  bilinear: SCENE's depth interpolated at at (a plane's depth interpolates exactly, so
//      a lamp drawn over the very surface it lights, issue 163's gate, compares equal up to
//      rounding), less the allowance; at an occluder's edge the four taps mix two surfaces
//      over less than one SCENE texel (under 1 / scale GS pixels): a lamp behind the
//      occluder there passes only where it lies nearer than the mixed depth;
//   1  the slope bias: the depth at the texel nearest at, less per axis the surface's slope
//      there (the smaller of the forward and backward differences, in depth per GS pixel)
//      times that texel's distance from at plus g_uvRect.y GS pixels, all times g_uvRect.z,
//      less the allowance;
//   2  the farthest of the four texels around at;
//   3  the depth at the texel nearest at, less the allowance (a point compare);
//   4  bilinear where the texels around at lie on one plane (their second differences
//      within twice the allowance), else the nearest texel's, less the allowance.
float depth_down_load(int2 t, int2 size)
{
    return g_ssDepth.Load(int3(clamp(t, int2(0, 0), size - 1), 0));
}

float depth_down_at(float2 at);

float depth_down_ps(BlitVSOut i) : SV_Depth
{
    const float2 p = floor(i.pos.xy);
    return depth_down_at(float2(p.x * g_param.x - g_param.z, p.y * g_param.y) + g_scale.xy);
}

// depth_down_ms_ps: depth_down_ps per sample, into the lamps' multisampled WORK2 depth
// (rd_lamps.c RD_LAMPS_LOWRESMS: 4 samples, drawn first in the lamps' pass, sample-rate
// shading by SV_SampleIndex).  Sample s of WORK2 pixel p lies at the standard 4-sample
// location o_s of the pixel (Vulkan's, RhiLimits.standardSampleLocations), GS position
// p + o_s - 0.5 (a GS integer coordinate is a pixel's centre), so its SCENE texel index is
// (p + o_s - 0.5) * k - crop, k and the crop as depth_down_ps's; the same forms there.
// g_scale.z the sample count: 4, or 8 (lowresms8: the standard 8-sample locations).
static const float2 kDownMs4[4] = {float2(0.375, 0.125), float2(0.875, 0.375),
                                   float2(0.125, 0.625), float2(0.625, 0.875)};
static const float2 kDownMs8[8] = {float2(0.5625, 0.3125), float2(0.4375, 0.6875),
                                   float2(0.8125, 0.5625), float2(0.3125, 0.1875),
                                   float2(0.1875, 0.8125), float2(0.0625, 0.4375),
                                   float2(0.6875, 0.9375), float2(0.9375, 0.0625)};

float depth_down_ms_ps(BlitVSOut i, uint s : SV_SampleIndex) : SV_Depth
{
    const float2 o = g_scale.z == 8.0 ? kDownMs8[s & 7u] : kDownMs4[s & 3u];
    const float2 q = floor(i.pos.xy) + o - 0.5;
    return depth_down_at(float2(q.x * g_param.x - g_param.z, q.y * g_param.y) + g_scale.xy);
}

float depth_down_at(float2 at)
{
    const int2 size = int2(g_tex.xy);
    const float w = g_uvRect.w;
    const int2 n = clamp(int2(floor(at + 0.5)), int2(0, 0), size - 1);
    const float zn = depth_down_load(n, size);
    const uint form = uint(g_uvRect.x);
    if (form == 3u || (g_param.w != 0.0 && all(at == floor(at)))) {
        return max(zn - w, 0.0);
    }
    const int2 t0 = int2(floor(at));
    const float2 f = at - floor(at);
    const float a = depth_down_load(t0, size);
    const float b = depth_down_load(t0 + int2(1, 0), size);
    const float d = depth_down_load(t0 + int2(0, 1), size);
    const float e = depth_down_load(t0 + int2(1, 1), size);
    if (form == 2u) {
        return min(min(a, b), min(d, e));
    }
    const float bil = lerp(lerp(a, b, f.x), lerp(d, e, f.x), f.y);
    if (form == 0u) {
        return max(bil - w, 0.0);
    }
    const float l = depth_down_load(n - int2(1, 0), size);
    const float r = depth_down_load(n + int2(1, 0), size);
    const float u = depth_down_load(n - int2(0, 1), size);
    const float v = depth_down_load(n + int2(0, 1), size);
    if (form == 4u) {
        const bool plane = abs(l - 2.0 * zn + r) <= 2.0 * w && abs(u - 2.0 * zn + v) <= 2.0 * w &&
                           abs(a - b - d + e) <= 2.0 * w;
        return max((plane ? bil : zn) - w, 0.0);
    }
    const float gx = min(abs(r - zn), abs(zn - l)) * g_param.x;
    const float gy = min(abs(v - zn), abs(zn - u)) * g_param.y;
    const float2 reach = abs(float2(n) - at) / g_param.xy + g_uvRect.y;
    const float bias = (gx * reach.x + gy * reach.y) * g_uvRect.z + w;
    return max(zn - bias, 0.0);
}

// The crack filler above 1x (port/render/rd_crack_fill.c; docs/port/RENDER_POST.md,
// "Crack filling above 1x"), behind blit_vs over SCENE's texels, before the
// fog. The VU truncates each part's vertices to the GS's 1/16 pixel grid
// apart (DIVERGENCES.md VD-19, VD-20): above 1x the crack between two parts
// catches texel centres, which keep what lies behind the parts: the clear's
// depth 0, which the fog's table takes as its entry 0 (fog_lut.hlsl), or a
// farther surface, which the fog paints at its own level. Either shows as
// dots along the seam. A texel is a crack when along its row or its column a
// run of at most the reach's texels (it among them) has at each end a texel
// in front of it (crack_front: written, and nearer by more than the share of
// its own depth), and the texel is
//   at depth 0 (no draw covered it): nothing more;
//   drawn (crack_behind): behind both ends by a step in depth, not on a
//     surface: the two ends within half the drop of each other (two parts
//     of one surface), and the texel behind each end's surface carried on
//     to it (from the end and the texel beyond it) by more than the share,
//     so the texels of a concave fold between two faces, each on one of the
//     two planes, stay.
// It then takes the nearer end's colour, an exact copy (the shorter run of
// the two axes, the row's on a tie; the end before it on a tie within the
// run); the depth stays (the fill is drawn after lists 4-6, in a pass of
// SCENE's colour alone, rd_crack_fill.c). Every other texel is discarded.
// Depths grow with GS Z and are linear in it on every format (gs_z_to_depth; the float form's top band,
// the UI's, only ever reads as nearer), so a share of a depth is that share
// of GS Z.
//   t1  a copy of SCENE's colour (crack_fill_ps), read with Load
//   t2  SCENE's depth, sampled where it is, read with Load (crack_fill_ps)
//   g_param.xy  the reach across columns and across rows, 0..3 texels
//               (ceil(scale / 2) on an axis above 1x, else 0)
//   g_param.z   the share (1 / RD_CRACK_BEHIND)
//   g_param.w   crack_fill_ps: the texel the test is made at, as columns
//               right of the pixel's (0 but for a held fill's draws over
//               SCENE's repeated border columns, each at its source column:
//               rd_crack_fill.c fillDrawHeld); a whole number
//   g_mode.x    crack_fill_ps's mode (rd_crack_fill.c CRACK_MODE_*): bit 0 COPY,
//               a texel that is no crack takes its own snapshot texel instead of
//               being discarded (the swap: the attachment is the old snapshot
//               texture, holding nothing of this picture); bit 1 KEEP_A, with
//               COPY every texel's alpha its own snapshot texel's (the fill
//               writes RGB alone after the glow's alpha); bit 2 EARLY, the
//               general shader: a texel with no texel in front of it within
//               (R + 1) / 2 on either side along an axis of reach R (1 at a
//               reach of 1 or 2, 2 at 3) is no crack at once (a run of at most R
//               texels with an end at each side has its nearer end that close:
//               the verdict is crack_at's); bit 3 GATHER, with EARLY at a reach of
//               at most 2: the four neighbours by two gathers (the same values;
//               behind its start-up self-test and the bench, rd_crack_fill.c);
//               0 in the count
// crack_count_ps: the same test over a 16 x 16 block of SCENE's depth (t1
// there) per output texel, the count n of cracks written as (n & 255,
// n >> 8) / 255 in R and G of an RGBA8 target (the filled pixels, read back
// by rd_crack_fill.c for its counters).
#define CRACK_REACH_MAX 3
#define CRACK_BLOCK 16

Texture2D<float> g_crackDepth : ICO_REG(t1, 2);

// texel q of the depth copy z, 0 (unwritten) outside it
float crack_depth(Texture2D<float> z, int2 q, int2 size)
{
    int2 c = clamp(q, int2(0, 0), size - int2(1, 1));
    float v = z.Load(int3(c, 0));
    bool inside = q.x >= 0 && q.y >= 0 && q.x < size.x && q.y < size.y;
    return inside ? v : 0.0;
}

// depth dq in front of depth dp: written, and nearer by more than the share
// of dq (any written texel in front of depth 0)
bool crack_front(float dq, float dp, float share)
{
    return dq > 0.0 && dq - dp > dq * share;
}

// the distance (1..reach) to the first texel from p by step in front of
// depth dp, 0 none; d its depth
int crack_end(Texture2D<float> z, int2 p, int2 step, int reach, int2 size, float dp, float share,
              out float d)
{
    int found = 0;
    d = 0.0;
    [unroll] for (int k = CRACK_REACH_MAX; k >= 1; k--) {
        if (k <= reach) { // the taps past the reach not read
            float dk = crack_depth(z, p + step * k, size);
            if (crack_front(dk, dp, share)) {
                found = k;
                d = dk;
            }
        }
    }
    return found;
}

// a texel in front of depth dp at most h (0..2) from p along step, either
// side (crack_at's early leave)
bool crack_near(Texture2D<float> z, int2 p, int2 step, int h, int2 size, float dp, float share)
{
    bool hit = false;
    [unroll] for (int k = 1; k <= (CRACK_REACH_MAX + 1) / 2; k++) {
        if (k <= h && !hit) {
            hit = crack_front(crack_depth(z, p - step * k, size), dp, share) ||
                  crack_front(crack_depth(z, p + step * k, size), dp, share);
        }
    }
    return hit;
}

// a drawn texel of depth dp, the ends a texels before it (depth da) and b
// after it (db) along step: behind both by a step in depth, not on a surface
bool crack_behind(Texture2D<float> z, int2 p, int2 step, int a, int b, float da, float db,
                  float dp, int2 size, float share)
{
    float drop = min(da, db) - dp;
    if (abs(da - db) > 0.5 * drop) {
        return false;
    }
    // each end's surface carried on to the texel: the end and the texel beyond it
    float ea = da + (da - crack_depth(z, p - step * (a + 1), size)) * float(a);
    float eb = db + (db - crack_depth(z, p + step * (b + 1), size)) * float(b);
    float e = min(ea, eb);
    return e - dp > e * share;
}

#ifdef CRACK_REACH_1
// crack_fill1_ps's crack_at (CRACK_REACH_1: the reach is 0 or 1 on each axis,
// 2x on a whole scale): a run of one texel has the immediate neighbours for
// its ends, so the decision below is crack_at's with l = r = u = d = 1 and
// reads nothing farther than crack_behind does. The four neighbours are read
// first and a texel with no pair of them in front of it along an enabled axis
// (every ordinary surface texel) is left at once.
bool crack_at(Texture2D<float> z, int2 p, int2 size, int2 reach, float share, out int2 from)
{
    from = p;
    float dp = crack_depth(z, p, size);
    float dl = crack_depth(z, p + int2(-1, 0), size);
    float dr = crack_depth(z, p + int2(1, 0), size);
    float du = crack_depth(z, p + int2(0, -1), size);
    float dd = crack_depth(z, p + int2(0, 1), size);
    bool hx = reach.x >= 1 && crack_front(dl, dp, share) && crack_front(dr, dp, share);
    bool hy = reach.y >= 1 && crack_front(du, dp, share) && crack_front(dd, dp, share);
    if (!hx && !hy) {
        return false;
    }
    if (hx && (dp == 0.0 || crack_behind(z, p, int2(1, 0), 1, 1, dl, dr, dp, size, share))) {
        from = p + int2(-1, 0);
        return true;
    }
    if (hy && (dp == 0.0 || crack_behind(z, p, int2(0, 1), 1, 1, du, dd, dp, size, share))) {
        from = p + int2(0, -1);
        return true;
    }
    return false;
}
#else
// p a crack of the depth copy z: from the texel it takes
bool crack_at(Texture2D<float> z, int2 p, int2 size, int2 reach, float share, out int2 from)
{
    from = p;
    float dp = crack_depth(z, p, size);
    if ((g_mode.x & 4u) != 0u) {
        // EARLY (g_mode.x bit 2): a run on an axis of reach R has ends l and r
        // away with l + r - 1 <= R, so one of them at most (R + 1) / 2 away;
        // no texel in front that close on either side, no run on the axis
        bool nx, ny;
        [branch] if ((g_mode.x & 8u) != 0u && reach.x <= 2 && reach.y <= 2 && p.x >= 1 &&
                     p.y >= 1 && p.x <= size.x - 2 && p.y <= size.y - 2) {
            // GATHER (bit 3, CRACKGATHER): the four neighbours by two gathers,
            // the 2x2 quads whose corner is the texel's top left (left,
            // centre, up) and its bottom right (down, right, centre): the
            // texels' own values, away from the edges (where crack_depth's 0
            // outside is not the sampler's clamp)
            const float2 inv = 1.0 / float2(size);
            const float4 g0 = z.Gather(g_sampler, float2(p) * inv);
            const float4 g1 = z.Gather(g_sampler, float2(p + int2(1, 1)) * inv);
            nx = reach.x >= 1 && (crack_front(g0.x, dp, share) || crack_front(g1.z, dp, share));
            ny = reach.y >= 1 && (crack_front(g0.z, dp, share) || crack_front(g1.x, dp, share));
        } else {
            nx = crack_near(z, p, int2(1, 0), (reach.x + 1) / 2, size, dp, share);
            ny = crack_near(z, p, int2(0, 1), (reach.y + 1) / 2, size, dp, share);
        }
        if (!nx && !ny) {
            return false;
        }
    }
    int run = CRACK_REACH_MAX + 1;
    float da, db;
    int l = crack_end(z, p, int2(-1, 0), reach.x, size, dp, share, da);
    int r = crack_end(z, p, int2(1, 0), reach.x, size, dp, share, db);
    if (l > 0 && r > 0 && l + r - 1 <= reach.x &&
        (dp == 0.0 || crack_behind(z, p, int2(1, 0), l, r, da, db, dp, size, share))) {
        run = l + r - 1;
        from = p + int2(l <= r ? -l : r, 0);
    }
    int u = crack_end(z, p, int2(0, -1), reach.y, size, dp, share, da);
    int d = crack_end(z, p, int2(0, 1), reach.y, size, dp, share, db);
    if (u > 0 && d > 0 && u + d - 1 <= reach.y && u + d - 1 < run &&
        (dp == 0.0 || crack_behind(z, p, int2(0, 1), u, d, da, db, dp, size, share))) {
        run = u + d - 1;
        from = p + int2(0, u <= d ? -u : d);
    }
    return run <= CRACK_REACH_MAX;
}
#endif

float4 crack_fill_ps(BlitVSOut i) : SV_Target0
{
    uint w, h;
    g_sceneDepth.GetDimensions(w, h);
    int2 p = int2(i.pos.xy) + int2(int(g_param.w), 0);
    int2 from;
    const bool copy = (g_mode.x & 1u) != 0u;
    if (!crack_at(g_sceneDepth, p, int2(int(w), int(h)), int2(g_param.xy), g_param.z, from)) {
        if (!copy) {
            discard;
        }
        from = p; // COPY: the texel's own (crack_at leaves from at p)
    }
    float4 c = g_texture.Load(int3(from, 0));
    if (copy && (g_mode.x & 2u) != 0u) {
        c.a = g_texture.Load(int3(p, 0)).a; // KEEP_A
    }
    return c;
}

float4 crack_count_ps(BlitVSOut i) : SV_Target0
{
    uint w, h;
    g_crackDepth.GetDimensions(w, h);
    int2 size = int2(int(w), int(h));
    int2 base = int2(i.pos.xy) * CRACK_BLOCK;
    uint n = 0u;
    for (int y = 0; y < CRACK_BLOCK; y++) {
        for (int x = 0; x < CRACK_BLOCK; x++) {
            int2 p = base + int2(x, y);
            int2 from;
            if (p.x < size.x && p.y < size.y &&
                crack_at(g_crackDepth, p, size, int2(g_param.xy), g_param.z, from)) {
                n++;
            }
        }
    }
    return float4(float(n & 255u), float(n >> 8), 0.0, 255.0) * (1.0 / 255.0);
}

// camera_probe_ps (tests only, rd__camera_probe): FrameCB's
// matrices applied to the point DrawCB.g_param, written as raw float bits so
// the HLSL column_major packing can be compared with the C side. Target 4 x 3
// RGBA8_UNORM, drawn with blit_vs: column = component, row 0 mul(g_view, p),
// row 1 mul(g_proj, mul(g_view, p)), row 2 mul(g_viewProj, p); each pixel's
// RGBA holds the float's bytes, least significant first (k / 255 stores k
// exactly in UNORM8).
float4 camera_probe_ps(BlitVSOut i) : SV_Target0
{
    uint2 px = uint2(i.pos.xy);
    float4 v = mul(g_view, g_param);
    float4 r = v;
    if (px.y == 1u) {
        r = mul(g_proj, v);
    } else if (px.y == 2u) {
        r = mul(g_viewProj, g_param);
    }
    float f = r.x;
    if (px.x == 1u) {
        f = r.y;
    } else if (px.x == 2u) {
        f = r.z;
    } else if (px.x == 3u) {
        f = r.w;
    }
    uint bits = asuint(f);
    return float4(float(bits & 0xFFu), float((bits >> 8) & 0xFFu), float((bits >> 16) & 0xFFu),
                  float(bits >> 24)) *
           (1.0 / 255.0);
}

// shadow_count_ps (rd_replay.c shadowCountOne): the shadow count read
// from the stencil in one draw, byte for byte what the seven stencil-tested
// draws of the resolve (rd__shadow_resolve_key) and box_reduce_ps after them
// leave. t1 is the depth-stencil's stencil view (RHI_ASPECT_STENCIL, the
// value in channel g_mode.x: 0 red, 1 green), t2 the count's table: 64 x 1
// RGBA8_UNORM, texel m = (4 m, 4 m, 4 m, m != 0 ? 0x80 : 0), the bytes the
// seven draws write for a stencil whose bits 0-5 (RD_SHADOW_STENCIL_MASK)
// hold m. The table is read with Load, as box_reduce_ps reads the count: an
// RGBA8_UNORM texel's float is the same whichever texture holds it, so
// every term below is the term box_reduce_ps adds. The loop is
// box_reduce_ps's, the same order and the same expressions, over the same
// DrawCB (g_param, g_scale.z); at scale 1 (g_param.xy 1) it is the table's
// texel alone (v * 1 / 1 = v). Drawn with blit_vs into an RGBA8 target of
// the GS size, the viewport the target.
// Fewer reads, the same sum (docs/port/WORK_BUFFERS.md "The shadow
// count in one draw"): a texel whose m is 0 adds nothing (the table's
// texel 0 is 0 0 0 0, rd__shadow_table_texel, so its term v * (wx * wy) is
// +0.0, and sum + 0.0 is sum, fused or not: sum starts at +0.0 and never
// goes negative), so neither its table texel nor its weight is computed;
// and the table texel of a run of equal m is read once (held: the same
// texel of a texture the pass never writes, the same float4). Every term
// that is added is the term box_reduce_ps adds, in its order. The stencil
// is read by gathers, four texels a read, the same texels in the same order
// (shadow_count_gather), unless g_mode.y asks for the loads.
// shadow_count_load_ps is this entry built with SHADOW_COUNT_LOAD: the loads
// alone, no gather anywhere in the module, for a backend whose stencil view
// takes no gather (RhiLimits.stencilGather: Direct3D's
// X32_TYPELESS_G8X24_UINT, where the D3D11 debug layer stops a draw whose
// shader merely holds the gather) and wherever the loads are in force
// (rd_shadow_one.c). The stencil it reads is always single-sampled: SCENE's
// own depth, the MSAA epoch resolved before the count (rd_replay.c msaaEnd).
Texture2D<uint4> g_shadowStencil : ICO_REG(t1, 2);
Texture2D<float4> g_shadowTable : ICO_REG(t2, 2);

uint shadow_count_m(int x, int y)
{
    uint4 s = g_shadowStencil.Load(int3(x, y, 0));
    return (g_mode.x != 0u ? s.y : s.x) & 0x3Fu;
}

// The stencil read four texels at a time (g_mode.y 0, the default; 1 the
// texel loads below: rd_shadow_selftest.c keeps the gather only where its
// count equals the seven draws' on the device): one gather at the corner
// the 2x2 texels (x, y) .. (x + 1, y + 1) share (half a texel from any
// other footprint, so the texels whatever the coordinate's rounding; the
// sampler is nearest and clamps, and a texel past the stencil's edge is
// never used: the box stops at it), as font.hlsl's sheet_cov4.  Gather's
// order: x (x, y + 1), y (x + 1, y + 1), z (x + 1, y), w (x, y).
#ifndef SHADOW_COUNT_LOAD
uint4 shadow_count_gather(int x, int y, float2 inv)
{
    float2 uv = float2(float(x + 1), float(y + 1)) * inv;
    uint4 s = g_mode.x != 0u ? g_shadowStencil.GatherGreen(g_sampler, uv)
                             : g_shadowStencil.GatherRed(g_sampler, uv);
    return s & 0x3Fu;
}

// the widest box the gather takes (two rows of SHADOW_GATHER_SPAN texels
// held in registers): 6 texels at the phone's 4.62x, 4 at 2.8125x; a wider
// box (scale above 7) takes the loads
#define SHADOW_GATHER_SPAN 8
#endif

float4 shadow_count_ps(BlitVSOut i) : SV_Target0
{
    float2 lo = floor(i.pos.xy) * g_param.xy - float2(g_scale.z, 0.0);
    float2 hi = lo + g_param.xy;
    int2 first = max(int2(floor(lo)), int2(0, 0));
    int2 last = min(min(int2(ceil(hi)), int2(g_param.zw)), first + BLIT_SPAN_MAX);
    float4 sum = float4(0.0, 0.0, 0.0, 0.0);
    float4 v = float4(0.0, 0.0, 0.0, 0.0);
    uint held = 64u; // the m whose table texel v holds; 64: none (m < 64)
#ifndef SHADOW_COUNT_LOAD
    if (g_mode.y == 0u && last.x - first.x <= SHADOW_GATHER_SPAN) {
        // the same terms in the same order as the loads below (row by row,
        // each row's texels left to right), each texel's m from a gather:
        // two rows' m gathered, then row y's terms added, then row y + 1's
        uint w, h;
        g_shadowStencil.GetDimensions(w, h);
        float2 inv = 1.0 / float2(float(w), float(h));
        for (int y = first.y; y < last.y; y += 2) {
            uint m0[SHADOW_GATHER_SPAN], m1[SHADOW_GATHER_SPAN];
            [unroll] for (int k = 0; k < SHADOW_GATHER_SPAN; k += 2) {
                uint4 g = uint4(0u, 0u, 0u, 0u);
                if (first.x + k < last.x) {
                    g = shadow_count_gather(first.x + k, y, inv);
                }
                m0[k] = g.w;
                m0[k + 1] = g.z;
                m1[k] = g.x;
                m1[k + 1] = g.y;
            }
            [unroll] for (int r = 0; r < 2; r++) {
                int yy = y + r;
                if (yy < last.y) {
                    float wy = min(hi.y, float(yy + 1)) - max(lo.y, float(yy));
                    [unroll] for (int k = 0; k < SHADOW_GATHER_SPAN; k++) {
                        int x = first.x + k;
                        uint m = r == 0 ? m0[k] : m1[k];
                        if (x < last.x && m != 0u) {
                            if (m != held) {
                                v = g_shadowTable.Load(int3(int(m), 0, 0));
                                held = m;
                            }
                            float wx = min(hi.x, float(x + 1)) - max(lo.x, float(x));
                            sum += v * (wx * wy);
                        }
                    }
                }
            }
        }
        return sum / (g_param.x * g_param.y);
    }
#endif
    for (int y = first.y; y < last.y; y++) {
        float wy = min(hi.y, float(y + 1)) - max(lo.y, float(y));
        for (int x = first.x; x < last.x; x++) {
            uint m = shadow_count_m(x, y);
            if (m != 0u) {
                if (m != held) {
                    v = g_shadowTable.Load(int3(int(m), 0, 0));
                    held = m;
                }
                float wx = min(hi.x, float(x + 1)) - max(lo.x, float(x));
                sum += v * (wx * wy);
            }
        }
    }
    return sum / (g_param.x * g_param.y);
}

// The shadow tiles (port/render/rd_shadow_tile.c): the shadow composites'
// dead tiles marked in the stencil's bit 7, so the composite and its DATE
// set-up's stencil write are culled there by the stencil test.
//
// v wrapped into 0 .. n - 1 without % on a negative value (GLSL leaves its
// sign undefined): exact for |v| under 2^24 and n up to 4096
int shadow_tile_wrap(int v, int n)
{
    return v - n * int(floor(float(v) / float(n)));
}
//
// shadow_tile_mask_ps: the mask of a shadow level t1 (RGBA8, at scale 1),
// drawn into an RGBA8 target of ceil(w / B) x ceil(h / B) texels: texel (i,
// j) is 1 where any texel of the level in [B i - M, B i + B - 1 + M] x
// [B j - M, B j + B - 1 + M] holds alpha above 0, each index clamped to the
// level or wrapped as the composite's sampler (g_aux1.x, g_aux1.y: 1 on a
// repeated axis), else 0. g_aux0 = (B, M, w, h). Integer loads of the
// level's texels: an 8-bit alpha above 0 reads above 0.0 exactly.
float4 shadow_tile_mask_ps(BlitVSOut i) : SV_Target0
{
    const int b = int(g_aux0.x);
    const int m = int(g_aux0.y);
    const int w = int(g_aux0.z);
    const int h = int(g_aux0.w);
    const int2 p = int2(i.pos.xy);
    const int x0 = p.x * b - m;
    const int y0 = p.y * b - m;
    const int n = b + 2 * m;
    float hit = 0.0;
    for (int dy = 0; dy < n; dy++) {
        int y = y0 + dy;
        if (g_aux1.y != 0u) {
            y = shadow_tile_wrap(y, h);
        } else {
            y = clamp(y, 0, h - 1);
        }
        for (int dx = 0; dx < n; dx++) {
            int x = x0 + dx;
            if (g_aux1.x != 0u) {
                x = shadow_tile_wrap(x, w);
            } else {
                x = clamp(x, 0, w - 1);
            }
            if (g_texture.Load(int3(x, y, 0)).a > 0.0) {
                hit = 1.0;
            }
        }
    }
    return float4(hit, hit, hit, hit);
}

// shadow_tile_mark_ps: before a composite, over its DATE set-up's area (the
// scissor), the pixel's UV in the level's texels as the composite's sprite
// maps the target's texels (g_param: u = pos.x * x + y, v = pos.y * z + w),
// its texel clamped or wrapped as the composite's sampler (g_aux1.x,
// g_aux1.y), its block of the mask t1 (g_aux0 = (B, mask width, mask
// height, level width), g_aux1.z the level's height): kept where the mask
// holds 0 (the pipeline's stencil, RD_STENCIL_TILE_MARK, writes 1 into bit 7
// there), discarded where it holds 1. No colour output (colour mask 0).
void shadow_tile_mark_ps(BlitVSOut i)
{
    const float u = i.pos.x * g_param.x + g_param.y;
    const float v = i.pos.y * g_param.z + g_param.w;
    const int b = int(g_aux0.x);
    const int mw = int(g_aux0.y);
    const int mh = int(g_aux0.z);
    const int lw = int(g_aux0.w);
    const int lh = int(g_aux1.z);
    int tx = int(floor(u));
    int ty = int(floor(v));
    if (g_aux1.x != 0u) {
        tx = shadow_tile_wrap(tx, lw);
    } else {
        tx = clamp(tx, 0, lw - 1);
    }
    if (g_aux1.y != 0u) {
        ty = shadow_tile_wrap(ty, lh);
    } else {
        ty = clamp(ty, 0, lh - 1);
    }
    const int bx = min(tx / b, mw - 1);
    const int by = min(ty / b, mh - 1);
    if (g_texture.Load(int3(bx, by, 0)).x > 0.0) {
        discard;
    }
}
