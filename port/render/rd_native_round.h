/* rd_native_round.h: the device's blend rounding, measured by the native
 * draw's start-up check (rd_native_selftest.c), and the order cases' bounds
 * in that arithmetic (docs/port/NATIVE_DRAW.md, "The blend's rounding").
 *
 * Why.  The check's blend order case (the one plan's order, rd_native.h
 * rd__native_order) must differ beyond the gate's levels by at most its
 * bound, the worst the order can give.  The bound was computed in the GS's
 * arithmetic, each lerp floor((C - D) As / 128) + D: 48.  The device draws
 * both of the check's replays with its fixed-function blend, Cs F + Cd (1 -
 * F) in float, which most devices round to nearest (DIVERGENCES.md VD-7).
 * Every rounding the same way on both replays still gives 48; but a blend
 * that rounds to nearest can take an exact half either way (the float's last
 * bit), and a colour a level apart between the two replays (the gate's
 * accepted interpolation difference, rd_native.h) moves C / 4 across a half:
 * then the fused draw's lerp and the reference's round apart and the case
 * reaches 49.  Issue 233's Intel HD 2500 on Mesa did: "the largest by 49 of
 * its bound 48", and the native draw was off for the run there.
 *
 * What.  The check draws RD_BLEND_ROUND_CELLS cells, each a destination
 * colour Cd drawn opaque and a lerp of Cs at As over it (the forest tint's
 * eight cells of the blend self-test, rd_blend_selftest.c kTint, and four
 * at the order case's As 0x20 and at 0x60), through the reference replay
 * and through the native draw, reads each cell's RGB back and judges each
 * replay's arithmetic against the exact value v = (Cs - Cd) As / 128 + Cd:
 *   down            every sample floor(v) (the GS's);
 *   to nearest      every sample within half a level of v (an exact half
 *                   either way);
 *   within a level  every sample floor(v) or the level above;
 *   otherwise       a sample further: no bound, the check fails.
 * The order cases' bounds are then computed with each lerp of a replay
 * taking any value its kind allows (the native draw's kick and its blend
 * over the kick in the native draw's kind, the reference's blend over the
 * clear in the reference's), over every texel channel of the kick and of
 * the cut triangle apart (the two triangles sample other texels): the blend
 * order case 49 where the native draw rounds to nearest or within a level,
 * 48 where it rounds down (47 against a reference rounding to nearest); the
 * order case 192 (191 in that one pair).  No constant raised: a device whose
 * rounding is none of the three stays refused.
 *
 * The tests' ICO_RD_NATIVE_ROUND_FAKE=<kind> or <reference kind>,<native
 * kind> (down, nearest, level, other) replaces the samples read back with
 * the values the kind gives (nearest: an exact half up; level: the level
 * above wherever v is not whole; other: down with one sample a level under),
 * so a fake device of each rounding runs on any device
 * (test/rd_native_round_selftest.cmake).  Pure: no device, no state. */
#ifndef PORT_RENDER_RD_NATIVE_ROUND_H
#define PORT_RENDER_RD_NATIVE_ROUND_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum RdBlendRound {
    RD_BLEND_ROUND_DOWN,
    RD_BLEND_ROUND_NEAREST,
    RD_BLEND_ROUND_LEVEL,
    RD_BLEND_ROUND_OTHER,
    RD_BLEND_ROUND_N
} RdBlendRound;

#define RD_BLEND_ROUND_CELLS 12

/* a cell: Cd drawn opaque, then Cs at As (the lerp, ABE on) over it */
typedef struct RdBlendRoundCell {
    uint8_t cs[3], cd[3], as;
} RdBlendRoundCell;

extern const RdBlendRoundCell rd_blend_round_cells[RD_BLEND_ROUND_CELLS];

/* one replay's samples judged */
typedef struct RdBlendRoundSide {
    RdBlendRound kind;
    uint32_t samples;    /* RD_BLEND_ROUND_CELLS x 3 */
    uint32_t above;      /* a level above floor(v) */
    uint32_t halvesDown; /* v an exact half, taken down */
    uint32_t halvesUp;   /* and up */
    /* the first sample outside the kind within a level (otherwise only):
       its cell, channel, value and v in 128ths */
    int badCell, badCh;
    int badGot;
    int32_t badV128;
} RdBlendRoundSide;

/* "down", "to nearest", "within a level", "otherwise" */
const char *rd__blend_round_name(RdBlendRound k);

/* got[3 cell + channel]: the read back RGB of each cell; out may be NULL */
RdBlendRound rd__blend_round_judge(const uint8_t *got, RdBlendRoundSide *out);

/* the values kind gives (the tests' fake): out[3 cell + channel] */
void rd__blend_round_fake_values(RdBlendRound kind, uint8_t *out);

/* ICO_RD_NATIVE_ROUND_FAKE: 0 unset (ref, nat untouched), 1 set (the kinds
   into ref and nat), -1 a word it does not know (untouched) */
int rd__blend_round_fake_env(RdBlendRound *ref, RdBlendRound *nat);

/* the lerp (C - D) As / 128 + D's values under kind: lo..hi (one or two);
   false for RD_BLEND_ROUND_OTHER */
bool rd__blend_round_lerp(RdBlendRound kind, int32_t c, int32_t d, int32_t as, int32_t *lo,
                          int32_t *hi);

/* rd_native.h rd__native_lerp_blend_order_worst in the measured
   arithmetic: the kick K = min(255, Ct kv >> 7) blended over b and the cut
   C = min(255, Ct' cv >> 7) over that in the native draw's kind nat,
   against C over b in the reference's kind ref, for every Ct and Ct' in
   ctLo..ctHi (one Ct where ctLo is ctHi); 0 where either kind is otherwise */
uint32_t rd__native_lerp_blend_order_worst_in(RdBlendRound ref, RdBlendRound nat, uint32_t ctLo,
                                              uint32_t ctHi, uint32_t kv, uint32_t cv, uint32_t as,
                                              uint32_t b);
/* rd__native_lerp_order_worst alike: the cut over the unblended kick in
   nat against over b in ref */
uint32_t rd__native_lerp_order_worst_in(RdBlendRound ref, RdBlendRound nat, uint32_t ctLo,
                                        uint32_t ctHi, uint32_t kv, uint32_t cv, uint32_t as,
                                        uint32_t b);

/* the measure's words: "the blend rounds to nearest in both replays (each:
   36 samples, 19 a level above the GS's floor, the exact halves 2 down and 3
   up)", or a replay apiece, or where one is otherwise its sample */
void rd__blend_round_text(const RdBlendRoundSide *ref, const RdBlendRoundSide *nat, char *out,
                          size_t cap);

#ifdef __cplusplus
}
#endif

#endif
