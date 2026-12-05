/* rd_glow_rows.h: the glow's paste onto SCENE over the rows its glow can
 * reach (rd_glow_rows.c; docs/port/RENDER_PERF_3.md, "The glow's paste over
 * its rows").
 *
 * What the glow draws in a lamps picture (rd_glow_light.c's LAMPS plan, the
 * opening's lamps on the Pixel 4 XL at 3042 x 1440): the lamps into WORK2
 * (cleared to (0, 0, 0, 0)), WORK2 reduced into WORK0 (408 x 128), the blur
 * pairs on WORK0 (by the glow blur's two passes, rd_glow_blur.c), the eye
 * blur WORK0 -> WORK3 (no blend: WORK3 written whole), then the paste of
 * WORK3 over the whole of SCENE (FIX 128, a premultiplied add): a pass that
 * loads and stores SCENE's colour whole (17.52 MB each way) for a glow that
 * lies in the rows around the lamps (the top 40 to 50 % on those pictures).
 *
 * What.  The paste's pass is given a render area (rd_pass_area.c: the rows
 * of SCENE whose paste can add anything, tile-aligned, every column) where
 * the pass area is on (the tile-based classes under Vulkan); the RHI cuts
 * the paste's scissor to it, so the rows outside are neither drawn, loaded
 * nor stored.
 *
 * The bound, on the CPU, before the paste is drawn, from the commands alone
 * (no texture read back):
 *   WORK2  every row outside the lamps' rows (rd__lamps_lit_rows: the union
 *          of the lamps' screen boxes) holds (0, 0, 0, 0);
 *   WORK0  the reduction (no blend, over the whole of WORK0, RGB 0 from RGB
 *          0: the light plan's form) writes a row from the WORK2 rows of its
 *          footprint: the sprite's UV rows over the row, one GS texel more
 *          on each side (the above-1x box and the GS bilinear read inside
 *          it), in texels one more;
 *   blur   the glow blur's down pass reads, for each WORK0 row, the WORK1
 *          rows of its taps (rd_glow_blur.c's table as uploaded: each tap a
 *          hardware-bilinear sample at the row's centre plus its offset, so
 *          the two rows around it, with 1/64 of slack for the sampler's
 *          sub-texel steps; where WORK0's and WORK1's heights are powers of
 *          two every row coordinate is exact in float (the offsets are in
 *          1/256), so no slack and the second row only where the point's
 *          fraction is not 0: a carry of the sampler's rounding reads the
 *          next row at weight 1 and the one after at 0), and the across
 *          pass keeps rows apart; a tap
 *          outside WORK0's rows makes its row lit (WORK1's rows there are
 *          not the chain's);
 *   WORK3  the eye blur (no blend, over the whole of WORK3) as the
 *          reduction, from WORK0's rows;
 *   SCENE  the paste (RGB 0 from RGB 0, a blend that keeps Cd at Cs 0: the
 *          light plan's form) as the reduction, from WORK3's rows, SCENE's
 *          texel rows widened by one on each side.
 * A tap past a source's edge reads its edge row under CLAMP; under REPEAT
 * (fx_axis: wrapped on the period max(1, round(TEX0 height * scale)), then
 * clamped to the source's rows; the opening's reduction reads WORK2's 1440
 * rows under a period of 1646) the same where the window stays inside one
 * period, else the source is taken as lit whole.  Outside the bound every tap of the
 * paste reads RGB 0, so its add is 0 and SCENE's RGB is as it was.  The
 * paste also writes SCENE's alpha (As | FBA) at every texel; under the
 * LAMPS plan no command reads SCENE's alpha after the paste (rd_glow_light.c's
 * scan: PH_AFTER refuses a read before a whole rewrite) and the next frame's
 * list 0 clears SCENE, so the alpha left outside the area is never read.
 * Exact: the picture, every target's RGB and every other target's alpha the
 * same bytes; SCENE's alpha at the frame's end differs outside the area
 * (the pass dumps: list 3's alpha kept where the whole paste writes 0).
 *
 * Refused (the paste's pass whole, counted by reason): the switch off; not
 * a LAMPS picture, or WORK2's rows not known (rd__lamps_lit_rows); the
 * reduction, eye blur or paste not walked in this replay or of another form
 * (a scale on WORK0 or WORK3, a rect that does not cover its target's rows,
 * an empty UV); the glow blur not drawing the chain (the pairs as recorded);
 * the paste deferred or a crack fill landing in its pass; the bound every
 * row; the pass's other draws reaching every tile row (list 11's dim or
 * fade drawn in the paste's pass: the pass area's union).  Counted once a
 * replay when the paste's pass begins (rd__glow_rows_begun).
 *
 * Defaults: on (RD_GLOW_ROWS_DEFAULT 1) wherever the pass area is on, off
 * for a start after a lost one (ICO_LOSS_ROW).  ICO_RD_GLOW_ROWS=0|1|sabotage
 * (the tests' word, no config key): sabotage drops the first half of the bound's rows
 * of SCENE, so a lit picture must change.  The rc bench's pair
 * (RD_BENCH_S_GLOW_ROWS_ON / _OFF, the glow family) counts the pastes it
 * turned in RdPerfRecord.rowReplaced. */
#ifndef PORT_RENDER_RD_GLOW_ROWS_H
#define PORT_RENDER_RD_GLOW_ROWS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct Replay;
struct RdFrame;
struct RdCmd;
struct RdTargetRec;

#define RD_GLOW_ROWS_DEFAULT 1 /* on in a release too (exact by construction) */

/* the most rows a work buffer of the chain may have (WORK0 at 60:9 is 128;
   the glow blur's own cap) */
#define RD_GLOW_ROWS_MAXN 2048

/* why a paste's pass was kept whole (the 10 s line, --stats) */
enum {
    RD_GROWS_WHY_NONE = 0,
    RD_GROWS_WHY_OFF,   /* off, the bench, the loss ladder, the pass area off */
    RD_GROWS_WHY_PLAN,  /* not a LAMPS picture, or WORK2's rows not known */
    RD_GROWS_WHY_FORM,  /* the reduction, eye blur or paste not walked or of another form */
    RD_GROWS_WHY_BLUR,  /* the blur pairs not drawn by the glow blur */
    RD_GROWS_WHY_LATE,  /* the paste deferred, or a fill landing in its pass */
    RD_GROWS_WHY_WHOLE, /* the bound holds every row */
    RD_GROWS_WHY_PASS,  /* the pass's other draws (or its size) kept it whole */
    RD_GROWS_WHY_COUNT
};

/* One sprite's rows: its rect's rows in its target's GS pixels (y0 < y1)
 * and its UVs' rows in its source's GS texels (v0, v1), the source's rows
 * in texels (n) and its texels a GS row (s: 1 for a work buffer), CLAMP
 * (true) or REPEAT on T; per: REPEAT's period in source texels (fx_axis's
 * lsz, max(1, round(TEX0 height * s)): doBlurSpriteDraw's blurAux1), the
 * coordinate then clamped to the n rows; 0 where not known (REPEAT reaching
 * nothing past row 0 or n - 1 only) */
typedef struct RdGlowRowsMap {
    double y0, y1, v0, v1;
    uint32_t n;
    double s;
    bool clamp;
    uint32_t per;
} RdGlowRowsMap;

/* The bound's inputs (pure: rd_glow_rows_test.c) */
typedef struct RdGlowRowsIn {
    uint32_t litY0, litY1; /* WORK2's lit texel rows [litY0, litY1) */
    RdGlowRowsMap red;     /* WORK2 -> WORK0 (n, s: WORK2's) */
    uint32_t h0;           /* WORK0's rows (texels, scale 1) */
    uint32_t taps;         /* taps a row in off and w (0: no blur between) */
    const float *off, *w;  /* h0 * taps: the down pass's offsets and weights */
    bool exact;            /* the blur's sources' heights powers of two: every row
                               coordinate exact in float (no sub-texel slack) */
    RdGlowRowsMap eye;     /* WORK0 -> WORK3 (n: h0, s 1) */
    uint32_t h3;           /* WORK3's rows */
    RdGlowRowsMap paste;   /* WORK3 -> SCENE (n: h3, s 1) */
    uint32_t th;           /* SCENE's texel rows */
    double sy;             /* SCENE's texels a GS row */
    bool tight;            /* the tests' sabotage twin: every window one source texel
                               narrower, no row of slack (a bound too small) */
} RdGlowRowsIn;

/* The rows of a target written by a sprite of map m (dest rows d of n
 * texels, ds texels a GS row) whose source rows are lit in src (m->n
 * rows), the window slack GS texels wider each side (1; 0 the tests'
 * twin): out[r] true where row r may hold a non-zero RGB; false where the
 * map cannot be read (an empty or inverted rect, a source row count 0) */
bool rd__glow_rows_map(const RdGlowRowsMap *m, const uint8_t *src, uint8_t *out, uint32_t n,
                       double ds, double slack);
/* the bound: SCENE's texel rows [*y0, *y1) the paste can change (empty when
   *y0 == *y1); RD_GROWS_WHY_NONE, or FORM / WHOLE.  sabotage: the first
   half of the bound's rows dropped (the tests) */
int rd__glow_rows_bound(const RdGlowRowsIn *in, bool sabotage, uint32_t *y0, uint32_t *y1);
const char *rd__glow_rows_why_text(int why);

/* ICO_RD_GLOW_ROWS: -1 unset, 0, 1, 2 sabotage */
int rd__glow_rows_env(void);
/* asked (the default, the word, the bench's force) and not after a loss */
bool rd__glow_rows_on(void);
/* the bench: 0 off, 1 on, -1 back */
void rd__glow_rows_force(int v);

/* the walk: rd_glow_light.c rd__glow_light_sprite (every post sprite, the
   reduction, the eye blur and the paste noted with their state) and
   rd_glow_blur.c (the chain drawn by the two passes: its table) */
void rd__glow_rows_sprite(const struct Replay *r, const struct RdFrame *f, const struct RdCmd *c);
void rd__glow_rows_blur(const uint8_t *table, uint32_t tw, uint32_t axisRow, uint32_t h0,
                        uint32_t th0, uint32_t th1);

/* rd_pass_area.c: the paste (a FLARE sprite onto a target with its own
   depth) walked at ordinal ord begins or joins a pass on tc: true with the
   texel box it can change (every column, the bound's rows), counted; false
   when it is not this replay's paste or the bound is refused (counted) */
bool rd__glow_rows_area(uint32_t ord, const struct RdTargetRec *tc, int32_t *y0, uint32_t *h);
/* the paste's pass begun (rd_pass_area.c rd__pass_area_begin): took, its area
   the bound's; counts and logs this replay's paste once (a bound the pass
   could not take, its other draws reaching every tile row: "its pass") */
void rd__glow_rows_begun(uint32_t ord, bool took);

void rd__glow_rows_init(void);
void rd__glow_rows_line(void);
void rd__glow_rows_text(char *out, size_t size);
void rd__glow_rows_counts(uint64_t *taken, uint64_t *kept, uint64_t *rowsKept, uint64_t *rowsAll);

#ifdef __cplusplus
}
#endif

#endif
