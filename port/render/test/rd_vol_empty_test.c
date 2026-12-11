/* rd_vol_empty_test.c: the shadow prisms that hold no scene point
 * (port/render/rd_vol_empty_plan.c, rd_vol_empty.c).
 *
 * cpu: the words (ICO_RD_VOL_EMPTY 0, 1, sabotage, unset), the strip's
 * signature and tags; then 240 random closed prisms (rd_vb_prism, a third
 * wholly in front of a stepped, tilted depth, a third across it, a third
 * behind it, random sizes and slants) over a 320x224 depth at 2.5 texels a
 * GS pixel, measured by rd_ve_measure.  A CPU rasterizer with the GPU's
 * rules (8 subpixel bits, texel centres, top-left ties, GEQUAL, INCR / DECR
 * mod 64) counts each prism at five placements of the corners (as drawn and
 * moved by up to half a texel each way: the device's snap and placement
 * inside RD_VE_GROW): every prism the measure marks adds 0 at every texel
 * at every placement, the strip drawn without the marked prisms
 * (rd_ve_drop) leaves the same count byte for byte as the whole strip, the
 * measure marks most of the prisms in front and behind and none across,
 * and the sabotage (every closed prism marked, the depth not read) changes
 * the count; then one prism whose caps disagree at the same texels (a scene
 * point between them) while no face is undecided anywhere: kept, and left
 * out once the scene point is gone.  About 0.2 s (gcc -O2).
 * frames: the start-up self-test on the device passed; sabotage
 * (ICO_RD_VOL_EMPTY=sabotage): failed.  77 (SKIP) without a device. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_try_rows.h"
#include "rd_vol_empty.h"
#include "rd_vol_empty_plan.h"
#include "rd_volume_bounds_plan.h" /* rd_vb_prism */

#ifdef RD_VE_TEST_DEVICE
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

static void testWords(void)
{
    CHECK(rd__vol_empty_env("0") == 0);
    CHECK(rd__vol_empty_env("1") == 1);
    CHECK(rd__vol_empty_env("sabotage") == 2);
    CHECK(rd__vol_empty_env("") == -1);
    CHECK(strstr(rd__tr_name(RD_TR_V124_VOL_EMPTY), "(exact)") != NULL);
    CHECK(rd__tr_exact(RD_TR_V124_VOL_EMPTY));
}

/* ------------------------------------------------------------- the strip */
#define GW 128u /* GS pixels */
#define GH 90u
#define TW 320u /* texels: 2.5 a GS pixel */
#define TH 225u
#define NP 240
#define SCALE (1.0f / 4294967296.0f)

static uint32_t s_rng = 0x2545F491u;

static uint32_t rnd(void)
{
    s_rng ^= s_rng << 13;
    s_rng ^= s_rng >> 17;
    s_rng ^= s_rng << 5;
    return s_rng;
}

static double unit(void)
{
    return (double)(rnd() & 0xFFFFFFu) / 16777216.0;
}

static float s_depth[TW * TH];
static RdVeDepth s_d;

/* the depth: a tilted plane, a raised block and a sunken one (steps a
 * prism across them must see) */
static void makeDepth(void)
{
    for (uint32_t y = 0; y < TH; y++) {
        for (uint32_t x = 0; x < TW; x++) {
            double z = 0.45 + 0.10 * x / TW + 0.05 * y / TH;
            if (x > TW / 5 && x < TW / 2 && y > TH / 4 && y < TH / 2) {
                z = 0.60;
            }
            if (x > TW * 3 / 5 && x < TW * 4 / 5 && y > TH / 2 && y < TH * 4 / 5) {
                z = 0.35;
            }
            s_depth[y * TW + x] = (float)z;
        }
    }
    s_d = (RdVeDepth){s_depth, TW,  TH,    TW,   GW * 0.5 * 2.5 + 0.5, GH * 0.5 * 2.5 + 0.5,
                      2.5,     2.5, SCALE, false};
}

static uint32_t gz(double depth)
{
    return (uint32_t)(depth * 4294967296.0);
}

static int32_t gsAt(uint32_t size, double px)
{
    return (int32_t)lround(((double)(2048 - size / 2) + px) * 16.0);
}

static IcoSpriteVertex s_v[NP * RD_VB_PRISM_TRIS * 3];
static uint32_t s_nInc, s_nDec;
static int s_kind[NP]; /* 0 in front, 1 across, 2 behind */

static void makeStrip(void)
{
    static IcoSpriteVertex inc[NP * RD_VB_PRISM_TRIS * 3], dec[NP * RD_VB_PRISM_TRIS * 3];
    uint32_t ni = 0, nd = 0;
    static const double kTop[3][2] = {{0.10, 0.10}, {0.55, 0.18}, {0.15, 0.50}};
    static const double kMove[3][2] = {{0.30, 0.40}, {0.33, 0.36}, {0.28, 0.42}};
    for (int p = 0; p < NP; p++) {
        const double size = 8.0 + 28.0 * unit(); /* GS pixels */
        const double cx = unit() * (GW - size), cy = unit() * (GH - size);
        const double slant = 0.6 + 0.8 * unit();
        int32_t x[6], y[6];
        uint32_t z[6];
        const int kind = p % 3;
        s_kind[p] = kind;
        for (int i = 0; i < 3; i++) {
            x[i] = gsAt(GW, cx + kTop[i][0] * size);
            y[i] = gsAt(GH, cy + kTop[i][1] * size);
            x[3 + i] = gsAt(GW, cx + (kTop[i][0] + kMove[i][0] * slant) * size);
            y[3 + i] = gsAt(GH, cy + (kTop[i][1] + kMove[i][1]) * size);
            const double j = 0.01 * unit();
            z[i] = gz(kind == 2 ? 0.20 + j : 0.80 + j);
            z[3 + i] = gz(kind == 0 ? 0.70 + j : 0.25 + j);
        }
        uint8_t corner[8][3];
        bool incOf[8];
        rd_vb_prism(x, y, (p & 1) ? 1 : -1, corner, incOf);
        for (int k = 0; k < RD_VB_PRISM_TRIS; k++) {
            IcoSpriteVertex *o = incOf[k] ? &inc[ni++ * 3u] : &dec[nd++ * 3u];
            for (int j = 0; j < 3; j++) {
                const int c = corner[k][j];
                memset(&o[j], 0, sizeof(o[j]));
                o[j].x = (uint16_t)x[c];
                o[j].y = (uint16_t)y[c];
                o[j].z = z[c];
                const uint32_t tag = (uint32_t)(p * RD_VB_PRISM_TRIS + k + 1);
                o[j].rgba[0] = (uint8_t)tag;
                o[j].rgba[1] = (uint8_t)(tag >> 8);
                o[j].rgba[2] = (uint8_t)(tag >> 16);
            }
        }
    }
    memcpy(s_v, inc, (size_t)ni * 3u * sizeof(IcoSpriteVertex));
    memcpy(&s_v[ni * 3u], dec, (size_t)nd * 3u * sizeof(IcoSpriteVertex));
    s_nInc = ni;
    s_nDec = nd;
}

/* ------------------------------------------------- the GPU's raster rules */
/* triangle q (sign s) into cnt: the samples at texel centres it covers with
 * 8 subpixel bits and the top-left rule, GEQUAL against s_depth; the corners
 * moved by (ox, oy) texels */
static void raster(const IcoSpriteVertex *q, int s, double ox, double oy, uint8_t *cnt)
{
    int64_t X[3], Y[3];
    double Z[3];
    for (int k = 0; k < 3; k++) {
        X[k] = llround((s_d.cx + (q[k].x / 16.0 - 2048.0) * s_d.kx + ox) * 256.0);
        Y[k] = llround((s_d.cy + (q[k].y / 16.0 - 2048.0) * s_d.ky + oy) * 256.0);
        Z[k] = (double)((float)q[k].z * SCALE);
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
    int64_t ex[3][2], A[3], B[3], C[3];
    for (int k = 0; k < 3; k++) {
        ex[k][0] = X[o[k]];
        ex[k][1] = Y[o[k]];
    }
    int tl[3];
    for (int e = 0; e < 3; e++) {
        const int64_t sx = ex[e][0], sy = ex[e][1], dx = ex[(e + 1) % 3][0],
                      dy = ex[(e + 1) % 3][1];
        A[e] = -(dy - sy);
        B[e] = dx - sx;
        C[e] = -(A[e] * sx + B[e] * sy);
        tl[e] = (A[e] > 0) || (A[e] == 0 && B[e] > 0);
    }
    const int64_t gx = (ex[0][0] + ex[1][0] + ex[2][0]) / 3,
                  gy = (ex[0][1] + ex[1][1] + ex[2][1]) / 3;
    const int sg = (A[0] * gx + B[0] * gy + C[0]) >= 0 ? 1 : -1;
    int64_t mnx = ex[0][0], mxx = ex[0][0], mny = ex[0][1], mxy = ex[0][1];
    for (int k = 1; k < 3; k++) {
        mnx = ex[k][0] < mnx ? ex[k][0] : mnx;
        mxx = ex[k][0] > mxx ? ex[k][0] : mxx;
        mny = ex[k][1] < mny ? ex[k][1] : mny;
        mxy = ex[k][1] > mxy ? ex[k][1] : mxy;
    }
    int64_t x0 = mnx / 256 - 1, x1 = mxx / 256 + 1, y0 = mny / 256 - 1, y1 = mxy / 256 + 1;
    x0 = x0 < 0 ? 0 : x0;
    y0 = y0 < 0 ? 0 : y0;
    x1 = x1 > (int64_t)TW - 1 ? (int64_t)TW - 1 : x1;
    y1 = y1 > (int64_t)TH - 1 ? (int64_t)TH - 1 : y1;
    const double za = Z[o[0]], zb = Z[o[1]], zc = Z[o[2]];
    for (int64_t y = y0; y <= y1; y++) {
        for (int64_t x = x0; x <= x1; x++) {
            const int64_t px = x * 256 + 128, py = y * 256 + 128;
            int64_t e[3];
            int in = 1;
            for (int k = 0; k < 3 && in; k++) {
                e[k] = sg * (A[k] * px + B[k] * py + C[k]);
                in = e[k] > 0 || (e[k] == 0 && (sg > 0 ? tl[k] : !tl[k]));
            }
            if (!in) {
                continue;
            }
            const double la = (double)e[1] / area, lb = (double)e[2] / area,
                         lc = (double)e[0] / area;
            const float fz = (float)(la * za + lb * zb + lc * zc);
            if (fz >= s_depth[y * TW + x]) {
                cnt[y * TW + x] = (uint8_t)((cnt[y * TW + x] + s) & 63);
            }
        }
    }
}

static void countOf(const IcoSpriteVertex *v, uint32_t nInc, uint32_t nDec, double ox, double oy,
                    uint8_t *cnt)
{
    memset(cnt, 0, TW * TH);
    for (uint32_t t = 0; t < nInc + nDec; t++) {
        raster(&v[t * 3u], t < nInc ? 1 : -1, ox, oy, cnt);
    }
}

static uint32_t tagOf(const IcoSpriteVertex *v)
{
    return (uint32_t)v->rgba[0] | (uint32_t)v->rgba[1] << 8 | (uint32_t)v->rgba[2] << 16;
}

/* prism p alone drawn: true when it adds 0 everywhere (placement ox, oy) */
static bool prismZero(int p, double ox, double oy, uint8_t *cnt)
{
    memset(cnt, 0, TW * TH);
    for (uint32_t t = 0; t < s_nInc + s_nDec; t++) {
        if ((tagOf(&s_v[t * 3u]) - 1u) / RD_VB_PRISM_TRIS == (uint32_t)p) {
            raster(&s_v[t * 3u], t < s_nInc ? 1 : -1, ox, oy, cnt);
        }
    }
    for (uint32_t i = 0; i < TW * TH; i++) {
        if (cnt[i]) {
            return false;
        }
    }
    return true;
}

static void testMeasure(void)
{
    makeDepth();
    makeStrip();
    const uint64_t sig = rd_ve_sig(s_v, s_nInc, s_nDec);
    s_v[5].z ^= 1u;
    CHECK(rd_ve_sig(s_v, s_nInc, s_nDec) != sig);
    s_v[5].z ^= 1u;
    CHECK(rd_ve_sig(s_v, s_nInc, s_nDec) == sig);
    CHECK(rd_ve_prisms(s_v, s_nInc, s_nDec) == NP);
    const uint8_t keep = s_v[0].rgba[0];
    s_v[0].rgba[0] = s_v[3].rgba[0]; /* a tag twice, another missing */
    CHECK(rd_ve_prisms(s_v, s_nInc, s_nDec) == (s_v[0].rgba[0] == keep ? NP : 0u));
    s_v[0].rgba[0] = keep;

    RdVeScratch sc;
    memset(&sc, 0, sizeof(sc));
    CHECK(rd_ve_scratch_fit(&sc, TW * TH));
    static uint8_t mask[RD_VE_MASK_BYTES], sab[RD_VE_MASK_BYTES];
    RdVeCounts c, cs;
    const int32_t lim[4] = {0, 0, 65535, 65535};
    CHECK(rd_ve_measure(s_v, s_nInc, s_nDec, &s_d, lim, &sc, mask, sizeof(mask), false, &c));
    CHECK(rd_ve_measure(s_v, s_nInc, s_nDec, &s_d, lim, &sc, sab, sizeof(sab), true, &cs));
    CHECK(c.prisms == NP && cs.closed == c.closed && cs.empty == c.closed);
    static uint8_t cnt[TW * TH], whole[TW * TH], cut[TW * TH];
    static const double off[5][2] = {{0, 0}, {0.5, 0}, {-0.5, 0}, {0, 0.5}, {-0.4, -0.4}};
    int marked[3] = {0, 0, 0}, kinds[3] = {0, 0, 0}, unsound = 0;
    for (int p = 0; p < NP; p++) {
        kinds[s_kind[p]]++;
        if (!(mask[p >> 3] >> (p & 7) & 1)) {
            continue;
        }
        marked[s_kind[p]]++;
        for (int k = 0; k < 5; k++) {
            unsound += !prismZero(p, off[k][0], off[k][1], cnt);
        }
    }
    CHECK(unsound == 0);
    /* the prisms across the depth hold a scene point; in front and behind
     * most are found (all are closed by construction: a few lose to the
     * margins at the depth's steps) */
    CHECK(marked[1] == 0);
    CHECK(marked[0] * 4 >= kinds[0] * 3 && marked[2] * 4 >= kinds[2] * 3);
    CHECK(c.closed == NP);
    /* the strip without the marked prisms: the same count */
    static IcoSpriteVertex v2[NP * RD_VB_PRISM_TRIS * 3];
    for (int k = 0; k < 5; k++) {
        memcpy(v2, s_v, sizeof(s_v));
        uint32_t n2[2] = {s_nInc * 3u, s_nDec * 3u};
        const uint32_t left = rd_ve_drop(v2, n2, mask, sizeof(mask));
        CHECK(left == (n2[0] + n2[1]) / 3u &&
              left == s_nInc + s_nDec - (uint32_t)(marked[0] + marked[2]) * RD_VB_PRISM_TRIS);
        CHECK(rd_ve_prisms(v2, n2[0] / 3u, n2[1] / 3u) == left / RD_VB_PRISM_TRIS);
        countOf(s_v, s_nInc, s_nDec, off[k][0], off[k][1], whole);
        countOf(v2, n2[0] / 3u, n2[1] / 3u, off[k][0], off[k][1], cut);
        CHECK(memcmp(whole, cut, sizeof(whole)) == 0);
        if (k == 0) {
            memcpy(v2, s_v, sizeof(s_v));
            n2[0] = s_nInc * 3u;
            n2[1] = s_nDec * 3u;
            rd_ve_drop(v2, n2, sab, sizeof(sab));
            countOf(v2, n2[0] / 3u, n2[1] / 3u, 0, 0, cut);
            CHECK(memcmp(whole, cut, sizeof(whole)) != 0); /* the sabotage shows */
        }
    }
    printf("rd_vol_empty: %d prisms (%d in front, %d across, %d behind), %u closed; marked %d in "
           "front, %d across, %d behind, every one 0 at five placements; %llu texels visited\n",
           NP, kinds[0], kinds[1], kinds[2], c.closed, marked[0], marked[1], marked[2],
           (unsigned long long)c.texels);
    rd_ve_scratch_free(&sc);
}

/* one prism whose caps overlap on screen with a scene point between them
 * there, and every texel its side faces may cover far in front of it: no face
 * is ever undecided, only the caps disagree at the same texels (the per-texel
 * agreement rule alone keeps it) */
static void testAgree(void)
{
    for (uint32_t i = 0; i < TW * TH; i++) {
        s_depth[i] = 0.95f; /* in front of the whole prism: every face fails */
    }
    const double size = 40.0, cx = 40.0, cy = 20.0;
    const double top[3][2] = {{0.0, 0.0}, {1.0, 0.25}, {0.3, 1.0}};
    const double mv[2] = {0.20, 0.10}; /* every side quad several texels wide */
    int32_t x[6], y[6];
    uint32_t z[6];
    for (int i = 0; i < 3; i++) {
        x[i] = gsAt(GW, cx + top[i][0] * size);
        y[i] = gsAt(GH, cy + top[i][1] * size);
        x[3 + i] = gsAt(GW, cx + (top[i][0] + mv[0]) * size);
        y[3 + i] = gsAt(GH, cy + (top[i][1] + mv[1]) * size);
        z[i] = gz(0.70);
        z[3 + i] = gz(0.30);
    }
    /* the scene point between the caps: a square well inside their overlap */
    const double sx0 = s_d.cx + (cx + 0.40 * size + (double)(2048 - GW / 2) - 2048.0) * s_d.kx;
    const double sy0 = s_d.cy + (cy + 0.40 * size + (double)(2048 - GH / 2) - 2048.0) * s_d.ky;
    for (int yy = 0; yy < 6; yy++) {
        for (int xx = 0; xx < 6; xx++) {
            s_depth[((uint32_t)sy0 + (uint32_t)yy) * TW + (uint32_t)sx0 + (uint32_t)xx] = 0.5f;
        }
    }
    uint8_t corner[8][3];
    bool incOf[8];
    rd_vb_prism(x, y, 1, corner, incOf);
    uint32_t ni = 0, nd = 0;
    static IcoSpriteVertex inc[24], dec[24];
    for (int k = 0; k < RD_VB_PRISM_TRIS; k++) {
        IcoSpriteVertex *o = incOf[k] ? &inc[ni++ * 3u] : &dec[nd++ * 3u];
        for (int j = 0; j < 3; j++) {
            memset(&o[j], 0, sizeof(o[j]));
            o[j].x = (uint16_t)x[corner[k][j]];
            o[j].y = (uint16_t)y[corner[k][j]];
            o[j].z = z[corner[k][j]];
            o[j].rgba[0] = (uint8_t)(k + 1);
        }
    }
    memcpy(s_v, inc, (size_t)ni * 3u * sizeof(IcoSpriteVertex));
    memcpy(&s_v[ni * 3u], dec, (size_t)nd * 3u * sizeof(IcoSpriteVertex));
    s_nInc = ni;
    s_nDec = nd;
    RdVeScratch sc;
    memset(&sc, 0, sizeof(sc));
    CHECK(rd_ve_scratch_fit(&sc, TW * TH));
    uint8_t mask[RD_VE_MASK_BYTES];
    RdVeCounts c;
    const int32_t lim[4] = {0, 0, 65535, 65535};
    static uint8_t cnt[TW * TH];
    CHECK(rd_ve_measure(s_v, ni, nd, &s_d, lim, &sc, mask, sizeof(mask), false, &c));
    CHECK(c.closed == 1 && c.empty == 0 && !(mask[0] & 1));
    CHECK(!prismZero(0, 0, 0, cnt)); /* it does hold the scene point */
    /* the same prism with the scene point gone is found empty */
    for (uint32_t i = 0; i < TW * TH; i++) {
        s_depth[i] = 0.95f;
    }
    CHECK(rd_ve_measure(s_v, ni, nd, &s_d, lim, &sc, mask, sizeof(mask), false, &c));
    CHECK(c.empty == 1 && (mask[0] & 1));
    CHECK(prismZero(0, 0, 0, cnt));
    printf("rd_vol_empty: the caps' disagreement at one texel keeps the prism; without the scene "
           "point it is left out\n");
    rd_ve_scratch_free(&sc);
}

#ifdef RD_VE_TEST_DEVICE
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
        printf("rd_vol_empty_test: SKIP: no usable device\n");
        return 77;
    }
    const bool passed = rd__vol_empty_selftest();
    const char *words = NULL;
    const int state = rd__vol_empty_test_state(&words);
    printf("  the start-up self-test: %s\n", words);
    if (sabotage) {
        CHECK(!passed && state == 2 && strncmp(words, "failed", 6) == 0);
    } else {
        CHECK(passed && state == 1 && strncmp(words, "passed", 6) == 0);
        CHECK(rd__vol_empty_asked());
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
        testMeasure();
        testAgree();
    } else {
#ifdef RD_VE_TEST_DEVICE
        const int rc = testDevice(mode);
        if (rc == 0) {
            printf("rd_vol_empty_test %s: ok\n", mode);
        }
        return rc;
#else
        printf("rd_vol_empty_test: mode %s needs the device build\n", mode);
        return 2;
#endif
    }
    if (failures) {
        printf("rd_vol_empty_test: %d failure(s)\n", failures);
        return 1;
    }
    printf("rd_vol_empty_test cpu: ok\n");
    return 0;
}
