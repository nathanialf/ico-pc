/* rd_fold_dead_test: list 11's dead last sprites (rd_fold_dead.h) against a
 * model of the run drawn.  Each case is a random run of up to 8 full-frame
 * or bar lerps (factor 0, 0x80 or between, one colour and alpha each) over a
 * random SCENE texel on each kind of row (in the top bar, between the bars,
 * in the bottom bar); the run is applied in order under the GS's floor and
 * under the fixed-function blender's nearest level, once whole and once
 * without the sprites the rule calls dead, and the texels (colour and
 * alpha) must match.  --sabotage runs the rule's twin (a factor-0 sprite
 * taken with no later sprite over its rows) and must find a difference.
 * Exit 0 pass, 1 fail. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "rd_fold_dead.h"

static uint32_t s_rng = 0x9E3779B9u;

static uint32_t rnd(void)
{
    s_rng ^= s_rng << 13;
    s_rng ^= s_rng >> 17;
    s_rng ^= s_rng << 5;
    return s_rng;
}

typedef struct {
    uint8_t k, side, rgb[3], a;
} Sprite;

/* row kind r (0 top bar, 1 between, 2 bottom bar) under sprite side s */
static bool hits(uint8_t s, int r)
{
    return s == 0u || (s == 1u && r == 0) || (s == 2u && r == 2);
}

static void apply(const Sprite *sp, uint32_t n, uint32_t skip, int nearest, int r, uint8_t px[4])
{
    for (uint32_t i = 0; i < n; i++) {
        if ((skip >> i) & 1u || !hits(sp[i].side, r)) {
            continue;
        }
        for (int c = 0; c < 3; c++) {
            const int d = px[c], s = sp[i].rgb[c], k = sp[i].k;
            int v = nearest ? (d * (128 - k) + s * k + 64) >> 7 : (((s - d) * k) >> 7) + d;
            px[c] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
        }
        px[3] = sp[i].a; /* the run's sprites write As (FBA's bit with it) */
    }
}

int main(int argc, char **argv)
{
    const bool sabotage = argc > 1 && strcmp(argv[1], "--sabotage") == 0;
    uint64_t cases = 0, taken = 0, differ = 0, sprites = 0;
    for (int it = 0; it < 400000; it++) {
        Sprite sp[8];
        const uint32_t n = 1u + rnd() % 8u;
        uint8_t k[8], side[8];
        for (uint32_t i = 0; i < n; i++) {
            const uint32_t pick = rnd() % 4u;
            sp[i].k = pick == 0 ? 0u : pick == 1 ? 0x80u : (uint8_t)(1u + rnd() % 127u);
            const uint32_t sd = rnd() % 4u;
            sp[i].side = (uint8_t)(sd == 3u ? 0u : sd);
            for (int c = 0; c < 3; c++) {
                sp[i].rgb[c] = (uint8_t)rnd();
            }
            sp[i].a = (uint8_t)rnd();
            k[i] = sp[i].k;
            side[i] = sp[i].side;
        }
        uint32_t kept[RD_FOLD_DEAD_KEPT_COUNT] = {0, 0};
        const uint32_t dead = rd__fold_dead_mask(k, side, n, sabotage, kept);
        cases++;
        if (!dead) {
            continue;
        }
        taken++;
        sprites += (uint64_t)__builtin_popcount(dead);
        bool same = true;
        for (int nearest = 0; nearest < 2; nearest++) {
            for (int r = 0; r < 3; r++) {
                uint8_t a[4], b[4];
                for (int c = 0; c < 4; c++) {
                    a[c] = b[c] = (uint8_t)rnd();
                }
                apply(sp, n, 0u, nearest, r, a);
                apply(sp, n, dead, nearest, r, b);
                same = same && memcmp(a, b, 4) == 0;
            }
        }
        differ += !same;
    }
    /* the letterboxed cutscene's run: the dim at As 0, the brightness, the
       fade, the two bars at 0x80 (a phone's room3 dump): the dim alone dead */
    const uint8_t rk[5] = {0, 7, 94, 0x80, 0x80}, rs[5] = {0, 0, 0, 1, 2};
    const uint32_t room = rd__fold_dead_mask(rk, rs, 5, false, NULL);
    printf("rd_fold_dead%s: %llu runs, %llu with dead sprites (%llu sprites), %llu differ; the "
           "cutscene's run: mask 0x%x\n",
           sabotage ? " (sabotage)" : "", (unsigned long long)cases, (unsigned long long)taken,
           (unsigned long long)sprites, (unsigned long long)differ, room);
    if (sabotage) {
        if (differ == 0) {
            printf("FAIL: the sabotage twin was not caught\n");
            return 1;
        }
        return 0;
    }
    if (differ != 0 || taken == 0 || room != 1u) {
        printf("FAIL\n");
        return 1;
    }
    return 0;
}
