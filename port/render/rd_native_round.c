/* rd_native_round.c: the device's blend rounding and the order cases'
 * bounds in it (rd_native_round.h). */
#include "rd_native_round.h"

#include <math.h>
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

bool rd__blend_round_lerp_or_floor(RdBlendRound kind, int32_t c, int32_t d, int32_t as, int32_t *lo,
                                   int32_t *hi)
{
    int32_t fl = 0, fh = 0;
    if (!rd__blend_round_lerp(kind, c, d, as, lo, hi)) {
        return false;
    }
    (void)rd__blend_round_lerp(RD_BLEND_ROUND_DOWN, c, d, as, &fl, &fh);
    *lo = fl < *lo ? fl : *lo;
    *hi = fh > *hi ? fh : *hi;
    return true;
}

float rd__blend_round_cell_x(int i)
{
    return 2048.0f + 20.0f * ((float)i - 5.5f);
}

/* the texels whose centres lie in [g0, g1] of GS, origin o, scale s (texels
   a GS pixel), clamped to 0..n - 1: first..last, false where none */
static bool texelSpan(float g0, float g1, float o, double s, uint32_t n, uint32_t *first,
                      uint32_t *last)
{
    /* texel j's centre: o + (j + 0.5) / s */
    const double a = ceil(((double)g0 - (double)o) * s - 0.5);
    const double b = floor(((double)g1 - (double)o) * s - 0.5);
    const double lo = a<0.0 ? 0.0 : a, hi = b>(double) n - 1.0 ? (double)n - 1.0 : b;
    if (n == 0u || hi < lo) {
        return false;
    }
    *first = (uint32_t)lo;
    *last = (uint32_t)hi;
    return true;
}

bool rd__blend_round_read(const uint8_t *px, uint32_t tw, uint32_t th, uint32_t w, uint32_t h,
                          uint8_t *out, RdBlendRoundRead *info)
{
    RdBlendRoundRead r;
    memset(&r, 0, sizeof(r));
    r.badCell = -1;
    const double sx = w ? (double)tw / (double)w : 1.0, sy = h ? (double)th / (double)h : 1.0;
    const float ox = 2048.0f - (float)(w / 2u), oy = 2048.0f - (float)(h / 2u);
    bool ok = true;
    for (int i = 0; ok && i < RD_BLEND_ROUND_CELLS; i++) {
        const float cx = rd__blend_round_cell_x(i);
        uint32_t x0, x1, y0, y1;
        if (!texelSpan(cx - RD_BLEND_ROUND_READ, cx + RD_BLEND_ROUND_READ, ox, sx, tw, &x0, &x1) ||
            !texelSpan(RD_BLEND_ROUND_CELL_Y - RD_BLEND_ROUND_READ,
                       RD_BLEND_ROUND_CELL_Y + RD_BLEND_ROUND_READ, oy, sy, th, &y0, &y1)) {
            r.badCell = i;
            r.empty = true;
            ok = false;
            break;
        }
        const uint8_t *p0 = &px[((size_t)y0 * tw + x0) * 4u];
        memcpy(&out[i * 3], p0, 3);
        for (uint32_t y = y0; ok && y <= y1; y++) {
            for (uint32_t x = x0; x <= x1; x++) {
                const uint8_t *p = &px[((size_t)y * tw + x) * 4u];
                r.texels++;
                if (memcmp(p, p0, 3) != 0) {
                    r.badCell = i;
                    r.badX = x;
                    r.badY = y;
                    memcpy(r.first, p0, 3);
                    memcpy(r.other, p, 3);
                    ok = false;
                    break;
                }
            }
        }
    }
    if (info) {
        *info = r;
    }
    return ok;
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
    if (strcmp(e, "unread") == 0) {
        return 2;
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
static uint32_t spread(int32_t fLo, int32_t fHi, int32_t rLo, int32_t rHi)
{
    const int32_t a = fHi - rLo, b = rHi - fLo;
    const int32_t m = a > b ? a : b;
    return m > 0 ? (uint32_t)m : 0u;
}

/* the native draw's input colour: x within apart levels, clamped */
static void within(int32_t x, uint32_t apart, int32_t *lo, int32_t *hi)
{
    const int32_t a = (int32_t)apart;
    *lo = x - a < 0 ? 0 : x - a;
    *hi = x + a > 255 ? 255 : x + a;
}

/* the largest |F - R| over the cases' Ct pairs: blendKick, the kick lerped
   over b first (the blend order case), else drawn whole (the order case) */
static uint32_t orderWorst(bool blendKick, RdBlendRound ref, RdBlendRound nat, uint32_t apart,
                           uint32_t ctLo, uint32_t ctHi, uint32_t kv, uint32_t cv, uint32_t as,
                           uint32_t b)
{
    if (ref >= RD_BLEND_ROUND_OTHER || nat >= RD_BLEND_ROUND_OTHER) {
        return 0u;
    }
    const uint32_t hi = ctHi < 255u ? ctHi : 255u;
    const bool one = ctLo == ctHi;
    const int32_t A = (int32_t)as, B = (int32_t)b;
    uint32_t worst = 0;
    for (uint32_t ck = ctLo; ck <= hi; ck++) {
        int32_t k0, k1;
        within((int32_t)channel(ck, kv), apart, &k0, &k1);
        for (uint32_t cc = one ? ck : ctLo; cc <= (one ? ck : hi); cc++) {
            const int32_t C = (int32_t)channel(cc, cv);
            int32_t rLo = 0, rHi = 0, c0, c1;
            (void)rd__blend_round_lerp_or_floor(ref, C, B, A, &rLo, &rHi);
            within(C, apart, &c0, &c1);
            for (int32_t K = k0; K <= k1; K++) {
                int32_t kbLo = K, kbHi = K;
                if (blendKick) {
                    (void)rd__blend_round_lerp_or_floor(nat, K, B, A, &kbLo, &kbHi);
                }
                for (int32_t kb = kbLo; kb <= kbHi; kb++) {
                    for (int32_t Cn = c0; Cn <= c1; Cn++) {
                        int32_t fLo = 0, fHi = 0;
                        (void)rd__blend_round_lerp_or_floor(nat, Cn, kb, A, &fLo, &fHi);
                        const uint32_t d = spread(fLo, fHi, rLo, rHi);
                        worst = d > worst ? d : worst;
                    }
                }
            }
        }
    }
    return worst;
}

uint32_t rd__native_lerp_blend_order_worst_in(RdBlendRound ref, RdBlendRound nat, uint32_t apart,
                                              uint32_t ctLo, uint32_t ctHi, uint32_t kv,
                                              uint32_t cv, uint32_t as, uint32_t b)
{
    return orderWorst(true, ref, nat, apart, ctLo, ctHi, kv, cv, as, b);
}

uint32_t rd__native_lerp_order_worst_in(RdBlendRound ref, RdBlendRound nat, uint32_t apart,
                                        uint32_t ctLo, uint32_t ctHi, uint32_t kv, uint32_t cv,
                                        uint32_t as, uint32_t b)
{
    return orderWorst(false, ref, nat, apart, ctLo, ctHi, kv, cv, as, b);
}

void rd__blend_round_bounds(bool measured, RdBlendRound ref, RdBlendRound nat, uint32_t gsBlend,
                            uint32_t gsOrder, uint32_t ctLo, uint32_t ctHi, uint32_t kv,
                            uint32_t cv, uint32_t as, uint32_t b, RdBlendRoundBounds *out)
{
    memset(out, 0, sizeof(*out));
    out->read = measured;
    out->measured = measured && ref < RD_BLEND_ROUND_OTHER && nat < RD_BLEND_ROUND_OTHER;
    out->gsBlend = gsBlend;
    out->gsOrder = gsOrder;
    if (out->measured) {
        out->inBlend = rd__native_lerp_blend_order_worst_in(ref, nat, RD_BLEND_ROUND_APART, ctLo,
                                                            ctHi, kv, cv, as, b);
        out->inOrder = rd__native_lerp_order_worst_in(ref, nat, RD_BLEND_ROUND_APART, ctLo, ctHi,
                                                      kv, cv, as, b);
    }
    /* the measure only widens: never under the GS arithmetic's */
    out->blend = out->inBlend > gsBlend ? out->inBlend : gsBlend;
    out->order = out->inOrder > gsOrder ? out->inOrder : gsOrder;
}

void rd__blend_round_bounds_text(const RdBlendRoundBounds *bd, RdBlendRound ref, RdBlendRound nat,
                                 bool gsPassed, char *out, size_t cap)
{
    const char *kr = bd->read ? rd__blend_round_name(ref) : "not measured";
    const char *kn = bd->read ? rd__blend_round_name(nat) : "not measured";
    snprintf(out, cap,
             "the blend's rounding: the reference's replay %s, the native draw's %s; the bounds "
             "held: the blend order case %u (the GS arithmetic's %u), the order case %u (%u)%s; "
             "under the GS arithmetic's bounds alone the check would have %s",
             kr, kn, bd->blend, bd->gsBlend, bd->order, bd->gsOrder,
             bd->measured ? "" : " (the GS arithmetic's: no measured rounding of the three kinds)",
             gsPassed ? "passed" : "failed");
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

static struct {
    bool measured;
    RdBlendRound kind;
} s_device;

void rd__blend_round_device_note(bool measured, RdBlendRound kind)
{
    s_device.measured = measured && kind < RD_BLEND_ROUND_N;
    s_device.kind = kind;
}

bool rd__blend_round_device(RdBlendRound *kind)
{
    if (s_device.measured && kind) {
        *kind = s_device.kind;
    }
    return s_device.measured;
}
