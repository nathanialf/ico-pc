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
 *   b  the bounds, each lerp any value of its kind or the GS's floor,
 *      against a brute force over the kinds' values: with the inputs equal
 *      (apart 0) the blend order case 48 where the native draw rounds down
 *      (rd_native.h rd__native_lerp_blend_order_worst's, also at Ct 132:
 *      47, and 0 for a black kick), 49 to nearest or within a level, the
 *      order case 192 (191 at Ct 132 down: rd__native_lerp_order_worst);
 *      with the native draw's inputs RD_BLEND_ROUND_APART (the gate's 2
 *      levels) from the reference's: 48 down, 49 to nearest, 50 within a
 *      level, the order case 192 or 193; 0 where a kind is otherwise;
 *   h  the hand-worked cases at the kick K 255 (K' 63 or 64): within a
 *      level, the native C 65 over K' 64 gives 65 against the reference's C
 *      63 at 15: 50; to nearest, C 66 over 64 gives 65 (64.5 up) against C
 *      64 at 16: 49; down, C 64 over 63 gives 63 against C 62 at 15: 48;
 *   m  the margin: a real blend-order fault measured in the blend order
 *      case, the least it can show in every kind pair with the inputs the
 *      gate's levels apart: the kick blended over the cut (the order
 *      reversed) 54, the kick unblended 189, the cut unblended 178, the
 *      kick at twice its As 94, each past the bound held (at most 50); a
 *      kick not drawn at all shows nothing (the check's "did not differ");
 *   p  rd__blend_round_bounds: a rounding not read, or otherwise, holds the
 *      GS arithmetic's 48 and 192; every pair of the three kinds holds at
 *      least them (the native draw down against a reference to nearest: 48
 *      and 192, never 47 or 191); the line's words;
 *   s  rd__blend_round_read on synthetic targets of several sizes (1x to
 *      4x, non-whole scales, 4:3 to 32:9 GS widths, the smallest target
 *      the check runs on), each cell drawn over its square with its edge
 *      texels another colour (coverage): the same samples and the same
 *      class at every size; a texel of a cell's interior changed: refused,
 *      that cell named;
 *   c  code 36's cut rule in play (rd__native_lerp_worst's closed form) is
 *      a bound in every kind: at every As, no value a kind allows for the
 *      lerp is further from the unblended colour than it;
 *   e  ICO_RD_NATIVE_ROUND_FAKE's words: one kind, two, unread, an unknown
 *      word;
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

/* the brute force: the lerp's values in kind k or the GS's floor as a
   range, from every r */
static void bruteLerp(RdBlendRound k, int32_t c, int32_t d, int32_t as, int32_t *lo, int32_t *hi)
{
    const int32_t x = 128 * d + (c - d) * as;
    *lo = 1 << 20;
    *hi = -(1 << 20);
    for (int32_t r = floor128(x) - 3; r <= floor128(x) + 3; r++) {
        if (inKind(k, 128 * r - x) || inKind(RD_BLEND_ROUND_DOWN, 128 * r - x)) {
            const int32_t v = r < 0 ? 0 : r > 255 ? 255 : r;
            *lo = v < *lo ? v : *lo;
            *hi = v > *hi ? v : *hi;
        }
    }
}

/* the kind's own values (no floor added) */
static void bruteLerpKind(RdBlendRound k, int32_t c, int32_t d, int32_t as, int32_t *lo,
                          int32_t *hi)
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

static int32_t clampC(int32_t v)
{
    return v < 0 ? 0 : v > 255 ? 255 : v;
}

static int32_t chan(uint32_t ct, uint32_t v)
{
    return (int32_t)((ct * v) >> 7 > 255u ? 255u : (ct * v) >> 7);
}

/* the largest |F - R| (blendKick: the blend order case, else the order
   case), the native draw's K and C within apart of the formula's */
static uint32_t bruteWorst(bool blendKick, RdBlendRound ref, RdBlendRound nat, int32_t apart)
{
    uint32_t worst = 0;
    for (uint32_t ck = 60; ck <= 240; ck++) {
        for (uint32_t cc = 60; cc <= 240; cc++) {
            const int32_t C = chan(cc, 128u);
            int32_t rl, rh;
            bruteLerp(ref, C, 0, 0x20, &rl, &rh);
            for (int32_t dk = -apart; dk <= apart; dk++) {
                const int32_t K = clampC(chan(ck, 250u) + dk);
                int32_t kl = K, kh = K;
                if (blendKick) {
                    bruteLerp(nat, K, 0, 0x20, &kl, &kh);
                }
                for (int32_t kb = kl; kb <= kh; kb++) {
                    for (int32_t dc = -apart; dc <= apart; dc++) {
                        int32_t fl, fh;
                        bruteLerp(nat, clampC(C + dc), kb, 0x20, &fl, &fh);
                        for (int32_t f = fl; f <= fh; f++) {
                            for (int32_t r = rl; r <= rh; r++) {
                                const uint32_t d = (uint32_t)(f > r ? f - r : r - f);
                                worst = d > worst ? d : worst;
                            }
                        }
                    }
                }
            }
        }
    }
    return worst;
}

/* a blend-order fault in the blend order case (m): the least the largest
   difference can be, every lerp any value of its kind or the floor, the
   native draw's inputs within apart: per Ct the least |F - R| over every
   choice, then the largest over Ct (the texture's channels 60 to 240) */
enum {
    FAULT_REVERSED,
    FAULT_KICK_WHOLE,
    FAULT_CUT_WHOLE,
    FAULT_KICK_TWICE,
    FAULT_NO_KICK,
    FAULT_N
};

static uint32_t faultLeast(int fault, RdBlendRound ref, RdBlendRound nat, int32_t apart)
{
    uint32_t most = 0;
    for (uint32_t ct = 60; ct <= 240; ct++) {
        const int32_t K0 = chan(ct, 250u), C0 = chan(ct, 128u);
        int32_t rl, rh;
        bruteLerp(ref, C0, 0, 0x20, &rl, &rh);
        uint32_t least = 1000;
        for (int32_t dk = -apart; dk <= apart; dk++) {
            for (int32_t dc = -apart; dc <= apart; dc++) {
                const int32_t K = clampC(K0 + dk), C = clampC(C0 + dc);
                int32_t fl = 1 << 20, fh = -(1 << 20), a, b, l, h;
                switch (fault) {
                case FAULT_REVERSED: /* the cut over the clear, the kick over it */
                    bruteLerp(nat, C, 0, 0x20, &a, &b);
                    for (int32_t x = a; x <= b; x++) {
                        bruteLerp(nat, K, x, 0x20, &l, &h);
                        fl = l < fl ? l : fl;
                        fh = h > fh ? h : fh;
                    }
                    break;
                case FAULT_KICK_WHOLE: /* the kick written unblended */
                    bruteLerp(nat, C, K, 0x20, &fl, &fh);
                    break;
                case FAULT_CUT_WHOLE: /* the cut written unblended */
                    fl = fh = C;
                    break;
                case FAULT_KICK_TWICE: /* the kick at As 0x40 */
                    bruteLerp(nat, K, 0, 0x40, &a, &b);
                    for (int32_t x = a; x <= b; x++) {
                        bruteLerp(nat, C, x, 0x20, &l, &h);
                        fl = l < fl ? l : fl;
                        fh = h > fh ? h : fh;
                    }
                    break;
                default: /* no kick */
                    bruteLerp(nat, C, 0, 0x20, &fl, &fh);
                    break;
                }
                const uint32_t d = fh < rl   ? (uint32_t)(rl - fh)
                                   : rh < fl ? (uint32_t)(fl - rh)
                                             : 0u;
                least = d < least ? d : least;
            }
        }
        most = least > most ? least : most;
    }
    return most;
}

/* a synthetic picture (s): tw x th texels of a w x h target, background
   0x11, each cell's colour vals over its square, the texels whose centres
   lie within a GS pixel of its edge 0x77 (an edge's coverage) */
static void paintCells(uint8_t *px, uint32_t tw, uint32_t th, uint32_t w, uint32_t h,
                       const uint8_t *vals)
{
    memset(px, 0x11, (size_t)tw * th * 4u);
    const double sx = (double)tw / (double)w, sy = (double)th / (double)h;
    const double ox = 2048.0 - (double)(w / 2u), oy = 2048.0 - (double)(h / 2u);
    for (uint32_t y = 0; y < th; y++) {
        const double gy = oy + ((double)y + 0.5) / sy;
        for (uint32_t x = 0; x < tw; x++) {
            const double gx = ox + ((double)x + 0.5) / sx;
            for (int i = 0; i < RD_BLEND_ROUND_CELLS; i++) {
                const double cx = rd__blend_round_cell_x(i), cy = RD_BLEND_ROUND_CELL_Y;
                const double dx = gx > cx ? gx - cx : cx - gx, dy = gy > cy ? gy - cy : cy - gy;
                if (dx <= RD_BLEND_ROUND_HALF && dy <= RD_BLEND_ROUND_HALF) {
                    uint8_t *p = &px[((size_t)y * tw + x) * 4u];
                    const bool edge =
                        dx > RD_BLEND_ROUND_HALF - 1.0 || dy > RD_BLEND_ROUND_HALF - 1.0;
                    p[0] = edge ? 0x77 : vals[i * 3];
                    p[1] = edge ? 0x77 : vals[i * 3 + 1];
                    p[2] = edge ? 0x77 : vals[i * 3 + 2];
                    p[3] = 0x80;
                }
            }
        }
    }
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
                        bruteLerpKind(kKinds[k], c, d, as, &bl, &bh);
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
           against the native draw's (columns), the inputs equal and the
           gate's levels apart */
        static const uint32_t kWant[2][3][3] = {{{48, 49, 49}, {48, 49, 49}, {48, 49, 49}},
                                                {{48, 49, 50}, {48, 49, 50}, {48, 49, 50}}};
        static const uint32_t kOrder[2][3][3] = {
            {{192, 192, 192}, {192, 192, 192}, {192, 192, 192}},
            {{192, 193, 193}, {192, 193, 193}, {192, 193, 193}}};
        CHECK(RD_BLEND_ROUND_APART == RD_NATIVE_GATE_LEVELS,
              "b: the inputs' apart %u not the gate's levels %u", RD_BLEND_ROUND_APART,
              RD_NATIVE_GATE_LEVELS);
        for (int ap = 0; ap < 2; ap++) {
            const uint32_t apart = ap ? RD_BLEND_ROUND_APART : 0u;
            for (int r = 0; r < 3; r++) {
                for (int a = 0; a < 3; a++) {
                    const uint32_t w = rd__native_lerp_blend_order_worst_in(
                        kKinds[r], kKinds[a], apart, 60u, 240u, 250u, 128u, 0x20u, 0u);
                    const uint32_t brute = bruteWorst(true, kKinds[r], kKinds[a], (int32_t)apart);
                    CHECK(w == kWant[ap][r][a] && w == brute,
                          "b: the blend order case's bound, apart %u, the reference %s, the native "
                          "draw %s: %u (want %u, the brute force %u)",
                          apart, rd__blend_round_name(kKinds[r]), rd__blend_round_name(kKinds[a]),
                          w, kWant[ap][r][a], brute);
                    const uint32_t o = rd__native_lerp_order_worst_in(
                        kKinds[r], kKinds[a], apart, 60u, 240u, 250u, 128u, 0x20u, 0u);
                    const uint32_t ob = bruteWorst(false, kKinds[r], kKinds[a], (int32_t)apart);
                    CHECK(o == kOrder[ap][r][a] && o == ob,
                          "b: the order case's bound, apart %u, the reference %s, the native draw "
                          "%s: %u (want %u, the brute force %u)",
                          apart, rd__blend_round_name(kKinds[r]), rd__blend_round_name(kKinds[a]),
                          o, kOrder[ap][r][a], ob);
                }
            }
        }
        const RdBlendRound D = RD_BLEND_ROUND_DOWN;
        CHECK(
            rd__native_lerp_blend_order_worst_in(D, D, 0u, 60u, 240u, 250u, 128u, 0x20u, 0u) ==
                    rd__native_lerp_blend_order_worst(60u, 240u, 250u, 128u, 0x20u, 0u) &&
                rd__native_lerp_blend_order_worst_in(D, D, 0u, 132u, 132u, 250u, 128u, 0x20u, 0u) ==
                    rd__native_lerp_blend_order_worst(132u, 132u, 250u, 128u, 0x20u, 0u) &&
                rd__native_lerp_blend_order_worst_in(D, D, 0u, 60u, 240u, 0u, 128u, 0x20u, 0u) ==
                    0u,
            "b: down's bound not the GS arithmetic's (48, 47 at Ct 132, 0 for a black kick)");
        CHECK(rd__native_lerp_order_worst_in(D, D, 0u, 132u, 132u, 250u, 128u, 0x20u, 0u) ==
                  rd__native_lerp_order_worst(132u, 132u, 250u, 128u, 0x20u, 0u),
              "b: down's order bound at Ct 132 not the GS arithmetic's");
        /* a black kick to nearest: within the gate (an exact half apiece) */
        CHECK(rd__native_lerp_blend_order_worst_in(RD_BLEND_ROUND_NEAREST, RD_BLEND_ROUND_NEAREST,
                                                   0u, 60u, 240u, 0u, 128u, 0x20u,
                                                   0u) <= RD_NATIVE_GATE_LEVELS,
              "b: a black kick to nearest past the gate's levels");
        CHECK(rd__native_lerp_blend_order_worst_in(RD_BLEND_ROUND_OTHER, D, 2u, 60u, 240u, 250u,
                                                   128u, 0x20u, 0u) == 0u &&
                  rd__native_lerp_order_worst_in(D, RD_BLEND_ROUND_OTHER, 2u, 60u, 240u, 250u, 128u,
                                                 0x20u, 0u) == 0u,
              "b: a bound where a kind is otherwise");
        printf("b: the blend order case's bound, the inputs the gate's levels apart: 48 where "
               "the native draw rounds down, 49 to nearest, 50 within a level; the order case's "
               "192 or 193\n");
    }
    /* h: the hand-worked cases at K 255 (Ct 131 up: K' = 255 x 32 / 128 =
       63.75, 63 or 64) */
    {
        int32_t lo, hi, rlo, rhi;
        /* within a level: C 65 over K' 64 = 64.25 -> 65; C 63 over 0 =
           15.75 -> 15: 50 */
        (void)rd__blend_round_lerp_or_floor(RD_BLEND_ROUND_LEVEL, 255, 0, 0x20, &lo, &hi);
        CHECK(lo == 63 && hi == 64, "h: K' within a level %d..%d (want 63..64)", lo, hi);
        (void)rd__blend_round_lerp_or_floor(RD_BLEND_ROUND_LEVEL, 65, 64, 0x20, &lo, &hi);
        (void)rd__blend_round_lerp_or_floor(RD_BLEND_ROUND_LEVEL, 63, 0, 0x20, &rlo, &rhi);
        CHECK(hi == 65 && rlo == 15 && hi - rlo == 50,
              "h: within a level, C 65 over 64 against C 63: %d - %d (want 65 - 15 = 50)", hi, rlo);
        /* to nearest: K' 64; C 66 over 64 = 64.5 -> 65 (up); C 64 over 0 =
           16: 49, and no pair 2 apart reaches 50 (b) */
        (void)rd__blend_round_lerp_or_floor(RD_BLEND_ROUND_NEAREST, 255, 0, 0x20, &lo, &hi);
        CHECK(hi == 64, "h: K' to nearest up to %d (want 64)", hi);
        (void)rd__blend_round_lerp_or_floor(RD_BLEND_ROUND_NEAREST, 66, 64, 0x20, &lo, &hi);
        (void)rd__blend_round_lerp_or_floor(RD_BLEND_ROUND_NEAREST, 64, 0, 0x20, &rlo, &rhi);
        CHECK(hi == 65 && rlo == 16 && hi - rlo == 49,
              "h: to nearest, C 66 over 64 against C 64: %d - %d (want 65 - 16 = 49)", hi, rlo);
        /* down: K' 63; C 64 over 63 = 63.25 -> 63; C 62 over 0 = 15.5 ->
           15: 48 */
        (void)rd__blend_round_lerp(RD_BLEND_ROUND_DOWN, 64, 63, 0x20, &lo, &hi);
        (void)rd__blend_round_lerp(RD_BLEND_ROUND_DOWN, 62, 0, 0x20, &rlo, &rhi);
        CHECK(hi == 63 && rlo == 15 && hi - rlo == 48,
              "h: down, C 64 over 63 against C 62: %d - %d (want 63 - 15 = 48)", hi, rlo);
    }
    /* m: a real blend-order fault against the bound held */
    {
        static const char *const kFault[FAULT_N] = {"the order reversed", "the kick unblended",
                                                    "the cut unblended", "the kick at twice As",
                                                    "no kick"};
        static const uint32_t kLeast[FAULT_N] = {54, 189, 178, 94, 0};
        uint32_t held = 0;
        for (int r = 0; r < 3; r++) {
            for (int a = 0; a < 3; a++) {
                RdBlendRoundBounds bd;
                rd__blend_round_bounds(true, kKinds[r], kKinds[a], 48u, 192u, 60u, 240u, 250u, 128u,
                                       0x20u, 0u, &bd);
                held = bd.blend > held ? bd.blend : held;
            }
        }
        CHECK(held == 50u, "m: the largest blend order bound held %u (want 50)", held);
        for (int k = 0; k < FAULT_N; k++) {
            uint32_t least = 1000;
            for (int r = 0; r < 3; r++) {
                for (int a = 0; a < 3; a++) {
                    const uint32_t v =
                        faultLeast(k, kKinds[r], kKinds[a], (int32_t)RD_BLEND_ROUND_APART);
                    least = v < least ? v : least;
                }
            }
            printf("m: %s: at least %u in every kind pair (the bound held at most %u)\n", kFault[k],
                   least, held);
            CHECK(least == kLeast[k] && (k == FAULT_NO_KICK || least > held + 2u),
                  "m: %s at least %u (want %u, past the bound %u by more than 2)", kFault[k], least,
                  kLeast[k], held);
        }
    }
    /* p: the bounds held */
    {
        RdBlendRoundBounds bd;
        char text[400];
        rd__blend_round_bounds(false, RD_BLEND_ROUND_DOWN, RD_BLEND_ROUND_DOWN, 48u, 192u, 60u,
                               240u, 250u, 128u, 0x20u, 0u, &bd);
        CHECK(!bd.read && !bd.measured && bd.blend == 48u && bd.order == 192u,
              "p: not read: %u and %u (want 48 and 192)", bd.blend, bd.order);
        rd__blend_round_bounds_text(&bd, RD_BLEND_ROUND_DOWN, RD_BLEND_ROUND_DOWN, true, text,
                                    sizeof(text));
        printf("p: %s\n", text);
        CHECK(strcmp(text,
                     "the blend's rounding: the reference's replay not measured, the native "
                     "draw's not measured; the bounds held: the blend order case 48 (the GS "
                     "arithmetic's 48), the order case 192 (192) (the GS arithmetic's: no "
                     "measured rounding of the three kinds); under the GS arithmetic's bounds "
                     "alone the check would have passed") == 0,
              "p: not read: %s", text);
        for (int r = 0; r < RD_BLEND_ROUND_N; r++) {
            for (int a = 0; a < RD_BLEND_ROUND_N; a++) {
                rd__blend_round_bounds(true, (RdBlendRound)r, (RdBlendRound)a, 48u, 192u, 60u, 240u,
                                       250u, 128u, 0x20u, 0u, &bd);
                const bool other = r == RD_BLEND_ROUND_OTHER || a == RD_BLEND_ROUND_OTHER;
                CHECK(bd.read && bd.measured == !other && bd.blend >= 48u && bd.order >= 192u &&
                          (!other || (bd.blend == 48u && bd.order == 192u)),
                      "p: %s, %s: %u and %u (want at least 48 and 192, exactly where otherwise)",
                      rd__blend_round_name((RdBlendRound)r), rd__blend_round_name((RdBlendRound)a),
                      bd.blend, bd.order);
            }
        }
        rd__blend_round_bounds(true, RD_BLEND_ROUND_NEAREST, RD_BLEND_ROUND_DOWN, 48u, 192u, 60u,
                               240u, 250u, 128u, 0x20u, 0u, &bd);
        CHECK(bd.blend == 48u && bd.order == 192u,
              "p: the native draw down against a reference to nearest: %u and %u (want 48 and "
              "192)",
              bd.blend, bd.order);
        rd__blend_round_bounds(true, RD_BLEND_ROUND_LEVEL, RD_BLEND_ROUND_OTHER, 48u, 192u, 60u,
                               240u, 250u, 128u, 0x20u, 0u, &bd);
        rd__blend_round_bounds_text(&bd, RD_BLEND_ROUND_LEVEL, RD_BLEND_ROUND_OTHER, false, text,
                                    sizeof(text));
        printf("p: %s\n", text);
        CHECK(strstr(text, "the reference's replay within a level, the native draw's otherwise; "
                           "the bounds held: the blend order case 48 (the GS arithmetic's 48)") ==
                      text + strlen("the blend's rounding: ") &&
                  strstr(text, "would have failed") != NULL,
              "p: otherwise: %s", text);
        rd__blend_round_bounds(true, RD_BLEND_ROUND_NEAREST, RD_BLEND_ROUND_LEVEL, 48u, 192u, 60u,
                               240u, 250u, 128u, 0x20u, 0u, &bd);
        rd__blend_round_bounds_text(&bd, RD_BLEND_ROUND_NEAREST, RD_BLEND_ROUND_LEVEL, true, text,
                                    sizeof(text));
        printf("p: %s\n", text);
        CHECK(strcmp(text, "the blend's rounding: the reference's replay to nearest, the native "
                           "draw's within a level; the bounds held: the blend order case 50 (the "
                           "GS arithmetic's 48), the order case 193 (192); under the GS "
                           "arithmetic's bounds alone the check would have passed") == 0,
              "p: measured: %s", text);
    }
    /* s: the read at several target sizes */
    {
        /* w, h (GS pixels), tw, th (texels) */
        static const uint32_t kSize[][4] = {
            {640, 448, 640, 448},   {640, 448, 1280, 896},  {640, 448, 2560, 1792},
            {854, 448, 2562, 1344}, {1494, 448, 2241, 672}, {1024, 448, 1000, 437},
            {256, 96, 256, 96},     {597, 448, 1194, 896},  {640, 448, 960, 672}};
        const size_t nSize = sizeof(kSize) / sizeof(kSize[0]);
        uint8_t want[RD_BLEND_ROUND_CELLS * 3], back[RD_BLEND_ROUND_CELLS * 3];
        rd__blend_round_fake_values(RD_BLEND_ROUND_NEAREST, want);
        int same = 0;
        for (size_t k = 0; k < nSize; k++) {
            const uint32_t w = kSize[k][0], h = kSize[k][1], tw = kSize[k][2], th = kSize[k][3];
            uint8_t *px = malloc((size_t)tw * th * 4u);
            if (!px) {
                CHECK(false, "s: no memory");
                break;
            }
            paintCells(px, tw, th, w, h, want);
            RdBlendRoundRead info;
            memset(back, 0, sizeof(back));
            const bool ok = rd__blend_round_read(px, tw, th, w, h, back, &info);
            const bool eq = ok && memcmp(back, want, sizeof(want)) == 0;
            CHECK(eq && rd__blend_round_judge(back, NULL) == RD_BLEND_ROUND_NEAREST,
                  "s: %ux%u at %ux%u texels: read %d (cell %d), the samples %s, judged %s", w, h,
                  tw, th, ok, info.badCell, eq ? "the same" : "other",
                  rd__blend_round_name(rd__blend_round_judge(back, NULL)));
            same += eq;
            /* an interior texel of cell 7 changed: refused, cell 7 named */
            const double sx = (double)tw / (double)w, sy = (double)th / (double)h;
            const uint32_t x =
                (uint32_t)((rd__blend_round_cell_x(7) + 2.0 - (2048.0 - (double)(w / 2u))) * sx);
            const uint32_t y =
                (uint32_t)((RD_BLEND_ROUND_CELL_Y - 2.0 - (2048.0 - (double)(h / 2u))) * sy);
            px[((size_t)y * tw + x) * 4u + 1u] ^= 1u;
            CHECK(!rd__blend_round_read(px, tw, th, w, h, back, &info) && info.badCell == 7 &&
                      !info.empty && info.badX == x && info.badY == y,
                  "s: %ux%u at %ux%u: a changed texel of cell 7 not named (cell %d at %u,%u)", w, h,
                  tw, th, info.badCell, info.badX, info.badY);
            free(px);
        }
        printf("s: the same samples and class at %d of %zu target sizes\n", same, nSize);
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
        testSetEnv("ICO_RD_NATIVE_ROUND_FAKE", "unread");
        CHECK(rd__blend_round_fake_env(&r, &a) == 2 && r == RD_BLEND_ROUND_N, "e: unread not 2");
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
    /* k: the device's rounding kept for the units that choose by it */
    {
        RdBlendRound k = RD_BLEND_ROUND_N;
        CHECK(!rd__blend_round_device(&k) && k == RD_BLEND_ROUND_N, "k: unmeasured at the start");
        rd__blend_round_device_note(true, RD_BLEND_ROUND_DOWN);
        CHECK(rd__blend_round_device(&k) && k == RD_BLEND_ROUND_DOWN, "k: down kept");
        rd__blend_round_device_note(false, RD_BLEND_ROUND_NEAREST);
        CHECK(!rd__blend_round_device(&k), "k: a failed measure unmeasured");
    }
    if (s_fail) {
        printf("rd_native_round: %d failures\n", s_fail);
        return 1;
    }
    printf("rd_native_round: the judge, the lerp's values, the bounds in every kind, the cut "
           "rule's bound, the fake's words and the line's words hold\n");
    return 0;
}
