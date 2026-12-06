/* rd_l0_price.h: the rc bench's price of list 0's fragment work (port/render/rd_l0_price.c;
 * docs/port/RENDER_PERF_3.md, "List 0's fragment work, priced").
 *
 * Why.  On the Pixel 4 XL (Adreno 640, Enhanced 3040 x 1440) the opening's lamps picture
 * costs 33 ms of GPU in play against 22.2 needed, and the one bench row that moved list 0 by
 * its shader alone is "list 0's no-planes passes by vu_np_ps (not the lean entries)": +10.65
 * ms on the worst lamps frame (rc44).  Whether the lean entries' own fragment work still costs
 * much, and in which part, was not priced.  These rows replace the fragment entry of every
 * pass of lists 0 to 2 that a lean entry draws (rd_vu_lean.c rd__vl_pass, and its early twins,
 * rd_vu_early.c) by a price entry that computes the same pixel with one part changed, read
 * from the row's word in the DrawCB (g_aux1.x; vu_common.hlsli vu_pixel_price):
 *   CONTROL  word 0: the lean entries' pixel as it is (the rows' own baseline: the price
 *            entries read FBA and the alpha test's words at run time and branch on the
 *            word, which the lean entries do not; compare the other rows with this one)
 *   CONST    word 1: a constant colour; no texture read, no colour arithmetic, but the
 *            texel's alpha where the alpha test is on (it decides coverage): the floor of
 *            the pixel's work
 *   TEXEL    word 2: as today with a constant texel: no texture read
 *   TERMS    word 3: as today without the side band's test (vu_pixel_in_picture) and
 *            without the integer rounding of the colour, the texel and MODULATE
 *            (vu_col_int, vu_texel_int, vu_tfx_modulate_f's floor and clamp).  The lean
 *            entries compute no fog and no lighting per fragment: the fog is list 3's own
 *            pass and the lights are the vertex program's
 * Each is priced (the picture changes, except CONTROL's, which is not proven exact either).
 * Three entries keep each pass's discard and depth-test form: vu_np_price_nd_ps (no discard,
 * early fragment tests) for the discard-free entries, vu_np_price_ps for the s, a and b
 * entries, vu_np_price_early_ps (early fragment tests) for their early twins.  Dual-source
 * builds only: a two-pass pass (no dual-source blending) is left as it is and counted apart.
 * Each row adds every pass it turned to g_rdPerf.rowReplaced.  The scene family ("list 0"
 * names), offered on a frame with list 0's actions where the lean entries are on; selected by
 * ROWS (ICO_RD_BENCH_ROWS) words in the names, such as "price_entries".
 *
 * Sites (one call each): rd_vu_lean.c rd__vl_pass (rd__l0p_pass after its turn and the early
 * twin's), rd_bench.c (the off loop, switchSet, the candidates, the marks), rd_pipeline.c (the
 * entries' names), rd_lamps.c (shutdown), rd_replay_tool.c (--stats).  Nothing runs in play:
 * every hook first tests the row in force (-1 outside the bench's variants).  Each row logs
 * once a frame when it turned a pass: `rd: l0 price: <row>: ... (the rc bench's row; replay
 * R; reported once a frame)`.  No config key, no player setting. */
#ifndef PORT_RENDER_RD_L0_PRICE_H
#define PORT_RENDER_RD_L0_PRICE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"

#ifdef __cplusplus
extern "C" {
#endif

struct RdPipeKeyInt;
struct IcoDrawCB;

enum { RD_L0P_CONTROL = 0, RD_L0P_CONST, RD_L0P_TEXEL, RD_L0P_TERMS, RD_L0P_ROWS };

/* the price entries' kinds: by the lean entry a pass took */
enum { RD_L0P_E_ND = 0, RD_L0P_E_D, RD_L0P_E_EARLY, RD_L0P_E_COUNT };

/* row k's name ("" past them; under 96 bytes) */
const char *rd__l0p_name(int k);
/* the DrawCB word row k writes (g_aux1.x) */
uint32_t rd__l0p_word(int k);
/* the price entry for a pass bound to fragment slot fs: RD_L0P_E_*, or -1 when fs is no lean
   entry nor an early twin of one */
int rd__l0p_kind_of(int fs);
/* the entry's module name for slot fs (NULL for another slot) */
const char *rd__l0p_fs_name(int fs);
/* whether the rows can be offered: the lean entries on, dual-source blending, the price
   entries in the shader table */
bool rd__l0p_can(void);
/* the row in force (-1 none): the bench's switch */
void rd__l0p_force(int k);
int rd__l0p_forced(void);
/* rd_vu_lean.c rd__vl_pass: a pass just bound to a lean entry or its early twin, turned to
   the price entry with the row's word where a row is in force */
void rd__l0p_pass(struct RdPipeKeyInt *key, RhiPipeline *pipe, struct IcoDrawCB *cb);
/* the modules made at the first use, released */
void rd__l0p_shutdown(void);
/* the --stats line: the passes turned by kind since the start */
int rd__l0p_text(char *out, size_t cap);

#ifdef __cplusplus
}
#endif

#endif
