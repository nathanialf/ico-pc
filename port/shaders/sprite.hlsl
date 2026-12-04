// sprite.hlsl: screen-space textured or untextured primitives in GS window
// coordinates (RD_PROG_SCREEN and RD_PROG_WORLD_PRIM): quads, strips,
// triangles, lines and points, whatever topology the pipeline sets.
//
// Vertex layout (IcoSpriteVertex in shader_consts.h, 20 bytes):
//   loc 0  RHI_VTX_U16x2_UINT   XY, GS 12.4 fixed point
//   loc 1  RHI_VTX_U32x1        Z, GS value (PSMZ24 scale unless FrameCB.g_z says otherwise)
//   loc 2  RHI_VTX_U8x4_UINT    RGBA 0..255, alpha 0x80 = 1.0
//   loc 3  RHI_VTX_F32x2        UV in texels of t1
// Entries: sprite_ui_vs and sprite_world_vs are the same mapping (no space
// transforms a position: a GS X is drawn where the game put it at every
// aspect); the two entries keep the draw's RD_SPACE_UI / WORLD tag in the
// pipeline key. sprite_ps serves both.
//
// sprite_aa1_ui_vs, sprite_aa1_world_vs and sprite_aa1_ps draw the lines
// and triangles PRIM.AA1 antialiases. Their vertex (IcoSpriteAa1Vertex,
// 40 bytes) adds
//   loc 4  RHI_VTX_F32x1        the coverage: 0..1 on the geometry
//                               rd_replay_aa1.inc adds along an edge,
//                               interpolated without perspective;
//                               ICO_AA1_INTERIOR (2.0) on a triangle's own
//                               vertices
//   loc 5  RHI_VTX_U16x2_UINT   a triangle edge's clip, flat: the sorted
//   loc 6  RHI_VTX_U32x1        triangle's first vertex (12.4), its other
//   loc 7  RHI_VTX_U32x1        two less it (two int16 in each), and the
//   loc 8  RHI_VTX_U32x1        flags (AA1_* below; 0 on lines and interiors)
// and sprite_aa1_ps takes the coverage as the fragment's alpha and keeps an
// edge pixel of a triangle only where the GS draws one (aa1_wedge_keep).
//
// The planes build (ICO_SPRITE_PLANES=1, port/shaders/CMakeLists.txt):
// SpriteVSOut and SpriteStqVSOut carry the triangle's planes
// (SPRITE_PLANES) only there. sprite_plane_*_vs and sprite_stq_plane_*_vs
// exist only in it, and sprite_ps, sprite_texa_ps and sprite_stq_ps are
// built again with it as sprite_ps_planes, sprite_texa_ps_planes and
// sprite_stq_ps_planes (rd_screen_planes.c rd__plane_pass pairs them).
// Every other entry is the plain build: pos, colour and uv or stq, the
// layout font.hlsl, fog_lut.hlsl and raw_wrap.hlsl read too.
#include "common.hlsli"

struct SpriteVSIn {
    VK_LOC(0) uint2 xy : POSITION;
    VK_LOC(1) uint z : TEXCOORD1;
    VK_LOC(2) uint4 col : COLOR0;
    VK_LOC(3) float2 uv : TEXCOORD0;
};

// The planes of a screen-prim triangle (docs/port/RENDER.md, "Screen
// planes"; sprite_plane_*_vs, rd_screen_planes.c), flat: p0 the colour at the
// triangle's first corner, p1 and p2 its change per texel across and down;
// p3.xyz S, T, Q there (S and T normalised), p4.xyz and p5.xyz their
// changes; p3.w and p4.w the corner in texels from the target's centre,
// p5.w 1 when the planes hold (else the GPU's interpolation).  The GPU
// interpolates from the pixel's place in the target, which moves the
// Gouraud colours of the 4:3 columns by a step with the frame width; the
// planes are evaluated at the pixel's offset from the corner, the same
// numbers at every width.  The planes build alone (ICO_SPRITE_PLANES).
#ifdef ICO_SPRITE_PLANES
#define SPRITE_PLANES                                                                              \
    VK_LOC(2) nointerpolation float4 p0 : TEXCOORD3;                                               \
    VK_LOC(3) nointerpolation float4 p1 : TEXCOORD4;                                               \
    VK_LOC(4) nointerpolation float4 p2 : TEXCOORD5;                                               \
    VK_LOC(5) nointerpolation float4 p3 : TEXCOORD6;                                               \
    VK_LOC(6) nointerpolation float4 p4 : TEXCOORD7;                                               \
    VK_LOC(7) nointerpolation float4 p5 : TEXCOORD8;
#else
#define SPRITE_PLANES
#endif

struct SpriteVSOut {
    float4 pos : SV_Position;
    VK_LOC(0) float4 col : COLOR0;   // 0..255, interpolated
    VK_LOC(1) float2 uv : TEXCOORD0; // normalised
    SPRITE_PLANES
};

SpriteVSOut sprite_vertex(SpriteVSIn i)
{
    SpriteVSOut o;
    o.pos = float4(gs_xy_to_ndc(i.xy), gs_depth(i.z), 1.0);
    o.col = float4(i.col);
    o.uv = gs_uv_norm(i.uv);
#ifdef ICO_SPRITE_PLANES
    o.p0 = o.p1 = o.p2 = o.p3 = o.p4 = o.p5 = float4(0.0, 0.0, 0.0, 0.0);
#endif
    return o;
}

#ifdef ICO_SPRITE_PLANES
// The vertex of sprite_plane_*_vs and sprite_stq_plane_*_vs
// (IcoSpritePlaneVertex): SpriteVSIn, Q, and the triangle's planes per GS
// pixel (shader_consts.h)
struct SpritePlaneVSIn {
    VK_LOC(0) uint2 xy : POSITION;
    VK_LOC(1) uint z : TEXCOORD1;
    VK_LOC(2) uint4 col : COLOR0;
    VK_LOC(3) float2 uv : TEXCOORD0;
    VK_LOC(4) float q : TEXCOORD2;
    VK_LOC(5) float4 c0 : TEXCOORD3;
    VK_LOC(6) float4 cx : TEXCOORD4;
    VK_LOC(7) float4 cy : TEXCOORD5;
    VK_LOC(8) float4 s0 : TEXCOORD6;
    VK_LOC(9) float4 sx : TEXCOORD7;
    VK_LOC(10) float4 sy : TEXCOORD8;
};

// the planes per texel of the bound target (the GS pixel's changes over
// its texels per GS pixel), S and T normalised; none without the exact
// viewport
void sprite_planes(SpritePlaneVSIn i, out float4 p0, out float4 p1, out float4 p2, out float4 p3,
                   out float4 p4, out float4 p5)
{
    p0 = p1 = p2 = p3 = p4 = p5 = float4(0.0, 0.0, 0.0, 0.0);
    if (g_vp.x == 0.0) {
        return;
    }
    precise float2 k = 1.0 / g_vp.zw;
    precise float2 corner = gs_texel_offset(float2(i.s0.w, i.sx.w));
    precise float3 n = float3(g_tex.zw, 1.0);
    p0 = i.c0;
    precise float4 cx = i.cx * k.x;
    precise float4 cy = i.cy * k.y;
    // S less the Full pixel crop's share times Q (gs_stq_norm), per plane
    precise float3 c = float3(g_scale.z, 0.0, 0.0);
    precise float3 s0 = i.s0.xyz * n - c * i.s0.z;
    precise float3 sx = (i.sx.xyz * n - c * i.sx.z) * k.x;
    precise float3 sy = (i.sy.xyz * n - c * i.sy.z) * k.y;
    p1 = cx;
    p2 = cy;
    p3 = float4(s0, corner.x);
    p4 = float4(sx, corner.y);
    p5 = float4(sy, 1.0);
}

SpriteVSOut sprite_plane_vertex(SpritePlaneVSIn i)
{
    SpriteVSOut o;
    o.pos = float4(gs_xy_to_ndc(i.xy), gs_depth(i.z), 1.0);
    o.col = float4(i.col);
    o.uv = gs_stq_norm(i.uv, i.q).xy /
           i.q; // Q is 1 here (rd_screen_planes.c), read so the input is used
    sprite_planes(i, o.p0, o.p1, o.p2, o.p3, o.p4, o.p5);
    return o;
}

SpriteVSOut sprite_plane_ui_vs(SpritePlaneVSIn i)
{
    return sprite_plane_vertex(i);
}

SpriteVSOut sprite_plane_world_vs(SpritePlaneVSIn i)
{
    return sprite_plane_vertex(i);
}
#endif

// The pixel's colour and S, T, Q from the planes (p5.w 1), else the GPU's;
// the plain build has no planes: the GPU's
#ifdef ICO_SPRITE_PLANES
#define SPRITE_PLANE_ATTRS(i, col, stq)                                                            \
    sprite_plane_attrs(i.pos, i.p0, i.p1, i.p2, i.p3, i.p4, i.p5, col, stq)

void sprite_plane_attrs(float4 pos, float4 p0, float4 p1, float4 p2, float4 p3, float4 p4,
                        float4 p5, inout float4 col, inout float3 stq)
{
    if (p5.w == 0.0) {
        return;
    }
    float2 d = gs_plane_offset(pos, float2(p3.w, p4.w));
    precise float4 c = p0 + p1 * d.x + p2 * d.y;
    precise float3 s = p3.xyz + p4.xyz * d.x + p5.xyz * d.y;
    col = c;
    stq = s;
}
#else
#define SPRITE_PLANE_ATTRS(i, col, stq)
#endif

SpriteVSOut sprite_ui_vs(SpriteVSIn i)
{
    return sprite_vertex(i);
}

SpriteVSOut sprite_world_vs(SpriteVSIn i)
{
    return sprite_vertex(i);
}

Texture2D<float4> g_texture : ICO_REG(t1, 2);
SamplerState g_sampler : ICO_REG(s1, 2);
// The DATE snapshot: R8, 1.0 where the bound target's alpha MSB
// was set, addressed in target pixels. Read only under DF_DATE; otherwise a
// 1x1 dummy is bound and never fetched.
Texture2D<float> g_dateSnap : ICO_REG(t2, 2);

// gs_bspline_bilinear4 with its weights and places from kSpriteBspline
float4 sprite_bspline4(float2 tc, float2 size)
{
    // gs_bspline_bilinear4's per-fraction terms, one row per 4-bit fraction f:
    // x, y the two taps' weights (w0 + w1) / 24576 and (w2 + w3) / 24576, z, w
    // their places inside their texel pairs w1 / (w0 + w1) and
    // w3 / max(w2 + w3, 1) (gs_bspline_w's weights), each the float the
    // division rounds to
    static const float4 kSpriteBspline[16] = {
        float4(0.833333313, 0.166666672, 0.800000012, 0.0),
        float4(0.800211608, 0.199788406, 0.828384042, 0.000203665986),
        float4(0.763671875, 0.236328125, 0.853793681, 0.00137741049),
        float4(0.724202454, 0.275797516, 0.876559138, 0.00398347573),
        float4(0.682291687, 0.317708343, 0.896946549, 0.00819672085),
        float4(0.638427734, 0.361572266, 0.915168881, 0.0140670715),
        float4(0.593098938, 0.406901032, 0.9313941, 0.0216000006),
        float4(0.54679364, 0.45320639, 0.945750833, 0.0307954755),
        float4(0.5, 0.5, 0.958333313, 0.0416666679),
        float4(0.45320639, 0.54679364, 0.969204545, 0.0542491451),
        float4(0.406901032, 0.593098938, 0.978399992, 0.0686059296),
        float4(0.361572266, 0.638427734, 0.985932946, 0.0848311037),
        float4(0.317708343, 0.682291687, 0.991803288, 0.103053436),
        float4(0.275797516, 0.724202454, 0.996016502, 0.123440839),
        float4(0.236328125, 0.763671875, 0.998622596, 0.146206304),
        float4(0.199788406, 0.800211608, 0.999796331, 0.171615988)};
    const int2 c16 = int2(floor(tc * 16.0 + 0.5));
    const int2 i0 = (c16 - 8) >> 4;
    const uint2 f = uint2((c16 - 8) & 15);
    const float4 wx = kSpriteBspline[f.x], wy = kSpriteBspline[f.y];
    const float2 g0 = float2(wx.x, wy.x), g1 = float2(wx.y, wy.y);
    const float2 h0 = float2(i0) - 1.0 + float2(wx.z, wy.z) + 0.5;
    const float2 h1 = float2(i0) + 1.0 + float2(wx.w, wy.w) + 0.5;
    const float2 inv = 1.0 / size;
    return g0.y * (g0.x * g_texture.SampleLevel(g_sampler, float2(h0.x, h0.y) * inv, 0.0) +
                   g1.x * g_texture.SampleLevel(g_sampler, float2(h1.x, h0.y) * inv, 0.0)) +
           g1.y * (g0.x * g_texture.SampleLevel(g_sampler, float2(h0.x, h1.y) * inv, 0.0) +
                   g1.x * g_texture.SampleLevel(g_sampler, float2(h1.x, h1.y) * inv, 0.0));
}

// Above 1x (DF_ABOVE1X: a bilinear draw sampling a target at another scale
// than the bound target's, rd_replay.c fillDrawCB): the texel at the
// normalised uv, after TEXA, resampled by the step, in t1's texels per
// bound texel per axis (g_scale.w, step32x * 4096 + step32y, the sprite
// command's from the CPU: rd_fx_plan.c rd__a1x_sprite_steps; 0: the
// footprint of the pixel, ddx/ddy of the texel coordinate) through
// common.hlsli's kernels about the sample point (the coordinate in t1's
// 12.4 texels, as gs_texa_texture rounds it):
//   both axes under half a texel  the cubic B-spline as four bilinear taps
//                                 of the draw's own sampler
//                                 (sprite_bspline4: gs_bspline_bilinear4
//                                 with its terms from a table), TEXA after
//   an axis over two texels       the area box on that axis (the other
//                                 axis its own kernel), every tap loaded
//                                 with the draw's wrap reproduced on t1's
//                                 size and TEXA per texel (gs_texa_load),
//                                 combined separably in integers as
//                                 fx_sprite_ps combines them
// Returns false (t untouched) without the flag or when neither axis leaves
// the GS's filter: the caller samples as before.
bool sprite_above1x(float2 uv, out uint4 t)
{
    t = uint4(0u, 0u, 0u, 0u);
    if ((g_mode.x & DF_ABOVE1X) == 0u) {
        return false;
    }
    uint w, h;
    g_texture.GetDimensions(w, h);
    const int2 size = max(int2(int(w), int(h)), int2(1, 1));
    const float2 tc = uv * float2(size);
    const uint steps = uint(g_scale.w);
    int sx = int(steps >> 12), sy = int(steps & 4095u);
    [branch] if (steps == 0u)
    {
        const float2 dx = ddx(tc), dy = ddy(tc);
        const float2 k = max(abs(dx), abs(dy)) * 32.0 + 0.5;
        sx = int(min(floor(k.x), 4095.0));
        sy = int(min(floor(k.y), 4095.0));
    }
    const int kx = gs_rs_kind(sx, 1u), ky = gs_rs_kind(sy, 1u);
    if (kx == GS_RS_GS && ky == GS_RS_GS) {
        return false;
    }
    if (kx == GS_RS_BSPLINE && ky == GS_RS_BSPLINE) {
        const float4 f = sprite_bspline4(tc, float2(size));
        t = gs_texa_expand(uint4(floor(saturate(f) * 255.0 + 0.5)), g_mode.y & 0xFFu,
                           g_mode.y >> 8);
        return true;
    }
    const int2 c16 = int2(floor(tc * 16.0 + 0.5));
    const GsAxis ax = gs_resample_axis(c16.x, sx, true);
    const GsAxis ay = gs_resample_axis(c16.y, sy, true);
    const uint divx = gs_resample_div(ax), divy = gs_resample_div(ay);
    uint4 sum = uint4(0u, 0u, 0u, 0u);
    const int nx = min(ax.count, GS_RS_TAPS_MAX), ny = min(ay.count, GS_RS_TAPS_MAX);
    // DF_A1X_PAIRS: the box's whole-weight neighbours on x by one bilinear
    // tap at their shared edge (its value times 510 their sum), the rest
    // loaded; the row's rounding as before (rd_aa0_pairs.h)
    const bool pairs =
        (g_mode.x & DF_A1X_PAIRS) != 0u && ax.kind == GS_RS_BOX && (g_mode.y >> 8) == 0u;
    [loop] for (int j = 0; j < ny; j++)
    {
        uint4 row = uint4(0u, 0u, 0u, 0u);
        const int yj = ay.first + j;
        [branch] if (pairs && yj >= 0 && yj < size.y)
        {
            const float v = (float(yj) + 0.5) / float(size.y);
            int i = 0;
            [loop] while (i < nx)
            {
                const int x = ax.first + i;
                const uint wi = gs_resample_weight(ax, i);
                if (i + 1 < nx && wi == 32u && gs_resample_weight(ax, i + 1) == 32u && x >= 0 &&
                    x + 1 < size.x) {
                    const float4 m = g_texture.SampleLevel(
                        g_sampler, float2(float(x + 1) / float(size.x), v), 0.0);
                    row += uint4(floor(saturate(m) * 510.0 + 0.5)) * 32u;
                    i += 2;
                } else {
                    row += gs_texa_load(g_texture, int2(x, yj), size, g_mode.x) * wi;
                    i += 1;
                }
            }
        }
        else
        {
            [loop] for (int i = 0; i < nx; i++)
            {
                row += gs_texa_load(g_texture, int2(ax.first + i, yj), size, g_mode.x) *
                       gs_resample_weight(ax, i);
            }
        }
        sum += ((row * 16u + divx / 2u) / divx) * gs_resample_weight(ay, j);
    }
    t = (sum + 8u * divy) / (16u * divy);
    return true;
}

#ifndef ICO_DST_READ
// The fades fold on the reduction's hardware sprite above 1x (DF_FOLD,
// port/render/rd_fades_fold.c; the reduction never blends, so never in the
// destination-read twins): the steps (common.hlsli gs_fold) on the sampled
// texel t, after the filter: each step is affine in the texel and the
// filter's weights sum to 1, so this is the filter of the stepped texels
// but for their rounding to 8 bits (a level at most).  Where the filter's
// two rows lie on either side of a bar's edge (bars: the rows below aux1.z
// & 0xFFFF and from aux1.z >> 16 on, SCENE's texel rows), each row is
// sampled alone at its centre, its own steps applied, and the two weighed
// as the filter weighs them.
uint4 sprite_fold(float2 uv, uint4 t)
{
    const uint meta = g_aux1.x, alphas = g_aux1.y, bars = g_aux1.z;
    uint w, h;
    g_texture.GetDimensions(w, h);
    const float y = uv.y * float(h) - 0.5;
    const float y0 = floor(y);
    const int hi = max(int(h), 1) - 1;
    const int r0 = clamp(int(y0), 0, hi), r1 = clamp(int(y0) + 1, 0, hi);
    const bool b0 = r0 < int(bars & 0xFFFFu) || r0 >= int(bars >> 16);
    const bool b1 = r1 < int(bars & 0xFFFFu) || r1 >= int(bars >> 16);
    const bool split = (meta & 0xF0u) != 0u && b0 != b1;
    uint4 t1 = t;
    [branch] if (split)
    {
        const float ih = 1.0 / float(hi + 1);
        const float4 s0 = g_texture.SampleLevel(g_sampler, float2(uv.x, (y0 + 0.5) * ih), 0.0);
        const float4 s1 = g_texture.SampleLevel(g_sampler, float2(uv.x, (y0 + 1.5) * ih), 0.0);
        t = gs_texa_expand(uint4(floor(s0 * 255.0 + 0.5)), g_mode.y & 0xFFu, g_mode.y >> 8);
        t1 = gs_texa_expand(uint4(floor(s1 * 255.0 + 0.5)), g_mode.y & 0xFFu, g_mode.y >> 8);
    }
    const int r = (meta & 8u) != 0u ? 64 : 0;
    [loop] for (uint i = 0u; i < (meta & 7u); i++)
    {
        // step i without a dynamic index into the constant block (FXC)
        const uint s = i == 0u ? g_aux0.x : (i == 1u ? g_aux0.y : (i == 2u ? g_aux0.z : g_aux0.w));
        const uint al = (alphas >> (8u * i)) & 255u;
        if (gs_fold_applies(i, meta, bars, r0)) {
            t = uint4(gs_fold_ch(s, 0u, t.r, r), gs_fold_ch(s, 1u, t.g, r),
                      gs_fold_ch(s, 2u, t.b, r), al);
        }
        if (split && gs_fold_applies(i, meta, bars, r1)) {
            t1 = uint4(gs_fold_ch(s, 0u, t1.r, r), gs_fold_ch(s, 1u, t1.g, r),
                       gs_fold_ch(s, 2u, t1.b, r), al);
        }
    }
    return split ? uint4(floor(lerp(float4(t), float4(t1), y - y0) + 0.5)) : t;
}
#endif

GS_PS_ATTR GS_PS_OUT sprite_ps(SpriteVSOut i)
{
    float3 st = float3(i.uv, 1.0);
    SPRITE_PLANE_ATTRS(i, i.col, st);
    i.uv = st.xy;
    if ((g_mode.x & DF_DATE) != 0u) {
        if (gs_date_discard(g_mode.x, GS_DATE_SNAP(g_dateSnap, int2(i.pos.xy)))) {
            GS_DISCARD;
        }
    }
    uint4 col = uint4(floor(i.col + 0.5));
    if ((g_mode.x & DF_TEXTURED) != 0u) {
        // UV primitives: the GS's level of detail with Q = 1 (gs_sample);
        // above 1x the step's kernel (sprite_above1x)
        uint4 t;
        if (!sprite_above1x(i.uv, t)) {
            const float4 tf = gs_sample(g_texture, g_sampler, i.uv, 1.0);
            t = uint4(floor(tf * 255.0 + 0.5));
            t = gs_texa_expand(t, g_mode.y & 0xFFu, g_mode.y >> 8);
        }
#ifndef ICO_DST_READ
        [branch] if ((g_mode.x & DF_FOLD) != 0u)
        {
            t = sprite_fold(i.uv, t);
        }
#endif
        col = gs_texture_function(t, col, g_mode.x);
    }
    if (gs_alpha_discard(g_mode.z, g_mode.w, col.a)) {
        GS_DISCARD;
    }
    GS_RETURN(col, i.pos);
}

#ifdef ICO_SPRITE_COMP
// sprite_comp_ps (built with ICO_SPRITE_COMP=1): sprite_ps for the
// draws the shadow composites and levels make (port/render/rd_comp_spec.c,
// behind its start-up self-test against sprite_ps).  The CPU takes this
// entry only for a key of the plain build (no destination read,
// single-sampled) whose DrawCB has, of the flags sprite_ps reads, TEXTURED
// and TCC alone (RD_COMP_SPEC_FIXED: MODULATE, no above-1x kernel, no GS
// levels, nearest or fold, no FBA, PABE, FIX factor, premultiplied or
// Cd*FIX output) and an RGBA32 texel (TEXA's expansion returns it
// unchanged), with or without DATE by the snapshot (RD_COMP_SPEC_DATE: the
// shadow composites where DATE is not the stencil bit's test, a device
// without the local read).  sprite_ps's path for that DrawCB, statement for
// statement: under DF_DATE the snapshot's test at t2 first, as sprite_ps's
// first statement (DF_DATM read inside gs_date_discard, a run-time word);
// the vertex colour rounded, the sampler's texel (gs_sample with
// neither DF_GS_LOD nor DF_NEAREST), MODULATE with TCC, the alpha test from
// the DrawCB (a real one: g_mode.z and g_mode.w stay run-time words), the
// two outputs (the blend's factor As / 128 in c1: LERP draws need it).
// Every branch sprite_ps takes on another flag is left out.
// sprite_comp_ps_nodual (ICO_SPRITE_COMP=1 with ICO_NO_DUAL=1): the same
// for sprite_ps_nodual, on a device without dual-source blending, where a
// LERP is two passes (rd_pipeline.c rd__expand_no_dual): gs_dual_out takes
// the DrawCB's two pass bits as sprite_ps_nodual's GS_RETURN does
// (DF_NODUAL_FACTOR: c0.a the factor As / 128; DF_NODUAL_ALPHA_PASS: c0.a
// the stored alpha), run-time words, every other flag the constants'.
#define SPRITE_COMP_FLAGS (DF_TEXTURED | DF_TCC_RGBA)
#ifdef ICO_NO_DUAL
#define SPRITE_COMP_OUT_FLAGS                                                                      \
    (SPRITE_COMP_FLAGS | (g_mode.x & (DF_NODUAL_FACTOR | DF_NODUAL_ALPHA_PASS)))
#else
#define SPRITE_COMP_OUT_FLAGS SPRITE_COMP_FLAGS
#endif

// The DATE test by the snapshot is a form of its own, never a run-time arm:
// built with ICO_SPRITE_COMP_DATE=1 the module is sprite_comp_date_ps (and
// sprite_comp_date_ps_nodual), whose first statement is sprite_ps's DATE
// test (the CPU takes it only for a DrawCB with DF_DATE; DATM stays a
// run-time word inside gs_date_discard); built without it sprite_comp_ps
// holds no DATE code (the CPU takes it only for a DrawCB without DF_DATE:
// the levels, the composites whose DATE is the stencil bit's test).
GS_PS_OUT sprite_comp_ps(SpriteVSOut i)
{
#ifdef ICO_SPRITE_COMP_DATE
    if (gs_date_discard(g_mode.x, GS_DATE_SNAP(g_dateSnap, int2(i.pos.xy)))) {
        discard;
    }
#endif
    uint4 col = uint4(floor(i.col + 0.5));
    uint4 t = uint4(floor(g_texture.Sample(g_sampler, i.uv) * 255.0 + 0.5));
    col = gs_texture_function(t, col, SPRITE_COMP_FLAGS);
    if (gs_alpha_discard(g_mode.z, g_mode.w, col.a)) {
        discard;
    }
    return gs_dual_out(col, SPRITE_COMP_OUT_FLAGS, g_blend.y);
}
#endif

#ifdef ICO_SPRITE_COMP3
// sprite_comp3_ps (built with ICO_SPRITE_COMP3=1; with ICO_SPRITE_COMP_DATE=1
// as sprite_comp3_date_ps): the shadow composites of one shadow, two or
// three LERP sprites into SCENE one after another, drawn as one draw
// (port/render/rd_comp_three.c, behind its start-up self-test against the
// draws one by one; a reversible item, the picture within 2 levels).  Each
// level is sprite_comp_ps's path (the vertex colour, the sampler's texel,
// MODULATE with TCC, the alpha test from the DrawCB), in the draws' order:
// A at t3 / s3 by the map g_uvRect, B at t4 / s4 by the map g_param, C (the
// last draw's own) at t1 / s1; their vertex colours g_aux0.x, .y, .z
// (R | G << 8 | B << 16 | A << 24; a missing level 0, skipped: a level of
// colour 0 is never taken); g_aux0.w the bias in levels (a float's bits)
// added to S.  Each level's factor is held at 8 bits as the blender holds
// each draw's c1, so the one draw folds the factors the draws blend by.  A level the alpha test discards leaves the
// pixel as it was, as its draw does.  The blend is Cs + Cd * c1 (dst factor SRC1,
// rd_pipeline.c RD_BP_DST_FIX): c0.rgb the levels' terms each times the
// factors after it, c1 the product of (1 - As / 128) (each As at most
// 0x80: the blender clamps a factor above 1), c0.a the last kept level's As
// (alpha ONE / ZERO, as each draw writes it).  No level kept: discarded.
// One rounding where the draws round three times (docs/port/RENDER_PERF_2.md
// "The shadow composites as one draw").  Dual-source only: a device
// without it keeps the draws.
#define SPRITE_COMP3_FLAGS (DF_TEXTURED | DF_TCC_RGBA)
Texture2D<float4> g_comp3A : ICO_REG(t3, 2);
SamplerState g_comp3SamplerA : ICO_REG(s3, 2);
Texture2D<float4> g_comp3B : ICO_REG(t4, 2);
SamplerState g_comp3SamplerB : ICO_REG(s4, 2);

void sprite_comp3_level(float4 texel, uint colw, inout float3 s, inout float f, inout uint a,
                        inout bool kept)
{
    if (colw == 0u) {
        return; /* a pair's missing level */
    }
    uint4 col = uint4(colw & 0xFFu, (colw >> 8) & 0xFFu, (colw >> 16) & 0xFFu, colw >> 24);
    uint4 t = uint4(floor(texel * 255.0 + 0.5));
    col = gs_texture_function(t, col, SPRITE_COMP3_FLAGS);
    if (gs_alpha_discard(g_mode.z, g_mode.w, col.a)) {
        return;
    }
    // the factor at 8 bits, as the blender holds each draw's c1 (As / 128):
    // the one draw then folds the same factors the three blends take
    const float k = floor(float(min(col.a, 128u)) * (255.0 / 128.0) + 0.5) * (1.0 / 255.0);
    s = s * (1.0 - k) + float3(col.rgb) * (k / 255.0);
    f *= 1.0 - k;
    a = col.a;
    kept = true;
}

GS_PS_OUT sprite_comp3_ps(SpriteVSOut i)
{
#ifdef ICO_SPRITE_COMP_DATE
    if (gs_date_discard(g_mode.x, GS_DATE_SNAP(g_dateSnap, int2(i.pos.xy)))) {
        discard;
    }
#endif
    float3 s = float3(0.0, 0.0, 0.0);
    float f = 1.0;
    uint a = 0u;
    bool kept = false;
    sprite_comp3_level(g_comp3A.Sample(g_comp3SamplerA, i.uv * g_uvRect.xy + g_uvRect.zw),
                       g_aux0.x, s, f, a, kept);
    sprite_comp3_level(g_comp3B.Sample(g_comp3SamplerB, i.uv * g_param.xy + g_param.zw), g_aux0.y,
                       s, f, a, kept);
    sprite_comp3_level(g_texture.Sample(g_sampler, i.uv), g_aux0.z, s, f, a, kept);
    if (!kept) {
        discard;
    }
    // the bias (levels, a float's bits in g_aux0.w: rd_comp_three.c, by the
    // blend's rounding the native draw's check measured), clamped as the
    // target clamps c0
    s = saturate(s + asfloat(g_aux0.w) * (1.0 / 255.0));
    DualOut o;
    o.c0 = float4(s, float(a) * (1.0 / 255.0));
    o.c1 = float4(f, f, f, f);
    return o;
}
#endif

#ifdef ICO_SPRITE_REDUCE
// sprite_reduce_ps (built with ICO_SPRITE_REDUCE=1, and with ICO_NO_DUAL=1
// as sprite_reduce_ps_nodual): sprite_ps for the reduction's hardware sprite
// above 1x (port/render/rd_reduce_hw.c, behind its start-up self-test
// against sprite_ps).  The CPU takes this entry only for a DrawCB without
// DF_DATE, DF_DATM, DF_DATE_DST, DF_ABOVE1X, DF_GS_LOD and
// DF_GS_BILINEAR_GRID (RD_REDUCE_HW_HELD), so DATE, the above-1x kernel and
// the GS's levels are left out here; every other statement is sprite_ps's
// in its order: the vertex colour rounded, gs_sample's sample without
// DF_GS_LOD (the GS's nearest texel with DF_NEAREST, else the sampler's),
// TEXA's expansion, the fades fold, the texture function, the alpha test
// and the outputs, each from the same run-time words.
#ifdef ICO_SPRITE_REDUCE_CRACK
// sprite_reduce_crack_ps (ICO_SPRITE_REDUCE_CRACK=1 besides ICO_SPRITE_REDUCE:
// port/render/rd_crack_reduce.c, behind its start-up self-test): the crack
// fill inside the reduction.  t2 (g_dateSnap, unused here: DATE is held) is
// SCENE's depth, sampled where it is; g_param.xy the reach across columns and
// rows and g_param.z the share (blit.hlsl crack_fill_ps's words).  The sample
// reads SCENE as crack_fill_ps would have left it: each texel with a weight
// in the footprint (the sampler's clamp, weights in 256ths as the filter
// takes them) tested by crack_at on the depth as it is now and read from the
// texel the test names.  A footprint without a crack takes the sampler's own
// sample (the same value as sprite_reduce_ps); one with a crack is blended
// from the resolved texels by the same weights.  The fill thus runs on the
// unsoftened texels of the reduction's own taps: the unit refuses a frame
// where anything reads SCENE's colour between the fill's place and here.
#define CRACK_MODE_WORD 4u
#define CRACK_NO_GATHER 1
#include "crack_test.hlsli"

float4 reduce_crack_load(int2 q, int2 size, inout bool hit)
{
    int2 from;
    if (crack_at(g_dateSnap, q, size, int2(g_param.xy), g_param.z, from)) {
        hit = true;
    }
    return g_texture.Load(int3(from, 0));
}

float4 reduce_crack_sample(float2 uv)
{
    uint w, h;
    g_texture.GetDimensions(w, h);
    const int2 size = int2(int(max(w, 1u)), int(max(h, 1u)));
    const int2 hi = size - int2(1, 1);
    bool hit = false;
    if ((g_mode.x & DF_NEAREST) != 0u) {
        const int2 q = clamp(gs_nearest_texel(uv * float2(size)), int2(0, 0), hi);
        const float4 c = reduce_crack_load(q, size, hit);
        return hit ? c : g_texture.SampleLevel(g_sampler, gs_nearest_uv(g_texture, uv), 0.0);
    }
    const float2 t = uv * float2(size) - 0.5;
    float2 f = round((t - floor(t)) * 256.0);
    int2 q0 = int2(floor(t));
    if (f.x >= 256.0) {
        q0.x += 1;
        f.x = 0.0;
    }
    if (f.y >= 256.0) {
        q0.y += 1;
        f.y = 0.0;
    }
    f *= 1.0 / 256.0;
    const int2 q1 = clamp(q0 + int2(1, 1), int2(0, 0), hi);
    q0 = clamp(q0, int2(0, 0), hi);
    const float4 c00 = reduce_crack_load(q0, size, hit);
    float4 c10 = c00, c01 = c00, c11 = c00;
    if (f.x > 0.0) {
        c10 = reduce_crack_load(int2(q1.x, q0.y), size, hit);
    }
    if (f.y > 0.0) {
        c01 = reduce_crack_load(int2(q0.x, q1.y), size, hit);
    }
    if (f.x > 0.0 && f.y > 0.0) {
        c11 = reduce_crack_load(q1, size, hit);
    }
    [branch] if (!hit)
    {
        return g_texture.Sample(g_sampler, uv);
    }
    return lerp(lerp(c00, c10, f.x), lerp(c01, c11, f.x), f.y);
}
#endif

GS_PS_ATTR GS_PS_OUT sprite_reduce_ps(SpriteVSOut i)
{
    uint4 col = uint4(floor(i.col + 0.5));
    if ((g_mode.x & DF_TEXTURED) != 0u) {
#ifdef ICO_SPRITE_REDUCE_CRACK
        const float4 tf = reduce_crack_sample(i.uv);
#else
        const float4 tf =
            (g_mode.x & DF_NEAREST) != 0u
                ? g_texture.SampleLevel(g_sampler, gs_nearest_uv(g_texture, i.uv), 0.0)
                : g_texture.Sample(g_sampler, i.uv);
#endif
        uint4 t = uint4(floor(tf * 255.0 + 0.5));
        t = gs_texa_expand(t, g_mode.y & 0xFFu, g_mode.y >> 8);
        [branch] if ((g_mode.x & DF_FOLD) != 0u)
        {
            t = sprite_fold(i.uv, t);
        }
        col = gs_texture_function(t, col, g_mode.x);
    }
    if (gs_alpha_discard(g_mode.z, g_mode.w, col.a)) {
        GS_DISCARD;
    }
    GS_RETURN(col, i.pos);
}
#endif

#ifdef ICO_SPRITE_FLAT
// sprite_flat_ps (built with ICO_SPRITE_FLAT=1, and with ICO_NO_DUAL=1 as
// sprite_flat_ps_nodual): sprite_ps for an untextured screen draw (the
// pause menu's dim over the whole picture, port/render/rd_flat_hw.c, behind
// its start-up self-test against sprite_ps).  The CPU takes this entry only
// for a DrawCB without DF_TEXTURED and without RD_REDUCE_HW_HELD's flags
// (DATE, the above-1x kernel, the GS's levels, the planes, AA1), so of
// sprite_ps's statements these are the ones that run, in its order: the
// vertex colour rounded, the alpha test and the outputs, each from the same
// run-time words (g_mode, g_blend).
GS_PS_ATTR GS_PS_OUT sprite_flat_ps(SpriteVSOut i)
{
    uint4 col = uint4(floor(i.col + 0.5));
    if (gs_alpha_discard(g_mode.z, g_mode.w, col.a)) {
        GS_DISCARD;
    }
    GS_RETURN(col, i.pos);
}
#endif

#ifdef ICO_SPRITE_A1X
// sprite_a1x_ps (built with ICO_SPRITE_A1X=1, and with ICO_NO_DUAL=1 as
// sprite_a1x_ps_nodual): sprite_ps for a textured screen draw above 1x
// (DF_ABOVE1X: the softening's SCENE into AA0 by the area box, its x by
// bilinear pairs under DF_A1X_PAIRS; port/render/rd_a1x_hw.c, behind its
// start-up self-test against sprite_ps).  The CPU takes this entry only for
// a DrawCB without DF_DATE, DF_DATM, DF_DATE_DST, DF_GS_LOD,
// DF_GS_BILINEAR_GRID, DF_FOLD, the planes and AA1, so DATE, the GS's
// levels and the fades fold are left out; every other statement is
// sprite_ps's in its order: the vertex colour rounded, sprite_above1x (the
// kernels, the pairs), else gs_sample's nearest-or-sampler form and TEXA's
// expansion, the texture function, the alpha test and the outputs, each
// from the same run-time words.
GS_PS_ATTR GS_PS_OUT sprite_a1x_ps(SpriteVSOut i)
{
    uint4 col = uint4(floor(i.col + 0.5));
    if ((g_mode.x & DF_TEXTURED) != 0u) {
        uint4 t;
        if (!sprite_above1x(i.uv, t)) {
            const float4 tf =
                (g_mode.x & DF_NEAREST) != 0u
                    ? g_texture.SampleLevel(g_sampler, gs_nearest_uv(g_texture, i.uv), 0.0)
                    : g_texture.Sample(g_sampler, i.uv);
            t = uint4(floor(tf * 255.0 + 0.5));
            t = gs_texa_expand(t, g_mode.y & 0xFFu, g_mode.y >> 8);
        }
        col = gs_texture_function(t, col, g_mode.x);
    }
    if (gs_alpha_discard(g_mode.z, g_mode.w, col.a)) {
        GS_DISCARD;
    }
    GS_RETURN(col, i.pos);
}
#endif

#ifdef ICO_A1X_FORM
// The softening's SCENE into AA0 by one form of the area box alone
// (port/render/rd_a1x_form.c; docs/port/RENDER_PERF_2.md, "One entry a
// form"): each entry built with ICO_A1X_FORM (and ICO_NO_DUAL=1 as its
// _nodual twin), the other forms' code absent, so no run-time word chooses
// a form inside a module: the pipeline's entry is the form.  The CPU binds
// an entry only for a draw sprite_a1x_ps would draw (rd_a1x_hw.c's gate)
// into AA0 with TEXFMT RGBA32, DF_TEXTURED and DF_ABOVE1X, and the steps
// word giving the box on both axes (both above 64 32nds); the fixed-taps
// entries only at their own steps with both TEXA clamps.  Every statement
// is sprite_a1x_ps's on that path, in its order: the vertex colour rounded,
// the box (sprite_above1x's axes, each axis's kind the box as a constant so
// the kernels' other branches fold away), the texture function, the alpha
// test and the outputs.
//   1  sprite_a1x_loads_ps   every tap loaded (sprite_above1x's loop)
//   2  sprite_a1x_pairs_ps   the x pairs by one bilinear tap
//                            (sprite_above1x's DF_A1X_PAIRS arm)
//   3  sprite_a1x_quads_ps   the 2 x 2 blocks by one bilinear tap (the rc
//                            bench's form, rd_aa0_quads.c)
//   4  sprite_a1x_fixed_<SX>x<SY>_ps  the loads at fixed offsets over a
//                            window of A1XF_WX x A1XF_WY taps, the rows
//                            written out, the steps A1XF_SX x A1XF_SY
//                            constants (rd_aa0_fixed.c)
#define A1XF_LOADS 1
#define A1XF_PAIRS 2
#define A1XF_QUADS 3
#define A1XF_FIXED 4

// a box axis: gs_resample_axis's fields for kind GS_RS_BOX, the kind a
// constant
GsAxis a1x_box_axis(int c16, int step32)
{
    GsAxis a;
    a.bilinear = 1u;
    a.kind = GS_RS_BOX;
    a.c16 = c16;
    a.step32 = step32;
    a.first = gs_rs_box_lo(c16, step32) >> 5;
    a.count = gs_rs_count(GS_RS_BOX, c16, step32, 1u);
    return a;
}

#if ICO_A1X_FORM == A1XF_LOADS
uint4 a1x_form_box(GsAxis ax, GsAxis ay, uint divx, uint divy, int2 size)
{
    uint4 sum = uint4(0u, 0u, 0u, 0u);
    const int nx = min(ax.count, GS_RS_TAPS_MAX), ny = min(ay.count, GS_RS_TAPS_MAX);
    [loop] for (int j = 0; j < ny; j++)
    {
        uint4 row = uint4(0u, 0u, 0u, 0u);
        const int yj = ay.first + j;
        [loop] for (int i = 0; i < nx; i++)
        {
            row += gs_texa_load(g_texture, int2(ax.first + i, yj), size, g_mode.x) *
                   gs_resample_weight(ax, i);
        }
        sum += ((row * 16u + divx / 2u) / divx) * gs_resample_weight(ay, j);
    }
    return (sum + 8u * divy) / (16u * divy);
}
#elif ICO_A1X_FORM == A1XF_PAIRS
uint4 a1x_form_box(GsAxis ax, GsAxis ay, uint divx, uint divy, int2 size)
{
    uint4 sum = uint4(0u, 0u, 0u, 0u);
    const int nx = min(ax.count, GS_RS_TAPS_MAX), ny = min(ay.count, GS_RS_TAPS_MAX);
    [loop] for (int j = 0; j < ny; j++)
    {
        uint4 row = uint4(0u, 0u, 0u, 0u);
        const int yj = ay.first + j;
        [branch] if (yj >= 0 && yj < size.y)
        {
            const float v = (float(yj) + 0.5) / float(size.y);
            int i = 0;
            [loop] while (i < nx)
            {
                const int x = ax.first + i;
                const uint wi = gs_resample_weight(ax, i);
                if (i + 1 < nx && wi == 32u && gs_resample_weight(ax, i + 1) == 32u && x >= 0 &&
                    x + 1 < size.x) {
                    const float4 m = g_texture.SampleLevel(
                        g_sampler, float2(float(x + 1) / float(size.x), v), 0.0);
                    row += uint4(floor(saturate(m) * 510.0 + 0.5)) * 32u;
                    i += 2;
                } else {
                    row += gs_texa_load(g_texture, int2(x, yj), size, g_mode.x) * wi;
                    i += 1;
                }
            }
        }
        else
        {
            [loop] for (int i = 0; i < nx; i++)
            {
                row += gs_texa_load(g_texture, int2(ax.first + i, yj), size, g_mode.x) *
                       gs_resample_weight(ax, i);
            }
        }
        sum += ((row * 16u + divx / 2u) / divx) * gs_resample_weight(ay, j);
    }
    return (sum + 8u * divy) / (16u * divy);
}
#elif ICO_A1X_FORM == A1XF_QUADS
// a row of weight 32 summed with the next where both are inside: a 2 x 2
// whole-weight block by one bilinear tap at its centre corner (1020 times
// it the four's sum), an end column's two texels by one tap between the
// rows (510 times it), the rest loaded, the two rows rounded once; a row
// alone by the x pairs.  Within RD_A0Q_GATE_LEVELS (1) of the box
// (rd_aa0_quads.h, the CPU model rd_aa0_quads_test).
uint4 a1x_form_box(GsAxis ax, GsAxis ay, uint divx, uint divy, int2 size)
{
    const float2 inv = 1.0 / float2(size);
    const int nx = min(ax.count, GS_RS_TAPS_MAX), ny = min(ay.count, GS_RS_TAPS_MAX);
    uint4 sum = uint4(0u, 0u, 0u, 0u);
    int j = 0;
    [loop] while (j < ny)
    {
        const int y = ay.first + j;
        const uint wj = gs_resample_weight(ay, j);
        const bool two = j + 1 < ny && wj == 32u && gs_resample_weight(ay, j + 1) == 32u &&
                         y >= 0 && y + 1 < size.y;
        const bool inRow = y >= 0 && y < size.y;
        uint4 row = uint4(0u, 0u, 0u, 0u);
        int i = 0;
        [loop] while (i < nx)
        {
            const int x = ax.first + i;
            const uint wi = gs_resample_weight(ax, i);
            const bool pair = i + 1 < nx && wi == 32u && gs_resample_weight(ax, i + 1) == 32u &&
                              x >= 0 && x + 1 < size.x;
            if (two && pair) {
                const float4 m =
                    g_texture.SampleLevel(g_sampler, float2(float(x + 1), float(y + 1)) * inv, 0.0);
                row += uint4(floor(saturate(m) * 1020.0 + 0.5)) * 32u;
                i += 2;
            } else if (two && x >= 0 && x < size.x) {
                const float4 m = g_texture.SampleLevel(
                    g_sampler, float2(float(x) + 0.5, float(y + 1)) * inv, 0.0);
                row += uint4(floor(saturate(m) * 510.0 + 0.5)) * wi;
                i += 1;
            } else if (two) {
                row += (gs_texa_load(g_texture, int2(x, y), size, g_mode.x) +
                        gs_texa_load(g_texture, int2(x, y + 1), size, g_mode.x)) *
                       wi;
                i += 1;
            } else if (pair && inRow) {
                const float4 m = g_texture.SampleLevel(
                    g_sampler, float2(float(x + 1), float(y) + 0.5) * inv, 0.0);
                row += uint4(floor(saturate(m) * 510.0 + 0.5)) * 32u;
                i += 2;
            } else {
                row += gs_texa_load(g_texture, int2(x, y), size, g_mode.x) * wi;
                i += 1;
            }
        }
        sum += ((row * 16u + divx / 2u) / divx) * (two ? 32u : wj);
        j += two ? 2 : 1;
    }
    return (sum + 8u * divy) / (16u * divy);
}
#elif ICO_A1X_FORM == A1XF_FIXED
#if !defined(A1XF_SX) || !defined(A1XF_SY) || !defined(A1XF_WX) || !defined(A1XF_WY)
#error "a fixed-taps entry needs A1XF_SX, A1XF_SY, A1XF_WX and A1XF_WY"
#endif
// the window's base texel: offsets -A1XF_OX .. A1XF_WX - 1 - A1XF_OX across,
// -A1XF_OY .. A1XF_WY - 1 - A1XF_OY down, inside Vulkan's guaranteed -8 .. 7
#define A1XF_OX (A1XF_WX / 2)
#define A1XF_OY (A1XF_WY / 2)
// one tap at the immediate offset (DX, DY) from base, its x weight wx[K]
// (DXC's SPIR-V needs literal offsets, not unrolled loop counters)
#define A1X_TAP(DX, DY, K)                                                                         \
    row += uint4(floor(g_texture.Load(int3(base, 0), int2(DX, DY)) * 255.0 + 0.5)) * wx[K];
#define A1X_ROW_END(J) sum += ((row * 16u + A1XF_SX / 2u) / uint(A1XF_SX)) * wy[J];
#if A1XF_WX == 9
#define A1X_COLS(DY)                                                                               \
    A1X_TAP(-4, DY, 0)                                                                             \
    A1X_TAP(-3, DY, 1) A1X_TAP(-2, DY, 2) A1X_TAP(-1, DY, 3) A1X_TAP(0, DY, 4) A1X_TAP(1, DY, 5)   \
        A1X_TAP(2, DY, 6) A1X_TAP(3, DY, 7) A1X_TAP(4, DY, 8)
#elif A1XF_WX == 13
#define A1X_COLS(DY)                                                                               \
    A1X_TAP(-6, DY, 0)                                                                             \
    A1X_TAP(-5, DY, 1) A1X_TAP(-4, DY, 2) A1X_TAP(-3, DY, 3) A1X_TAP(-2, DY, 4) A1X_TAP(-1, DY, 5) \
        A1X_TAP(0, DY, 6) A1X_TAP(1, DY, 7) A1X_TAP(2, DY, 8) A1X_TAP(3, DY, 9) A1X_TAP(4, DY, 10) \
            A1X_TAP(5, DY, 11) A1X_TAP(6, DY, 12)
#else
#error "no column list for this A1XF_WX"
#endif
#define A1X_ROW(DY, J)                                                                             \
    {                                                                                              \
        uint4 row = uint4(0u, 0u, 0u, 0u);                                                         \
        A1X_COLS(DY)                                                                               \
        A1X_ROW_END(J)                                                                             \
    }
#if A1XF_WY == 8
#define A1X_ROWS                                                                                   \
    A1X_ROW(-4, 0)                                                                                 \
    A1X_ROW(-3, 1) A1X_ROW(-2, 2) A1X_ROW(-1, 3) A1X_ROW(0, 4) A1X_ROW(1, 5) A1X_ROW(2, 6)         \
        A1X_ROW(3, 7)
#elif A1XF_WY == 7
#define A1X_ROWS                                                                                   \
    A1X_ROW(-3, 0)                                                                                 \
    A1X_ROW(-2, 1) A1X_ROW(-1, 2) A1X_ROW(0, 3) A1X_ROW(1, 4) A1X_ROW(2, 5) A1X_ROW(3, 6)
#elif A1XF_WY == 6
#define A1X_ROWS                                                                                   \
    A1X_ROW(-3, 0) A1X_ROW(-2, 1) A1X_ROW(-1, 2) A1X_ROW(0, 3) A1X_ROW(1, 4) A1X_ROW(2, 5)
#else
#error "no row list for this A1XF_WY"
#endif

// texel t's weight in the clamped box [lo, hi) on an axis of n texels: its
// cell's overlap, the first texel's cell reaching to minus infinity and the
// last's to plus infinity (the taps a clamp sends to them: under both TEXA
// clamps the loads form adds each such tap at that texel with its own
// weight, and the weights of a texel's taps sum to this)
uint a1x_clamp_w(int lo, int hi, int t, int n)
{
    const int a = ICO_SELECT(t <= 0, -1073741824, 32 * t);
    const int b = ICO_SELECT(t >= n - 1, 1073741824, 32 * t + 32);
    return uint(max(0, min(hi, b) - max(lo, a)));
}

// The window holds every phase's box at these steps (the box's count at
// most A1XF_WX x A1XF_WY: rd_aa0_fixed_test), placed at the box's first
// texel or, where that would leave the texture, moved inside it (the clamp
// sends the box's taps past an edge to the edge texel, which the window then
// holds); each texel weighs its clamped overlap with the box and a texel
// outside the box 0.  So each row's sum is the loads form's, each row's
// rounding and the column's the same integers: the same bytes, at every
// fragment, through one body of loads at immediate offsets from one base.
uint4 a1x_form_box(GsAxis ax, GsAxis ay, uint divx, uint divy, int2 size)
{
    const int lox = gs_rs_box_lo(ax.c16, A1XF_SX), hix = lox + A1XF_SX;
    const int loy = gs_rs_box_lo(ay.c16, A1XF_SY), hiy = loy + A1XF_SY;
    const int2 first =
        clamp(int2(ax.first, ay.first), int2(0, 0), max(size - int2(A1XF_WX, A1XF_WY), int2(0, 0)));
    uint wx[A1XF_WX], wy[A1XF_WY];
    [unroll] for (int k = 0; k < A1XF_WX; k++)
    {
        wx[k] = a1x_clamp_w(lox, hix, first.x + k, size.x);
    }
    [unroll] for (int j = 0; j < A1XF_WY; j++)
    {
        wy[j] = a1x_clamp_w(loy, hiy, first.y + j, size.y);
    }
    const int2 base = first + int2(A1XF_OX, A1XF_OY);
    uint4 sum = uint4(0u, 0u, 0u, 0u);
    A1X_ROWS
    return (sum + 8u * uint(A1XF_SY)) / (16u * uint(A1XF_SY));
}
#else
#error "ICO_A1X_FORM is 1, 2, 3 or 4"
#endif

GS_PS_ATTR GS_PS_OUT sprite_a1x_form_ps(SpriteVSOut i)
{
    uint4 col = uint4(floor(i.col + 0.5));
    uint w, h;
    g_texture.GetDimensions(w, h);
    const int2 size = max(int2(int(w), int(h)), int2(1, 1));
    const float2 tc = i.uv * float2(size);
#if ICO_A1X_FORM == A1XF_FIXED
    const int sx = A1XF_SX, sy = A1XF_SY; // the CPU binds it at these steps alone
#else
    const uint steps = uint(g_scale.w);
    const int sx = int(steps >> 12), sy = int(steps & 4095u);
#endif
    const int2 c16 = int2(floor(tc * 16.0 + 0.5));
    const GsAxis ax = a1x_box_axis(c16.x, sx);
    const GsAxis ay = a1x_box_axis(c16.y, sy);
    const uint divx = uint(min(sx, GS_RS_BOX_MAX32)), divy = uint(min(sy, GS_RS_BOX_MAX32));
    const uint4 t = a1x_form_box(ax, ay, divx, divy, size);
    col = gs_texture_function(t, col, g_mode.x);
    if (gs_alpha_discard(g_mode.z, g_mode.w, col.a)) {
        GS_DISCARD;
    }
    GS_RETURN(col, i.pos);
}
#endif

// sprite_texa_ps: sprite_ps for a PSMCT24 or PSMCT16 texture
// (or a 24- or 16-bit CLUT) under a TEXA with AEM and a linear filter, which
// the planner (rd_pipeline.c rd__texa_per_texel) gives this entry: TEXA per
// texel before the bilinear weights, as the GS (gs_texa_texture). sprite_ps
// itself is unchanged.
GS_PS_ATTR GS_PS_OUT sprite_texa_ps(SpriteVSOut i)
{
    float3 st = float3(i.uv, 1.0);
    SPRITE_PLANE_ATTRS(i, i.col, st);
    i.uv = st.xy;
    if ((g_mode.x & DF_DATE) != 0u) {
        if (gs_date_discard(g_mode.x, GS_DATE_SNAP(g_dateSnap, int2(i.pos.xy)))) {
            GS_DISCARD;
        }
    }
    uint4 col = uint4(floor(i.col + 0.5));
    if ((g_mode.x & DF_TEXTURED) != 0u) {
        uint4 t = (g_mode.x & DF_GS_LOD) != 0u
                      ? gs_texa_texture_lod(g_texture, i.uv, 1.0, g_mode.x)
                      : gs_texa_texture(g_texture, g_sampler, i.uv, g_mode.x);
        col = gs_texture_function(t, col, g_mode.x);
    }
    if (gs_alpha_discard(g_mode.z, g_mode.w, col.a)) {
        GS_DISCARD;
    }
    GS_RETURN(col, i.pos);
}

// ------------------------------------------------------------------- PRIM.AA1

// sprite_ps's DATE, texture function and TEXA: the fragment's colour before
// the alpha test, or a discard (sprite_ps keeps its own copy).
uint4 sprite_colour(float4 pos, float4 vcol, float2 uv, float q)
{
    if ((g_mode.x & DF_DATE) != 0u) {
        if (gs_date_discard(g_mode.x, GS_DATE_SNAP(g_dateSnap, int2(pos.xy)))) {
            GS_DISCARD;
        }
    }
    uint4 col = uint4(floor(vcol + 0.5));
    if ((g_mode.x & DF_TEXTURED) != 0u) {
        uint4 t;
        if ((g_mode.x & DF_GS_LOD) != 0u &&
            (g_mode.x & (DF_TEXA_MAG_LINEAR | DF_TEXA_MIN_LINEAR)) != 0u) {
            // GS levels in the Original preset (rd_pipeline.c
            // rd__gs_filter_int): the GS's integer filter at its LOD
            t = gs_texa_texture_lod(g_texture, uv, q, g_mode.x);
        } else if (!sprite_above1x(uv, t)) {
            t = uint4(floor(gs_sample(g_texture, g_sampler, uv, q) * 255.0 + 0.5));
            t = gs_texa_expand(t, g_mode.y & 0xFFu, g_mode.y >> 8);
        }
        col = gs_texture_function(t, col, g_mode.x);
    }
    return col;
}

struct SpriteAa1VSIn {
    VK_LOC(0) uint2 xy : POSITION;
    VK_LOC(1) uint z : TEXCOORD1;
    VK_LOC(2) uint4 col : COLOR0;
    VK_LOC(3) float2 uv : TEXCOORD0;
    VK_LOC(4) float cov : TEXCOORD2;
    VK_LOC(5) uint2 v0 : TEXCOORD3;
    VK_LOC(6) uint d1 : TEXCOORD4;
    VK_LOC(7) uint d2 : TEXCOORD5;
    VK_LOC(8) uint flags : TEXCOORD6;
};

struct SpriteAa1VSOut {
    float4 pos : SV_Position;
    VK_LOC(0) float4 col : COLOR0;
    VK_LOC(1) float2 uv : TEXCOORD0;
    VK_LOC(2) noperspective float cov : TEXCOORD1;
    // the edge's clip: x v0 (X | Y << 16), y d1, z d2, w the flags
    VK_LOC(3) nointerpolation uint4 wedge : TEXCOORD2;
};

SpriteAa1VSOut sprite_aa1_vertex(SpriteAa1VSIn i)
{
    SpriteAa1VSOut o;
    o.pos = float4(gs_xy_to_ndc(i.xy), gs_depth(i.z), 1.0);
    o.col = float4(i.col);
    o.uv = gs_uv_norm(i.uv);
    o.cov = i.cov;
    o.wedge = uint4(i.v0.x | (i.v0.y << 16), i.d1, i.d2, i.flags);
    return o;
}

SpriteAa1VSOut sprite_aa1_ui_vs(SpriteAa1VSIn i)
{
    return sprite_aa1_vertex(i);
}

SpriteAa1VSOut sprite_aa1_world_vs(SpriteAa1VSIn i)
{
    return sprite_aa1_vertex(i);
}

// IcoSpriteAa1Vertex.flags (shader_consts.h ICO_AA1_*, the same values)
#define AA1_EDGE 3u   // the edge: 0 v0-v1, 1 v0-v2, 2 v1-v2 (the sorted vertices)
#define AA1_CW 4u     // the sorted triangle is clockwise: the functions negated
#define AA1_TL0 8u    // the top-left bias of edge v0-v1's function
#define AA1_TL1 16u   // of edge v2-v0's
#define AA1_TL2 32u   // of edge v1-v2's
#define AA1_CLIP 128u // the clip is on

// two int16 (x low, y high) of a d1 or d2
int2 aa1_unpack(uint v)
{
    return int2(asint(v << 16) >> 16, asint(v) >> 16);
}

// The pixel's sample point as a GS window coordinate in 12.4: the GS
// integer coordinate sits on the texel's centre (on a scaled target on its
// block's first texel: rd_replay.c rd__frame_group_ex, g_origin.zw), so at
// 1x it is XYOFFSET + 16 k exactly; above 1x the texel's own point, rounded
// to the 1/16 grid.  A Full pixel target's left-out texels are added
// (g_vpo.z, as fx_sprite_ps has them).
int2 aa1_pixel_xy(float4 pos)
{
    const float2 ts = float2(g_z.y > 0.0 ? g_z.y : 1.0, g_z.z > 0.0 ? g_z.z : 1.0);
    float2 fp = pos.xy + float2(g_vpo.z, 0.0);
    [branch] if (ts.x != 1.0 || ts.y != 1.0)
    {
        fp = fp / ts;
    }
    precise float2 gs = (g_origin.xy - g_origin.zw + fp) * 16.0;
    return int2(round(gs));
}

// PCSX2's rule for a triangle's edge pixel (GSRasterizer.cpp DrawTriangle,
// DrawEdgeTriangle): kept only where the triangle's other two edge
// functions are above 0 (integer, 12.4, made positive inside, plus 1 on a
// top-left edge) and inside the edge's box, x floor(min x) .. ceil(max x)
// and y ceil(min y - 1) .. floor(max y + 1) in GS pixels, which on the
// sample points' 1/16 grid are X > min - 16, X < max + 16, Y >= min - 16,
// Y <= max + 16.  w: SpriteAa1VSOut.wedge.  The products stay in 32 bits
// for a triangle within ICO_AA1_CLIP_EXTENT (rd_replay_aa1.inc) and a point
// in the box; outside it they may wrap, and the box discards it anyway.
bool aa1_wedge_keep(float4 pos, uint4 w)
{
    const int2 p = aa1_pixel_xy(pos) - int2(int(w.x & 0xFFFFu), int(w.x >> 16));
    const int2 b = aa1_unpack(w.y);
    const int2 c = aa1_unpack(w.z);
    const uint f = w.w;
    int e01 = b.y * p.x - b.x * p.y;
    int e20 = c.x * (p.y - c.y) - c.y * (p.x - c.x);
    int e12 = (c.y - b.y) * (p.x - b.x) - (c.x - b.x) * (p.y - b.y);
    if ((f & AA1_CW) != 0u) {
        e01 = -e01;
        e20 = -e20;
        e12 = -e12;
    }
    e01 += (f & AA1_TL0) != 0u ? 1 : 0;
    e20 += (f & AA1_TL1) != 0u ? 1 : 0;
    e12 += (f & AA1_TL2) != 0u ? 1 : 0;
    const uint k = f & AA1_EDGE;
    const int ea = k == 0u ? e20 : (k == 1u ? e12 : e01);
    const int eb = k == 0u ? e12 : (k == 1u ? e01 : e20);
    // the edge's ends, relative to v0: v0-v1, v0-v2, v1-v2
    int2 a0 = int2(0, 0);
    int2 a1 = c;
    if (k == 2u) {
        a0 = b;
    }
    if (k == 0u) {
        a1 = b;
    }
    const int2 lo = min(a0, a1);
    const int2 hi = max(a0, a1);
    const bool box = p.x > lo.x - 16 && p.x < hi.x + 16 && p.y >= lo.y - 16 && p.y <= hi.y + 16;
    return box && ea > 0 && eb > 0;
}

// The coverage alpha: a = the coverage on the
// 0x80 scale for an edge pixel (16-bit coverage >> 9, so 0..0x7F), 0x80 for
// an interior one. With PRIM.ABE 0 (DF_AA1_FULL) a replaces the fragment's
// alpha; with ABE 1 it replaces it only where that alpha is exactly 0x80.
// This happens before the alpha test, and the alpha that results is the
// blend's As and the alpha written.  A triangle's edge pixel the GS does
// not draw (aa1_wedge_keep) is discarded: the fringe is drawn longer than
// its edge and cut here, exactly.  Under DATE each primitive is two draws
// (rd_replay_aa1.inc aa1DateDraw): DF_AA1_MSB_SET keeps the fragments
// whose written alpha has its MSB set, DF_AA1_MSB_CLEAR those whose MSB is
// clear, and the draw's stencil keeps or changes DATE's bit to match.
GS_PS_ATTR GS_PS_OUT sprite_aa1_ps(SpriteAa1VSOut i)
{
    uint4 col = sprite_colour(i.pos, i.col, i.uv, 1.0);
    uint a = 0x80u;
    if (i.cov < 1.5) {
        if ((i.wedge.w & AA1_CLIP) != 0u && !aa1_wedge_keep(i.pos, i.wedge)) {
            GS_DISCARD;
        }
        a = uint(floor(saturate(i.cov) * 65535.0)) >> 9;
    }
    if ((g_mode.x & DF_AA1_FULL) != 0u || col.a == 0x80u) {
        col.a = a;
    }
    if (gs_alpha_discard(g_mode.z, g_mode.w, col.a)) {
        GS_DISCARD;
    }
    const bool msb = (col.a & 0x80u) != 0u || (g_mode.x & DF_FBA) != 0u;
    if (((g_mode.x & DF_AA1_MSB_SET) != 0u && !msb) ||
        ((g_mode.x & DF_AA1_MSB_CLEAR) != 0u && msb)) {
        GS_DISCARD;
    }
    GS_RETURN(col, i.pos);
}

// ------------------------------------------------------------ perspective STQ

// The vertex of sprite_stq_*_vs (IcoSpriteStqVertex, 24 bytes) adds
//   loc 4  RHI_VTX_F32x1   Q
// to the four of SpriteVSIn; loc 3 holds S and T in texels of t1 (times the
// texture size, not divided by Q). The GS interpolates S, T and Q in screen
// space and divides per pixel: the vertex shader passes (s, t, q) without
// perspective, sprite_stq_ps divides. Colour stays screen-space linear as
// everywhere. Drawn only for the screen prims whose Q is not 1; every other prim keeps sprite_ps.
struct SpriteStqVSIn {
    VK_LOC(0) uint2 xy : POSITION;
    VK_LOC(1) uint z : TEXCOORD1;
    VK_LOC(2) uint4 col : COLOR0;
    VK_LOC(3) float2 uv : TEXCOORD0;
    VK_LOC(4) float q : TEXCOORD2;
};

struct SpriteStqVSOut {
    float4 pos : SV_Position;
    VK_LOC(0) float4 col : COLOR0;
    VK_LOC(1) noperspective float3 stq : TEXCOORD0; // s, t normalised, q
    SPRITE_PLANES
};

SpriteStqVSOut sprite_stq_vertex(SpriteStqVSIn i)
{
    SpriteStqVSOut o;
    o.pos = float4(gs_xy_to_ndc(i.xy), gs_depth(i.z), 1.0);
    o.col = float4(i.col);
    o.stq = gs_stq_norm(i.uv, i.q);
#ifdef ICO_SPRITE_PLANES
    o.p0 = o.p1 = o.p2 = o.p3 = o.p4 = o.p5 = float4(0.0, 0.0, 0.0, 0.0);
#endif
    return o;
}

#ifdef ICO_SPRITE_PLANES
// sprite_stq_vertex with the triangle's planes (IcoSpritePlaneVertex)
SpriteStqVSOut sprite_stq_plane_vertex(SpritePlaneVSIn i)
{
    SpriteStqVSOut o;
    o.pos = float4(gs_xy_to_ndc(i.xy), gs_depth(i.z), 1.0);
    o.col = float4(i.col);
    o.stq = gs_stq_norm(i.uv, i.q);
    sprite_planes(i, o.p0, o.p1, o.p2, o.p3, o.p4, o.p5);
    return o;
}

SpriteStqVSOut sprite_stq_plane_ui_vs(SpritePlaneVSIn i)
{
    return sprite_stq_plane_vertex(i);
}

SpriteStqVSOut sprite_stq_plane_world_vs(SpritePlaneVSIn i)
{
    return sprite_stq_plane_vertex(i);
}
#endif

SpriteStqVSOut sprite_stq_ui_vs(SpriteStqVSIn i)
{
    return sprite_stq_vertex(i);
}

SpriteStqVSOut sprite_stq_world_vs(SpriteStqVSIn i)
{
    return sprite_stq_vertex(i);
}

GS_PS_ATTR GS_PS_OUT sprite_stq_ps(SpriteStqVSOut i)
{
    SPRITE_PLANE_ATTRS(i, i.col, i.stq);
    uint4 col = sprite_colour(i.pos, i.col, i.stq.xy / i.stq.z, i.stq.z);
    if (gs_alpha_discard(g_mode.z, g_mode.w, col.a)) {
        GS_DISCARD;
    }
    GS_RETURN(col, i.pos);
}

// date_snap_ps: the bound target's alpha MSB into the R8 DATE
// snapshot, pixel for pixel (t1 is the target, read with Load; viewport =
// the target's size). Drawn with blit_vs.
struct DateSnapIn {
    float4 pos : SV_Position;
};

float date_snap_ps(DateSnapIn i) : SV_Target0
{
    float a = g_texture.Load(int3(int2(i.pos.xy), 0)).a;
    return a * 255.0 >= 127.5 ? 1.0 : 0.0;
}

// DATE through the stencil (rd_replay_tiler.c rd__replay_date_take: a DATE draw's
// destination alpha test without the R8 snapshot, inside the draw's own
// pass; RD_DATE_STENCIL_BIT). Both drawn with blit_vs over the area the
// draw can touch (the scissor), colour mask 0, the scene depth bound with
// its test ALWAYS and no write:
//   date_clear_ps    no output and no read: the pipeline's stencil
//                    (RD_STENCIL_DATE_CLEAR) writes 0 into bit 6 over the
//                    area
//   date_stencil_ps  the colour attachment read as an input attachment
//                    (Vulkan local read, after the colour barrier): the
//                    fragment is kept where the alpha's MSB is set, as
//                    date_snap_ps writes 1 into the snapshot, and the
//                    pipeline's stencil (RD_STENCIL_DATE_SET) writes 1 into
//                    bit 6 there. Group 2 rd's layoutLocal (t1 the input
//                    attachment). Its DXIL reads t1 as a texture (never
//                    used: D3D12 has no local read). Built with
//                    ICO_DATE_STENCIL=1 (the other entries keep no input
//                    attachment).
// The DATE draw then tests bit 6 (RD_STENCIL_DATE_TEST0 / TEST1 for DATM 0
// / 1) with DF_DATE off, so it sees the alpha as it was before its first
// primitive, as the snapshot did.
void date_clear_ps(DateSnapIn i) {}

// built with ICO_DATE_STENCIL=1 alone: the input attachment's declaration
// adds the InputAttachment capability to every entry of the file
#if defined(ICO_DATE_STENCIL) && defined(__spirv__)
[[vk::input_attachment_index(0)]] SubpassInput<float4> g_dateIn : ICO_REG(t1, 2);
#define DATE_LOCAL_READ 1
#endif

void date_stencil_ps(DateSnapIn i)
{
#ifdef DATE_LOCAL_READ
    float a = g_dateIn.SubpassLoad().a;
#else
    float a = g_texture.Load(int3(int2(i.pos.xy), 0)).a;
#endif
    if (!(a * 255.0 >= 127.5)) {
        discard;
    }
}
