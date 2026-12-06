/* rd_volume_bounds_test.c: the shadow volumes' closed groups under the
 * depth bounds test (port/render/rd_volume_bounds_plan.c,
 * rd_volume_bounds.c).
 *
 * cpu (no device):
 *   rd_vb_tri_wide and rd_vb_closed on hand-made prisms: a prism of the
 *     game's strip and signs closed (both global signs), one sign flipped,
 *     a corner moved (a crack), a degenerate side and a thin one open;
 *   rd_vb_plan over random strips: every triangle written once with its
 *     three vertices as they were, each group's increments then decrements,
 *     the closed groups' Z ranges their prisms', untagged strips one open
 *     group;
 *   the stencil both ways on a CPU rasterizer with the GPU's rules (the
 *     corners snapped to 1/256 pixel at a scale of 0.5 to 3.75 texels a GS
 *     pixel, coverage at pixel centres with one owner a shared edge, depth
 *     planes, GEQUAL, INCR / DECR mod 64, the depth bounds test on the stored
 *     depth): 400 random scenes of 1 to 40 prisms (some degenerate, thin,
 *     clamped at a screen edge or with a flipped sign) over a random depth
 *     field, the strip drawn as recorded and drawn by the plan with each
 *     closed group's widened bounds: the same stencil at every pixel, and
 *     the bounds left fragments out;
 *   sabotage (the same scenes, each closed group's upper bound cut to the
 *     middle of its range): the stencils differ in some scene (the check
 *     can fail).
 * frames: the renderer on the device, its start-up self-test (passed where
 *   the device offers depthBounds; 77 where it does not).
 * sabotage: ICO_RD_VOLUME_BOUNDS=sabotage, the self-test refused (77 where
 *   depthBounds is not offered). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_volume_bounds_plan.h"

#ifdef RD_VB_TEST_DEVICE
#include "rd_internal.h"
#include "rd_volume_bounds.h"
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

static uint32_t s_rng = 12345u;

static uint32_t rnd(void)
{
    s_rng = s_rng * 1664525u + 1013904223u;
    return s_rng >> 8;
}

static int32_t rndIn(int32_t lo, int32_t hi)
{
    return lo + (int32_t)(rnd() % (uint32_t)(hi - lo + 1));
}

/* ------------------------------------------------------------ a strip */
#define MAXTRI 4096

typedef struct Strip {
    IcoSpriteVertex v[MAXTRI * 3]; /* the recorder's order: increments, then decrements */
    uint32_t nInc, nDec;
} Strip;

typedef struct Tri {
    IcoSpriteVertex v[3];
    bool inc;
} Tri;

static void setTag(IcoSpriteVertex *v, uint32_t tag)
{
    v->rgba[0] = (uint8_t)tag;
    v->rgba[1] = (uint8_t)(tag >> 8);
    v->rgba[2] = (uint8_t)(tag >> 16);
    v->rgba[3] = (uint8_t)(tag >> 24);
}

/* the prisms' triangles (tri[8 p + k]) into a strip as rd_shadow_tris
 * records them: tags 1.. in call order, increments first */
static void pack(const Tri *tri, uint32_t n, Strip *s, bool tags)
{
    s->nInc = s->nDec = 0;
    for (uint32_t t = 0; t < n; t++) {
        s->nInc += tri[t].inc;
    }
    uint32_t a = 0, b = s->nInc;
    for (uint32_t t = 0; t < n; t++) {
        uint32_t *at = tri[t].inc ? &a : &b;
        for (int j = 0; j < 3; j++) {
            s->v[*at * 3 + (uint32_t)j] = tri[t].v[j];
            setTag(&s->v[*at * 3 + (uint32_t)j], tags ? t + 1u : 0u);
        }
        (*at)++;
    }
    s->nDec = n - s->nInc;
}

static void prismTris(const int32_t x[6], const int32_t y[6], const uint32_t z[6], int s0, Tri *out)
{
    uint8_t c[8][3];
    bool inc[8];
    rd_vb_prism(x, y, s0, c, inc);
    for (int k = 0; k < 8; k++) {
        memset(&out[k], 0, sizeof(out[k]));
        for (int j = 0; j < 3; j++) {
            out[k].v[j].x = (uint16_t)x[c[k][j]];
            out[k].v[j].y = (uint16_t)y[c[k][j]];
            out[k].v[j].z = z[c[k][j]];
        }
        out[k].inc = inc[k];
    }
}

/* a prism over the screen (12.4 units, x in [x0, x0 + w)): a top cap and its
 * extrusion; kind 0 plain, 1 a degenerate side, 2 a thin cap, 3 clamped at
 * the top edge, 4 one sign flipped */
static void randomPrism(int kind, int32_t W, int32_t H, uint32_t zLo, uint32_t zHi, Tri *out)
{
    int32_t x[6], y[6];
    uint32_t z[6];
    const int32_t cx = rndIn(0, W), cy = rndIn(0, H);
    for (int i = 0; i < 3; i++) {
        x[i] = cx + rndIn(-400, 400);
        y[i] = cy + rndIn(-400, 400);
    }
    const int32_t dx = rndIn(-900, 900), dy = rndIn(-300, 1200);
    for (int i = 0; i < 3; i++) {
        x[3 + i] = x[i] + dx + rndIn(-60, 60);
        y[3 + i] = y[i] + dy + rndIn(-60, 60);
    }
    if (kind == 1) {
        x[4] = x[3] + (x[1] - x[0]);
        y[4] = y[3] + (y[1] - y[0]);
        x[3] = x[0] + 2 * (x[1] - x[0]); /* corners 0, 1, 3 on one line */
        y[3] = y[0] + 2 * (y[1] - y[0]);
    } else if (kind == 2) {
        x[2] = x[0] + (x[1] - x[0]) / 2 + 1; /* the top cap a sliver */
        y[2] = y[0] + (y[1] - y[0]) / 2;
    } else if (kind == 3) {
        for (int i = 0; i < 6; i++) {
            y[i] = y[i] < 200 ? 200 : y[i]; /* clamped as a guard band would */
        }
    }
    const uint32_t zt = zLo + rnd() % (zHi - zLo), zb = zLo + rnd() % (zHi - zLo);
    for (int i = 0; i < 3; i++) {
        z[i] = zt + rnd() % 4096u;
        z[3 + i] = zb + rnd() % 4096u;
    }
    for (int i = 0; i < 6; i++) {
        x[i] = x[i] < 0 ? 0 : (x[i] > 0xFFFF ? 0xFFFF : x[i]);
        y[i] = y[i] < 0 ? 0 : (y[i] > 0xFFFF ? 0xFFFF : y[i]);
    }
    prismTris(x, y, z, (rnd() & 1) ? 1 : -1, out);
    if (kind == 4) {
        out[rnd() % 8].inc ^= 1;
    }
}

/* ------------------------------------------------- the CPU rasterizer */
#define RW 96
#define RH 64

typedef struct Raster {
    double scale;
    float depth[RW * RH]; /* the stored depth */
    uint8_t st[RW * RH];
    uint64_t rejected; /* fragments the bounds left out */
} Raster;

/* a vertex's snapped position in 1/256 pixels */
static void snap(const Raster *r, const IcoSpriteVertex *v, int64_t *X, int64_t *Y)
{
    *X = llround((double)v->x / 16.0 * r->scale * 256.0);
    *Y = llround((double)v->y / 16.0 * r->scale * 256.0);
}

static float depthOf(uint32_t z)
{
    return (float)z * (float)(1.0 / 8589934592.0);
}

/* one triangle: INCR or DECR where GEQUAL passes, inside the bounds */
static void drawTri(Raster *r, const IcoSpriteVertex *v, bool inc, bool bounded, float lo, float hi)
{
    int64_t X[3], Y[3];
    for (int j = 0; j < 3; j++) {
        snap(r, &v[j], &X[j], &Y[j]);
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
    for (int py = 0; py < RH; py++) {
        for (int px = 0; px < RW; px++) {
            const int64_t sx = (int64_t)px * 256 + 128, sy = (int64_t)py * 256 + 128;
            int64_t e[3];
            bool in = true;
            for (int k = 0; k < 3 && in; k++) {
                const int a = o[k], b = o[(k + 1) % 3];
                const int64_t dx = X[b] - X[a], dy = Y[b] - Y[a];
                e[k] = dx * (sy - Y[a]) - dy * (sx - X[a]);
                /* one owner a shared edge: the two sides walk it opposite ways */
                const bool own = dy < 0 || (dy == 0 && dx > 0);
                in = e[k] > 0 || (e[k] == 0 && own);
            }
            if (!in) {
                continue;
            }
            /* barycentric depth: e[k] is the weight of the corner opposite edge k */
            const double w0 = (double)e[1] / (double)area, w1 = (double)e[2] / (double)area;
            const float frag = (float)(w0 * d[0] + w1 * d[1] + (1.0 - w0 - w1) * d[2]);
            const int i = py * RW + px;
            if (bounded && (r->depth[i] < lo || r->depth[i] > hi)) {
                r->rejected++;
                continue;
            }
            if (frag >= r->depth[i]) {
                r->st[i] = (uint8_t)((r->st[i] + (inc ? 1 : 63)) & 63);
            }
        }
    }
}

/* ------------------------------------------------------------ cases */
static void testClosed(void)
{
    int32_t x[6] = {1000, 1600, 1200, 1300, 1900, 1500}, y[6] = {800, 900, 1400, 1500, 1600, 2100};
    uint32_t z[6] = {100, 100, 100, 50, 50, 50};
    for (int s0 = -1; s0 <= 1; s0 += 2) {
        Tri t[8];
        prismTris(x, y, z, s0, t);
        Strip s;
        pack(t, 8, &s, true);
        uint32_t idx[8];
        bool inc[8];
        for (uint32_t k = 0; k < 8; k++) {
            idx[k] = k;
            inc[k] = k < s.nInc;
        }
        CHECK(s.nInc > 0 && s.nDec > 0);
        CHECK(rd_vb_closed(s.v, idx, inc, 8));
        inc[3] = !inc[3];
        CHECK(!rd_vb_closed(s.v, idx, inc, 8)); /* a sign flipped */
        inc[3] = !inc[3];
        Strip c = s;
        c.v[4].x++; /* a crack: one corner of one triangle moved */
        CHECK(!rd_vb_closed(c.v, idx, inc, 8));
        CHECK(!rd_vb_closed(s.v, idx, inc, 7)); /* a triangle missing */
    }
    CHECK(!rd_vb_tri_wide(0, 0, 100, 0, 200, 0));   /* degenerate */
    CHECK(!rd_vb_tri_wide(0, 0, 4000, 3, 8000, 0)); /* thin: a long sliver */
    CHECK(rd_vb_tri_wide(0, 0, 4000, 0, 0, 4000));  /* wide */
    CHECK(!rd_vb_tri_wide(0, 0, 3, 0, 0, 3));       /* tiny */
}

typedef struct Scene {
    Strip strip;
    Raster ra, rb;
} Scene;

static int runScene(Scene *sc, bool sabotage, uint64_t *rejected, uint32_t *closed,
                    uint32_t *prisms)
{
    const double scales[4] = {0.5, 1.0, 2.25, 3.75};
    const double scale = scales[rnd() % 4];
    /* the screen in 12.4 units at this scale */
    const int32_t W = (int32_t)(RW / scale * 16.0), H = (int32_t)(RH / scale * 16.0);
    const uint32_t np = 1 + rnd() % 40;
    static Tri tri[MAXTRI];
    const uint32_t zLo = 1u << 20, zHi = 1u << 26;
    for (uint32_t p = 0; p < np; p++) {
        const uint32_t k = rnd() % 10;
        randomPrism(k < 6 ? 0 : (int)(k - 5), W, H, zLo, zHi, &tri[p * 8]);
    }
    const bool tags = rnd() % 8 != 0;
    pack(tri, np * 8, &sc->strip, tags);
    /* the stored depth: a few planes and steps across the prisms' range */
    const double a = (double)(rnd() % 1000) / 1000.0, b = (double)(rnd() % 1000) / 1000.0;
    for (int py = 0; py < RH; py++) {
        for (int px = 0; px < RW; px++) {
            double t = a * px / RW + b * py / RH + ((px / 16 + py / 16) & 1 ? 0.3 : 0.0);
            t = t - floor(t);
            sc->ra.depth[py * RW + px] = depthOf(zLo + (uint32_t)(t * (double)(zHi - zLo)));
        }
    }
    memcpy(sc->rb.depth, sc->ra.depth, sizeof(sc->ra.depth));
    memset(sc->ra.st, 0, sizeof(sc->ra.st));
    memset(sc->rb.st, 0, sizeof(sc->rb.st));
    sc->ra.scale = sc->rb.scale = scale;
    sc->ra.rejected = sc->rb.rejected = 0;
    /* A: as recorded */
    const uint32_t n = sc->strip.nInc + sc->strip.nDec;
    for (uint32_t t = 0; t < n; t++) {
        drawTri(&sc->ra, &sc->strip.v[t * 3], t < sc->strip.nInc, false, 0.0f, 1.0f);
    }
    /* B: by the plan */
    static IcoSpriteVertex out[MAXTRI * 3];
    RdVbPlan plan;
    const uint32_t maxG = 1 + rnd() % RD_VB_GROUPS;
    if (!rd_vb_plan(sc->strip.v, sc->strip.nInc, sc->strip.nDec, maxG, NULL, &plan, out)) {
        CHECK(false);
        return 0;
    }
    *closed += plan.closed;
    *prisms += plan.prisms;
    uint32_t written = 0;
    for (uint32_t g = 0; g < plan.groups; g++) {
        const RdVbGroup *gr = &plan.group[g];
        float lo = 0.0f, hi = 1.0f;
        if (gr->bounded) {
            rd_vb_bounds(depthOf(gr->zMin), depthOf(gr->zMax), &lo, &hi);
            if (sabotage) {
                hi = depthOf(gr->zMin + (gr->zMax - gr->zMin) / 2u);
            }
        }
        for (uint32_t i = 0; i < gr->incCount; i += 3) {
            drawTri(&sc->rb, &out[gr->incFirst + i], true, gr->bounded, lo, hi);
        }
        for (uint32_t i = 0; i < gr->decCount; i += 3) {
            drawTri(&sc->rb, &out[gr->decFirst + i], false, gr->bounded, lo, hi);
        }
        written += gr->incCount + gr->decCount;
    }
    CHECK(written == n * 3);
    *rejected += sc->rb.rejected;
    return memcmp(sc->ra.st, sc->rb.st, sizeof(sc->ra.st)) != 0;
}

static int triCmp(const void *p, const void *q)
{
    return memcmp(p, q, 3 * sizeof(IcoSpriteVertex));
}

static void testPlan(void)
{
    static Tri tri[MAXTRI];
    static Strip s;
    static IcoSpriteVertex out[MAXTRI * 3], a[MAXTRI * 3];
    for (int it = 0; it < 200; it++) {
        const uint32_t np = 1 + rnd() % 60;
        for (uint32_t p = 0; p < np; p++) {
            randomPrism((int)(rnd() % 5), 6000, 4000, 1000u, 1u << 24, &tri[p * 8]);
        }
        const bool tags = it % 5 != 0;
        pack(tri, np * 8, &s, tags);
        RdVbPlan plan;
        const uint32_t maxG = 1 + rnd() % RD_VB_GROUPS;
        CHECK(rd_vb_plan(s.v, s.nInc, s.nDec, maxG, NULL, &plan, out));
        CHECK(plan.groups >= 1 && plan.groups <= RD_VB_GROUPS + 1);
        CHECK(plan.prisms == (tags ? np : 0));
        CHECK(plan.closed <= plan.prisms);
        uint32_t tris = 0, bounded = 0;
        for (uint32_t g = 0; g < plan.groups; g++) {
            const RdVbGroup *gr = &plan.group[g];
            CHECK(gr->incFirst + gr->incCount == gr->decFirst); /* increments, then decrements */
            CHECK(gr->incFirst == tris * 3);
            tris += (gr->incCount + gr->decCount) / 3;
            bounded += gr->bounded;
            if (gr->bounded) {
                CHECK(g < plan.groups - (plan.openTris ? 1u : 0u)); /* the open group last */
                /* every vertex of the group inside its Z range */
                for (uint32_t i = gr->incFirst; i < gr->decFirst + gr->decCount; i++) {
                    CHECK(out[i].z >= gr->zMin && out[i].z <= gr->zMax);
                }
            } else {
                CHECK(g == plan.groups - 1);
            }
        }
        CHECK(tris == s.nInc + s.nDec);
        CHECK(bounded == (plan.closed < maxG ? plan.closed : maxG));
        CHECK(plan.openTris + plan.closed * 8 == np * 8);
        /* the same triangles, each whole, each with its sign */
        memcpy(a, s.v, sizeof(IcoSpriteVertex) * 3 * (s.nInc + s.nDec));
        qsort(a, s.nInc, 3 * sizeof(IcoSpriteVertex), triCmp);
        qsort(&a[s.nInc * 3], s.nDec, 3 * sizeof(IcoSpriteVertex), triCmp);
        static IcoSpriteVertex bi[MAXTRI * 3], bd[MAXTRI * 3];
        uint32_t ni = 0, nd = 0;
        for (uint32_t g = 0; g < plan.groups; g++) {
            const RdVbGroup *gr = &plan.group[g];
            memcpy(&bi[ni], &out[gr->incFirst], gr->incCount * sizeof(IcoSpriteVertex));
            ni += gr->incCount;
            memcpy(&bd[nd], &out[gr->decFirst], gr->decCount * sizeof(IcoSpriteVertex));
            nd += gr->decCount;
        }
        CHECK(ni == s.nInc * 3 && nd == s.nDec * 3);
        qsort(bi, s.nInc, 3 * sizeof(IcoSpriteVertex), triCmp);
        qsort(bd, s.nDec, 3 * sizeof(IcoSpriteVertex), triCmp);
        CHECK(memcmp(a, bi, ni * sizeof(IcoSpriteVertex)) == 0);
        CHECK(memcmp(&a[s.nInc * 3], bd, nd * sizeof(IcoSpriteVertex)) == 0);
    }
    RdVbPlan plan;
    CHECK(!rd_vb_plan(s.v, 0, 0, 4, NULL, &plan, out));
    CHECK(!rd_vb_plan(s.v, s.nInc, s.nDec, 0, NULL, &plan, out));
    CHECK(!rd_vb_plan(s.v, s.nInc, s.nDec, RD_VB_GROUPS + 1, NULL, &plan, out));
    /* the corners' limit: a closed prism with a corner outside it is open */
    {
        int32_t x[6] = {1000, 1600, 1200, 1300, 1900, 1500},
                y[6] = {800, 900, 1400, 1500, 1600, 2100};
        uint32_t z[6] = {100, 100, 100, 50, 50, 50};
        Tri t[8];
        prismTris(x, y, z, 1, t);
        pack(t, 8, &s, true);
        CHECK(rd_vb_plan(s.v, s.nInc, s.nDec, 4, NULL, &plan, out) && plan.closed == 1);
        const int32_t in[4] = {1000, 800, 1900, 2100}, cut[4] = {1000, 800, 1899, 2100};
        CHECK(rd_vb_plan(s.v, s.nInc, s.nDec, 4, in, &plan, out) && plan.closed == 1);
        CHECK(rd_vb_plan(s.v, s.nInc, s.nDec, 4, cut, &plan, out) && plan.closed == 0 &&
              plan.groups == 1 && !plan.group[0].bounded);
    }
    float lo, hi;
    rd_vb_bounds(0.25f, 0.5f, &lo, &hi);
    CHECK(lo < 0.25f && hi > 0.5f && lo > 0.24f && hi < 0.51f);
    rd_vb_bounds(0.0f, 1.0f, &lo, &hi);
    CHECK(lo == 0.0f && hi == 1.0f);
}

static void testRaster(void)
{
    static Scene sc;
    uint64_t rejected = 0;
    uint32_t closed = 0, prisms = 0;
    int differ = 0;
    s_rng = 777u;
    for (int it = 0; it < 400; it++) {
        differ += runScene(&sc, false, &rejected, &closed, &prisms);
    }
    printf("rd_volume_bounds: 400 scenes, %u of %u prisms closed, %llu fragments left out by "
           "the bounds, %d scenes differ\n",
           closed, prisms, (unsigned long long)rejected, differ);
    CHECK(differ == 0);
    CHECK(rejected > 0);
    CHECK(closed > 0 && closed < prisms); /* both kinds met */
    /* sabotage: the same scenes with each closed group's top cut */
    s_rng = 777u;
    int sab = 0;
    uint64_t r2 = 0;
    uint32_t c2 = 0, p2 = 0;
    for (int it = 0; it < 400; it++) {
        sab += runScene(&sc, true, &r2, &c2, &p2);
    }
    printf("rd_volume_bounds: sabotage: %d of 400 scenes differ\n", sab);
    CHECK(sab > 0);
}

#ifdef RD_VB_TEST_DEVICE
/* the renderer on the device, its start-up self-test (frames: passed;
 * sabotage: refused) */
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
        printf("rd_volume_bounds_test: SKIP: no usable Vulkan device\n");
        return 77;
    }
    const RhiLimits *lim = rhi_limits();
    const char *fake = getenv("ICO_RD_VOLUME_BOUNDS_FAKE");
    if (!(lim && lim->depthBounds) && !(fake && fake[0] == '1')) {
        printf("rd_volume_bounds_test: SKIP: the device does not offer depthBounds\n");
        rd_shutdown();
        return 77;
    }
    printf("  depthBounds %s\n", lim && lim->depthBounds ? "offered" : "faked (no range set)");
    const bool passed = rd__volume_bounds_selftest();
    const char *words = NULL;
    const int state = rd__volume_bounds_test_state(&words);
    printf("  the start-up self-test: %s\n", words);
    if (sabotage) {
        CHECK(!passed && state == 2 && strncmp(words, "failed", 6) == 0);
        CHECK(!rd__volume_bounds_on());
    } else {
        CHECK(passed && state == 1);
        CHECK(rd__volume_bounds_on());
        rd__volume_bounds_force(0);
        CHECK(!rd__volume_bounds_on());
        rd__volume_bounds_force(-1);
        CHECK(rd__volume_bounds_on());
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
        testClosed();
        testPlan();
        testRaster();
    } else {
#ifdef RD_VB_TEST_DEVICE
        const int rc = testDevice(mode);
        if (rc == 0) {
            printf("rd_volume_bounds_test %s: ok\n", mode);
        }
        return rc;
#else
        printf("rd_volume_bounds_test: mode %s needs the device build\n", mode);
        return 2;
#endif
    }
    if (failures) {
        printf("rd_volume_bounds_test: %d failure(s)\n", failures);
        return 1;
    }
    printf("rd_volume_bounds_test %s: ok\n", mode);
    return 0;
}
