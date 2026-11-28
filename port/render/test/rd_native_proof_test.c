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
 *      the lerp's worst difference at As 126 to 130 (4, 2, 0, 2, 4); vertex
 *      alpha 127 native; 126 refused by the vertices; texels down to 0x40
 *      refused by the texels, and native once ATE GREATER 0x7E discards
 *      them; an order-free blend native, the lerp blended refused; an
 *      additive ALPHA on an opaque material refused;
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
#include <string.h>

#include "rd_internal.h"
#include "rd_native.h"
#include "rd_vis.h"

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
        const bool f = false;
        CHECK(rd__native_cut_verdict(f, RD_BLEND_LERP_AS, 127, 127, 127, 127, f, 0, 0, 0) < 0,
              "c: vertex alpha 127 refused");
        CHECK(rd__native_cut_verdict(f, RD_BLEND_LERP_AS, 126, 128, 126, 128, f, 0, 0, 0) ==
                  RD_NATIVE_NO_CUT_VALPHA,
              "c: vertex alpha 126 not refused by the vertices");
        CHECK(rd__native_cut_verdict(f, RD_BLEND_LERP_AS, 64, 128, 128, 128, f, 0, 0, 0) ==
                  RD_NATIVE_NO_CUT_TALPHA,
              "c: texels down to 0x40 not refused by the texels");
        CHECK(rd__native_cut_verdict(f, RD_BLEND_LERP_AS, 64, 128, 128, 128, true, RD_ATST_GREATER,
                                     0x7E, RD_AFAIL_KEEP) < 0,
              "c: the texels the alpha test discards still refused");
        CHECK(rd__native_cut_verdict(true, RD_BLEND_CS_AS_ADD_CD, 0, 255, 0, 255, f, 0, 0, 0) < 0,
              "c: an order-free blend refused");
        CHECK(rd__native_cut_verdict(true, RD_BLEND_LERP_AS, 128, 128, 128, 128, f, 0, 0, 0) ==
                  RD_NATIVE_NO_CUT,
              "c: a blended lerp not refused");
        CHECK(rd__native_cut_verdict(f, RD_BLEND_CS_AS_ADD_CD, 128, 128, 128, 128, f, 0, 0, 0) ==
                  RD_NATIVE_NO_CUT_FORMULA,
              "c: an additive ALPHA on an opaque material not refused");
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
        for (int x = 0; x < 11; x++) {
            gb[(5 * GW + x * 3) * 4 + 3] ^= 1u; /* 11 pixels: 550 ppm, over the share */
        }
        CHECK(rd_native_gate(ga, gb, GW, GH, GW * 4, &gt) && !gt.holds && gt.differ == 11,
              "g: 550 ppm of pixels a level apart hold");
    }

    /* n: the refusals' names */
    for (int i = 0; i < RD_NATIVE_NO_N; i++) {
        CHECK(strcmp(rd__native_refusal_name(i), "?") != 0, "n: refusal %d has no name", i);
    }
    printf("rd_native_proof_test: %s\n", s_fail ? "FAILED" : "ok");
    return s_fail ? 1 : 0;
}
