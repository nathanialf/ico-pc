// sheet_fold.hlsl: the fold of a run of stacked additive sheets into one draw (port/render/
// rd_sheet_fold_draw.h; docs/port/RENDER_PERF_3.md, "The boat's stacked sheets folded").
//
// One draw (the SPLIT forms: a draw a region) over the run's union box behind fx_rect_vs (a fullscreen triangle, the scissor the
// box), blended ONE / ONE onto SCENE inside the fog's read-only depth pass.  t1 the run's
// texture through s1, t2 SCENE's depth (read-only), t3 the layer table (RGBA32_UINT, Load
// only; its tile mask read by the S19_BOX_TILE form alone).  The form in g_mode.w
// (rd_sheet_fold_draw.h RD_SFD_FORM_*): 1 the lean form (a loop), 2 to 8 the loop-free forms.
//
// The lean form: every layer's constants in the draw's block after DrawCB's words (g_sfL,
// SF_LVEC words of four a layer, rd_sheet_fold_draw.c rd_sfd_lean lays them out): word 0 (GS
// Z, FIX | depth test << 8 | DECAL << 12, the anchor's X and Y bits), 1 (S/Q from the anchor:
// a0, gx, gy; the layer's level of detail), 2 (T/Q: a0, gx, gy), 3 the outline's GS box, 4 to
// 6 the colour's plane (R a0 gx gy, G a0 gx gy, B a0 gx gy; word 2's w and word 6's yzw two
// corners where the outline's answer is turned, NaN for none), 7 to 14 the outline's edges (A,
// B, C, bit 0 the top-left rule, bit 1 the edge's group goes on: the corner after it is
// reflex, the region there the union of the two half-planes).  The layers walked in order
// (a loop uniform over the draw); a layer whose box the pixel's 2 x 2 quad nears (its first
// texel within two texels up and left of the box: g_uvRect.xy) takes one implicit tap of t1
// through the members' sampler in the quad's uniform flow (the device's own level and filter,
// as the members' taps), and adds its term where the pixel is live: inside the box, the depth
// test (gs_depth of its one GS Z against SCENE's) and the outline; the colour's integer
// (vu_col_int), MODULATE (or DECAL), the GS's premultiplied term min(floor(Cs FIX / 128), 255)
// (vu_dual_out_f DF_PREMUL), summed; the sum clamped once (rd_sheet_fold.h: the members'
// integer terms added one by one under COLCLAMP give the same bytes).  The texture reads:
// SCENE's depth once and a tap a layer near the quad; no table read.
//
// The loop-free forms (g_mode.w, rd_sheet_fold_draw.h RD_SFD_FORM_*): each layer one weight,
// inside its box x its depth test x its outline (or its box alone), every compare a select and
// no branch on the pixel, its tap always taken (an implicit Sample in uniform flow, or
// SampleLevel at the layer's level), its term times the weight.  The layers' indices literals
// (the loops [unroll]ed: constant offsets into the block).
//   SPLIT (the default): the run drawn as a few draws by screen region (the CPU's partition,
//     rd_sfd_split), each with its own K <= 8 layers in slots 0..K-1 (g_mode.x); slot j taken
//     behind a branch on j < K, uniform over the draw.
//   SPLIT32: SPLIT at 32 rectangles (more draws, fewer layers a region).
//   SPLIT8: the same with all 8 slots evaluated (a slot past K a zero layer, weight 0).
//   S19: one draw, SF_K layers straight (a run of fewer padded with zero layers).
//   S19_BRANCH: one draw, SF_K layers unrolled with the lean form's branches (the indices
//     literals, the branches kept).
//   S19_BOX: S19 with the outline the layer's box (wrong in the picture where a sheet's outline
//     is not its box).
//   S19_BOX_TILE: S19_BOX times the layer's bit in the tile mask of t3 (one Load a fragment).
//   S19_BOX_LEVEL: S19_BOX with each tap SampleLevel at the layer's level.
// A pixel's GS position from its texel as the VU pixel side places the planes' corners
// (common.hlsli gs_texel_offset, gs_plane_offset, run backwards).  The output's alpha 0:
// SCENE's alpha under the run is written again before any read (the unit's plan holds the
// proof).
#define ICO_FX_FRAME 1
#define SF_LVEC 15u
#define ICO_DRAWCB_TAIL uint4 g_sfL[32u * SF_LVEC];
#include "fx_sprite.hlsl"

Texture2D<uint4> g_fold : ICO_REG(t3, 2);

// the forms (rd_sheet_fold_draw.h RD_SFD_FORM_*) and the straight forms' layer count
#define SF_LEAN 1u
#define SF_SPLIT 2u
#define SF_SPLIT8 3u
#define SF_S19 4u
#define SF_S19_BRANCH 5u
#define SF_S19_BOX 6u
#define SF_S19_BOX_TILE 7u
#define SF_S19_BOX_LEVEL 8u
#define SF_SPLIT32 9u
#define SF_K 19u
#define SF_SLOTS 8u
// straight-line code written out by the preprocessor (DXC's SPIR-V keeps an [unroll]ed loop as a
// loop with an unroll hint, its index a variable): M(i) for each literal i
#define SF_REP8(M) M(0u) M(1u) M(2u) M(3u) M(4u) M(5u) M(6u) M(7u)
#define SF_REP19(M) \
    SF_REP8(M) M(8u) M(9u) M(10u) M(11u) M(12u) M(13u) M(14u) M(15u) M(16u) M(17u) M(18u)

// a lean layer's outline at dg: its edges' half-planes, a group's (edges joined at a reflex
// corner) united, the groups intersected, the answer turned at the (up to two) corners where
// the triangles' union answers otherwise (rd_sfd_lean_inside on the CPU)
bool sf_outline(uint b, float2 dg)
{
    const float4 t0 = asfloat(g_sfL[b + 6u]);
    const bool turn = (dg.x == asfloat(g_sfL[b + 2u].w) && dg.y == t0.y) ||
                      (dg.x == t0.z && dg.y == t0.w);
    bool inside = true;
    bool grp = false;
    [unroll] for (uint j = 0u; j < 8u; j++) {
        const uint4 e = g_sfL[b + 7u + j];
        precise float a = asfloat(e.x) * dg.x + asfloat(e.y) * dg.y + asfloat(e.z);
        grp = grp || a > 0.0 || (a == 0.0 && (e.w & 1u) != 0u);
        if ((e.w & 2u) == 0u) {
            inside = inside && grp;
            grp = false;
        }
    }
    return inside != turn;
}

// the layer's depth test (GS ZTST: 1 ALWAYS, 2 GEQUAL, 3 GREATER) of its one Z against d
bool sf_depth(uint flags, uint zi, float d)
{
    const uint ztst = (flags >> 8) & 3u;
    const float z = gs_depth(zi);
    return !((ztst == 2u && !(z >= d)) || (ztst == 3u && !(z > d)) || ztst == 0u);
}

// the texel's integer
float3 sf_texel(float4 s)
{
    return max(floor(s.rgb * 255.0 + 0.5), 0.0);
}

// one layer's premultiplied term from its texel t and colour cs (flags: FIX, DECAL)
float3 sf_term(float3 t, float3 cs, uint flags)
{
    const float3 col = max(floor(cs + 0.5), 0.0);
    const float3 m = (flags & 0x1000u) != 0u ? t : min(floor(t * col * (1.0 / 128.0)), 255.0);
    return min(floor(m * float(flags & 0xFFu) * (1.0 / 128.0)), 255.0);
}

// the lean layer's colour and UV at dg
float3 sf_colour(uint b, float2 dg)
{
    const float4 c0 = asfloat(g_sfL[b + 4u]);
    const float4 c1 = asfloat(g_sfL[b + 5u]);
    const float4 c2 = asfloat(g_sfL[b + 6u]);
    precise float r = c0.x + c0.y * dg.x + c0.z * dg.y;
    precise float g = c0.w + c1.x * dg.x + c1.y * dg.y;
    precise float bl = c1.z + c1.w * dg.x + c2.x * dg.y;
    return float3(r, g, bl);
}

float2 sf_uv(uint b, float2 dg)
{
    const float4 mu = asfloat(g_sfL[b + 1u]);
    const float4 mv = asfloat(g_sfL[b + 2u]);
    precise float u = mu.x + mu.y * dg.x + mu.z * dg.y;
    precise float v = mv.x + mv.y * dg.x + mv.z * dg.y;
    return float2(u, v);
}

// a lean layer's outline at dg as a weight (sf_outline's answer in float arithmetic: no branch
// and no select on the pixel; the group's end from the edge's bit)
float sf_outline_w(uint b, float2 dg)
{
    const float4 t0 = asfloat(g_sfL[b + 6u]);
    const float turn = min(float(dg.x == asfloat(g_sfL[b + 2u].w)) * float(dg.y == t0.y) +
                               float(dg.x == t0.z) * float(dg.y == t0.w),
                           1.0);
    float inside = 1.0;
    float grp = 0.0;
#define SF_EDGE(j) \
    { \
        const uint4 e = g_sfL[b + 7u + j]; \
        precise float a = asfloat(e.x) * dg.x + asfloat(e.y) * dg.y + asfloat(e.z); \
        grp = max(grp, float(a > 0.0) + float(a == 0.0) * float(e.w & 1u)); \
        const float end = 1.0 - float((e.w >> 1) & 1u); \
        inside *= 1.0 - end + end * grp; \
        grp *= 1.0 - end; \
    }
    SF_REP8(SF_EDGE)
#undef SF_EDGE
    return inside + turn * (1.0 - 2.0 * inside);
}

// the layer's depth test as a weight (sf_depth in float arithmetic: the test's kind uniform)
float sf_depth_w(uint flags, uint zi, float d)
{
    const uint ztst = (flags >> 8) & 3u;
    const float z = gs_depth(zi);
    return float(ztst == 1u) + float(ztst == 2u) * float(z >= d) + float(ztst == 3u) * float(z > d);
}

// one layer of a loop-free form at block offset b (a literal once unrolled): its term times its
// weight, the box (box), the depth test, the outline (outl, else the box alone) and the extra
// weight w (the tile mask's bit), the tap always taken (implicit, or SampleLevel where level)
float3 sf_static(uint b, float2 gp, float d, bool outl, bool level, float w)
{
    const uint4 h = g_sfL[b];
    const float4 box = asfloat(g_sfL[b + 3u]);
    precise float2 dg = gp - asfloat(h.zw);
    const float inBox = float(gp.x >= box.x) * float(gp.y >= box.y) * float(gp.x <= box.z) *
                        float(gp.y <= box.w);
    float wt = inBox * sf_depth_w(h.y, h.x, d) * w;
    if (outl) { // a literal at every call: no branch in the module
        wt *= sf_outline_w(b, dg);
    }
    const float2 uv = sf_uv(b, dg);
    float4 s;
    if (level) { // a literal at every call
        s = g_texture.SampleLevel(g_sampler, uv, asfloat(g_sfL[b + 1u].w));
    } else {
        s = g_texture.Sample(g_sampler, uv);
    }
    return sf_term(sf_texel(s), sf_colour(b, dg), h.y) * wt;
}

// one layer of the lean form's body at b (its branches): the tap where the quad nears the box,
// the term where live
float3 sf_lean_layer(uint b, float2 gp, float2 gq, float d)
{
    float3 sum = float3(0.0, 0.0, 0.0);
    const uint4 h = g_sfL[b];
    const float4 box = asfloat(g_sfL[b + 3u]);
    [branch] if (!(gq.x < box.x - g_uvRect.x || gq.y < box.y - g_uvRect.y || gq.x > box.z ||
                   gq.y > box.w)) {
        precise float2 dg = gp - asfloat(h.zw);
        const bool live = !(gp.x < box.x || gp.y < box.y || gp.x > box.z || gp.y > box.w) &&
                          sf_depth(h.y, h.x, d) && sf_outline(b, dg);
        const float3 t = sf_texel(g_texture.Sample(g_sampler, sf_uv(b, dg)));
        [branch] if (live) {
            sum = sf_term(t, sf_colour(b, dg), h.y);
        }
    }
    return sum;
}

float4 sheet_fold_ps(float4 pos : SV_Position) : SV_Target0
{
    const uint n = min(g_mode.x, 32u);
    const uint form = g_mode.w;
    const float d = g_dest.Load(int3(int2(pos.xy), 0)).r;
    // the texel's GS position (gs_texel_offset's inverse); the same for its 2 x 2 quad's first
    // texel (the implicit tap's and the table's quad-uniform choices)
    precise float2 ct = g_target.xy * g_vp.zw * 0.5 - float2(g_vpo.z, 0.0);
    precise float2 c = g_origin.xy + g_target.xy * 0.5;
    precise float2 gp = ((pos.xy - ct - g_jitter.xy) - g_frame.w) / g_vp.zw + c;
    precise float2 gq =
        ((floor(pos.xy * 0.5) * 2.0 + 0.5 - ct - g_jitter.xy) - g_frame.w) / g_vp.zw + c;
    float3 sum = float3(0.0, 0.0, 0.0);
    if (form == SF_SPLIT || form == SF_SPLIT32) {
#define SF_L(j) \
    [branch] if (j < n) { sum += sf_static(j * SF_LVEC, gp, d, true, false, 1.0); }
        SF_REP8(SF_L)
#undef SF_L
    } else if (form == SF_SPLIT8) {
#define SF_L(j) sum += sf_static(j * SF_LVEC, gp, d, true, false, 1.0);
        SF_REP8(SF_L)
#undef SF_L
    } else if (form == SF_S19) {
#define SF_L(l) sum += sf_static(l * SF_LVEC, gp, d, true, false, 1.0);
        SF_REP19(SF_L)
#undef SF_L
    } else if (form == SF_S19_BRANCH) {
#define SF_L(l) \
    [branch] if (l < n) { sum += sf_lean_layer(l * SF_LVEC, gp, gq, d); }
        SF_REP19(SF_L)
#undef SF_L
    } else if (form == SF_S19_BOX) {
#define SF_L(l) sum += sf_static(l * SF_LVEC, gp, d, false, false, 1.0);
        SF_REP19(SF_L)
#undef SF_L
    } else if (form == SF_S19_BOX_TILE) {
        // the tile of the mask's grid the pixel lies in (the mask's boxes widened up and left,
        // so the pixel's own tile names every layer whose box holds it); none outside the grid
        const float2 tf = floor((gp - g_param.xy) * g_param.z);
        const bool inGrid =
            tf.x >= 0.0 && tf.y >= 0.0 && tf.x < float(g_mode.y) && tf.y < g_param.w;
        const int2 tc = int2(clamp(tf, float2(0.0, 0.0), float2(float(g_mode.y), g_param.w) - 1.0));
        const uint mask = inGrid ? g_fold.Load(int3(tc.x, int(g_mode.z) + tc.y, 0)).x : 0u;
#define SF_L(l) sum += sf_static(l * SF_LVEC, gp, d, false, false, float((mask >> l) & 1u));
        SF_REP19(SF_L)
#undef SF_L
    } else if (form == SF_S19_BOX_LEVEL) {
#define SF_L(l) sum += sf_static(l * SF_LVEC, gp, d, false, true, 1.0);
        SF_REP19(SF_L)
#undef SF_L
    } else {
        // the lean form: the loop over the layers
        for (uint l = 0u; l < n; l++) {
            sum += sf_lean_layer(l * SF_LVEC, gp, gq, d);
        }
    }
    return float4(min(sum, 255.0) * (1.0 / 255.0), 0.0);
}
