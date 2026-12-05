/* rd_glow_cells.h: the glow's paste over its live cells (docs/port/
 * RENDER_PERF_2.md, "The glow's paste over its live cells").
 *
 * In a LAMPS picture (rd_glow_light.c) the glow's paste adds WORK3 (408 x
 * 128 on the Pixel 4 XL) over the whole of SCENE, and on the lamps' worst
 * frame 96.65 % of its 4.38 M fragments change no byte: WORK3 is
 * (0, 0, 0, 0) outside the lamps' blur.  The paste's inside (the part
 * fx_paste_lean_ps or fx_paste_straight_ps draws under its scissor,
 * rd_glow_straight.c) is drawn here as a grid of cells by a vertex twin of
 * fx_rect_vs (glow_cells_vs, port/shaders/glow_cells.hlsl): a cell where
 * every WORK3 texel a bilinear tap of its pixels reads (one texel of margin
 * each side) is (0, 0, 0, 0), and that holds no lamp texel, has its corners
 * at one point and draws nothing.  The paste's edge rows are drawn whole, as
 * before.
 *
 * Why exact (by construction; the self-test proves it on the device):
 *   - a live cell is drawn by the paste's own fragment entry, which takes U
 *     and V from the pixel's position (post_lean.hlsl pln_gs_pos, pln_uv;
 *     glow_straight.hlsl the same statements), not from an interpolant, so
 *     its fragments are the whole draw's, byte for byte;
 *   - in a dead cell every tap reads (0, 0, 0, 0): the paste would write
 *     RGB Cd + 0 = Cd and alpha 0 (alpha ONE/ZERO: As written);
 *   - SCENE's alpha before the paste is 0 there but where cleanUpFB's
 *     second sprite marked the background 192 (staticBlur.c), which on the
 *     lamps' frames is the lamps' texels: the cells of the CPU's lamps'
 *     boxes (rd_lamps.c rd__lamps_boxes) are kept live, so the alpha the
 *     paste writes is kept too.
 * Taken only in a LAMPS picture whose scan knew every lamp's box (WORK2 at
 * SCENE's size), the inside's entry fx_paste_lean_ps or
 * fx_paste_straight_ps, the cells' area inside GS 12.4's 16 bits, the
 * twin's module and pipeline made.
 *
 * ICO_RD_GLOW_CELLS=0|1|sabotage (tests only; TESTING.md): 0 off, 1 asked
 * (held until its self-test passes), sabotage the cell test half the grid
 * away (the self-test and the A/B must refuse it).  Asked by default in a
 * release candidate (RD_GLOW_CELLS_DEFAULT), off in a release until ruled.
 * Counted: the 10 s line "glow cells: ..." and rd_replay_tool --stats. */
#ifndef RD_GLOW_CELLS_H
#define RD_GLOW_CELLS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rhi.h"

#ifdef __cplusplus
extern "C" {
#endif

struct Replay;
struct IcoDrawCB;
struct RdPipeKeyInt;
struct RdTargetRec;
struct RdFxsView;

#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
#define RD_GLOW_CELLS_DEFAULT 1 /* a release candidate's default, behind its self-test */
#else
#define RD_GLOW_CELLS_DEFAULT 0 /* off in a release until ruled */
#endif

/* the grid over the paste's inside (about 32 x 30 texels a cell at the
 * Pixel 4 XL's 3042 x 1440); the bench's other grid 192x96 */
#define RD_GLOW_CELLS_COLS 96u
#define RD_GLOW_CELLS_ROWS 48u
/* WORK3 texels the cell's window is widened by each side */
#define RD_GLOW_CELLS_MARGIN 1u
/* lamp boxes the DrawCB carries (past them the last holds the union) */
#define RD_GLOW_CELLS_BOXES 3

#define RD_GLOW_CELLS_VS_NAME "glow_cells_vs"

/* why a paste's inside was drawn whole (the 10 s line, --stats) */
enum {
    RD_GCELL_WHY_NONE = 0, /* over its cells */
    RD_GCELL_WHY_OFF,      /* ICO_RD_GLOW_CELLS=0, a release's default, the ladder, the bench */
    RD_GCELL_WHY_TEST,     /* its self-test has not passed */
    RD_GCELL_WHY_PLAN,     /* not a LAMPS picture whose lamps' boxes are known */
    RD_GCELL_WHY_FORM,     /* another entry, WORK2 not at SCENE's size, the area past 16 bits */
    RD_GCELL_WHY_PIPE,     /* the twin's module or pipeline not made */
    RD_GCELL_WHY_COUNT
};

const char *rd__glow_cells_why_text(int why);
/* ICO_RD_GLOW_CELLS's word: -1 none, 0, 1, 2 sabotage (NULL: the
 * environment's, read once) */
int rd__glow_cells_env(const char *env);
bool rd__glow_cells_asked(void);
bool rd__glow_cells_on(void);
/* the rc bench's variant: -1 none, 0 off, 1 on (past the self-test) */
void rd__glow_cells_force(int v);
/* the rc bench's grid: 0, 0 the default */
void rd__glow_cells_grid(uint32_t cols, uint32_t rows);
/* the rc bench's rows offered: the twin's module made */
bool rd__glow_cells_offer(void);
/* 0 not run, 1 passed, 2 failed or not run with a reason; *words its words */
int rd__glow_cells_test_state(const char **words);

/* the self-test's verdict (rd_glow_selftest.c): 0 not run, 1 passed, 2
 * failed or not run with a reason; its words */
void rd__glow_cells_set_test(int state, const char *words);
/* rd_start_checks.c RD_CHECK_GLOW_CELLS (rd_glow_selftest.c): true when
 * passed or not asked */
bool rd__glow_cells_selftest(void);
/* the DrawCB of the paste's inside (cb, scissor inside, the frame's view v)
 * over the cells, the lamps' boxes[0, nb) (WORK2 texels) kept live, the
 * sabotage's bit where asked; *n the instances.  False where the cells'
 * area falls outside GS 12.4's 16 bits or the view has no scale */
bool rd__glow_cells_cb(const struct IcoDrawCB *cb, RhiRect inside, const struct RdFxsView *v,
                       const RhiRect *boxes, int nb, bool sabotage, struct IcoDrawCB *out,
                       uint32_t *n);

/* glow_cells.hlsl's arithmetic in C (the tests): edge k of n over [lo, hi];
 * a box of texels [x0, x1) x [y0, y1) on the cells' grid as the shader's
 * word (x0 | y0 << 8 | x1 << 16 | y1 << 24 in cells, both ends in, one
 * cell wider each side; 0x0000FFFF none), the texel's GS 12.4 place given
 * by gs = o + k t (k 16 / the scale, t the texel edge) on each axis */
uint32_t rd_glow_cells_edge(uint32_t lo, uint32_t hi, uint32_t k, uint32_t n);
uint32_t rd_glow_cells_box_word(const int32_t box[4], const uint32_t area[4], uint32_t cols,
                                uint32_t rows, const double o[2], const double k[2]);

/* the start-up set (rd_pipeline.c enumerateAll, last): where asked, the
 * twin (vs RD_VS_GLOW_CELLS) of every single-sampled key of the paste's
 * inside entries in out[0, n) */
uint32_t rd__glow_cells_keys(struct RdPipeKeyInt *out, uint32_t max, uint32_t n);
/* rd_glow_straight.c rd__glow_straight_draw: the paste's inside (entry key
 * kb, scissor inside on tc, the frame's view v) taken over its cells
 * (true: rd__glow_cells_issue draws it), else drawn whole */
bool rd__glow_cells_take(const struct IcoDrawCB *cb, const struct RdPipeKeyInt *kb, RhiRect inside,
                         const struct RdFxsView *v, const struct RdTargetRec *tc);
/* the taken inside's draw: its pipeline, DrawCB, r's FrameCB, group 2 g2
 * and scissor inside, one instance a cell */
void rd__glow_cells_issue(const struct Replay *r, RhiCommandList cl, RhiBindGroup g2,
                          RhiRect inside);

/* the lines: the 10 s block's (rd_lamps.c), the --stats words */
void rd__glow_cells_line(void);
void rd__glow_cells_text(char *out, size_t size);
/* the counts since rd_init (the tests): insides over cells, drawn whole,
 * cells issued */
void rd__glow_cells_counts(uint64_t *cells, uint64_t *whole, uint64_t *issued);

#ifdef __cplusplus
}
#endif

#endif
