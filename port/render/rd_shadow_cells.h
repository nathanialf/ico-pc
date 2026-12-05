/* rd_shadow_cells.h: the shadow composites over a mask of cells
 * (port/render/rd_shadow_cells.c; docs/port/RENDER_PERF_3.md "The shadow
 * composites over a mask of cells").
 *
 * What.  On DATE's snapshot path the shadow's three composites are sprites
 * over the volumes' rectangles (rd_shadow_rects.c), and of the fragments
 * they rasterise most fail the composite's alpha test (the level's taps
 * read alpha 0 there).  Once a replay, before the composites' pass, a small
 * pass per level writes its mask (maskDraw: shadow_tile_mask_ps into
 * ceil(level / B) texels, texel j 1 where a level texel of [j B - R,
 * j B + B - 1 + R] on each axis, wrapped, holds alpha above 0;
 * rd_shadow_cells_mask_shape picks B and R from the level and the grid).
 * Each rectangle's draw of a composite is then one instanced draw of a grid
 * of cells (RD_SHADOW_CELLS_COLS x _ROWS over the rectangle) by a vertex
 * twin of the sprite's (shadow_cells_vs): a cell's corners are the sprite's
 * vertex at those places, and a cell whose window of level texels (every
 * bilinear tap of its pixels, RD_SHADOW_CELLS_MARGIN texels wider) the
 * mask finds empty in four fixed Loads has its corners at one point, so
 * nothing of it is rasterised.  No loop and no read of the level in the
 * vertex stage.  The fragment entry, blend, DATE read and scissor (the
 * rectangle) are the composite's own.
 *
 * Not exact by construction.  A collapsed cell: every texel its window
 * holds is in the two mask texels' reach on each axis (shadow_cells.hlsl's
 * header), all alpha 0: every tap reads alpha 0, As is 0 after MODULATE,
 * the composite's GREATER 0 test discards and AFAIL KEEP writes nothing.  A
 * window the mask cannot cover in two texels an axis is live.  A live cell:
 * the composite's own fragment entry, but its UV is the sprite corners' UV
 * taken in proportion to the cell's corners and interpolated over the
 * cell, which can round otherwise than the sprite's interpolation.  The
 * start-up self-test measures it on each device (the shadow tiles' frame
 * drawn both ways and once by a constant colour over the live cells, SCENE
 * read back each time): equal bytes, exact on this device; no byte more
 * than RD_SHADOW_CELLS_LEVELS levels apart and no pixel changed outside the
 * live cells, passed with the counts logged; otherwise off for the run.
 * Where.  A boxed composite on DATE's snapshot path (rd_snap_tile.c
 * rd__snap_tile_prepare notes it where the snap tiles do not take it), its
 * run one sprite of six vertices in one pass, the shadow composites'
 * straight-line case (RD_SSTR_DATE_GT), single-sampled, its level's mask
 * drawn this replay (no pass on the composite's target open at the first
 * composite), the twin's module made.  Off in every build
 * (RD_SHADOW_CELLS_DEFAULT: no device has priced it) and after a lost start
 * (ICO_LOSS_ROW).  ICO_RD_SHADOW_CELLS=0|1|sabotage (tests only: no
 * setting, no config key); sabotage inverts each cell's verdict (live cells
 * collapsed: the self-test's bytes differ).  The rc bench's two rows force
 * it on and off (rd__shadow_cells_force). */
#ifndef ICO_RD_SHADOW_CELLS_H
#define ICO_RD_SHADOW_CELLS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct Replay;
struct DrawSetup;
struct ScreenRun;
struct RdPipeKeyInt;

/* off in every build: no device has priced the mask form (the loop form
   before it cost 5 to 30 ms a picture on the Adreno 640, rc24 rows) */
#define RD_SHADOW_CELLS_DEFAULT 0

/* the grid over each rectangle */
#define RD_SHADOW_CELLS_COLS 32u
#define RD_SHADOW_CELLS_ROWS 16u
/* level texels the cell's window is widened by each side */
#define RD_SHADOW_CELLS_MARGIN 1
/* the self-test's bound: where SCENE's bytes differ, no byte by more than
 * this many levels (and no pixel changed outside the live cells) */
#define RD_SHADOW_CELLS_LEVELS 1

#define RD_SHADOW_CELLS_VS_NAME "shadow_cells_vs"

/* why a noted composite was drawn as before (the 10 s line, --stats) */
enum {
    RD_SCELL_WHY_NONE = 0, /* over its cells */
    RD_SCELL_WHY_OFF,      /* ICO_RD_SHADOW_CELLS=0, a release's default, the ladder, the bench */
    RD_SCELL_WHY_TEST,     /* its self-test has not passed */
    RD_SCELL_WHY_FORM,     /* not six staged sprite vertices (a joined run, STQ vertices) */
    RD_SCELL_WHY_PIPE,     /* the twin's module or pipeline not made */
    RD_SCELL_WHY_UNMET,    /* noted, but its command opened no run of its own (a split draw) */
    RD_SCELL_WHY_PASSES,   /* the two-pass fallback */
    RD_SCELL_WHY_MSAA,     /* the MSAA epoch */
    RD_SCELL_WHY_CASE,     /* not sprite_straight's DATE GT case (its DrawCB's words) */
    RD_SCELL_WHY_SPRITE,   /* its vertices not one axis-aligned box with per-corner UV */
    RD_SCELL_WHY_LEVEL,    /* its texture not a shadow level */
    RD_SCELL_WHY_MASK,     /* its level's mask not drawn this replay */
    RD_SCELL_WHY_COUNT
};

const char *rd__shadow_cells_why_text(int why);
/* ICO_RD_SHADOW_CELLS's word: -1 none, 0, 1, 2 sabotage (NULL: the
 * environment's, read once) */
int rd__shadow_cells_env(const char *env);
bool rd__shadow_cells_asked(void);
bool rd__shadow_cells_on(void);
/* the rc bench's variant: -1 none, 0 off, 1 on (past the self-test) */
void rd__shadow_cells_force(int v);
/* the rc bench's rows offered: the twin's and the mask's modules made */
bool rd__shadow_cells_offer(void);
/* 0 not run, 1 passed, 2 failed or not run with a reason; *words its words */
int rd__shadow_cells_test_state(const char **words);

/* shadow_cells.hlsl's arithmetic in C (the tests): edge k of n over
 * [lo, hi]; the UV at place g between corners a (UV ua) and b (ub); the
 * window [*w0, *w1] of level texels the taps of UVs between u0 and u1 read,
 * m texels wider, clamped to [0, size - 1] where the axis clamps, unwrapped
 * where it repeats (rep; rd_shadow_cells_texel wraps each texel) */
uint32_t rd_shadow_cells_edge(uint32_t lo, uint32_t hi, uint32_t k, uint32_t n);
float rd_shadow_cells_uv(uint32_t g, uint32_t a, uint32_t b, float ua, float ub);
void rd_shadow_cells_window(float u0, float u1, int m, int size, bool rep, int *w0, int *w1);
int rd_shadow_cells_texel(int i, int size);
/* the exact cell test (the tests' reference) on a level's alpha bytes (lw x
 * lh, row major): cell (cx, cy) of cols x rows over [lx, hx] x [ly, hy] of a
 * sprite from (ax, ay) UV (ua, va) to (bx, by) UV (ub, vb), margin m: true
 * where a texel of its window holds alpha above 0; rep bit 0 where s
 * repeats, bit 1 where t does (else the axis clamps) */
bool rd_shadow_cells_live(const uint8_t *alpha, int lw, int lh, uint32_t cols, uint32_t rows,
                          uint32_t cx, uint32_t cy, const uint32_t area[4],
                          const uint32_t sprite[4], const float uv[4], int m, unsigned rep);
/* the mask's B (level texels a mask texel) and R (its reach each side) for
 * a level of lw x lh texels under a grid of cols x rows (both at most 15) */
void rd_shadow_cells_mask_shape(uint32_t lw, uint32_t lh, uint32_t cols, uint32_t rows, uint32_t *b,
                                uint32_t *r);
/* shadow_tile_mask_ps with both axes wrapped, in C: mask (ceil(lw / b) x
 * ceil(lh / b) bytes, 1 or 0) of the level's alpha bytes */
void rd_shadow_cells_mask_build(const uint8_t *alpha, int lw, int lh, int b, int r, uint8_t *mask);
/* shadow_cells_vs's verdict in C: the cell (the arguments as
 * rd_shadow_cells_live's) live by the level's mask of B bk and R rc */
bool rd_shadow_cells_mask_live(const uint8_t *mask, int lw, int lh, int bk, int rc, uint32_t cols,
                               uint32_t rows, uint32_t cx, uint32_t cy, const uint32_t area[4],
                               const uint32_t sprite[4], const float uv[4], int m, unsigned rep);

/* the start-up set (rd_pipeline.c enumerateAll, last): where asked, the
 * twin (vs RD_VS_SHADOW_CELLS) of every single-sampled dual-source key of
 * the composites' entries in out[0, n) (sprite_straight_date_gt_ps,
 * sprite_comp_ps), so no composite makes its pipeline in play */
uint32_t rd__shadow_cells_keys(struct RdPipeKeyInt *out, uint32_t max, uint32_t n);
/* rd_core.c rd_shutdown, before the device goes: the masks' textures freed */
void rd__shadow_cells_shutdown(void);
/* rd_snap_tile.c rd__snap_tile_prepare: a boxed composite on the snapshot
 * path the snap tiles do not take, noted with its target's map; the
 * levels' masks drawn at the first one a replay (outside any pass) */
void rd__shadow_cells_note(struct Replay *r, const struct DrawSetup *ds);
/* rd_replay.c runDraws: the run drawn over its cells (true), else nothing
 * done (the caller draws it as before); vx the run's staged vertices */
bool rd__shadow_cells_run(const struct ScreenRun *q, const void *vx);

/* rd_start_checks.c RD_CHECK_SHADOW_CELLS: true when passed or not asked */
bool rd__shadow_cells_selftest(void);
/* one frame of the self-test (rd_shadow_tile.c's frame, its variant);
 * words its verdict */
bool rd__shadow_cells_selftest_variant(int variant, char *words, size_t size);

/* the lines: the 10 s block's (rd_lamps.c), the --stats words */
void rd__shadow_cells_line(void);
void rd__shadow_cells_text(char *out, size_t size);
/* the run's counts (the tests): composites over cells, drawn as before,
 * cells issued, mask passes made */
void rd__shadow_cells_counts(uint64_t *taken, uint64_t *kept, uint64_t *cells, uint64_t *masks);

#ifdef __cplusplus
}
#endif

#endif
