/* rd_shadow_cells.h: the shadow composites over their live cells
 * (port/render/rd_shadow_cells.c; docs/port/RENDER_PERF_2.md "The shadow
 * composites over their live cells").
 *
 * What.  On DATE's snapshot path the shadow's three composites are sprites
 * over the volumes' rectangles (rd_shadow_rects.c), and of the fragments
 * they rasterise most fail the composite's alpha test (the level's taps
 * read alpha 0 there).  Here each rectangle's draw of a composite is one
 * instanced draw of a grid of cells (RD_SHADOW_CELLS_COLS x _ROWS over the
 * rectangle) by a vertex twin of the sprite's (shadow_cells_vs): a cell's
 * corners are the sprite's vertex at those places, and a cell where no
 * bilinear tap of any of its pixels, widened by RD_SHADOW_CELLS_MARGIN level
 * texels, reaches a level texel with alpha above 0 has its corners at one
 * point, so nothing of it is rasterised.  The fragment entry, blend, DATE
 * read and scissor (the rectangle) are the composite's own.
 *
 * Not exact by construction.  A collapsed cell: every tap of every pixel
 * reads alpha 0, the filtered alpha is 0, As is 0 after MODULATE, the
 * composite's GREATER 0 test discards and AFAIL KEEP writes nothing; so
 * leaving it out writes the same nothing.  The test reads the level itself
 * (no mask), over the UVs at the cell's edges (the map is affine, so every
 * pixel centre of the cell lies between them) one texel wider each side,
 * and takes a window wider than RD_SHADOW_CELLS_CAP texels live unread.  A
 * live cell: the composite's own fragment entry, but its UV is the sprite
 * corners' UV taken in proportion to the cell's corners and interpolated
 * over the cell, which can round otherwise than the sprite's interpolation,
 * so a bilinear tap's weight can differ.  The start-up self-test measures
 * it on each device (the shadow tiles' frame drawn both ways and once by a
 * constant colour over the live cells, SCENE read back each time): equal
 * bytes, exact on this device; no byte more than RD_SHADOW_CELLS_LEVELS
 * levels apart and no pixel changed outside the live cells, on (a release
 * candidate's, the counts logged); otherwise off for the run.  A reversible
 * item, not an exact cut: on in a release candidate, off in a release until
 * the owner rules.
 * Where.  A boxed composite on DATE's snapshot path (rd_snap_tile.c
 * rd__snap_tile_prepare notes it where the snap tiles do not take it), its
 * run one sprite of six vertices in one pass, the shadow composites'
 * straight-line case (RD_SSTR_DATE_GT), both axes clamped, single-sampled,
 * the twin's module made.  On in a release candidate where its self-test
 * passed (RD_SHADOW_CELLS_DEFAULT), off in a release until ruled and after a
 * lost start (ICO_LOSS_ROW).  ICO_RD_SHADOW_CELLS=0|1|sabotage (tests only:
 * no setting, no config key); sabotage tests each cell half the grid away
 * (live cells collapsed: the self-test's bytes differ).  The rc bench's rows
 * force it off and on and draw it at 16x8 (rd__shadow_cells_force,
 * rd__shadow_cells_grid). */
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

#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
#define RD_SHADOW_CELLS_DEFAULT 1 /* a release candidate's default, behind its self-test */
#else
#define RD_SHADOW_CELLS_DEFAULT 0 /* off in a release until ruled */
#endif

/* the grid over each rectangle (the bench's other grid 16x8) */
#define RD_SHADOW_CELLS_COLS 32u
#define RD_SHADOW_CELLS_ROWS 16u
/* level texels the cell's window is widened by each side */
#define RD_SHADOW_CELLS_MARGIN 1
/* a window wider than this many texels on an axis is taken live unread
 * (shadow_cells.hlsl SC_CAP) */
#define RD_SHADOW_CELLS_CAP 48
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
/* the rc bench's grid: 0, 0 the default */
void rd__shadow_cells_grid(uint32_t cols, uint32_t rows);
/* rd_replay.c's texture layout (group 2): the vertex stage's bit for t1
 * where the cells are asked (their vertex shader reads the level), else 0;
 * the cells are taken only where it was given */
uint32_t rd__shadow_cells_t1_vs(void);
/* the rc bench's rows offered: the twin's module made, t1 seen by it */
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
/* the cell test of shadow_cells_vs on a level's alpha bytes (lw x lh, row
 * major): cell (cx, cy) of cols x rows over [lx, hx] x [ly, hy] of a sprite
 * from (ax, ay) UV (ua, va) to (bx, by) UV (ub, vb), margin m; rep bit 0
 * where s repeats, bit 1 where t does (else the axis clamps) */
bool rd_shadow_cells_live(const uint8_t *alpha, int lw, int lh, uint32_t cols, uint32_t rows,
                          uint32_t cx, uint32_t cy, const uint32_t area[4],
                          const uint32_t sprite[4], const float uv[4], int m, unsigned rep);

/* the start-up set (rd_pipeline.c enumerateAll, last): where asked, the
 * twin (vs RD_VS_SHADOW_CELLS) of every single-sampled dual-source key of
 * the composites' entries in out[0, n) (sprite_straight_date_gt_ps,
 * sprite_comp_ps), so no composite makes its pipeline in play */
uint32_t rd__shadow_cells_keys(struct RdPipeKeyInt *out, uint32_t max, uint32_t n);
/* rd_snap_tile.c rd__snap_tile_prepare: a boxed composite on the snapshot
 * path the snap tiles do not take, noted with its target's map */
void rd__shadow_cells_note(const struct Replay *r, const struct DrawSetup *ds);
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
 * cells issued */
void rd__shadow_cells_counts(uint64_t *taken, uint64_t *kept, uint64_t *cells);

#ifdef __cplusplus
}
#endif

#endif
