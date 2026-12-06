/* rd_glow_rows_test: the glow's paste rows bound (rd_glow_rows.c
 * rd__glow_rows_bound) against a row model of the chain on synthetic lamp
 * sets (docs/port/RENDER_PERF_3.md, "The glow's paste over its rows").
 *
 * The model draws each stage as the GPU samples it, one column of rows:
 * the reduction's area box over each WORK0 row's footprint in WORK2 (half
 * a GS texel more each side for the bilinear at its edges), the glow
 * blur's across pass at the row's own centre and its down pass's taps (the
 * two rows around each tap's point, a WORK1 row past WORK0's holding stale
 * bytes), the eye blur and the paste by the GS bilinear sampled at the
 * pixel's centre and at its corners (both conventions), every tap clamped
 * or wrapped as the sampler's mode says.  A row is lit where any tap reads
 * a lit row.  Cases: random lamp bands, lamps at the top and the bottom
 * edge, one row, none, the whole of WORK2, CLAMP and REPEAT on every
 * stage, with and without the blur's taps, WORK0 at 96, 128 and 256 rows,
 * the reduction's and the paste's UVs offset.
 *
 * Asserts: every model-lit SCENE row lies inside the bound (a refusal is a
 * pass); the bound left rows out in some cases (the path ran); and the
 * sabotage twin: the rule with every stage's window one source texel
 * narrower and no row of slack (RdGlowRowsIn.tight) leaves a model-lit
 * row outside its bound in more than a tenth of the cases, so the check
 * catches a bound one texel too small.  Also ICO_RD_GLOW_ROWS's words and the why texts.
 * Exit 0 on success. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_glow_rows.h"

static int s_fail;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__);                                   \
            fprintf(stderr, __VA_ARGS__);                                                          \
            fprintf(stderr, "\n");                                                                 \
            s_fail++;                                                                              \
        }                                                                                          \
    } while (0)

static uint32_t s_rng = 12345u;

static uint32_t rnd(void)
{
    s_rng = s_rng * 1664525u + 1013904223u;
    return s_rng >> 8;
}

static double frand(double a, double b)
{
    return a + (b - a) * (double)(rnd() & 0xFFFFu) / 65535.0;
}

/* a source row under the sampler's mode (fx_axis): CLAMP to the n rows,
   or REPEAT on the period per (n where 0) and then clamped to the n rows */
static int64_t addr(int64_t j, uint32_t n, bool clamp, uint32_t per)
{
    if (!clamp) {
        const int64_t p = per ? (int64_t)per : (int64_t)n;
        j %= p;
        j = j < 0 ? j + p : j;
    }
    return j < 0 ? 0 : (j >= (int64_t)n ? (int64_t)n - 1 : j);
}

/* the GS bilinear at V (source GS texels) at scale s: rows of floor(V s -
   0.5) and the next */
static bool bil(const uint8_t *src, uint32_t n, double s, bool clamp, uint32_t per, double v)
{
    const int64_t a = (int64_t)floor(v * s - 0.5);
    return src[addr(a, n, clamp, per)] || src[addr(a + 1, n, clamp, per)];
}

/* a sprite by the model: dest texel row r at ds texels a GS row, sampled
   at the centre and both corners; box: the above-1x area box over the
   footprint (half a GS texel more each side) */
static void modelMap(const RdGlowRowsMap *m, const uint8_t *src, uint8_t *out, uint32_t n,
                     double ds, bool box)
{
    const double k = (m->v1 - m->v0) / (m->y1 - m->y0);
    for (uint32_t r = 0; r < n; r++) {
        const double g[3] = {(r + 0.5) / ds, r / ds, (r + 1.0) / ds};
        if (g[0] < m->y0 || g[0] >= m->y1) {
            out[r] = 0;
            continue;
        }
        bool lit = false;
        if (box) {
            double va = m->v0 + (g[1] - m->y0) * k - 0.5, vb = m->v0 + (g[2] - m->y0) * k + 0.5;
            if (va > vb) {
                const double t = va;
                va = vb;
                vb = t;
            }
            for (int64_t j = (int64_t)floor(va * m->s); j <= (int64_t)floor(vb * m->s) && !lit;
                 j++) {
                lit = src[addr(j, m->n, m->clamp, m->per)] != 0;
            }
        } else {
            for (int i = 0; i < 3 && !lit; i++) {
                lit = bil(src, m->n, m->s, m->clamp, m->per, m->v0 + (g[i] - m->y0) * k);
            }
        }
        out[r] = lit ? 1u : 0u;
    }
}

typedef struct Case {
    RdGlowRowsIn in;
    float off[256 * 7], w[256 * 7];
} Case;

/* the model's SCENE rows: lo .. hi - 1 lit (lo == hi: none) */
static void model(const RdGlowRowsIn *in, uint32_t *lo, uint32_t *hi)
{
    static uint8_t w2[8192], a[256], b[256], w3[256], sc[8192];
    memset(w2, 0, sizeof(w2));
    memset(w2 + in->litY0, 1, in->litY1 - in->litY0);
    modelMap(&in->red, w2, a, in->h0, 1.0, true);
    if (in->taps) {
        for (uint32_t y = 0; y < in->h0; y++) {
            bool lit = false;
            for (uint32_t t = 0; t < in->taps && !lit; t++) {
                if (!(in->w[y * in->taps + t] > 0.0f)) {
                    continue;
                }
                const double c = y + 0.5 + in->off[y * in->taps + t];
                const int64_t j = (int64_t)floor(c - 0.5);
                for (int64_t q = j; q <= j + 1 && !lit; q++) {
                    /* WORK1 past WORK0's rows: stale bytes (lit) */
                    lit = q < 0 || q >= (int64_t)in->h0 || a[q];
                }
            }
            b[y] = lit ? 1u : 0u;
        }
    } else {
        memcpy(b, a, in->h0);
    }
    modelMap(&in->eye, b, w3, in->h3, 1.0, false);
    modelMap(&in->paste, w3, sc, in->th, in->sy, false);
    *lo = in->th;
    *hi = 0;
    for (uint32_t r = 0; r < in->th; r++) {
        if (sc[r]) {
            *lo = r < *lo ? r : *lo;
            *hi = r + 1;
        }
    }
    if (*lo > *hi) {
        *lo = *hi = 0;
    }
}

/* a phone-shaped case: SCENE 1440 rows over 448 GS rows, WORK0 and WORK3
   h0 rows, lamps lit [ly0, ly1) of WORK2 */
static void makeCase(Case *k, uint32_t h0, uint32_t ly0, uint32_t ly1, bool taps, bool clamp)
{
    memset(k, 0, sizeof(*k));
    RdGlowRowsIn *in = &k->in;
    const double gsH = 448.0, s2 = 1440.0 / gsH;
    in->litY0 = ly0;
    in->litY1 = ly1;
    in->h0 = in->h3 = h0;
    in->th = 1440;
    in->sy = s2;
    /* REPEAT's periods: the TEX0 height a power of two at or above the
       source's (the phone's reduction: 512 GS rows over WORK2's 448, 1646
       texels), or the source's own rows, or unknown (0) */
    const uint32_t pk = rnd() % 3u;
    const uint32_t perRed = pk == 0u ? (uint32_t)lrint(512.0 * s2) : (pk == 1u ? 1440u : 0u);
    const uint32_t perW = pk == 0u ? 2u * h0 : (pk == 1u ? h0 : 0u);
    const double vo = frand(-1.0, 5.0);
    in->red = (RdGlowRowsMap){0.0, (double)h0, vo, vo + gsH, 1440u, s2, clamp, perRed};
    const double eo = frand(0.0, 1.0);
    in->eye = (RdGlowRowsMap){0.0, (double)h0, eo, eo + (double)h0, h0, 1.0, clamp, perW};
    const double po = frand(0.0, 1.0);
    in->paste = (RdGlowRowsMap){0.0, gsH, po, po + (double)h0, h0, 1.0, clamp, perW};
    if (taps) {
        in->taps = 7;
        for (uint32_t y = 0; y < h0; y++) {
            for (uint32_t t = 0; t < 7; t++) {
                k->off[y * 7 + t] = (float)frand(-7.0, 7.0);
                k->w[y * 7 + t] = (rnd() & 3u) ? (float)frand(0.01, 0.3) : 0.0f;
            }
            if (y < 3 || y + 3 >= h0) {
                /* near the edges the chain's kernel points inward */
                for (uint32_t t = 0; t < 7; t++) {
                    k->off[y * 7 + t] =
                        y < 3 ? fabsf(k->off[y * 7 + t]) : -fabsf(k->off[y * 7 + t]);
                }
            }
        }
        in->off = k->off;
        in->w = k->w;
    }
}

int main(void)
{
    static Case k;
    uint32_t ran = 0, left = 0, refused = 0, edgeCases = 0, edgeCaught = 0;
    const uint32_t h0s[3] = {96, 128, 256};
    for (int it = 0; it < 3000; it++) {
        const uint32_t h0 = h0s[rnd() % 3u];
        uint32_t ly0, ly1;
        const int kind = it % 6;
        if (kind == 0) { /* top edge */
            ly0 = 0;
            ly1 = 1 + rnd() % 700u;
        } else if (kind == 1) { /* bottom edge */
            ly1 = 1440;
            ly0 = 1440 - 1 - rnd() % 700u;
        } else if (kind == 2) { /* one row */
            ly0 = rnd() % 1440u;
            ly1 = ly0 + 1;
        } else if (kind == 3) { /* none, or WORK2 whole */
            ly0 = 0;
            ly1 = (rnd() & 1u) ? 0u : 1440u;
        } else {
            ly0 = rnd() % 1400u;
            ly1 = ly0 + 1 + rnd() % (1440u - ly0);
        }
        const bool taps = (rnd() % 4u) != 0, clamp = (rnd() % 5u) != 0;
        makeCase(&k, h0, ly0, ly1, taps, clamp);
        uint32_t y0 = 0, y1 = 0, m0 = 0, m1 = 0;
        const int why = rd__glow_rows_bound(&k.in, false, &y0, &y1);
        model(&k.in, &m0, &m1);
        ran++;
        if (why == RD_GROWS_WHY_WHOLE) {
            refused++;
            CHECK(y0 == 0 && y1 == 1440, "whole without every row: %u..%u", y0, y1);
            continue;
        }
        CHECK(why == RD_GROWS_WHY_NONE, "case %d: refused %s", it, rd__glow_rows_why_text(why));
        if (m0 < m1) {
            CHECK(y0 <= m0 && m1 <= y1,
                  "case %d (h0 %u, lit %u..%u, taps %d, clamp %d): model rows %u..%u outside the "
                  "bound %u..%u",
                  it, h0, ly0, ly1, taps, clamp, m0, m1, y0, y1);
        }
        if (y1 - y0 < 1440u) {
            left++;
        }
        /* the sabotage twin: the rule with every window one source texel
           narrower (RdGlowRowsIn.tight); the model must find a lit row
           outside its bound in some cases */
        if (m0 < m1) {
            uint32_t t0 = 0, t1 = 0;
            k.in.tight = true;
            const int tw = rd__glow_rows_bound(&k.in, false, &t0, &t1);
            k.in.tight = false;
            if (tw == RD_GROWS_WHY_NONE) {
                edgeCases++;
                if (!(t0 <= m0 && m1 <= t1)) {
                    edgeCaught++;
                }
            }
        }
    }
    CHECK(left > 1000u, "the bound left rows out in only %u of %u cases", left, ran);
    CHECK(edgeCases > 100u && edgeCaught * 10u > edgeCases,
          "the sabotage twin (every window one texel narrower) caught in %u of %u cases",
          edgeCaught, edgeCases);
    /* the phone's lamps worst picture's shape: WORK2 rows 0..608 lit */
    makeCase(&k, 128, 0, 608, true, true);
    k.in.exact = true;
    for (uint32_t y = 0; y < 128; y++) {
        for (uint32_t t = 0; t < 7; t++) {
            /* a 7-tap kernel, kept inside WORK0's rows as the chain's clamps keep it */
            float o = (float)t - 3.0f + 0.5f;
            o = (float)y + o < 0.0f ? -(float)y : o;
            o = (float)y + o > 126.0f ? 126.0f - (float)y : o;
            k.off[y * 7 + t] = o;
            k.w[y * 7 + t] = 1.0f / 7.0f;
        }
    }
    uint32_t y0, y1;
    CHECK(rd__glow_rows_bound(&k.in, false, &y0, &y1) == RD_GROWS_WHY_NONE && y0 == 0 && y1 > 608 &&
              y1 < 900,
          "lamps rows 0..608: bound %u..%u", y0, y1);
    printf("lamps rows 0..608 of 1440 (a 7-tap kernel): SCENE rows %u..%u\n", y0, y1);
    uint32_t z0, z1;
    CHECK(rd__glow_rows_bound(&k.in, true, &z0, &z1) == RD_GROWS_WHY_NONE && z1 == y1 &&
              z0 == y0 + (y1 - y0) / 2u,
          "sabotage: %u..%u for %u..%u", z0, z1, y0, y1);
    /* no lamp: nothing to paste */
    makeCase(&k, 128, 0, 0, false, true);
    CHECK(rd__glow_rows_bound(&k.in, false, &y0, &y1) == RD_GROWS_WHY_NONE && y0 == y1,
          "no lamp: %u..%u", y0, y1);
    /* forms refused */
    makeCase(&k, 128, 0, 100, true, true);
    k.in.red.y0 = 2.0; /* the reduction leaves WORK0's top rows */
    CHECK(rd__glow_rows_bound(&k.in, false, &y0, &y1) == RD_GROWS_WHY_FORM, "a partial reduction");
    makeCase(&k, 128, 0, 100, true, true);
    k.in.eye.v1 = k.in.eye.v0; /* an empty UV */
    CHECK(rd__glow_rows_bound(&k.in, false, &y0, &y1) == RD_GROWS_WHY_FORM, "an empty UV");
    makeCase(&k, 128, 0, 100, true, true);
    k.in.eye.n = 64; /* the eye blur's source not WORK0's rows */
    CHECK(rd__glow_rows_bound(&k.in, false, &y0, &y1) == RD_GROWS_WHY_FORM, "another source");
    for (int w = 0; w < RD_GROWS_WHY_COUNT; w++) {
        CHECK(strcmp(rd__glow_rows_why_text(w), "?") != 0, "why %d has no text", w);
    }
#ifdef _WIN32
    (void)_putenv_s("ICO_RD_GLOW_ROWS", "sabotage");
#else
    (void)setenv("ICO_RD_GLOW_ROWS", "sabotage", 1);
#endif
    CHECK(rd__glow_rows_env() == 2, "the word sabotage");
    printf("%u cases, %u with rows left out, %u whole; sabotage twin caught %u of %u\n", ran, left,
           refused, edgeCaught, edgeCases);
    if (s_fail) {
        fprintf(stderr, "%d failures\n", s_fail);
        return 1;
    }
    printf("rd_glow_rows_test: ok\n");
    return 0;
}
