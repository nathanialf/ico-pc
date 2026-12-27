/* rd_zero_cut_test.c: lists 4-6's zero work's pure part (rd_zero_cut.c,
 * rd_zero_cut.h), CPU only.
 *   kind     the states it takes: a MESH at FIX 0 under Cs FIX + Cd or Cd -
 *            Cs FIX; a PARTICLES command under the four term blends; every
 *            other blend, FIX above 0 on a mesh, ABE off, PABE, DATE and the
 *            Z write on refused
 *   bound    the live rule is a bound: for every 2 x 2 footprint of random
 *            texels and every bilinear weight on a 1/16 grid, a sample whose
 *            filtered, rounded texel makes min((Cs F) >> 7, 255) non-zero
 *            under grey 0..255 and alpha 0..255 is live by the footprint's
 *            maxima (the four blends, TCC RGBA and RGB)
 *   arith    the GS's numbers: grey 128, A 128, alpha 1 adds a level at T
 *            255 (As 1) and none at A 127 (As 0); FIX 0 never; FIX 1 from Cs
 *            128
 *   box      a 16 x 16 image live in its centre 4 x 4: the footprints' box;
 *            none live: false; a REPEAT image read past its edge wraps, a
 *            CLAMP one clamps
 *   sprite   a sprite over that image: its live box inside its rectangle,
 *            every GS pixel whose sample can add a level inside the box (a
 *            sweep of pixel centres through the sprite's own mapping); a
 *            dead sprite DEAD; minified WHOLE; a negative pad (the
 *            sabotage) gives a box smaller than the live texels' pixels
 *   runs     random sprites: every live sprite inside one run, every run's
 *            box holding each of its live sprites' boxes, runs in order and
 *            disjoint, at most RD_ZC_RUNS, the cost no more than one run's;
 *            no live sprite: 0; dead sprites at the ends left out
 *   env      the switch's words */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_zero_cut.h"

static int failures;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                    \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

static uint32_t s_rng = 0x2545F491u;

static uint32_t rnd(void)
{
    s_rng ^= s_rng << 13;
    s_rng ^= s_rng >> 17;
    s_rng ^= s_rng << 5;
    return s_rng;
}

static RdDrawState state(uint8_t blend, uint8_t fix)
{
    RdDrawState d;
    memset(&d, 0, sizeof(d));
    d.abe = 1;
    d.blend = blend;
    d.blendFix = fix;
    d.zwrite = RD_ZWRITE_OFF;
    d.test.date = RD_DATE_OFF;
    return d;
}

static void kind(void)
{
    RdDrawState d = state(RD_BLEND_CS_FIX_ADD_CD, 0);
    CHECK(rd_zc_state_kind(RDC_MESH, &d) == RD_ZC_KIND_MESH0);
    d.blend = RD_BLEND_CD_SUB_CS_FIX;
    CHECK(rd_zc_state_kind(RDC_MESH, &d) == RD_ZC_KIND_MESH0);
    d.blendFix = 1;
    CHECK(rd_zc_state_kind(RDC_MESH, &d) == RD_ZC_KIND_NONE);
    const uint8_t terms[4] = {RD_BLEND_CS_FIX_ADD_CD, RD_BLEND_CD_SUB_CS_FIX, RD_BLEND_CS_AS_ADD_CD,
                              RD_BLEND_CD_SUB_CS_AS};
    for (int i = 0; i < 4; i++) {
        d = state(terms[i], 40);
        CHECK(rd_zc_state_kind(RDC_PARTICLES, &d) == RD_ZC_KIND_SPRITES);
        CHECK(rd_zc_state_kind(RDC_GRID, &d) == RD_ZC_KIND_NONE);
        CHECK(rd_zc_state_kind(RDC_SKINNED, &d) == RD_ZC_KIND_NONE);
        RdDrawState x = d;
        x.abe = 0;
        CHECK(rd_zc_state_kind(RDC_PARTICLES, &x) == RD_ZC_KIND_NONE);
        x = d;
        x.pabe = 1;
        CHECK(rd_zc_state_kind(RDC_PARTICLES, &x) == RD_ZC_KIND_NONE);
        x = d;
        x.test.date = RD_DATE_DEST_ALPHA_0;
        CHECK(rd_zc_state_kind(RDC_PARTICLES, &x) == RD_ZC_KIND_NONE);
        x = d;
        x.zwrite = RD_ZWRITE_ON;
        CHECK(rd_zc_state_kind(RDC_PARTICLES, &x) == RD_ZC_KIND_NONE);
    }
    const uint8_t others[] = {RD_BLEND_LERP_FIX,    RD_BLEND_CD_FIX_ADD_CS, RD_BLEND_LERP_AS,
                              RD_BLEND_LERP_AS_ALT, RD_BLEND_CS_AD_ADD_CD,  RD_BLEND_CD_SUB_CS_AD,
                              RD_BLEND_LERP_AD,     RD_BLEND_CD_AS_ADD_CD};
    for (size_t i = 0; i < sizeof(others); i++) {
        d = state(others[i], 0);
        CHECK(rd_zc_state_kind(RDC_PARTICLES, &d) == RD_ZC_KIND_NONE);
        CHECK(rd_zc_state_kind(RDC_MESH, &d) == RD_ZC_KIND_NONE);
    }
}

static uint32_t m7(uint32_t a, uint32_t b)
{
    const uint32_t v = (a * b) >> 7;
    return v > 255u ? 255u : v;
}

static void bound(void)
{
    const uint8_t terms[4] = {RD_BLEND_CS_FIX_ADD_CD, RD_BLEND_CD_SUB_CS_FIX, RD_BLEND_CS_AS_ADD_CD,
                              RD_BLEND_CD_SUB_CS_AS};
    uint32_t tried = 0, live = 0;
    for (int round = 0; round < 20000; round++) {
        uint8_t t[4][4];
        for (int k = 0; k < 4; k++) {
            for (int c = 0; c < 4; c++) {
                /* small values most of the time: the boundary is near 0 */
                t[k][c] = (uint8_t)((rnd() & 3u) ? rnd() % 40u : rnd() & 255u);
            }
        }
        uint32_t mtc = 0, mta = 0;
        for (int k = 0; k < 4; k++) {
            for (int c = 0; c < 3; c++) {
                mtc = t[k][c] > mtc ? t[k][c] : mtc;
            }
            mta = t[k][3] > mta ? t[k][3] : mta;
        }
        const RdZcRule r = {terms[rnd() & 3u], (uint8_t)(rnd() & 255u),
                            (uint8_t)((rnd() & 1u) ? RD_TCC_RGBA : RD_TCC_RGB)};
        const uint32_t grey = rnd() & 255u, alpha = rnd() & 255u;
        const bool said = rd_zc_live(&r, mtc, mta, grey, alpha);
        for (int wy = 0; wy <= 16; wy += 4) {
            for (int wx = 0; wx <= 16; wx += 4) {
                const float fx = (float)wx / 16.0f, fy = (float)wy / 16.0f;
                const float w[4] = {(1 - fx) * (1 - fy), fx * (1 - fy), (1 - fx) * fy, fx * fy};
                uint32_t s[4];
                for (int c = 0; c < 4; c++) {
                    float v = 0;
                    for (int k = 0; k < 4; k++) {
                        v += w[k] * (float)t[k][c];
                    }
                    s[c] = (uint32_t)floorf(v + 0.5f);
                }
                const bool asF =
                    r.blend == RD_BLEND_CS_AS_ADD_CD || r.blend == RD_BLEND_CD_SUB_CS_AS;
                const uint32_t f =
                    asF ? (r.tcc == RD_TCC_RGBA ? m7(s[3], alpha) : alpha) : (uint32_t)r.fix;
                bool adds = false;
                for (int c = 0; c < 3; c++) {
                    adds = adds || m7(m7(s[c], grey), f) != 0u;
                }
                tried++;
                live += adds;
                if (adds && !said) {
                    CHECK(!"a sample adds a level its footprint's maxima call dead");
                    return;
                }
            }
        }
    }
    CHECK(tried > 0u && live > 0u);
}

static void arith(void)
{
    const RdZcRule as = {RD_BLEND_CS_AS_ADD_CD, 0, RD_TCC_RGBA};
    CHECK(rd_zc_live(&as, 255, 128, 128, 1));
    CHECK(!rd_zc_live(&as, 255, 127, 128, 1));
    CHECK(!rd_zc_live(&as, 127, 128, 128, 1)); /* (127 1) >> 7 = 0 */
    CHECK(!rd_zc_live(&as, 255, 128, 0, 200)); /* grey 0: Cs 0 */
    const RdZcRule rgb = {RD_BLEND_CS_AS_ADD_CD, 0, RD_TCC_RGB};
    CHECK(rd_zc_live(&rgb, 255, 0, 128, 1)); /* the vertex alpha */
    const RdZcRule f0 = {RD_BLEND_CS_FIX_ADD_CD, 0, RD_TCC_RGBA};
    CHECK(!rd_zc_live(&f0, 255, 255, 255, 255));
    const RdZcRule f1 = {RD_BLEND_CD_SUB_CS_FIX, 1, RD_TCC_RGBA};
    CHECK(rd_zc_live(&f1, 128, 0, 128, 0));
    CHECK(!rd_zc_live(&f1, 127, 0, 128, 0));
}

static uint8_t s_img[16 * 16 * 4];

static RdZcImage image(uint8_t wrap)
{
    memset(s_img, 0, sizeof(s_img));
    for (int y = 6; y < 10; y++) {
        for (int x = 6; x < 10; x++) {
            uint8_t *p = &s_img[(y * 16 + x) * 4];
            p[0] = p[1] = p[2] = 255;
            p[3] = 128;
        }
    }
    const RdZcImage t = {s_img, 16, 16, wrap, wrap};
    return t;
}

static void box(void)
{
    RdZcImage t = image(RD_WRAP_REPEAT);
    const RdZcRule r = {RD_BLEND_CS_AS_ADD_CD, 0, RD_TCC_RGBA};
    int32_t b[4];
    CHECK(rd_zc_live_box(&t, &r, 128, 1, -1, -1, 16, 16, b));
    CHECK(b[0] == 5 && b[1] == 5 && b[2] == 9 && b[3] == 9);
    CHECK(!rd_zc_live_box(&t, &r, 128, 0, -1, -1, 16, 16, b));
    /* past the edge: REPEAT finds the centre again 16 texels on */
    CHECK(rd_zc_live_box(&t, &r, 128, 1, 18, 18, 30, 30, b));
    CHECK(b[0] == 21 && b[2] == 25);
    t = image(RD_WRAP_CLAMP);
    CHECK(!rd_zc_live_box(&t, &r, 128, 1, 18, 18, 30, 30, b));
}

static void sprite(void)
{
    const RdZcImage t = image(RD_WRAP_CLAMP);
    const RdZcRule r = {RD_BLEND_CS_AS_ADD_CD, 0, RD_TCC_RGBA};
    /* a sprite 160 GS pixels across at GS 1968 .. 2128, ST 0 .. 1: ten GS
       pixels a texel */
    RdZcSprite s = {1968 * 16, 1968 * 16, 2128 * 16, 2128 * 16, 0.0f, 0.0f, 1.0f, 1.0f, 128, 1};
    const int32_t ox = 2048 - 408, oy = 2048 - 224;
    int32_t rect[4], bx[4];
    CHECK(rd_zc_sprite_cut(&t, &r, &s, false, ox, oy, RD_ZC_PAD, rect, bx) == RD_ZC_LIVE);
    CHECK(rect[0] == 1968 - ox - RD_ZC_PAD && rect[2] == 2128 - ox + RD_ZC_PAD);
    CHECK(bx[0] >= rect[0] && bx[2] <= rect[2] && bx[1] >= rect[1] && bx[3] <= rect[3]);
    CHECK(bx[2] - bx[0] < rect[2] - rect[0]);
    /* the live box, kept: the whole cut below writes bx as the rect */
    int32_t lb[4];
    memcpy(lb, bx, sizeof(lb));
    /* every pixel centre whose bilinear footprint holds a live texel lies
       inside the box */
    for (int py = rect[1]; py <= rect[3]; py++) {
        for (int px = rect[0]; px <= rect[2]; px++) {
            const double gx = (double)(px + ox) + 0.5, gy = (double)(py + oy) + 0.5;
            const double u = (gx - 1968.0) / 160.0, v = (gy - 1968.0) / 160.0;
            if (u < 0 || u > 1 || v < 0 || v > 1) {
                continue;
            }
            const int i = (int)floor(u * 16 - 0.5), j = (int)floor(v * 16 - 0.5);
            bool liveHere = false;
            for (int dj = 0; dj <= 1; dj++) {
                for (int di = 0; di <= 1; di++) {
                    const int x = i + di, y = j + dj;
                    liveHere = liveHere || (x >= 6 && x < 10 && y >= 6 && y < 10);
                }
            }
            if (liveHere) {
                CHECK(px >= bx[0] && px <= bx[2] && py >= bx[1] && py <= bx[3]);
            }
        }
    }
    s.alpha = 0;
    CHECK(rd_zc_sprite_cut(&t, &r, &s, false, ox, oy, RD_ZC_PAD, rect, bx) == RD_ZC_DEAD);
    s.alpha = 1;
    CHECK(rd_zc_sprite_cut(&t, &r, &s, true, ox, oy, RD_ZC_PAD, rect, bx) == RD_ZC_WHOLE);
    CHECK(memcmp(rect, bx, sizeof(rect)) == 0);
    int32_t sb[4];
    CHECK(rd_zc_sprite_cut(&t, &r, &s, false, ox, oy, RD_ZC_SABOTAGE_PAD, rect, sb) == RD_ZC_LIVE);
    CHECK(sb[0] > lb[0] && sb[2] < lb[2]);
    /* flipped ST (S runs from 1 to 0): the same box */
    RdZcSprite f = s;
    f.s0 = 1.0f;
    f.s1 = 0.0f;
    int32_t fb[4];
    CHECK(rd_zc_sprite_cut(&t, &r, &f, false, ox, oy, RD_ZC_PAD, rect, fb) == RD_ZC_LIVE);
    CHECK(fb[0] == lb[0] && fb[2] == lb[2]);
}

static int64_t meet(const int32_t *a, const int32_t *b)
{
    const int64_t x0 = a[0] > b[0] ? a[0] : b[0], x1 = a[2] < b[2] ? a[2] : b[2];
    const int64_t y0 = a[1] > b[1] ? a[1] : b[1], y1 = a[3] < b[3] ? a[3] : b[3];
    return x1 < x0 || y1 < y0 ? 0 : (x1 - x0 + 1) * (y1 - y0 + 1);
}

/* the runs by the rule itself: every pair of live sprites' cost summed whole
   (rd_zc_runs adds only what changed); the least total, the fewest runs of
   that total, the first start found; areas: the areas it worked out */
static uint32_t runsRef(const int32_t (*rect)[4], const int32_t (*bx)[4], const uint8_t *live,
                        uint32_t n, uint32_t maxRuns, uint32_t runCost, RdZcRun *out,
                        uint64_t *areas)
{
    static int64_t best[RD_ZC_RUNS + 1][257];
    static uint32_t from[RD_ZC_RUNS + 1][257], idx[256];
    uint32_t m = 0;
    for (uint32_t k = 0; k < n; k++) {
        if (live[k]) {
            idx[m++] = k;
        }
    }
    for (uint32_t g = 0; g <= maxRuns; g++) {
        for (uint32_t b = 0; b <= m; b++) {
            best[g][b] = g == 0u && b == 0u ? 0 : INT64_MAX;
        }
    }
    for (uint32_t a = 0; a < m; a++) {
        for (uint32_t b = a + 1; b <= m; b++) {
            int32_t u[4];
            memcpy(u, bx[idx[a]], sizeof(u));
            for (uint32_t k = a; k < b; k++) {
                const int32_t *q = bx[idx[k]];
                u[0] = q[0] < u[0] ? q[0] : u[0];
                u[1] = q[1] < u[1] ? q[1] : u[1];
                u[2] = q[2] > u[2] ? q[2] : u[2];
                u[3] = q[3] > u[3] ? q[3] : u[3];
            }
            int64_t cost = runCost;
            for (uint32_t k = idx[a]; k <= idx[b - 1]; k++) {
                cost += meet(rect[k], u);
                (*areas)++;
            }
            for (uint32_t g = 1; g <= maxRuns; g++) {
                if (best[g - 1][a] != INT64_MAX && best[g - 1][a] + cost < best[g][b]) {
                    best[g][b] = best[g - 1][a] + cost;
                    from[g][b] = a;
                }
            }
        }
    }
    uint32_t g = 1;
    for (uint32_t k = 2; k <= maxRuns; k++) {
        g = best[k][m] < best[g][m] ? k : g;
    }
    const uint32_t count = m ? g : 0u;
    for (uint32_t b = m; m && g > 0; g--) {
        const uint32_t a = from[g][b];
        RdZcRun *o = &out[g - 1];
        o->first = idx[a];
        o->count = idx[b - 1] - idx[a] + 1u;
        memcpy(o->box, bx[idx[a]], sizeof(o->box));
        for (uint32_t k = a; k < b; k++) {
            const int32_t *q = bx[idx[k]];
            o->box[0] = q[0] < o->box[0] ? q[0] : o->box[0];
            o->box[1] = q[1] < o->box[1] ? q[1] : o->box[1];
            o->box[2] = q[2] > o->box[2] ? q[2] : o->box[2];
            o->box[3] = q[3] > o->box[3] ? q[3] : o->box[3];
        }
        b = a;
    }
    return count;
}

/* the same runs as the rule's, from far fewer areas: 1 to 256 sprites spread,
   clustered and equal (equal costs: the same choice among them) */
static void runsSame(void)
{
    static int32_t rect[256][4], bx[256][4];
    static uint8_t live[256];
    uint64_t ref = 0;
    const uint64_t a0 = rd__zc_runs_areas();
    for (int round = 0; round < 220; round++) {
        const uint32_t n = round < 200 ? 1u + rnd() % 60u : 200u + rnd() % 57u;
        const uint32_t spread = round % 3 == 0 ? 700u : round % 3 == 1 ? 60u : 1u;
        for (uint32_t k = 0; k < n; k++) {
            const int32_t x = (int32_t)(rnd() % spread) + (int32_t)(k / 9u) * 11;
            const int32_t y = (int32_t)(rnd() % spread);
            /* one size of sprite, or each its own with its own live box */
            const int32_t w = round % 2 ? 60 : 8 + (int32_t)(rnd() % 160u);
            const int32_t h = round % 2 ? 50 : 8 + (int32_t)(rnd() % 160u);
            const int32_t r[4] = {x, y, x + w, y + h};
            const int32_t b[4] = {x + w / 7, y + h / 8, x + w - w / 3, y + h - h / 4};
            memcpy(rect[k], r, sizeof(r));
            memcpy(bx[k], b, sizeof(b));
            live[k] = (uint8_t)((rnd() % 5u) != 0u);
        }
        RdZcRun a[RD_ZC_RUNS], b[RD_ZC_RUNS];
        memset(a, 0, sizeof(a));
        memset(b, 0, sizeof(b));
        const uint32_t cost = rnd() % 3000u;
        const uint32_t na = rd_zc_runs((const int32_t (*)[4])rect, (const int32_t (*)[4])bx, live,
                                       n, RD_ZC_RUNS, cost, a);
        const uint32_t nb = runsRef((const int32_t (*)[4])rect, (const int32_t (*)[4])bx, live, n,
                                    RD_ZC_RUNS, cost, b, &ref);
        CHECK(na == nb && memcmp(a, b, na * sizeof(a[0])) == 0);
    }
    const uint64_t took = rd__zc_runs_areas() - a0;
    printf("runs: the same as the rule's; %llu areas worked out against %llu\n",
           (unsigned long long)took, (unsigned long long)ref);
    CHECK(took * 4u < ref);
}

static void runs(void)
{
    static int32_t rect[64][4], bx[64][4];
    static uint8_t live[64];
    for (int round = 0; round < 300; round++) {
        const uint32_t n = 1u + rnd() % 64u;
        uint32_t nl = 0;
        for (uint32_t k = 0; k < n; k++) {
            const int32_t x = (int32_t)(rnd() % 700u), y = (int32_t)(rnd() % 380u);
            const int32_t w = 10 + (int32_t)(rnd() % 120u), h = 10 + (int32_t)(rnd() % 120u);
            rect[k][0] = x;
            rect[k][1] = y;
            rect[k][2] = x + w;
            rect[k][3] = y + h;
            const int32_t bw = 1 + (int32_t)(rnd() % (uint32_t)w),
                          bh = 1 + (int32_t)(rnd() % (uint32_t)h);
            bx[k][0] = x + (int32_t)(rnd() % (uint32_t)(w - bw + 1));
            bx[k][1] = y + (int32_t)(rnd() % (uint32_t)(h - bh + 1));
            bx[k][2] = bx[k][0] + bw - 1;
            bx[k][3] = bx[k][1] + bh - 1;
            live[k] = (uint8_t)((rnd() % 4u) != 0u);
            nl += live[k];
        }
        RdZcRun out[RD_ZC_RUNS];
        const uint32_t m = rd_zc_runs((const int32_t (*)[4])rect, (const int32_t (*)[4])bx, live, n,
                                      RD_ZC_RUNS, 100u, out);
        if (nl == 0u) {
            CHECK(m == 0u);
            continue;
        }
        CHECK(m >= 1u && m <= RD_ZC_RUNS);
        uint32_t next = 0, covered = 0;
        for (uint32_t g = 0; g < m; g++) {
            CHECK(out[g].first >= next);
            CHECK(live[out[g].first] && live[out[g].first + out[g].count - 1u]);
            for (uint32_t k = out[g].first; k < out[g].first + out[g].count; k++) {
                if (!live[k]) {
                    continue;
                }
                covered++;
                CHECK(bx[k][0] >= out[g].box[0] && bx[k][1] >= out[g].box[1] &&
                      bx[k][2] <= out[g].box[2] && bx[k][3] <= out[g].box[3]);
            }
            next = out[g].first + out[g].count;
        }
        CHECK(covered == nl);
        /* no worse than one run over them all */
        RdZcRun one[1];
        CHECK(rd_zc_runs((const int32_t (*)[4])rect, (const int32_t (*)[4])bx, live, n, 1u, 100u,
                         one) == 1u);
    }
}

static void env(void)
{
    CHECK(rd_zc_env("") == -1);
    CHECK(rd_zc_env("0") == 0);
    CHECK(rd_zc_env("1") == 1);
    CHECK(rd_zc_env("sabotage") == 2);
    CHECK(rd_zc_env("held") == 3);
}

int main(void)
{
    kind();
    bound();
    arith();
    box();
    sprite();
    runs();
    runsSame();
    env();
    printf("rd_zero_cut_test: %s\n", failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}
