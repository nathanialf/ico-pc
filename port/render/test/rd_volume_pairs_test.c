/* rd_volume_pairs_test.c: the shadow volumes' shared side quads left out
 * (port/render/rd_volume_pairs_plan.c, rd_volume_pairs.c).
 *
 * cpu: hand-made pairs (two prisms on one edge: one pair; a sign flipped, a
 * corner's z or x one unit off, a thin quad, untagged: none), the cut over
 * 300 random meshes (every kept triangle once, in its list's order, four
 * triangles a pair left out, the sabotage's two), and the same meshes on a
 * CPU rasterizer with the GPU's rules (corners snapped at 0.5x to 3.75x,
 * one owner a shared edge, GEQUAL, INCR / DECR mod 64): with every
 * fragment passing, or every one failing, the stencil drawn whole and cut
 * is the same byte for byte; with a stored depth across the volumes, every
 * sample that differs lies in a sliver (among the left-out triangles over
 * it some pass and some fail); the sabotaged cut differs where everything
 * passes (all of this the earlier form, RD_VP_ALL).  The exact form
 * (RD_VP_EXACT): hand-made pairs (the same primitives: one pair; a far
 * corner one unit off: no match; the other diagonal and the same diagonal
 * in another vertex order: refused and counted, the earlier form pairs
 * them; a corner outside the limit: no candidate; the sabotage twin: the
 * increment alone), and 200 random meshes of mixed winding with the stored
 * depth across the volumes: the stencil drawn whole and cut by the exact
 * form the same byte for byte in every scene (the earlier form differs in
 * most), the sabotage differs.  Then the cut's time on a lamps-size strip
 * (quickest of 200).
 * frames: the start-up self-test on the device passed; sabotage
 * (ICO_RD_VOLUME_PAIRS=sabotage): refused.  77 (SKIP) without a device. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "rd_volume_bounds_plan.h" /* rd_vb_prism */
#include "rd_volume_pairs_plan.h"

#ifdef RD_VP_TEST_DEVICE
#include "rd_internal.h"
#include "rd_volume_pairs.h"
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

static uint32_t s_rng = 4242u;

static uint32_t rnd(void)
{
    s_rng = s_rng * 1664525u + 1013904223u;
    return s_rng >> 8;
}

static int32_t rndIn(int32_t lo, int32_t hi)
{
    return lo + (int32_t)(rnd() % (uint32_t)(hi - lo + 1));
}

/* ------------------------------------------------------------ a mesh */
#define MAXP 512
#define MAXT (MAXP * RD_VB_PRISM_TRIS)

typedef struct Strip {
    IcoSpriteVertex v[MAXT * 3];
    uint32_t nInc, nDec;
} Strip;

static void setTag(IcoSpriteVertex *v, uint32_t tag)
{
    v->rgba[0] = (uint8_t)tag;
    v->rgba[1] = (uint8_t)(tag >> 8);
    v->rgba[2] = (uint8_t)(tag >> 16);
    v->rgba[3] = (uint8_t)(tag >> 24);
}

/* each prism's extrusion sign (rd_vb_prism's s0): 1 but where a test turns
 * a caster triangle clockwise */
static int s_s0[MAXP];

/* prisms p of corners x, y, z [p][6] into s: increments then decrements,
 * tagged by their place */
static void pack(int np, const int32_t (*x)[6], const int32_t (*y)[6], const uint32_t (*z)[6],
                 Strip *s)
{
    uint8_t corner[MAXT][3];
    bool inc[MAXT];
    uint32_t ni = 0;
    for (int p = 0; p < np; p++) {
        rd_vb_prism(x[p], y[p], s_s0[p] ? s_s0[p] : 1, &corner[p * 8], &inc[p * 8]);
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
            setTag(o, (uint32_t)t + 1u);
        }
        (*a)++;
    }
    s->nInc = ni;
    s->nDec = (uint32_t)np * 8u - ni;
}

static bool s_mixed; /* meshOf: a third of the caster triangles clockwise */

/* a grid mesh of gx x gy cells (two caster triangles each, counter-
 * clockwise on the screen, corners shared), each corner extruded by the
 * mesh's offset plus its own jitter; zMode 0 random, else as given */
static int meshOf(int gx, int gy, int32_t cell, int32_t offx, int32_t offy, uint32_t zTop,
                  uint32_t zBot, uint32_t zJit, int32_t (*x)[6], int32_t (*y)[6], uint32_t (*z)[6])
{
    int32_t cx[(16 + 1) * (16 + 1)], cy[(16 + 1) * (16 + 1)], bx[(16 + 1) * (16 + 1)],
        by[(16 + 1) * (16 + 1)];
    uint32_t tz[(16 + 1) * (16 + 1)], bz[(16 + 1) * (16 + 1)];
    for (int j = 0; j <= gy; j++) {
        for (int i = 0; i <= gx; i++) {
            const int c = j * (gx + 1) + i;
            cx[c] = 64 + i * cell + rndIn(-cell / 6, cell / 6);
            cy[c] = 64 + j * cell + rndIn(-cell / 6, cell / 6);
            bx[c] = cx[c] + offx + rndIn(-cell / 12, cell / 12);
            by[c] = cy[c] + offy + rndIn(-cell / 12, cell / 12);
            tz[c] = zTop + (zJit ? rnd() % zJit : 0u);
            bz[c] = zBot + (zJit ? rnd() % zJit : 0u);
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
                if (s_mixed && rnd() % 3u == 0) {
                    /* clockwise from a rotated start, extruded with the
                     * opposite sign (a caster mesh of mixed winding) */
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
    uint8_t pass[RW * RH], fail[RW * RH]; /* the left-out triangles' fragments */
} Raster;

static float depthOf(uint32_t z)
{
    return (float)z * (float)(1.0 / 4294967296.0);
}

/* one triangle: INCR or DECR where GEQUAL passes; mark: count its
 * fragments' passes and fails instead */
static void drawTri(Raster *r, const IcoSpriteVertex *v, bool inc, bool mark)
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
    const float d[3] = {depthOf(v[o[0]].z), depthOf(v[o[1]].z), depthOf(v[o[2]].z)};
    /* the triangle's box in pixels, inside the raster */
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
            if (mark) {
                r->pass[i] += passes;
                r->fail[i] += !passes;
            } else if (passes) {
                r->st[i] = (uint8_t)((r->st[i] + (inc ? 1 : 63)) & 63);
            }
        }
    }
}

static void drawStrip(Raster *r, const IcoSpriteVertex *v, uint32_t nInc, uint32_t nDec)
{
    for (uint32_t t = 0; t < nInc + nDec; t++) {
        drawTri(r, &v[t * 3u], t < nInc, false);
    }
}

/* ------------------------------------------------------------ cases */
static Strip s_a, s_b;
static int32_t s_x[MAXP][6], s_y[MAXP][6];
static uint32_t s_z[MAXP][6];

static uint32_t cutOf(Strip *s, bool sabotage, RdVpStats *st)
{
    static RdVpScratch scr;
    return rd_vp_cut(s->v, &s->nInc, &s->nDec, NULL, RD_VP_ALL, sabotage, &scr, st);
}

static void testHand(void)
{
    /* two caster triangles on one edge, (0,0)-(0,1) in cells of 40 pixels */
    const int32_t C = 640;
    const int32_t px[4] = {0, 0, C, -C}, py[4] = {0, C, C / 2, C / 2};
    const int tri[2][3] = {{0, 1, 2}, {0, 3, 1}}; /* counter-clockwise, y down */
    for (int variant = 0; variant < 6; variant++) {
        for (int p = 0; p < 2; p++) {
            for (int k = 0; k < 3; k++) {
                const int c = tri[p][k];
                s_x[p][k] = 3000 + px[c];
                s_y[p][k] = 3000 + py[c];
                s_x[p][3 + k] = s_x[p][k] + 200;
                s_y[p][3 + k] = s_y[p][k] + 90;
                s_z[p][k] = 0x40000000u + (uint32_t)c * 7u;
                s_z[p][3 + k] = 0x20000000u + (uint32_t)c * 5u;
            }
        }
        if (variant == 2) {
            s_z[1][0] += 1; /* corner 0's top one unit off in the second prism */
        } else if (variant == 3) {
            s_x[1][2] += 1; /* corner 1's top x one unit off */
        } else if (variant == 4) {
            /* thin: the extrusion along the shared edge */
            for (int p = 0; p < 2; p++) {
                for (int k = 0; k < 3; k++) {
                    s_x[p][3 + k] = s_x[p][k];
                    s_y[p][3 + k] = s_y[p][k] + 3;
                }
            }
        }
        pack(2, (const int32_t (*)[6])s_x, (const int32_t (*)[6])s_y, (const uint32_t (*)[6])s_z,
             &s_a);
        if (variant == 1) {
            /* a sign flipped: the second prism's increments taken as decrements */
            s_a.nDec += s_a.nInc - 4;
            s_a.nInc = 4;
        }
        if (variant == 5) {
            setTag(&s_a.v[0], 0); /* untagged */
        }
        RdVpStats st;
        const uint32_t d = cutOf(&s_a, false, &st);
        const uint32_t want = variant == 0 ? 4u : 0u;
        if (d != want) {
            printf("  hand-made variant %d: %u left out, %u pairs, %u quads\n", variant, d,
                   st.pairs, st.quads);
        }
        CHECK(d == want);
        CHECK(variant != 0 || (st.pairs == 1 && s_a.nInc + s_a.nDec == 12));
    }
}

/* the kept triangles are the strip's less the left-out ones, in order */
static bool keptInOrder(const Strip *before, const Strip *after, uint32_t dropped)
{
    const uint32_t n0 = before->nInc + before->nDec, n1 = after->nInc + after->nDec;
    if (n0 != n1 + dropped) {
        return false;
    }
    uint32_t j = 0;
    for (uint32_t t = 0; t < n0 && j < n1; t++) {
        if (memcmp(&before->v[t * 3u], &after->v[j * 3u], 3u * sizeof(IcoSpriteVertex)) == 0 &&
            ((t < before->nInc) == (j < after->nInc))) {
            j++;
        }
    }
    return j == n1;
}

static void testRandom(void)
{
    static Raster ra, rb;
    uint64_t pairs = 0, quads = 0, dropped = 0, tris = 0, written = 0, differ = 0, sliver = 0;
    int same = 0, sabotaged = 0, scenes = 0;
    for (int m = 0; m < 300; m++) {
        const int gx = rndIn(2, 9), gy = rndIn(2, 7);
        const double scales[6] = {0.5, 1.0, 1.5, 2.25, 3.0, 3.75};
        const double scale = scales[m % 6];
        const int32_t cell = (int32_t)((RW * 16.0 / scale - 256.0) / (gx + 3));
        const int32_t offx = rndIn(-cell / 3, cell / 2), offy = rndIn(cell / 10, cell / 2);
        const int mode = m % 3; /* 0 all pass, 1 all fail, 2 across */
        const uint32_t zTop = 0x90000000u, zBot = mode == 2 ? 0x30000000u : 0x60000000u;
        const int np = meshOf(gx, gy, cell, offx, offy, zTop, zBot, 0x100000u, s_x, s_y, s_z);
        pack(np, (const int32_t (*)[6])s_x, (const int32_t (*)[6])s_y, (const uint32_t (*)[6])s_z,
             &s_a);
        s_b = s_a;
        RdVpStats st;
        const uint32_t d = cutOf(&s_b, false, &st);
        CHECK(d == st.pairs * 4u && d == st.dropped);
        CHECK(keptInOrder(&s_a, &s_b, d));
        pairs += st.pairs;
        quads += st.quads;
        dropped += d;
        tris += (uint64_t)np * 8u;
        /* the raster: whole against cut */
        memset(&ra, 0, sizeof(ra));
        ra.scale = scale;
        for (int i = 0; i < RW * RH; i++) {
            ra.depth[i] = mode == 0 ? 0.0f
                          : mode == 1
                              ? 1.0f
                              : 0.25f + 0.40f * (float)(i % RW) / RW + 0.05f * (float)(i / RW) / RH;
        }
        rb = ra;
        drawStrip(&ra, s_a.v, s_a.nInc, s_a.nDec);
        drawStrip(&rb, s_b.v, s_b.nInc, s_b.nDec);
        scenes++;
        int diffHere = 0;
        for (int i = 0; i < RW * RH; i++) {
            written += ra.st[i] != 0;
            diffHere += ra.st[i] != rb.st[i];
        }
        if (mode != 2) {
            CHECK(diffHere == 0);
            same += diffHere == 0;
        } else {
            /* every differing sample in a sliver: mark the left-out triangles */
            s_b = s_a;
            static RdVpScratch scr2;
            RdVpStats st2;
            (void)rd_vp_cut(s_b.v, &s_b.nInc, &s_b.nDec, NULL, RD_VP_ALL, false, &scr2, &st2);
            /* the left-out ones: those of s_a not kept (keptInOrder's walk) */
            const uint32_t n0 = s_a.nInc + s_a.nDec, n1 = s_b.nInc + s_b.nDec;
            uint32_t j = 0;
            for (uint32_t t = 0; t < n0; t++) {
                if (j < n1 &&
                    memcmp(&s_a.v[t * 3u], &s_b.v[j * 3u], 3u * sizeof(IcoSpriteVertex)) == 0) {
                    j++;
                } else {
                    drawTri(&rb, &s_a.v[t * 3u], t < s_a.nInc, true);
                }
            }
            for (int i = 0; i < RW * RH; i++) {
                if (ra.st[i] != rb.st[i]) {
                    differ++;
                    const bool in = rb.pass[i] && rb.fail[i];
                    sliver += in;
                    CHECK(in);
                }
            }
        }
        /* the sabotage where everything passes */
        if (mode == 0 && st.pairs) {
            Strip *c = &s_b;
            *c = s_a;
            RdVpStats st3;
            (void)cutOf(c, true, &st3);
            memset(rb.st, 0, sizeof(rb.st));
            drawStrip(&rb, c->v, c->nInc, c->nDec);
            sabotaged += memcmp(ra.st, rb.st, sizeof(ra.st)) != 0;
        }
    }
    CHECK(scenes == 300);
    printf("rd_volume_pairs: 300 meshes, %llu of %llu side quads paired, %llu of %llu triangles "
           "left out; %d of 200 scenes in front or behind the same; across: %llu samples differ of "
           "%llu written, %llu of them in a sliver; sabotage: %d of 100 scenes differ\n",
           (unsigned long long)pairs * 2u, (unsigned long long)quads, (unsigned long long)dropped,
           (unsigned long long)tris, same, (unsigned long long)differ, (unsigned long long)written,
           (unsigned long long)sliver, sabotaged);
    CHECK(pairs > 0 && dropped * 3u > tris / 2u);
    CHECK(same == 200);
    CHECK(sabotaged > 50);
}

/* the exact form (RD_VP_EXACT) on synthetic quads: two prisms on the edge
 * A-B, the second's caster D beyond it.  Variants: 0 the same primitives
 * (the second clockwise, A->B at its first side, sign -1): one pair; 1 a
 * far corner one unit off: no match; 2 the other diagonal (B->A at its
 * first side, counter-clockwise): refused, the earlier form pairs it;
 * 3 the same diagonal, the other vertex order (B->A at its second side):
 * refused; 4 a corner outside the limit (clipped): no candidate; 5 the
 * sabotage twin of 0: only the increment left out */
static void testExactHand(void)
{
    const int32_t C = 640, X0 = 3000, Y0 = 3000;
    /* A (0,0), B (0,C), C (C,C/2), D (-C,C/2): A B C counter-clockwise (y down) */
    const int32_t px[4] = {0, 0, C, -C}, py[4] = {0, C, C / 2, C / 2};
    static const int second[6][3] = {{0, 1, 3}, {0, 1, 3}, {1, 0, 3},
                                     {3, 1, 0}, {0, 1, 3}, {0, 1, 3}};
    static const int sign[6] = {-1, -1, 1, 1, -1, -1};
    for (int variant = 0; variant < 6; variant++) {
        const int tri[2][3] = {{0, 1, 2},
                               {second[variant][0], second[variant][1], second[variant][2]}};
        for (int p = 0; p < 2; p++) {
            s_s0[p] = p ? sign[variant] : 1;
            for (int k = 0; k < 3; k++) {
                const int c = tri[p][k];
                s_x[p][k] = X0 + px[c];
                s_y[p][k] = Y0 + py[c];
                s_x[p][3 + k] = s_x[p][k] + 200 + c * 3;
                s_y[p][3 + k] = s_y[p][k] + 90 - c * 2;
                s_z[p][k] = 0x40000000u + (uint32_t)c * 7u;
                s_z[p][3 + k] = 0x20000000u + (uint32_t)c * 5u;
            }
        }
        if (variant == 1) {
            s_z[1][3] += 1; /* the second prism's far A one unit off */
        }
        pack(2, (const int32_t (*)[6])s_x, (const int32_t (*)[6])s_y, (const uint32_t (*)[6])s_z,
             &s_a);
        s_s0[0] = s_s0[1] = 0;
        static RdVpScratch scr;
        RdVpStats st, sa;
        s_b = s_a;
        const int32_t lim[4] = {0, 0, X0 + 150, 65535}; /* variant 4: far corners beyond x */
        const uint32_t d = rd_vp_cut(s_b.v, &s_b.nInc, &s_b.nDec, variant == 4 ? lim : NULL,
                                     RD_VP_EXACT, variant == 5, &scr, &st);
        s_b = s_a;
        const uint32_t da = rd_vp_cut(s_b.v, &s_b.nInc, &s_b.nDec, variant == 4 ? lim : NULL,
                                      RD_VP_ALL, false, &scr, &sa);
        printf("  exact, hand-made variant %d: %u left out (pairs %u, the other diagonal %u, "
               "another order %u); every shared pair: %u left out\n",
               variant, d, st.pairs, st.otherDiag, st.otherOrder, da);
        switch (variant) {
        case 0:
            CHECK(d == 4 && st.pairs == 1 && st.sameDiag == 1 && da == 4);
            break;
        case 1:
            CHECK(d == 0 && st.pairs == 0 && st.otherDiag == 0 && da == 0);
            break;
        case 2:
            CHECK(d == 0 && st.otherDiag == 1 && st.otherOrder == 0 && da == 4);
            break;
        case 3:
            CHECK(d == 0 && st.otherOrder == 1 && st.otherDiag == 0 && da == 4);
            break;
        case 4:
            CHECK(d == 0 && st.pairs == 0 && da == 0);
            break;
        default:
            CHECK(d == 2 && st.pairs == 1); /* the sabotage: the increment alone */
            break;
        }
    }
}

/* the exact form over 200 random meshes of mixed winding on the CPU
 * rasterizer, the stored depth across the volumes (the case where the
 * earlier form differs): the stencil drawn whole and cut the same byte for
 * byte in every scene; the earlier form differs in some; the sabotage
 * differs where everything passes */
static void testExactRandom(void)
{
    static Raster ra, rb;
    static RdVpScratch scr;
    uint64_t pairs = 0, allPairs = 0, refusedDiag = 0, refusedOrder = 0;
    int same = 0, allDiffer = 0, sabotaged = 0, sabScenes = 0;
    s_mixed = true;
    for (int m = 0; m < 200; m++) {
        const int gx = 3 + (int)(rnd() % 6u), gy = 2 + (int)(rnd() % 5u);
        const int32_t cell = 120 + (int32_t)(rnd() % 160u);
        const double scale = (double)(1 + rnd() % 8u) * 0.5;
        const int np = meshOf(gx, gy, cell, rndIn(-cell, cell), rndIn(-cell, cell), 0x90000000u,
                              0x30000000u, 0x100000u, s_x, s_y, s_z);
        pack(np, (const int32_t (*)[6])s_x, (const int32_t (*)[6])s_y, (const uint32_t (*)[6])s_z,
             &s_a);
        memset(&ra, 0, sizeof(ra));
        ra.scale = scale;
        for (int i = 0; i < RW * RH; i++) {
            ra.depth[i] = 0.25f + 0.40f * (float)(i % RW) / RW + 0.05f * (float)(i / RW) / RH;
        }
        rb = ra;
        drawStrip(&ra, s_a.v, s_a.nInc, s_a.nDec);
        RdVpStats st;
        s_b = s_a;
        (void)rd_vp_cut(s_b.v, &s_b.nInc, &s_b.nDec, NULL, RD_VP_EXACT, false, &scr, &st);
        CHECK(keptInOrder(&s_a, &s_b, st.dropped));
        drawStrip(&rb, s_b.v, s_b.nInc, s_b.nDec);
        same += memcmp(ra.st, rb.st, sizeof(ra.st)) == 0;
        pairs += st.pairs;
        refusedDiag += st.otherDiag;
        refusedOrder += st.otherOrder;
        /* the earlier form on the same scene */
        s_b = s_a;
        (void)rd_vp_cut(s_b.v, &s_b.nInc, &s_b.nDec, NULL, RD_VP_ALL, false, &scr, &st);
        allPairs += st.pairs;
        memset(rb.st, 0, sizeof(rb.st));
        drawStrip(&rb, s_b.v, s_b.nInc, s_b.nDec);
        allDiffer += memcmp(ra.st, rb.st, sizeof(ra.st)) != 0;
        /* the sabotage twin where every fragment passes */
        Raster *rp = &rb;
        memset(rp, 0, sizeof(*rp));
        rp->scale = scale;
        static Raster rz;
        rz = *rp;
        drawStrip(&rz, s_a.v, s_a.nInc, s_a.nDec);
        s_b = s_a;
        (void)rd_vp_cut(s_b.v, &s_b.nInc, &s_b.nDec, NULL, RD_VP_EXACT, true, &scr, &st);
        if (st.pairs) {
            sabScenes++;
            drawStrip(rp, s_b.v, s_b.nInc, s_b.nDec);
            sabotaged += memcmp(rz.st, rp->st, sizeof(rz.st)) != 0;
        }
    }
    s_mixed = false;
    printf(
        "rd_volume_pairs: exact form, 200 mixed-winding meshes across the depth: %llu pairs left "
        "out (refused: %llu the other diagonal, %llu another order; every shared pair: %llu), "
        "%d of 200 scenes the same; every shared pair: %d scenes differ; sabotage: %d of %d "
        "scenes differ\n",
        (unsigned long long)pairs, (unsigned long long)refusedDiag,
        (unsigned long long)refusedOrder, (unsigned long long)allPairs, same, allDiffer, sabotaged,
        sabScenes);
    CHECK(pairs > 100 && refusedDiag > 0);
    CHECK(same == 200);
    CHECK(sabScenes > 50 &&
          sabotaged * 10 >= sabScenes * 9); /* a few left-out quads miss the raster */
}

static void testTime(void)
{
    /* the lamps frame's volumes: five strips of 168 prisms (a 12 x 7 grid),
     * 6,720 triangles (the phone's worst lamps frame: 5,824 in 5 strips) */
    const int np = meshOf(12, 7, 400, 130, 60, 0x90000000u, 0x30000000u, 0x100000u, s_x, s_y, s_z);
    pack(np, (const int32_t (*)[6])s_x, (const int32_t (*)[6])s_y, (const uint32_t (*)[6])s_z,
         &s_a);
    double best = 1e9;
    uint32_t d = 0;
    for (int r = 0; r < 200; r++) {
        struct timespec t0, t1;
        double us = 0.0;
        d = 0;
        for (int k = 0; k < 5; k++) {
            s_b = s_a;
            clock_gettime(CLOCK_MONOTONIC, &t0);
            RdVpStats st;
            d += cutOf(&s_b, false, &st);
            clock_gettime(CLOCK_MONOTONIC, &t1);
            us += (double)(t1.tv_sec - t0.tv_sec) * 1e6 + (double)(t1.tv_nsec - t0.tv_nsec) / 1e3;
        }
        best = us < best ? us : best;
    }
    printf("rd_volume_pairs: the cut of 5 strips of %d triangles (%u left out): %.1f us, quickest "
           "of 200\n",
           np * 8, d, best);
#if !defined(__SANITIZE_ADDRESS__) && !defined(__SANITIZE_THREAD__)
    CHECK(best < 5000.0);
#endif
}

#ifdef RD_VP_TEST_DEVICE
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
        printf("rd_volume_pairs_test: SKIP: no usable device\n");
        return 77;
    }
    const bool passed = rd__volume_pairs_selftest();
    const char *words = NULL;
    const int state = rd__volume_pairs_test_state(&words);
    printf("  the start-up self-test: %s\n", words);
    if (sabotage) {
        CHECK(!passed && state == 2 && strncmp(words, "failed", 6) == 0);
        CHECK(!rd__volume_pairs_on());
    } else {
        CHECK(passed && state == 1);
        CHECK(rd__volume_pairs_on());
        rd__volume_pairs_force(0);
        CHECK(!rd__volume_pairs_on());
        rd__volume_pairs_force(2); /* the bench's earlier form */
        CHECK(rd__volume_pairs_mode() == RD_VP_ALL);
        rd__volume_pairs_force(-1);
        CHECK(rd__volume_pairs_on() && rd__volume_pairs_mode() == RD_VP_EXACT);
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
        testHand();
        testRandom();
        testExactHand();
        testExactRandom();
        testTime();
    } else {
#ifdef RD_VP_TEST_DEVICE
        const int rc = testDevice(mode);
        if (rc == 0) {
            printf("rd_volume_pairs_test %s: ok\n", mode);
        }
        return rc;
#else
        printf("rd_volume_pairs_test: mode %s needs the device build\n", mode);
        return 2;
#endif
    }
    if (failures) {
        printf("rd_volume_pairs_test: %d failure(s)\n", failures);
        return 1;
    }
    printf("rd_volume_pairs_test cpu: ok\n");
    return 0;
}
