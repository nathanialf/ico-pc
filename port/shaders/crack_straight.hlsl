// crack_straight.hlsl: the crack fill's straight-line entries
// (port/render/rd_crack_straight.c; docs/port/RENDER_PERF_2.md, "Straight-line
// entries"): crack_fill_ps (blit.hlsl, crack_test.hlsli crack_at) for one
// reach a module, every depth read a Load at a constant offset from the
// texel, no position test, no per-draw branch, no discard.  One branch is
// left: the early leave (a texel with no texel in front of it near enough
// on either axis is no crack and takes its own snapshot texel), decided by
// the texel's own depth and its nearest neighbours; on the Pixel 4 XL that
// leave measured as a win over reading every tap (the rc bench's "early
// leave off" row: +1.7 to +2.9 ms), since most texels are no crack.
//
//   crack_straight_22_ps  (CRACK_STRAIGHT_RX=2 CRACK_STRAIGHT_RY=2) the reach
//       2 x 2: a scale of 2 to 4 on both axes (the Pixel 4 XL's SCENE over a
//       frame 640 GS pixels wide, 3.75 x 3.214)
//   crack_straight_32_ps  (CRACK_STRAIGHT_RX=3 CRACK_STRAIGHT_RY=2) the reach
//       3 x 2: above 4 across, 2 to 4 down (the same SCENE over a frame 512
//       GS pixels wide, 5.938 x 2.512: the opening's logo and the title)
//
// What the CPU admits (rd_crack_straight.c rd__crack_straight_entry):
// crack_fill_ps's own key (the fill's pass, no depth attachment), the
// DrawCB's reach (g_param.xy) the module's, the texel at its own column
// (g_param.w 0), and the mode COPY with EARLY (g_mode.x bits 0 and 2: the
// swap, every texel written; the early leave proven the same verdict by
// crack_test.hlsli and by the fill shader's own start-up self-test).
// KEEP_A (bit 1) is read as a select.  GATHER (bit 3) gives the same
// verdict as the loads here (it is the same four depths).  The CPU draws
// this entry over the texels R + 1 or more from every edge on each axis
// (R the reach on that axis): there every tap crack_at reads (the run's
// ends at most R away and the texel beyond each end) lies inside the depth,
// where crack_depth is the Load itself; the edges by crack_fill_ps under
// scissors in the same pass.
//
// The statements are crack_at's, in its order, each loop unrolled with the
// reach a constant and each short-circuit test made a product of 0s and 1s,
// so the same depths give the same verdict and the same end: a start-up
// self-test compares the split with crack_fill_ps whole, byte for byte
// (rd__crack_straight_selftest).
#if !defined(CRACK_STRAIGHT_RX) || !defined(CRACK_STRAIGHT_RY)
#error "crack_straight.hlsl: CRACK_STRAIGHT_RX and CRACK_STRAIGHT_RY (each 2 or 3)"
#endif
#if CRACK_STRAIGHT_RX < 2 || CRACK_STRAIGHT_RX > 3 || CRACK_STRAIGHT_RY < 2 ||                    \
    CRACK_STRAIGHT_RY > 3
#error "crack_straight.hlsl: a reach of 2 or 3 on each axis"
#endif
#include "blit.hlsl"

// a select of two values, both evaluated (HLSL 2021's ?: short-circuits and
// becomes a branch; 2018's, the D3D11 build's and FXC's, is a select)
#if defined(__HLSL_VERSION) && __HLSL_VERSION >= 2021
#define CS_SEL(C, A, B) select(C, A, B)
#else
#define CS_SEL(C, A, B) ((C) ? (A) : (B))
#endif

// the early leave's reach on an axis of reach R: (R + 1) / 2 (crack_at's EARLY)
#define CS_HX ((CRACK_STRAIGHT_RX + 1) / 2)
#define CS_HY ((CRACK_STRAIGHT_RY + 1) / 2)

// the depth at the constant offset (DX, DY) from p
#define CS_Z(DX, DY) g_sceneDepth.Load(int3(p, 0), int2(DX, DY))

// crack_front as 0 or 1 (no short circuit)
uint cs_front(float dq, float dp, float share)
{
    return uint(dq > 0.0) & uint(dq - dp > dq * share);
}

// crack_end over the four depths z (offsets 1 .. 4 along one direction) for
// reach R: the nearest k in 1 .. R in front, 0 none; d its depth (crack_end
// walks from R down to 1, so the last one found is the nearest)
void cs_end(float4 z, int R, float dp, float share, out int k, out float d)
{
    k = 0;
    d = 0.0;
    [unroll] for (int i = CRACK_REACH_MAX; i >= 1; i--) {
        if (i <= R) { // R a constant: folded
            const bool f = cs_front(z[i - 1], dp, share) != 0u;
            k = CS_SEL(f, i, k);
            d = CS_SEL(f, z[i - 1], d);
        }
    }
}

// the texel beyond an end a away (offset a + 1), a in 1 .. 3
float cs_beyond(float4 z, int a)
{
    return CS_SEL(a == 1, z.y, CS_SEL(a == 2, z.z, z.w));
}

// crack_behind, its two tests as 0 or 1; ba and bb the texels beyond the ends
uint cs_behind(int a, int b, float da, float db, float ba, float bb, float dp, float share)
{
    const float drop = min(da, db) - dp;
    const uint level = uint(!(abs(da - db) > 0.5 * drop));
    const float ea = da + (da - ba) * float(a);
    const float eb = db + (db - bb) * float(b);
    const float e = min(ea, eb);
    return level & uint(e - dp > e * share);
}

float4 cs_fill(float4 pos)
{
    const int2 p = int2(pos.xy);
    const float share = g_param.z;
    const float4 own = g_texture.Load(int3(p, 0));
    const float dp = CS_Z(0, 0);
    // the early leave: a texel in front at most CS_HX across or CS_HY down
    const float l1 = CS_Z(-1, 0), r1 = CS_Z(1, 0), u1 = CS_Z(0, -1), d1 = CS_Z(0, 1);
    uint nearAny = cs_front(l1, dp, share) | cs_front(r1, dp, share) | cs_front(u1, dp, share) |
                   cs_front(d1, dp, share);
#if CS_HX >= 2
    const float l2e = CS_Z(-2, 0), r2e = CS_Z(2, 0);
    nearAny |= cs_front(l2e, dp, share) | cs_front(r2e, dp, share);
#endif
#if CS_HY >= 2
    const float u2e = CS_Z(0, -2), d2e = CS_Z(0, 2);
    nearAny |= cs_front(u2e, dp, share) | cs_front(d2e, dp, share);
#endif
    [branch] if (nearAny == 0u) {
        return own; // COPY: the texel's own (KEEP_A: its own alpha too)
    }
    // the runs' taps: offsets 1 .. R + 1 each way (the ends and beyond)
    const float4 zl = float4(l1, CS_Z(-2, 0), CS_Z(-3, 0), CRACK_STRAIGHT_RX >= 3 ? CS_Z(-4, 0) : 0.0);
    const float4 zr = float4(r1, CS_Z(2, 0), CS_Z(3, 0), CRACK_STRAIGHT_RX >= 3 ? CS_Z(4, 0) : 0.0);
    const float4 zu = float4(u1, CS_Z(0, -2), CS_Z(0, -3), CRACK_STRAIGHT_RY >= 3 ? CS_Z(0, -4) : 0.0);
    const float4 zd = float4(d1, CS_Z(0, 2), CS_Z(0, 3), CRACK_STRAIGHT_RY >= 3 ? CS_Z(0, 4) : 0.0);
    const uint open = uint(dp == 0.0);
    int l, r;
    float da, db;
    cs_end(zl, CRACK_STRAIGHT_RX, dp, share, l, da);
    cs_end(zr, CRACK_STRAIGHT_RX, dp, share, r, db);
    const uint xok = uint(l > 0) & uint(r > 0) & uint(l + r - 1 <= CRACK_STRAIGHT_RX) &
                     (open | cs_behind(l, r, da, db, cs_beyond(zl, l), cs_beyond(zr, r), dp, share));
    const int run = CS_SEL(xok != 0u, l + r - 1, CRACK_REACH_MAX + 1);
    // the end's offset by two scalar selects, the same arithmetic as one
    // select of an int2 (which SPIRV-Cross writes as mix(ivec2, ivec2, bvec2)
    // in the OpenGL texts; on the Adreno 640's OpenGL ES the self-test's
    // first texel apart took the texel's own where its end was due)
    int fx = CS_SEL(xok != 0u, CS_SEL(l <= r, -l, r), 0);
    int u, d;
    cs_end(zu, CRACK_STRAIGHT_RY, dp, share, u, da);
    cs_end(zd, CRACK_STRAIGHT_RY, dp, share, d, db);
    const uint yok = uint(u > 0) & uint(d > 0) & uint(u + d - 1 <= CRACK_STRAIGHT_RY) &
                     uint(u + d - 1 < run) &
                     (open | cs_behind(u, d, da, db, cs_beyond(zu, u), cs_beyond(zd, d), dp, share));
    const int fy = CS_SEL(yok != 0u, CS_SEL(u <= d, -u, d), 0);
    fx = CS_SEL(yok != 0u, 0, fx);
    // a crack takes its end's texel; no crack its own (0, 0)
    float4 c = g_texture.Load(int3(p + int2(fx, fy), 0));
    c.a = CS_SEL((g_mode.x & 2u) != 0u, own.a, c.a); // KEEP_A
    return c;
}

#if CRACK_STRAIGHT_RX == 2 && CRACK_STRAIGHT_RY == 2
float4 crack_straight_22_ps(BlitVSOut i) : SV_Target0
{
    return cs_fill(i.pos);
}
#endif

#if CRACK_STRAIGHT_RX == 3 && CRACK_STRAIGHT_RY == 2
float4 crack_straight_32_ps(BlitVSOut i) : SV_Target0
{
    return cs_fill(i.pos);
}
#endif
