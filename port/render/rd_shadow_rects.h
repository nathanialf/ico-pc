/* rd_shadow_rects.h: the shadow count and composites drawn over a few
 * rectangles inside the volumes' box (port/render/rd_shadow_rects.c;
 * docs/port/WORK_BUFFERS.md "The shadows over the volumes' rectangles").
 *
 * What.  rd_shadow_box.c draws the count over one box (the volumes'
 * triangles clipped to the picture, RD_SB_COUNT_MARGIN wider) and each
 * composite over that box carried through the levels' sprites, a repeated
 * axis taking the hull of the box's copies.  Where the volumes are a few
 * casters apart, or a box reaches an edge under REPEAT, the box is most or
 * all of the picture while the casters' own boxes are a part of it.  Here
 * the same boxes are kept per triangle and per copy instead of as one hull:
 *   - the count: each volume triangle's clipped box (+ RD_SB_COUNT_MARGIN)
 *     marked on a grid of RD_SRECT_TILE x RD_SRECT_TILE GS-pixel tiles, the marked
 *     tiles as at most RD_SRECT_MAX disjoint bands (rd_srect_bands: runs of tile
 *     rows, or of tile columns, each one span, the fewer pixels by dynamic
 *     programming); the count's one draw is drawn once a band, scissored to
 *     it, in its pass (the pass still clears every texel to 0);
 *   - each level: each of its source's rectangles through the level's sprite
 *     (rd_sb_map_axis_n: the destination intervals of each copy of a repeated
 *     axis, not their hull), at most RD_SRECT_SET of them, else their hull; the
 *     level is drawn whole as before;
 *   - each composite: each of its level's rectangles through the composite's
 *     sprite, marked on the destination's tiles, as at most RD_SRECT_MAX
 *     disjoint bands, in texels (rd_srect_texels); the composite's run is drawn
 *     once a band with its scissor (the same vertices, pipeline and bindings),
 *     the two-pass fallback's alpha pass likewise after its colour pass.
 * No new pass, no new shader, no instancing, no readback: a draw becomes at
 * most RD_SRECT_MAX scissored draws of the same vertices.
 *
 * Exact.  rd_shadow_box.c's argument holds rectangle by rectangle: a count
 * texel outside every triangle's clipped box (+ the margin) reads only
 * stencil the reset cleared, so it is (0, 0, 0, 0), which the pass's clear
 * writes; a level texel whose bilinear taps all lie outside every source
 * rectangle's copies (+ RD_SB_TEX_MARGIN) is (0, 0, 0, 0); a composite pixel
 * likewise reads alpha 0 only, fails its alpha test and keeps the destination
 * (AFAIL KEEP; no Z write), whatever DATE or the snapshot hold.  The bands
 * cover every marked tile, so every pixel that may differ from the
 * destination; disjoint, so no pixel is drawn twice (a blended composite
 * drawn twice would not be the same bytes).  In texels (rd_srect_texels) an
 * edge two bands share is split at the texels' centres (each texel in
 * exactly one band); an edge no band shares rounds outward as
 * rd__gs_rect_texels does, so the union is never less than the box's own
 * texels over the same pixels.  Each rectangle is cut to the draw's scissor.
 *
 * Where.  Every backend; the count by the one draw at a scale of 1 or more
 * (not the seven draws, not the full-size count above 1x) and the composites
 * rd_shadow_box.c boxes, on the snapshot or the stencil path, drawn as a run
 * (not the shadow tiles' or the snapshot tiles' forms, not a draw split into
 * its AFAIL passes).  On in a release and a release candidate alike where
 * its start-up self-test passed (RD_SHADOW_RECTS_DEFAULT; the owner's ruling
 * for lamps of 2026-12-12); off after a lost start (ICO_LOSS_ROW).
 * ICO_RD_SHADOW_RECTS=0|1|sabotage (tests only: no setting, no config key);
 * the rc bench's row draws the box (rd__shadow_rects_force).
 *
 * The self-test (rd__shadow_rects_selftest, rd_start_checks.c
 * RD_CHECK_SHADOW_RECTS, appended last): rd_shadow_tile.c's frame with two
 * casters at opposite corners (variant 1: the count, SHADOW0, one composite
 * under DATE) at SCENE's size, replayed with the rectangles off and on, MSAA
 * held off; SCENE read back whole and compared byte for byte; the on replay
 * must have drawn the count and the composite over rectangles covering fewer
 * texels than their box.  Sabotage: each composite's largest rectangle left
 * out (a caster's shadow lost: the bytes differ, the self-test refuses).
 * It makes nothing on the device. */
#ifndef ICO_RD_SHADOW_RECTS_H
#define ICO_RD_SHADOW_RECTS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_shadow_box.h"

#ifdef __cplusplus
extern "C" {
#endif

struct RdTargetRec;

#define RD_SHADOW_RECTS_DEFAULT 1 /* on in a release too, behind its start-up self-test */

#define RD_SRECT_MAX 8         /* rectangles (scissored draws) a count or composite */
#define RD_SRECT_SET 64        /* rectangles a level keeps (more: their hull) */
#define RD_SRECT_TILE 8        /* GS pixels a tile's side */
#define RD_SRECT_GRID_COLS 512 /* tiles across at most (4096 GS pixels) */
#define RD_SRECT_GRID_ROWS 256 /* tiles down at most (2048 GS pixels) */

/* ------------------------------------------------- the geometry (pure) */

/* a grid of RD_SRECT_TILE-pixel tiles over a w x h target (ok 0: too large) */
typedef struct RdSrectGrid {
    uint32_t w, h, cols, rows;
    uint8_t ok, any;
    uint64_t bits[RD_SRECT_GRID_ROWS][RD_SRECT_GRID_COLS / 64];
} RdSrectGrid;

void rd_srect_grid_init(RdSrectGrid *g, uint32_t w, uint32_t h);
/* every tile the box (inclusive pixels, clipped to the target) touches */
void rd_srect_grid_mark(RdSrectGrid *g, RdSbBox b);
bool rd_srect_grid_has(const RdSrectGrid *g, uint32_t col, uint32_t row);
/* the marked tiles as at most kmax (1..RD_SRECT_MAX) disjoint bands, inclusive
 * pixels clipped to the target, in order along the band axis: runs of tile
 * rows (*byRows) or of tile columns, each band the hull of its rows' (its
 * columns') marks, chosen for the fewest pixels; 0 when nothing is marked or
 * the grid is not ok */
unsigned rd_srect_bands(const RdSrectGrid *g, unsigned kmax, RdSbBox *out, bool *byRows);
/* the bands b[0..n) (rd_srect_bands' order and axis) of a w x h GS-pixel target
 * as texel rectangles of a tw x th texture of scale sx, sy and Full pixel crop
 * ox: an edge two consecutive bands share split at the texels' centres
 * (ceil(t - 0.5) of its texel position t), every other edge outward as
 * rd__gs_rect_texels; disjoint; the count written (a band with no texel left
 * out) */
unsigned rd_srect_texels(const RdSbBox *b, unsigned n, bool byRows, float sx, float sy, float ox,
                         uint32_t w, uint32_t h, uint32_t tw, uint32_t th, RhiRect *out);

/* ------------------------------------------------- the gate */

/* ICO_RD_SHADOW_RECTS's word: -1 none, 0, 1, 2 sabotage (NULL: the
 * environment's, read once) */
int rd__shadow_rects_env(const char *env);
bool rd__shadow_rects_asked(void);
/* asked (or forced), its self-test passed (or running its on arm) */
bool rd__shadow_rects_on(void);
/* the rc bench's variant: -1 none, 0 off, 1 on */
void rd__shadow_rects_force(int v);
/* 0 not run, 1 passed, 2 not (failed, or not run with a reason) */
int rd__shadow_rects_test_state(const char **words);

/* ------------------------------------- the replay (rd_shadow_box.c) */

/* a count begins (rd__shadow_box_reset) */
void rd__shadow_rects_reset(void);
/* a volume triangle's count box (rd_sb_count_box of its clipped extent) on
 * the w x h count target */
void rd__shadow_rects_tri(RdSbBox b, uint32_t w, uint32_t h);
/* the count's box is drawn (rd__shadow_box_count_area): its bands, cut to
 * the box, kept for the draw and as the count target's rectangles; the
 * count returned (0: the box alone) */
unsigned rd__shadow_rects_count_set(RdSbBox box, uint32_t w, uint32_t h);
/* rd_shadow_one.c: the count's draw's scissors (count target pixels), the
 * count (0: the box); _count_drawn once it drew over them (counted) */
unsigned rd__shadow_rects_count_scissors(RhiRect *out);
void rd__shadow_rects_count_drawn(unsigned n);
/* a target's rectangles as its producer at ordinal ord drew them this
 * replay (n 0: none known, the box alone) */
void rd__shadow_rects_made(uint32_t target, uint32_t ord, const RdSbBox *r, unsigned n);
unsigned rd__shadow_rects_find(uint32_t target, uint32_t ord, RdSbBox *out);
/* a level being drawn: its rectangles until rd__shadow_box_drawn keeps them */
void rd__shadow_rects_level_set(const RdSbBox *r, unsigned n);
unsigned rd__shadow_rects_level_get(RdSbBox *out);
/* a composite at the current ordinal: its level's rectangles mapped
 * (destination pixels, may overlap) and its box, on a w x h target: its
 * bands kept for doScreen */
void rd__shadow_rects_comp_set(const RdSbBox *mapped, unsigned n, RdSbBox box, uint32_t w,
                               uint32_t h);
/* rd_replay.c doScreen: the composite's scissors (texels of tc, each cut to
 * sc), the count (0: drawn over sc as before), counted */
unsigned rd__shadow_rects_comp_scissors(const struct RdTargetRec *tc, const RhiRect *sc,
                                        RhiRect *out);
/* rd_replay.c flushScreenRun: a run drawn over n rectangles */
void rd__shadow_rects_comp_drawn(unsigned n);

/* a boxed composite drawn over its box after all: why (the 10 s line) */
enum {
    RD_SRECT_WHY_NONE = 0, /* over its rectangles */
    RD_SRECT_WHY_OFF,      /* off, the bench's variant, a release, the loss ladder */
    RD_SRECT_WHY_TEST,     /* its self-test has not passed */
    RD_SRECT_WHY_SET,      /* no rectangles of its source this replay */
    RD_SRECT_WHY_FORM,     /* the tiles' forms, an AFAIL split, MSAA, a grid too large */
    RD_SRECT_WHY_COUNT
};

void rd__shadow_rects_whole(int why);

/* ------------------------------------- the self-test and the lines */

/* rd_start_checks.c RD_CHECK_SHADOW_RECTS: true when passed or not asked */
bool rd__shadow_rects_selftest(void);
/* one frame of the self-test (rd_shadow_tile.c's variant: 1 two casters at
 * opposite corners, 0 one in a corner, 2 none); words its verdict */
bool rd__shadow_rects_selftest_variant(int variant, char *words, size_t size);
/* the 10 s block's line (rd_lamps.c), the --stats words */
void rd__shadow_rects_line(void);
void rd__shadow_rects_text(char *out, size_t size);
/* the run's counts (the tests) */
void rd__shadow_rects_counts(uint64_t *counts, uint64_t *comps, uint64_t *rects, uint64_t *texels,
                             uint64_t *boxTexels);

#ifdef __cplusplus
}
#endif

#endif
