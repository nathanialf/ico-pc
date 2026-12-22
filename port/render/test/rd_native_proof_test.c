/* rd_native_proof_test.c: the native draw's CPU side alone (port/render/
 * rd_native.h), no device:
 *   p  rd__native_region_proof on hand boxes under a hand matrix (GS X =
 *      2048 + 100 x / z, Y alike, w = z): inside; a corner behind the eye;
 *      X a hair past 0 and past 4094 less the margin and just inside both;
 *      w past 16777214; a NaN in the matrix; an empty and an inverted box;
 *   s  soundness on random matrices and boxes: wherever the proof holds,
 *      every one of 64 points of the box (its corners and random points
 *      inside) passes the region test as the shader computes it in float
 *      (vu_common.hlsli vu_mat, vu_rcp, vu_divide, vu_inside with VU_LO0
 *      and VU_HI4094); the proofs held and the points checked printed, at
 *      least 200 proofs held;
 *   k  rd__native_skin_proof on a hand bound of two bone slots (the
 *      identity and the identity moved): inside the region bounds of VU
 *      memory 0 and 1; a slot's box reaching past X 4094; a bone missing
 *      from the block; a NaN in a used bone; the weights' sum far off 1;
 *   c  code 36's cut rule (rd__native_lerp_worst, rd__native_cut_verdict):
 *      the lerp's worst difference at As 126 to 130 (4, 2, 0, 2, 4); the
 *      closed form at every As against the loop over every d, every range
 *      As by As (to past 255, and empty) against the loop's maximum, the
 *      look-ups and the loop form's steps counted; vertex
 *      alpha 127 native; 126 refused by the vertices; texels down to 0x40
 *      refused by the texels, and native once ATE GREATER 0x7E discards
 *      them; an order-free blend native, the lerp blended refused; an
 *      additive ALPHA on an opaque material refused;
 *      an order-free blend with Z write on refused;
 *   x  the exact cut form: each corner's two neighbours are its triangle's
 *      other two vertices; every combination of three 6-bit clip flags in
 *      the cut draw, the kick draw, the fused kick draw and the one fused
 *      draw of the whole command (ICO_VU_FUSED alone) given the
 *      reference's fate from each corner's view; a cut triangle of texel
 *      alpha 0x20 beside a kicked one: drawn opaque beyond the gate, exact
 *      in the exact cut form;
 *   u  rd__native_scissor_proof on hand boxes under the start-up check's
 *      clip matrix (inside; past the right plane, the near plane, behind
 *      the eye; empty), and its soundness on 20,000 random clip matrices
 *      and boxes (no point of a proved box has a clip flag as the shader
 *      computes it; at least 200 proved);
 *   f  rd__native_fs: vu_ps and vu_texa_ps to their no-planes builds, the
 *      builds to themselves, every other entry none;
 *   g  rd_native_gate on hand pictures (the work targets' rule, and the shown
 *      targets', no wide pixel): identical; nine pixels a level apart;
 *      four single wide pixels (the floor); a fifth; a 2 x 2 wide block; 550
 *      ppm a level apart;
 *   n  every refusal has a name.
 * Exit 0 when every case holds. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_native.h"
#include "rd_vis.h"
#include "shader_consts.h"

static int s_fail;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL: ");                                                                      \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            s_fail++;                                                                              \
        }                                                                                          \
    } while (0)

static RdVisBox box(float x0, float x1, float y0, float y1, float z0, float z1)
{
    RdVisBox b;
    memset(&b, 0, sizeof(b));
    b.lo[0] = x0;
    b.hi[0] = x1;
    b.lo[1] = y0;
    b.hi[1] = y1;
    b.lo[2] = z0;
    b.hi[2] = z1;
    b.lo[3] = b.hi[3] = 1.0f;
    b.n = 8;
    return b;
}

/* the shader's region test of one vertex (w = 1), in float, each product and
   sum rounded on its own (the library's -ffp-contract=off) */
static bool shaderInside(const float m[4][4], float x, float y, float z)
{
    float h[4];
    for (int c = 0; c < 4; c++) {
        float a = m[0][c] * x;
        a = a + m[1][c] * y;
        a = a + m[2][c] * z;
        a = a + m[3][c] * 1.0f;
        h[c] = a;
    }
    const float q = 1.0f / h[3];
    const float px = h[0] * q, py = h[1] * q;
    return 0.0f < px && 0.0f < py && 0.0f < h[3] && px < 4094.0f && py < 4094.0f &&
           h[3] < 16777214.0f;
}

static uint32_t s_rng = 0x1234567u;

static float rnd(float lo, float hi)
{
    s_rng = s_rng * 1664525u + 1013904223u;
    return lo + (hi - lo) * (float)(s_rng >> 8) * (1.0f / 16777216.0f);
}

int main(void)
{
    /* k: the skinned proof: memory 4..7 the same mapping, memory 0 and 1
       the bounds (w above 0.5), slots 0 and 4 (addresses 16 and 20) */
    {
        static RdVisSkin sk;
        memset(&sk, 0, sizeof(sk));
        sk.ok = true;
        sk.qwEnd = 8;
        sk.emax = 0.0;
        sk.used[0] = 1u | (1u << 4);
        sk.box[0] = box(-1, 1, -1, 1, 1, 2);
        sk.box[4] = box(-1, 1, -1, 1, 1, 2);
        float mem[8][4];
        memset(mem, 0, sizeof(mem));
        const float lo[4] = {0, 0, 0, 0.5f}, hi[4] = {4095, 4095, 0, 16777215};
        memcpy(mem[0], lo, sizeof(lo));
        memcpy(mem[1], hi, sizeof(hi));
        const float m4[4][4] = {{100, 0, 0, 0}, {0, 100, 0, 0}, {2048, 2048, 0, 1}, {0, 0, 0, 0}};
        memcpy(mem[4], m4, sizeof(m4));
        float bones[8][4];
        memset(bones, 0, sizeof(bones));
        for (int i = 0; i < 4; i++) {
            bones[i][i] = 1.0f;
            bones[4 + i][i] = 1.0f;
        }
        bones[7][0] = 0.5f;
        CHECK(rd__native_skin_proof((const float (*)[4])mem, (const float (*)[4])bones, 8, &sk),
              "k: two bones well inside not proved");
        sk.box[4] = box(-1, 21, -1, 1, 1, 2); /* X past 4094 at z 1 through the moved bone */
        CHECK(!rd__native_skin_proof((const float (*)[4])mem, (const float (*)[4])bones, 8, &sk),
              "k: a slot reaching past X 4094 proved");
        sk.box[4] = box(-1, 1, -1, 1, 1, 2);
        CHECK(!rd__native_skin_proof((const float (*)[4])mem, (const float (*)[4])bones, 4, &sk),
              "k: a bone missing from the block proved");
        bones[5][1] = NAN;
        CHECK(!rd__native_skin_proof((const float (*)[4])mem, (const float (*)[4])bones, 8, &sk),
              "k: a NaN in a used bone proved");
        bones[5][1] = 1.0f;
        sk.emax = 0.6;
        CHECK(!rd__native_skin_proof((const float (*)[4])mem, (const float (*)[4])bones, 8, &sk),
              "k: the weights' sum far off 1 proved");
    }
    /* c: code 36's cut rule */
    {
        const uint32_t want[5] = {4, 2, 0, 2, 4};
        for (uint32_t a = 126; a <= 130; a++) {
            CHECK(rd__native_lerp_worst(a, a) == want[a - 126u], "c: the lerp's worst at As %u", a);
        }
        /* the closed form against the loop: every As alone through the loop
           over every d, then every range As by As (the maximum the loop
           form took), and ranges past 255 and empty ones */
        uint32_t one[256];
        bool tableOk = true;
        for (uint32_t a = 0; a < 256u; a++) {
            one[a] = rd__native_lerp_worst_one(a);
            tableOk = tableOk && rd__native_lerp_worst(a, a) == one[a];
        }
        CHECK(tableOk, "c: the closed form differs from the loop at some As");
        CHECK(one[0] == 255u && one[128] == 0u && one[255] == 254u,
              "c: the loop's worst at As 0, 128, 255: %u %u %u", one[0], one[128], one[255]);
        uint32_t rangesBad = 0, ranges = 0;
        for (uint32_t lo = 0; lo < 260u; lo++) {
            uint32_t worst = 0;
            for (uint32_t hi = lo; hi < 300u; hi++) {
                if (hi < 256u) {
                    worst = one[hi] > worst ? one[hi] : worst;
                }
                ranges++;
                rangesBad += rd__native_lerp_worst(lo, hi) != (lo < 256u ? worst : 0u);
            }
            rangesBad += rd__native_lerp_worst(lo + 1u, lo) != 0u; /* empty */
        }
        CHECK(rangesBad == 0u, "c: %u of %u ranges differ from the loop's maximum", rangesBad,
              ranges);
        uint64_t asks = 0, steps = 0;
        rd__native_lerp_take(&asks, &steps);
        CHECK(asks > 0u && steps > 0u, "c: the look-ups not counted (%llu, %llu)",
              (unsigned long long)asks, (unsigned long long)steps);
        (void)rd__native_lerp_worst(0, 255);
        rd__native_lerp_take(&asks, &steps);
        CHECK(asks == 1u && steps == 256u * 511u,
              "c: the whole range counted %llu look-ups, %llu steps (1, 130816 wanted)",
              (unsigned long long)asks, (unsigned long long)steps);
        const bool f = false;
        CHECK(rd__native_cut_verdict(f, RD_BLEND_LERP_AS, 127, 127, 127, 127, f, 0, 0, 0, f) < 0,
              "c: vertex alpha 127 refused");
        CHECK(rd__native_cut_verdict(f, RD_BLEND_LERP_AS, 126, 128, 126, 128, f, 0, 0, 0, f) ==
                  RD_NATIVE_NO_CUT_VALPHA,
              "c: vertex alpha 126 not refused by the vertices");
        CHECK(rd__native_cut_verdict(f, RD_BLEND_LERP_AS, 64, 128, 128, 128, f, 0, 0, 0, f) ==
                  RD_NATIVE_NO_CUT_TALPHA,
              "c: texels down to 0x40 not refused by the texels");
        CHECK(rd__native_cut_verdict(f, RD_BLEND_LERP_AS, 64, 128, 128, 128, true, RD_ATST_GREATER,
                                     0x7E, RD_AFAIL_KEEP, f) < 0,
              "c: the texels the alpha test discards still refused");
        CHECK(rd__native_cut_verdict(true, RD_BLEND_CS_AS_ADD_CD, 0, 255, 0, 255, f, 0, 0, 0, f) <
                  0,
              "c: an order-free blend refused");
        CHECK(rd__native_cut_verdict(true, RD_BLEND_LERP_AS, 128, 128, 128, 128, f, 0, 0, 0, f) ==
                  RD_NATIVE_NO_CUT,
              "c: a blended lerp not refused");
        CHECK(rd__native_cut_verdict(f, RD_BLEND_CS_AS_ADD_CD, 128, 128, 128, 128, f, 0, 0, 0, f) ==
                  RD_NATIVE_NO_CUT_FORMULA,
              "c: an additive ALPHA on an opaque material not refused");
        CHECK(rd__native_cut_verdict(true, RD_BLEND_CS_AS_ADD_CD, 0, 255, 0, 255, f, 0, 0, 0,
                                     true) == RD_NATIVE_NO_CUT,
              "c: an order-free blend with Z write on not refused (the Z test's order)");
        /* the one plan's one draw (second review M3): order-free only for
           the clamped sums and differences with Z write off, or no blend
           with Z write on; the lerps and Z write off without a blend not */
        CHECK(rd__native_one_plan_free(true, RD_BLEND_CS_AS_ADD_CD, false) &&
                  !rd__native_one_plan_free(true, RD_BLEND_CS_AS_ADD_CD, true) &&
                  !rd__native_one_plan_free(true, RD_BLEND_LERP_AS, false) &&
                  !rd__native_one_plan_free(true, RD_BLEND_LERP_AS_ALT, false) &&
                  rd__native_one_plan_free(false, RD_BLEND_LERP_AS, true) &&
                  !rd__native_one_plan_free(false, RD_BLEND_LERP_AS, false),
              "c: the one plan's order rule");
        /* the start-up check's order case's bound, integer by integer
           (second review, refused run: 191 measured against 189) */
        CHECK(rd__native_lerp_order_worst(60u, 240u, 250u, 128u, 0x20u, 0u) == 192u &&
                  rd__native_lerp_order_worst(132u, 132u, 250u, 128u, 0x20u, 0u) == 191u,
              "c: the order case's worst %u (want 192), at Ct 132 %u (want 191)",
              rd__native_lerp_order_worst(60u, 240u, 250u, 128u, 0x20u, 0u),
              rd__native_lerp_order_worst(132u, 132u, 250u, 128u, 0x20u, 0u));
    }
    /* s: the alpha-test split over two batches (rd_native.h
       RD_NATIVE_SPLIT_*), one pixel, Z GEQUAL with Z write, opaque: batch 0
       a failing fragment (FB_ONLY: colour, no Z) at depth zb, batch 1 a
       passing one at depth za; the reference draws A0 B0 A1 B1, the joined
       draw A0 A1 B0 B1.  Earlier failing at or in front of later passing:
       the joined order shows the failing colour (inside the gate where the
       two colours are within its levels, past it where they are not);
       behind it, or the order reversed, both agree; pass B empty: equal */
    {
        for (int k = 0; k < 6; k++) {
            /* {zb, za, cb, ca, want a difference} */
            static const int t[6][5] = {{3, 2, 200, 40, 1}, {2, 2, 200, 40, 1}, {1, 2, 200, 40, 0},
                                        {3, 2, 41, 40, 1},  {3, 2, 40, 40, 0},  {3, 2, 0, 40, 1}};
            const int zb = t[k][0], za = t[k][1], cb = t[k][2], ca = t[k][3];
            /* the reference: A0 (none), B0 against the clear's Z 0, A1 */
            int z = 0, ref = -1;
            ref = zb >= z ? cb : ref; /* B0 */
            if (za >= z) {            /* A1 */
                ref = ca;
                z = za;
            }
            /* joined: A1, then B0 against Zf */
            int z2 = 0, nat = -1;
            if (za >= z2) {
                nat = ca;
                z2 = za;
            }
            nat = zb >= z2 ? cb : nat;
            const int d = nat > ref ? nat - ref : ref - nat;
            CHECK((d != 0) == (t[k][4] != 0), "s: case %d: joined %d, reference %d", k, nat, ref);
            if (k == 3) {
                CHECK(d <= (int)RD_NATIVE_GATE_LEVELS, "s: the near colours not inside the gate");
            }
            if (k == 0) {
                CHECK(d > (int)RD_NATIVE_GATE_LEVELS, "s: the far colours inside the gate");
            }
        }
        /* the one plan's order (rd_native.h rd__native_order): the blend
           order case's bound 48 (47 at Ct 132); a black kick (kv 0) gives 0,
           inside the gate */
        CHECK(rd__native_lerp_blend_order_worst(60u, 240u, 250u, 128u, 0x20u, 0u) == 48u &&
                  rd__native_lerp_blend_order_worst(132u, 132u, 250u, 128u, 0x20u, 0u) == 47u &&
                  rd__native_lerp_blend_order_worst(60u, 240u, 0u, 128u, 0x20u, 0u) == 0u,
              "s: the blend order case's worst %u (want 48)",
              rd__native_lerp_blend_order_worst(60u, 240u, 250u, 128u, 0x20u, 0u));
        CHECK(rd__native_split_b_empty(RD_ATST_GREATER, 0x40, 0x41, 0x80) &&
                  !rd__native_split_b_empty(RD_ATST_GREATER, 0x40, 0x40, 0x80) &&
                  rd__native_split_b_empty(RD_ATST_GEQUAL, 0x40, 0x40, 0x80) &&
                  !rd__native_split_b_empty(RD_ATST_LESS, 0x40, 0x41, 0x80),
              "s: pass B empty's rule");
    }
    /* x: the exact cut form (rd__native_cut_others, rd__native_cut_fate)
       against the reference's rule restated from vu_common.hlsli
       vu_triangle_out_pos (VU_CLIP_SCISSOR): drawn by the other pass where
       cut with KICK_ONLY or uncut with CUT_ONLY, kicked where no corner has
       a flag, rejected where all three share one, else cut; every
       combination of three 6-bit flags in the cut draw, the kick draw and
       the fused kick draw */
    {
        for (uint32_t corner = 0; corner < 3u; corner++) {
            uint32_t o[2];
            rd__native_cut_others(10u, corner, o);
            const uint32_t me = 8u + corner;
            CHECK(o[0] != o[1] && o[0] != me && o[1] != me && o[0] >= 8u && o[0] <= 10u &&
                      o[1] >= 8u && o[1] <= 10u,
                  "x: corner %u's neighbours %u, %u are not the triangle's other two", corner, o[0],
                  o[1]);
        }
        const uint32_t draws[5] = {ICO_VU_CUT_ONLY, ICO_VU_KICK_ONLY,
                                   ICO_VU_KICK_ONLY | ICO_VU_FUSED, ICO_VU_FUSED,
                                   ICO_VU_CUT_ONLY | ICO_VU_KICK_ONLY};
        unsigned wrong = 0, cutN = 0, kickN = 0;
        for (uint32_t d = 0; d < 5u; d++) {
            for (uint32_t fa = 0; fa < 64u; fa++) {
                for (uint32_t fb = 0; fb < 64u; fb++) {
                    for (uint32_t fc = 0; fc < 64u; fc++) {
                        const bool cut = (fa | fb | fc) != 0u;
                        /* both flags: the one draw under one plan, every
                           triangle as the reference's verdict (no pass) */
                        const uint32_t both = ICO_VU_CUT_ONLY | ICO_VU_KICK_ONLY;
                        const uint32_t dfl = (draws[d] & both) == both ? 0u : draws[d];
                        int want;
                        if ((cut && (dfl & ICO_VU_KICK_ONLY) != 0u) ||
                            (!cut && (dfl & ICO_VU_CUT_ONLY) != 0u)) {
                            want = RD_NATIVE_CUT_NONE;
                        } else if (!cut) {
                            want = RD_NATIVE_CUT_KICKED;
                        } else if ((fa & fb & fc) != 0u) {
                            want = RD_NATIVE_CUT_NONE;
                        } else {
                            want = RD_NATIVE_CUT_CUT;
                        }
                        /* each corner's view: its own flag first */
                        const int g0 = rd__native_cut_fate(fa, fb, fc, draws[d]);
                        const int g1 = rd__native_cut_fate(fb, fa, fc, draws[d]);
                        const int g2 = rd__native_cut_fate(fc, fa, fb, draws[d]);
                        wrong += g0 != want || g1 != want || g2 != want ? 1u : 0u;
                        cutN += g0 == RD_NATIVE_CUT_CUT ? 1u : 0u;
                        kickN += g0 == RD_NATIVE_CUT_KICKED ? 1u : 0u;
                    }
                }
            }
        }
        CHECK(wrong == 0, "x: %u flag combinations given another fate than the reference's", wrong);
        CHECK(cutN > 0u && kickN == 4u,
              "x: %u cut and %u kicked fates (the kick draws' and the one draws' one each)", cutN,
              kickN);
        /* the pixels: a cut triangle of texel alpha 0x20 (As 32) beside a
           kicked one on an opaque material, over a destination Cd: the
           reference blends the cut one ((Cs - Cd) As >> 7 + Cd) and writes
           the kicked one; drawn opaque the cut one differs by far more than
           the gate; the exact cut form gives each triangle its fate, so each
           pixel the reference's */
        const int cs = 200, cd = 40, as = 0x20;
        const uint32_t fl[2][3] = {{1u, 0u, 0u}, {0u, 0u, 0u}}; /* cut, then kicked */
        int ref[2], opaque[2], exact[2];
        for (int t = 0; t < 2; t++) {
            const bool tcut = (fl[t][0] | fl[t][1] | fl[t][2]) != 0u;
            const int prod = (cs - cd) * as;
            const int q = prod >= 0 ? prod / 128 : -((-prod + 127) / 128);
            ref[t] = tcut ? q + cd : cs;
            opaque[t] = cs;
            /* the two draws: the cut draw (under the fans' state: blended),
               then the kick draw (opaque, or the fused kick's unblended
               pixel: Cs) */
            int px = cd;
            if (rd__native_cut_fate(fl[t][0], fl[t][1], fl[t][2], ICO_VU_CUT_ONLY) ==
                RD_NATIVE_CUT_CUT) {
                px = q + px;
            }
            if (rd__native_cut_fate(fl[t][0], fl[t][1], fl[t][2],
                                    ICO_VU_KICK_ONLY | ICO_VU_FUSED) == RD_NATIVE_CUT_KICKED) {
                px = cs;
            }
            exact[t] = px;
        }
        const int dOpaque = opaque[0] > ref[0] ? opaque[0] - ref[0] : ref[0] - opaque[0];
        CHECK(dOpaque > (int)RD_NATIVE_GATE_LEVELS,
              "x: the cut triangle drawn opaque is within the gate (%d levels)", dOpaque);
        /* the one fused draw's residual: a kicked triangle (colour ck)
           earlier in strip order under a cut one in front of it (Cs, As),
           over a background cb: the reference blends the cut one over cb
           (it draws first) and the kick then fails Z; the one draw blends it
           over ck.  The two differ by (128 - As) / 128 of |ck - cb|, to a
           level of the floor's rounding */
        {
            const int ck = 230, cb = 20;
            const int qb = ((cs - cb) * as) >> 7, qk = ((cs - ck) * as);
            const int qkf = qk >= 0 ? qk / 128 : -((-qk + 127) / 128);
            const int refPx = qb + cb, onePx = qkf + ck;
            const int diff = onePx > refPx ? onePx - refPx : refPx - onePx;
            const int bound = ((128 - as) * (ck - cb)) / 128;
            CHECK(diff >= bound - 1 && diff <= bound + 1,
                  "x: the one fused draw's residual %d levels, (128 - As) / 128 of %d is %d", diff,
                  ck - cb, bound);
        }
        CHECK(exact[0] == ref[0] && exact[1] == ref[1],
              "x: the exact cut form's pixels %d, %d against the reference's %d, %d", exact[0],
              exact[1], ref[0], ref[1]);
    }
    /* u: the uncut proof (rd__native_scissor_proof) under the start-up
       check's clip matrix (|x| <= 64 z, 1 <= z <= 3 at w 1: clip (x / 64,
       y / 64, 2 z - 3 w, z)) */
    {
        const float cm[4][4] = {
            {0.015625f, 0, 0, 0}, {0, 0.015625f, 0, 0}, {0, 0, 2, 1}, {0, 0, -3, 0}};
        /* |x| 60 at z 1.5: x / 64 = 0.94 within w 1.5 (the plane at |x| 96
           there) */
        RdVisBox ub = box(-60, 60, -60, 60, 1.5f, 2.5f);
        CHECK(rd__native_scissor_proof(cm, &ub), "u: a box well inside not proved");
        ub = box(-97, 60, -60, 60, 1.5f, 2.5f); /* x -97 at z 1.5: past the left plane */
        CHECK(!rd__native_scissor_proof(cm, &ub),
              "u: a box past the left plane at its near end proved");
        ub = box(-100, 130, -100, 100, 2, 2); /* x 130 at z 2: past 128 */
        CHECK(!rd__native_scissor_proof(cm, &ub), "u: a box past the right plane proved");
        ub = box(-20, 20, -20, 20, 0.5f, 2); /* z 0.5: 2 z - 3 < -z (x, y inside) */
        CHECK(!rd__native_scissor_proof(cm, &ub), "u: a box past the near plane proved");
        ub = box(-20, 20, -20, 20, -1, 2); /* behind the eye */
        CHECK(!rd__native_scissor_proof(cm, &ub), "u: a box behind the eye proved");
        ub = box(-60, 60, -60, 60, 1.5f, 2.5f);
        ub.n = 0;
        CHECK(!rd__native_scissor_proof(cm, &ub), "u: an empty box proved");
        /* soundness: random clip matrices and boxes, every one of 64 points
           of a proved box without a flag as the shader computes it */
        unsigned uProved = 0, uOut = 0;
        for (int t = 0; t < 20000; t++) {
            float r[4][4];
            for (int i = 0; i < 4; i++) {
                for (int j = 0; j < 4; j++) {
                    r[i][j] = rnd(-0.05f, 0.05f);
                }
            }
            r[0][0] += rnd(0.005f, 0.03f);
            r[1][1] += rnd(0.005f, 0.03f);
            r[2][2] += rnd(0.5f, 3.0f);
            r[2][3] += rnd(0.5f, 2.0f);
            r[3][2] += rnd(-4.0f, 0.0f);
            r[3][3] += rnd(-1.0f, 1.0f);
            const float cx = rnd(-100.0f, 100.0f), cy = rnd(-100.0f, 100.0f);
            const float cz = rnd(0.5f, 4.0f);
            const float sx = rnd(0.1f, 60.0f), sy = rnd(0.1f, 60.0f), sz = rnd(0.01f, 1.0f);
            RdVisBox rb = box(cx - sx, cx + sx, cy - sy, cy + sy, cz - sz, cz + sz);
            rb.lo[3] = rnd(0.9f, 1.0f);
            rb.hi[3] = rnd(1.0f, 1.1f);
            if (!rd__native_scissor_proof(r, &rb)) {
                continue;
            }
            uProved++;
            for (int k = 0; k < 64; k++) {
                const float v[4] = {
                    k < 16 ? (k & 1 ? rb.hi[0] : rb.lo[0]) : rnd(rb.lo[0], rb.hi[0]),
                    k < 16 ? (k & 2 ? rb.hi[1] : rb.lo[1]) : rnd(rb.lo[1], rb.hi[1]),
                    k < 16 ? (k & 4 ? rb.hi[2] : rb.lo[2]) : rnd(rb.lo[2], rb.hi[2]),
                    k < 16 ? (k & 8 ? rb.hi[3] : rb.lo[3]) : rnd(rb.lo[3], rb.hi[3])};
                /* vu_mat in float, then vu_clipw */
                float g[4];
                for (int c = 0; c < 4; c++) {
                    float a = r[0][c] * v[0];
                    a = a + r[1][c] * v[1];
                    a = a + r[2][c] * v[2];
                    a = a + r[3][c] * v[3];
                    g[c] = a;
                }
                const float w = fabsf(g[3]);
                const bool flag =
                    g[0] > w || g[0] < -w || g[1] > w || g[1] < -w || g[2] > w || g[2] < -w;
                uOut += flag ? 1u : 0u;
            }
        }
        printf("u: %u of 20000 boxes proved uncut, %u points with a clip flag\n", uProved, uOut);
        CHECK(uOut == 0, "u: %u points of proved boxes have a clip flag", uOut);
        CHECK(uProved >= 200, "u: only %u boxes proved uncut", uProved);
    }
    /* p: GS X = 2048 + 100 x / z, Y alike, w = z */
    const float m[4][4] = {{100, 0, 0, 0}, {0, 100, 0, 0}, {2048, 2048, 0, 1}, {0, 0, 0, 0}};
    RdVisBox b = box(-1, 1, -1, 1, 1, 2);
    CHECK(rd__native_region_proof(m, &b), "p: a box well inside is not proved");
    b = box(-1, 1, -1, 1, -1, 2);
    CHECK(!rd__native_region_proof(m, &b), "p: a box reaching behind the eye is proved");
    b = box(-20.475f, 1, -1, 1, 1, 2); /* X 0.5 at z 1 */
    CHECK(rd__native_region_proof(m, &b), "p: X 0.5 GS pixels inside the left bound not proved");
    b = box(-20.4805f, 1, -1, 1, 1, 2); /* X -0.05 at z 1 */
    CHECK(!rd__native_region_proof(m, &b), "p: X past 0 proved");
    b = box(-1, 20.45f, -1, 1, 1, 2); /* X 4093 at z 1 */
    CHECK(rd__native_region_proof(m, &b), "p: X 4093 not proved");
    b = box(-1, 20.4590f, -1, 1, 1, 2); /* X 4093.9: inside the window, not its margin */
    CHECK(!rd__native_region_proof(m, &b), "p: X within the quarter pixel margin proved");
    b = box(-1, 1, -1, 20.4590f, 1, 2);
    CHECK(!rd__native_region_proof(m, &b), "p: Y within the quarter pixel margin proved");
    b = box(-1, 1, -1, 1, 1, 2.0e7f);
    CHECK(!rd__native_region_proof(m, &b), "p: w past 16777214 proved");
    float bad[4][4];
    memcpy(bad, m, sizeof(bad));
    bad[1][1] = NAN;
    b = box(-1, 1, -1, 1, 1, 2);
    CHECK(!rd__native_region_proof(bad, &b), "p: a NaN in the matrix proved");
    b.n = 0;
    CHECK(!rd__native_region_proof(m, &b), "p: an empty box proved");
    b = box(1, -1, -1, 1, 1, 2);
    CHECK(!rd__native_region_proof(m, &b), "p: an inverted box proved");

    /* s: random cameras and boxes */
    unsigned proved = 0, tried = 0, points = 0, outside = 0;
    for (int t = 0; t < 20000; t++) {
        float r[4][4];
        const float f = rnd(50.0f, 2000.0f);
        const float yaw = rnd(-0.6f, 0.6f);
        /* a rotation about y, the projection's focal length, the GS
           centre, the eye at a random offset */
        r[0][0] = f * cosf(yaw);
        r[0][1] = rnd(-5.0f, 5.0f);
        r[0][2] = 0.0f;
        r[0][3] = sinf(yaw);
        r[1][0] = rnd(-5.0f, 5.0f);
        r[1][1] = f;
        r[1][2] = 0.0f;
        r[1][3] = 0.0f;
        r[2][0] = -f * sinf(yaw) + 2048.0f * cosf(yaw);
        r[2][1] = 2048.0f * cosf(yaw);
        r[2][2] = 0.0f;
        r[2][3] = cosf(yaw);
        r[3][0] = rnd(-4000.0f, 4000.0f);
        r[3][1] = rnd(-4000.0f, 4000.0f);
        r[3][2] = 0.0f;
        r[3][3] = rnd(-50.0f, 400.0f);
        const float cx = rnd(-300.0f, 300.0f), cy = rnd(-300.0f, 300.0f);
        const float cz = rnd(-100.0f, 600.0f);
        const float sx = rnd(0.1f, 200.0f), sy = rnd(0.1f, 200.0f), sz = rnd(0.1f, 200.0f);
        RdVisBox rb = box(cx - sx, cx + sx, cy - sy, cy + sy, cz - sz, cz + sz);
        tried++;
        if (!rd__native_region_proof(r, &rb)) {
            continue;
        }
        proved++;
        for (int k = 0; k < 64; k++) {
            const float x = k < 8 ? (k & 1 ? rb.hi[0] : rb.lo[0]) : rnd(rb.lo[0], rb.hi[0]);
            const float y = k < 8 ? (k & 2 ? rb.hi[1] : rb.lo[1]) : rnd(rb.lo[1], rb.hi[1]);
            const float z = k < 8 ? (k & 4 ? rb.hi[2] : rb.lo[2]) : rnd(rb.lo[2], rb.hi[2]);
            points++;
            if (!shaderInside(r, x, y, z)) {
                outside++;
                if (outside <= 4) {
                    printf("FAIL: s: case %d proved, the point (%g, %g, %g) fails the test\n", t, x,
                           y, z);
                }
            }
        }
    }
    printf("s: %u of %u boxes proved inside, %u points of them tested, %u outside\n", proved, tried,
           points, outside);
    CHECK(outside == 0, "s: %u points of proved boxes fail the region test", outside);
    CHECK(proved >= 200, "s: only %u boxes proved: the random cases test too little", proved);

    /* f: the pixel shaders' no-planes builds */
    CHECK(rd__native_fs(RD_FS_VU) == RD_FS_VU_NP, "f: vu_ps");
    CHECK(rd__native_fs(RD_FS_VU_NP) == RD_FS_VU_NP, "f: vu_np_ps");
    CHECK(rd__native_fs(RD_FS_VU_TEXA) == RD_FS_VU_TEXA_NP, "f: vu_texa_ps");
    CHECK(rd__native_fs(RD_FS_VU_TEXA_NP) == RD_FS_VU_TEXA_NP, "f: vu_texa_np_ps");
    unsigned others = 0;
    for (int i = 0; i < RD_FS_COUNT; i++) {
        if (i == RD_FS_VU || i == RD_FS_VU_NP || i == RD_FS_VU_TEXA || i == RD_FS_VU_TEXA_NP) {
            continue;
        }
        if (i == RD_FS_VU_SOURCE || i == RD_FS_VU_SOURCE_LEAN) { /* no planes in either: itself */
            CHECK(rd__native_fs((uint8_t)i) == i, "f: the light sources' entry %d", i);
            continue;
        }
        others += rd__native_fs((uint8_t)i) != RD_NATIVE_FS_NONE ? 1u : 0u;
    }
    CHECK(others == 0, "f: %u other entries have a no-planes build", others);

    /* g: the gate on hand pictures (rd_native_gate, the header's numbers) */
    {
        enum { GW = 200, GH = 100 };

        static uint8_t ga[GW * GH * 4], gb[GW * GH * 4];
        for (int i = 0; i < GW * GH * 4; i++) {
            ga[i] = (uint8_t)(i * 7 + i / 13);
        }
        RdNativeGate gt;
        memcpy(gb, ga, sizeof(ga));
        CHECK(rd_native_gate(ga, gb, GW, GH, GW * 4, &gt) && gt.holds && gt.differ == 0,
              "g: identical pictures do not hold");
        for (int x = 0; x < 9; x++) {
            gb[(50 * GW + x) * 4] ^= 1u; /* nine pixels a level apart */
        }
        CHECK(rd_native_gate(ga, gb, GW, GH, GW * 4, &gt) && gt.holds && gt.holdsShown &&
                  gt.differ == 9 && gt.largest == 1u && gt.wide == 0,
              "g: nine pixels a level apart: holds %d, differ %llu, largest %u", gt.holds,
              (unsigned long long)gt.differ, gt.largest);
        memcpy(gb, ga, sizeof(ga));
        for (int k = 0; k < 4; k++) {
            gb[((10 + 7 * k) * GW + 20 + 9 * k) * 4 + 1] ^= 0x40u; /* four single wide pixels */
        }
        CHECK(rd_native_gate(ga, gb, GW, GH, GW * 4, &gt) && gt.holds && gt.wide == 4 && !gt.block,
              "g: four single wide pixels (the floor) do not hold");
        CHECK(!gt.holdsShown, "g: four wide pixels hold the shown targets' rule (none wide)");
        gb[(80 * GW + 100) * 4] ^= 0x40u; /* a fifth: over the floor and the share */
        CHECK(rd_native_gate(ga, gb, GW, GH, GW * 4, &gt) && !gt.holds && gt.wide == 5,
              "g: five wide pixels of 20000 hold");
        memcpy(gb, ga, sizeof(ga));
        for (int k = 0; k < 4; k++) {
            gb[((60 + k / 2) * GW + 30 + k % 2) * 4 + 2] ^= 0x40u; /* a 2 x 2 block */
        }
        CHECK(rd_native_gate(ga, gb, GW, GH, GW * 4, &gt) && !gt.holds && gt.block,
              "g: a 2 x 2 wide block holds");
        memcpy(gb, ga, sizeof(ga));
        for (int x = 0; x < 100; x++) {
            gb[(5 * GW + x * 3) * 4 + 3] ^= 1u; /* 100 pixels: 5000 ppm, the share */
        }
        CHECK(rd_native_gate(ga, gb, GW, GH, GW * 4, &gt) && gt.holds && gt.holdsShown &&
                  gt.differ == 100 && gt.wide == 0,
              "g: 5000 ppm of pixels a level apart (the share) do not hold");
        gb[(5 * GW + 100 * 3) * 4 + 3] ^= 1u; /* the 101st: 5050 ppm, over the share */
        CHECK(rd_native_gate(ga, gb, GW, GH, GW * 4, &gt) && !gt.holds && !gt.holdsShown &&
                  gt.differ == 101,
              "g: 5050 ppm of pixels a level apart hold");
        /* issue 253's Mali-G31: 624 of 229,376 pixels (2,720 ppm) within the
           levels, none wide: its start-up check failed at the old share of
           500 ppm and holds now; the same pixels with one more level do not */
        {
            enum { DW = 512, DH = 448 };

            uint8_t *da = (uint8_t *)calloc((size_t)DW * DH, 4);
            uint8_t *db = (uint8_t *)calloc((size_t)DW * DH, 4);
            CHECK(da && db, "g: no memory for the device case");
            if (da && db) {
                for (int i = 0; i < 624; i++) {
                    db[(size_t)(i * 367 + 11) * 4 + (size_t)(i % 3)] = (uint8_t)(1 + i % 2);
                }
                CHECK(rd_native_gate(da, db, DW, DH, DW * 4, &gt) && gt.holds && gt.holdsShown &&
                          gt.differ == 624 && gt.largest == 2u && gt.wide == 0 &&
                          gt.pixels == 229376u,
                      "g: the Mali-G31's 624 of 229376 within 2 levels: holds %d, shown %d, "
                      "differ %llu, largest %u",
                      gt.holds, gt.holdsShown, (unsigned long long)gt.differ, gt.largest);
                CHECK(gt.differ * 1000000u > 500u * gt.pixels,
                      "g: the device case is under the old share");
                db[(size_t)11 * 4] = 3; /* one of them a level beyond: a wide pixel */
                CHECK(rd_native_gate(da, db, DW, DH, DW * 4, &gt) && gt.holds && !gt.holdsShown &&
                          gt.wide == 1,
                      "g: a wide pixel among them holds a shown target");
            }
            free(da);
            free(db);
        }
    }

    /* n: the refusals' names */
    for (int i = 0; i < RD_NATIVE_NO_N; i++) {
        CHECK(strcmp(rd__native_refusal_name(i), "?") != 0, "n: refusal %d has no name", i);
    }
    printf("rd_native_proof_test: %s\n", s_fail ? "FAILED" : "ok");
    return s_fail ? 1 : 0;
}
