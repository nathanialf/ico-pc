/* rd_native_round.c: the device's blend rounding and the order cases'
 * bounds in it (rd_native_round.h). */
#include "rd_native_round.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* the forest tint's cells (rd_blend_selftest.c kTint: PCSX2's capture, As
   4), whose fixed-function results every known device has logged, then the
   order case's As 0x20 over black, over a mid grey and over a kick-like
   colour, and As 0x60 below its destination; v in 32nds: halves, quarters
   and the rest, both signs of Cs - Cd */
const RdBlendRoundCell rd_blend_round_cells[RD_BLEND_ROUND_CELLS] = {
    {{223, 219, 205}, {15, 22, 8}, 4},    {{223, 219, 205}, {12, 17, 14}, 4},
    {{223, 219, 205}, {37, 40, 31}, 4},   {{223, 219, 205}, {66, 84, 38}, 4},
    {{223, 219, 205}, {23, 31, 16}, 4},   {{223, 219, 205}, {9, 9, 9}, 4},
    {{223, 219, 205}, {79, 89, 56}, 4},   {{223, 219, 205}, {25, 31, 24}, 4},
    {{129, 130, 131}, {0, 0, 0}, 0x20},   {{200, 201, 203}, {64, 64, 64}, 0x20},
    {{10, 9, 11}, {200, 200, 200}, 0x60}, {{130, 131, 129}, {64, 63, 62}, 0x20},
};

const char *rd__blend_round_name(RdBlendRound k)
{
    switch (k) {
    case RD_BLEND_ROUND_DOWN:
        return "down";
    case RD_BLEND_ROUND_NEAREST:
        return "to nearest";
    case RD_BLEND_ROUND_LEVEL:
        return "within a level";
    default:
        return "otherwise";
    }
}

/* (c - d) as = 128 q + rem, rem 0..127 (q the GS's arithmetic shift) */
static void split(int32_t c, int32_t d, int32_t as, int32_t *q, int32_t *rem)
{
    const int32_t p = (c - d) * as;
    *q = p >= 0 ? p / 128 : -((-p + 127) / 128);
    *rem = p - 128 * *q;
}

static int32_t clamp255(int32_t v)
{
    return v < 0 ? 0 : v > 255 ? 255 : v;
}

bool rd__blend_round_lerp(RdBlendRound kind, int32_t c, int32_t d, int32_t as, int32_t *lo,
                          int32_t *hi)
{
    int32_t q, rem;
    split(c, d, as, &q, &rem);
    switch (kind) {
    case RD_BLEND_ROUND_DOWN:
        *lo = *hi = q;
        break;
    case RD_BLEND_ROUND_NEAREST:
        *lo = rem > 64 ? q + 1 : q;
        *hi = rem >= 64 ? q + 1 : q;
        break;
    case RD_BLEND_ROUND_LEVEL:
        *lo = q;
        *hi = rem != 0 ? q + 1 : q;
        break;
    default:
        return false;
    }
    *lo = clamp255(*lo + d);
    *hi = clamp255(*hi + d);
    return true;
}

RdBlendRound rd__blend_round_judge(const uint8_t *got, RdBlendRoundSide *out)
{
    RdBlendRoundSide s;
    memset(&s, 0, sizeof(s));
    s.badCell = -1;
    s.badCh = -1;
    bool down = true, nearest = true, level = true;
    for (int i = 0; i < RD_BLEND_ROUND_CELLS; i++) {
        const RdBlendRoundCell *c = &rd_blend_round_cells[i];
        for (int ch = 0; ch < 3; ch++) {
            int32_t q, rem;
            split(c->cs[ch], c->cd[ch], c->as, &q, &rem);
            const int32_t r = got[i * 3 + ch];
            /* e = 128 (r - v) */
            const int32_t e = 128 * (r - c->cd[ch]) - (128 * q + rem);
            s.samples++;
            s.above += r == c->cd[ch] + q + 1 ? 1u : 0u;
            if (rem == 64) {
                s.halvesDown += r == c->cd[ch] + q ? 1u : 0u;
                s.halvesUp += r == c->cd[ch] + q + 1 ? 1u : 0u;
            }
            down = down && e <= 0 && e > -128;
            nearest = nearest && e >= -64 && e <= 64;
            const bool inLevel = e > -128 && e < 128;
            if (!inLevel && s.badCell < 0) {
                s.badCell = i;
                s.badCh = ch;
                s.badGot = r;
                s.badV128 = 128 * (c->cd[ch] + q) + rem;
            }
            level = level && inLevel;
        }
    }
    s.kind = down      ? RD_BLEND_ROUND_DOWN
             : nearest ? RD_BLEND_ROUND_NEAREST
             : level   ? RD_BLEND_ROUND_LEVEL
                       : RD_BLEND_ROUND_OTHER;
    if (out) {
        *out = s;
    }
    return s.kind;
}

void rd__blend_round_fake_values(RdBlendRound kind, uint8_t *out)
{
    for (int i = 0; i < RD_BLEND_ROUND_CELLS; i++) {
        const RdBlendRoundCell *c = &rd_blend_round_cells[i];
        for (int ch = 0; ch < 3; ch++) {
            int32_t lo = 0, hi = 0;
            const RdBlendRound k = kind == RD_BLEND_ROUND_OTHER ? RD_BLEND_ROUND_DOWN : kind;
            (void)rd__blend_round_lerp(k, c->cs[ch], c->cd[ch], c->as, &lo, &hi);
            int32_t v = hi; /* nearest: an exact half up; level: the level above */
            if (kind == RD_BLEND_ROUND_OTHER && i == 0 && ch == 0) {
                v = lo - 1; /* a level under the GS's floor */
            }
            out[i * 3 + ch] = (uint8_t)clamp255(v);
        }
    }
}

static bool kindWord(const char *w, size_t n, RdBlendRound *k)
{
    static const char *const kWord[RD_BLEND_ROUND_N] = {"down", "nearest", "level", "other"};
    for (int i = 0; i < RD_BLEND_ROUND_N; i++) {
        if (strlen(kWord[i]) == n && strncmp(w, kWord[i], n) == 0) {
            *k = (RdBlendRound)i;
            return true;
        }
    }
    return false;
}

int rd__blend_round_fake_env(RdBlendRound *ref, RdBlendRound *nat)
{
    const char *e = getenv("ICO_RD_NATIVE_ROUND_FAKE");
    if (e == NULL || e[0] == '\0') {
        return 0;
    }
    const char *comma = strchr(e, ',');
    RdBlendRound a, b;
    if (comma == NULL) {
        if (!kindWord(e, strlen(e), &a)) {
            return -1;
        }
        b = a;
    } else if (!kindWord(e, (size_t)(comma - e), &a) ||
               !kindWord(comma + 1, strlen(comma + 1), &b)) {
        return -1;
    }
    *ref = a;
    *nat = b;
    return 1;
}

static uint32_t channel(uint32_t ct, uint32_t v)
{
    const uint32_t k = (ct * v) >> 7;
    return k > 255u ? 255u : k;
}

/* the largest |F - R| over F in [fLo, fHi], R in [rLo, rHi] */
static uint32_t apart(int32_t fLo, int32_t fHi, int32_t rLo, int32_t rHi)
{
    const int32_t a = fHi - rLo, b = rHi - fLo;
    const int32_t m = a > b ? a : b;
    return m > 0 ? (uint32_t)m : 0u;
}

uint32_t rd__native_lerp_blend_order_worst_in(RdBlendRound ref, RdBlendRound nat, uint32_t ctLo,
                                              uint32_t ctHi, uint32_t kv, uint32_t cv, uint32_t as,
                                              uint32_t b)
{
    if (ref >= RD_BLEND_ROUND_OTHER || nat >= RD_BLEND_ROUND_OTHER) {
        return 0u;
    }
    const uint32_t hi = ctHi < 255u ? ctHi : 255u;
    const bool one = ctLo == ctHi;
    uint32_t worst = 0;
    for (uint32_t ck = ctLo; ck <= hi; ck++) {
        const int32_t K = (int32_t)channel(ck, kv);
        int32_t kbLo = 0, kbHi = -1;
        (void)rd__blend_round_lerp(nat, K, (int32_t)b, (int32_t)as, &kbLo, &kbHi);
        for (uint32_t cc = one ? ck : ctLo; cc <= (one ? ck : hi); cc++) {
            const int32_t C = (int32_t)channel(cc, cv);
            int32_t rLo = 0, rHi = 0;
            (void)rd__blend_round_lerp(ref, C, (int32_t)b, (int32_t)as, &rLo, &rHi);
            for (int32_t kb = kbLo; kb <= kbHi; kb++) {
                int32_t fLo = 0, fHi = 0;
                (void)rd__blend_round_lerp(nat, C, kb, (int32_t)as, &fLo, &fHi);
                const uint32_t d = apart(fLo, fHi, rLo, rHi);
                worst = d > worst ? d : worst;
            }
        }
    }
    return worst;
}

uint32_t rd__native_lerp_order_worst_in(RdBlendRound ref, RdBlendRound nat, uint32_t ctLo,
                                        uint32_t ctHi, uint32_t kv, uint32_t cv, uint32_t as,
                                        uint32_t b)
{
    if (ref >= RD_BLEND_ROUND_OTHER || nat >= RD_BLEND_ROUND_OTHER) {
        return 0u;
    }
    const uint32_t hi = ctHi < 255u ? ctHi : 255u;
    const bool one = ctLo == ctHi;
    uint32_t worst = 0;
    for (uint32_t ck = ctLo; ck <= hi; ck++) {
        const int32_t K = (int32_t)channel(ck, kv);
        for (uint32_t cc = one ? ck : ctLo; cc <= (one ? ck : hi); cc++) {
            const int32_t C = (int32_t)channel(cc, cv);
            int32_t rLo = 0, rHi = 0, fLo = 0, fHi = 0;
            (void)rd__blend_round_lerp(ref, C, (int32_t)b, (int32_t)as, &rLo, &rHi);
            (void)rd__blend_round_lerp(nat, C, K, (int32_t)as, &fLo, &fHi);
            const uint32_t d = apart(fLo, fHi, rLo, rHi);
            worst = d > worst ? d : worst;
        }
    }
    return worst;
}

static void sideText(const RdBlendRoundSide *s, char *out, size_t cap)
{
    if (s->kind == RD_BLEND_ROUND_OTHER && s->badCell >= 0) {
        static const char kCh[3] = {'R', 'G', 'B'};
        snprintf(out, cap,
                 "cell %d %c: %d where the lerp gives %d %d/128, more than a level from it",
                 s->badCell, kCh[s->badCh], s->badGot, s->badV128 / 128, s->badV128 % 128);
        return;
    }
    snprintf(out, cap,
             "%u samples, %u a level above the GS's floor, the exact halves %u down and %u up",
             s->samples, s->above, s->halvesDown, s->halvesUp);
}

void rd__blend_round_text(const RdBlendRoundSide *ref, const RdBlendRoundSide *nat, char *out,
                          size_t cap)
{
    char a[160], b[160];
    sideText(ref, a, sizeof(a));
    sideText(nat, b, sizeof(b));
    if (ref->kind == nat->kind && strcmp(a, b) == 0) {
        snprintf(out, cap, "the blend rounds %s in both replays (each: %s)",
                 rd__blend_round_name(ref->kind), a);
    } else if (ref->kind == nat->kind) {
        snprintf(out, cap,
                 "the blend rounds %s in both replays (the reference's %s; the native draw's %s)",
                 rd__blend_round_name(ref->kind), a, b);
    } else {
        snprintf(out, cap,
                 "the blend rounds %s in the reference's replay (%s) and %s in the native draw's "
                 "(%s)",
                 rd__blend_round_name(ref->kind), a, rd__blend_round_name(nat->kind), b);
    }
}
