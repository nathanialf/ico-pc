// shadow_count_straight.hlsl: the shadow count in one draw by a fixed window
// of stencil gathers (port/render/rd_count_straight.c says what, why and why
// exact; docs/port/WORK_BUFFERS.md, "The shadow count by a fixed window").
//
// shadow_count_ps (blit.hlsl) averages, at each GS pixel of the count, the
// count's table texels of the stencil texels its box [p f - z, (p + 1) f - z)
// covers, each weighted by its overlap: two loops over the box's rows and
// columns (its gathers in pairs of rows), a branch a texel (m != 0) and one
// more a run of equal m (the table texel held).  This entry adds the same
// terms in the same order (row by row, each row left to right) over a fixed
// window of SCS_N x SCS_N texels from the box's first texel: its stencil by
// gathers at constant offsets from one corner (each the corner four texels
// share, half a texel from any other footprint, as shadow_count_gather), every
// term's weight its overlap where the texel is inside the box and +0.0 where
// it is not, every term's table texel loaded (a texel whose m is 0 loads the
// table's texel 0, (0, 0, 0, 0)).  A term of +0.0 leaves the sum as it is
// (sum starts at +0.0 and never goes negative; v * w with v and w finite and
// one of them +0.0 is +0.0, fused or not), so the sum is the reference's.  No
// loop, no branch.  The CPU takes a count only where the box fits the window
// (rd__count_straight_why: SCS_N at least floor(f) + 2 on both axes, which no
// box of f texels exceeds), the gathers are the count's form (not the loads),
// and the stencil is in the view's red channel.
//   shadow_count_straight3_ps  SCS_N=3: a scale up to 1.99 (2 x 2 gathers)
//   shadow_count_straight4_ps  SCS_N=4: up to 2.99 (2 x 2 gathers)
//   shadow_count_straight5_ps  SCS_N=5: up to 3.99 (3 x 3 gathers; the Pixel
//                              4 XL's 3.73 x 3.21 and 3.73 x 2.87)
//   shadow_count_straight6_ps  SCS_N=6: up to 4.99 (3 x 3 gathers; the
//                              PowerVR phone's 4.62)
#ifndef SCS_N
#error "shadow_count_straight.hlsl: SCS_N is 3, 4, 5 or 6"
#endif
#include "blit.hlsl"

#if SCS_N <= 4
#define SCS_G 2
#else
#define SCS_G 3
#endif

// the gather at the corner (first.x + 2 I + 1, first.y + 2 J + 1): its four
// texels into m (Gather's order: x (x, y + 1), y (x + 1, y + 1), z (x + 1,
// y), w (x, y)), the stencil's bits 0-5 (RD_SHADOW_STENCIL_MASK)
#define SCS_GATHER(I, J)                                                                           \
    {                                                                                              \
        uint4 g = g_shadowStencil.GatherRed(g_sampler, uv, int2(2 * I, 2 * J)) & 0x3Fu;            \
        m[2 * J][2 * I] = g.w;                                                                     \
        m[2 * J][2 * I + 1] = g.z;                                                                 \
        m[2 * J + 1][2 * I] = g.x;                                                                 \
        m[2 * J + 1][2 * I + 1] = g.y;                                                                 \
    }

float4 shadow_count_straight_ps(BlitVSOut i) : SV_Target0
{
    // shadow_count_ps's box, the same statements
    float2 lo = floor(i.pos.xy) * g_param.xy - float2(g_scale.z, 0.0);
    float2 hi = lo + g_param.xy;
    int2 first = max(int2(floor(lo)), int2(0, 0));
    int2 last = min(min(int2(ceil(hi)), int2(g_param.zw)), first + BLIT_SPAN_MAX);
    uint w, h;
    g_shadowStencil.GetDimensions(w, h);
    float2 inv = 1.0 / float2(float(w), float(h));
    float2 uv = float2(float(first.x + 1), float(first.y + 1)) * inv;
    uint m[2 * SCS_G][2 * SCS_G];
    SCS_GATHER(0, 0)
    SCS_GATHER(1, 0)
    SCS_GATHER(0, 1)
    SCS_GATHER(1, 1)
#if SCS_G == 3
    SCS_GATHER(2, 0)
    SCS_GATHER(2, 1)
    SCS_GATHER(0, 2)
    SCS_GATHER(1, 2)
    SCS_GATHER(2, 2)
#endif
    // each column's and row's weight: shadow_count_ps's expression inside the
    // box, +0.0 past its last texel (a select, not a branch)
    float wx[SCS_N], wy[SCS_N];
    [unroll] for (int k = 0; k < SCS_N; k++) {
        const int x = first.x + k, y = first.y + k;
        const float ox = min(hi.x, float(x + 1)) - max(lo.x, float(x));
        const float oy = min(hi.y, float(y + 1)) - max(lo.y, float(y));
        wx[k] = ICO_SELECT(x < last.x, ox, 0.0);
        wy[k] = ICO_SELECT(y < last.y, oy, 0.0);
    }
    float4 sum = float4(0.0, 0.0, 0.0, 0.0);
    [unroll] for (int r = 0; r < SCS_N; r++) {
        [unroll] for (int c = 0; c < SCS_N; c++) {
            float4 v = g_shadowTable.Load(int3(int(m[r][c]), 0, 0));
            sum += v * (wx[c] * wy[r]);
        }
    }
    return sum / (g_param.x * g_param.y);
}
