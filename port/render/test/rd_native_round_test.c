/* rd_native_round_test.c: the device's blend rounding and the order cases'
 * bounds in it (port/render/rd_native_round.h), no device:
 *   j  the judge: each kind's own values (the tests' fake) judged that kind;
 *      the forest tint's cells as issue 233's Intel HD 2500 logged them
 *      (cell 0 21,28,14: the exact half 21.5 down; cell 1 19,23,20) and as
 *      the Adreno 640 and the PowerVR logged cell 0 (22: the half up), the
 *      other cells to nearest: to nearest; a blender of 8-bit products
 *      (the factor As / 128 stored as a byte, each product rounded) within a
 *      level; a sample a level under the floor, or two above it: otherwise,
 *      with its cell and channel named; the cells' v have halves, values
 *      below and above them and both signs of Cs - Cd (the judge can tell
 *      the kinds apart);
 *   l  rd__blend_round_lerp's values against every r within three levels
 *      whose 128 (r - v) lies in the kind's range, for every Cs, Cd and As
 *      of a grid;
 *   b  the blend order case's bound: 48 both down (rd_native.h
 *      rd__native_lerp_blend_order_worst's, also at Ct 132: 47, and 0 for
 *      a black kick), 49 where either rounds to nearest or within a level,
 *      47 for a native draw rounding down against a reference to nearest;
 *      each against a brute force over the kinds' values; the order case's
 *      192 in every pair (191 at Ct 132 down: rd__native_lerp_order_worst);
 *      0 where a kind is otherwise;
 *   c  code 36's cut rule in play (rd__native_lerp_worst's closed form) is
 *      a bound in every kind: at every As, no value a kind allows for the
 *      lerp is further from the unblended colour than it;
 *   e  ICO_RD_NATIVE_ROUND_FAKE's words: one kind, two, an unknown word;
 *   t  the words of the measure's line.
 * Exit 0 when every case holds. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_native.h"
#include "rd_native_round.h"

static int s_fail;

/* setenv for the tests: the mingw C runtime has _putenv_s instead (an
   empty value removes the variable there; NULL removes it on both) */
static void testSetEnv(const char *name, const char *value)
{
#ifdef _WIN32
    (void)_putenv_s(name, value ? value : "");
#else
    if (value) {
        (void)setenv(name, value, 1);
    } else {
        (void)unsetenv(name);
    }
#endif
}

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL: ");                                                                      \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            s_fail++;                                                                              \
        }                                                                                          \
    } while (0)

/* the exact v of a cell's channel in 128ths */
static int32_t v128(int i, int ch)
{
    const RdBlendRoundCell *c = &rd_blend_round_cells[i];
    return 128 * c->cd[ch] + (c->cs[ch] - c->cd[ch]) * c->as;
}

/* floor of a 128ths value */
static int32_t floor128(int32_t x)
{
    return x >= 0 ? x / 128 : -((-x + 127) / 128);
}

static bool inKind(RdBlendRound k, int32_t e)
{
    switch (k) {
    case RD_BLEND_ROUND_DOWN:
        return e <= 0 && e > -128;
    case RD_BLEND_ROUND_NEAREST:
        return e >= -64 && e <= 64;
    case RD_BLEND_ROUND_LEVEL:
        return e > -128 && e < 128;
    default:
        return false;
    }
}

/* the brute force: the lerp's values in kind k as a range, from every r */
static void bruteLerp(RdBlendRound k, int32_t c, int32_t d, int32_t as, int32_t *lo, int32_t *hi)
{
    const int32_t x = 128 * d + (c - d) * as;
    *lo = 1 << 20;
    *hi = -(1 << 20);
    for (int32_t r = floor128(x) - 3; r <= floor128(x) + 3; r++) {
        if (inKind(k, 128 * r - x)) {
            const int32_t v = r < 0 ? 0 : r > 255 ? 255 : r;
            *lo = v < *lo ? v : *lo;
            *hi = v > *hi ? v : *hi;
        }
    }
}

static uint32_t bruteBlendOrder(RdBlendRound ref, RdBlendRound nat)
{
    uint32_t worst = 0;
    for (uint32_t ck = 60; ck <= 240; ck++) {
        const int32_t K = (int32_t)((ck * 250u) >> 7 > 255u ? 255u : (ck * 250u) >> 7);
        int32_t kl, kh;
        bruteLerp(nat, K, 0, 0x20, &kl, &kh);
        for (uint32_t cc = 60; cc <= 240; cc++) {
            const int32_t C = (int32_t)((cc * 128u) >> 7);
            int32_t rl, rh;
            bruteLerp(ref, C, 0, 0x20, &rl, &rh);
            for (int32_t kb = kl; kb <= kh; kb++) {
                int32_t fl, fh;
                bruteLerp(nat, C, kb, 0x20, &fl, &fh);
                for (int32_t f = fl; f <= fh; f++) {
                    for (int32_t r = rl; r <= rh; r++) {
                        const uint32_t d = (uint32_t)(f > r ? f - r : r - f);
                        worst = d > worst ? d : worst;
                    }
                }
            }
        }
    }
    return worst;
}

static uint32_t bruteOrder(RdBlendRound ref, RdBlendRound nat)
{
    uint32_t worst = 0;
    for (uint32_t ck = 60; ck <= 240; ck++) {
        const int32_t K = (int32_t)((ck * 250u) >> 7 > 255u ? 255u : (ck * 250u) >> 7);
        for (uint32_t cc = 60; cc <= 240; cc++) {
            const int32_t C = (int32_t)((cc * 128u) >> 7);
            int32_t rl, rh, fl, fh;
            bruteLerp(ref, C, 0, 0x20, &rl, &rh);
            bruteLerp(nat, C, K, 0x20, &fl, &fh);
            for (int32_t f = fl; f <= fh; f++) {
                for (int32_t r = rl; r <= rh; r++) {
                    const uint32_t d = (uint32_t)(f > r ? f - r : r - f);
                    worst = d > worst ? d : worst;
                }
            }
        }
    }
    return worst;
}

int main(void)
{
    static const RdBlendRound kKinds[3] = {RD_BLEND_ROUND_DOWN, RD_BLEND_ROUND_NEAREST,
                                           RD_BLEND_ROUND_LEVEL};
    uint8_t got[RD_BLEND_ROUND_CELLS * 3];
#define G(i, ch) got[(i) * 3 + (ch)]
    RdBlendRoundSide s;
    /* j: the judge */
    {
        for (int k = 0; k < RD_BLEND_ROUND_N; k++) {
            rd__blend_round_fake_values((RdBlendRound)k, got);
            const RdBlendRound j = rd__blend_round_judge(got, &s);
            CHECK(j == (RdBlendRound)k && s.samples == RD_BLEND_ROUND_CELLS * 3u,
                  "j: the fake %s judged %s (%u samples)", rd__blend_round_name((RdBlendRound)k),
                  rd__blend_round_name(j), s.samples);
        }
        /* the cells tell the kinds apart: a half, a value below one and one
           above, both signs */
        int halves = 0, below = 0, above = 0, neg = 0;
        for (int i = 0; i < RD_BLEND_ROUND_CELLS; i++) {
            const RdBlendRoundCell *c = &rd_blend_round_cells[i];
            for (int ch = 0; ch < 3; ch++) {
                const int32_t rem = v128(i, ch) - 128 * floor128(v128(i, ch));
                halves += rem == 64;
                below += rem > 0 && rem < 64;
                above += rem > 64;
                neg += c->cs[ch] < c->cd[ch];
            }
        }
        CHECK(halves >= 2 && below >= 4 && above >= 4 && neg >= 3,
              "j: the cells' v: %d halves, %d under a half, %d over, %d with Cs below Cd", halves,
              below, above, neg);
        /* the HD 2500 (issue 233's log): tint cell 0 21,28,14 (21.5 down),
           cell 1 19,23,20 */
        rd__blend_round_fake_values(RD_BLEND_ROUND_NEAREST, got);
        CHECK(G(0, 0) == 22 && G(1, 0) == 19 && G(1, 1) == 23 && G(1, 2) == 20,
              "j: the fake's tint cells (22 and 19,23,20 to nearest, the half up)");
        G(0, 0) = 21;
        CHECK(rd__blend_round_judge(got, &s) == RD_BLEND_ROUND_NEAREST && s.halvesDown >= 1,
              "j: the HD 2500's tint cells not to nearest (%s)", rd__blend_round_name(s.kind));
        /* the Adreno 640 and the PowerVR: cell 0 22,28,14 (the half up) */
        G(0, 0) = 22;
        CHECK(rd__blend_round_judge(got, &s) == RD_BLEND_ROUND_NEAREST && s.halvesUp >= 1,
              "j: the Adreno's tint cell 0 not to nearest");
        /* a blender of 8-bit products: F = As / 128 stored as a byte f,
           Cs f / 255 and Cd (255 - f) / 255 each rounded (the forest tint
           11 of 24 channels a level up, as lavapipe's rd_pixel line says) */
        int up = 0;
        for (int i = 0; i < RD_BLEND_ROUND_CELLS; i++) {
            const RdBlendRoundCell *c = &rd_blend_round_cells[i];
            const int f = (c->as * 255 + 64) / 128;
            for (int ch = 0; ch < 3; ch++) {
                const int t1 = c->cs[ch] * f + 128, t2 = c->cd[ch] * (255 - f) + 128;
                const int v = ((t1 + (t1 >> 8)) >> 8) + ((t2 + (t2 >> 8)) >> 8);
                G(i, ch) = (uint8_t)(v > 255 ? 255 : v);
                up += i < 8 && v > floor128(v128(i, ch));
            }
        }
        CHECK(up == 11 && rd__blend_round_judge(got, &s) == RD_BLEND_ROUND_LEVEL,
              "j: the 8-bit products' blender: %d of 24 tint channels up (want 11), judged %s "
              "(want within a level)",
              up, rd__blend_round_name(rd__blend_round_judge(got, NULL)));
        /* otherwise: a level under the floor, then two above it */
        rd__blend_round_fake_values(RD_BLEND_ROUND_DOWN, got);
        G(9, 1) = (uint8_t)(G(9, 1) - 1u);
        CHECK(rd__blend_round_judge(got, &s) == RD_BLEND_ROUND_OTHER && s.badCell == 9 &&
                  s.badCh == 1,
              "j: a level under the floor not otherwise at cell 9 G (%s, cell %d %d)",
              rd__blend_round_name(s.kind), s.badCell, s.badCh);
        rd__blend_round_fake_values(RD_BLEND_ROUND_DOWN, got);
        G(3, 2) = (uint8_t)(G(3, 2) + 2u);
        CHECK(rd__blend_round_judge(got, &s) == RD_BLEND_ROUND_OTHER && s.badCell == 3,
              "j: two levels above not otherwise");
        /* down but one sample a level up where v is whole (cell 9 R: 98) */
        rd__blend_round_fake_values(RD_BLEND_ROUND_DOWN, got);
        G(9, 0) = 99;
        CHECK(rd__blend_round_judge(got, &s) == RD_BLEND_ROUND_OTHER,
              "j: a whole v taken a level up not otherwise (%s)", rd__blend_round_name(s.kind));
    }
    /* l: the lerp's values against the brute force */
    {
        int bad = 0, n = 0;
        for (int k = 0; k < 3; k++) {
            for (int32_t as = 0; as <= 128; as += 4) {
                for (int32_t c = 0; c <= 255; c += 5) {
                    for (int32_t d = 0; d <= 255; d += 3) {
                        int32_t lo, hi, bl, bh;
                        const bool ok = rd__blend_round_lerp(kKinds[k], c, d, as, &lo, &hi);
                        bruteLerp(kKinds[k], c, d, as, &bl, &bh);
                        bad += !ok || lo != bl || hi != bh;
                        n++;
                    }
                }
            }
        }
        int32_t lo, hi;
        CHECK(bad == 0 && !rd__blend_round_lerp(RD_BLEND_ROUND_OTHER, 10, 0, 32, &lo, &hi),
              "l: %d of %d lerps' values not the brute force's", bad, n);
    }
    /* b: the bounds */
    {
        /* the reference's kind (rows: down, to nearest, within a level)
           against the native draw's (columns) */
        static const uint32_t kWant[3][3] = {{48, 49, 49}, {47, 49, 49}, {48, 49, 49}};
        static const uint32_t kOrder[3][3] = {{192, 192, 192}, {191, 192, 192}, {192, 192, 192}};
        for (int r = 0; r < 3; r++) {
            for (int a = 0; a < 3; a++) {
                const uint32_t w = rd__native_lerp_blend_order_worst_in(
                    kKinds[r], kKinds[a], 60u, 240u, 250u, 128u, 0x20u, 0u);
                const uint32_t brute = bruteBlendOrder(kKinds[r], kKinds[a]);
                CHECK(w == kWant[r][a] && w == brute,
                      "b: the blend order case's bound, the reference %s, the native draw %s: %u "
                      "(want %u, the brute force %u)",
                      rd__blend_round_name(kKinds[r]), rd__blend_round_name(kKinds[a]), w,
                      kWant[r][a], brute);
                const uint32_t o = rd__native_lerp_order_worst_in(kKinds[r], kKinds[a], 60u, 240u,
                                                                  250u, 128u, 0x20u, 0u);
                const uint32_t ob = bruteOrder(kKinds[r], kKinds[a]);
                CHECK(o == kOrder[r][a] && o == ob,
                      "b: the order case's bound, the reference %s, the native draw %s: %u (want "
                      "%u, the brute force %u)",
                      rd__blend_round_name(kKinds[r]), rd__blend_round_name(kKinds[a]), o,
                      kOrder[r][a], ob);
            }
        }
        const RdBlendRound D = RD_BLEND_ROUND_DOWN;
        CHECK(rd__native_lerp_blend_order_worst_in(D, D, 60u, 240u, 250u, 128u, 0x20u, 0u) ==
                      rd__native_lerp_blend_order_worst(60u, 240u, 250u, 128u, 0x20u, 0u) &&
                  rd__native_lerp_blend_order_worst_in(D, D, 132u, 132u, 250u, 128u, 0x20u, 0u) ==
                      rd__native_lerp_blend_order_worst(132u, 132u, 250u, 128u, 0x20u, 0u) &&
                  rd__native_lerp_blend_order_worst_in(D, D, 60u, 240u, 0u, 128u, 0x20u, 0u) == 0u,
              "b: down's bound not the GS arithmetic's (48, 47 at Ct 132, 0 for a black kick)");
        CHECK(rd__native_lerp_order_worst_in(D, D, 132u, 132u, 250u, 128u, 0x20u, 0u) ==
                  rd__native_lerp_order_worst(132u, 132u, 250u, 128u, 0x20u, 0u),
              "b: down's order bound at Ct 132 not the GS arithmetic's");
        /* a black kick to nearest: within the gate (an exact half apiece) */
        CHECK(rd__native_lerp_blend_order_worst_in(RD_BLEND_ROUND_NEAREST, RD_BLEND_ROUND_NEAREST,
                                                   60u, 240u, 0u, 128u, 0x20u,
                                                   0u) <= RD_NATIVE_GATE_LEVELS,
              "b: a black kick to nearest past the gate's levels");
        CHECK(rd__native_lerp_blend_order_worst_in(RD_BLEND_ROUND_OTHER, D, 60u, 240u, 250u, 128u,
                                                   0x20u, 0u) == 0u &&
                  rd__native_lerp_order_worst_in(D, RD_BLEND_ROUND_OTHER, 60u, 240u, 250u, 128u,
                                                 0x20u, 0u) == 0u,
              "b: a bound where a kind is otherwise");
        printf("b: the blend order case's bound: 48 both down, 49 where the native draw rounds to "
               "nearest or within a level, 47 the native draw down against the reference to "
               "nearest; the order case's 192 (191 in that pair)\n");
    }
    /* c: the cut rule's closed form a bound in every kind */
    {
        int bad = 0;
        for (int k = 0; k < 3; k++) {
            for (uint32_t as = 0; as <= 255u; as++) {
                uint32_t worst = 0;
                for (int32_t d = -255; d <= 255; d++) {
                    /* d = Cs - Cd: the blended Cd + d As / 128 in the
                       kind against the unblended Cd + d (the closed form's
                       terms) */
                    const int32_t x = d * (int32_t)as;
                    const int32_t q = floor128(x), rem = x - 128 * q;
                    int32_t ql = q, qh = q;
                    if (kKinds[k] == RD_BLEND_ROUND_NEAREST) {
                        ql = rem > 64 ? q + 1 : q;
                        qh = rem >= 64 ? q + 1 : q;
                    } else if (kKinds[k] == RD_BLEND_ROUND_LEVEL) {
                        qh = rem != 0 ? q + 1 : q;
                    }
                    for (int32_t r = ql; r <= qh; r++) {
                        const uint32_t e = (uint32_t)(r > d ? r - d : d - r);
                        worst = e > worst ? e : worst;
                    }
                }
                bad += worst > rd__native_lerp_worst(as, as);
            }
        }
        CHECK(bad == 0, "c: %d As where a kind's lerp is past the cut rule's closed form", bad);
    }
    /* e: the fake's words */
    {
        RdBlendRound r = RD_BLEND_ROUND_N, a = RD_BLEND_ROUND_N;
        testSetEnv("ICO_RD_NATIVE_ROUND_FAKE", NULL);
        CHECK(rd__blend_round_fake_env(&r, &a) == 0 && r == RD_BLEND_ROUND_N, "e: unset not 0");
        testSetEnv("ICO_RD_NATIVE_ROUND_FAKE", "nearest");
        CHECK(rd__blend_round_fake_env(&r, &a) == 1 && r == RD_BLEND_ROUND_NEAREST &&
                  a == RD_BLEND_ROUND_NEAREST,
              "e: nearest");
        testSetEnv("ICO_RD_NATIVE_ROUND_FAKE", "nearest,down");
        CHECK(rd__blend_round_fake_env(&r, &a) == 1 && r == RD_BLEND_ROUND_NEAREST &&
                  a == RD_BLEND_ROUND_DOWN,
              "e: nearest,down");
        testSetEnv("ICO_RD_NATIVE_ROUND_FAKE", "level,other");
        CHECK(rd__blend_round_fake_env(&r, &a) == 1 && r == RD_BLEND_ROUND_LEVEL &&
                  a == RD_BLEND_ROUND_OTHER,
              "e: level,other");
        r = a = RD_BLEND_ROUND_N;
        testSetEnv("ICO_RD_NATIVE_ROUND_FAKE", "up");
        CHECK(rd__blend_round_fake_env(&r, &a) == -1 && r == RD_BLEND_ROUND_N, "e: up not refused");
        testSetEnv("ICO_RD_NATIVE_ROUND_FAKE", "down,");
        CHECK(rd__blend_round_fake_env(&r, &a) == -1, "e: down, not refused");
        testSetEnv("ICO_RD_NATIVE_ROUND_FAKE", NULL);
    }
    /* t: the words */
    {
        RdBlendRoundSide ref, nat;
        char text[512];
        rd__blend_round_fake_values(RD_BLEND_ROUND_NEAREST, got);
        (void)rd__blend_round_judge(got, &ref);
        nat = ref;
        rd__blend_round_text(&ref, &nat, text, sizeof(text));
        printf("t: %s\n", text);
        CHECK(
            strcmp(
                text,
                "the blend rounds to nearest in both replays (each: 36 samples, 21 a level above the "
                "GS's floor, the exact halves 0 down and 5 up)") == 0,
            "t: both to nearest: %s", text);
        rd__blend_round_fake_values(RD_BLEND_ROUND_DOWN, got);
        (void)rd__blend_round_judge(got, &ref);
        rd__blend_round_text(&ref, &nat, text, sizeof(text));
        printf("t: %s\n", text);
        CHECK(strstr(text, "the blend rounds down in the reference's replay (36 samples, 0 a level "
                           "above the GS's floor, the exact halves 5 down and 0 up) and to nearest "
                           "in the native draw's (36 samples, 21 a level above the GS's floor, "
                           "the exact halves 0 down and 5 up)") == text,
              "t: down and to nearest: %s", text);
        rd__blend_round_fake_values(RD_BLEND_ROUND_OTHER, got);
        (void)rd__blend_round_judge(got, &nat);
        rd__blend_round_text(&ref, &nat, text, sizeof(text));
        printf("t: %s\n", text);
        CHECK(strstr(text, "otherwise in the native draw's (cell 0 R: 20 where the lerp gives 21 "
                           "64/128, more than a level from it)") != NULL,
              "t: otherwise: %s", text);
    }
    if (s_fail) {
        printf("rd_native_round: %d failures\n", s_fail);
        return 1;
    }
    printf("rd_native_round: the judge, the lerp's values, the bounds in every kind, the cut "
           "rule's bound, the fake's words and the line's words hold\n");
    return 0;
}
