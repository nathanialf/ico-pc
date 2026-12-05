/* rd_sheet_add.h: lists 4-6's additive sheets that change the picture by at
 * most 2 levels left undrawn (a reversible item: docs/port/RENDER_PERF_2.md,
 * "The additive sheets within 2 levels left out").
 *
 * Why.  On stage 42's boat picture lists 4-6 hold 37 sheets that rasterise
 * 45.2 M fragments at the Pixel 4 XL's 3042 x 1440 (about 12 layers a
 * pixel); the phone's rung for lists 3-6 is 13.8 to 14.4 ms.  Most sheets
 * are drawn as Cs FIX + Cd (mode 0) at FIX 4 to 86 of 128 with faint
 * textures: on lavapipe 2.03 M of their fragments change no byte and 5.45 M
 * more change none by more than 2 levels.
 *
 * What.  A list 4-6 MESH on SCENE drawn as Cs FIX + Cd (ABE, no PABE, no
 * DATE, no PRIM.AA1, COLCLAMP 1) that writes no depth (Z write off, or an
 * alpha test that fails at every pixel by the alpha plan's range of As with
 * AFAIL FB_ONLY or RGB_ONLY) and whose SCENE alpha is written again before
 * anything reads it (rd_alpha_drop.c's rule over the replay's commands, as
 * rd_zero_cut.c takes it) adds to each colour channel a term the blender
 * rounds from x = Cs FIX / 128 levels.  Cs is bounded on the CPU:
 *   - the texture's largest R, G and B over every texel (a plain RGBA32
 *     image, no GS levels, no pack replacement: every filter weights texels
 *     by non-negative weights, and generated levels are averages);
 *   - the vertex colour's largest (a prelit mesh's stream, the colour qword
 *     as vu_prelit_vertex converts it, plus one where the vertices differ:
 *     the interpolation's float rounding);
 *   - MODULATE's min((T C) >> 7, 255), DECAL's T, untextured C.
 * The draw's bound b in levels is (Cs FIX + 64) >> 7 where the start-up
 * self-test measured the device's blend to round the term to nearest, and
 * (Cs FIX + 127) >> 7 (the ceiling: "within a level") otherwise; b = 0 is
 * exact on that device.
 *
 * Which.  The candidates of a replay are taken smallest bound first; a draw
 * with b > 0 is left out only where, at every cell of a 64 x 64 grid of 64
 * GS pixels its screen box touches, the bounds of the draws already left
 * out there plus b stay at most RD_SADD_BUDGET (2).  A pixel's change is at
 * most the sum of the bounds of the left-out draws whose box holds it, and
 * every such box touches the pixel's cell, so the cell's sum bounds it (the
 * overlap bound: a box counts as covering every cell it touches).  The box
 * is the mesh's stream bound through the payload's matrix (rd_vis.h
 * rd__vis_gs_bounds); a draw whose box is not known counts on every cell.
 * At the draw the box is worked out again from the matrix it is drawn with
 * and must lie in the planned cells, else it is drawn.  b = 0 draws are
 * left out whatever the budget.
 *
 * What changes.  A pixel under left-out sheets is darker by at most 2
 * levels on a channel (the sheets add light; leaving them out adds none).
 * Later draws do not widen it: an add or a subtract carries a difference
 * as it is (the blend's rounding is the same for an integer Cd), a lerp
 * shrinks it, and COLCLAMP only cuts it.  Not exact where b > 0: a
 * reversible item (switchable, on in release candidates behind its
 * self-test, off in a release, priced on the phone).
 *
 * Default: asked in a release candidate (RD_SHEET_ADD_DEFAULT), off in a
 * release; held until its start-up self-test passes (RD_CHECK_SHEET_ADD:
 * SCENE cleared, three probe sheets that measure the blend's rounding of a
 * term, seven sheets over one band, cleanUpFB's alpha sprite; drawn without
 * and with the unit, every byte within 2 levels, draws left out).  Off for
 * a start after a lost one (ICO_LOSS_ROW).  ICO_RD_SHEET_ADD=0|1|held|
 * sabotage (the tests' switch, no config key): 1 on without the self-test
 * (the ceiling rule), sabotage the budget 255 (every candidate left out:
 * the self-test must refuse).  Counted: the 10 s line "sheet add: ..." and
 * rd_replay_tool --stats. */
#ifndef PORT_RENDER_RD_SHEET_ADD_H
#define PORT_RENDER_RD_SHEET_ADD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifndef RD_SHEET_ADD_DEFAULT
#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
#define RD_SHEET_ADD_DEFAULT 1 /* a release candidate's default, behind its self-test */
#else
#define RD_SHEET_ADD_DEFAULT 0 /* off in a release until ruled */
#endif
#endif

#define RD_SADD_BUDGET 2u     /* levels a pixel may lose, summed over the left-out draws */
#define RD_SADD_SABOTAGE 255u /* the sabotage's budget */
#define RD_SADD_MAX 256u      /* candidates a replay's plan holds */
#define RD_SADD_GRID 64u      /* cells a side */
#define RD_SADD_CELL 64u      /* GS pixels a cell */

/* ------------------------------------------------------------ the pure part */

/* how the device's blend rounds a term (rd_sadd_round_kind) */
enum {
    RD_SADD_ROUND_NONE = 0, /* not measured, or no bound: nothing left out */
    RD_SADD_ROUND_NEAR,     /* to nearest: b = (Cs FIX + 64) >> 7 */
    RD_SADD_ROUND_CEIL      /* within a level: b = (Cs FIX + 127) >> 7 */
};

/* the bound in levels of a term of largest Cs csMax at FIX fix under kind
   (RD_SADD_ROUND_*; NONE gives 255) */
uint32_t rd_sadd_term_bound(uint32_t csMax, uint32_t fix, int kind);
/* the largest Cs of a draw: texture's largest channel t (or -1 untextured),
   the vertices' largest v, texFn (RdTexFn) */
uint32_t rd_sadd_cs_max(int32_t t, uint32_t v, uint8_t texFn);
/* the kind the three probes' increments give: d63 the term 63/128 (must be
   0 to nearest, at most 1 within a level), d191 the term 191/128 (1, 2),
   d255 the term 255/128 (2, 2); NONE where d191 or d255 is 0 (a probe not
   seen) */
int rd_sadd_round_kind(uint32_t d63, uint32_t d191, uint32_t d255);

/* a candidate for the choice: its bound and its cells (c0..c1 x r0..r1,
   inclusive; whole: every cell) */
typedef struct RdSaddPick {
    uint8_t bound, whole;
    uint8_t c0, r0, c1, r1;
} RdSaddPick;

/* the choice: n candidates, smallest bound first (ties in order); out[k] 1
   for a draw left out; acc (RD_SADD_GRID squared) the cells' sums after it
   (zeroed first); returns the draws left out, *largest the largest sum at a
   cell */
uint32_t rd_sadd_choose(const RdSaddPick *p, uint32_t n, uint32_t budget, uint8_t *acc,
                        uint8_t *out, uint32_t *largest);
/* the cells of a GS box (pixels, lo/hi inclusive), clamped to the grid;
   false where it is empty or not finite */
bool rd_sadd_cells(const double lo[2], const double hi[2], RdSaddPick *p);

/* ICO_RD_SHEET_ADD's words: -1 unset, 0, 1, 2 sabotage, 3 held (env NULL
   reads the environment) */
int rd_sadd_env(const char *env);

/* ------------------------------------------------ the renderer's part */

struct RdFrame;

/* rd_lamps.c: the run's state (nothing made) */
void rd__sadd_init(void);
/* the proof over a replay's commands (rd_store_plan.c, after rd__zc_scan_*) */
void rd__sadd_scan_begin(const struct RdFrame *f);
void rd__sadd_scan_cmd(const struct RdFrame *f, const RdCmd *c, const RdStateBlock *st, bool state,
                       uint32_t ord, int l);
void rd__sadd_scan_end(void);
/* rd_replay_vu.c doVuDraw, command c under st at g_rdStoreOrd (mem: the VU
   memory it is drawn with): true where it is left out */
bool rd__sadd_skip(const struct RdFrame *f, const RdCmd *c, const RdStateBlock *st,
                   const float (*mem)[4]);
/* the start-up self-test (RD_CHECK_SHEET_ADD): false where it ran and did
   not pass */
bool rd__sadd_selftest(void);
bool rd__sadd_on(void);
int rd__sadd_test_state(void); /* -1 not run, 0 failed or not run, 1 passed */
/* the rc bench's rows: 1 on, 0 every candidate drawn (counted), -1 back */
void rd__sadd_force(int v);
/* f holds a list 4-6 MESH on SCENE in a candidate's state (the rows are
   offered for such a frame) */
bool rd__sadd_frame_has(const struct RdFrame *f);
/* the 10 s line and --stats' words */
void rd__sadd_line(void);
int rd__sadd_stats_text(char *out, size_t cap);
/* the last plan's candidates, "ord:out bB" (left out at bound B), "ord:bB"
   (past the budget), "ord:why W" (drawn by why W), "w" a box on every cell */
int rd__sadd_plan_text(char *out, size_t cap);

#ifdef __cplusplus
}
#endif

#endif
