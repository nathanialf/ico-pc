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
 * and through the native draw, reads every texel of each cell's interior
 * back (rd__blend_round_read) and judges each replay's arithmetic against
 * the exact value v = (Cs - Cd) As / 128 + Cd:
 *   down            every sample floor(v) (the GS's);
 *   to nearest      every sample within half a level of v (an exact half
 *                   either way);
 *   within a level  every sample floor(v) or the level above;
 *   otherwise       a sample further.
 *
 * The same at every size.  A cell is a constant colour: its corners carry
 * one colour and one alpha, and the VU pixel shader rounds the interpolated
 * colour to whole levels (vu_common.hlsli vu_col_int, floor(c + 0.5)), so an
 * interpolated 199.9999 is 200 at every texel; the blend's inputs are then
 * the same at every texel, and so is its result.  The read takes every
 * texel whose centre lies in the cell's interior box (RD_BLEND_ROUND_READ
 * GS pixels each side of its centre, the edges and their coverage left out)
 * at the target's scale, and a cell whose texels are not all one colour is
 * not judged ("not measured", below): the class is a function of the
 * cell's one colour, not of where a texel lands, so a device classifies the
 * same at every internal resolution, preset and aspect
 * (rd_native_round_test case s reads synthetic targets of several sizes).
 *
 * The bounds.  Each order case's bound is computed with each lerp of a
 * replay taking any value its kind allows or the GS's floor (a replay can
 * blend some draws in a shader, floored, and others in the fixed-function
 * blend: the fused draw's kick and cut need not round alike), every input
 * colour of the native draw within RD_BLEND_ROUND_APART levels of the
 * reference's (the gate's levels: the colour and STQ a level apart through
 * the texture function's modulate), over every texel channel of the kick and
 * of the cut triangle apart (the two triangles sample other texels).  The
 * blend order case: 48 where the native draw rounds down, 49 to nearest, 50
 * within a level (and against a reference within a level); the order case
 * 192 or 193.  rd__blend_round_bounds holds each case to the larger of that
 * and the GS arithmetic's own bound (rd_native.h: 48 and 192, the check's
 * bounds before the measure), so the measure only widens what passes: a
 * rounding not measured, or otherwise, is held to the GS arithmetic's
 * bounds and the check judges as it did without the measure, the class
 * logged.  A real blend-order fault measures far past 50: the kick blended
 * over the cut (the order reversed) at least 54 in every kind, the kick
 * unblended 189, the cut unblended 178, a kick at twice its As 94
 * (rd_native_round_test case m: the least each can measure, every kind
 * pair, every input apart); a kick not drawn at all differs by nothing and
 * fails the check's "did not differ" rule.
 *
 * The tests' ICO_RD_NATIVE_ROUND_FAKE=<kind> or <reference kind>,<native
 * kind> (down, nearest, level, other) replaces the samples read back with
 * the values the kind gives (nearest: an exact half up; level: the level
 * above wherever v is not whole; other: down with one sample a level under),
 * and ICO_RD_NATIVE_ROUND_FAKE=unread treats the read as failed (a device
 * whose rounding cannot be measured), so a fake device of each runs on any
 * device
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

/* the cells' place: each RD_BLEND_ROUND_HALF GS pixels each side of its
   centre (rd__blend_round_cell_x, RD_BLEND_ROUND_CELL_Y), in a row across
   the target's middle; the read's box RD_BLEND_ROUND_READ each side */
#define RD_BLEND_ROUND_HALF 8.0f
#define RD_BLEND_ROUND_READ 6.0f
#define RD_BLEND_ROUND_CELL_Y 2048.0f
float rd__blend_round_cell_x(int i);

/* the levels the native draw's input colours may lie from the reference's
   (rd_native.h RD_NATIVE_GATE_LEVELS: rd_native_round_test holds them
   equal) */
#define RD_BLEND_ROUND_APART 2u

/* the read of one replay's cells */
typedef struct RdBlendRoundRead {
    uint32_t texels; /* read, every cell */
    int badCell;     /* the first cell whose texels differ, else -1 */
    bool empty;      /* that cell's box holds no texel */
    uint32_t badX, badY;
    uint8_t first[3], other[3]; /* its first texel's RGB and the differing one's */
} RdBlendRoundRead;

/* the cells' RGB from an RGBA8 picture of tw x th texels (row tw * 4
   bytes) of a target of w x h GS pixels whose origin is GS (2048 - w / 2,
   2048 - h / 2) (RD_TARGET_OFFSET): every texel whose centre lies in a
   cell's read box; out[3 cell + channel]; false where a cell's texels are
   not all one colour (info names it) or the box holds no texel */
bool rd__blend_round_read(const uint8_t *px, uint32_t tw, uint32_t th, uint32_t w, uint32_t h,
                          uint8_t *out, RdBlendRoundRead *info);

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
   into ref and nat), 2 "unread" (the read treated as failed: a device
   whose rounding cannot be measured), -1 a word it does not know
   (untouched) */
int rd__blend_round_fake_env(RdBlendRound *ref, RdBlendRound *nat);

/* the lerp (C - D) As / 128 + D's values under kind: lo..hi (one or two);
   false for RD_BLEND_ROUND_OTHER */
bool rd__blend_round_lerp(RdBlendRound kind, int32_t c, int32_t d, int32_t as, int32_t *lo,
                          int32_t *hi);

/* the lerp's values under kind or the GS's floor (a replay's shader
   blend): lo..hi; false for RD_BLEND_ROUND_OTHER */
bool rd__blend_round_lerp_or_floor(RdBlendRound kind, int32_t c, int32_t d, int32_t as, int32_t *lo,
                                   int32_t *hi);

/* rd_native.h rd__native_lerp_blend_order_worst in the measured
   arithmetic: the kick K = min(255, Ct kv >> 7) blended over b and the cut
   C = min(255, Ct' cv >> 7) over that in the native draw's kind nat,
   against C over b in the reference's kind ref, each lerp any value of its
   kind or the GS's floor, the native draw's K and C each any colour within
   apart levels of the formula's, for every Ct and Ct' in ctLo..ctHi (one
   Ct where ctLo is ctHi); 0 where either kind is otherwise */
uint32_t rd__native_lerp_blend_order_worst_in(RdBlendRound ref, RdBlendRound nat, uint32_t apart,
                                              uint32_t ctLo, uint32_t ctHi, uint32_t kv,
                                              uint32_t cv, uint32_t as, uint32_t b);
/* rd__native_lerp_order_worst alike: the cut over the unblended kick in
   nat against over b in ref */
uint32_t rd__native_lerp_order_worst_in(RdBlendRound ref, RdBlendRound nat, uint32_t apart,
                                        uint32_t ctLo, uint32_t ctHi, uint32_t kv, uint32_t cv,
                                        uint32_t as, uint32_t b);

/* the bounds the check holds its two order cases to */
typedef struct RdBlendRoundBounds {
    bool read;                 /* the rounding read back and judged */
    bool measured;             /* and both replays a kind of the three */
    uint32_t gsBlend, gsOrder; /* the GS arithmetic's (rd_native.h) */
    uint32_t inBlend, inOrder; /* in the measured kinds (0 where not measured) */
    uint32_t blend, order;     /* held: the larger of the two */
} RdBlendRoundBounds;

/* the bounds: measured false (the rounding not measured) or either kind
   otherwise holds the GS arithmetic's gsBlend and gsOrder; else each the
   larger of it and the measured kinds' (RD_BLEND_ROUND_APART, the case's
   ctLo..ctHi, kv, cv, as, b) */
void rd__blend_round_bounds(bool measured, RdBlendRound ref, RdBlendRound nat, uint32_t gsBlend,
                            uint32_t gsOrder, uint32_t ctLo, uint32_t ctHi, uint32_t kv,
                            uint32_t cv, uint32_t as, uint32_t b, RdBlendRoundBounds *out);

/* the start-up line after the verdict: "the blend's rounding: the
   reference's replay to nearest, the native draw's within a level; the
   bounds held: the blend order case 50 (the GS arithmetic's 48), the order
   case 193 (192); under the GS arithmetic's bounds alone the check would
   have passed" (each replay "not measured" where the rounding was not
   read) */
void rd__blend_round_bounds_text(const RdBlendRoundBounds *bd, RdBlendRound ref, RdBlendRound nat,
                                 bool gsPassed, char *out, size_t cap);

/* the measure's words: "the blend rounds to nearest in both replays (each:
   36 samples, 19 a level above the GS's floor, the exact halves 2 down and 3
   up)", or a replay apiece, or where one is otherwise its sample */
void rd__blend_round_text(const RdBlendRoundSide *ref, const RdBlendRoundSide *nat, char *out,
                          size_t cap);

/* the device's fixed-function blend as the native draw's check measured it
   (the reference's replay: the blend every draw takes today), kept for the
   units that choose by it (rd_comp_three.c, its one draw's bias): noted by
   rd_native_selftest.c after the measure, measured false where it was not
   read (the check not run, skipped, or the cells not one colour) */
void rd__blend_round_device_note(bool measured, RdBlendRound kind);
/* true with *kind where measured */
bool rd__blend_round_device(RdBlendRound *kind);

#ifdef __cplusplus
}
#endif

#endif
