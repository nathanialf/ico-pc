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
 *   bound    ZC_FOOT_KEPT small images and one more: the least recently used
 *            put out, the one used last kept; 1024 x 1024 images: never past
 *            ZC_FOOT_KEPT_BYTES; rd__zc_foot_drop_all: nothing kept, 0 bytes
 *   answers  rd_zc_sprite_cut_kept (also in "sprite", worked out and found):
 *            the second picture of a frame reads no footprint, the first
 *            under half of its cells'; another alpha, grey, rule or table is
 *            not answered from a kept box
 *   least    rd_zc_least_alpha against rd_zc_live at every alpha, for random
 *            footprints, greys and the four rules; the kept cells at each of
 *            the 256 alphas against the reference
 *   stamp    rd__zc_foot_of_texels: the image hashed once a stamp, a new
 *            stamp over new bytes another table, over the same bytes the same
 *   moved    60000 sprites moving over the same cells (sub-pixel, flipped,
 *            off the window, minified): the reference's answers, many
 *            of them from a kept box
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
            /* the kept answer: worked out, then found */
            for (int again = 0; again < 2; again++) {
                int32_t r3[4] = {0}, b3[4] = {0};
                const int v3 = rd_zc_sprite_cut_kept(&f, &r, &s, minified, ox, oy, pad, r3, b3);
                if (v1 != v3 || memcmp(r1, r3, sizeof(r1)) != 0 ||
                    (v1 != RD_ZC_DEAD && memcmp(b1, b3, sizeof(b1)) != 0)) {
                    s_diff++;
                }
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
    uint32_t made = 0, found = 0, out = 0;
    rd__zc_foot_take(&made, &found, &out);
    const RdZcFoot *a = rd__zc_foot_of(&t);
    const RdZcFoot *b = rd__zc_foot_of(&t);
    CHECK(a != NULL && a == b);
    rd__zc_foot_take(&made, &found, &out);
    CHECK(made == 1u && found == 1u);
    px[100] ^= 0xFFu;
    const RdZcFoot *c = rd__zc_foot_of(&t);
    rd__zc_foot_take(&made, &found, &out);
    CHECK(c != NULL && made == 1u && found == 0u);
    t.wrapS = RD_WRAP_CLAMP;
    const RdZcFoot *d = rd__zc_foot_of(&t);
    rd__zc_foot_take(&made, &found, &out);
    CHECK(d != NULL && d != c && made == 1u && found == 0u);
    /* a changed table answers for its own bytes */
    RdZcFoot fresh;
    CHECK(rd_zc_foot_build(&fresh, &t));
    CHECK(d && fresh.ff && memcmp(d->ff, fresh.ff, 17u * 17u * 2u) == 0);
    rd_zc_foot_free(&fresh);
    rd__zc_foot_drop_all();
}

static void boundCheck(void)
{
    uint32_t made = 0, found = 0, out = 0, n = 0;
    size_t bytes = 0;
    rd__zc_foot_drop_all();
    rd__zc_foot_take(&made, &found, &out);
    /* the count: ZC_FOOT_KEPT 8 x 8 images, image 0 used again, one more */
    static uint8_t small[ZC_FOOT_KEPT + 1][8 * 8 * 4];
    RdZcImage im[ZC_FOOT_KEPT + 1];
    for (int k = 0; k <= ZC_FOOT_KEPT; k++) {
        for (uint32_t i = 0; i < sizeof(small[0]); i++) {
            small[k][i] = (uint8_t)(i * 13u + (uint32_t)k * 101u + 1u);
        }
        im[k] = (RdZcImage){small[k], 8, 8, RD_WRAP_REPEAT, RD_WRAP_REPEAT};
    }
    for (int k = 0; k < ZC_FOOT_KEPT; k++) {
        CHECK(rd__zc_foot_of(&im[k]) != NULL);
    }
    CHECK(rd__zc_foot_of(&im[0]) != NULL); /* image 1 the least recently used now */
    rd__zc_foot_kept(&n, &bytes);
    CHECK(n == (uint32_t)ZC_FOOT_KEPT && bytes == (size_t)ZC_FOOT_KEPT * (256u + 81u * 2u));
    CHECK(rd__zc_foot_of(&im[ZC_FOOT_KEPT]) != NULL);
    rd__zc_foot_take(&made, &found, &out);
    CHECK(made == (uint32_t)ZC_FOOT_KEPT + 1u && found == 1u && out == 1u);
    CHECK(rd__zc_foot_of(&im[0]) != NULL); /* kept: found */
    CHECK(rd__zc_foot_of(&im[1]) != NULL); /* put out: made again */
    rd__zc_foot_take(&made, &found, &out);
    CHECK(made == 1u && found == 1u && out == 1u);
    rd__zc_foot_kept(&n, &bytes);
    CHECK(n == (uint32_t)ZC_FOOT_KEPT);
    /* the bytes: 1024 x 1024 images, about 6 MiB each with the table */
    const size_t big = 1024u * 1024u * 4u;
    uint8_t *px = malloc(4u * big);
    CHECK(px != NULL);
    if (px) {
        for (size_t i = 0; i < 4u * big; i++) {
            px[i] = (uint8_t)rnd(); /* four different images */
        }
        const size_t one = big + 1025u * 1025u * 2u;
        for (int k = 0; k < 4; k++) {
            const RdZcImage t = {px + (size_t)k * big, 1024, 1024, RD_WRAP_CLAMP, RD_WRAP_CLAMP};
            CHECK(rd__zc_foot_of(&t) != NULL);
            rd__zc_foot_kept(&n, &bytes);
            CHECK(bytes <= ZC_FOOT_KEPT_BYTES);
        }
        rd__zc_foot_take(&made, &found, &out);
        /* the last two large ones kept, the small ones and the first two out */
        rd__zc_foot_kept(&n, &bytes);
        CHECK(made == 4u && n == 2u && bytes == 2u * one);
        CHECK(out == (uint32_t)ZC_FOOT_KEPT + 2u);
        const RdZcImage last = {px + 3u * big, 1024, 1024, RD_WRAP_CLAMP, RD_WRAP_CLAMP};
        CHECK(rd__zc_foot_of(&last) != NULL);
        rd__zc_foot_take(&made, &found, &out);
        CHECK(found == 1u && made == 0u);
        printf("bound: %u small tables kept at most; 1024 x 1024: %u kept, %.1f MiB of %u MiB\n",
               (unsigned)ZC_FOOT_KEPT, n, (double)bytes / (1024.0 * 1024.0),
               (unsigned)(ZC_FOOT_KEPT_BYTES / (1024u * 1024u)));
        free(px);
    }
    /* the free (rd_shutdown's call): nothing kept, no bytes, made again after */
    rd__zc_foot_drop_all();
    rd__zc_foot_kept(&n, &bytes);
    CHECK(n == 0u && bytes == 0u);
    CHECK(rd__zc_foot_of(&im[0]) != NULL);
    rd__zc_foot_take(&made, &found, &out);
    CHECK(made == 1u && found == 0u && out == 0u);
    rd__zc_foot_drop_all();
}

/* a particle command's sprites over one puff cell each, drawn for two
   pictures of a frame from other places: the second reads no footprint, the
   first fewer than the cells hold; another rule, alpha, box or table is not
   answered from them */
static void answersCheck(void)
{
    static uint8_t px[256 * 256 * 4];
    for (int y = 0; y < 256; y++) {
        for (int x = 0; x < 256; x++) {
            const int dx = (x & 63) - 32, dy = (y & 63) - 32, d = dx * dx + dy * dy;
            uint8_t *p = px + ((size_t)y * 256u + (size_t)x) * 4u;
            p[0] = p[1] = p[2] = d < 900 ? 200u : 0u;
            p[3] = d < 900 ? (uint8_t)((900 - d) / 8) : 0u;
        }
    }
    const RdZcImage t = {px, 256, 256, RD_WRAP_REPEAT, RD_WRAP_REPEAT};
    const RdZcRule r = {RD_BLEND_CS_AS_ADD_CD, 0, RD_TCC_RGBA};
    RdZcFoot f, g;
    CHECK(rd_zc_foot_build(&f, &t) && rd_zc_foot_build(&g, &t));
    CHECK(f.serial != 0u && f.serial != g.serial);
    uint64_t found[4], made[4], read[4];
    int32_t rect[4], box[4], b0[4];
    int lives = 0;
    rd__zc_box_work(&found[0], &made[0], &read[0]);
    for (int pic = 0; pic < 2; pic++) {
        for (int k = 0; k < 50; k++) {
            const int32_t x = (300 + k * 5 + pic * 3) * 16, y = (200 + k * 2) * 16;
            const float s0 = 0.25f * (float)(k & 3), t0 = 0.25f * (float)((k >> 2) & 3);
            const RdZcSprite s = {x,  y,          x + 1920,   y + 1920, s0,
                                  t0, s0 + 0.25f, t0 + 0.25f, 128,      (uint8_t)(20 + k)};
            const int v = rd_zc_sprite_cut_kept(&f, &r, &s, false, 0, 0, RD_ZC_PAD, rect, box);
            lives += v != RD_ZC_DEAD;
        }
        rd__zc_box_work(&found[pic + 1], &made[pic + 1], &read[pic + 1]);
    }
    printf("answers: picture 1 %llu worked out, %llu footprints read of %u in the cells; picture "
           "2 %llu found, %llu read\n",
           (unsigned long long)(made[1] - made[0]), (unsigned long long)(read[1] - read[0]),
           50u * 66u * 66u, (unsigned long long)(found[2] - found[1]),
           (unsigned long long)(read[2] - read[1]));
    CHECK(lives == 100);
    CHECK(read[1] > read[0] && read[1] - read[0] < 50u * 66u * 66u / 2u);
    CHECK(read[2] == read[1]);
    CHECK(found[2] - found[1] >= 45u); /* two keys may share an entry */
    /* each part of the key told apart */
    RdZcSprite s = {1600, 1600, 3520, 3520, 0.0f, 0.0f, 0.25f, 0.25f, 128, 90};
    CHECK(rd_zc_sprite_cut_kept(&f, &r, &s, false, 0, 0, RD_ZC_PAD, rect, b0) == RD_ZC_LIVE);
    s.alpha = 3;
    CHECK(rd_zc_sprite_cut_kept(&f, &r, &s, false, 0, 0, RD_ZC_PAD, rect, box) == RD_ZC_LIVE);
    CHECK(memcmp(box, b0, sizeof(box)) != 0);
    s.alpha = 90;
    s.grey = 0;
    CHECK(rd_zc_sprite_cut_kept(&f, &r, &s, false, 0, 0, RD_ZC_PAD, rect, box) == RD_ZC_DEAD);
    s.grey = 128;
    const RdZcRule fix0 = {RD_BLEND_CS_FIX_ADD_CD, 0, RD_TCC_RGBA};
    CHECK(rd_zc_sprite_cut_kept(&f, &fix0, &s, false, 0, 0, RD_ZC_PAD, rect, box) == RD_ZC_DEAD);
    /* TCC alone: RGB takes the sprite's alpha for the texel's */
    const RdZcRule rgb = {RD_BLEND_CS_AS_ADD_CD, 0, RD_TCC_RGB};
    int32_t want[4], faint[4];
    s.alpha = 3;
    CHECK(rd_zc_sprite_cut_kept(&f, &r, &s, false, 0, 0, RD_ZC_PAD, rect, faint) == RD_ZC_LIVE);
    CHECK(rd_zc_sprite_cut(&t, &rgb, &s, false, 0, 0, RD_ZC_PAD, rect, want) == RD_ZC_LIVE);
    CHECK(rd_zc_sprite_cut_kept(&f, &rgb, &s, false, 0, 0, RD_ZC_PAD, rect, box) == RD_ZC_LIVE);
    CHECK(memcmp(box, want, sizeof(box)) == 0 && memcmp(box, faint, sizeof(box)) != 0);
    s.alpha = 90;
    rd__zc_box_work(&found[2], &made[2], &read[2]);
    CHECK(rd_zc_sprite_cut_kept(&g, &r, &s, false, 0, 0, RD_ZC_PAD, rect, box) == RD_ZC_LIVE);
    rd__zc_box_work(&found[3], &made[3], &read[3]);
    CHECK(made[3] == made[2] + 1u && memcmp(box, b0, sizeof(box)) == 0);
    rd_zc_foot_free(&f);
    rd_zc_foot_free(&g);
}

/* sprites that move over the same few cells for many pictures (whole and
   sub-pixel steps, flipped, partly and wholly off the window, minified), the
   rule, grey and alpha from a few values: every answer the reference's, many
   of them from a kept box */
static void movedCheck(void)
{
    static uint8_t px[3][32 * 32 * 4];
    RdZcImage t[3];
    RdZcFoot f[3];
    for (int q = 0; q < 3; q++) {
        for (int k = 0; k < 32 * 32; k++) {
            const int dx = (k & 15) - 8, dy = ((k >> 5) & 15) - 8, d = dx * dx + dy * dy;
            uint8_t *p = px[q] + (size_t)k * 4u;
            p[0] = p[1] = p[2] = d < 40 + q * 9 ? (uint8_t)(90 + rnd() % 160u) : 0u;
            p[3] = d < 50 ? (uint8_t)(rnd() % (uint32_t)(130 - 2 * d)) : 0u;
        }
        const uint8_t wrap = q == 1 ? RD_WRAP_CLAMP : RD_WRAP_REPEAT;
        t[q] = (RdZcImage){px[q], 32, 32, wrap, wrap};
        CHECK(rd_zc_foot_build(&f[q], &t[q]));
    }
    static const uint8_t blends[4] = {RD_BLEND_CS_AS_ADD_CD, RD_BLEND_CS_FIX_ADD_CD,
                                      RD_BLEND_CD_SUB_CS_AS, RD_BLEND_CD_SUB_CS_FIX};
    static const uint8_t greys[4] = {128, 64, 9, 0}, alphas[3] = {128, 70, 9};
    uint64_t found0, made0, read0, found1, made1, read1;
    uint32_t bad = 0, live = 0;
    rd__zc_box_work(&found0, &made0, &read0);
    for (int n = 0; n < 60000; n++) {
        const int q = (int)(rnd() % 3u);
        const RdZcRule r = {blends[rnd() % 4u], (uint8_t)(rnd() % 2u ? 128u : 3u),
                            rnd() % 2u ? RD_TCC_RGBA : RD_TCC_RGB};
        const int32_t w = (int32_t)(16u * (20u + 20u * (rnd() % 3u)));
        const int32_t x = 1700 * 16 + (int32_t)(rnd() % (700u * 16u));
        const int32_t y = 1800 * 16 + (int32_t)(rnd() % (500u * 16u));
        float s0 = 0.5f * (float)(rnd() % 2u), t0 = 0.5f * (float)(rnd() % 2u);
        float s1 = s0 + 0.5f, t1 = t0 + 0.5f;
        if (rnd() % 4u == 0u) {
            const float k = s0;
            s0 = s1;
            s1 = k;
        }
        const RdZcSprite s = {
            x, y, x + w, y + w, s0, t0, s1, t1, greys[rnd() % 4u], alphas[rnd() % 3u]};
        const bool minified = rnd() % 5u == 0u;
        int32_t r1[4] = {0}, b1[4] = {0}, r2[4] = {0}, b2[4] = {0};
        const int v1 = rd_zc_sprite_cut(&t[q], &r, &s, minified, 1792, 1824, RD_ZC_PAD, r1, b1);
        const int v2 =
            rd_zc_sprite_cut_kept(&f[q], &r, &s, minified, 1792, 1824, RD_ZC_PAD, r2, b2);
        live += v1 == RD_ZC_LIVE;
        bad += v1 != v2 || memcmp(r1, r2, sizeof(r1)) != 0 ||
               (v1 != RD_ZC_DEAD && memcmp(b1, b2, sizeof(b1)) != 0);
    }
    rd__zc_box_work(&found1, &made1, &read1);
    printf("moved: %u of 60000 answers differed from the reference (%u live; %llu from a kept box, "
           "%llu worked out)\n",
           bad, live, (unsigned long long)(found1 - found0), (unsigned long long)(made1 - made0));
    CHECK(bad == 0u && live > 5000u);
    CHECK(found1 - found0 > 10000u && made1 > made0);
    for (int q = 0; q < 3; q++) {
        rd_zc_foot_free(&f[q]);
    }
}

static void leastCheck(void)
{
    uint32_t bad = 0;
    for (int n = 0; n < 40000; n++) {
        const RdZcRule r = randRule();
        const uint32_t grey = rnd() & 0xFFu, mtc = rnd() & 0xFFu, mta = rnd() & 0xFFu;
        const uint32_t least = rd_zc_least_alpha(&r, grey, mtc, mta);
        for (uint32_t a = 0; a < 256u; a++) {
            bad += rd_zc_live(&r, mtc, mta, grey, a) != (a >= least);
        }
    }
    CHECK(bad == 0u);
    static uint8_t px[24 * 24 * 4];
    for (size_t k = 0; k < sizeof(px); k++) {
        px[k] = texel((int)(k & 1u));
    }
    const RdZcImage t = {px, 24, 24, RD_WRAP_REPEAT, RD_WRAP_CLAMP};
    RdZcFoot f;
    CHECK(rd_zc_foot_build(&f, &t));
    uint32_t live = 0;
    for (int n = 0; n < 24; n++) {
        const RdZcRule r = randRule();
        RdZcSprite s = {100 * 16, 90 * 16, 160 * 16,
                        150 * 16, 0.0f,    0.25f,
                        0.5f,     0.75f,   (uint8_t)(n % 3 ? 128u : rnd() & 0xFFu),
                        0};
        for (int twice = 0; twice < 2; twice++) {
            for (uint32_t a = 0; a < 256u; a++) {
                s.alpha = (uint8_t)a;
                int32_t r1[4] = {0}, b1[4] = {0}, r2[4] = {0}, b2[4] = {0};
                const int v1 = rd_zc_sprite_cut(&t, &r, &s, n % 5 == 0, 0, 0, RD_ZC_PAD, r1, b1);
                const int v2 =
                    rd_zc_sprite_cut_kept(&f, &r, &s, n % 5 == 0, 0, 0, RD_ZC_PAD, r2, b2);
                live += v1 != RD_ZC_DEAD;
                bad += v1 != v2 || memcmp(r1, r2, sizeof(r1)) != 0 ||
                       (v1 != RD_ZC_DEAD && memcmp(b1, b2, sizeof(b1)) != 0);
            }
        }
    }
    printf("least: %u differ (%u of 12288 live)\n", bad, live);
    CHECK(bad == 0u && live > 1000u);
    rd_zc_foot_free(&f);
}

static void stampCheck(void)
{
    static uint8_t px[32 * 32 * 4];
    rd__zc_foot_drop_all();
    const RdZcImage t = {px, 32, 32, RD_WRAP_CLAMP, RD_WRAP_CLAMP};
    const uint64_t h0 = rd__zc_foot_hashed();
    const RdZcFoot *a = rd__zc_foot_of_texels(&t, 71u);
    const uint32_t serial = a ? a->serial : 0u;
    for (int n = 0; n < 50; n++) {
        CHECK(rd__zc_foot_of_texels(&t, 71u) == a);
    }
    CHECK(a != NULL && rd__zc_foot_hashed() - h0 == sizeof(px));
    /* another wrap of the same texels is another table */
    const RdZcImage w = {px, 32, 32, RD_WRAP_REPEAT, RD_WRAP_CLAMP};
    CHECK(rd__zc_foot_of_texels(&w, 71u) != a && rd__zc_foot_of_texels(&t, 71u) == a);
    /* the same bytes under a new stamp; then new bytes */
    CHECK(rd__zc_foot_of_texels(&t, 72u) == a);
    px[5] = 9;
    const RdZcFoot *b = rd__zc_foot_of_texels(&t, 73u);
    CHECK(b != NULL && b->serial != serial);
    /* no stamp: hashed at every asking */
    const uint64_t h1 = rd__zc_foot_hashed();
    (void)rd__zc_foot_of_texels(&t, 0u);
    (void)rd__zc_foot_of_texels(&t, 0u);
    CHECK(rd__zc_foot_hashed() - h1 == 2u * sizeof(px));
    /* every table dropped: no stamp answers with a freed one */
    rd__zc_foot_drop_all();
    const uint64_t h2 = rd__zc_foot_hashed();
    CHECK(rd__zc_foot_of_texels(&t, 73u) != NULL && rd__zc_foot_hashed() - h2 == sizeof(px));
    /* a table put out and its slot taken by another image of the same size:
       the stamp of the first does not answer with the second's */
    rd__zc_foot_drop_all();
    px[5] = 1;
    const RdZcFoot *first = rd__zc_foot_of_texels(&t, 80u);
    const uint32_t firstSerial = first ? first->serial : 0u;
    bool taken = false;
    static uint8_t other[32 * 32 * 4];
    const RdZcImage o = {other, 32, 32, RD_WRAP_CLAMP, RD_WRAP_CLAMP};
    for (uint32_t k = 0; k < 4096u && !taken; k++) {
        memcpy(other, &k, sizeof(k));
        other[7] = 200;
        /* (unstamped: the stamps are the first's alone) */
        const RdZcFoot *f = rd__zc_foot_of(&o);
        taken = f == first && f->serial != firstSerial;
    }
    CHECK(taken);
    const RdZcFoot *again = rd__zc_foot_of_texels(&t, 80u);
    CHECK(again != NULL && again != first);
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
           1500u * 40u * 4u);
    CHECK(s_diff == 0u);
    keptCheck();
    boundCheck();
    answersCheck();
    leastCheck();
    stampCheck();
    movedCheck();
    speedCheck();
    if (failures) {
        printf("rd_zc_fast_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_zc_fast_test: ok\n");
    return 0;
}
