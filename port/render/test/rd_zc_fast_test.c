/* rd_zc_fast_test.c: the zero cut's sprite test from a footprint table
 * (rd_zc_fast.c) against the reference (rd_zero_cut.c), CPU only.
 *   thr      rd_zc_thresholds against rd_zc_live at every (mtc, mta) for
 *            the four term blends, TCC RGBA and RGB, random FIX, grey, alpha
 *   box      random images (1 x 1 to 40 x 40, REPEAT and CLAMP on each axis,
 *            sparse and dense alphas) and random footprint boxes, inside,
 *            across and far outside the image: rd_zc_live_box_fast gives
 *            rd_zc_live_box's answer and box
 *   sprite   random sprites over them (flipped, minified, past four repeats,
 *            the sabotage's negative pad): rd_zc_sprite_cut_fast gives
 *            rd_zc_sprite_cut's return, rect and box
 *   kept     rd__zc_foot_of: the same table for the same bytes, a new one
 *            after a byte changes, another for another wrap
 *   speed    a 256 x 256 puff with generated levels, 64 minified sprites:
 *            the table's quickest repeat under the reference's quickest
 *   sabotage (argument "sabotage", ICO_RD_ZC_FAST=sabotage) every footprint's
 *            maxima halved in the table: the box and sprite checks must
 *            find differences (exit 0 when they do) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "rd_zc_fast.h"

static int failures;
static uint32_t s_diff; /* answers that differed (the sabotage's count) */

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                    \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

static uint32_t s_rng = 0x9E3779B9u;

static uint32_t rnd(void)
{
    s_rng ^= s_rng << 13;
    s_rng ^= s_rng >> 17;
    s_rng ^= s_rng << 5;
    return s_rng;
}

static const uint8_t k_terms[4] = {RD_BLEND_CS_FIX_ADD_CD, RD_BLEND_CD_SUB_CS_FIX,
                                   RD_BLEND_CS_AS_ADD_CD, RD_BLEND_CD_SUB_CS_AS};

static RdZcRule randRule(void)
{
    RdZcRule r = {k_terms[rnd() & 3u], (uint8_t)(rnd() & 7u ? rnd() & 0xFFu : 0u),
                  (uint8_t)((rnd() & 1u) ? RD_TCC_RGBA : RD_TCC_RGB)};
    return r;
}

/* low values mostly, so that live and dead footprints mix */
static uint8_t texel(int dense)
{
    const uint32_t v = rnd();
    if (dense) {
        return (uint8_t)v;
    }
    return (v & 7u) == 0u ? (uint8_t)(v >> 8) : (uint8_t)((v >> 8) & 3u);
}

static void thrCheck(void)
{
    for (int k = 0; k < 400; k++) {
        const RdZcRule r = randRule();
        const uint32_t grey = rnd() & 0xFFu, alpha = rnd() & 0xFFu;
        uint16_t thr[256];
        rd_zc_thresholds(&r, grey, alpha, thr);
        for (uint32_t c = 0; c < 256u; c++) {
            for (uint32_t a = 0; a < 256u; a++) {
                const bool live = rd_zc_live(&r, c, a, grey, alpha);
                if (live != (a >= thr[c])) {
                    failures++;
                    if (failures < 10) {
                        printf("FAIL thr: blend %u fix %u tcc %u grey %u alpha %u c %u a %u\n",
                               r.blend, r.fix, r.tcc, grey, alpha, c, a);
                    }
                }
            }
        }
    }
}

static RdZcImage randImage(uint8_t *px, uint32_t w, uint32_t h)
{
    const int dense = (int)(rnd() % 3u == 0u);
    for (uint32_t i = 0; i < w * h * 4u; i++) {
        px[i] = texel(dense);
    }
    RdZcImage t = {px, w, h, (uint8_t)(rnd() & 1u ? RD_WRAP_CLAMP : RD_WRAP_REPEAT),
                   (uint8_t)(rnd() & 1u ? RD_WRAP_CLAMP : RD_WRAP_REPEAT)};
    return t;
}

static void boxAndSprites(int rounds)
{
    static uint8_t px[40 * 40 * 4];
    for (int k = 0; k < rounds; k++) {
        const uint32_t w = 1u + rnd() % 40u, h = 1u + rnd() % 40u;
        const RdZcImage t = randImage(px, w, h);
        RdZcFoot f;
        if (!rd_zc_foot_build(&f, &t)) {
            CHECK(!"rd_zc_foot_build");
            return;
        }
        for (int b = 0; b < 40; b++) {
            const RdZcRule r = randRule();
            const uint32_t grey = rnd() & 0xFFu, alpha = rnd() & 0xFFu;
            uint16_t thr[256];
            rd_zc_thresholds(&r, grey, alpha, thr);
            /* a box */
            const int32_t span = (int32_t)(3u * (w > h ? w : h));
            const int32_t i0 = (int32_t)(rnd() % (uint32_t)(2 * span)) - span;
            const int32_t j0 = (int32_t)(rnd() % (uint32_t)(2 * span)) - span;
            const int32_t i1 = i0 + (int32_t)(rnd() % (uint32_t)span);
            const int32_t j1 = j0 + (int32_t)(rnd() % (uint32_t)span);
            int32_t o1[4] = {7, 7, 7, 7}, o2[4] = {7, 7, 7, 7};
            const bool a1 = rd_zc_live_box(&t, &r, grey, alpha, i0, j0, i1, j1, o1);
            const bool a2 = rd_zc_live_box_fast(&f, thr, i0, j0, i1, j1, o2);
            if (a1 != a2 || (a1 && memcmp(o1, o2, sizeof(o1)) != 0)) {
                s_diff++;
            }
            /* a sprite */
            RdZcSprite s;
            s.c0x = (int32_t)(rnd() % 4096u) * 16 + (int32_t)(rnd() & 15u);
            s.c0y = (int32_t)(rnd() % 4096u) * 16 + (int32_t)(rnd() & 15u);
            s.c1x = s.c0x + ((int32_t)(rnd() % 2048u) - 1024);
            s.c1y = s.c0y + ((int32_t)(rnd() % 2048u) - 1024);
            const float scale = (rnd() & 7u) == 0u ? 6.0f : 1.2f;
            s.s0 = ((float)(rnd() % 2001u) / 1000.0f - 1.0f) * scale;
            s.t0 = ((float)(rnd() % 2001u) / 1000.0f - 1.0f) * scale;
            s.s1 = s.s0 + ((float)(rnd() % 2001u) / 1000.0f - 1.0f) * scale * 0.5f;
            s.t1 = s.t0 + ((float)(rnd() % 2001u) / 1000.0f - 1.0f) * scale * 0.5f;
            s.grey = (uint8_t)grey;
            s.alpha = (uint8_t)alpha;
            const bool minified = (rnd() & 3u) == 0u;
            const int32_t pad = (rnd() & 3u) == 0u ? RD_ZC_SABOTAGE_PAD : RD_ZC_PAD;
            const int32_t ox = 2048 - (int32_t)(rnd() % 1024u),
                          oy = 2048 - (int32_t)(rnd() % 1024u);
            int32_t r1[4] = {0}, b1[4] = {0}, r2[4] = {0}, b2[4] = {0};
            const int v1 = rd_zc_sprite_cut(&t, &r, &s, minified, ox, oy, pad, r1, b1);
            const int v2 = rd_zc_sprite_cut_fast(&f, thr, &s, minified, ox, oy, pad, r2, b2);
            if (v1 != v2 || memcmp(r1, r2, sizeof(r1)) != 0 ||
                (v1 != RD_ZC_DEAD && memcmp(b1, b2, sizeof(b1)) != 0)) {
                s_diff++;
            }
        }
        rd_zc_foot_free(&f);
    }
}

static void keptCheck(void)
{
    static uint8_t px[16 * 16 * 4];
    for (uint32_t i = 0; i < sizeof(px); i++) {
        px[i] = (uint8_t)(i * 7u);
    }
    RdZcImage t = {px, 16, 16, RD_WRAP_REPEAT, RD_WRAP_REPEAT};
    rd__zc_foot_drop_all();
    uint32_t made = 0, found = 0;
    rd__zc_foot_take(&made, &found);
    const RdZcFoot *a = rd__zc_foot_of(&t);
    const RdZcFoot *b = rd__zc_foot_of(&t);
    CHECK(a != NULL && a == b);
    rd__zc_foot_take(&made, &found);
    CHECK(made == 1u && found == 1u);
    px[100] ^= 0xFFu;
    const RdZcFoot *c = rd__zc_foot_of(&t);
    rd__zc_foot_take(&made, &found);
    CHECK(c != NULL && made == 1u && found == 0u);
    t.wrapS = RD_WRAP_CLAMP;
    const RdZcFoot *d = rd__zc_foot_of(&t);
    rd__zc_foot_take(&made, &found);
    CHECK(d != NULL && d != c && made == 1u && found == 0u);
    /* a changed table answers for its own bytes */
    RdZcFoot fresh;
    CHECK(rd_zc_foot_build(&fresh, &t));
    CHECK(d && fresh.ff && memcmp(d->ff, fresh.ff, 17u * 17u * 2u) == 0);
    rd_zc_foot_free(&fresh);
    rd__zc_foot_drop_all();
}

static double nowMs(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1.0e6;
}

static void speedCheck(void)
{
    static uint8_t px[256 * 256 * 4];
    /* a puff: zero outside a disc, faint inside */
    for (int y = 0; y < 256; y++) {
        for (int x = 0; x < 256; x++) {
            const int dx = x - 128, dy = y - 128;
            const uint8_t v = dx * dx + dy * dy < 40 * 40 ? (uint8_t)(1 + (x ^ y) % 3) : 0u;
            uint8_t *p = px + ((size_t)y * 256u + (size_t)x) * 4u;
            p[0] = p[1] = p[2] = v ? 200u : 0u;
            p[3] = (uint8_t)(v * 40u);
        }
    }
    const RdZcImage t = {px, 256, 256, RD_WRAP_CLAMP, RD_WRAP_CLAMP};
    const RdZcRule r = {RD_BLEND_CS_AS_ADD_CD, 0, RD_TCC_RGBA};
    double best[2] = {1e30, 1e30};
    uint32_t dead[2] = {0, 0};
    rd__zc_foot_drop_all();
    for (int rep = 0; rep < 3; rep++) {
        for (int way = 0; way < 2; way++) {
            const double t0 = nowMs();
            const RdZcFoot *f = way ? rd__zc_foot_of(&t) : NULL;
            for (int k = 0; k < 64; k++) {
                RdZcSprite s = {100 * 16, 100 * 16, 102 * 16, 102 * 16,         0.0f,
                                0.0f,     1.0f,     1.0f,     (uint8_t)(k * 4), (uint8_t)(k * 2)};
                int32_t rect[4], box[4];
                uint16_t thr[256];
                int v;
                if (way) {
                    rd_zc_thresholds(&r, s.grey, s.alpha, thr);
                    v = rd_zc_sprite_cut_fast(f, thr, &s, true, 0, 0, RD_ZC_PAD, rect, box);
                } else {
                    v = rd_zc_sprite_cut(&t, &r, &s, true, 0, 0, RD_ZC_PAD, rect, box);
                }
                dead[way] += v == RD_ZC_DEAD;
            }
            const double ms = nowMs() - t0;
            best[way] = ms < best[way] ? ms : best[way];
        }
    }
    printf("speed: 64 minified sprites over a 256 x 256 puff: the reference %.3f ms, the table "
           "%.3f ms (the quickest of 3; the table's first use made it)\n",
           best[0], best[1]);
    printf("speed: dead sprites %u (reference) and %u (table) of 192\n", dead[0], dead[1]);
    CHECK(dead[0] == dead[1] && dead[0] > 0u && dead[0] < 3u * 64u);
#if !defined(__SANITIZE_ADDRESS__) && !defined(ICO_SANITIZED)
    CHECK(best[1] < best[0]);
#endif
    rd__zc_foot_drop_all();
}

int main(int argc, char **argv)
{
    const bool sabotage = argc > 1 && strcmp(argv[1], "sabotage") == 0;
    if (sabotage) {
        if (rd_zc_fast_env(NULL) != 2) {
            printf("FAIL sabotage: ICO_RD_ZC_FAST=sabotage not set\n");
            return 1;
        }
        boxAndSprites(400);
        printf("sabotage: %u answers differed from the reference\n", s_diff);
        if (s_diff == 0u) {
            printf("FAIL sabotage: the halved footprints went unseen\n");
            return 1;
        }
        printf("rd_zc_fast_test sabotage: ok\n");
        return 0;
    }
    if (rd_zc_fast_env(NULL) != 1) {
        printf("FAIL: ICO_RD_ZC_FAST set\n");
        return 1;
    }
    thrCheck();
    boxAndSprites(1500);
    printf("box and sprite: %u answers differed from the reference (of %u)\n", s_diff,
           1500u * 40u * 2u);
    CHECK(s_diff == 0u);
    keptCheck();
    speedCheck();
    if (failures) {
        printf("rd_zc_fast_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_zc_fast_test: ok\n");
    return 0;
}
