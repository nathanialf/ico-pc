/* rd_volume_zfail_test.c: the shadow volumes counted where the depth test
 * fails (port/render/rd_volume_zfail.c) and the shadow composites over the
 * last shadow box's pure parts (port/render/rd_comp_box.c).
 *
 * cpu: the words (ICO_RD_VOLUME_ZFAIL 0, 1, auto, sabotage, count,
 * unset; ICO_RD_COMP_BOX prev), the bench's rows' modes, the box of a read-back
 * count and its inside test; then 300 random strips on a CPU rasterizer
 * with the GPU's rules (corners snapped at 0.5x to 3.75x, one owner a
 * shared edge, GEQUAL against a stored depth across the volumes, INCR /
 * DECR mod 64): all 300 closed by construction, each the same stencil
 * byte for byte drawn on depth pass and on depth fail (cut by the exact
 * pairs or not).  Where the forms must differ the test predicts it strip
 * by strip from the proof and asserts the prediction: a strip with one
 * sign flipped differs exactly where the flipped triangle covers a sample;
 * the first prism on depth pass and the rest on depth fail is the same
 * whole, and once the exact pairs' cut left out a pair it shared differs
 * exactly where its left-out triangles cover a sample (so the unit is the
 * whole strip); the ops the wrong way round (the sabotage) differ exactly
 * where the depth-pass stencil is neither 0 nor 32.  The seeded generator
 * gives 296, 162 and 99 such cases; at least half of each must stay on the
 * raster.  About 1.2 s (gcc -O2).
 * frames: the start-up self-test on the device passed; sabotage
 * (ICO_RD_VOLUME_ZFAIL=sabotage): failed.  77 (SKIP) without a device. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_comp_box.h"
#include "rd_try_rows.h"
#include "rd_volume_bounds_plan.h" /* rd_vb_prism, rd_vb_plan */
#include "rd_volume_pairs_plan.h"  /* rd_vp_cut */
#include "rd_volume_zfail.h"

#ifdef RD_VZF_TEST_DEVICE
#include "vk/rhi_vk.h"
#endif

static int failures;
#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                 \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

static uint32_t s_rng = 9191u;

static uint32_t rnd(void)
{
    s_rng = s_rng * 1664525u + 1013904223u;
    return s_rng >> 8;
}

static int32_t rndIn(int32_t lo, int32_t hi)
{
    return lo + (int32_t)(rnd() % (uint32_t)(hi - lo + 1));
}

/* ------------------------------------------------------------ the words */
static void testWords(void)
{
    CHECK(rd__volume_zfail_env("0") == 0);
    CHECK(rd__volume_zfail_env("1") == 1);
    CHECK(rd__volume_zfail_env("auto") == 2);
    CHECK(rd__volume_zfail_env("sabotage") == 3);
    CHECK(rd__volume_zfail_env("count") == 4);
    unsetenv("ICO_RD_VOLUME_ZFAIL");
    CHECK(rd__volume_zfail_env(NULL) == -1);
    CHECK(rd__volume_zfail_env("") == -1);
    CHECK(rd__volume_zfail_mode() == (RD_VOLUME_ZFAIL_DEFAULT ? RD_VZF_ALL : RD_VZF_OFF));
    rd__tr_force(RD_TR_V124_VOL_ZFAIL);
    CHECK(rd__volume_zfail_mode() == RD_VZF_ALL);
    rd__tr_force(RD_TR_V124_VOL_ZFAIL_AUTO);
    CHECK(rd__volume_zfail_mode() == RD_VZF_AUTO);
    rd__tr_force(RD_TR_V124_COMP_BOX);
    CHECK(rd__comp_box_on());
    rd__tr_force(-1);
    CHECK(rd__volume_zfail_mode() == (RD_VOLUME_ZFAIL_DEFAULT ? RD_VZF_ALL : RD_VZF_OFF));
    CHECK(!rd__volume_zfail_want()); /* no device, no self-test */
    CHECK(rd__comp_box_parse("prev") == 1);
    CHECK(rd__comp_box_parse("1") == 0 && rd__comp_box_parse("") == 0 &&
          rd__comp_box_parse(NULL) == 0);

    /* the box of a read-back count: a row pitch wider than the image */
    enum { W = 20, H = 9, PITCH = 96 };

    static uint8_t px[PITCH * H];
    memset(px, 0, sizeof(px));
    RdSbBox b = rd__comp_box_scan(px, W, H, PITCH);
    CHECK(b.empty);
    px[3 * PITCH + 7 * 4 + 2] = 1;  /* (7,3) */
    px[6 * PITCH + 2 * 4 + 0] = 9;  /* (2,6) */
    px[4 * PITCH + 19 * 4 + 3] = 4; /* (19,4) */
    px[8 * PITCH + 21 * 4] = 7;     /* past the image in the pitch: not read */
    b = rd__comp_box_scan(px, W, H, PITCH);
    CHECK(!b.empty && b.x0 == 2 && b.x1 == 19 && b.y0 == 3 && b.y1 == 6);
    const RdSbBox in = {2, 3, 19, 6, 0}, small = {3, 3, 19, 6, 0}, none = {0, 0, 0, 0, 1};
    CHECK(rd__comp_box_inside(b, in) && !rd__comp_box_inside(b, small));
    CHECK(rd__comp_box_inside(none, small) && !rd__comp_box_inside(b, none));
}

/* ------------------------------------------------------------ a strip */
#define MAXP 128
#define MAXT (MAXP * RD_VB_PRISM_TRIS)

typedef struct Strip {
    IcoSpriteVertex v[MAXT * 3];
    uint32_t nInc, nDec;
} Strip;

static int s_s0[MAXP];

/* prisms of corners x, y, z [p][6]: increments then decrements, tagged by
 * their place; flip: one triangle's sign of that prism turned (open) */
static void pack(int np, const int32_t (*x)[6], const int32_t (*y)[6], const uint32_t (*z)[6],
                 int flip, Strip *s)
{
    static uint8_t corner[MAXT][3];
    static bool inc[MAXT];
    uint32_t ni = 0;
    for (int p = 0; p < np; p++) {
        rd_vb_prism(x[p], y[p], s_s0[p] ? s_s0[p] : 1, &corner[p * 8], &inc[p * 8]);
        if (p == flip) {
            inc[p * 8 + 4] = !inc[p * 8 + 4];
        }
        for (int k = 0; k < 8; k++) {
            ni += inc[p * 8 + k];
        }
    }
    uint32_t at[2] = {0, ni};
    for (int t = 0; t < np * 8; t++) {
        const int p = t / 8;
        uint32_t *a = &at[inc[t] ? 0 : 1];
        for (int j = 0; j < 3; j++) {
            IcoSpriteVertex *o = &s->v[*a * 3u + (uint32_t)j];
            memset(o, 0, sizeof(*o));
            const int c = corner[t][j];
            o->x = (uint16_t)x[p][c];
            o->y = (uint16_t)y[p][c];
            o->z = z[p][c];
            const uint32_t tag = (uint32_t)t + 1u;
            o->rgba[0] = (uint8_t)tag;
            o->rgba[1] = (uint8_t)(tag >> 8);
            o->rgba[2] = (uint8_t)(tag >> 16);
            o->rgba[3] = (uint8_t)(tag >> 24);
        }
        (*a)++;
    }
    s->nInc = ni;
    s->nDec = (uint32_t)np * 8u - ni;
}

#define MESH0                                                                                      \
    256 /* the corners' origin (12.4): the offset (at most 0.7 of 320) and the
                     jitters keep every corner above 0, and the first cells on the raster */

/* a grid mesh of gx x gy cells (two caster triangles each, corners shared,
 * a third turned clockwise and extruded the other way), each corner
 * extruded by the offset plus its own jitter, the Z of both ends across
 * the stored depth.  The offset lies between the grid's edge directions
 * (testRandom), so the side quads are wide (rd_vb_tri_wide) and the
 * prisms closed; a narrower offset leaves a prism open, the strip with it */
static int meshOf(int gx, int gy, int32_t cell, int32_t offx, int32_t offy, int32_t (*x)[6],
                  int32_t (*y)[6], uint32_t (*z)[6])
{
    enum { MC = (8 + 1) * (8 + 1) };

    int32_t cx[MC], cy[MC], bx[MC], by[MC];
    uint32_t tz[MC], bz[MC];
    for (int j = 0; j <= gy; j++) {
        for (int i = 0; i <= gx; i++) {
            const int c = j * (gx + 1) + i;
            cx[c] = MESH0 + i * cell + rndIn(-cell / 16, cell / 16);
            cy[c] = MESH0 + j * cell + rndIn(-cell / 16, cell / 16);
            bx[c] = cx[c] + offx + rndIn(-cell / 48, cell / 48);
            by[c] = cy[c] + offy + rndIn(-cell / 48, cell / 48);
            tz[c] = 0xA0000000u + rnd() % 0x20000000u;
            bz[c] = 0x40000000u + rnd() % 0x20000000u;
        }
    }
    int np = 0;
    for (int j = 0; j < gy; j++) {
        for (int i = 0; i < gx; i++) {
            const int c00 = j * (gx + 1) + i, c10 = c00 + 1, c01 = c00 + gx + 1, c11 = c01 + 1;
            int tri[2][3];
            if (rnd() & 1) {
                const int a[2][3] = {{c00, c01, c10}, {c10, c01, c11}};
                memcpy(tri, a, sizeof(tri));
            } else {
                const int a[2][3] = {{c00, c01, c11}, {c00, c11, c10}};
                memcpy(tri, a, sizeof(tri));
            }
            for (int h = 0; h < 2; h++) {
                s_s0[np] = 1;
                if (rnd() % 3u == 0) {
                    const int r = (int)(rnd() % 3u);
                    const int t[3] = {tri[h][r], tri[h][(r + 2) % 3], tri[h][(r + 1) % 3]};
                    memcpy(tri[h], t, sizeof(t));
                    s_s0[np] = -1;
                }
                for (int k = 0; k < 3; k++) {
                    const int c = tri[h][k];
                    x[np][k] = cx[c];
                    y[np][k] = cy[c];
                    z[np][k] = tz[c];
                    x[np][3 + k] = bx[c];
                    y[np][3 + k] = by[c];
                    z[np][3 + k] = bz[c];
                }
                np++;
            }
        }
    }
    return np;
}

/* ------------------------------------------------- the CPU rasterizer */
#define RW 128
#define RH 96

typedef struct Raster {
    double scale;
    float depth[RW * RH];
    uint8_t st[RW * RH];
} Raster;

/* one triangle of sign inc: on depth pass (fail 0) INCR / DECR where
 * GEQUAL passes; on depth fail (fail 1) the op swapped where it fails;
 * fail 2 (the sabotage) the op not swapped where it fails */
static void drawTri(Raster *r, const IcoSpriteVertex *v, bool inc, int fail)
{
    int64_t X[3], Y[3];
    for (int j = 0; j < 3; j++) {
        X[j] = llround((double)v[j].x / 16.0 * r->scale * 256.0);
        Y[j] = llround((double)v[j].y / 16.0 * r->scale * 256.0);
    }
    int64_t area = (X[1] - X[0]) * (Y[2] - Y[0]) - (X[2] - X[0]) * (Y[1] - Y[0]);
    if (area == 0) {
        return;
    }
    int o[3] = {0, 1, 2};
    if (area < 0) {
        o[1] = 2;
        o[2] = 1;
        area = -area;
    }
    const float d[3] = {(float)v[o[0]].z * (float)(1.0 / 4294967296.0),
                        (float)v[o[1]].z * (float)(1.0 / 4294967296.0),
                        (float)v[o[2]].z * (float)(1.0 / 4294967296.0)};
    int64_t x0 = X[0], x1 = X[0], y0 = Y[0], y1 = Y[0];
    for (int j = 1; j < 3; j++) {
        x0 = X[j] < x0 ? X[j] : x0;
        x1 = X[j] > x1 ? X[j] : x1;
        y0 = Y[j] < y0 ? Y[j] : y0;
        y1 = Y[j] > y1 ? Y[j] : y1;
    }
    const int px0 = x0 / 256 - 1 < 0 ? 0 : (int)(x0 / 256 - 1);
    const int py0 = y0 / 256 - 1 < 0 ? 0 : (int)(y0 / 256 - 1);
    const int px1 = x1 / 256 + 1 >= RW ? RW - 1 : (int)(x1 / 256 + 1);
    const int py1 = y1 / 256 + 1 >= RH ? RH - 1 : (int)(y1 / 256 + 1);
    for (int py = py0; py <= py1; py++) {
        for (int px = px0; px <= px1; px++) {
            const int64_t sx = (int64_t)px * 256 + 128, sy = (int64_t)py * 256 + 128;
            int64_t e[3];
            bool in = true;
            for (int k = 0; k < 3 && in; k++) {
                const int a = o[k], b = o[(k + 1) % 3];
                const int64_t dx = X[b] - X[a], dy = Y[b] - Y[a];
                e[k] = dx * (sy - Y[a]) - dy * (sx - X[a]);
                const bool own = dy < 0 || (dy == 0 && dx > 0); /* one owner a shared edge */
                in = e[k] > 0 || (e[k] == 0 && own);
            }
            if (!in) {
                continue;
            }
            const double w0 = (double)e[1] / (double)area, w1 = (double)e[2] / (double)area;
            const float frag = (float)(w0 * d[0] + w1 * d[1] + (1.0 - w0 - w1) * d[2]);
            const int i = py * RW + px;
            const bool passes = frag >= r->depth[i];
            int step = 0;
            if (fail == 0 && passes) {
                step = inc ? 1 : -1;
            } else if (fail == 1 && !passes) {
                step = inc ? -1 : 1;
            } else if (fail == 2 && !passes) {
                step = inc ? 1 : -1;
            }
            r->st[i] = (uint8_t)((r->st[i] + 64 + step) & 63);
        }
    }
}

static void drawStrip(Raster *r, const Strip *s, int fail)
{
    for (uint32_t t = 0; t < s->nInc + s->nDec; t++) {
        drawTri(r, &s->v[t * 3u], t < s->nInc, fail);
    }
}

static bool closedOf(const Strip *s)
{
    static IcoSpriteVertex out[MAXT * 3];
    RdVbPlan plan;
    return rd_vb_plan(s->v, s->nInc, s->nDec, 1u, NULL, &plan, out) && plan.prisms > 0 &&
           plan.closed == plan.prisms && plan.openTris == 0;
}

static Strip s_a, s_cut;
static int32_t s_x[MAXP][6], s_y[MAXP][6];
static uint32_t s_z[MAXP][6];
static Raster s_r[2];

/* the stencil of strip s drawn on depth pass (whole) and on depth fail
 * (cut, its form f): whether they are the same byte for byte */
static bool sameOf(const Strip *s, const Strip *cut, double scale, int f)
{
    for (int k = 0; k < 2; k++) {
        s_r[k].scale = scale;
        memset(s_r[k].st, 0, sizeof(s_r[k].st));
    }
    for (int i = 0; i < RW * RH; i++) {
        /* a stored depth across the volumes, its own at each pixel */
        s_r[0].depth[i] = s_r[1].depth[i] =
            (float)(0x40000000u + rnd() % 0x80000000u) * (float)(1.0 / 4294967296.0);
    }
    drawStrip(&s_r[0], s, 0);
    drawStrip(&s_r[1], cut, f);
    return memcmp(s_r[0].st, s_r[1].st, sizeof(s_r[0].st)) == 0;
}

static uint32_t tagOf(const IcoSpriteVertex *v)
{
    return v->rgba[0] | (uint32_t)v->rgba[1] << 8;
}

/* where the proof says a pair of forms must differ: whether the triangles
 * of s whose tag is base + k with bit k set in want, drawn with their signs
 * where every fragment passes, leave any sample not 0 mod 64 */
static bool coversOf(const Strip *s, double scale, uint32_t base, uint32_t want)
{
    static Raster c;
    c.scale = scale;
    memset(c.st, 0, sizeof(c.st));
    memset(c.depth, 0, sizeof(c.depth)); /* every fragment passes GEQUAL 0 */
    for (uint32_t t = 0; t < s->nInc + s->nDec; t++) {
        const uint32_t tag = tagOf(&s->v[t * 3u]);
        if (tag >= base && tag - base < 32u && (want >> (tag - base) & 1u)) {
            drawTri(&c, &s->v[t * 3u], t < s->nInc, 0);
        }
    }
    for (int i = 0; i < RW * RH; i++) {
        if (c.st[i]) {
            return true;
        }
    }
    return false;
}

/* whether the stencil holds a value other than 0 and 32 (where 2 x the
 * failing sum is not 0 mod 64: the sabotage's form differs there) */
static bool notHalf(const Raster *r)
{
    for (int i = 0; i < RW * RH; i++) {
        if (r->st[i] != 0 && r->st[i] != 32) {
            return true;
        }
    }
    return false;
}

static void testRandom(void)
{
    int closedSame = 0, closedN = 0, cutN = 0, openDiffer = 0, openN = 0, mixDiffer = 0, mixN = 0,
        sabDiffer = 0, wholeN = 0, wholeSame = 0, sabWant = 0, openWant = 0, mixWant = 0;
    static RdVpScratch scr;
    for (int it = 0; it < 300; it++) {
        const int gx = rndIn(2, 6), gy = rndIn(2, 5);
        const int32_t cell = rndIn(200, 320);
        /* the offset at 22.5 degrees past one of the grid's eight edge
         * directions, 0.5 to 0.7 cells long */
        const double ang = (22.5 + 45.0 * (double)(rnd() % 8u)) * (3.14159265358979 / 180.0);
        const double len = (double)cell * (0.5 + 0.2 * (double)(rnd() % 1000u) / 1000.0);
        const int np = meshOf(gx, gy, cell, (int32_t)lround(len * cos(ang)),
                              (int32_t)lround(len * sin(ang)), s_x, s_y, s_z);
        const double scale = 0.5 + 0.25 * (double)(rnd() % 14u);
        /* the whole strip closed: the same, cut or not */
        pack(np, (const int32_t (*)[6])s_x, (const int32_t (*)[6])s_y, (const uint32_t (*)[6])s_z,
             -1, &s_a);
        if (closedOf(&s_a)) {
            closedN++;
            s_cut = s_a;
            RdVpStats vs;
            memset(&vs, 0, sizeof(vs));
            cutN += rd_vp_cut(s_cut.v, &s_cut.nInc, &s_cut.nDec, NULL, RD_VP_EXACT, false, &scr,
                              &vs) != 0;
            closedSame += sameOf(&s_a, &s_cut, scale, 1);
            /* the depth-pass stencil P = -(the failing sum): the swapped ops
             * the wrong way round give the failing sum, so they differ
             * exactly where P is not 0 or 32 (the volumes on the raster) */
            const bool sabSame = sameOf(&s_a, &s_a, scale, 2);
            sabDiffer += !sabSame;
            sabWant += notHalf(&s_r[0]);
            CHECK(sabSame == !notHalf(&s_r[0]));
        }
        /* one prism open: not closed, and on depth fail it differs */
        const int open = (int)(rnd() % (uint32_t)np);
        pack(np, (const int32_t (*)[6])s_x, (const int32_t (*)[6])s_y, (const uint32_t (*)[6])s_z,
             open, &s_a);
        CHECK(!closedOf(&s_a));
        openN++;
        {
            /* S = 2 x the flipped triangle's sign where it covers a sample:
             * the forms differ exactly where it lies on the raster */
            const bool same = sameOf(&s_a, &s_a, scale, 1);
            /* pack's triangle 4 of the open prism, tag 8 p + 5 */
            const bool want = coversOf(&s_a, scale, (uint32_t)open * 8u + 5u, 1u);
            openDiffer += !same;
            openWant += want;
            CHECK(same == !want);
        }
        /* the closed strip on depth fail but its first prism on depth pass:
         * whole (each prism closed) the same; cut by the exact pairs with
         * that prism short of a triangle (a pair shared with a neighbour
         * left out) it differs: the unit is the whole strip once cut */
        pack(np, (const int32_t (*)[6])s_x, (const int32_t (*)[6])s_y, (const uint32_t (*)[6])s_z,
             -1, &s_a);
        if (closedOf(&s_a) && np > 1) {
            s_cut = s_a;
            RdVpStats vs;
            memset(&vs, 0, sizeof(vs));
            (void)rd_vp_cut(s_cut.v, &s_cut.nInc, &s_cut.nDec, NULL, RD_VP_EXACT, false, &scr, &vs);
            uint32_t first = 0, kept = 0;
            for (uint32_t t = 0; t < s_cut.nInc + s_cut.nDec; t++) {
                const uint32_t tag = tagOf(&s_cut.v[t * 3u]);
                first += tag <= 8u;
                kept |= tag <= 8u ? 1u << (tag - 1u) : 0u;
            }
            for (int form = 0; form < 2; form++) {
                const Strip *m = form ? &s_cut : &s_a;
                if (form == 1 && first == 8u) {
                    continue; /* the first prism whole: nothing shared was left out */
                }
                for (int k = 0; k < 2; k++) {
                    s_r[k].scale = scale;
                    memset(s_r[k].st, 0, sizeof(s_r[k].st));
                }
                for (int i = 0; i < RW * RH; i++) {
                    s_r[0].depth[i] = s_r[1].depth[i] =
                        (float)(0x40000000u + rnd() % 0x80000000u) * (float)(1.0 / 4294967296.0);
                }
                drawStrip(&s_r[0], &s_a, 0);
                for (uint32_t t = 0; t < m->nInc + m->nDec; t++) {
                    const uint32_t tag = m->v[t * 3u].rgba[0] | (uint32_t)m->v[t * 3u].rgba[1] << 8;
                    drawTri(&s_r[1], &m->v[t * 3u], t < m->nInc, tag <= 8u ? 0 : 1);
                }
                const bool differ = memcmp(s_r[0].st, s_r[1].st, sizeof(s_r[0].st)) != 0;
                if (form == 0) {
                    wholeN++;
                    wholeSame += !differ;
                } else {
                    /* the difference is minus the first prism's left-out
                     * triangles' coverage with their signs (each pair's
                     * other half is in the depth-fail form): they differ
                     * exactly where those triangles lie on the raster */
                    const bool want = coversOf(&s_a, scale, 1u, 0xFFu & ~kept);
                    mixN++;
                    mixDiffer += differ;
                    mixWant += want;
                    CHECK(differ == want);
                }
            }
        }
    }
    printf("rd_volume_zfail: %d of 300 strips closed (%d of them cut by the exact pairs), %d the "
           "same on depth fail; the swapped ops the wrong way round: %d differ (%d with the "
           "volumes on the raster); one prism open: %d of %d differ (%d with the flipped triangle "
           "on the raster); the first prism of a closed strip on depth pass: whole %d of %d the "
           "same, cut short of a shared pair %d of %d differ (%d with a left-out triangle on the "
           "raster)\n",
           closedN, cutN, closedSame, sabDiffer, sabWant, openDiffer, openN, openWant, wholeSame,
           wholeN, mixDiffer, mixN, mixWant);
    /* the generator closes every strip by construction (meshOf: the offset
       22.5 degrees from every edge direction, the jitters small enough that
       each side quad stays wide, every corner inside 16 bits) */
    CHECK(closedN == 300);
    CHECK(wholeSame == wholeN && closedSame == closedN);
    CHECK(cutN > 0);
    /* each "differ" count equals the proof's prediction strip by strip
       (checked above); these floors only keep the cases from vanishing
       off the raster: half of them at least */
    CHECK(sabWant * 2 >= closedN && openWant * 2 >= openN && mixWant * 2 >= mixN && mixN > 0);
}

#ifdef RD_VZF_TEST_DEVICE
static int testDevice(const char *mode)
{
    const bool sabotage = strcmp(mode, "sabotage") == 0;
    RdSettings st;
    memset(&st, 0, sizeof(st));
    st.preset = RD_PRESET_ENHANCED;
    st.aspect = 16.0f / 9.0f;
    st.sceneScale = 2.0f;
    st.fullPixel = 1;
    st.outputWidth = 1280;
    st.outputHeight = 720;
    if (!rd_init(640, 448, &st, NULL)) {
        printf("rd_volume_zfail_test: SKIP: no usable device\n");
        return 77;
    }
    const bool passed = rd__volume_zfail_selftest();
    const char *words = NULL;
    const int state = rd__volume_zfail_test_state(&words);
    printf("  the start-up self-test: %s\n", words);
    if (sabotage) {
        CHECK(!passed && state == 2 && strncmp(words, "failed", 6) == 0);
        CHECK(!rd__volume_zfail_want());
    } else {
        CHECK(passed && state == 1);
        CHECK(rd__volume_zfail_mode() == RD_VZF_ALL && rd__volume_zfail_want());
        rd__tr_force(RD_TR_V124_VOL_ZFAIL_AUTO);
        CHECK(rd__volume_zfail_mode() == RD_VZF_AUTO);
        rd__tr_force(-1);
    }
    CHECK(rhi_vk_validation_error_count() == 0);
    rd_shutdown();
    return failures ? 1 : 0;
}
#endif

int main(int argc, char **argv)
{
    const char *mode = argc > 1 ? argv[1] : "cpu";
    if (strcmp(mode, "cpu") == 0) {
        testWords();
        testRandom();
    } else {
#ifdef RD_VZF_TEST_DEVICE
        const int rc = testDevice(mode);
        if (rc == 0) {
            printf("rd_volume_zfail_test %s: ok\n", mode);
        }
        return rc;
#else
        printf("rd_volume_zfail_test: mode %s needs the device build\n", mode);
        return 2;
#endif
    }
    if (failures) {
        printf("rd_volume_zfail_test: %d failure(s)\n", failures);
        return 1;
    }
    printf("rd_volume_zfail_test cpu: ok\n");
    return 0;
}
