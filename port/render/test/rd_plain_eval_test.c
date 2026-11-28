/* rd_plain_eval_test.c: the plain path's CPU evaluation of the prelit
 * vertices (port/render/rd_plain_eval.c, rd_plain_eval.h), on the CPU:
 *   t1  hand vectors, codes 32 and 34 (vu1_test's normal_c trace: the same
 *       matrix, UV offset and vertices, every value worked out there and in
 *       the comments below; every division by a power of two, so exact):
 *       h, p, GS X, Y and Z, STQ, RGBA, the region verdict and the twelve
 *       record words in vu_pre_out's layout
 *   t2  code 36's scissor: h with pos.w, the clip flags of mem[20..23]
 *       times pos (vu1_test's traceScissor vertex v3: +x), no region test
 *   t3  the shader's edges: vu_ftoi at +-2^31, NaN, truncation; vu_rcp of
 *       0, -0, a denormal (+-Fmax) and of 2 and -4; vu_gs_ok behind the eye
 *       and on a saturated Z; a vertex past the stream (zeros: h is mem[19]
 *       times 1, Fmax as q, GS Z saturated, no GS position); the batch
 *       addressing (vu_vertex_qw with vertices a batch and the batch's
 *       head and tail qwords)
 *   t4  against vu1_ref's card test (vu1ref_region_position,
 *       vu1ref_region_inside_at: the shaders' IEEE arithmetic): h bit for
 *       bit and the region verdict on 2000 random vertices
 *   t5  against vu1_ref's normal_c program (vu1ref_normal_c codes 32, 34
 *       and 36: the PS2's divider ps2_div): where ps2_div(1, w) is the
 *       IEEE quotient every GS X, Y, Z, STQ, colour, region verdict and
 *       clip flag is the same; where it is not, within vu1_test's bound (X
 *       and Y within 1/16 px, Z and STQ within 2^-20 relative, the colours
 *       and verdicts the same): the divide is the only difference
 *   t6  rd_plain_prelit_records: the entry's vertices from rec[2], every
 *       word the per-vertex evaluation's in round to nearest, and the
 *       caller's rounding mode (toward zero, the simulation thread's) put
 *       back; under that mode the quotient 1/3 would differ (the mode was
 *       set)
 *   t7  the comparison's classes (rd_plain_compare): the same words, one
 *       ULP of h, a colour level, two levels, GS X two sixteenths apart, a
 *       flag, Z one apart; the counts by field and the first difference's
 *       words; the gate under RD_PLAIN_EXACT
 *   t8  the triangle's slots (rd_plain_tri.c): t1's first triangle under a
 *       640 x 448 FrameCB at one texel a GS pixel (every value worked out
 *       below, exact): the flags (GS positions, EXACT, the anchor), the
 *       anchor's colour and place, the colour and STQ planes; clip mode
 *       none (WRAP, EXACT); the scissor's corner code (a +z corner); the photo camera's
 *       CLIP; the content mark (HIDDEN), the later mark (LATER), the card
 *       bit; the chain plane's distance planes and PAST; no planes without
 *       the exact viewport; the compare's classes (a rule bit apart past)
 *   t9  the region rule's cut path (rd_plain_rule.c) on hand triangles
 *       with a corner outside the region, every value worked out below,
 *       exact: the positions (gs_depth, vu_ndc, the homogeneous form of a
 *       corner behind the eye), the picture and the frame; a drop reaching
 *       into the picture (back facing: no flag; the FLIP mark: the side
 *       band; the camera rule: CAMERA, two-sided), a clip wholly beside
 *       the picture, the card test's STRIP, a corner behind the eye (the
 *       z cut, the anchor); the tick cameras' slot C (tick 0 drops, tick
 *       1 shows) and the verdict from the words (the tick's rescue, the
 *       card, the side band, the camera rule, the hidden flag, the chain
 *       plane); slot C in the compare
 *   t10 the corner as the main vertex shader outputs it (rd_plain_corner.c):
 *       t8's inside triangle's corners 0 and 1 (positions, depth, colour,
 *       STQ, the flat planes at corner 0 alone, the plane lanes); a
 *       culled triangle's corner (vu_out_init); t9's corner behind the eye
 *       (the homogeneous form, the side band's plane.y, no planes); the
 *       VU_F_EXTENDED snap of a saturated Z; clip mode none's wrap; the
 *       later bias on a flat triangle (536) and its place in pos.z; the
 *       fused pair's r.w and plane.x in the merge builds alone
 *   t12 the plain draw's ring forms (rd_plain_corner_record,
 *       rd_plain_record_decode): every corner of t8's, t9's and t10's
 *       triangles under their verdicts (inside, the photo camera, a drop
 *       kept, by the side band and the camera rule, a clip beside the
 *       picture, a corner behind the eye, the scissor's code 2, clip mode
 *       none, the chain plane, the later bias, a hidden triangle): the
 *       record read back gives rd_plain_corner's position, colour, STQ and
 *       plane bit for bit, a dense record is the vertex's
 *       (rd_plain_dense_record), and rd_plain_tri_flags gives
 *       rd_plain_tri's flags word and slot C
 *   t13 rd_plain_prelit_soa (the vertices as structure of arrays, four
 *       lanes a step: SSE2, NEON or C) against rd_plain_prelit_vertex,
 *       every record word, GS X and Y, the clip flags, the wrap and snap
 *       bits and the chain plane's distance bit for bit: t1's and t3's
 *       vertices (a zero, a denormal and a NaN w, behind the eye, a
 *       saturated Z, past the stream) and 4000 random ones, in clip modes
 *       32, 34 and 36, with and without batches, over whole groups, an odd
 *       start and tails of one to three vertices
 *   t14 the arrays' and the marks' reads stay in their buffers: a stream of
 *       8 vertices and 8 mark bytes each ending exactly at a page the test
 *       makes unreadable (mprotect), the vertices evaluated into the arrays
 *       (a range ending at the stream's end, and one whose last group runs
 *       past it) and their triangles' flags made four at a time, every word
 *       the scalar code's (an over-read faults; POSIX hosts)
 *   t15 rd_plain_tri_words_soa (the triangles' flags four at a time from the
 *       arrays) against rd_plain_tri_word on random strips of small
 *       triangles with jumps outside the region, behind the eye and to a
 *       saturated GS X: every flags word and slot C's lanes bit for bit in
 *       clip modes 32, 34 and 36, under the chain plane, the hide and later
 *       marks in the stream, apart and the draw's alone (with the last mark
 *       qword's clamp), the card bits, the zero-area test, the tick cameras
 *       and the photo camera; the lanes that went by the rule counted
 *   t11 the plain draw's workers (rd_plain_workers_for): every hardware
 *       thread but two, 1 to RD_PLAIN_WORKERS_MAX, none on one core; the
 *       tests' word a count (0: the render thread), anything else ignored */
#include <fenv.h>
#if defined(__linux__) || defined(__APPLE__)
#include <sys/mman.h>
#include <unistd.h>
#define RD_TEST_GUARD 1
#endif
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ps2float.h"
#include "rd_plain_corner.h"
#include "rd_plain_draw.h"
#include "rd_plain_eval.h"
#include "rd_plain_rule.h"
#include "rd_plain_tri.h"
#include "rd_vu_zero.h"
#include "vu1_ref.h"

static int s_fail;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            s_fail++;                                                                              \
        }                                                                                          \
    } while (0)

static uint32_t fb(float f)
{
    uint32_t u;
    memcpy(&u, &f, 4);
    return u;
}

static float bf(uint32_t u)
{
    float f;
    memcpy(&f, &u, 4);
    return f;
}

static void qw(float *d, float x, float y, float z, float w)
{
    d[0] = x;
    d[1] = y;
    d[2] = z;
    d[3] = w;
}

/* vu1_test's scene matrix M (normal_c.vsm SET_NORMAL_MATRIX's first four
 * qwords): x' = 16x + 2048z, y' = 16y + 2048z, z' = 3145728 (z - w), w' = z;
 * the scissor's M2 (x/64, y/64, 2z - 3, z); the UV offset (0.5, 0.25) */
static void sceneCb(IcoVuCB *cb)
{
    memset(cb, 0, sizeof(*cb));
    qw(cb->mem[16], 16, 0, 0, 0);
    qw(cb->mem[17], 0, 16, 0, 0);
    qw(cb->mem[18], 2048, 2048, 3145728, 1);
    qw(cb->mem[19], 0, 0, -3145728, 0);
    qw(cb->mem[20], 1.0f / 64.0f, 0, 0, 0);
    qw(cb->mem[21], 0, 1.0f / 64.0f, 0, 0);
    qw(cb->mem[22], 0, 0, 2, 1);
    qw(cb->mem[23], 0, 0, -3, 0);
    qw(cb->mem[2], 0.5f, 0.25f, 0, 0);
    cb->draw[1] = 3; /* pos, ST, colour */
}

/* vu1_test's four normal_c vertices (traceNormalC) */
static float s_trace[12][4];

static void traceVertices(void)
{
    qw(s_trace[0], 1.5f, -2, 2, 1);
    qw(s_trace[1], 0.25f, 0.75f, 1, 0);
    qw(s_trace[2], 200, 100, 50, 127);
    qw(s_trace[3], -4, 4, 4, 1);
    qw(s_trace[4], 0.5f, 0.5f, 1, 1);
    qw(s_trace[5], 10, 20, 30, 127);
    qw(s_trace[6], 0, 0, 2, 1);
    qw(s_trace[7], 0, 0, 1, 1);
    qw(s_trace[8], 255, 255, 255, 127);
    qw(s_trace[9], 600, 0, 2, 1);
    qw(s_trace[10], 0, 0, 1, 1);
    qw(s_trace[11], 1, 2, 3, 127);
}

static const uint32_t (*streamOf(const float (*v)[4]))[4]
{
    return (const uint32_t (*)[4])(const void *)v;
}

static void expectVertex(const char *what, const RdPlainVtx *o, float hx, float hy, float hz,
                         float hw, int32_t gx, int32_t gy, int32_t gz, float s, float t, float q,
                         const uint32_t rgba[4], uint32_t inside)
{
    CHECK(o->h[0] == hx && o->h[1] == hy && o->h[2] == hz && o->h[3] == hw,
          "%s: h %g %g %g %g, expected %g %g %g %g", what, o->h[0], o->h[1], o->h[2], o->h[3], hx,
          hy, hz, hw);
    CHECK(o->gx == gx && o->gy == gy && o->gz == gz, "%s: GS %d %d %d, expected %d %d %d", what,
          o->gx, o->gy, o->gz, gx, gy, gz);
    CHECK(o->stq[0] == s && o->stq[1] == t && o->stq[2] == q, "%s: STQ %g %g %g, expected %g %g %g",
          what, o->stq[0], o->stq[1], o->stq[2], s, t, q);
    CHECK(memcmp(o->rgba, rgba, sizeof(o->rgba)) == 0, "%s: RGBA %u %u %u %u", what, o->rgba[0],
          o->rgba[1], o->rgba[2], o->rgba[3]);
    CHECK(o->inside == inside, "%s: inside %u, expected %u", what, o->inside, inside);
}

static void t1(void)
{
    IcoVuCB cb;
    sceneCb(&cb);
    traceVertices();
    const uint32_t (*st)[4] = streamOf((const float (*)[4])s_trace);
    RdPlainVtx o;
    /* v0: h = (16*1.5 + 2048*2, 16*-2 + 2048*2, 3145728*2 - 3145728, 2) =
     * (4120, 4064, 3145728, 2); q = 1/2: p = (2060, 2032, 1572864), GS
     * (32960, 32512, 25165824); STQ ((0.25 + 0.5) / 2, (0.75 + 0.25) / 2,
     * (1 + 0) / 2); inside (0 < 2060, 2032 < 4094, 0 < 2 < 16777214) */
    const uint32_t c0[4] = {200, 100, 50, 127}, c1[4] = {10, 20, 30, 127};
    const uint32_t c2[4] = {255, 255, 255, 127}, c3[4] = {1, 2, 3, 127};
    rd_plain_prelit_vertex(&cb, st, 12, 0, ICO_VU_CLIP_REGION, &o);
    expectVertex("v0 code 32", &o, 4120, 4064, 3145728, 2, 32960, 32512, 25165824, 0.375f, 0.5f,
                 0.5f, c0, 1);
    CHECK(o.p[0] == 2060.0f && o.p[1] == 2032.0f && o.gsOk == 1u && o.clipf == 0u,
          "v0: p %g %g gsOk %u clipf %u", o.p[0], o.p[1], o.gsOk, o.clipf);
    uint32_t w[RD_PLAIN_REC_WORDS];
    rd_plain_record_words(&o, w);
    const uint32_t want0[RD_PLAIN_REC_WORDS] = {
        fb(4120.0f), fb(4064.0f), fb(3145728.0f), fb(2.0f),
        fb(2060.0f), fb(2032.0f), 25165824u,      200u | (100u << 8) | (50u << 16) | (127u << 24),
        fb(0.375f),  fb(0.5f),    fb(0.5f),       3u};
    CHECK(memcmp(w, want0, sizeof(w)) == 0, "v0's record words");
    /* v1: h = (-64 + 8192, 64 + 8192, 3145728 * 3, 4); q = 1/4: GS
     * (32512, 33024, 37748736); STQ (1/4, 0.75/4, 1/4) */
    rd_plain_prelit_vertex(&cb, st, 12, 1, ICO_VU_CLIP_REGION, &o);
    expectVertex("v1 code 32", &o, 8128, 8256, 9437184, 4, 32512, 33024, 37748736, 0.25f, 0.1875f,
                 0.25f, c1, 1);
    /* v2: (4096, 4096, 3145728, 2): GS (32768, 32768, 25165824); STQ (0.25,
     * 0.125, 0.5) */
    rd_plain_prelit_vertex(&cb, st, 12, 2, ICO_VU_CLIP_REGION, &o);
    expectVertex("v2 code 32", &o, 4096, 4096, 3145728, 2, 32768, 32768, 25165824, 0.25f, 0.125f,
                 0.5f, c2, 1);
    /* v3: x = 9600 + 4096 = 13696, p.x = 6848 >= 4094: outside in code 32,
     * GS X 109568 (the 16-bit wrap is the GS's, not the record's) */
    rd_plain_prelit_vertex(&cb, st, 12, 3, ICO_VU_CLIP_REGION, &o);
    expectVertex("v3 code 32", &o, 13696, 4096, 3145728, 2, 109568, 32768, 25165824, 0.25f, 0.125f,
                 0.5f, c3, 0);
    rd_plain_record_words(&o, w);
    CHECK(w[11] == 2u, "v3 code 32: flags %u, expected 2 (gsOk, not inside)", w[11]);
    /* code 34: no region test */
    rd_plain_prelit_vertex(&cb, st, 12, 3, ICO_VU_CLIP_NONE, &o);
    expectVertex("v3 code 34", &o, 13696, 4096, 3145728, 2, 109568, 32768, 25165824, 0.25f, 0.125f,
                 0.5f, c3, 1);
}

static void t2(void)
{
    IcoVuCB cb;
    sceneCb(&cb);
    float v[3][4];
    /* traceScissor's v3: pos (256, 0, 2, 1): M2 * pos = (4, 0, 1, 2): +x
     * (4 > |2|); h = (16 * 256 + 4096, 4096, 3145728, 2) with pos.w = 1 */
    qw(v[0], 256, 0, 2, 1);
    qw(v[1], 1, 0, 1, 1);
    qw(v[2], 80, 96, 128, 127);
    RdPlainVtx o;
    rd_plain_prelit_vertex(&cb, streamOf((const float (*)[4])v), 3, 0, ICO_VU_CLIP_SCISSOR, &o);
    CHECK(o.clipf == 1u, "scissor: clip flags %u, expected 1 (+x)", o.clipf);
    CHECK(o.h[0] == 8192.0f && o.h[3] == 2.0f && o.inside == 1u, "scissor: h.x %g w %g inside %u",
          o.h[0], o.h[3], o.inside);
    /* pos.w = 2: h takes it (the scissor loop's w), M2 too: (4, 0, -2, 2):
     * z within; x past */
    qw(v[0], 256, 0, 2, 2);
    rd_plain_prelit_vertex(&cb, streamOf((const float (*)[4])v), 3, 0, ICO_VU_CLIP_SCISSOR, &o);
    CHECK(o.h[2] == 0.0f && o.clipf == 1u, "scissor w 2: h.z %g (3145728 * (2 - 2)), flags %u",
          o.h[2], o.clipf);
    /* the same vertex in code 34 ignores pos.w (vf00.w): h.z = 3145728 */
    rd_plain_prelit_vertex(&cb, streamOf((const float (*)[4])v), 3, 0, ICO_VU_CLIP_NONE, &o);
    CHECK(o.h[2] == 3145728.0f && o.clipf == 0u, "code 34 w 2: h.z %g flags %u", o.h[2], o.clipf);
    /* -x, +y, -y, +z, -z one at a time through M2 (w = z = 2) */
    const float pv[5][3] = {{-256, 0, 2}, {0, 256, 2}, {0, -256, 2}, {0, 0, 6}, {0, 0, 0.5f}};
    /* (-4, 0, 1, 2): -x; (0, 4, 1, 2): +y; (0, -4, 1, 2): -y; z = 6: (0, 0,
       9, 6), +z; z = 0.5: (0, 0, -2, 0.5), -z */
    const uint32_t flags[5] = {2u, 4u, 8u, 16u, 32u};
    for (int i = 0; i < 5; i++) {
        qw(v[0], pv[i][0], pv[i][1], pv[i][2], 1);
        rd_plain_prelit_vertex(&cb, streamOf((const float (*)[4])v), 3, 0, ICO_VU_CLIP_SCISSOR, &o);
        CHECK(o.clipf == flags[i], "scissor case %d: flags %u, expected %u", i, o.clipf, flags[i]);
    }
}

static void t3(void)
{
    CHECK(rd_plain_ftoi(2147483648.0f) == INT32_MAX, "ftoi 2^31");
    CHECK(rd_plain_ftoi(-2147483648.0f) == INT32_MIN, "ftoi -2^31");
    CHECK(rd_plain_ftoi(-2147483904.0f) == INT32_MIN, "ftoi below -2^31");
    CHECK(rd_plain_ftoi(bf(0x7FC00000u)) == INT32_MIN, "ftoi NaN (the shader's 0x80000000)");
    CHECK(rd_plain_ftoi(bf(0xFFC00000u)) == INT32_MIN, "ftoi -NaN");
    CHECK(rd_plain_ftoi(1.9f) == 1 && rd_plain_ftoi(-1.9f) == -1, "ftoi truncates");
    CHECK(rd_plain_ftoi(2147483520.0f) == 2147483520, "ftoi the largest float under 2^31");
    CHECK(rd_plain_ftoi4(2.0625f) == 33 && rd_plain_ftoi4(134217728.0f) == INT32_MAX,
          "ftoi4 2.0625, 2^27");
    CHECK(fb(rd_plain_rcp(0.0f)) == 0x7F7FFFFFu, "rcp 0: +Fmax, 0x%08X", fb(rd_plain_rcp(0.0f)));
    CHECK(fb(rd_plain_rcp(-0.0f)) == 0xFF7FFFFFu, "rcp -0: -Fmax");
    CHECK(fb(rd_plain_rcp(bf(0x00000100u))) == 0x7F7FFFFFu, "rcp of a denormal: +Fmax");
    CHECK(fb(rd_plain_rcp(bf(0x80400000u))) == 0xFF7FFFFFu, "rcp of a negative denormal: -Fmax");
    CHECK(rd_plain_rcp(2.0f) == 0.5f && rd_plain_rcp(-4.0f) == -0.25f, "rcp 2, -4");

    IcoVuCB cb;
    sceneCb(&cb);
    float v[6][4];
    memset(v, 0, sizeof(v));
    /* behind the eye: z = -2, w' = -2: no GS position, outside */
    qw(v[0], 1, 1, -2, 1);
    RdPlainVtx o;
    rd_plain_prelit_vertex(&cb, streamOf((const float (*)[4])v), 6, 0, ICO_VU_CLIP_REGION, &o);
    CHECK(o.gsOk == 0u && o.inside == 0u, "behind the eye: gsOk %u inside %u", o.gsOk, o.inside);
    /* a vertex past the stream reads zeros: h = mem[19] = (0, 0, -3145728,
     * 0), q = +Fmax, p.z = -inf: GS Z 0x80000000, no GS position; Q
     * (0 + 0) * Fmax = 0 */
    rd_plain_prelit_vertex(&cb, streamOf((const float (*)[4])v), 6, 5, ICO_VU_CLIP_REGION, &o);
    CHECK(o.h[2] == -3145728.0f && o.h[3] == 0.0f && o.gz == INT32_MIN && o.gsOk == 0u &&
              o.stq[2] == 0.0f && o.inside == 0u,
          "past the stream: h.z %g w %g gz %d gsOk %u", o.h[2], o.h[3], o.gz, o.gsOk);
    /* Z saturated in front of the eye: z' huge (z just above w) is not
       reachable through this M, so a matrix of its own: z' = 2^40 z */
    IcoVuCB big = cb;
    qw(big.mem[18], 2048, 2048, 1099511627776.0f, 1);
    qw(big.mem[19], 0, 0, 0, 0);
    qw(v[0], 0, 0, 1, 1);
    rd_plain_prelit_vertex(&big, streamOf((const float (*)[4])v), 6, 0, ICO_VU_CLIP_NONE, &o);
    CHECK(o.gz == INT32_MAX && o.gsOk == 0u, "Z saturated: gz %d gsOk %u", o.gz, o.gsOk);
    /* the batch addressing: 2 vertices a batch (draw.w), a head of 1 qword
       (batch.x), a tail of 2 (batch.y), draw.x 1: vertex 3 is batch 1's
       second: 1 + 1 * (1 + 2 * 3 + 2) + 1 + 1 * 3 = 14 */
    float s[20][4];
    memset(s, 0, sizeof(s));
    qw(s[14], 1.5f, -2, 2, 1);
    qw(s[15], 0.25f, 0.75f, 1, 0);
    qw(s[16], 200, 100, 50, 127);
    IcoVuCB bc = cb;
    bc.draw[0] = 1;
    bc.draw[3] = 2;
    bc.batch[0] = 1;
    bc.batch[1] = 2;
    rd_plain_prelit_vertex(&bc, streamOf((const float (*)[4])s), 20, 3, ICO_VU_CLIP_REGION, &o);
    CHECK(o.gx == 32960 && o.gy == 32512 && o.rgba[0] == 200u,
          "batch addressing: GS %d %d R %u (vertex 3 at qword 14)", o.gx, o.gy, o.rgba[0]);
}

/* a little LCG (the same draws on every run) */
static uint32_t s_rng = 12345u;

static float rnd(float lo, float hi)
{
    s_rng = s_rng * 1664525u + 1013904223u;
    return lo + (hi - lo) * (float)(s_rng >> 8) * (1.0f / 16777216.0f);
}

/* x and y within +-400, z (the clip w) within 0.6 .. 12: about a sixth of
   the vertices fall outside the region test's 0 .. 4094 (16 |x| / z >
   2046); every tenth draw's z a power of two (the quotient exact on both
   dividers) */
static uint32_t s_draws;

static void randomVertex(float (*v)[4])
{
    const float z = s_draws++ % 10u == 0u ? (rnd(0, 1) < 0.5f ? 2.0f : 4.0f) : rnd(0.6f, 12);
    qw(v[0], rnd(-400, 400), rnd(-400, 400), z, 1);
    qw(v[1], rnd(-4, 4), rnd(-4, 4), 1, rnd(0, 1) < 0.2f ? 0.0f : 1.0f);
    qw(v[2], (float)(int)rnd(0, 255), (float)(int)rnd(0, 255), (float)(int)rnd(0, 255), 127);
}

static void t4(void)
{
    IcoVuCB cb;
    sceneCb(&cb);
    uint32_t inside = 0;
    for (int i = 0; i < 2000; i++) {
        float v[3][4];
        randomVertex(v);
        RdPlainVtx o;
        rd_plain_prelit_vertex(&cb, streamOf((const float (*)[4])v), 3, 0, ICO_VU_CLIP_REGION, &o);
        float h[4], lo[4], hi[4];
        vu1ref_region_position(VU1REF_CARD_NORMAL, (const float (*)[4])cb.mem, NULL,
                               (const float (*)[4])v, h, lo, hi);
        CHECK(memcmp(h, o.h, sizeof(h)) == 0, "random %d: h differs from the card test's", i);
        const int in = vu1ref_region_inside_at(h, lo, hi);
        CHECK((uint32_t)in == o.inside, "random %d: inside %u, the card test's %d", i, o.inside,
              in);
        inside += o.inside;
    }
    CHECK(inside > 100u && inside < 1900u, "t4: %u of 2000 inside (both verdicts reached)", inside);
}

static bool nearRel(float a, float b)
{
    if (a == b) {
        return true;
    }
    const double big = fabs((double)a) > fabs((double)b) ? fabs((double)a) : fabs((double)b);
    return fabs((double)a - (double)b) <= big * (1.0 / 1048576.0);
}

static VuBatchOut s_out;

static void t5(void)
{
    IcoVuCB cb;
    sceneCb(&cb);
    Vu1Ref r;
    float m[12][4];
    memset(m, 0, sizeof(m));
    memcpy(m, cb.mem[16], 8 * sizeof(m[0])); /* M and M2 (mem[16..23]) */
    const int codes[3] = {32, 34, 36};
    const uint32_t modes[3] = {ICO_VU_CLIP_REGION, ICO_VU_CLIP_NONE, ICO_VU_CLIP_SCISSOR};
    uint32_t same = 0, other = 0;
    for (int c = 0; c < 3; c++) {
        for (int b = 0; b < 20; b++) {
            enum { N = 60 };

            float in[1 + 3 * N][4];
            memset(in, 0, sizeof(in));
            uint32_t t = 0x8000u | N;
            memcpy(&in[0][0], &t, 4);
            for (int k = 0; k < N; k++) {
                randomVertex(&in[1 + 3 * k]);
            }
            vu1ref_init(&r);
            const float uv[4] = {0.5f, 0.25f, 0, 0};
            vu1ref_set_uv_offset(&r, uv);
            vu1ref_normal_set_matrix(&r, (const float (*)[4])m);
            r.vi[9] = 0;
            vu1ref_normal_c(&r, codes[c], (const float (*)[4])in, &s_out);
            CHECK(s_out.count == N, "code %d: %d vertices out", codes[c], s_out.count);
            for (int k = 0; k < N && k < s_out.count; k++) {
                RdPlainVtx o;
                rd_plain_prelit_vertex(&cb, streamOf((const float (*)[4]) & in[1]), 3u * N,
                                       (uint32_t)k, modes[c], &o);
                const VuGsVertex *g = &s_out.v[k];
                const bool q = ps2_div(1.0f, o.h[3]) == rd_plain_rcp(o.h[3]);
                same += q;
                other += !q;
                const bool xyz = g->xyz[0] == o.gx && g->xyz[1] == o.gy && g->xyz[2] == o.gz;
                const bool stq = fb(g->stq[0]) == fb(o.stq[0]) && fb(g->stq[1]) == fb(o.stq[1]) &&
                                 fb(g->stq[2]) == fb(o.stq[2]);
                bool col = true;
                for (int i = 0; i < 4; i++) {
                    col = col && ((uint32_t)g->rgba[i] & 255u) == o.rgba[i];
                }
                CHECK(col, "code %d vertex %d: the colour differs", codes[c], k);
                CHECK(g->clipFlags == o.clipf, "code %d vertex %d: clip flags %u, the PS2's %u",
                      codes[c], k, o.clipf, g->clipFlags);
                if (q) {
                    CHECK(xyz && stq && (uint32_t)g->inside == o.inside,
                          "code %d vertex %d: the same quotient, other words (GS %d %d %d against "
                          "%d %d %d)",
                          codes[c], k, o.gx, o.gy, o.gz, g->xyz[0], g->xyz[1], g->xyz[2]);
                    continue;
                }
                const int32_t z = o.gz < 0 ? -o.gz : o.gz;
                const int32_t zb = (z >> 20) > 1 ? (z >> 20) : 1;
                CHECK(abs(g->xyz[0] - o.gx) <= 1 && abs(g->xyz[1] - o.gy) <= 1 &&
                          abs(g->xyz[2] - o.gz) <= zb,
                      "code %d vertex %d: GS %d %d %d, the PS2's %d %d %d (past 1/16 px or Z's "
                      "bound)",
                      codes[c], k, o.gx, o.gy, o.gz, g->xyz[0], g->xyz[1], g->xyz[2]);
                CHECK(nearRel(g->stq[0], o.stq[0]) && nearRel(g->stq[1], o.stq[1]) &&
                          nearRel(g->stq[2], o.stq[2]),
                      "code %d vertex %d: STQ past 2^-20", codes[c], k);
            }
        }
    }
    printf("rd_plain_eval_test: t5: %u vertices with the PS2's quotient the IEEE one, %u with "
           "another (within the bound)\n",
           same, other);
    CHECK(same > 0u, "t5: no vertex with the same quotient");
}

static void t6(void)
{
    IcoVuCB cb;
    sceneCb(&cb);

    enum { N = 40 };

    float v[3 * N][4];
    for (int k = 0; k < N; k++) {
        randomVertex(&v[3 * k]);
    }
    /* vertex 7's w' = 3: q = 1/3, whose bits round to nearest and toward
       zero differ */
    qw(v[3 * 7], 5, 7, 3, 1);
    cb.rec[2] = 5; /* the entry's first vertex */
    static uint32_t words[N - 5][RD_PLAIN_REC_WORDS];
    fesetround(FE_TOWARDZERO);
    rd_plain_prelit_records(&cb, streamOf((const float (*)[4])v), 3u * N, N - 5, words);
    CHECK(fegetround() == FE_TOWARDZERO, "the caller's rounding mode not put back");
    RdPlainVtx z;
    rd_plain_prelit_vertex(&cb, streamOf((const float (*)[4])v), 3u * N, 7, ICO_VU_CLIP_REGION, &z);
    fesetround(FE_TONEAREST);
    for (uint32_t id = 0; id < N - 5u; id++) {
        RdPlainVtx o;
        rd_plain_prelit_vertex(&cb, streamOf((const float (*)[4])v), 3u * N, 5u + id,
                               ICO_VU_CLIP_REGION, &o);
        uint32_t w[RD_PLAIN_REC_WORDS];
        rd_plain_record_words(&o, w);
        CHECK(memcmp(w, words[id], sizeof(w)) == 0, "records: vertex %u's words", 5u + id);
    }
    RdPlainVtx n;
    rd_plain_prelit_vertex(&cb, streamOf((const float (*)[4])v), 3u * N, 7, ICO_VU_CLIP_REGION, &n);
    CHECK(fb(n.p[0]) != fb(z.p[0]) || fb(n.stq[2]) != fb(z.stq[2]),
          "toward zero gave round to nearest's bits for 1/3 (the mode not taken)");
}

static void t7(void)
{
    IcoVuCB cb;
    sceneCb(&cb);
    traceVertices();
    RdPlainVtx o;
    rd_plain_prelit_vertex(&cb, streamOf((const float (*)[4])s_trace), 12, 0, ICO_VU_CLIP_REGION,
                           &o);
    uint32_t a[RD_PLAIN_REC_WORDS], b[RD_PLAIN_REC_WORDS];
    rd_plain_record_words(&o, a);
    RdPlainDiff d;
    memset(&d, 0, sizeof(d));
    memcpy(b, a, sizeof(b));
    CHECK(rd_plain_compare(a, b, "same", &d) == RD_PLAIN_SAME, "the same words");
    CHECK(rd_plain_gate_pass(&d), "the gate on the same words");
    b[0] = a[0] + 1u; /* one ULP of h.x */
    CHECK(rd_plain_compare(a, b, "ulp", &d) == RD_PLAIN_WITHIN, "one ULP of h");
    CHECK(strstr(d.first, "ulp: 1 words differ, the first word 0 (h)") != NULL, "first: %s",
          d.first);
    memcpy(b, a, sizeof(b));
    b[7] = a[7] + 1u; /* R one level */
    CHECK(rd_plain_compare(a, b, "level", &d) == RD_PLAIN_WITHIN, "a colour level");
    b[7] = a[7] + 2u;
    CHECK(rd_plain_compare(a, b, "levels", &d) == RD_PLAIN_PAST, "two colour levels");
    memcpy(b, a, sizeof(b));
    b[4] = fb(2060.125f); /* GS X 32962: two sixteenths */
    CHECK(rd_plain_compare(a, b, "x", &d) == RD_PLAIN_PAST, "GS X two sixteenths apart");
    memcpy(b, a, sizeof(b));
    b[4] = a[4] + 1u; /* p.x one ULP: GS X the same */
    CHECK(rd_plain_compare(a, b, "x ulp", &d) == RD_PLAIN_WITHIN, "p.x one ULP");
    memcpy(b, a, sizeof(b));
    b[11] = a[11] ^ 1u;
    CHECK(rd_plain_compare(a, b, "flag", &d) == RD_PLAIN_PAST, "a flag");
    memcpy(b, a, sizeof(b));
    b[6] = a[6] + 1u;
    CHECK(rd_plain_compare(a, b, "z", &d) == RD_PLAIN_WITHIN, "Z one apart");
    memcpy(b, a, sizeof(b));
    b[8] = fb(0.0f);
    a[8] = fb(-0.0f);
    CHECK(rd_plain_compare(a, b, "zeros", &d) == RD_PLAIN_WITHIN, "-0 against +0");
    CHECK(d.vertices == 9u && d.past == 3u && d.within == 5u,
          "counts: %llu vertices, %llu within, "
          "%llu past",
          (unsigned long long)d.vertices, (unsigned long long)d.within, (unsigned long long)d.past);
    CHECK(d.field[RD_PLAIN_F_H] == 1u && d.field[RD_PLAIN_F_P] == 2u &&
              d.field[RD_PLAIN_F_Z] == 1u && d.field[RD_PLAIN_F_RGBA] == 2u &&
              d.field[RD_PLAIN_F_STQ] == 1u && d.field[RD_PLAIN_F_FLAGS] == 1u && d.differ == 8u,
          "the fields' counts");
    CHECK(d.xyMax == 2u && d.rgbaMax == 2u, "largest: X %u, colour %u", d.xyMax, d.rgbaMax);
    CHECK(rd_plain_gate_pass(&d) == false, "the gate with vertices past the bound");
    RdPlainDiff w;
    memset(&w, 0, sizeof(w));
    w.vertices = 1;
    w.differ = 1;
    w.within = 1;
    CHECK(rd_plain_gate_pass(&w) == !RD_PLAIN_EXACT,
          "the gate on a difference within the bound (RD_PLAIN_EXACT %d)", RD_PLAIN_EXACT);
    CHECK(strcmp(rd_plain_field_name(rd_plain_word_field(10)), "STQ") == 0 &&
              strcmp(rd_plain_field_name(rd_plain_word_field(7)), "RGBA") == 0,
          "the field names");
}

static void frameCb(IcoFrameCB *fr)
{
    memset(fr, 0, sizeof(*fr));
    qw(fr->target, 640, 448, 1.0f / 640.0f, 1.0f / 448.0f);
    qw(fr->origin, 2048 - 320, 2048 - 224, 0, 0);
    qw(fr->frame, 1, 256, 224, 0.5f);
    qw(fr->vp, 2.0f / 1024.0f, 2.0f / 512.0f, 1, 1);
}

static void triOf(const IcoVuCB *cb, const IcoFrameCB *fr, const uint32_t (*bones)[4],
                  uint32_t first, uint32_t mode, RdPlainTri *t)
{
    RdPlainVtx v[3];
    for (uint32_t i = 0; i < 3; i++) {
        rd_plain_prelit_vertex(cb, streamOf((const float (*)[4])s_trace), 12, first + i, mode,
                               &v[i]);
    }
    const RdPlainTriIn in = {cb,   fr, bones, streamOf((const float (*)[4])s_trace), 12, 0,
                             NULL, 0,  0};
    rd_plain_tri(&in, first + 2u, &v[0], &v[1], &v[2], t);
}

static void t8(void)
{
    IcoVuCB cb;
    sceneCb(&cb);
    traceVertices();
    IcoFrameCB fr;
    frameCb(&fr);
    cb.rec[3] = ICO_VU_CLIP_REGION | ICO_VU_TRI_CHAIN | ICO_VU_TRI_HIDE;
    RdPlainTri t;
    /* v0 v1 v2 (GS 2060,2032; 2032,2064; 2048,2048): texels from the
     * centre (px - 2048) + 0.5: (12.5, -15.5), (-15.5, 16.5), (0.5, 0.5);
     * anchor 0; d1 = (-28, 32), d2 = (-12, 16), det -64: g = (-0.25, 0.5,
     * -0.1875, 0.4375).  Colour across (b - a) g.x + (c - a) g.y: R
     * -190 * -0.25 + 55 * 0.5 = 75, G 20 + 77.5, B 5 + 102.5; down: R
     * 35.625 + 24.0625, G 15 + 67.8125, B 3.75 + 89.6875.  STQ across: S
     * 0.03125 - 0.0625, T 0.078125 - 0.1875, Q 0.0625; down: S 0.0234375 -
     * 0.0546875, T 0.05859375 - 0.1640625, Q 0.046875 */
    triOf(&cb, &fr, NULL, 0, ICO_VU_CLIP_REGION, &t);
    const uint32_t wantA[RD_PLAIN_REC_WORDS] = {
        RD_PLAIN_TF_GSPOS, 200u | (100u << 8) | (50u << 16) | (127u << 24),
        fb(12.5f),         fb(-15.5f),
        fb(-0.03125f),     fb(-0.109375f),
        fb(0.0625f),       fb(0.0f),
        fb(-0.03125f),     fb(-0.10546875f),
        fb(0.046875f),     fb(0.0f)};
    const uint32_t wantB[RD_PLAIN_REC_WORDS] = {fb(0.375f),   fb(0.5f),     fb(0.5f),     fb(0.0f),
                                                fb(75.0f),    fb(97.5f),    fb(107.5f),   fb(0.0f),
                                                fb(59.6875f), fb(82.8125f), fb(93.4375f), fb(0.0f)};
    for (uint32_t i = 0; i < RD_PLAIN_REC_WORDS; i++) {
        CHECK(t.a[i] == wantA[i], "t8 slot A word %u: 0x%08X, expected 0x%08X (%g)", i, t.a[i],
              wantA[i], bf(wantA[i]));
        CHECK(t.b[i] == wantB[i], "t8 slot B word %u: 0x%08X, expected 0x%08X (%g)", i, t.b[i],
              wantB[i], bf(wantB[i]));
    }
    RdPlainTriDiff d;
    memset(&d, 0, sizeof(d));
    CHECK(rd_plain_tri_compare(&t, wantA, wantB, NULL, "same", &d) == RD_PLAIN_SAME,
          "t8 compare same");
    /* clip mode none: every GS X, Y within 16 bits: WRAP and EXACT */
    cb.rec[3] = ICO_VU_CLIP_NONE | ICO_VU_TRI_CHAIN | ICO_VU_TRI_HIDE;
    triOf(&cb, &fr, NULL, 0, ICO_VU_CLIP_NONE, &t);
    CHECK(t.a[0] == (RD_PLAIN_TF_GSPOS | RD_PLAIN_TF_WRAP | RD_PLAIN_TF_EXACT),
          "t8 code 34 flags 0x%X", t.a[0]);
    /* the scissor: v1's M2 * pos is (-1/16, 1/16, 2 * 4 - 3, 4): +z (5 > 4),
       so SCISSOR_COMMON's corner code 2, EXACT (every GS position), CUT */
    cb.rec[3] = ICO_VU_CLIP_SCISSOR | ICO_VU_TRI_CHAIN | ICO_VU_TRI_HIDE;
    triOf(&cb, &fr, NULL, 0, ICO_VU_CLIP_SCISSOR, &t);
    CHECK(t.a[0] == (RD_PLAIN_TF_GSPOS | (2u << RD_PLAIN_TF_AT_SHIFT) | RD_PLAIN_TF_EXACT |
                     RD_PLAIN_TF_CUT),
          "t8 code 36 flags 0x%X", t.a[0]);
    /* v1 v2 v3 in code 32: v3 outside (GS X 6848): the region rule's cut
       path decides (t9 works such triangles out); the compare takes every
       flag: a rule bit or the card bit apart is past the bound */
    cb.rec[3] = ICO_VU_CLIP_REGION | ICO_VU_TRI_CHAIN | ICO_VU_TRI_HIDE;
    triOf(&cb, &fr, NULL, 1, ICO_VU_CLIP_REGION, &t);
    uint32_t ga[RD_PLAIN_REC_WORDS];
    memcpy(ga, t.a, sizeof(ga));
    ga[0] ^= 1u;
    CHECK(rd_plain_tri_compare(&t, ga, t.b, NULL, "rule", &d) == RD_PLAIN_PAST,
          "t8: a rule bit apart not past the bound");
    ga[0] ^= 1u | RD_PLAIN_TF_CARD;
    CHECK(rd_plain_tri_compare(&t, ga, t.b, NULL, "card", &d) == RD_PLAIN_PAST,
          "t8: the card bit apart not past the bound");
    cb.draw[2] |= ICO_VU_BEHIND_EYE;
    triOf(&cb, &fr, NULL, 1, ICO_VU_CLIP_REGION, &t);
    CHECK((t.a[0] & RD_PLAIN_TF_RULE_MASK) == RD_PLAIN_RULE_CLIP, "t8 photo camera: flags 0x%X",
          t.a[0]);
    cb.draw[2] &= ~(uint32_t)ICO_VU_BEHIND_EYE;
    /* the draw's marks: HIDE (under VU_TRI_HIDE) and LATER (under the chain,
       every GS position, Z below 0xF0000000) */
    cb.mark[1] = ICO_VU_MARK_HIDE | ICO_VU_MARK_LATER;
    triOf(&cb, &fr, NULL, 0, ICO_VU_CLIP_REGION, &t);
    CHECK(t.a[0] == (RD_PLAIN_TF_GSPOS | RD_PLAIN_TF_HIDDEN | RD_PLAIN_TF_LATER),
          "t8 marks: flags 0x%X", t.a[0]);
    cb.mark[1] = 0;
    /* the card bit of kick 2: vu_strip (first kick 2, 1 kick covered, qword
       0), bit 0 of VuBoneCB qword 0 */
    static uint32_t bones[240][4];
    bones[0][0] = 1u;
    cb.strip[0] = 2;
    cb.strip[2] = 1;
    cb.strip[3] = 0;
    triOf(&cb, &fr, (const uint32_t (*)[4])bones, 0, ICO_VU_CLIP_REGION, &t);
    CHECK((t.a[0] & RD_PLAIN_TF_CARD) != 0u, "t8 card: flags 0x%X", t.a[0]);
    cb.mark[1] = ICO_VU_MARK_JOINED;
    triOf(&cb, &fr, (const uint32_t (*)[4])bones, 0, ICO_VU_CLIP_REGION, &t);
    CHECK((t.a[0] & RD_PLAIN_TF_CARD) == 0u, "t8 card of a joined strip: flags 0x%X", t.a[0]);
    cb.mark[1] = 0;
    memset(cb.strip, 0, sizeof(cb.strip));
    /* the chain plane +x at offset 0: distances 1.5, -4, 0 (not all past);
       a1.w 1.5, across (-5.5)(-0.25) + (-1.5)(0.5) = 0.625, down
       (-5.5)(-0.1875) + (-1.5)(0.4375) = 0.375 */
    cb.batch[2] = 1u;
    cb.batch[3] = fb(0.0f);
    triOf(&cb, &fr, NULL, 0, ICO_VU_CLIP_REGION, &t);
    CHECK(t.b[3] == fb(1.5f) && t.a[7] == fb(0.625f) && t.a[11] == fb(0.375f) &&
              (t.a[0] & RD_PLAIN_TF_PAST) == 0u,
          "t8 chain plane: a1.w %g x1.w %g y1.w %g flags 0x%X", bf(t.b[3]), bf(t.a[7]), bf(t.a[11]),
          t.a[0]);
    cb.batch[3] = fb(-10.0f); /* every distance x - 10 < 0 */
    triOf(&cb, &fr, NULL, 0, ICO_VU_CLIP_REGION, &t);
    CHECK((t.a[0] & RD_PLAIN_TF_PAST) != 0u, "t8 past the plane: flags 0x%X", t.a[0]);
    cb.batch[2] = cb.batch[3] = 0;
    /* no exact viewport: no planes (slot B all 0, r 0) */
    fr.vp[0] = 0.0f;
    triOf(&cb, &fr, NULL, 0, ICO_VU_CLIP_REGION, &t);
    CHECK(t.b[4] == 0u && t.a[2] == 0u && t.a[1] == 0u, "t8 without the exact viewport");
    /* the compare's bound: a plane word 2^-18 apart within, 2^-10 past */
    frameCb(&fr);
    triOf(&cb, &fr, NULL, 0, ICO_VU_CLIP_REGION, &t);
    uint32_t gb[RD_PLAIN_REC_WORDS];
    memcpy(gb, t.b, sizeof(gb));
    gb[4] = fb(75.0f * (1.0f + 1.0f / 262144.0f));
    CHECK(rd_plain_tri_compare(&t, t.a, gb, NULL, "near", &d) == RD_PLAIN_WITHIN, "t8 within");
    gb[4] = fb(75.0f * (1.0f + 1.0f / 1024.0f));
    CHECK(rd_plain_tri_compare(&t, t.a, gb, NULL, "far", &d) == RD_PLAIN_PAST, "t8 past");
    CHECK(d.triangles == 5u && d.ticked == 0u && d.past == 3u && d.within == 1u &&
              d.field[RD_PLAIN_T_X0] == 2u && d.field[RD_PLAIN_T_FLAGS] == 2u &&
              !rd_plain_tri_gate_pass(&d),
          "t8 counts: %llu triangles, %llu with slot C, %llu past, %llu within",
          (unsigned long long)d.triangles, (unsigned long long)d.ticked, (unsigned long long)d.past,
          (unsigned long long)d.within);
}

/* t9's three vertices (pos, ST, colour), corner by corner */
static float s_t9[9][4];

static void t9Vertex(uint32_t i, float x, float y, float z)
{
    qw(s_t9[3u * i], x, y, z, 1);
    qw(s_t9[3u * i + 1u], 0, 0, 1, 0);
    qw(s_t9[3u * i + 2u], 128, 128, 128, 128);
}

static void t9Tri(const IcoVuCB *cb, const IcoFrameCB *fr, RdPlainVtx v[3], RdPlainTri *t)
{
    const uint32_t (*st)[4] = streamOf((const float (*)[4])s_t9);
    for (uint32_t i = 0; i < 3; i++) {
        rd_plain_prelit_vertex(cb, st, 9, i, ICO_VU_CLIP_REGION, &v[i]);
    }
    const RdPlainTriIn in = {cb, fr, NULL, st, 9, 0, NULL, 0, 0};
    rd_plain_tri(&in, 2u, &v[0], &v[1], &v[2], t);
}

static void t9(void)
{
    IcoVuCB cb;
    sceneCb(&cb);
    cb.rec[3] = ICO_VU_CLIP_REGION | ICO_VU_TRI_CHAIN | ICO_VU_TRI_HIDE;
    cb.tri[2] = ~0u; /* no slot C */
    qw(cb.hi, 4094, 4094, 0, 16777214);
    IcoFrameCB fr;
    frameCb(&fr);
    fr.z[0] = 1.0f / 4294967296.0f; /* D24S8's 2^-32 */
    /* the positions: vu_ndc(px) = ((px - 2048) + 0.5) * (2 / 1024, -2 / 512);
       the picture GS 1792 .. 2304 by 1824 .. 2272: x -0.4990234375 ..
       0.5009765625, y 0.873046875 .. -0.876953125; the frame 1728 .. 2368
       across: -0.6240234375 .. 0.6259765625 (wider: 1728 < 1792) */
    float e[4];
    rd_plain_picture_ndc(&fr, e);
    CHECK(e[0] == -0.4990234375f && e[1] == 0.5009765625f && e[2] == 0.873046875f &&
              e[3] == -0.876953125f,
          "t9 picture: %g %g %g %g", e[0], e[1], e[2], e[3]);
    rd_plain_frame_ndc(&fr, e);
    CHECK(e[0] == -0.6240234375f && e[1] == 0.6259765625f && rd_plain_frame_wider(&fr) == 1u,
          "t9 frame: %g %g, wider %u", e[0], e[1], rd_plain_frame_wider(&fr));
    CHECK(rd_plain_gs_depth(0x80000000u, fr.z[0]) == 0.5f &&
              rd_plain_gs_depth(0xFFFF0000u, 1.0f / 8589934592.0f) == 0.99609375f &&
              rd_plain_gs_depth(0x01000000u, 1.0f / 16777216.0f) == 16777215.0f / 16777216.0f,
          "t9 gs_depth");
    RdPlainVtx v[3];
    RdPlainTri t;
    /* 1. a drop: (0, 0, 1), (10, 0, 1), (200, 10, 1) at GS (2048, 2048),
       (2208, 2048), (5248, 2208): the last outside (X past 4094), every GS
       position; clip x 0.0009765625, 0.3134765625, 6.2509765625, y within
       the rows: it reaches into the picture, no card test (not
       VU_F_EXTENDED): VU_RULE_DROP.  Facing: rows (x - 2048 w, y - 2048 w,
       w) = (0, 0, 1), (160, 0, 1), (3200, 160, 1): m0 -160, m1 -3040, m2
       25600, det 25600 > 0: back facing, the drop kept (no flag) */
    t9Vertex(0, 0, 0, 1);
    t9Vertex(1, 10, 0, 1);
    t9Vertex(2, 200, 10, 1);
    t9Tri(&cb, &fr, v, &t);
    CHECK(v[2].inside == 0u && v[0].inside == 1u && !t.ticks, "t9 drop: the region test");
    CHECK(t.a[0] == (RD_PLAIN_TF_GSPOS | 2u), "t9 drop: flags 0x%X", t.a[0]);
    /* the FLIP mark: front: the side band (the frame is wider) */
    cb.mark[1] = ICO_VU_MARK_FLIP;
    t9Tri(&cb, &fr, v, &t);
    CHECK(t.a[0] == (RD_PLAIN_TF_GSPOS | 2u | RD_PLAIN_TF_BESIDE), "t9 side band: flags 0x%X",
          t.a[0]);
    /* not under VU_F_NO_BESIDE */
    cb.draw[2] |= ICO_VU_NO_BESIDE;
    t9Tri(&cb, &fr, v, &t);
    CHECK(t.a[0] == (RD_PLAIN_TF_GSPOS | 2u), "t9 no side bands: flags 0x%X", t.a[0]);
    /* the camera rule: front drawn (CAMERA); back facing kept, unless the
       draw is two-sided */
    cb.draw[2] = ICO_VU_CAMERA;
    t9Tri(&cb, &fr, v, &t);
    CHECK(t.a[0] == (RD_PLAIN_TF_GSPOS | 2u | RD_PLAIN_TF_CAMERA), "t9 camera: flags 0x%X", t.a[0]);
    cb.mark[1] = 0;
    t9Tri(&cb, &fr, v, &t);
    CHECK(t.a[0] == (RD_PLAIN_TF_GSPOS | 2u), "t9 camera, back facing: flags 0x%X", t.a[0]);
    cb.draw[2] = ICO_VU_CAMERA | ICO_VU_TWO_SIDED;
    t9Tri(&cb, &fr, v, &t);
    CHECK(t.a[0] == (RD_PLAIN_TF_GSPOS | 2u | RD_PLAIN_TF_CAMERA), "t9 two-sided: flags 0x%X",
          t.a[0]);
    /* 2. the card test: VU_F_EXTENDED without the camera rule, a strip
       covered (vu_strip.y), every w > 0: VU_RULE_STRIP */
    cb.draw[2] = ICO_VU_EXTENDED;
    cb.strip[1] = 1u;
    t9Tri(&cb, &fr, v, &t);
    CHECK(t.a[0] == (RD_PLAIN_TF_GSPOS | 3u), "t9 card test: flags 0x%X", t.a[0]);
    cb.draw[2] = 0;
    cb.strip[1] = 0;
    /* 3. a clip: (200, 0, 1), (210, 0, 1), (200, 10, 1) at GS X 5248, 5408,
       5248: clip x from 6.25: wholly beside the picture: VU_RULE_CLIP */
    t9Vertex(0, 200, 0, 1);
    t9Vertex(1, 210, 0, 1);
    t9Vertex(2, 200, 10, 1);
    t9Tri(&cb, &fr, v, &t);
    CHECK(t.a[0] == (RD_PLAIN_TF_GSPOS | 1u), "t9 clip: flags 0x%X", t.a[0]);
    /* 4. a corner behind the eye: (0, 0, -1): h (-2048, -2048, -6291456,
       -1), no GS position, the homogeneous form x ((0) * 1 + 0.5 * -1) *
       2/1024 = -0.0009765625, y 0.001953125, z 16 * -6291456 * 2^-32 =
       -0.0234375, w -1; (10, 0, 1), (0, 10, 1) at GS (2208, 2048), (2048,
       2208).  The z >= 0 cut: A to B crosses at t = 1 (B), C to A at t = 0
       (C): B, B, C, C, all inside z <= w and the rows, x 0.0009765625 ..
       0.3134765625: in the picture: VU_RULE_DROP.  Facing: (0, 0, -1),
       (160, 0, 1), (0, 160, 1): m0 -160, m1 160, m2 25600, det -25600:
       front: the side band.  No GS position at the first corner: the anchor
       is the nearer of the others to the centre (160 and 160: corner 1) */
    t9Vertex(0, 0, 0, -1);
    t9Vertex(1, 10, 0, 1);
    t9Vertex(2, 0, 10, 1);
    t9Tri(&cb, &fr, v, &t);
    float h[4];
    rd_plain_cut_position(&fr, &v[0], h);
    CHECK(v[0].gsOk == 0u && h[0] == -0.0009765625f && h[1] == 0.001953125f &&
              h[2] == -0.0234375f && h[3] == -1.0f,
          "t9 behind the eye: the homogeneous form %g %g %g %g", h[0], h[1], h[2], h[3]);
    {
        float pa[4], pb[4], pc[4];
        rd_plain_cut_position(&fr, &v[0], pa);
        rd_plain_cut_position(&fr, &v[1], pb);
        rd_plain_cut_position(&fr, &v[2], pc);
        RdPlainCutZ z;
        rd_plain_cut_z(pa, pb, pc, &z);
        CHECK(z.n == 4u && z.x[0] == 0.3134765625f && z.y[0] == -0.001953125f && z.w[0] == 1.0f &&
                  z.x[3] == 0.0009765625f && z.y[3] == -0.626953125f,
              "t9 the z cut: %u corners, the first (%g, %g, %g)", z.n, z.x[0], z.y[0], z.w[0]);
        rd_plain_picture_ndc(&fr, e);
        CHECK(rd_plain_cut_rows(&z, e), "t9 the rows: not reaching the picture");
        const float below[4] = {-1.0f, 1.0f, -0.7f, -0.9f}; /* rows under every corner */
        CHECK(!rd_plain_cut_rows(&z, below), "t9 the rows: reaching rows below the corners");
    }
    CHECK(t.a[0] == (2u | RD_PLAIN_TF_BESIDE | (1u << RD_PLAIN_TF_ANCHOR_SHIFT)),
          "t9 behind the eye: flags 0x%X", t.a[0]);
    /* 5. the tick cameras: triangle 1 (back facing: dropped at the draw's
       camera); tick 0's camera the draw's (the identity: dropped there, 0),
       tick 1's moved 1500 GS pixels left (h.x - 1500 w: GS X 548, 708,
       3748, all inside; drawn exactly and reaching the frame: 2) */
    t9Vertex(0, 0, 0, 1);
    t9Vertex(1, 10, 0, 1);
    t9Vertex(2, 200, 10, 1);
    memset(cb.ticks, 0, sizeof(cb.ticks));
    for (uint32_t k = 0; k < 2; k++) {
        for (uint32_t i = 0; i < 4; i++) {
            cb.ticks[4u * k + i][i] = 1.0f;
        }
    }
    cb.ticks[7][0] = -1500.0f;
    cb.draw[2] = ICO_VU_TICKS;
    cb.tri[2] = 0u;
    t9Tri(&cb, &fr, v, &t);
    CHECK(t.ticks && t.c[0] == 0u && t.c[1] == 2u && t.a[0] == (RD_PLAIN_TF_GSPOS | 2u),
          "t9 ticks: lanes %u %u, flags 0x%X", t.c[0], t.c[1], t.a[0]);
    RdPlainVtx tk;
    rd_plain_tick_vertex(&cb, &v[2], 1u, &tk);
    CHECK(tk.h[0] == 3748.0f && tk.p[0] == 3748.0f && tk.inside == 1u && tk.gx == 3748 * 16,
          "t9 tick 1's vertex: h.x %g inside %u", tk.h[0], tk.inside);
    /* the verdict: the tick's rescue (slot C 2: clipped, its GS positions
       exact); without VU_F_TICKS the drop culls */
    uint32_t ex, bes, cul;
    uint32_t at = rd_plain_verdict(&cb, t.a[0], t.c, ICO_VU_TICKS, &ex, &bes, &cul);
    CHECK(at == 2u && ex == 1u && bes == 0u && cul == 0u, "t9 verdict, the tick's rescue: %u", at);
    at = rd_plain_verdict(&cb, t.a[0], t.c, 0u, &ex, &bes, &cul);
    CHECK(at == 0u && cul == 1u, "t9 verdict, a drop: %u", at);
    const uint32_t s1[2] = {1u, 0u};
    at = rd_plain_verdict(&cb, t.a[0] | RD_PLAIN_TF_CARD, s1, ICO_VU_TICKS, &ex, &bes, &cul);
    CHECK(at == 0u && cul == 1u, "t9 verdict, a tick's card test on a card: %u", at);
    at = rd_plain_verdict(&cb, t.a[0], s1, ICO_VU_TICKS, &ex, &bes, &cul);
    CHECK(at == 2u && cul == 0u, "t9 verdict, a tick's card test on no card: %u", at);
    const uint32_t s0[2] = {0u, 0u};
    at = rd_plain_verdict(&cb, t.a[0] | RD_PLAIN_TF_BESIDE, s0, 0u, &ex, &bes, &cul);
    CHECK(at == 2u && bes == 1u, "t9 verdict, the side band: %u beside %u", at, bes);
    at = rd_plain_verdict(&cb, t.a[0] | RD_PLAIN_TF_BESIDE, s0, ICO_VU_NO_BESIDE, &ex, &bes, &cul);
    CHECK(at == 0u && bes == 0u, "t9 verdict, the side band refused: %u", at);
    at = rd_plain_verdict(&cb, t.a[0] | RD_PLAIN_TF_CAMERA, s0, 0u, &ex, &bes, &cul);
    CHECK(at == 2u && bes == 0u, "t9 verdict, the camera rule: %u", at);
    at = rd_plain_verdict(&cb, RD_PLAIN_TF_GSPOS | RD_PLAIN_TF_HIDDEN, s0, 0u, &ex, &bes, &cul);
    CHECK(at == 0u && cul == 1u, "t9 verdict, hidden: %u", at);
    cb.batch[2] = 1u;
    at = rd_plain_verdict(&cb, RD_PLAIN_TF_GSPOS | RD_PLAIN_TF_PAST, s0, 0u, &ex, &bes, &cul);
    CHECK(at == 1u && ex == 1u && cul == 1u, "t9 verdict, past the chain plane: %u", at);
    cb.batch[2] = 0u;
    /* slot C in the compare: a lane apart is past the bound */
    RdPlainTriDiff d;
    memset(&d, 0, sizeof(d));
    const uint32_t gc[2] = {0u, 1u};
    CHECK(rd_plain_tri_compare(&t, t.a, t.b, t.c, "same", &d) == RD_PLAIN_SAME &&
              rd_plain_tri_compare(&t, t.a, t.b, gc, "lane", &d) == RD_PLAIN_PAST &&
              d.ticked == 2u && d.field[RD_PLAIN_T_C] == 1u && d.words == 52u,
          "t9 slot C compare: %llu with slot C, %llu lanes apart", (unsigned long long)d.ticked,
          (unsigned long long)d.field[RD_PLAIN_T_C]);
    CHECK(strstr(d.first, "slot C word 1 (slot C)") != NULL, "t9 first: %s", d.first);
}

static void t10(void)
{
    IcoVuCB cb;
    sceneCb(&cb);
    traceVertices();
    cb.rec[3] = ICO_VU_CLIP_REGION | ICO_VU_TRI_CHAIN | ICO_VU_TRI_HIDE;
    cb.tri[2] = ~0u;
    IcoFrameCB fr;
    frameCb(&fr);
    fr.z[0] = 1.0f / 4294967296.0f;
    const uint32_t (*st)[4] = streamOf((const float (*)[4])s_trace);
    RdPlainVtx v[3];
    for (uint32_t i = 0; i < 3; i++) {
        rd_plain_prelit_vertex(&cb, st, 12, i, ICO_VU_CLIP_REGION, &v[i]);
    }
    const RdPlainTriIn in = {&cb, &fr, NULL, st, 12, 0, NULL, 0, 0};
    RdPlainTri t;
    rd_plain_tri(&in, 2u, &v[0], &v[1], &v[2], &t);
    /* corner 0, v0 at GS (2060, 2032), Z 25165824 (3 * 2^23): clip x 12.5 /
       512, y 15.5 / 256, depth 3 / 512; colour (200, 100, 50, 127), STQ
       (0.375, 0.5, 0.5); the flat planes from slots A and B (t8's) */
    RdPlainOut o;
    rd_plain_corner(&in, 2u, 0u, v, &t, cb.draw[2], false, &o);
    CHECK(o.pos[0] == 0.0244140625f && o.pos[1] == 0.060546875f && o.pos[2] == 0.005859375f &&
              o.pos[3] == 1.0f,
          "t10 corner 0 position %g %g %g %g", o.pos[0], o.pos[1], o.pos[2], o.pos[3]);
    CHECK(o.col[0] == 200.0f && o.col[3] == 127.0f && o.stq[0] == 0.375f && o.stq[2] == 0.5f &&
              o.plane[0] == 1.0f && o.plane[1] == 0.0f,
          "t10 corner 0 colour, STQ, plane");
    CHECK(o.a0[0] == 200.0f && o.a0[1] == 100.0f && o.r[0] == 12.5f && o.r[1] == -15.5f &&
              o.r[2] == 1.0f && o.x0[0] == 75.0f && o.y0[0] == 59.6875f && o.a1[0] == 0.375f &&
              o.x1[1] == -0.109375f && o.y1[2] == 0.046875f,
          "t10 corner 0 planes: a0 %g r %g %g x0 %g", o.a0[0], o.r[0], o.r[1], o.x0[0]);
    /* corner 1, v1 at GS (2032, 2064): clip x -15.5 / 512, y -16.5 / 256;
       no flat planes (the provoking corner's alone) */
    rd_plain_corner(&in, 2u, 1u, v, &t, cb.draw[2], false, &o);
    CHECK(o.pos[0] == -0.0302734375f && o.pos[1] == -0.064453125f && o.r[2] == 0.0f &&
              o.x0[0] == 0.0f && o.a0[0] == 0.0f,
          "t10 corner 1: %g %g, r.z %g", o.pos[0], o.pos[1], o.r[2]);
    /* hidden: vu_out_init */
    RdPlainTri th = t;
    th.a[0] |= RD_PLAIN_TF_HIDDEN;
    rd_plain_corner(&in, 2u, 0u, v, &th, cb.draw[2], false, &o);
    CHECK(o.pos[0] == 2.0f && o.pos[3] == 1.0f && o.col[0] == 0.0f && o.stq[2] == 1.0f &&
              o.plane[0] == 1.0f && o.r[2] == 0.0f,
          "t10 culled corner");
    /* the later bias on a flat triangle at Z 25165824: slope 0, cap
       max(Z / 256, 1024) = 98304, 512 + Z / 2^20 = 536 */
    RdPlainVtx la = v[0], lb2 = v[1], lc = v[2];
    la.gz = lb2.gz = lc.gz = 25165824;
    CHECK(rd_plain_later_bias(&la, &lb2, &lc) == 536.0f, "t10 later bias %g",
          rd_plain_later_bias(&la, &lb2, &lc));
    RdPlainTri tl = t;
    tl.a[0] |= RD_PLAIN_TF_LATER;
    rd_plain_corner(&in, 2u, 0u, v, &tl, cb.draw[2], false, &o);
    const float lz = 0.005859375f + rd_plain_later_bias(&v[0], &v[1], &v[2]) * fr.z[0] * 1.0f;
    CHECK(o.pos[2] == lz && o.pos[2] > 0.005859375f, "t10 later: pos.z %g, expected %g", o.pos[2],
          lz);
    /* the chain plane +x at offset 0: plane.x the corner's distance (v1's x, -4) */
    cb.batch[2] = 1u;
    cb.batch[3] = fb(0.0f);
    rd_plain_corner(&in, 2u, 1u, v, &t, cb.draw[2], false, &o);
    CHECK(o.plane[0] == -4.0f, "t10 chain plane.x %g", o.plane[0]);
    cb.batch[2] = cb.batch[3] = 0u;
    /* the VU_F_EXTENDED snap: GS Z saturated, in front, no clip flag, X and
       Y fine: the GS position (depth gs_depth(0x7FFFFFFF) = 0.5) */
    RdPlainVtx sv;
    memset(&sv, 0, sizeof(sv));
    sv.h[0] = 2048.0f;
    sv.h[1] = 2048.0f;
    sv.h[2] = 5e8f;
    sv.h[3] = 1.0f;
    sv.gx = sv.gy = 2048 * 16;
    sv.gz = INT32_MAX;
    float vtx[4], cut[4];
    rd_plain_vtx_position(&fr, &sv, vtx);
    rd_plain_corner_cut_position(&fr, &sv, vtx, ICO_VU_EXTENDED, cut);
    CHECK(memcmp(vtx, cut, 16) == 0 && vtx[2] == 0.5f, "t10 snap: %g", cut[2]);
    rd_plain_corner_cut_position(&fr, &sv, vtx, 0u, cut);
    CHECK(cut[2] != 0.5f && cut[3] == 1.0f, "t10 no snap out of the box: %g", cut[2]);
    /* clip mode none's wrap: GS X 98304 (65536 + 2048 * 16) keeps 32768:
       clip x 0.5 / 512 */
    float w[4];
    rd_plain_gs_position(&fr, 98304, 2048 * 16, 0, true, w);
    CHECK(w[0] == 0.0009765625f && w[3] == 1.0f, "t10 wrap %g", w[0]);
    /* the fused pair (the scissor's cut triangle, t8: code 2, CUT, EXACT):
       r.w 1 and plane.x -1 in the merge builds alone */
    cb.rec[3] = ICO_VU_CLIP_SCISSOR | ICO_VU_TRI_CHAIN | ICO_VU_TRI_HIDE;
    for (uint32_t i = 0; i < 3; i++) {
        rd_plain_prelit_vertex(&cb, st, 12, i, ICO_VU_CLIP_SCISSOR, &v[i]);
    }
    rd_plain_tri(&in, 2u, &v[0], &v[1], &v[2], &t);
    const uint32_t z = ICO_VU_FUSED | ICO_VU_CUT_ONLY;
    rd_plain_corner(&in, 2u, 0u, v, &t, z, true, &o);
    CHECK(o.r[3] == 1.0f && o.plane[0] == -1.0f && o.r[2] == 1.0f, "t10 fused: r.w %g plane %g",
          o.r[3], o.plane[0]);
    rd_plain_corner(&in, 2u, 0u, v, &t, z, false, &o);
    CHECK(o.r[3] == 0.0f && o.plane[0] == 1.0f, "t10 fused outside the merge builds");
    rd_plain_corner(&in, 2u, 0u, v, &t, ICO_VU_FUSED | ICO_VU_KICK_ONLY, true, &o);
    CHECK(o.pos[0] == 2.0f && o.r[3] == 0.0f, "t10 the other pass's triangle culled");
    /* t9's corner behind the eye (the side band): the homogeneous form,
       plane.y 1, no planes (no GS position) */
    IcoVuCB c9;
    sceneCb(&c9);
    c9.rec[3] = ICO_VU_CLIP_REGION | ICO_VU_TRI_CHAIN | ICO_VU_TRI_HIDE;
    c9.tri[2] = ~0u;
    qw(c9.hi, 4094, 4094, 0, 16777214);
    t9Vertex(0, 0, 0, -1);
    t9Vertex(1, 10, 0, 1);
    t9Vertex(2, 0, 10, 1);
    RdPlainVtx v9[3];
    RdPlainTri t9t;
    t9Tri(&c9, &fr, v9, &t9t);
    const RdPlainTriIn in9 = {&c9, &fr, NULL, streamOf((const float (*)[4])s_t9), 9, 0, NULL, 0, 0};
    rd_plain_corner(&in9, 2u, 0u, v9, &t9t, c9.draw[2], false, &o);
    CHECK(o.pos[0] == -0.0009765625f && o.pos[1] == 0.001953125f && o.pos[2] == -0.0234375f &&
              o.pos[3] == -1.0f && o.plane[1] == 1.0f && o.r[2] == 0.0f,
          "t10 behind the eye: %g %g %g %g, plane.y %g", o.pos[0], o.pos[1], o.pos[2], o.pos[3],
          o.plane[1]);
}

static void t11(void)
{
    static const struct {
        int cpus;
        const char *word;
        int want;
    } c[] = {{8, NULL, 4}, {6, NULL, 4}, {4, NULL, 2}, {3, NULL, 1}, {2, NULL, 1}, {1, NULL, 0},
             {8, "0", 0},  {8, "2", 2},  {8, "9", 4},  {8, "x", 4},  {8, "", 4},   {8, "-1", 4}};

    for (size_t i = 0; i < sizeof(c) / sizeof(c[0]); i++) {
        const int got = rd_plain_workers_for(c[i].cpus, c[i].word);
        CHECK(got == c[i].want, "t11 %d cores, word %s: %d workers, expected %d", c[i].cpus,
              c[i].word ? c[i].word : "(none)", got, c[i].want);
    }
}

/* every corner of the triangle of kick under drawZ: its record read back
   against rd_plain_corner (the lanes but the flat planes) */
static void t12Tri(const char *what, const RdPlainTriIn *in, uint32_t kick, const RdPlainVtx v[3],
                   uint32_t drawZ, uint32_t *forms)
{
    RdPlainTri t, tf;
    rd_plain_tri(in, kick, &v[0], &v[1], &v[2], &t);
    rd_plain_tri_flags(in, kick, &v[0], &v[1], &v[2], &tf);
    CHECK(tf.a[0] == t.a[0] && tf.c[0] == t.c[0] && tf.c[1] == t.c[1] && tf.ticks == t.ticks,
          "t12 %s: the flags 0x%X against 0x%X", what, tf.a[0], t.a[0]);
    uint32_t exact = 0, beside = 0, culled = 0;
    const uint32_t at = rd_plain_verdict(in->cb, t.a[0], t.c, drawZ, &exact, &beside, &culled);
    const uint32_t ver = at | (exact << 2) | (beside << 3) | (culled << 4);
    for (uint32_t c = 0; c < 3u; c++) {
        RdPlainOut want, got;
        rd_plain_corner(in, kick, c, v, &t, drawZ, false, &want);
        uint32_t w[12], qw = 0;
        const int form = rd_plain_corner_record(in, kick, c, v, &tf, ver, drawZ, false, w, &qw);
        CHECK(form != RD_PLAIN_REC_NONE && qw >= 2u && qw <= 3u, "t12 %s corner %u: form %d", what,
              c, form);
        if (form == RD_PLAIN_REC_NONE) {
            continue;
        }
        forms[form] |= 1u;
        rd_plain_record_decode(in->fr, w, form <= RD_PLAIN_REC_GS ? 0u : 1u, &got);
        CHECK(memcmp(got.pos, want.pos, 16) == 0 && memcmp(got.col, want.col, 16) == 0 &&
                  memcmp(got.stq, want.stq, 12) == 0 && memcmp(got.plane, want.plane, 8) == 0,
              "t12 %s corner %u (form %d): pos %g %g %g %g, expected %g %g %g %g; plane %g %g, "
              "expected %g %g",
              what, c, form, got.pos[0], got.pos[1], got.pos[2], got.pos[3], want.pos[0],
              want.pos[1], want.pos[2], want.pos[3], got.plane[0], got.plane[1], want.plane[0],
              want.plane[1]);
        if (form == RD_PLAIN_REC_DENSE) {
            const bool chain = (in->cb->rec[3] & ICO_VU_TRI_CHAIN) != 0u && in->cb->batch[2] != 0u;
            uint32_t d[12];
            const uint32_t dq = rd_plain_dense_record(in, &v[c], kick - 2u + c, chain, d);
            CHECK(dq == qw && memcmp(d, w, (size_t)dq * 16u) == 0,
                  "t12 %s corner %u: a dense record that is not its vertex's", what, c);
        }
    }
}

static void t12(void)
{
    uint32_t forms[6] = {0, 0, 0, 0, 0, 0};
    IcoVuCB cb;
    sceneCb(&cb);
    traceVertices();
    cb.tri[2] = ~0u;
    IcoFrameCB fr;
    frameCb(&fr);
    fr.z[0] = 1.0f / 4294967296.0f;
    const uint32_t (*st)[4] = streamOf((const float (*)[4])s_trace);
    const RdPlainTriIn in = {&cb, &fr, NULL, st, 12, 0, NULL, 0, 0};
    RdPlainVtx v[4];
    const uint32_t modes[3] = {ICO_VU_CLIP_REGION, ICO_VU_CLIP_NONE, ICO_VU_CLIP_SCISSOR};
    for (uint32_t m = 0; m < 3u; m++) {
        cb.rec[3] = modes[m] | ICO_VU_TRI_CHAIN | ICO_VU_TRI_HIDE;
        for (uint32_t i = 0; i < 4u; i++) {
            rd_plain_prelit_vertex(&cb, st, 12, i, modes[m], &v[i]);
        }
        char what[48];
        snprintf(what, sizeof(what), "t8 mode %u", modes[m]);
        t12Tri(what, &in, 2u, &v[0], cb.draw[2], forms);
        t12Tri(what, &in, 3u, &v[1], cb.draw[2], forms);
        if (modes[m] == ICO_VU_CLIP_SCISSOR) {
            t12Tri("t8 scissor, cut pass", &in, 2u, &v[0], ICO_VU_CUT_ONLY, forms);
            t12Tri("t8 scissor, kick pass", &in, 2u, &v[0], ICO_VU_KICK_ONLY, forms);
        }
    }
    cb.rec[3] = ICO_VU_CLIP_REGION | ICO_VU_TRI_CHAIN | ICO_VU_TRI_HIDE;
    for (uint32_t i = 0; i < 4u; i++) {
        rd_plain_prelit_vertex(&cb, st, 12, i, ICO_VU_CLIP_REGION, &v[i]);
    }
    cb.draw[2] = ICO_VU_BEHIND_EYE;
    t12Tri("t8 photo camera", &in, 3u, &v[1], cb.draw[2], forms);
    cb.draw[2] = 0;
    cb.batch[2] = 1u;
    cb.batch[3] = fb(0.0f);
    t12Tri("t8 chain plane", &in, 2u, &v[0], 0u, forms);
    cb.batch[2] = cb.batch[3] = 0;
    cb.mark[1] = ICO_VU_MARK_LATER;
    t12Tri("t8 later", &in, 2u, &v[0], 0u, forms);
    cb.mark[1] = ICO_VU_MARK_HIDE;
    t12Tri("t8 hidden", &in, 2u, &v[0], 0u, forms);
    cb.mark[1] = 0;
    /* t9's triangles */
    IcoVuCB c9;
    sceneCb(&c9);
    c9.rec[3] = ICO_VU_CLIP_REGION | ICO_VU_TRI_CHAIN | ICO_VU_TRI_HIDE;
    c9.tri[2] = ~0u;
    qw(c9.hi, 4094, 4094, 0, 16777214);
    const RdPlainTriIn in9 = {&c9, &fr, NULL, streamOf((const float (*)[4])s_t9), 9, 0, NULL, 0, 0};
    static const float tris[4][3][3] = {{{0, 0, 1}, {10, 0, 1}, {200, 10, 1}},
                                        {{200, 0, 1}, {210, 0, 1}, {200, 10, 1}},
                                        {{0, 0, -1}, {10, 0, 1}, {0, 10, 1}},
                                        {{0, 0, 1}, {10, 0, 1}, {0, 10, 1}}};
    static const uint32_t flags[4] = {0u, ICO_VU_CAMERA, ICO_VU_EXTENDED,
                                      ICO_VU_CAMERA | ICO_VU_TWO_SIDED};
    for (uint32_t k = 0; k < 4u; k++) {
        for (uint32_t i = 0; i < 3u; i++) {
            t9Vertex(i, tris[k][i][0], tris[k][i][1], tris[k][i][2]);
        }
        for (uint32_t f = 0; f < 4u; f++) {
            c9.draw[2] = flags[f];
            c9.mark[1] = f == 0u ? ICO_VU_MARK_FLIP : 0u;
            RdPlainVtx v9[3];
            RdPlainTri tt;
            t9Tri(&c9, &fr, v9, &tt);
            char what[48];
            snprintf(what, sizeof(what), "t9 triangle %u, flags 0x%X", k, flags[f]);
            t12Tri(what, &in9, 2u, v9, c9.draw[2], forms);
        }
    }
    CHECK(forms[RD_PLAIN_REC_DENSE] && forms[RD_PLAIN_REC_GS] && forms[RD_PLAIN_REC_CLIP] &&
              forms[RD_PLAIN_REC_CULLED] && forms[RD_PLAIN_REC_LATER],
          "t12: not every form taken (dense %u, GS %u, clip %u, culled %u, later %u)",
          forms[RD_PLAIN_REC_DENSE], forms[RD_PLAIN_REC_GS], forms[RD_PLAIN_REC_CLIP],
          forms[RD_PLAIN_REC_CULLED], forms[RD_PLAIN_REC_LATER]);
}

/* the arrays for up to 200 vertices (rd_plain_prelit_soa's elements) */
#define T_SOA_N 200u
static uint32_t s_soa[RD_PLAIN_SOA_ARRAYS][RD_PLAIN_SOA_CAP(T_SOA_N)];

static RdPlainSoa soaOf(bool dist)
{
    float *f[10];
    for (int i = 0; i < 10; i++) {
        f[i] = (float *)(void *)s_soa[i];
    }
    const RdPlainSoa o = {f[0],
                          f[1],
                          f[2],
                          f[3],
                          f[4],
                          f[5],
                          f[6],
                          f[7],
                          f[8],
                          dist ? f[9] : NULL,
                          (int32_t *)(void *)s_soa[10],
                          (int32_t *)(void *)s_soa[11],
                          (int32_t *)(void *)s_soa[12],
                          s_soa[13],
                          s_soa[14]};
    return o;
}

/* element i of o against the scalar evaluation b of the same vertex: the
   record words, GS X and Y, the clip flags, the wrap and snap bits (as
   rd_plain_corner.c's wraps and snaps), the chain plane's distance d */
static bool soaSame(const RdPlainSoa *o, uint32_t i, const RdPlainVtx *b, const float *d)
{
    RdPlainVtx a;
    rd_plain_soa_get(o, i, &a);
    uint32_t wa[RD_PLAIN_REC_WORDS], wb[RD_PLAIN_REC_WORDS];
    rd_plain_record_words(&a, wa);
    rd_plain_record_words(b, wb);
    const bool wrap = ((uint32_t)b->gx & 65535u) != (uint32_t)b->gx ||
                      ((uint32_t)b->gy & 65535u) != (uint32_t)b->gy;
    const bool xyOk =
        b->gx != INT32_MAX && b->gx != INT32_MIN && b->gy != INT32_MAX && b->gy != INT32_MIN;
    const bool snap = b->h[3] > 0.0f && b->gz == INT32_MAX && b->clipf == 0u && xyOk;
    const uint32_t vf = o->vf[i];
    return memcmp(wa, wb, sizeof(wa)) == 0 && a.gx == b->gx && a.gy == b->gy &&
           a.clipf == b->clipf && ((vf & RD_PLAIN_VF_WRAP) != 0u) == wrap &&
           ((vf & RD_PLAIN_VF_SNAP) != 0u) == snap && (vf >> 10) == 0u &&
           (d == NULL || o->dist == NULL || fb(o->dist[i]) == fb(*d));
}

static void t13(void)
{
    static float st[64][4];
    IcoVuCB cb;
    sceneCb(&cb);
    uint32_t same = 0, differ = 0, want = 0;
    const uint32_t modes[3] = {ICO_VU_CLIP_REGION, ICO_VU_CLIP_NONE, ICO_VU_CLIP_SCISSOR};
    /* ranges: whole groups, an odd start, tails of 1 to 3, one vertex */
    const uint32_t ranges[5][2] = {{0, 12}, {1, 11}, {3, 6}, {0, 1}, {5, 7}};
    for (uint32_t round = 0; round < 1000u + 2u; round++) {
        /* round 0: hand vertices; 1: the edges; then random ones */
        for (uint32_t i = 0; i < 16u; i++) {
            float x = rnd(-300.0f, 300.0f), y = rnd(-300.0f, 300.0f), z = rnd(-4.0f, 40.0f);
            if (round == 0u) {
                const float hand[4][3] = {{1.5f, -2, 2}, {-4, 4, 4}, {0, 0, 2}, {600, 0, 2}};
                x = hand[i % 4u][0];
                y = hand[i % 4u][1];
                z = hand[i % 4u][2];
            } else if (round == 1u) {
                const float edge[8] = {0.0f, -0.0f, 1e-40f, -1e-40f, NAN, -1.0f, 1.0f, 1e-30f};
                z = edge[i % 8u];
            }
            qw(st[3u * i], x, y, z, rnd(0.5f, 2.0f));
            qw(st[3u * i + 1u], rnd(0, 1), rnd(0, 1), rnd(0.5f, 2.0f), 0);
            qw(st[3u * i + 2u], rnd(0, 300), rnd(0, 255), rnd(-10, 255), rnd(0, 128));
        }
        /* the chain plane: x, y or z, negated every other round, an offset */
        cb.batch[2] = 1u + round % 3u + (round % 2u != 0u ? 4u : 0u);
        cb.batch[3] = fb(rnd(-20.0f, 20.0f));
        for (uint32_t m = 0; m < 3u; m++) {
            cb.draw[3] = round % 3u == 2u ? 5u : 0u; /* batches of 5 vertices */
            cb.batch[0] = cb.draw[3] ? 1u : 0u;
            cb.batch[1] = 0;
            const IcoVuCB *pcb = &cb;
            const RdPlainTriIn in = {pcb,  NULL, NULL, streamOf((const float (*)[4])st), 48, 0,
                                     NULL, 0,    0};
            for (uint32_t r = 0; r < 5u; r++) {
                const RdPlainSoa o = soaOf(true);
                const uint32_t v0 = ranges[r][0], n = ranges[r][1];
                rd_plain_prelit_soa(&cb, streamOf((const float (*)[4])st), 48, v0, n, modes[m], &o);
                for (uint32_t k = 0; k < n; k++) {
                    RdPlainVtx b;
                    rd_plain_prelit_vertex(&cb, streamOf((const float (*)[4])st), 48, v0 + k,
                                           modes[m], &b);
                    const float d = rd_plain_plane_distance(&in, v0 + k);
                    const bool eq = soaSame(&o, k, &b, &d);
                    same += eq ? 1u : 0u;
                    differ += eq ? 0u : 1u;
                    want++;
                    if (!eq && differ <= 3u) {
                        printf("t13: round %u mode %u vertex %u of %u..%u: the arrays differ\n",
                               round, modes[m], v0 + k, v0, v0 + n - 1u);
                    }
                }
            }
        }
    }
    CHECK(differ == 0u && same == want && want == 37u * 3u * 1002u,
          "t13: %u of %u vertices differ (%u expected)", differ, same + differ, 37u * 3u * 1002u);
    CHECK(strcmp(rd_plain_lane_name(), "C") == 0 || strcmp(rd_plain_lane_name(), "SSE2") == 0 ||
              strcmp(rd_plain_lane_name(), "NEON") == 0,
          "t13: the lanes %s", rd_plain_lane_name());
    printf("t13: %u vertices the same in the arrays (lanes %s)\n", same, rd_plain_lane_name());
}

#ifdef RD_TEST_GUARD
/* bytes ending exactly at an unreadable page (NULL: none could be had) */
static void *guardEnd(size_t bytes, void **map, size_t *mapBytes)
{
    const size_t page = (size_t)sysconf(_SC_PAGESIZE);
    const size_t span = (bytes + page - 1u) / page * page;
    uint8_t *m =
        mmap(NULL, span + page, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (m == MAP_FAILED) {
        return NULL;
    }
    if (mprotect(m + span, page, PROT_NONE) != 0) {
        munmap(m, span + page);
        return NULL;
    }
    *map = m;
    *mapBytes = span + page;
    return m + span - bytes;
}
#endif

static void t14(void)
{
#ifdef RD_TEST_GUARD
    void *ms = NULL, *mm = NULL;
    size_t msb = 0, mmb = 0;
    uint32_t (*st)[4] = guardEnd(24u * 16u, &ms, &msb);
    uint8_t *marks = guardEnd(8u, &mm, &mmb);
    CHECK(st != NULL && marks != NULL, "t14: no guarded memory");
    if (st == NULL || marks == NULL) {
        return;
    }
    traceVertices();
    for (uint32_t i = 0; i < 24u; i++) {
        memcpy(st[i], s_trace[i % 12u], 16);
    }
    memset(marks, ICO_VU_MARK_JOINED, 8);
    IcoVuCB cb;
    sceneCb(&cb);
    cb.rec[3] = ICO_VU_CLIP_REGION | ICO_VU_TRI_CHAIN | ICO_VU_TRI_HIDE;
    cb.tri[2] = ~0u;
    cb.mark[0] = 24u; /* the mark bytes' first qword: right after the stream */
    cb.mark[2] = 1u;
    cb.batch[2] = 1u; /* the chain plane: the distances read too */
    IcoFrameCB fr;
    frameCb(&fr);
    const uint32_t modes[3] = {ICO_VU_CLIP_REGION, ICO_VU_CLIP_NONE, ICO_VU_CLIP_SCISSOR};
    uint32_t done = 0, differ = 0;
    for (uint32_t m = 0; m < 3u; m++) {
        cb.rec[3] = modes[m] | ICO_VU_TRI_CHAIN | ICO_VU_TRI_HIDE;
        const RdPlainTriIn in = {&cb, &fr, NULL, (const uint32_t (*)[4])st, 24, 0, marks, 8, 1};
        /* the arrays over the 8 vertices, and over 3 .. 7 (the last group's
           lanes past the stream's end read through the bounds) */
        for (uint32_t r = 0; r < 2u; r++) {
            const uint32_t v0 = r == 0u ? 0u : 3u, n = 8u - v0;
            const RdPlainSoa o = soaOf(true);
            rd_plain_prelit_soa(&cb, (const uint32_t (*)[4])st, 24, v0, n, modes[m], &o);
            uint32_t tf[8], tl[8], wantF[8], wantL[8];
            rd_plain_tri_words_soa(&in, &o, v0 + 2u, n - 2u, tf, tl, NULL);
            RdPlainVtx v[8];
            for (uint32_t k = 0; k < n; k++) {
                rd_plain_prelit_vertex(&cb, (const uint32_t (*)[4])st, 24, v0 + k, modes[m], &v[k]);
                differ += soaSame(&o, k, &v[k], NULL) ? 0u : 1u;
            }
            for (uint32_t j = 0; j + 2u < n; j++) {
                wantF[j] = rd_plain_tri_word(&in, v0 + 2u + j, &v[j], &v[j + 1u], &v[j + 2u],
                                             &wantL[j], NULL);
                differ += wantF[j] == tf[j] && wantL[j] == tl[j] ? 0u : 1u;
            }
        }
        CHECK(rd_plain_kick_marks(&in, 7) == ICO_VU_MARK_JOINED, "t14: the last kick's mark");
        done++;
    }
    CHECK(done == 3u && differ == 0u, "t14: %u modes, %u words differ", done, differ);
    munmap(ms, msb);
    munmap(mm, mmb);
#endif
}

/* t15's strip: a walk of small steps (triangles of a few pixels, some
   covering no sample), now and then a jump outside the region or behind
   the eye */
static void walkVertex(float (*v)[4], float *x, float *y, float *z)
{
    *x += rnd(-0.4f, 0.4f);
    *y += rnd(-0.4f, 0.4f);
    *z += rnd(-0.3f, 0.3f);
    *z = *z < 1.0f ? 1.0f : (*z > 10.0f ? 10.0f : *z);
    float px = *x, pz = *z;
    const float jump = rnd(0, 1);
    if (jump < 0.04f) {
        px = *x + 3000.0f; /* outside the region */
    } else if (jump < 0.06f) {
        pz = -0.5f; /* behind the eye */
    } else if (jump < 0.07f) {
        px = 1e30f; /* GS X saturated */
    }
    qw(v[0], px, *y, pz, 1);
    qw(v[1], rnd(-4, 4), rnd(-4, 4), 1, 0);
    qw(v[2], (float)(int)rnd(0, 255), (float)(int)rnd(0, 255), (float)(int)rnd(0, 255), 127);
}

static void t15(void)
{
    enum { N = 64 };

    static float st[3 * N + 8][4];
    static uint8_t marks[4 * 16];
    static uint32_t bones[240][4];
    IcoVuCB cb;
    IcoFrameCB fr;
    frameCb(&fr);
    const RdVuZeroMap zm = {640,     448,     640,  448,  1.0f,  1.0f,  0.0f,
                            1728.0f, 1824.0f, 4096, true, false, false, false};
    int why = 0;
    const uint32_t zeroWord = rd_vu_zero_word(&zm, &why);
    const uint8_t markSet[6] = {0,
                                ICO_VU_MARK_HIDE,
                                ICO_VU_MARK_LATER,
                                ICO_VU_MARK_JOINED,
                                ICO_VU_MARK_HIDE | ICO_VU_MARK_LATER,
                                ICO_VU_MARK_LATER | ICO_VU_MARK_JOINED};
    const uint32_t modes[3] = {ICO_VU_CLIP_REGION, ICO_VU_CLIP_NONE, ICO_VU_CLIP_SCISSOR};
    uint64_t tris = 0, slow = 0, differ = 0, cards = 0, zeros = 0, past = 0, later = 0, hidden = 0;
    for (uint32_t round = 0; round < 600u; round++) {
        sceneCb(&cb);
        float x = rnd(-60, 60), y = rnd(-60, 60), z = rnd(2, 8);
        for (uint32_t i = 0; i < (uint32_t)N; i++) {
            walkVertex(&st[3u * i], &x, &y, &z);
        }
        for (uint32_t i = 0; i < sizeof(marks); i++) {
            marks[i] = markSet[(uint32_t)rnd(0, 5.99f)];
        }
        for (uint32_t i = 0; i < 240u; i++) {
            for (uint32_t c = 0; c < 4u; c++) {
                bones[i][c] = (uint32_t)rnd(0, 65535.0f) | ((uint32_t)rnd(0, 65535.0f) << 16);
            }
        }
        const uint32_t mode = modes[round % 3u];
        cb.rec[3] =
            mode | (round % 2u ? ICO_VU_TRI_CHAIN : 0u) | (round % 5u != 0u ? ICO_VU_TRI_HIDE : 0u);
        cb.batch[2] = round % 4u < 2u ? 0u : 1u + round % 3u + (round % 7u < 3u ? 4u : 0u);
        cb.batch[3] = fb(rnd(-3.0f, 3.0f));
        /* the marks: in the stream (after the vertices), apart, or the draw's
           alone; a clamped last qword every fourth round */
        const uint32_t mk = round % 3u;
        cb.mark[0] = 3u * N;
        cb.mark[1] = round % 6u == 0u ? ICO_VU_MARK_LATER : 0u;
        cb.mark[2] = mk == 2u ? 0u : (round % 4u == 0u ? 2u : 5u);
        if (mk == 0u) {
            memcpy(st[3u * N], marks, sizeof(marks));
        }
        /* the cards: the strip's kicks 10 .. 10 + 30 */
        cb.strip[0] = round % 2u ? 10u : 0u;
        cb.strip[2] = round % 2u ? 30u : 0u;
        cb.strip[3] = (uint32_t)rnd(0, 200);
        /* the tick cameras on some rounds (their lanes go by the rule) */
        if (round % 5u == 1u) {
            cb.tri[2] = 0u;
            cb.draw[2] |= ICO_VU_TICKS;
            for (uint32_t k = 0; k < 8u; k++) {
                for (uint32_t c = 0; c < 4u; c++) {
                    cb.ticks[k][c] = cb.mem[16u + k % 4u][c] * (k < 4u ? 1.0f : 1.01f);
                }
            }
            qw(cb.lo, 0, 0, 0, 0);
            qw(cb.hi, 4094, 4094, 0, 16777214);
        } else {
            cb.tri[2] = ~0u;
        }
        if (round % 11u == 3u) {
            cb.draw[2] |= ICO_VU_BEHIND_EYE;
        }
        const bool zero = round % 3u != 1u && zeroWord != 0u;
        const uint32_t streamQw = mk == 0u ? 3u * N + 4u : 3u * N;
        const RdPlainTriIn in = {&cb,
                                 &fr,
                                 round % 2u ? (const uint32_t (*)[4])bones : NULL,
                                 streamOf((const float (*)[4])st),
                                 streamQw,
                                 zero ? zeroWord : 0u,
                                 mk == 1u ? marks : NULL,
                                 mk == 1u ? (uint32_t)N : 0u,
                                 mk == 1u ? 4u : 0u};
        /* ranges: the whole strip, and an odd start with a tail */
        for (uint32_t r = 0; r < 2u; r++) {
            const uint32_t v0 = r == 0u ? 0u : 5u, n = r == 0u ? (uint32_t)N : 37u;
            const RdPlainSoa o = soaOf(cb.batch[2] != 0u);
            rd_plain_prelit_soa(&cb, in.stream, streamQw, v0, n, mode, &o);
            uint32_t tf[N], tl[N];
            uint64_t one = 0;
            rd_plain_tri_words_soa(&in, &o, v0 + 2u, n - 2u, tf, tl, &one);
            RdPlainVtx v[N];
            for (uint32_t k = 0; k < n; k++) {
                rd_plain_prelit_vertex(&cb, in.stream, streamQw, v0 + k, mode, &v[k]);
            }
            for (uint32_t j = 0; j + 2u < n; j++) {
                uint32_t lanes = 0;
                const uint32_t f = rd_plain_tri_word(&in, v0 + 2u + j, &v[j], &v[j + 1u],
                                                     &v[j + 2u], &lanes, NULL);
                const bool eq = f == tf[j] && lanes == tl[j];
                if (!eq && differ < 3u) {
                    printf("t15: round %u mode %u kick %u: flags 0x%X lanes 0x%X, the rule's 0x%X "
                           "0x%X\n",
                           round, mode, v0 + 2u + j, tf[j], tl[j], f, lanes);
                }
                differ += eq ? 0u : 1u;
                cards += (f & RD_PLAIN_TF_CARD) != 0u;
                zeros += (f & RD_PLAIN_TF_ZERO) != 0u;
                past += (f & RD_PLAIN_TF_PAST) != 0u;
                later += (f & RD_PLAIN_TF_LATER) != 0u;
                hidden += (f & RD_PLAIN_TF_HIDDEN) != 0u;
                tris++;
            }
            slow += one;
        }
    }
    CHECK(differ == 0u, "t15: %llu of %llu triangles' words differ", (unsigned long long)differ,
          (unsigned long long)tris);
    CHECK(zeroWord != 0u, "t15: no zero-area word (why %d)", why);
    CHECK(slow > 0u && slow < tris / 2u && cards > 0u && zeros > 0u && past > 0u && later > 0u &&
              hidden > 0u,
          "t15: coverage: %llu of %llu by the rule, cards %llu, zero area %llu, past %llu, later "
          "%llu, hidden %llu",
          (unsigned long long)slow, (unsigned long long)tris, (unsigned long long)cards,
          (unsigned long long)zeros, (unsigned long long)past, (unsigned long long)later,
          (unsigned long long)hidden);
    printf("t15: %llu triangles the same (%llu by the rule; cards %llu, zero area %llu, past %llu, "
           "later %llu, hidden %llu)\n",
           (unsigned long long)tris, (unsigned long long)slow, (unsigned long long)cards,
           (unsigned long long)zeros, (unsigned long long)past, (unsigned long long)later,
           (unsigned long long)hidden);
}

int main(void)
{
    t1();
    t2();
    t3();
    t4();
    t5();
    t6();
    t7();
    t8();
    t9();
    t10();
    t11();
    t12();
    t13();
    t14();
    t15();
    if (s_fail) {
        printf("rd_plain_eval_test: %d failures\n", s_fail);
        return 1;
    }
    printf("rd_plain_eval_test: ok\n");
    return 0;
}
