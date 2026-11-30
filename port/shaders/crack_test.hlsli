// crack_test.hlsli: the crack filler's test (crack_at and its parts), shared
// by blit.hlsl (crack_fill_ps, crack_fill1_ps, crack_count_ps: the text that
// stood there, unchanged) and fog_lut.hlsl (fog_crack_ps: the fog drawn after
// the fill in the fog's own pass, port/render/rd_fog_one.c). What a crack is
// and the words below: blit.hlsl's "The crack filler above 1x".
//   CRACK_MODE_WORD  the word holding the mode bits EARLY (4) and GATHER (8):
//                    g_mode.x unless the includer names another (the fog's
//                    g_mode.x is its texture function's: fog_crack_ps reads
//                    g_aux0.w)
//   CRACK_SAMPLER    the sampler GATHER reads through: g_sampler unless named
//   CRACK_NO_GATHER  the GATHER branch left out (an includer with no sampler
//                    of its own; EARLY's taps give the same verdict)
//   CRACK_REACH_1    crack_fill1_ps's crack_at for a reach of at most 1
#ifndef ICO_CRACK_TEST_HLSLI
#define ICO_CRACK_TEST_HLSLI
#ifndef CRACK_MODE_WORD
#define CRACK_MODE_WORD g_mode.x
#endif
#ifndef CRACK_SAMPLER
#define CRACK_SAMPLER g_sampler
#endif

#define CRACK_REACH_MAX 3
#define CRACK_BLOCK 16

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
    if ((CRACK_MODE_WORD & 4u) != 0u) {
        // EARLY (g_mode.x bit 2): a run on an axis of reach R has ends l and r
        // away with l + r - 1 <= R, so one of them at most (R + 1) / 2 away;
        // no texel in front that close on either side, no run on the axis
        bool nx, ny;
#ifndef CRACK_NO_GATHER
        [branch] if ((CRACK_MODE_WORD & 8u) != 0u && reach.x <= 2 && reach.y <= 2 && p.x >= 1 &&
                     p.y >= 1 && p.x <= size.x - 2 && p.y <= size.y - 2) {
            // GATHER (bit 3, CRACKGATHER): the four neighbours by two gathers,
            // the 2x2 quads whose corner is the texel's top left (left,
            // centre, up) and its bottom right (down, right, centre): the
            // texels' own values, away from the edges (where crack_depth's 0
            // outside is not the sampler's clamp)
            const float2 inv = 1.0 / float2(size);
            const float4 g0 = z.Gather(CRACK_SAMPLER, float2(p) * inv);
            const float4 g1 = z.Gather(CRACK_SAMPLER, float2(p + int2(1, 1)) * inv);
            nx = reach.x >= 1 && (crack_front(g0.x, dp, share) || crack_front(g1.z, dp, share));
            ny = reach.y >= 1 && (crack_front(g0.z, dp, share) || crack_front(g1.x, dp, share));
        } else
#endif
        {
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
#endif
